#define NOMINMAX
#include "PathUtils.h"
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>

namespace GitrisCore {

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

std::wstring ParentDirectory(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? L"" : path.substr(0, p);
}

std::wstring ExecutableDirectory() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return ParentDirectory(buf);
}

std::wstring FormatEventId(unsigned long long id) {
    std::wstring s = std::to_wstring(id);
    if (s.size() < 6) s.insert(s.begin(), 6 - s.size(), L'0');
    return s;
}

bool FileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirectoryExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool EnsureDirectory(const std::wstring& path) {
    if (DirectoryExists(path)) return true;
    if (CreateDirectoryW(path.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

std::string WideToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                                nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& value) {
    if (value.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                                nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                        out.data(), n);
    return out;
}

std::wstring ToLower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return value;
}

std::string JsonEscape(const std::wstring& value) {
    std::string utf8 = WideToUtf8(value);
    std::string out;
    out.reserve(utf8.size() + 8);
    for (unsigned char ch : utf8) {
        switch (ch) {
        case '\\': out += "\\\\"; break;
        case '"':  out += "\\\""; break;
        case '\b': out += "\\b";  break;
        case '\f': out += "\\f";  break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (ch < 0x20) { char buf[8]{}; wsprintfA(buf, "\\u%04x", ch); out += buf; }
            else out += static_cast<char>(ch);
            break;
        }
    }
    return out;
}

std::wstring SanitizeSnapshotName(const std::wstring& rel) {
    std::wstring r = rel;
    for (wchar_t& ch : r) {
        if (ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' || ch == L'?' ||
            ch == L'"'  || ch == L'<' || ch == L'>' || ch == L'|')
            ch = L'_';
    }
    if (r.size() > 120) r = r.substr(r.size() - 120);
    return r;
}

std::wstring CurrentTimestampText() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t buf[32]{};
    wsprintfW(buf, L"%04d-%02d-%02d %02d:%02d:%02d",
              t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

static bool PathSegmentMatches(const std::wstring& lower, const std::wstring& seg) {
    if (lower == seg) return true;
    return lower.rfind(seg + L"\\", 0) == 0 || lower.rfind(seg + L"/", 0) == 0;
}

static bool StartsWith(const std::wstring& value, const std::wstring& prefix) {
    return value.rfind(prefix, 0) == 0;
}

static bool EndsWith(const std::wstring& value, const std::wstring& suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static bool IsHexDigit(wchar_t ch) {
    return (ch >= L'0' && ch <= L'9') ||
           (ch >= L'a' && ch <= L'f');
}

static std::wstring FileNamePart(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

static bool IsEightCharacterTempName(const std::wstring& lowerName) {
    if (lowerName.size() != 8 || lowerName.find(L'.') != std::wstring::npos)
        return false;
    for (wchar_t ch : lowerName)
        if (!IsHexDigit(ch)) return false;
    return true;
}

static bool IsTransientFileName(const std::wstring& lowerName) {
    return lowerName == L".ds_store" ||
           lowerName == L"thumbs.db" ||
           StartsWith(lowerName, L"~") ||
           EndsWith(lowerName, L".tmp") ||
           EndsWith(lowerName, L".temp") ||
           IsEightCharacterTempName(lowerName);
}

bool ShouldIgnorePath(const std::wstring& rel) {
    if (rel.empty()) return true;
    std::wstring lower = ToLower(rel);
    std::wstring name = FileNamePart(lower);
    return PathSegmentMatches(lower, L".gitris") ||
           PathSegmentMatches(lower, L".git")    ||
           PathSegmentMatches(lower, L".vs")     ||
           PathSegmentMatches(lower, L"debug")   ||
           PathSegmentMatches(lower, L"release") ||
           PathSegmentMatches(lower, L"x64")     ||
           PathSegmentMatches(lower, L"arm64")   ||
           IsTransientFileName(name);
}

} // namespace GitrisCore
