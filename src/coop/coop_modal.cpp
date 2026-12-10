#include "coop_modal.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_cmd.h"
#include "coop_session.h"
#include "coop_sync.h"
#include "coop_lan.h"
#include "coop_proto_lockstep.h"
#include "coop_proto_cmd.h"
#include "../lang.h"
#include "../logger.h"
#include "../input_fix.h"
#include "../window_manager.h"
#include "../test_harness.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_modal.h. WP-40 (docs\COOP_PLAN.md §5.5, §5.6). Nothing here is made before DllMain: plain values only (§9 item 10).
namespace Coop::Modal {
namespace {
// ---- Game.exe (GOG). Prologue read from the file with tools\fninfo.py, 2026-12-01 -------------------------------------------
constexpr uintptr_t kAddrGamePtr     = 0x006C0B3C;   // RHGame*
constexpr uintptr_t kAddrPauseMenu   = 0x00512310;   // RHGame's Esc menu: thiscall(pGame), ret; DoModal 0x00512384 / 0x00512451,
                                                     // result 0x0052DCE0 -> [pGame+0x3550] / +0x3554 (0x00512482)
constexpr uintptr_t kIatSetCursorPos = 0x006772A8;   // user32!SetCursorPos in Game.exe's import (Run: 0x0050F98E every pass)
constexpr uintptr_t kAddrCloseModal  = 0x0053BBE0;   // the window manager's "close the modal window", thiscall(mgr) - what the
                                                     // dialog loop calls on states 5 / 6 / 7 after a key (0x0053C4C5)
using PFN_CloseModal = void(__fastcall*)(uint8_t* mgr, void* edx);
const uint8_t kPrologMenu[] = { 0x6A, 0xFF, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x68, 0x61, 0x27, 0x66, 0x00, 0x50 };
constexpr int G_State = 0x3550, G_StateArg = 0x3554;
// RHGame::Run's states (jump table 0x00510484): 1..3 the mission's end, 4 the campaign, 5 "Powtorz misje" (0x0050F2D0),
// 6 the exit to the main menu, 7 a load ([pGame+0x3554] = the save), 8 the menu's save (done inside the menu, then 0)
constexpr int kStateRestart = 5, kStateExit = 6, kStateLoad = 7;
constexpr char kClientSlot[] = "CoopGospodarz";      // the others' copy of the host's menu save (their co-op folder)
// 1.4.2 (the user's report: "after the sound settings my cursor vanished until the next mission"): the mission cursor's
// "visible" flag [0x006C12AC] - CursorSetVisible 0x005F4900 (u8, ret 4; ecx unused, the game passes [pGame+0xC]). A
// cutscene's start hides it (category 0 code 28, RHGame 0x00512A03: [pGame+0x19CD] = 0), its end shows it (code 29,
// 0x00513DF0: [pGame+0x19CD] = 1). Every modal window saves the flag when it opens (0x0053C1E5 -> [mgr+0x197E]) and puts it
// back when it closes (0x0053AFCC) - in the game nothing ticks under a window. In a session the level ticks under the Esc
// menu: a cutscene that ended under it left the flag 0 (saved at the open) until the next level set it again.
constexpr uintptr_t kAddrCursorVisible = 0x005F4900;
constexpr uintptr_t kAddrCursorFlag    = 0x006C12AC;
constexpr int G_UiOn = 0x19CD, G_CursorMgr = 0x0C;
const uint8_t kPrologCursorVisible[] = { 0x53, 0x8A, 0x5C, 0x24, 0x08, 0x80, 0xFB, 0x01 };
using PFN_CursorVisible = void(__fastcall*)(void* mgr, void* edx, uint32_t visible);

using PFN_Menu = void(__fastcall*)(uint8_t* game, void* edx);
PFN_Menu o_Menu = nullptr;
using PFN_SetCursorPos = BOOL(WINAPI*)(int, int);
PFN_SetCursorPos o_SetCursorPos = nullptr;

bool    g_installed = false;
// game thread
int     g_menuDepth = 0;            // inside 0x00512310
bool    g_menuInEpoch = false;      // the outer menu opened in an epoch (the level ticks under it)
bool    g_inTick = false;           // the pulse's tick runs (a window it opens gets pulses, never another tick)
double  g_nextDue = 0.0;            // QPC ms: the next tick in the menu
double  g_lastTickAt = 0.0;
double  g_menuOpenedAt = 0.0;
int32_t g_keptState = 0, g_keptArg = 0;     // a state the level set while the menu was open
uint8_t g_uiOnAtOpen = 0;           // 1.4.2: [pGame+0x19CD] when the outer menu opened
char    g_pendingKey[64] = {};      // this machine: the slot of its menu's "Save" waiting for its tick (1.4.2: a client's too)
// test requests (harness thread -> pulse)
volatile LONG g_saveReq = 0;
char    g_saveReqKey[64] = {};
char    g_saveOut[200] = {};
volatile LONG g_saveDone = 0;
volatile LONG g_forceResult = 0;    // test: "co modal force N" - the next Esc menu returns N (test mode only)

struct Counters {
    std::atomic<uint32_t> menus{ 0 }, menuTicks{ 0 }, menuHeld{ 0 }, menuPasses{ 0 }, phaseSkips{ 0 }, maxGapMs{ 0 }, lastMenuMs{ 0 },
        lastMenuTicks{ 0 }, cursorSwallowed{ 0 }, savesQueued{ 0 }, savesRefused{ 0 }, savesDone{ 0 }, loadsRefused{ 0 },
        restartsRefused{ 0 }, exits{ 0 }, statesKept{ 0 }, hostLoads{ 0 }, hostRestarts{ 0 }, closed{ 0 }, cursorFixed{ 0 };
};
Counters g_n;
uint32_t g_menuTicksAtOpen = 0;

double NowMs() {
    static LARGE_INTEGER s_freq{};
    if (!s_freq.QuadPart) QueryPerformanceFrequency(&s_freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * 1000.0 / static_cast<double>(s_freq.QuadPart);
}

uint8_t* Game() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrGamePtr); }

// 0 off, 1 host, 2 client (Session::LanState)
int Role(bool* inEpoch = nullptr) {
    Session::LanState s;
    Session::GetLanState(s);
    if (inEpoch) *inEpoch = s.inEpoch;
    return s.role;
}

void Notice(const char* text) { Lan::Notice(text, 5000); }

// WP-40b: only while a session plays a level (an epoch runs, or the network is open and a level runs - a SYNC between two
// epochs). The main menu and every menu without a session keep the game's own Alt+Tab, exactly as in single-player (the
// user's first LAN test: the main menu held "active" through Alt+Tab). Main thread (the window procedure).
bool BackgroundRun() {
    if (!Config().backgroundRun) return false;
    bool inEpoch = false;
    const int role = Role(&inEpoch);
    return inEpoch || (role != 0 && Cmd::LevelActive());
}

BOOL WINAPI Hook_SetCursorPos(int x, int y) {
    const HWND game = WindowManager::GetGameWindow();
    if (game && GetForegroundWindow() != game) {
        g_n.cursorSwallowed.fetch_add(1, std::memory_order_relaxed);
        return TRUE;                // the player works in another window: the pointer is his
    }
    return o_SetCursorPos(x, y);
}

struct PassArg { uint8_t* game; bool tick; int how; };
void PassNested(void* p) {
    auto* a = static_cast<PassArg*>(p);
    a->how = Session::ModalPass(a->game, a->tick);
}

// pulse 400: the test requests; inside the Esc menu the level's ticks
void Pulse() {
    if (!OnMainThread()) return;
    if (g_saveReq) {
        char key[64];
        std::snprintf(key, sizeof(key), "%s", g_saveReqKey);
        InterlockedExchange(&g_saveReq, 0);
        char err[160] = {};
        const bool ok = Sync::MenuSaveTest(key, err, sizeof(err));
        std::snprintf(g_saveOut, sizeof(g_saveOut), "%s the menu's save of '%s' returned %d %s(queued %u refused %u done %u)", ok ? "ok" : "err",
                      key, ok ? 1 : 0, err, g_n.savesQueued.load(), g_n.savesRefused.load(), g_n.savesDone.load());
        InterlockedExchange(&g_saveDone, 1);
    }
    if (g_menuDepth <= 0 || g_inTick || Context() != Ctx::Live) return;
    uint8_t* game = Game();
    if (!game || !Cmd::LevelActive()) return;
    const double now = NowMs();
    if (now < g_nextDue) return;
    bool phase = false;
    Cmd::OpenDialogs(&phase);
    if (phase) {                    // a window of the level's logic above the menu: its tick is on the stack - never tick here
        g_n.phaseSkips.fetch_add(1, std::memory_order_relaxed);
        g_nextDue = now + 5.0;
        return;
    }
    bool inEpoch = false;
    const int role = Role(&inEpoch);
    const double tickMs = static_cast<double>(TickMs());
    if (!inEpoch && (role == 0 || !g_menuInEpoch)) {
        // no session, or the menu came up outside an epoch (the one a "Continue" load opens - the load's PostInitialize
        // and the SYNC wait for it): it stops the game as always. A menu opened IN an epoch keeps the loop passes after
        // the epoch ends: a SYNC's load (the sync's pass) closes it then
        g_nextDue = now + tickMs;
        return;
    }
    PassArg a{ game, inEpoch, 0 };
    g_inTick = true;
    Tick::RunNested(&PassNested, &a);
    g_inTick = false;
    g_n.menuPasses.fetch_add(1, std::memory_order_relaxed);
    const int32_t st = *reinterpret_cast<const int32_t*>(game + G_State);
    if (st != 0 && g_keptState == 0) {
        g_keptState = st;
        g_keptArg = *reinterpret_cast<const int32_t*>(game + G_StateArg);
        Logger::Info("Coop: modal - the level set state %d while the Esc menu is open (a load / SYNC / the mission's end): the menu "
                     "closes, the state is kept for after it.", st);
    }
    if (g_keptState != 0) {
        // the dialog loop closes itself on states 5..7 only after a key (0x0053C4B4): close the innermost window as it does
        // (0x0053BBE0, the window manager's "close") - the menu's own windows one after another, then the menu
        void* top = nullptr;
        Cmd::OpenDialogs(nullptr, &top);
        if (top && top != kBackdropDialog) {
            g_n.closed.fetch_add(1, std::memory_order_relaxed);
            reinterpret_cast<PFN_CloseModal>(kAddrCloseModal)(static_cast<uint8_t*>(top), nullptr);
        }
    }
    if (a.how == 1) {
        g_n.menuTicks.fetch_add(1, std::memory_order_relaxed);
        if (g_lastTickAt > 0.0) {
            const uint32_t gap = static_cast<uint32_t>(now - g_lastTickAt);
            if (gap > g_n.maxGapMs.load(std::memory_order_relaxed)) g_n.maxGapMs.store(gap, std::memory_order_relaxed);
        }
        g_lastTickAt = now;
        if (Tick::Hint() == Pace::CatchUp) g_nextDue = now;
        else {
            g_nextDue += tickMs;
            if (g_nextDue < now - 2.0 * tickMs || g_nextDue > now + tickMs) g_nextDue = now + tickMs;
        }
    } else if (a.how == 2) {
        g_n.menuHeld.fetch_add(1, std::memory_order_relaxed);
        g_nextDue = now + 2.0;      // the gate waits for the others' frames: try again soon (as Run's RetrySoon)
    } else {
        g_nextDue = now + tickMs;
    }
}

// after the Esc menu: the level's kept state, the session's rules for the menu's choice
void AfterMenu(uint8_t* game) {
    int32_t& st = *reinterpret_cast<int32_t*>(game + G_State);
    int32_t& arg = *reinterpret_cast<int32_t*>(game + G_StateArg);
    const int32_t chosen = st;
    bool inEpoch = false;
    const int role = Role(&inEpoch);
    if (g_keptState != 0) {
        // the level's own state closed the menu (a SYNC's load, the host's load, the mission's end) - never refused here;
        // the menu's result (0x00512482) erased it
        if (st != g_keptState) {
            st = g_keptState;
            arg = g_keptArg;
            g_n.statesKept.fetch_add(1, std::memory_order_relaxed);
        }
        Logger::Info("Coop: modal - state %d of the level set under the Esc menu goes on after it (the menu returned %d).", st, chosen);
    } else if (role == 2 && (chosen == kStateLoad || chosen == kStateRestart)) {
        st = 0;
        arg = 0;
        (chosen == kStateLoad ? g_n.loadsRefused : g_n.restartsRefused).fetch_add(1, std::memory_order_relaxed);
        Logger::Info("Coop: modal - the client's Esc menu chose %s - refused (only the host loads; his load brings everyone along).",
                     chosen == kStateLoad ? "a load (7)" : "\"Powtorz misje\" (5)");
        Notice(chosen == kStateLoad ? Lang::T("WCZYTUJE TYLKO GOSPODARZ - JEGO WCZYTANIE PRZENIESIE OBU",
                                              "ONLY THE HOST LOADS - FOR YOU BOTH")
                                    : Lang::T("MISJE POWTARZA TYLKO GOSPODARZ - JEGO DECYZJA PRZENIESIE OBU",
                                              "ONLY THE HOST RESTARTS THE MISSION - FOR YOU BOTH"));
    } else if (role == 2 && chosen == kStateExit) {
        g_n.exits.fetch_add(1, std::memory_order_relaxed);
        Logger::Info("Coop: modal - the client leaves the session through the Esc menu (exit, state 6).");
        Lan::StopJoining(Lang::T("OPUSCILES SESJE - URUCHOM GRE PONOWNIE, BY DOLACZYC", "YOU LEFT THE SESSION - START THE GAME AGAIN TO JOIN"));
        Session::Shutdown("the player left through the Esc menu");
    } else if (role == 1 && chosen == kStateLoad) {
        g_n.hostLoads.fetch_add(1, std::memory_order_relaxed);
        Logger::Info("Coop: modal - the host's Esc menu loads a save - the session's SYNC follows the load.");
    } else if (role == 1 && chosen == kStateRestart) {
        g_n.hostRestarts.fetch_add(1, std::memory_order_relaxed);
        Logger::Info("Coop: modal - the host's Esc menu restarts the mission - the session's SYNC follows.");
    }
    g_keptState = 0;
    g_keptArg = 0;
}

unsigned UiOnNow() {
    uint8_t* game = *reinterpret_cast<uint8_t* const volatile*>(kAddrGamePtr);
    return (game && Cmd::LevelActive()) ? game[G_UiOn] : 0xFFu;
}

// 1.4.2: the mission cursor after the Esc menu - a cutscene's start or end under it (the level ticked) decides, not the
// flag the menu saved when it opened (see kAddrCursorVisible)
void CursorAfterMenu(uint8_t* game, uint32_t ticks) {
    const uint8_t uiOn = game[G_UiOn];
    if (ticks == 0 || uiOn == g_uiOnAtOpen || uiOn > 1) return;
    volatile uint8_t& flag = *reinterpret_cast<volatile uint8_t*>(kAddrCursorFlag);
    if (flag == uiOn) return;
    if (std::memcmp(reinterpret_cast<const void*>(kAddrCursorVisible), kPrologCursorVisible, sizeof(kPrologCursorVisible)) != 0) {
        flag = uiOn;
    } else {
        reinterpret_cast<PFN_CursorVisible>(kAddrCursorVisible)(*reinterpret_cast<void**>(game + G_CursorMgr), nullptr, uiOn);
    }
    g_n.cursorFixed.fetch_add(1, std::memory_order_relaxed);
    Logger::Info("Coop: modal - a cutscene %s under the Esc menu: the mission cursor %s (the menu had put back the flag of its opening).",
                 uiOn ? "ended" : "began", uiOn ? "shown again" : "hidden");
}

void __fastcall Hook_Menu(uint8_t* game, void* edx) {
    if (!OnMainThread() || !game) { o_Menu(game, edx); return; }
    const bool outer = g_menuDepth == 0;
    if (outer) {
        g_n.menus.fetch_add(1, std::memory_order_relaxed);
        g_keptState = 0;
        g_keptArg = 0;
        g_menuOpenedAt = NowMs();
        g_nextDue = g_menuOpenedAt + static_cast<double>(TickMs());
        g_lastTickAt = 0.0;
        g_menuTicksAtOpen = g_n.menuTicks.load(std::memory_order_relaxed);
        bool inEpoch = false;
        const int role = Role(&inEpoch);
        g_menuInEpoch = inEpoch;
        g_uiOnAtOpen = game[G_UiOn];
        Logger::Info("Coop: modal - the Esc menu opens (%s%s): %s.", role == 1 ? "host" : (role == 2 ? "client" : "no network"),
                     inEpoch ? ", in an epoch" : "", inEpoch ? "the level ticks on under it" : "the game waits as always");
    }
    ++g_menuDepth;
    o_Menu(game, edx);
    --g_menuDepth;
    if (outer) {
        const LONG forced = InterlockedExchange(&g_forceResult, 0);
        if (forced > 0 && TestHarness::Enabled()) {
            // test: the menu's choice N as its buttons give it (0x00512482) - "Wczytaj" 7 / "Powtorz misje" 5 / "Wyjdz" 6
            *reinterpret_cast<int32_t*>(game + G_State) = static_cast<int32_t>(forced);
            *reinterpret_cast<int32_t*>(game + G_StateArg) = 0;
            Logger::Info("Coop: modal - TEST: the Esc menu's result replaced by state %ld (co modal force).", static_cast<long>(forced));
        }
        const double ms = NowMs() - g_menuOpenedAt;
        const uint32_t ticks = g_n.menuTicks.load(std::memory_order_relaxed) - g_menuTicksAtOpen;
        g_n.lastMenuMs.store(static_cast<uint32_t>(ms), std::memory_order_relaxed);
        g_n.lastMenuTicks.store(ticks, std::memory_order_relaxed);
        AfterMenu(game);
        CursorAfterMenu(game, ticks);
        Logger::Info("Coop: modal - the Esc menu closed after %.0f ms: %u tick(s) of the level under it, state %d.", ms, ticks,
                     *reinterpret_cast<const int32_t*>(game + G_State));
    }
}

// ---- verbs (harness thread) ----------------------------------------------------------------------------------------------
bool ValidKey(const char* s) {
    if (!s[0] || std::strlen(s) > 32) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')) return false;
    }
    return true;
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "focus")) {
        const bool off = !std::strcmp(args, "off"), on = !std::strcmp(args, "on");
        const HWND game = WindowManager::GetGameWindow();
        if ((!off && !on) || !game) { std::snprintf(out, size, "err usage: co focus off|on (the game's window %p)", static_cast<void*>(game)); return true; }
        // the path of a real Alt+Tab: Windows sends WM_ACTIVATEAPP to the game's window (window_manager.cpp, the game's own
        // procedure 0x004094F0). WP-40b: lParam = the marker 0x57503431 (window_manager.cpp kCoopFocusTestLParam; odd, never
        // a thread id) - test mode then lets the game's own deactivation run outside a session too (the main menu's check)
        const BOOL ok = PostMessageA(game, WM_ACTIVATEAPP, on ? TRUE : FALSE, on ? 0 : static_cast<LPARAM>(0x57503431));
        const InputFix::AcquireStats a = InputFix::GetAcquireStats();
        std::snprintf(out, size, ok ? "ok WM_ACTIVATEAPP(%s) posted (before it: active=%u fg=%d level=%d acquire(1) calls=%u ok=%u last=0x%08X->%u)"
                                    : "err PostMessage failed (%s)",
                      on ? "TRUE" : "FALSE", static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(0x006A6D27)),
                      GetForegroundWindow() == game ? 1 : 0, Cmd::LevelActive() ? 1 : 0, a.calls, a.ok, a.lastFrom, a.lastResult);
        return true;
    }
    if (std::strcmp(verb, "modal") != 0) return false;
    char sub[16] = {}, key[64] = {};
    const int n = std::sscanf(args, "%15s %63s", sub, key);
    if (n >= 1 && !std::strcmp(sub, "force")) {
        const long v = n >= 2 ? std::strtol(key, nullptr, 10) : 0;
        if (!TestHarness::Enabled() || (v != 5 && v != 6 && v != 7)) {
            std::snprintf(out, size, "err usage: co modal force 5|6|7 (test mode only): the next Esc menu returns that state");
            return true;
        }
        InterlockedExchange(&g_forceResult, v);
        std::snprintf(out, size, "ok the next Esc menu returns state %ld", v);
        return true;
    }
    if (n >= 1 && !std::strcmp(sub, "menusave")) {
        if (n < 2 || !ValidKey(key)) { std::snprintf(out, size, "err usage: co modal menusave KEY (letters, digits, _ -)"); return true; }
        InterlockedExchange(&g_saveDone, 0);
        std::snprintf(g_saveReqKey, sizeof(g_saveReqKey), "%s", key);
        InterlockedExchange(&g_saveReq, 1);
        for (int i = 0; i < 300 && !g_saveDone; ++i) Sleep(10);
        std::snprintf(out, size, "%s", g_saveDone ? g_saveOut : "err the game's thread did not take it within 3 s");
        return true;
    }
    std::snprintf(out, size, "ok modal menuOpen=%d menus=%u menuTicks=%u held=%u passes=%u phaseSkips=%u maxGapMs=%u lastMenuMs=%u "
                  "lastMenuTicks=%u cursorSwallowed=%u saves=%u/%u/%u(queued/refused/done) loadsRefused=%u restartsRefused=%u exits=%u "
                  "statesKept=%u closedByLevel=%u hostLoads=%u hostRestarts=%u cursorFixed=%u cursorFlag=%u uiOn=%u active=%u fg=%d",
                  g_menuDepth > 0 ? 1 : 0, g_n.menus.load(), g_n.menuTicks.load(), g_n.menuHeld.load(), g_n.menuPasses.load(),
                  g_n.phaseSkips.load(), g_n.maxGapMs.load(), g_n.lastMenuMs.load(), g_n.lastMenuTicks.load(), g_n.cursorSwallowed.load(),
                  g_n.savesQueued.load(), g_n.savesRefused.load(), g_n.savesDone.load(), g_n.loadsRefused.load(), g_n.restartsRefused.load(),
                  g_n.exits.load(), g_n.statesKept.load(), g_n.closed.load(), g_n.hostLoads.load(), g_n.hostRestarts.load(), g_n.cursorFixed.load(),
                  static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(kAddrCursorFlag)), UiOnNow(),
                  static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(0x006A6D27)),
                  WindowManager::GetGameWindow() && GetForegroundWindow() == WindowManager::GetGameWindow() ? 1 : 0);
    return true;
}
} // namespace

// ---- public ------------------------------------------------------------------------------------------------------------------
int MenuSave(const char* key) {
    if (!OnMainThread()) return kMenuSaveGame;
    bool inEpoch = false;
    const int role = Role(&inEpoch);
    if (role == 2) {
        // 1.4.2: the client's save is a session request - every machine saves at that tick (the host into the slot
        // "CoopGracz<N>" of its co-op folder, so that its own saves stay as they are; this machine into the chosen slot)
        if (!inEpoch || !Cmd::QueueRequest(CmdProto::kReqMenuSave, 0)) {
            g_n.savesRefused.fetch_add(1, std::memory_order_relaxed);
            Logger::Info("Coop: modal - the client's Esc menu saves '%s' - not sent (no epoch, or a session save waits already).", key ? key : "?");
            Notice(Lang::T("ZAPIS SESJI JUZ CZEKA - SPROBUJ ZA CHWILE", "A SESSION SAVE IS ALREADY WAITING - TRY AGAIN SOON"));
            return kMenuSaveRefused;
        }
        std::snprintf(g_pendingKey, sizeof(g_pendingKey), "%s", key ? key : "");
        g_n.savesQueued.fetch_add(1, std::memory_order_relaxed);
        Logger::Info("Coop: modal - the client's Esc menu saves '%s': a session request - every machine saves at that tick.", g_pendingKey);
        Notice(Lang::T("ZAPIS SESJI - ZA CHWILE U OBU GRACZY", "SESSION SAVE - IN A MOMENT FOR BOTH PLAYERS"));
        return kMenuSaveQueued;
    }
    if (role != 1 || !inEpoch) return kMenuSaveGame;      // alone: as the game does
    if (!Cmd::QueueSessionCommand(LockProto::C_SAVE_NAMED)) {
        Logger::Warn("Coop: modal - the host's Esc menu save '%s': a session save waits already - this one is not made.", key ? key : "?");
        Notice(Lang::T("ZAPIS SESJI JUZ CZEKA - SPROBUJ ZA CHWILE", "A SESSION SAVE IS ALREADY WAITING - TRY AGAIN SOON"));
        return kMenuSaveRefused;
    }
    std::snprintf(g_pendingKey, sizeof(g_pendingKey), "%s", key ? key : "");
    g_n.savesQueued.fetch_add(1, std::memory_order_relaxed);
    Logger::Info("Coop: modal - the host's Esc menu saves '%s': the session command SAVE_NAMED - every machine saves at that tick.",
                 g_pendingKey);
    Notice(Lang::T("ZAPIS SESJI - ZA CHWILE U OBU GRACZY", "SESSION SAVE - IN A MOMENT FOR BOTH PLAYERS"));
    return kMenuSaveQueued;
}

bool ExecuteMenuSave(uint32_t tick, int player) {
    // the asker's machine: the slot it chose; the others: the host's save -> "CoopGospodarz", a client's (1.4.2: its
    // request) -> "CoopGracz<N>" (N = its player number + 1) - never a slot of the other player's own
    const bool mine = player == Cmd::LocalPlayer();
    char other[24];
    if (player == 0) std::snprintf(other, sizeof(other), "%s", kClientSlot);
    else std::snprintf(other, sizeof(other), "CoopGracz%d", player + 1);
    const char* key = (mine && g_pendingKey[0]) ? g_pendingKey : other;
    const bool ok = Sync::SavePoint(key, tick, player);
    if (ok) g_n.savesDone.fetch_add(1, std::memory_order_relaxed);
    Logger::Info("Coop: modal - SAVE_NAMED of player %d at level tick %u: '%s' %s.", player, tick, key, ok ? "written" : "NOT written");
    if (mine) g_pendingKey[0] = 0;
    return ok;
}

bool MenuOpen() { return g_menuDepth > 0; }

bool Install() {
    if (g_installed) return true;
    g_installed = true;
    const bool bg = ClaimBackgroundRun(&BackgroundRun, "coop_modal");
    const bool cursor = PatchGameImport(kIatSetCursorPos, reinterpret_cast<void*>(&Hook_SetCursorPos),
                                        reinterpret_cast<void**>(&o_SetCursorPos), "SetCursorPos", "coop_modal");
    const bool menu = HookGame(kAddrPauseMenu, kPrologMenu, sizeof(kPrologMenu), reinterpret_cast<void*>(&Hook_Menu),
                               reinterpret_cast<void**>(&o_Menu), "RHGame Esc menu", "coop_modal");
    const bool pulse = Tick::AddPulse(Tick::kPulseModal, "modal: the level's ticks under the Esc menu; test requests", &Pulse);
    AddCommands("coop_modal", &Verbs);
    Logger::Info("Coop: modal - background run %s ([Coop] BackgroundRun=%d), SetCursorPos without the foreground %s, the Esc menu %s%s.",
                 bg ? "claimed" : "NOT claimed", Config().backgroundRun ? 1 : 0, cursor ? "swallowed" : "NOT handled",
                 menu ? "ticks the level in a session" : "NOT hooked (it stops the game as before)", pulse ? "" : " - the pulse NOT registered");
    return true;
}
} // namespace Coop::Modal
#endif
