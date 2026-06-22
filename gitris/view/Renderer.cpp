#define NOMINMAX
#include "Renderer.h"
#include "../GitrisCore.h"
#include <shellapi.h>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "Msimg32.lib")

namespace GitrisView {
namespace {

HBITMAP      g_tiles[static_cast<int>(TileKind::Count)] = {};
HBITMAP      g_backgroundTile = nullptr;
int          g_backgroundWidth = 0;
int          g_backgroundHeight = 0;
HFONT        g_headerFont    = nullptr;
HFONT        g_gearFont      = nullptr;
HFONT        g_themeFont     = nullptr;
HeaderButton g_hoveredButton = HeaderButton::None;
bool         g_alwaysOnTop   = false;
Detail::ThemeKind g_theme    = Detail::ThemeKind::Blocks;

const wchar_t* TileFileName(TileKind kind) {
    switch (kind) {
    case TileKind::Add:    return L"add.bmp";
    case TileKind::Delete: return L"delete.bmp";
    case TileKind::Rename: return L"rename.bmp";
    case TileKind::Mixed:  return L"mixed.bmp";
    case TileKind::Modify:
    default:               return L"modify.bmp";
    }
}

HBITMAP LoadBitmapAsset(const std::wstring& relative, int width, int height) {
    std::wstring dir = GitrisCore::ExecutableDirectory();
    std::vector<std::wstring> candidates = {
        relative,
        GitrisCore::JoinPath(dir, relative),
        GitrisCore::JoinPath(GitrisCore::ParentDirectory(dir), relative),
        GitrisCore::JoinPath(GitrisCore::ParentDirectory(GitrisCore::ParentDirectory(dir)), relative),
    };
    for (const auto& c : candidates) {
        if (!GitrisCore::FileExists(c)) continue;
        HBITMAP bmp = reinterpret_cast<HBITMAP>(
            LoadImageW(nullptr, c.c_str(), IMAGE_BITMAP, width, height, LR_LOADFROMFILE));
        if (bmp) return bmp;
    }
    return nullptr;
}

std::wstring ThemeFilePath() {
    return GitrisCore::JoinPath(GitrisCore::ExecutableDirectory(), L"gitris_theme.txt");
}

Detail::ThemeKind ThemeFromText(const std::string& text) {
    if (text.find("rpg") != std::string::npos ||
        text.find("RPG") != std::string::npos ||
        text.find("Rpg") != std::string::npos)
        return Detail::ThemeKind::Rpg;
    if (text.find("ancient") != std::string::npos ||
        text.find("Ancient") != std::string::npos)
        return Detail::ThemeKind::Ancient;
    if (text.find("monsterball") != std::string::npos ||
        text.find("MonsterBall") != std::string::npos)
        return Detail::ThemeKind::MonsterBall;
    return Detail::ThemeKind::Blocks;
}

void LoadThemeSelection() {
    HANDLE file = CreateFileW(ThemeFilePath().c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;

    char buf[32]{};
    DWORD read = 0;
    if (ReadFile(file, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
        buf[read] = '\0';
        g_theme = ThemeFromText(std::string(buf));
    }
    CloseHandle(file);
}

void SaveThemeSelection() {
    HANDLE file = CreateFileW(ThemeFilePath().c_str(), GENERIC_WRITE, 0,
                              nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;

    const char* text = "blocks\r\n";
    if (g_theme == Detail::ThemeKind::MonsterBall) text = "monsterball\r\n";
    if (g_theme == Detail::ThemeKind::Ancient)     text = "ancient\r\n";
    if (g_theme == Detail::ThemeKind::Rpg)         text = "rpg\r\n";
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(strlen(text)), &written, nullptr);
    CloseHandle(file);
}

void ReleaseTiles() {
    for (int k = 0; k < static_cast<int>(TileKind::Count); ++k) {
        if (g_tiles[k]) {
            DeleteObject(g_tiles[k]);
            g_tiles[k] = nullptr;
        }
    }
}

void ReleaseBackgroundTile() {
    if (g_backgroundTile) {
        DeleteObject(g_backgroundTile);
        g_backgroundTile = nullptr;
    }
    g_backgroundWidth = 0;
    g_backgroundHeight = 0;
}

std::wstring ThemeDirectory(Detail::ThemeKind theme) {
    if (theme == Detail::ThemeKind::MonsterBall)
        return GitrisCore::JoinPath(
            GitrisCore::JoinPath(L"assets", L"themes"),
            L"monsterball");
    if (theme == Detail::ThemeKind::Ancient)
        return GitrisCore::JoinPath(
            GitrisCore::JoinPath(L"assets", L"themes"),
            L"ancient");
    if (theme == Detail::ThemeKind::Rpg)
        return GitrisCore::JoinPath(
            GitrisCore::JoinPath(L"assets", L"themes"),
            L"rpg");
    return GitrisCore::JoinPath(
        GitrisCore::JoinPath(L"assets", L"themes"),
        L"blocks");
}

std::wstring ThemeBlocksDirectory(Detail::ThemeKind theme) {
    return GitrisCore::JoinPath(ThemeDirectory(theme), L"blocks");
}

void LoadTilesForTheme() {
    ReleaseTiles();
    for (int k = 0; k < static_cast<int>(TileKind::Count); ++k) {
        std::wstring themeRel = GitrisCore::JoinPath(
            ThemeBlocksDirectory(g_theme),
            TileFileName(static_cast<TileKind>(k)));
        g_tiles[k] = LoadBitmapAsset(themeRel, kTileSize, kTileSize);
    }
}

void LoadBackgroundForTheme() {
    ReleaseBackgroundTile();
    std::wstring rel = GitrisCore::JoinPath(ThemeDirectory(g_theme), L"background.bmp");
    g_backgroundTile = LoadBitmapAsset(rel, 0, 0);
    if (g_backgroundTile) {
        BITMAP bitmap{};
        if (GetObjectW(g_backgroundTile, sizeof(bitmap), &bitmap) != 0) {
            g_backgroundWidth = bitmap.bmWidth;
            g_backgroundHeight = bitmap.bmHeight;
        }
    }
}

} // namespace

namespace Detail {

void RendererInit() {
    LoadThemeSelection();

    g_headerFont = CreateFontW(
        13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_gearFont = CreateFontW(
        10, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_themeFont = CreateFontW(
        16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    LoadTilesForTheme();
    LoadBackgroundForTheme();
}

void RendererShutdown() {
    ReleaseTiles();
    ReleaseBackgroundTile();
    if (g_headerFont) { DeleteObject(g_headerFont); g_headerFont = nullptr; }
    if (g_gearFont)   { DeleteObject(g_gearFont);   g_gearFont   = nullptr; }
    if (g_themeFont)  { DeleteObject(g_themeFont);  g_themeFont  = nullptr; }
}

void DrawHeader(HDC dc, int boardWidth) {
    HBRUSH bgBrush = CreateSolidBrush(RGB(22, 26, 40));
    RECT   hdrRect = {0, 0, boardWidth, kHeaderHeight};
    FillRect(dc, &hdrRect, bgBrush);
    DeleteObject(bgBrush);

    HPEN     linePen = CreatePen(PS_SOLID, 1, RGB(50, 60, 85));
    HGDIOBJ  oldPen  = SelectObject(dc, linePen);
    MoveToEx(dc, 0, kHeaderHeight - 1, nullptr);
    LineTo(dc, boardWidth, kHeaderHeight - 1);
    SelectObject(dc, oldPen);
    DeleteObject(linePen);

    HGDIOBJ oldFont = SelectObject(dc, g_headerFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(160, 175, 200));
    RECT titleRect = {8, 0, boardWidth - 2 * kHeaderHeight - 4, kHeaderHeight};
    DrawTextW(dc, L"Gitris", -1, &titleRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    const wchar_t*  btnLabel[]    = { L"⚙",              L"x"             };
    HeaderButton    btnId[]       = { HeaderButton::Settings,  HeaderButton::Close };
    COLORREF        btnNormalFg[] = { RGB(140,150,175),        RGB(170,100,100) };
    COLORREF        btnHoverBg[]  = { RGB( 40, 50, 80),        RGB(180, 40, 40) };
    COLORREF        btnHoverFg[]  = { RGB(200,210,230),        RGB(255,220,220) };

    for (int i = 0; i < 2; ++i) {
        int  bx      = boardWidth - (2 - i) * kHeaderHeight;
        RECT btnRect = {bx, 0, bx + kHeaderHeight, kHeaderHeight};
        bool hovered = (g_hoveredButton == btnId[i]);
        if (hovered) {
            HBRUSH hb = CreateSolidBrush(btnHoverBg[i]);
            FillRect(dc, &btnRect, hb);
            DeleteObject(hb);
        }
        SetTextColor(dc, hovered ? btnHoverFg[i] : btnNormalFg[i]);
        if (btnId[i] == HeaderButton::Settings && g_gearFont)
            SelectObject(dc, g_gearFont);
        DrawTextW(dc, btnLabel[i], -1, &btnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (btnId[i] == HeaderButton::Settings && g_gearFont)
            SelectObject(dc, g_headerFont);
    }
    SelectObject(dc, oldFont);
}

void DrawScene(HWND hwnd, HDC dc) {
    RECT client{};
    GetClientRect(hwnd, &client);

    BoardSnapshot s = SnapshotBoardState();

    DrawHeader(dc, client.right);

    COLORREF baseColor    = RGB(42, 48, 66);
    COLORREF evenColor    = RGB(58, 68, 92);
    COLORREF oddColor     = RGB(50, 60, 82);
    COLORREF outlineColor = RGB(92, 112, 145);
    if (g_theme == ThemeKind::MonsterBall) {
        baseColor    = RGB(68, 118, 54);
        evenColor    = RGB(95, 157, 72);
        oddColor     = RGB(82, 139, 62);
        outlineColor = RGB(128, 178, 92);
    } else if (g_theme == ThemeKind::Ancient) {
        baseColor    = RGB(52, 43, 32);
        evenColor    = RGB(67, 55, 40);
        oddColor     = RGB(58, 49, 36);
        outlineColor = RGB(98, 82, 58);
    } else if (g_theme == ThemeKind::Rpg) {
        baseColor    = RGB(34, 30, 42);
        evenColor    = RGB(48, 42, 60);
        oddColor     = RGB(42, 37, 53);
        outlineColor = RGB(86, 72, 110);
    }

    HBRUSH baseBrush     = CreateSolidBrush(baseColor);
    HBRUSH evenCellBrush = CreateSolidBrush(evenColor);
    HBRUSH oddCellBrush  = CreateSolidBrush(oddColor);
    HPEN   outlinePen    = CreatePen(PS_SOLID, 1, outlineColor);

    RECT gridRect = {0, kHeaderHeight, client.right, client.bottom};
    FillRect(dc, &gridRect, baseBrush);
    HGDIOBJ prevPen = SelectObject(dc, outlinePen);
    HDC backgroundDc = CreateCompatibleDC(dc);

    if (g_backgroundTile && backgroundDc && g_backgroundWidth > 0 && g_backgroundHeight > 0) {
        HGDIOBJ old = SelectObject(backgroundDc, g_backgroundTile);
        for (int y = gridRect.top; y < gridRect.bottom; y += g_backgroundHeight) {
            for (int x = gridRect.left; x < gridRect.right; x += g_backgroundWidth) {
                BitBlt(dc, x, y, g_backgroundWidth, g_backgroundHeight,
                       backgroundDc, 0, 0, SRCCOPY);
            }
        }
        SelectObject(backgroundDc, old);
    } else {
        for (int row = 0; row < s.rows; ++row) {
            for (int col = 0; col < s.columns; ++col) {
                int     x    = kGridLeft + col * kCell;
                int     y    = kGridTop  + row * kCell;
                bool    alt  = ((row + col) % 2) == 0;
                HGDIOBJ prev = SelectObject(dc, alt ? evenCellBrush : oddCellBrush);
                Rectangle(dc, x, y, x + kCell + 1, y + kCell + 1);
                SelectObject(dc, prev);
            }
        }
    }
    if (backgroundDc) DeleteDC(backgroundDc);

    HDC tileDc = CreateCompatibleDC(dc);
    for (const Block& b : s.blocks) {
        int      x    = kGridLeft + b.col * kCell;
        int      y    = kGridTop  + (s.rows - 1 - b.row) * kCell;
        HBITMAP  tile = g_tiles[static_cast<int>(b.kind)];
        if (tile && tileDc) {
            HGDIOBJ old = SelectObject(tileDc, tile);
            TransparentBlt(dc, x, y, kTileSize, kTileSize,
                           tileDc, 0, 0, kTileSize, kTileSize, kTileTransparentColor);
            SelectObject(tileDc, old);
        } else {
            HBRUSH   fb   = CreateSolidBrush(b.color);
            HGDIOBJ  prev = SelectObject(dc, fb);
            Rectangle(dc, x, y, x + kTileSize, y + kTileSize);
            SelectObject(dc, prev);
            DeleteObject(fb);
        }
    }
    if (tileDc) DeleteDC(tileDc);

    SelectObject(dc, prevPen);
    DeleteObject(outlinePen);
    DeleteObject(oddCellBrush);
    DeleteObject(evenCellBrush);
    DeleteObject(baseBrush);
}

HeaderButton HitTestHeader(int x, int y) {
    if (y < 0 || y >= kHeaderHeight) return HeaderButton::None;
    int w = BoardWidth();
    if (x >= w - kHeaderHeight)     return HeaderButton::Close;
    if (x >= w - kHeaderHeight * 2) return HeaderButton::Settings;
    return HeaderButton::None;
}

void SetHoverPoint(HWND hwnd, int x, int y) {
    HeaderButton next = HitTestHeader(x, y);
    if (next != g_hoveredButton) {
        g_hoveredButton = next;
        RECT hdrRect = {0, 0, BoardWidth(), kHeaderHeight};
        InvalidateRect(hwnd, &hdrRect, FALSE);
    }
}

bool IsAlwaysOnTop() { return g_alwaysOnTop; }

void SetAlwaysOnTopFlag(HWND hwnd, bool enabled) {
    g_alwaysOnTop = enabled;
    SetWindowPos(hwnd, enabled ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void OpenStorageFolder(HWND hwnd) {
    const std::wstring& dir = GitrisCore::StorageDirectory();
    if (dir.empty() || !GitrisCore::DirectoryExists(dir)) {
        MessageBoxW(hwnd, L".gitris 저장 폴더가 아직 준비되지 않았습니다.",
                    L"Gitris", MB_OK | MB_ICONWARNING);
        return;
    }
    HINSTANCE r = ShellExecuteW(hwnd, L"open", dir.c_str(),
                                 nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(r) <= 32)
        MessageBoxW(hwnd, L".gitris 저장 폴더를 열 수 없습니다.",
                    L"Gitris", MB_OK | MB_ICONWARNING);
}

ThemeKind CurrentTheme() { return g_theme; }

const wchar_t* ThemeDisplayName(ThemeKind theme) {
    if (theme == ThemeKind::MonsterBall) return L"몬스터볼";
    if (theme == ThemeKind::Ancient)     return L"고대 생물";
    if (theme == ThemeKind::Rpg)         return L"RPG 아이템";
    return L"블럭";
}

void SetTheme(HWND hwnd, ThemeKind theme) {
    if (g_theme == theme) return;
    g_theme = theme;
    LoadTilesForTheme();
    LoadBackgroundForTheme();
    SaveThemeSelection();
    if (hwnd) InvalidateRect(hwnd, nullptr, TRUE);
}

void DrawThemeOption(HDC dc, const RECT& area, ThemeKind theme,
                     const wchar_t* name, bool selected) {
    int h = area.bottom - area.top;

    // Background: tile the theme's background.bmp; fall back to a solid colour.
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bg = LoadBitmapAsset(
        GitrisCore::JoinPath(ThemeDirectory(theme), L"background.bmp"), 0, 0);
    if (bg && mem) {
        BITMAP bm{};
        if (GetObjectW(bg, sizeof(bm), &bm) != 0 && bm.bmWidth > 0 && bm.bmHeight > 0) {
            HGDIOBJ ob = SelectObject(mem, bg);
            for (int yy = area.top; yy < area.bottom; yy += bm.bmHeight)
                for (int xx = area.left; xx < area.right; xx += bm.bmWidth)
                    BitBlt(dc, xx, yy, bm.bmWidth, bm.bmHeight, mem, 0, 0, SRCCOPY);
            SelectObject(mem, ob);
        }
    } else {
        HBRUSH b = CreateSolidBrush(RGB(46, 52, 72));
        RECT r = area; FillRect(dc, &r, b); DeleteObject(b);
    }
    if (bg) DeleteObject(bg);

    // Representative block sprites - the theme's "main image".
    const wchar_t* tiles[] = { L"add.bmp", L"modify.bmp", L"delete.bmp",
                               L"rename.bmp", L"mixed.bmp" };
    constexpr int kTile = 26;
    constexpr int kGap  = 5;
    int sx = area.left + 12;
    int sy = area.top + (h - kTile) / 2;
    for (int i = 0; i < 5 && mem; ++i) {
        HBITMAP t = LoadBitmapAsset(
            GitrisCore::JoinPath(ThemeBlocksDirectory(theme), tiles[i]), kTile, kTile);
        if (t) {
            HGDIOBJ ot = SelectObject(mem, t);
            TransparentBlt(dc, sx + i * (kTile + kGap), sy, kTile, kTile,
                           mem, 0, 0, kTile, kTile, kTileTransparentColor);
            SelectObject(mem, ot);
            DeleteObject(t);
        }
    }
    if (mem) DeleteDC(mem);

    // Theme name with a 1px shadow for readability over any background.
    int textX = area.left + 12 + 5 * (kTile + kGap) + 12;
    RECT tr = { textX, area.top, area.right - 10, area.bottom };
    HGDIOBJ of = SelectObject(dc, g_themeFont ? g_themeFont : g_headerFont);
    SetBkMode(dc, TRANSPARENT);
    RECT sh = tr; sh.left += 1; sh.top += 1;
    SetTextColor(dc, RGB(15, 18, 28));
    DrawTextW(dc, name, -1, &sh, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SetTextColor(dc, RGB(245, 248, 255));
    DrawTextW(dc, name, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, of);

    // Border: bright accent when this is the active theme.
    HPEN pen = CreatePen(PS_SOLID, selected ? 2 : 1,
                         selected ? RGB(120, 190, 255) : RGB(70, 80, 105));
    HGDIOBJ op  = SelectObject(dc, pen);
    HGDIOBJ obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, area.left + 1, area.top + 1, area.right - 1, area.bottom - 1);
    SelectObject(dc, obr);
    SelectObject(dc, op);
    DeleteObject(pen);
}

} // namespace Detail
} // namespace GitrisView
