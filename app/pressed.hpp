#pragma once
// The screen that sinks in where it is pressed. Only the hollow itself is drawn, not the whole screen, and what is taken from
// the desktop is only what has changed there

// Lets the glass of this program stay visible: Windows leaves it out of the picture of the desktop, so it has to lie above it
static BOOL CALLBACK GlassOnTop(HWND w, LPARAM) {
    DWORD pid = 0, out = 0;
    if (IsWindowVisible(w) && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId() && GetWindowDisplayAffinity(w, &out) && out && !GetPropW(w, L"FrostHollow") && w != g_panelGlass)
        SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    return TRUE;
}

// Windows of other programs that are left out of pictures would vanish below the hollow. Where there is one, nothing sinks in
static BOOL CALLBACK FindSecret(HWND w, LPARAM p) {
    auto& where = *(RECT*)p;
    DWORD pid = 0, out = 0, cloaked = 0;
    RECT r, both;
    if (!IsWindowVisible(w) || !GetWindowDisplayAffinity(w, &out) || !out || !GetWindowThreadProcessId(w, &pid) || pid == GetCurrentProcessId()) return TRUE;
    if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked) return TRUE;
    if (!GetWindowRect(w, &r) || !IntersectRect(&both, &r, &where)) return TRUE;
    SetRectEmpty(&where);
    return FALSE;
}

static bool IsSystemPanel(HWND window);

class Screen {
    struct Constants { float mouse[2], size[2], press, dent, radius, unused, shift[2], unused2[2]; };
    HWND window = nullptr;
    HMONITOR monitor = nullptr;
    RECT area{};
    std::shared_ptr<Gpu> gpu;
    ComPtr<IDXGIOutput1> output;
    ComPtr<IDXGIOutputDuplication> copy;
    ComPtr<ID3D11Texture2D> picture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<IDCompositionDevice> comp;
    ComPtr<IDCompositionTarget> compTarget;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionSurface> surface, large;  // the hollow alone, and the whole screen: only there once something has moved
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    std::vector<BYTE> changes;
    double retryAt = 0;
    int side = 0;
    POINT drawnAt{};
    float drawnPress = -1;
    RECT box{}, moving{};  // where the hollow is, and a window that is being moved there; both on this screen
    struct { HWND window; RECT is, was; double at; } followed[3]{};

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
        if (!(gpu = Gpu::For(adapter.Get()))) return Fail(L"Direct3D", E_FAIL, now);
        auto* device = gpu->device.Get();
        D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        D3D11_TEXTURE2D_DESC td{w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE};
        if (FAILED(hr = device->CreateVertexShader(kPressedVs, sizeof kPressedVs, nullptr, &vs)) || FAILED(hr = device->CreatePixelShader(kPressedPs, sizeof kPressedPs, nullptr, &ps)) ||
            FAILED(hr = device->CreateBuffer(&bd, nullptr, &constants)) || FAILED(hr = device->CreateSamplerState(&sd, &sampler)) ||
            FAILED(hr = device->CreateTexture2D(&td, nullptr, &picture)) || FAILED(hr = device->CreateShaderResourceView(picture.Get(), nullptr, &view)))
            return Fail(L"Buffers", hr, now);

        // Layered + transparent lets every click through to what is below
        window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                 L"FrostPointer", L"", WS_POPUP, area.left, area.top, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) return Fail(L"Window", HRESULT_FROM_WIN32(GetLastError()), now);
        SetPropW(window, L"FrostHollow", (HANDLE)1);
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        // Without this the picture would contain itself, so there is no effect without it
        if (!SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE)) return Fail(L"Leaving the window out of the picture", HRESULT_FROM_WIN32(GetLastError()), now + 60);
        SetPropW(window, L"NonRudeHWND", (HANDLE)1);  // not a full screen app for the taskbar
        BOOL off = TRUE;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off);

        // as large as the hollow reaches
        side = ((int)ceilf(g_settings.dentSize * 2.8f) + 2) * 2;
        ComPtr<IDXGIDevice> dxgi;
        gpu->device.As(&dxgi);
        if (FAILED(hr = DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&comp))) || FAILED(hr = comp->CreateSurface(side, side, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &surface)) ||
            FAILED(hr = comp->CreateTargetForHwnd(window, TRUE, &compTarget)) || FAILED(hr = comp->CreateVisual(&visual)) ||
            FAILED(hr = visual->SetContent(surface.Get())) || FAILED(hr = compTarget->SetRoot(visual.Get())))
            return Fail(L"Composition", hr, now);
        monitor = wanted;
        return true;
    }

    // All of the desktop at once. The first picture of a duplication is usually black: Windows only fills in what changes from then
    // on. So the whole is taken the old way, which shows it as it is, and after that only the changes
    bool TakeAll() {
        int w = area.right - area.left, h = area.bottom - area.top;
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        void* bits = nullptr;
        HDC all = GetDC(nullptr), dc = CreateCompatibleDC(all);
        HBITMAP map = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ was = map ? SelectObject(dc, map) : nullptr;
        bool got = map && BitBlt(dc, 0, 0, w, h, all, area.left, area.top, SRCCOPY);
        GdiFlush();
        if (got) {
            std::lock_guard hold(gpu->lock);
            gpu->context->UpdateSubresource(picture.Get(), 0, nullptr, bits, w * 4, 0);
        }
        if (was) SelectObject(dc, was);
        if (map) DeleteObject(map);
        DeleteDC(dc), ReleaseDC(nullptr, all);
        return got;
    }

    // Brings the picture of the desktop up to date. S_FALSE: nothing has changed
    HRESULT Fetch(UINT wait) {
        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> resource;
        HRESULT hr = copy->AcquireNextFrame(wait, &info, &resource);
        if (!havePicture) {
            // from here on the changes are counted
            if (SUCCEEDED(hr)) copy->ReleaseFrame();
            else if (hr != DXGI_ERROR_WAIT_TIMEOUT) return hr;
            havePicture = TakeAll();
            return havePicture ? S_OK : E_FAIL;
        }
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return S_FALSE;
        if (FAILED(hr)) return hr;
        bool fresh = info.LastPresentTime.QuadPart != 0, whole = false;
        ComPtr<ID3D11Texture2D> texture;
        if (fresh && SUCCEEDED(resource.As(&texture))) {
            UINT got = 0, moved = 0;
            bool parts = info.TotalMetadataBufferSize;
            if (parts) {
                changes.resize(std::max<size_t>(changes.size(), info.TotalMetadataBufferSize));
                parts = SUCCEEDED(copy->GetFrameMoveRects((UINT)changes.size(), (DXGI_OUTDUPL_MOVE_RECT*)changes.data(), &moved));
            }
            std::lock_guard hold(gpu->lock);
            auto take = [&](const RECT& r) {
                D3D11_BOX box{(UINT)r.left, (UINT)r.top, 0, (UINT)r.right, (UINT)r.bottom, 1};
                gpu->context->CopySubresourceRegion(picture.Get(), 0, r.left, r.top, 0, texture.Get(), 0, &box);
            };
            if (parts) {
                // what was moved lies in the new picture at its new place already
                for (UINT i = 0; i < moved / sizeof(DXGI_OUTDUPL_MOVE_RECT); i++) take(((DXGI_OUTDUPL_MOVE_RECT*)changes.data())[i].DestinationRect);
                parts = SUCCEEDED(copy->GetFrameDirtyRects((UINT)changes.size(), (RECT*)changes.data(), &got));
                for (UINT i = 0; parts && i < got / sizeof(RECT); i++) take(((RECT*)changes.data())[i]);
            }
            whole = !parts;
        }
        copy->ReleaseFrame();
        if (whole && !TakeAll()) return E_FAIL;
        return fresh ? S_OK : S_FALSE;
    }

    // The picture of the desktop is a moment old. A window that is being moved and lies only partly in the hollow would look cut
    // through, so all of it is drawn
    void Follow(POINT mouse, double now) {
        SetRectEmpty(&moving);
        HWND below = GetAncestor(WindowFromPoint(mouse), GA_ROOT), all[] = {GetForegroundWindow(), below, below ? GetWindow(below, GW_OWNER) : nullptr};
        for (int i = 0; i < 3; i++) {
            auto& f = followed[i];
            RECT r{}, both;
            if (!all[i] || !GetWindowRect(all[i], &r)) { f = {}; continue; }
            if (f.window != all[i]) f = {all[i], r, r, -10};
            if (!EqualRect(&r, &f.is)) f.was = f.is, f.is = r, f.at = now;
            if (now - f.at > .1) continue;
            UnionRect(&r, &f.is, &f.was);
            InflateRect(&r, 32, 32);  // its shadow
            OffsetRect(&r, -area.left, -area.top);
            if (IntersectRect(&both, &r, &box)) UnionRect(&moving, &moving, &r);
        }
    }

    HRESULT Paint(POINT mouse, float press) {
        std::lock_guard hold(gpu->lock);
        auto* context = gpu->context.Get();
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> target;
        RECT part = box, whole{0, 0, area.right - area.left, area.bottom - area.top};
        bool wide = !IsRectEmpty(&moving), first = wide && !large;
        HRESULT hr = S_OK;
        if (wide) {
            UnionRect(&part, &part, &moving), IntersectRect(&part, &part, &whole);
            if (first && FAILED(hr = comp->CreateSurface(whole.right, whole.bottom, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, &large))) return hr;
        }
        // the first time all of it has to be drawn
        RECT drawn = first ? whole : part;
        POINT offset{}, corner{drawn.left, drawn.top};
        int width = drawn.right - drawn.left, height = drawn.bottom - drawn.top;
        auto* into = wide ? large.Get() : surface.Get();
        if (FAILED(hr = into->BeginDraw(wide ? &drawn : nullptr, IID_PPV_ARGS(&texture), &offset))) return hr;
        D3D11_RENDER_TARGET_VIEW_DESC rd{DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_RTV_DIMENSION_TEXTURE2D};
        if (SUCCEEDED(hr = gpu->device->CreateRenderTargetView(texture.Get(), &rd, &target))) {
            float w = (float)(area.right - area.left), h = (float)(area.bottom - area.top);
            Constants c{{(float)(mouse.x - area.left) + .5f, (float)(mouse.y - area.top) + .5f}, {w, h}, press, g_settings.dent, g_settings.dentSize, 0, {(float)(corner.x - offset.x), (float)(corner.y - offset.y)}, {}};
            context->UpdateSubresource(constants.Get(), 0, nullptr, &c, 0, 0);
            D3D11_VIEWPORT vp{(float)offset.x, (float)offset.y, (float)width, (float)height, 0, 1};
            ID3D11ShaderResourceView* none = nullptr;
            context->RSSetViewports(1, &vp);
            context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(vs.Get(), nullptr, 0);
            context->PSSetShader(ps.Get(), nullptr, 0);
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetShaderResources(0, 1, view.GetAddressOf());
            context->PSSetSamplers(0, 1, sampler.GetAddressOf());
            context->Draw(3, 0);
            context->PSSetShaderResources(0, 1, &none);
            context->OMSetRenderTargets(0, nullptr, nullptr);
        }
        HRESULT ended = into->EndDraw();
        if (FAILED(hr) || FAILED(hr = ended)) return hr;
        // the place and the picture change together
        visual->SetContent(into);
        visual->SetOffsetX(wide ? 0.f : (float)box.left), visual->SetOffsetY(wide ? 0.f : (float)box.top);
        D2D_RECT_F seen = wide ? D2D_RECT_F{(float)part.left, (float)part.top, (float)part.right, (float)part.bottom} : D2D_RECT_F{0, 0, (float)side, (float)side};
        visual->SetClip(seen);
        return comp->Commit();
    }

   public:
    bool visible = false, havePicture = false;

    void Close() {
        if (window) DestroyWindow(window);
        window = nullptr;
        monitor = nullptr;
        visible = havePicture = false;
        drawnPress = -1;
        copy.Reset(); output.Reset(); surface.Reset(); large.Reset(); compTarget.Reset(); visual.Reset(); comp.Reset();
        view.Reset(); picture.Reset(); vs.Reset(); ps.Reset(); constants.Reset(); sampler.Reset(); gpu.reset();
    }

    // Stops reading the desktop, keeps the rest
    void Pause() {
        copy.Reset();
        large.Reset();
        havePicture = false;
    }

    bool Reading() const { return copy != nullptr; }
    bool Opened() const { return window != nullptr; }

    bool Ready(HMONITOR wanted, double now) {
        if (now < retryAt) return false;
        if (monitor != wanted && !Open(wanted, now)) return false;
        if (!copy) {
            HRESULT hr = output->DuplicateOutput(gpu->device.Get(), &copy);
            if (FAILED(hr)) return Fail(L"Reading the desktop", hr, now);
            DXGI_OUTDUPL_DESC desc;
            copy->GetDesc(&desc);
            if (desc.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) return Fail(L"Desktop format", E_NOTIMPL, now + 30);
        }
        return true;
    }

    // Whether pressing here would hide a window that is left out of pictures
    bool Covers(POINT mouse) const {
        RECT r, both, where{mouse.x - side / 2, mouse.y - side / 2, mouse.x + side / 2, mouse.y + side / 2};
        HWND w = g_panel;
        return w && !IsIconic(w) && GetWindowRect(w, &r) && IntersectRect(&both, &r, &where);
    }

    bool Hides(POINT mouse) const {
        if (Covers(mouse)) return true;
        RECT where{mouse.x - side / 2, mouse.y - side / 2, mouse.x + side / 2, mouse.y + side / 2};
        EnumWindows(FindSecret, (LPARAM)&where);
        return IsRectEmpty(&where);
    }

    // One picture. 0: stop the effect, 1: drawn, 2: it was still right
    int Draw(POINT mouse, float press, double now, HWND blur) {
        // the settings are left out of the picture and are no window that lies above everything: nothing sinks in there
        if (Covers(mouse)) return 0;
        if (!copy) return 0;  // the screen has changed meanwhile
        box = {mouse.x - area.left - side / 2, mouse.y - area.top - side / 2, mouse.x - area.left + side / 2, mouse.y - area.top + side / 2};
        bool wide = !IsRectEmpty(&moving);
        Follow(mouse, now);
        HRESULT hr = Fetch(0);
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            copy.Reset();
            havePicture = false;
            if (SUCCEEDED(hr = output->DuplicateOutput(gpu->device.Get(), &copy))) hr = Fetch(0);
        }
        if (FAILED(hr)) return Fail(L"Picture of the desktop", hr, now);
        if (!havePicture) return 0;
        bool same = hr == S_FALSE && !wide && visible && mouse.x == drawnAt.x && mouse.y == drawnAt.y && fabsf(press - drawnPress) < .002f;
        if (!same) {
            if (FAILED(hr = Paint(mouse, press))) return Fail(L"Drawing the hollow", hr, now);
            drawnAt = mouse, drawnPress = press;
        }
        // stay above menus and tooltips that opened meanwhile: the picture shows them too. Only the blur and the glass of this
        // program lie higher, and the panels of Windows, which nothing can be put above (trying that with every picture costs
        // more than drawing it)
        bool raise = !visible;
        for (HWND above = window; !raise && (above = GetWindow(above, GW_HWNDPREV));) {
            DWORD pid = 0, out = 0;
            if (above == blur || !IsWindowVisible(above) || IsSystemPanel(above)) continue;
            GetWindowThreadProcessId(above, &pid);
            raise = pid != GetCurrentProcessId() || !GetWindowDisplayAffinity(above, &out) || !out;
        }
        if (raise) {
            // not before its picture is there: else the last one is seen for a moment, or none
            if (!visible) comp->WaitForCommitCompletion();
            constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, flags);
            EnumWindows(GlassOnTop, 0);
            if (!visible) SetWindowPos(window, nullptr, 0, 0, 0, 0, flags | SWP_NOZORDER | SWP_SHOWWINDOW);
            visible = true;
        }
        return same ? 2 : 1;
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
