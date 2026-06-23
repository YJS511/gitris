#define NOMINMAX
#include "GitrisCore.h"
#include "core/Storage.h"

// GitrisCore.cpp - thin coordinator.
// All implementation lives in the core/ sub-modules:
//   core/PathUtils.cpp      - path and encoding utilities
//   core/Snapshot.cpp       - per-file snapshot capture
//   core/Storage.cpp        - .gitris folder and event log I/O
//   core/Watcher.cpp        - ReadDirectoryChangesW background thread
//   core/ProjectManager.cpp - project list persistence and switching

namespace GitrisCore {

void Initialize() {
    Detail::InitStorage();
}

void Shutdown() {
    Detail::ShutdownStorage();
}

// Storage accessors - delegate to core/Storage.cpp.
std::wstring        StorageDirectory() { return Detail::StorageDir(WatchDirectory());      }
std::wstring        LogPath()          { return Detail::LogPath(WatchDirectory());         }
std::wstring        JsonlPath()        { return Detail::JsonlPath(WatchDirectory());       }
unsigned long long  NextEventId()      { return Detail::PeekNextEventId(WatchDirectory()); }
std::wstring        ReadAllLogText()   { return Detail::ReadLogText(WatchDirectory());     }

// All other public functions declared in GitrisCore.h are implemented in
// their respective core/*.cpp files under namespace GitrisCore directly:
//   JoinPath, ParentDirectory, ExecutableDirectory, FormatEventId,
//   FileExists, DirectoryExists                     -> core/PathUtils.cpp
//   SetNotifyWindow, SetWatchDirectory, WatchDirectory,
//   StartWatcher, StopWatcher, JoinWatcher          -> core/Watcher.cpp
//   LoadProjectList, SaveProjectList, ProjectList,
//   ActiveProjectIndex, AddProject, RemoveProject,
//   SwitchProject, PickWatchFolder                  -> core/ProjectManager.cpp

} // namespace GitrisCore
