#pragma once
// A picture before it is kept: cut it, black something out, mark something. Nothing reaches the disk or the clipboard before that.
// The picture lies on a dark veil over the screen, its tools on a piece of liquid glass below it.

struct PictureEditor {
    std::vector<DWORD>& pixels;
    int& w;
    int& h;
    enum { crop = 1, cover, box, undo, leave, save };

    struct State { std::vector<DWORD> pixels; int w, h; };
    std::vector<State> before = {};

    void Change(int command, RECT r) {
        RECT bounds{0, 0, w, h};
        bool some = IntersectRect(&r, &r, &bounds);
        if (command == undo) {
            if (before.empty()) return;
            pixels = std::move(before.back().pixels), w = before.back().w, h = before.back().h;
            before.pop_back();
            return;
        }
        if (!some || (command != crop && command != cover && command != box)) return;
        // as many steps back as fit into some memory
        size_t held = 0;
        for (auto& s : before) held += s.pixels.size() * 4;
        while (!before.empty() && held > (256u << 20)) held -= before.front().pixels.size() * 4, before.erase(before.begin());
        before.push_back({pixels, w, h});
        int wide = r.right - r.left, high = r.bottom - r.top;
        if (command == crop) {
            auto& from = before.back().pixels;
            pixels.resize((size_t)wide * high);
            for (int y = 0; y < high; y++) std::copy_n(from.data() + (size_t)(r.top + y) * w + r.left, wide, pixels.data() + (size_t)y * wide);
            w = wide, h = high;
            return;
        }
        int thick = command == cover ? std::max(wide, high) : std::clamp(std::max(w, h) / 400, 3, 8);
        for (int y = r.top; y < r.bottom; y++)
            for (int x = r.left; x < r.right; x++)
                if (command == cover || x < r.left + thick || x >= r.right - thick || y < r.top + thick || y >= r.bottom - thick) pixels[(size_t)y * w + x] = command == cover ? 0xFF000000 : 0xFFFF453A;
    }

    bool Run(HMONITOR monitor);
};

class PictureRoom {
    static constexpr float kBarH = 62, kShade = 26;
    struct Tool { int id; const char* sign; PCWSTR ar, en; float wide; };
    static const std::vector<Tool>& Tools() {
        static const std::vector<Tool> all = {
            {PictureEditor::crop, "M7 3 L7 17 L21 17 M3 7 L17 7 L17 21", L"قص", L"Crop", 62},
            {PictureEditor::cover, "M5 8 L19 8 L19 16 L5 16 Z M7 10.5 L17 10.5 M7 13.5 L17 13.5", L"تعتيم", L"Black out", 66},
            {PictureEditor::box, "M6 5.5 L18 5.5 A1.5 1.5 0 0 1 19.5 7 L19.5 17 A1.5 1.5 0 0 1 18 18.5 L6 18.5 A1.5 1.5 0 0 1 4.5 17 L4.5 7 A1.5 1.5 0 0 1 6 5.5 Z", L"إطار", L"Frame", 62},
            {PictureEditor::undo, "M8 5 L4 9 L8 13 M4 9 L15 9 A5 5 0 0 1 15 19 L9 19", L"تراجع", L"Undo", 62},
            {PictureEditor::leave, "M6.5 6.5 L17.5 17.5 M17.5 6.5 L6.5 17.5", L"إلغاء", L"Cancel", 62},
            {PictureEditor::save, "M5 12.5 L10 17.5 L19 7", L"حفظ ونسخ", L"Save and copy", 104}};
        return all;
    }

    PictureEditor& p;
    HWND window = nullptr, bar = nullptr;
    RECT room{}, shown{};  // the screen without the taskbar; where the picture lies in the window
    float dpi = 1;
    bool ar = false, dirty = true, over = false, done = false, saved = false;
    HDC dcs[2]{};
    HBITMAP maps[2]{};
    HGDIOBJ olds[2]{};
    DWORD* bits[2]{};
    int gw = 0, gh = 0;
    POINT from{}, to{};
    bool dragging = false;
    int hover = 0, pressed = 0, lit_ = 0;
    std::map<int, Bounce> grow;
    Easel easel;
    Liquid liquid;
    Shine shine;
    std::vector<BYTE> marks, behind;
    double bornAt = Now(), last = 0;

    RECT Selection() const {
        RECT r{std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y)};
        if (r.right - r.left < 4 || r.bottom - r.top < 4) return {};
        return r;
    }

    // From the window to the picture
    RECT Real(RECT r) const {
        double s = (double)p.w / std::max<LONG>(1, shown.right - shown.left);
        auto x = [&](LONG v) { return (LONG)lround((v - shown.left) * s); };
        auto y = [&](LONG v) { return (LONG)lround((v - shown.top) * s); };
        return {x(r.left), y(r.top), x(r.right), y(r.bottom)};
    }

    bool Can(int id) {
        RECT s = Selection();
        return id == PictureEditor::undo ? !p.before.empty() : id >= PictureEditor::leave || !IsRectEmpty(&s);
    }

    float BarW() const {
        float all = 16;
        for (auto& t : Tools()) all += t.wide;
        return all;
    }

    // The place of a tool in the bar, from its left end
    float Left(int id) const {
        float x = 8;
        for (auto& t : Tools()) {
            if (t.id == id) return ar ? BarW() - x - t.wide : x;
            x += t.wide;
        }
        return 0;
    }

    int ToolAt(POINT at) const {
        float x = at.x / dpi - kShade, y = at.y / dpi - kShade;
        if (y < 0 || y >= kBarH) return 0;
        for (auto& t : Tools()) if (float l = Left(t.id); x >= l && x < l + t.wide) return t.id;
        return 0;
    }

    bool Canvas(int i, int wide, int high) {
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), wide, -high, 1, 32, BI_RGB};
        dcs[i] = CreateCompatibleDC(nullptr);
        maps[i] = dcs[i] ? CreateDIBSection(dcs[i], &bi, DIB_RGB_COLORS, (void**)&bits[i], nullptr, 0) : nullptr;
        if (maps[i]) olds[i] = SelectObject(dcs[i], maps[i]);
        return maps[i];
    }

    void Show(int i, HWND w, int x, int y, int wide, int high) {
        POINT at{x, y}, zero{};
        SIZE s{wide, high};
        float u = (float)std::clamp((Now() - bornAt) / .16, 0., 1.);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, (BYTE)(255 * u * u * (3 - 2 * u)), AC_SRC_ALPHA};
        UpdateLayeredWindow(w, nullptr, &at, &s, dcs[i], &zero, 0, &blend, ULW_ALPHA);
    }

    void DrawPicture() {
        int W = room.right - room.left, H = room.bottom - room.top, edge = (int)(40 * dpi), below = (int)((kBarH + 56) * dpi);
        double s = std::min({1., (double)(W - 2 * edge) / p.w, (double)(H - edge - below) / p.h});
        int pw = std::max(1, (int)lround(p.w * s)), ph = std::max(1, (int)lround(p.h * s)), px = (W - pw) / 2, py = edge + (H - edge - below - ph) / 2;
        shown = {px, py, px + pw, py + ph};
        std::fill_n(bits[0], (size_t)W * H, 0xC0000000);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), p.w, -p.h, 1, 32, BI_RGB};
        SetStretchBltMode(dcs[0], HALFTONE);
        SetBrushOrgEx(dcs[0], 0, 0, nullptr);
        StretchDIBits(dcs[0], px, py, pw, ph, 0, 0, p.w, p.h, p.pixels.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        GdiFlush();
        RECT r = Selection();
        bool some = !IsRectEmpty(&r);
        int line = std::max(1, (int)lroundf(1.5f * dpi)), corner = (int)(16 * dpi), strong = line * 3;
        for (int y = py; y < py + ph; y++) {
            DWORD* row = bits[0] + (size_t)y * W;
            bool in = some && y >= r.top && y < r.bottom;
            for (int x = px; x < px + pw; x++) {
                DWORD c = row[x] | 0xFF000000;
                if (some && !(in && x >= r.left && x < r.right)) c = 0xFF000000 | ((c & 0xFEFEFE) >> 1);  // what is not chosen goes dark
                else if (some) {
                    int dx = std::min<int>(x - r.left, r.right - 1 - x), dy = std::min<int>(y - r.top, r.bottom - 1 - y);
                    if (dx < line || dy < line || (dx < strong && dy < corner) || (dy < strong && dx < corner)) c = 0xFFFFFFFF;
                }
                row[x] = c;
            }
        }
        Show(0, window, room.left, room.top, W, H);
    }

    POINT BarAt() const { return {(room.left + room.right - gw) / 2, room.bottom - gh - (int)((20 - kShade + 6) * dpi)}; }

    bool DrawBar() {
        if (!liquid.Ready(gw, gh) || !easel.Begin(gw, gh)) return false;
        int W = room.right - room.left;
        POINT at = BarAt();
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++) {
                int sx = at.x - room.left + x, sy = at.y - room.top + y;
                DWORD c = sx >= 0 && sy >= 0 && sx < W && sy < room.bottom - room.top ? bits[0][(size_t)sy * W + sx] : 0;
                ((DWORD*)behind.data())[(size_t)y * gw + x] = (c >> 24) < 255 ? 0xFF2A2A30 : c;  // the veil
            }
        auto* dc = easel.dc.Get();
        auto home = D2D1::Matrix3x2F::Translation(kShade, kShade) * D2D1::Matrix3x2F::Scale(dpi, dpi);
        dc->Clear(D2D1::ColorF(0, 0, 0, 0));
        for (auto& t : Tools()) {
            dc->SetTransform(home);
            float l = Left(t.id), lit = std::clamp(grow[t.id].x, 0.f, 1.2f), can = Can(t.id) ? 1.f : .32f, mid = l + t.wide / 2;
            D2D1_ROUNDED_RECT pill{{l + 2, 6, l + t.wide - 2, kBarH - 6}, 15, 15};
            if (t.id == PictureEditor::save) dc->FillRoundedRectangle(pill, easel.Ink(0x0A84FF, .88f + .12f * lit));
            else if (lit > .01f) dc->FillRoundedRectangle(pill, easel.Ink(0xFFFFFF, .16f * lit * can));
            easel.Text(ar ? t.ar : t.en, {l, 35, l + t.wide, 53}, 11.5f, 0xFFFFFF, false, 1, ar, can);
            std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'><g opacity='" + std::string(can < 1 ? ".32" : "1") + "'>" + Line(t.sign, EDGE, 2) + "</g></svg>";
            ComPtr<IStream> stream;
            ComPtr<ID2D1SvgDocument> doc;
            stream.Attach(SHCreateMemStream((const BYTE*)svg.data(), (UINT)svg.size()));
            if (!stream || FAILED(dc->CreateSvgDocument(stream.Get(), {24, 24}, &doc))) continue;
            float s = .86f + .08f * lit * (can < 1 ? 0 : 1);
            dc->SetTransform(D2D1::Matrix3x2F::Translation(-12, -12) * D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(mid, 23) * home);
            dc->DrawSvgDocument(doc.Get());
        }
        if (!easel.End(marks.data())) return false;
        liquid.Behind(behind.data());
        float half = BarW() / 2;
        std::vector<Drop> one{{0, 0, 0, 0, 0, 0, 24, .75f, {0, 0, 0, 0}, kShade + half - gw / dpi / 2, kShade + kBarH / 2 - gh / dpi / 2, half, kBarH / 2}};
        if (!liquid.Draw(one, marks.data(), dpi, 3, 0, 0, 1, (BYTE*)bits[1])) return false;
        Show(1, bar, at.x, at.y, gw, gh);
        return true;
    }

    void Use(int id) {
        if (!Can(id)) return;
        if (id == PictureEditor::save) saved = done = true;
        else if (id == PictureEditor::leave) done = true;
        else p.Change(id, Real(Selection())), from = to = {};
        dirty = true;
    }

    LRESULT Handle(HWND at, UINT message, WPARAM wp, LPARAM lp) {
        POINT m{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (message) {
            case WM_SETCURSOR:
                if (LOWORD(lp) != HTCLIENT) break;
                GetCursorPos(&m), ScreenToClient(at, &m);
                SetCursor(LoadCursorW(nullptr, at == bar ? ToolAt(m) && Can(ToolAt(m)) ? IDC_HAND : IDC_ARROW : PtInRect(&shown, m) ? IDC_CROSS : IDC_ARROW));
                return TRUE;
            case WM_LBUTTONDOWN:
                SetCapture(at);
                if (at == bar) { pressed = ToolAt(m); return 0; }
                m.x = std::clamp(m.x, shown.left, shown.right), m.y = std::clamp(m.y, shown.top, shown.bottom);
                dragging = dirty = true, from = to = m;
                return 0;
            case WM_MOUSEMOVE: case WM_LBUTTONUP:
                if (at == bar) {
                    int id = ToolAt(m);
                    if (id != hover) hover = id;
                    if (message == WM_LBUTTONUP) { int was = pressed; ReleaseCapture(); pressed = 0; if (was && was == id) Use(id); }
                    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, bar, 0};
                    TrackMouseEvent(&t);
                    return 0;
                }
                if (!dragging) return 0;
                to = {std::clamp(m.x, shown.left, shown.right), std::clamp(m.y, shown.top, shown.bottom)}, dirty = true;
                if (message == WM_LBUTTONUP) ReleaseCapture();
                return 0;
            case WM_MOUSELEAVE: hover = 0; return 0;
            case WM_CAPTURECHANGED: dragging = false, pressed = 0; return 0;
            case WM_KEYDOWN: {
                bool ctrl = GetKeyState(VK_CONTROL) < 0;
                if (wp == VK_ESCAPE) { if (RECT s = Selection(); IsRectEmpty(&s)) Use(PictureEditor::leave); else from = to = {}, dirty = true; }  // first only what is chosen
                else if (wp == VK_RETURN || (ctrl && (wp == 'S' || wp == 'C'))) Use(PictureEditor::save);
                else if (ctrl && wp == 'Z') Use(PictureEditor::undo);
                else if (wp == VK_DELETE) Use(PictureEditor::cover);
                return 0;
            }
            case WM_CLOSE: done = true; return 0;
        }
        return DefWindowProcW(at, message, wp, lp);
    }

    static LRESULT CALLBACK Proc(HWND at, UINT message, WPARAM wp, LPARAM lp) {
        auto* self = (PictureRoom*)GetWindowLongPtrW(at, GWLP_USERDATA);
        return self ? self->Handle(at, message, wp, lp) : DefWindowProcW(at, message, wp, lp);
    }

   public:
    PictureRoom(PictureEditor& editor) : p(editor) {}
    ~PictureRoom() {
        liquid.Free();
        for (int i = 0; i < 2; i++) {
            if (maps[i]) SelectObject(dcs[i], olds[i]), DeleteObject(maps[i]);
            if (dcs[i]) DeleteDC(dcs[i]);
        }
    }

    bool Run(HMONITOR monitor) {
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(monitor, &mi)) return false;
        room = mi.rcWork;
        dpi = GetDpiForSystem() / 96.f;
        ar = UseArabic();
        gw = (int)((BarW() + 2 * kShade) * dpi), gh = (int)((kBarH + 2 * kShade) * dpi);
        marks.resize((size_t)gw * gh * 4), behind.resize(marks.size());
        WNDCLASSW c{};
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpfnWndProc = Proc;
        c.lpszClassName = L"FrostPointerPicture";
        c.hIcon = g_icon;
        RegisterClassW(&c);
        if (!Canvas(0, room.right - room.left, room.bottom - room.top) || !Canvas(1, gw, gh)) return false;
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST, c.lpszClassName, L"Frost Pointer", WS_POPUP, room.left, room.top, room.right - room.left, room.bottom - room.top, nullptr, nullptr, c.hInstance, nullptr);
        if (!window) return false;
        bar = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, c.lpszClassName, L"", WS_POPUP, room.left, room.top, gw, gh, window, nullptr, c.hInstance, nullptr);
        for (HWND w : {window, bar}) if (w) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)this);
        DrawPicture();
        bool glass = bar && DrawBar();
        ShowWindow(window, SW_SHOW);
        if (glass) ShowWindow(bar, SW_SHOWNOACTIVATE);
        ToFront(window);
        Pace pace;
        last = Now();
        while (!g_quit && !done && IsWindow(window)) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            double now = Now();
            float dt = (float)std::clamp(now - last, .001, .034);
            last = now;
            bool more = now - bornAt < .2, moves = false;
            for (auto& t : Tools()) moves |= grow[t.id].Step(hover == t.id || pressed == t.id, dt);
            POINT at, corner = BarAt();
            GetCursorPos(&at);
            float px = (at.x - corner.x - gw / 2.f) / dpi, py = (at.y - corner.y - gh / 2.f) / dpi, high = kShade + kBarH / 2 - gh / dpi / 2;
            if (int now_ = bar && pressed ? pressed : 0; now_ != lit_) {
                if (now_) shine.Press(liquid.light, px, py, 0, high, 40, 40);
                else shine.Release();
                lit_ = now_;
            }
            moves |= shine.Aim(hover != 0, px, py, dt) | shine.Step(liquid.light, dt);
            if (dirty || more) DrawPicture();
            if (glass && (dirty || more || moves)) DrawBar();
            bool was = dirty || more || moves;
            dirty = false;
            if (was) pace.Wait();
            else MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        if (bar) DestroyWindow(bar);
        if (IsWindow(window)) DestroyWindow(window);
        return saved;
    }
};

inline bool PictureEditor::Run(HMONITOR monitor) { return PictureRoom(*this).Run(monitor); }

static bool EditPicture(std::vector<DWORD>& pixels, int& w, int& h, HMONITOR monitor) { return PictureEditor{pixels, w, h}.Run(monitor); }
