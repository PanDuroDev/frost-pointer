#pragma once
// The ring itself: every button is a piece of it

class RingMenu {
    static constexpr float kSiteIn = 124, kSiteOut = 173, kSiteMiddle = (kSiteIn + kSiteOut) / 2, kSiteStep = .33f, kSiteCorner = 11, kSitePill = 200;  // the second bar
    static constexpr float kHalf = 272, kInner = 53, kOuter = 117, kMiddle = (kInner + kOuter) / 2, kPill = 149, kGap = 8, kCorner = 14;  // before scaling
    static constexpr double kHold = .95;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> write;
    ComPtr<IDWriteTextFormat> font, small;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1DeviceContext5> dc;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1StrokeStyle> round;

    ComPtr<ID2D1SvgDocument> glyphs[gBack + 1][2][2];
    ComPtr<ID2D1Bitmap> icon;
    HDC memory = nullptr;
    HBITMAP section = nullptr;
    HGDIOBJ old = nullptr;
    BYTE* bits = nullptr;
    int size = 0;
    float scale = 1;
    bool arabic = false, shown = false;
    Liquid liquid;
    std::vector<Drop> drops;
    std::vector<BYTE> behind, marks;
    bool live = false, fresh = false;
    Watcher watch;
    bool edit = false;
    int editHover = -1, editPressed = -1, editSeen = 0, editTurn = 0, fieldSeen = 0;
    double editAt = -10, editGone = -10, editBad = -10, addedAt = -10, typedAt = 0, slideAt = -10;
    PCWSTR editWhy = nullptr;
    Bounce editLift[2], editPush[2];
    ComPtr<ID2D1Bitmap> typed;
    float fastest = 0, meltNow = 3;
    double volumeFrom = -10;
    Bounce knob;

    std::shared_ptr<Target> target;
    bool can[aCount]{}, on[aCount]{};
    std::vector<int> order;  // the buttons that are there, clockwise
    float step = 1, where[aCount]{}, goal[aCount]{};
    double bornAt[aCount]{};
    Bounce lift[aCount], wide[aCount], push[aCount], lit[aCount], pullX, pullY;
    int pulling = -1;
    Shine shine;
    Sight sight;
    POINT middle{}, start{};
    double openedAt = 0, closedAt = -10, noteAt = -10, volumeAt = -10, usedAt = 0, pressedAt = 0, labelAt = 0, last = 0;
    bool open = false, waiting = false, moved = false, dirty = true;
    bool band = false;  // the second bar with the sites
    double bandAt = -10, bandGone = -10;
    std::vector<Site> sites;
    std::vector<ComPtr<ID2D1Bitmap>> faces;
    Bounce siteLift[kMostSites + 1], siteWide[kMostSites + 1], sitePush[kMostSites + 1];
    int siteHover = -1, sitePressed = -1, siteChosen = -1, armed = -1, sitesSeen = 0;
    float pillDown = 0;
    int hover = -1, pressed = -1, chosen = -1;
    float level = 0, levelShown = 0, pillWidth = 0;
    unsigned serial = 0;
    RECT region{}, before{};
    double warmAt = -100;
    std::wstring note, label;
    bool noteGood = true;

    const Words& Text() const { return arabic ? kArabic : kEnglish; }

    bool Canvas() {
        float want = GetDpiForSystem() / 96.f * g_settings.menuSize;
        int n = (int)ceilf(kHalf * 2 * want);
        if (dc && n == size) return true;
        Free();
        scale = want;
        ComPtr<ID2D1RenderTarget> rt;
        if (!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
        if (!d2d && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()))) return false;
        if (!write && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)write.GetAddressOf()))) return false;
        if (FAILED(write->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14, L"", &font))) return false;
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (FAILED(wic->CreateBitmap(n, n, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &bitmap)) ||
            FAILED(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(), &rt)) || FAILED(rt.As(&dc)) || FAILED(dc->CreateSolidColorBrush(D2D1::ColorF(0), &brush))) return false;
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &round);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB};
        memory = CreateCompatibleDC(nullptr);
        section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!section) { Free(); return false; }
        old = SelectObject(memory, section);
        size = n;
        return true;
    }

    void Free() {
        for (auto& a : glyphs) for (auto& b : a) for (auto& c : b) c.Reset();
        faces.clear(), sitesSeen = 0, typed.Reset(), fieldSeen = 0;
        icon.Reset(), brush.Reset(), dc.Reset(), bitmap.Reset();
        if (old) SelectObject(memory, old);
        if (section) DeleteObject(section);
        if (memory) DeleteDC(memory);
        memory = nullptr, section = nullptr, old = nullptr, bits = nullptr, size = 0;
        behind.clear();
    }

    // What is written on the glass: white on dark glass, black on light glass
    bool Black() const { return liquid.light.tone > .5f; }
    UINT32 Fore() const { return Black() ? 0x1B1B1F : 0xFFFFFF; }

    ID2D1SolidColorBrush* Paint(UINT32 rgb, float alpha) {
        brush->SetOpacity(1);
        brush->SetColor(D2D1::ColorF(rgb, alpha));
        return brush.Get();
    }

    void Layer(float alpha) { dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), alpha), nullptr); }

    void DrawGlyph(int action, bool alt, bool black, float x, float y, float s, float alpha) {
        if (alpha <= .01f) return;
        auto& doc = glyphs[action][alt][black];
        if (!doc) {
            std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>" + Glyph(action, alt, black ? DARK : EDGE) + "</svg>";
            ComPtr<IStream> stream;
            stream.Attach(SHCreateMemStream((const BYTE*)svg.data(), (UINT)svg.size()));
            if (!stream || FAILED(dc->CreateSvgDocument(stream.Get(), {24, 24}, &doc))) return;
        }
        D2D1_MATRIX_3X2_F before;
        dc->GetTransform(&before);
        if (alpha < .99f) Layer(alpha);
        dc->SetTransform(D2D1::Matrix3x2F::Translation(-12, -12) * D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(x, y) * before);
        dc->DrawSvgDocument(doc.Get());
        dc->SetTransform(before);
        if (alpha < .99f) dc->PopLayer();
    }

    void Arc(float radius, float from, float to, float width, ID2D1Brush* b) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (to - from < .001f || FAILED(d2d->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        auto at = [&](float a) { return D2D1::Point2F(kHalf + radius * sinf(a), kHalf - radius * cosf(a)); };
        sink->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc(D2D1::ArcSegment(at(to), {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, to - from > 3.14159f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        dc->DrawGeometry(path.Get(), b, width, round.Get());
    }

    float AngleOf(int i) const { return where[i]; }

    float SiteAngle(int i) const { return goal[aSites] + (i - (int)sites.size() / 2.f) * kSiteStep; }

    void LoadFaces() {
        int version = g_siteVersion;
        if (version == sitesSeen || !dc) return;
        sitesSeen = version;
        size_t had = sites.size();
        sites = LoadSites();
        if (open && band && sites.size() == had + 1) slideAt = Now();
        faces.assign(sites.size(), nullptr);
        for (size_t i = 0; i < sites.size(); i++) {
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICFormatConverter> converter;
            std::wstring file = IconFile(sites[i].host);
            if (!file.empty() && SUCCEEDED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)) && SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(wic->CreateFormatConverter(&converter)) &&
                SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
                dc->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &faces[i]);
        }
        dirty = true;
    }

    int SiteAt(POINT p) const {
        if (!band || InField(p)) return -1;
        float x = (p.x - middle.x) / scale, y = (p.y - middle.y) / scale, d = hypotf(x, y);
        if (d < kOuter + 3 || d > kSiteOut + 22) return -1;
        for (int i = 0; i <= (int)sites.size(); i++)
            if (fabsf(remainderf(atan2f(x, -y) - SiteAngle(i), 6.2831853f)) <= kSiteStep / 2) return i;
        return -1;
    }

    void ShowBand(bool show) {
        if (band == show) return;
        band = show;
        (show ? bandAt : bandGone) = Now();
        siteHover = sitePressed = armed = -1;
        for (auto& b : siteLift) b = {};
        for (auto& b : siteWide) b = {};
        for (auto& b : sitePush) b = {};
        dirty = true;
    }

    void Add() {
        if (edit) { EndEdit(); return; }
        LoadFaces();
        ShowBand(true);
        edit = true;
        editAt = usedAt = Now();
        editBad = addedAt = -10;
        editHover = editPressed = -1;
        for (int i = 0; i < 2; i++) editLift[i] = editPush[i] = {};
        editTurn = ++g_editTurn;
        // over the place where the text is drawn
        float half = kFieldHalf - kFieldButton - 18;
        LONG x = middle.x - size / 2 + (LONG)lroundf((kHalf + FieldMiddle() - half) * scale), high = (LONG)lroundf(22 * scale), y = middle.y - size / 2 + (LONG)lroundf((kHalf + kSitePill) * scale - high / 2.f);
        Aside([at = RECT{x, y, x + (LONG)lroundf(half * 2 * scale), y + high}, scale = scale, turn = editTurn] { SiteEditor().Run(at, scale, turn); });
        dirty = true;
    }

    static float Overshoot(float t) { float u = t - 1; return 1 + 2.4f * u * u * u + 1.4f * u * u; }

    std::wstring LabelNow(double now) {
        if (now - volumeAt < 1.2 && target) {
            if (target->sound.empty()) return Text().silent;
            WCHAR number[96];
            swprintf_s(number, L"%s %d%%", Text().volume, (int)lroundf(level * 100));
            return number;
        }
        if (now - addedAt < 1.8) return Text().siteAdded;
        if (siteHover == (int)sites.size()) return Text().siteNew;
        if (siteHover >= 0 && siteHover < (int)sites.size()) return siteHover == armed ? Text().siteSure : sites[siteHover].host.substr(0, 40) + L" · " + Text().siteRemove;
        if (hover == aSites && band) return Text().sitesOff;
        if (hover < 0) return target ? target->name : L"";
        if (hover == aShot && !target->app) return Text().screen;
        if (hover == aMute && target->heard && target->sound.empty()) return Text().silent;
        std::wstring text = on[hover] && Text().undo[hover] ? Text().undo[hover] : Text().action[hover];
        if (hover == aClose) text += std::wstring(L" · ") + Text().hold;
        return text;
    }

    // Where a button is at a moment. They all begin as one drop at the pointer, which runs out to the ring, splits and flows
    // around it in both directions; on closing everything flows back together
    struct Spot { float a, r, form, size; };

    static float Smooth(double t) { float u = (float)std::clamp(t, 0., 1.); return u * u * (3 - 2 * u); }
    static float Jump(double t) { return Overshoot((float)std::clamp(t, 0., 1.)); }

    Spot Gather(Spot s, bool picked, double now) const {
        float gone = (float)(now - closedAt), together = Smooth(gone / .23), away = Smooth((gone - .17) / .17);
        float a = 0, r = 0;
        if (siteChosen >= 0) a = SiteAngle(siteChosen), r = kSiteMiddle;
        else if (chosen >= 0) a = where[chosen], r = kMiddle;
        else s.r *= 1 - together;
        if (r > 0) s.a += remainderf(a - s.a, 6.2831853f) * together, s.r += (r - s.r) * together;
        s.form *= picked ? 1 - Smooth((gone - .12) / .14) : 1 - Smooth(gone / .14);
        s.size += ((a || r ? 17 : 6) - s.size) * together;
        s.size += (-34 - s.size) * away;
        return s;
    }

    Spot PlaceOf(int i, double now) const {
        float goal = remainderf(where[i], 6.2831853f);
        Spot s;
        double born = bornAt[i], t = (open ? now : std::min(now, closedAt)) - std::max(openedAt, born);
        if (born > openedAt + .01) {
            // came later: it splits off its neighbour
            s = {goal + step * (1 - Jump(t / .34)), kMiddle, Smooth((t - .14) / .2), 21};
        } else {
            float turn = Smooth((t - .10) / .30) * .82f + Jump((t - .14) / .36) * .18f;
            s = {goal * turn, kMiddle * Jump((t - .05) / .30), Smooth((t - .25 - .07 * fabsf(goal) / 3.14f) / .19), -22 + 31 * Smooth(t / .12) + 12 * Smooth((t - .12) / .22)};
        }
        return open ? s : Gather(s, chosen == i, now);
    }

    // The sites drip out of their button
    Spot PlaceOfSite(int i, double now) const {
        float slide = 1 - Smooth((now - slideAt) / .36), goal = SiteAngle(i) + slide * (i == (int)sites.size() ? -.5f : .5f) * kSiteStep, from = where[aSites], apart = fabsf(i - (int)sites.size() / 2.f);
        double t = (open ? now : std::min(now, closedAt)) - bandAt - apart * .012;
        float out = Jump(t / .28), turn = Smooth((t - .05) / .28) * .8f + Jump((t - .08) / .34) * .2f;
        Spot s{from + (goal - from) * turn, kMiddle + (kSiteMiddle - kMiddle) * out, Smooth((t - .2) / .18), -18 + 35 * Smooth(t / .16)};
        if (!band) {
            float back = Smooth((now - bandGone) / .22);
            s.a += (from - s.a) * back, s.r += (kMiddle - s.r) * back, s.form *= 1 - Smooth((now - bandGone) / .13), s.size += (10 - s.size) * back;
        }
        return open ? s : Gather(s, siteChosen == i, now);
    }

    static float Apart(const Spot& a, const Spot& b) { return hypotf(a.r * sinf(a.a) - b.r * sinf(b.a), a.r * cosf(a.a) - b.r * cosf(b.a)); }

    // Adds one button to the liquid. The faster it moves, the mistier it is
    void Pour(const Spot& s, const Spot& before, float thick, float half, float corner, float white, UINT32 color) {
        float speed = Apart(s, before), mist = std::min(speed * .8f, 12.f);
        if (speed > .05f) dirty = true;
        fastest = std::max(fastest, mist / 12);
        white = std::clamp(white, 0.f, 1.f);
        drops.push_back({s.a, s.r, s.size, std::clamp(s.form, 0.f, 1.f), thick, half, corner, .75f + mist,
                         {(color >> 16 & 255) / 255.f, (color >> 8 & 255) / 255.f, (color & 255) / 255.f, (color == 0xFFFFFF ? .14f : .82f) * white}, 0, 0, 0, 0});
    }

    // The label: a drop that falls from the ring and spreads
    void Pill(const std::wstring& text, int glyph, bool withIcon, float textAlpha, float fall, float from, bool settle) {
        ComPtr<IDWriteTextLayout> layout;
        if (text.empty() || fall <= .01f || FAILED(write->CreateTextLayout(text.c_str(), (UINT32)text.size(), font.Get(), 1000, 40, &layout))) return;
        if (arabic) layout->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
        size_t dot = text.find(L" · ");
        if (dot != std::wstring::npos) layout->SetFontWeight(DWRITE_FONT_WEIGHT_NORMAL, {(UINT32)dot, (UINT32)(text.size() - dot)}), layout->SetFontSize(12.5f, {(UINT32)dot, (UINT32)(text.size() - dot)});
        DWRITE_TEXT_METRICS m{};
        layout->GetMetrics(&m);
        float mark = glyph >= 0 || (withIcon && icon) ? 24.f : 0, want = m.width + mark + 32;
        if (settle || pillWidth < 1) pillWidth = want;
        if (fabsf(want - pillWidth) > .3f) pillWidth += (want - pillWidth) * .3f, dirty = true;
        else pillWidth = want;
        float spread = Smooth((fall - .35f) / .65f), at = from + (kPill + pillDown - from) * (fall < 1 ? Overshoot(fall) : 1), h = 9 + 9 * Smooth(fall * 2.5f), w = h + (pillWidth / 2 - h) * spread, misty = fall < 1 ? 5 * (1 - fall) : 0;
        drops.push_back({0, 0, 0, 0, 0, 0, h, .75f + misty, {0, 0, 0, 0}, 0, at, w, h});
        textAlpha *= Smooth((spread - .55f) / .45f);
        if (textAlpha <= .01f) return;
        float x = kHalf - w, y = kHalf + at;
        dc->PushAxisAlignedClip({x + 6, y - h, x + 2 * w - 6, y + h}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        float left = kHalf - want / 2, markX = arabic ? left + want - 16 - 9 : left + 16 + 9, textX = arabic ? left + 16 : left + 16 + mark;
        if (glyph >= 0) DrawGlyph(glyph, false, Black(), markX, y, .8f, textAlpha);
        else if (mark) dc->DrawBitmap(icon.Get(), D2D1::RectF(markX - 9, y - 9, markX + 9, y + 9), textAlpha, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        dc->DrawTextLayout({textX - m.left, y - m.height / 2 - .5f}, layout.Get(), Paint(Fore(), textAlpha));
        dc->PopAxisAlignedClip();
    }

    // The volume: the button for the sound runs out into a long bar around the ring, with a bead at the level
    static constexpr double kLoud = 1.55;

    void PourVolume(double now) {
        auto size_ = [&](double at) { return (float)(Jump((at - volumeFrom) / .38) * Smooth((volumeAt + kLoud - at) / .3) * (open ? 1 : 1 - Smooth((at - closedAt) / .14))); };
        float v = size_(now), before = size_(now - .016);
        if (v <= .01f || now - volumeAt > kLoud) return;
        bool from = std::find(order.begin(), order.end(), (int)aMute) != order.end(), outside = band || now - bandGone < .25;
        float home = from ? remainderf(where[aMute], 6.2831853f) : 0, there = Smooth(v), half = .1f + 1.75f * v, a = home * (1 - there), r = kMiddle + ((outside ? kSiteOut + 24 : kOuter + 24) - kMiddle) * Smooth(v * 1.8f);
        float mist = .75f + std::min(fabsf(v - before) * 60, 9.f);
        fastest = std::max(fastest, (mist - .75f) / 12);
        drops.push_back({a, r, 0, 1, 10, half, 9.8f, mist, {0, 0, 0, 0}, 0, 0, 0, 0});
        float first = a - half + .17f, last = a + half - .17f, at = first + (last - first) * std::clamp(levelShown, 0.f, 1.f), seen = Smooth((v - .5f) / .4f), moves = std::max(0.f, knob.x), rush = std::min(fabsf(level - levelShown) * 2.2f, .22f);
        if (last <= first || seen <= .01f) return;
        Arc(r, first - .05f, last + .05f, 5, Paint(Fore(), .2f * seen));
        Arc(r, first - .05f, at, 5, Paint(Black() ? 0x3291FF : 0xFFFFFF, .97f * seen));
        // drawn out a little by its own speed
        liquid.knob = {r * sinf(at), -r * cosf(at), (15 + 5.5f * moves) * (1 + rush) * seen, (9.5f + 4.5f * moves) * (1 - rush * .4f) * seen, cosf(at), sinf(at), std::min(moves, 1.f), 0};
    }

    // The field for a new site: a drop that leaves the plus, runs through the ring and spreads below it. Its two buttons split
    // off its end, and on closing all of it runs back into the plus
    static constexpr float kFieldHalf = 198, kFieldHigh = 18, kFieldButton = 42;

    float FieldSide(int i) const { return (arabic ? -1.f : 1.f) * (kFieldHalf - kFieldHigh - (i ? 0 : kFieldButton)); }  // 0 add, 1 cancel
    float FieldMiddle() const { return (arabic ? 1.f : -1.f) * kFieldButton; }

    bool InField(POINT p) const { return edit && fabsf((p.x - middle.x) / scale) < kFieldHalf + 6 && fabsf((p.y - middle.y) / scale - kSitePill) < kFieldHigh + 6; }

    int EditAt(POINT p) const {
        if (!InField(p)) return -1;
        for (int i = 0; i < 2; i++) if (fabsf((p.x - middle.x) / scale - FieldSide(i)) < kFieldButton / 2) return i;
        return -1;
    }

    void EndEdit() {
        if (!edit) return;
        edit = false;
        editGone = usedAt = Now();
        editHover = editPressed = -1;
        g_editTurn++;
        dirty = true;
    }

    void Edited(int what, PCWSTR why) {
        if (!edit) return;
        usedAt = Now();
        dirty = true;
        if (what == eLeft) Close();
        else if (what == eRefused) editBad = Now(), editWhy = why, editSeen = g_viewVersion;
        else {
            if (what == eDone) addedAt = Now();
            EndEdit();
        }
    }

    struct FieldSpot { float x, y, w, h, apart; };

    FieldSpot FieldAt(double now) const {
        float t = (float)(now - editAt), back = edit ? 0 : (float)(now - editGone);
        float fly = Smooth(t / .32) * (1 - Smooth((back - .10) / .22)), spread = Jump((t - .22) / .34) * (1 - Smooth(back / .17)), high = (13 + 5 * Smooth((t - .2) / .2)) * (edit ? 1 : 1 - .3f * Smooth((back - .1) / .2));
        Spot plus = PlaceOfSite((int)sites.size(), now);
        float px = plus.r * sinf(plus.a), py = -plus.r * cosf(plus.a), full = kFieldHalf - kFieldButton;
        return {px + (FieldMiddle() * std::min(spread, 1.f) - px) * fly, py + (kSitePill - py) * fly, high + (full - high) * spread, high, Jump((t - .42) / .3) * (1 - Smooth(back / .13))};
    }

    void PourField(double now) {
        FieldSpot f = FieldAt(now), before = FieldAt(now - .016);
        float mist = .75f + std::min((hypotf(f.x - before.x, f.y - before.y) + fabsf(f.w - before.w) * .6f) * .7f, 12.f);
        fastest = std::max(fastest, (mist - .75f) / 12);
        float bad = (float)std::clamp((editBad + 2.2 - now) / .3, 0., 1.), shakes = (float)std::clamp((now - editBad) / .4, 0., 1.);
        if (now - editBad < .25) editSeen = g_viewVersion;
        else if (g_viewVersion != editSeen) bad = 0;  // typing goes on
        f.x += sinf(shakes * 19) * 8 * (1 - shakes) * (editBad > 0);
        drops.push_back({0, 0, 0, 0, 0, 0, f.h, mist, {1, .27f, .23f, .6f * bad}, f.x, f.y, f.w, f.h});
        float end = f.x + (arabic ? -1 : 1) * (f.w - f.h), clear = Smooth((f.apart - .4f) / .6f);
        for (int i = 0; i < 2 && f.apart > .01f; i++) {
            float lit = std::clamp(editLift[i].x, 0.f, 1.f), r = (kFieldHigh + 1.5f * editLift[i].x + 1.4f * editPush[i].x) * (.6f + .4f * std::min(f.apart, 1.f)), x = end + (FieldSide(i) - end) * f.apart;
            bool red = i == 1;
            drops.push_back({0, 0, 0, 0, 0, 0, r, mist, {1, red ? .27f : 1, red ? .23f : 1, (red ? .82f : .14f) * lit}, x, f.y, r, r});
            DrawGlyph(i ? aClose : aCount, false, Black() && !(red && lit > .5f), kHalf + x, kHalf + f.y, .85f + .05f * editPush[i].x, clear);
        }
        // what has been typed
        float inside = Smooth((f.w - 110) / 40);
        if (inside <= .01f) return;
        std::lock_guard hold(g_view.lock);
        if ((fieldSeen != g_viewVersion || fieldBlack != Black()) && g_view.w > 0) {
            fieldSeen = g_viewVersion, fieldBlack = Black();
            // it is written in white: black on light glass, but what is selected keeps its colour
            std::vector<DWORD> written((const DWORD*)g_view.pixels.data(), (const DWORD*)g_view.pixels.data() + (size_t)g_view.w * g_view.h);
            if (fieldBlack) for (auto& c : written) if ((c & 255) == (c >> 8 & 255) && (c & 255) == (c >> 16 & 255)) c = (c & 0xFF000000) | (c >> 24) * 27 / 255 * 0x10101;
            typed.Reset();
            dc->CreateBitmap({(UINT32)g_view.w, (UINT32)g_view.h}, written.data(), g_view.w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &typed);
        }
        float left = kHalf + f.x - (kFieldHalf - kFieldButton) + 18, right = kHalf + f.x + (kFieldHalf - kFieldButton) - 18;
        dc->PushAxisAlignedClip({kHalf + f.x - f.w + 8, kHalf + f.y - f.h, kHalf + f.x + f.w - 8, kHalf + f.y + f.h}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        bool ready = typed && g_editTurn == editTurn;
        if (bad > .01f || !ready || g_view.empty) {
            ComPtr<IDWriteTextLayout> words;
            std::wstring text = bad > .01f && editWhy ? editWhy : Text().siteHint;
            if (SUCCEEDED(write->CreateTextLayout(text.c_str(), (UINT32)text.size(), font.Get(), right - left, 2 * kFieldHigh, &words))) {
                if (arabic) words->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
                words->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                words->SetFontSize(13, {0, (UINT32)text.size()});
                dc->DrawTextLayout({left, kHalf + f.y - kFieldHigh - .5f}, words.Get(), Paint(Fore(), inside * (bad > .01f ? bad : .6f)), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }
        }
        if (ready && bad <= .99f) {
            float x = (roundf(left * scale)) / scale, y = roundf((kHalf + f.y) * scale - g_view.h / 2.f) / scale;
            dc->DrawBitmap(typed.Get(), D2D1::RectF(x, y, x + g_view.w / scale, y + g_view.h / scale), inside * (1 - bad), D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            if (edit && g_view.front && Blink(now)) dc->FillRectangle({x + g_view.caret / scale, y + 2, x + g_view.caret / scale + 1.6f, y + g_view.h / scale - 2}, Paint(Fore(), inside * (1 - bad)));
        }
        dc->PopAxisAlignedClip();
    }

    bool Blink(double now) const { return fmod(now - typedAt, 1.06) < .53; }

    void PourSites(double now) {
        int count = (int)sites.size() + 1;
        for (int i = 0; i < count; i++) {
            float h = siteLift[i].x, g = siteWide[i].x, p = sitePush[i].x;
            bool red = i == armed;
            Spot s = PlaceOfSite(i, now), before = PlaceOfSite(i, now - .016);
            s.r += 2 * h, before.r += 2 * h;
            Pour(s, before, (kSiteOut - kSiteIn) / 2 + 2.5f * h + 1.8f * p, kSiteStep / 2 + .02f * g + .012f * p, kSiteCorner, red ? 1 : h, red ? 0xFF453A : 0xFFFFFF);
            float alpha = s.form * s.form, x = kHalf + s.r * sinf(s.a), y = kHalf - s.r * cosf(s.a), z = (.5f + .5f * s.form) * (1 + .05f * h + .05f * p), side = 12.5f * z;
            bool black = Black();
            if (alpha <= .01f) continue;
            if (i == count - 1) DrawGlyph(gBigger, false, black, x, y, z * 1.05f, alpha);
            else if (red) DrawGlyph(aClose, false, false, x, y, z, alpha);
            else if (i < (int)faces.size() && faces[i]) {
                ComPtr<ID2D1BitmapBrush> picture;
                if (SUCCEEDED(dc->CreateBitmapBrush(faces[i].Get(), &picture))) {
                    picture->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    picture->SetOpacity(alpha);
                    picture->SetTransform(D2D1::Matrix3x2F::Scale(side * 2 / 64, side * 2 / 64) * D2D1::Matrix3x2F::Translation(x - side, y - side));
                    dc->FillRoundedRectangle({{x - side, y - side, x + side, y + side}, side * .48f, side * .48f}, picture.Get());
                }
            } else {
                ComPtr<IDWriteTextLayout> letter;
                std::wstring text(1, (WCHAR)towupper(sites[i].host.empty() ? L'?' : sites[i].host[0]));
                if (SUCCEEDED(write->CreateTextLayout(text.c_str(), 1, font.Get(), 40, 40, &letter))) {
                    letter->SetFontSize(19 * z, {0, 1});
                    letter->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    letter->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    dc->DrawTextLayout({x - 20, y - 20}, letter.Get(), Paint(Fore(), alpha));
                }
            }
        }
    }

    // What lies behind the ring. The ring itself is left out of it by Windows; where that is not possible the picture from
    // before it appeared has to do. True: it has changed
    bool Seen() {
        if (shown && !live) return false;
        POINT at{middle.x - size / 2, middle.y - size / 2};
        watch.Ask(at, size, live);
        if (watch.Take(behind)) return fresh = true;
        if (!behind.empty()) return false;
        HDC screen = GetDC(nullptr);
        bool ok = BitBlt(memory, 0, 0, size, size, screen, at.x, at.y, SRCCOPY);
        ReleaseDC(nullptr, screen);
        GdiFlush();
        if (!ok) return false;
        behind.assign(bits, bits + (size_t)size * size * 4);
        return fresh = true;
    }

    // How light it is behind the ring decides what the glass is made of
    void Regard() {
        int r = (int)((band ? kSiteOut : kOuter) * scale), m = size / 2;
        sight.Read(behind.data(), size, size, {m - r, m - r, m + r, m + r});
        if (!sight.Known()) sight.Step(liquid.light, g_settings.theme, 0);
    }

    // The light follows the pointer, and what the glass is made of follows what lies behind it. True: it has changed
    bool Shining(float dt) {
        POINT p;
        GetCursorPos(&p);
        float x = (p.x - middle.x) / scale, y = (p.y - middle.y) / scale;
        bool more = shine.Aim(open && shown, x, y, dt);
        more |= shine.Step(liquid.light, dt);
        bool was = Black();
        if (sight.Known()) more |= sight.Step(liquid.light, g_settings.theme, dt);
        if (was != Black()) dirty = true;
        liquid.light.amount = amount;
        return more;
    }
    float amount = 0;
    bool fieldBlack = false;

    void PressAt(POINT p, float angle, float radius, float thick, float half) {
        shine.Press(liquid.light, (p.x - middle.x) / scale, (p.y - middle.y) / scale, radius * sinf(angle), -radius * cosf(angle), half, thick);
    }

    // Only what lies behind has changed: the glass once more with the same shapes and signs
    bool Again() {
        if (!Canvas() || !liquid.Ready(size) || drops.empty() || marks.size() != (size_t)size * size * 4) return false;
        if (fresh) Regard(), liquid.Behind(behind.data()), fresh = false;
        return liquid.Draw(drops, marks.data(), scale, meltNow, kGap / 2, fastest, 1, bits, &region) && Present();
    }

    bool Present() {
        POINT to{middle.x - size / 2, middle.y - size / 2}, from{0, 0};
        SIZE s{size, size};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO info{sizeof info, nullptr, &to, &s, memory, &from, 0, &blend, ULW_ALPHA, shown ? &region : nullptr};
        return UpdateLayeredWindowIndirect(g_menuWindow, &info);
    }

    // Where there is something to see: what the glass reaches with its shadow, and what it reached in the picture before
    void Reach() {
        float l = 0, t = 0, r = 0, b = 0;
        for (auto& d : drops) {
            float w = d.w > 0 ? d.w : fabsf(d.radius) + std::max(d.size, d.form > 0 ? d.thick : 0), h = d.w > 0 ? d.h : w, x = d.w > 0 ? d.x : 0, y = d.w > 0 ? d.y : 0;
            l = std::min(l, x - w), t = std::min(t, y - h), r = std::max(r, x + w), b = std::max(b, y + h);
        }
        auto at = [&](float v) { return (LONG)std::clamp((v + kHalf) * scale, 0.f, (float)size); };
        RECT now{at(l - 56), at(t - 56), at(r + 56), at(b + 56)};
        if (shown) region = {std::min(now.left, before.left), std::min(now.top, before.top), std::max(now.right, before.right), std::max(now.bottom, before.bottom)};
        else memset(bits, 0, (size_t)size * size * 4), region = now;  // nothing may be left of the last ring
        before = now;
    }

    bool Frame(double now) {
        if (!Canvas() || !liquid.Ready(size)) return false;
        Seen();
        if (fresh) Regard();
        float age = (float)(now - openedAt), gone = open ? 0 : (float)(now - closedAt);
        dc->BeginDraw();
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
        dc->Clear(D2D1::ColorF(0, 0, 0, 0));
        auto base = D2D1::Matrix3x2F::Scale(scale, scale);
        dc->SetTransform(base);
        drops.clear();
        liquid.knob = {};
        fastest = 0;
        bool ring = !order.empty() && (open || gone < .34f);
        for (int i : order) {
            if (!ring) break;
            float h = lift[i].x, g = wide[i].x, p = push[i].x, white = std::clamp(lit[i].x, 0.f, 1.f);
            Spot s = PlaceOf(i, now), before = PlaceOf(i, now - .016);
            float held = i == aClose && pressed == i && open ? (float)std::clamp((now - pressedAt - .22) / (kHold - .22), 0., 1.) : 0;
            s.a += held > 0 ? sinf((float)now * 70) * .012f * held : 0;
            float out = (band ? 1 : 3) * h, px = 0, py = 0;
            if (i == pulling) px = pullX.x, py = pullY.x;  // it gives way to the hand that holds it
            out += px * sinf(s.a) - py * cosf(s.a);
            s.r += out, before.r += out;
            s.a += (px * cosf(s.a) + py * sinf(s.a)) / std::max(s.r, 20.f);
            Pour(s, before, (kOuter - kInner) / 2 + 3 * h + 2 * p, step / 2 + .035f * g + .02f * p, kCorner, white, i == aClose ? 0xFF453A : 0xFFFFFF);
            float alpha = s.form * s.form, r = s.r - (on[i] && i != aPlay ? 2.5f : 0), x = kHalf + r * sinf(s.a), y = kHalf - r * cosf(s.a), z = (.5f + .5f * s.form) * 1.08f * (1 + .05f * h + .06f * p);
            if (alpha > .01f) {
                DrawGlyph(i, on[i], Black() && !(i == aClose && white > .5f), x, y, z, alpha);
                // what is switched on has a small light on its rim
                if (on[i] && i != aPlay) Arc(s.r + 23, s.a - .075f, s.a + .075f, 3, Paint(Fore(), alpha));
            }
            if (held > 0) Arc(kInner - 10, s.a - 3.1f * held, s.a + 3.1f * held, 4.5f, Paint(0xFF453A, 1));
        }
        if (ring && (band || now - bandGone < .22)) PourSites(now);
        bool field = ring && (edit || now - editGone < .32);
        if (field) PourField(now);
        if (ring && target && !target->sound.empty()) PourVolume(now);
        bool bottom = std::find(order.begin(), order.end(), (int)aClose) != order.end();
        if (open && target) {
            std::wstring text = LabelNow(now);
            if (text != label) {
                // a number that counts does not blink
                if (now - volumeAt > 1.2 || label.empty()) labelAt = now;
                label = text;
            }
            Pill(label, -1, hover < 0 && siteHover < 0 && now - volumeAt >= 1.2, (float)std::clamp((now - labelAt) / .14, .25, 1.), std::min(std::clamp((age - .30f) / .34f, 0.f, 1.f), edit ? 1 - Smooth((now - editAt) / .18) : Smooth((now - editGone - .22) / .3)), bottom ? kMiddle : 0, age < .35f);
        } else if (!open && now - noteAt < 1.9) {
            float in = (float)std::clamp((now - noteAt) / .34, 0., 1.), away = (float)std::clamp((noteAt + 1.9 - now) / .22, 0., 1.);
            Pill(note, noteGood ? aCount : aClose, false, away, std::min(in, away), kPill - 30, true);
        } else if (!open && !label.empty() && gone < .2f && age > .5f) Pill(label, -1, false, 1 - Smooth(gone / .08), 1 - gone / .2f, bottom ? kMiddle : 0, true);
        if (FAILED(dc->EndDraw())) { Free(); return false; }
        marks.resize((size_t)size * size * 4);
        Reach();
        LONG more = (LONG)(8 * scale) + 3, l = std::max<LONG>(region.left - more, 0), t = std::max<LONG>(region.top - more, 0);
        WICRect used{l, t, std::min<LONG>(region.right + more, size) - l, std::min<LONG>(region.bottom + more, size) - t};
        size_t first = ((size_t)t * size + l) * 4;
        if (FAILED(bitmap->CopyPixels(&used, size * 4, (UINT)(marks.size() - first), marks.data() + first))) return false;
        if (fresh) liquid.Behind(behind.data()), fresh = false;
        // the more is moving, the more readily it runs together
        float calm = open ? Smooth((age - .22) / .36) : 1 - Smooth(gone / .1), melt = 3.1f + 5.2f * (1 - calm);
        if (open && band) melt += 2.2f * (1 - Smooth((now - bandAt - .2) / .3));
        if (field) melt += 2.6f * (edit ? 1 - Smooth((now - editAt - .5) / .3) : 1);
        if (now - slideAt < .4) melt += 2.2f * (1 - Smooth((now - slideAt - .1) / .3));
        meltNow = melt;
        bool leaving = !open && now - noteAt >= 1.9;
        if (!liquid.Draw(drops, marks.data(), scale, melt, kGap / 2, fastest, leaving ? 1 - Smooth((gone - .26) / .08) : 1, bits, &region)) return false;
        if (!Present()) return false;
        if (!shown) {
            SetWindowPos(g_menuWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            shown = true;
        }
        return true;
    }

    void Look() {
        for (int i = 0; i < aCount; i++) can[i] = target->Can(i), on[i] = target->On(i);
        Arrange();
    }

    void Arrange() {
        bool early = waiting || Now() - openedAt < .15;  // the ring is only just coming out: nothing has a place yet
        std::vector<int> before = order;
        order.clear();
        int hidden = g_settings.ringHide;
        for (int i = 0; i < aCount; i++)
            if (can[i] && !(hidden & (1 << i))) order.push_back(i);
        if (order.empty()) order.push_back(aShot);  // always leave a way to take a picture
        // closing is always at the bottom; what belongs to the desktop is a small fan at the top
        int count = (int)order.size(), close = (int)(std::find(order.begin(), order.end(), (int)aClose) - order.begin());
        bool whole = close < count;
        step = 6.2831853f / (whole ? count : std::max(count, 8));
        for (int n = 0; n < count; n++) {
            int i = order[n];
            goal[i] = whole ? 3.1415927f + (n - close) * step : (n - (count - 1) / 2.f) * step;
            if (early || std::find(before.begin(), before.end(), i) == before.end()) where[i] = goal[i], bornAt[i] = early ? 0 : Now();
        }
        dirty = true;
    }

    int At(POINT p) const {
        float x = (p.x - middle.x) / scale, y = (p.y - middle.y) / scale, d = hypotf(x, y);
        if (d < kInner - 14 || d > kOuter + (band ? 3 : 40)) return -1;
        for (int i : order)
            if (fabsf(remainderf(atan2f(x, -y) - goal[i], 6.2831853f)) <= step / 2) return i;
        return -1;
    }

    // Name, icon and sound of the app arrive a moment after the ring
    void Arrive(Target* studied, unsigned id) {
        std::unique_ptr<Target> t(studied);
        if (!open || id != serial) return;
        target->name = t->name;
        target->path = t->path;
        target->sound.swap(t->sound);
        target->heard = t->heard;
        target->web = t->web;
        target->media = t->media;
        ComPtr<IWICBitmap> picture;
        ComPtr<IWICFormatConverter> converter;
        if (t->icon && dc && SUCCEEDED(wic->CreateBitmapFromHICON(t->icon, &picture)) && SUCCEEDED(wic->CreateFormatConverter(&converter)) &&
            SUCCEEDED(converter->Initialize(picture.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
            dc->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &icon);
        Look();
        Begin();
    }

    // The ring comes out at once; what the app can do beyond the usual joins it a moment later
    void Begin() {
        if (!waiting) return;
        waiting = false;
        openedAt = usedAt = Now();
        dirty = true;
    }

   public:
    bool Busy() const { return shown || open; }

    ~RingMenu() { Free(); }

    // Prepared beforehand, so that the first ring does not have to wait
    void Warm() {
        if (!live) live = SetWindowDisplayAffinity(g_menuWindow, WDA_EXCLUDEFROMCAPTURE);
        if (Canvas()) liquid.Ready(size);
        watch.Start();
        warmAt = Now();
    }

    // Lets go of its pictures again when it has not been used for a while
    bool IsWarm() const { return size; }
    void Cool() {
        if (Busy() || Now() - std::max(warmAt, closedAt) < 600) return;
        Free();
        liquid.Free();
        behind = {}, marks = {}, drops = {};
        _heapmin();
    }

    void Open(POINT at) {
        int asked = kAsked;
        g_menuBeat = Now();
        if (!g_menuState.compare_exchange_strong(asked, kOpen)) return;  // too late, the click has gone to the app
        target = std::make_shared<Target>();
        target->Find(at);
        arabic = UseArabic();
        openedAt = usedAt = last = Now();
        noteAt = volumeAt = -10;
        hover = pressed = chosen = siteChosen = -1;
        band = false, bandAt = bandGone = -10, pillDown = 0;
        siteHover = sitePressed = armed = -1;
        edit = false, editAt = editGone = editBad = addedAt = slideAt = -10;
        for (int i = 0; i < aCount; i++) lift[i] = wide[i] = push[i] = lit[i] = {};
        pullX = pullY = {}, pulling = -1;
        sight.Forget(), shine = {}, amount = GlassAmount();
        label.clear();
        pillWidth = 0;
        open = waiting = true;
        moved = false;
        if (!live) Hide();
        order.clear();
        icon.Reset();
        serial++;
        if (!Canvas()) { Close(); return; }
        start = middle = at;
        MONITORINFO mi{sizeof mi};
        if (GetMonitorInfoW(target->monitor, &mi)) {
            // all of the ring stays on the screen
            auto keep = [](LONG v, LONG lo, LONG hi) { return lo > hi ? v : std::clamp(v, lo, hi); };
            bool more = target->Can(aSites);
            LONG r = (LONG)(((more ? kSiteOut : kOuter) + (more ? 32 : 22)) * scale), low = (LONG)(((more ? kSitePill : kPill) + 32) * scale);
            middle.x = keep(middle.x, mi.rcMonitor.left + r, mi.rcMonitor.right - r);
            middle.y = keep(middle.y, mi.rcMonitor.top + r, mi.rcMonitor.bottom - low);
        }
        behind.clear();
        watch.Ask({middle.x - size / 2, middle.y - size / 2}, size, live);
        Look();
        Aside([window = target->window, pid = target->pid, app = target->app, store = target->store, id = serial] {
            auto* t = new Target;
            t->window = window, t->pid = pid, t->app = app, t->store = store;
            t->Study();
            if (!PostMessageW(g_menuWindow, MENU_DETAILS, id, (LPARAM)t)) delete t;
        });
        RegisterHotKey(g_menuWindow, 1, MOD_NOREPEAT, VK_ESCAPE);
    }

    void Close() {
        EndEdit();
        if (open) UnregisterHotKey(g_menuWindow, 1), closedAt = Now();
        open = waiting = false;
        pressed = -1;
        int was = kOpen;
        g_menuState.compare_exchange_strong(was, kClosed);
        dirty = true;
    }

    void Note(bool good, PCWSTR text) {
        if (open) return;
        note = text;
        noteGood = good;
        noteAt = Now();
        pillWidth = pillDown = 0;
        dirty = true;
    }

    void Wheel(int delta) {
        if (!open || !target->app) return;
        double now = Now();
        float notches = delta / (float)WHEEL_DELTA;
        bool fresh = now - volumeAt > kLoud;
        if (fresh) volumeFrom = now, knob = {};
        volumeAt = usedAt = now;
        if (!target->sound.empty()) {
            target->sound[0]->GetMasterVolume(&level);
            if (fresh) levelShown = level;
            level = std::clamp(roundf((level + notches * .05f) * 100) / 100, 0.f, 1.f);
            for (auto& s : target->sound) {
                s->SetMasterVolume(level, nullptr);
                if (delta > 0) s->SetMute(FALSE, nullptr);
            }
        }
        Look();
    }

    void Down(POINT at) {
        if (!open) return;
        Begin();
        if (InField(at)) {
            usedAt = Now();
            editPressed = EditAt(at);
            if (editPressed >= 0) {
                editPush[editPressed].v += 4;
                shine.Press(liquid.light, (at.x - middle.x) / scale, (at.y - middle.y) / scale, FieldSide(editPressed), kSitePill, kFieldHigh, kFieldHigh);
            }
            dirty = true;
            return;
        }
        if (int site = SiteAt(at); site >= 0) {
            usedAt = Now();
            sitePressed = site;
            sitePush[site].v += 4;
            PressAt(at, SiteAngle(site), kSiteMiddle, (kSiteOut - kSiteIn) / 2, kSiteStep / 2 * kSiteMiddle);
            dirty = true;
            return;
        }
        int action = At(at);
        if (action < 0) { Close(); return; }
        usedAt = pressedAt = Now();
        pressed = can[action] ? action : -1;
        // also what is not possible here answers to the press
        push[action].v += can[action] ? 4.f : 9.f;
        PressAt(at, where[action], kMiddle, (kOuter - kInner) / 2, step / 2 * kMiddle);
        dirty = true;
    }

    // swipe: held since the ring opened and pulled to a button
    void Up(POINT at, bool swipe) {
        if (!open) return;
        if (int down = editPressed; down >= 0 || InField(at)) {
            editPressed = -1;
            dirty = true;
            if (down < 0 || EditAt(at) != down) return;
            if (down == 1) EndEdit();
            else if (HWND f = g_field) PostMessageW(f, WM_APP + 1, 0, 0);
            return;
        }
        if (int site = SiteAt(at), down = sitePressed; (sitePressed = -1, site) >= 0) {
            pressed = -1;
            dirty = true;
            if (!swipe && site != down) return;
            if (site == (int)sites.size()) { Add(); return; }
            siteChosen = site;
            Close();
            Aside([url = sites[site].url, browser = target->app ? target->path : std::wstring()] { OpenSite(url, browser); });
            return;
        }
        int action = At(at), was = pressed;
        pressed = -1;
        dirty = true;
        if (action < 0 || !can[action] || (!swipe && action != was)) return;
        Do(action);
    }

    // On a site: the first click asks, the second one removes it. Anywhere else the ring closes
    void Right(POINT at) {
        if (InField(at)) return;
        int site = SiteAt(at);
        if (!open || site < 0 || site >= (int)sites.size()) { Close(); return; }
        usedAt = Now();
        dirty = true;
        sitePush[site].v += 5;
        if (armed != site) { armed = site; return; }
        armed = siteHover = sitePressed = -1;
        RemoveSite(sites[site]);
        LoadFaces();
        if (sites.empty()) ShowBand(false);
    }

    static void Mute(const std::shared_ptr<Target>& t, bool was) {
        bool good = !t->sound.empty();
        for (auto& s : t->sound) if (FAILED(s->SetMute(!was, nullptr))) good = false;
        Tell(good, t->sound.empty() ? Say().silent : was ? Say().undo[aMute] : Say().action[aMute]);
    }

    void Do(int action) {
        if (action == aSites) {
            LoadFaces();
            if (sites.empty() && !band) Add();
            else EndEdit(), ShowBand(!band);
            return;
        }
        chosen = action;
        bool was = on[action];
        auto t = target;
        HWND w = t->window;
        Close();
        if (action > aColor && action != aPlay && !IsWindow(w)) return;
        auto answer = [](bool good, DWORD error, PCWSTR text) { Tell(good, good ? text : error == ERROR_ACCESS_DENIED ? Say().denied : Say().failed); };
        switch (action) {
            case aShot:
                // the ring must not be in a picture of the whole screen
                if (!t->app) Hide();
                Aside([t] {
                    if (!t->app) DwmFlush(), DwmFlush();
                    bool cancelled = false, good = Capture(*t, cancelled);
                    if (!cancelled) Tell(good, good ? Say().saved : Say().failed);
                });
                break;
            case aArea:
                Hide();
                Aside([t] {
                    DwmFlush();
                    if (Setting(L"editArea", 0)) { DwmFlush(); TakeArea(t->monitor, true); return; }
                    if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"ms-screenclip:", nullptr, nullptr, SW_SHOWNORMAL) <= 32) Tell(false, Say().failed);
                });
                break;
            case aText:
                Hide();
                Aside([t] { DwmFlush(), DwmFlush(), TakeArea(t->monitor, false); });
                break;
            case aColor:
                Hide();
                Aside([t] { DwmFlush(), DwmFlush(), ColorPicker().Run(t->monitor); });
                break;
            case aMini:
                if (HWND mini = FindMini(w)) PostMessageW(mini, WM_CLOSE, 0, 0);
                else Aside([t] { MiniWindow().Run(t); });
                break;
            case aMin:
            case aClose:
                if (!PostMessageW(w, WM_SYSCOMMAND, action == aMin ? SC_MINIMIZE : SC_CLOSE, 0)) answer(false, GetLastError(), nullptr);
                break;
            case aPin:
                answer(SetWindowPos(w, was ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS), GetLastError(), was ? Say().undo[aPin] : Say().action[aPin]);
                break;
            case aMute: Mute(t, was); break;
            case aPlay: TogglePlay(t->media); break;
        }
    }

    void Hide() {
        if (shown) ShowWindow(g_menuWindow, SW_HIDE);
        watch.Rest();
        behind.clear();
        shown = false;
        closedAt = -10;  // what comes next is only a message, not the end of the ring
    }

    // One step; false when nothing moves any more
    bool Step() {
        double now = Now();
        float dt = (float)std::clamp(now - last, .001, .034);
        last = now;
        if (open) {
            // the hook has given up on the ring: the clicks are the app's again
            if (g_menuState != kOpen) Close();
            g_menuBeat = now;
            if (waiting) {
                Begin();
            }
            POINT p;
            if (!GetCursorPos(&p)) p = start;
            if (!moved && hypot(p.x - start.x, p.y - start.y) > 5 * scale) moved = true;
            int site = moved ? SiteAt(p) : -1;
            if (site != siteHover) {
                siteHover = site, dirty = true, usedAt = now;
                if (site != armed) armed = -1;
            }
            if (sitePressed >= 0 && sitePressed != site) sitePressed = -1, dirty = true;
            if (band && sitesSeen != g_siteVersion) LoadFaces();
            if (int e = EditAt(p); e != editHover) editHover = e, dirty = true;
            if (edit && fieldSeen != g_viewVersion) usedAt = typedAt = now, dirty = true;
            if (edit && Blink(now) != Blink(now - .05)) dirty = true;
            int h = moved && site < 0 ? At(p) : -1;
            if (h >= 0 && !can[h]) h = -1;
            if (h != hover) hover = h, dirty = true, usedAt = now;
            if (pressed >= 0 && pressed != At(p)) pressed = -1, dirty = true;  // pulled off the button: nothing happens
            for (int i : order) {
                float off = remainderf(goal[i] - where[i], 6.2831853f);
                if (fabsf(off) > .001f) where[i] += off * .3f, dirty = true;
                else where[i] = goal[i];
            }
            if (pressed == aClose && now - pressedAt > kHold) {
                chosen = aClose;
                Close();
                Aside([pid = target->pid, path = target->path.empty() ? PathOf(target->pid) : target->path] { ForceEnd(pid, path); });
            }
            if (open && (now - usedAt > (edit ? 90 : band ? 20 : 12) || (target->app && !IsWindow(target->window)))) Close();
        }
        for (int i = 0; i < aCount; i++) {
            bool over = open ? hover == i : chosen == i;
            dirty |= lift[i].Step(over, dt);
            dirty |= wide[i].Swell(over, dt);
            dirty |= push[i].Press(pressed == i, dt);
            dirty |= lit[i].Step(over, dt, 900, 60);
        }
        for (int i = 0; i <= (int)sites.size(); i++) {
            dirty |= siteLift[i].Step(open ? siteHover == i : siteChosen == i, dt);
            dirty |= siteWide[i].Swell(open ? siteHover == i : siteChosen == i, dt);
            dirty |= sitePush[i].Press(sitePressed == i, dt);
        }
        for (int i = 0; i < 2; i++) {
            dirty |= editLift[i].Step(editHover == i, dt);
            dirty |= editPush[i].Press(editPressed == i, dt);
        }
        if (pressed >= 0) pulling = pressed;
        else if (sitePressed < 0 && editPressed < 0) shine.Release();
        POINT hand;
        GetCursorPos(&hand);
        bool holds = open && pressed >= 0;
        dirty |= pullX.Pulled(holds ? Give((hand.x - start.x) / scale, 12) : 0, holds, dt) | pullY.Pulled(holds ? Give((hand.y - start.y) / scale, 12) : 0, holds, dt);
        bool gleams = Shining(dt);
        dirty |= knob.Step(now - volumeAt < .38 || fabsf(level - levelShown) > .004f, dt, 420, 24);
        float down = open && band ? kSitePill - kPill : 0;
        if (open && fabsf(down - pillDown) > .3f) pillDown += (down - pillDown) * .3f, dirty = true;
        if (fabsf(level - levelShown) > .002f) levelShown += (level - levelShown) * .35f, dirty = true;
        else levelShown = level;
        bool lively = dirty || now - openedAt < .75 || (!open && shown) || now - noteAt < 2 || now - volumeAt < kLoud + .1 || now - labelAt < .2 || pressed >= 0 || (band && now - bandAt < .6) || now - bandGone < .25 || now - editAt < .9 || now - editGone < .6 || now - editBad < 2.4 || now - slideAt < .45 || (now - addedAt > 1.7 && now - addedAt < 1.9);
        // a video behind the glass goes on
        if (!lively && open && !waiting && shown && Canvas() && (Seen() || gleams)) {
            if (Again()) return true;
            lively = true;
        }
        if (!lively) return false;
        if (!open && now - closedAt >= .34 && now - noteAt >= 1.9) {
            Hide();
            target.reset();
            dirty = false;
            return false;
        }
        dirty = false;
        if (!open && !shown && now - noteAt >= 1.9) return false;  // hidden on purpose
        if (!Frame(now)) { Close(); Hide(); target.reset(); noteAt = -10; return false; }
        return true;
    }

    void Shortcut(int tool, POINT at) {
        if (open || MenuOpen() || tool < 0 || tool >= kTools) return;
        if (tool == aSites) {
            g_menuBeat = Now();
            g_menuState = kAsked;
            Open(at);
            if (open && target->Can(aSites)) Do(aSites);
            else Close();
            return;
        }
        auto t = std::make_shared<Target>();
        t->Find(at);
        if (tool >= aCount) { middle = at; Aside([t, tool] { ArrangeWindow(*t, tool); }); return; }
        middle = at;
        if (tool == aMute || tool == aPlay) {
            Aside([t, tool] {
                t->Listen();
                if (tool == aPlay) t->FindMedia();
                if (!t->Can(tool)) { Tell(false, Say().failed); return; }
                if (tool == aPlay) TogglePlay(t->media);
                else Mute(t, t->On(aMute));
            });
            return;
        }
        if (!t->Can(tool)) { Tell(false, Say().failed); return; }
        Hide();
        target = t;
        on[tool] = t->On(tool);
        Do(tool);
    }

    bool Handle(UINT message, WPARAM wp, LPARAM lp) {
        POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (message) {
            case MENU_TOOL: Shortcut((int)wp, at); return true;
            case MENU_WARM: if (!Busy()) Warm(); return true;
            case MENU_OPEN: Open({(LONG)g_menuX, (LONG)g_menuY}); return true;
            case MENU_DOWN: Down(at); return true;
            case MENU_UP: Up(at, wp); return true;
            case WM_HOTKEY: if (edit) { EndEdit(); return true; } Close(); return true;
            case MENU_CLOSE: Close(); return true;
            case MENU_RIGHT: Right(at); return true;
            case MENU_EDIT: Edited((int)wp, (PCWSTR)lp); return true;
            case MENU_WHEEL: Wheel((int)wp); return true;
            case MENU_NOTE: Note(wp, (PCWSTR)lp); return true;
            case MENU_DETAILS: Arrive((Target*)lp, (unsigned)wp); return true;
        }
        return false;
    }
};
