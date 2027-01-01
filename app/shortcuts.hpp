#pragma once
// Owned by the input thread. Keep a key's id stable even when its tool changes.
enum { kLeftHalf = aCount, kRightHalf, kCenter, kTools, kFirstKey = 500 };
static constexpr UINT FP_BIND = WM_APP + 80;
static std::atomic<int> bindings[kTools]{};
enum { kNoEffects = 1, kNoKeys = 2 };
static std::atomic<bool> g_paused;
static std::atomic<int> g_excluded;
static HWND g_keyWindow;

// Keep paths distinct even for two apps sharing a file name. The ini file may be ANSI.
static std::wstring AppKey(const std::wstring& path) {
    std::wstring key;
    for (WCHAR c : path)
        for (int shift = 12; shift >= 0; shift -= 4)
            key += L"0123456789abcdef"[(towlower(c) >> shift) & 15];
    return key;
}

// And back again
static std::wstring AppPath(const std::wstring& key) {
    std::wstring path;
    for (size_t i = 0; i + 4 <= key.size(); i += 4) path += (WCHAR)wcstoul(key.substr(i, 4).c_str(), nullptr, 16);
    return path;
}

// Every app something has been said about: also those that do not run now
static std::vector<std::wstring> KnownApps() {
    std::vector<WCHAR> all(65000);
    std::vector<std::wstring> apps;
    GetPrivateProfileSectionW(L"apps", all.data(), (DWORD)all.size(), SettingsFile().c_str());
    for (const WCHAR* line = all.data(); *line; line += wcslen(line) + 1)
        if (std::wstring s = line; s.find(L'=') != std::wstring::npos && !(s.find(L'=') % 4) && _wtoi(s.c_str() + s.find(L'=') + 1)) apps.push_back(AppPath(s.substr(0, s.find(L'='))));
    return apps;
}

static int Exceptions(const std::wstring& path) {
    return path.empty() ? 0 : GetPrivateProfileIntW(L"apps", AppKey(path).c_str(), 0, SettingsFile().c_str()) & 3;
}

static bool RegisterToolKey(HWND window, int key) {
    return RegisterHotKey(window, kFirstKey + key, MOD_ALT | MOD_CONTROL | MOD_NOREPEAT, key);
}

// Windows sends foreground changes to the input thread. Release keys so the excluded app can use them.
static void UpdateApp() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    int flags = Exceptions(PathOf(pid)), before = g_excluded.exchange(flags);
    if ((flags ^ before) & kNoKeys) {
        for (int key : bindings) if (key >= '0') {
            if (flags & kNoKeys) UnregisterHotKey(g_keyWindow, kFirstKey + key);
            else if (!RegisterToolKey(g_keyWindow, key)) Log(L"Cannot restore shortcut %d", key);
        }
    }
    if (flags != before) SetEvent(g_wake);
}

static void CALLBACK ForegroundChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    UpdateApp();
}

static bool EffectsOff() { return g_paused || (g_excluded & kNoEffects); }

static void PauseEffects() {
    g_paused = !g_paused;
    SetEvent(g_wake);
}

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
    if (key >= '0' && !(g_excluded & kNoKeys) && !RegisterToolKey(window, key)) return false;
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
    if ((g_excluded & kNoKeys) || tool < 0 || tool >= kTools || !g_menuWindow || MenuOpen()) return false;
    HWND below = GetAncestor(WindowFromPoint(p), GA_ROOT);
    if ((below && below == g_panel) || IsSystemPanel(below) || IsClass(below, L"FrostPointerColor") || IsClass(below, L"FrostPointerPicture") || IsClass(below, L"FrostPointerArea") ||
        (g_settings.skipFullscreen && IsFullscreen(GetForegroundWindow(), MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST)))) return false;
    return PostMessageW(g_menuWindow, MENU_TOOL, tool, MAKELPARAM(p.x, p.y));
}

// Half of the screen, or its middle. Windows counts an unseen edge as part of a window; what is seen shall touch the edges
static void ArrangeWindow(const Target& t, int tool) {
    MONITORINFO mi{sizeof mi};
    RECT whole, seen;
    WINDOWPLACEMENT placed{sizeof placed};
    if (!t.app || t.small || !GetMonitorInfoW(t.monitor, &mi) || !GetWindowPlacement(t.window, &placed) || (tool != kCenter && !(t.Style() & WS_THICKFRAME))) { Tell(false, Say().failed); return; }
    if (IsZoomed(t.window)) {
        // the size it has when it is not maximised
        ShowWindow(t.window, SW_RESTORE);
        for (int i = 0; i < 20 && IsZoomed(t.window); i++) Sleep(10);
    }
    if (!GetWindowRect(t.window, &whole)) return;
    if (FAILED(DwmGetWindowAttribute(t.window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof seen))) seen = whole;
    RECT r = mi.rcWork;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (tool == kCenter) {
        int sw = std::min<int>(w, seen.right - seen.left), sh = std::min<int>(h, seen.bottom - seen.top);
        r.left += (w - sw) / 2, r.top += (h - sh) / 2, r.right = r.left + sw, r.bottom = r.top + sh;
    } else if (tool == kRightHalf) r.left += w / 2;
    else r.right = r.left + w / 2;
    r.left -= seen.left - whole.left, r.top -= seen.top - whole.top, r.right += whole.right - seen.right, r.bottom += whole.bottom - seen.bottom;
    if (!SetWindowPos(t.window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS))
        Tell(false, GetLastError() == ERROR_ACCESS_DENIED ? Say().denied : Say().failed);
}
