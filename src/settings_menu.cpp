#include "settings_menu.h"
#include "config.h"
#include "input_fix.h"
#include "key_dialog.h"
#include "logger.h"
#include "mod_keys.h"
#include "ui_scale.h"
#include "view_zoom.h"
#include "window_manager.h"
#include "ddm/ddm_blit.h"
#include "ddm/ddm_hd.h"
#if SHERWOODFIX_COOP
#include "coop/coop_ui.h"       // WP-50: the page "KOOPERACJA" (co-op builds only)
#endif

#include <MinHook.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// See settings_menu.h.
namespace SettingsMenu {
namespace {
    std::atomic<bool> g_open{ false };
    std::atomic<int>  g_leftClicks{ 0 };     // input thread -> main thread
    std::atomic<int>  g_rightClicks{ 0 };
    std::atomic<int>  g_testCmd{ 0 };        // test harness -> main thread (one at a time)

    // main thread
    int g_sel = 0;
    struct Row { int l, t, r, b; };
    Row g_rows[32];
    int g_rowCount = 0;

    constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;
    bool InMission() {
        return *reinterpret_cast<void* const*>(kAddrEnginePtr) != nullptr;
    }

    // ---- the options --------------------------------------------------------------------
    enum Item {
        kHdBackground, kHdSprites, kBetween, kSmoothSprites, kWater,
        kUiScale, kMap, kMapDrag, kMapSize, kMapPicture, kSmoothZoom, kZoomStep, kZoomMax, kMenuZoom, kHdMenu,
        kVSync, kFilter, kScroll, kFps, kMouse,
        kKeyPanel, kKeyHdToggle, kKeyHdNext, kKeyHdPrev, kKeyBetween,     // ModKeys order
        kQuickSave, kQuickLoad, kKeyReset,
        kItemCount
    };
#if SHERWOODFIX_COOP
    // WP-50: a co-op build's first page has one row more - "KOOPERACJA", the way to the second page (coop_ui); the public
    // build's panel is the first page alone, as before
    constexpr int kCoopEntry = kItemCount;
    constexpr int kMainRows = kItemCount + 1;
    int g_page = 0;                             // 0 the mod's settings, 1 "KOOPERACJA" (main thread)
    int g_coopSel = 1;                          // the second page's selection (its row 1: the role)
    // a text row of the second page being typed: the keys going down reach it from the input thread (Hook_ProcessInputEvent)
    // through this ring - one writer, one reader
    std::atomic<bool>     g_textOn{ false };
    std::atomic<bool>     g_enterArmed{ true }; // false while the Enter that began the editing is still down
    std::atomic<int>      g_textRing[32];
    std::atomic<unsigned> g_textHead{ 0 }, g_textTail{ 0 };

    void PushText(int dik) {                    // input thread
        if ((dik == 0x1C || dik == 0x9C) && !g_enterArmed.load(std::memory_order_relaxed)) return;
        const unsigned head = g_textHead.load(std::memory_order_relaxed);
        if (head - g_textTail.load(std::memory_order_acquire) >= 32u) return;
        g_textRing[head % 32u].store(dik, std::memory_order_relaxed);
        g_textHead.store(head + 1u, std::memory_order_release);
    }
    int PopText() {                             // main thread; -1 = none
        const unsigned tail = g_textTail.load(std::memory_order_relaxed);
        if (tail == g_textHead.load(std::memory_order_acquire)) return -1;
        const int dik = g_textRing[tail % 32u].load(std::memory_order_relaxed);
        g_textTail.store(tail + 1u, std::memory_order_release);
        return dik;
    }
    void PageStep(int row, int dir, bool byEnter);      // below (it needs the key states)
#else
    constexpr int kMainRows = kItemCount;
#endif

    // the mod's key a row sets (-1: none)
    int KeyAction(int id) {
        return (id >= kKeyPanel && id <= kKeyBetween) ? id - kKeyPanel : -1;
    }

    std::string KeyText(int dik) {
        char name[32];
        ModKeys::Name(dik, name, sizeof(name));
        return name;
    }

    // a key row waiting for its key (the panel's own capture), and a short word on a row after a refused key
    std::atomic<int> g_capture{ -1 };        // row id; set and cleared on the main thread
    std::atomic<int> g_captured{ -1 };       // the scan code pressed meanwhile (input thread -> main thread)
    int   g_msgRow = -1;
    char  g_msg[64] = {};
    DWORD g_msgUntil = 0;

    const char* Label(int id) {
        static char hd[64], between[64];
        switch (id) {
            case kHdBackground:
                std::snprintf(hd, sizeof(hd), "TLO HD - WARIANT (%s %s %s)", KeyText(ModKeys::Dik(ModKeys::kHdPrev)).c_str(),
                              KeyText(ModKeys::Dik(ModKeys::kHdNext)).c_str(), KeyText(ModKeys::Dik(ModKeys::kHdToggle)).c_str());
                return hd;
            case kHdSprites:     return "POSTACIE I OBIEKTY HD";
            case kBetween:
                std::snprintf(between, sizeof(between), "KLATKI POSREDNIE ANIMACJI (%s)", KeyText(ModKeys::Dik(ModKeys::kBetween)).c_str());
                return between;
            case kSmoothSprites: return "WYGLADZANIE OBIEKTOW BEZ HD";
            case kWater:         return "WODA NA TLE HD";
            case kUiScale:       return "INTERFEJS W MISJI";
            case kMap:           return "MINIMAPA";
            case kMapDrag:       return "MINIMAPA - PRZECIAGANIE LEWYM";
            case kMapSize:       return "MINIMAPA - WIELKOSC";
            case kMapPicture:    return "MINIMAPA - OBRAZ";
            case kSmoothZoom:    return "PLYNNY ZOOM (LUPA)";
            case kZoomStep:      return "KROK ZOOMU";
            case kZoomMax:       return "NAJWIEKSZE PRZYBLIZENIE";
            case kMenuZoom:      return "MENU I OKNA GRY";
            case kHdMenu:        return "MENU W HD (TLA, NAPISY)";
            case kVSync:         return "SYNCHRONIZACJA PIONOWA (VSYNC)";
            case kFilter:        return "FILTR SKALOWANIA OBRAZU";
            case kScroll:        return "PLYNNE PRZEWIJANIE MAPY";
            case kFps:           return "LICZNIK FPS";
            case kMouse:         return "PREDKOSC KURSORA";
            case kKeyPanel:
            case kKeyHdToggle:
            case kKeyHdNext:
            case kKeyHdPrev:
            case kKeyBetween:    return ModKeys::PanelLabel(KeyAction(id));
            case kQuickSave:     return "KLAWISZ SZYBKIEGO ZAPISU";
            case kQuickLoad:     return "KLAWISZ SZYBKIEGO ODCZYTU";
            case kKeyReset:      return "KLAWISZE - PRZYWROC DOMYSLNE";
#if SHERWOODFIX_COOP
            case kCoopEntry:     return "KOOPERACJA (GRA WE DWOJE) - STRONA 2";
#endif
            default:             return "";
        }
    }

    // why an option cannot be changed now (nullptr: it can)
    const char* Unavailable(int id) {
        const auto& cfg = SherwoodConfig::Get();
        switch (id) {
            case kHdBackground:
                if (!cfg.hdBackgrounds) return "WYLACZONE W INI (HDBACKGROUNDS=0)";
                return InMission() ? nullptr : "ZMIANA TYLKO W MISJI";
            case kBetween:
                return InMission() ? nullptr : "ZMIANA TYLKO W MISJI";
            case kUiScale:
                return UiScale::InterfaceScaleAvailable() ? nullptr : "OD SZEROKOSCI OBRAZU 2048";
            case kMap:
                if (!UiScale::InterfaceScaleAvailable()) return "OD SZEROKOSCI OBRAZU 2048";
                return UiScale::InterfaceScaled() ? nullptr : "TYLKO Z INTERFEJSEM 2X";
            case kMapDrag:
                return UiScale::MapDragAvailable() ? nullptr : "NIEZNANA WERSJA GRY";
            case kMapSize:
            case kMapPicture:
                if (!UiScale::InterfaceScaleAvailable()) return "OD SZEROKOSCI OBRAZU 2048";
                return UiScale::InterfaceScaled() ? nullptr : "TYLKO Z INTERFEJSEM 2X";
            case kSmoothZoom:
                return ViewZoom::Installed() ? nullptr : "TYLKO W TRYBIE HD (SZEROKOSC OD 2048)";
            case kZoomStep:
            case kZoomMax:
                if (!ViewZoom::Installed()) return "TYLKO W TRYBIE HD (SZEROKOSC OD 2048)";
                return ViewZoom::Enabled() ? nullptr : "TYLKO Z PLYNNYM ZOOMEM";
            case kMenuZoom:
                return UiScale::MenuZoomAvailable() ? nullptr : "TYLKO Z DIRECT3D 11";
            case kHdMenu:
                return UiScale::MenuZoomOn() ? nullptr : "TYLKO Z MENU NA CALY EKRAN";
            default:
                return nullptr;
        }
    }

    // quick save / load keys to choose from (-1 = as in the game's own key settings, 0 = none; DirectInput
    // codes: F1..F12, Insert, Delete, Home, End, Page Up, Page Down, Pause) - any other key via the INI
    constexpr int kQuickKeys[] = { -1, 0, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,
                                   0xD2, 0xD3, 0xC7, 0xCF, 0xC9, 0xD1, 0xC5 };
    constexpr int kQuickKeyCount = static_cast<int>(sizeof(kQuickKeys) / sizeof(kQuickKeys[0]));

    void QuickKeyText(int value, bool load, char* out, int n) {
        if (value == 0) { std::snprintf(out, n, "BRAK"); return; }
        if (value < 0) {
            const int game = InputFix::GameQuickKey(load);
            const char* name = game > 0 ? SherwoodConfig::KeyName(game) : nullptr;
            if (name) std::snprintf(out, n, "JAK W OPCJACH GRY (%s)", name);
            else if (game == 0) std::snprintf(out, n, "JAK W OPCJACH GRY (BRAK)");
            else std::snprintf(out, n, "JAK W OPCJACH GRY");
            return;
        }
        const char* name = SherwoodConfig::KeyName(value);
        if (name) std::snprintf(out, n, "%s", name);
        else std::snprintf(out, n, "KOD 0X%02X", value);
    }

    // the next key of the list that clashes with nothing (the mod's F6..F10, the other quick key, the game's
    // other actions); "none" always fits
    int NextQuickKey(int value, int dir, bool load) {
        int index = -1;
        for (int i = 0; i < kQuickKeyCount; ++i) {
            if (kQuickKeys[i] == value) index = i;
        }
        if (index < 0) index = 0;
        for (int tries = 0; tries < kQuickKeyCount; ++tries) {
            index = ((index + dir) % kQuickKeyCount + kQuickKeyCount) % kQuickKeyCount;
            const int key = kQuickKeys[index];
            const int effective = key < 0 ? InputFix::GameQuickKey(load) : key;
            if (effective <= 0 || !InputFix::QuickKeyClash(effective, load)) return key;
        }
        return 0;
    }

    // the opened map's sizes (MapScale, percent): the classic one (as the rest of the interface) and more
    // (user 2026-11-18: "three sizes and the classic", then "and x5")
    constexpr int kMapScales[] = { 200, 250, 300, 500, 150 };
    constexpr int kMapScaleCount = static_cast<int>(sizeof(kMapScales) / sizeof(kMapScales[0]));

    void MapSizeText(int percent, char* out, int n) {
        const char* name = percent == 200 ? "KLASYCZNA" : percent == 150 ? "MNIEJSZA" : percent == 250 ? "WIEKSZA" :
                           percent == 300 ? "DUZA" : percent == 500 ? "BARDZO DUZA" : "Z INI";
        if (percent % 100 == 0) std::snprintf(out, n, "%s (%dX)", name, percent / 100);
        else std::snprintf(out, n, "%s (%d.%dX)", name, percent / 100, (percent % 100) / 10);
    }

    constexpr int kMouseSteps[] = { 0, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 175, 200 };
    constexpr int kMouseStepCount = static_cast<int>(sizeof(kMouseSteps) / sizeof(kMouseSteps[0]));

    void ValueText(int id, char* out, int n) {
        const auto& cfg = SherwoodConfig::Get();
        auto yesNo = [&](bool v) { std::snprintf(out, n, "%s", v ? "TAK" : "NIE"); };
        switch (id) {
            case kHdBackground: {
                const char* name = DDM::HD::CurrentVariantName();
                if (!name || !*name || !std::strcmp(name, "off")) {
                    std::snprintf(out, n, "WYLACZONE (ORYGINAL)");
                } else {
                    std::snprintf(out, n, "%s", name);
                }
                break;
            }
            case kHdSprites:     yesNo(cfg.hdSprites); break;
            case kBetween:       yesNo(DDM::HD::BetweenOn()); break;
            case kSmoothSprites: yesNo(cfg.smoothSprites); break;
            case kWater:
                std::snprintf(out, n, "%s", cfg.hdWater == 1 ? "NIERUCHOMA Z OBRAZU HD" :
                                            cfg.hdWater == 2 ? "HD Z FALAMI" :
                                            cfg.hdWater >= 3 ? "HD Z WIEKSZYMI FALAMI" : "ANIMACJA Z GRY (NISKA ROZDZ.)");
                break;
            case kUiScale:       std::snprintf(out, n, "%s", UiScale::InterfaceScaled() ? "2X WIEKSZY" : "ORYGINALNY"); break;
            case kMap:           std::snprintf(out, n, "%s", UiScale::MapInCorner() ? "PRAWY GORNY ROG" : "JAK W GRZE (U GORY)"); break;
            case kMapDrag:       std::snprintf(out, n, "%s", UiScale::MapDragCamera() ? "PRZESUWA KAMERE" : "PRZESUWA OKNO (JAK W GRZE)"); break;
            case kMapSize:       MapSizeText(cfg.mapScale, out, n); break;
            case kMapPicture:
                std::snprintf(out, n, "%s", cfg.minimapHd >= 3 ? "NOWY NA PERGAMINIE" : cfg.minimapHd == 2 ? "NOWY (Z TLA HD)" :
                                            cfg.minimapHd == 1 ? "KLASYCZNY POWIEKSZONY" : "KLASYCZNY");
                break;
            case kSmoothZoom:    std::snprintf(out, n, "%s", ViewZoom::Enabled() ? "TAK" : "NIE (TYLKO 1X I 2X)"); break;
            case kZoomStep:      std::snprintf(out, n, "%d%%", ViewZoom::StepPercent()); break;
            case kZoomMax:       std::snprintf(out, n, "%.1fX", ViewZoom::MaxPercent() / 100.0); break;
            case kMenuZoom:      std::snprintf(out, n, "%s", UiScale::MenuZoomOn() ? "NA CALY EKRAN" : "ORYGINALNE (MALE)"); break;
            case kHdMenu:
                std::snprintf(out, n, "%s", !cfg.hdMenu ? "NIE (ORYGINAL)" : (cfg.hdMenuRemake ? "TAK, TLA Z REMAKE GDY SA" : "TAK, TLA HD (AI)"));
                break;
            case kVSync:         yesNo(cfg.vsync); break;
            case kFilter:
                std::snprintf(out, n, "%s", cfg.shaderFilter == 0 ? "OSTRE PIKSELE" : (cfg.shaderFilter == 1 ? "OSTRY BILINEARNY" : "MIEKKI"));
                break;
            case kScroll:        yesNo(cfg.smoothCameraScroll); break;
            case kFps:           yesNo(cfg.showFPSOverlay); break;
            case kMouse:
                if (cfg.mouseSensitivity <= 0) std::snprintf(out, n, "AUTO");
                else std::snprintf(out, n, "%d%%", cfg.mouseSensitivity);
                break;
            case kQuickSave:     QuickKeyText(cfg.quickSaveKey, false, out, n); break;
            case kQuickLoad:     QuickKeyText(cfg.quickLoadKey, true, out, n); break;
            case kKeyPanel:
            case kKeyHdToggle:
            case kKeyHdNext:
            case kKeyHdPrev:
            case kKeyBetween:    std::snprintf(out, n, "%s", KeyText(ModKeys::Dik(KeyAction(id))).c_str()); break;
            case kKeyReset:      std::snprintf(out, n, "ENTER LUB KLIK"); break;
#if SHERWOODFIX_COOP
            case kCoopEntry: {
                char state[48];
                Coop::Ui::Summary(state, sizeof(state));
                std::snprintf(out, n, "%s  (TAB)", state);
                break;
            }
#endif
            default: out[0] = 0; break;
        }
        if (g_capture.load() == id) {
            std::snprintf(out, n, "NACISNIJ KLAWISZ (ESC - ANULUJ)");
        } else if (g_msgRow == id && GetTickCount() < g_msgUntil) {
            std::snprintf(out, n, "%s", g_msg);
        }
        for (char* p = out; *p; ++p) *p = static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
    }

    void ShowMessage(int row, const char* text) {
        g_msgRow = row;
        std::snprintf(g_msg, sizeof(g_msg), "%s", text);
        g_msgUntil = GetTickCount() + 2500;
    }

    // a key for one of the mod's actions, if nothing else has it (another of the mod's keys, one of the game's
    // actions; for the panel also not its own keys)
    void SetModKey(int id, int dik) {
        const int action = KeyAction(id);
        if (action < 0) return;
        if (dik == 0) {
            if (action == ModKeys::kPanel) { ShowMessage(id, "PANEL MUSI MIEC KLAWISZ"); return; }
            ModKeys::Set(action, 0);
            return;
        }
        if (ModKeys::ActionOf(dik, action) >= 0) { ShowMessage(id, "ZAJETY - INNY KLAWISZ MODA"); return; }
        if (InputFix::GameKeyUse(dik)) { ShowMessage(id, "ZAJETY - STEROWANIE GRY"); return; }
        if (action == ModKeys::kPanel && (dik == 0xC8 || dik == 0xD0 || dik == 0xCB || dik == 0xCD || dik == 0x1C)) {
            ShowMessage(id, "TEN KLAWISZ OBSLUGUJE PANEL");
            return;
        }
        ModKeys::Set(action, dik);
    }

    // the key pressed for a waiting row (main thread)
    void ApplyCapture(int dik) {
        const int id = g_capture.exchange(-1);
        if (id < 0 || dik <= 0) return;
        if (dik == 0x01) return;                    // Esc: as it was
        SetModKey(id, dik == 0xD3 ? 0 : dik);       // Delete: no key
    }

    void WriteIni(const char* section, const char* key, int value) {
        char text[16];
        std::snprintf(text, sizeof(text), "%d", value);
        WritePrivateProfileStringA(section, key, text, SherwoodConfig::Get().iniPath.c_str());
    }

    void Step(int id, int dir) {
        if (Unavailable(id)) return;
        auto& cfg = SherwoodConfig::Get();
        switch (id) {
            case kHdBackground:
                DDM::HD::RequestStep(dir);              // at the next game tick; remembered there
                break;
            case kHdSprites:
                cfg.hdSprites = !cfg.hdSprites;
                WriteIni("Display", "HDSprites", cfg.hdSprites ? 1 : 0);
                break;
            case kBetween:
                DDM::HD::RequestBetween(DDM::HD::BetweenOn() ? 0 : 1);   // at the next tick; remembered there
                break;
            case kSmoothSprites:
                cfg.smoothSprites = !cfg.smoothSprites;
                WriteIni("Display", "SmoothSprites", cfg.smoothSprites ? 1 : 0);
                break;
            case kWater: {
                // HD water with waves -> stronger waves -> the game's own frames -> still HD water
                static const int kOrder[4] = { 2, 3, 0, 1 };
                int at = 0;
                while (at < 4 && kOrder[at] != cfg.hdWater) ++at;
                cfg.hdWater = kOrder[((at < 4 ? at : 0) + (dir < 0 ? 3 : 1)) % 4];
                WriteIni("Display", "HDWater", cfg.hdWater);
                break;
            }
            case kUiScale: {
                const bool on = !UiScale::InterfaceScaled();
                UiScale::SetInterfaceScale(on);
                cfg.uiScale = on ? 2 : 0;
                WriteIni("Display", "UIScale", cfg.uiScale);
                break;
            }
            case kMap: {
                const bool corner = !UiScale::MapInCorner();
                UiScale::SetMapInCorner(corner);
                cfg.mapPosition = corner ? 1 : 0;
                WriteIni("Display", "MapPosition", cfg.mapPosition);
                break;
            }
            case kMapDrag: {
                const bool on = !UiScale::MapDragCamera();
                UiScale::SetMapDragCamera(on);
                cfg.mapDragCamera = on;
                WriteIni("Display", "MapDragCamera", on ? 1 : 0);
                break;
            }
            case kMapSize: {
                int i = -1;
                for (int k = 0; k < kMapScaleCount; ++k) if (kMapScales[k] == cfg.mapScale) i = k;
                i = i < 0 ? 0 : ((i + (dir < 0 ? kMapScaleCount - 1 : 1)) % kMapScaleCount);
                cfg.mapScale = kMapScales[i];
                UiScale::SetMapScale(cfg.mapScale);
                WriteIni("Display", "MapScale", cfg.mapScale);
                break;
            }
            case kMapPicture: {
                // new on parchment -> new -> classic upscaled -> classic
                cfg.minimapHd = ((cfg.minimapHd + (dir < 0 ? 1 : 3)) % 4);
                DDM::DropScaledPictures();      // the map's pictures made anew from the chosen kind
                WriteIni("Display", "MinimapHD", cfg.minimapHd);
                Logger::Info("Settings: map picture MinimapHD=%d (settings panel).", cfg.minimapHd);
                break;
            }
            case kSmoothZoom: {
                const bool on = !ViewZoom::Enabled();
                ViewZoom::SetEnabled(on);
                cfg.smoothZoom = on;
                WriteIni("Display", "SmoothZoom", on ? 1 : 0);
                break;
            }
            case kZoomStep: {
                static const int kSteps[] = { 110, 115, 125, 150, 200 };
                int i = 0;
                for (int k = 0; k < 5; ++k) if (kSteps[k] == ViewZoom::StepPercent()) i = k;
                i = ((i + dir) % 5 + 5) % 5;
                ViewZoom::SetStepPercent(kSteps[i]);
                cfg.zoomStep = kSteps[i];
                WriteIni("Display", "ZoomStep", cfg.zoomStep);
                break;
            }
            case kZoomMax: {
                static const int kMax[] = { 300, 400, 600, 800 };
                int i = 0;
                for (int k = 0; k < 4; ++k) if (kMax[k] == ViewZoom::MaxPercent()) i = k;
                i = ((i + dir) % 4 + 4) % 4;
                ViewZoom::SetMaxPercent(kMax[i]);
                cfg.zoomMax = kMax[i];
                WriteIni("Display", "ZoomMax", cfg.zoomMax);
                break;
            }
            case kMenuZoom: {
                const bool on = !UiScale::MenuZoomOn();
                UiScale::SetMenuZoom(on);
                cfg.menuZoom = on;
                WriteIni("Display", "MenuZoom", on ? 1 : 0);
                break;
            }
            case kHdMenu: {
                // HD with remade backgrounds -> HD (AI upscale) -> original -> ...
                const int state = !cfg.hdMenu ? 0 : (cfg.hdMenuRemake ? 2 : 1);
                const int next = ((state + (dir < 0 ? 1 : 2)) % 3);
                cfg.hdMenu = next != 0;
                cfg.hdMenuRemake = next == 2;
                DDM::DropScaledPictures();      // the HUD's kept 2x pictures made anew (hedge, frames never change)
                WriteIni("Display", "HDMenu", cfg.hdMenu ? 1 : 0);
                WriteIni("Display", "HDMenuRemake", cfg.hdMenuRemake ? 1 : 0);
                break;
            }
            case kVSync:
                cfg.vsync = !cfg.vsync;
                WriteIni("Display", "VSync", cfg.vsync ? 1 : 0);
                break;
            case kFilter:
                cfg.shaderFilter = ((cfg.shaderFilter + dir) % 3 + 3) % 3;
                WriteIni("Display", "ShaderFilter", cfg.shaderFilter);
                break;
            case kScroll:
                cfg.smoothCameraScroll = !cfg.smoothCameraScroll;
                WriteIni("Performance", "SmoothCameraScroll", cfg.smoothCameraScroll ? 1 : 0);
                break;
            case kFps:
                cfg.showFPSOverlay = !cfg.showFPSOverlay;
                WriteIni("Debug", "ShowFPSOverlay", cfg.showFPSOverlay ? 1 : 0);
                break;
            case kMouse: {
                int index = 0;
                for (int i = 0; i < kMouseStepCount; ++i) {
                    if (kMouseSteps[i] == cfg.mouseSensitivity) index = i;
                }
                index = ((index + dir) % kMouseStepCount + kMouseStepCount) % kMouseStepCount;
                cfg.mouseSensitivity = kMouseSteps[index];
                WriteIni("Input", "MouseSensitivity", cfg.mouseSensitivity);
                break;
            }
            case kQuickSave:
                ModKeys::SetQuickKey(false, NextQuickKey(cfg.quickSaveKey, dir, false));
                break;
            case kQuickLoad:
                ModKeys::SetQuickKey(true, NextQuickKey(cfg.quickLoadKey, dir, true));
                break;
            case kKeyPanel:
            case kKeyHdToggle:
            case kKeyHdNext:
            case kKeyHdPrev:
            case kKeyBetween:
                if (dir > 0) {
                    // the next key pressed (Hook_ProcessInputEvent) - Esc cancels, Delete leaves the action without one
                    g_captured.store(-1);
                    g_capture.store(id);
                    return;
                }
                SetModKey(id, ModKeys::Default(KeyAction(id)));     // back to its default
                break;
            case kKeyReset:
                ModKeys::ResetDefaults();
                ShowMessage(id, "PRZYWROCONO");
                break;
#if SHERWOODFIX_COOP
            case kCoopEntry:
                g_page = 1;
                Logger::Info("Settings: page KOOPERACJA.");
                return;
#endif
            default: break;
        }
        char value[64];
        ValueText(id, value, sizeof(value));
        Logger::Info("Settings: %s -> %s.", Label(id), value);
    }

    void Open(bool open) {
        if (open == g_open.load()) return;
        g_capture.store(-1);
#if SHERWOODFIX_COOP
        Coop::Ui::EditCancel();                 // a text being typed goes with the panel
        g_textOn.store(false);
#endif
        g_open.store(open);
        g_leftClicks.store(0);
        g_rightClicks.store(0);
        Logger::Info("Settings: panel %s.", open ? "opened" : "closed");
    }

    void Move(int dir) {
#if SHERWOODFIX_COOP
        if (g_page == 1) {
            g_coopSel = Coop::Ui::Next(g_coopSel, dir);
            return;
        }
#endif
        g_sel = ((g_sel + dir) % kMainRows + kMainRows) % kMainRows;
    }

    // the selected row's change (the arrows, Enter, the test commands left / right)
    void StepSel(int dir, bool byEnter) {
#if SHERWOODFIX_COOP
        if (g_page == 1) {
            PageStep(g_coopSel, dir, byEnter);
            return;
        }
#endif
        (void)byEnter;
        Step(g_sel, dir);
    }

    // a click at the game's cursor (frame pixels): the row under it changes its value
    void Click(int dir) {
        const float cx = *reinterpret_cast<const float*>(0x006C1300);
        const float cy = *reinterpret_cast<const float*>(0x006C1304);
#if SHERWOODFIX_COOP
        if (g_page == 1) {
            for (int i = 0; i < g_rowCount; ++i) {
                const Row& r = g_rows[i];
                if (cx >= r.l && cx < r.r && cy >= r.t && cy < r.b) {
                    if (Coop::Ui::Selectable(i)) {
                        g_coopSel = i;
                        PageStep(i, dir, false);
                    }
                    return;
                }
            }
            return;
        }
#endif
        for (int i = 0; i < g_rowCount && i < kMainRows; ++i) {
            const Row& r = g_rows[i];
            if (cx >= r.l && cx < r.r && cy >= r.t && cy < r.b) {
                g_sel = i;
                Step(i, dir);
                return;
            }
        }
    }

    // ---- keys: edges and auto-repeat for the arrows (main thread) ------------------------------
    struct KeyState { bool down = false; DWORD since = 0; DWORD lastRepeat = 0; };
    KeyState g_keys[256];

    bool Pressed(int vk, bool focused, bool repeat) {
        if (vk <= 0 || vk > 255) return false;
        KeyState& k = g_keys[vk];
        const bool down = focused && (GetAsyncKeyState(vk) & 0x8000) != 0;
        const DWORD now = GetTickCount();
        bool fire = false;
        if (down && !k.down) {
            fire = true;
            k.since = now;
            k.lastRepeat = now;
        } else if (down && repeat && now - k.since > 350 && now - k.lastRepeat >= 90) {
            fire = true;
            k.lastRepeat = now;
        }
        k.down = down;
        return fire;
    }

    // ---- keyboard filter: the game gets no key presses while the panel is open ---------------
    struct DiRecord { uint32_t ofs, data, timeStamp, sequence; };
    using PFN_ProcessInputEvent = uint8_t(__cdecl*)(uint32_t type, const DiRecord* rec);
    PFN_ProcessInputEvent o_ProcessInputEvent = nullptr;

    // Esc closes the panel on the main thread (Poll); the same press may reach this input thread only
    // afterwards - it opened the game's in-game menu too (code review 2026-11-17). Kept here, the
    // next Esc going down within half a second is the panel's.
    std::atomic<DWORD> g_escClosedAt{ 0 };

    uint8_t __cdecl Hook_ProcessInputEvent(uint32_t type, const DiRecord* rec) {
        if ((type & 0xFF) == 1 && rec && (rec->data & 0x80)) {
            if (g_open.load(std::memory_order_relaxed)) {
                // a key row waiting for its key takes the first one going down
                int none = -1;
                if (g_capture.load(std::memory_order_relaxed) >= 0) g_captured.compare_exchange_strong(none, static_cast<int>(rec->ofs & 0xFF));
#if SHERWOODFIX_COOP
                if (g_textOn.load(std::memory_order_relaxed)) PushText(static_cast<int>(rec->ofs & 0xFF));   // WP-50: typed
#endif
                return 0;   // a key going down: the panel's (released keys still reach the game)
            }
            const DWORD closed = g_escClosedAt.load(std::memory_order_relaxed);
            if (rec->ofs == 0x01 && closed && GetTickCount() - closed < 500) {     // DIK_ESCAPE
                g_escClosedAt.store(0, std::memory_order_relaxed);
                return 0;
            }
        }
#if SHERWOODFIX_COOP
        // WP-50: the Enter that began an editing went up - the next Enter keeps the text
        if ((type & 0xFF) == 1 && rec && !(rec->data & 0x80) && ((rec->ofs & 0xFF) == 0x1C || (rec->ofs & 0xFF) == 0x9C)) {
            g_enterArmed.store(true, std::memory_order_relaxed);
        }
#endif
        return o_ProcessInputEvent(type, rec);
    }

#if SHERWOODFIX_COOP
    // WP-50: after anything that may begin or end a text of the second page - the input thread's ring follows it; the
    // Enter / Esc that ended it do not reach the panel's keys again (their state is taken as held until they go up)
    void TextState(bool was, bool byEnter) {
        const bool now = g_page == 1 && Coop::Ui::Editing();
        if (now && !was) {
            while (PopText() >= 0) {}               // nothing typed before
            g_enterArmed.store(!byEnter);
        }
        if (was && !now) {
            g_keys[VK_RETURN].down = true;
            g_keys[VK_ESCAPE].down = true;
        }
        g_textOn.store(now);
    }

    void PageStep(int row, int dir, bool byEnter) {
        const bool was = Coop::Ui::Editing();
        if (Coop::Ui::Step(row, dir) == 1) {
            g_page = 0;
            Logger::Info("Settings: page 1 (the mod's settings).");
        }
        TextState(was, byEnter);
    }

    void SwitchPage() {
        const bool was = Coop::Ui::Editing();
        Coop::Ui::EditCancel();
        g_page = g_page == 1 ? 0 : 1;
        if (g_page == 1 && !Coop::Ui::Selectable(g_coopSel)) g_coopSel = Coop::Ui::Next(0, +1);
        TextState(was, false);
        Logger::Info("Settings: page %s.", g_page == 1 ? "KOOPERACJA" : "1 (the mod's settings)");
    }

    // the test commands "enter" and "esc": as the keys - while a text is typed through its ring's way (EditKey)
    void TestKey(bool enter) {
        const bool was = g_page == 1 && Coop::Ui::Editing();
        if (was) Coop::Ui::EditKey(enter ? 0x1C : 0x01);
        else if (enter) StepSel(+1, false);
        else Open(false);
        TextState(was, false);
    }
#endif

    // ---- drawing: 5x7 letters, scaled ------------------------------------------------------
    const uint8_t* Glyph(char c) {
        static const uint8_t kSpace[7] = { 0, 0, 0, 0, 0, 0, 0 };
        static const uint8_t kDigits[10][7] = {
            {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
            {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E},
            {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
            {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
            {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
        };
        static const uint8_t kLetters[26][7] = {
            {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
            {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
            {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
            {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
            {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
            {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
            {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
            {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
            {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
            {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
            {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
            {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
            {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
        };
        static const uint8_t kDot[7]     = {0x00,0x00,0x00,0x00,0x00,0x06,0x06};
        static const uint8_t kColon[7]   = {0x00,0x06,0x06,0x00,0x06,0x06,0x00};
        static const uint8_t kDash[7]    = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
        static const uint8_t kLParen[7]  = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
        static const uint8_t kRParen[7]  = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
        static const uint8_t kPercent[7] = {0x18,0x19,0x02,0x04,0x08,0x13,0x03};
        static const uint8_t kLess[7]    = {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
        static const uint8_t kGreater[7] = {0x08,0x04,0x02,0x01,0x02,0x04,0x08};
        static const uint8_t kSlash[7]   = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
        static const uint8_t kComma[7]   = {0x00,0x00,0x00,0x00,0x06,0x04,0x08};
        static const uint8_t kEquals[7]  = {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00};
        static const uint8_t kBang[7]    = {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
        static const uint8_t kPlus[7]    = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
        static const uint8_t kUnder[7]   = {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
        if (c >= '0' && c <= '9') return kDigits[c - '0'];
        if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
        if (c >= 'a' && c <= 'z') return kLetters[c - 'a'];
        switch (c) {
            case '.': return kDot;
            case ':': return kColon;
            case '-': return kDash;
            case '(': return kLParen;
            case ')': return kRParen;
            case '%': return kPercent;
            case '<': return kLess;
            case '>': return kGreater;
            case '/': return kSlash;
            case ',': return kComma;
            case '=': return kEquals;
            case '!': return kBang;
            case '+': return kPlus;
            case '_': return kUnder;
#if SHERWOODFIX_COOP
            case '*': {                         // WP-50: a hidden password
                static const uint8_t kStar[7] = {0x00,0x15,0x0E,0x1F,0x0E,0x15,0x00};
                return kStar;
            }
#endif
            default:  return kSpace;
        }
    }

    // RGB565 colours
    constexpr uint16_t kTitle    = 0xFEEC;
    constexpr uint16_t kText     = 0xDEFA;
    constexpr uint16_t kValue    = 0xFE4A;
    constexpr uint16_t kGrey     = 0x8410;
    constexpr uint16_t kHint     = 0xB5B6;
    constexpr uint16_t kBorder   = 0xCD08;
    constexpr uint16_t kSelected = 0x29E3;

    uint32_t To8888(uint16_t c) {
        uint32_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
        r = (r << 3) | (r >> 2);
        g = (g << 2) | (g >> 4);
        b = (b << 3) | (b >> 2);
        return 0xFF000000u | (r << 16) | (g << 8) | b;
    }

    // The panel is composed in ordinary memory (the texture the presenter fills is write-combined:
    // reading it back is very slow) and then copied into the texture row by row.
    struct Canvas {
        uint16_t* px;
        int w, h;

        void Fill(int l, int t, int r, int b, uint16_t c) const {
            for (int y = (std::max)(t, 0); y < (std::min)(b, h); ++y) {
                uint16_t* row = px + static_cast<size_t>(y) * w;
                for (int x = (std::max)(l, 0); x < (std::min)(r, w); ++x) row[x] = c;
            }
        }
        void Text(int x, int y, const char* s, int scale, uint16_t c) const {
            for (int i = 0; s[i]; ++i) {
                const uint8_t* g = Glyph(s[i]);
                const int cx = x + i * 6 * scale;
                for (int gy = 0; gy < 7; ++gy) {
                    for (int gx = 0; gx < 5; ++gx) {
                        if (!(g[gy] & (0x10 >> gx))) continue;
                        Fill(cx + gx * scale, y + gy * scale, cx + (gx + 1) * scale, y + (gy + 1) * scale, c);
                    }
                }
            }
        }
    };

    int TextWidth(const char* s, int scale) {
        return static_cast<int>(std::strlen(s)) * 6 * scale;
    }

    std::vector<uint16_t> g_panel;      // main thread
    std::vector<uint32_t> g_row8888;

    void CopyOut(uint8_t* dst, LONG dstPitch, bool wide, int x0, int y0, int pw, int ph);

#if SHERWOODFIX_COOP
    // WP-50: the second page "KOOPERACJA" (coop_ui's rows) - the first page's layout: the same letters, sizes and backdrop
    void DrawCoopPage(uint8_t* dst, LONG dstPitch, bool wide, int w, int h, int originX, int originY,
                      const uint8_t* src, int srcPitch) {
        const int rows = Coop::Ui::Rows();
        const bool running = InMission() && !UiScale::DialogShown();
        const int lines = rows + 6 + (running ? 1 : 0);
        int s = h >= 1080 ? 4 : (h >= 600 ? 2 : 1);
        while (s > 1 && lines * 9 * s + 36 * s > h) --s;
        const int ch = 6 * s;
        const int cols = 62;
        const int pad = 3 * ch;
        const int rowH = (std::max)(9 * s, (std::min)(12 * s, (h - 2 * pad) / lines));
        const int pw = (std::min)(cols * ch + 2 * pad, w);
        const int ph = (std::min)(lines * rowH + 2 * pad, h);
        const int x0 = (w - pw) / 2, y0 = (h - ph) / 2;
        g_panel.resize(static_cast<size_t>(pw) * ph);
        const bool plain = ViewZoom::Magnifying() || UiScale::DialogShown();
        for (int y = 0; y < ph; ++y) {
            const auto* sp = reinterpret_cast<const uint16_t*>(src + static_cast<size_t>(y0 + y) * srcPitch) + x0;
            uint16_t* row = g_panel.data() + static_cast<size_t>(y) * pw;
            if (plain) {
                std::fill(row, row + pw, static_cast<uint16_t>(0x10A2));
                continue;
            }
            for (int x = 0; x < pw; ++x) row[x] = static_cast<uint16_t>((sp[x] & 0xC718u) >> 3);
        }
        const Canvas cv{ g_panel.data(), pw, ph };
        const int bt = (std::max)(2, s / 2 + 1);
        cv.Fill(0, 0, pw, bt, kBorder);
        cv.Fill(0, ph - bt, pw, ph, kBorder);
        cv.Fill(0, 0, bt, ph, kBorder);
        cv.Fill(pw - bt, 0, pw, ph, kBorder);

        int y = pad;
        const char* title = "KOOPERACJA - SHERWOODENGINEFIX " SHERWOODFIX_VERSION;
        cv.Text((pw - TextWidth(title, s)) / 2, y, title, s, kTitle);
        y += rowH * 2;
        const int textX = pad;
        const int right = pw - pad;
        g_rowCount = 0;
        for (int i = 0; i < rows && i < 32; ++i) {
            const bool sel = i == g_coopSel;
            const int rt = y - (rowH - 7 * s) / 2;
            char value[96];
            Coop::Ui::Value(i, value, sizeof(value));
            if (Coop::Ui::WideRow(i)) {
                value[cols - 2] = 0;                // within the panel
                cv.Text((pw - TextWidth(value, s)) / 2, y, value, s, kHint);
            } else {
                if (sel) cv.Fill(bt + s, rt, pw - bt - s, rt + rowH, kSelected);
                const char* why = Coop::Ui::Unavailable(i);
                const char* label = Coop::Ui::Label(i);
                const bool status = Coop::Ui::StatusRow(i);
                cv.Text(textX, y, label, s, why ? kGrey : (status ? kHint : kText));
                char shown[96];
                // a row that cannot change shows its value in grey, the reason when it is selected (an action always)
                if (why && (sel || i >= Coop::Ui::Rows() - 3)) std::snprintf(shown, sizeof(shown), "%s", why);
                else std::snprintf(shown, sizeof(shown), (sel && !why) ? "< %s >" : "%s", value);
                const int room = cols - static_cast<int>(std::strlen(label)) - 2;
                if (room > 2 && static_cast<int>(std::strlen(shown)) > room) {
                    shown[room - 2] = '.';
                    shown[room - 1] = '.';
                    shown[room] = 0;
                }
                cv.Text(right - TextWidth(shown, s), y, shown, s, why ? kGrey : (status ? kHint : (sel ? kTitle : kValue)));
            }
            g_rows[g_rowCount++] = Row{ originX + x0, originY + y0 + rt, originX + x0 + pw, originY + y0 + rt + rowH };
            y += rowH;
        }
        y += rowH;
        const std::string panelKey = KeyText(ModKeys::Dik(ModKeys::kPanel));
        char hint1[128];
        if (Coop::Ui::Hint(g_coopSel, hint1, sizeof(hint1))) {
            const size_t len = std::strlen(hint1);
            std::snprintf(hint1 + len, sizeof(hint1) - len, "   TAB: STRONA 1   %s / ESC: ZAMKNIJ", panelKey.c_str());
        }
        const char* hint2 = "ZAPISYWANE W SHERWOODFIX.INI (SEKCJA COOP)";
        cv.Text((pw - TextWidth(hint1, s)) / 2, y, hint1, s, kHint);
        y += rowH;
        cv.Text((pw - TextWidth(hint2, s)) / 2, y, hint2, s, kHint);
        if (running) {
            y += rowH;
            char hint3[96];
            std::snprintf(hint3, sizeof(hint3), "GRA SIE NIE ZATRZYMUJE - PAUZA: NAJPIERW ESC, POTEM %s", panelKey.c_str());
            cv.Text((pw - TextWidth(hint3, s)) / 2, y, hint3, s, kGrey);
        }
        CopyOut(dst, dstPitch, wide, x0, y0, pw, ph);
    }
#endif

    // `src`: the frame pixels under the texture (RGB565), `dst`: the mapped texture
    void DrawPanel(uint8_t* dst, LONG dstPitch, bool wide, int w, int h, int originX, int originY,
                   const uint8_t* src, int srcPitch) {
        if (!g_open.load() || !dst || !src || w < 320 || h < 240) return;
#if SHERWOODFIX_COOP
        if (g_page == 1) {
            DrawCoopPage(dst, dstPitch, wide, w, h, originX, originY, src, srcPitch);
            return;
        }
#endif
        const bool running = InMission() && !UiScale::DialogShown();
        const int lines = kMainRows + 6 + (running ? 1 : 0);
        // letters 4x at 1080 lines and more, smaller when the rows (9 letter pixels at least) would not fit
        int s = h >= 1080 ? 4 : (h >= 600 ? 2 : 1);
        while (s > 1 && lines * 9 * s + 36 * s > h) --s;
        const int ch = 6 * s;                   // letter advance
        const int cols = 62;
        const int pad = 3 * ch;
        // rows of 12 letter pixels - closer together when they would not fit (22 options at 1440 lines)
        const int rowH = (std::max)(9 * s, (std::min)(12 * s, (h - 2 * pad) / lines));
        const int pw = (std::min)(cols * ch + 2 * pad, w);
        const int ph = (std::min)(lines * rowH + 2 * pad, h);
        const int x0 = (w - pw) / 2, y0 = (h - ph) / 2;

        // the picture behind, at an eighth of its brightness - but not when the screen shows the
        // world magnified (smooth zoom, or the backdrop of a dialog shown that way): the frame
        // holds it at the engine's size, and it showed through the panel at another scale than
        // around it (user report 2026-11-15) - a plain dark background then
        g_panel.resize(static_cast<size_t>(pw) * ph);
        const bool plain = ViewZoom::Magnifying() || UiScale::DialogShown();
        for (int y = 0; y < ph; ++y) {
            const auto* sp = reinterpret_cast<const uint16_t*>(src + static_cast<size_t>(y0 + y) * srcPitch) + x0;
            uint16_t* row = g_panel.data() + static_cast<size_t>(y) * pw;
            if (plain) {
                std::fill(row, row + pw, static_cast<uint16_t>(0x10A2));   // very dark olive
                continue;
            }
            for (int x = 0; x < pw; ++x) row[x] = static_cast<uint16_t>((sp[x] & 0xC718u) >> 3);
        }
        const Canvas cv{ g_panel.data(), pw, ph };
        const int bt = (std::max)(2, s / 2 + 1);
        cv.Fill(0, 0, pw, bt, kBorder);
        cv.Fill(0, ph - bt, pw, ph, kBorder);
        cv.Fill(0, 0, bt, ph, kBorder);
        cv.Fill(pw - bt, 0, pw, ph, kBorder);

        int y = pad;
        const char* title = "USTAWIENIA SHERWOODENGINEFIX " SHERWOODFIX_VERSION;
        cv.Text((pw - TextWidth(title, s)) / 2, y, title, s, kTitle);
        y += rowH * 2;

        const int textX = pad;
        const int right = pw - pad;
        g_rowCount = 0;
        for (int i = 0; i < kMainRows; ++i) {
            const bool sel = i == g_sel;
            const int rt = y - (rowH - 7 * s) / 2;
            if (sel) cv.Fill(bt + s, rt, pw - bt - s, rt + rowH, kSelected);
            const char* why = Unavailable(i);
            cv.Text(textX, y, Label(i), s, why ? kGrey : kText);
            char value[80];
            if (why) {
                std::snprintf(value, sizeof(value), "%s", why);
            } else {
                char v[64];
                ValueText(i, v, sizeof(v));
                std::snprintf(value, sizeof(value), sel ? "< %s >" : "%s", v);
            }
            cv.Text(right - TextWidth(value, s), y, value, s, why ? kGrey : (sel ? kTitle : kValue));
            g_rows[g_rowCount++] = Row{ originX + x0, originY + y0 + rt, originX + x0 + pw, originY + y0 + rt + rowH };
            y += rowH;
        }
        y += rowH;
        const std::string panelKey = KeyText(ModKeys::Dik(ModKeys::kPanel));
        char hint1[96];
        if (KeyAction(g_sel) >= 0) {
            std::snprintf(hint1, sizeof(hint1), "ENTER LUB KLIK: NOWY KLAWISZ   STRZALKA W LEWO: DOMYSLNY");
        } else {
            std::snprintf(hint1, sizeof(hint1), "KLIK LUB STRZALKI: ZMIANA   %s / ESC: ZAMKNIJ", panelKey.c_str());
        }
        const char* hint2 = "ZMIANY DZIALAJA OD RAZU I SA ZAPISYWANE W SHERWOODFIX.INI";
        cv.Text((pw - TextWidth(hint1, s)) / 2, y, hint1, s, kHint);
        y += rowH;
        cv.Text((pw - TextWidth(hint2, s)) / 2, y, hint2, s, kHint);
        if (running) {
            y += rowH;
            char hint3[96];
            std::snprintf(hint3, sizeof(hint3), "GRA SIE NIE ZATRZYMUJE - PAUZA: NAJPIERW ESC, POTEM %s", panelKey.c_str());
            cv.Text((pw - TextWidth(hint3, s)) / 2, y, hint3, s, kGrey);
        }

        CopyOut(dst, dstPitch, wide, x0, y0, pw, ph);
    }

    // g_panel (pw x ph) into the texture at (x0, y0): writes only
    void CopyOut(uint8_t* dst, LONG dstPitch, bool wide, int x0, int y0, int pw, int ph) {
        if (wide) g_row8888.resize(static_cast<size_t>(pw));
        for (int yy = 0; yy < ph; ++yy) {
            const uint16_t* row = g_panel.data() + static_cast<size_t>(yy) * pw;
            uint8_t* d = dst + static_cast<size_t>(y0 + yy) * dstPitch;
            if (wide) {
                for (int x = 0; x < pw; ++x) g_row8888[static_cast<size_t>(x)] = To8888(row[x]);
                std::memcpy(d + static_cast<size_t>(x0) * 4, g_row8888.data(), static_cast<size_t>(pw) * 4);
            } else {
                std::memcpy(d + static_cast<size_t>(x0) * 2, row, static_cast<size_t>(pw) * 2);
            }
        }
    }

    // In the menus and the game's dialogs: where the mod's settings are (the player looked for
    // them in the game's own graphics options).
    void DrawHint(uint8_t* dst, LONG dstPitch, bool wide, int w, int h, const uint8_t* src, int srcPitch) {
        char text[96];
        std::snprintf(text, sizeof(text), "SHERWOODENGINEFIX %s   %s - USTAWIENIA MODA", SHERWOODFIX_VERSION,
                      KeyText(ModKeys::Dik(ModKeys::kPanel)).c_str());
        const int s = h >= 1080 ? 3 : (h >= 600 ? 2 : 1);
        const int pad = 3 * s;
        const int bw = TextWidth(text, s) + 2 * pad - s, bh = 7 * s + 2 * pad;
        const int x0 = w - bw - 4 * s, y0 = h - bh - 4 * s;
        if (!dst || !src || x0 < 0 || y0 < 0) return;
        g_panel.resize(static_cast<size_t>(bw) * bh);
        // dialogs only: their backdrop may be shown magnified - a plain box (see DrawPanel)
        for (int y = 0; y < bh; ++y) {
            uint16_t* row = g_panel.data() + static_cast<size_t>(y) * bw;
            std::fill(row, row + bw, static_cast<uint16_t>(0x10A2));
        }
        (void)src;
        (void)srcPitch;
        const Canvas cv{ g_panel.data(), bw, bh };
        cv.Text(pad, pad, text, s, kHint);
        CopyOut(dst, dstPitch, wide, x0, y0, bw, bh);
    }
}

void Install() {
    // ProcessInputEvent 0x005F0C20: mov al,[0x006C1204] / sub esp,14h / cmp al,1
    static const uint8_t kProlog[] = { 0xA0, 0x04, 0x12, 0x6C, 0x00, 0x83, 0xEC, 0x14, 0x3C, 0x01 };
    const int key = SherwoodConfig::Get().settingsKey;
    if (key <= 0) {
        Logger::Info("Settings: panel has no key (SettingsKey=0).");
        return;
    }
    if (std::memcmp(reinterpret_cast<const void*>(0x005F0C20), kProlog, sizeof(kProlog)) == 0 &&
        MH_CreateHook(reinterpret_cast<LPVOID>(0x005F0C20), reinterpret_cast<LPVOID>(&Hook_ProcessInputEvent),
                      reinterpret_cast<LPVOID*>(&o_ProcessInputEvent)) == MH_OK &&
        MH_EnableHook(reinterpret_cast<LPVOID>(0x005F0C20)) == MH_OK) {
        Logger::Info("Settings: panel on key 0x%02X; the game's key presses are held back while it is open.", key);
    } else {
        o_ProcessInputEvent = nullptr;
        Logger::Warn("Settings: input event code not recognised - the game also sees keys pressed in the panel.");
    }
}

void Poll() {
    const auto& cfg = SherwoodConfig::Get();
    const HWND hwnd = WindowManager::GetGameWindow();
    const bool focused = hwnd && GetForegroundWindow() == hwnd;

    switch (g_testCmd.exchange(0)) {
        case 1: Open(true); break;
        case 2: Open(false); break;
        case 3: Move(-1); break;
        case 4: Move(+1); break;
        case 5: StepSel(-1, false); break;
        case 6: StepSel(+1, false); break;
        case 7: Click(+1); break;
#if SHERWOODFIX_COOP
        case 8: SwitchPage(); break;
        case 9: TestKey(true); break;
        case 10: TestKey(false); break;
#endif
        default: break;
    }

#if SHERWOODFIX_COOP
    // WP-50: the second page's state for this frame; a text being typed takes the keys of the input thread's ring (Enter
    // keeps it, Esc drops it) - the keyboard's state below is not the panel's meanwhile (the F10 key included)
    if (g_open.load()) Coop::Ui::Refresh();
    const bool editing = g_open.load() && g_page == 1 && Coop::Ui::Editing();
    if (editing) {
        for (int dik = PopText(); dik >= 0; dik = PopText()) {
            Coop::Ui::EditKey(dik);
            if (!Coop::Ui::Editing()) break;
        }
        TextState(true, false);
    }
#else
    constexpr bool editing = false;
#endif
    // the panel's key (not while the game's key screen is up: that key may be the one being bound there, and not
    // while a key row of the panel waits - the key pressed is that row's)
    const bool toggle = Pressed(cfg.settingsKey, focused, false);
    const bool capturing = g_capture.load() >= 0;
    if (toggle && !capturing && !editing && !KeyDialog::Open()) Open(!g_open.load());
    const bool open = g_open.load();
    const bool esc = Pressed(VK_ESCAPE, focused, false);
    const bool up = Pressed(VK_UP, focused, true);
    const bool down = Pressed(VK_DOWN, focused, true);
    const bool left = Pressed(VK_LEFT, focused, true);
    const bool right = Pressed(VK_RIGHT, focused, true);
    const bool enter = Pressed(VK_RETURN, focused, false);
#if SHERWOODFIX_COOP
    const bool tab = Pressed(VK_TAB, focused, false);
    const bool pageDown = Pressed(VK_NEXT, focused, false);
    const bool pageUp = Pressed(VK_PRIOR, focused, false);
#endif
    if (!open) {
        g_leftClicks.store(0);
        g_rightClicks.store(0);
        return;
    }
    if (capturing) {
        const int dik = g_captured.exchange(-1);
        if (dik >= 0) ApplyCapture(dik);
        if (g_leftClicks.exchange(0) > 0 || g_rightClicks.exchange(0) > 0) g_capture.store(-1);    // a click: cancelled
        return;
    }
#if SHERWOODFIX_COOP
    if (editing) {
        // a click keeps the text (as Enter)
        if (g_leftClicks.exchange(0) > 0 || g_rightClicks.exchange(0) > 0) {
            if (Coop::Ui::Editing()) Coop::Ui::EditKey(0x1C);
            TextState(true, false);
        }
        return;
    }
    if (tab || pageDown || pageUp) {
        SwitchPage();
        return;
    }
#endif
    if (esc) {
        g_escClosedAt.store(GetTickCount() | 1u, std::memory_order_relaxed);
        Open(false);
        return;
    }
    if (up) Move(-1);
    if (down) Move(+1);
    if (left) StepSel(-1, false);
    if (right || enter) StepSel(+1, enter && !right);
    if (g_leftClicks.exchange(0) > 0) Click(+1);
    if (g_rightClicks.exchange(0) > 0) Click(-1);
}

void Draw(uint8_t* dst, LONG dstPitch, bool dst8888, int w, int h, int originX, int originY,
          const uint8_t* src, int srcPitch) {
    if (g_open.load()) {
        DrawPanel(dst, dstPitch, dst8888, w, h, originX, originY, src, srcPitch);
    } else if (UiScale::DialogShown() && ModKeys::Dik(ModKeys::kPanel) > 0) {
        DrawHint(dst, dstPitch, dst8888, w, h, src, srcPitch);
    }
}

void DrawLabel(uint8_t* dst, LONG dstPitch, bool dst8888, int w, int h, int centreX, int top, const char* text,
               int scale, uint16_t colour) {
    const int s = (std::max)(1, scale);
    const int pad = 2 * s;
    const int bw = TextWidth(text, s) + 2 * pad - s, bh = 7 * s + 2 * pad;
    if (!dst || !text || !text[0] || bw > w || top < 0 || top + bh > h) return;
    const int x0 = (std::max)(0, (std::min)(w - bw, centreX - bw / 2));
    g_panel.resize(static_cast<size_t>(bw) * bh);
    std::fill(g_panel.begin(), g_panel.end(), static_cast<uint16_t>(0x10A2));
    const Canvas cv{ g_panel.data(), bw, bh };
    cv.Text(pad, pad, text, s, colour);
    CopyOut(dst, dstPitch, dst8888, x0, top, bw, bh);
}

bool OnMouseButton(uint32_t ofs, uint32_t data) {
    if (!g_open.load(std::memory_order_relaxed) || ofs < 0x0C || ofs > 0x0F) return false;
    if (!(data & 0x80)) return false;           // releases reach the game (a press before opening)
    if (ofs == 0x0C) g_leftClicks.fetch_add(1);
    else if (ofs == 0x0D) g_rightClicks.fetch_add(1);
    return true;
}

void TestCommand(const char* what, char* out, int size) {
#if SHERWOODFIX_COOP
    // WP-50: page (the other page, as Tab), enter / esc (as the keys: a text being typed is kept / dropped)
    static const char* const kCmds[] = { "", "open", "close", "up", "down", "left", "right", "click", "page", "enter", "esc" };
#else
    static const char* const kCmds[] = { "", "open", "close", "up", "down", "left", "right", "click" };
#endif
    constexpr int kCmdCount = static_cast<int>(sizeof(kCmds) / sizeof(kCmds[0]));
    for (int i = 1; i < kCmdCount; ++i) {
        if (!std::strcmp(what, kCmds[i])) {
            g_testCmd.store(i);
            const DWORD t0 = GetTickCount();
            while (g_testCmd.load() != 0 && GetTickCount() - t0 < 2000) Sleep(5);
            break;
        }
    }
#if SHERWOODFIX_COOP
    if (g_page == 1) {
        const int head = std::snprintf(out, size, "open=%d page=coop ", g_open.load() ? 1 : 0);
        Coop::Ui::Describe(g_coopSel, out + head, size - head);
        return;
    }
#endif
    int len = std::snprintf(out, size, "open=%d sel=%d", g_open.load() ? 1 : 0, g_sel);
    for (int i = 0; i < kMainRows && len < size - 80; ++i) {
        char v[64];
        const char* why = Unavailable(i);
        if (why) std::snprintf(v, sizeof(v), "(%s)", why);
        else ValueText(i, v, sizeof(v));
        len += std::snprintf(out + len, size - len, " | %s", v);
    }
}

} // namespace SettingsMenu
