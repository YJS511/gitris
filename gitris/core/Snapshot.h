#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>

// Snapshot: per-file state captured at the moment of an event.
// Owned by Snapshot.cpp; accessed by Watcher.cpp via Detail functions.

namespace GitrisCore {

struct Snapshot {
    ULONGLONG size            = 0;
    int       lines           = 0;
    FILETIME  modified        = {};
    bool      contentCaptured = false;
    bool      isDirectory     = false;
    std::vector<char> content;
};

namespace Detail {

// Read size, line count, and content (<= 2 MB) from disk into *out.
// Directories are captured too (isDirectory = true, no content).
bool ReadFileSnapshot(const std::wstring& fullPath, Snapshot* out);

// Walk the entire watch directory tree and populate the in-memory snapshot map.
void LoadAllSnapshots(const std::wstring& watchDir);

// Thread-safe accessors for the snapshot map.
bool GetSnapshot(const std::wstring& rel, Snapshot* out);
void UpdateSnapshot(const std::wstring& rel, const Snapshot& snap);
void RemoveSnapshot(const std::wstring& rel);

// Re-key every snapshot under oldDir\ to newDir\ (used when a folder is renamed).
void RenameSnapshotSubtree(const std::wstring& oldDir, const std::wstring& newDir);

} // namespace Detail
} // namespace GitrisCore
