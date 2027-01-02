// The Windows side. Blood asks it what the mouse does, gives it the pictures of the pointer and of the blur, and says when
// the screen sinks in. The ring and its tools run on a thread of their own, from the files included here.
#include "common.hpp"
#include "gpu.hpp"
#include "shaders.hpp"
#include "pressed.hpp"
#include "apps.hpp"
#include "aside.hpp"
#include "text.hpp"
#include "easel.hpp"
#include "sites.hpp"
#include "liquid.hpp"
#include "color.hpp"
#include "area.hpp"
#include "picture.hpp"
#include "mini.hpp"
#include "shortcuts.hpp"
#include "ring.hpp"
#include "menu.hpp"
#include "panel.hpp"
#include "tray.hpp"

struct Input {
    double now, x, y, moved_at, dpi;
    int32_t held, presses;      // the buttons that press
    int32_t seen;               // the number of the pointer on screen, 0: a foreign one, -1: none
    int32_t over_panel, fullscreen, menu, reload, quit, paused;
};
struct Wishes {  // the settings that Blood needs
    double blur_strength, blur_length, blur_speed;
    int32_t blur, push_screen, press_pointer, transitions, white;
};

static constexpr int kIds[] = {32512, 32651, 32650, 32514, 32649, 32513, 32515, 32631, 32648, 32645, 32644, 32642, 32643, 32646, 32516, 32671, 32672};
static constexpr WCHAR kHostClass[] = L"FrostPointerHost";
static HANDLE g_threads[2];
static DWORD g_inputThread;
static HWND g_blur;
static UINT g_taskbar;
static std::unique_ptr<Screen> g_screen;

static void RestorePointers() { SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0); }

static void Inform(PCWSTR ar, PCWSTR en) {
    bool a = UseArabic();
    MessageBoxW(nullptr, a ? ar : en, L"Frost Pointer", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | (a ? MB_RTLREADING | MB_RIGHT : 0));
}

// Everything the mouse and the keyboard have done since the last look, in one go: a mouse can report a thousand times a second
static bool ReadInput(HRAWINPUT single, bool& slow) {
    alignas(8) static BYTE raw[16384];
    bool any = false, mouse = false;
    for (bool more = true; more; more = !single) {
        UINT size = sizeof raw, n = single ? GetRawInputData(single, RID_INPUT, raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 : GetRawInputBuffer((RAWINPUT*)raw, &size, sizeof(RAWINPUTHEADER));
        if (!n || n == (UINT)-1) break;
        if (!any) WatchClicks();
        any = true;
        auto* r = (RAWINPUT*)raw;
        for (UINT i = 0; i < n; i++, r = NEXTRAWINPUTBLOCK(r)) {
            if (r->header.dwType != RIM_TYPEMOUSE) continue;
            mouse = true;
            if (USHORT f = r->data.mouse.usButtonFlags) {
                bool swapped = GetSystemMetrics(SM_SWAPBUTTON);
                int left = swapped ? 2 : 1, right = swapped ? 1 : 2;
                if (f & RI_MOUSE_LEFT_BUTTON_DOWN) OnButton(left, true);
                if (f & RI_MOUSE_LEFT_BUTTON_UP) OnButton(left, false);
                if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) OnButton(right, true);
                if (f & RI_MOUSE_RIGHT_BUTTON_UP) OnButton(right, false);
            }
        }
    }
    POINT at;
    if (!mouse || !GetCursorPos(&at)) return any;
    double now = Now();
    AcquireSRWLockExclusive(&g_pathLock);
    g_path[g_pathCount++ % ARRAYSIZE(g_path)] = {(double)at.x, (double)at.y, now};
    ReleaseSRWLockExclusive(&g_pathLock);
    g_movedAt = now;
    static POINT was;
    slow = abs(at.x - was.x) + abs(at.y - was.y) < 4, was = at;
    static double wokenAt;
    if (now - wokenAt > .010) wokenAt = now, SetEvent(g_wake);
    return any;
}

static LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (g_taskbar && message == g_taskbar) Tray(NIM_ADD);
    switch (message) {
        case WM_SETTINGCHANGE:
            if (g_keyWindow) UpdateApp();
            // Windows loaded its own pointers again (0x2029: a new pointer size)
            if (wp == SPI_SETCURSORS || wp == 0x2029) g_reload = g_otherPointers = true, SetEvent(g_wake);
            break;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            g_screenChanged = g_reload = true;
            SetEvent(g_wake);
            break;
        case FP_BIND: {
            bool ok = Bind(window, (int)wp, (int)lp, true);
            WatchClicks();
            return ok;
        }
        case WM_HOTKEY: {
            POINT p;
            if (GetCursorPos(&p)) LaunchTool(BoundTool((int)wp - kFirstKey), p);
            return 0;
        }
        case FP_TRAY:
            if (LOWORD(lp) == WM_LBUTTONUP) OpenPanel();
            else if (LOWORD(lp) == WM_RBUTTONUP) ShowTrayMenu(window);
            return 0;
        case WM_CLOSE: Quit(); return 0;
        case WM_ENDSESSION:
            if (wp) BringAllBack(), RestorePointers();
            return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

static DWORD WINAPI Listen(void* ready) {
    SetThreadDescription(GetCurrentThread(), L"input");
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    WNDCLASSW c{};
    c.lpfnWndProc = HostProc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = kHostClass;
    RegisterClassW(&c);
    g_taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);
    // the keyboard only to know when Ctrl, Shift or Alt goes down
    RAWINPUTDEVICE devices[] = {{1, 2, RIDEV_INPUTSINK, g_host}, {1, 6, RIDEV_INPUTSINK, g_host}};
    if (g_host && !RegisterRawInputDevices(devices, 2, sizeof *devices)) DestroyWindow(g_host), g_host = nullptr;
    HWINEVENTHOOK foreground = nullptr;
    if (g_host) {
        g_keyWindow = g_host;
        foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, ForegroundChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
        UpdateApp();
        for (int i = 0; i < kTools; i++)
            if (!Bind(g_host, i, Setting((L"shortcut" + std::to_wstring(i)).c_str(), 0), false))
                Log(L"Shortcut unavailable for tool %d", i);
        WatchClicks();
    }
    SetEvent((HANDLE)ready);
    if (!g_host) return 1;
    for (bool on = true; on;) {
        MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        bool slow = false, any = ReadInput(nullptr, slow);
        // what came in meanwhile is taken one by one: Windows only lets the thread sleep when it has looked at everything
        for (MSG m; on && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) {
            if (m.message == WM_QUIT) on = false;
            else if (m.message == WM_INPUT) any |= ReadInput((HRAWINPUT)m.lParam, slow), DefWindowProcW(m.hwnd, m.message, m.wParam, m.lParam);
            else DispatchMessageW(&m);
        }
        // let some more movements come together; anything else is answered at once
        if (on && any) MsgWaitForMultipleObjectsEx(0, nullptr, slow ? 8 : 4, QS_ALLINPUT & ~(QS_RAWINPUT | QS_MOUSE | QS_KEY), 0);
    }
    if (foreground) UnhookWinEvent(foreground);
    if (g_hook) UnhookWindowsHookEx(g_hook), g_hook = nullptr;
    Tray(NIM_DELETE);
    DestroyWindow(g_host);
    return 0;
}

// Which of the pointers of Windows this is, 0: none
static int IdOf(HCURSOR cursor, double now) {
    static HCURSOR known[ARRAYSIZE(kIds)], last;
    static int lastId;
    static double lookedAt = -10;
    if (g_otherPointers.exchange(false)) lookedAt = -10;
    if (cursor == last && now - lookedAt < 3) return lastId;
    if (now - lookedAt >= 3) {
        lookedAt = now;
        for (size_t i = 0; i < ARRAYSIZE(kIds); i++) known[i] = LoadCursorW(nullptr, MAKEINTRESOURCEW(kIds[i]));
    }
    last = cursor, lastId = 0;
    for (size_t i = 0; i < ARRAYSIZE(kIds); i++)
        if (known[i] == cursor) { lastId = kIds[i]; break; }
    return lastId;
}

static HCURSOR MakePointer(const uint8_t* art, int size, int hotX, int hotY, bool icon) {
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB};
    uint8_t* out = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&out, nullptr, 0);
    if (!color) return nullptr;
    int stride = (size + 15) / 16 * 2;
    std::vector<BYTE> none((size_t)stride * size, 0);
    for (int i = 0; i < size * size; i++) {
        const uint8_t* p = art + (size_t)i * 4;
        int a = p[3];
        for (int c = 0; c < 3; c++) out[i * 4 + c] = a ? (BYTE)std::min(255, (p[c] * 255 + a / 2) / a) : 0;
        out[i * 4 + 3] = (BYTE)a;
        if (!a) none[i / size * stride + i % size / 8] |= 0x80 >> (i % size % 8);
    }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, none.data());
    ICONINFO info{icon, (DWORD)hotX, (DWORD)hotY, mask, color};
    HCURSOR made = mask ? (HCURSOR)CreateIconIndirect(&info) : nullptr;
    if (mask) DeleteObject(mask);
    DeleteObject(color);
    return made;
}

////////////////////////////////////////////////////////////////////////////////
// What Blood calls

extern "C" {

// The program starts itself a second time and only waits for it. However the second one ends, also when it crashes or is
// killed, the pointers of Windows and the windows of apps that were moved aside come back. 0: this is the second one
int32_t fp_guard() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    LoadSettings();
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    bool child = count >= 2 && !wcscmp(args[1], L"--run");
    bool updated = count == 3 && !wcscmp(args[1], L"--updated");
    DWORD older = updated ? wcstoul(args[2], nullptr, 10) : 0;
    if (child) Updates::waiter = count > 2 ? wcstoul(args[2], nullptr, 10) : 0, Updates::told = count > 3 ? wcstoul(args[3], nullptr, 10) : 0;
    LocalFree(args);
    if (child) return 0;
    HANDLE only = CreateMutexW(nullptr, FALSE, L"Local\\FrostPointer");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        Inform(L"البرنامج شغال. إعداداته وإغلاقه من أيقونته جنب الساعة.", L"Frost Pointer is already running. Its icon next to the clock has the settings and closes it.");
        return 1;
    }
    if (FindWindowW(L"FrostDarkPointerHost", nullptr)) {
        Inform(L"إضافة Frost Dark Pointer شغالة في Windhawk. أوقفها أول عشان ما يتعارضون، ثم شغل البرنامج.",
               L"The mod Frost Dark Pointer is running in Windhawk. Turn it off first, then start this again.");
        return 1;
    }
    std::wstring path = Myself(), line = L"\"" + path + L"\" --run " + std::to_wstring(GetCurrentProcessId());
    if (older) line += L" " + std::to_wstring(older);
    HANDLE newer = CreateEventW(nullptr, TRUE, FALSE, Updates::EventName(L"Install", GetCurrentProcessId()).c_str());
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    if (path.empty() || !CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 1;
    CloseHandle(pi.hThread);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);  // from here on it only waits
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hProcess);
    BringAllBack();
    RestorePointers();
    if (newer && WaitForSingleObject(newer, 0) == WAIT_OBJECT_0) {
        CloseHandle(only);  // the next one shall not think that this one still runs
        Updates::Replace(path);
    }
    return 1;
}

// 1: everything is ready
static bool g_blurSeen;  // something is on the window of the blur

int32_t fp_start() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    BringAllBack();  // in case it was ended the hard way last time
    g_movedAt = Now();
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_wake || !ready) return 0;
    WNDCLASSW c{};
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"FrostPointer";
    RegisterClassW(&c);
    c.lpszClassName = L"FrostPointerBlur";
    RegisterClassW(&c);
    g_blur = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, c.hInstance, nullptr);
    // kept out of the picture of the pressed screen, which lies right below it
    if (g_blur && !SetWindowDisplayAffinity(g_blur, WDA_EXCLUDEFROMCAPTURE)) Log(L"Blur stays in captures: %u", GetLastError());
    g_screen = std::make_unique<Screen>();
    SetThreadDescription(GetCurrentThread(), L"pointer");
    g_threads[0] = CreateThread(nullptr, 0, Listen, ready, 0, &g_inputThread);
    if (!g_threads[0]) return 0;
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
    g_threads[1] = CreateThread(nullptr, 0, Menu, nullptr, 0, nullptr);
    return g_host && g_blur && g_threads[1];
}

void fp_stop() {
    if (HWND w = g_panel) PostMessageW(w, WM_CLOSE, 0, 0);
    Quit();
    BringAllBack();
    PostThreadMessageW(g_inputThread, WM_QUIT, 0, 0);
    for (HANDLE t : g_threads)
        if (t) WaitForSingleObject(t, 3000);
    if (g_screen) g_screen->Close();
    if (g_blur) DestroyWindow(g_blur);
    RestorePointers();
}

void fp_wishes(Wishes* w) {
    const Settings& s = g_settings;
    *w = {s.blurStrength, s.blurLength, s.blurSpeed, s.blur, s.pushScreen, s.pressPointer, s.transitions, s.white};
}

// The pointers are there for the first time
void fp_started() { Updates::Started(); }

void fp_poll(Input* in) {
    static POINT last;
    static double looked = -10, heldAt;
    static bool full;
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    POINT at;
    if (GetCursorPos(&at)) last = at;
    at = last;
    int wanted = g_settings.bothButtons ? 3 : 1;
    double now = Now();
    in->now = now;
    in->x = at.x;
    in->y = at.y;
    in->dpi = GetDpiForSystem();
    in->moved_at = g_movedAt;
    in->presses = (g_presses.exchange(0) & wanted) != 0;
    // a release that was never told must not keep it pressed
    bool swapped = GetSystemMetrics(SM_SWAPBUTTON);
    int held = g_held & wanted;
    bool really = ((held & 1) && KeyDown(swapped ? VK_RBUTTON : VK_LBUTTON)) || ((held & 2) && KeyDown(swapped ? VK_LBUTTON : VK_RBUTTON));
    if (!held || really) heldAt = now;
    else if (now - heldAt > .2) g_held = held = 0;
    in->held = held != 0;
    if (g_screenChanged.exchange(false)) g_screen->Close();
    in->menu = MenuOpen();
    bool wishes = g_wishes.exchange(false);
    in->reload = g_reload.exchange(false) ? 1 : wishes ? 2 : 0;
    in->quit = g_quit;
    HWND front = nullptr;
    static double panelAt = -10;
    static bool panel;
    static POINT panelBy;
    if (in->presses || now - panelAt > (at.x != panelBy.x || at.y != panelBy.y ? .05 : .5)) panelBy = at, panelAt = now, panel = IsSystemPanel(front = GetForegroundWindow()) || IsSystemPanel(GetAncestor(WindowFromPoint(at), GA_ROOT));
    in->over_panel = panel;
    if (now - looked > .3 || in->presses) looked = now, full = g_settings.skipFullscreen && IsFullscreen(GetForegroundWindow(), MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST));
    bool off = EffectsOff();
    in->paused = off;
    in->fullscreen = full || off;
    // nobody is there, or something fills the screen: then the window of the blur goes too
    if (!g_blurSeen && (in->fullscreen || now - g_movedAt > 15) && IsWindowVisible(g_blur)) ShowWindow(g_blur, SW_HIDE);
    if (off) in->over_panel = 1, in->presses = in->held = 0;
    CURSORINFO ci{};
    ci.cbSize = sizeof ci;
    in->seen = -1;
    if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING)) in->seen = ci.hCursor ? IdOf(ci.hCursor, now) : 0;
}

// The last movements, oldest first
uint64_t fp_path(Sample* out, size_t room) {
    AcquireSRWLockShared(&g_pathLock);
    unsigned have = std::min<unsigned>({g_pathCount, (unsigned)ARRAYSIZE(g_path), (unsigned)room});
    for (unsigned i = 0; i < have; i++) out[i] = g_path[(g_pathCount - have + i) % ARRAYSIZE(g_path)];
    ReleaseSRWLockShared(&g_pathLock);
    return have;
}

// How many pixels the 64 x 64 square of a pointer takes
int32_t fp_pointer_px() {
    DWORD base = 32, cb = sizeof base;
    RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, nullptr, &base, &cb);
    return std::clamp((int)lround(base * GetDpiForSystem() / 96. * .85 * g_settings.size), 14, 256);
}

int32_t fp_give(int32_t id, const uint8_t* pixels, size_t length, int32_t size, int32_t hot_x, int32_t hot_y) {
    if (size <= 0 || length < (size_t)size * size * 4) return 0;
    HCURSOR cursor = MakePointer(pixels, size, hot_x, hot_y, false);
    if (!cursor) return 0;
    if (SetSystemCursor(cursor, (DWORD)id)) return 1;
    DestroyCursor(cursor);
    return 0;
}

void fp_blank(int32_t id) {
    BYTE keep[128], none[128]{};
    memset(keep, 255, sizeof keep);
    HCURSOR cursor = CreateCursor(nullptr, 0, 0, 32, 32, keep, none);
    if (cursor && !SetSystemCursor(cursor, (DWORD)id)) DestroyCursor(cursor);
}

// Some programs load the pointers of Windows again without telling anyone
int32_t fp_replaced(int32_t id, int32_t size) {
    ICONINFO info{};
    HCURSOR cursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(id));
    if (!cursor || !GetIconInfo(cursor, &info)) return 0;
    BITMAP bm{};
    GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof bm, &bm);
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return bm.bmWidth != size;
}

void fp_tray(const uint8_t* pixels, size_t length, int32_t size) {
    if (size <= 0 || length < (size_t)size * size * 4) return;
    g_icon = (HICON)MakePointer(pixels, size, 0, 0, true);
    Tray(NIM_ADD);
}

// The window of the blur keeps its size and stays there between two movements, seen through: when it gets a new size or comes back, Windows
// has to make a new surface for it, and a busy computer may show that before there is anything on it
static void BlurSeen(bool seen) {
    if (g_blurSeen == seen) return;
    g_blurSeen = seen;
    if (seen) SetPropW(g_blur, L"FrostSeen", (HANDLE)1);
    else RemovePropW(g_blur, L"FrostSeen");
}

// Shows the blur, w x h pixels, packed
int32_t fp_show(const uint8_t* pixels, size_t length, int32_t x, int32_t y, int32_t w, int32_t h) {
    static HDC dc;
    static HBITMAP bitmap;
    static BYTE* bits;
    static int width, height, wasW, wasH;
    if (w <= 0 || h <= 0 || length < (size_t)w * h * 4) return 0;
    if (w > width || h > height) {
        int nw = std::max({width, (w + 255) & ~255, 512}), nh = std::max({height, (h + 255) & ~255, 512});
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), nw, -nh, 1, 32, BI_RGB};
        if (!dc) dc = CreateCompatibleDC(nullptr);
        BYTE* fresh = nullptr;
        HBITMAP next = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&fresh, nullptr, 0);
        if (!next) return 0;
        SelectObject(dc, next);
        if (bitmap) DeleteObject(bitmap);
        bitmap = next, bits = fresh, width = nw, height = nh, wasW = nw, wasH = nh;
    }
    GdiFlush();
    // and nothing is left of the last one
    for (int i = 0; i < std::max(h, wasH); i++) {
        BYTE* row = bits + (size_t)i * width * 4;
        int has = i < h ? w : 0;
        if (has) memcpy(row, pixels + (size_t)i * w * 4, (size_t)w * 4);
        if (i < wasH && wasW > has) memset(row + (size_t)has * 4, 0, (size_t)(wasW - has) * 4);
    }
    RECT changed{0, 0, std::max(w, wasW), std::max(h, wasH)};
    wasW = w, wasH = h;
    bool there = IsWindowVisible(g_blur);
    if (!there) changed = {0, 0, width, height};
    POINT to{x, y}, corner{0, 0};
    SIZE size{width, height};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO info{sizeof info, nullptr, &to, &size, dc, &corner, 0, &blend, ULW_ALPHA, &changed};
    if (!UpdateLayeredWindowIndirect(g_blur, &info)) return 0;
    // above everything that has opened since the last movement
    if (!there || !g_blurSeen) SetWindowPos(g_blur, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    BlurSeen(true);
    return 1;
}

void fp_hide() {
    BLENDFUNCTION none{AC_SRC_OVER, 0, 0, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(g_blur, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &none, ULW_ALPHA)) ShowWindow(g_blur, SW_HIDE);
    BlurSeen(false);
}

// The screen that sinks in. 1 when it can be shown where the pointer is. press: somebody presses there now
int32_t fp_screen_ready(int32_t press) {
    POINT at;
    if (!GetCursorPos(&at)) return 0;
    if (press) {
        // the buttons of this program answer to a press themselves
        HWND below = GetAncestor(WindowFromPoint(at), GA_ROOT);
        if (IsClass(below, L"FrostPointer") && !(IsClass(below, kMiniClass) && !IsClass(below, kMiniBarClass))) return 0;
    }
    return g_screen->Ready(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), Now()) && !(press && g_screen->Hides(at));
}

// One picture of it. 0: it can't go on, 2: nothing had to be drawn
int32_t fp_screen_draw(double press) {
    POINT at;
    int done = GetCursorPos(&at) ? g_screen->Draw(at, (float)press, Now(), g_blur) : 0;
    if (!done) g_screen->Hide();
    return done;
}

void fp_screen_hide() { g_screen->Hide(); }

// 2: ready for the next press, 1: nothing is read while nobody is there, 0: nothing is kept either
void fp_screen_watch(int32_t how) {
    static bool given = false;  // the memory, back to Windows: once, when everything has come to rest
    if (how) given = false;
    if (!how) {
        if (g_screen->Opened()) g_screen->Close();
        if (!given) given = true, _heapmin(), SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    }
    else if (how == 1) { if (g_screen->Reading()) g_screen->Pause(); }
    else if (!g_screen->Reading()) fp_screen_ready(0);
}

// Waits until shortly before the screen shows the next picture
void fp_pace() {
    static Pace pace;
    pace.Wait();
}

// Waits until the mouse is used, or this many milliseconds
void fp_rest(int32_t ms) { MsgWaitForMultipleObjectsEx(1, &g_wake, (DWORD)ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE); }

}
