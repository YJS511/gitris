#pragma once

#define NOMINMAX
#include <windows.h>

#include <string>
#include <vector>

namespace GitrisCore {

// Custom message posted by the watcher thread to notify the UI of a new event.
constexpr UINT kGitrisEventMessage = WM_APP + 1;

void Initialize();
void Shutdown();

void SetNotifyWindow(HWND hwnd);
void SetWatchDirectory(const std::wstring& directory);

std::wstring        WatchDirectory();
std::wstring        StorageDirectory();
std::wstring        LogPath();
std::wstring        JsonlPath();
unsigned long long  NextEventId();
std::wstring        ReadAllLogText();
void                RestoreCurrentProjectHistoryToBoard();

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);
std::wstring ParentDirectory(const std::wstring& path);
std::wstring ExecutableDirectory();
std::wstring FormatEventId(unsigned long long eventId);
bool FileExists(const std::wstring& path);
bool DirectoryExists(const std::wstring& path);

// Multi-project list: persisted to a text file next to the executable.
void LoadProjectList();
void SaveProjectList();
const std::vector<std::wstring>& ProjectList();
int  ActiveProjectIndex();
void AddProject(const std::wstring& path);
void RemoveProject(int index);
bool SwitchProject(int index);   // Changes the visible project; watchers keep running.

// Opens a folder-picker dialog. Returns an empty string if the user cancels.
std::wstring PickWatchFolder(HWND owner);
bool StartWatcher();
void StopWatcher();
void JoinWatcher();

} // namespace GitrisCore
