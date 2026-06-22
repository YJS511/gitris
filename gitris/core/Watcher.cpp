#define NOMINMAX
#include "../GitrisCore.h"
#include "../GitrisView.h"
#include "PathUtils.h"
#include "Snapshot.h"
#include "Storage.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <vector>

namespace GitrisCore {
namespace {

HWND          g_notifyWindow = nullptr;
HANDLE        g_watchHandle  = INVALID_HANDLE_VALUE;
HANDLE        g_watchThread  = nullptr;
volatile LONG g_running      = FALSE;
std::wstring  g_watchDir;

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

constexpr int kSnapshotSettleMs     = 90;
constexpr int kRecentAddSuppressMs  = 5000;
constexpr int kRecentModSuppressMs  = 1500;

std::map<std::wstring, TimePoint> g_recentAdds;
std::map<std::wstring, TimePoint> g_recentMods;

bool IsRenameAction(DWORD action) {
    return action == FILE_ACTION_RENAMED_OLD_NAME ||
           action == FILE_ACTION_RENAMED_NEW_NAME;
}

bool IsModifyAction(DWORD action) {
    return action != FILE_ACTION_ADDED &&
           action != FILE_ACTION_REMOVED &&
           !IsRenameAction(action);
}

std::wstring ActionText(DWORD action) {
    switch (action) {
    case FILE_ACTION_ADDED:            return L"ADD";
    case FILE_ACTION_REMOVED:          return L"DEL";
    case FILE_ACTION_RENAMED_OLD_NAME: return L"REN-";
    case FILE_ACTION_RENAMED_NEW_NAME: return L"REN+";
    default:                           return L"MOD";
    }
}

std::vector<std::string> SnapshotLines(const Snapshot& snap) {
    std::vector<std::string> lines;
    if (!snap.contentCaptured || snap.content.empty()) return lines;

    std::string line;
    for (char ch : snap.content) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            lines.push_back(line);
            line.clear();
        } else {
            line += ch;
        }
    }

    if (!line.empty() || snap.content.back() != '\n')
        lines.push_back(line);
    return lines;
}

bool SnapshotContentEqual(const Snapshot& before, const Snapshot& after) {
    if (before.contentCaptured && after.contentCaptured)
        return before.content == after.content;

    return before.size == after.size &&
           CompareFileTime(&before.modified, &after.modified) == 0;
}

bool LooksLikeText(const Snapshot& snap) {
    if (!snap.contentCaptured) return false;
    if (snap.content.empty()) return true;

    int control = 0;
    for (unsigned char ch : snap.content) {
        if (ch == 0) return false;
        if (ch < 0x09 || (ch > 0x0D && ch < 0x20))
            ++control;
    }
    return control * 20 < static_cast<int>(snap.content.size());
}

void ComputeLineDelta(const Snapshot& before,
                      const Snapshot& after,
                      int* plus,
                      int* minus)
{
    *plus = 0;
    *minus = 0;

    if (!before.contentCaptured || !after.contentCaptured ||
        !LooksLikeText(before) || !LooksLikeText(after)) {
        *plus  = std::max(0, after.lines - before.lines);
        *minus = std::max(0, before.lines - after.lines);
        return;
    }

    std::map<std::string, int> beforeCounts;
    for (const std::string& line : SnapshotLines(before))
        ++beforeCounts[line];

    for (const std::string& line : SnapshotLines(after)) {
        auto it = beforeCounts.find(line);
        if (it != beforeCounts.end() && it->second > 0) {
            --it->second;
        } else {
            ++(*plus);
        }
    }

    for (const auto& item : beforeCounts)
        *minus += item.second;
}

void EraseExpired(std::map<std::wstring, TimePoint>& events, TimePoint now) {
    for (auto it = events.begin(); it != events.end(); ) {
        if (it->second <= now) it = events.erase(it);
        else ++it;
    }
}

bool IsRecent(std::map<std::wstring, TimePoint>& events,
              const std::wstring& rel,
              TimePoint now)
{
    auto it = events.find(rel);
    if (it == events.end()) return false;
    if (it->second <= now) {
        events.erase(it);
        return false;
    }
    return true;
}

void RefreshStoredSnapshot(const std::wstring& rel) {
    Snapshot after{};
    if (Detail::ReadFileSnapshot(JoinPath(g_watchDir, rel), &after))
        Detail::UpdateSnapshot(rel, after);
    else
        Detail::RemoveSnapshot(rel);
}

bool SuppressBurstModify(const std::wstring& rel, DWORD action) {
    if (!IsModifyAction(action)) return false;

    TimePoint now = Clock::now();
    EraseExpired(g_recentAdds, now);
    EraseExpired(g_recentMods, now);

    if (IsRecent(g_recentAdds, rel, now)) {
        Sleep(kSnapshotSettleMs);
        RefreshStoredSnapshot(rel);
        g_recentAdds[rel] = Clock::now() + std::chrono::milliseconds(kRecentAddSuppressMs);
        return true;
    }

    if (IsRecent(g_recentMods, rel, now)) {
        Sleep(kSnapshotSettleMs);
        RefreshStoredSnapshot(rel);
        g_recentMods[rel] = Clock::now() + std::chrono::milliseconds(kRecentModSuppressMs);
        return true;
    }

    return false;
}

void RememberEmittedEvent(const std::wstring& rel, DWORD action) {
    TimePoint now = Clock::now();
    EraseExpired(g_recentAdds, now);
    EraseExpired(g_recentMods, now);

    if (action == FILE_ACTION_ADDED) {
        g_recentAdds[rel] = now + std::chrono::milliseconds(kRecentAddSuppressMs);
        g_recentMods.erase(rel);
    } else if (IsModifyAction(action)) {
        g_recentMods[rel] = now + std::chrono::milliseconds(kRecentModSuppressMs);
    } else {
        g_recentAdds.erase(rel);
        g_recentMods.erase(rel);
    }
}

DWORD MergeAction(DWORD current, DWORD next) {
    if (current == 0) return next;
    if (current == FILE_ACTION_ADDED && IsModifyAction(next)) return FILE_ACTION_ADDED;
    if (IsModifyAction(current) && next == FILE_ACTION_ADDED) return FILE_ACTION_ADDED;
    if (next == FILE_ACTION_REMOVED) return FILE_ACTION_REMOVED;
    if (current == FILE_ACTION_REMOVED && next == FILE_ACTION_ADDED) return FILE_ACTION_ADDED;
    if (IsRenameAction(current) || IsRenameAction(next)) return next;
    return IsModifyAction(current) || IsModifyAction(next) ? FILE_ACTION_MODIFIED : next;
}

void ProcessFileEvent(const std::wstring& rel, DWORD action);

void ProcessRenamePair(const std::wstring& oldRel, const std::wstring& newRel) {
    bool ignoreOld = ShouldIgnorePath(oldRel);
    bool ignoreNew = ShouldIgnorePath(newRel);
    if (ignoreOld && ignoreNew) return;

    if (ignoreOld) {
        Snapshot existing{};
        DWORD finalAction = Detail::GetSnapshot(newRel, &existing)
            ? FILE_ACTION_MODIFIED
            : FILE_ACTION_ADDED;
        ProcessFileEvent(newRel, finalAction);
        return;
    }

    if (ignoreNew) {
        ProcessFileEvent(oldRel, FILE_ACTION_REMOVED);
        return;
    }

    Snapshot oldSnapshot{};
    bool hadOld = Detail::GetSnapshot(oldRel, &oldSnapshot);
    Detail::RemoveSnapshot(oldRel);
    if (hadOld) Detail::UpdateSnapshot(newRel, oldSnapshot);
    // A renamed folder carries its whole subtree: re-key the children's snapshots
    // so later edits inside the folder still match their stored state.
    if (hadOld && oldSnapshot.isDirectory)
        Detail::RenameSnapshotSubtree(oldRel, newRel);
    ProcessFileEvent(newRel, FILE_ACTION_RENAMED_NEW_NAME);
}

void ProcessNotifyBuffer(BYTE* buf) {
    std::map<std::wstring, DWORD> merged;
    std::wstring pendingRenameOld;

    BYTE* cursor = buf;
    while (true) {
        auto* info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(cursor);
        std::wstring rel(info->FileName, info->FileNameLength / sizeof(wchar_t));

        if (info->Action == FILE_ACTION_RENAMED_OLD_NAME) {
            pendingRenameOld = rel;
        } else if (info->Action == FILE_ACTION_RENAMED_NEW_NAME &&
                   !pendingRenameOld.empty()) {
            ProcessRenamePair(pendingRenameOld, rel);
            pendingRenameOld.clear();
        } else if (!ShouldIgnorePath(rel)) {
            merged[rel] = MergeAction(merged[rel], info->Action);
        }

        if (info->NextEntryOffset == 0) break;
        cursor += info->NextEntryOffset;
    }

    if (!pendingRenameOld.empty() && !ShouldIgnorePath(pendingRenameOld))
        merged[pendingRenameOld] = MergeAction(merged[pendingRenameOld],
                                               FILE_ACTION_RENAMED_OLD_NAME);

    for (const auto& item : merged)
        ProcessFileEvent(item.first, item.second);
}

void ProcessFileEvent(const std::wstring& rel, DWORD action) {
    if (ShouldIgnorePath(rel)) return;
    if (SuppressBurstModify(rel, action)) return;

    std::wstring fullPath = JoinPath(g_watchDir, rel);
    if (action == FILE_ACTION_ADDED || IsModifyAction(action))
        Sleep(kSnapshotSettleMs);

    Snapshot before{};
    bool hadBefore = Detail::GetSnapshot(rel, &before);

    Snapshot after{};
    bool hasAfter = Detail::ReadFileSnapshot(fullPath, &after);

    bool isDir = (hasAfter && after.isDirectory) || (hadBefore && before.isDirectory);

    // A directory's LAST_WRITE bumps whenever its children change. Those child
    // changes are already recorded as their own events, so a MODIFY on the folder
    // itself is noise - just keep its snapshot fresh and emit no block.
    if (isDir && IsModifyAction(action)) {
        if (hasAfter) Detail::UpdateSnapshot(rel, after);
        return;
    }

    // For FILE_ACTION_ADDED, always emit a block even if the snapshot read
    // fails (race: OS fires the notification before the file is fully flushed).
    // For other actions, skip if we have no information at all.
    if (!hasAfter && !hadBefore &&
        action != FILE_ACTION_ADDED &&
        action != FILE_ACTION_REMOVED &&
        action != FILE_ACTION_RENAMED_OLD_NAME) return;

    if (hasAfter && hadBefore && SnapshotContentEqual(before, after) &&
        !IsRenameAction(action)) {
        Detail::UpdateSnapshot(rel, after);
        return;
    }

    if (hasAfter) Detail::UpdateSnapshot(rel, after);
    else          Detail::RemoveSnapshot(rel);

    // Folders have no line content; their blocks always carry +0 -0.
    int plus = 0, minus = 0;
    if (!isDir) {
        if      (hasAfter && hadBefore) ComputeLineDelta(before, after, &plus, &minus);
        else if (hasAfter)              { plus  = after.lines;  }
        else if (hadBefore)             { minus = before.lines; }
    }

    unsigned long long id   = Detail::AllocEventId();
    std::wstring       ts   = CurrentTimestampText();
    std::wstring       type = ActionText(action);

    // Cross-layer call: notify the View to add a block.
    // Architectural note: ideally this would go through a registered callback,
    // but the direct call is acceptable at the current project scale.
    GitrisView::AddFileEventBlock(action, type, id, ts, rel, plus, minus, isDir);
    Detail::AppendEvent(id, ts, type, rel, plus, minus, isDir);
    RememberEmittedEvent(rel, action);
    if (g_notifyWindow) PostMessageW(g_notifyWindow, kGitrisEventMessage, 0, 0);
}

DWORD WINAPI WatchThreadProc(void*) {
    // 64 KB buffer - large enough to absorb burst events without overflow.
    static BYTE buf[65536];
    DWORD returned = 0;
    while (InterlockedCompareExchange(&g_running, TRUE, TRUE) == TRUE) {
        BOOL ok = ReadDirectoryChangesW(
            g_watchHandle, buf, sizeof(buf), TRUE,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
            &returned, nullptr, nullptr);

        if (!ok) {
            DWORD err = GetLastError();
            // ERROR_OPERATION_ABORTED: handle closed by StopWatcher - exit cleanly.
            // ERROR_INVALID_FUNCTION:  filesystem does not support notifications - permanent.
            if (err == ERROR_OPERATION_ABORTED || err == ERROR_INVALID_FUNCTION) break;
            // Transient errors (e.g. sharing violation): back off briefly and retry.
            if (InterlockedCompareExchange(&g_running, TRUE, TRUE) == FALSE) break;
            Sleep(100);
            continue;
        }

        if (returned == 0) {
            // Buffer overflow: the kernel discarded some events.
            // Continue immediately so we do not miss the next batch.
            continue;
        }

        ProcessNotifyBuffer(buf);
    }
    return 0;
}

} // namespace

void SetNotifyWindow(HWND hwnd)                       { g_notifyWindow = hwnd; }
void SetWatchDirectory(const std::wstring& directory) { g_watchDir = directory; }
const std::wstring& WatchDirectory()                  { return g_watchDir; }

bool StartWatcher() {
    g_watchHandle = CreateFileW(g_watchDir.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (g_watchHandle == INVALID_HANDLE_VALUE) {
        std::wstring msg = L"폴더를 열 수 없습니다:\n" + g_watchDir +
                           L"\n\n폴더가 삭제되었거나 접근할 수 없습니다.";
        MessageBoxW(nullptr, msg.c_str(), L"Gitris", MB_ICONERROR);
        return false;
    }
    if (!Detail::SetupStorage(g_watchDir)) {
        MessageBoxW(nullptr, L".gitris 저장 폴더를 만들 수 없습니다.", L"Gitris", MB_ICONERROR);
        CloseHandle(g_watchHandle); g_watchHandle = INVALID_HANDLE_VALUE;
        return false;
    }
    g_recentAdds.clear();
    g_recentMods.clear();
    Detail::LoadAllSnapshots(g_watchDir);
    InterlockedExchange(&g_running, TRUE);
    DWORD tid = 0;
    g_watchThread = CreateThread(nullptr, 0, WatchThreadProc, nullptr, 0, &tid);
    if (!g_watchThread) {
        MessageBoxW(nullptr, L"감시 스레드를 시작할 수 없습니다.", L"Gitris", MB_ICONERROR);
        CloseHandle(g_watchHandle); g_watchHandle = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
}

void StopWatcher() {
    InterlockedExchange(&g_running, FALSE);
    if (g_watchThread) CancelSynchronousIo(g_watchThread);
    if (g_watchHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_watchHandle);
        g_watchHandle = INVALID_HANDLE_VALUE;
    }
}

void JoinWatcher() {
    if (g_watchThread) {
        WaitForSingleObject(g_watchThread, 500);
        CloseHandle(g_watchThread);
        g_watchThread = nullptr;
    }
}

} // namespace GitrisCore
