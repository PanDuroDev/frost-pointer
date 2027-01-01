#pragma once
// A small live window of an app that floats above everything and passes the mouse on to the app.
// Browsers stop drawing a window that is covered completely. So the real window moves aside meanwhile, with a single column of
// pixels left on the screen, and comes back to its place afterwards.

static constexpr WCHAR kHomeX[] = L"FrostPointerX", kHomeY[] = L"FrostPointerY";

static HWND FindMini(HWND source) {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kMiniClass, nullptr));)
        if (GetPropW(w, L"Source") == (HANDLE)source) return w;
    return nullptr;
}

// The place is kept on the window itself, so that it is also found after a crash. Bit 0 of y: was on top already
static void PutAside(HWND w) {
    RECT r;
    if (!GetWindowRect(w, &r) || GetPropW(w, kHomeX)) return;
    int edge = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(MonitorFromPoint({edge - 1, r.top}, MONITOR_DEFAULTTONEAREST), &mi)) return;
    SetPropW(w, kHomeX, (HANDLE)(INT_PTR)(r.left + 0x100000));
    SetPropW(w, kHomeY, (HANDLE)(INT_PTR)((r.top + 0x100000) * 2 + !!(GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOPMOST)));
    SetWindowPos(w, HWND_TOPMOST, mi.rcMonitor.right - 1, std::clamp(r.top, mi.rcMonitor.top, mi.rcMonitor.bottom - 60), 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

static void BringBack(HWND w, bool place = true) {
    INT_PTR x = (INT_PTR)RemovePropW(w, kHomeX), y = (INT_PTR)RemovePropW(w, kHomeY);
    if (x) SetWindowPos(w, y & 1 ? HWND_TOPMOST : HWND_NOTOPMOST, (int)(x - 0x100000), (int)(y / 2 - 0x100000), 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | (place ? 0 : SWP_NOMOVE));
}

static BOOL CALLBACK BringBackOne(HWND w, LPARAM) {
    if (GetPropW(w, kHomeX)) BringBack(w);
    // versions before 1.7 could make windows see-through
    if (GetPropW(w, L"FrostPointerGlass") && !IsHungAppWindow(w)) {
        SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA);
        SetWindowLongW(w, GWL_EXSTYLE, GetWindowLongW(w, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        RemovePropW(w, L"FrostPointerGlass");
    }
    return TRUE;
}

static void BringAllBack() { EnumWindows(BringBackOne, 0); }
