#define NOMINMAX
#include "../GitrisCore.h"
#include "../GitrisView.h"
#include "PathUtils.h"
#include "Storage.h"
#include <shlobj.h>
#include <string>
#include <vector>

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Ole32.lib")

namespace GitrisCore {
namespace {

std::vector<std::wstring> g_projectPaths;
int                       g_activeProjectIndex = 0;

std::wstring ProjectsFilePath() {
    return JoinPath(ExecutableDirectory(), L"gitris_projects.txt");
}

DWORD ActionFromStoredType(const std::wstring& type) {
    if (type == L"ADD")  return FILE_ACTION_ADDED;
    if (type == L"DEL")  return FILE_ACTION_REMOVED;
    if (type == L"REN-") return FILE_ACTION_RENAMED_OLD_NAME;
    if (type == L"REN+") return FILE_ACTION_RENAMED_NEW_NAME;
    return FILE_ACTION_MODIFIED;
}

} // namespace

void LoadProjectList() {
    g_projectPaths.clear();
    HANDLE f = CreateFileW(ProjectsFilePath().c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;

    LARGE_INTEGER sz{};
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < 64 * 1024) {
        std::vector<char> buf(static_cast<size_t>(sz.QuadPart));
        DWORD read = 0;
        if (ReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr) && read > 0) {
            std::string text(buf.begin(), buf.begin() + read);
            size_t start = 0;
            while (start < text.size()) {
                size_t end = text.find('\n', start);
                if (end == std::string::npos) end = text.size();
                std::string line = text.substr(start, end - start);
                while (!line.empty() &&
                       (line.back() == '\r' || line.back() == '\n' || line.back() == ' '))
                    line.pop_back();
                if (!line.empty()) {
                    std::wstring w = Utf8ToWide(line);
                    if (!w.empty()) g_projectPaths.push_back(w);
                }
                start = end + 1;
            }
        }
    }
    CloseHandle(f);
    if (g_activeProjectIndex >= static_cast<int>(g_projectPaths.size()))
        g_activeProjectIndex = 0;
}

void SaveProjectList() {
    HANDLE f = CreateFileW(ProjectsFilePath().c_str(), GENERIC_WRITE, 0,
                           nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    for (const auto& p : g_projectPaths) {
        std::string line = WideToUtf8(p) + "\r\n";
        DWORD w = 0;
        WriteFile(f, line.c_str(), static_cast<DWORD>(line.size()), &w, nullptr);
    }
    CloseHandle(f);
}

const std::vector<std::wstring>& ProjectList()  { return g_projectPaths; }
int                               ActiveProjectIndex() { return g_activeProjectIndex; }

void AddProject(const std::wstring& path) {
    std::wstring lower = ToLower(path);
    for (const auto& p : g_projectPaths)
        if (ToLower(p) == lower) return;
    g_projectPaths.push_back(path);
    SaveProjectList();
}

void RemoveProject(int index) {
    if (index < 0 || index >= static_cast<int>(g_projectPaths.size())) return;
    g_projectPaths.erase(g_projectPaths.begin() + index);
    if (g_activeProjectIndex > index)  --g_activeProjectIndex;
    if (g_activeProjectIndex >= static_cast<int>(g_projectPaths.size()))
        g_activeProjectIndex = static_cast<int>(g_projectPaths.size()) - 1;
    if (g_activeProjectIndex < 0) g_activeProjectIndex = 0;
    SaveProjectList();
}

bool SwitchProject(int index) {
    if (index < 0 || index >= static_cast<int>(g_projectPaths.size())) return false;
    StopWatcher();
    JoinWatcher();
    GitrisView::ClearBlocks();
    g_activeProjectIndex = index;
    SetWatchDirectory(g_projectPaths[index]);
    if (!StartWatcher()) return false;
    RestoreCurrentProjectHistoryToBoard();
    return true;
}

std::wstring PickWatchFolder(HWND owner) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = L"Gitris가 감시할 폴더를 선택하세요";
    bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&bi);
    wchar_t path[MAX_PATH]{};
    std::wstring result;
    if (item && SHGetPathFromIDListW(item, path)) result = path;
    if (item) CoTaskMemFree(item);
    CoUninitialize();
    return result;
}

void RestoreCurrentProjectHistoryToBoard() {
    std::vector<Detail::StoredEvent> events;
    GitrisView::ClearBlocks();
    if (!Detail::LoadStoredEvents(&events)) return;

    for (const Detail::StoredEvent& event : events) {
        if (ShouldIgnorePath(event.path)) continue;
        GitrisView::AddFileEventBlock(
            ActionFromStoredType(event.type),
            event.type,
            event.id,
            event.timestamp,
            event.path,
            event.plus,
            event.minus,
            event.isDirectory);
    }
}

} // namespace GitrisCore
