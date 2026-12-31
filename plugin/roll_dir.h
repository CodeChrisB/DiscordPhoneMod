// The data folder of the runner the game runs in. The phone's photos are in <data>\<title>\storage\GA8*.
// Same file in browser, phone_discord and phone_background.
#pragma once
#include <windows.h>
#include <string>
static std::wstring roll_env(const wchar_t* name) {
    std::wstring s(32768, L'\0'); s.resize(GetEnvironmentVariableW(name, s.data(), (DWORD)s.size())); return s;
}
static bool roll_has_photos(const std::wstring& data) {
    WIN32_FIND_DATAW t, p; HANDLE h = FindFirstFileW((data + L"\\*").c_str(), &t); bool found = false;
    if (h == INVALID_HANDLE_VALUE) return false;
    do if (t.cFileName[0] != L'.' && t.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        HANDLE g = FindFirstFileW((data + L"\\" + t.cFileName + L"\\storage\\GA8*").c_str(), &p);
        if (g != INVALID_HANDLE_VALUE) { FindClose(g); found = true; }
    } while (!found && FindNextFileW(h, &t));
    FindClose(h); return found;
}
// test = environment variable with a test's folder. The first folder with photos wins, this runner's own ones come first. "" = no photos anywhere.
// ponytail: a data folder set only in lmb.toml or victory.toml, without a variable, is not read; add that if somebody has it
static std::wstring roll_dir(const wchar_t* test) {
    if (std::wstring t = roll_env(test); !t.empty()) return t;
    for (auto [name, sub] : {std::pair{L"LARP_DATA_DIR", L""}, {L"DARNER_DATA_DIR", L""}, {L"DARNER_HOME", L"\\data"}, {L"VICTORY_DATA_DIR", L""}, {L"HUSTLER_AMD_HOME", L"\\data"}})  // set by the launchers, also for portable installs
        if (std::wstring d = roll_env(name); !d.empty() && roll_has_photos(d + sub)) return d + sub;
    wchar_t p[MAX_PATH] = {}; GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring exe = p, dir = exe.substr(0, exe.find_last_of(L'\\')), name = exe.substr(dir.size() + 1), local = roll_env(L"LOCALAPPDATA") + L"\\", roaming = roll_env(L"APPDATA") + L"\\";
    size_t n = 0; while (n < name.size() && iswalpha(name[n])) n++;  // larp.exe -> larp, darner-native.exe -> darner
    for (const std::wstring& d : {dir + L"\\data", dir.substr(0, dir.find_last_of(L'\\')) + L"\\data", local + name.substr(0, n) + L"\\data", roaming + L"app.skuza.vodka\\data", roaming + L"app.tequila.launcher\\data",
                                  local + L"larp\\data", local + L"darner\\data", local + L"victory\\data", local + L"VIctoryBogdy\\data", local + L"ReVIctory\\data", local + L"Hustler\\data", local + L"HustlerAMD\\data", local + L"Vesper\\data", local + L"larpslop\\data"})
        if (roll_has_photos(d)) return d;
    return L"";
}
