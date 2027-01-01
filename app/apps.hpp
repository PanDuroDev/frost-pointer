#pragma once
// The ring: a menu around the pointer with actions for the app that was clicked

enum Action { aShot, aArea, aText, aColor, aMini, aMin, aClose, aPin, aMute, aPlay, aSites, aCount, gBigger, gSmaller, gBack };
enum { MENU_OPEN = WM_APP + 1, MENU_DOWN, MENU_UP, MENU_CLOSE, MENU_WHEEL, MENU_NOTE, MENU_DETAILS, MENU_RIGHT, MENU_EDIT, MENU_WARM, MENU_TOOL };

// The mouse hook may only keep clicks back while the ring is really there. It asks for the ring and the ring answers; while it
// is open it says so again and again. Without a fresh answer every click goes where it belongs.
enum { kClosed, kAsked, kOpen };
static std::atomic<int> g_menuState;
static std::atomic<double> g_menuBeat;
static std::atomic<LONG> g_menuX, g_menuY;

static bool MenuOpen() {
    int state = g_menuState;
    if (state == kClosed) return false;
    if (Now() - g_menuBeat < (state == kAsked ? .5 : .3)) return true;
    Log(L"The ring does not answer, clicks are let through");
    g_menuState.compare_exchange_strong(state, kClosed);
    return false;
}

struct Words { PCWSTR action[aCount], undo[aCount], screen, saved, failed, denied, volume, silent, hold, killed, copied, noText, choose, mini, colorCopied, sitesOff, siteNew, siteRemove, siteSure, siteTitle, siteHint, siteAdd, siteCancel, siteAdded, siteWrong, siteAlready, siteFull; };
static const Words kEnglish = {
    {L"Capture window", L"Capture an area", L"Copy text from the screen", L"Pick a color", L"Floating mini window", L"Minimize", L"Close app", L"Keep on top", L"Mute", L"Play", L"My sites"},
    {nullptr, nullptr, nullptr, nullptr, L"Close the mini window", nullptr, nullptr, L"Stop keeping on top", L"Unmute", L"Pause", nullptr},
    L"Capture screen", L"Saved and copied", L"That did not work", L"This app runs as administrator", L"Volume", L"No sound from this app", L"hold to force", L"App was ended",
    L"Text copied", L"No text found", L"Drag over the text", L"Control the app right in the small window",
    L"Color copied", L"Hide my sites", L"Add a site", L"right click removes", L"Right click again to remove", L"Add a site", L"Type a site, like youtube.com", L"Add", L"Cancel", L"Site added", L"That is not a site address", L"This one is there already", L"There is no room for more sites"};
static const Words kArabic = {
    {L"تصوير النافذة", L"تصوير جزء من الشاشة", L"نسخ نص من الشاشة", L"التقاط لون", L"نافذة مصغّرة عائمة", L"تصغير", L"إغلاق التطبيق", L"تثبيت فوق الكل", L"كتم الصوت", L"تشغيل", L"مواقعي"},
    {nullptr, nullptr, nullptr, nullptr, L"إغلاق النافذة المصغّرة", nullptr, nullptr, L"إلغاء التثبيت", L"إلغاء الكتم", L"إيقاف مؤقت", nullptr},
    L"تصوير الشاشة", L"انحفظت الصورة ونُسخت", L"ما نجحت العملية", L"التطبيق يعمل بصلاحية المسؤول", L"الصوت", L"ما فيه صوت من هذا التطبيق", L"استمر بالضغط لإنهائه بالقوة", L"انتهى التطبيق",
    L"انتسخ النص", L"ما لقيت نص", L"اسحب فوق النص", L"تحكم بالتطبيق من النافذة المصغّرة نفسها",
    L"انتسخ اللون", L"إخفاء مواقعي", L"إضافة موقع", L"كلك يمين للحذف", L"كلك يمين مرة ثانية للحذف", L"إضافة موقع", L"اكتب الموقع، مثل youtube.com", L"إضافة", L"إلغاء", L"انضاف الموقع", L"هذا مو عنوان موقع صحيح", L"الموقع موجود من قبل", L"ما فيه مكان لمواقع أكثر"};

static bool UseArabic() {
    if (g_settings.language) return g_settings.language == 1;
    if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ARABIC) return true;
    HKL layouts[32];
    int n = GetKeyboardLayoutList(32, layouts);
    for (int i = 0; i < n; i++)
        if (PRIMARYLANGID(LOWORD((UINT_PTR)layouts[i])) == LANG_ARABIC) return true;
    return false;
}

static const Words& Say() { return UseArabic() ? kArabic : kEnglish; }

static DWORD WINAPI AsideThread(void* p) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::unique_ptr<std::function<void()>> job((std::function<void()>*)p);
    (*job)();
    job.reset();
    if (SUCCEEDED(co)) CoUninitialize();
    return 0;
}

// Everything that may have to wait for another program runs beside the ring, never in it
static void Aside(std::function<void()> work) {
    auto* job = new std::function<void()>(std::move(work));
    HANDLE thread = CreateThread(nullptr, 0, AsideThread, job, 0, nullptr);
    if (thread) CloseHandle(thread);
    else delete job;
}

static void Tell(bool good, PCWSTR text) { PostMessageW(g_menuWindow, MENU_NOTE, good, (LPARAM)text); }

static std::wstring PathOf(DWORD pid) {
    WCHAR path[MAX_PATH * 2] = L"";
    DWORD size = ARRAYSIZE(path);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process || !QueryFullProcessImageNameW(process, 0, path, &size)) path[0] = 0;
    if (process) CloseHandle(process);
    return path;
}

static BOOL CALLBACK OtherProcess(HWND child, LPARAM p) {
    DWORD id = 0;
    GetWindowThreadProcessId(child, &id);
    if (id == *(DWORD*)p) return TRUE;
    *(DWORD*)p = id;
    return FALSE;
}

static HWND FindMini(HWND source);
static constexpr WCHAR kMiniClass[] = L"FrostPointerMini", kMiniBarClass[] = L"FrostPointerMiniBar", kEditorClass[] = L"FrostPointerSite";

static bool IsClass(HWND window, PCWSTR start) {
    WCHAR name[64] = L"";
    return window && GetClassNameW(window, name, 64) && !wcsncmp(name, start, wcslen(start));
}
static bool IsBrowser(const std::wstring& path);

using MediaSession = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;

static bool IsPlaying(const MediaSession& media) {
    try {
        return media && media.GetPlaybackInfo().PlaybackStatus() == winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
    } catch (...) { return false; }
}

static void TogglePlay(MediaSession media) {
    Aside([media] {
        bool good = false;
        try { good = media && media.TryTogglePlayPauseAsync().get(); } catch (...) {}
        if (!good) Tell(false, Say().failed);
    });
}

// What was clicked
struct Target {
    HWND window = nullptr;
    HMONITOR monitor = nullptr;
    DWORD pid = 0;
    bool app = false;  // false: the desktop or the taskbar
    bool small = false;  // clicked in its small floating window
    std::wstring path, name;
    HICON icon = nullptr;
    std::vector<ComPtr<ISimpleAudioVolume>> sound;
    bool heard = false;
    bool store = false, web = false;  // web: shows its contents with WebView2
    MediaSession media{nullptr};

    ~Target() { if (icon) DestroyIcon(icon); }

    void Find(POINT at) {
        monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
        window = GetAncestor(WindowFromPoint(at), GA_ROOT);
        if (!window) return;
        // menus and tips belong to the window that opened them
        while (!(GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) && GetWindow(window, GW_OWNER) && IsWindowVisible(GetWindow(window, GW_OWNER))) window = GetWindow(window, GW_OWNER);
        // a floating window stands for the app that it shows; it is no app itself
        if (IsClass(window, kMiniClass)) {
            window = (HWND)GetPropW(window, L"Source");
            if (!IsWindow(window)) { window = nullptr; return; }
            small = true;
        }
        WCHAR text[256] = L"";
        GetClassNameW(window, text, 256);
        for (auto shell : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", kEditorClass, L"#32768", L"#32769"})
            if (!wcscmp(text, shell)) return;
        app = true;
        GetWindowThreadProcessId(window, &pid);
        if (!wcscmp(text, L"ApplicationFrameWindow")) {
            // a Store app lives in a frame that belongs to Windows
            EnumChildWindows(window, OtherProcess, (LPARAM)&pid);
            store = true;
        }
        path = PathOf(pid);
    }

    // What a program calls itself
    static std::wstring Called(const std::wstring& path) {
        DWORD none, size = path.empty() ? 0 : GetFileVersionInfoSizeW(path.c_str(), &none);
        std::vector<BYTE> info(size);
        struct { WORD language, page; }* codes;
        WCHAR *value, text[64];
        UINT length;
        if (size && GetFileVersionInfoW(path.c_str(), 0, size, info.data()) && VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation", (void**)&codes, &length) && length >= 4) {
            swprintf_s(text, L"\\StringFileInfo\\%04x%04x\\FileDescription", codes->language, codes->page);
            if (VerQueryValueW(info.data(), text, (void**)&value, &length) && length > 1) return value;
        }
        std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
        return name.substr(0, name.find_last_of(L'.'));
    }

    // Name, picture and sound take longer; the ring does not wait for them
    void Study() {
        if (!app) return;
        WCHAR text[256] = L"";
        if (store && InternalGetWindowText(window, text, 256)) name = text;
        if (path.empty()) path = PathOf(pid);
        if (name.empty()) name = Called(path);
        if (name.empty() && InternalGetWindowText(window, text, 256)) name = text;
        if (name.size() > 34) name = name.substr(0, 33) + L"…";
        DWORD_PTR got = 0;
        for (WPARAM which : {(WPARAM)ICON_BIG, (WPARAM)ICON_SMALL2})
            if (!got) SendMessageTimeoutW(window, WM_GETICON, which, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 20, &got);
        if (!got) got = GetClassLongPtrW(window, GCLP_HICON);
        if (got) icon = CopyIcon((HICON)got);
        if (!icon && !path.empty()) ExtractIconExW(path.c_str(), 0, &icon, nullptr, 1);
        Listen();
        FindMedia();
    }

    LONG Style() const { return GetWindowLongW(window, GWL_STYLE); }
    LONG ExStyle() const { return GetWindowLongW(window, GWL_EXSTYLE); }

    bool Can(int action) const {
        if (action <= aColor) return true;
        if (action == aSites) return !app || (!small && IsBrowser(path));
        if (!app) return false;
        // the app itself is out of sight then: what moves or closes it is not offered
        if (small && (action == aMin || action == aClose || action == aPin)) return false;
        if (action == aMini) return small || FindMini(window) || !IsIconic(window);
        if (action == aMin) return Style() & WS_MINIMIZEBOX;
        if (action == aMute) return !sound.empty();
        if (action == aPlay) return (bool)media;
        return true;
    }

    bool On(int action) const {
        if (!app) return false;
        if (action == aMini) return FindMini(window);
        if (action == aPin) return ExStyle() & WS_EX_TOPMOST;
        if (action == aPlay) return IsPlaying(media);
        BOOL muted = FALSE;
        if (action == aMute) for (auto& s : sound) if (SUCCEEDED(s->GetMute(&muted)) && muted) return true;
        return false;
    }

    void FindMedia() { media = Player(); }
    MediaSession Player() const;

    // Browsers and web apps play their sound from helper processes
    void Listen() {
        if (heard) return;
        heard = true;
        if (!app || path.empty()) return;
        struct Entry { DWORD id, parent; };
        std::vector<Entry> all;
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{sizeof entry};
        if (snapshot != INVALID_HANDLE_VALUE) {
            for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) all.push_back({entry.th32ProcessID, entry.th32ParentProcessID});
            CloseHandle(snapshot);
        }
        std::wstring folder = path.substr(0, path.find_last_of(L'\\') + 1);
        auto mine = [&](DWORD id) {
            if (id == pid) return true;
            std::wstring other = PathOf(id);
            if (!other.empty() && !_wcsicmp(other.c_str(), path.c_str())) return true;
            // a helper counts when nothing but helpers stands between it and the app
            bool view = false;
            for (int step = 0; step < 8; step++) {
                bool part = StrStrIW(other.c_str(), L"\\msedgewebview2.exe");
                if (!part && _wcsnicmp(other.c_str(), folder.c_str(), folder.size())) return false;
                view |= part;
                auto at = std::find_if(all.begin(), all.end(), [&](auto& p) { return p.id == id; });
                if (at == all.end() || !at->parent) return false;
                if ((id = at->parent) == pid) { web |= view; return true; }
                other = PathOf(id);
                if (other.empty()) return false;
            }
            return false;
        };
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        int count = 0;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) || FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)manager.GetAddressOf())) || FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count))) return;
        for (int i = 0; i < count; i++) {
            ComPtr<IAudioSessionControl> control;
            ComPtr<IAudioSessionControl2> more;
            ComPtr<ISimpleAudioVolume> volume;
            DWORD id = 0;
            if (SUCCEEDED(sessions->GetSession(i, &control)) && SUCCEEDED(control.As(&more)) && SUCCEEDED(more->GetProcessId(&id)) && id && mine(id) && SUCCEEDED(control.As(&volume))) sound.push_back(volume);
        }
    }
};

// The player of this app, as it reports itself to Windows
MediaSession Target::Player() const {
    MediaSession media{nullptr};
    if (!app || path.empty()) return media;
    try {
        std::wstring exe = path.substr(path.find_last_of(L'\\') + 1), stem = exe.substr(0, exe.find_last_of(L'.')), own;
        ComPtr<IPropertyStore> store;
        PROPVARIANT value{};
        static constexpr PROPERTYKEY kAppId = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};
        if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store))) && SUCCEEDED(store->GetValue(kAppId, &value))) {
            if (value.vt == VT_LPWSTR && value.pwszVal) own = value.pwszVal;
            PropVariantClear(&value);
        }
        // asking for it takes longer than all the rest, so it is kept
        using Manager = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
        static std::mutex one;
        alignas(Manager) static char room[sizeof(Manager)];
        static Manager& kept = *::new (room) Manager(nullptr);  // never taken apart: Windows may be gone before it
        Manager manager{nullptr};
        {
            std::lock_guard hold(one);
            if (!kept) kept = Manager::RequestAsync().get();
            manager = kept;
        }
        for (auto session : manager.GetSessions()) {
            std::wstring id(session.SourceAppUserModelId());
            bool view = StrStrIW(id.c_str(), L"webview2"), fits;
            if (view) fits = web && !sound.empty();  // such apps don't say which one they are, so it has to make sound as well
            else if (!_wcsicmp(id.c_str(), exe.c_str()) || (!own.empty() && !_wcsicmp(id.c_str(), own.c_str()))) fits = true;
            else if (!_wcsicmp(stem.c_str(), L"firefox")) fits = id.size() == 16 && id.find_first_not_of(L"0123456789ABCDEFabcdef") == std::wstring::npos;
            else fits = stem.size() > 2 && _wcsicmp(stem.c_str(), L"explorer") && StrStrIW(id.c_str(), stem.c_str());
            if (fits && (!media || (!IsPlaying(media) && IsPlaying(session)))) media = session;
        }
    } catch (...) {
        Log(L"No media information: %08X", (unsigned)winrt::to_hresult());
    }
    return media;
}

static bool EditPicture(std::vector<DWORD>& pixels, int& w, int& h, HMONITOR monitor);

// The window itself, also where others cover it; the whole screen for the desktop
static bool FinishPicture(const Target& target, std::vector<DWORD>& picture, int cw, int ch, bool edit, bool& cancelled);

static bool Capture(const Target& target, bool& cancelled) {
    RECT whole{}, seen{};
    if (target.app) {
        if (!GetWindowRect(target.window, &whole)) return false;
        if (FAILED(DwmGetWindowAttribute(target.window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof seen)) || IsRectEmpty(&seen)) seen = whole;
        if (IsZoomed(target.window)) {
            // a maximized window reaches a little beyond its screen
            MONITORINFO mi{sizeof mi};
            if (GetMonitorInfoW(target.monitor, &mi)) IntersectRect(&seen, &seen, &mi.rcMonitor);
        }
    } else {
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(target.monitor, &mi)) return false;
        whole = seen = mi.rcMonitor;
    }
    int w = whole.right - whole.left, h = whole.bottom - whole.top;
    RECT part = seen;
    OffsetRect(&part, -whole.left, -whole.top);
    int cw = part.right - part.left, ch = part.bottom - part.top;
    if (w <= 0 || h <= 0 || cw <= 0 || ch <= 0 || part.left < 0 || part.top < 0 || part.right > w || part.bottom > h) return false;

    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    DWORD* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
    bool ok = false;
    std::vector<DWORD> picture((size_t)cw * ch);
    if (bitmap) {
        HGDIOBJ old = SelectObject(dc, bitmap);
        auto take = [&] {
            GdiFlush();
            DWORD any = 0;
            for (int y = 0; y < ch; y++)
                for (int x = 0; x < cw; x++) {
                    DWORD c = bits[(size_t)(y + part.top) * w + x + part.left];
                    any |= c & 0xFFFFFF;
                    picture[(size_t)y * cw + x] = c | 0xFF000000;
                }
            return any != 0;
        };
        ok = target.app && !IsHungAppWindow(target.window) && PrintWindow(target.window, dc, 2 /*PW_RENDERFULLCONTENT*/) && take();
        if (!ok) ok = BitBlt(dc, 0, 0, w, h, screen, whole.left, whole.top, SRCCOPY | CAPTUREBLT) && (take() || true);
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    if (!ok) return false;

    return FinishPicture(target, picture, cw, ch, Setting(L"editPicture", 0), cancelled);
}

static bool FinishPicture(const Target& target, std::vector<DWORD>& picture, int cw, int ch, bool edit, bool& cancelled) {
    if (edit && !EditPicture(picture, cw, ch, target.monitor)) {
        cancelled = true;
        return false;
    }

    // as a PNG into Pictures\Screenshots
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IStream> memory;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    ComPtr<IWICBitmap> source;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &memory)) ||
        FAILED(wic->CreateBitmapFromMemory(cw, ch, GUID_WICPixelFormat32bppBGR, cw * 4, (UINT)picture.size() * 4, (BYTE*)picture.data(), &source)) ||
        FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) || FAILED(encoder->Initialize(memory.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(cw, ch)) || FAILED(frame->SetPixelFormat(&format)) ||
        FAILED(frame->WriteSource(source.Get(), nullptr)) || FAILED(frame->Commit()) || FAILED(encoder->Commit())) return false;
    HGLOBAL file = nullptr;
    STATSTG stat{};
    if (FAILED(GetHGlobalFromStream(memory.Get(), &file)) || FAILED(memory->Stat(&stat, STATFLAG_NONAME))) return false;
    DWORD size = stat.cbSize.LowPart, written = 0;
    bool saved = false;
    PWSTR folder = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_CREATE, nullptr, &folder)) && folder) {
        std::wstring name = target.app && !target.name.empty() ? target.name : L"Screen";
        for (auto& c : name) if (c < 32 || wcschr(L"\\/:*?\"<>|…", c)) c = L'_';
        SYSTEMTIME t;
        GetLocalTime(&t);
        WCHAR time[48];
        swprintf_s(time, L" %04d-%02d-%02d %02d%02d%02d-%03d.png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        HANDLE out = CreateFileW((std::wstring(folder) + L"\\" + name + time).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out != INVALID_HANDLE_VALUE) {
            saved = WriteFile(out, GlobalLock(file), size, &written, nullptr) && written == size;
            GlobalUnlock(file);
            CloseHandle(out);
        }
    }
    CoTaskMemFree(folder);

    // and into the clipboard
    bool copied = false;
    for (int i = 0; i < 10 && !(copied = OpenClipboard(g_menuWindow)); i++) Sleep(15);
    if (copied) {
        EmptyClipboard();
        auto give = [](UINT format, const void* a, size_t na, const void* b, size_t nb) {
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, na + nb);
            if (!memory) return false;
            auto* to = (BYTE*)GlobalLock(memory);
            memcpy(to, a, na);
            if (nb) memcpy(to + na, b, nb);
            GlobalUnlock(memory);
            if (SetClipboardData(format, memory)) return true;
            GlobalFree(memory);
            return false;
        };
        std::vector<DWORD> flipped(picture.size());
        for (int y = 0; y < ch; y++) memcpy(&flipped[(size_t)y * cw], &picture[(size_t)(ch - 1 - y) * cw], cw * 4);
        BITMAPINFOHEADER header{sizeof header, cw, ch, 1, 32, BI_RGB, (DWORD)flipped.size() * 4};
        give(RegisterClipboardFormatW(L"PNG"), GlobalLock(file), size, nullptr, 0);
        GlobalUnlock(file);
        copied = give(CF_DIB, &header, sizeof header, flipped.data(), flipped.size() * 4);
        CloseClipboard();
    }
    return saved && copied;
}

#define GLYPH_SPEAKER "M4 9.5 L7.5 9.5 L12 5.5 L12 18.5 L7.5 14.5 L4 14.5 Z"
static std::string Glyph(int action, bool on, const char* color) {
    auto line = [&](const char* d) { return Line(d, color, 2); };
    auto fill = [&](const char* d) { return std::string("<path fill='") + color + "' d='" + d + "'/>"; };
    switch (action) {
        case aShot: return line("M4 8.5 A2 2 0 0 1 6 6.5 L8 6.5 L9.5 4.5 L14.5 4.5 L16 6.5 L18 6.5 A2 2 0 0 1 20 8.5 L20 17 A2 2 0 0 1 18 19 L6 19 A2 2 0 0 1 4 17 Z M15.2 12.5 A3.2 3.2 0 1 1 8.8 12.5 A3.2 3.2 0 1 1 15.2 12.5 Z");
        case aArea: return line("M4 8 L4 6 A2 2 0 0 1 6 4 L8 4 M16 4 L18 4 A2 2 0 0 1 20 6 L20 8 M20 16 L20 18 A2 2 0 0 1 18 20 L16 20 M8 20 L6 20 A2 2 0 0 1 4 18 L4 16 M12 9 L12 15 M9 12 L15 12");
        case aText: return line("M4 8 L4 6 A2 2 0 0 1 6 4 L8 4 M16 4 L18 4 A2 2 0 0 1 20 6 L20 8 M20 16 L20 18 A2 2 0 0 1 18 20 L16 20 M8 20 L6 20 A2 2 0 0 1 4 18 L4 16 M8.5 10 L8.5 8.5 L15.5 8.5 L15.5 10 M12 8.5 L12 15.8 M10.6 15.8 L13.4 15.8");
        case aMini: return line("M21 11 L21 7 A2 2 0 0 0 19 5 L5 5 A2 2 0 0 0 3 7 L3 16 A2 2 0 0 0 5 18 L9 18") + (on ? line("M13.5 14 L19.5 20 M19.5 14 L13.5 20") : fill("M14 13 L20 13 A1.5 1.5 0 0 1 21.5 14.5 L21.5 18.5 A1.5 1.5 0 0 1 20 20 L14 20 A1.5 1.5 0 0 1 12.5 18.5 L12.5 14.5 A1.5 1.5 0 0 1 14 13 Z"));
        case aMin: return line("M5 12 L19 12");
        case aClose: return line("M6.5 6.5 L17.5 17.5 M17.5 6.5 L6.5 17.5");
        case aColor: return line("M12 3.8 C10 6.8 6 10.6 6 14.2 A6 6 0 0 0 18 14.2 C18 10.6 14 6.8 12 3.8 Z") + fill("M12 20 A6 6 0 0 1 6 14.2 L18 14.2 A6 6 0 0 1 12 20 Z");
        case aSites: return line("M12 4 A8 8 0 1 0 12 20 A8 8 0 1 0 12 4 Z M4 12 L20 12 M12 4 C8.4 8 8.4 16 12 20 M12 4 C15.6 8 15.6 16 12 20");
        case aPin: return line("M8.5 4 L15.5 4 M10 4 L10 10 L7 14 L17 14 L14 10 L14 4 M12 14 L12 20.5") + (on ? fill("M10 4 L10 10 L7 14 L17 14 L14 10 L14 4 Z") : "");
        case aMute: return fill(GLYPH_SPEAKER) + line(GLYPH_SPEAKER) + line(on ? "M16 9.5 L21 14.5 M21 9.5 L16 14.5" : "M15.4 9 A4.2 4.2 0 0 1 15.4 15 M18 6.5 A7.8 7.8 0 0 1 18 17.5");
        case aPlay: return on ? line("M9 7 L9 17 M15 7 L15 17") + line("M8.6 7 L8.6 17 M15.4 7 L15.4 17") : fill("M8 6 L18 12 L8 18 Z") + line("M8 6 L18 12 L8 18 Z");
        case gBigger: return line("M12 6 L12 18 M6 12 L18 12");
        case gSmaller: return line("M6 12 L18 12");
        case gBack: return line("M14 5 L19 5 L19 10 M19 5 L12 12 M10 6 L7 6 A2 2 0 0 0 5 8 L5 17 A2 2 0 0 0 7 19 L16 19 A2 2 0 0 0 18 17 L18 14");
        default: return line("M5 12.5 L10 17.5 L19 7");
    }
}
