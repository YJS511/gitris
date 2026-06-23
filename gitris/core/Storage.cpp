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

Detail::StorageState MakeStorageState(const std::wstring& watchDir) {
    Detail::StorageState state;
    if (!watchDir.empty()) {
        state.gitrisDir = JoinPath(watchDir, L".gitris");
        state.logPath   = JoinPath(state.gitrisDir, L"events.log");
        state.jsonlPath = JoinPath(state.gitrisDir, L"events.jsonl");
    }
    return state;
}

bool AppendUtf8File(const std::wstring& path, const std::string& text) {
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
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
    int dirFlag = 0;
    if (ExtractJsonInt(line, "dir", &dirFlag)) event.isDirectory = (dirFlag != 0);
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

bool SetupStorage(const std::wstring& watchDir, StorageState* state) {
    if (!state) return false;
    *state = MakeStorageState(watchDir);
    if (state->gitrisDir.empty() || !EnsureDirectory(state->gitrisDir)) return false;

    EnterCriticalSection(&g_storageLock);
    state->nextEventId = CountLinesInFile(state->jsonlPath) + 1;
    LeaveCriticalSection(&g_storageLock);
    return true;
}

unsigned long long AllocEventId(StorageState* state) {
    if (!state) return 0;
    EnterCriticalSection(&g_storageLock);
    unsigned long long id = state->nextEventId++;
    LeaveCriticalSection(&g_storageLock);
    return id;
}

unsigned long long PeekNextEventId(const std::wstring& watchDir) {
    StorageState state = MakeStorageState(watchDir);
    EnterCriticalSection(&g_storageLock);
    unsigned long long v = CountLinesInFile(state.jsonlPath) + 1;
    LeaveCriticalSection(&g_storageLock);
    return v;
}

void AppendEvent(const StorageState& state,
                 unsigned long long  id,
                 const std::wstring& ts,
                 const std::wstring& type,
                 const std::wstring& rel,
                 int                 plus,
                 int                 minus,
                 bool                isDirectory)
{
    std::wstring logLine = L"[" + FormatEventId(id) + L"] " + ts +
                           L"  " + type + L"  " + rel +
                           L"  +" + std::to_wstring(plus) +
                           L" -"  + std::to_wstring(minus);
    AppendUtf8File(state.logPath, WideToUtf8(logLine + L"\r\n"));

    std::string json = "{";
    json += "\"id\":"      + std::to_string(id);
    json += ",\"time\":\"" + JsonEscape(ts)   + "\"";
    json += ",\"type\":\"" + JsonEscape(type) + "\"";
    json += ",\"path\":\"" + JsonEscape(rel)  + "\"";
    json += ",\"plus\":"   + std::to_string(plus);
    json += ",\"minus\":"  + std::to_string(minus);
    json += ",\"dir\":"    + std::string(isDirectory ? "1" : "0");
    json += "}\r\n";
    AppendUtf8File(state.jsonlPath, json);
}

bool LoadStoredEvents(const std::wstring& watchDir, std::vector<StoredEvent>* out) {
    if (!out) return false;
    out->clear();

    std::wstring path = JsonlPath(watchDir);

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

std::wstring ReadLogText(const std::wstring& watchDir) {
    std::wstring path = LogPath(watchDir);

    std::string text;
    if (!ReadUtf8File(path, &text) || text.empty())
        return L"저장된 로그가 없습니다.";
    return Utf8ToWide(text);
}

std::wstring StorageDir(const std::wstring& watchDir) { return MakeStorageState(watchDir).gitrisDir;  }
std::wstring LogPath(const std::wstring& watchDir)    { return MakeStorageState(watchDir).logPath;    }
std::wstring JsonlPath(const std::wstring& watchDir)  { return MakeStorageState(watchDir).jsonlPath;  }

} // namespace Detail
} // namespace GitrisCore
