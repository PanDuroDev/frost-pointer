#pragma once
// Liquid glass. Everything in the ring is one liquid: every button, the bars and the label add to one field
// of distances, and where two of them come close they run together like water. The glass bends and blurs what lies behind it.

struct Drop {
    float angle, radius, size, form;     // a round drop on a circle around the middle; form 1: it has become a piece of the ring
    float thick, half, corner, soft;     // half the thickness and the angle of that piece; soft: how misty it is while it moves
    float tint[4];
    float x, y, w, h;                    // w > 0: a rounded box instead, with its middle and half its size
};

static const char kLiquid[] = R"(
struct Drop { float4 a, b, tint, box; };
cbuffer C : register(b0) { float2 size; float scale, melt; float count, fade, gap, mist; float4 knob, turn; Drop drops[40]; };
Texture2D behind : register(t0); Texture2D ink : register(t1); Texture2D field : register(t2); Texture2D tints : register(t3);
SamplerState smp : register(s0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }

float piece(float2 p, Drop o) {
    float s, c;
    sincos(o.a.x, s, c);
    float2 dir = float2(s, -c);
    float ball = length(p - dir * o.a.y) - o.a.z;
    if (o.a.w <= 0) return ball;
    float across = p.x * c + p.y * s;
    float2 q = float2(sqrt(across * across + 36), dot(p, dir));  // rounded in the middle, where the two sides meet
    float sh, ch;
    sincos(o.b.y, sh, ch);
    float2 e = float2(ch * q.x - sh * q.y + gap + o.b.z, sh * q.x + ch * q.y);
    float th = o.b.x - o.b.z;
    // distance to the band and to its sides, joined so that it has no jumps anywhere
    float2 away = float2(abs(length(q) - o.a.y) - th, e.x);
    float ring = min(max(away.x, away.y), 0) + length(max(away, 0)) - o.b.z;
    return lerp(ball, ring, o.a.w);
}

struct Field { float4 d : SV_Target0; float4 tint : SV_Target1; };
Field mix(float4 pos : SV_Position) {
    float2 p = (pos.xy - size * .5) / scale;
    float sum = 1e-12, soft = 0;
    float4 tint = 0;
    for (int i = 0; i < (int)count; i++) {
        Drop o = drops[i];
        float d;
        if (o.box.z > 0) {
            float2 q = abs(p - o.box.xy) - o.box.zw + o.b.z;
            d = length(max(q, 0)) + min(max(q.x, q.y), 0) - o.b.z;
        } else d = piece(p, o);
        float w = exp(-max(d, -90) / melt);
        sum += w, soft += w * o.b.w, tint += w * o.tint;
    }
    Field f;
    f.d = float4(-melt * log(sum), soft / sum, 0, 0);
    f.tint = tint / sum;
    return f;
}

static const float2 kTaps[12] = { {-.33,-.40}, {.96,-.19}, {-.84,.07}, {.18,-.93}, {.44,.36}, {-.20,.62}, {.52,.77}, {-.69,-.66}, {.19,-.29}, {-.55,.83}, {.79,-.57}, {-.10,.11} };

float3 through(float2 at, float blur) {
    float3 c = 0;
    float lod = log2(max(blur * .55, 1));
    for (int i = 0; i < 12; i++) c += behind.SampleLevel(smp, (at + kTaps[i] * blur) / size, lod).rgb;
    return c / 12;
}

float4 shade(float2 pos) {
    float2 uv = pos.xy / size, px = 1 / size;
    float4 f = field.SampleLevel(smp, uv, 0);
    float d = f.x, soft = max(f.y, .7);
    float2 n = float2(field.SampleLevel(smp, uv + float2(px.x, 0), 0).x - field.SampleLevel(smp, uv - float2(px.x, 0), 0).x,
                      field.SampleLevel(smp, uv + float2(0, px.y), 0).x - field.SampleLevel(smp, uv - float2(0, px.y), 0).x);
    n /= max(length(n), .0001);
    float in_ = smoothstep(soft, -soft, d), deep = max(-d, 0);
    float above = field.SampleLevel(smp, uv - float2(0, 5 * scale) * px, 0).x;
    float shadow = .30 * exp(-max(above, 0) / 7) * (1 - in_);
    // a little of the mist hangs around what moves fast
    float fog = mist * .26 * exp(-max(d, 0) / 11) * (1 - in_);

    // what lies around the glass has run out before the window ends
    float2 rest = min(pos.xy, size - pos.xy) / scale;
    float room = smoothstep(2, 34, min(rest.x, rest.y));
    shadow *= room, fog *= room;

    float edge = pow(1 - saturate(deep / 15), 2.2);
    float4 tint = tints.SampleLevel(smp, uv, 0);
    float clear = saturate(-tint.a);                  // a pane to look through
    float2 at = pos.xy + n * edge * lerp(20, 7, clear) * scale;       // light from further out is bent in at the rim
    float3 c = through(at, (lerp(9, 2.5, edge) * scale + soft) * (1 - clear));
    float grey = dot(c, float3(.299, .587, .114));
    c = lerp(grey.xxx, c, 1.35 - .35 * clear);
    c = lerp(c, tint.rgb, max(tint.a, 0) * (1 - .30 * edge));
    c += .05 * saturate(1 - (pos.y / size.y)) * (1 - clear);
    float light = dot(n, normalize(float2(-.55, -.84)));
    float rim = exp(-pow((deep - 1.1) / 1.0, 2)), glow = exp(-deep / 5);
    c += rim * (.20 + .75 * pow(saturate(light), 1.5) + .42 * pow(saturate(-light), 2.5));
    c += glow * .13 * pow(saturate(light), 2);

    float4 mark = 0;
    if (soft < 1.3) mark = ink.SampleLevel(smp, uv, 0);
    else {
        for (int i = 0; i < 12; i++) mark += ink.SampleLevel(smp, uv + kTaps[i] * soft * .8 * scale * px, 0);
        mark /= 12;
    }
    float4 o = float4(saturate(c) * in_, in_);
    o = o * (1 - fog) + float4(.9, .93, 1, 1) * fog;
    o.a = max(o.a, 0);
    o += float4(0, 0, 0, shadow) * (1 - o.a);
    return mark + o * (1 - mark.a);
}

// The knob of a bar lies on top of all this: white while it rests, clear glass that enlarges what is below it while it moves
float4 glass(float4 pos : SV_Position) : SV_Target {
    float4 o = shade(pos.xy);
    if (knob.w > 0) {
        float2 p = (pos.xy - size * .5) / scale - knob.xy, q = float2(dot(p, turn.xy), dot(p, float2(-turn.y, turn.x)));
        float2 core = float2(q.x - clamp(q.x, -(knob.z - knob.w), knob.z - knob.w), q.y);
        float far = length(core), d = far - knob.w, clear = saturate(turn.z), in_ = smoothstep(.7, -.7, d);
        float2 n = core / max(far, .001);
        n = n.x * turn.xy + n.y * float2(-turn.y, turn.x);
        float dark = exp(-max(length(float2(core.x, core.y)) - knob.w - 1, 0) / 4.5) * .34 * (1 - in_);
        o = o * (1 - dark) + float4(0, 0, 0, dark);
        if (in_ > 0) {
            float deep = max(-d, 0), bend = pow(1 - saturate(deep / (knob.w * .75)), 2);
            float2 at = (knob.xy + p * .74 - n * bend * knob.w * .55) * scale + size * .5;
            float4 below = shade(at);
            float3 c = below.rgb + behind.SampleLevel(smp, at / size, 0).rgb * (1 - below.a);
            c = c * .94 + .07;
            float light = dot(n, normalize(float2(-.55, -.84)));
            c += exp(-pow((deep - .9) / .9, 2)) * (.34 + .62 * pow(saturate(light), 1.4) + .48 * pow(saturate(-light), 2));
            c += exp(-deep / 4) * .16 * saturate(-light);
            float3 solid = 1 - .07 * smoothstep(0, 1, saturate(.5 - light * .5)) * exp(-deep / 5);
            c = lerp(solid, saturate(c), clear);
            o = o * (1 - in_) + float4(c, 1) * in_;
        }
    }
    return o * fade;
}
)";

struct Knob { float x, y, w, h, dx, dy, clear, unused; };  // its middle, half its size, the way it points; h 0: none

class Liquid {
    struct Constants { float size[2], scale, melt, count, fade, gap, mist; Knob knob; Drop drops[40]; };
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> mix, glass;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Texture2D> behind, ink, field, tints, result, readable;
    ComPtr<ID3D11ShaderResourceView> views[4];
    ComPtr<ID3D11RenderTargetView> targets[3];
    int sx = 0, sy = 0;

    // Compiled once, also for the next one that wants glass
    static const std::string& Code(const char* name, const char* model) {
        static std::mutex lock;
        static std::map<std::string, std::string> known;
        std::lock_guard hold(lock);
        auto& code = known[name];
        if (!code.empty()) return code;
        ComPtr<ID3DBlob> blob, errors;
        HRESULT hr = D3DCompile(kLiquid, sizeof kLiquid - 1, nullptr, nullptr, nullptr, name, model, 0, 0, &blob, &errors);
        if (SUCCEEDED(hr)) code.assign((const char*)blob->GetBufferPointer(), blob->GetBufferSize());
        else Log(L"Liquid shader: %08X %S", (unsigned)hr, errors ? (const char*)errors->GetBufferPointer() : "");
        return code;
    }

    bool Shader(const char* name, ComPtr<ID3D11PixelShader>& out) {
        const auto& code = Code(name, "ps_4_0");
        return !code.empty() && SUCCEEDED(device->CreatePixelShader(code.data(), code.size(), nullptr, &out));
    }

    bool Texture(DXGI_FORMAT format, UINT bind, ComPtr<ID3D11Texture2D>& texture, ComPtr<ID3D11ShaderResourceView>* view, ComPtr<ID3D11RenderTargetView>* target, bool mips = false) {
        D3D11_TEXTURE2D_DESC td{(UINT)sx, (UINT)sy, mips ? 5u : 1u, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, bind, 0, mips ? (UINT)D3D11_RESOURCE_MISC_GENERATE_MIPS : 0u};
        return SUCCEEDED(device->CreateTexture2D(&td, nullptr, texture.ReleaseAndGetAddressOf())) && (!view || SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, view->ReleaseAndGetAddressOf()))) &&
               (!target || SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, target->ReleaseAndGetAddressOf())));
    }

    bool Start() {
        // without a usable graphics card Windows calculates it itself
        for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
            if (SUCCEEDED(D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) break;
        const auto& code = Code("vs", "vs_4_0");
        D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        return device && !code.empty() && SUCCEEDED(device->CreateVertexShader(code.data(), code.size(), nullptr, &vs)) &&
               Shader("mix", mix) && Shader("glass", glass) && SUCCEEDED(device->CreateBuffer(&bd, nullptr, &constants)) && SUCCEEDED(device->CreateSamplerState(&sd, &sampler));
    }

   public:
    Knob knob{};

    void Free() {
        for (auto& v : views) v.Reset();
        for (auto& t : targets) t.Reset();
        behind.Reset(), ink.Reset(), field.Reset(), tints.Reset(), result.Reset(), readable.Reset();
        vs.Reset(), mix.Reset(), glass.Reset(), constants.Reset(), sampler.Reset(), context.Reset(), device.Reset();
        sx = sy = 0;
    }

    bool Ready(int w, int h = 0) {
        if (!h) h = w;
        if (device && sx == w && sy == h) return true;
        if (!device && !Start()) { Free(); return false; }
        sx = w, sy = h;
        constexpr UINT both = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        D3D11_TEXTURE2D_DESC td{(UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ};
        if (Texture(DXGI_FORMAT_B8G8R8A8_UNORM, both, behind, &views[0], nullptr, true) && Texture(DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, ink, &views[1], nullptr) && Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, field, &views[2], &targets[0]) &&
            Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, both, tints, &views[3], &targets[1]) && Texture(DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET, result, nullptr, &targets[2]) && SUCCEEDED(device->CreateTexture2D(&td, nullptr, readable.ReleaseAndGetAddressOf()))) {
            std::vector<DWORD> none((size_t)w * h);
            context->UpdateSubresource(ink.Get(), 0, nullptr, none.data(), w * 4, 0);
            return true;
        }
        Free();
        return false;
    }

    void Behind(const void* pixels) {
        context->UpdateSubresource(behind.Get(), 0, nullptr, pixels, sx * 4, 0);
        context->GenerateMips(views[0].Get());
    }

    bool Draw(const std::vector<Drop>& drops, const void* marks, float scale, float melt, float gap, float mist, float fade, BYTE* out, const RECT* part = nullptr) {
        Constants c{{(float)sx, (float)sy}, scale, melt, (float)std::min<size_t>(drops.size(), 40), fade, gap, mist, knob, {}};
        std::copy_n(drops.begin(), (size_t)c.count, c.drops);
        context->UpdateSubresource(constants.Get(), 0, nullptr, &c, 0, 0);
        if (marks) context->UpdateSubresource(ink.Get(), 0, nullptr, marks, sx * 4, 0);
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
        context->OMSetRenderTargets(1, targets[2].GetAddressOf(), nullptr);
        context->PSSetShaderResources(0, 4, all);
        context->PSSetShader(glass.Get(), nullptr, 0);
        context->Draw(3, 0);
        RECT r = part ? *part : RECT{0, 0, sx, sy};
        D3D11_BOX box{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1};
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
    int size = 0;
    unsigned turn = 0;
    bool on = false, always = false, changed = false;
    std::vector<BYTE> picture;

    static DWORD WINAPI Run(void* self) { ((Watcher*)self)->Watch(); return 0; }

    void Watch() {
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        HDC memory = CreateCompatibleDC(nullptr);
        HBITMAP section = nullptr;
        HGDIOBJ old = nullptr;
        BYTE* bits = nullptr;
        int have = 0;
        unsigned done = 0;
        while (!quit) {
            AcquireSRWLockShared(&lock);
            POINT p = at;
            int n = size;
            unsigned t = turn;
            bool work = on && n > 0 && (always || done != t);
            ReleaseSRWLockShared(&lock);
            if (!work) { WaitForSingleObject(wake, INFINITE); continue; }
            if (n != have) {
                BITMAPINFO bi{};
                bi.bmiHeader = {sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB};
                if (section) SelectObject(memory, old), DeleteObject(section);
                section = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
                old = section ? SelectObject(memory, section) : nullptr;
                have = section ? n : 0;
            }
            HDC screen = GetDC(nullptr);
            bool ok = section && BitBlt(memory, 0, 0, n, n, screen, p.x, p.y, SRCCOPY);
            ReleaseDC(nullptr, screen);
            GdiFlush();
            size_t bytes = (size_t)n * n * 4;
            AcquireSRWLockExclusive(&lock);
            if (ok && turn == t && (picture.size() != bytes || memcmp(picture.data(), bits, bytes))) picture.assign(bits, bits + bytes), changed = true;
            ReleaseSRWLockExclusive(&lock);
            done = t;
            WaitForSingleObject(wake, 14);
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

    void Ask(POINT p, int n, bool goOn) {
        if (!thread) return;
        AcquireSRWLockExclusive(&lock);
        bool same = on && at.x == p.x && at.y == p.y && size == n;
        if (!same) at = p, size = n, on = true, always = goOn, changed = false, picture.clear(), turn++;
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
