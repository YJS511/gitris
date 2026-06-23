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
void RemoveWindowSelectionBorder(HWND hwnd);
void ResetBoardSize(HWND hwnd);

// Recompute the board's columns/rows from a pixel client size (user resized the
// window with the mouse) and re-apply the rounded region.
void FitBoardToClient(HWND hwnd, int clientWidth, int clientHeight);

// Snap a desired window pixel size to the nearest whole-cell board size.
void SnapWindowSize(int width, int height, int* outWidth, int* outHeight);

// Report the min/max window size (in pixels) the board allows.
void GetBoardSizeLimits(POINT* minTrack, POINT* maxTrack);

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
    bool isDirectory);

} // namespace GitrisView
