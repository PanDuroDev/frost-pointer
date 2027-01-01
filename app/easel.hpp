#pragma once
// Shared by the small windows: a picture to draw on, and the way to the front

struct Easel {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> write;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1DeviceContext5> dc;
    ComPtr<ID2D1SolidColorBrush> brush;
    int w = 0, h = 0;

    bool Begin(int width, int height) {
        ComPtr<ID2D1RenderTarget> rt;
        if (!dc || w != width || h != height) {
            brush.Reset(), dc.Reset(), bitmap.Reset();
            w = width, h = height;
            if (w <= 0 || h <= 0 || (!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) || (!d2d && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d.GetAddressOf()))) ||
                (!write && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)write.GetAddressOf()))) || FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &bitmap)) ||
                FAILED(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(), &rt)) || FAILED(rt.As(&dc)) || FAILED(dc->CreateSolidColorBrush(D2D1::ColorF(0), &brush))) { dc.Reset(); return false; }
            dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        }
        dc->BeginDraw();
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
        return true;
    }

    bool End(void* bits) {
        if (FAILED(dc->EndDraw())) { dc.Reset(); return false; }
        return SUCCEEDED(bitmap->CopyPixels(nullptr, w * 4, (UINT)(w * h * 4), (BYTE*)bits));
    }

    ID2D1SolidColorBrush* Ink(UINT32 rgb, float alpha = 1) {
        brush->SetColor(D2D1::ColorF(rgb, alpha));
        return brush.Get();
    }

    void Box(float l, float t, float r, float b, float round, UINT32 rgb, float line = 0) {
        D2D1_ROUNDED_RECT box{{l, t, r, b}, round, round};
        if (line) dc->DrawRoundedRectangle(box, Ink(rgb), line);
        else dc->FillRoundedRectangle(box, Ink(rgb));
    }

    void Text(const std::wstring& text, D2D1_RECT_F in, float size, UINT32 rgb, bool bold, int align, bool rtl, float alpha = 1) {  // align 0 start, 1 middle
        ComPtr<IDWriteTextFormat> font;
        if (FAILED(write->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &font))) return;
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        font->SetTextAlignment(align ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
        if (rtl) font->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
        dc->DrawText(text.c_str(), (UINT32)text.size(), font.Get(), in, Ink(rgb, alpha), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};

// Windows gives the front only to the program that got the last input, so this one gives itself an empty one
static void ToFront(HWND window) {
    INPUT nothing{};
    nothing.type = INPUT_MOUSE;
    SendInput(1, &nothing, sizeof nothing);
    AllowSetForegroundWindow(ASFW_ANY);
    if (window) SetForegroundWindow(window);
}
