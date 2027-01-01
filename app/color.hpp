#pragma once
// The colour of any point on the screen: a drop of glass around the pointer that enlarges what is below it, and a smaller one
// that hangs from it with the name of the colour

static std::wstring ColorText(DWORD color, bool rgb) {
    WCHAR text[32];
    if (rgb) swprintf_s(text, L"rgb(%u, %u, %u)", (unsigned)(color >> 16 & 255), (unsigned)(color >> 8 & 255), (unsigned)(color & 255));
    else swprintf_s(text, L"#%06X", (unsigned)(color & 0xFFFFFF));
    return text;
}

class ColorPicker {
    static constexpr int kCells = 11;
    static constexpr float kHalf = 150, kLens = 64, kInside = 53, kDown = 92;
    HWND window = nullptr, loupe = nullptr;
    HDC shot = nullptr, memory = nullptr;
    HBITMAP section = nullptr;
    HGDIOBJ old = nullptr;
    DWORD* bits = nullptr;
    BYTE* out = nullptr;
    int w = 0, h = 0, size = 0;
    float dpi = 1, lagX = 0, lagY = 0, side = 1;
    RECT screen{};
    bool done = false, cancelled = false;
    double bornAt = 0, goneAt = -1;
    DWORD color = 0;
    Easel easel;
    Liquid liquid;
    std::vector<DWORD> behind;
    std::vector<BYTE> marks;
    std::vector<Drop> drops;

    DWORD Pixel(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? 0x202024 : bits[(size_t)y * w + x] & 0xFFFFFF; }

    static float Smooth(double t) { float u = (float)std::clamp(t, 0., 1.); return u * u * (3 - 2 * u); }
    static float Jump(double t) { float u = (float)std::clamp(t, 0., 1.) - 1; return 1 + 2.4f * u * u * u + 1.4f * u * u; }

    bool Draw(POINT p, double now) {
        int px = p.x - screen.left, py = p.y - screen.top;
        if (!done) color = Pixel(px, py);
        // the screen around the pointer; past its edges the last line goes on
        for (int y = 0; y < size; y++) {
            const DWORD* line = bits + (size_t)std::clamp(py - size / 2 + y, 0, h - 1) * w;
            DWORD* to = &behind[(size_t)y * size];
            int x0 = px - size / 2, from = std::clamp(-x0, 0, size), until = std::clamp(w - x0, from, size);
            for (int x = 0; x < from; x++) to[x] = line[0];
            memcpy(to + from, line + x0 + from, (size_t)(until - from) * 4);
            for (int x = until; x < size; x++) to[x] = line[w - 1];
        }
        float t = (float)(now - bornAt), gone = goneAt < 0 ? 0 : (float)(now - goneAt), away = Smooth(gone / .2);
        float lens = kLens * Jump(t / .34) * (1 - away), fall = Jump((t - .16) / .36) * (1 - Smooth(gone / .14)), wide = Smooth((t - .3) / .26) * (1 - Smooth(gone / .1));
        if (!easel.Begin(size, size)) return false;
        auto* dc = easel.dc.Get();
        dc->Clear(D2D1::ColorF(0, 0, 0, 0));
        dc->SetTransform(D2D1::Matrix3x2F::Scale(dpi, dpi) * D2D1::Matrix3x2F::Translation(size / 2.f, size / 2.f));
        drops.clear();
        float r = ((color >> 16) & 255) / 255.f, g = ((color >> 8) & 255) / 255.f, b = (color & 255) / 255.f;
        if (lens > 1) {
            drops.push_back({0, 0, 0, 0, 0, 0, lens, .75f + 7 * (1 - Smooth(t / .24)) + 5 * away, {r, g, b, .7f}, 0, 0, lens, lens});
            float inside = lens * kInside / kLens, cell = 2 * inside / kCells, seen = Smooth((t - .08) / .2) * (1 - Smooth((gone - .06) / .12));
            ComPtr<ID2D1EllipseGeometry> circle;
            easel.d2d->CreateEllipseGeometry({{0, 0}, inside, inside}, &circle);
            dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), circle.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), seen), nullptr);
            dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            for (int y = 0; y < kCells; y++)
                for (int x = 0; x < kCells; x++) dc->FillRectangle({x * cell - inside, y * cell - inside, (x + 1) * cell - inside + .5f, (y + 1) * cell - inside + .5f}, easel.Ink(Pixel(px + x - kCells / 2, py + y - kCells / 2)));
            dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            for (int i = 1; i < kCells; i++) {
                float at = i * cell - inside;
                dc->DrawLine({at, -inside}, {at, inside}, easel.Ink(0x808080, .22f), .7f);
                dc->DrawLine({-inside, at}, {inside, at}, easel.Ink(0x808080, .22f), .7f);
            }
            // once it is taken the colour fills the glass
            if (gone > 0 && done) dc->FillRectangle({-inside, -inside, inside, inside}, easel.Ink(color, Smooth(gone / .07)));
            else {
                easel.Box(-cell / 2 - 1.5f, -cell / 2 - 1.5f, cell / 2 + 1.5f, cell / 2 + 1.5f, 3.5f, 0, 1.6f);
                easel.Box(-cell / 2, -cell / 2, cell / 2, cell / 2, 2.5f, 0xFFFFFF, 1.8f);
            }
            dc->PopLayer();
            dc->DrawEllipse({{0, 0}, inside, inside}, easel.Ink(0, .28f * seen), 1);
        }
        if (fall > .01f) {
            float x = lagX, y = side * (kDown * fall) + lagY, high = 9 + 7 * Smooth(fall), half = high + (52 - high) * wide, move = std::min(hypotf(lagX, lagY) * .12f, 3.f);
            drops.push_back({0, 0, 0, 0, 0, 0, high, .75f + move + 4 * (1 - Smooth(t / .5)), {.03f, .03f, .045f, .0f}, x, y, half, high});
            float seen = Smooth((wide - .6f) / .4f);
            if (seen > .01f) {
                WCHAR hex[12];
                swprintf_s(hex, L"#%06X", (unsigned)color);
                dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), seen), nullptr);
                dc->FillEllipse({{x - 35, y}, 7, 7}, easel.Ink(color));
                dc->DrawEllipse({{x - 35, y}, 7, 7}, easel.Ink(0xFFFFFF), 1.2f);
                easel.Text(hex, {x - 26, y - 16, x + 48, y + 15}, 14, g_settings.theme == 1 ? 0x1B1B1F : 0xFFFFFF, true, 1, false);
                dc->PopLayer();
            }
        }
        if (!easel.End(marks.data())) return false;
        liquid.Behind(behind.data());
        liquid.light.tone = g_settings.theme == 1, liquid.light.amount = GlassAmount();
        if (!liquid.Draw(drops, marks.data(), dpi, 5.5f, 0, 0, 1, out)) return false;
        POINT to{p.x - size / 2, p.y - size / 2}, from{};
        SIZE s{size, size};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return UpdateLayeredWindow(loupe, nullptr, &to, &s, memory, &from, 0, &blend, ULW_ALPHA);
    }

    bool Canvas() {
        size = (int)ceilf(kHalf * 2 * dpi);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB};
        memory = CreateCompatibleDC(nullptr);
        section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&out, nullptr, 0);
        if (!section) return false;
        old = SelectObject(memory, section);
        behind.resize((size_t)size * size);
        marks.resize((size_t)size * size * 4);
        return liquid.Ready(size);
    }

    LRESULT Handle(HWND at, UINT message, WPARAM wp, LPARAM lp) {
        if (at == window) switch (message) {
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_SETCURSOR: SetCursor(nullptr); return TRUE;  // the glass is the pointer
            case WM_LBUTTONUP: if (!done && !cancelled) color = Pixel(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)), done = true; return 0;
            case WM_RBUTTONUP: case WM_HOTKEY: if (!done) cancelled = true; return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BitBlt(BeginPaint(window, &ps), 0, 0, w, h, shot, 0, 0, SRCCOPY);
                EndPaint(window, &ps);
                return 0;
            }
        }
        return DefWindowProcW(at, message, wp, lp);
    }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        auto* self = (ColorPicker*)GetWindowLongPtrW(window, GWLP_USERDATA);
        return self ? self->Handle(window, message, wp, lp) : DefWindowProcW(window, message, wp, lp);
    }

    void Follow() {
        Pace pace;
        MSG m;
        POINT p{}, was{};
        GetCursorPos(&p);
        was = p;
        side = p.y + (kDown + 30) * dpi > screen.bottom ? -1.f : 1.f;
        bornAt = Now();
        double until = bornAt + 25, last = bornAt;
        bool shown = false;
        while (!g_quit) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            double now = Now();
            float dt = (float)std::clamp(now - last, .001, .034);
            last = now;
            if (goneAt < 0 && (done || cancelled || now > until)) goneAt = now;
            if (goneAt >= 0 && now - goneAt > .22) break;
            if (goneAt < 0) GetCursorPos(&p);
            // the smaller drop is pulled along
            float fade = expf(-dt * 13), bound = 26, turn = p.y + (kDown + 30) * dpi > screen.bottom ? -1.f : p.y - (kDown + 30) * dpi < screen.top ? 1.f : side;
            lagX = std::clamp(lagX * fade - (p.x - was.x) / dpi * .5f, -bound, bound), lagY = std::clamp(lagY * fade - (p.y - was.y) / dpi * .3f, -14.f, 14.f);
            bool moving = p.x != was.x || p.y != was.y || fabsf(lagX) + fabsf(lagY) > .2f || fabsf(turn - side) > .01f || now - bornAt < .7 || goneAt >= 0;
            side += (turn - side) * std::min(1.f, dt * 14);
            if (fabsf(turn - side) < .01f) side = turn;
            was = p;
            if (!moving) { MsgWaitForMultipleObjectsEx(0, nullptr, 12, QS_ALLINPUT, MWMO_INPUTAVAILABLE); continue; }
            if (!Draw(p, now)) { cancelled = !done; break; }
            if (!shown) ShowWindow(loupe, SW_SHOWNOACTIVATE), shown = true;
            pace.Wait();
        }
    }

   public:
    void Run(HMONITOR monitor) {
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(monitor, &mi)) return;
        screen = mi.rcMonitor;
        w = screen.right - screen.left, h = screen.bottom - screen.top;
        dpi = GetDpiForSystem() / 96.f;
        HDC all = GetDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        shot = CreateCompatibleDC(all);
        HBITMAP map = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        HGDIOBJ before = SelectObject(shot, map);
        bool ready = map && Canvas();
        if (ready) {
            BitBlt(shot, 0, 0, w, h, all, screen.left, screen.top, SRCCOPY | CAPTUREBLT);
            GdiFlush();
            WNDCLASSW c{};
            c.hInstance = GetModuleHandleW(nullptr);
            c.lpszClassName = L"FrostPointerColor";
            c.lpfnWndProc = Proc;
            RegisterClassW(&c);
            window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, screen.left, screen.top, w, h, nullptr, nullptr, c.hInstance, nullptr);
            loupe = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, c.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, window, nullptr, c.hInstance, nullptr);
            if (window && loupe) {
                SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)this);
                RegisterHotKey(window, 1, MOD_NOREPEAT, VK_ESCAPE);
                ShowWindow(window, SW_SHOWNOACTIVATE);
                Follow();
                UnregisterHotKey(window, 1);
            }
            if (window) SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            if (loupe) DestroyWindow(loupe);
            if (window) DestroyWindow(window);
        }
        liquid.Free();
        if (old) SelectObject(memory, old);
        if (section) DeleteObject(section);
        if (memory) DeleteDC(memory);
        SelectObject(shot, before);
        if (map) DeleteObject(map);
        DeleteDC(shot);
        ReleaseDC(nullptr, all);
        if (done) {
            static WCHAR note[64];
            auto value = ColorText(color, Setting(L"rgb", 0));
            swprintf_s(note, L"%s  \u2066%s\u2069", Say().colorCopied, value.c_str());
            bool good = CopyText(value);
            Tell(good, good ? note : Say().failed);
        } else if (!ready) Tell(false, Say().failed);
    }
};
