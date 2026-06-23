#define NOMINMAX
#include "GitrisView.h"
#include "GitrisCore.h"
#include "view/Board.h"
#include "view/Renderer.h"
#include "view/SettingsPanel.h"
#include "view/BlockDetailPanel.h"
#include <algorithm>
#include <windowsx.h>

// GitrisView.cpp - public API coordinator.
// Implementation lives in the view/ sub-modules:
//   view/Board.cpp            - block data, scroll logic, layout math
//   view/Renderer.cpp         - GDI drawing, BMP tiles, hover state
//   view/SettingsPanel.cpp    - Settings panel window (폴더/테마/로그/정보 탭)
//   view/BlockDetailPanel.cpp - block click detail window

namespace GitrisView {

// -- Right-click menu command IDs (local to this coordinator) -----------------
constexpr UINT ID_MENU_PROGRAM_INFO    = 1001;
constexpr UINT ID_MENU_OPEN_STORAGE   = 1002;
constexpr UINT ID_MENU_RESET_BOARD    = 1004;
constexpr UINT ID_MENU_THEME_BLOCKS   = 1005;
constexpr UINT ID_MENU_THEME_MONSTERBALL = 1006;
constexpr UINT ID_MENU_THEME_ANCIENT  = 1007;
constexpr UINT ID_MENU_THEME_RPG      = 1008;

namespace {

constexpr DWORD kDwmwaBorderColor = 34;
constexpr COLORREF kDwmColorNone = 0xFFFFFFFE;

using DwmSetWindowAttributeFn = HRESULT (WINAPI*)(HWND, DWORD, LPCVOID, DWORD);

DwmSetWindowAttributeFn GetDwmSetWindowAttribute() {
    static HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    static DwmSetWindowAttributeFn setAttr = dwm
        ? reinterpret_cast<DwmSetWindowAttributeFn>(
              GetProcAddress(dwm, "DwmSetWindowAttribute"))
        : nullptr;
    return setAttr;
}

} // namespace

// -- Lifecycle -----------------------------------------------------------------

void Initialize() {
    Detail::BoardInit();
    Detail::RendererInit();
}

void Shutdown() {
    Detail::RendererShutdown();
    Detail::BoardShutdown();
}

// -- Board dimensions ----------------------------------------------------------

int BoardWidth()   { return Detail::BoardWidth();  }
int BoardHeight()  { return Detail::BoardHeight(); }
int HeaderHeight() { return kHeaderHeight; }

// -- Window helpers ------------------------------------------------------------

void ApplyWindowRegion(HWND hwnd) {
    HRGN rgn = CreateRoundRectRgn(0, 0, BoardWidth() + 1, BoardHeight() + 1, 14, 14);
    if (rgn && SetWindowRgn(hwnd, rgn, TRUE) == 0) DeleteObject(rgn);
    RemoveWindowSelectionBorder(hwnd);
}

void RemoveWindowSelectionBorder(HWND hwnd) {
    auto setAttr = GetDwmSetWindowAttribute();
    if (setAttr) {
        COLORREF borderColor = kDwmColorNone;
        setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));
    }
}

void FitBoardToClient(HWND hwnd, int clientWidth, int clientHeight) {
    int nc = std::clamp(clientWidth / kCell,                     kMinColumns, kMaxColumns);
    int nr = std::clamp((clientHeight - kHeaderHeight) / kCell,  kMinRows,    kMaxRows);
    if (nc != Detail::GetColumns() || nr != Detail::GetRows()) {
        Detail::BoardResize(nc, nr); // atomically updates columns, rows, and reflows
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    ApplyWindowRegion(hwnd);
}

void SnapWindowSize(int width, int height, int* outWidth, int* outHeight) {
    int nc = std::clamp((width + kCell / 2) / kCell,                      kMinColumns, kMaxColumns);
    int nr = std::clamp((height - kHeaderHeight + kCell / 2) / kCell,     kMinRows,    kMaxRows);
    if (outWidth)  *outWidth  = nc * kCell;
    if (outHeight) *outHeight = kHeaderHeight + nr * kCell;
}

void GetBoardSizeLimits(POINT* minTrack, POINT* maxTrack) {
    if (minTrack) { minTrack->x = kMinColumns * kCell; minTrack->y = kHeaderHeight + kMinRows * kCell; }
    if (maxTrack) { maxTrack->x = kMaxColumns * kCell; maxTrack->y = kHeaderHeight + kMaxRows * kCell; }
}

void ResetBoardSize(HWND hwnd) {
    Detail::BoardResize(kDefaultColumns, kDefaultRows);
    SetWindowPos(hwnd, nullptr, 0, 0, BoardWidth(), BoardHeight(),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    ApplyWindowRegion(hwnd);
    InvalidateRect(hwnd, nullptr, TRUE);
}

// -- Header hit-testing and hover ----------------------------------------------

HeaderButton HitTestHeader(int x, int y) { return Detail::HitTestHeader(x, y); }
void         SetHoverPoint(HWND hwnd, int x, int y) { Detail::SetHoverPoint(hwnd, x, y); }

// -- Panel launchers -----------------------------------------------------------

void ShowInfoPanel(HWND owner)     { Detail::ShowSettingsPanelOnInfo(owner); }
void ShowSettingsPanel(HWND owner) { Detail::ShowSettingsPanel(owner);       }

// -- Drawing -------------------------------------------------------------------

void DrawScene(HWND hwnd, HDC dc) { Detail::DrawScene(hwnd, dc); }

// -- Interaction ---------------------------------------------------------------

bool ShowBlockDetail(HWND hwnd, int mouseX, int mouseY) {
    Block block{};
    if (!Detail::TryGetBlockAt(mouseX, mouseY, &block)) return false;
    Detail::ShowBlockDetailPanel(hwnd, block);
    return true;
}

void ShowSettingsMenu(HWND hwnd, int x, int y) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, ID_MENU_PROGRAM_INFO,  L"프로그램 정보");
    AppendMenuW(menu, MF_STRING, ID_MENU_OPEN_STORAGE,  L".gitris 폴더 열기");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU themeMenu = CreatePopupMenu();
    if (themeMenu) {
        Detail::ThemeKind theme = Detail::CurrentTheme();
        AppendMenuW(themeMenu,
                    MF_STRING | (theme == Detail::ThemeKind::Blocks ? MF_CHECKED : MF_UNCHECKED),
                    ID_MENU_THEME_BLOCKS, L"블럭");
        AppendMenuW(themeMenu,
                    MF_STRING | (theme == Detail::ThemeKind::MonsterBall ? MF_CHECKED : MF_UNCHECKED),
                    ID_MENU_THEME_MONSTERBALL, L"몬스터볼");
        AppendMenuW(themeMenu,
                    MF_STRING | (theme == Detail::ThemeKind::Ancient ? MF_CHECKED : MF_UNCHECKED),
                    ID_MENU_THEME_ANCIENT, L"고대 생물");
        AppendMenuW(themeMenu,
                    MF_STRING | (theme == Detail::ThemeKind::Rpg ? MF_CHECKED : MF_UNCHECKED),
                    ID_MENU_THEME_RPG, L"RPG 아이템");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(themeMenu), L"테마");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }

    AppendMenuW(menu, MF_STRING, ID_MENU_RESET_BOARD, L"보드 크기 초기화");

    POINT pt{x, y};
    ClientToScreen(hwnd, &pt);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                              pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);

    if      (cmd == ID_MENU_PROGRAM_INFO)   Detail::ShowSettingsPanelOnInfo(hwnd);
    else if (cmd == ID_MENU_OPEN_STORAGE)   Detail::OpenStorageFolder(hwnd);
    else if (cmd == ID_MENU_THEME_BLOCKS)   Detail::SetTheme(hwnd, Detail::ThemeKind::Blocks);
    else if (cmd == ID_MENU_THEME_MONSTERBALL) Detail::SetTheme(hwnd, Detail::ThemeKind::MonsterBall);
    else if (cmd == ID_MENU_THEME_ANCIENT)  Detail::SetTheme(hwnd, Detail::ThemeKind::Ancient);
    else if (cmd == ID_MENU_THEME_RPG)      Detail::SetTheme(hwnd, Detail::ThemeKind::Rpg);
    else if (cmd == ID_MENU_RESET_BOARD)    ResetBoardSize(hwnd);
}

// -- Block management ----------------------------------------------------------

void ClearBlocks() { Detail::BoardClear(); }

void AddFileEventBlock(
    DWORD action,
    const std::wstring& actionText,
    unsigned long long  eventId,
    const std::wstring& timestamp,
    const std::wstring& relativePath,
    int plus, int minus,
    bool isDirectory)
{
    Block b;
    b.color       = Detail::ColorForChange(action, plus, minus);
    b.label       = actionText;
    b.kind        = Detail::TileKindForChange(action, plus, minus);
    b.eventId     = eventId;
    b.timestamp   = timestamp;
    b.path        = relativePath;
    b.plus        = plus;
    b.minus       = minus;
    b.isDirectory = isDirectory;

    Detail::BoardAddBlock(b);
}

} // namespace GitrisView
