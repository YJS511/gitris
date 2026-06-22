#define NOMINMAX
#include "Storage.h"
#include "PathUtils.h"
#include <cstdlib>
#include <string>
#include <vector>

namespace GitrisCore {
namespace {

CRITICAL_SECTION   g_storageLock;
bool               g_initialized    = false;
std::wstring       g_gitrisDir;
std::wstring       g_snapshotDir;
std::wstring       g_logPath;
std::wstring       g_jsonlPath;
unsigned long long g_nextEventId    = 1;

bool AppendUtf8File(const std::wstring& path, const std::string& text) {
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(f);
    return ok == TRUE;
}

bool WriteBytesFile(const std::wstring& path, const std::vector<char>& bytes) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                           nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = TRUE;
    if (!bytes.empty())
        ok = WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(f);
    return ok == TRUE;
}

bool ReadUtf8File(const std::wstring& path, std::string* out) {
    if (!out) return false;
    out->clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz)) {
        CloseHandle(f);
        return false;
    }
    if (sz.QuadPart <= 0 || sz.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(f);
        return sz.QuadPart == 0;
    }

    std::vector<char> buf(static_cast<size_t>(sz.QuadPart));
    DWORD read = 0;
    BOOL ok = ReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr);
    CloseHandle(f);
    if (!ok) return false;

    out->assign(buf.data(), buf.data() + read);
    return true;
}

unsigned long long CountLinesInFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    unsigned long long lines = 0;
    char buf[4096]{};
    DWORD read = 0;
    while (ReadFile(f, buf, sizeof(buf), &read, nullptr) && read > 0)
        for (DWORD i = 0; i < read; ++i) if (buf[i] == '\n') ++lines;
    CloseHandle(f);
    return lines;
}

static int HexValue(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static std::string JsonUnescape(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 >= value.size()) {
            out += value[i];
            continue;
        }

        char esc = value[++i];
        switch (esc) {
        case '"':  out += '"';  break;
        case '\\': out += '\\'; break;
        case '/':  out += '/';  break;
        case 'b':  out += '\b'; break;
        case 'f':  out += '\f'; break;
        case 'n':  out += '\n'; break;
        case 'r':  out += '\r'; break;
        case 't':  out += '\t'; break;
        case 'u':
            if (i + 4 < value.size()) {
                int a = HexValue(value[i + 1]);
                int b = HexValue(value[i + 2]);
                int c = HexValue(value[i + 3]);
                int d = HexValue(value[i + 4]);
                if (a >= 0 && b >= 0 && c >= 0 && d >= 0) {
                    int code = (a << 12) | (b << 8) | (c << 4) | d;
                    if (code > 0 && code < 0x80) out += static_cast<char>(code);
                    i += 4;
                }
            }
            break;
        default:
            out += esc;
            break;
        }
    }
    return out;
}

static bool ExtractJsonString(const std::string& line,
                              const char* key,
                              std::wstring* out)
{
    std::string needle = std::string("\"") + key + "\":\"";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    pos += needle.size();

    std::string raw;
    bool escaped = false;
    for (; pos < line.size(); ++pos) {
        char ch = line[pos];
        if (escaped) {
            raw += '\\';
            raw += ch;
            escaped = false;
            continue;
        }
        if (ch == '\\') {
            escaped = true;
            continue;
        }
        if (ch == '"') break;
        raw += ch;
    }

    *out = Utf8ToWide(JsonUnescape(raw));
    return true;
}

static bool ExtractJsonInt(const std::string& line, const char* key, int* out) {
    std::string needle = std::string("\"") + key + "\":";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    pos += needle.size();
    *out = std::strtol(line.c_str() + pos, nullptr, 10);
    return true;
}

static bool ExtractJsonId(const std::string& line, unsigned long long* out) {
    std::string needle = "\"id\":";
    size_t pos = line.find(needle);
    if (pos == std::string::npos) return false;
    pos += needle.size();
    *out = std::strtoull(line.c_str() + pos, nullptr, 10);
    return true;
}

static bool ParseStoredEventLine(const std::string& line, GitrisCore::Detail::StoredEvent* out) {
    if (!out || line.empty()) return false;
    GitrisCore::Detail::StoredEvent event{};
    if (!ExtractJsonId(line, &event.id)) return false;
    if (!ExtractJsonString(line, "time", &event.timestamp)) return false;
    if (!ExtractJsonString(line, "type", &event.type)) return false;
    if (!ExtractJsonString(line, "path", &event.path)) return false;
    ExtractJsonInt(line, "plus", &event.plus);
    ExtractJsonInt(line, "minus", &event.minus);
    ExtractJsonString(line, "snapshot", &event.snapshot);
    if (event.path.empty() || event.type.empty()) return false;
    *out = event;
    return true;
}

} // namespace

namespace Detail {

void InitStorage() {
    if (!g_initialized) {
        InitializeCriticalSection(&g_storageLock);
        g_initialized = true;
    }
}

void ShutdownStorage() {
    if (g_initialized) {
        DeleteCriticalSection(&g_storageLock);
        g_initialized = false;
    }
}

bool SetupStorage(const std::wstring& watchDir) {
    g_gitrisDir   = JoinPath(watchDir, L".gitris");
    g_snapshotDir = JoinPath(g_gitrisDir, L"snapshots");
    g_logPath     = JoinPath(g_gitrisDir, L"events.log");
    g_jsonlPath   = JoinPath(g_gitrisDir, L"events.jsonl");
    if (!EnsureDirectory(g_gitrisDir) || !EnsureDirectory(g_snapshotDir)) return false;

    EnterCriticalSection(&g_storageLock);
    g_nextEventId = CountLinesInFile(g_jsonlPath) + 1;
    LeaveCriticalSection(&g_storageLock);
    return true;
}

unsigned long long AllocEventId() {
    EnterCriticalSection(&g_storageLock);
    unsigned long long id = g_nextEventId++;
    LeaveCriticalSection(&g_storageLock);
    return id;
}

unsigned long long PeekNextEventId() {
    EnterCriticalSection(&g_storageLock);
    unsigned long long v = g_nextEventId;
    LeaveCriticalSection(&g_storageLock);
    return v;
}

std::wstring WriteSnapshotFile(unsigned long long id,
                               const std::wstring& rel,
                               const Snapshot*     snap)
{
    if (!snap || !snap->contentCaptured) return L"";
    std::wstring relPath = JoinPath(L"snapshots",
                                    FormatEventId(id) + L"_" + SanitizeSnapshotName(rel));
    std::wstring absPath = JoinPath(g_gitrisDir, relPath);
    return WriteBytesFile(absPath, snap->content) ? relPath : L"";
}

void AppendEvent(unsigned long long  id,
                 const std::wstring& ts,
                 const std::wstring& type,
                 const std::wstring& rel,
                 int                 plus,
                 int                 minus,
                 const std::wstring& snapshotPath)
{
    std::wstring logLine = L"[" + FormatEventId(id) + L"] " + ts +
                           L"  " + type + L"  " + rel +
                           L"  +" + std::to_wstring(plus) +
                           L" -"  + std::to_wstring(minus);
    if (!snapshotPath.empty()) logLine += L"  snapshot=" + snapshotPath;
    AppendUtf8File(g_logPath, WideToUtf8(logLine + L"\r\n"));

    std::string json = "{";
    json += "\"id\":"          + std::to_string(id);
    json += ",\"time\":\""     + JsonEscape(ts)           + "\"";
    json += ",\"type\":\""     + JsonEscape(type)         + "\"";
    json += ",\"path\":\""     + JsonEscape(rel)          + "\"";
    json += ",\"plus\":"       + std::to_string(plus);
    json += ",\"minus\":"      + std::to_string(minus);
    json += ",\"snapshot\":\"" + JsonEscape(snapshotPath) + "\"";
    json += "}\r\n";
    AppendUtf8File(g_jsonlPath, json);
}

bool LoadStoredEvents(std::vector<StoredEvent>* out) {
    if (!out) return false;
    out->clear();

    std::wstring path;
    EnterCriticalSection(&g_storageLock);
    path = g_jsonlPath;
    LeaveCriticalSection(&g_storageLock);

    std::string text;
    if (!ReadUtf8File(path, &text)) return false;

    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
            line.pop_back();

        StoredEvent event{};
        if (ParseStoredEventLine(line, &event)) out->push_back(event);
        start = end + 1;
    }
    return true;
}

std::wstring ReadLogText() {
    std::wstring path;
    EnterCriticalSection(&g_storageLock);
    path = g_logPath;
    LeaveCriticalSection(&g_storageLock);

    std::string text;
    if (!ReadUtf8File(path, &text) || text.empty())
        return L"저장된 로그가 없습니다.";
    return Utf8ToWide(text);
}

const std::wstring& StorageDir() { return g_gitrisDir;  }
const std::wstring& LogPath()    { return g_logPath;     }
const std::wstring& JsonlPath()  { return g_jsonlPath;   }

} // namespace Detail
} // namespace GitrisCore
