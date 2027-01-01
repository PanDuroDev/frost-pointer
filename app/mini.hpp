#pragma once
// The floating window: a live picture of an app, its frame and its bar of glass

class MiniWindow {
    enum { bPlay, bSmaller, bBigger, bBack, bClose, bCount };
    static constexpr int kGrip = 7;
    static constexpr float kRow = 32, kAbove = 8, kStep = 34, kRound = 15;  // the bar: its height, the room below it, one button
    HWND window = nullptr, source = nullptr, held = nullptr;
    std::shared_ptr<Target> target;
    HTHUMBNAIL picture = nullptr;
    float shape = 1, dpi = 1;
    int strip = 32, hover = -1, pressed = -1, ticks = 0;
    // the glass only shows the bar; the window `bar`, which cannot be seen, takes the mouse
    HWND bar = nullptr, glass = nullptr;
    int gw = 0, gh = 0;
    RECT row{};
    POINT grip{};
    bool dragging = false;
    bool lively = true, fresh = true, drawn = false;
    double last = 0, changedAt = 0;
    Bounce open, grow[bCount], wide[bCount], press[bCount], pullX, pullY;
    int pulling = -1;
    Shine shine;
    Sight sight;
    Liquid liquid;
    Easel easel;
    HDC memory = nullptr;
    HBITMAP section = nullptr;
    HGDIOBJ old = nullptr;
    BYTE* out = nullptr;
    std::vector<DWORD> behind;
    std::vector<BYTE> marks;
    std::vector<Drop> drops;
    static constexpr UINT kFound = WM_APP + 20;
    struct Found { MediaSession media; };
    bool looking = false, playing = false, tracking = false, active = false, aside = false;
    double sentAt = 0;
    ComPtr<IDWriteTextFormat> font;

    int Size(float v) const { return (int)lroundf(v * dpi); }
    int Above() const { return Size(kRow + kAbove + 4); }

    RECT Picture() const {
        RECT r;
        GetClientRect(window, &r);
        return r;
    }

    void Fit() {
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY;
        p.fVisible = p.fSourceClientAreaOnly = TRUE;
        p.opacity = 255;
        p.rcDestination = Picture();
        if (picture) DwmUpdateThumbnailProperties(picture, &p);
    }

    bool Has(int button) const { return button != bPlay || target->media; }

    RECT Button(int button) const {
        RECT r;
        GetClientRect(window, &r);
        int w = Size(kStep), x = r.right;
        for (int i = bCount - 1; i >= 0; i--) {
            if (!Has(i)) continue;
            x -= w;
            if (i == button) return {x, 0, x + w, strip};
        }
        return {};
    }

    int ButtonAt(POINT p) const {
        for (int i = 0; i < bCount; i++) {
            RECT r = Button(i);
            if (PtInRect(&r, p)) return i;
        }
        return -1;
    }

    void Scale(float by, POINT around) {
        RECT r;
        GetWindowRect(window, &r);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
        int most = std::min((int)(mi.rcWork.right - mi.rcWork.left), (int)((mi.rcWork.bottom - mi.rcWork.top - Above()) * shape));
        int w = r.right - r.left, h = r.bottom - r.top, nw = std::clamp((int)lroundf(w * by), std::min(Size(240), most), most), nh = (int)lroundf(nw / shape);
        int x = around.x - (int)((double)(around.x - r.left) * nw / w), y = around.y - (int)((double)(around.y - r.top) * nh / h);
        x = std::clamp(x, (int)mi.rcWork.left, std::max((int)mi.rcWork.left, (int)mi.rcWork.right - nw)), y = std::clamp(y, (int)mi.rcWork.top + Above(), std::max((int)mi.rcWork.top + Above(), (int)mi.rcWork.bottom - nh));
        SetWindowPos(window, nullptr, x, y, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    // The same spot in the real window
    void Pass(UINT message, WPARAM wp, POINT p) {
        RECT r = Picture(), c;
        if (r.right <= r.left || r.bottom <= r.top || !GetClientRect(source, &c)) return;
        POINT to{(LONG)((p.x - r.left + .5) * c.right / (r.right - r.left)), (LONG)((p.y - r.top + .5) * c.bottom / (r.bottom - r.top))};
        ClientToScreen(source, &to);
        HWND child = held;
        if (!child) {
            child = source;
            for (int i = 0; i < 20; i++) {
                POINT q = to;
                ScreenToClient(child, &q);
                HWND next = ChildWindowFromPointEx(child, q, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
                if (!next || next == child) break;
                child = next;
            }
        }
        if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN) held = child;
        if (message != WM_MOUSEWHEEL) ScreenToClient(child, &to);
        if (!PostMessageW(child, message, wp, MAKELPARAM(to.x, to.y)) && GetLastError() == ERROR_ACCESS_DENIED && message != WM_MOUSEMOVE) Tell(false, Say().denied);
        if (message != WM_MOUSEMOVE) sentAt = Now();
    }

    void First(HWND made) { if (!window) window = made; }

    static float Smooth(double t) { float u = (float)std::clamp(t, 0., 1.); return u * u * (3 - 2 * u); }

    bool Canvas(int w, int h) {
        if (gw == w && gh == h && section) return true;
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        if (!memory) memory = CreateCompatibleDC(nullptr);
        if (section) SelectObject(memory, old), DeleteObject(section);
        section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&out, nullptr, 0);
        old = section ? SelectObject(memory, section) : nullptr;
        gw = w, gh = h, fresh = true;
        behind.assign((size_t)w * h, 0), marks.resize((size_t)w * h * 4);
        return section;
    }

    // The bar comes out of the picture as one drop that parts into the name and the buttons
    bool Compose(bool again = false) {
        if (!liquid.Ready(gw, gh)) return false;
        if (fresh) {
            sight.Read(behind.data(), gw, gh, {gw / 2 - (row.right - row.left) / 2, gh / 2 - strip / 2, gw / 2 + (row.right - row.left) / 2, gh / 2 + strip / 2});
            if (!sight.Known()) sight.Step(liquid.light, g_settings.theme, 0), liquid.light.amount = GlassAmount();
            liquid.Behind(behind.data()), fresh = false;
        }
        auto pour = [&] { float wet = 1 - Smooth(open.x); return liquid.Draw(drops, marks.data(), dpi, 2.6f + 7 * wet, 0, 0, std::min(1.f, open.x * 6), out); };
        if (again && !drops.empty()) return pour();  // the same bar, only something else shines through
        if (!easel.Begin(gw, gh)) return false;
        auto* dc = easel.dc.Get();
        auto home = D2D1::Matrix3x2F::Scale(dpi, dpi) * D2D1::Matrix3x2F::Translation(gw / 2.f, gh / 2.f);
        dc->Clear(D2D1::ColorF(0, 0, 0, 0));
        drops.clear();
        bool black = liquid.light.tone > .5f;
        float half = (row.right - row.left) / 2.f / dpi, part = open.x, wet = 1 - Smooth(part), up = (kRow / 2 + kAbove) * (1 - std::min(part, 1.f)), shown = Smooth((part - .55f) / .4f);
        float soft = .75f + 6 * wet, first = half;
        for (int i = 0; i < bCount; i++) {
            if (!Has(i)) continue;
            RECT r = Button(i);
            float goal = (r.left + r.right) / 2.f / dpi - half, over = std::clamp(grow[i].x, 0.f, 1.f), ease = .55f + .45f * std::min(part, 1.f), size = (kRound + 1.6f * grow[i].x + 1.3f * press[i].x) * ease, broad = (kRound + 1.6f * wide[i].x + 1.3f * press[i].x) * ease, x = goal * part, y = up;
            if (i == pulling) x += pullX.x, y += pullY.x;
            first = std::min(first, goal - kStep / 2);
            bool red = i == bClose;
            drops.push_back({0, 0, 0, 0, 0, 0, size, soft, {1, red ? .27f : 1, red ? .23f : 1, (red ? .82f : .14f) * over}, x, y, broad, size});
            static constexpr int kGlyphs[] = {aPlay, gSmaller, gBigger, gBack, aClose};
            std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>" + Glyph(kGlyphs[i], playing, black && !(red && over > .5f) ? DARK : EDGE) + "</svg>";
            ComPtr<IStream> stream;
            ComPtr<ID2D1SvgDocument> doc;
            stream.Attach(SHCreateMemStream((const BYTE*)svg.data(), (UINT)svg.size()));
            float s = .66f * size / kRound * shown;
            if (s < .05f || !stream || FAILED(dc->CreateSvgDocument(stream.Get(), {24, 24}, &doc))) continue;
            dc->SetTransform(D2D1::Matrix3x2F::Translation(-12, -12) * D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(x, y) * home);
            dc->DrawSvgDocument(doc.Get());
        }
        // what is left of the row carries the name, and moves the window
        float l = -half, r = first - 3, mid = (l + r) / 2, wide = std::max(kRound, (r - l) / 2);
        drops.push_back({0, 0, 0, 0, 0, 0, kRound, soft, {0, 0, 0, 0}, mid * part, up, kRound + (wide - kRound) * std::clamp(part, 0.f, 1.1f), kRound});
        dc->SetTransform(home);
        ComPtr<IDWriteTextLayout> text;
        float room = 2 * wide - 26, said = Smooth((part - .84f) / .16f);
        if (!font) easel.write->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13, L"", &font);
        if (font && room > 20 && said > 0 && SUCCEEDED(easel.write->CreateTextLayout(target->name.c_str(), (UINT32)target->name.size(), font.Get(), room, kRow, &text))) {
            text->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            text->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
            ComPtr<IDWriteInlineObject> dots;
            easel.write->CreateEllipsisTrimmingSign(font.Get(), &dots);
            text->SetTrimming(&trim, dots.Get());
            dc->DrawTextLayout({mid * part - room / 2, up - kRow / 2 - .5f}, text.Get(), easel.Ink(black ? 0x1B1B1F : 0xFFFFFF, said));
        }
        return easel.End(marks.data()) && pour();
    }

    // The bar lies right above the picture, or on its upper end where the screen ends
    RECT RowOf(const RECT& r) const {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi);
        int top = std::max((int)r.top - Size(kRow + kAbove), (int)mi.rcWork.top + Size(4));
        return {r.left, top, r.right, top + strip};
    }

    // Picture, bar and glass move in one step, so that none of them stays behind. Near an edge of the screen it holds on to it
    void Drag(POINT p) {
        RECT r;
        GetWindowRect(window, &r);
        int w = r.right - r.left, h = r.bottom - r.top, x = p.x - grip.x, y = p.y - grip.y, gap = Size(24), catch_ = Size(12);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
        auto snap = [&](int v, int lo, int hi) { return abs(v - lo) < catch_ ? lo : abs(v - hi) < catch_ ? hi : v; };
        x = snap(x, mi.rcWork.left + gap, mi.rcWork.right - w - gap);
        y = snap(y, mi.rcWork.top + Above() + gap / 2, mi.rcWork.bottom - h - gap);
        if (x == r.left && y == r.top) return;
        RECT to{x, y, x + w, y + h};
        row = RowOf(to);
        constexpr UINT flags = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        HDWP all = BeginDeferWindowPos(3);
        if (all) all = DeferWindowPos(all, window, nullptr, x, y, 0, 0, flags);
        if (all) all = DeferWindowPos(all, bar, nullptr, row.left, row.top, 0, 0, flags);
        if (POINT g = Corner(); all && drawn) all = DeferWindowPos(all, glass, nullptr, g.x, g.y, 0, 0, flags);
        if (!all || !EndDeferWindowPos(all)) row = {}, SetWindowPos(window, nullptr, x, y, 0, 0, flags);  // that places the others too
        // timers wait while the mouse moves, but what shines through the glass shall keep up
        if (Now() - last > .03) Live();
        Wake();
    }

    void Place() {
        if (!bar) return;
        RECT r;
        GetWindowRect(window, &r);
        RECT now = RowOf(r);
        if (EqualRect(&now, &row)) return;
        bool wide = now.right - now.left != row.right - row.left;
        row = now;
        SetWindowPos(bar, nullptr, row.left, row.top, row.right - row.left, strip, SWP_NOZORDER | SWP_NOACTIVATE);
        // at once together with the picture; what shines through it follows
        if (!wide && drawn) { POINT p = Corner(); SetWindowPos(glass, nullptr, p.x, p.y, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE); }
        else if (drawn) Show();
        changedAt = Now();
        Wake();
    }

    POINT Corner() const { return {(row.left + row.right) / 2 - gw / 2, (row.top + row.bottom) / 2 - gh / 2}; }

    void Wake() {
        lively = true;
        if (glass) SetTimer(window, 2, USER_TIMER_MINIMUM, nullptr);
    }

    // The screen below the bar. False: still the same
    bool Look() {
        HDC screen = GetDC(nullptr);
        POINT p = Corner();
        bool ok = BitBlt(memory, 0, 0, gw, gh, screen, p.x, p.y, SRCCOPY);
        ReleaseDC(nullptr, screen);
        GdiFlush();
        size_t n = (size_t)gw * gh * 4;
        if (!ok || !memcmp(behind.data(), out, n)) return false;
        memcpy(behind.data(), out, n);
        return fresh = true;
    }

    void Show(bool look = true) {
        // in steps, so that not every width asks for new memory
        int w = (row.right - row.left + Size(56) + 127) / 128 * 128, h = strip + Size(64);
        w += (w ^ (row.right - row.left)) & 1;
        if (!Canvas(w, h)) return;
        if (look) Look();
        if (!Compose(!look)) { fresh = true; return; }
        POINT to = Corner(), from{};
        SIZE s{gw, gh};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        drawn = UpdateLayeredWindow(glass, nullptr, &to, &s, memory, &from, 0, &blend, ULW_ALPHA);
    }

    float fromX = 0, fromY = 0;

    void Live() {
        double now = Now();
        float dt = (float)std::clamp(now - last, .001, .034);
        last = now;
        bool moves = open.Step(1, dt, 190, 21);
        for (int i = 0; i < bCount; i++) moves |= grow[i].Step(hover == i || pressed == i, dt) | wide[i].Swell(hover == i || pressed == i, dt) | press[i].Press(pressed == i, dt);
        POINT p;
        GetCursorPos(&p);
        float px = (p.x - (row.left + row.right) / 2.f) / dpi, py = (p.y - (row.top + row.bottom) / 2.f) / dpi;
        bool holds = pressed >= 0;
        if (holds && pulling != pressed) {
            RECT r = Button(pulling = pressed);
            fromX = px, fromY = py;
            shine.Press(liquid.light, px, py, ((r.left + r.right) - (row.right - row.left)) / 2.f / dpi, 0, kRound, kRound);
        }
        if (!holds) { shine.Release(); if (!pullX.x && !pullY.x) pulling = -1; }
        moves |= pullX.Pulled(holds ? Give(px - fromX, 9) : 0, holds, dt) | pullY.Pulled(holds ? Give(py - fromY, 9) : 0, holds, dt);
        bool black = liquid.light.tone > .5f;
        bool gleams = shine.Aim(tracking, px, py, dt) | shine.Step(liquid.light, dt) | (sight.Known() && sight.Step(liquid.light, g_settings.theme, dt));
        if (black != (liquid.light.tone > .5f)) moves = true;
        if (!moves && !lively && gleams && section && !drops.empty()) { Look(), Show(false), SetTimer(window, 2, USER_TIMER_MINIMUM, nullptr); return; }
        if (moves || lively) { lively = false; changedAt = now; Show(); return; }
        if (!section) return;
        // nothing moves here: only now and then a look at what is below, oftener while that changes
        if (Look()) changedAt = now, Show(false);
        SetTimer(window, 2, now - changedAt < 1 ? 60 : 250, nullptr);
    }

    void Redraw() { Wake(); }

    void MakeBar() {
        HINSTANCE me = GetModuleHandleW(nullptr);
        WNDCLASSW c{};
        c.style = CS_DBLCLKS;
        c.hInstance = me;
        c.lpszClassName = kMiniBarClass;
        c.lpfnWndProc = Proc;
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&c);
        constexpr DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED;
        glass = CreateWindowExW(ex | WS_EX_TRANSPARENT, kMiniBarClass, L"", WS_POPUP, 0, 0, 1, 1, window, nullptr, me, this);
        bar = CreateWindowExW(ex, kMiniBarClass, L"", WS_POPUP, 0, 0, 1, 1, window, nullptr, me, this);
        if (!glass || !bar) return;
        SetPropW(bar, L"Source", (HANDLE)source);
        SetLayeredWindowAttributes(bar, 0, 1, LWA_ALPHA);
        SetWindowDisplayAffinity(glass, WDA_EXCLUDEFROMCAPTURE);  // else it would see itself
        Place();
        liquid.Ready(64);
    }

    void ShowBar() {
        if (!glass || !bar) return;
        last = Now();
        Show();
        ShowWindow(glass, SW_SHOWNOACTIVATE);
        ShowWindow(bar, SW_SHOWNOACTIVATE);
        Wake();
    }

    void FreeBar() {
        liquid.Free();
        if (section) SelectObject(memory, old), DeleteObject(section);
        if (memory) DeleteDC(memory);
    }

    LRESULT HandleBar(HWND at, UINT message, WPARAM wp, LPARAM lp) {
        if (at != bar) return DefWindowProcW(at, message, wp, lp);
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (message) {
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_RBUTTONUP: if (ButtonAt(p) >= 0) return 0; [[fallthrough]];
            case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_MOUSEWHEEL: Scale(powf(1.1f, GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA), p); return 0;
            case WM_MOUSEMOVE: {
                if (dragging && !(wp & MK_LBUTTON)) ReleaseCapture();
                if (dragging) { GetCursorPos(&p); Drag(p); return 0; }
                if (!tracking) {
                    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, bar, 0};
                    tracking = TrackMouseEvent(&t);
                }
                int over = ButtonAt(p);
                if (over != hover) hover = over, Redraw();
                else SetTimer(window, 2, USER_TIMER_MINIMUM, nullptr);  // the light goes with the pointer
                return 0;
            }
            case WM_MOUSELEAVE: tracking = false; if (hover >= 0) hover = -1, Redraw(); return 0;
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
                if (ButtonAt(p) < 0 && message == WM_LBUTTONDBLCLK) { Press(bBack); return 0; }
                SetCapture(bar);
                pressed = ButtonAt(p), dragging = pressed < 0;
                if (dragging) { RECT r; GetWindowRect(window, &r); ClientToScreen(bar, &p), grip = {p.x - r.left, p.y - r.top}; }
                Redraw();
                return 0;
            case WM_LBUTTONUP: {
                int was = pressed;
                pressed = -1, dragging = false;
                ReleaseCapture();
                if (was < 0) return 0;
                Redraw();
                if (ButtonAt(p) == was) Press(was);
                return 0;
            }
            case WM_CAPTURECHANGED: dragging = false; if (pressed >= 0) pressed = -1, Redraw(); return 0;
            case WM_ERASEBKGND: return 1;
        }
        return DefWindowProcW(bar, message, wp, lp);
    }

    void Press(int button) {
        RECT r;
        GetWindowRect(window, &r);
        POINT middle{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
        switch (button) {
            case bPlay: TogglePlay(target->media), playing = !playing, ticks = 0, Redraw(); break;
            case bSmaller: Scale(1 / 1.2f, middle); break;
            case bBigger: Scale(1.2f, middle); break;
            case bBack: DestroyWindow(window), SetForegroundWindow(source); break;
            case bClose: DestroyWindow(window); break;
        }
    }

    void Tick() {
        if (!IsWindow(source) || g_quit) { DestroyWindow(window); return; }
        RECT r;
        if (aside) {
            // somebody put the real window elsewhere: then it is wanted there
            MONITORINFO mi{sizeof mi};
            GetWindowRect(source, &r);
            GetMonitorInfoW(MonitorFromPoint({GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1, r.top}, MONITOR_DEFAULTTONEAREST), &mi);
            bool front = GetForegroundWindow() == source;
            if (ticks > 4 && (IsIconic(source) || abs(r.left - (mi.rcMonitor.right - 1)) > 40)) { BringBack(source, IsIconic(source)); DestroyWindow(window); return; }
            // chosen in the taskbar or with Alt + Tab, not by a click in here
            if (front && !active && ticks > 4 && Now() - sentAt > 1.5) { DestroyWindow(window); return; }
            active = front;
        }
        if (!IsIconic(source) && GetClientRect(source, &r) && r.bottom > 20 && r.right > 20 && fabsf((float)r.right / r.bottom - shape) > .01f) {
            shape = (float)r.right / r.bottom;
            POINT middle;
            GetWindowRect(window, &r);
            middle = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            Scale(1, middle);
        }
        // the video may have started only now
        if (!target->media && !looking && ticks % 8 == 7) {
            looking = true;
            Aside([w = window, source = source, pid = target->pid, path = target->path] {
                Target now;
                now.window = source, now.pid = pid, now.path = path, now.app = true;
                now.Listen();
                auto* found = new Found{now.Player()};
                if (!PostMessageW(w, kFound, 0, (LPARAM)found)) delete found;
            });
        }
        bool now = IsPlaying(target->media);
        if (now != playing && ticks > 1) playing = now, Redraw();
        ticks++;
    }

    LRESULT Handle(UINT message, WPARAM wp, LPARAM lp) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (message) {
            case WM_NCCALCSIZE: if (wp) return 0; break;  // no frame of its own, but Windows resizes it at the edges
            case WM_NCACTIVATE: return TRUE;
            case WM_NCHITTEST: {
                RECT r;
                GetWindowRect(window, &r);
                int g = Size(kGrip), x = p.x < r.left + g ? 0 : p.x >= r.right - g ? 2 : 1, y = p.y < r.top + g / 2 ? 0 : p.y >= r.bottom - g ? 2 : 1;
                // corners are easier to catch
                int big = Size(18);
                if (y == 2 || (x != 1 && p.y > r.bottom - big)) x = p.x < r.left + big ? 0 : p.x >= r.right - big ? 2 : x, y = x != 1 ? 2 : y;
                static constexpr int kHits[3][3] = {{HTTOPLEFT, HTTOP, HTTOPRIGHT}, {HTLEFT, HTCLIENT, HTRIGHT}, {HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT}};
                if (kHits[y][x] != HTCLIENT) return kHits[y][x];
                return HTCLIENT;
            }
            case WM_SIZING: {
                auto& r = *(RECT*)lp;
                int least = Size(240), w = std::max((int)(r.right - r.left), least), h = std::max((int)(r.bottom - r.top), 60);
                if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) w = std::max(least, (int)lroundf(h * shape));
                h = (int)lroundf(w / shape);
                if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r.left = r.right - w; else r.right = r.left + w;
                if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r.top = r.bottom - h; else r.bottom = r.top + h;
                return TRUE;
            }
            case WM_GETMINMAXINFO: {
                auto* m = (MINMAXINFO*)lp;
                m->ptMinTrackSize = {120, 80};
                return 0;
            }
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_SIZE: Fit(); return 0;
            case WM_WINDOWPOSCHANGED: Place(); break;
            case WM_MOUSEWHEEL: {
                POINT at = p;
                ScreenToClient(window, &at);
                // with Ctrl, as over the bar: the size. Else it is for the app
                if (GetKeyState(VK_CONTROL) < 0) Scale(powf(1.1f, GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA), p);
                else Pass(message, wp & ~(WPARAM)0xFFFF, at);
                return 0;
            }
            case WM_MOUSEMOVE: Pass(message, wp & (MK_LBUTTON | MK_RBUTTON), p); return 0;
            case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
                SetCapture(window);
                Pass(message, message == WM_LBUTTONDOWN ? MK_LBUTTON : MK_RBUTTON, p);
                return 0;
            case WM_LBUTTONDBLCLK: return 0;  // a double click makes players fill the screen, which is not wanted from in here
            case WM_LBUTTONUP: case WM_RBUTTONUP:
                if (held) Pass(message, 0, p), held = nullptr;
                ReleaseCapture();
                return 0;
            case WM_CAPTURECHANGED: held = nullptr; return 0;
            case WM_NCRBUTTONUP: case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(window, &ps);
                RECT r = Picture();
                FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
                EndPaint(window, &ps);
                return 0;
            }
            case WM_TIMER: if (wp == 1) Tick(); else Live(); return 0;
            case kFound: {
                std::unique_ptr<Found> found((Found*)lp);
                looking = false;
                if (found->media) target->media = found->media, playing = IsPlaying(found->media), Redraw();
                return 0;
            }
            case WM_DESTROY:
                RemovePropW(window, L"Source");
                if (bar) RemovePropW(bar, L"Source");
                if (aside && IsWindow(source)) BringBack(source);
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams), ((MiniWindow*)((CREATESTRUCTW*)lp)->lpCreateParams)->First(window);
        auto* self = (MiniWindow*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? window == self->window ? self->Handle(message, wp, lp) : self->HandleBar(window, message, wp, lp) : DefWindowProcW(window, message, wp, lp);
    }

   public:
    void Run(std::shared_ptr<Target> of) {
        target = of;
        source = of->window;
        static std::mutex one;  // never two for the same app, also when asked twice at once
        std::unique_lock hold(one);
        if (!IsWindow(source) || IsClass(source, L"FrostPointer") || FindMini(source)) return;
        dpi = GetDpiForSystem() / 96.f;
        strip = Size(kRow);
        WNDCLASSW c{};
        c.style = CS_DBLCLKS;
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = kMiniClass;
        c.lpfnWndProc = Proc;
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&c);
        RECT client;
        MONITORINFO mi{sizeof mi};
        if (!GetClientRect(source, &client) || client.right < 20 || client.bottom < 20 || !GetMonitorInfoW(target->monitor, &mi)) { Tell(false, Say().failed); return; }
        shape = (float)client.right / client.bottom;
        int w = Size(440), gap = Size(24), count = 0;
        if (shape < 1) w = std::max(Size(240), (int)(Size(440) * shape));
        int h = (int)lroundf(w / shape);
        for (HWND o = nullptr; (o = FindWindowExW(nullptr, o, kMiniClass, nullptr));) count++;
        playing = IsPlaying(target->media);
        if (!CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kMiniClass, L"", WS_POPUP | WS_THICKFRAME, mi.rcWork.right - w - gap - count * gap, mi.rcWork.bottom - h - gap - count * gap, w, h, nullptr, nullptr, c.hInstance, this)) { Tell(false, Say().failed); return; }
        SetPropW(window, L"Source", (HANDLE)source);
        hold.unlock();
        DWORD corner = 2 /*DWMWCP_ROUND*/;
        COLORREF edge = RGB(255, 255, 255);
        DwmSetWindowAttribute(window, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof corner);
        DwmSetWindowAttribute(window, 34 /*DWMWA_BORDER_COLOR*/, &edge, sizeof edge);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (FAILED(DwmRegisterThumbnail(window, source, &picture))) { DestroyWindow(window); Tell(false, Say().failed); return; }
        Fit();
        ShowWindow(window, SW_SHOWNOACTIVATE);
        active = GetForegroundWindow() == source;
        PutAside(source);
        aside = GetPropW(source, kHomeX);
        SetTimer(window, 1, 400, nullptr);
        Tell(true, Say().mini);
        MakeBar();
        ShowBar();
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
        DwmUnregisterThumbnail(picture);
        FreeBar();
    }
};
