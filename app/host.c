// The only part that talks to Windows. It decides nothing: it says what the mouse does and shows what it is given.
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif
// WM_SETTINGCHANGE brings this when the size of the pointer was changed in the settings
#define FP_RELOAD_SIZE 0x2029
#define FP_TRAY (WM_APP + 1)

typedef struct { double x, y, t; } Sample;
typedef struct {
    double now, x, y, moved_at, dpi;
    int32_t held, presses;      // the main button
    int32_t seen;               // the number of the pointer on screen, 0: a foreign one, -1: none
    int32_t over_panel, fullscreen, reload, quit, unused;
} Input;

static const WCHAR kHostClass[] = L"FrostPointerHost", kBlurClass[] = L"FrostPointerBlur";
static const int kIds[] = {32512, 32651, 32650, 32514, 32649, 32513, 32515, 32631, 32648, 32645, 32644, 32642, 32643, 32646, 32516, 32671, 32672};
#define COUNT ((int)(sizeof kIds / sizeof *kIds))

static SRWLOCK g_lock = SRWLOCK_INIT;
static Sample g_path[256];
static unsigned g_path_count;
static volatile LONG g_presses, g_reload, g_quit;
static double g_moved_at;  // guarded by g_lock
static HANDLE g_wake, g_thread;
static HWND g_host, g_blur;
static UINT g_taskbar;
static HICON g_icon;

static double Now(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

static BOOL Arabic(void) { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ARABIC; }

static void Say(const WCHAR* ar, const WCHAR* en) {
    BOOL a = Arabic();
    MessageBoxW(NULL, a ? ar : en, L"Frost Pointer", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | (a ? MB_RTLREADING | MB_RIGHT : 0));
}

static void Restore(void) { SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, 0); }

// The program starts itself a second time and only waits for it. However the second one ends, also when it crashes or is
// killed, the pointers of Windows come back. 0: this is the second one, 1: there is nothing more to do
int32_t fp_guard(void) {
    if (wcsstr(GetCommandLineW(), L"--run")) return 0;
    CreateMutexW(NULL, FALSE, L"Local\\FrostPointer");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        Say(L"البرنامج شغال. تقدر تقفله من أيقونته جنب الساعة.", L"Frost Pointer is already running. Its icon next to the clock closes it.");
        return 1;
    }
    if (FindWindowW(L"FrostDarkPointerHost", NULL)) {
        Say(L"إضافة Frost Dark Pointer شغالة في Windhawk. أوقفها أول عشان ما يتعارضون، ثم شغل البرنامج.",
            L"The mod Frost Dark Pointer is running in Windhawk. Turn it off first, then start this again.");
        return 1;
    }
    WCHAR path[1024], line[1100];
    DWORD n = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!n || n >= ARRAYSIZE(path)) return 1;
    wsprintfW(line, L"\"%s\" --run", path);
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(path, line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 1;
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hProcess);
    Restore();
    return 1;
}

static void Tray(DWORD what) {
    NOTIFYICONDATAW d = {.cbSize = sizeof d, .hWnd = g_host, .uID = 1, .uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP, .uCallbackMessage = FP_TRAY};
    d.hIcon = g_icon ? g_icon : LoadIconW(NULL, IDI_APPLICATION);
    lstrcpyW(d.szTip, L"Frost Pointer");
    Shell_NotifyIconW(what, &d);
}

static void Quit(void) {
    InterlockedExchange(&g_quit, 1);
    SetEvent(g_wake);
}

static void Mouse(HRAWINPUT handle) {
    RAWINPUT raw;
    UINT size = sizeof raw;
    if (GetRawInputData(handle, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1 || raw.header.dwType != RIM_TYPEMOUSE) return;
    static double woken;
    double now = Now();
    POINT at;
    if (GetCursorPos(&at)) {
        AcquireSRWLockExclusive(&g_lock);
        g_path[g_path_count++ % ARRAYSIZE(g_path)] = (Sample){at.x, at.y, now};
        g_moved_at = now;
        ReleaseSRWLockExclusive(&g_lock);
    }
    USHORT down = GetSystemMetrics(SM_SWAPBUTTON) ? RI_MOUSE_RIGHT_BUTTON_DOWN : RI_MOUSE_LEFT_BUTTON_DOWN;
    BOOL button = raw.data.mouse.usButtonFlags != 0;
    if (raw.data.mouse.usButtonFlags & down) InterlockedExchange(&g_presses, 1);
    if (button || now - woken > .006) woken = now, SetEvent(g_wake);
}

static LRESULT CALLBACK HostProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == g_taskbar && g_taskbar) Tray(NIM_ADD);
    switch (message) {
        case WM_INPUT: Mouse((HRAWINPUT)lp); break;
        case WM_SETTINGCHANGE:
            // Windows loaded its own pointers again
            if (wp == SPI_SETCURSORS || wp == FP_RELOAD_SIZE) InterlockedExchange(&g_reload, 1), SetEvent(g_wake);
            break;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED: InterlockedExchange(&g_reload, 1); SetEvent(g_wake); break;
        case FP_TRAY:
            if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_LBUTTONUP) {
                HMENU menu = CreatePopupMenu();
                POINT at;
                GetCursorPos(&at);
                AppendMenuW(menu, MF_STRING, 1, Arabic() ? L"إغلاق Frost Pointer" : L"Close Frost Pointer");
                SetForegroundWindow(window);
                if (TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, at.x, at.y, 0, window, NULL) == 1) Quit();
                DestroyMenu(menu);
            }
            return 0;
        case WM_CLOSE: Quit(); return 0;
        case WM_ENDSESSION: if (wp) Restore(); return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

// Its own thread, so that no movement is missed while a picture is being drawn
static DWORD WINAPI Listen(void* ready) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    WNDCLASSW c = {.lpfnWndProc = HostProc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = kHostClass};
    RegisterClassW(&c);
    g_taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, c.hInstance, NULL);
    RAWINPUTDEVICE mouse = {1, 2, RIDEV_INPUTSINK, g_host};
    if (g_host && !RegisterRawInputDevices(&mouse, 1, sizeof mouse)) DestroyWindow(g_host), g_host = NULL;
    SetEvent((HANDLE)ready);
    if (!g_host) return 1;
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_APP + 2) break;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    Tray(NIM_DELETE);
    DestroyWindow(g_host);
    return 0;
}

// 1: everything is ready
int32_t fp_start(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    g_moved_at = Now();
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!g_wake || !ready) return 0;
    WNDCLASSW c = {.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(NULL), .lpszClassName = kBlurClass};
    RegisterClassW(&c);
    g_blur = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kBlurClass, L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL,
                             c.hInstance, NULL);
    g_thread = CreateThread(NULL, 0, Listen, ready, 0, NULL);
    if (!g_thread) return 0;
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
    return g_host && g_blur;
}

void fp_stop(void) {
    if (g_host) PostMessageW(g_host, WM_APP + 2, 0, 0);
    if (g_thread) WaitForSingleObject(g_thread, 2000);
    if (g_blur) DestroyWindow(g_blur);
    Restore();
}

// The start menu and its like lie above every other window, so the blur would be hidden there
static BOOL IsSystemPanel(HWND window) {
    typedef BOOL(WINAPI * GetWindowBand_t)(HWND, DWORD*);
    static GetWindowBand_t get;
    static BOOL asked;
    if (!asked) asked = TRUE, get = (GetWindowBand_t)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowBand");
    DWORD band = 0;
    return window && get && get(window, &band) && band > 2;
}

static BOOL IsFullscreen(HWND window, POINT at) {
    QUERY_USER_NOTIFICATION_STATE state;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN) return TRUE;
    WCHAR name[64] = L"";
    MONITORINFO mi = {.cbSize = sizeof mi};
    RECT r;
    if (!window || !GetClassNameW(window, name, 64) || !wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW") || !GetWindowRect(window, &r) ||
        !GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &mi))
        return FALSE;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom &&
           (GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) != WS_CAPTION;
}

void fp_poll(Input* in) {
    static POINT last;
    static double looked = -10;
    static BOOL full;
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    POINT at;
    if (GetCursorPos(&at)) last = at;
    at = last;
    HWND front = GetForegroundWindow();
    in->now = Now();
    in->x = at.x;
    in->y = at.y;
    in->dpi = GetDpiForSystem();
    AcquireSRWLockShared(&g_lock);
    in->moved_at = g_moved_at;
    ReleaseSRWLockShared(&g_lock);
    in->held = GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) < 0;
    in->presses = InterlockedExchange(&g_presses, 0);
    in->reload = InterlockedExchange(&g_reload, 0);
    in->quit = g_quit;
    in->over_panel = IsSystemPanel(front) || IsSystemPanel(GetAncestor(WindowFromPoint(at), GA_ROOT));
    if (in->now - looked > .3) looked = in->now, full = IsFullscreen(front, at);
    in->fullscreen = full;
    CURSORINFO ci = {.cbSize = sizeof ci};
    in->seen = -1;
    if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING)) {
        in->seen = 0;
        for (int i = 0; i < COUNT; i++)
            if (ci.hCursor && ci.hCursor == LoadCursorW(NULL, MAKEINTRESOURCEW(kIds[i]))) { in->seen = kIds[i]; break; }
    }
}

// The last movements, oldest first
uint64_t fp_path(Sample* out, size_t room) {
    AcquireSRWLockShared(&g_lock);
    unsigned have = g_path_count < ARRAYSIZE(g_path) ? g_path_count : ARRAYSIZE(g_path);
    if (have > room) have = (unsigned)room;
    for (unsigned i = 0; i < have; i++) out[i] = g_path[(g_path_count - have + i) % ARRAYSIZE(g_path)];
    ReleaseSRWLockShared(&g_lock);
    return have;
}

// How many pixels the 64 x 64 square of a pointer takes
int32_t fp_pointer_px(void) {
    DWORD base = 32, cb = sizeof base;
    RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, NULL, &base, &cb);
    int px = (int)lround(base * GetDpiForSystem() / 96. * .85);
    return px < 14 ? 14 : px > 256 ? 256 : px;
}

static HCURSOR Make(const uint8_t* art, int size, int hot_x, int hot_y, BOOL icon) {
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB}};
    uint8_t* out = NULL;
    HBITMAP color = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void**)&out, NULL, 0);
    int stride = (size + 15) / 16 * 2;
    uint8_t* none = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)stride * size);
    HCURSOR made = NULL;
    if (color && none) {
        for (int i = 0; i < size * size; i++) {
            const uint8_t* p = art + (size_t)i * 4;
            int a = p[3];
            for (int c = 0; c < 3; c++) {
                int v = a ? (p[c] * 255 + a / 2) / a : 0;
                out[i * 4 + c] = (uint8_t)(v > 255 ? 255 : v);
            }
            out[i * 4 + 3] = (uint8_t)a;
            if (!a) none[i / size * stride + i % size / 8] |= 0x80 >> (i % size % 8);
        }
        HBITMAP mask = CreateBitmap(size, size, 1, 1, none);
        ICONINFO info = {icon, (DWORD)hot_x, (DWORD)hot_y, mask, color};
        if (mask) made = (HCURSOR)CreateIconIndirect(&info), DeleteObject(mask);
    }
    if (none) HeapFree(GetProcessHeap(), 0, none);
    if (color) DeleteObject(color);
    return made;
}

int32_t fp_give(int32_t id, const uint8_t* pixels, size_t length, int32_t size, int32_t hot_x, int32_t hot_y) {
    if (size <= 0 || length < (size_t)size * size * 4) return 0;
    HCURSOR cursor = Make(pixels, size, hot_x, hot_y, FALSE);
    if (!cursor) return 0;
    if (SetSystemCursor(cursor, (DWORD)id)) return 1;
    DestroyCursor(cursor);
    return 0;
}

void fp_blank(int32_t id) {
    BYTE keep[128], none[128] = {0};
    memset(keep, 255, sizeof keep);
    HCURSOR cursor = CreateCursor(NULL, 0, 0, 32, 32, keep, none);
    if (cursor && !SetSystemCursor(cursor, (DWORD)id)) DestroyCursor(cursor);
}

// Some programs load the pointers of Windows again without telling anyone
int32_t fp_replaced(int32_t id, int32_t size) {
    ICONINFO info;
    HCURSOR cursor = LoadCursorW(NULL, MAKEINTRESOURCEW(id));
    if (!cursor || !GetIconInfo(cursor, &info)) return 0;
    BITMAP bm = {0};
    GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof bm, &bm);
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return bm.bmWidth != size;
}

void fp_tray(const uint8_t* pixels, size_t length, int32_t size) {
    if (size <= 0 || length < (size_t)size * size * 4) return;
    HICON old = g_icon;
    g_icon = (HICON)Make(pixels, size, 0, 0, TRUE);
    Tray(old ? NIM_MODIFY : NIM_ADD);
    if (old) DestroyIcon(old);
}

// Shows the blur, w x h pixels, packed
int32_t fp_show(const uint8_t* pixels, size_t length, int32_t x, int32_t y, int32_t w, int32_t h) {
    static HDC dc;
    static HBITMAP bitmap;
    static uint8_t* bits;
    static int width, height;
    if (w <= 0 || h <= 0 || length < (size_t)w * h * 4) return 0;
    if (w > width || h > height) {
        int nw = w > width ? (w + 127) & ~127 : width, nh = h > height ? (h + 127) & ~127 : height;
        BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), nw, -nh, 1, 32, BI_RGB}};
        if (!dc) dc = CreateCompatibleDC(NULL);
        uint8_t* fresh = NULL;
        HBITMAP next = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&fresh, NULL, 0);
        if (!next) return 0;
        SelectObject(dc, next);
        if (bitmap) DeleteObject(bitmap);
        bitmap = next, bits = fresh, width = nw, height = nh;
    }
    for (int i = 0; i < h; i++) memcpy(bits + (size_t)i * width * 4, pixels + (size_t)i * w * 4, (size_t)w * 4);
    POINT to = {x, y}, corner = {0, 0};
    SIZE size = {w, h};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(g_blur, NULL, &to, &size, dc, &corner, 0, &blend, ULW_ALPHA)) return 0;
    if (!IsWindowVisible(g_blur)) SetWindowPos(g_blur, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return 1;
}

void fp_hide(void) { ShowWindow(g_blur, SW_HIDE); }

// Waits until shortly before the screen shows the next picture
void fp_pace(void) {
    static HANDLE timer;
    static double period = 1 / 60., refresh, asked = -10;
    double now = Now();
    if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (now - asked > .5) {
        asked = now;
        DWM_TIMING_INFO info = {.cbSize = sizeof info};
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        if (SUCCEEDED(DwmGetCompositionTimingInfo(NULL, &info)) && info.qpcRefreshPeriod) {
            period = fmin(1 / 24., fmax(1 / 500., (double)info.qpcRefreshPeriod / (double)f.QuadPart));
            refresh = (double)info.qpcVBlank / (double)f.QuadPart;
        }
    }
    double early = fmin(.005, period * .4), next = refresh - early + ceil((now - refresh + early) / period) * period;
    if (next - now < period * .3) next += period;  // this one has been drawn already
    LARGE_INTEGER due = {.QuadPart = -(LONGLONG)((next - now) * 1e7)};
    if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, 100);
    else Sleep(8);
}

// Waits until the mouse is used, or this many milliseconds
void fp_rest(int32_t ms) { MsgWaitForMultipleObjectsEx(1, &g_wake, (DWORD)ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE); }
