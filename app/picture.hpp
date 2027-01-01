#pragma once
// A drag marks part of the original picture. Nothing reaches disk or the clipboard until Save.
struct PictureEditor {
    std::vector<DWORD>& pixels;
    int& w;
    int& h;
    std::vector<DWORD> previous;
    int oldW = 0, oldH = 0;
    POINT from{}, to{};
    bool dragging = false, saved = false;
    enum { crop = 1, cover, undo, save };

    RECT Selection() const {
        return {std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y)};
    }

    void Change(int command, RECT r) {
        RECT bounds{0, 0, w, h};
        IntersectRect(&r, &r, &bounds);
        if (command == undo && !previous.empty()) {
            pixels = std::move(previous);
            w = oldW, h = oldH;
        } else if ((command == crop || command == cover) && !IsRectEmpty(&r)) {
            oldW = w, oldH = h;
            previous = pixels;
            if (command == crop) {
                w = r.right - r.left, h = r.bottom - r.top;
                pixels.resize((size_t)w * h);
                for (int i = 0; i < h; i++)
                    std::copy_n(previous.data() + (r.top + i) * oldW + r.left, w, pixels.data() + i * w);
            } else {
                for (int y = r.top; y < r.bottom; y++)
                    std::fill_n(pixels.data() + y * w + r.left, r.right - r.left, 0xFF000000u);
            }
        }
        from = to = {};
    }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        auto* p = (PictureEditor*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (!p) return DefWindowProcW(window, message, wp, lp);
        RECT client{};
        GetClientRect(window, &client);
        double scale = std::min((double)client.right / p->w, (double)client.bottom / p->h);
        int x = std::max(1, (int)(p->w * scale)), y = std::max(1, (int)(p->h * scale));
        POINT at{std::clamp(GET_X_LPARAM(lp), 0, x), std::clamp(GET_Y_LPARAM(lp), 0, y)};
        switch (message) {
            case WM_LBUTTONDOWN:
                SetCapture(window);
                p->dragging = true;
                p->from = p->to = at;
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_MOUSEMOVE:
            case WM_LBUTTONUP:
                if (p->dragging) {
                    p->to = at;
                    if (message == WM_LBUTTONUP) ReleaseCapture();
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            case WM_CAPTURECHANGED: p->dragging = false; return 0;
            case WM_SIZE: p->from = p->to = {}; return 0;
            case WM_COMMAND: {
                if (LOWORD(wp) == save) { p->saved = true; DestroyWindow(window); return 0; }
                RECT r = p->Selection();
                p->Change(LOWORD(wp), {MulDiv(r.left, p->w, x), MulDiv(r.top, p->h, y),
                                      MulDiv(r.right, p->w, x), MulDiv(r.bottom, p->h, y)});
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) DestroyWindow(window);
                if (wp == VK_RETURN) SendMessageW(window, WM_COMMAND, save, 0);
                return 0;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(window, &ps);
                FillRect(dc, &client, (HBRUSH)GetStockObject(BLACK_BRUSH));
                BITMAPINFO bi{};
                bi.bmiHeader = {sizeof(BITMAPINFOHEADER), p->w, -p->h, 1, 32, BI_RGB};
                StretchDIBits(dc, 0, 0, x, y, 0, 0, p->w, p->h, p->pixels.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
                RECT r = p->Selection();
                if (!IsRectEmpty(&r)) DrawFocusRect(dc, &r);
                EndPaint(window, &ps);
                return 0;
            }
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    bool Run(HMONITOR monitor) {
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(monitor, &mi)) return false;
        WNDCLASSW c{};
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpfnWndProc = Proc;
        c.lpszClassName = L"FrostPointerPicture";
        c.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        RegisterClassW(&c);
        bool ar = UseArabic();
        HMENU bar = CreateMenu();
        AppendMenuW(bar, MF_STRING, crop, ar ? L"قص" : L"Crop");
        AppendMenuW(bar, MF_STRING, cover, ar ? L"تعتيم" : L"Black out");
        AppendMenuW(bar, MF_STRING, undo, ar ? L"تراجع" : L"Undo");
        AppendMenuW(bar, MF_STRING, save, ar ? L"حفظ ونسخ" : L"Save and copy");
        RECT r = mi.rcWork;
        int wide = (r.right - r.left) * 4 / 5, high = (r.bottom - r.top) * 4 / 5;
        HWND window = CreateWindowExW(0, c.lpszClassName, ar ? L"اسحب للتحديد" : L"Drag to select", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            r.left + wide / 8, r.top + high / 8, wide, high, nullptr, bar, c.hInstance, this);
        if (!window) { DestroyMenu(bar); return false; }
        SetForegroundWindow(window);
        while (!g_quit && IsWindow(window)) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        if (IsWindow(window)) DestroyWindow(window);
        return saved;
    }
};
