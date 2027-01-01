#pragma once
// The thread of the ring, and the mouse hook that gives it its clicks

// Messages go to the window, not to the thread: those to a thread get lost when something inside it waits for messages
static RingMenu* g_ring;
static LRESULT CALLBACK MenuProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    return g_ring && g_ring->Handle(message, wp, lp) ? 0 : DefWindowProcW(window, message, wp, lp);
}

static DWORD WINAPI Menu(void*) {
    SetThreadDescription(GetCurrentThread(), L"ring");
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    WNDCLASSW menu{};
    menu.hInstance = GetModuleHandleW(nullptr);
    menu.lpszClassName = L"FrostPointerMenu";
    menu.lpfnWndProc = MenuProc;
    RegisterClassW(&menu);
    {
        RingMenu ring;
        g_ring = &ring;
        // clicks go to whatever is below; the mouse hook keeps those that are meant for the ring
        g_menuWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, menu.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, menu.hInstance, nullptr);
        Pace pace;
        MSG m;
        ring.Warm();
        while (!g_quit) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            if (g_quit) break;
            ring.Cool();
            if (ring.Step()) pace.Wait();
            else MsgWaitForMultipleObjectsEx(0, nullptr, ring.Busy() ? 12 : ring.IsWarm() ? 5000 : INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        ring.Close();
        g_menuState = kClosed;
        g_ring = nullptr;
    }
    DestroyWindow(g_menuWindow);
    g_menuWindow = nullptr;
    UnregisterClassW(menu.lpszClassName, menu.hInstance);
    if (SUCCEEDED(co)) CoUninitialize();
    return 0;
}

static bool KeyDown(int key) { return GetAsyncKeyState(key) < 0; }

static bool ShortcutHeld() {
    const auto& s = g_settings;
    return !(g_excluded & kNoKeys) && s.menu && KeyDown(VK_CONTROL) == !!(s.menu & kMenuCtrl) && KeyDown(VK_SHIFT) == !!(s.menu & kMenuShift) && KeyDown(VK_MENU) == !!(s.menu & kMenuAlt) && !KeyDown(VK_LWIN) && !KeyDown(VK_RWIN);
}

// Only there while the keys of the shortcut are held or the ring is open
static HHOOK g_hook;
static int g_eaten;  // buttons whose press was kept back, so that their release is kept back too

static LRESULT CALLBACK MouseHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp != WM_MOUSEMOVE) {
        auto& info = *(MSLLHOOKSTRUCT*)lp;
        static double downAt;
        static bool opening;
        LPARAM at = MAKELPARAM(info.pt.x, info.pt.y);
        int button = wp == WM_LBUTTONDOWN || wp == WM_LBUTTONUP ? 1 : wp == WM_RBUTTONDOWN || wp == WM_RBUTTONUP ? 2 : wp == WM_MBUTTONDOWN || wp == WM_MBUTTONUP ? 4 : 0;
        bool down = wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN, open = MenuOpen();
        int side = HIWORD(info.mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
        if (wp == WM_XBUTTONDOWN || wp == WM_XBUTTONUP) {
            int bit = side == VK_XBUTTON1 ? 8 : 16;
            if (wp == WM_XBUTTONDOWN) {
                g_eaten &= ~bit;
                if (LaunchTool(BoundTool(side), info.pt)) { g_eaten |= bit; return 1; }
            } else if (g_eaten & bit) { g_eaten &= ~bit; return 1; }
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        int opener = g_settings.menu & kMenuRight ? 2 : 1;
        double moved = hypot(info.pt.x - g_menuX, info.pt.y - g_menuY);
        if (down) g_eaten &= ~button;  // a release that never came must not cost a later one
        if (button && !down && (g_eaten & button)) {
            g_eaten &= ~button;
            bool swipe = opening && button == opener && Now() - downAt > .22 && moved > 30;
            if (button == opener && opening) opening = false;
            else if (button == 1 && open) { PostMessageW(g_menuWindow, MENU_UP, 0, at); return 1; }
            if (swipe && open) PostMessageW(g_menuWindow, MENU_UP, 1, at);
            return 1;
        }
        if (open) {
            if (wp == WM_MOUSEWHEEL) {
                PostMessageW(g_menuWindow, MENU_WHEEL, (WPARAM)(INT_PTR)(short)HIWORD(info.mouseData), 0);
                return 1;
            }
            // the text field takes its own clicks
            RECT typing;
            if (HWND f = g_field; f && button && down && GetWindowRect(f, &typing) && PtInRect(&typing, info.pt)) return CallNextHookEx(nullptr, code, wp, lp);
            if (button && down) {
                opening = false;
                // the same click once more, on the same spot: that is the app's own Ctrl + click
                if (button == opener && moved < 6 && ShortcutHeld()) {
                    PostMessageW(g_menuWindow, MENU_CLOSE, 0, 0);
                    g_menuState = kClosed;
                    return CallNextHookEx(nullptr, code, wp, lp);
                }
                if (PostMessageW(g_menuWindow, button == 1 ? MENU_DOWN : button == 2 ? MENU_RIGHT : MENU_CLOSE, 0, at)) {
                    g_eaten |= button;
                    return 1;
                }
                g_menuState = kClosed;
            }
        } else if (down && button == opener && ShortcutHeld() && g_menuWindow) {
            HWND below = GetAncestor(WindowFromPoint(info.pt), GA_ROOT);
            if (!IsSystemPanel(below) && !IsClass(below, L"FrostPointerColor") && !IsClass(below, L"FrostPointerArea") && !IsClass(below, L"FrostPointerPanel") && !IsClass(below, L"FrostPointerPicture") && !(g_settings.skipFullscreen && IsFullscreen(GetForegroundWindow(), MonitorFromPoint(info.pt, MONITOR_DEFAULTTONEAREST)))) {
                g_menuX = info.pt.x, g_menuY = info.pt.y;
                g_menuBeat = Now();
                g_menuState = kAsked;
                if (PostMessageW(g_menuWindow, MENU_OPEN, 0, 0)) {
                    downAt = Now();
                    opening = true;
                    g_eaten |= button;
                    return 1;
                }
                g_menuState = kClosed;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

static void WatchClicks() {
    bool wanted = BoundTool(VK_XBUTTON1) >= 0 || BoundTool(VK_XBUTTON2) >= 0 || MenuOpen() || g_eaten || (g_settings.menu && (KeyDown(VK_CONTROL) || KeyDown(VK_MENU)));
    if (wanted && !g_hook) {
        g_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, GetModuleHandleW(nullptr), 0);
        if (g_menuWindow) PostMessageW(g_menuWindow, MENU_WARM, 0, 0);  // the ring may be wanted in a moment
    }
    else if (!wanted && g_hook) UnhookWindowsHookEx(g_hook), g_hook = nullptr;
}

static void OnButton(int bit, bool down) {
    // a click for the ring does not press the screen
    if (down && (MenuOpen() || g_eaten || (g_hook && ShortcutHeld()))) return;
    if (down) g_held |= bit, g_presses |= bit;
    else g_held &= ~bit;
    SetEvent(g_wake);
}
