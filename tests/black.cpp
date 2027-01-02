// Looks at every picture of the desktop while the real program draws its blur and lets the screen sink in, and counts the pictures with a
// black box in them. Both windows are left out of pictures; when Windows paints one black instead, the hollow, which is drawn from such a
// picture, is black as well. Only for GitHub's computers: it moves the mouse
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;

static const RECT kPage{100, 60, 1700, 960};
static HWND g_page;
static int g_beat;
static bool g_down;

static LRESULT CALLBACK Page(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT all{0, 0, 1600, 900}, mark{0, 890, 1600, 900};
        FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
        HBRUSH b = CreateSolidBrush(RGB(120 + g_beat * 7 % 100, 180, 220));
        FillRect(dc, &mark, b), DeleteObject(b);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static double Now() {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t), QueryPerformanceFrequency(&f);
    return (double)t.QuadPart / f.QuadPart;
}
static void Mouse(DWORD flags, double x = 0, double y = 0) {
    INPUT i{};
    i.type = INPUT_MOUSE, i.mi.dwFlags = flags;
    if (flags & MOUSEEVENTF_MOVE) i.mi.dwFlags |= MOUSEEVENTF_ABSOLUTE, i.mi.dx = (LONG)(x * 65536 / GetSystemMetrics(0)) + 1, i.mi.dy = (LONG)(y * 65536 / GetSystemMetrics(1)) + 1;
    SendInput(1, &i, sizeof i);
}
static void Button(bool down) {
    if (g_down != down) Mouse(down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
    g_down = down;
}

// How much of the page is black, and where
static int Black(const BYTE* px, size_t pitch, RECT& where) {
    int n = 0;
    where = {9999, 9999, 0, 0};
    for (int y = kPage.top + 4; y < kPage.bottom - 16; y += 4)
        for (int x = kPage.left + 4; x < kPage.right - 4; x += 4) {
            const BYTE* p = px + y * pitch + x * 4;
            if (p[0] < 24 && p[1] < 24 && p[2] < 24) n++, where = {std::min<LONG>(where.left, x), std::min<LONG>(where.top, y), std::max<LONG>(where.right, x), std::max<LONG>(where.bottom, y)};
        }
    return n;
}
static void Save(const char* name, const BYTE* px, size_t pitch, int w, int h) {
    BITMAPFILEHEADER f{0x4D42, (DWORD)(54 + w * h * 4), 0, 0, 54};
    BITMAPINFOHEADER b{40, w, -h, 1, 32};
    if (FILE* o = fopen(name, "wb")) {
        fwrite(&f, sizeof f, 1, o), fwrite(&b, sizeof b, 1, o);
        for (int y = 0; y < h; y++) fwrite(px + y * pitch, 4, w, o);
        fclose(o);
    }
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    puts("looking for black boxes");
    DEVMODEW mode{};
    mode.dmSize = sizeof mode, mode.dmPelsWidth = 1920, mode.dmPelsHeight = 1080, mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    printf("screen size: %ld\n", ChangeDisplaySettingsW(&mode, 0));
    Sleep(2500);
    if (GetSystemMetrics(0) < 1800) { puts("FAIL  the screen is too small"); return 1; }
    WNDCLASSW c{};
    c.lpfnWndProc = Page, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BlackPage";
    RegisterClassW(&c);
    g_page = CreateWindowExW(WS_EX_TOPMOST, c.lpszClassName, L"", WS_POPUP | WS_VISIBLE, kPage.left, kPage.top, 1600, 900, nullptr, nullptr, c.hInstance, nullptr);
    SetForegroundWindow(g_page);
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<IDXGIOutput> some;
    ComPtr<IDXGIOutput1> output;
    CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    for (UINT i = 0; !some && factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; i++) adapter->EnumOutputs(0, &some);
    if (!some) { puts("FAIL  no screen"); return 1; }
    some.As(&output);
    puts("found the screen");
    D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
    ComPtr<IDXGIOutputDuplication> copy;
    ComPtr<ID3D11Texture2D> read;
    int W = GetSystemMetrics(0), H = GetSystemMetrics(1);
    D3D11_TEXTURE2D_DESC td{(UINT)W, (UINT)H, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ};
    device->CreateTexture2D(&td, nullptr, &read);
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    BYTE* bits = nullptr;
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0));

    printf("ready, %d x %d, bits %d, texture %d\n", W, H, bits != nullptr, read != nullptr);
    const char* names[] = {"short movements", "movements with the button down", "clicks", "clicks, read anew each time", "round and round", "fast movements of every size", "at rest after a movement",
                           "short movements on a busy computer", "clicks on a busy computer", "fast movements on a busy computer", "clicks while moving on a busy computer"};
    int bad = 0;
    for (int round = 0; round < 11; round++) {
        // the computer has more to do than it can, and the graphics too
        int part = round == 7 ? 0 : round == 8 ? 2 : round == 9 ? 5 : round == 10 ? 1 : round;
        std::atomic<bool> enough{round < 7};
        std::vector<std::thread> load;
        if (!enough) {
            for (unsigned i = 0; i < std::thread::hardware_concurrency(); i++) load.emplace_back([&] { volatile double v = 1; while (!enough) v = v * 1.0000001 + 1; });
            load.emplace_back([&] {
                ComPtr<ID3D11Device> d;
                ComPtr<ID3D11DeviceContext> c;
                if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c))) return;
                D3D11_TEXTURE2D_DESC big{4096, 4096, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
                ComPtr<ID3D11Texture2D> a, b;
                d->CreateTexture2D(&big, nullptr, &a), d->CreateTexture2D(&big, nullptr, &b);
                while (!enough) { c->CopyResource(a.Get(), b.Get()); c->Flush(); Sleep(8); }
            });
        }
        int pictures = 0, black = 0, shots = 0, shotBlack = 0, firsts = 0, firstBlack = 0, firstOld = 0, said = 0;
        double from = Now(), turn = 0, x = 900, y = 500, shotAt = 0;
        int step = -1;
        copy.Reset();
        double lasts = part == 5 ? 30 : part == 6 ? 24 : 12;
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        while (Now() - from < lasts) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            double t = Now() - from, beat = part == 2 || part == 3 ? .5 : .45;
            int now = (int)(t / beat);
            double into = t - now * beat;
            if (part == 4) Mouse(MOUSEEVENTF_MOVE, 900 + 300 * cos(t * 13), 500 + 300 * sin(t * 13));
            else if (part == 5) {
                // hardly two strokes alike, so that the blur changes its size all the time
                double wide = 80 + 620 * fabs(sin(t * .37)), high = 30 + 330 * fabs(sin(t * .53)), pace = 8 + 9 * fabs(sin(t * .21));
                if (fmod(t, 2.3) < 1.9) Mouse(MOUSEEVENTF_MOVE, 900 + wide * cos(t * pace), 500 + high * sin(t * pace * 1.3));
            }
            else if (part == 6) { if (t < .5) Mouse(MOUSEEVENTF_MOVE, 900 + 300 * cos(t * 13), 500 + 300 * sin(t * 13)); }
            else if (part < 2) {
                // away, and a rest: the blur comes and goes
                if (now != step) Button(part == 1);
                double way = std::min(into / .16, 1.), a = (now % 8) * .8, b = ((now + 1) % 8) * .8, r = 260;
                Mouse(MOUSEEVENTF_MOVE, 900 + r * 2 * (cos(a) * (1 - way) + cos(b) * way), 500 + r * (sin(a * 2) * (1 - way) + sin(b * 2) * way));
                if (into > .3) Button(false);
            } else {
                if (now != step) { if (part == 3) copy.Reset(); Mouse(MOUSEEVENTF_MOVE, 500 + now * 157 % 800, 300 + now * 91 % 400), Button(true); }
                if (into > .22) Button(false);
            }
            step = now;
            g_beat++, InvalidateRect(g_page, nullptr, FALSE), UpdateWindow(g_page);
            bool first = !copy;
            if (first && FAILED(output->DuplicateOutput(device.Get(), &copy))) { Sleep(20); continue; }
            auto look = [&](const char* how, const BYTE* px, size_t pitch) {
                RECT w;
                int n = Black(px, pitch, w);
                if (n < 40) return false;
                if (said++ < 4) {
                    printf("      %s: %s, %.2f s, %ld %ld %ld x %ld, button %d\n", names[round], how, into, w.left, w.top, w.right - w.left + 4, w.bottom - w.top + 4, g_down);
                    char name[260];
                    sprintf(name, "%s/black-%d-%d.bmp", argc > 1 ? argv[1] : ".", round, said);
                    if (said < 3) Save(name, px, pitch, W, H);
                }
                return true;
            };
            DXGI_OUTDUPL_FRAME_INFO info{};
            ComPtr<IDXGIResource> resource;
            HRESULT hr = copy->AcquireNextFrame(first ? 60 : 8, &info, &resource);
            if (SUCCEEDED(hr)) {
                ComPtr<ID3D11Texture2D> tex;
                resource.As(&tex);
                if (info.LastPresentTime.QuadPart || first) {
                    context->CopyResource(read.Get(), tex.Get());
                    D3D11_MAPPED_SUBRESOURCE map;
                    if (SUCCEEDED(context->Map(read.Get(), 0, D3D11_MAP_READ, 0, &map))) {
                        bool is = (!first || info.LastPresentTime.QuadPart) && look(first ? "first picture" : "picture", (BYTE*)map.pData, map.RowPitch);
                        pictures++, black += is;
                        if (first) firsts++, firstBlack += is, firstOld += !info.LastPresentTime.QuadPart;
                        context->Unmap(read.Get(), 0);
                    }
                }
                copy->ReleaseFrame();
            } else if (hr != DXGI_ERROR_WAIT_TIMEOUT) copy.Reset();
            if (Now() - shotAt > .05) {
                shotAt = Now();
                BitBlt(dc, 0, 0, W, H, screen, 0, 0, SRCCOPY);
                GdiFlush();
                shots++, shotBlack += look("screenshot", bits, (size_t)W * 4);
            }
        }
        Button(false);
        enough = true;
        for (auto& t : load) t.join();
        bad += black + shotBlack;
        printf("%s  no black box: %s  (%d of %d pictures, %d of %d screenshots; of %d first pictures %d black, %d without a time)\n", black + shotBlack ? "FAIL" : "ok  ", names[round], black, pictures, shotBlack, shots, firsts, firstBlack, firstOld);
        fflush(stdout);
        Sleep(500);
    }
    return bad != 0;
}
