#pragma once
// The icon next to the clock, and the settings in its menu

#define FP_TRAY (WM_APP + 1)
static HWND g_host;
static HICON g_icon;

struct Choice { PCWSTR ar, en; int value; };
struct Option { PCWSTR key, ar, en; int standard; std::vector<Choice> choices; };  // no choices: on or off

static const std::vector<Option>& Options() {
    static const std::vector<Option> all = {
        {L"editArea", L"تحرير لقطة المنطقة داخل التطبيق", L"Edit area captures in Frost", 0, {}},
        {L"editPicture", L"تحرير لقطة النافذة أو الشاشة قبل الحفظ", L"Edit window or screen capture before saving", 0, {}},
        {L"rgb", L"نسخ اللون بصيغة RGB", L"Copy colors as RGB", 0, {}},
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

static std::wstring KeyLabel(int key, bool ar) {
    if (!key) return ar ? L"إيقاف" : L"Off";
    if (key == VK_XBUTTON1) return ar ? L"زر الماوس الجانبي الأول" : L"Mouse back";
    if (key == VK_XBUTTON2) return ar ? L"زر الماوس الجانبي الثاني" : L"Mouse forward";
    return std::wstring(L"Ctrl + Alt + ") + (WCHAR)key;
}

static BOOL CALLBACK CollectApps(HWND w, LPARAM lp) {
    if (!IsWindowVisible(w) || !GetWindowTextLengthW(w) || (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!pid || pid == GetCurrentProcessId()) return TRUE;
    auto& apps = *(std::vector<std::wstring>*)lp;
    auto path = PathOf(pid);
    if (!path.empty() && std::find(apps.begin(), apps.end(), path) == apps.end()) apps.push_back(path);
    return TRUE;
}

static void ShowTrayMenu(HWND window) {
    enum { mClose = 1, mStart = 2, mFirst = 100 };
    bool ar = UseArabic();
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (g_paused ? MF_CHECKED : 0), 3, ar ? L"إيقاف التأثيرات مؤقتًا" : L"Pause effects");
    HMENU exceptions = CreatePopupMenu();
    std::vector<std::wstring> apps;
    EnumWindows(CollectApps, (LPARAM)&apps);
    std::sort(apps.begin(), apps.end());
    for (size_t i = 0; i < apps.size() && i < 30000; i++) {
        HMENU sub = CreatePopupMenu();
        int flags = Exceptions(apps[i]);
        AppendMenuW(sub, MF_STRING | (flags & kNoEffects ? MF_CHECKED : 0), 4000 + i * 2, ar ? L"تعطيل التأثيرات" : L"Disable effects");
        AppendMenuW(sub, MF_STRING | (flags & kNoKeys ? MF_CHECKED : 0), 4001 + i * 2, ar ? L"تعطيل الاختصارات والقائمة" : L"Disable shortcuts and ring");
        AppendMenuW(exceptions, MF_POPUP, (UINT_PTR)sub, PathFindFileNameW(apps[i].c_str()));
    }
    AppendMenuW(menu, MF_POPUP | (apps.empty() ? MF_GRAYED : 0), (UINT_PTR)exceptions, ar ? L"استثناءات التطبيقات" : L"App exceptions");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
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
    HMENU keys = CreatePopupMenu(), visible = CreatePopupMenu();
    PCWSTR layouts[] = {ar ? L"النصف الأيسر" : L"Left half", ar ? L"النصف الأيمن" : L"Right half", ar ? L"توسيط النافذة" : L"Center window"};
    int hidden = Setting(L"hidden", 0);
    for (int i = 0; i < kTools; i++) {
        PCWSTR name = i < aCount ? Say().action[i] : layouts[i - aCount];
        if (i < aCount) AppendMenuW(visible, MF_STRING | (hidden & (1 << i) ? 0 : MF_CHECKED), 300 + i, name);
        HMENU sub = CreatePopupMenu();
        for (int k = 0; k <= 'Z'; k++) {
            if (!ValidKey(k)) continue;
            int owner = BoundTool(k);
            UINT flags = k == bindings[i] ? MF_CHECKED : owner >= 0 ? MF_GRAYED : MF_STRING;
            AppendMenuW(sub, flags, 1000 + i * 100 + k, KeyLabel(k, ar).c_str());
        }
        std::wstring label = name;
        if (bindings[i]) label += L"\t" + KeyLabel(bindings[i], ar);
        AppendMenuW(keys, MF_POPUP, (UINT_PTR)sub, label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)keys, ar ? L"اختصارات الأدوات" : L"Tool shortcuts");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)visible, ar ? L"أدوات القائمة الدائرية" : L"Show in ring");
    bool starts = StartsWithWindows();
    AppendMenuW(menu, MF_STRING | (starts ? MF_CHECKED : 0), mStart, ar ? L"يشتغل مع ويندوز" : L"Start with Windows");
    AppendMenuW(menu, MF_STRING, mClose, ar ? L"إغلاق Frost Pointer" : L"Close Frost Pointer");
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(window);
    int got = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | (ar ? TPM_LAYOUTRTL : 0), at.x, at.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (got == 3) PauseEffects();
    else if (got >= 4000 && (size_t)(got - 4000) / 2 < apps.size()) {
        auto& path = apps[(got - 4000) / 2];
        int flags = Exceptions(path) ^ (got % 2 ? kNoKeys : kNoEffects);
        if (!WritePrivateProfileStringW(L"apps", AppKey(path).c_str(), flags ? std::to_wstring(flags).c_str() : nullptr, SettingsFile().c_str()))
            MessageBoxW(window, Say().failed, L"Frost Pointer", MB_ICONWARNING);
        UpdateApp();
    }
    else if (got >= 1000) {
        if (!Bind(window, (got - 1000) / 100, got % 100, true))
            MessageBoxW(window, ar ? L"تعذّر تعيين الاختصار" : L"Could not assign shortcut", L"Frost Pointer", MB_ICONWARNING);
        WatchClicks();
    }
    else if (got >= 300 && got < 300 + aCount) SaveSetting(L"hidden", hidden ^ (1 << (got - 300)));
    else if (got == mClose) Quit();
    else if (got == mStart) StartWithWindows(!starts);
    else if (got >= mFirst && got < mFirst + (int)picks.size()) SaveSetting(picks[got - mFirst].first, picks[got - mFirst].second);
}
