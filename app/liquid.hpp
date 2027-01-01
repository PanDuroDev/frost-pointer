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

class Liquid {
    struct Constants { float size[2], scale, melt, count, fade, gap, mist; Knob knob; Drop drops[64]; };
    std::shared_ptr<Gpu> gpu;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> mix, glass;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> inside;
    ComPtr<ID3D11Texture2D> behind, ink, field, tints, result, readable;
    ComPtr<ID3D11ShaderResourceView> views[4];
    ComPtr<ID3D11RenderTargetView> targets[3];
    int sx = 0, sy = 0;

    bool Texture(DXGI_FORMAT format, UINT bind, ComPtr<ID3D11Texture2D>& texture, ComPtr<ID3D11ShaderResourceView>* view, ComPtr<ID3D11RenderTargetView>* target, bool mips = false) {
        D3D11_TEXTURE2D_DESC td{(UINT)sx, (UINT)sy, mips ? 5u : 1u, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, bind, 0, mips ? (UINT)D3D11_RESOURCE_MISC_GENERATE_MIPS : 0u};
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
               SUCCEEDED(device->CreatePixelShader(kLiquidGlass, sizeof kLiquidGlass, nullptr, &glass)) && SUCCEEDED(device->CreateBuffer(&bd, nullptr, &constants)) && SUCCEEDED(device->CreateSamplerState(&sd, &sampler));
    }

   public:
    Knob knob{};

    void Free() {
        for (auto& v : views) v.Reset();
        for (auto& t : targets) t.Reset();
        behind.Reset(), ink.Reset(), field.Reset(), tints.Reset(), result.Reset(), readable.Reset();
        vs.Reset(), mix.Reset(), glass.Reset(), constants.Reset(), sampler.Reset(), inside.Reset(), gpu.reset();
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
            Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, tints, &views[3], &targets[1]) && Texture(DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET, result, nullptr, &targets[2]) && SUCCEEDED(gpu->device->CreateTexture2D(&td, nullptr, readable.ReleaseAndGetAddressOf()))) {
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
    }

    bool Draw(const std::vector<Drop>& drops, const void* marks, float scale, float melt, float gap, float mist, float fade, BYTE* out, const RECT* part = nullptr) {
        Constants c{{(float)sx, (float)sy}, scale, melt, (float)std::min<size_t>(drops.size(), 64), fade, gap, mist, knob, {}};
        std::copy_n(drops.begin(), (size_t)c.count, c.drops);
        auto keep = gpu;  // Free() lets go of it
        std::lock_guard hold(keep->lock);
        auto* context = gpu->context.Get();
        context->UpdateSubresource(constants.Get(), 0, nullptr, &c, 0, 0);
        // only the part that is wanted; the field a little further, since the glass looks at what lies next to it
        RECT r = part ? *part : RECT{0, 0, sx, sy};
        LONG more = (LONG)(8 * scale) + 2;
        RECT wide{std::max<LONG>(r.left - more, 0), std::max<LONG>(r.top - more, 0), std::min<LONG>(r.right + more, sx), std::min<LONG>(r.bottom + more, sy)};
        D3D11_BOX box{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1}, inked{(UINT)wide.left, (UINT)wide.top, 0, (UINT)wide.right, (UINT)wide.bottom, 1};
        if (marks) context->UpdateSubresource(ink.Get(), 0, &inked, (const BYTE*)marks + ((size_t)wide.top * sx + wide.left) * 4, sx * 4, 0);
        context->RSSetState(inside.Get());
        context->RSSetScissorRects(1, &wide);
        D3D11_VIEWPORT vp{0, 0, (float)sx, (float)sy, 0, 1};
        ID3D11ShaderResourceView *none[4]{}, *all[4] = {views[0].Get(), views[1].Get(), views[2].Get(), views[3].Get()};
        ID3D11RenderTargetView* two[2] = {targets[0].Get(), targets[1].Get()};
        context->RSSetViewports(1, &vp);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        context->PSSetShaderResources(0, 4, none);
        context->OMSetRenderTargets(2, two, nullptr);
        context->PSSetShader(mix.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->RSSetScissorRects(1, &r);
        context->OMSetRenderTargets(1, targets[2].GetAddressOf(), nullptr);
        context->PSSetShaderResources(0, 4, all);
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
