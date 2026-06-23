#define NOMINMAX
#include "Snapshot.h"
#include "PathUtils.h"
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GitrisCore {
namespace {

// In-memory per-file snapshot maps, separated by watched root so simultaneous
// watchers do not collide on the same relative path.
std::map<std::wstring, std::map<std::wstring, Snapshot>> g_snapshotsByRoot;
SRWLOCK g_snapshotLock = SRWLOCK_INIT;

void ScanDir(const std::wstring& watchDir,
             const std::wstring& relDir,
             std::map<std::wstring, Snapshot>* snapshots) {
    std::wstring absDir  = relDir.empty() ? watchDir : JoinPath(watchDir, relDir);
    std::wstring pattern = JoinPath(absDir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring rel = relDir.empty() ? fd.cFileName : JoinPath(relDir, fd.cFileName);
        if (ShouldIgnorePath(rel)) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // Track folders too, so their later deletion/rename can be detected.
            Snapshot dirSnap{};
            dirSnap.isDirectory = true;
            dirSnap.modified    = fd.ftLastWriteTime;
            (*snapshots)[rel]   = dirSnap;
            ScanDir(watchDir, rel, snapshots);
            continue;
        }
        Snapshot snap{};
        if (Detail::ReadFileSnapshot(JoinPath(watchDir, rel), &snap))
            (*snapshots)[rel] = snap;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

} // namespace

namespace Detail {

bool ReadFileSnapshot(const std::wstring& fullPath, Snapshot* out) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(fullPath.c_str(), GetFileExInfoStandard, &data)) return false;

    // Directories are valid items: capture their presence (no content/line data)
    // so create / delete / rename events can be raised for folders too.
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        out->size            = 0;
        out->lines           = 0;
        out->modified        = data.ftLastWriteTime;
        out->contentCaptured = false;
        out->isDirectory     = true;
        out->content.clear();
        return true;
    }

    LARGE_INTEGER fs{};
    fs.HighPart    = static_cast<LONG>(data.nFileSizeHigh);
    fs.LowPart     = data.nFileSizeLow;
    out->size      = static_cast<ULONGLONG>(fs.QuadPart);
    out->modified  = data.ftLastWriteTime;
    out->lines     = 0;
    out->contentCaptured = false;
    out->isDirectory     = false;
    out->content.clear();

    HANDLE f = CreateFileW(fullPath.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return true;

    LARGE_INTEGER exact{};
    if (!GetFileSizeEx(f, &exact)) { CloseHandle(f); return true; }
    if (exact.QuadPart == 0)      { out->contentCaptured = true; CloseHandle(f); return true; }
    if (exact.QuadPart > 2 * 1024 * 1024) { CloseHandle(f); return true; }

    std::vector<char> bytes(static_cast<size_t>(exact.QuadPart));
    DWORD read = 0;
    if (ReadFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) && read > 0) {
        bytes.resize(read);
        out->content         = bytes;
        out->contentCaptured = true;
        int lines = 1;
        for (DWORD i = 0; i < read; ++i) if (bytes[i] == '\n') ++lines;
        out->lines = lines;
    }
    CloseHandle(f);
    return true;
}

void LoadAllSnapshots(const std::wstring& watchDir) {
    std::map<std::wstring, Snapshot> snapshots;
    ScanDir(watchDir, L"", &snapshots);

    AcquireSRWLockExclusive(&g_snapshotLock);
    g_snapshotsByRoot[watchDir] = std::move(snapshots);
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

bool GetSnapshot(const std::wstring& watchDir, const std::wstring& rel, Snapshot* out) {
    AcquireSRWLockShared(&g_snapshotLock);
    auto root = g_snapshotsByRoot.find(watchDir);
    if (root == g_snapshotsByRoot.end()) {
        ReleaseSRWLockShared(&g_snapshotLock);
        return false;
    }
    auto it = root->second.find(rel);
    if (it == root->second.end()) {
        ReleaseSRWLockShared(&g_snapshotLock);
        return false;
    }
    *out = it->second;
    ReleaseSRWLockShared(&g_snapshotLock);
    return true;
}

void UpdateSnapshot(const std::wstring& watchDir, const std::wstring& rel, const Snapshot& snap) {
    AcquireSRWLockExclusive(&g_snapshotLock);
    g_snapshotsByRoot[watchDir][rel] = snap;
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

void RemoveSnapshot(const std::wstring& watchDir, const std::wstring& rel) {
    AcquireSRWLockExclusive(&g_snapshotLock);
    auto root = g_snapshotsByRoot.find(watchDir);
    if (root != g_snapshotsByRoot.end()) root->second.erase(rel);
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

void RenameSnapshotSubtree(const std::wstring& watchDir,
                           const std::wstring& oldDir,
                           const std::wstring& newDir) {
    std::wstring oldPrefix = oldDir + L"\\";
    std::vector<std::pair<std::wstring, Snapshot>> moved;
    AcquireSRWLockExclusive(&g_snapshotLock);
    auto root = g_snapshotsByRoot.find(watchDir);
    if (root == g_snapshotsByRoot.end()) {
        ReleaseSRWLockExclusive(&g_snapshotLock);
        return;
    }
    auto& snapshots = root->second;
    for (auto it = snapshots.begin(); it != snapshots.end(); ) {
        if (it->first.rfind(oldPrefix, 0) == 0) {
            std::wstring suffix = it->first.substr(oldPrefix.size());
            moved.emplace_back(newDir + L"\\" + suffix, it->second);
            it = snapshots.erase(it);
        } else {
            ++it;
        }
    }
    for (auto& m : moved) snapshots[m.first] = std::move(m.second);
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

void ClearSnapshots(const std::wstring& watchDir) {
    AcquireSRWLockExclusive(&g_snapshotLock);
    g_snapshotsByRoot.erase(watchDir);
    ReleaseSRWLockExclusive(&g_snapshotLock);
}

} // namespace Detail
} // namespace GitrisCore
