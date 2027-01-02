// Uses every tool of the ring the way a person does: a real mouse, a real keyboard and a real window of another program.
// Saves a picture of every step. Only for GitHub's computers: it clicks, types, copies and takes pictures of the screen.
#include "../app/host.cpp"

static int g_bad;
static std::wstring g_out;

static std::string Utf8(const std::wstring& s) {
    std::string r(s.size() * 3 + 1, 0);
    r.resize(std::max(0, WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), (int)r.size(), nullptr, nullptr)));
    return r;
}

static void Check(const char* name, bool ok, const std::string& detail = "") {
    printf("%s  %s  (%s)\n", ok ? "ok  " : "FAIL", name, detail.c_str());
    fflush(stdout);
    if (!ok) g_bad++;
}

template <class F> static int WaitFor(int ms, F what) {
    double from = Now();
    while ((Now() - from) * 1000 < ms) {
        if (what()) return (int)((Now() - from) * 1000);
        Sleep(5);
    }
    return -1;
}

static void Mouse(DWORD flags, int x = 0, int y = 0, int data = 0) {
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi.dwFlags = flags;
    i.mi.mouseData = (DWORD)data;
    i.mi.dx = MulDiv(x, 65535, GetSystemMetrics(SM_CXSCREEN) - 1);
    i.mi.dy = MulDiv(y, 65535, GetSystemMetrics(SM_CYSCREEN) - 1);
    if (!SendInput(1, &i, sizeof i)) Check("the mouse can be moved", false);
}
static void Move(POINT p) { Mouse(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE, p.x, p.y); Sleep(30); }
static void Glide(POINT a, POINT b) {
    for (int i = 0; i <= 20; i++) Move({a.x + (b.x - a.x) * i / 20, a.y + (b.y - a.y) * i / 20});
}
static void Key(WORD key, bool down) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = key;
    i.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &i, sizeof i);
    Sleep(30);
}
static void Type(PCWSTR text) {
    for (; *text; text++)
        for (DWORD up : {0ul, (DWORD)KEYEVENTF_KEYUP}) {
            INPUT i{};
            i.type = INPUT_KEYBOARD;
            i.ki.wScan = *text;
            i.ki.dwFlags = KEYEVENTF_UNICODE | up;
            SendInput(1, &i, sizeof i);
            Sleep(8);
        }
}
static void Click(POINT p) {
    Move(p);
    Sleep(150);
    Mouse(MOUSEEVENTF_LEFTDOWN);
    Sleep(60);
    Mouse(MOUSEEVENTF_LEFTUP);
}

// The windows of this program keep themselves out of pictures. For one picture they are let in
static BOOL CALLBACK LetIn(HWND w, LPARAM in) {
    DWORD pid;
    GetWindowThreadProcessId(w, &pid);
    WCHAR name[64] = L"";
    GetClassNameW(w, name, 64);
    if (pid == GetCurrentProcessId() && !wcsncmp(name, L"FrostPointer", 12)) {
        DWORD now = 0;
        if (in && GetWindowDisplayAffinity(w, &now) && now == WDA_EXCLUDEFROMCAPTURE) SetPropW(w, L"WasOut", (HANDLE)1), SetWindowDisplayAffinity(w, WDA_NONE);
        if (!in && RemovePropW(w, L"WasOut")) SetWindowDisplayAffinity(w, WDA_EXCLUDEFROMCAPTURE);
    }
    return TRUE;
}

struct Picture { int w = 0, h = 0; std::vector<DWORD> px; DWORD At(int x, int y) const { return px[(size_t)y * w + x] & 0xFFFFFF; } };
static Picture Look(bool with = true) {
    Picture p;
    p.w = GetSystemMetrics(SM_CXSCREEN), p.h = GetSystemMetrics(SM_CYSCREEN);
    p.px.resize((size_t)p.w * p.h);
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), p.w, -p.h, 1, 32, BI_RGB};
    void* bits;
    HBITMAP map = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, map);
    if (with) EnumWindows(LetIn, 1), DwmFlush(), DwmFlush();
    BitBlt(dc, 0, 0, p.w, p.h, screen, 0, 0, SRCCOPY | CAPTUREBLT);
    if (with) EnumWindows(LetIn, 0);
    GdiFlush();
    memcpy(p.px.data(), bits, p.px.size() * 4);
    SelectObject(dc, old);
    DeleteObject(map);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return p;
}
static void Save(const Picture& p, PCWSTR name) {
    BITMAPINFOHEADER b{sizeof b, p.w, -p.h, 1, 32};
    BITMAPFILEHEADER f{0x4D42, (DWORD)(54 + p.px.size() * 4), 0, 0, 54};
    if (FILE* out = _wfopen((g_out + L"\\" + name + L".bmp").c_str(), L"wb")) {
        fwrite(&f, 14, 1, out), fwrite(&b, 40, 1, out), fwrite(p.px.data(), 4, p.px.size(), out);
        fclose(out);
    }
}
static void Shoot(PCWSTR name) { Save(Look(), name); }

static std::wstring Clipboard() {
    std::wstring text;
    if (!OpenClipboard(nullptr)) return text;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) text = (PCWSTR)GlobalLock(h), GlobalUnlock(h);
    CloseClipboard();
    return text;
}
static void ClearClipboard() {
    if (OpenClipboard(nullptr)) EmptyClipboard(), CloseClipboard();
}

////////////////////////////////////////////////////////////////////////////////
// The other program: a page with text and colours

static LRESULT CALLBACK PageProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DESTROY) PostQuitMessage(0);
    if (m != WM_PAINT) return DefWindowProcW(w, m, wp, lp);
    PAINTSTRUCT p;
    HDC dc = BeginPaint(w, &p);
    RECT all;
    GetClientRect(w, &all);
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    COLORREF colors[] = {RGB(255, 92, 92), RGB(64, 156, 255), RGB(255, 196, 57), RGB(70, 200, 130), RGB(170, 110, 255), RGB(28, 31, 42)};
    for (int i = 0; i < 24; i++) {
        RECT r{20 + i % 6 * 125, 150 + i / 6 * 100, 130 + i % 6 * 125, 235 + i / 6 * 100};
        HBRUSH b = CreateSolidBrush(colors[(i + i / 6) % 6]);
        FillRect(dc, &r, b);
        DeleteObject(b);
    }
    HFONT font = CreateFontW(-28, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, font);
    TextOutW(dc, 24, 24, L"Order 48213 was sent today", 26);
    TextOutW(dc, 24, 70, L"Second line of text", 19);
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(w, &p);
    return 0;
}
static int Page() {
    WNDCLASSW c{};
    c.lpszClassName = L"TestPage";
    c.lpfnWndProc = PageProc;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&c);
    CreateWindowExW(0, c.lpszClassName, L"Test page", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 120, 60, 800, 620, nullptr, nullptr, nullptr, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}

// A sound that only remembers what it was told: GitHub's computers have no sound
struct Sound : ISimpleAudioVolume {
    float level = .6f;
    STDMETHODIMP QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP SetMasterVolume(float v, LPCGUID) override { level = v; return S_OK; }
    STDMETHODIMP GetMasterVolume(float* v) override { *v = level; return S_OK; }
    STDMETHODIMP SetMute(BOOL, LPCGUID) override { return S_OK; }
    STDMETHODIMP GetMute(BOOL* m) override { *m = FALSE; return S_OK; }
};

static bool OpenRing(POINT at) {
    Move(at);
    Sleep(200);
    Key(VK_CONTROL, true);
    Sleep(60);
    Click(at);
    Key(VK_CONTROL, false);
    int ms = WaitFor(3000, [] { return g_ring && g_ring->shown && g_ring->open; });
    Sleep(900);
    return ms >= 0;
}
static POINT ButtonOf(int action) {
    float a = g_ring->where[action];
    return {g_ring->middle.x + (LONG)lroundf(85 * g_ring->scale * sinf(a)), g_ring->middle.y - (LONG)lroundf(85 * g_ring->scale * cosf(a))};
}
static POINT SiteOf(int i) {
    float a = g_ring->SiteAngle(i), r = RingMenu::kSiteMiddle * g_ring->scale;
    return {g_ring->middle.x + (LONG)lroundf(r * sinf(a)), g_ring->middle.y - (LONG)lroundf(r * cosf(a))};
}
// Opens the ring over the page and clicks one of its buttons
static bool Use(POINT at, int action) {
    if (!OpenRing(at) || !g_ring->can[action]) return false;
    Click(ButtonOf(action));
    return true;
}
static std::string Said() { return Utf8(g_ring->note); }

static std::vector<BYTE> Bytes(const std::wstring& path) {
    std::vector<BYTE> all;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        BYTE some[65536];
        for (size_t n; (n = fread(some, 1, sizeof some, f));) all.insert(all.end(), some, some + n);
        fclose(f);
    }
    return all;
}
static void WriteAll(const std::wstring& path, const std::vector<BYTE>& all) {
    if (FILE* f = _wfopen(path.c_str(), L"wb")) fwrite(all.data(), 1, all.size(), f), fclose(f);
}

static std::string Answer(const std::string& tag, const std::vector<BYTE>& file, const std::string& more = "", const std::string& from = "PanDuroDev") {
    return "{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":" + (more == "pre" ? "true" : "false") + ",\"assets\":[{\"name\":\"frost-pointer.exe\",\"state\":\"uploaded\",\"size\":" + std::to_string(file.size()) +
           ",\"digest\":\"" + Utf8(Updates::Digest(file)) + "\",\"browser_download_url\":\"https://github.com/" + from + "/frost-pointer/releases/download/" + tag + "/frost-pointer.exe\"}]}";
}

// Stands in for GitHub: nothing is asked for in the net
static bool Pretend(const std::wstring& url, size_t, std::vector<BYTE>& out, bool) {
    WCHAR path[1000] = L"";
    GetEnvironmentVariableW(L"FROST_PAYLOAD", path, 1000);
    auto file = Bytes(path);
    if (url == Updates::kLatest) { auto s = Answer("v9.9.9", file); out.assign(s.begin(), s.end()); }
    else out = file;
    return !file.empty();
}

// A whole update with copies of this program: one that works, and one that ends at once
static void Updating() {
    using namespace Updates;
    Check("versions are numbers", Number(L"1.10.0") > Number(L"1.9.12") && Number(L"2.0.0") > Number(L"1.99.999") && !Number(L"1.2") && !Number(L"1.2.3.4") && !Number(L"1.02.3") && !Number(L"1.2.3-beta") && !Number(L""));
    auto self = Bytes(Myself());
    Release r;
    Check("a release is understood", Read(Answer("v1.10.0", self), r) && r.version == 1010000 && Right(self, r));
    auto other = self;
    other[other.size() / 2] ^= 1;
    Check("a changed file is refused", !Right(other, r) && !Right({}, r));
    Release n;
    Check("what is not one of ours is refused", !Read(Answer("v1.10.0", self, "pre"), n) && !Read(Answer("v1.10.0", self, "", "somebody"), n) && !Read(Answer("1.10.0", self), n) && !Read("{}", n) && !Read("no", n));

    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    for (bool good : {true, false}) {
        std::wstring dir = std::wstring(temp) + (good ? L"frost good" : L"frost bad"), app = dir + L"\\app.exe", payload = dir + L"\\payload";
        CreateDirectoryW(dir.c_str(), nullptr);
        auto now = self, next = self;
        now.push_back('O'), next.push_back(good ? 'G' : 'B');
        WriteAll(app, now), WriteAll(payload, next);
        SetEnvironmentVariableW(L"FROST_PAYLOAD", payload.c_str());
        WritePrivateProfileStringW(L"frost", L"updateTried", nullptr, SettingsFile().c_str());
        std::wstring line = L"\"" + app + L"\" --guard";
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        bool ran = CreateProcessW(app.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) && WaitForSingleObject(pi.hProcess, 90000) == WAIT_OBJECT_0;
        CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
        if (good) Check("an update takes the place of the old version", ran && Bytes(app).back() == 'G' && Bytes(app + L".new").empty());
        else Check("one that does not start makes way for the old version", ran && WaitFor(5000, [&] { return !Bytes(app + L".back").empty(); }) >= 0 && Bytes(app).back() == 'O' && Bytes(app + L".new").empty());
    }
    Get = Pretend;
    Updates::Look(true);
    Check("and is not tried again by itself", state == sFound);
    state = sRest;
    WritePrivateProfileStringW(L"frost", L"updateTried", nullptr, SettingsFile().c_str());
}

int wmain(int count, wchar_t** args) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WCHAR here[8];
    if (!GetEnvironmentVariableW(L"GITHUB_ACTIONS", here, 8)) return puts("This moves the mouse and clicks; it only runs on GitHub."), 1;
    // parts that are played by copies of this program: see Updating()
    if (count > 1 && !wcscmp(args[1], L"--guard")) return fp_guard();
    if (count > 2 && !wcscmp(args[1], L"--run")) {
        Updates::Get = Pretend;
        Updates::waiter = wcstoul(args[2], nullptr, 10);
        Updates::Look(true);
        return 0;
    }
    if (count > 2 && !wcscmp(args[1], L"--updated")) {
        char kind = Bytes(Myself()).back();
        if (kind == 'B') return 1;
        if (kind == 'O') WriteAll(Myself() + L".back", {'x'});
        Updates::Signal(L"Ready", wcstoul(args[2], nullptr, 10));
        return 0;
    }
    if (count > 1 && !wcscmp(args[1], L"page")) return Page();
    g_out = count > 1 ? args[1] : L".";
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 1920, mode.dmPelsHeight = 1080, mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    LONG changed = ChangeDisplaySettingsW(&mode, 0);
    Sleep(1000);
    printf("screen %dx%d (%ld)\n", GetSystemMetrics(0), GetSystemMetrics(1), changed);
    SaveSetting(L"language", 2);
    Updating();
    SaveSetting(L"shortcut11", VK_XBUTTON2);
    SaveSetting(L"shortcut7", 'J');
    SaveSetting(L"shortcut3", VK_XBUTTON1);
    Check("invalid shortcuts are ignored", !ValidKey(VK_ESCAPE) && !ValidKey(VK_LBUTTON));
    WriteSites(L"https://youtube.com\nhttps://github.com\n");

    std::wstring line = L"\"" + Myself() + L"\" page";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    HWND page = nullptr;
    WaitFor(5000, [&] { return (page = FindWindowW(L"TestPage", nullptr)) != nullptr; });
    Check("this layer starts", page && fp_start());
    {
        // the picture the hollow is drawn from, taken anew while nothing on the screen changes, as after a rest
        Sleep(1500);
        Screen s;
        RECT r;
        GetWindowRect(page, &r);
        int black = 0, white = 0;
        for (int turn = 0; turn < 6; turn++) {
            s.Pause();
            if (!s.Ready(MonitorFromWindow(page, MONITOR_DEFAULTTONEAREST), Now()) || FAILED(s.Fetch(0))) { black = -1; break; }
            s.Fetch(20);
            D3D11_TEXTURE2D_DESC td;
            s.picture->GetDesc(&td);
            td.Usage = D3D11_USAGE_STAGING, td.BindFlags = 0, td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> read;
            s.gpu->device->CreateTexture2D(&td, nullptr, &read);
            std::lock_guard hold(s.gpu->lock);
            s.gpu->context->CopyResource(read.Get(), s.picture.Get());
            D3D11_MAPPED_SUBRESOURCE map;
            if (FAILED(s.gpu->context->Map(read.Get(), 0, D3D11_MAP_READ, 0, &map))) { black = -1; break; }
            DWORD at = *(DWORD*)((BYTE*)map.pData + (size_t)(r.top + 590) * map.RowPitch + (size_t)(r.left + 300) * 4) & 0xFFFFFF;
            black += at == 0, white += at == 0xFFFFFF;
            s.gpu->context->Unmap(read.Get(), 0);
        }
        s.Close();
        Check("the picture for the pressed screen is never black", black == 0 && white == 6, std::to_string(black) + " black, " + std::to_string(white) + " right, of 6");
    }
    SetForegroundWindow(page);
    WaitFor(5000, [] { return g_ring && g_menuWindow; });
    Sleep(1500);
    POINT at{520, 400};

    // the same tools without the ring
    Move(at);
    auto pin = [] {
        Key(VK_CONTROL, true), Key(VK_MENU, true), Key('J', true);
        Key('J', false), Key(VK_MENU, false), Key(VK_CONTROL, false);
    };
    auto exclude = [&](PCWSTR flags) {
        WritePrivateProfileStringW(L"apps", AppKey(Myself()).c_str(), flags, SettingsFile().c_str());
        SendMessageW(g_host, WM_SETTINGCHANGE, 0, 0);
    };
    Click(at);
    Sleep(250);
    exclude(L"3");
    pin();
    Check("app exceptions block keys and effects", EffectsOff() && (g_excluded & kNoKeys) && !(GetWindowLongW(page, GWL_EXSTYLE) & WS_EX_TOPMOST));
    Check("the app can use its own shortcut", RegisterHotKey(nullptr, 901, MOD_CONTROL | MOD_ALT, 'J'));
    UnregisterHotKey(nullptr, 901);
    exclude(L"1");
    Check("effects alone can be disabled", EffectsOff() && !(g_excluded & kNoKeys));
    exclude(nullptr);
    PauseEffects();
    Input paused{};
    fp_poll(&paused);
    Check("pause suppresses presses and blur", paused.paused && !paused.presses && paused.fullscreen && paused.over_panel);
    PauseEffects();
    fp_poll(&paused);
    Check("resume effects", !paused.paused);
    pin();
    Check("shortcut pins the window under the pointer", WaitFor(1500, [&] { return GetWindowLongW(page, GWL_EXSTYLE) & WS_EX_TOPMOST; }) >= 0);
    pin();
    Check("shortcut unpins it", WaitFor(1500, [&] { return !(GetWindowLongW(page, GWL_EXSTYLE) & WS_EX_TOPMOST); }) >= 0);
    Mouse(MOUSEEVENTF_XDOWN, 0, 0, XBUTTON1);
    Mouse(MOUSEEVENTF_XUP, 0, 0, XBUTTON1);
    Check("side button opens the picker", WaitFor(3000, [] { return FindWindowW(L"FrostPointerColor", nullptr) != nullptr; }) >= 0);
    Sleep(500);
    Key(VK_ESCAPE, true), Key(VK_ESCAPE, false);
    Sleep(2000);

    RECT beforeSnap{};
    GetWindowRect(page, &beforeSnap);
    Move(at);
    Mouse(MOUSEEVENTF_XDOWN, 0, 0, XBUTTON2);
    Mouse(MOUSEEVENTF_XUP, 0, 0, XBUTTON2);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    Check("second side button fills the left half", WaitFor(2000, [&] {
        RECT r{};
        return !DwmGetWindowAttribute(page, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r) && abs(r.left - work.left) < 2 && abs(r.right - (work.left + work.right) / 2) < 2 && abs(r.top - work.top) < 2 && abs(r.bottom - work.bottom) < 2;
    }) >= 0);
    MoveWindow(page, beforeSnap.left, beforeSnap.top, beforeSnap.right - beforeSnap.left, beforeSnap.bottom - beforeSnap.top, TRUE);
    SaveSetting(L"ringHide", 1 << aMini);
    Check("hide one tool", OpenRing(at) && std::find(g_ring->order.begin(), g_ring->order.end(), aMini) == g_ring->order.end());
    Click({1200, 700});
    WaitFor(1500, [] { return !g_ring->shown; });
    SaveSetting(L"ringHide", 0);

    // the ring
    Check("Ctrl and a click open the ring", OpenRing(at), g_ring->target ? Utf8(g_ring->target->name) : "");
    Shoot(L"ring");
    Click({1200, 700});
    WaitFor(1500, [] { return !g_ring->shown; });
    SaveSetting(L"theme", 1);
    Check("light glass has black signs", OpenRing(at) && g_ring->Black());
    Shoot(L"ring-light");
    Click({1200, 700});
    WaitFor(1500, [] { return !g_ring->shown; });
    SaveSetting(L"theme", 0);
    OpenRing(at);
    Move(ButtonOf(aColor));
    Sleep(400);
    Shoot(L"ring-hover");
    Check("the light on the glass follows the pointer", g_ring->liquid.light.aim > .9f && fabsf(g_ring->liquid.light.aimX * g_ring->scale + g_ring->middle.x - ButtonOf(aColor).x) < 12);
    {
        // black text on white, a flat white page and a dark one
        std::vector<DWORD> white(200 * 200, 0xFFFFFFFF), black(200 * 200, 0xFF101014), text = white;
        for (int i = 0; i < 200 * 200; i++) if (i % 200 % 6 < 2 && i / 200 % 12 < 8) text[i] = 0xFF000000;
        auto seen = [](const std::vector<DWORD>& px, int want = 0) {
            Sight s;
            Light l;
            s.Read(px.data(), 200, 200, {0, 0, 200, 200});
            s.Step(l, want, 0);
            return l;
        };
        Check("glass is light over a light page and dark over a dark one", seen(white).tone == 1 && seen(black).tone == 0);
        Check("or as it is set", seen(white, 2).tone == 0 && seen(black, 1).tone == 1);
        Check("over text it covers more", seen(text).veil > .1f && seen(white).veil == 0);
    }
    static Sound sound;
    g_ring->target->sound.assign(1, ComPtr<ISimpleAudioVolume>(&sound));
    Move(at);
    for (int i = 0; i < 4; i++) Mouse(MOUSEEVENTF_WHEEL, 0, 0, WHEEL_DELTA), Sleep(60);
    Sleep(500);
    Shoot(L"volume");
    Check("the wheel turns the volume up", sound.level > .75f && sound.level < .85f, std::to_string(sound.level));
    g_ring->target->sound.clear();
    Click({1200, 700});
    Check("a click beside it closes it", WaitFor(1500, [] { return !g_ring->shown; }) >= 0);

    // what it does to the window
    Check("keep on top", Use(at, aPin) && WaitFor(1500, [&] { return GetWindowLongW(page, GWL_EXSTYLE) & WS_EX_TOPMOST; }) >= 0);
    Check("it says what it did", WaitFor(2000, [] { return g_ring->note == Say().action[aPin] && Now() - g_ring->noteAt < 2; }) >= 0, Said());
    Sleep(350);
    Shoot(L"note");
    Sleep(1800);
    Check("and not any more", Use(at, aPin) && WaitFor(1500, [&] { return !(GetWindowLongW(page, GWL_EXSTYLE) & WS_EX_TOPMOST); }) >= 0);
    Sleep(1800);
    Check("minimise", Use(at, aMin) && WaitFor(1500, [&] { return IsIconic(page); }) >= 0);
    ShowWindow(page, SW_RESTORE);
    SetForegroundWindow(page);
    Sleep(800);

    // a picture of the window
    ClearClipboard();
    PWSTR shots = nullptr;
    SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_CREATE, nullptr, &shots);
    std::wstring wanted = std::wstring(shots ? shots : L"") + L"\\*.png";
    WIN32_FIND_DATAW found{};
    bool used = Use(at, aShot);
    bool there = WaitFor(4000, [&] { HANDLE f = FindFirstFileW(wanted.c_str(), &found); if (f != INVALID_HANDLE_VALUE) FindClose(f); return f != INVALID_HANDLE_VALUE && IsClipboardFormatAvailable(CF_DIB); }) >= 0;
    Check("a picture of the window is saved and copied", used && there && WaitFor(3000, [] { return g_ring->note == Say().saved; }) >= 0, Utf8(found.cFileName) + ", " + std::to_string(found.nFileSizeLow) + " bytes; " + Said());
    Sleep(1800);

    // edits happen before either copy is made
    {
        std::vector<DWORD> pixels{1, 2, 3, 4, 5, 6};
        int width = 3, height = 2;
        PictureEditor picture{pixels, width, height};
        picture.Change(PictureEditor::crop, {1, 0, 3, 2});
        Check("crop keeps the selected columns", width == 2 && height == 2 && pixels == std::vector<DWORD>{2, 3, 5, 6});
        picture.Change(PictureEditor::cover, {0, 0, 1, 2});
        Check("black out removes the pixels", pixels == std::vector<DWORD>{0xFF000000, 3, 0xFF000000, 6});
        picture.Change(PictureEditor::undo, {});
        Check("undo restores the crop", pixels == std::vector<DWORD>{2, 3, 5, 6});
        picture.Change(PictureEditor::undo, {}), picture.Change(PictureEditor::undo, {});
        Check("undo goes back to the whole picture", width == 3 && pixels == std::vector<DWORD>{1, 2, 3, 4, 5, 6});
        picture.Change(PictureEditor::crop, {5, 5, 9, 9});
        Check("nothing chosen changes nothing", width == 3 && picture.before.empty());
    }
    ClearClipboard();
    SaveSetting(L"editPicture", 1);
    HWND editorWindow = nullptr;
    Check("open the picture before saving", Use(at, aShot) && WaitFor(4000, [&] { return (editorWindow = FindWindowW(L"FrostPointerPicture", L"Frost Pointer")) != nullptr; }) >= 0);
    if (editorWindow) {
        SetForegroundWindow(editorWindow);
        Sleep(300);
        Shoot(L"picture");
        Key(VK_ESCAPE, true), Key(VK_ESCAPE, false);
        Check("cancel leaves the clipboard alone", WaitFor(1500, [&] { return !IsWindow(editorWindow); }) >= 0 && !IsClipboardFormatAvailable(CF_DIB));
    }
    SaveSetting(L"editPicture", 0);
    SaveSetting(L"editArea", 1);
    ClearClipboard();
    used = Use(at, aArea);
    Check("choose a region for editing", used && WaitFor(3000, [] { return FindWindowW(L"FrostPointerArea", nullptr) != nullptr; }) >= 0);
    Sleep(600);
    Move({300, 250});
    Mouse(MOUSEEVENTF_LEFTDOWN);
    Glide({300, 250}, {620, 450});
    Mouse(MOUSEEVENTF_LEFTUP);
    editorWindow = nullptr;
    Check("area opens in the same editor", WaitFor(4000, [&] { return (editorWindow = FindWindowW(L"FrostPointerPicture", L"Frost Pointer")) != nullptr; }) >= 0);
    if (editorWindow) {
        SetForegroundWindow(editorWindow);
        Sleep(300);
        RECT place;
        GetWindowRect(editorWindow, &place);
        POINT mid{(place.left + place.right) / 2, (place.top + place.bottom) / 2 - 40};
        Move({mid.x - 90, mid.y - 50}), Mouse(MOUSEEVENTF_LEFTDOWN), Sleep(80), Glide({mid.x - 90, mid.y - 50}, {mid.x + 60, mid.y + 40}), Mouse(MOUSEEVENTF_LEFTUP);
        Sleep(900);
        Shoot(L"area-picture");
        Key(VK_DELETE, true), Key(VK_DELETE, false), Sleep(900);
        Shoot(L"area-covered");
        Key(VK_RETURN, true), Key(VK_RETURN, false);
        bool rightSize = false;
        if (WaitFor(4000, [] { return IsClipboardFormatAvailable(CF_DIB); }) >= 0 && OpenClipboard(nullptr)) {
            HANDLE data = GetClipboardData(CF_DIB);
            if (auto* header = (BITMAPINFOHEADER*)GlobalLock(data)) {
                rightSize = abs(header->biWidth - 320) <= 2 && abs(header->biHeight - 200) <= 2;
                GlobalUnlock(data);
            }
            CloseClipboard();
        }
        Check("save copies just the selected area", rightSize);
    }
    SaveSetting(L"editArea", 0);
    Sleep(1800);
    Check("RGB uses red first", ColorText(0x409CFF, true) == L"rgb(64, 156, 255)");

    // a colour
    ClearClipboard();
    used = Use(at, aColor);
    WaitFor(3000, [] { return FindWindowW(L"FrostPointerColor", nullptr) != nullptr; });
    Sleep(700);
    RECT corner{};
    POINT origin{};
    ClientToScreen(page, &origin);
    POINT blue{origin.x + 20 + 125 + 50, origin.y + 190};
    Glide(at, blue);
    Sleep(700);
    Shoot(L"color");
    Click(blue);
    WaitFor(2000, [] { return !Clipboard().empty(); });
    Check("the colour under the pointer is copied", used && Clipboard() == L"#409CFF", Utf8(Clipboard()));
    Sleep(1800);

    // text
    ClearClipboard();
    used = Use(at, aText);
    WaitFor(3000, [] { return FindWindowW(L"FrostPointerArea", nullptr) != nullptr; });
    Sleep(700);
    POINT a{origin.x + 10, origin.y + 12}, b{origin.x + 420, origin.y + 118};
    Move(a);
    Mouse(MOUSEEVENTF_LEFTDOWN);
    Glide(a, b);
    Sleep(500);
    Shoot(L"text");
    Mouse(MOUSEEVENTF_LEFTUP);
    WaitFor(6000, [] { return !Clipboard().empty(); });
    std::wstring text = Clipboard();
    Check("text is read from the screen and copied", used && text.find(L"48213") != std::wstring::npos && text.find(L"Second") != std::wstring::npos, Utf8(text));
    Sleep(1800);

    // the floating window
    GetWindowRect(page, &corner);
    used = Use(at, aMini);
    HWND mini = nullptr;
    WaitFor(3000, [&] { return (mini = FindMini(page)) != nullptr; });
    Sleep(1000);
    RECT m{};
    if (mini) GetWindowRect(mini, &m);
    POINT inside{(m.left + m.right) / 2, (m.top + m.bottom) / 2};
    Move(inside);
    Sleep(900);
    Shoot(L"floating");
    Check("the floating window opens", used && mini && IsWindowVisible(mini), std::to_string(m.right - m.left) + "x" + std::to_string(m.bottom - m.top));
    // dragging it presses the screen: its buttons have to stay
    if (mini) {
#ifdef OLD
        auto ready = [] { return fp_screen_ready(); };
        auto sink = [] { return fp_screen_draw(1, 0); };
#else
        auto ready = [] { return fp_screen_ready(0); };
        auto sink = [] { return fp_screen_draw(1); };
#endif
        auto* self = (MiniWindow*)GetWindowLongPtrW(mini, GWLP_USERDATA);
        auto covered = [&] {
            for (HWND w = self->glass; (w = GetWindow(w, GW_HWNDPREV));) if (IsClass(w, L"FrostPointer") && !IsClass(w, L"FrostPointerB") && !IsClass(w, L"FrostPointerM") && IsWindowVisible(w)) return true;
            return false;
        };
        RECT row = self->row;
        POINT hold{row.left + 60, (row.top + row.bottom) / 2};
        Move(hold);
        Sleep(700);
        Picture before = Look();
        ready();
        for (int i = 0; i < 12; i++) sink(), Sleep(16);
        Sleep(300);
        Picture after = Look();
        Save(after, L"floating-pressed");
        int differ = 0, all = 0;
        for (int b = 1; b < MiniWindow::bCount; b++) {
            RECT r = self->Button(b);
            for (int y = 4; y < 28; y++) for (int x = r.left + 4; x < r.right - 4; x++) {
                DWORD p = before.At(row.left + x, row.top + y), q = after.At(row.left + x, row.top + y);
                int d = 0;
                for (int k = 0; k < 24; k += 8) d = std::max(d, abs((int)(p >> k & 255) - (int)(q >> k & 255)));
                all++, differ += d > 40;
            }
        }
        Check("the buttons of the floating window stay when the screen is pressed there", differ * 20 < all, std::to_string(differ) + " of " + std::to_string(all) + " pixels changed");
        Mouse(MOUSEEVENTF_LEFTDOWN);
        int hidden = 0, off = 0;
        for (int i = 1; i <= 60; i++) {
            Mouse(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE, hold.x - i * 8, hold.y - i * 5);
            sink(), Sleep(12);
            RECT g, b2;
            GetWindowRect(self->glass, &g), GetWindowRect(self->bar, &b2);
            off = std::max<int>(off, abs((g.left + g.right) / 2 - (b2.left + b2.right) / 2));
            hidden += covered();
        }
        Shoot(L"floating-dragged");
#ifndef OLD
        // what moves is drawn as a whole, and once it rests the hollow alone again
        for (int i = 0; i < 10; i++) sink(), Sleep(16);
        Check("the rest of a dragged window keeps up with the hollow", g_screen->large && IsRectEmpty(&g_screen->moving));
#endif
        Mouse(MOUSEEVENTF_LEFTUP);
        fp_screen_hide();
        Check("and while it is dragged", !hidden && off <= 1, std::to_string(hidden) + " of 60 times covered, off by " + std::to_string(off));
        Sleep(500);
        GetWindowRect(mini, &m);
        inside = {(m.left + m.right) / 2, (m.top + m.bottom) / 2};
    }
    if (OpenRing(inside)) {
        Check("its ring does not offer another one of the app", g_ring->target->window == page && g_ring->on[aMini]);
        Click(ButtonOf(aMini));
    } else Check("the ring opens on the floating window", false);
    Check("it closes", WaitFor(3000, [&] { return !FindMini(page); }) >= 0);
    RECT again{};
    Check("the app is back where it was", WaitFor(2000, [&] { GetWindowRect(page, &again); return EqualRect(&again, &corner); }) >= 0);
    Sleep(800);

    // sites: on the desktop, which is right of the page
    POINT desk{GetSystemMetrics(0) - 420, 430};
    used = OpenRing(desk) && g_ring->can[aSites];
    if (used) {
        Click(ButtonOf(aSites));
        Sleep(2500);
        Shoot(L"sites");
        size_t before = LoadSites().size();
        Click(SiteOf((int)g_ring->sites.size()));
        Sleep(1000);
        Type(L"wikipedia.org/wiki/Cat");
        Sleep(300);
        Shoot(L"site-field");
        Key(VK_RETURN, true), Key(VK_RETURN, false);
        Check("a site is added", WaitFor(3000, [&] { return LoadSites().size() == before + 1; }) >= 0, std::to_string(before) + " -> " + std::to_string(LoadSites().size()));
        Check("with its own picture", WaitFor(15000, [] { return GetFileAttributesW(IconFile(L"wikipedia.org").c_str()) != INVALID_FILE_ATTRIBUTES; }) >= 0);
        Sleep(1000);
        Shoot(L"site-added");
        Click({GetSystemMetrics(0) - 60, 60});
    } else Check("the ring offers sites on the desktop", false);
    WaitFor(2000, [] { return !g_ring->shown; });

    // the screen that sinks in
    POINT middle{origin.x + 20 + 125 * 2 - 7, origin.y + 300};
    Move(middle);
    Sleep(300);
    Picture flat = Look(false);
#ifdef OLD
#define fp_screen_ready(press) fp_screen_ready()
#define fp_screen_draw(press) fp_screen_draw(press, 0)
#endif
#ifndef OLD
    for (int k = 0; k < 3; k++) {  // what a press costs until it is seen
        fp_screen_ready(0), Sleep(200);
        double a = Now(); fp_screen_ready(1);
        double b = Now(); fp_screen_draw(.2);
        double c = Now(); fp_screen_draw(.3);
        printf("time  ready %.2f first %.2f second %.2f ms\n", (b - a) * 1e3, (c - b) * 1e3, (Now() - c) * 1e3);
        fp_screen_hide(), Sleep(200);
    }
#endif
    bool ready = fp_screen_ready(1);
    if (!ready) Sleep(2200), ready = fp_screen_ready(1);
    int drawn = 0;
    double from = Now();
    for (int i = 0; ready && i < 40; i++) drawn += fp_screen_draw(std::min(1., i / 15.)) > 0;
    double each = (Now() - from) / 40 * 1000;
    Picture deep = Look();
    Save(deep, L"pressed");
    int near_ = 0, away = 0;
    for (int y = 0; y < flat.h; y++)
        for (int x = 0; x < flat.w; x++)
            if (flat.At(x, y) != deep.At(x, y)) (hypot(x - middle.x, y - middle.y) < 360 ? near_ : away)++;
    Check("the screen sinks in around the press, and only there", ready && drawn == 40 && near_ > 2000 && away < near_ / 20, std::to_string(near_) + " pixels near, " + std::to_string(away) + " away, " + std::to_string(each) + " ms a picture");
    fp_screen_hide();

    // the settings: a window that stays while everything in it is used
    PostMessageW(g_host, FP_TRAY, 1, WM_RBUTTONUP);
    HWND menu = nullptr;
    Check("the icon next to the clock has a menu", WaitFor(2000, [&] { return (menu = FindWindowW(L"#32768", nullptr)) && IsWindowVisible(menu); }) >= 0);
    Key(VK_ESCAPE, true), Key(VK_ESCAPE, false);
    Sleep(300);
    Move({700, 300});
    PostMessageW(g_host, FP_TRAY, 1, WM_LBUTTONUP);
    Check("a click on the icon opens the settings", WaitFor(4000, [&] { HWND g = g_panelGlass; return g && IsWindowVisible(g); }) >= 0);
    Sleep(900);
    HWND panel = g_panel;
    auto* self = panel ? (Panel*)GetWindowLongPtrW(panel, GWLP_USERDATA) : nullptr;
    if (self) {
        auto spot = [&](int id) {
            RECT r;
            GetWindowRect(panel, &r);
            for (auto& s : self->spots) if (s.id == id) return POINT{r.left + (int)((s.x + s.w / 2) * self->scale), r.top + (int)((s.y + s.h / 2) * self->scale)};
            return POINT{0, 0};
        };
        auto option = [&](PCWSTR key) {
            int id = Panel::kOption;
            for (auto& g : Pages()[self->page].groups) for (auto& r : g.rows) { if (!wcscmp(r.key, key)) return id; id++; }
            return 0;
        };
        auto still = [&] { return g_panel == panel && IsWindowVisible(g_panelGlass); };
        // until everything has come to rest: this computer draws without a graphics card
        auto rest = [&] {
            Sleep(60);
            unsigned from = self->turns;  // one round for what was just clicked, one more to see that nothing came of it
            WaitFor(15000, [&] { return !IsWindow(panel) || (self->turns - from > 3 && self->calm); });
        };
        rest();
        Shoot(L"settings-pointer");
        Check("all six pointers are shown", self->shapes.size() == 6 && std::all_of(self->shapes.begin(), self->shapes.end(), [](auto& s) { return (bool)s; }));
        // under way: the switch and the choice as clear lenses
        g_longStep = .03;
        Click(spot(Panel::kPage + 1));
        Check("the choice of a page travels as a lens", WaitFor(15000, [&] { return self->travel > .8f; }) >= 0);
        Shoot(L"settings-travel");
        rest();
        Click(spot(option(L"blur")));
        Check("a switch opens into a lens while it crosses", WaitFor(15000, [&] { auto m = self->moves.find(option(L"blur") + Panel::kPress); return m != self->moves.end() && m->second.x > .7f; }) >= 0);
        Shoot(L"settings-crossing");
        rest();
        Click(spot(option(L"blur"))), rest();
        g_longStep = .5;
        Click(spot(Panel::kPage + 1)), Move({60, 800}), rest();
        Shoot(L"settings-motion");
        Click(spot(option(L"blur"))), rest();
        Check("a switch works and the window stays", still() && !g_settings.blur);
        Click(spot(option(L"blur"))), rest();
        Check("and back", still() && g_settings.blur);
        for (auto& s : std::vector<Panel::Spot>(self->spots)) if (s.id == option(L"blurTime")) {
            POINT m = spot(s.id);
            Move(m), Mouse(MOUSEEVENTF_LEFTDOWN), Sleep(60);
            Glide(m, {m.x + 60, m.y});
            Sleep(250);
            Shoot(L"settings-pulled");
            Glide({m.x + 60, m.y}, {m.x + 400, m.y});
            Mouse(MOUSEEVENTF_LEFTUP), rest();
        }
        Check("a bar can be pulled to its end", still() && Setting(L"blurTime", 0) == 120 && fabsf(g_settings.blurLength - .12f) < .001f, std::to_string(Setting(L"blurTime", 0)));
        Click(spot(Panel::kPage + 2)), Move({60, 800}), rest();
        Shoot(L"settings-press");
        Click(spot(Panel::kPage + 3)), Move({60, 800}), rest();
        Shoot(L"settings-ring");
        Move(spot(option(L"menuSize")));
        for (int i = 0; i < 4; i++) Mouse(MOUSEEVENTF_WHEEL, 0, 0, -120), Sleep(120);
        rest();
        Shoot(L"settings-scrolled");
        Click(spot(option(L"ringHide") * 20 + aColor)), rest();
        Check("a button of the ring can be left out", still() && g_settings.ringHide == 1 << aColor, std::to_string(g_settings.ringHide));
        Click(spot(option(L"ringHide") * 20 + aColor)), rest();
        Click(spot(Panel::kPage + 4)), rest();
        Click(spot(option(L"editArea"))), rest();
        Check("area editing from Tools", still() && Setting(L"editArea", 0));
        Click(spot(option(L"editArea"))), rest();
        Click(spot(option(L"shortcut0"))), rest();
        Key('K', true), Key('K', false);
        rest();
        Check("a shortcut is set in Tools", bindings[aShot] == 'K' && Setting(L"shortcut0", 0) == 'K');
        Shoot(L"settings-tools");
        Click(spot(option(L"shortcut2"))), rest();
        Key('K', true), Key('K', false);
        rest();
        Check("a key is only given once", !bindings[aText] && self->refused == aText && bindings[aShot] == 'K');
        Shoot(L"settings-refused");
        Click(spot(option(L"shortcut0"))), rest();
        Key(VK_DELETE, true), Key(VK_DELETE, false);
        rest();
        Check("a shortcut can be removed", !bindings[aShot] && !Setting(L"shortcut0", 0));
        Click(spot(Panel::kPage + 5)), rest();
        Click(spot(option(L"pause"))), rest();
        Check("pause from Apps", still() && g_paused);
        Shoot(L"settings-apps");
        Click(spot(option(L"pause"))), rest();
        Check("resume from Apps", still() && !g_paused);
        int mine = -1;
        for (int i = 0; i < (int)self->apps.size(); i++) if (!_wcsicmp(self->apps[i].path.c_str(), Myself().c_str())) mine = i;
        Check("the open apps are listed", mine >= 0, std::to_string(self->apps.size()));
        Click(spot(Panel::kApp + mine * 2 + 1)), rest();
        Check("an app keeps its own shortcuts", Exceptions(Myself()) == kNoKeys && KnownApps() == std::vector<std::wstring>{AppPath(AppKey(Myself()))});
        Click(spot(Panel::kApp + mine * 2 + 1)), rest();
        Check("and gets ours back", !Exceptions(Myself()) && KnownApps().empty());
        Click(spot(Panel::kPage + 6)), rest();
        Check("updates do not come by themselves", !Setting(L"autoUpdate", 0));
        Click(spot(option(L"update"))), rest();
        Check("a new version is found", WaitFor(5000, [] { return Updates::state == Updates::sFound; }) >= 0);
        rest();
        Shoot(L"settings-update");
        Click(spot(option(L"update"))), rest();
        Check("without the copy that waits nothing is replaced", WaitFor(8000, [] { return Updates::state == Updates::sNoRoom; }) >= 0 && !g_quit && Bytes(Myself() + L".new").empty());
        Updates::state = Updates::sRest;
        Click(spot(option(L"autoUpdate"))), rest();
        Check("they can be let in", Setting(L"autoUpdate", 0) == 1);
        Click(spot(option(L"autoUpdate"))), rest();
        Click(spot(option(L"theme") * 20 + 1)), Move({60, 800}), rest();
        Shoot(L"settings-light");
        Click(spot(option(L"theme") * 20 + 2)), Move({60, 800}), rest();
        Shoot(L"settings-dark");
        Click(spot(option(L"theme") * 20 + 1)), Move({60, 800}), rest();
        Click(spot(option(L"theme") * 20 + 2)), rest();
        Click(spot(option(L"language") * 20 + 1)), Move({60, 800}), rest();
        Check("the language changes in the open window", still() && self->ar);
        Shoot(L"settings-arabic");
        // moved by its head, over something else
        RECT r, s;
        GetWindowRect(panel, &r);
        POINT head{(r.left + r.right) / 2, r.top + 20};
        // The panel samples the grip on mouse-down. Wait for capture before moving on software renderers.
        auto grab = [&](POINT p) {
            Move(p);
            Mouse(MOUSEEVENTF_LEFTDOWN);
            DWORD thread = GetWindowThreadProcessId(panel, nullptr);
            WaitFor(5000, [&] {
                GUITHREADINFO info{sizeof info};
                return GetGUIThreadInfo(thread, &info) && info.hwndCapture == panel;
            });
            SendMessageTimeoutW(panel, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 5000, nullptr);
        };
        grab(head), Glide(head, {head.x - 260, head.y - 90}), Mouse(MOUSEEVENTF_LEFTUP), rest();
        GetWindowRect(panel, &s);
        Check("it is moved by its head", s.left == r.left - 260 && s.top == r.top - 90 && s.right - s.left == r.right - r.left, std::to_string(s.left - r.left) + " " + std::to_string(s.top - r.top));
        Shoot(L"settings-moved");
        Click(spot(Panel::kZoom)), rest();
        GetWindowRect(panel, &s);
        Check("the green button makes it large", s.right - s.left > 1700);
        Shoot(L"settings-large");
        Click(spot(Panel::kZoom)), rest();
        GetWindowRect(panel, &s);
        Check("and small again", s.right - s.left == r.right - r.left);
        POINT corner{s.right - 2, s.bottom - 2};
        grab(corner), Glide(corner, {corner.x + 120, corner.y + 60}), Mouse(MOUSEEVENTF_LEFTUP), rest();
        GetWindowRect(panel, &r);
        Check("its corner makes it larger", abs((r.right - r.left) - (s.right - s.left) - 120) < 3, std::to_string(r.right - r.left - s.right + s.left));
        Click(spot(Panel::kDown));
        Check("the yellow button puts it away", WaitFor(8000, [&] { return IsIconic(panel) && !IsWindowVisible(g_panelGlass); }) >= 0);
        Sleep(400);
        PostMessageW(g_host, FP_TRAY, 1, WM_LBUTTONUP);
        Check("and the icon brings it back", WaitFor(8000, [&] { return !IsIconic(panel) && IsWindowVisible(g_panelGlass); }) >= 0);
        rest();
        printf("time  one picture of the settings: %.1f ms, of that the writing %.1f\n", self->drawn * 1000, self->inked * 1000);
        ULONG64 c0, c1;
        Move({60, 800}), rest(), Sleep(700);  // the light goes out when the pointer has left
        QueryProcessCycleTime(GetCurrentProcess(), &c0);
        ULONG64 t0 = __rdtsc();
        Sleep(3000);
        QueryProcessCycleTime(GetCurrentProcess(), &c1);
        double share = 100. * (c1 - c0) / (__rdtsc() - t0);
        Check("the open settings draw nothing at rest", share < 3, std::to_string(share) + " % of one core");
        Click(spot(Panel::kShut));
        Check("the red button closes it", WaitFor(3000, [&] { return !g_panel && !IsWindow(panel); }) >= 0);
        SaveSetting(L"blurTime", 40), SaveSetting(L"theme", 0);
    }
    SaveSetting(L"language", 1);
    SetForegroundWindow(page);
    OpenRing(at);
    Move(ButtonOf(aText));
    Sleep(500);
    Shoot(L"ring-arabic");
    Click({1200, 700});
    Sleep(600);
    SaveSetting(L"size", 150);
    LoadSettings();
    Check("a setting is kept", g_settings.size == 1.5f && Setting(L"size", 0) == 150);
    SaveSetting(L"size", 100);
    SaveSetting(L"language", 0);

    // closing, last: it ends the page
    Sleep(500);
    SetForegroundWindow(page);
    Check("close the app", Use(at, aClose) && WaitForSingleObject(pi.hProcess, 3000) == WAIT_OBJECT_0, Said());
    TerminateProcess(pi.hProcess, 0);
    fp_stop();
    DeleteFileW(SettingsFile().c_str());
    DeleteFileW((DataFolder() + L"\\sites.txt").c_str());
    if (g_bad) return printf("%d failed\n", g_bad), 1;
    puts("all passed");
    return 0;
}
