#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <algorithm>

#include "GitrisCore.h"
#include "GitrisView.h"

#include "resource.h"

// WindowProc handles Win32 messages. Actual logic is delegated to Core/View.
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);

        // Double-buffer: draw into a memory DC first, then blit once to reduce flicker.
        RECT client{};
        GetClientRect(hwnd, &client);
        int width  = client.right  - client.left;
        int height = client.bottom - client.top;

        HDC     bufferDc     = CreateCompatibleDC(dc);
        HBITMAP bufferBitmap = CreateCompatibleBitmap(dc, width, height);
        if (bufferDc && bufferBitmap) {
            HGDIOBJ oldBitmap = SelectObject(bufferDc, bufferBitmap);
            GitrisView::DrawScene(hwnd, bufferDc);
            BitBlt(dc, 0, 0, width, height, bufferDc, 0, 0, SRCCOPY);
            SelectObject(bufferDc, oldBitmap);
        } else {
            GitrisView::DrawScene(hwnd, dc);
        }

        if (bufferBitmap) DeleteObject(bufferBitmap);
        if (bufferDc)     DeleteDC(bufferDc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_NCCALCSIZE:
        // Remove the non-client frame entirely so the (resizable) WS_THICKFRAME
        // window stays borderless - the client area fills the whole window.
        if (wParam) return 0;
        break;

    case WM_NCACTIVATE:
        // Keep Windows from drawing a large active-window frame over the custom board.
        return TRUE;

    case WM_NCPAINT:
        return 0;

    case WM_NCHITTEST: {
        // Borderless resize: report the edge zones as resize handles. Everything
        // else is client (the header/empty board still drives window moving).
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hwnd, &pt);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        const int edge = 6;
        bool onLeft   = pt.x < edge;
        bool onRight  = pt.x >= rc.right  - edge;
        bool onTop    = pt.y < edge;
        bool onBottom = pt.y >= rc.bottom - edge;
        if (onTop    && onLeft)  return HTTOPLEFT;
        if (onTop    && onRight) return HTTOPRIGHT;
        if (onBottom && onLeft)  return HTBOTTOMLEFT;
        if (onBottom && onRight) return HTBOTTOMRIGHT;
        if (onLeft)   return HTLEFT;
        if (onRight)  return HTRIGHT;
        if (onTop)    return HTTOP;
        if (onBottom) return HTBOTTOM;
        return HTCLIENT;
    }

    case WM_GETMINMAXINFO: {
        // Keep mouse-resizing within the board's allowed column/row range.
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        GitrisView::GetBoardSizeLimits(&mmi->ptMinTrackSize, &mmi->ptMaxTrackSize);
        return 0;
    }

    case WM_SIZING: {
        // Snap the drag rectangle to whole board cells so there is no leftover
        // empty border, adjusting whichever edge is being dragged.
        auto* rect = reinterpret_cast<RECT*>(lParam);
        int snapW = 0, snapH = 0;
        GitrisView::SnapWindowSize(rect->right - rect->left,
                                   rect->bottom - rect->top, &snapW, &snapH);
        if (wParam == WMSZ_LEFT || wParam == WMSZ_TOPLEFT || wParam == WMSZ_BOTTOMLEFT)
            rect->left = rect->right - snapW;
        else
            rect->right = rect->left + snapW;
        if (wParam == WMSZ_TOP || wParam == WMSZ_TOPLEFT || wParam == WMSZ_TOPRIGHT)
            rect->top = rect->bottom - snapH;
        else
            rect->bottom = rect->top + snapH;
        return TRUE;
    }

    case WM_SIZE:
        // Window resized: grow/shrink the board to fit the new client size.
        GitrisView::FitBoardToClient(hwnd, LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_MOVING: {
        // Clamp the window rect so it cannot be dragged off any monitor.
        auto* rect = reinterpret_cast<RECT*>(lParam);
        LONG sx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        LONG sy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        LONG sw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        LONG sh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        LONG w  = rect->right  - rect->left;
        LONG h  = rect->bottom - rect->top;
        rect->left   = std::clamp(rect->left,  sx,          sx + sw - w);
        rect->top    = std::clamp(rect->top,   sy,          sy + sh - h);
        rect->right  = rect->left + w;
        rect->bottom = rect->top  + h;
        return TRUE;
    }

    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        GitrisView::SetHoverPoint(hwnd, x, y);
        // Register for WM_MOUSELEAVE so hover state is cleared when the cursor leaves.
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        return 0;
    }

    case WM_MOUSELEAVE:
        GitrisView::SetHoverPoint(hwnd, -1, -1);
        return 0;

    case GitrisCore::kGitrisEventMessage:
        // Watcher thread posted a new event; refresh the board on the UI thread.
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_KEYDOWN:
        // ESC quits immediately.
        if (wParam == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
        // Ctrl+0 resets the board to its default size. (Resizing is done by
        // dragging the window edges with the mouse.)
        if ((GetKeyState(VK_CONTROL) & 0x8000) != 0 && wParam == L'0') {
            GitrisView::ResetBoardSize(hwnd);
            return 0;
        }
        break;

    case WM_RBUTTONUP:
        // Right-click opens the settings/info context menu.
        GitrisView::ShowSettingsMenu(hwnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;

    case WM_LBUTTONDBLCLK: {
        int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        if (y < GitrisView::HeaderHeight()) return 0; // Double-click in header does nothing.
        // Double-click on a block shows its detail; on empty space it closes the window.
        if (!GitrisView::ShowBlockDetail(hwnd, x, y)) DestroyWindow(hwnd);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);

        // Shift+drag lets the user move the window even when clicking on a block.
        if ((wParam & MK_SHIFT) != 0) {
            ReleaseCapture();
            SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }

        // Header area: dispatch to the appropriate button, or drag the window.
        if (y < GitrisView::HeaderHeight()) {
            GitrisView::HeaderButton btn = GitrisView::HitTestHeader(x, y);
            if (btn == GitrisView::HeaderButton::Close) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (btn == GitrisView::HeaderButton::Settings) {
                GitrisView::ShowSettingsPanel(hwnd);
                return 0;
            }
            // Click on the header background drags the window.
            ReleaseCapture();
            SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }

        // Click on a block shows its detail; click on empty space drags the window.
        if (GitrisView::ShowBlockDetail(hwnd, x, y)) return 0;
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return 0;
    }

    case WM_DESTROY:
        // Cancel the watcher's blocking I/O and clean up handles.
        GitrisCore::StopWatcher();
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

// Entry point: register the window class, load projects, start the watcher if available, run the message loop.
int WINAPI wWinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int nCmdShow) {
    GitrisCore::Initialize();
    GitrisView::Initialize();

    // Load the persisted project list, then drop any entries whose directories
    // no longer exist on disk (e.g. the folder was deleted since last run).
    GitrisCore::LoadProjectList();
    for (int i = static_cast<int>(GitrisCore::ProjectList().size()) - 1; i >= 0; --i) {
        if (!GitrisCore::DirectoryExists(GitrisCore::ProjectList()[i]))
            GitrisCore::RemoveProject(i);
    }

    bool hasProject = !GitrisCore::ProjectList().empty();
    if (hasProject)
        GitrisCore::SetWatchDirectory(GitrisCore::ProjectList()[GitrisCore::ActiveProjectIndex()]);

    HICON appIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APPICON));

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_DBLCLKS;
    wc.lpfnWndProc   = WindowProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = appIcon;
    wc.hIconSm       = appIcon;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"GitrisWindowClass";

    if (!RegisterClassExW(&wc)) {
        GitrisView::Shutdown();
        GitrisCore::Shutdown();
        return 1;
    }

    HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        wc.lpszClassName,
        L"Gitris - 파일 변경 블럭",
        WS_POPUP | WS_THICKFRAME,   // THICKFRAME enables mouse edge-resizing
        CW_USEDEFAULT, CW_USEDEFAULT,
        GitrisView::BoardWidth(),
        GitrisView::BoardHeight(),
        nullptr, nullptr, hInstance, nullptr);

    if (!window) {
        GitrisView::Shutdown();
        GitrisCore::Shutdown();
        return 1;
    }

    GitrisCore::SetNotifyWindow(window);
    GitrisView::ApplyWindowRegion(window);

    ShowWindow(window, nCmdShow);
    UpdateWindow(window);

    if (hasProject && GitrisCore::StartWatcher()) {
        GitrisCore::RestoreCurrentProjectHistoryToBoard();
        InvalidateRect(window, nullptr, TRUE);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GitrisCore::JoinWatcher();
    GitrisView::Shutdown();
    GitrisCore::Shutdown();
    return static_cast<int>(msg.wParam);
}
