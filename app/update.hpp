#pragma once
// New versions from the project's own releases. The program loads the file itself and checks it; the copy that waits for it puts
// it in place, starts it, and goes back to the old one if the new one does not get as far as showing its pointers.

#include <bcrypt.h>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>

namespace Updates {

static constexpr WCHAR kLatest[] = L"https://api.github.com/repos/PanDuroDev/frost-pointer/releases/latest";
static constexpr WCHAR kFiles[] = L"https://github.com/PanDuroDev/frost-pointer/releases/download/";
static constexpr WCHAR kFile[] = L"frost-pointer.exe";
static constexpr size_t kMost = 50 << 20;

enum { sRest, sLooking, sNewest, sFound, sLoading, sLeaving, sNoNet, sNoFile, sNoRoom };
struct Release { int version = 0; std::wstring tag, url, digest; size_t size = 0; };

static std::atomic<int> state{sRest}, part{0};  // part: how much of the file is there, in percent
static std::mutex lock;
static Release found;
static DWORD waiter, told;  // the copy that waits for this one; whom to tell that everything works

// 1.2.3 as one number, 0: that is no version
static int Number(const std::wstring& s) {
    int v[3] = {0, 0, 0}, n = 0, digits = 0;
    for (WCHAR c : s) {
        if (c == L'.') { if (!digits || ++n > 2) return 0; digits = 0; }
        else if (c >= L'0' && c <= L'9' && digits < 3 && !(digits == 1 && !v[n])) v[n] = v[n] * 10 + (c - L'0'), digits++;
        else return 0;
    }
    return n == 2 && digits ? v[0] * 1000000 + v[1] * 1000 + v[2] : 0;
}

// What GitHub says about the newest release. False: it is not what one of ours looks like
static bool Read(const std::string& text, Release& r) {
    try {
        using namespace winrt::Windows::Data::Json;
        JsonObject all{nullptr};
        if (!JsonObject::TryParse(winrt::to_hstring(text), all)) return false;
        if (all.GetNamedBoolean(L"draft") || all.GetNamedBoolean(L"prerelease")) return false;
        r.tag = all.GetNamedString(L"tag_name").c_str();
        if (r.tag.empty() || r.tag[0] != L'v' || !(r.version = Number(r.tag.substr(1)))) return false;
        int count = 0;
        for (auto const& one : all.GetNamedArray(L"assets")) {
            auto file = one.GetObject();
            if (file.GetNamedString(L"name") != kFile) continue;
            count++;
            if (file.GetNamedString(L"state") != L"uploaded") return false;
            r.url = file.GetNamedString(L"browser_download_url").c_str();
            r.digest = file.GetNamedString(L"digest").c_str();
            double size = file.GetNamedNumber(L"size");
            if (size < 1024 || size > kMost) return false;
            r.size = (size_t)size;
        }
        return count == 1 && r.url == kFiles + r.tag + L"/" + kFile && r.digest.size() == 71 && !r.digest.compare(0, 7, L"sha256:");
    } catch (...) {
        return false;
    }
}

static std::wstring Digest(const std::vector<BYTE>& data) {
    BYTE hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), hash, sizeof hash)) return {};
    std::wstring s = L"sha256:";
    for (BYTE b : hash) s += L"0123456789abcdef"[b >> 4], s += L"0123456789abcdef"[b & 15];
    return s;
}

// Exactly the file the release names, and a program for this kind of computer
static bool Right(const std::vector<BYTE>& data, const Release& r) {
    if (data.size() != r.size || data.size() < 1024 || Digest(data) != r.digest || data[0] != 'M' || data[1] != 'Z') return false;
    DWORD at;
    memcpy(&at, &data[60], 4);
    if (at > data.size() - 6 || memcmp(&data[at], "PE\0\0", 4)) return false;
    return data[at + 4] == 0x64 && data[at + 5] == 0x86;
}

// Only over https; what it is sent on to has to be https too
static bool Load(const std::wstring& url, size_t most, std::vector<BYTE>& out, bool counts) {
    struct Handle { HINTERNET h; ~Handle() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() const { return h; } };
    URL_COMPONENTS u{sizeof u};
    WCHAR host[200];
    u.lpszHostName = host, u.dwHostNameLength = ARRAYSIZE(host), u.dwUrlPathLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return false;
    Handle net{WinHttpOpen(L"Frost Pointer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!net) return false;
    WinHttpSetTimeouts(net, 10000, 10000, 15000, 20000);
    Handle to{WinHttpConnect(net, host, u.nPort, 0)};
    Handle ask{to ? WinHttpOpenRequest(to, L"GET", u.lpszUrlPath, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr};
    DWORD code = 0, size = sizeof code;
    if (!ask || !WinHttpSendRequest(ask, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(ask, nullptr) ||
        !WinHttpQueryHeaders(ask, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &size, nullptr) || code != 200) return false;
    out.clear();
    BYTE some[16384];
    for (DWORD got = 0; !g_quit;) {
        if (!WinHttpReadData(ask, some, sizeof some, &got)) return false;
        if (!got) return true;
        if (out.size() + got > most) return false;
        out.insert(out.end(), some, some + got);
        if (counts) part = (int)(out.size() * 100 / most);
    }
    return false;
}
static bool (*Get)(const std::wstring&, size_t, std::vector<BYTE>&, bool) = Load;  // the tests bring their own

static std::wstring EventName(PCWSTR what, DWORD id) { return std::wstring(L"Local\\Frost") + what + std::to_wstring(id); }

static void Signal(PCWSTR what, DWORD id) {
    if (HANDLE e = id ? OpenEventW(EVENT_MODIFY_STATE, FALSE, EventName(what, id).c_str()) : nullptr) SetEvent(e), CloseHandle(e);
}

static bool Busy() { int s = state; return s == sLooking || s == sLoading || s == sLeaving; }

// The file beside this one, then this program ends and the copy that waits does the rest
static void Install(const Release& r) {
    state = sLoading, part = 0;
    std::vector<BYTE> data;
    if (!Get(r.url, r.size, data, true)) { state = sNoNet; return; }
    if (!Right(data, r)) { state = sNoFile; return; }
    std::wstring file = Myself() + L".new";
    HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD wrote = 0;
    bool good = out != INVALID_HANDLE_VALUE && WriteFile(out, data.data(), (DWORD)data.size(), &wrote, nullptr) && wrote == data.size() && FlushFileBuffers(out);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!good || !waiter) { DeleteFileW(file.c_str()); state = sNoRoom; return; }
    // one that did not work is not tried again by itself
    WritePrivateProfileStringW(L"frost", L"updateTried", std::to_wstring(r.version).c_str(), SettingsFile().c_str());
    state = sLeaving;
    Signal(L"Install", waiter);
    Quit();
}

// Looks whether there is a newer one. `install`: and takes it
static void Look(bool install) {
    std::vector<BYTE> data;
    Release r;
    if (!Get(kLatest, 4 << 20, data, false)) { state = sNoNet; return; }
    if (!Read(std::string(data.begin(), data.end()), r)) { state = sNoFile; return; }
    if (r.version <= Number(FP_VERSION)) { state = sNewest; return; }
    { std::lock_guard hold(lock); found = r; }
    state = sFound;
    if (install && Setting(L"updateTried", 0) != r.version) Install(r);
}

static void Check(bool install) {
    if (Busy()) return;
    state = sLooking;
    Aside([install] { Look(install); });
}

static void Take() {
    Release r;
    { std::lock_guard hold(lock); r = found; }
    int is = sFound;
    if (state.compare_exchange_strong(is, sLoading)) Aside([r] { Install(r); });
}

// The pointers are there: the old version is not needed any more
static void Started() {
    Signal(L"Ready", told);
    std::wstring path = Myself();
    Aside([path] {
        DeleteFileW((path + L".new").c_str());
        // the copy that has waited for the old one may still be about to end
        for (int i = 0; i < 40 && !DeleteFileW((path + L".old").c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(250);
    });
    if (Setting(L"autoUpdate", 0) && !told) Check(true);
}

static HANDLE Run(const std::wstring& path, DWORD me) {
    std::wstring line = L"\"" + path + L"\" --updated " + std::to_wstring(me);
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

// In the copy that waits, when the program has ended. A program that runs can be renamed, only not deleted
static void Replace(const std::wstring& path) {
    std::wstring fresh = path + L".new", old = path + L".old";
    DeleteFileW(old.c_str());
    bool moved = MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_WRITE_THROUGH);
    if (!moved || !MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
        if (moved) MoveFileExW(old.c_str(), path.c_str(), 0);
        DeleteFileW(fresh.c_str());
    } else {
        DWORD me = GetCurrentProcessId();
        HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, EventName(L"Ready", me).c_str()), next = Run(path, me);
        HANDLE both[2] = {ready, next};
        // ended before it was ready: the old one comes back. One that is only slow is left alone
        bool dead = !next || WaitForMultipleObjects(2, both, FALSE, 60000) == WAIT_OBJECT_0 + 1;
        if (next) CloseHandle(next);
        CloseHandle(ready);
        if (!dead) return;
        for (int i = 0; i < 20 && !DeleteFileW(path.c_str()); i++) Sleep(100);
        MoveFileExW(old.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    if (HANDLE again = Run(path, 0)) CloseHandle(again);
}

}  // namespace Updates
