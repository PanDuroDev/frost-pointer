#pragma once

namespace Updates {
static DWORD guard, restart;
static bool restarted;
static HANDLE stop, install, worker;
static bool background;
static std::mutex lock;

static std::wstring EventName(PCWSTR prefix, DWORD id) {
    return std::wstring(L"Local\\Frost") + prefix + std::to_wstring(id);
}

static void Init(DWORD parent, DWORD helper, bool afterUpdate) {
    guard = parent;
    restarted = afterUpdate;
    restart = helper;
    install = CreateEventW(nullptr, FALSE, FALSE, EventName(L"Install", GetCurrentProcessId()).c_str());
    if (restart) stop = CreateEventW(nullptr, FALSE, FALSE, EventName(L"Stop", restart).c_str());
}

static void Ready() {
    if (!restart) return;
    if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, EventName(L"Ready", restart).c_str())) {
        SetEvent(event);
        CloseHandle(event);
    }
}

static bool Check(bool automatic) {
    std::lock_guard<std::mutex> hold(lock);
    if (worker) {
        if (WaitForSingleObject(worker, 0) != WAIT_OBJECT_0) return false;
        CloseHandle(worker);
        worker = nullptr;
    }
#ifdef FROST_UPDATE_FIXTURE
    if (!guard) return FixtureCheck(automatic);
#endif
    if (!install || !guard) return false;
    WCHAR dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    std::wstring exe = std::wstring(dir) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    // Only numeric values and the compiled version enter the command. Paths come from process handles.
    std::wstring line = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
        L"$current='" FP_VERSION L"';$appId=" + std::to_wstring(GetCurrentProcessId()) +
        L";$guardId=" + std::to_wstring(guard) + L";$automatic=" + std::to_wstring(automatic) +
        L";$arabic=" + std::to_wstring(UseArabic()) + L";"
#include "update.inc"
#ifdef FROST_UPDATE_FIXTURE
#include "../tests/fixture.inc"
#endif
        L"Update-Frost\"";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    background = automatic;
    worker = pi.hProcess;
    return true;
}

static bool Closing() {
    if (stop && WaitForSingleObject(stop, 0) == WAIT_OBJECT_0) return true;
    if (!install || WaitForSingleObject(install, 0) != WAIT_OBJECT_0) return false;
    std::lock_guard<std::mutex> hold(lock);
#ifndef FROST_UPDATE_FIXTURE
    if (background && Setting(L"autoUpdate", 0) != 1) return false;
#endif
    return worker && WaitForSingleObject(worker, 0) == WAIT_TIMEOUT;
}
}
