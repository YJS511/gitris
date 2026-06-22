#pragma once
#define NOMINMAX
#include <windows.h>
#include <string>

// Pure utility functions shared across all core/ modules.
// No mutable state - safe to call from any thread without locks.

namespace GitrisCore {

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);
std::wstring ParentDirectory(const std::wstring& path);
std::wstring ExecutableDirectory();
std::wstring FormatEventId(unsigned long long id);
bool         FileExists(const std::wstring& path);
bool         DirectoryExists(const std::wstring& path);
bool         EnsureDirectory(const std::wstring& path);

std::string  WideToUtf8(const std::wstring& value);
std::wstring Utf8ToWide(const std::string& value);
std::wstring ToLower(std::wstring value);

// Used by Storage to build JSON log lines.
std::string  JsonEscape(const std::wstring& value);
// Used by Storage to build snapshot filenames.
std::wstring SanitizeSnapshotName(const std::wstring& rel);
// Used by Watcher to stamp events with local time.
std::wstring CurrentTimestampText();

// Returns true for paths that should be ignored by both the watcher and snapshot scanner.
bool ShouldIgnorePath(const std::wstring& rel);

} // namespace GitrisCore
