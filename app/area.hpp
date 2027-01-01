#pragma once
// Choosing a part of the screen, for a picture or for its text

struct Bounce {  // a spring that goes a little too far
    float x = 0, v = 0;
    // how glass swells below the pointer; kSwell goes the other way, a little slower, so that it wobbles like a drop
    bool Step(float to, float dt, float stiff = 289, float damp = 14.3f) {
        for (int i = 0; i < 4; i++) v += ((to - x) * stiff - v * damp) * dt / 4, x += v * dt / 4;
        if (fabsf(to - x) < .004f && fabsf(v) < .05f) { bool was = x != to; x = to, v = 0; return was; }
        return true;
    }
    // The way glass moves: it swells below the pointer, wider and higher out of step, so that it wobbles like a drop; it grows with a press;
    // what has been chosen slides to its place; and what is pulled follows and swings back
    bool Swell(float to, float dt) { return Step(to, dt, 144, 8.2f); }
    bool Press(float to, float dt) { return Step(to, dt, 256, 19.2f); }
    bool Slide(float to, float dt) { return Step(to, dt, 196, 21); }
    bool Pulled(float to, bool held, float dt) { return held ? Step(to, dt, 1218, 70) : Step(to, dt, 158, 14.6f); }
};

// How far glass gives way to a pull: further and further, but ever less
static float Give(float by, float most) { return by < 0 ? -Give(-by, most) : (1 - 1 / (by * .55f / most + 1)) * most; }

////////////////////////////////////////////////////////////////////////////////
// A still picture of the screen on which an area is drawn with the mouse: a drop that is pulled out into a clear pane of glass

struct AreaState {
    HDC bright, dark, back, glass;
    int w, h;
    POINT from, to;
    bool down, done, cancelled;
    double downAt, goneAt;
    float dpi, dim, lagX, lagY, side;
    RECT was;
};

static RECT AreaOf(const AreaState& s) { return {std::min(s.from.x, s.to.x), std::min(s.from.y, s.to.y), std::max(s.from.x, s.to.x), std::max(s.from.y, s.to.y)}; }

static LRESULT CALLBACK AreaProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* s = (AreaState*)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (!s) return DefWindowProcW(window, message, wp, lp);
    POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    bool over = s->done || s->cancelled;
    switch (message) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_LBUTTONDOWN: if (!over) s->from = s->to = at, s->down = true, s->downAt = Now(), SetCapture(window); return 0;
        case WM_MOUSEMOVE: if (s->down && !over) s->to = at; return 0;
        case WM_LBUTTONUP: if (s->down && !over) s->to = at, s->done = true; ReleaseCapture(); return 0;
        case WM_RBUTTONUP: case WM_HOTKEY: if (!over) s->cancelled = true; return 0;
        case WM_CAPTURECHANGED: if (s->down && !over) s->cancelled = true; return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT p;
            HDC dc = BeginPaint(window, &p);
            const RECT& r = p.rcPaint;
            BitBlt(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, s->back, r.left, r.top, SRCCOPY);
            EndPaint(window, &p);
            return 0;
        }
    }
    return DefWindowProcW(window, message, wp, lp);
}

// Draws one moment of it. The glass is only calculated and copied where it is
struct AreaGlass {
    Liquid liquid;
    Easel easel;
    std::vector<BYTE> sign;  // the letter in the small drop
    HDC signs = nullptr;
    HBITMAP map = nullptr;
    HGDIOBJ old = nullptr;
    int signSize = 0;

    static float Smooth(double t) { float u = (float)std::clamp(t, 0., 1.); return u * u * (3 - 2 * u); }
    static float Jump(double t) { float u = (float)std::clamp(t, 0., 1.) - 1; return 1 + 2.4f * u * u * u + 1.4f * u * u; }

    bool Start(AreaState& s, const void* picture) {
        if (!liquid.Ready(s.w, s.h)) return false;
        liquid.Behind(picture);
        signSize = (int)ceilf(20 * s.dpi);
        BITMAPINFO bi{};
        BYTE* bits = nullptr;
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), signSize, -signSize, 1, 32, BI_RGB};
        signs = CreateCompatibleDC(nullptr);
        map = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!map || !easel.Begin(signSize, signSize)) return false;
        old = SelectObject(signs, map);
        easel.dc->Clear(D2D1::ColorF(0, 0, 0, 0));
        std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>" + Glyph(aText, false, EDGE) + "</svg>";
        ComPtr<IStream> stream;
        ComPtr<ID2D1SvgDocument> doc;
        stream.Attach(SHCreateMemStream((const BYTE*)svg.data(), (UINT)svg.size()));
        if (stream && SUCCEEDED(easel.dc->CreateSvgDocument(stream.Get(), {24, 24}, &doc))) {
            easel.dc->SetTransform(D2D1::Matrix3x2F::Scale(signSize / 24.f, signSize / 24.f));
            easel.dc->DrawSvgDocument(doc.Get());
        }
        return easel.End(bits);
    }

    void End() {
        liquid.Free();
        if (old) SelectObject(signs, old);
        if (map) DeleteObject(map);
        if (signs) DeleteDC(signs);
    }

    // False: nothing moves any more
    bool Frame(AreaState& s, double now, double bornAt, BYTE* out, RECT& changed) {
        float gone = s.goneAt < 0 ? 0 : (float)(now - s.goneAt), dim = Smooth((now - bornAt) / .16) * (1 - Smooth((gone - .05) / .16)), d = s.dpi;
        RECT all{0, 0, s.w, s.h}, now_{};
        std::vector<Drop> drops;
        float bx = 0, by = 0, badge = 0;
        if (s.down) {
            RECT r = AreaOf(s);
            float x = (r.left + r.right) / 2.f, y = (r.top + r.bottom) / 2.f, hw = (r.right - r.left) / 2.f, hh = (r.bottom - r.top) / 2.f, born = Jump((now - s.downAt) / .26), least = 10 * d * born;
            float room = Smooth((std::max(hw, hh) / d - 12) / 26), away = Smooth(gone / .17);
            // the small drop hangs from the corner that the mouse holds
            bx = std::clamp((float)r.right - 15 * d, r.left + std::min(hw, 15 * d), s.w - 22 * d) + s.lagX * d, by = s.side > 0 ? r.bottom + 23 * d * room * s.side : r.top + 23 * d * room * s.side;
            by += s.lagY * d, badge = 15 * d * room * (1 - Smooth((gone - .12) / .1));
            hw = std::max(hw, least), hh = std::max(hh, least);
            if (gone > 0) {  // and takes the pane back in
                float tx = room > .5f ? bx : x, ty = room > .5f ? by : y;
                x += (tx - x) * away, y += (ty - y) * away, hw += (4 * d - hw) * away, hh += (4 * d - hh) * away;
                if (gone > .17f) hw = hh = 4 * d * (1 - Smooth((gone - .17) / .05));
            }
            auto add = [&](float cx, float cy, float w, float h, float corner, float soft, std::array<float, 4> tint) {
                if (w < .5f || h < .5f) return;
                drops.push_back({0, 0, 0, 0, 0, 0, std::min({corner * d, w, h}) / d, soft, {tint[0], tint[1], tint[2], tint[3]}, (cx - s.w / 2.f) / d, (cy - s.h / 2.f) / d, w / d, h / d});
                int room = (int)(44 * d);
                RECT one{(LONG)(cx - w) - room, (LONG)(cy - h) - room, (LONG)(cx + w) + room, (LONG)(cy + h) + room};
                UnionRect(&now_, &now_, &one);
            };
            add(x, y, hw, hh, 12, .75f + 5 * away, {0, 0, 0, -1});  // clear
            add(bx, by, badge, badge, 15, .75f + 4 * (1 - room), {.03f, .03f, .045f, .3f});
        }
        bool whole = dim != s.dim;
        IntersectRect(&now_, &now_, &all);
        UnionRect(&changed, &now_, &s.was);
        if (whole) changed = all;
        s.was = now_, s.dim = dim;
        int w = changed.right - changed.left, h = changed.bottom - changed.top;
        if (w <= 0 || h <= 0) return false;
        BitBlt(s.back, changed.left, changed.top, w, h, dim >= 1 ? s.dark : s.bright, changed.left, changed.top, SRCCOPY);
        if (dim > 0 && dim < 1) GdiAlphaBlend(s.back, changed.left, changed.top, w, h, s.dark, changed.left, changed.top, w, h, {AC_SRC_OVER, 0, (BYTE)lroundf(255 * dim), 0});
        if (!drops.empty() && !IsRectEmpty(&now_)) {
            if (!liquid.Draw(drops, nullptr, d, 6, 0, 0, 1, out, &now_)) { s.cancelled = true; return false; }
            int gw = now_.right - now_.left, gh = now_.bottom - now_.top;
            BYTE seen = (BYTE)lroundf(255 * (1 - Smooth((gone - .16) / .06)));
            GdiAlphaBlend(s.back, now_.left, now_.top, gw, gh, s.glass, now_.left, now_.top, gw, gh, {AC_SRC_OVER, 0, seen, AC_SRC_ALPHA});
            int n = (int)(signSize * std::min(1.f, badge / (15 * d)));
            if (n > 3) SetStretchBltMode(s.back, HALFTONE), GdiAlphaBlend(s.back, (int)lroundf(bx - n / 2.f), (int)lroundf(by - n / 2.f), n, n, signs, 0, 0, signSize, signSize, {AC_SRC_OVER, 0, seen, AC_SRC_ALPHA});
        }
        GdiFlush();
        return true;
    }
};

static void TakeArea(HMONITOR monitor, bool picture) {
    std::vector<DWORD> selected;
    int width = 0, height = 0;
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(monitor, &mi)) return;
    RECT m = mi.rcMonitor;
    AreaState s{};
    AreaGlass glass;
    s.goneAt = -1, s.side = 1, s.dpi = GetDpiForSystem() / 96.f;
    s.w = m.right - m.left, s.h = m.bottom - m.top;
    HDC screen = GetDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), s.w, -s.h, 1, 32, BI_RGB};
    HBITMAP maps[4];
    HGDIOBJ old[4];
    DWORD* bits[4]{};
    HDC* dcs[4] = {&s.bright, &s.dark, &s.back, &s.glass};
    bool ready = true;
    for (int i = 0; i < 4; i++) {
        *dcs[i] = CreateCompatibleDC(screen);
        maps[i] = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&bits[i], nullptr, 0);
        old[i] = SelectObject(*dcs[i], maps[i]);
        ready = ready && maps[i];
    }
    if (ready) {
        BitBlt(s.bright, 0, 0, s.w, s.h, screen, m.left, m.top, SRCCOPY | CAPTUREBLT);
        GdiFlush();
        for (size_t i = 0; i < (size_t)s.w * s.h; i++) bits[1][i] = (bits[0][i] >> 1 & 0x7F7F7F) + (bits[0][i] >> 3 & 0x1F1F1F);
        BitBlt(s.back, 0, 0, s.w, s.h, s.bright, 0, 0, SRCCOPY);
        GdiFlush();
        WNDCLASSW c{};
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = L"FrostPointerArea";
        c.lpfnWndProc = AreaProc;
        c.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        RegisterClassW(&c);
        HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, m.left, m.top, s.w, s.h, nullptr, nullptr, c.hInstance, nullptr);
        ready = glass.Start(s, bits[0]);
        if (window && ready) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&s);
            RegisterHotKey(window, 1, MOD_NOREPEAT, VK_ESCAPE);
            ShowWindow(window, SW_SHOWNOACTIVATE);
            Tell(true, picture ? Say().action[aArea] : Say().choose);
            // it never stays in the way: it goes after a while, and when the mod stops
            double born = Now(), until = born + 25, last = born;
            Pace pace;
            MSG msg;
            POINT was{};
            while (!g_quit) {
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
                double now = Now();
                float dt = (float)std::clamp(now - last, .001, .034), fade = expf(-dt * 13);
                last = now;
                if (now > until && !s.done) s.cancelled = true;
                if (s.goneAt < 0 && (s.done || s.cancelled)) s.goneAt = now;
                if (s.goneAt >= 0 && now - s.goneAt > .22) break;
                // the small drop is pulled along, and goes to the other side where there is no room for it
                POINT to = s.to;
                if (!s.down) was = to;
                RECT r = AreaOf(s);
                float side = r.bottom + 40 * s.dpi > s.h && r.top > 40 * s.dpi ? -1.f : 1.f;
                if (now - s.downAt < .05) was = to, s.side = side;
                s.lagX = std::clamp(s.lagX * fade - (to.x - was.x) / s.dpi * .3f, -14.f, 14.f), s.lagY = std::clamp(s.lagY * fade - (to.y - was.y) / s.dpi * .2f, -7.f, 7.f);
                bool moving = to.x != was.x || to.y != was.y || fabsf(s.lagX) + fabsf(s.lagY) > .1f || s.side != side || now - born < .2 || (s.down && now - s.downAt < .3) || s.goneAt >= 0;
                s.side = fabsf(side - s.side) < .01f ? side : s.side + (side - s.side) * std::min(1.f, dt * 14);
                was = to;
                RECT changed;
                if (!moving) { MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE); continue; }
                if (glass.Frame(s, now, born, (BYTE*)bits[3], changed)) InvalidateRect(window, &changed, FALSE), UpdateWindow(window);
                pace.Wait();
            }
            UnregisterHotKey(window, 1);
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        }
        if (window) DestroyWindow(window);
        if (!ready) Tell(false, Say().failed);
        RECT r = AreaOf(s), all{0, 0, s.w, s.h};
        IntersectRect(&r, &r, &all);
        int w = r.right - r.left, h = r.bottom - r.top;
        if (s.done && !s.cancelled && w > 5 && h > 5 && picture) {
            width = w, height = h;
            selected.resize((size_t)w * h);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    selected[(size_t)y * w + x] = bits[0][(size_t)(r.top + y) * s.w + r.left + x] | 0xFF000000;
        } else if (s.done && !s.cancelled && w > 5 && h > 5) {
            // small screen text is read much better when it is enlarged, with some room around it
            int grow = std::clamp(2600 / std::max(w, h), 1, 3), pad = 20, bw = w * grow + 2 * pad, bh = h * grow + 2 * pad;
            std::vector<DWORD> big((size_t)bw * bh, bits[0][(size_t)r.top * s.w + r.left]);
            auto pixel = [&](int x, int y, int k) { return (int)(bits[0][(size_t)(r.top + std::clamp(y, 0, h - 1)) * s.w + r.left + std::clamp(x, 0, w - 1)] >> k & 255); };
            for (int y = 0; y < h * grow; y++)
                for (int x = 0; x < w * grow; x++) {
                    float fx = (x + .5f) / grow - .5f, fy = (y + .5f) / grow - .5f;
                    int ix = (int)floorf(fx), iy = (int)floorf(fy);
                    fx -= ix, fy -= iy;
                    DWORD out = 0xFF000000;
                    for (int k = 0; k < 24; k += 8)
                        out |= (DWORD)(pixel(ix, iy, k) * (1 - fx) * (1 - fy) + pixel(ix + 1, iy, k) * fx * (1 - fy) + pixel(ix, iy + 1, k) * (1 - fx) * fy + pixel(ix + 1, iy + 1, k) * fx * fy + .5f) << k;
                    big[(size_t)(y + pad) * bw + x + pad] = out;
                }
            std::wstring text = ReadText(big, bw, bh);
            if (text.empty()) Tell(false, Say().noText);
            else if (CopyText(text)) Tell(true, Say().copied);
            else Tell(false, Say().failed);
        }
    }
    glass.End();
    for (int i = 0; i < 4; i++) {
        SelectObject(*dcs[i], old[i]);
        if (maps[i]) DeleteObject(maps[i]);
        DeleteDC(*dcs[i]);
    }
    ReleaseDC(nullptr, screen);
    if (!selected.empty()) {
        Target t{};
        t.monitor = monitor;
        bool cancelled = false, good = FinishPicture(t, selected, width, height, true, cancelled);
        if (!cancelled) Tell(good, good ? Say().saved : Say().failed);
    }
}
