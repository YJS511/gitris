#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
#include "Snapshot.h"

// Storage: manages per-project .gitris folders, event log files, and event IDs.

namespace GitrisCore::Detail {

struct StoredEvent {
    unsigned long long id = 0;
    std::wstring timestamp;
    std::wstring type;
    std::wstring path;
    int plus = 0;
    int minus = 0;
    bool isDirectory = false;
};

struct StorageState {
    std::wstring gitrisDir;
    std::wstring logPath;
    std::wstring jsonlPath;
    unsigned long long nextEventId = 1;
};

void InitStorage();
void ShutdownStorage();

// Create the .gitris/ and .gitris/snapshots/ directories, then resume the
// event ID counter by counting existing lines in events.jsonl.
bool SetupStorage(const std::wstring& watchDir, StorageState* state);

// Atomically increment and return the next event ID (thread-safe).
unsigned long long AllocEventId(StorageState* state);

// Return the current next event ID without incrementing (thread-safe).
unsigned long long PeekNextEventId(const std::wstring& watchDir);

// Append one event record to events.log and events.jsonl.
void AppendEvent(const StorageState& state,
                 unsigned long long  id,
                 const std::wstring& ts,
                 const std::wstring& type,
                 const std::wstring& rel,
                 int                 plus,
                 int                 minus,
                 bool                isDirectory);

bool LoadStoredEvents(const std::wstring& watchDir, std::vector<StoredEvent>* out);
std::wstring ReadLogText(const std::wstring& watchDir);

std::wstring StorageDir(const std::wstring& watchDir);
std::wstring LogPath(const std::wstring& watchDir);
std::wstring JsonlPath(const std::wstring& watchDir);

} // namespace GitrisCore::Detail
