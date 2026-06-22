#pragma once

#define NOMINMAX
#include <windows.h>

#include <string>

namespace GitrisView {

// Header button identifiers returned by HitTestHeader.
enum class HeaderButton { None, Settings, Close };

void Initialize();
void Shutdown();

// Board pixel dimensions (includes the header bar height).
int BoardWidth();
int BoardHeight();
int HeaderHeight();

void ApplyWindowRegion(HWND hwnd);
void ResizeBoard(HWND hwnd, int columnDelta, int rowDelta);
void ResetBoardSize(HWND hwnd);

// Update the hovered button state; only repaints the header when it changes.
void         SetHoverPoint(HWND hwnd, int x, int y);
HeaderButton HitTestHeader(int x, int y);

// Open the info or settings panel window.
void ShowInfoPanel(HWND owner);
void ShowSettingsPanel(HWND owner);

void DrawScene(HWND hwnd, HDC dc);
bool ShowBlockDetail(HWND hwnd, int mouseX, int mouseY);
void ShowSettingsMenu(HWND hwnd, int x, int y);

// Clear all blocks from the board (called when switching projects).
void ClearBlocks();

void AddFileEventBlock(
    DWORD action,
    const std::wstring& actionText,
    unsigned long long eventId,
    const std::wstring& timestamp,
    const std::wstring& relativePath,
    int plus,
    int minus,
    const std::wstring& snapshotRelative);

} // namespace GitrisView
