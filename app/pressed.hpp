#pragma once
// The screen that sinks in where it is pressed

static const char kShader[] = R"(
cbuffer C : register(b0) { float2 mouse, size; float press, dent, radius, unused; };
Texture2D screen : register(t0); SamplerState linearClamp : register(s0);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 ps(float4 pos : SV_Position) : SV_Target {
    float2 d = pos.xy - mouse;
    float g = exp(-dot(d, d) / (2 * radius * radius));
    g = max(0, g - .02) / .98;
    // the edges of the screen hold on to the picture
    float2 hold = smoothstep(0, radius * .7, min(pos.xy, size - pos.xy));
    float2 src = pos.xy + d * hold * (press * dent * g);
    float3 c = screen.SampleLevel(linearClamp, src / size, 0).rgb;
    return float4(c, 1);
}
)";

static bool IsSystemPanel(HWND window);

class Screen {
    struct Constants { float mouse[2], size[2], press, dent, radius, unused; };
    HWND window = nullptr;
    HMONITOR monitor = nullptr;
    RECT area{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutput1> output;
    ComPtr<IDXGIOutputDuplication> copy;
    ComPtr<ID3D11Texture2D> picture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<IDCompositionDevice> comp;
    ComPtr<IDCompositionTarget> compTarget;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    double retryAt = 0;

    bool Fail(PCWSTR what, HRESULT hr, double now) {
        Log(L"%s failed: %08X", what, (unsigned)hr);
        Close();
        retryAt = now + 2;
        return false;
    }

    bool Open(HMONITOR wanted, double now) {
        Close();
        ComPtr<IDXGIFactory1> factory;
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr)) return Fail(L"DXGI", hr, now);
        ComPtr<IDXGIAdapter1> adapter;
        DXGI_OUTPUT_DESC desc{};
        for (UINT i = 0; !output && factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; i++) {
            ComPtr<IDXGIOutput> o;
            for (UINT j = 0; adapter->EnumOutputs(j, o.ReleaseAndGetAddressOf()) == S_OK; j++)
                if (SUCCEEDED(o->GetDesc(&desc)) && desc.Monitor == wanted) { o.As(&output); break; }
            if (output) break;
        }
        if (!output) return Fail(L"Finding the screen", E_FAIL, now);
        if (desc.Rotation > DXGI_MODE_ROTATION_IDENTITY) return Fail(L"Rotated screen", E_NOTIMPL, now + 30);
        area = desc.DesktopCoordinates;
        UINT w = area.right - area.left, h = area.bottom - area.top;
        if (FAILED(hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)))
            return Fail(L"Direct3D", hr, now);
        ComPtr<ID3DBlob> code, errors;
        if (FAILED(hr = D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &code, &errors)) ||
            FAILED(hr = device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vs))) return Fail(L"Vertex shader", hr, now);
        if (FAILED(hr = D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, code.ReleaseAndGetAddressOf(), errors.ReleaseAndGetAddressOf())) ||
            FAILED(hr = device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &ps))) return Fail(L"Pixel shader", hr, now);
        D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        D3D11_TEXTURE2D_DESC td{w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE};
        if (FAILED(hr = device->CreateBuffer(&bd, nullptr, &constants)) || FAILED(hr = device->CreateSamplerState(&sd, &sampler)) ||
            FAILED(hr = device->CreateTexture2D(&td, nullptr, &picture)) || FAILED(hr = device->CreateShaderResourceView(picture.Get(), nullptr, &view)))
            return Fail(L"Buffers", hr, now);

        // Layered + transparent lets every click through to what is below
        window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                 L"FrostPointer", L"", WS_POPUP, area.left, area.top, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) return Fail(L"Window", HRESULT_FROM_WIN32(GetLastError()), now);
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        // Without this the picture would contain itself, so there is no effect without it
        if (!SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE)) return Fail(L"Leaving the window out of the picture", HRESULT_FROM_WIN32(GetLastError()), now + 60);
        SetPropW(window, L"NonRudeHWND", (HANDLE)1);  // not a full screen app for the taskbar
        BOOL off = TRUE;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off);

        ComPtr<IDXGIDevice1> dxgi;
        ComPtr<IDXGIFactory2> factory2;
        device.As(&dxgi);
        dxgi->SetMaximumFrameLatency(1);
        adapter->GetParent(IID_PPV_ARGS(&factory2));
        DXGI_SWAP_CHAIN_DESC1 cd{w, h, DXGI_FORMAT_B8G8R8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_ALPHA_MODE_PREMULTIPLIED, 0};
        ComPtr<ID3D11Texture2D> back;
        if (FAILED(hr = factory2->CreateSwapChainForComposition(device.Get(), &cd, nullptr, &chain)) || FAILED(hr = chain->GetBuffer(0, IID_PPV_ARGS(&back))) ||
            FAILED(hr = device->CreateRenderTargetView(back.Get(), nullptr, &target)) || FAILED(hr = DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&comp))) ||
            FAILED(hr = comp->CreateTargetForHwnd(window, TRUE, &compTarget)) || FAILED(hr = comp->CreateVisual(&visual)) ||
            FAILED(hr = visual->SetContent(chain.Get())) || FAILED(hr = compTarget->SetRoot(visual.Get())) || FAILED(hr = comp->Commit()))
            return Fail(L"Composition", hr, now);
        monitor = wanted;
        return true;
    }

    // Takes the newest picture of the desktop, if there is one
    HRESULT Fetch(UINT wait) {
        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> resource;
        HRESULT hr = copy->AcquireNextFrame(wait, &info, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return S_FALSE;
        if (FAILED(hr)) return hr;
        bool fresh = info.LastPresentTime.QuadPart != 0 || !havePicture;
        ComPtr<ID3D11Texture2D> texture;
        if (fresh && SUCCEEDED(resource.As(&texture))) {
            context->CopyResource(picture.Get(), texture.Get());
            havePicture = true;
        }
        copy->ReleaseFrame();
        return fresh ? S_OK : S_FALSE;
    }

   public:
    bool visible = false, havePicture = false;

    void Close() {
        if (window) DestroyWindow(window);
        window = nullptr;
        monitor = nullptr;
        visible = havePicture = false;
        copy.Reset(); output.Reset(); compTarget.Reset(); visual.Reset(); comp.Reset(); target.Reset(); chain.Reset();
        view.Reset(); picture.Reset(); vs.Reset(); ps.Reset(); constants.Reset(); sampler.Reset(); context.Reset(); device.Reset();
    }

    // Stops reading the desktop, keeps the rest
    void Pause() {
        copy.Reset();
        havePicture = false;
    }

    bool Reading() const { return copy != nullptr; }

    bool Ready(HMONITOR wanted, double now) {
        if (now < retryAt) return false;
        if (monitor != wanted && !Open(wanted, now)) return false;
        if (!copy) {
            HRESULT hr = output->DuplicateOutput(device.Get(), &copy);
            if (FAILED(hr)) return Fail(L"Reading the desktop", hr, now);
            DXGI_OUTDUPL_DESC desc;
            copy->GetDesc(&desc);
            if (desc.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) return Fail(L"Desktop format", E_NOTIMPL, now + 30);
        }
        return true;
    }

    // One frame; waits for the screen's refresh. False: stop the effect
    bool Draw(POINT mouse, float press, bool still, double now, HWND blur) {
        HRESULT hr = Fetch(!havePicture ? 60 : still ? 15 : 0);
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            copy.Reset();
            if (SUCCEEDED(hr = output->DuplicateOutput(device.Get(), &copy))) hr = Fetch(60);
        }
        if (FAILED(hr)) return Fail(L"Picture of the desktop", hr, now);
        if (!havePicture) return false;
        if (hr == S_FALSE && still && visible) return true;
        float w = (float)(area.right - area.left), h = (float)(area.bottom - area.top);
        Constants c{{(float)(mouse.x - area.left) + .5f, (float)(mouse.y - area.top) + .5f}, {w, h}, press, g_settings.dent, g_settings.dentSize, 0};
        context->UpdateSubresource(constants.Get(), 0, nullptr, &c, 0, 0);
        D3D11_VIEWPORT vp{0, 0, w, h, 0, 1};
        context->RSSetViewports(1, &vp);
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(ps.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->PSSetShaderResources(0, 1, view.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        context->Draw(3, 0);
        if (FAILED(hr = chain->Present(1, 0))) return Fail(L"Present", hr, now);
        // stay above menus and tooltips that opened meanwhile: the picture shows them too. Only the blur lies higher, and the
        // panels of Windows, which nothing can be put above (trying that with every picture costs more than drawing it)
        bool raise = !visible;
        for (HWND above = window; !raise && (above = GetWindow(above, GW_HWNDPREV));) raise = above != blur && IsWindowVisible(above) && !IsSystemPanel(above);
        if (raise) {
            constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, flags | SWP_SHOWWINDOW);
            if (blur) SetWindowPos(blur, HWND_TOPMOST, 0, 0, 0, 0, flags);
            visible = true;
        }
        return true;
    }

    void Hide() {
        if (window && visible) ShowWindow(window, SW_HIDE);
        visible = false;
    }
};

// The Start menu, notifications and similar panels always lie above ordinary windows
static bool IsSystemPanel(HWND window) {
    using GetWindowBand_t = BOOL(WINAPI*)(HWND, DWORD*);
    static auto get = (GetWindowBand_t)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowBand");
    DWORD band = 0;
    return window && get && get(window, &band) && band > 2;
}

static bool IsFullscreen(HWND window, HMONITOR monitor) {
    QUERY_USER_NOTIFICATION_STATE state;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN) return true;
    WCHAR name[64] = L"";
    MONITORINFO mi{sizeof mi};
    RECT r;
    if (!window || !GetClassNameW(window, name, 64) || !wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW") || !GetWindowRect(window, &r) || !GetMonitorInfoW(monitor, &mi)) return false;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom &&
           (GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) != WS_CAPTION;
}
