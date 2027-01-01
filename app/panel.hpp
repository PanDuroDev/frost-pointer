#pragma once
// The settings: a plain page with a side bar and cards, and on it a layer of liquid glass for what is pressed and pulled: buttons, the
// knobs of switches and bars, and the lens in which a choice travels. At rest the glass is still and hides nothing

static constexpr WCHAR kPanelClass[] = L"FrostPointerPanel";
static constexpr WCHAR kHome[] = L"https://github.com/PanDuroDev/frost-pointer";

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

static void Quit() {
    g_quit = true;
    SetEvent(g_wake);
    if (g_menuWindow) PostMessageW(g_menuWindow, WM_NULL, 0, 0);
    if (HWND w = g_panel) PostMessageW(w, WM_CLOSE, 0, 0);
}

static void SaveSetting(PCWSTR name, int value) {
    WritePrivateProfileStringW(L"frost", name, std::to_wstring(value).c_str(), SettingsFile().c_str());
    LoadSettings();
    // only what changes the pointers themselves paints them again
    if (!wcscmp(name, L"size") || !wcscmp(name, L"white")) g_reload = true;
    if (!wcscmp(name, L"dentSize")) g_screenChanged = true;
    g_wishes = true;
    SetEvent(g_wake);
}

static std::wstring KeyLabel(int key, bool ar) {
    if (!key) return ar ? L"إيقاف" : L"Off";
    if (key == VK_XBUTTON1) return ar ? L"الزر الجانبي الأول" : L"Mouse back";
    if (key == VK_XBUTTON2) return ar ? L"الزر الجانبي الثاني" : L"Mouse forward";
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
#include "update.hpp"

// The longest step a motion takes from one picture to the next. The tests shorten it, to see it under way on a slow computer
static double g_longStep = .5;

struct Choice { PCWSTR ar, en; int value; };
enum { kToggle, kSlider, kPick, kList, kTool, kStart, kButton, kTry, kShapes, kBinding, kPause, kApps };
struct Row {
    int kind;
    PCWSTR key, ar, en, arMore = nullptr, enMore = nullptr;
    int standard = 0, lo = 0, hi = 0, step = 1;
    PCWSTR unit = L"";
    std::vector<Choice> choices = {};
    PCWSTR needs = nullptr;  // means something only while this one is on
};
struct Group { PCWSTR ar, en; std::vector<Row> rows; };
struct Page { PCWSTR ar, en; UINT32 color; const char* sign; std::vector<Group> groups; };

static const std::vector<Page>& Pages() {
    static const std::vector<Page> all = {
        {L"المؤشر", L"Pointer", 0x8E8E93, "M7 4 L7 18 L10.6 14.8 L13 20 L15.4 18.9 L13 13.8 L17.8 13.4 Z", {
            {L"الشكل", L"Look", {
                {kShapes, L"shapes", L"", L""},
                {kPick, L"white", L"اللون", L"Color", nullptr, nullptr, 0, 0, 0, 1, L"", {{L"أسود", L"Black", 0}, {L"أبيض", L"White", 1}}},
                {kSlider, L"size", L"الحجم", L"Size", nullptr, nullptr, 100, 50, 250, 5, L"%"}}},
            {L"السلوك", L"Behavior", {
                {kToggle, L"pressPointer", L"يصغر مع الضغط", L"Shrinks when pressed", nullptr, nullptr, 1},
                {kToggle, L"transitions", L"تبديل ناعم بين الأشكال", L"Smooth changes between shapes", nullptr, nullptr, 1}}}}},
        {L"الحركة", L"Motion", 0x0A84FF, "M3.5 8 L11 8 M5.5 12 L13 12 M3.5 16 L11 16 M14.5 6.5 L20.5 12 L14.5 17.5", {
            {L"تأثير الحركة", L"Motion blur", {
                {kToggle, L"blur", L"تأثير الحركة", L"Motion blur", L"المؤشر يترك أثراً ناعماً لما يتحرك بسرعة", L"The pointer leaves a soft streak when it moves fast", 1},
                {kTry, L"try", L"", L""}}},
            {L"ضبط الأثر", L"The streak", {
                {kSlider, L"blurTime", L"الطول", L"Length", nullptr, nullptr, 40, 10, 120, 2, L" ms", {}, L"blur"},
                {kSlider, L"blurStrength", L"الكثافة", L"Density", nullptr, nullptr, 50, 1, 100, 1, L"%", {}, L"blur"},
                {kSlider, L"blurFrom", L"يبدأ من سرعة", L"Starts at a speed of", nullptr, nullptr, 16, 3, 80, 1, L" cm/s", {}, L"blur"}}}}},
        {L"الضغط", L"Press", 0xFF9F0A, "M12 10.2 A1.8 1.8 0 1 0 12 13.8 A1.8 1.8 0 1 0 12 10.2 Z M12 6.6 A5.4 5.4 0 1 0 12 17.4 A5.4 5.4 0 1 0 12 6.6 Z M12 3 A9 9 0 1 0 12 21 A9 9 0 1 0 12 3 Z", {
            {L"الشاشة", L"The screen", {
                {kToggle, L"pushScreen", L"تنخفض مكان الضغط", L"Sinks in where it is pressed", nullptr, nullptr, 1},
                {kSlider, L"dent", L"العمق", L"Depth", nullptr, nullptr, 50, 5, 150, 5, L"%", {}, L"pushScreen"},
                {kSlider, L"dentSize", L"الاتساع", L"Width", nullptr, nullptr, 190, 80, 400, 10, L" px", {}, L"pushScreen"},
                {kToggle, L"bothButtons", L"مع الزر الأيمن أيضاً", L"With the right button too", nullptr, nullptr, 0, 0, 0, 1, L"", {}, L"pushScreen"}}}}},
        {L"القائمة الدائرية", L"Ring", 0xBF5AF2, "M12 3.5 A8.5 8.5 0 0 1 20.5 12 M20 15 A8.5 8.5 0 0 1 9 20 M6 18 A8.5 8.5 0 0 1 9 4 M12 9 A3 3 0 1 0 12 15 A3 3 0 1 0 12 9 Z", {
            {L"تفتح بـ", L"Opens with", {
                {kList, L"menu", L"", L"", nullptr, nullptr, kMenuCtrl, 0, 0, 1, L"", {{L"Ctrl + كلك يسار", L"Ctrl + left click", kMenuCtrl}, {L"Ctrl + كلك يمين", L"Ctrl + right click", kMenuCtrl | kMenuRight},
                    {L"Ctrl + Shift + كلك يسار", L"Ctrl + Shift + left click", kMenuCtrl | kMenuShift}, {L"Alt + كلك يسار", L"Alt + left click", kMenuAlt}, {L"إيقاف", L"Off", 0}}}}},
            {L"الحجم", L"Size", {{kSlider, L"menuSize", L"حجم القائمة", L"Size of the ring", nullptr, nullptr, 100, 70, 200, 5, L"%"}}},
            {L"الأزرار", L"Buttons", {{kTool, L"ringHide", L"", L""}}}}},
        {L"الأدوات", L"Tools", 0x008C85, "M6 6 L18 6 A2 2 0 0 1 20 8 L20 16 A2 2 0 0 1 18 18 L6 18 A2 2 0 0 1 4 16 L4 8 A2 2 0 0 1 6 6 Z M8 10 L8.2 10 M12 10 L12.2 10 M16 10 L16.2 10 M8.5 14 L15.5 14", {
            {L"التصوير والألوان", L"Captures and colors", {
                {kToggle, L"editPicture", L"تعديل صورة النافذة قبل حفظها", L"Edit window pictures before saving", L"قص وتعتيم وإطار", L"Crop, black out, frame"},
                {kToggle, L"editArea", L"تعديل صورة الجزء المحدد", L"Edit pictures of an area", L"بدلاً من أداة ويندوز", L"Instead of the Windows Snipping Tool"},
                {kToggle, L"rgb", L"نسخ اللون بصيغة RGB", L"Copy colors as RGB"}}},
            {L"الاختصارات: اضغط الزر ثم حرفاً أو رقماً أو زراً جانبياً في الماوس، والحذف يلغي", L"Shortcuts: click, then press a letter, a digit or a side button. Delete clears", {
                {kBinding, L"shortcut0", L"", L"", nullptr, nullptr, 0},
                {kBinding, L"shortcut1", L"", L"", nullptr, nullptr, 1},
                {kBinding, L"shortcut2", L"", L"", nullptr, nullptr, 2},
                {kBinding, L"shortcut3", L"", L"", nullptr, nullptr, 3},
                {kBinding, L"shortcut4", L"", L"", nullptr, nullptr, 4},
                {kBinding, L"shortcut5", L"", L"", nullptr, nullptr, 5},
                {kBinding, L"shortcut6", L"", L"", nullptr, nullptr, 6},
                {kBinding, L"shortcut7", L"", L"", nullptr, nullptr, 7},
                {kBinding, L"shortcut8", L"", L"", nullptr, nullptr, 8},
                {kBinding, L"shortcut9", L"", L"", nullptr, nullptr, 9},
                {kBinding, L"shortcut10", L"", L"", nullptr, nullptr, 10},
                {kBinding, L"shortcut11", L"", L"", nullptr, nullptr, 11},
                {kBinding, L"shortcut12", L"", L"", nullptr, nullptr, 12},
                {kBinding, L"shortcut13", L"", L"", nullptr, nullptr, 13},
            }}}},
        {L"التطبيقات", L"Apps", 0xE08034, "M4.5 4.5 L10 4.5 L10 10 L4.5 10 Z M14 4.5 L19.5 4.5 L19.5 10 L14 10 Z M4.5 14 L10 14 L10 19.5 L4.5 19.5 Z M14 14 L19.5 14 L19.5 19.5 L14 19.5 Z", {
            {L"كل التطبيقات", L"All apps", {
                {kPause, L"pause", L"إيقاف التأثيرات مؤقتاً", L"Pause effects", L"لين ترجّعها أو يشتغل البرنامج من جديد", L"Until you resume them or restart the program"}}},
            {L"وش يشتغل داخل كل تطبيق", L"What works inside each app", {{kApps, L"apps", L"", L""}}}}},
        {L"عام", L"General", 0x636366, "M5 7 L13 7 M17 7 L19 7 M15 4.8 A2.2 2.2 0 1 0 15 9.2 A2.2 2.2 0 1 0 15 4.8 Z M5 17 L7 17 M11 17 L19 17 M9 14.8 A2.2 2.2 0 1 0 9 19.2 A2.2 2.2 0 1 0 9 14.8 Z", {
            {L"التشغيل", L"Running", {
                {kStart, L"start", L"يشتغل مع ويندوز", L"Start with Windows"},
                {kToggle, L"skipFullscreen", L"يتوقف في الألعاب وملء الشاشة", L"No effects in full screen apps", nullptr, nullptr, 1}}},
            {L"اللغة والزجاج", L"Language and glass", {
                {kPick, L"language", L"اللغة", L"Language", nullptr, nullptr, 0, 0, 0, 1, L"", {{L"تلقائي", L"Automatic", 0}, {L"العربية", L"العربية", 1}, {L"English", L"English", 2}}},
                {kPick, L"theme", L"لون الزجاج", L"Glass", L"وألوان هذه النافذة", L"And the colors of this window", 0, 0, 0, 1, L"", {{L"تلقائي", L"Automatic", 0}, {L"فاتح", L"Light", 1}, {L"داكن", L"Dark", 2}}},
                {kSlider, L"clear", L"شفافية الزجاج", L"Clearness of the glass", L"للقائمة الدائرية والنافذة العائمة", L"Ring and floating window", 30, 0, 100, 5, L"%"}}},
            {L"التحديثات", L"Updates", {
                {kButton, L"update", L"تحديث البرنامج", L"Updates", L" ", L" ", 0, 0, 0, 1, L"", {{L"تحقق", L"Check", 0}}},
                {kToggle, L"autoUpdate", L"تحديث تلقائي عند التشغيل", L"Update by itself at startup", L"يثبّت النسخة الجديدة ويعيد تشغيل البرنامج", L"Installs the new version and restarts the program"}}},
            {L"Frost Pointer", L"Frost Pointer", {
                {kButton, L"home", L"صفحة المشروع", L"Project page", nullptr, nullptr, 0, 0, 0, 1, L"", {{L"فتح", L"Open", 0}}},
                {kButton, L"reset", L"إرجاع كل الإعدادات لأصلها", L"Put all settings back", nullptr, nullptr, 0, 0, 0, 1, L"", {{L"إرجاع", L"Reset", 0}}},
                {kButton, L"quit", L"إغلاق البرنامج", L"Close the program", nullptr, nullptr, 0, 0, 0, 1, L"", {{L"إغلاق", L"Quit", 0}}}}}}},
    };
    return all;
}

class Panel {
    static constexpr float M = 46, kIn = 10, kSide = 206, kHead = 62, kPad = 26;  // what the shadow needs around it; the side bar; the head
    static constexpr int kShut = 1, kDown = 2, kZoom = 3, kPage = 10, kOption = 100;
    struct Colors { UINT32 body, text, soft, card, line, track, knob; float bodyAlpha, cardAlpha, lineAlpha, trackAlpha; } c{};
    struct Spot { int id; float x, y, w, h; };

    HWND window = nullptr, glass = nullptr;
    int listening = -1, refused = -1;
    double refusedAt = -10;
    bool ours = false;  // the refused key belongs to another tool of this program

    struct App { std::wstring path, name; int flags; HICON icon; ComPtr<ID2D1Bitmap> picture; ID2D1DeviceContext* of; };
    std::vector<App> apps;
    static constexpr int kApp = 200000;
    static constexpr float kAppRow = 50;
    int updating = -1;

    void FreeApps() {
        for (auto& a : apps) if (a.icon) DestroyIcon(a.icon);
        apps.clear();
    }

    // Those with an exception first, also when they do not run now
    void LoadApps() {
        std::vector<std::wstring> paths;
        for (auto& k : KnownApps()) paths.push_back(k);
        EnumWindows(CollectApps, (LPARAM)&paths);
        FreeApps();
        for (auto& path : paths) {
            if (apps.size() >= 24 || std::any_of(apps.begin(), apps.end(), [&](auto& a) { return !_wcsicmp(a.path.c_str(), path.c_str()); })) continue;
            SHFILEINFOW info{};
            SHGetFileInfoW(path.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof info, SHGFI_ICON | SHGFI_LARGEICON);
            apps.push_back({path, Target::Called(path), Exceptions(path), info.hIcon, nullptr, nullptr});
        }
        std::stable_sort(apps.begin(), apps.end(), [](auto& a, auto& b) { return !a.flags != !b.flags ? a.flags != 0 : _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    }

    ID2D1Bitmap* IconOf(App& a) {
        if (a.icon && (!a.picture || a.of != below.dc.Get())) {
            ComPtr<IWICBitmap> made;
            a.picture.Reset(), a.of = below.dc.Get();
            if (SUCCEEDED(below.wic->CreateBitmapFromHICON(a.icon, &made))) {
                ComPtr<IWICFormatConverter> color;
                if (SUCCEEDED(below.wic->CreateFormatConverter(&color)) && SUCCEEDED(color->Initialize(made.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
                    below.dc->CreateBitmapFromWicBitmap(color.Get(), nullptr, a.picture.GetAddressOf());
            }
        }
        return a.picture.Get();
    }

    void Apps_(float x, float y, float w) {
        float second = ar ? x + 16 : x + w - 64, first_ = ar ? second + 92 : second - 92;
        Text(below, ar ? L"الاختصارات" : L"Shortcuts", second - 26, y + 6, 100, 20, 11, c.soft, false, 1);
        Text(below, ar ? L"التأثيرات" : L"Effects", first_ - 26, y + 6, 100, 20, 11, c.soft, false, 1);
        y += 30;
        if (apps.empty()) Text(below, ar ? L"ما فيه تطبيقات مفتوحة" : L"No apps are open", x + 16, y, w - 32, kAppRow, 13, c.soft, false, 1);
        for (int i = 0; i < (int)apps.size(); i++, y += kAppRow) {
            auto& a = apps[i];
            Separator(x, y, w);
            float ix = ar ? x + w - 44 : x + 16;
            if (auto* icon = IconOf(a)) below.dc->DrawBitmap(icon, D2D1::RectF(ix, y + 11, ix + 28, y + 39), 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            float names = w - 60 - 180;
            Text(below, a.name, ar ? x + w - 54 - names : x + 54, y, names, kAppRow, 13, c.text, false);
            Toggle(kApp + i * 2, !(a.flags & kNoEffects), first_, y + 13, 1, true);
            Toggle(kApp + i * 2 + 1, !(a.flags & kNoKeys), second, y + 13, 1, true);
        }
    }

    void SetApp(int id) {
        size_t i = (id - kApp) / 2;
        if (i >= apps.size()) return;
        auto& a = apps[i];
        int flags = a.flags ^ ((id - kApp) % 2 ? kNoKeys : kNoEffects);
        if (WritePrivateProfileStringW(L"apps", AppKey(a.path).c_str(), flags ? std::to_wstring(flags).c_str() : nullptr, SettingsFile().c_str())) a.flags = flags;
        dirty = true;
    }

    // What the row about updates says, and its button
    std::pair<std::wstring, std::wstring> UpdateWords() const {
        std::wstring tag;
        { std::lock_guard hold(Updates::lock); tag = Updates::found.tag.empty() ? L"" : Updates::found.tag.substr(1); }
        std::wstring look = ar ? L"تحقق" : L"Check", wait = L"…";
        switch (Updates::state) {
            case Updates::sLooking: return {ar ? L"يبحث عن نسخة جديدة" : L"Looking for a new version", wait};
            case Updates::sNewest: return {ar ? L"عندك آخر نسخة" : L"You have the newest version", look};
            case Updates::sFound: return {(ar ? L"فيه نسخة جديدة: " : L"There is a new version: ") + tag, ar ? L"تثبيت" : L"Install"};
            case Updates::sLoading: return {(ar ? L"ينزّل " : L"Downloading ") + tag, std::to_wstring(Updates::part) + L"%"};
            case Updates::sLeaving: return {ar ? L"يعيد التشغيل" : L"Restarting", wait};
            case Updates::sNoNet: return {ar ? L"ما قدر يوصل إلى GitHub" : L"GitHub could not be reached", look};
            case Updates::sNoFile: return {ar ? L"الملف اللي وصل مو سليم، ما تغيّر شيء" : L"The file was not right. Nothing was changed", look};
            case Updates::sNoRoom: return {ar ? L"ما يقدر يكتب في مجلد البرنامج" : L"The program's folder cannot be written to", look};
        }
        return {(ar ? L"النسخة الحالية: " : L"This is version ") + std::wstring(FP_VERSION), look};
    }

    void Assign(int key) {
        ours = BoundTool(key) >= 0 && BoundTool(key) != listening;
        if (!SendMessageW(g_host, FP_BIND, listening, key)) refused = listening, refusedAt = Now();
        listening = -1;
        dirty = true;
    }
    HDC memory = nullptr;
    HBITMAP section = nullptr;
    HGDIOBJ old = nullptr;
    BYTE* bits = nullptr;
    int gw = 0, gh = 0;
    float scale = 1, W = 780, H = 560;
    Easel below, above;
    Liquid body, lens, tabs;
    Shine shine;
    std::vector<BYTE> behind, inkBelow, inkAbove, first, seen, second;
    std::vector<Drop> low, high;
    std::vector<Spot> spots;
    std::map<std::wstring, int> values;
    std::map<int, Bounce> moves;
    std::map<std::string, ComPtr<ID2D1SvgDocument>> signs;
    std::vector<ComPtr<ID2D1Bitmap>> shapes;
    double shapesAt = -10;
    int page = 0, hover = 0, pressed = 0, edge = 0;
    float scroll = 0, goal = 0, whole = 0, pulled = 0;
    bool ar = false, dark = true, active = true, dirty = true, big = false, moving = false, leaving = false, shut = false, moved = false;
    double openedAt = 0, leftAt = 0, savedAt = 0, tryAt = -10, sureAt = -10;
    POINT grip{};
    RECT held{}, normal{};
    Pace pace;

    static float Smooth(double t) { float u = (float)std::clamp(t, 0., 1.); return u * u * (3 - 2 * u); }

    int Value(const Row& r) {
        auto it = values.find(r.key);
        return it != values.end() ? it->second : values[r.key] = r.kind == kTool ? g_settings.ringHide : Setting(r.key, r.standard);
    }
    void Put(const Row& r, int value, bool now = true) {
        if (Value(r) != value) values[r.key] = value, dirty = true, tryAt = Now();
        else if (!now) return;
        // while a knob is pulled not every step of it is written down
        if (!now && Now() - savedAt < .09) return;
        savedAt = Now();
        SaveSetting(r.key, value);
        Theme();
    }

    void Theme() {
        ar = UseArabic();
        DWORD light = 0, size = sizeof light;
        int want = Setting(L"theme", 0);
        if (!want) RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
        dark = want ? want == 2 : !light;
        // A page to read is plain: its background, the side bar and the cards let nothing through. Glass is for what is pressed and pulled
        c = dark ? Colors{0x161618, 0xFFFFFF, 0x9A9AA3, 0x232327, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 1, 1, .07f, .17f} : Colors{0xF4F4F7, 0x1B1B1F, 0x6A6A73, 0xFFFFFF, 0x000000, 0x000000, 0xFFFFFF, 1, 1, .07f, .13f};
    }

    // Everything is measured from the left end and mirrored for Arabic
    float X(float x, float w) const { return ar ? W - x - w : x; }

    Drop Piece(float x, float y, float w, float h, float round, UINT32 rgb, float alpha) const {
        return {0, 0, 0, 0, 0, 0, round, .75f, {(rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f, alpha}, M + x + w / 2 - gw / scale / 2, M + y + h / 2 - gh / scale / 2, w / 2, h / 2};
    }

    bool Step(int id, float to, float dt, float stiff = 420, float damp = 32) {
        auto [it, fresh] = moves.try_emplace(id);
        if (fresh) it->second.x = to;
        // a slow computer shows fewer pictures of a movement, not a slower one
        bool more = false;
        for (float left = dt; left > 0; left -= .016f) more = it->second.Step(to, std::min(left, .016f), stiff, damp);
        return more;
    }
    float At(int id, float to) {
        auto [it, fresh] = moves.try_emplace(id);
        if (fresh) it->second.x = to;
        target[id] = to;
        return it->second.x;
    }
    std::map<int, float> target;

    bool Over(int id) const { return hover == id && (!pressed || pressed == id); }

    void Hot(int id, float x, float y, float w, float h) { spots.push_back({id, x, y, w, h}); }

    void Text(Easel& e, const std::wstring& text, float x, float y, float w, float h, float size, UINT32 rgb, bool bold, int align = 0, float alpha = 1) {
        e.Text(text, {x, y, x + w, y + h}, size, rgb, bold, align, ar, alpha);
    }

    void Sign(Easel& e, const std::string& inside, float x, float y, float s) {
        auto& doc = signs[(&e == &below ? "b" : "a") + inside];
        if (!doc) {
            std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>" + inside + "</svg>";
            ComPtr<IStream> stream;
            stream.Attach(SHCreateMemStream((const BYTE*)svg.data(), (UINT)svg.size()));
            if (!stream || FAILED(e.dc->CreateSvgDocument(stream.Get(), {24, 24}, &doc))) return;
        }
        D2D1_MATRIX_3X2_F before;
        e.dc->GetTransform(&before);
        e.dc->SetTransform(D2D1::Matrix3x2F::Translation(-12, -12) * D2D1::Matrix3x2F::Scale(s, s) * D2D1::Matrix3x2F::Translation(x, y) * before);
        e.dc->DrawSvgDocument(doc.Get());
        e.dc->SetTransform(before);
    }

    // The pointers as Windows has them now
    void LoadShapes() {
        if (!shapes.empty() && Now() - shapesAt < .4) return;
        shapesAt = Now();
        std::vector<ComPtr<ID2D1Bitmap>> next;
        for (int id : {32512, 32649, 32513, 32515, 32646, 32514}) {
            constexpr int n = 96;
            BITMAPINFO bi{};
            bi.bmiHeader = {sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB};
            HDC dc = CreateCompatibleDC(nullptr);
            DWORD* px = nullptr;
            HBITMAP map = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
            HGDIOBJ was = SelectObject(dc, map);
            ICONINFO info{};
            BITMAP b{};
            HCURSOR cursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(id));
            bool any = false;
            if (GetIconInfo(cursor, &info)) {
                GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof b, &b);
                if (info.hbmColor) DrawIconEx(dc, std::max<int>(0, (n - b.bmWidth) / 2), std::max<int>(0, (n - b.bmHeight) / 2), cursor, 0, 0, 0, nullptr, DI_NORMAL), any = true;
                else if (b.bmWidth) {
                    // one without colours turns what lies below it into its opposite: on white that shows its shape
                    std::fill_n(px, n * n, 0xFFFFFF);
                    DrawIconEx(dc, std::max<int>(0, (n - b.bmWidth) / 2), std::max<int>(0, (n - b.bmHeight / 2) / 2), cursor, 0, 0, 0, nullptr, DI_NORMAL);
                    GdiFlush();
                    for (int i = 0; i < n * n; i++) {
                        DWORD a = 255 - (px[i] & 255);
                        px[i] = a << 24 | (dark ? a * 0x10101 : 0);
                    }
                    any = true;
                }
                if (info.hbmColor) DeleteObject(info.hbmColor);
                DeleteObject(info.hbmMask);
            }
            GdiFlush();
            bool some = false;
            for (int i = 0; any && i < n * n; i++) some |= px[i] >> 24;
            ComPtr<ID2D1Bitmap> picture;
            if (some) below.dc->CreateBitmap({n, n}, px, n * 4, D2D1::BitmapProperties({DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}), &picture);
            next.push_back(picture);
            SelectObject(dc, was), DeleteObject(map), DeleteDC(dc);
        }
        // while the blur stands in for the pointer there is none to see: then the last picture stays
        if (shapes.size() != next.size()) shapes = next;
        else for (size_t i = 0; i < next.size(); i++) if (next[i]) shapes[i] = next[i];
    }

    float travel = 0, pillX = 0, pillY = 0, pillH = 0;

    float Shown(float y, float h) const { return std::clamp(std::min(y - kHead + 6, H - 8 - y - h) / 10, 0.f, 1.f); }

    void Side() {
        float h = H - 2 * kIn, x = X(kIn, kSide);
        below.dc->FillRoundedRectangle({{x, kIn, x + kSide, kIn + h}, 18, 18}, below.Ink(dark ? 0x202024 : 0xE9E9EE));
        // the three buttons
        static constexpr UINT32 kLights[] = {0xFF5F57, 0xFEBC2E, 0x28C840};
        bool near_ = hover >= kShut && hover <= kZoom;
        for (int i = 0; i < 3; i++) {
            float cx = X(kIn + 20 + i * 22.f, 0), cy = kIn + 20, r = 6.5f - (pressed == i + 1 ? .8f : 0);
            UINT32 rgb = active || near_ ? kLights[i] : dark ? 0x56565E : 0xC6C6CC;
            above.dc->FillEllipse({{cx, cy}, r, r}, above.Ink(rgb));
            above.dc->DrawEllipse({{cx, cy}, r - .25f, r - .25f}, above.Ink(0, .16f), .5f);
            above.dc->FillEllipse({{cx, cy - r * .42f}, r * .62f, r * .36f}, above.Ink(0xFFFFFF, .30f));
            if (near_) Sign(above, Line(i == 0 ? "M7 7 L17 17 M17 7 L7 17" : i == 1 ? "M6 12 L18 12" : big ? "M5 13 L11 13 L11 19 M19 11 L13 11 L13 5" : "M7 12 L7 17 L12 17 M17 12 L17 7 L12 7", "#3A2A10", 3), cx, cy, .42f);
            Hot(kShut + i, cx - 11, cy - 11, 22, 22);
        }
        auto& all = Pages();
        float top = kIn + 58, row = 36, at = At(1, (float)page), up = At(3, fabsf(at - page) > .06f ? 1.f : 0.f);
        travel = std::clamp(up, 0.f, 1.1f);
        pillX = x + kSide / 2, pillY = top + at * row + row / 2 - 1, pillH = row / 2 - 1;
        above.Box(x + 8, top + at * row, x + kSide - 8, top + at * row + row - 2, 9, active ? 0x0A84FF : dark ? 0x55555E : 0xB9B9C2);
        for (int i = 0; i < (int)all.size(); i++) {
            float y = top + i * row, sign = X(kIn + 18, 22), on = std::clamp(1 - fabsf(at - i), 0.f, 1.f);
            if (Over(kPage + i) && on < .5f) above.dc->FillRoundedRectangle({{x + 8, y, x + kSide - 8, y + row - 2}, 9, 9}, above.Ink(c.text, .07f));
            above.Box(sign, y + 6, sign + 22, y + 28, 6, all[i].color);
            Sign(above, Line(all[i].sign, EDGE, 1.9f), sign + 11, y + 17, .68f);
            Text(above, ar ? all[i].ar : all[i].en, X(kIn + 50, kSide - 62), y, kSide - 62, row - 2, 13, on > .5f && active ? 0xFFFFFF : c.text, on > .5f);
            Hot(kPage + i, x + 8, y, kSide - 16, row - 2);
        }
        Text(above, L"Frost Pointer " FP_VERSION, x + 18, H - kIn - 32, kSide - 36, 20, 11, c.soft, false);
    }

    static constexpr int kPress = 1000000, kOver = 2000000, kOverHigh = 3000000;
    // From what it is at rest to clear glass
    static float Melt(float rest, float press) { return rest - (rest + 1) * std::clamp(press, 0.f, 1.f); }

    void Toggle(int id, bool on, float x, float y, float faint, bool usable) {
        // white while it rests; crossing, it swells into a clear lens that bends the track below it
        float w = 48, h = 24, t = At(id, on ? 1.f : 0.f), press = At(id + kPress, pressed == id || fabsf(t - on) > .08f ? 1.f : 0.f), z = Shown(y, h), u = std::clamp(t, 0.f, 1.f);
        below.dc->FillRoundedRectangle({{x, y, x + w, y + h}, h / 2, h / 2}, below.Ink(c.track, c.trackAlpha * faint * (1 - u)));
        if (u > 0) below.dc->FillRoundedRectangle({{x, y, x + w, y + h}, h / 2, h / 2}, below.Ink(0x34C759, u * faint));
        float kw = 28 + 15 * press, kh = 20 + 11 * press, side = ar ? 1 - t : t, mid = x + 2 + 14 + (w - 4 - 28) * side;
        if (z > .05f) high.push_back(Piece(mid - kw * z / 2, y + h / 2 - kh * z / 2, kw * z, kh * z, kh * z / 2, c.knob, usable ? Melt(.97f, press) : .55f));
        if (usable) Hot(id, x - 6, y - 8, w + 12, h + 16);
    }

    void Slider(int id, const Row& r, float x, float y, float w, float faint, bool usable) {
        float t = (float)(Value(r) - r.lo) / (r.hi - r.lo), press = At(id + kPress, pressed == id ? 1.f : 0.f), z = Shown(y - 10, 20), rush = std::min(fabsf(moves[id].v) * .05f, .25f);
        t = std::clamp(At(id, t), 0.f, 1.f);
        float at = ar ? x + w - t * w : x + t * w;
        below.dc->FillRoundedRectangle({{x - 8, y - 2.5f, x + w + 8, y + 2.5f}, 2.5f, 2.5f}, below.Ink(c.track, c.trackAlpha * faint));
        below.dc->FillRoundedRectangle({{ar ? at : x - 8, y - 2.5f, ar ? x + w + 8 : at, y + 2.5f}, 2.5f, 2.5f}, below.Ink(0x0A84FF, faint));
        // where it was made for
        float mark = (float)(r.standard - r.lo) / (r.hi - r.lo) * w;
        mark = ar ? x + w - mark : x + mark;
        below.dc->FillEllipse({{mark, y + 11}, 1.6f, 1.6f}, below.Ink(c.soft, .8f * faint));
        float kw = (26 + 14 * press) * (1 + rush) * z, kh = (18 + 10 * press) * (1 - rush * .5f) * z;
        if (z > .05f) high.push_back(Piece(at - kw / 2, y - kh / 2, kw, kh, kh / 2, c.knob, usable ? Melt(.97f, press) : .55f));
        if (usable) Hot(id, x - 14, y - 16, w + 28, 32);
    }

    void Pick(int id, const Row& r, float x, float y, float w, float h, float faint) {
        int n = (int)r.choices.size(), now = 0;
        for (int i = 0; i < n; i++) if (r.choices[i].value == Value(r)) now = i;
        // what is chosen travels as a lens that enlarges what it passes
        float one = w / n, at = At(id, (float)now), z = Shown(y, h), press = At(id + kPress, pressed / 20 == id || fabsf(at - now) > .08f ? 1.f : 0.f), up = std::clamp(press, 0.f, 1.f);
        below.dc->FillRoundedRectangle({{x, y, x + w, y + h}, h / 2, h / 2}, below.Ink(c.track, c.trackAlpha * .8f * faint));
        float px = x + (ar ? n - 1 - at : at) * one;
        if (z > .05f) high.push_back(Piece(px + 2 - 5 * press, y + 2 - 5 * press, one - 4 + 10 * press, (h - 4 + 10 * press) * z, (h - 4 + 10 * press) * z / 2, 0xFFFFFF, Melt(dark ? .24f : .92f, press)));
        for (int i = 0; i < n; i++) {
            float ix = x + (ar ? n - 1 - i : i) * one;
            auto& says = ar ? r.choices[i].ar : r.choices[i].en;
            Text(below, says, ix, y, one, h, 12, c.text, i == now, 1, (i == now ? up : 1) * faint);
            if (i == now) Text(above, says, ix, y, one, h, 12, c.text, true, 1, z * faint * (1 - up));
            Hot(id * 20 + i, ix, y, one, h);
        }
    }

    float HighOf(const Row& r) const {
        switch (r.kind) {
            case kApps: return 30 + kAppRow * std::max<size_t>(1, apps.size());
            case kBinding: return 42;
            case kShapes: return 104;
            case kTry: return 132;
            case kList: return 40.f * r.choices.size();
            case kTool: return 42.f * aCount;
        }
        return r.arMore ? 58 : 46;
    }

    void Separator(float x, float y, float w) { below.dc->FillRectangle({x + 14, y - .5f, x + w - 14, y + .5f}, below.Ink(c.line, c.lineAlpha)); }

    // The motion blur, as it looks with these settings: the pointer goes along an eight, and its copies lie along the way behind it
    void Try(float x, float y, float w, float h, const Page& p) {
        LoadShapes();
        below.dc->FillRoundedRectangle({{x + 12, y + 10, x + w - 12, y + h - 12}, 10, 10}, below.Ink(0, dark ? .28f : .05f));
        ComPtr<ID2D1Bitmap> arrow = shapes.empty() ? nullptr : shapes[0];
        if (!arrow) return;
        bool on = Value(p.groups[0].rows[0]);
        float span = Value(p.groups[1].rows[0]) / 1000.f, strength = Value(p.groups[1].rows[1]) / 100.f, mx = x + w / 2, my = y + h / 2 - 1, rx = w / 2 - 70, ry = h / 2 - 34;
        double now = Trying() ? Now() : 0.35;
        auto place = [&](double t) { double a = t * 5.2; return D2D1::Point2F(mx + rx * (float)sin(a), my + ry * (float)sin(2 * a)); };
        int n = on ? std::clamp((int)(span * 900), 10, 90) : 1;
        float dense = 1 + span * 26 * strength, sum = 0;
        for (int i = 0; i < n; i++) { float u = 1 - (float)i / n; sum += u * u * (3 - 2 * u); }
        below.dc->PushAxisAlignedClip({x + 12, y + 10, x + w - 12, y + h - 12}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        for (int i = n - 1; i >= 0; i--) {
            auto at = place(now - span * i / n);
            float u = 1 - (float)i / n, a = on ? std::min(1.f, u * u * (3 - 2 * u) / sum * dense * 2.2f) : 1;
            below.dc->DrawBitmap(arrow.Get(), D2D1::RectF(at.x - 48 / scale, at.y - 48 / scale, at.x + 48 / scale, at.y + 48 / scale), a, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
        below.dc->PopAxisAlignedClip();
        Hot(kOption + 90, x + 12, y + 10, w - 24, h - 22);
    }
    bool Trying() const { return page == 1 && (hover == kOption + 90 || Now() - tryAt < 4 || (pressed >= kOption && !moving)); }

    void Main() {
        auto& p = Pages()[page];
        float l = kIn + kSide + kPad, w = std::min(W - l - kPad, 640.f), y = kHead + 4 - scroll;
        l += (W - l - kPad - w) / 2;
        float x = X(l, w);
        below.dc->PushAxisAlignedClip({0, kHead, W, H - 1}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        above.dc->PushAxisAlignedClip({0, kHead, W, H - 1}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        int id = kOption;
        size_t held_ = spots.size();
        for (auto& g : p.groups) {
            Text(below, ar ? g.ar : g.en, x + 14, y, w - 28, 26, 12, c.soft, true);
            y += 28;
            float high_ = 0;
            for (auto& r : g.rows) high_ += HighOf(r);
            below.dc->FillRoundedRectangle({{x, y, x + w, y + high_}, 14, 14}, below.Ink(c.card, c.cardAlpha));
            for (size_t i = 0; i < g.rows.size(); i++, id++) {
                auto& r = g.rows[i];
                float h = HighOf(r), mid = y + h / 2;
                if (i) Separator(x, y, w);
                bool usable = true;
                if (r.needs) for (auto& o : p.groups) for (auto& q : o.rows) if (!wcscmp(q.key, r.needs)) usable = Value(q);
                float faint = usable ? 1 : .4f;
                // what it is, at the start of the row; what it is set to, at its end
                float names = r.kind == kSlider || r.kind == kPick ? w * .36f : w - 110, tx = ar ? x + w - 16 - names : x + 16;
                if (r.kind == kBinding) {
                    static constexpr const char* kPlaces[] = {"M5 5 L19 5 L19 19 L5 19 Z M12 5 L12 19 M8.5 9 L8.5 15", "M5 5 L19 5 L19 19 L5 19 Z M12 5 L12 19 M15.5 9 L15.5 15", "M4 5 L20 5 L20 19 L4 19 Z M8.5 9 L15.5 9 L15.5 15 L8.5 15 Z"};
                    PCWSTR places[] = {ar ? L"النافذة لنصف الشاشة الأيسر" : L"Window to the left half", ar ? L"النافذة لنصف الشاشة الأيمن" : L"Window to the right half", ar ? L"النافذة لوسط الشاشة" : L"Window to the middle"};
                    const char* ink = dark ? EDGE : "#1B1B1F";
                    bool tool = r.standard < aCount;
                    Sign(below, tool ? Glyph(r.standard, false, ink) : Line(kPlaces[r.standard - aCount], ink, 2), ar ? x + w - 28 : x + 28, mid, .8f);
                    Text(below, tool ? Say().action[r.standard] : places[r.standard - aCount], ar ? x + 176 : x + 50, y, w - 226, h, 13, c.text, false);
                } else if (!wcscmp(r.key, L"update")) {
                    Text(below, ar ? r.ar : r.en, tx, y + 9, names, 20, 13, c.text, false);
                    Text(below, UpdateWords().first, tx, y + 29, names, 18, 11, Updates::state == Updates::sFound ? 0x0A84FF : c.soft, false);
                } else if (r.arMore) {
                    Text(below, ar ? r.ar : r.en, tx, y + 9, names, 20, 13, c.text, false, 0, faint);
                    Text(below, ar ? r.arMore : r.enMore, tx, y + 29, names, 18, 11, c.soft, false, 0, faint);
                } else if (*r.en) Text(below, ar ? r.ar : r.en, tx, y, names, h, 13, c.text, false, 0, faint);
                auto end = [&](float wide) { return ar ? x + 16 : x + w - 16 - wide; };
                switch (r.kind) {
                    case kToggle: Toggle(id, Value(r), end(48), mid - 12, faint, usable); break;
                    case kPause: Toggle(id, g_paused, end(48), mid - 12, 1, true); break;
                    case kApps: Apps_(x, y, w); break;
                    case kStart: Toggle(id, starts, end(48), mid - 12, 1, true); break;
                    case kPick: Pick(id, r, end(w * .52f), mid - 14, w * .52f, 28, faint); break;
                    case kSlider: {
                        float room = w * .58f - 20, bar = room - 74, bx = ar ? x + 16 + 62 : x + w - 16 - 62 - bar;
                        Slider(id, r, bx, mid, bar, faint, usable);
                        below.Text((ar ? L"\x200E" : L"") + std::to_wstring(Value(r)) + r.unit, {ar ? x + 10 : x + w - 64, y, ar ? x + 64 : x + w - 10, y + h}, 12, c.soft, false, 1, false, faint);
                        break;
                    }
                    case kList:
                        for (int k = 0; k < (int)r.choices.size(); k++) {
                            float ry = y + k * 40, on = At(id * 20 + k + 9000, Value(r) == r.choices[k].value ? 1.f : 0.f);
                            if (k) Separator(x, ry, w);
                            if (Over(id * 20 + k)) below.dc->FillRoundedRectangle({{x + 4, ry + 3, x + w - 4, ry + 37}, 10, 10}, below.Ink(c.text, .05f));
                            Text(below, ar ? r.choices[k].ar : r.choices[k].en, ar ? x + 60 : x + 16, ry, w - 76, 40, 13, c.text, false);
                            if (on > .03f) {
                                float cx = ar ? x + 27 : x + w - 27;
                                below.dc->FillEllipse({{cx, ry + 20}, 9 * on, 9 * on}, below.Ink(0x0A84FF));
                                if (on > .5f) Sign(below, Line("M6.5 12.5 L10.5 16.5 L17.5 8", EDGE, 2.8f), cx, ry + 20, .5f * on);
                            }
                            Hot(id * 20 + k, x, ry, w, 40);
                        }
                        break;
                    case kTool: {
                        int n = 0;
                        for (int a = 0; a < aCount; a++) {
                            float ry = y + n * 42, sx = ar ? x + w - 28 : x + 28;
                            if (n++) Separator(x, ry, w);
                            Sign(below, Glyph(a, false, dark ? EDGE : "#1B1B1F"), sx, ry + 21, .8f);
                            Text(below, Say().action[a], ar ? x + 80 : x + 50, ry, w - 130, 42, 13, c.text, false);
                            Toggle(id * 20 + a, !(Value(r) >> a & 1), end(48), ry + 9, 1, true);
                        }
                        break;
                    }
                    case kBinding: case kButton: {
                        bool red = !wcscmp(r.key, L"quit"), sure = !wcscmp(r.key, L"reset") && Now() - sureAt < 4;
                        float bw = r.kind == kBinding ? 140 : 92, bx = end(bw), press = At(id + kPress, pressed == id ? 1.f : 0.f), on = Over(id) || pressed == id ? 1.f : 0.f, over = At(id + kOver, on), tall = At(id + kOverHigh, on), z = Shown(mid - 14, 28), gx = id == pulling ? pullX.x : 0, gy = id == pulling ? pullY.x : 0;
                        if (z > .05f) {
                            float gw_ = bw / 2 + 2.2f * over + 2.5f * press + fabsf(gx) * .25f, gh_ = (14 + 1.4f * tall + 1.1f * press + fabsf(gy) * .25f) * z;
                            high.push_back(Piece(bx + bw / 2 + gx - gw_, mid + gy - gh_, 2 * gw_, 2 * gh_, gh_, red || sure ? 0xFF453A : dark ? 0x46464E : 0xE2E2E8, red || sure ? .84f : .95f));  // on a plain page clear glass has nothing to bend: it has a colour of its own
                        }
                        bx += gx;
                        if (r.kind == kBinding) {
                            bool no = refused == r.standard && Now() - refusedAt < 2.5;
                            std::wstring says = no ? ours ? ar ? L"مستخدم لأداة ثانية" : L"Used by another tool" : ar ? L"محجوز لبرنامج ثاني" : L"Used by another app" : listening == r.standard ? ar ? L"اضغط الآن…" : L"Press now…" : KeyLabel(bindings[r.standard], ar);
                            Text(above, says, bx, mid + gy - 14, bw, 28, 12, no ? 0xFF453A : listening == r.standard ? 0x0A84FF : bindings[r.standard] ? c.text : c.soft, no || listening == r.standard || bindings[r.standard], 1, z);
                        } else if (!wcscmp(r.key, L"update")) Text(above, UpdateWords().second, bx, mid + gy - 14, bw, 28, 12, c.text, true, 1, z);
                        else Text(above, sure ? ar ? L"متأكد؟" : L"Sure?" : ar ? r.choices[0].ar : r.choices[0].en, bx, mid + gy - 14, bw, 28, 12, red || sure ? 0xFFFFFF : c.text, true, 1, z);
                        Hot(id, bx - gx, mid - 14, bw, 28);
                        break;
                    }
                    case kShapes:
                        LoadShapes();
                        below.dc->FillRoundedRectangle({{x + 12, y + 12, x + w - 12, y + h - 10}, 10, 10}, below.Ink(0, dark ? .28f : .05f));
                        for (size_t k = 0; k < shapes.size(); k++) {
                            float cx = x + w / 2 + (k - 2.5f) * std::min(88.f, (w - 60) / 6);
                            if (shapes[k]) below.dc->DrawBitmap(shapes[k].Get(), D2D1::RectF(cx - 48 / scale, mid + 1 - 48 / scale, cx + 48 / scale, mid + 1 + 48 / scale), 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                        }
                        break;
                    case kTry: Try(x, y, w, h, p); break;
                }
                y += h;
            }
            y += 14;
        }
        above.dc->PopAxisAlignedClip();
        below.dc->PopAxisAlignedClip();
        // below the head nothing can be clicked
        for (size_t i = held_; i < spots.size(); i++) {
            float cut = kHead - spots[i].y;
            if (cut > 0) spots[i].y += cut, spots[i].h -= cut;
        }
        whole = y + scroll - H + 10;
        Text(below, ar ? p.ar : p.en, x + 2, 14, w - 4, 40, 20, c.text, true);
        if (scroll > 1) below.dc->FillRectangle({x, kHead - .5f, x + w, kHead + .5f}, below.Ink(c.line, c.lineAlpha * std::min(1.f, scroll / 12)));
        if (whole > 1) {
            float room = H - kHead - 24, len = std::max(30.f, room * (H - kHead) / (H - kHead + whole)), at = kHead + 6 + (room - len) * std::clamp(scroll / whole, 0.f, 1.f), bx = ar ? 7.f : W - 12;
            below.dc->FillRoundedRectangle({{bx, at, bx + 5, at + len}, 2.5f, 2.5f}, below.Ink(c.text, .22f));
        }
    }

    int pulling = 0;
    Bounce pullX, pullY;

    bool Canvas() {
        int w = ((int)ceilf((W + 2 * M) * scale) + 63) / 64 * 64, h = ((int)ceilf((H + 2 * M) * scale) + 63) / 64 * 64;
        if (section && w == gw && h == gh) return true;
        if (!memory) memory = CreateCompatibleDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        BYTE* fresh = nullptr;
        HBITMAP next = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, (void**)&fresh, nullptr, 0);
        if (!next) return false;
        HGDIOBJ was = SelectObject(memory, next);
        if (section) DeleteObject(section); else old = was;
        section = next, bits = fresh, gw = w, gh = h;
        size_t n = (size_t)w * h * 4;
        for (auto* v : {&behind, &inkBelow, &inkAbove, &first, &seen, &second, &under}) v->assign(n, 0);
        signs.clear(), shapes.clear();
        laid = false;
        return true;
    }

    POINT Corner() const {
        RECT r;
        GetWindowRect(window, &r);
        return {r.left - (int)lroundf(M * scale), r.top - (int)lroundf(M * scale)};
    }

    bool Draw(bool shapesToo) {
        if (!Canvas()) return false;
        if (shapesToo) {
            double began = Now();
            low.clear(), high.clear(), spots.clear();
            if (!below.Begin(gw, gh) || !above.Begin(gw, gh)) return false;
            auto home = D2D1::Matrix3x2F::Translation(M, M) * D2D1::Matrix3x2F::Scale(scale, scale);
            for (auto* e : {&below, &above}) e->dc->Clear(D2D1::ColorF(0, 0, 0, 0)), e->dc->SetTransform(home);
            low.push_back(Piece(0, 0, W, H, 26, c.body, c.bodyAlpha));
            Main();
            Side();
            if (high.size() > 64) high.erase(high.begin(), high.end() - 64);
            bool a = below.End(inkBelow.data()), b = above.End(inkAbove.data());
            inked = Now() - began;
            if (!a || !b) { signs.clear(), shapes.clear(); return false; }
        }
        if (!body.Ready(gw, gh) || !lens.Ready(gw, gh)) return false;
        // what is written is only sent when it has been written anew
        size_t n = (size_t)gw * gh * 4;
        if (shapesToo || !laid) {
            laid = false;
            std::fill_n((DWORD*)behind.data(), n / 4, 0xFF000000 | c.body);
            body.Behind(behind.data());
            if (!body.Draw(low, shapesToo ? inkBelow.data() : nullptr, scale, 3, 0, 0, 1, first.data())) return false;
            for (size_t i = 0; i < n; i += 4) {
                unsigned keep = 255 - first[i + 3];
                for (int k = 0; k < 3; k++) seen[i + k] = (BYTE)std::min(255u, first[i + k] + behind[i + k] * keep / 255);
                seen[i + 3] = 255;
            }
            lens.Behind(seen.data());
            laid = true;
        }
        if (!lens.Draw(high, shapesToo ? inkAbove.data() : nullptr, scale, 2.2f, 0, 0, 1, second.data())) return false;
        for (size_t i = 0; i < n; i++) {
            unsigned keep = 255 - second[i | 3];
            bits[i] = (BYTE)std::min(255u, second[i] + first[i] * keep / 255);
        }
        return travel < .02f || Travel();
    }

    // The choice in the side bar on its way to another page: a lens above all the rest, which is only there while it moves
    bool laid = false;  // the page is drawn, and only the glass on it changes
    std::vector<BYTE> under;

    bool Travel() {
        if (!tabs.Ready(gw, gh)) return false;
        float up = travel, hw = kSide / 2 - 8 + 5 * up, hh = pillH + 5 * up;
        std::vector<Drop> one{Piece(pillX - hw, pillY - hh, 2 * hw, 2 * hh, std::min(hh, 9 + 14 * up), 0, -1)};
        one[0].tint[0] = std::min(up, 1.f);
        auto at = [&](float v) { return (LONG)((M + v) * scale); };
        RECT all{0, 0, gw, gh}, part{at(pillX - hw - 30), at(pillY - hh - 30), at(pillX + hw + 30), at(pillY + hh + 30)};
        IntersectRect(&part, &part, &all);
        for (size_t i = 0, n = (size_t)gw * gh * 4; i < n; i++) under[i] = (i & 3) == 3 ? 255 : (BYTE)std::min(255u, bits[i] + behind[i] * (255u - bits[i | 3]) / 255);
        tabs.light = lens.light;
        tabs.Behind(under.data());
        if (!tabs.Draw(one, nullptr, scale, 2.2f, 0, 0, std::min(1.f, up * 4), second.data(), &part)) return false;
        for (LONG y = part.top; y < part.bottom; y++)
            for (size_t i = ((size_t)y * gw + part.left) * 4, end = ((size_t)y * gw + part.right) * 4; i < end; i++) {
                unsigned keep = 255 - second[i | 3];
                bits[i] = (BYTE)std::min(255u, second[i] + bits[i] * keep / 255);
            }
        return true;
    }

    bool Present(float there) {
        POINT to = Corner(), from{};
        to.y += (int)(12 * (1 - there) * scale);
        SIZE s{gw, gh};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, (BYTE)(255 * there), AC_SRC_ALPHA};
        return UpdateLayeredWindow(glass, nullptr, &to, &s, memory, &from, 0, &blend, ULW_ALPHA);
    }

    void Size_() {
        RECT r;
        GetWindowRect(window, &r);
        W = (r.right - r.left) / scale, H = (r.bottom - r.top) / scale;
        dirty = true;
    }

    // True while something moves
    bool Live() {
        if (IsIconic(window)) return false;
        double now = Now();
        static thread_local double last = now;
        float dt = (float)std::clamp(now - last, .001, g_longStep);
        last = now;
        bool more = false;
        for (auto& [id, to] : target) {
            if (id == 1 || id == 3 || id < kPress) more |= id == 3 ? Step(id, to, dt, 256, 24) : Step(id, to, dt, 196, 21);
            else if (id < kOver) more |= Step(id, to, dt, 256, 19.2f);
            else more |= id < kOverHigh ? Step(id, to, dt, 289, 14.3f) : Step(id, to, dt, 144, 8.2f);
        }
        POINT hand, from = Corner();
        GetCursorPos(&hand);
        float px = (hand.x - from.x - gw / 2.f) / scale, py = (hand.y - from.y - gh / 2.f) / scale;
        if (int now_ = moving || edge ? 0 : pressed; now_ != lit) {
            if (now_) for (auto& o : spots) if (o.id == now_) shine.Press(lens.light, px, py, M + o.x + o.w / 2 - gw / scale / 2, M + o.y + o.h / 2 - gh / scale / 2, o.w / 2, o.h / 2);
            if (now_) pulling = now_, pullFrom = hand;
            else shine.Release();
            lit = now_;
        }
        bool pulls = pressed && pressed == pulling;
        for (float left = dt; left > 0; left -= .016f) {
            float step = std::min(left, .016f);
            bool a = pullX.Pulled(pulls ? Give((hand.x - pullFrom.x) / scale, 9) : 0, pulls, step), b = pullY.Pulled(pulls ? Give((hand.y - pullFrom.y) / scale, 9) : 0, pulls, step);
            if (left <= .016f) more |= a || b;
        }
        bool gleams = shine.Aim(hover || pressed || inside, px, py, dt) | shine.Step(lens.light, dt);
        for (auto* l : {&body.light, &lens.light}) l->aimX = lens.light.aimX, l->aimY = lens.light.aimY, l->aim = lens.light.aim, l->tone = dark ? 0.f : 1.f, l->amount = GlassAmount();
        lens.light.floats = 0;
        goal = std::clamp(goal, 0.f, std::max(0.f, whole));
        if (fabsf(goal - scroll) > .3f) scroll += (goal - scroll) * std::min(1.f, dt * 18), more = true;
        else if (scroll != goal) scroll = goal, more = true;
        if (sureAt > 0 && now - sureAt > 4) sureAt = -10, more = true;
        if (refused >= 0 && now - refusedAt > 2.5) refused = -1, more = true;
        if (int is = Updates::state * 1000 + Updates::part; is != updating) updating = is, more = true;
        if (Trying()) more = true;
        if (page == 0 && now - shapesAt > .5 && now - tryAt < 2) more = true;
        float there = leaving ? 1 - Smooth((now - leftAt) / .13) : Smooth((now - openedAt) / .2);
        bool fades = there < 1;
        POINT corner = Corner();
        bool sized = Canvas();
        bool draw = dirty || more;
        if (!sized || (!draw && !fades && !gleams && there == was)) return false;
        if (draw || gleams) {
            dirty = false;
            target.clear();
            if (!Draw(draw)) { dirty = true; return true; }
            drawn = Now() - now;
            // a knob that has only now come to its place begins to move with the next picture
            for (auto& [id, to] : target) if (fabsf(moves[id].x - to) > .002f) more = true;
        }
        Present(there);
        was = there;
        if (!IsWindowVisible(glass) && !leaving) ShowWindow(glass, SW_SHOWNOACTIVATE);
        if (leaving && there <= 0) { Gone(); return false; }
        return more || fades || gleams;
    }
    float was = -1;
    int lit = 0;
    bool inside = false;  // the pointer is over the window
    POINT pullFrom{};
    bool starts = false;
    std::atomic<bool> calm = false;  // nothing moves
    std::atomic<unsigned> turns = 0;
    double drawn = 0, inked = 0;  // how long the last picture took, and the drawing on it

    void Gone() {
        leaving = false, was = -1;
        ShowWindow(glass, SW_HIDE);
        if (shut) DestroyWindow(window);
        else ShowWindow(window, SW_MINIMIZE);
    }
    void Leave(bool forever) {
        if (leaving) return;
        leaving = true, shut = forever, leftAt = Now();
    }

    void Zoom() {
        RECT r;
        GetWindowRect(window, &r);
        if (big) r = normal;
        else {
            normal = r;
            MONITORINFO mi{sizeof mi};
            GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
            r = mi.rcWork;
            InflateRect(&r, -(int)(8 * scale), -(int)(8 * scale));
        }
        big = !big;
        SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Size_();
    }

    int Find(POINT p) const {
        float x = p.x / scale, y = p.y / scale;
        for (size_t i = spots.size(); i--;) if (auto& s = spots[i]; x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h) return s.id;
        return 0;
    }
    int EdgeAt(POINT p) const {  // 1 left, 2 top, 4 right, 8 bottom
        int w = (int)(W * scale), h = (int)(H * scale), g = (int)(5 * scale);
        int e = (p.x < g ? 1 : p.x >= w - g ? 4 : 0) | (p.y < g ? 2 : p.y >= h - g ? 8 : 0), far_ = (int)(16 * scale);
        if (e & 5) e |= p.y < far_ ? 2 : p.y >= h - far_ ? 8 : 0;
        if (e & 10) e |= p.x < far_ ? 1 : p.x >= w - far_ ? 4 : 0;
        return e;
    }

    const Row* RowOf(int id) const {
        for (auto& g : Pages()[page].groups) for (auto& r : g.rows) if (id-- == kOption) return &r;
        return nullptr;
    }

    void Turn(int to) {
        if (to < 0 || to >= (int)Pages().size() || to == page) return;
        listening = -1;
        if (!wcscmp(Pages()[to].en, L"Apps")) LoadApps();
        page = to, scroll = goal = 0, tryAt = Now(), dirty = true;
        for (auto it = moves.begin(); it != moves.end();) it = it->first >= kOption ? moves.erase(it) : std::next(it);
        target.clear();
    }

    void Pull(POINT p) {  // the knob of a bar
        auto* r = RowOf(pressed);
        for (auto& s : spots) if (s.id == pressed) {
            float t = std::clamp((p.x / scale - s.x - 14) / (s.w - 28), 0.f, 1.f);
            if (ar) t = 1 - t;
            int v = r->lo + (int)lroundf(t * (r->hi - r->lo) / r->step) * r->step;
            // it catches where it was made for
            if (abs(v - r->standard) * 60 < r->hi - r->lo) v = r->standard;
            Put(*r, std::min(v, r->hi), false);
            return;
        }
    }

    void Use(int id) {
        if (id == kShut) { Leave(true); return; }
        if (id == kDown) { Leave(false); return; }
        if (id == kZoom) { Zoom(); return; }
        if (id >= kPage && id < kOption) { Turn(id - kPage); return; }
        if (id >= kApp) { SetApp(id); return; }
        bool many = id >= kOption * 20;
        auto* r = RowOf(many ? id / 20 : id);
        if (!r) return;
        int k = id % 20;
        switch (r->kind) {
            case kToggle: Put(*r, !Value(*r)); break;
            case kStart: StartWithWindows(!starts), starts = StartsWithWindows(); break;
            case kPick: case kList: Put(*r, r->choices[k].value); break;
            case kTool: Put(*r, Value(*r) ^ 1 << k); break;
            case kPause: PauseEffects(); break;
            case kBinding: listening = r->standard; break;
            case kButton:
                if (!wcscmp(r->key, L"update")) { if (Updates::state == Updates::sFound) Updates::Take(); else Updates::Check(false); }
                else if (!wcscmp(r->key, L"home")) ShellExecuteW(nullptr, L"open", kHome, nullptr, nullptr, SW_SHOWNORMAL);
                else if (!wcscmp(r->key, L"quit")) Quit();
                else if (Now() - sureAt > 4) sureAt = Now();  // asks once more
                else {
                    sureAt = -10;
                    for (auto& p : Pages()) for (auto& g : p.groups) for (auto& o : g.rows)
                        if (o.kind != kStart && o.kind != kButton && o.kind != kTry && o.kind != kShapes && o.kind != kApps && o.kind != kPause) WritePrivateProfileStringW(L"frost", o.key, nullptr, SettingsFile().c_str());
                    for (int i = 0; i < kTools; i++) SendMessageW(g_host, FP_BIND, i, 0);
                    WritePrivateProfileStringW(L"apps", nullptr, nullptr, SettingsFile().c_str());
                    if (g_paused) PauseEffects();
                    values.clear();
                    LoadSettings(), Theme();
                    g_reload = g_wishes = g_screenChanged = true;
                    SetEvent(g_wake);
                }
                break;
        }
        dirty = true;
    }

    static POINT MessageAt() {
        DWORD at = GetMessagePos();
        return {GET_X_LPARAM(at), GET_Y_LPARAM(at)};
    }

    LRESULT Handle(UINT message, WPARAM wp, LPARAM lp) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        switch (message) {
            case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
                listening = -1;
                SetCapture(window);
                GetWindowRect(window, &held);
                // where it was pressed, not where the mouse has got to since
                grip = MessageAt();
                edge = EdgeAt(p), pressed = edge ? 0 : Find(p), moving = !edge && !pressed;
                if (moving && message == WM_LBUTTONDBLCLK && p.y < kHead * scale) { moving = false; ReleaseCapture(); Zoom(); return 0; }
                if (auto* r = pressed >= kOption && pressed < kOption * 20 ? RowOf(pressed) : nullptr; r && r->kind == kSlider) Pull(p);
                dirty = true;
                return 0;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, window, 0};
                TrackMouseEvent(&t);
                inside = true;
                POINT now = MessageAt();
                int dx = now.x - grip.x, dy = now.y - grip.y;
                if (moving) {
                    if (big && hypot(dx, dy) < 6) return 0;
                    if (big) {  // pulled off: small again, below the mouse
                        float part = (float)(grip.x - held.left) / (held.right - held.left);
                        int w = normal.right - normal.left, h = normal.bottom - normal.top;
                        held = {grip.x - (int)(w * part), held.top, 0, 0}, held.right = held.left + w, held.bottom = held.top + h;
                        big = false;
                        SetWindowPos(window, nullptr, held.left + dx, held.top + dy, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
                        Size_();
                        return 0;
                    }
                    Shift(held.left + dx, held.top + dy);
                    return 0;
                }
                if (edge) {
                    RECT r = held;
                    int w = (int)(660 * scale), h = (int)(400 * scale);
                    if (edge & 1) r.left = std::min(held.left + (LONG)dx, r.right - w);
                    if (edge & 4) r.right = std::max(held.right + (LONG)dx, r.left + w);
                    if (edge & 2) r.top = std::min(held.top + (LONG)dy, r.bottom - h);
                    if (edge & 8) r.bottom = std::max(held.bottom + (LONG)dy, r.top + h);
                    big = false;
                    SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
                    Size_();
                    return 0;
                }
                if (auto* r = pressed >= kOption && pressed < kOption * 20 ? RowOf(pressed) : nullptr; r && r->kind == kSlider) { Pull(p); return 0; }
                int over = EdgeAt(p) ? 0 : Find(p);
                if (over != hover) hover = over, dirty = true;
                return 0;
            }
            case WM_MOUSELEAVE: inside = false; if (hover) hover = 0, dirty = true; return 0;
            case WM_LBUTTONUP: {
                if (moving || edge) Handle(WM_MOUSEMOVE, wp, lp);  // it ends where it was let go
                int id = pressed;
                auto* r = id >= kOption && id < kOption * 20 ? RowOf(id) : nullptr;
                if (r && r->kind == kSlider) Put(*r, Value(*r));
                pressed = 0, moving = false, edge = 0, dirty = true;
                ReleaseCapture();
                if (id && !(r && r->kind == kSlider) && Find(p) == id) Use(id);
                return 0;
            }
            case WM_CAPTURECHANGED: if (pressed || moving || edge) pressed = 0, moving = false, edge = 0, dirty = true; return 0;
            case WM_MOUSEWHEEL: goal = std::clamp(goal - GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 90, 0.f, std::max(0.f, whole)), dirty = true; return 0;
            case WM_SETCURSOR: {
                if (LOWORD(lp) != HTCLIENT) break;
                GetCursorPos(&p), ScreenToClient(window, &p);
                int e = edge ? edge : EdgeAt(p);
                SetCursor(LoadCursorW(nullptr, e == 3 || e == 12 ? IDC_SIZENWSE : e == 6 || e == 9 ? IDC_SIZENESW : e & 5 ? IDC_SIZEWE : e ? IDC_SIZENS : !e && Find(p) && Find(p) != kOption + 90 ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            case WM_XBUTTONDOWN:
                if (listening >= 0) { Assign(HIWORD(wp) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2); return TRUE; }
                break;
            case WM_KEYDOWN:
                if (listening >= 0) {
                    if (wp == VK_ESCAPE) listening = -1, dirty = true;
                    else if (wp == VK_DELETE || wp == VK_BACK) Assign(0);
                    else if (wp >= '0' && ValidKey((int)wp)) Assign((int)wp);
                    return 0;
                }
                if (wp == VK_ESCAPE || (wp == 'W' && GetKeyState(VK_CONTROL) < 0)) Leave(true);
                else if (wp == 'M' && GetKeyState(VK_CONTROL) < 0) Leave(false);
                else if (wp == VK_UP || wp == VK_DOWN) Turn(page + (wp == VK_DOWN ? 1 : -1));
                return 0;
            case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) listening = -1; active = LOWORD(wp) != WA_INACTIVE, dirty = true; if (active && !wcscmp(Pages()[page].en, L"Apps") && !pressed) LoadApps(); return 0;
            case WM_SYSCOMMAND:
                if ((wp & 0xFFF0) == SC_MINIMIZE && !IsIconic(window)) { Leave(false); return 0; }
                if ((wp & 0xFFF0) == SC_MAXIMIZE) { Zoom(); return 0; }
                break;
            case WM_SIZE: if (wp == SIZE_RESTORED && IsWindowVisible(window)) openedAt = Now(), Size_(); return 0;
            case WM_SETTINGCHANGE: values.clear(), Theme(), dirty = true; return 0;
            case WM_DPICHANGED: {
                auto* r = (RECT*)lp;
                scale = HIWORD(wp) / 96.f;
                SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
                GetWindowRect(window, &held), GetCursorPos(&grip);
                Size_();
                return 0;
            }
            case WM_CLOSE: if (g_quit) DestroyWindow(window); else Leave(true); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(window, &ps);
                FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
                EndPaint(window, &ps);
                return 0;
            }
            case WM_DESTROY: g_panelGlass = nullptr, PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    // Both windows in one step
    void Shift(int x, int y) {
        int m = (int)lroundf(M * scale);
        HDWP all = BeginDeferWindowPos(2);
        constexpr UINT flags = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        if (all) all = DeferWindowPos(all, window, nullptr, x, y, 0, 0, flags);
        if (all) all = DeferWindowPos(all, glass, nullptr, x - m, y - m, 0, 0, flags);
        if (all) EndDeferWindowPos(all);
    }

    static LRESULT CALLBACK Proc(HWND w, UINT message, WPARAM wp, LPARAM lp) {
        auto* self = (Panel*)GetWindowLongPtrW(w, GWLP_USERDATA);
        return self && w == self->window ? self->Handle(message, wp, lp) : DefWindowProcW(w, message, wp, lp);
    }

   public:
    void Run() {
        HINSTANCE me = GetModuleHandleW(nullptr);
        WNDCLASSW k{};
        k.style = CS_DBLCLKS;
        k.hInstance = me;
        k.lpszClassName = kPanelClass;
        k.lpfnWndProc = Proc;
        k.hIcon = g_icon;
        RegisterClassW(&k);
        POINT at;
        GetCursorPos(&at);
        MONITORINFO mi{sizeof mi};
        HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
        GetMonitorInfoW(monitor, &mi);
        scale = GetDpiForSystem() / 96.f;
        int w = (int)(W * scale), h = std::min((int)(H * scale), (int)(mi.rcWork.bottom - mi.rcWork.top) - 40), x = (mi.rcWork.left + mi.rcWork.right - w) / 2, y = (mi.rcWork.top + mi.rcWork.bottom - h) / 2;
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, kPanelClass, L"Frost Pointer", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX, x, y, w, h, nullptr, nullptr, me, nullptr);
        if (window) glass = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kPanelClass, L"glass", WS_POPUP, x, y, 1, 1, window, nullptr, me, nullptr);
        if (!glass) { if (window) DestroyWindow(window); g_panel = nullptr; return; }
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)this);
        // the window that is clicked is as good as invisible; the glass above it lets every click through
        SetLayeredWindowAttributes(window, 0, 1, LWA_ALPHA);
        SetWindowDisplayAffinity(glass, WDA_EXCLUDEFROMCAPTURE);
        SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)g_icon), SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)g_icon);
        g_panelGlass = glass, g_panel = window;
        LoadSettings(), Theme();
        starts = StartsWithWindows();
        Size_();
        openedAt = tryAt = Now();
        ShowWindow(window, SW_SHOW);
        ToFront(window);
        for (MSG m; IsWindow(window);) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                if (m.message == WM_QUIT) goto done;
                TranslateMessage(&m), DispatchMessageW(&m);
            }
            bool live = Live();
            calm = !live, turns++;
            if (live) pace.Wait();
            else if (IsWindow(window)) MsgWaitForMultipleObjectsEx(0, nullptr, IsIconic(window) ? INFINITE : 40, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
    done:
        g_panel = nullptr;
        body.Free(), lens.Free(), tabs.Free(), FreeApps();
        if (section) SelectObject(memory, old), DeleteObject(section);
        if (memory) DeleteDC(memory);
    }
};

static void OpenPanel() {
    static std::atomic<bool> opening;
    if (HWND w = g_panel) {
        if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
        ToFront(w);
        return;
    }
    if (opening.exchange(true)) return;
    Aside([] {
        {
            auto panel = std::make_unique<Panel>();
            panel->Run();
        }
        _heapmin();
        opening = false;
    });
}
