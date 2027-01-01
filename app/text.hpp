#pragma once
// Copying text from the screen. Windows recognises it on this computer; the picture is not stored or sent

static std::wstring ReadText(const std::vector<DWORD>& pixels, int w, int h) {
    using namespace winrt::Windows::Media::Ocr;
    using namespace winrt::Windows::Graphics::Imaging;
    std::wstring best;
    try {
        // Include the margin in the engine limit, even for a selection across a 5K screen.
        int limit = (int)OcrEngine::MaxImageDimension();
        if (limit > 0 && std::max(w, h) > limit) {
            double scale = (double)limit / std::max(w, h);
            int x = std::max(1, (int)(w * scale)), y = std::max(1, (int)(h * scale));
            std::vector<DWORD> smaller((size_t)x * y);
            for (int j = 0; j < y; j++)
                for (int i = 0; i < x; i++)
                    smaller[(size_t)j * x + i] = pixels[((size_t)j * h / y) * w + (size_t)i * w / x];
            return ReadText(smaller, x, y);
        }
        winrt::Windows::Storage::Streams::DataWriter writer;
        writer.WriteBytes(winrt::array_view<const uint8_t>((const uint8_t*)pixels.data(), (uint32_t)(pixels.size() * 4)));
        auto picture = SoftwareBitmap::CreateCopyFromBuffer(writer.DetachBuffer(), BitmapPixelFormat::Bgra8, w, h, BitmapAlphaMode::Ignore);
        // One engine reads one language. Every installed one tries; the one that is at home with the letters it found wins
        double bestScore = 0;
        for (auto language : OcrEngine::AvailableRecognizerLanguages()) try {
            auto engine = OcrEngine::TryCreateFromLanguage(language);
            if (!engine) continue;
            auto result = engine.RecognizeAsync(picture).get();
            bool arabic = !_wcsnicmp(language.LanguageTag().c_str(), L"ar", 2);
            std::wstring text;
            double own = 0, all = 0;
            for (auto line : result.Lines()) {
                if (!text.empty()) text += L"\r\n";
                std::vector<std::wstring> words;
                int right = 0, left = 0;
                auto isArabic = [](const std::wstring& s) { return std::any_of(s.begin(), s.end(), [](WCHAR c) { return c >= 0x600 && c < 0x700; }); };
                for (auto word : line.Words()) words.push_back(std::wstring(word.Text())), (isArabic(words.back()) ? right : left)++;
                if (right && right >= left) {
                    // the words come as they stand on the screen, from left to right: turn the line, but not what is Latin in it
                    std::reverse(words.begin(), words.end());
                    for (auto i = words.begin(); i != words.end();) {
                        auto end = std::find_if(i, words.end(), isArabic);
                        std::reverse(i, end);
                        i = end == words.end() ? end : end + 1;
                    }
                }
                for (size_t i = 0; i < words.size(); i++) text += (i ? L" " : L"") + words[i];
            }
            for (WCHAR c : text) {
                bool letter = iswalpha(c), ar = c >= 0x600 && c < 0x700;
                all += letter;
                own += letter && (arabic ? ar : !ar);
            }
            double score = arabic ? (own > all * .25 ? own * 2 + all : all * .5) : all;
            if (!text.empty() && score + .1 > bestScore) bestScore = score + .1, best = text;
        } catch (...) {
            Log(L"One OCR language failed: %08X", (unsigned)winrt::to_hresult());
        }
    } catch (...) {
        Log(L"Reading text failed: %08X", (unsigned)winrt::to_hresult());
    }
    return best;
}

static bool CopyText(const std::wstring& text) {
    bool open = false;
    for (int i = 0; i < 10 && !(open = OpenClipboard(g_menuWindow)); i++) Sleep(15);
    if (!open) return false;
    EmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * 2);
    bool ok = false;
    if (memory) {
        memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * 2);
        GlobalUnlock(memory);
        ok = SetClipboardData(CF_UNICODETEXT, memory);
        if (!ok) GlobalFree(memory);
    }
    CloseClipboard();
    return ok;
}

static void ForceEnd(DWORD pid, const std::wstring& path) {
    // never Windows itself
    const WCHAR* name = wcsrchr(path.c_str(), L'\\');
    HANDLE process = nullptr;
    if (pid != GetCurrentProcessId() && name && _wcsicmp(name + 1, L"explorer.exe") && _wcsicmp(name + 1, L"ApplicationFrameHost.exe") && _wcsicmp(name + 1, L"windhawk.exe")) process = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    bool ok = process && TerminateProcess(process, 1);
    DWORD error = GetLastError();
    if (process) CloseHandle(process);
    Tell(ok, ok ? Say().killed : error == ERROR_ACCESS_DENIED ? Say().denied : Say().failed);
}
