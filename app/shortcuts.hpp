#pragma once
// Owned by the input thread. Keep a key's id stable even when its tool changes.
enum { kLeftHalf = aCount, kRightHalf, kCenter, kTools, kFirstKey = 500 };
static int bindings[kTools]{};

static bool ValidKey(int key) {
    return !key || key == VK_XBUTTON1 || key == VK_XBUTTON2 ||
           (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9');
}

static int BoundTool(int key) {
    for (int i = 0; i < kTools; i++) if (key && bindings[i] == key) return i;
    return -1;
}

static bool Bind(HWND window, int tool, int key, bool save) {
    if (tool < 0 || tool >= kTools || !ValidKey(key)) return false;
    int old = bindings[tool];
    if (old == key) return true;
    if (BoundTool(key) >= 0) return false;
    if (key >= '0' && !RegisterHotKey(window, kFirstKey + key, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, key)) return false;
    auto name = L"shortcut" + std::to_wstring(tool);
    if (save && !WritePrivateProfileStringW(L"frost", name.c_str(), std::to_wstring(key).c_str(), SettingsFile().c_str())) {
        if (key >= '0') UnregisterHotKey(window, kFirstKey + key);
        return false;
    }
    if (old >= '0') UnregisterHotKey(window, kFirstKey + old);
    bindings[tool] = key;
    return true;
}

static bool LaunchTool(int tool, POINT p) {
    if (tool < 0 || tool >= kTools || !g_menuWindow || MenuOpen()) return false;
    HWND below = GetAncestor(WindowFromPoint(p), GA_ROOT);
    if (IsSystemPanel(below) || IsClass(below, L"FrostPointerColor") || IsClass(below, L"FrostPointerArea") ||
        (g_settings.skipFullscreen && IsFullscreen(GetForegroundWindow(), MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST)))) return false;
    return PostMessageW(g_menuWindow, MENU_TOOL, tool, MAKELPARAM(p.x, p.y));
}

static void ArrangeWindow(const Target& t, int tool) {
    MONITORINFO mi{sizeof mi};
    if (!t.app || t.small || !IsWindow(t.window) || !GetMonitorInfoW(t.monitor, &mi)) return;
    RECT r = mi.rcWork, old;
    if (!GetWindowRect(t.window, &old)) return;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (tool == kCenter) {
        w = std::min<LONG>(w, old.right - old.left);
        h = std::min<LONG>(h, old.bottom - old.top);
        r.left += (r.right - r.left - w) / 2;
        r.top += (r.bottom - r.top - h) / 2;
    } else {
        if (!(t.Style() & WS_THICKFRAME)) return;
        if (tool == kRightHalf) r.left += w / 2;
        w = r.right - r.left - (tool == kLeftHalf ? (w + 1) / 2 : 0);
    }
    if (IsZoomed(t.window)) ShowWindowAsync(t.window, SW_RESTORE);
    if (!SetWindowPos(t.window, nullptr, r.left, r.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS))
        Tell(false, Say().failed);
}
