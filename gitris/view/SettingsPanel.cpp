#define NOMINMAX
#include "SettingsPanel.h"
#include "Board.h"
#include "Renderer.h"
#include "../GitrisCore.h"
#include <string>

namespace GitrisView {
namespace {

enum class SettingsTab { Projects = 0, Theme = 1, Logs = 2, Info = 3 };

// Nav separator
constexpr int IDC_NAV_SEP       = 2005;

// Nav buttons
constexpr int IDC_NAV_PROJECTS  = 2010;
constexpr int IDC_NAV_THEME     = 2011;
constexpr int IDC_NAV_LOGS      = 2012;
constexpr int IDC_NAV_INFO      = 2013;

// Projects tab
constexpr int IDC_PROJECT_LABEL = 2020;
constexpr int IDC_PROJECT_LIST  = 2021;
constexpr int IDC_BTN_ADD       = 2022;
constexpr int IDC_BTN_REMOVE    = 2023;
constexpr int IDC_BTN_SWITCH    = 2024;

// Theme tab
constexpr int IDC_THEME_LABEL   = 2030;
constexpr int IDC_THEME_BTN_0   = 2031;
constexpr int IDC_THEME_BTN_1   = 2032;
constexpr int IDC_THEME_BTN_2   = 2033;
constexpr int IDC_THEME_BTN_3   = 2034;

// Logs tab
constexpr int IDC_LOG_LABEL     = 2040;
constexpr int IDC_LOG_EDIT      = 2041;
constexpr int IDC_BTN_REFRESH   = 2042;

// Info tab
constexpr int IDC_INFO_WATCH_L  = 2050;
constexpr int IDC_INFO_WATCH_V  = 2051;
constexpr int IDC_INFO_STORE_L  = 2052;
constexpr int IDC_INFO_STORE_V  = 2053;
constexpr int IDC_INFO_SEP1     = 2054;
constexpr int IDC_INFO_BOARD_L  = 2055;
constexpr int IDC_INFO_BOARD_V  = 2056;
constexpr int IDC_INFO_BLOCKS_L = 2057;
constexpr int IDC_INFO_BLOCKS_V = 2058;
constexpr int IDC_INFO_NEXTID_L = 2059;
constexpr int IDC_INFO_NEXTID_V = 2060;
constexpr int IDC_INFO_SEP2     = 2061;
constexpr int IDC_INFO_TOPMOST  = 2062;
constexpr int IDC_INFO_SEP3     = 2070;
constexpr int IDC_INFO_TEAM_L   = 2071;
constexpr int IDC_INFO_TEAM_V   = 2072;
constexpr int IDC_INFO_DEPT_L   = 2073;
constexpr int IDC_INFO_DEPT_V   = 2074;

constexpr int kNavWidth = 118;
constexpr int kGap      = 10;
constexpr int kPad      = 10;

HWND  g_settingsWnd  = nullptr;
HFONT g_settingsFont = nullptr;   // Segoe UI for general controls
HFONT g_logFont      = nullptr;   // monospace for the event log
SettingsTab g_currentTab = SettingsTab::Projects;

// ---------- Refresh helpers ----------

void RefreshProjectListbox(HWND listbox) {
    SendMessageW(listbox, LB_RESETCONTENT, 0, 0);
    for (const auto& path : GitrisCore::ProjectList())
        SendMessageW(listbox, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(path.c_str()));
    SendMessageW(listbox, LB_SETCURSEL,
                 static_cast<WPARAM>(GitrisCore::ActiveProjectIndex()), 0);
}

void RefreshThemeButtons(HWND hwnd) {
    // Theme buttons are owner-drawn; repaint them so the active one updates
    // its highlight (selection state comes from Detail::CurrentTheme()).
    for (int id = IDC_THEME_BTN_0; id <= IDC_THEME_BTN_3; ++id) {
        HWND btn = GetDlgItem(hwnd, id);
        if (btn) InvalidateRect(btn, nullptr, TRUE);
    }
}

void RefreshLogText(HWND hwnd) {
    HWND edit = GetDlgItem(hwnd, IDC_LOG_EDIT);
    if (edit) SetWindowTextW(edit, GitrisCore::ReadAllLogText().c_str());
}

void RefreshInfoTab(HWND hwnd) {
    Detail::BoardSnapshot s = Detail::SnapshotBoardState();

    SetDlgItemTextW(hwnd, IDC_INFO_WATCH_V,  GitrisCore::WatchDirectory().c_str());
    SetDlgItemTextW(hwnd, IDC_INFO_STORE_V,  GitrisCore::StorageDirectory().c_str());

    std::wstring board = std::to_wstring(s.columns) + L" × " + std::to_wstring(s.rows);
    SetDlgItemTextW(hwnd, IDC_INFO_BOARD_V,  board.c_str());
    SetDlgItemTextW(hwnd, IDC_INFO_BLOCKS_V, std::to_wstring(s.blocks.size()).c_str());

    std::wstring nextId = L"#" + GitrisCore::FormatEventId(GitrisCore::NextEventId());
    SetDlgItemTextW(hwnd, IDC_INFO_NEXTID_V, nextId.c_str());

    CheckDlgButton(hwnd, IDC_INFO_TOPMOST,
                   Detail::IsAlwaysOnTop() ? BST_CHECKED : BST_UNCHECKED);

    SetDlgItemTextW(hwnd, IDC_INFO_TEAM_V, L"용지순 · 김용빈 · 김원정");
    SetDlgItemTextW(hwnd, IDC_INFO_DEPT_V, L"유한대학교 컴퓨터공학과 전공심화");
}

// ---------- Helpers ----------

int FindProjectIndex(const std::wstring& folder) {
    const auto& projects = GitrisCore::ProjectList();
    for (int i = 0; i < static_cast<int>(projects.size()); ++i)
        if (projects[i] == folder) return i;
    return GitrisCore::ActiveProjectIndex();
}

void ShowControl(HWND hwnd, int id, bool show) {
    HWND control = GetDlgItem(hwnd, id);
    if (control) ShowWindow(control, show ? SW_SHOW : SW_HIDE);
}

void MoveControl(HWND hwnd, int id, int x, int y, int w, int h) {
    HWND control = GetDlgItem(hwnd, id);
    if (control) MoveWindow(control, x, y, w, h, TRUE);
}

// ---------- Layout ----------

void LayoutSettings(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);

    int rightX = kNavWidth + kGap;
    int rightW = rc.right - rightX - kPad;
    int rightH = rc.bottom - kPad;
    int bottomY = rc.bottom - 38;

    // Nav/content 구분선
    MoveControl(hwnd, IDC_NAV_SEP, kNavWidth + 2, 6, 2, rc.bottom - 12);

    // Nav buttons — 108px (kNavWidth - 10)
    constexpr int kNavBtnW = kNavWidth - 10;
    MoveControl(hwnd, IDC_NAV_PROJECTS, kPad, 10,  kNavBtnW, 32);
    MoveControl(hwnd, IDC_NAV_THEME,    kPad, 48,  kNavBtnW, 32);
    MoveControl(hwnd, IDC_NAV_LOGS,     kPad, 86,  kNavBtnW, 32);
    MoveControl(hwnd, IDC_NAV_INFO,     kPad, 124, kNavBtnW, 32);

    // Projects tab — 폴더 선택 50%, 삭제/적용 각 25%
    int addW = rightW / 2;
    int smW  = (rightW - addW - 8) / 2;
    MoveControl(hwnd, IDC_PROJECT_LABEL, rightX, 12, rightW, 20);
    MoveControl(hwnd, IDC_PROJECT_LIST,  rightX, 36, rightW, bottomY - 44);
    MoveControl(hwnd, IDC_BTN_ADD,    rightX,                   bottomY, addW, 28);
    MoveControl(hwnd, IDC_BTN_REMOVE, rightX + addW + 4,        bottomY, smW,  28);
    MoveControl(hwnd, IDC_BTN_SWITCH, rightX + addW + smW + 8,  bottomY, smW,  28);

    // Theme tab — full-width preview rows (image + name), one per theme
    constexpr int kThemeRowH   = 52;
    constexpr int kThemeRowGap = 10;
    MoveControl(hwnd, IDC_THEME_LABEL, rightX, 14, rightW, 20);
    int themeY = 44;
    MoveControl(hwnd, IDC_THEME_BTN_0, rightX, themeY, rightW, kThemeRowH); themeY += kThemeRowH + kThemeRowGap;
    MoveControl(hwnd, IDC_THEME_BTN_1, rightX, themeY, rightW, kThemeRowH); themeY += kThemeRowH + kThemeRowGap;
    MoveControl(hwnd, IDC_THEME_BTN_2, rightX, themeY, rightW, kThemeRowH); themeY += kThemeRowH + kThemeRowGap;
    MoveControl(hwnd, IDC_THEME_BTN_3, rightX, themeY, rightW, kThemeRowH);

    // Logs tab — 라벨·버튼 y=10 통일
    MoveControl(hwnd, IDC_LOG_LABEL,   rightX,               10, rightW - 96, 20);
    MoveControl(hwnd, IDC_BTN_REFRESH, rightX + rightW - 84, 10, 84,          28);
    MoveControl(hwnd, IDC_LOG_EDIT,    rightX,               44, rightW, rightH - 44);

    // Info tab — all rows left-aligned with a small left margin; labels and the
    // checkbox share the same left edge so nothing sticks out.
    constexpr int kRowH    = 24;   // row height (text vertically centered)
    constexpr int kStep    = 28;   // row pitch
    constexpr int kSepStep = 18;   // pitch for separator rows
    constexpr int kLabelW  = 84;
    constexpr int kInfoPad = 8;    // left padding for the whole info tab
    int infoX = rightX + kInfoPad;
    int infoW = rc.right - infoX - kPad;
    int valX  = infoX + kLabelW + 12;
    int valW  = rc.right - valX - kPad;
    int iy    = 16;

    auto row = [&](int labelId, int valueId) {
        MoveControl(hwnd, labelId, infoX, iy, kLabelW, kRowH);
        MoveControl(hwnd, valueId, valX,  iy, valW,    kRowH);
        iy += kStep;
    };
    auto sep = [&](int sepId) {
        MoveControl(hwnd, sepId, infoX, iy + 4, infoW, 2);
        iy += kSepStep;
    };

    row(IDC_INFO_WATCH_L,  IDC_INFO_WATCH_V);
    row(IDC_INFO_STORE_L,  IDC_INFO_STORE_V);
    sep(IDC_INFO_SEP1);
    row(IDC_INFO_BOARD_L,  IDC_INFO_BOARD_V);
    row(IDC_INFO_BLOCKS_L, IDC_INFO_BLOCKS_V);
    row(IDC_INFO_NEXTID_L, IDC_INFO_NEXTID_V);
    sep(IDC_INFO_SEP2);
    MoveControl(hwnd, IDC_INFO_TOPMOST, infoX, iy, infoW, kRowH); iy += kStep;
    sep(IDC_INFO_SEP3);
    row(IDC_INFO_TEAM_L,   IDC_INFO_TEAM_V);
    row(IDC_INFO_DEPT_L,   IDC_INFO_DEPT_V);
}

// ---------- Tab switching ----------

void SelectTab(HWND hwnd, SettingsTab tab) {
    g_currentTab = tab;

    bool projects = (tab == SettingsTab::Projects);
    bool theme    = (tab == SettingsTab::Theme);
    bool logs     = (tab == SettingsTab::Logs);
    bool info     = (tab == SettingsTab::Info);

    // Projects
    ShowControl(hwnd, IDC_PROJECT_LABEL, projects);
    ShowControl(hwnd, IDC_PROJECT_LIST,  projects);
    ShowControl(hwnd, IDC_BTN_ADD,       projects);
    ShowControl(hwnd, IDC_BTN_REMOVE,    projects);
    ShowControl(hwnd, IDC_BTN_SWITCH,    projects);

    // Theme
    ShowControl(hwnd, IDC_THEME_LABEL,  theme);
    ShowControl(hwnd, IDC_THEME_BTN_0,  theme);
    ShowControl(hwnd, IDC_THEME_BTN_1,  theme);
    ShowControl(hwnd, IDC_THEME_BTN_2,  theme);
    ShowControl(hwnd, IDC_THEME_BTN_3,  theme);

    // Logs
    ShowControl(hwnd, IDC_LOG_LABEL,   logs);
    ShowControl(hwnd, IDC_LOG_EDIT,    logs);
    ShowControl(hwnd, IDC_BTN_REFRESH, logs);

    // Info
    ShowControl(hwnd, IDC_INFO_WATCH_L,  info);
    ShowControl(hwnd, IDC_INFO_WATCH_V,  info);
    ShowControl(hwnd, IDC_INFO_STORE_L,  info);
    ShowControl(hwnd, IDC_INFO_STORE_V,  info);
    ShowControl(hwnd, IDC_INFO_SEP1,     info);
    ShowControl(hwnd, IDC_INFO_BOARD_L,  info);
    ShowControl(hwnd, IDC_INFO_BOARD_V,  info);
    ShowControl(hwnd, IDC_INFO_BLOCKS_L, info);
    ShowControl(hwnd, IDC_INFO_BLOCKS_V, info);
    ShowControl(hwnd, IDC_INFO_NEXTID_L, info);
    ShowControl(hwnd, IDC_INFO_NEXTID_V, info);
    ShowControl(hwnd, IDC_INFO_SEP2,     info);
    ShowControl(hwnd, IDC_INFO_TOPMOST,  info);
    ShowControl(hwnd, IDC_INFO_SEP3,     info);
    ShowControl(hwnd, IDC_INFO_TEAM_L,   info);
    ShowControl(hwnd, IDC_INFO_TEAM_V,   info);
    ShowControl(hwnd, IDC_INFO_DEPT_L,   info);
    ShowControl(hwnd, IDC_INFO_DEPT_V,   info);

    // Nav checked state
    CheckDlgButton(hwnd, IDC_NAV_PROJECTS, projects ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, IDC_NAV_THEME,    theme    ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, IDC_NAV_LOGS,     logs     ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, IDC_NAV_INFO,     info     ? BST_CHECKED : BST_UNCHECKED);

    // Refresh content
    if (projects) {
        HWND list = GetDlgItem(hwnd, IDC_PROJECT_LIST);
        if (list) RefreshProjectListbox(list);
    } else if (theme) {
        RefreshThemeButtons(hwnd);
    } else if (logs) {
        RefreshLogText(hwnd);
    } else if (info) {
        RefreshInfoTab(hwnd);
    }
}

// ---------- Window procedure ----------

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandleW(nullptr);

        // Nav/content 구분선
        CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_ETCHEDVERT,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_NAV_SEP), hInst, nullptr);

        // Nav buttons
        CreateWindowExW(0, L"BUTTON", L"폴더",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_NAV_PROJECTS), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"테마",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_NAV_THEME), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"로그",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_NAV_LOGS), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"정보",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | BS_PUSHLIKE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_NAV_INFO), hInst, nullptr);

        // Projects tab controls
        CreateWindowExW(0, L"STATIC", L"감시 폴더",
            WS_CHILD | WS_VISIBLE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_PROJECT_LABEL), hInst, nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_PROJECT_LIST), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"폴더 선택",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_BTN_ADD), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"삭제",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_BTN_REMOVE), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"적용",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_BTN_SWITCH), hInst, nullptr);

        // Theme tab controls
        CreateWindowExW(0, L"STATIC", L"테마 선택",
            WS_CHILD | WS_VISIBLE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_THEME_LABEL), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"블럭",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_THEME_BTN_0), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"몬스터볼",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_THEME_BTN_1), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"고대 생물",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_THEME_BTN_2), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"RPG 아이템",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_THEME_BTN_3), hInst, nullptr);

        // Logs tab controls
        CreateWindowExW(0, L"STATIC", L"전체 이벤트 로그",
            WS_CHILD | WS_VISIBLE,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_LOG_LABEL), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"새로고침",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_BTN_REFRESH), hInst, nullptr);
        CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_LOG_EDIT), hInst, nullptr);

        // Info tab controls
        auto mkInfoLabel = [&](int id, const wchar_t* txt) {
            CreateWindowExW(0, L"STATIC", txt,
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                0, 0, 0, 0, hwnd,
                reinterpret_cast<HMENU>((INT_PTR)id), hInst, nullptr);
        };
        auto mkInfoValue = [&](int id) {
            CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE,
                0, 0, 0, 0, hwnd,
                reinterpret_cast<HMENU>((INT_PTR)id), hInst, nullptr);
        };
        mkInfoLabel(IDC_INFO_WATCH_L,  L"감시 폴더");
        mkInfoValue(IDC_INFO_WATCH_V);
        mkInfoLabel(IDC_INFO_STORE_L,  L"저장 폴더");
        mkInfoValue(IDC_INFO_STORE_V);
        CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_INFO_SEP1), hInst, nullptr);
        mkInfoLabel(IDC_INFO_BOARD_L,  L"보드 크기");
        mkInfoValue(IDC_INFO_BOARD_V);
        mkInfoLabel(IDC_INFO_BLOCKS_L, L"블럭 수");
        mkInfoValue(IDC_INFO_BLOCKS_V);
        mkInfoLabel(IDC_INFO_NEXTID_L, L"다음 ID");
        mkInfoValue(IDC_INFO_NEXTID_V);
        CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_INFO_SEP2), hInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"항상 위에 표시",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_INFO_TOPMOST), hInst, nullptr);
        CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
            0, 0, 0, 0, hwnd,
            reinterpret_cast<HMENU>((INT_PTR)IDC_INFO_SEP3), hInst, nullptr);
        mkInfoLabel(IDC_INFO_TEAM_L, L"개발팀");
        mkInfoValue(IDC_INFO_TEAM_V);
        mkInfoLabel(IDC_INFO_DEPT_L, L"소속");
        mkInfoValue(IDC_INFO_DEPT_V);

        // Give every control a proper UI font (controls default to the old
        // bitmap system font otherwise), then a monospace font for the log.
        if (!g_settingsFont)
            g_settingsFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        if (!g_logFont)
            g_logFont = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

        EnumChildWindows(hwnd, [](HWND child, LPARAM font) -> BOOL {
            SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(font), TRUE);
            return TRUE;
        }, reinterpret_cast<LPARAM>(g_settingsFont));

        if (HWND logEdit = GetDlgItem(hwnd, IDC_LOG_EDIT))
            SendMessageW(logEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_logFont), TRUE);

        LayoutSettings(hwnd);
        SelectTab(hwnd, g_currentTab);
        return 0;
    }

    case WM_SIZE:
        LayoutSettings(hwnd);
        return 0;

    case WM_SHOWWINDOW:
        if (wParam) SelectTab(hwnd, g_currentTab);
        return 0;

    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        Detail::ThemeKind tk;
        const wchar_t*    name;
        switch (dis->CtlID) {
        case IDC_THEME_BTN_0: tk = Detail::ThemeKind::Blocks;      name = L"블럭";       break;
        case IDC_THEME_BTN_1: tk = Detail::ThemeKind::MonsterBall; name = L"몬스터볼";   break;
        case IDC_THEME_BTN_2: tk = Detail::ThemeKind::Ancient;     name = L"고대 생물";  break;
        case IDC_THEME_BTN_3: tk = Detail::ThemeKind::Rpg;         name = L"RPG 아이템"; break;
        default: return FALSE;
        }
        Detail::DrawThemeOption(dis->hDC, dis->rcItem, tk, name,
                                tk == Detail::CurrentTheme());
        return TRUE;
    }

    case WM_CTLCOLORSTATIC: {
        // The read-only log edit defaults to a grey (3DFACE) background; force
        // it white so the log content area reads as a clean text panel.
        HWND ctrl = reinterpret_cast<HWND>(lParam);
        if (GetDlgCtrlID(ctrl) == IDC_LOG_EDIT) {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, RGB(20, 20, 20));
            SetBkColor(hdc, RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    case WM_COMMAND: {
        HWND mainWnd = reinterpret_cast<HWND>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        HWND list    = GetDlgItem(hwnd, IDC_PROJECT_LIST);
        switch (LOWORD(wParam)) {

        case IDC_NAV_PROJECTS: SelectTab(hwnd, SettingsTab::Projects); break;
        case IDC_NAV_THEME:    SelectTab(hwnd, SettingsTab::Theme);    break;
        case IDC_NAV_LOGS:     SelectTab(hwnd, SettingsTab::Logs);     break;
        case IDC_NAV_INFO:     SelectTab(hwnd, SettingsTab::Info);     break;

        case IDC_THEME_BTN_0:
            Detail::SetTheme(mainWnd, Detail::ThemeKind::Blocks);
            RefreshThemeButtons(hwnd);
            break;
        case IDC_THEME_BTN_1:
            Detail::SetTheme(mainWnd, Detail::ThemeKind::MonsterBall);
            RefreshThemeButtons(hwnd);
            break;
        case IDC_THEME_BTN_2:
            Detail::SetTheme(mainWnd, Detail::ThemeKind::Ancient);
            RefreshThemeButtons(hwnd);
            break;
        case IDC_THEME_BTN_3:
            Detail::SetTheme(mainWnd, Detail::ThemeKind::Rpg);
            RefreshThemeButtons(hwnd);
            break;

        case IDC_BTN_ADD: {
            std::wstring folder = GitrisCore::PickWatchFolder(hwnd);
            if (!folder.empty()) {
                GitrisCore::AddProject(folder);
                int index = FindProjectIndex(folder);
                if (list) RefreshProjectListbox(list);
                if (list && index >= 0) SendMessageW(list, LB_SETCURSEL, index, 0);
                if (index >= 0) {
                    if (GitrisCore::SwitchProject(index)) {
                        if (mainWnd) InvalidateRect(mainWnd, nullptr, TRUE);
                        if (g_currentTab == SettingsTab::Logs) RefreshLogText(hwnd);
                    } else {
                        MessageBoxW(hwnd, L"선택한 폴더를 감시할 수 없습니다.",
                                    L"Gitris", MB_ICONERROR);
                    }
                }
            }
            break;
        }

        case IDC_BTN_REMOVE: {
            int sel = list ? static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0)) : LB_ERR;
            if (sel != LB_ERR) {
                GitrisCore::RemoveProject(sel);
                if (list) RefreshProjectListbox(list);
            }
            break;
        }

        case IDC_BTN_SWITCH: {
            int sel = list ? static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0)) : LB_ERR;
            if (sel != LB_ERR) {
                if (GitrisCore::SwitchProject(sel)) {
                    if (list)    RefreshProjectListbox(list);
                    if (mainWnd) InvalidateRect(mainWnd, nullptr, TRUE);
                    if (g_currentTab == SettingsTab::Logs) RefreshLogText(hwnd);
                } else {
                    MessageBoxW(hwnd, L"선택한 폴더를 감시할 수 없습니다.",
                                L"Gitris", MB_ICONERROR);
                }
            }
            break;
        }

        case IDC_BTN_REFRESH:
            RefreshLogText(hwnd);
            break;

        case IDC_INFO_TOPMOST: {
            bool on = (IsDlgButtonChecked(hwnd, IDC_INFO_TOPMOST) == BST_CHECKED);
            Detail::SetAlwaysOnTopFlag(mainWnd, on);
            break;
        }
        }

        return 0;
    }

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize = {460, 300};
        return 0;
    }

    case WM_CLOSE:
        ShowWindow(hwnd, SW_HIDE);
        return 0;

    case WM_DESTROY:
        if (g_settingsFont) { DeleteObject(g_settingsFont); g_settingsFont = nullptr; }
        if (g_logFont)      { DeleteObject(g_logFont);      g_logFont      = nullptr; }
        g_settingsWnd = nullptr;
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

} // namespace

namespace Detail {

void ShowSettingsPanel(HWND owner) {
    if (!g_settingsWnd) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = SettingsWndProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
        wc.lpszClassName = L"GitrisSettingsClass";
        RegisterClassExW(&wc);

        g_settingsWnd = CreateWindowExW(
            WS_EX_TOOLWINDOW, L"GitrisSettingsClass", L"Gitris 설정",
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
            160, 160, 560, 380,
            owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    }

    if (!g_settingsWnd) return;
    SetWindowLongPtrW(g_settingsWnd, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(owner));
    SelectTab(g_settingsWnd, g_currentTab);
    ShowWindow(g_settingsWnd, SW_SHOW);
    SetForegroundWindow(g_settingsWnd);
}

void ShowSettingsPanelOnInfo(HWND owner) {
    g_currentTab = SettingsTab::Info;
    ShowSettingsPanel(owner);
}

} // namespace Detail
} // namespace GitrisView
