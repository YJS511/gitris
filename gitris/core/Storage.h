#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
#include "Snapshot.h"

// Storage: manages the .gitris folder, event log files, and snapshot blobs.
// Owns g_gitrisDir, g_logPath, g_jsonlPath, g_nextEventId, and the storage lock.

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

void InitStorage();
void ShutdownStorage();

// Create the .gitris/ and .gitris/snapshots/ directories, then resume the
// event ID counter by counting existing lines in events.jsonl.
bool SetupStorage(const std::wstring& watchDir);

// Atomically increment and return the next event ID (thread-safe).
unsigned long long AllocEventId();

// Return the current next event ID without incrementing (thread-safe).
unsigned long long PeekNextEventId();

// Append one event record to events.log and events.jsonl.
void AppendEvent(unsigned long long  id,
                 const std::wstring& ts,
                 const std::wstring& type,
                 const std::wstring& rel,
                 int                 plus,
                 int                 minus,
                 bool                isDirectory);

bool LoadStoredEvents(std::vector<StoredEvent>* out);
std::wstring ReadLogText();

const std::wstring& StorageDir();
const std::wstring& LogPath();
const std::wstring& JsonlPath();

} // namespace GitrisCore::Detail
