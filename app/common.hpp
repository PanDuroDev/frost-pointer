#pragma once
// What every part of the Windows side needs: the settings, the clock and what the threads tell each other
#include <windows.h>
#include <windowsx.h>
using QWORD = unsigned long long;  // the header for raw input wants it
#include <audiopolicy.h>
#include <bcrypt.h>
#include <d2d1_3.h>
#include <d2d1svg.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <dxgi1_3.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <urlmon.h>
#include <wincodec.h>
#include <winhttp.h>

// Windows' headers take these words for themselves
#undef small
#undef near
#undef far

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <malloc.h>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif

// Only a debugger sees these
static void Log(PCWSTR format, ...) {
    WCHAR text[600] = L"Frost Pointer: ";
    va_list a;
    va_start(a, format);
    _vsnwprintf_s(text + 15, 580, _TRUNCATE, format, a);
    va_end(a);
    OutputDebugStringW(text);
}

enum { kMenuCtrl = 1, kMenuShift = 2, kMenuAlt = 4, kMenuRight = 8 };
struct Settings {
    bool pushScreen = true, bothButtons = false, skipFullscreen = true, transitions = true, pressPointer = true, blur = true;
    bool white = false;
    int menu = kMenuCtrl, ringHide = 0, language = 0, theme = 0;  // language: 0 automatic, 1 Arabic, 2 English
    float dent = .15f, dentSize = 118, size = 1, blurStrength = .5f, blurLength = .04f, blurSpeed = 16, menuSize = 1;
} g_settings;

// Where the settings, the sites and their pictures are kept
static std::wstring DataFolder() {
    PWSTR local = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) path = std::wstring(local) + L"\\FrostPointer";
    CoTaskMemFree(local);
    if (!path.empty()) CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

static const std::wstring& SettingsFile() {
    static const std::wstring file = DataFolder() + L"\\settings.ini";
    return file;
}

static int Setting(PCWSTR name, int standard) { return (int)GetPrivateProfileIntW(L"frost", name, standard, SettingsFile().c_str()); }

static void LoadSettings() {
    auto num = [](PCWSTR name, int standard, int lo, int hi) { return (float)std::clamp(Setting(name, standard), lo, hi); };
    Settings s;
    s.pushScreen = Setting(L"pushScreen", 1);
    s.dent = num(L"dent", 50, 0, 200) * .003f;
    s.dentSize = num(L"dentSize", 190, 40, 800) * .62f;
    s.bothButtons = Setting(L"bothButtons", 0);
    s.skipFullscreen = Setting(L"skipFullscreen", 1);
    s.transitions = Setting(L"transitions", 1);
    s.pressPointer = Setting(L"pressPointer", 1);
    s.size = num(L"size", 100, 50, 300) / 100;
    s.blur = Setting(L"blur", 1);
    s.blurStrength = num(L"blurStrength", 50, 1, 100) / 100;
    s.blurLength = num(L"blurTime", 40, 10, 120) / 1000;
    s.blurSpeed = num(L"blurFrom", 16, 3, 200);
    s.menuSize = num(L"menuSize", 100, 70, 200) / 100;
    s.white = Setting(L"white", 0);
    s.ringHide = Setting(L"ringHide", 0);
    s.theme = Setting(L"theme", 0);
    s.menu = Setting(L"menu", kMenuCtrl) & 15;
    s.language = (int)num(L"language", 0, 0, 2);
    g_settings = s;
}

// The sites, one in every line. text stays ended with a zero
static void ReadSites(std::vector<WCHAR>& text) {
    HANDLE file = CreateFileW((DataFolder() + L"\\sites.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD got = 0;
    if (file == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(file, text.data(), (DWORD)((text.size() - 1) * sizeof(WCHAR)), &got, nullptr)) got = 0;
    text[got / sizeof(WCHAR)] = 0;
    CloseHandle(file);
}

static bool WriteSites(const std::wstring& all) {
    HANDLE file = CreateFileW((DataFolder() + L"\\sites.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD size = (DWORD)(all.size() * sizeof(WCHAR)), wrote = 0;
    bool ok = WriteFile(file, all.data(), size, &wrote, nullptr) && wrote == size;
    CloseHandle(file);
    return ok;
}

static double Now() {
    static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart / freq;
}

// Waits until shortly before the next refresh of the screen, so that what is drawn then is as new as possible.
// (DwmFlush can return at once, which would draw far more often than the screen shows.)
class Pace {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    double period = 1 / 60., refresh = 0, askedAt = -10;

   public:
    ~Pace() { if (timer) CloseHandle(timer); }

    void Wait() {
        double now = Now();
        if (now - askedAt > .5) {
            askedAt = now;
            DWM_TIMING_INFO info{};
            info.cbSize = sizeof info;
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &info)) && info.qpcRefreshPeriod) {
                period = std::clamp((double)info.qpcRefreshPeriod / f.QuadPart, 1 / 500., 1 / 24.);
                refresh = (double)info.qpcVBlank / f.QuadPart;
            }
        }
        double early = std::min(.005, period * .4);
        double next = refresh - early + ceil((now - refresh + early) / period) * period;
        if (next - now < period * .3) next += period;  // this refresh has been drawn already
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)((next - now) * 1e7);
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 100);
        else Sleep(8);
    }
};

struct Sample { double x, y, t; };

// Three threads: one only listens to the mouse, so that no movement is missed; the one of Blood draws; one shows the ring
static HANDLE g_wake;
static std::atomic<bool> g_otherPointers;  // Windows has been given others than it had
static HWND g_menuWindow;
static std::atomic<bool> g_quit, g_reload, g_wishes, g_screenChanged;
static HWND g_host;
static HICON g_icon;
static std::atomic<HWND> g_panel, g_panelGlass;  // the settings, and the glass that shows them

#define FP_VERSION L"1.4.1"
static std::atomic<int> g_held, g_presses;
static std::atomic<double> g_movedAt;
static SRWLOCK g_pathLock = SRWLOCK_INIT;
static Sample g_path[256];
static unsigned g_pathCount;

// Pieces of the small pictures on the buttons
#define EDGE "#FFFFFF"
#define DARK "#000000"

static std::string Fmt(const char* f, ...) {
    char b[1400];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}

static std::string Line(const std::string& d, const char* color, float w) {
    return "<path fill='none' stroke-linecap='round' stroke-linejoin='round' stroke='" + std::string(color) +
           Fmt("' stroke-width='%.2f' d='", w) + d + "'/>";
}
