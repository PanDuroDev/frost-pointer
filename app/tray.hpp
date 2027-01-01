#pragma once
// The icon next to the clock, and the settings in its menu

#define FP_TRAY (WM_APP + 1)
static HWND g_host;
static HICON g_icon;

struct Choice { PCWSTR ar, en; int value; };
struct Option { PCWSTR key, ar, en; int standard; std::vector<Choice> choices; };  // no choices: on or off

static const std::vector<Option>& Options() {
    static const std::vector<Option> all = {
        {L"blur", L"تأثير الحركة", L"Motion blur", 1, {}},
        {L"pushScreen", L"انخفاض الشاشة مع الضغط", L"Press the screen in", 1, {}},
        {L"bothButtons", L"الانخفاض مع الزر الأيمن أيضاً", L"The right button presses it too", 0, {}},
        {L"pressPointer", L"المؤشر يصغر مع الضغط", L"The pointer shrinks when pressed", 1, {}},
        {L"transitions", L"تبديل ناعم بين الأشكال", L"Smooth changes between shapes", 1, {}},
        {L"skipFullscreen", L"بدون تأثيرات في الألعاب وملء الشاشة", L"No effects in full screen apps", 1, {}},
        {L"size", L"حجم المؤشر", L"Pointer size", 100, {{L"75%", L"75%", 75}, {L"100%", L"100%", 100}, {L"125%", L"125%", 125}, {L"150%", L"150%", 150}, {L"200%", L"200%", 200}}},
        {L"blurTime", L"طول أثر الحركة", L"Length of the blur", 40, {{L"قصير", L"Short", 25}, {L"عادي", L"Normal", 40}, {L"طويل", L"Long", 70}}},
        {L"blurStrength", L"قوة أثر الحركة", L"Strength of the blur", 50, {{L"خفيف", L"Light", 25}, {L"عادي", L"Normal", 50}, {L"قوي", L"Strong", 85}}},
        {L"dent", L"عمق الانخفاض", L"Depth of the hollow", 50, {{L"خفيف", L"Light", 25}, {L"عادي", L"Normal", 50}, {L"عميق", L"Deep", 100}}},
        {L"menu", L"فتح القائمة الدائرية", L"The ring opens with", kMenuCtrl,
         {{L"Ctrl + كلك يسار", L"Ctrl + left click", kMenuCtrl}, {L"Ctrl + كلك يمين", L"Ctrl + right click", kMenuCtrl | kMenuRight}, {L"Ctrl + Shift + كلك يسار", L"Ctrl + Shift + left click", kMenuCtrl | kMenuShift},
          {L"Alt + كلك يسار", L"Alt + left click", kMenuAlt}, {L"إيقاف", L"Off", 0}}},
        {L"menuSize", L"حجم القائمة الدائرية", L"Size of the ring", 100, {{L"80%", L"80%", 80}, {L"100%", L"100%", 100}, {L"130%", L"130%", 130}, {L"160%", L"160%", 160}}},
        {L"language", L"اللغة", L"Language", 0, {{L"تلقائي", L"Automatic", 0}, {L"العربية", L"العربية", 1}, {L"English", L"English", 2}}},
    };
    return all;
}

static void SaveSetting(PCWSTR name, int value) {
    WritePrivateProfileStringW(L"frost", name, std::to_wstring(value).c_str(), SettingsFile().c_str());
    LoadSettings();
    g_reload = true;
    SetEvent(g_wake);
}

// Starting with Windows, for this user only
static constexpr WCHAR kRun[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", kRunName[] = L"FrostPointer";

static std::wstring Myself() {
    WCHAR path[1024] = L"";
    DWORD n = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    return n && n < ARRAYSIZE(path) ? path : L"";
}

static bool StartsWithWindows() {
    WCHAR line[1100] = L"";
    DWORD size = sizeof line;
    return !RegGetValueW(HKEY_CURRENT_USER, kRun, kRunName, RRF_RT_REG_SZ, nullptr, line, &size) && !_wcsicmp(line, (L"\"" + Myself() + L"\"").c_str());
}

static void StartWithWindows(bool on) {
    std::wstring line = L"\"" + Myself() + L"\"";
    if (on) RegSetKeyValueW(HKEY_CURRENT_USER, kRun, kRunName, REG_SZ, line.c_str(), (DWORD)((line.size() + 1) * sizeof(WCHAR)));
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, kRunName);
}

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

static void Quit() {
    g_quit = true;
    SetEvent(g_wake);
    if (g_menuWindow) PostMessageW(g_menuWindow, WM_NULL, 0, 0);
}

static void ShowTrayMenu(HWND window) {
    enum { mClose = 1, mStart = 2, mFirst = 100 };
    bool ar = UseArabic();
    HMENU menu = CreatePopupMenu();
    std::vector<std::pair<PCWSTR, int>> picks;
    bool lines = false;
    for (auto& o : Options()) {
        int now = Setting(o.key, o.standard);
        if (o.choices.empty()) {
            AppendMenuW(menu, MF_STRING | (now ? MF_CHECKED : 0), mFirst + picks.size(), ar ? o.ar : o.en);
            picks.push_back({o.key, !now});
            continue;
        }
        if (!lines) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr), lines = true;
        HMENU sub = CreatePopupMenu();
        for (auto& c : o.choices) {
            UINT_PTR id = mFirst + picks.size();
            AppendMenuW(sub, MF_STRING, id, ar ? c.ar : c.en);
            if (c.value == now) CheckMenuRadioItem(sub, (UINT)id, (UINT)id, (UINT)id, MF_BYCOMMAND);
            picks.push_back({o.key, c.value});
        }
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, ar ? o.ar : o.en);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    bool starts = StartsWithWindows();
    AppendMenuW(menu, MF_STRING | (starts ? MF_CHECKED : 0), mStart, ar ? L"يشتغل مع ويندوز" : L"Start with Windows");
    AppendMenuW(menu, MF_STRING, mClose, ar ? L"إغلاق Frost Pointer" : L"Close Frost Pointer");
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(window);
    int got = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | (ar ? TPM_LAYOUTRTL : 0), at.x, at.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (got == mClose) Quit();
    else if (got == mStart) StartWithWindows(!starts);
    else if (got >= mFirst && got < mFirst + (int)picks.size()) SaveSetting(picks[got - mFirst].first, picks[got - mFirst].second);
}
