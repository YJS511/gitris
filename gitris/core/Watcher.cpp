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

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

constexpr int kSnapshotSettleMs     = 90;
constexpr int kRecentAddSuppressMs  = 5000;
constexpr int kRecentModSuppressMs  = 1500;

struct WatchContext {
    std::wstring  directory;
    HANDLE        watchHandle = INVALID_HANDLE_VALUE;
    HANDLE        thread      = nullptr;
    volatile LONG running     = FALSE;
    Detail::StorageState storage;
    std::map<std::wstring, TimePoint> recentAdds;
    std::map<std::wstring, TimePoint> recentMods;
};

HWND         g_notifyWindow = nullptr;
std::wstring g_watchDir;
std::vector<WatchContext*> g_watchers;
SRWLOCK      g_stateLock = SRWLOCK_INIT;

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return ToLower(a) == ToLower(b);
}

HWND NotifyWindow() {
    AcquireSRWLockShared(&g_stateLock);
    HWND hwnd = g_notifyWindow;
    ReleaseSRWLockShared(&g_stateLock);
    return hwnd;
}

std::wstring ActiveWatchDirectory() {
    AcquireSRWLockShared(&g_stateLock);
    std::wstring dir = g_watchDir;
    ReleaseSRWLockShared(&g_stateLock);
    return dir;
}

bool IsActiveWatchDirectory(const std::wstring& directory) {
    return SamePath(directory, ActiveWatchDirectory());
}

WatchContext* FindWatcherLocked(const std::wstring& directory) {
    for (WatchContext* ctx : g_watchers)
        if (ctx && SamePath(ctx->directory, directory)) return ctx;
    return nullptr;
}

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

void RefreshStoredSnapshot(WatchContext* ctx, const std::wstring& rel) {
    Snapshot after{};
    if (Detail::ReadFileSnapshot(JoinPath(ctx->directory, rel), &after))
        Detail::UpdateSnapshot(ctx->directory, rel, after);
    else
        Detail::RemoveSnapshot(ctx->directory, rel);
}

bool SuppressBurstModify(WatchContext* ctx, const std::wstring& rel, DWORD action) {
    if (!IsModifyAction(action)) return false;

    TimePoint now = Clock::now();
    EraseExpired(ctx->recentAdds, now);
    EraseExpired(ctx->recentMods, now);

    if (IsRecent(ctx->recentAdds, rel, now)) {
        Sleep(kSnapshotSettleMs);
        RefreshStoredSnapshot(ctx, rel);
        ctx->recentAdds[rel] = Clock::now() + std::chrono::milliseconds(kRecentAddSuppressMs);
        return true;
    }

    if (IsRecent(ctx->recentMods, rel, now)) {
        Sleep(kSnapshotSettleMs);
        RefreshStoredSnapshot(ctx, rel);
        ctx->recentMods[rel] = Clock::now() + std::chrono::milliseconds(kRecentModSuppressMs);
        return true;
    }

    return false;
}

void RememberEmittedEvent(WatchContext* ctx, const std::wstring& rel, DWORD action) {
    TimePoint now = Clock::now();
    EraseExpired(ctx->recentAdds, now);
    EraseExpired(ctx->recentMods, now);

    if (action == FILE_ACTION_ADDED) {
        ctx->recentAdds[rel] = now + std::chrono::milliseconds(kRecentAddSuppressMs);
        ctx->recentMods.erase(rel);
    } else if (IsModifyAction(action)) {
        ctx->recentMods[rel] = now + std::chrono::milliseconds(kRecentModSuppressMs);
    } else {
        ctx->recentAdds.erase(rel);
        ctx->recentMods.erase(rel);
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

void ProcessFileEvent(WatchContext* ctx, const std::wstring& rel, DWORD action);

void ProcessRenamePair(WatchContext* ctx, const std::wstring& oldRel, const std::wstring& newRel) {
    bool ignoreOld = ShouldIgnorePath(oldRel);
    bool ignoreNew = ShouldIgnorePath(newRel);
    if (ignoreOld && ignoreNew) return;

    if (ignoreOld) {
        Snapshot existing{};
        DWORD finalAction = Detail::GetSnapshot(ctx->directory, newRel, &existing)
            ? FILE_ACTION_MODIFIED
            : FILE_ACTION_ADDED;
        ProcessFileEvent(ctx, newRel, finalAction);
        return;
    }

    if (ignoreNew) {
        ProcessFileEvent(ctx, oldRel, FILE_ACTION_REMOVED);
        return;
    }

    Snapshot oldSnapshot{};
    bool hadOld = Detail::GetSnapshot(ctx->directory, oldRel, &oldSnapshot);
    Detail::RemoveSnapshot(ctx->directory, oldRel);
    if (hadOld) Detail::UpdateSnapshot(ctx->directory, newRel, oldSnapshot);
    // A renamed folder carries its whole subtree: re-key the children's snapshots
    // so later edits inside the folder still match their stored state.
    if (hadOld && oldSnapshot.isDirectory)
        Detail::RenameSnapshotSubtree(ctx->directory, oldRel, newRel);
    ProcessFileEvent(ctx, newRel, FILE_ACTION_RENAMED_NEW_NAME);
}

void ProcessNotifyBuffer(WatchContext* ctx, BYTE* buf) {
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
            ProcessRenamePair(ctx, pendingRenameOld, rel);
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
        ProcessFileEvent(ctx, item.first, item.second);
}

void ProcessFileEvent(WatchContext* ctx, const std::wstring& rel, DWORD action) {
    if (ShouldIgnorePath(rel)) return;
    if (SuppressBurstModify(ctx, rel, action)) return;

    std::wstring fullPath = JoinPath(ctx->directory, rel);
    if (action == FILE_ACTION_ADDED || IsModifyAction(action))
        Sleep(kSnapshotSettleMs);

    Snapshot before{};
    bool hadBefore = Detail::GetSnapshot(ctx->directory, rel, &before);

    Snapshot after{};
    bool hasAfter = Detail::ReadFileSnapshot(fullPath, &after);

    bool isDir = (hasAfter && after.isDirectory) || (hadBefore && before.isDirectory);

    // A directory's LAST_WRITE bumps whenever its children change. Those child
    // changes are already recorded as their own events, so a MODIFY on the folder
    // itself is noise - just keep its snapshot fresh and emit no block.
    if (isDir && IsModifyAction(action)) {
        if (hasAfter) Detail::UpdateSnapshot(ctx->directory, rel, after);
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
        Detail::UpdateSnapshot(ctx->directory, rel, after);
        return;
    }

    if (hasAfter) Detail::UpdateSnapshot(ctx->directory, rel, after);
    else          Detail::RemoveSnapshot(ctx->directory, rel);

    // Folders have no line content; their blocks always carry +0 -0.
    int plus = 0, minus = 0;
    if (!isDir) {
        if      (hasAfter && hadBefore) ComputeLineDelta(before, after, &plus, &minus);
        else if (hasAfter)              { plus  = after.lines;  }
        else if (hadBefore)             { minus = before.lines; }
    }

    unsigned long long id   = Detail::AllocEventId(&ctx->storage);
    std::wstring       ts   = CurrentTimestampText();
    std::wstring       type = ActionText(action);

    Detail::AppendEvent(ctx->storage, id, ts, type, rel, plus, minus, isDir);
    RememberEmittedEvent(ctx, rel, action);

    if (IsActiveWatchDirectory(ctx->directory)) {
        // Cross-layer call: notify the View to add a block for the visible folder only.
        // Architectural note: ideally this would go through a registered callback,
        // but the direct call is acceptable at the current project scale.
        GitrisView::AddFileEventBlock(action, type, id, ts, rel, plus, minus, isDir);
        if (HWND notify = NotifyWindow())
            PostMessageW(notify, kGitrisEventMessage, 0, 0);
    }
}

DWORD WINAPI WatchThreadProc(void* param) {
    auto* ctx = static_cast<WatchContext*>(param);
    // 64 KB buffer - large enough to absorb burst events without overflow.
    BYTE buf[65536];
    DWORD returned = 0;
    while (InterlockedCompareExchange(&ctx->running, TRUE, TRUE) == TRUE) {
        BOOL ok = ReadDirectoryChangesW(
            ctx->watchHandle, buf, sizeof(buf), TRUE,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
            &returned, nullptr, nullptr);

        if (!ok) {
            DWORD err = GetLastError();
            // ERROR_OPERATION_ABORTED: handle closed by StopWatcher - exit cleanly.
            // ERROR_INVALID_FUNCTION:  filesystem does not support notifications - permanent.
            if (err == ERROR_OPERATION_ABORTED || err == ERROR_INVALID_FUNCTION) break;
            // Transient errors (e.g. sharing violation): back off briefly and retry.
            if (InterlockedCompareExchange(&ctx->running, TRUE, TRUE) == FALSE) break;
            Sleep(100);
            continue;
        }

        if (returned == 0) {
            // Buffer overflow: the kernel discarded some events.
            // Continue immediately so we do not miss the next batch.
            continue;
        }

        ProcessNotifyBuffer(ctx, buf);
    }
    return 0;
}

} // namespace

bool StartWatcherForDirectory(const std::wstring& directory) {
    if (directory.empty()) return false;

    AcquireSRWLockShared(&g_stateLock);
    bool alreadyRunning = FindWatcherLocked(directory) != nullptr;
    ReleaseSRWLockShared(&g_stateLock);
    if (alreadyRunning) return true;

    auto* ctx = new WatchContext;
    ctx->directory = directory;
    ctx->watchHandle = CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (ctx->watchHandle == INVALID_HANDLE_VALUE) {
        std::wstring msg = L"폴더를 열 수 없습니다:\n" + directory +
                           L"\n\n폴더가 삭제되었거나 접근할 수 없습니다.";
        MessageBoxW(nullptr, msg.c_str(), L"Gitris", MB_ICONERROR);
        delete ctx;
        return false;
    }
    if (!Detail::SetupStorage(directory, &ctx->storage)) {
        MessageBoxW(nullptr, L".gitris 저장 폴더를 만들 수 없습니다.", L"Gitris", MB_ICONERROR);
        CloseHandle(ctx->watchHandle);
        delete ctx;
        return false;
    }
    ctx->recentAdds.clear();
    ctx->recentMods.clear();
    Detail::LoadAllSnapshots(directory);
    InterlockedExchange(&ctx->running, TRUE);
    DWORD tid = 0;
    ctx->thread = CreateThread(nullptr, 0, WatchThreadProc, ctx, 0, &tid);
    if (!ctx->thread) {
        MessageBoxW(nullptr, L"감시 스레드를 시작할 수 없습니다.", L"Gitris", MB_ICONERROR);
        InterlockedExchange(&ctx->running, FALSE);
        CloseHandle(ctx->watchHandle);
        Detail::ClearSnapshots(directory);
        delete ctx;
        return false;
    }

    AcquireSRWLockExclusive(&g_stateLock);
    if (FindWatcherLocked(directory)) {
        ReleaseSRWLockExclusive(&g_stateLock);
        InterlockedExchange(&ctx->running, FALSE);
        CancelSynchronousIo(ctx->thread);
        CloseHandle(ctx->watchHandle);
        WaitForSingleObject(ctx->thread, INFINITE);
        CloseHandle(ctx->thread);
        delete ctx;
        return true;
    }
    g_watchers.push_back(ctx);
    ReleaseSRWLockExclusive(&g_stateLock);
    return true;
}

void SetNotifyWindow(HWND hwnd) {
    AcquireSRWLockExclusive(&g_stateLock);
    g_notifyWindow = hwnd;
    ReleaseSRWLockExclusive(&g_stateLock);
}

void SetWatchDirectory(const std::wstring& directory) {
    AcquireSRWLockExclusive(&g_stateLock);
    g_watchDir = directory;
    ReleaseSRWLockExclusive(&g_stateLock);
}

std::wstring WatchDirectory() {
    return ActiveWatchDirectory();
}

bool StartWatcher() {
    bool anyStarted = false;
    bool activeStarted = false;
    std::wstring active = WatchDirectory();

    for (const std::wstring& directory : ProjectList()) {
        if (StartWatcherForDirectory(directory)) {
            anyStarted = true;
            if (!active.empty() && SamePath(directory, active))
                activeStarted = true;
        }
    }

    return active.empty() ? anyStarted : activeStarted;
}

void StopWatcher() {
    AcquireSRWLockShared(&g_stateLock);
    for (WatchContext* ctx : g_watchers) {
        if (!ctx) continue;
        InterlockedExchange(&ctx->running, FALSE);
        if (ctx->thread) CancelSynchronousIo(ctx->thread);
        if (ctx->watchHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(ctx->watchHandle);
            ctx->watchHandle = INVALID_HANDLE_VALUE;
        }
    }
    ReleaseSRWLockShared(&g_stateLock);
}

void JoinWatcher() {
    std::vector<WatchContext*> watchers;
    AcquireSRWLockExclusive(&g_stateLock);
    watchers.swap(g_watchers);
    ReleaseSRWLockExclusive(&g_stateLock);

    for (WatchContext* ctx : watchers) {
        if (!ctx) continue;
        if (ctx->thread) {
            WaitForSingleObject(ctx->thread, INFINITE);
            CloseHandle(ctx->thread);
        }
        if (ctx->watchHandle != INVALID_HANDLE_VALUE)
            CloseHandle(ctx->watchHandle);
        Detail::ClearSnapshots(ctx->directory);
        delete ctx;
    }
}

} // namespace GitrisCore
