#pragma once
#define NOMINMAX
#include <windows.h>
#include "Board.h"
#include "../GitrisView.h"

// Renderer: owns GDI assets (tiles, font) and all drawing logic.

namespace GitrisView::Detail {

enum class ThemeKind { Blocks = 0, MonsterBall = 1, Ancient = 2, Rpg = 3 };

void RendererInit();
void RendererShutdown();

void DrawScene(HWND hwnd, HDC dc);
void DrawHeader(HDC dc, int boardWidth);

HeaderButton HitTestHeader(int x, int y);
void         SetHoverPoint(HWND hwnd, int x, int y);

bool IsAlwaysOnTop();
void SetAlwaysOnTopFlag(HWND hwnd, bool enabled);
void OpenStorageFolder(HWND hwnd);

ThemeKind CurrentTheme();
const wchar_t* ThemeDisplayName(ThemeKind theme);
void SetTheme(HWND hwnd, ThemeKind theme);

// Draw a theme option row (preview tiles + name) for the settings theme tab.
// Used from the owner-drawn theme buttons (WM_DRAWITEM).
void DrawThemeOption(HDC dc, const RECT& area, ThemeKind theme,
                     const wchar_t* name, bool selected);

} // namespace GitrisView::Detail
