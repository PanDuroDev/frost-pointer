#pragma once
// Sites that are opened with one click

static constexpr size_t kMostSites = 15;
struct Site { std::wstring url, host; };
static std::mutex g_siteLock;
static std::atomic<int> g_siteVersion{1};

// "youtube", "youtube.com/feed" and whole addresses; empty when it is not an address of a site
static std::wstring CleanAddress(std::wstring s) {
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    while (!s.empty() && iswspace(s.front())) s.erase(0, 1);
    size_t at = s.find(L"://");
    if (at == std::wstring::npos) s = (!_wcsnicmp(s.c_str(), L"localhost", 9) ? L"http://" : L"https://") + s;
    else if (_wcsnicmp(s.c_str(), L"https://", 8) && _wcsnicmp(s.c_str(), L"http://", 7)) return {};
    at = s.find(L"://") + 3;
    size_t end = std::min(s.find_first_of(L"/?#", at), s.size());
    std::wstring host = s.substr(at, end - at), name = host.substr(0, host.find(L':'));
    if (name.empty() || s.size() > 1000 || name.front() == L'.' || name.back() == L'.' || name.find(L"..") != std::wstring::npos || host.find(L'@') != std::wstring::npos) return {};
    if (name.size() < host.size() && (host.size() == name.size() + 1 || host.find_first_not_of(L"0123456789", name.size() + 1) != std::wstring::npos)) return {};
    for (WCHAR c : s) if (c <= 32 || wcschr(L"\"<>\\^`{|}", c)) return {};
    for (WCHAR c : name) if (c < 128 && !iswalnum(c) && c != L'.' && c != L'-') return {};
    if (name.find(L'.') == std::wstring::npos && _wcsicmp(name.c_str(), L"localhost")) s.insert(at + name.size(), L".com");
    return s;
}

static std::wstring HostOf(const std::wstring& url) {
    size_t at = url.find(L"://") + 3;
    std::wstring host = url.substr(at, std::min(url.find_first_of(L"/?#", at), url.size()) - at);
    if (!_wcsnicmp(host.c_str(), L"www.", 4)) host.erase(0, 4);
    return host;
}

static std::vector<Site> LoadSites() {
    std::vector<WCHAR> text(20000);
    std::vector<Site> sites;
    ReadSites(text);
    for (WCHAR *next = nullptr, *line = wcstok_s(text.data(), L"\n", &next); line && sites.size() < kMostSites; line = wcstok_s(nullptr, L"\n", &next)) {
        std::wstring url = CleanAddress(line);  // others can write there too
        if (!url.empty()) sites.push_back({url, HostOf(url)});
    }
    return sites;
}

static bool SaveSites(const std::vector<Site>& sites) {
    std::wstring all;
    for (auto& s : sites) all += s.url + L"\n";
    bool ok = WriteSites(all);
    g_siteVersion++;
    return ok;
}

static std::wstring IconFile(const std::wstring& host) {
    std::wstring path = DataFolder();
    if (path.empty()) return {};
    unsigned long long hash = 14695981039346656037ull;
    for (WCHAR c : host) hash = (hash ^ towlower(c)) * 1099511628211ull;
    WCHAR name[40];
    swprintf_s(name, L"\\site-%016llx.png", hash);
    return path + name;
}

static std::vector<BYTE> Download(const std::wstring& url, size_t most) {
    std::vector<BYTE> data;
    ComPtr<IStream> stream;
    if (FAILED(URLOpenBlockingStreamW(nullptr, url.c_str(), &stream, 0, nullptr))) return data;
    BYTE part[8192];
    ULONG got = 0;
    while (data.size() < most && SUCCEEDED(stream->Read(part, sizeof part, &got)) && got) data.insert(data.end(), part, part + got);
    return data;
}

// Any picture becomes a PNG of 64 pixels
static bool KeepIcon(std::vector<BYTE>& data, const std::wstring& file) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IStream> in;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> best;
    if (data.size() < 30) return false;
    in.Attach(SHCreateMemStream(data.data(), (UINT)data.size()));
    if (!in || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateDecoderFromStream(in.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) return false;
    UINT frames = 0, most = 0;
    decoder->GetFrameCount(&frames);
    for (UINT i = 0; i < std::min(frames, 20u); i++) {
        ComPtr<IWICBitmapFrameDecode> frame;
        UINT w = 0, h = 0;
        if (SUCCEEDED(decoder->GetFrame(i, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w > most && w <= 2048 && h <= 2048) most = w, best = frame;
    }
    ComPtr<IWICFormatConverter> color;
    ComPtr<IWICBitmapScaler> scaled;
    ComPtr<IWICStream> out;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    return best && SUCCEEDED(wic->CreateFormatConverter(&color)) && SUCCEEDED(color->Initialize(best.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(wic->CreateBitmapScaler(&scaled)) &&
           SUCCEEDED(scaled->Initialize(color.Get(), 64, 64, WICBitmapInterpolationModeFant)) && SUCCEEDED(wic->CreateStream(&out)) && SUCCEEDED(out->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) && SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
           SUCCEEDED(encoder->Initialize(out.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(64, 64)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
           SUCCEEDED(frame->WriteSource(scaled.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

static std::string Attribute(const std::string& tag, const char* name) {
    const char* at = StrStrIA(tag.c_str(), name);
    if (!at) return {};
    at += strlen(name);
    while (*at == ' ') at++;
    if (*at++ != '=') return {};
    while (*at == ' ') at++;
    char quote = *at == '"' || *at == '\'' ? *at++ : ' ';
    const char* end = at;
    while (*end && *end != quote && *end != '>') end++;
    return {at, end};
}

// The picture of a site comes from the site itself, once, when it is added
static void FetchIcon(const Site& site) {
    std::wstring file = IconFile(site.host), root = site.url.substr(0, std::min(site.url.find_first_of(L"/?#", site.url.find(L"://") + 3), site.url.size())) + L"/";
    if (file.empty()) return;
    std::vector<std::pair<int, std::wstring>> found{{1, root + L"favicon.ico"}};
    auto page = Download(root, 600000);
    std::string html(page.begin(), page.end());
    for (const char* at = html.c_str(); (at = StrStrIA(at, "<link"));) {
        const char* end = strchr(at, '>');
        if (!end) break;
        std::string tag(at, end), rel = Attribute(tag, " rel"), href = Attribute(tag, " href");
        at = end;
        if (!StrStrIA(rel.c_str(), "icon") || StrStrIA(rel.c_str(), "mask") || href.empty() || StrStrIA(href.c_str(), ".svg") || !_strnicmp(href.c_str(), "data:", 5)) continue;
        for (size_t amp; (amp = href.find("&amp;")) != std::string::npos;) href.erase(amp + 1, 4);
        WCHAR relative[2100] = L"", whole[2100] = L"";
        DWORD length = ARRAYSIZE(whole);
        MultiByteToWideChar(CP_UTF8, 0, href.c_str(), -1, relative, ARRAYSIZE(relative) - 1);
        if (FAILED(UrlCombineW(root.c_str(), relative, whole, &length, 0)) || _wcsnicmp(whole, L"http", 4)) continue;
        int size = std::min(atoi(Attribute(tag, " sizes").c_str()), 256);
        found.push_back({StrStrIA(rel.c_str(), "apple") ? std::max(size, 120) : std::max(size, 2), whole});
    }
    std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < std::min<size_t>(found.size(), 5) && !g_quit; i++) {
        auto data = Download(found[i].second, 2000000);
        if (KeepIcon(data, file)) break;
        DeleteFileW(file.c_str());
    }
    g_siteVersion++;
}

enum { sAdded, sAlready, sFull, sWrong, sFailed };
static int AddSite(const std::wstring& typed) {
    std::wstring url = CleanAddress(typed);
    if (url.empty()) return sWrong;
    Site site{url, HostOf(url)};
    {
        std::lock_guard lock(g_siteLock);
        auto sites = LoadSites();
        for (auto& s : sites) if (s.url == url) return sAlready;
        if (sites.size() >= kMostSites) return sFull;
        sites.push_back(site);
        if (!SaveSites(sites)) return sFailed;
    }
    Aside([site] { FetchIcon(site); });
    return sAdded;
}

static void RemoveSite(const Site& site) {
    std::lock_guard lock(g_siteLock);
    auto sites = LoadSites();
    bool shared = false;
    std::erase_if(sites, [&](auto& s) { return s.url == site.url; });
    for (auto& s : sites) shared |= s.host == site.host;
    if (!shared) DeleteFileW(IconFile(site.host).c_str());
    SaveSites(sites);
}

static bool IsBrowser(const std::wstring& path) {
    std::wstring exe = path.substr(path.find_last_of(L'\\') + 1);
    for (auto name : {L"msedge.exe", L"chrome.exe", L"firefox.exe", L"brave.exe", L"opera.exe", L"vivaldi.exe", L"arc.exe", L"zen.exe", L"librewolf.exe", L"waterfox.exe", L"floorp.exe", L"chromium.exe", L"thorium.exe", L"browser.exe", L"tor.exe", L"duckduckgo.exe"})
        if (!_wcsicmp(exe.c_str(), name)) return true;
    return false;
}

// In the browser that was clicked, or from the desktop in the usual one
static void OpenSite(const std::wstring& url, const std::wstring& browser) {
    ToFront(nullptr);
    INT_PTR done = browser.empty() ? (INT_PTR)ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL) : (INT_PTR)ShellExecuteW(nullptr, L"open", browser.c_str(), (L"\"" + url + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    if (done <= 32) Tell(false, Say().failed);
}


// The little window in which the address is typed
// What is typed into the field for a new site. Windows' own text field does the work (typing, selecting, pasting, other
// keyboards) in a window that cannot be seen; the ring draws a picture of it into the glass
struct FieldView {
    std::mutex lock;
    std::vector<BYTE> pixels;
    int w = 0, h = 0, caret = 0;
    bool empty = true, front = false;
};
static FieldView g_view;
static std::atomic<int> g_viewVersion{1}, g_editTurn{0};
static std::atomic<HWND> g_field;
enum { eCancel, eDone, eRefused, eLeft };

class SiteEditor {
    static constexpr UINT kSubmit = WM_APP + 1;
    HWND window = nullptr, field = nullptr;
    HDC memory = nullptr;
    HBITMAP section = nullptr;
    HGDIOBJ old = nullptr;
    BYTE* bits = nullptr;
    SIZE size{};
    int turn = 0;
    bool was = false, leaving = false;

    void Answer(int what, PCWSTR why = nullptr) { if (g_editTurn == turn) PostMessageW(g_menuWindow, MENU_EDIT, what, (LPARAM)why); }

    void Submit() {
        WCHAR text[1100] = L"";
        GetWindowTextW(field, text, ARRAYSIZE(text));
        const auto& say = Say();
        int r = AddSite(text);
        if (r == sAdded) leaving = true, Answer(eDone);
        else Answer(eRefused, r == sWrong ? say.siteWrong : r == sAlready ? say.siteAlready : r == sFull ? say.siteFull : say.failed), SendMessageW(field, EM_SETSEL, 0, -1);
    }

    // Hands the ring a new picture of the field when something has changed
    void Show() {
        size_t bytes = (size_t)size.cx * size.cy * 4;
        memset(bits, 0, bytes);
        SendMessageW(field, WM_PRINTCLIENT, (WPARAM)memory, PRF_CLIENT | PRF_ERASEBKGND);
        GdiFlush();
        for (size_t i = 0; i < bytes; i += 4) bits[i + 3] = std::max({bits[i], bits[i + 1], bits[i + 2]});
        POINT caret{};
        GetCaretPos(&caret);
        bool empty = !GetWindowTextLengthW(field), front = GetFocus() == field && GetForegroundWindow() == window;
        std::lock_guard hold(g_view.lock);
        if (g_view.w == size.cx && g_view.h == size.cy && g_view.pixels.size() == bytes && g_view.caret == caret.x && g_view.empty == empty && g_view.front == front && !memcmp(g_view.pixels.data(), bits, bytes)) return;
        g_view.pixels.assign(bits, bits + bytes);
        g_view.w = size.cx, g_view.h = size.cy, g_view.caret = caret.x, g_view.empty = empty, g_view.front = front;
        g_viewVersion++;
    }

    LRESULT Handle(UINT message, WPARAM wp, LPARAM lp) {
        switch (message) {
            case WM_TIMER: if (g_quit || g_editTurn != turn) leaving = true, DestroyWindow(window); else Show(); return 0;
            case WM_CTLCOLOREDIT: SetTextColor((HDC)wp, RGB(255, 255, 255)); SetBkColor((HDC)wp, 0); return (LRESULT)GetStockObject(BLACK_BRUSH);
            case kSubmit: Submit(); return 0;
            case WM_ACTIVATE:
                if (LOWORD(wp) != WA_INACTIVE) was = true, SetFocus(field);
                else if (was && !leaving) Answer(eLeft);  // the keyboard is elsewhere now
                return 0;
            case WM_SETFOCUS: SetFocus(field); return 0;
            case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams), ((SiteEditor*)((CREATESTRUCTW*)lp)->lpCreateParams)->window = window;
        auto* self = (SiteEditor*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->Handle(message, wp, lp) : DefWindowProcW(window, message, wp, lp);
    }

    // An address that was just copied is most likely the one to add
    static std::wstring Copied() {
        std::wstring text;
        if (!OpenClipboard(nullptr)) return text;
        if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
            if (auto* chars = (const WCHAR*)GlobalLock(data)) text.assign(chars, wcsnlen(chars, std::min<size_t>(GlobalSize(data) / 2, 1100))), GlobalUnlock(data);
        }
        CloseClipboard();
        return !_wcsnicmp(text.c_str(), L"http", 4) ? CleanAddress(text) : std::wstring();
    }

   public:
    void Run(RECT at, float scale, int id) {
        turn = id;
        size = {at.right - at.left, at.bottom - at.top};
        HWND before = GetForegroundWindow();
        WNDCLASSW c{};
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = kEditorClass;
        c.lpfnWndProc = Proc;
        c.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
        RegisterClassW(&c);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
        memory = CreateCompatibleDC(nullptr);
        section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        // evenly smoothed letters: coloured edges would not suit the glass
        HFONT font = CreateFontW(-(int)lroundf(15 * scale), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        if (section && CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, kEditorClass, L"", WS_POPUP | WS_CLIPCHILDREN, at.left, at.top, size.cx, size.cy, nullptr, nullptr, c.hInstance, this)) {
            old = SelectObject(memory, section);
            SetLayeredWindowAttributes(window, 0, 1, LWA_ALPHA);
            field = CreateWindowExW(0, L"EDIT", Copied().c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, size.cx, size.cy, window, nullptr, c.hInstance, nullptr);
            SendMessageW(field, WM_SETFONT, (WPARAM)font, 0);
            SendMessageW(field, EM_SETLIMITTEXT, 1000, 0);
            SendMessageW(field, EM_SETSEL, 0, -1);
            Show();
            SetTimer(window, 1, 15, nullptr);
            ShowWindow(window, SW_SHOWNOACTIVATE);
            g_field = window;
            ToFront(window);
            SetFocus(field);
            MSG m;
            while (GetMessageW(&m, nullptr, 0, 0) > 0) {
                if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) { Submit(); continue; }
                if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { Answer(eCancel); continue; }
                if (m.message == WM_RBUTTONDOWN) continue;
                if (m.message == WM_RBUTTONUP) { SendMessageW(field, WM_PASTE, 0, 0); continue; }  // its menu would lie outside the ring
                // the keyboard goes back to the app it came from
                if (m.message == WM_TIMER && m.hwnd == window && g_editTurn != turn && GetForegroundWindow() == window && IsWindow(before)) leaving = true, SetForegroundWindow(before);
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            HWND mine = window;
            g_field.compare_exchange_strong(mine, nullptr);
            SelectObject(memory, old);
        }
        if (section) DeleteObject(section);
        DeleteDC(memory);
        DeleteObject(font);
    }
};
