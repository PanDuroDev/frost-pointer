#pragma once
// Liquid glass. Everything in the ring is one liquid: every button, the bars and the label add to one field
// of distances, and where two of them come close they run together like water. The glass bends and blurs what lies behind it.

struct Drop {
    float angle, radius, size, form;     // a round drop on a circle around the middle; form 1: it has become a piece of the ring
    float thick, half, corner, soft;     // half the thickness and the angle of that piece; soft: how misty it is while it moves
    float tint[4];
    float x, y, w, h;                    // w > 0: a rounded box instead, with its middle and half its size
};

struct Knob { float x, y, w, h, dx, dy, clear, unused; };  // its middle, half its size, the way it points; h 0: none

// Where light falls on the glass and what it is made of: one block of the shader's numbers, in its order
struct Light {
    float aimX = 0, aimY = 0, aim = 0, tone = 0;                // the pointer, how much the light follows it; 0 dark glass, 1 light glass
    float pressX = 0, pressY = 0, white = 0, whiteReach = 1;
    float ownX = 0, ownY = 0, glow = 0, glowReach = 1;
    float veil = 0, amount = 0, shade = 1, floats = 1;
};

// How much of what is behind the glass shows through it, from the setting
static float GlassAmount() {
    float clear = std::clamp(Setting(L"clear", 30), 0, 100) / 100.f;
    return clear < .3f ? .5f - clear / .6f : -(clear - .3f) / 1.4f;
}

// The light of the pointer and of a press, as it comes and goes. Coordinates from the middle of the picture
class Shine {
    float x = 0, y = 0, much = 0, rise = 0, riseV = 0, glowing = 0, spread = 0, side = 1;
    double downAt = -10;
    bool down = false;

   public:
    // over: the pointer is at (px, py) and counts
    bool Aim(bool over, float px, float py, float dt) {
        if (over && much < .01f) x = px, y = py;
        float k = dt > .09f ? 1 : 1 - expf(-dt * 14), goal = over,  // a slow computer does not follow it, it jumps
               wasX = x, wasY = y, was = much;
        if (over) x += (px - x) * k, y += (py - y) * k;
        much += (goal - much) * k;
        if (fabsf(goal - much) < .004f) much = goal;
        if (over && fabsf(px - x) + fabsf(py - y) < 1) x = px, y = py;
        return x != wasX || y != wasY || much != was;
    }
    // (ox, oy) is the middle of what is pressed, and wide and high half its size
    void Press(Light& light, float px, float py, float ox, float oy, float wide, float high) {
        light.pressX = px, light.pressY = py, light.ownX = ox, light.ownY = oy;
        side = std::max(high, 1.f), light.whiteReach = std::clamp(1.8f * std::max(wide, high), 36.f, 180.f);
        down = true, downAt = Now(), spread = 0;
    }
    void Release() { down = false; }
    bool Step(Light& light, float dt) {
        bool held = down || Now() - downAt < .2;
        float w = held ? 26.f : 15, z = held ? .8f : 1, goal = held ? 1.f : 0.f;
        int parts = std::max(4, (int)ceilf(dt / .004f));
        for (int i = 0; i < parts; i++) riseV += ((goal - rise) * w * w - 2 * z * w * riseV) * dt / parts, rise += riseV * dt / parts;
        glowing += ((Now() - downAt < .2 ? 1.f : 0.f) - glowing) * (1 - expf(-dt * (Now() - downAt < .2 ? 60 : 5.5f)));
        spread += (1 - spread) * (1 - expf(-dt * 5));
        bool on = held || fabsf(rise) > .004f || glowing > .004f;
        if (!on) rise = riseV = glowing = 0;
        light.aimX = x, light.aimY = y, light.aim = much;
        light.white = std::clamp(rise, 0.f, 1.2f) * (.16f + .14f * light.tone);
        light.glow = 1.6f * glowing, light.glowReach = side * 2 * (.7f + .7f * spread);
        return on;
    }
};

// What lies behind the glass, and how the glass answers so that what is written on it can be read
class Sight {
    struct Levels { float luma = 0, contrast = 0, bright = 0, detail = 0; } target, shown;
    bool known = false, bright = false;
    double calling = 0;

    static float Soft(float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }

   public:
    bool Known() const { return known; }
    void Forget() { *this = {}; }

    // A look at 256 places of the picture
    void Read(const void* pixels, int w, int h, RECT box) {
        RECT all{0, 0, w, h};
        if (!IntersectRect(&box, &box, &all)) return;
        auto at = [&](int x, int y) {
            const BYTE* p = (const BYTE*)pixels + ((size_t)std::min<int>(y, h - 1) * w + std::min<int>(x, w - 1)) * 4;
            return (.2126f * p[2] + .7152f * p[1] + .0722f * p[0]) / 255;
        };
        float sum = 0, squares = 0, light = 0, detail = 0;
        for (int i = 0; i < 256; i++) {
            int cx = i % 16, cy = i / 16;
            float ignored, a = fabsf(modff(sinf(cx * 12.9898f + cy * 78.233f) * 43758.5453f, &ignored)), b = fabsf(modff(sinf(cx * 39.3468f + cy * 11.135f) * 43758.5453f, &ignored));
            int x = box.left + (int)((cx + a) / 16 * (box.right - box.left)), y = box.top + (int)((cy + b) / 16 * (box.bottom - box.top));
            float l = at(x, y);
            detail += fabsf((at(x + 1, y) + at(x + 2, y)) / 2 - l) + fabsf((at(x, y + 1) + at(x, y + 2)) / 2 - l);
            sum += l, squares += l * l, light += l >= .6f;
        }
        float mean = sum / 256;
        target = {mean, std::min(1.f, 2 * sqrtf(std::max(0.f, squares / 256 - mean * mean))), light / 256, std::min(1.f, 2 * detail / 256)};
        if (!known) shown = target, bright = mean > .7f && target.contrast < .22f;
    }

    // want: 0 as it is behind the glass, 1 light, 2 dark. True while something still changes
    bool Step(Light& light, int want, float dt) {
        bool first = !known;
        known = true;
        float k = 1 - expf(-dt / .29f), gone = 0;
        for (auto of : {&Levels::luma, &Levels::contrast, &Levels::bright, &Levels::detail}) {
            shown.*of += (target.*of - shown.*of) * k;
            if (fabsf(target.*of - shown.*of) < .004f) shown.*of = target.*of;
            else gone = 1;
        }
        bool call = bright ? !(target.luma < .6f || target.contrast > .32f) : target.luma > .7f && target.contrast < .22f;
        calling = call == bright ? 0 : calling + dt;
        if (calling >= .35) bright = call, calling = 0;
        float goal = want ? want == 1 : bright;
        light.tone = first ? goal : goal > light.tone ? std::min(goal, light.tone + dt / .5f) : std::max(goal, light.tone - dt / .5f);
        float busy = Soft(.1f, .4f, shown.detail), flat = shown.luma * (1 - busy) * (1 - Soft(.1f, .4f, shown.contrast));
        light.veil = roundf(busy * 12) / 64;
        light.shade = (1 + 1.5f * busy) * (1 - .5f * Soft(.6f, .95f, flat));
        return gone || calling > 0 || light.tone != goal;
    }
};

class Liquid {
    struct Constants { float size[2], scale, melt, count, fade, gap, mist; Knob knob; Light light; Drop drops[64]; };
    std::shared_ptr<Gpu> gpu;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> mix, glass, frosting;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> inside;
    ComPtr<ID3D11Texture2D> behind, ink, field, tints, place, frost, result, readable;
    ComPtr<ID3D11ShaderResourceView> views[6];
    ComPtr<ID3D11RenderTargetView> targets[5];
    int sx = 0, sy = 0;
    float frostedFor[3]{-1, -1, -1};  // the tone, the material and the scale that the frost was made for

    bool Texture(DXGI_FORMAT format, UINT bind, ComPtr<ID3D11Texture2D>& texture, ComPtr<ID3D11ShaderResourceView>* view, ComPtr<ID3D11RenderTargetView>* target, bool mips = false, int part = 1) {
        UINT levels = 1;
        while (mips && levels < 8 && std::max(sx, sy) >> levels) levels++;
        D3D11_TEXTURE2D_DESC td{(UINT)(sx + part - 1) / part, (UINT)(sy + part - 1) / part, levels, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, bind, 0, mips ? (UINT)D3D11_RESOURCE_MISC_GENERATE_MIPS : 0u};
        auto* device = gpu->device.Get();
        return SUCCEEDED(device->CreateTexture2D(&td, nullptr, texture.ReleaseAndGetAddressOf())) && (!view || SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, view->ReleaseAndGetAddressOf()))) &&
               (!target || SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, target->ReleaseAndGetAddressOf())));
    }

    bool Start() {
        if (!(gpu = Gpu::Any())) return false;
        auto* device = gpu->device.Get();
        D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        D3D11_RASTERIZER_DESC rd{D3D11_FILL_SOLID, D3D11_CULL_NONE};
        rd.DepthClipEnable = rd.ScissorEnable = TRUE;
        return SUCCEEDED(device->CreateRasterizerState(&rd, &inside)) && SUCCEEDED(device->CreateVertexShader(kLiquidVs, sizeof kLiquidVs, nullptr, &vs)) && SUCCEEDED(device->CreatePixelShader(kLiquidMix, sizeof kLiquidMix, nullptr, &mix)) &&
               SUCCEEDED(device->CreatePixelShader(kLiquidGlass, sizeof kLiquidGlass, nullptr, &glass)) && SUCCEEDED(device->CreatePixelShader(kLiquidFrosting, sizeof kLiquidFrosting, nullptr, &frosting)) && SUCCEEDED(device->CreateBuffer(&bd, nullptr, &constants)) && SUCCEEDED(device->CreateSamplerState(&sd, &sampler));
    }

   public:
    Knob knob{};
    Light light;

    void Free() {
        for (auto& v : views) v.Reset();
        for (auto& t : targets) t.Reset();
        behind.Reset(), ink.Reset(), field.Reset(), tints.Reset(), place.Reset(), frost.Reset(), result.Reset(), readable.Reset();
        vs.Reset(), mix.Reset(), glass.Reset(), frosting.Reset(), constants.Reset(), sampler.Reset(), inside.Reset(), gpu.reset();
        sx = sy = 0;
    }

    bool Ready(int w, int h = 0) {
        if (!h) h = w;
        if (gpu && sx == w && sy == h) return true;
        if (!gpu && !Start()) { Free(); return false; }
        sx = w, sy = h;
        constexpr UINT both = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        D3D11_TEXTURE2D_DESC td{(UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ};
        if (Texture(DXGI_FORMAT_B8G8R8A8_UNORM, both, behind, &views[0], nullptr, true) && Texture(DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, ink, &views[1], nullptr) && Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, field, &views[2], &targets[0]) &&
            Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, tints, &views[3], &targets[1]) && Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, place, &views[4], &targets[3]) && Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, frost, &views[5], &targets[4], false, 4) && Texture(DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET, result, nullptr, &targets[2]) && SUCCEEDED(gpu->device->CreateTexture2D(&td, nullptr, readable.ReleaseAndGetAddressOf()))) {
            std::vector<DWORD> none((size_t)w * h);
            std::lock_guard hold(gpu->lock);
            gpu->context->UpdateSubresource(ink.Get(), 0, nullptr, none.data(), w * 4, 0);
            return true;
        }
        Free();
        return false;
    }

    void Behind(const void* pixels) {
        std::lock_guard hold(gpu->lock);
        gpu->context->UpdateSubresource(behind.Get(), 0, nullptr, pixels, sx * 4, 0);
        gpu->context->GenerateMips(views[0].Get());
        frostedFor[0] = -1;
    }

    bool Draw(const std::vector<Drop>& drops, const void* marks, float scale, float melt, float gap, float mist, float fade, BYTE* out, const RECT* part = nullptr) {
        Constants c{{(float)sx, (float)sy}, scale, melt, (float)std::min<size_t>(drops.size(), 64), fade, gap, mist, knob, light, {}};
        std::copy_n(drops.begin(), (size_t)c.count, c.drops);
        auto keep = gpu;  // Free() lets go of it
        std::lock_guard hold(keep->lock);
        auto* context = gpu->context.Get();
        context->UpdateSubresource(constants.Get(), 0, nullptr, &c, 0, 0);
        // only the part that is wanted; the field a little further, since the glass looks at what lies next to it
        RECT r = part ? *part : RECT{0, 0, sx, sy};
        LONG more = (LONG)(9 * scale) + 2;
        RECT wide{std::max<LONG>(r.left - more, 0), std::max<LONG>(r.top - more, 0), std::min<LONG>(r.right + more, sx), std::min<LONG>(r.bottom + more, sy)};
        D3D11_BOX box{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1}, inked{(UINT)wide.left, (UINT)wide.top, 0, (UINT)wide.right, (UINT)wide.bottom, 1};
        if (marks) context->UpdateSubresource(ink.Get(), 0, &inked, (const BYTE*)marks + ((size_t)wide.top * sx + wide.left) * 4, sx * 4, 0);
        context->RSSetState(inside.Get());
        context->RSSetScissorRects(1, &wide);
        D3D11_VIEWPORT vp{0, 0, (float)sx, (float)sy, 0, 1};
        ID3D11ShaderResourceView *none[6]{}, *all[6] = {views[0].Get(), views[1].Get(), views[2].Get(), views[3].Get(), views[4].Get(), views[5].Get()};
        ID3D11RenderTargetView* three[3] = {targets[0].Get(), targets[1].Get(), targets[3].Get()};
        context->RSSetViewports(1, &vp);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        context->PSSetShaderResources(0, 6, none);
        if (float now[3] = {light.tone, light.amount, scale}; memcmp(now, frostedFor, sizeof now)) {
            memcpy(frostedFor, now, sizeof now);
            D3D11_VIEWPORT small{0, 0, (float)((sx + 3) / 4), (float)((sy + 3) / 4), 0, 1};
            RECT every{0, 0, (sx + 3) / 4, (sy + 3) / 4};
            context->RSSetViewports(1, &small);
            context->RSSetScissorRects(1, &every);
            context->OMSetRenderTargets(1, targets[4].GetAddressOf(), nullptr);
            context->PSSetShaderResources(0, 1, all);
            context->PSSetShader(frosting.Get(), nullptr, 0);
            context->Draw(3, 0);
            context->PSSetShaderResources(0, 6, none);
            context->RSSetViewports(1, &vp);
            context->RSSetScissorRects(1, &wide);
        }
        context->OMSetRenderTargets(3, three, nullptr);
        context->PSSetShader(mix.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->RSSetScissorRects(1, &r);
        context->OMSetRenderTargets(1, targets[2].GetAddressOf(), nullptr);
        context->PSSetShaderResources(0, 6, all);
        context->PSSetShader(glass.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->RSSetState(nullptr);
        context->CopySubresourceRegion(readable.Get(), 0, r.left, r.top, 0, result.Get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE map;
        if (FAILED(context->Map(readable.Get(), 0, D3D11_MAP_READ, 0, &map))) { Free(); return false; }
        for (int y = r.top; y < r.bottom; y++) memcpy(out + ((size_t)y * sx + r.left) * 4, (const BYTE*)map.pData + (size_t)y * map.RowPitch + (size_t)r.left * 4, (size_t)(r.right - r.left) * 4);
        context->Unmap(readable.Get(), 0);
        return true;
    }
};

// Looks at the screen behind the ring on a thread of its own: reading the screen waits for its next refresh, and the ring must not
class Watcher {
    SRWLOCK lock = SRWLOCK_INIT;
    HANDLE wake = nullptr, thread = nullptr;
    std::atomic<bool> quit = false;
    POINT at{};
    int size = 0, tall = 0;
    unsigned turn = 0;
    bool on = false, always = false, changed = false;
    std::vector<BYTE> picture;

    static DWORD WINAPI Run(void* self) { ((Watcher*)self)->Watch(); return 0; }

    void Watch() {
        SetThreadDescription(GetCurrentThread(), L"behind the glass");
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        HDC memory = CreateCompatibleDC(nullptr);
        HBITMAP section = nullptr;
        HGDIOBJ old = nullptr;
        BYTE* bits = nullptr;
        int have = 0, high = 0;
        unsigned done = 0;
        int quiet = 0;
        while (!quit) {
            AcquireSRWLockShared(&lock);
            POINT p = at;
            int n = size, m = tall;
            unsigned t = turn;
            bool work = on && n > 0 && (always || done != t);
            ReleaseSRWLockShared(&lock);
            if (!work) { WaitForSingleObject(wake, INFINITE); continue; }
            if (n != have || m != high) {
                BITMAPINFO bi{};
                bi.bmiHeader = {sizeof(BITMAPINFOHEADER), n, -m, 1, 32, BI_RGB};
                if (section) SelectObject(memory, old), DeleteObject(section);
                section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
                old = section ? SelectObject(memory, section) : nullptr;
                have = section ? n : 0, high = m;
            }
            HDC screen = GetDC(nullptr);
            bool ok = section && BitBlt(memory, 0, 0, n, m, screen, p.x, p.y, SRCCOPY);
            ReleaseDC(nullptr, screen);
            GdiFlush();
            size_t bytes = (size_t)n * m * 4;
            AcquireSRWLockExclusive(&lock);
            if (ok && turn == t && (picture.size() != bytes || memcmp(picture.data(), bits, bytes))) picture.assign(bits, bits + bytes), changed = true, quiet = 0;
            else quiet++;
            ReleaseSRWLockExclusive(&lock);
            done = t;
            WaitForSingleObject(wake, std::min(14 + quiet * 4, 100));  // less often while nothing changes there
        }
        if (section) SelectObject(memory, old), DeleteObject(section);
        DeleteDC(memory);
    }

   public:
    ~Watcher() {
        quit = true;
        if (wake) SetEvent(wake);
        if (thread) WaitForSingleObject(thread, INFINITE), CloseHandle(thread);
        if (wake) CloseHandle(wake);
    }

    void Start() {
        if (thread) return;
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (wake) thread = CreateThread(nullptr, 0, Run, this, 0, nullptr);
    }

    void Ask(POINT p, int n, bool goOn, int m = 0) {
        if (!m) m = n;
        if (!thread) return;
        AcquireSRWLockExclusive(&lock);
        bool same = on && at.x == p.x && at.y == p.y && size == n && tall == m;
        if (!same) at = p, size = n, tall = m, on = true, always = goOn, changed = false, picture.clear(), turn++;
        ReleaseSRWLockExclusive(&lock);
        if (!same) SetEvent(wake);
    }

    void Rest() {
        AcquireSRWLockExclusive(&lock);
        on = changed = false;
        ReleaseSRWLockExclusive(&lock);
    }

    // A new picture, if there is one
    bool Take(std::vector<BYTE>& into) {
        AcquireSRWLockExclusive(&lock);
        bool is = changed;
        if (is) into = picture, changed = false;
        ReleaseSRWLockExclusive(&lock);
        return is;
    }
};
