#include "lang.h"
#include "config.h"
#include "logger.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

// See lang.h.
namespace Lang {
namespace {
    std::atomic<bool> g_english{ false };       // Polish until Init (no text is made before it)
    std::atomic<int>  g_setting{ 0 };
    bool g_gamePolish = true;                   // the game's language folder is 1045 (Init only; read afterwards)
    char g_folder[40] = "-";                    // the game's language folder (Init only)

    const char* SettingName(int s) { return s == 1 ? "pl" : (s == 2 ? "en" : "auto"); }

    bool Resolve(int s) { return s == 2 || (s == 0 && !g_gamePolish); }

    bool IsDir(const std::wstring& p) {
        const DWORD a = GetFileAttributesW(p.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
    }

    // The language folder as Game.exe finds it (0x004090DE) - the steps of coop_valid.cpp FindLanguage (the co-op data
    // manifest keeps its own copy): HKLM\Software\Spellbound Software\Robin Hood 1.0, value "Language", when that folder
    // exists in the game folder; else the first of the game's list that exists. Read once - the folder never changes
    // while the game runs.
    void FindGameLanguage() {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (wchar_t* slash = std::wcsrchr(path, L'\\')) *slash = 0;
        const std::wstring dir = path;
        wchar_t value[32] = {};
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Spellbound Software\\Robin Hood 1.0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
            DWORD type = 0, size = sizeof(value) - sizeof(wchar_t);
            if (RegQueryValueExW(k, L"Language", nullptr, &type, reinterpret_cast<BYTE*>(value), &size) != ERROR_SUCCESS || type != REG_SZ) value[0] = 0;
            RegCloseKey(k);
        }
        static const wchar_t* const kList[] = { L"0000", L"1054", L"2052", L"1042", L"1028", L"1046", L"1045", L"1029", L"1041", L"1049",
                                                L"3082", L"2070", L"1040", L"1036", L"2047", L"1031" };
        const wchar_t* pick = nullptr;
        if (value[0] && IsDir(dir + L"\\" + value)) pick = value;
        for (const wchar_t* c : kList) {
            if (pick) break;
            if (IsDir(dir + L"\\" + c)) pick = c;
        }
        if (!pick) {
            g_gamePolish = false;
            std::snprintf(g_folder, sizeof(g_folder), "-");
            return;
        }
        g_gamePolish = _wtoi(pick) == 1045;
        if (!WideCharToMultiByte(CP_UTF8, 0, pick, -1, g_folder, sizeof(g_folder), nullptr, nullptr)) {
            std::snprintf(g_folder, sizeof(g_folder), "?");
        }
    }
}

void Init() {
    FindGameLanguage();
    const int s = SherwoodConfig::Get().language;
    g_setting.store(s >= 0 && s <= 2 ? s : 0);
    g_english.store(Resolve(g_setting.load()));
    Logger::Info("Lang: the mod's texts in %s ([Display] Language=%s; the game's language folder %s%s).", English() ? "English" : "Polish",
                 SettingName(g_setting.load()), g_folder, g_gamePolish ? " = Polish" : "");
}

bool English() {
    return g_english.load(std::memory_order_relaxed);
}

int Setting() {
    return g_setting.load(std::memory_order_relaxed);
}

void SetSetting(int s) {
    if (s < 0 || s > 2) s = 0;
    g_setting.store(s);
    g_english.store(Resolve(s));
    Logger::Info("Lang: [Display] Language=%s (settings panel) - the mod's texts in %s from now on.", SettingName(s),
                 English() ? "English" : "Polish");
}

const char* GameLanguageFolder() {
    return g_folder;
}

} // namespace Lang
