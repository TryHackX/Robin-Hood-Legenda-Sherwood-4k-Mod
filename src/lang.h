#pragma once

// The language of the mod's own texts (1.4.1): the F10 panel and its co-op page, the notices and status lines on the
// screen, the rows the mod adds to the game's key screen (Options -> Keyboard), the message boxes. Polish or English:
// [Display] Language of SherwoodFix.ini - auto (the default: as the game's own language - its language folder 1045 =
// Polish, any other = English), pl or en - or the F10 row "JEZYK MODA / MOD LANGUAGE" (it applies at once). Every text
// keeps both versions at its call site: Lang::T("<Polish>", "<English>"). The log stays English.
namespace Lang {
    void Init();                         // once, after SherwoodConfig is loaded, before any text is produced
    bool English();                      // any thread
    int  Setting();                      // 0 auto, 1 pl, 2 en (what the INI / F10 holds)
    void SetSetting(int s);              // F10: applies at once (auto resolved again); logged
    const char* GameLanguageFolder();    // e.g. "1045", "-" when none was found (for the log / the F10 value)

    inline const char* T(const char* pl, const char* en) { return English() ? en : pl; }
    inline const wchar_t* T(const wchar_t* pl, const wchar_t* en) { return English() ? en : pl; }
}
