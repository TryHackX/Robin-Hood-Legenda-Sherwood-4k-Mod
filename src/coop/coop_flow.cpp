#include "coop_flow.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_cmd.h"
#include "coop_session.h"
#include "coop_lan.h"
#include "coop_sync.h"
#include "coop_valid.h"
#include "coop_proto_lockstep.h"
#include "../lang.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_flow.h. WP-41. Nothing here is made before DllMain: plain values only (docs\COOP_PLAN.md §9 item 10).
namespace Coop::Flow {
namespace {
// ---- Game.exe (GOG); prologues read from the file with tools\fninfo.py, 2026-12-02 ----------------------------------------
constexpr uintptr_t kAddrGamePtr    = 0x006C0B3C;   // RHGame*
constexpr uintptr_t kAddrQuestion   = 0x005368D0;   // the message window's yes / no question (modal 0x00544B80), thiscall(win), ret
constexpr uintptr_t kAddrMakeMsg    = 0x0050EA80;   // the message window [pGame+0x29A8] made once, text / code / flag, shown; ret 0xC
constexpr uintptr_t kAddrMap        = 0x0050E880;   // the campaign map (modal), thiscall(pGame), ret
constexpr uintptr_t kAddrMsgShow    = 0x00536380;   // thiscall(win, bool open), ret 4 - 0: the closing animation (the game's "no")
constexpr uintptr_t kAddrHudBtnA    = 0x0050ECA0;   // thiscall(pGame, bool), ret 4 - HUD button +0x27D0 on (window +0xC0 = 1)
constexpr uintptr_t kAddrHudBtnB    = 0x0050EB80;   // ... +0x28BC (window +0xC0 = 0)
constexpr uintptr_t kAddrObjDone    = 0x004E3220;   // thiscall(E, u8 ask), ret 4 - "objectives done" ([E+0x4A50] / +0x4A51)
constexpr uintptr_t kAddrCloseModal = 0x0053BBE0;   // thiscall(mgr): the window manager closes its innermost modal window
constexpr uintptr_t kAddrPump       = 0x005E1380;   // PumpMessages, cdecl - the pulse runs inside (coop_tick)
constexpr uintptr_t kRetTick        = 0x004C6FFA;   // 0x0050EA80 from Tick (0x004C6FF5): "objectives done" (0xEB, 42)
constexpr uintptr_t kRetHudA        = 0x00510AF7;   // ... from the HUD: +0x27D0 (camp V 0xF1 / 0xFD 41, mission 0xEB 42)
constexpr uintptr_t kRetHudB        = 0x00510B82;   // +0x28BC (mission 0xEE 42 / camp 0xFF 44)
constexpr uintptr_t kRetHudC        = 0x00510BF9;   // +0x28BC (the other branch)
constexpr int W_Code = 0xBC, W_HudFlag = 0xC0;      // the window: its event's code, which HUD button
constexpr int G_State = 0x3550;
// WP-61: V in the camp ([pGame+0x5A], [pGame+0x57] == 0) saves "Sherwood" BEFORE its question (0x00510AC2) - the save's side
// effects (D17: finished sequences out, the translator reset, the grid's id counter) would stay on one machine only
constexpr uintptr_t kAddrCampSave   = 0x0050F3D0;   // the camp's save "Sherwood", thiscall(pGame), ret (only caller 0x00510AC2)
constexpr int G_Camp = 0x5A, G_Exchange = 0x57;
const uint8_t kPrologQuestion[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0xD1, 0x61, 0x66, 0x00, 0x50 };
const uint8_t kPrologMakeMsg[]  = { 0x6A, 0xFF, 0x68, 0x2B, 0x23, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50 };
const uint8_t kPrologMap[]      = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x16, 0x23, 0x66, 0x00, 0x50 };
const uint8_t kPrologCampSave[] = { 0x6A, 0xFF, 0x68, 0xC8, 0x23, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50 };
constexpr int kStageAfter = 905;                    // after the session's Complete (900)
constexpr int kPulse = 420;                         // after coop_modal (400), before coop_lan's line (450)

using PFN_Question = void(__fastcall*)(uint8_t* win, void* edx);
using PFN_MakeMsg  = void(__fastcall*)(uint8_t* game, void* edx, uint32_t text, uint32_t code, uint32_t flag);
using PFN_Map      = void(__fastcall*)(uint8_t* game, void* edx);
using PFN_CampSave = void(__fastcall*)(uint8_t* game, void* edx);
using PFN_MsgShow  = void(__fastcall*)(uint8_t* win, void* edx, uint32_t open);
using PFN_HudBtn   = void(__fastcall*)(uint8_t* game, void* edx, uint32_t on);
using PFN_ObjDone  = void(__fastcall*)(uint8_t* E, void* edx, uint32_t ask);
using PFN_Close    = void(__fastcall*)(void* mgr, void* edx);
using PFN_Pump     = void(__cdecl*)();
using PFN_Hide     = void(__fastcall*)(uint8_t* win, void* edx, uint32_t a);
using PFN_Text     = void*(__cdecl*)(void* out, uint32_t id);
constexpr uintptr_t kAddrText = 0x005E23D0;         // the game's text by id into a string object: cdecl(out, id) -> out
PFN_Question o_Question = nullptr;
PFN_CampSave o_CampSave = nullptr;
PFN_MakeMsg  o_MakeMsg = nullptr;
PFN_Map      o_Map = nullptr;

bool      g_installed = false;
// game thread
uintptr_t g_maker = 0;              // who made / showed the message window last (0x0050EA80's return address)
uint8_t*  g_clientWin = nullptr;    // client: the window whose question waits for the host
bool      g_clientWaiting = false;
bool      g_closeReq = false;       // CONFIRM_CLOSE executed: the waiting window closes at the question's next call
bool      g_missionEnded = false;   // client: its mission ended (result 1..3 kept from Run); the host's next level comes as SYNC
bool      g_endReq = false;         // client: its epoch ends in the next pulse (not inside the tick's stages)
bool      g_hostChoosing = false;   // host: its question / the campaign map is open
bool      g_hostGoingOn = false;    // host: its level ended in a session (STATUS "goes on") until its next epoch with others
uint32_t  g_lastEpoch = 0;
int       g_epochsWithOthers = 0;   // epochs with other players begun here (the test script counts them)
uint32_t  g_dialogsSeen = 0;        // Cmd::DialogsEntered() at the last pulse
bool      g_story = false;          // a window of the level is the innermost dialog
double    g_storySince = 0.0;
double    g_lastPulse = 0.0;
// test (SHERWOODFIX_TEST=1)
int       g_testCloseMs = -1;       // SHERWOODFIX_COOP_STORYCLOSE_MS=N[,N2,...]: the n-th window here after the n-th value (the
int       g_testClose[8] = {};      // last one repeats)
int       g_testCloseN = 0;
int       g_answer = 0;             // SHERWOODFIX_COOP_ANSWER: 1 yes, 2 no
int       g_answerMs = 3000;
int       g_takeId = 144;           // SHERWOODFIX_COOP_TAKEID
struct Step { char what[16]; int epoch; uint32_t tick; bool done; };
bool      g_closeSent = false;      // StoryClose closed the window seen now (a retry after 1 s if it is still there)
double    g_closeSentAt = 0.0;
Step      g_steps[8] = {};
int       g_nSteps = 0;
volatile LONG g_verbReq = 0;        // "co flow ask|win|take" from the harness thread: done in the pulse
uint32_t  g_verbCode = 0;

struct Counters {
    uint32_t qHost, qClient, yes, no, confirmQueued, confirmExec, confirmClosed, hudRefused, mapHost, mapRefused, mapResync,
             endsClient, endsHost, storyWindows, storyCloses, testWin, testTake, asks, campSaveSkipped, campNoResync;
    double   lastStoryMs;
};
Counters  g_n = {};

double NowMs() {
    static LARGE_INTEGER s_freq{};
    if (!s_freq.QuadPart) QueryPerformanceFrequency(&s_freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * 1000.0 / static_cast<double>(s_freq.QuadPart);
}
uint8_t* Game() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrGamePtr); }
uint32_t U32(const uint8_t* p, int off) { uint32_t v; std::memcpy(&v, p + off, 4); return v; }
bool ClientInSession(const Session::LanState& s) { return s.role == 2 && s.welcomed > 0; }
bool HostWithOthers(const Session::LanState& s) { return s.role == 1 && (s.welcomed > 0 || (s.inEpoch && s.members > 1)); }

// the game's "yes" without its event (0x0053696C..0x0053698C): the window hidden, its HUD button on again
void HideAsYes(uint8_t* win) {
    if (!win) return;
    const uintptr_t* vt = *reinterpret_cast<uintptr_t* const*>(win);
    reinterpret_cast<PFN_Hide>(vt[0x48 / 4])(win, nullptr, 0);
    reinterpret_cast<PFN_HudBtn>(win[W_HudFlag] ? kAddrHudBtnA : kAddrHudBtnB)(Game(), nullptr, 1);
}

// test: the host's answer after a pumped wait (as the modal loop: the pulses run, the level does not tick) - true = "yes" sent
bool TestAnswer(uint8_t* win) {
    const double until = NowMs() + g_answerMs;
    while (NowMs() < until) {
        reinterpret_cast<PFN_Pump>(kAddrPump)();
        Sleep(5);
    }
    if (g_answer == 1) {
        HideAsYes(win);
        const bool sent = Cmd::InjectLive(0, U32(win, W_Code), 0, 0, nullptr, nullptr);
        Logger::Info("Coop: flow - TEST: the host's question answered YES after %d ms (category 0 code %u %s).", g_answerMs, U32(win, W_Code),
                     sent ? "sent" : "NOT sent");
        return sent;
    }
    reinterpret_cast<PFN_MsgShow>(kAddrMsgShow)(win, nullptr, 0);
    Logger::Info("Coop: flow - TEST: the host's question answered NO after %d ms.", g_answerMs);
    return false;
}

// ---- hooks --------------------------------------------------------------------------------------------------------------
void __fastcall Hook_Question(uint8_t* win, void* edx) {
    if (!OnMainThread() || !win) { o_Question(win, edx); return; }
    Session::LanState s;
    Session::GetLanState(s);
    if (ClientInSession(s)) {
        // a client: the host answers for both - the question never opens here; the window waits (the drawing calls this every
        // frame while it waits): the host's "yes" ends the mission in the tick, its "no" comes as CONFIRM_CLOSE
        if (!g_clientWaiting || g_clientWin != win) {
            g_clientWaiting = true;
            g_clientWin = win;
            ++g_n.qClient;
            Logger::Info("Coop: flow - the question of the message window (code %u, made by %08X) opens only at the host - this window waits "
                         "for his answer.", U32(win, W_Code), static_cast<unsigned>(g_maker));
        }
        if (g_closeReq) {
            g_closeReq = false;
            g_clientWaiting = false;
            g_clientWin = nullptr;
            ++g_n.confirmClosed;
            reinterpret_cast<PFN_MsgShow>(kAddrMsgShow)(win, nullptr, 0);
            Logger::Info("Coop: flow - CONFIRM_CLOSE: the host said no - the waiting window closes.");
        }
        return;
    }
    if (!HostWithOthers(s)) { o_Question(win, edx); return; }
    // the host: its answer counts for everyone; the others see "GOSPODARZ WYBIERA" (STATUS) meanwhile
    ++g_n.qHost;
    const uintptr_t maker = g_maker;
    const uint32_t code = U32(win, W_Code);
    const uint32_t taken0 = Cmd::SessionTakenCount();
    g_hostChoosing = true;
    Session::SetLocalStatus(ValidProto::ST_CHOOSING);
    Logger::Info("Coop: flow - the host's question (code %u, the window made by %08X%s) - the others see GOSPODARZ WYBIERA.", code,
                 static_cast<unsigned>(maker), maker == kRetTick ? " = Tick" : "");
    bool yes;
    if (g_answer && TestHarness::Enabled()) yes = TestAnswer(win);
    else {
        o_Question(win, edx);
        yes = Cmd::SessionTakenCount() != taken0;   // "yes" sends the window's code through the translator (coop_cmd SESSION)
    }
    g_hostChoosing = false;
    if (yes) {
        ++g_n.yes;
        if (code == 41) g_hostGoingOn = true;      // the mission starts at once at the host; the clients wait for its SYNC
    } else {
        ++g_n.no;
        if (maker == kRetTick && s.inEpoch && Cmd::QueueSessionCommand(LockProto::C_CONFIRM_CLOSE)) ++g_n.confirmQueued;
        // WP-61: NO to V in the camp - the "Sherwood" save before the question ran at the host only (D17) - a SYNC of the camp
        uint8_t* g = Game();
        if (maker == kRetHudA && code == 41 && g && g[G_Camp] == 1 && !g[G_Exchange] && Cmd::LevelActive() &&
            Session::HostResync("the camp's V question answered no (its Sherwood save ran at the host only)")) {
            ++g_n.campNoResync;
            Logger::Info("Coop: flow - the camp's V answered NO: its Sherwood save changed the host only - a SYNC of the camp follows.");
        }
    }
    Logger::Info("Coop: flow - the host answered %s (code %u)%s.", yes ? "YES" : "NO", code,
                 (!yes && maker == kRetTick) ? " - CONFIRM_CLOSE closes the window at every machine" : "");
    Session::SetLocalStatus(g_hostGoingOn ? ValidProto::ST_GOING_ON : ValidProto::ST_NONE);
}

void __fastcall Hook_MakeMsg(uint8_t* game, void* edx, uint32_t text, uint32_t code, uint32_t flag) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (OnMainThread()) {
        if (ret == kRetHudA || ret == kRetHudB || ret == kRetHudC) {
            Session::LanState s;
            Session::GetLanState(s);
            if (ClientInSession(s)) {
                ++g_n.hudRefused;
                Lan::Notice(code == 41 ? Lang::T("MISJE ROZPOCZYNA GOSPODARZ - JEGO WYBOR PRZENIESIE OBU",
                                                 "ONLY THE HOST STARTS THE MISSION - FOR YOU BOTH")
                            : (code == 44 ? Lang::T("MAPE KAMPANII OTWIERA GOSPODARZ - JEGO WYBOR PRZENIESIE OBU",
                                                    "ONLY THE HOST OPENS THE CAMPAIGN MAP - FOR YOU BOTH")
                                          : Lang::T("MISJE KONCZY GOSPODARZ - JEGO DECYZJA PRZENIESIE OBU",
                                                    "ONLY THE HOST ENDS THE MISSION - FOR YOU BOTH")), 4000);
                Logger::Info("Coop: flow - the client's HUD button (text %u, code %u) refused: only the host decides.", text, code);
                return;
            }
        }
        g_maker = ret;
        g_closeReq = false;             // a new window: a new question
        g_clientWaiting = false;
        g_clientWin = nullptr;
    }
    o_MakeMsg(game, edx, text, code, flag);
}

// WP-61: the camp's "Sherwood" save of V (0x00510AC2) - at a client in a session not made: only the host starts the mission
// (its V saves, asks and starts; Hook_MakeMsg refuses the client's window right after this)
void __fastcall Hook_CampSave(uint8_t* game, void* edx) {
    if (OnMainThread()) {
        Session::LanState s;
        Session::GetLanState(s);
        if (ClientInSession(s)) {
            ++g_n.campSaveSkipped;
            Logger::Info("Coop: flow - the client's V in the camp: its Sherwood save skipped (only the host's V saves and starts the mission).");
            return;
        }
    }
    o_CampSave(game, edx);
}

void __fastcall Hook_Map(uint8_t* game, void* edx) {
    if (!OnMainThread()) { o_Map(game, edx); return; }
    Session::LanState s;
    Session::GetLanState(s);
    if (ClientInSession(s)) {
        ++g_n.mapRefused;
        Lan::Notice(Lang::T("MAPE KAMPANII OTWIERA GOSPODARZ - JEGO WYBOR PRZENIESIE OBU",
                            "ONLY THE HOST OPENS THE CAMPAIGN MAP - FOR YOU BOTH"), 4000);
        Logger::Info("Coop: flow - the campaign map at the client refused: the host chooses (a SYNC brings his choice).");
        return;
    }
    if (!HostWithOthers(s)) { o_Map(game, edx); return; }
    ++g_n.mapHost;
    g_hostChoosing = true;
    Session::SetLocalStatus(ValidProto::ST_CHOOSING);
    Logger::Info("Coop: flow - the host's campaign map - the others see GOSPODARZ WYBIERA.");
    o_Map(game, edx);
    g_hostChoosing = false;
    const int32_t st = game ? *reinterpret_cast<const int32_t*>(game + G_State) : 0;
    if (st != 0) g_hostGoingOn = true;
    // §5.8: the map changed the campaign at the host only - the level going on gets a SYNC (its save and load in place)
    else if (Cmd::LevelActive() && Session::HostResync("the campaign map closed")) ++g_n.mapResync;
    Logger::Info("Coop: flow - the host's campaign map closed (state %d)%s.", st, st == 0 ? " - a SYNC of the level follows" : " - the level ends");
    Session::SetLocalStatus(g_hostGoingOn ? ValidProto::ST_GOING_ON : ValidProto::ST_NONE);
}

// ---- tick stage 905 (after): the mission's end -----------------------------------------------------------------------------
void AfterTick(Tick::Info& t) {
    if (t.result < 1 || t.result > 3) return;
    Session::LanState s;
    Session::GetLanState(s);
    if (!s.inEpoch || s.members < 2) return;
    if (s.role == 2) {
        // §5.7: the host's 42 ended the mission at every machine at this tick; the host goes on as in the game alone, this
        // machine keeps its level (Run's state 0) until the host's next level comes as a SYNC
        ++g_n.endsClient;
        g_missionEnded = true;
        g_endReq = true;
        Logger::Info("Coop: flow - the mission ended at this client (the tick returned %d at level tick %u) - the level stays, the host goes "
                     "on and his SYNC brings the next one.", t.result, Cmd::LevelTick());
        t.result = 0;
    } else if (s.role == 1) {
        ++g_n.endsHost;
        g_hostGoingOn = true;
        Logger::Info("Coop: flow - the mission ended at the host (the tick returned %d at level tick %u) - the others wait for its next level.",
                     t.result, Cmd::LevelTick());
    }
}

// ---- the test script ---------------------------------------------------------------------------------------------------------
void DoStep(const char* what) {
    uint8_t* game = Game();
    if (!std::strcmp(what, "ask41") || !std::strcmp(what, "ask44") || !std::strcmp(what, "ask42")) {
        const uint32_t code = static_cast<uint32_t>(std::atoi(what + 3));
        const uint32_t text = code == 41 ? 0xFD : (code == 44 ? 0xFF : 0xEE);
        ++g_n.asks;
        Logger::Info("Coop: flow - TEST: the message window with the question %u (code %u) as the HUD makes it.", text, code);
        // as the HUD (0x00510AD3..0x00510AF2): the text object from 0x005E23D0(out, id), its pointer to 0x0050EA80 (the window
        // copies it; the object's own block is left - test only)
        alignas(8) uint8_t textObj[64] = {};
        void* str = reinterpret_cast<PFN_Text>(kAddrText)(textObj, text);
        if (game && str) reinterpret_cast<PFN_MakeMsg>(kAddrMakeMsg)(game, nullptr, reinterpret_cast<uint32_t>(str), code, code == 44 ? 0 : 1);
    } else if (!std::strcmp(what, "win")) {
        Logger::Info("Coop: flow - TEST: C_TEST_WIN queued: %d.", Cmd::QueueSessionCommand(LockProto::C_TEST_WIN) ? 1 : 0);
    } else if (!std::strcmp(what, "take")) {
        Logger::Info("Coop: flow - TEST: C_TEST_TAKE queued: %d.", Cmd::QueueSessionCommand(LockProto::C_TEST_TAKE) ? 1 : 0);
    } else if (!std::strncmp(what, "load", 4) && what[4]) {
        char err[160] = {};
        const bool ok = Sync::RequestLoad(what + 4, false, err, sizeof(err));
        Logger::Info("Coop: flow - TEST: the host loads '%s' (a SYNC brings the others): %s%s.", what + 4, ok ? "asked" : "REFUSED - ", ok ? "" : err);
    }
}

void ParseSteps(const char* v) {
    // "ask41@1:150;take@2:100;win@2:400"
    const char* p = v;
    while (*p && g_nSteps < static_cast<int>(sizeof(g_steps) / sizeof(g_steps[0]))) {
        Step st{};
        int e = 0, t = 0, n = 0;
        char what[16] = {};
        if (std::sscanf(p, "%15[A-Za-z0-9]@%d:%d%n", what, &e, &t, &n) == 3 && n > 0 && e > 0 && t >= 0) {
            std::snprintf(st.what, sizeof(st.what), "%s", what);
            st.epoch = e;
            st.tick = static_cast<uint32_t>(t);
            g_steps[g_nSteps++] = st;
            p += n;
        }
        const char* q = std::strchr(p, ';');
        if (!q) break;
        p = q + 1;
    }
}

// ---- pulse 420 -----------------------------------------------------------------------------------------------------------------
void Pulse() {
    if (!OnMainThread()) return;
    const double now = NowMs();
    if (now - g_lastPulse < 20.0) return;
    g_lastPulse = now;
    if (InterlockedExchange(&g_verbReq, 0)) {
        char what[8];
        if (g_verbCode == 1) std::snprintf(what, sizeof(what), "win");
        else if (g_verbCode == 2) std::snprintf(what, sizeof(what), "take");
        else std::snprintf(what, sizeof(what), "ask%u", g_verbCode);
        DoStep(what);
    }
    Session::LanState s;
    Session::GetLanState(s);
    if (s.role == 0) {
        g_hostGoingOn = g_missionEnded = g_clientWaiting = false;
        return;
    }
    uint32_t ep = 0, next = 0;
    const bool inEp = Session::EpochTick(ep, next);
    if (inEp && s.members > 1 && ep != g_lastEpoch) {
        g_lastEpoch = ep;
        ++g_epochsWithOthers;
        if (g_hostGoingOn || g_missionEnded) Logger::Info("Coop: flow - epoch %u with the others began - the level's change is over.", ep);
        g_hostGoingOn = false;
        g_missionEnded = false;
    }
    if (g_endReq) {
        g_endReq = false;
        Session::EndEpochHere("the mission ended - the host goes on, his SYNC brings the next level (WP-41)");
        if (g_clientWaiting && g_clientWin) HideAsYes(g_clientWin);     // as the host's "yes" left his
        g_clientWaiting = false;
        g_clientWin = nullptr;
    }
    // a window of the level's script (PostInitialize's text, a conversation in the tick): reading - and [Coop] StoryClose
    const uint32_t dialogs = Cmd::DialogsEntered();
    const bool story = Cmd::TopDialogInPhase();
    if (story && (!g_story || dialogs != g_dialogsSeen)) {
        if (g_story) Logger::Info("Coop: flow - the window of the level closed after %.1f s (the next one opened).", (now - g_storySince) / 1000.0);
        g_storySince = now;
        g_closeSent = false;
        ++g_n.storyWindows;
        Logger::Info("Coop: flow - a window of the level's script is open (window %u here) - this player reads it.", g_n.storyWindows);
    } else if (!story && g_story) {
        g_n.lastStoryMs = now - g_storySince;
        Logger::Info("Coop: flow - the window of the level closed after %.1f s.", g_n.lastStoryMs / 1000.0);
    }
    g_story = story;
    g_dialogsSeen = dialogs;
    if (story) {
        if (g_testCloseN > 0) {
            const int i = static_cast<int>(g_n.storyWindows) - 1;
            g_testCloseMs = g_testClose[i < 0 ? 0 : (i >= g_testCloseN ? g_testCloseN - 1 : i)];
        }
        const int limitMs = (g_testCloseMs >= 0 && TestHarness::Enabled()) ? g_testCloseMs : Session::StoryCloseSec() * 1000;
        void* top = nullptr;
        bool phase = false;
        Cmd::OpenDialogs(&phase, &top);
        if (limitMs > 0 && now - g_storySince >= limitMs && top && top != kBackdropDialog && (!g_closeSent || now - g_closeSentAt >= 1000.0)) {
            ++g_n.storyCloses;
            Logger::Info("Coop: flow - the window of the level open %.1f s - closed by %s (%d ms).", (now - g_storySince) / 1000.0,
                         g_testCloseMs >= 0 ? "the test's STORYCLOSE_MS" : "the host's StoryClose", limitMs);
            g_closeSent = true;          // once (a retry after 1 s while it stays); a conversation's next page gets its own time
            g_closeSentAt = now;
            reinterpret_cast<PFN_Close>(kAddrCloseModal)(top, nullptr);
        }
    }
    bool anyPhase = false;
    Cmd::OpenDialogs(&anyPhase);
    uint8_t kind = ValidProto::ST_NONE;
    if (s.role == 1 && g_hostChoosing) kind = ValidProto::ST_CHOOSING;
    else if (anyPhase) kind = ValidProto::ST_READING;
    else if (s.role == 1 && g_hostGoingOn) kind = ValidProto::ST_GOING_ON;
    Session::SetLocalStatus(kind);
    // the test script (the host, in its epochs with others)
    if (g_nSteps && TestHarness::Enabled() && s.role == 1 && inEp && s.members > 1) {
        for (int i = 0; i < g_nSteps; ++i) {
            Step& st = g_steps[i];
            if (st.done || st.epoch != g_epochsWithOthers || next < st.tick) continue;
            st.done = true;
            Logger::Info("Coop: flow - TEST step '%s' at tick %u of epoch %u (the %d-th with the others).", st.what, next, ep, g_epochsWithOthers);
            DoStep(st.what);
        }
    }
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (std::strcmp(verb, "flow") != 0) return false;
    char key[16] = {};
    unsigned code = 0;
    std::sscanf(args ? args : "", "%15s %u", key, &code);
    if (!std::strcmp(key, "answer")) {
        // WP-61 test: the host's next answers (as SHERWOODFIX_COOP_ANSWER) - "co flow answer yes|no [MS]"
        char yn[8] = {};
        unsigned ms = 0;
        if (!TestHarness::Enabled()) { std::snprintf(out, size, "err test mode only"); return true; }
        if (std::sscanf(args, "%*15s %7s %u", yn, &ms) < 1 || (std::strcmp(yn, "yes") && std::strcmp(yn, "no"))) {
            std::snprintf(out, size, "err usage: co flow answer yes|no [MS]");
            return true;
        }
        g_answer = yn[0] == 'y' ? 1 : 2;
        if (ms) g_answerMs = static_cast<int>(ms);
        std::snprintf(out, size, "ok flow answer %s after %d ms", g_answer == 1 ? "yes" : "no", g_answerMs);
        return true;
    }
    if (!std::strcmp(key, "ask") || !std::strcmp(key, "win") || !std::strcmp(key, "take")) {
        if (!TestHarness::Enabled()) { std::snprintf(out, size, "err test mode only"); return true; }
        g_verbCode = !std::strcmp(key, "win") ? 1u : (!std::strcmp(key, "take") ? 2u : (code ? code : 41u));
        InterlockedExchange(&g_verbReq, 1);
        std::snprintf(out, size, "ok flow %s queued for the pulse", key);
        return true;
    }
    std::snprintf(out, size,
                  "ok flow qHost=%u qClient=%u yes=%u no=%u confirm=%u/%u/%u hudRefused=%u map=%u/%u/%u ends=%u/%u story=%u closes=%u lastStoryMs=%.0f "
                  "test=%u/%u/%u waiting=%d ended=%d choosing=%d goingOn=%d status=%u,%u epochsWithOthers=%d storyClose=%d campSaveSkipped=%u campNoResync=%u",
                  g_n.qHost, g_n.qClient, g_n.yes, g_n.no, g_n.confirmQueued, g_n.confirmExec, g_n.confirmClosed, g_n.hudRefused, g_n.mapHost,
                  g_n.mapRefused, g_n.mapResync, g_n.endsHost, g_n.endsClient, g_n.storyWindows, g_n.storyCloses, g_n.lastStoryMs, g_n.asks,
                  g_n.testTake, g_n.testWin, g_clientWaiting ? 1 : 0, g_missionEnded ? 1 : 0, g_hostChoosing ? 1 : 0, g_hostGoingOn ? 1 : 0,
                  Session::PeerStatus(0), Session::PeerStatus(1), g_epochsWithOthers, Session::StoryCloseSec(), g_n.campSaveSkipped, g_n.campNoResync);
    return true;
}
} // namespace

void ExecuteSession(uint8_t ctl, uint32_t levelTick, uint8_t* E) {
    if (ctl == LockProto::C_CONFIRM_CLOSE) {
        ++g_n.confirmExec;
        g_closeReq = true;          // the waiting window (a client's) closes at the question's next call, from the drawing
        Logger::Info("Coop: flow - CONFIRM_CLOSE at level tick %u (the host said no)%s.", levelTick, g_clientWaiting ? " - the waiting window closes" : "");
        return;
    }
    if (!TestHarness::Enabled()) {
        Logger::Warn("Coop: flow - test session command 0x%02X at level tick %u ignored: this process is not in test mode.", ctl, levelTick);
        return;
    }
    if (ctl == LockProto::C_TEST_WIN && E) {
        ++g_n.testWin;
        reinterpret_cast<PFN_ObjDone>(kAddrObjDone)(E, nullptr, 1);
        Logger::Info("Coop: flow - TEST: objectives done, ask (0x004E3220(E, 1)) at level tick %u - the next tick opens the question.", levelTick);
    } else if (ctl == LockProto::C_TEST_TAKE) {
        ++g_n.testTake;
        char cmd[48], out[200] = {};
        std::snprintf(cmd, sizeof(cmd), "scam take %d", g_takeId);
        Coop::Command(cmd, out, sizeof(out));       // coop_cam: taken in this tick's stage 505 (the same tick everywhere)
        Logger::Info("Coop: flow - TEST: take of object %d at level tick %u: %s.", g_takeId, levelTick, out);
    }
}

bool ClientWaitsForHost() { return g_clientWaiting; }
bool ClientMissionEnded() { return g_missionEnded; }

bool Install() {
    if (g_installed) return true;
    g_installed = true;
    if (TestHarness::Enabled()) {
        char v[256] = {};
        if (GetEnvironmentVariableA("SHERWOODFIX_COOP_STORYCLOSE_MS", v, sizeof(v)) > 0) {
            for (const char* p = v; *p && g_testCloseN < 8;) {
                g_testClose[g_testCloseN++] = std::atoi(p);
                const char* q = std::strchr(p, ',');
                if (!q) break;
                p = q + 1;
            }
            g_testCloseMs = g_testCloseN ? g_testClose[0] : -1;
        }
        if (GetEnvironmentVariableA("SHERWOODFIX_COOP_ANSWER", v, sizeof(v)) > 0) {
            g_answer = !_strnicmp(v, "yes", 3) ? 1 : (!_strnicmp(v, "no", 2) ? 2 : 0);
            const char* c = std::strchr(v, ':');
            if (c && std::atoi(c + 1) > 0) g_answerMs = std::atoi(c + 1);
        }
        if (GetEnvironmentVariableA("SHERWOODFIX_COOP_TAKEID", v, sizeof(v)) > 0) g_takeId = std::atoi(v);
        if (GetEnvironmentVariableA("SHERWOODFIX_COOP_FLOWTEST", v, sizeof(v)) > 0) ParseSteps(v);
        if (g_testCloseMs >= 0 || g_answer || g_nSteps)
            Logger::Info("Coop: flow - TEST: STORYCLOSE_MS=%d ANSWER=%d:%d TAKEID=%d steps=%d.", g_testCloseMs, g_answer, g_answerMs, g_takeId, g_nSteps);
    }
    int hooks = 0;
    hooks += HookGame(kAddrQuestion, kPrologQuestion, sizeof(kPrologQuestion), reinterpret_cast<void*>(&Hook_Question),
                      reinterpret_cast<void**>(&o_Question), "the message window's question", "coop_flow") ? 1 : 0;
    hooks += HookGame(kAddrMakeMsg, kPrologMakeMsg, sizeof(kPrologMakeMsg), reinterpret_cast<void*>(&Hook_MakeMsg),
                      reinterpret_cast<void**>(&o_MakeMsg), "the message window made", "coop_flow") ? 1 : 0;
    hooks += HookGame(kAddrMap, kPrologMap, sizeof(kPrologMap), reinterpret_cast<void*>(&Hook_Map), reinterpret_cast<void**>(&o_Map),
                      "the campaign map", "coop_flow") ? 1 : 0;
    hooks += HookGame(kAddrCampSave, kPrologCampSave, sizeof(kPrologCampSave), reinterpret_cast<void*>(&Hook_CampSave),
                      reinterpret_cast<void**>(&o_CampSave), "the camp's Sherwood save (V)", "coop_flow") ? 1 : 0;   // WP-61
    const bool stage = Tick::AddStage(kStageAfter, "flow: the mission's end at a client - its level kept, the host's SYNC brings the next", nullptr,
                                      &AfterTick);
    const bool pulse = Tick::AddPulse(kPulse, "flow: STATUS, StoryClose, the test script", &Pulse);
    AddCommands("coop_flow", &Verbs);
    Logger::Info("Coop: flow - installed (WP-41, WP-61): %d of 4 hooks, stage %s, pulse %s; StoryClose %d s (the host's).", hooks, stage ? "ok" : "NOT",
                 pulse ? "ok" : "NOT", Config().storyClose);
    return hooks == 4 && stage && pulse;
}
} // namespace Coop::Flow
#endif
