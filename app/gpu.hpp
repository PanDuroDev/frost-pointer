#pragma once
// The way to the graphics card. Everything that draws shares one, and it goes when nobody draws any more

struct Gpu {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    std::recursive_mutex lock;  // for everything that is done with the context

    // The one that is there, or a new one. `adapter`: it has to be this one
    static std::shared_ptr<Gpu> For(IDXGIAdapter* adapter) {
        static std::mutex one;
        static std::weak_ptr<Gpu> shared;
        std::lock_guard hold(one);
        auto now = shared.lock();
        if (now && FAILED(now->device->GetDeviceRemovedReason())) now.reset();
        if (now && adapter) {
            DXGI_ADAPTER_DESC a{}, b{};
            ComPtr<IDXGIDevice> dxgi;
            ComPtr<IDXGIAdapter> has;
            now->device.As(&dxgi);
            if (FAILED(dxgi->GetAdapter(&has)) || FAILED(has->GetDesc(&a)) || FAILED(adapter->GetDesc(&b)) || memcmp(&a.AdapterLuid, &b.AdapterLuid, sizeof a.AdapterLuid)) now.reset();
        }
        if (now) return now;
        now = std::make_shared<Gpu>();
        constexpr UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;  // there is too little to draw for threads of its own
        HRESULT hr = D3D11CreateDevice(adapter, adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &now->device, nullptr, &now->context);
        // without a usable graphics card Windows calculates it itself
        if (FAILED(hr) && !adapter) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &now->device, nullptr, &now->context);
        if (FAILED(hr)) return nullptr;
        ComPtr<ID3D11Multithread> many;
        if (SUCCEEDED(now->context.As(&many))) many->SetMultithreadProtected(TRUE);  // composition uses it from a thread of its own
        ComPtr<IDXGIDevice1> queue;
        if (SUCCEEDED(now->device.As(&queue))) queue->SetMaximumFrameLatency(1);
        shared = now;
        return now;
    }
    static std::shared_ptr<Gpu> Any() { return For(nullptr); }
};
