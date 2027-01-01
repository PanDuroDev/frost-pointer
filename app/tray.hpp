#pragma once
// The icon next to the clock

#define FP_TRAY (WM_APP + 1)

static void Tray(DWORD what) {
    NOTIFYICONDATAW d{};
    d.cbSize = sizeof d;
    d.hWnd = g_host;
    d.uID = 1;
    d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    d.uCallbackMessage = FP_TRAY;
    d.hIcon = g_icon ? g_icon : LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(d.szTip, L"Frost Pointer");
    Shell_NotifyIconW(what, &d);
}

// The settings are a window of their own; this is only the short way
static void ShowTrayMenu(HWND window) {
    bool ar = UseArabic();
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, ar ? L"الإعدادات" : L"Settings");
    AppendMenuW(menu, MF_STRING | (g_paused ? MF_CHECKED : 0), 3, ar ? L"إيقاف التأثيرات مؤقتًا" : L"Pause effects");
    SetMenuDefaultItem(menu, 1, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 2, ar ? L"إغلاق Frost Pointer" : L"Close Frost Pointer");
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(window);
    int got = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | (ar ? TPM_LAYOUTRTL : 0), at.x, at.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (got == 1) OpenPanel();
    else if (got == 3) PauseEffects();
    else if (got == 2) Quit();
}
