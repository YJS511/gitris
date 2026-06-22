#define NOMINMAX
#include "BlockDetailPanel.h"
#include "Board.h"
#include "Renderer.h"
#include "../GitrisCore.h"
#include <string>

namespace GitrisView {
namespace {

// ---------- Layout ----------
constexpr int kBdW      = 420;
constexpr int kBdH      = 184;
constexpr int kBdHdrH   = 52;
constexpr int kBdLabelX = 16;
constexpr int kBdLabelW = 60;
constexpr int kBdValueX = 82;
constexpr int kBdRowH   = 26;
constexpr int kBdY1     = kBdHdrH + 14;          // 66  시간
constexpr int kBdY2     = kBdY1 + kBdRowH;       // 92  경로
constexpr int kBdY3     = kBdY2 + kBdRowH;       // 118 종류
constexpr int kBdY4     = kBdY3 + kBdRowH;       // 144 변경

// ---------- Control IDs ----------
constexpr int IDC_BD_LBL_TIME = 3010;
constexpr int IDC_BD_LBL_PATH = 3011;
constexpr int IDC_BD_LBL_KIND = 3012;
constexpr int IDC_BD_LBL_CHG  = 3013;
constexpr int IDC_BD_VAL_TIME = 3020;
constexpr int IDC_BD_VAL_PATH = 3021;
constexpr int IDC_BD_VAL_KIND = 3022;
constexpr int IDC_BD_VAL_PLUS = 3023;
constexpr int IDC_BD_VAL_MINUS= 3024;

// ---------- State ----------
HWND  g_bdWnd    = nullptr;
Block g_bdBlock;
HFONT g_bdFont   = nullptr;
HFONT g_bdHdrFont= nullptr;

std::wstring KindLabel(const std::wstring& label) {
    if (label == L"ADD")  return L"생성";
    if (label == L"DEL")  return L"삭제";
    if (label == L"MOD")  return L"수정";
    if (label == L"REN-") return L"이름 변경 전";
    if (label == L"REN+") return L"이름 변경 후";
    return label;
}

void UpdateBdControls(HWND hwnd) {
    const Block& b = g_bdBlock;

    SetDlgItemTextW(hwnd, IDC_BD_VAL_TIME, b.timestamp.c_str());
    SetDlgItemTextW(hwnd, IDC_BD_VAL_PATH, b.path.c_str());
    SetDlgItemTextW(hwnd, IDC_BD_VAL_KIND, KindLabel(b.label).c_str());
    SetDlgItemTextW(hwnd, IDC_BD_VAL_PLUS,  (L"+" + std::to_wstring(b.plus)).c_str());
    SetDlgItemTextW(hwnd, IDC_BD_VAL_MINUS, (L"-" + std::to_wstring(b.minus)).c_str());

    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK BdWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {

    case WM_CREATE: {
        HINSTANCE hInst = GetModuleHandleW(nullptr);

        g_bdFont = CreateFontW(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_bdHdrFont = CreateFontW(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

        int rightW = kBdW - kBdValueX - 16;

        // labels (right-aligned, muted color via WM_CTLCOLORSTATIC)
        struct { int id; const wchar_t* txt; int y; } labels[] = {
            { IDC_BD_LBL_TIME, L"시간", kBdY1 },
            { IDC_BD_LBL_PATH, L"경로", kBdY2 },
            { IDC_BD_LBL_KIND, L"종류", kBdY3 },
            { IDC_BD_LBL_CHG,  L"변경", kBdY4 },
        };
        for (auto& l : labels) {
            HWND h = CreateWindowExW(0, L"STATIC", l.txt,
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                kBdLabelX, l.y, kBdLabelW, kBdRowH,
                hwnd, reinterpret_cast<HMENU>((INT_PTR)l.id), hInst, nullptr);
            if (h && g_bdFont) SendMessageW(h, WM_SETFONT, (WPARAM)g_bdFont, TRUE);
        }

        // values
        auto mkVal = [&](int id, int x, int y, int w) {
            HWND h = CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE,
                x, y, w, kBdRowH,
                hwnd, reinterpret_cast<HMENU>((INT_PTR)id), hInst, nullptr);
            if (h && g_bdFont) SendMessageW(h, WM_SETFONT, (WPARAM)g_bdFont, TRUE);
        };
        mkVal(IDC_BD_VAL_TIME, kBdValueX,      kBdY1, rightW);
        mkVal(IDC_BD_VAL_PATH, kBdValueX,      kBdY2, rightW);
        mkVal(IDC_BD_VAL_KIND, kBdValueX,      kBdY3, rightW);
        mkVal(IDC_BD_VAL_PLUS, kBdValueX,      kBdY4, 48);
        mkVal(IDC_BD_VAL_MINUS, kBdValueX + 54, kBdY4, 48);

        UpdateBdControls(hwnd);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);

        RECT hdrRect = {0, 0, kBdW, kBdHdrH};
        HBRUSH hdrBrush = CreateSolidBrush(g_bdBlock.color);
        FillRect(dc, &hdrRect, hdrBrush);
        DeleteObject(hdrBrush);

        HGDIOBJ oldFont = SelectObject(dc, g_bdHdrFont);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));

        std::wstring kindText = KindLabel(g_bdBlock.label);
        RECT leftR = {16, 0, kBdW / 2, kBdHdrH};
        DrawTextW(dc, kindText.c_str(), -1, &leftR, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        std::wstring idText = L"# " + GitrisCore::FormatEventId(g_bdBlock.eventId);
        RECT rightR = {kBdW / 2, 0, kBdW - 16, kBdHdrH};
        DrawTextW(dc, idText.c_str(), -1, &rightR, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(dc, oldFont);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc  = reinterpret_cast<HDC>(wParam);
        HWND ctrl = reinterpret_cast<HWND>(lParam);
        int id   = GetDlgCtrlID(ctrl);
        SetBkMode(hdc, TRANSPARENT);
        HBRUSH bg = reinterpret_cast<HBRUSH>(GetSysColorBrush(COLOR_3DFACE));
        if (id == IDC_BD_VAL_PLUS) {
            SetTextColor(hdc, RGB(50, 180, 90));
            return reinterpret_cast<LRESULT>(bg);
        }
        if (id == IDC_BD_VAL_MINUS) {
            SetTextColor(hdc, RGB(210, 60, 60));
            return reinterpret_cast<LRESULT>(bg);
        }
        if (id >= IDC_BD_LBL_TIME && id <= IDC_BD_LBL_CHG) {
            SetTextColor(hdc, RGB(110, 110, 130));
            return reinterpret_cast<LRESULT>(bg);
        }
        return DefWindowProcW(hwnd, WM_CTLCOLORSTATIC, wParam, lParam);
    }

    case WM_CLOSE:
        ShowWindow(hwnd, SW_HIDE);
        return 0;

    case WM_DESTROY:
        if (g_bdFont)    { DeleteObject(g_bdFont);    g_bdFont    = nullptr; }
        if (g_bdHdrFont) { DeleteObject(g_bdHdrFont); g_bdHdrFont = nullptr; }
        g_bdWnd = nullptr;
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

} // namespace

namespace Detail {

void ShowBlockDetailPanel(HWND owner, const Block& b) {
    g_bdBlock = b;

    if (!g_bdWnd) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = BdWndProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
        wc.lpszClassName = L"GitrisBdClass";
        RegisterClassExW(&wc);

        // kBdW/kBdH describe the desired client area; grow them to the full
        // window size so the caption/border don't eat into the layout and clip
        // the bottom button row.
        DWORD style   = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        DWORD exStyle = WS_EX_TOOLWINDOW;
        RECT wr = {0, 0, kBdW, kBdH};
        AdjustWindowRectEx(&wr, style, FALSE, exStyle);
        int winW = wr.right - wr.left;
        int winH = wr.bottom - wr.top;

        int cx = GetSystemMetrics(SM_CXSCREEN);
        int cy = GetSystemMetrics(SM_CYSCREEN);
        g_bdWnd = CreateWindowExW(
            exStyle, L"GitrisBdClass", L"이벤트 상세",
            style,
            (cx - winW) / 2, (cy - winH) / 2, winW, winH,
            owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    } else {
        UpdateBdControls(g_bdWnd);
    }

    if (!g_bdWnd) return;
    ShowWindow(g_bdWnd, SW_SHOW);
    SetForegroundWindow(g_bdWnd);
}

} // namespace Detail
} // namespace GitrisView
