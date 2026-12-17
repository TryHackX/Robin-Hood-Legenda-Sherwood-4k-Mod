#include "coop_cmd.h"

#if SHERWOODFIX_COOP
#include "coop_lock.h"
#include "coop_tick.h"
#include "coop_test.h"
#include "coop_proto_lockstep.h"
#include "coop_sync.h"
#include "coop_session.h"
#include "coop_valid.h"
#include "coop_view.h"
#include "coop_modal.h"
#include "coop_flow.h"
#include "coop_marks.h"
#include "coop_lan.h"
#include "coop_det.h"
#include "coop_cam.h"
#include "coop_ff.h"
#include "../lang.h"
#include "../logger.h"

#include <windows.h>
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <new>

#pragma intrinsic(_ReturnAddress, _AddressOfReturnAddress)

// See coop_cmd.h. WP-10a (docs\COOP_PLAN.md §8.2): capture at the translator's entry, the event classes, the
// translator objects of the players and of the world and their life cycle, the routing of the logic's events, the
// execution in the tick with the delay D inside the command context, the dialog loop's context (OnDialog).
// Nothing here is made before DllMain: plain arrays and plain values only (docs\COOP_PLAN.md §9 item 10).
//
// Coop::LiveTranslator() (pause of the test harness, RefreshHud) answers the live object for the whole level -
// SetLiveTranslator(live) from the objects' making to their release - whatever the pair holds at the moment.
namespace Coop::Cmd {
const char* ContextName();
namespace {
using namespace CmdProto;

// ---- Game.exe (GOG). Prologues read from the file with tools\fninfo.py, 2026-11-29 ---------------------------------
constexpr uintptr_t kAddrEnginePtr      = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrTranslatorFn   = 0x005460C0;   // HandleEvent, thiscall(tr, Event*), ret 4
constexpr uintptr_t kAddrTranslatorEnd  = 0x00546F50;   // the end of its code (its jump tables follow)
constexpr uintptr_t kAddrEngineListener = 0x004DC2C0;   // thiscall(E+0x60, Event*), ret 4
constexpr uintptr_t kAddrGameListener   = 0x00512580;   // thiscall(pGame, Event*), ret 4
constexpr uintptr_t kAddrGameCtor       = 0x0050B640;   // RHGame::RHGame, thiscall(pGame, a, b, c), ret 0xC
constexpr uintptr_t kAddrGameDtor       = 0x0050A020;   // RHGame::~RHGame, thiscall(pGame), ret
constexpr uintptr_t kAddrScreenToWorld  = 0x004DEE70;   // thiscall(E, Vec2* out), ret 4: [[E+0x68]+0x84] / zoom + camera
constexpr uintptr_t kAddrSwing          = 0x00547600;   // thiscall(tr, Vec2* fighterOnScreen, Vec2* dir), ret 8 -> 0..10
constexpr uintptr_t kAddrNew            = 0x006428B5;   // operator new, cdecl(size)
constexpr uintptr_t kAddrTrCtor         = 0x00545BD0;   // translator constructor, thiscall(this), ret
constexpr uintptr_t kAddrTrDelete       = 0x00545ED0;   // translator deleting destructor, thiscall(this, flags), ret 4
constexpr uintptr_t kAddrAddListener    = 0x00547080;   // thiscall(tr, listener), ret 4
constexpr uintptr_t kAddrEvent0         = 0x005490A0;   // category 0: thiscall(ev, code, param), ret 8
constexpr uintptr_t kAddrEvent1         = 0x005491A0;   // category 1: thiscall(ev, subtype, Vec2*, flags), ret 0xC
constexpr uintptr_t kAddrEvent2         = 0x005492A0;   // category 2: thiscall(ev, code, arg, param), ret 0xC
constexpr uintptr_t kAddrFighting       = 0x004E1890;   // "a selected hero fights", thiscall(E), ret -> al
constexpr uintptr_t kAddrFightEnd       = 0x004DE170;   // the Tick block 0x004C7633's call, thiscall(E, a, b, c), ret 0xC
constexpr uintptr_t kAddrSetCamera      = 0x004DB7F0;   // thiscall(E, Vec2*), ret 4 (floor of both)
constexpr uintptr_t kAddrHover          = 0x004DD410;   // the hover, thiscall(E, Vec2* world), ret 4 (drawing 0x004D0A7B,
                                                        // the listener's kat. 0 13 / 16 at 0x004DCCAB) - WP-31b calls it
const uint8_t kPrologHover[]      = { 0x6A, 0xFF, 0x68, 0xD8, 0xE4, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
constexpr uintptr_t kAddrFrameAim       = 0x004C9DA0;   // thiscall(E), ret: the drawing's second call after the hover
                                                        // (0x004D0A82, its only caller): an action mode's aim (modes 1..19)
const uint8_t kPrologFrameAim[]   = { 0x6A, 0xFF, 0x68, 0x40, 0xC8, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };

// WP-32b: the HUD's direct calls of the simulation (docs\coop\WP-30b.md §4, docs\COOP_PLAN.md §2.16) - hooked, recognised by
// their CALL SITE (the return address) in the live context and taken as commands; every other caller (the logic: 0x004E3260
// at a mission's end, the panel's load 0x005D9493, the barrier's control test) passes through. Bytes read from the file with
// tools\fninfo.py, 2026-12-02
constexpr uintptr_t kAddrHeroState  = 0x004A05A0;   // thiscall(pc), ret: the panel's button +0x5FC (0x005D8353)
constexpr uintptr_t kAddrPanelReset = 0x005D7530;   // thiscall(panel), ret -> al 1: right after it (0x005D835A)
constexpr uintptr_t kAddrPanelState = 0x005D73D0;   // thiscall(panel), ret: the panel into the button's state (test only)
constexpr uintptr_t kAddrDrop       = 0x004E17C0;   // thiscall(E, target, mode), ret 8: 0x005D9F00's call (0x005DA16B)
constexpr uintptr_t kAddrFinishSlot = 0x004A1900;   // thiscall(pc, slot), ret 4: the drop's completion (0x005D7FC5)
constexpr uintptr_t kAddrFinishStop = 0x0046BB80;   // thiscall(pc), ret: ... without an item slot (0x005D7FD2)
constexpr uintptr_t kAddrVecCtor    = 0x005FC030;   // the temporary point 0x005D9F00 gives the target's check, thiscall(this)
constexpr uintptr_t kAddrVecDtor    = 0x005FC080;   //   its destructor, thiscall(this)
constexpr uintptr_t kRetHeroState = 0x005D8358, kRetPanelReset = 0x005D835F, kRetDrop = 0x005DA170, kRetFinishSlot = 0x005D7FCA,
                    kRetFinishStop = 0x005D7FD7;
const uint8_t kPrologHeroState[]  = { 0x56, 0x8B, 0xF1, 0x6A, 0x01, 0x6A, 0x00, 0x8B, 0x86, 0x00, 0x06, 0x00, 0x00 };
const uint8_t kPrologPanelReset[] = { 0x56, 0x8B, 0xF1, 0x6A, 0x01, 0x8B, 0x86, 0xA0, 0x00, 0x00, 0x00 };
const uint8_t kPrologPanelState[] = { 0x6A, 0xFF, 0x68, 0x00, 0x1B, 0x67, 0x00 };
const uint8_t kPrologDrop[]       = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0xF0, 0xEA, 0x65, 0x00 };
const uint8_t kPrologFinishSlot[] = { 0x53, 0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x8B, 0xD9, 0x81, 0xE5, 0xFF, 0xFF, 0x00, 0x00 };
const uint8_t kPrologFinishStop[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x50, 0x8B, 0x88, 0x8C, 0x00, 0x00, 0x00 };
constexpr int PC_Panel = 0x4EC, PC_StateObj = 0x600, E_TwoClick = 0x4D85;
// WP-61: the camp (docs\coop\WP-30c.md §1-§2, docs\coop\WP-61.md)
constexpr uintptr_t kAddrGameObj     = 0x006C0B3C;   // RHGame*
constexpr uintptr_t kAddrCampaignObj = 0x006C07FC;   // the campaign
constexpr uintptr_t kAddrScriptMsg   = 0x00578D80;   // a message to the level script, cdecl(a, msg) (#109) - coop_sync hooks it
constexpr uintptr_t kAddrHudDispatch = 0x005107A0;   // RHGame's HUD notifications, thiscall(pGame, notif*), ret 4 (test only)
const uint8_t kPrologHudDispatch[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x28, 0x26, 0x66, 0x00, 0x50 };
constexpr uint32_t kCampMsgSend = 1000;              // the camp script's ProcessMessage: SendToDeploymentZone per selected hero
constexpr int G_Camp = 0x5A, K_Mission = 0x17C, K_TeamBegin = 0x1B4, K_TeamEnd = 0x1B8, PC_Record = 0x5F8;

const uint8_t kPrologTranslator[] = { 0x6A, 0xFF, 0x68, 0xD8, 0x7F, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologEngineL[]    = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x63, 0xE4, 0x65, 0x00 };
const uint8_t kPrologGameL[]      = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x78, 0x27, 0x66, 0x00 };
const uint8_t kPrologGameCtor[]   = { 0x6A, 0xFF, 0x68, 0xAB, 0x22, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologGameDtor[]   = { 0x6A, 0xFF, 0x68, 0x3B, 0x18, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologToWorld[]    = { 0xD9, 0x05, 0x9C, 0x74, 0x67, 0x00, 0xD8, 0xB1, 0x5C, 0x47, 0x00, 0x00 };
const uint8_t kPrologSwing[]      = { 0x6A, 0xFF, 0x68, 0xEA, 0x80, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };

// RHEngine (E) and translator (tr) fields
constexpr int E_Translator = 0x68, E_InputOn = 0x6C, E_Viewport = 0x4728, E_Map = 0x4730, E_Camera = 0x4738,
              E_Zoom = 0x475C, E_TeamBegin = 0x493C, E_TeamEnd = 0x4940, E_SelHead = 0x49FC, E_SelCount = 0x4A00;
constexpr int TR_ListenBegin = 0x08, TR_ListenEnd = 0x0C, TR_Switch17 = 0x17, TR_Held = 0x1F, TR_PointerLock = 0x23,
              TR_Pointer = 0x84, TR_PointerPrev = 0x8C, TR_Still = 0x9C, TR_Mode = 0xA2;
constexpr int E_ActionValid = 0x471A;   // the armed action's preview verdict (F): written by the preview 0x004D9700
constexpr int kTranslatorSize = 0xAC;

using PFN_Translator = uint32_t(__fastcall*)(uint8_t* tr, void* edx, uint8_t* ev);
using PFN_Listener   = uint32_t(__fastcall*)(uint8_t* self, void* edx, uint8_t* ev);
using PFN_GameCtor   = void*(__fastcall*)(uint8_t* self, void* edx, uint32_t a, uint32_t b, uint32_t c);
using PFN_GameDtor   = void(__fastcall*)(uint8_t* self, void* edx);
using PFN_ToWorld    = void(__fastcall*)(uint8_t* e, void* edx, float* out);
using PFN_Swing      = uint32_t(__fastcall*)(void* tr, void* edx, void* a, void* b);
using PFN_New        = void*(__cdecl*)(uint32_t size);
using PFN_TrCtor     = void*(__fastcall*)(void* self, void* edx);
using PFN_TrDelete   = void*(__fastcall*)(void* self, void* edx, uint32_t flags);
using PFN_AddL       = void(__fastcall*)(void* tr, void* edx, void* listener);
using PFN_Ev0        = void*(__fastcall*)(void* ev, void* edx, uint32_t code, uint32_t param);
using PFN_Ev1        = void*(__fastcall*)(void* ev, void* edx, uint32_t subtype, const float* pos, uint32_t flags);
using PFN_Ev2        = void*(__fastcall*)(void* ev, void* edx, uint32_t code, uint32_t arg, uint32_t param);
using PFN_Fighting   = uint8_t(__fastcall*)(void* e, void* edx);
using PFN_FightEnd   = void(__fastcall*)(void* e, void* edx, uint32_t a, uint32_t b, uint32_t c);
using PFN_SetCamera  = void(__fastcall*)(void* e, void* edx, const float* xy);
using PFN_Hover      = void(__fastcall*)(void* e, void* edx, const float* world);
using PFN_FrameAim   = void(__fastcall*)(void* e, void* edx);
using PFN_HudThis    = uint32_t(__fastcall*)(uint8_t* self, void* edx);                              // 0x004A05A0, 0x005D7530, 0x0046BB80
using PFN_HudDrop    = uint32_t(__fastcall*)(uint8_t* E, void* edx, uint32_t target, uint32_t mode);  // 0x004E17C0
using PFN_HudSlot    = uint32_t(__fastcall*)(uint8_t* pc, void* edx, uint32_t slot);                  // 0x004A1900
using PFN_VecFn      = void*(__fastcall*)(void* self, void* edx);
using PFN_CanTarget  = uint32_t(__fastcall*)(void* target, void* edx, void* vec, uint32_t actor, uint32_t action);   // vtbl +0x18
using PFN_ScriptMsg  = uint32_t(__cdecl*)(uint32_t a, uint32_t msg);                                    // 0x00578D80
using PFN_HudNotify  = void(__fastcall*)(uint8_t* game, void* edx, uint32_t* notif);                    // 0x005107A0

template <class F> F GameFn(uintptr_t addr) { return reinterpret_cast<F>(addr); }

PFN_Translator o_Translator = nullptr;
PFN_Listener   o_EngineListener = nullptr;
PFN_Listener   o_GameListener = nullptr;
PFN_GameCtor   o_GameCtor = nullptr;
PFN_GameDtor   o_GameDtor = nullptr;
PFN_ToWorld    o_ToWorld = nullptr;
PFN_Swing      o_Swing = nullptr;
PFN_Hover      o_Hover = nullptr;          // WP-31b: the hover, hooked - its live (drawing) call skipped in an action's cursor mode
PFN_FrameAim   o_FrameAim = nullptr;       // WP-31b: 0x004C9DA0, hooked the same way
PFN_HudThis    o_HeroState = nullptr;      // WP-32b: the HUD's direct calls (see kAddrHeroState)
PFN_HudThis    o_PanelReset = nullptr;
PFN_HudDrop    o_HudDrop = nullptr;
PFN_HudSlot    o_FinishSlot = nullptr;
PFN_HudThis    o_FinishStop = nullptr;

template <class T> T& At(uint8_t* p, int off) { return *reinterpret_cast<T*>(p + off); }
uint32_t U32(const uint8_t* p, int off) { uint32_t v; std::memcpy(&v, p + off, 4); return v; }

// ---- state (game thread unless noted) ---------------------------------------------------------------------------
bool      g_installed = false;
bool      g_host = true;
int       g_delay = 3;                 // [Coop] InputDelay (1..15) - the lockstep's D0 (coop_session); Delay() = the running D
uint8_t*  g_game = nullptr;            // the RHGame the objects were made for
uint8_t*  g_live = nullptr;            // its live translator (the one RHGame::Run keeps in its frame)
uint8_t*  g_world = nullptr;           // the world's translator: in the tick, at loading, in PostInitialize
uint8_t*  g_player[kMaxPlayers] = {};  // a translator per player on every machine (WP-31a: all four, whoever plays)
int       g_nPlayers = kMaxPlayers;
bool      g_ok = false;                // the objects of this level exist
uint32_t  g_levelTick = 0;             // the next tick of the level (the command stage counts)
bool      g_levelStarted = false;
bool      g_worldIn = false;           // the world's translator is in [0x006C0C4C] / E+0x68 (between the stages)
int       g_depth = 0;                 // calls of the translator hook on the stack (a dialog loop starts a new count)
int       g_hideDepth = 0;             // inside a call with hidden listeners
bool      g_dropLive = false;          // replay: live simulation input is not executed
FeedFn    g_feed = nullptr;
const Observer* g_obs = nullptr;
bool      g_tickBlockReplay = true;       // WP-31a: the Tick block 0x004C7633 replayed per player by default (§12 default 8)
bool      g_fightBefore = false;
bool      g_fightBeforeP[kMaxPlayers] = {};   // per player, in his view: one of his selected heroes fought at the command stage
volatile bool g_fightLast = false;
bool      g_hoverOk = false;           // WP-31b: 0x004DD410 has the expected first bytes (the preview of an action click)
bool      g_previewOn = true;          // WP-31b: "co preview off" = the click reads +0x471A as F left it (test)
int       g_lastLocal = -1;            // WP-31b: the local player the live translator follows (AlignLive on a change)
// WP-31b: each player's POINTER as his commands carry it (the world point and the view block of his last pointer event) and
// the ticks since his last pointer move - the frame's hover of a player with an armed action is run from these
struct PlayerPointer { bool valid; float world[2], camera[2], viewport[2], zoom; uint32_t still; };
PlayerPointer g_pp[kMaxPlayers] = {};

ExecInfo* g_exec = nullptr;            // the command being executed (the hooks write into it)
bool      g_s2wArmed = false;          // ScreenToWorld answers the command's world point
float     g_s2wWorld[2] = {};
bool      g_injectWorld = false;       // InjectLive: the world point of the next capture
float     g_injectXY[2] = {};

// the local player's OPEN frame: the input taken since the last frame was closed (WP-21a: the lockstep core closes the
// frames - coop_session takes the open frame at the first attempt of a tick, FrameInput)
struct Frame { int n; Item item[kFrameItems]; };
Frame     g_open;
uint32_t  g_seq = 0;

// det, trap, view, cam, barrier and contest observe dialogs today (WP-13: the old 4 slots silently left the last two out)
DialogFn  g_dialogObs[16] = {};
int       g_dialogObsCount = 0;
struct DialogFrame {
    void*    dlg;                      // the loop's window manager (this of 0x0053C390); kBackdropDialog for a backdrop
    bool     phase;                    // the loop opened inside a simulation phase
    Ctx      ctx;
    uint8_t* pair;                     // the phase's translator in [0x006C0C4C] / E+0x68
    int      depth;
    bool     s2wArmed;
    ExecInfo* exec;
    alignas(8) unsigned char scope[sizeof(ContextScope)];
};
DialogFrame g_dialog[8];
int       g_dialogDepth = 0;

struct Counters {
    uint32_t captured, merged, overflow, notSent, local, internal, block, unknown, argDrop, postInit, replayDrop,
             sessionTaken, saves, loads, executed, skipped, routed, hidden, injected, dialogs, dialogsInPhase,
             tickBlocks, swings, s2w, evEngine, evGame, liveSimAtListener, anomalies, made, freed, backdrops, kept0, viewRoutes,
             previews, previewsValid, camCentred, camOther, localChanges, framePreviews, liveHoversSkipped;
};
Counters  g_n;
uint32_t  g_noteBudget = 0;            // log lines of the kinds that can repeat
uint32_t  g_kept0Notes = 0;            // WP-31a: arg-0 events kept in a player's view

void NoteLimited(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: cmd - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

void ObsNote(uint32_t tick, const char* fmt, ...) {
    if (!g_obs || !g_obs->note) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    g_obs->note(tick, text);
}

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }
uint8_t*& GlobalSlot() { return *reinterpret_cast<uint8_t**>(Coop::kAddrTranslator); }
void SetPair(uint8_t* E, uint8_t* tr) {
    GlobalSlot() = tr;
    if (E) At<uint8_t*>(E, E_Translator) = tr;
}
bool IsOwn(const uint8_t* tr) {
    if (!tr) return false;
    if (tr == g_world) return true;
    for (int p = 0; p < g_nPlayers; ++p) if (tr == g_player[p]) return true;
    return false;
}

// [0x006C0C4C] and E+0x68 hold `tr` for the scope; both put back after (§3.3: always the pair)
struct PairScope {
    uint8_t* E; uint8_t* g; uint8_t* e68;
    explicit PairScope(uint8_t* tr) : E(Engine()), g(GlobalSlot()), e68(E ? At<uint8_t*>(E, E_Translator) : nullptr) { SetPair(E, tr); }
    ~PairScope() { GlobalSlot() = g; if (E) At<uint8_t*>(E, E_Translator) = e68; }
    PairScope(const PairScope&) = delete;
    PairScope& operator=(const PairScope&) = delete;
};
// the translator's listeners hidden for the scope: its broadcast loop reads the end [tr+0xC] after each listener
// (docs\coop\WP-30a.md §1.4), so end = begin = nobody
struct HideScope {
    uint8_t* tr; uint8_t* end;
    explicit HideScope(uint8_t* t) : tr(t), end(At<uint8_t*>(t, TR_ListenEnd)) { At<uint8_t*>(tr, TR_ListenEnd) = At<uint8_t*>(tr, TR_ListenBegin); ++g_hideDepth; }
    ~HideScope() { At<uint8_t*>(tr, TR_ListenEnd) = end; --g_hideDepth; }
    HideScope(const HideScope&) = delete;
    HideScope& operator=(const HideScope&) = delete;
};
struct DepthScope {
    DepthScope() { ++g_depth; }
    ~DepthScope() { --g_depth; }
    DepthScope(const DepthScope&) = delete;
    DepthScope& operator=(const DepthScope&) = delete;
};

// ---- the party, the selection -----------------------------------------------------------------------------------
int TeamCount(uint8_t* E) {
    const auto* b = At<uint32_t*>(E, E_TeamBegin);
    const auto* e = At<uint32_t*>(E, E_TeamEnd);
    if (!b || e < b || e - b > 64) return 0;
    return static_cast<int>(e - b);
}
int TeamIndexOf(uint8_t* E, uint32_t hero) {
    const int n = TeamCount(E);
    const auto* b = At<uint32_t*>(E, E_TeamBegin);
    for (int i = 0; i < n; ++i) if (b[i] == hero) return i;
    return -1;
}
// the selected heroes' element ids in list order (the list E+0x49F8: sentinel node {next, prev, value})
int ReadSelection(uint8_t* E, uint32_t* ids, int max, uint32_t* ptrs = nullptr) {
    const uint32_t count = U32(E, E_SelCount);
    uint8_t* head = At<uint8_t*>(E, E_SelHead);
    if (!head || count > 64) return 0;
    uint8_t* node = *reinterpret_cast<uint8_t**>(head);
    int n = 0;
    for (uint32_t i = 0; i < count && node && node != head && n < max; ++i) {
        uint8_t* pc = *reinterpret_cast<uint8_t**>(node + 8);
        if (ptrs) ptrs[n] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc));
        ids[n++] = pc ? U32(pc, 0x0C) : 0xFFFFFFFFu;
        node = *reinterpret_cast<uint8_t**>(node);
    }
    return n;
}
// Who holds a hero (§3.2): the player whose selection has him - the player views (coop_view, WP-31a) = the lock table
// (WP-32: coop_lock's filter keeps it exclusive).
int HolderOf(uint8_t* E, uint32_t hero) { return View::HolderOf(E, hero); }
bool IsPlayerView(int v) { return v >= 0 && v < kMaxPlayers; }

bool HeroArgCode(uint32_t code) {
    switch (code) {
        case 3: case 11: case 12: case 13: case 14: case 15: case 16: case 18: case 19: case 20: case 22: case 23:
        case 26: case 27: case 30: case 32: case 33: case 40: return true;
        default: return false;
    }
}
bool ZeroArgCode(uint32_t code) { return code == 13 || code == 18 || code == 22 || code == 32 || code == 33; }

bool Fighting(uint8_t* E) { return E && GameFn<PFN_Fighting>(kAddrFighting)(E, nullptr) != 0; }

// ---- events -----------------------------------------------------------------------------------------------------
// The game's event built from zero by its own constructors (§3.7 item 5): category 0 / 1 / 2
bool BuildEvent(uint8_t* ev, uint32_t cat, uint32_t code, uint32_t param, uint32_t argPtr, const float* pos) {
    std::memset(ev, 0, 0x20);
    if (cat == 0) GameFn<PFN_Ev0>(kAddrEvent0)(ev, nullptr, code, param);
    else if (cat == 1) {
        const float zero[2] = { 0.0f, 0.0f };
        GameFn<PFN_Ev1>(kAddrEvent1)(ev, nullptr, code, pos ? pos : zero, param);
    } else if (cat == 2) GameFn<PFN_Ev2>(kAddrEvent2)(ev, nullptr, code, argPtr, param);
    else return false;
    return true;
}

// the translator `tr` handles the event with its listeners hidden: only its own state changes; `keepPointer`: its
// pointer position +0x84 / +0x8C stays (a Reset writes the local [0x006C1300] there - §3.2)
uint32_t CallHidden(uint8_t* tr, uint8_t* ev, bool keepPointer) {
    uint8_t ptr[16];
    if (keepPointer) { std::memcpy(ptr, tr + TR_Pointer, 8); std::memcpy(ptr + 8, tr + TR_PointerPrev, 8); }
    uint32_t r;
    {
        PairScope pair(tr);
        HideScope hide(tr);
        r = o_Translator(tr, nullptr, ev);
    }
    if (keepPointer) { std::memcpy(tr + TR_Pointer, ptr, 8); std::memcpy(tr + TR_PointerPrev, ptr + 8, 8); }
    ++g_n.hidden;
    return r;
}

// the switch +0x17 (category 0 code 39) is one for the world (decision of WP-10a, plan §12 default 12): every
// translator object and the live one take the value of `from`
void SyncSwitch(const uint8_t* from) {
    const uint8_t v = from[TR_Switch17];
    if (g_live) g_live[TR_Switch17] = v;
    if (g_world) g_world[TR_Switch17] = v;
    for (int p = 0; p < g_nPlayers; ++p) if (g_player[p]) g_player[p][TR_Switch17] = v;
}

// ---- the queue --------------------------------------------------------------------------------------------------
bool HeldOnly(uint32_t flags) { return flags != 0 && (flags & ~0xC0u) == 0; }   // left 0x40 / right 0x80 held

void AddOpen(const CmdEvent& c, uint8_t ctl) {
    Frame& f = g_open;
    if (!ctl && c.cat == 1 && c.code == 1) {
        // one pointer move per run: a move after a move (with only "held" repeats between) replaces it (§3.4)
        for (int k = f.n - 1; k >= 0; --k) {
            const Item& it = f.item[k];
            if (it.ctl) continue;
            if (it.ev.cat == 1 && it.ev.code == 1) {
                f.item[k].ev = c;
                ++g_n.merged;
                return;
            }
            if (it.ev.cat == 1 && it.ev.code == 3 && HeldOnly(it.ev.param)) continue;
            break;
        }
    }
    if (!ctl && c.cat == 1 && c.code == 3 && HeldOnly(c.param)) {
        // the same "held" state again in this run of moves: a repeat (the cursor sends it with every input record)
        for (int k = f.n - 1; k >= 0; --k) {
            const Item& it = f.item[k];
            if (it.ctl) continue;
            if (it.ev.cat == 1 && it.ev.code == 3 && it.ev.param == c.param) { ++g_n.merged; return; }
            if (it.ev.cat == 1 && it.ev.code == 1) continue;
            break;
        }
    }
    int events = 0;
    for (int k = 0; k < f.n; ++k) if (!f.item[k].ctl) ++events;
    if ((!ctl && events >= LockProto::kMaxEvents) || f.n >= kFrameItems) {
        // full: the oldest move or "held" repeat goes; without one the new command does (§3.4)
        int drop = -1;
        for (int k = 0; k < f.n && drop < 0; ++k) {
            const Item& it = f.item[k];
            if (!it.ctl && it.ev.cat == 1 && (it.ev.code == 1 || (it.ev.code == 3 && HeldOnly(it.ev.param)))) drop = k;
        }
        NoteLimited(g_n.overflow, 10, "the open frame is full (%d) - %s.", f.n, drop >= 0 ? "the oldest pointer move dropped" : "the new command dropped");
        if (drop < 0) return;
        for (int k = drop; k + 1 < f.n; ++k) f.item[k] = f.item[k + 1];
        --f.n;
    }
    Item& it = f.item[f.n++];
    std::memset(&it, 0, sizeof(it));
    it.player = static_cast<uint8_t>(LocalPlayer());
    it.ctl = ctl;
    it.seq = g_seq++;
    it.ev = c;
    ++g_n.captured;
}

// a newer command of player p than `seq` still waits (in the open frame, or in a frame the lockstep closed and has not
// run yet - only the local player's are known here). 1.4.2: a plain pointer move (category 1 subtype 1) does not count -
// it changes nothing of the cursor mode AlignLive copies, and one goes in nearly every frame while the mouse moves: a mode
// armed by a HUD button (category 2, not run by the live translator) reached the cursor only when the mouse had stood still
// for D ticks, and a mode the click ended stayed on the cursor (the user's report, 2026-12-10: "the fist comes seconds late
// and cannot be put away")
bool PlainMove(const CmdEvent& e) { return e.kind == K_TRANSLATOR && e.cat == 1 && e.code == 1; }
bool NewerWaiting(int p, uint32_t seq) {
    for (int k = 0; k < g_open.n; ++k) {
        const Item& it = g_open.item[k];
        if (it.player == p && it.seq > seq && (it.ctl || !PlainMove(it.ev))) return true;
    }
    return p == LocalPlayer() && Session::LocalSeqWaitingAfter(seq, true);
}

// §3.3 step 5: after the local player's own command the live translator's cursor mode and mode fields follow his
// translator, unless newer commands of his are on the way (the live one has seen those already)
void AlignLive(const uint8_t* from) {
    static const uint8_t kBytes[] = { 0x16, 0x20, 0x21 };
    static const uint8_t kWords[] = { 0x26, 0xA2, 0xA4, 0xA6, 0xA8 };
    for (uint8_t o : kBytes) g_live[o] = from[o];
    for (uint8_t o : kWords) std::memcpy(g_live + o, from + o, 2);
}

// ---- WP-32b: the HUD's commands ---------------------------------------------------------------------------------
// The panel's button +0x5FC (0x004A05A0 + 0x005D7530), an armed action of cursor mode 6 / 7 / 16 dropped on a portrait
// (0x005D9F00 -> 0x004E17C0) and its completion on the release (0x005D7EA0 -> 0x004A1900 / 0x0046BB80) called the simulation
// straight from the live HUD - on the clicking machine only (R5, docs\coop\WP-12.md, WP-32 §9 items 3-4). Now each call is
// taken as a command of the local player (K_HUD_HERO_STATE / K_HUD_PANEL_ACTION) and the same call runs in the tick, in his
// view, on every machine. The lock: the acting hero must be held by the issuing player (refused before sending with WP-50a's
// hint, and again at execution); a drop's TARGET may be any hero of the party (docs\COOP_PLAN.md §5.3: a held hero may be
// the target of another player's action).
struct HudCounters {
    uint32_t taken[3], refusedLive, notTaken, executed, refused, skipped, partyKeys, partyEmpty, partyHeroes, panelSkips, testStates, notes;
};
HudCounters g_hud{};
bool        g_hudHooks = false;
bool        g_skipPanelReset = false;      // the button's 0x005D7530 right after its 0x004A05A0 was taken: skipped too
volatile int32_t g_hudStateAt[4] = { -1, -1, -1, -1 };   // test (co hudstate N T): party index -> level tick
volatile int32_t g_hudStateIdx[4] = { -1, -1, -1, -1 };

const char* HudName(uint8_t kind, uint32_t code) {
    if (kind == K_HUD_HERO_STATE) return "button+0x5FC";
    if (HudDropMode(code)) return code == 6 ? "drop(6)" : (code == 7 ? "drop(7)" : "drop(16)");
    return code == kHudFinishSlot ? "finish(slot)" : "finish(stop)";
}
bool WholePartyCode(uint32_t code) { return code == 1 || code == 3 || code == 4 || code == 10; }
// the heroes player p holds, in the party's order (E+0x493C)
int HeldInParty(uint8_t* E, int player, uint32_t* out, int max) {
    const int n = TeamCount(E);
    const auto* b = At<uint32_t*>(E, E_TeamBegin);
    int k = 0;
    for (int i = 0; i < n && k < max; ++i) if (b[i] && HolderOf(E, b[i]) == player) out[k++] = b[i];
    return k;
}

// a HUD call taken as a command of the local player (Live context: the hooks below, the test helpers)
bool CaptureHud(uint8_t kind, uint16_t code, uint32_t param, uint32_t actor, uint32_t target, bool check) {
    uint8_t* E = Engine();
    if (!E || !g_live || !actor || TeamIndexOf(E, actor) < 0 || (target && TeamIndexOf(E, target) < 0)) {
        NoteLimited(g_hud.notTaken, 20, "WP-32b: a HUD call %s about %08X / %08X - not a hero of the party, not taken.", HudName(kind, code), actor, target);
        return false;
    }
    const int me = LocalPlayer();
    const int holder = HolderOf(E, actor);
    if (check && holder != me) {
        // the lock (WP-32, §5.3) before sending - the execution decides the same way on every machine
        ++g_hud.refusedLive;
        if (holder >= 0) Marks::NoteRefused(actor, holder);
        NoteLimited(g_hud.notes, 40, "WP-32b: HUD %s of hero id %u refused here: %s.", HudName(kind, code), U32(reinterpret_cast<const uint8_t*>(actor), 0x0C),
                    holder < 0 ? "nobody holds him (select him first)" : "another player holds him");
        return false;
    }
    CmdEvent c{};
    c.kind = kind;
    c.cat = 0;
    c.code = code;
    c.flags = F_ARG_ELEMENT | F_HAS_WORLD;
    c.arg = U32(reinterpret_cast<const uint8_t*>(actor), 0x0C);
    c.param = target ? U32(reinterpret_cast<const uint8_t*>(target), 0x0C) : param;
    std::memcpy(c.pointer, g_live + TR_Pointer, 8);
    std::memcpy(c.camera, E + E_Camera, 8);
    std::memcpy(&c.zoom, E + E_Zoom, 4);
    std::memcpy(c.viewport, E + E_Viewport, 8);
    GameFn<PFN_ToWorld>(kAddrScreenToWorld)(E, nullptr, c.world);
    uint32_t ids[16];
    const int nSel = ReadSelection(E, ids, 16);
    c.nSel = static_cast<uint8_t>(U32(E, E_SelCount) > 255 ? 255 : U32(E, E_SelCount));
    c.selHash = SelectionHash(ids, nSel);
    for (const float* v : { &c.pointer[0], &c.pointer[1], &c.camera[0], &c.camera[1], &c.zoom, &c.viewport[0], &c.viewport[1], &c.world[0], &c.world[1] }) {
        if (!SaneFloat(*v)) { NoteLimited(g_hud.notTaken, 20, "WP-32b: HUD %s - a value that is not finite, not taken.", HudName(kind, code)); return false; }
    }
    if (g_dropLive) { ++g_n.replayDrop; return false; }
    AddOpen(c, 0);
    ++g_hud.taken[kind == K_HUD_HERO_STATE ? 0 : (HudDropMode(code) ? 1 : 2)];
    NoteLimited(g_hud.notes, 40, "WP-32b: HUD %s of hero id %u (param %u) taken as a command of player %d (about level tick %u).", HudName(kind, code),
                c.arg, c.param, me, g_levelTick + static_cast<uint32_t>(Delay()));
    return true;
}

bool HudLive() { return g_ok && g_hudHooks && OnMainThread() && Context() == Ctx::Live; }
uint32_t FirstSelected(uint8_t* E) {   // the first hero of the selection in the engine's list now (the view in force)
    uint32_t id[1], ptr[1] = {};
    return ReadSelection(E, id, 1, ptr) == 1 ? ptr[0] : 0;
}

uint32_t __fastcall Hook_HeroState(uint8_t* pc, void* edx) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetHeroState && HudLive()) {
        CaptureHud(K_HUD_HERO_STATE, 0, kHudHeroStateButton, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc)), 0, true);
        g_skipPanelReset = true;       // the panel stays as it is: the command's execution runs 0x005D7530 on every machine
        return 0;
    }
    return o_HeroState(pc, edx);
}
uint32_t __fastcall Hook_PanelReset(uint8_t* panel, void* edx) {
    if (g_skipPanelReset && reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetPanelReset) {
        g_skipPanelReset = false;
        ++g_hud.panelSkips;
        return 1;
    }
    return o_PanelReset(panel, edx);
}
uint32_t __fastcall Hook_HudDrop(uint8_t* E, void* edx, uint32_t target, uint32_t mode) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetDrop && HudLive()) {
        // the actor: the first hero of the live view's list (the local player's selection) - what 0x004E0FB0 / 0x004DF550 read
        CaptureHud(K_HUD_PANEL_ACTION, static_cast<uint16_t>(mode), 0, FirstSelected(E), target, true);
        return 0;
    }
    return o_HudDrop(E, edx, target, mode);
}
uint32_t __fastcall Hook_FinishSlot(uint8_t* pc, void* edx, uint32_t slot) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetFinishSlot && HudLive()) {
        CaptureHud(K_HUD_PANEL_ACTION, kHudFinishSlot, slot & 0xFFFFu, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc)), 0, true);
        return 0;
    }
    return o_FinishSlot(pc, edx, slot);
}
uint32_t __fastcall Hook_FinishStop(uint8_t* pc, void* edx) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetFinishStop && HudLive()) {
        CaptureHud(K_HUD_PANEL_ACTION, kHudFinishInterrupt, 0, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc)), 0, true);
        return 0;
    }
    return o_FinishStop(pc, edx);
}

// 0x005D9F00's check before its call of 0x004E17C0: target->vtbl[0x18](point, actor, 0xD or 0xB) - "does the target take it"
bool CanTarget(uint32_t target, uint32_t actor, uint32_t action) {
    alignas(8) uint8_t tmp[32] = {};
    void* vec = GameFn<PFN_VecFn>(kAddrVecCtor)(tmp, nullptr);
    void** vtbl = *reinterpret_cast<void***>(static_cast<uintptr_t>(target));
    const uint32_t r = reinterpret_cast<PFN_CanTarget>(vtbl[0x18 / 4])(reinterpret_cast<void*>(static_cast<uintptr_t>(target)), nullptr, vec, actor, action);
    GameFn<PFN_VecFn>(kAddrVecDtor)(tmp, nullptr);
    return (r & 0xFF) != 0;
}

// the HUD command's call, in the player's view and context (x.skip when a check refuses - the same on every machine)
void ExecuteHud(const Item& it, uint8_t* E, const Valid::Exec& v, ExecInfo& x) {
    uint8_t* obj = g_player[it.player];
    const uint32_t actor = v.argPtr;
    uint8_t* pc = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(actor));
    const int holder = HolderOf(E, actor);
    if (holder != it.player) {
        x.skip = holder < 0 ? "WP-32b: a HUD command about a hero nobody holds (a lock)" : "WP-32b: a HUD command about a hero another player holds (a lock)";
        ++g_hud.refused;
        if (it.player == LocalPlayer() && holder >= 0) Marks::NoteRefused(actor, holder);
        ObsNote(it.frame, "Q hud refused %s hero=%u for=%u holder=%d", HudName(v.kind, v.code), it.ev.arg, it.player, holder);
        return;
    }
    View::Scope view(E, it.player);
    ContextScope context(Ctx::Command, it.player);
    PairScope pair(obj);
    g_exec = &x;
    if (v.kind == K_HUD_HERO_STATE) {
        uint8_t* st = At<uint8_t*>(pc, PC_StateObj);
        if (!st || !st[0x16]) x.skip = "WP-32b: the hero is not in the button's state any more ([[pc+0x600]+0x16] = 0)";
        else {
            o_HeroState(pc, nullptr);
            if (uint8_t* panel = At<uint8_t*>(pc, PC_Panel)) o_PanelReset(panel, nullptr);
        }
    } else if (HudDropMode(v.code)) {
        uint16_t mode;
        std::memcpy(&mode, obj + TR_Mode, 2);
        if (mode != v.code) x.skip = "WP-32b: the action is not armed in the player's translator any more";
        else if ((v.code == 6 || v.code == 7) && !E[E_TwoClick]) x.skip = "WP-32b: a two-click action waits for its second click (E+0x4D85 = 0)";
        else if (FirstSelected(E) != actor) x.skip = "WP-32b: the acting hero is not the first of the player's selection any more";
        else if (!CanTarget(v.targetPtr, actor, v.code == 16 ? 0xBu : 0xDu)) x.skip = "WP-32b: the target does not take that action now";
        else o_HudDrop(E, nullptr, v.targetPtr, v.code);
    } else if (v.code == kHudFinishSlot) o_FinishSlot(pc, nullptr, v.param & 0xFFFFu);
    else o_FinishStop(pc, nullptr);
    g_exec = nullptr;
    if (x.skip) { ObsNote(it.frame, "H skip %s player=%u hero=%u: %s", HudName(v.kind, v.code), it.player, it.ev.arg, x.skip); return; }
    ++g_hud.executed;
    ObsNote(it.frame, "H run %s player=%u seq=%u hero=%u param=%u", HudName(v.kind, v.code), it.player, it.seq, it.ev.arg, it.ev.param);
}

// test (co hudstate N T): at the command stage of level tick T the hero at party index N enters the button's state - the flag
// [[pc+0x600]+0x16] = 1 and the panel's 0x005D73D0 (as the hero's own code does, 0x00493D6F) - on every machine that asked
void HudTestStates(uint8_t* E, uint32_t T) {
    for (int k = 0; k < 4; ++k) {
        if (g_hudStateAt[k] < 0 || static_cast<uint32_t>(g_hudStateAt[k]) != T) continue;
        const int idx = g_hudStateIdx[k];
        g_hudStateAt[k] = -1;
        if (idx < 0 || idx >= TeamCount(E)) continue;
        uint8_t* pc = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(At<uint32_t*>(E, E_TeamBegin)[idx]));
        uint8_t* st = pc ? At<uint8_t*>(pc, PC_StateObj) : nullptr;
        uint8_t* panel = pc ? At<uint8_t*>(pc, PC_Panel) : nullptr;
        if (!st || !panel || std::memcmp(reinterpret_cast<const void*>(kAddrPanelState), kPrologPanelState, sizeof(kPrologPanelState)) != 0) continue;
        st[0x16] = 1;
        GameFn<PFN_HudThis>(kAddrPanelState)(panel, nullptr);
        ++g_hud.testStates;
        ObsNote(T, "H test state hero=%u (the button's state, at this tick)", U32(pc, 0x0C));
    }
}

// ---- WP-61: the camp's commands -----------------------------------------------------------------------------------
// The green icon "Wybierz druzyne" (pGame+0x21E4) posts the camp script's message 1000 straight from the HUD (0x00510CBD:
// 0x00578D80(0, 1000)) - the script walks every hero of the selection (#249 / #250 = E+0x49F8) to a random point (#161 =
// rand()) of the exit zone (location 227): on the clicking machine only, with its live generator (R5, docs\coop\WP-30c.md
// §1). Now coop_sync's hook of 0x00578D80 asks CampIcon at that call site: the click becomes CAMP_ACTION(SEND) of the local
// player, and the same message runs in the tick on every machine, in his view (his selection = the heroes he holds), in the
// command phase (the shared rand()). The team then forms by the zone's script in the tick (#165 / #166), as in the game.
struct CampCounters {
    uint32_t taken, refusedLive, dropped, executed, skipped, notInCamp, testStates, buttons, notes;
};
CampCounters g_camp{};
volatile int32_t g_campStateAt[4] = { -1, -1, -1, -1 };   // test (co campstate T): level ticks
char g_campLine[256] = "camp=? (no level yet)";          // the state at the last command stage of a multiple of 25 ("co camp")

uint8_t* GameObj() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrGameObj); }
bool InCamp() { uint8_t* g = GameObj(); return g && g[G_Camp] == 1; }

void IdList(const uint32_t* ids, int n, char* out, size_t size) {
    size_t len = 0;
    out[0] = 0;
    for (int i = 0; i < n && len + 12 < size; ++i) len += std::snprintf(out + len, size - len, "%s%u", i ? "," : "", ids[i]);
    if (!n) std::snprintf(out, size, "-");
}

// the camp's state in one line: the chosen mission, the team (kampania+0x1B4 .. +0x1B8: the heroes' records [pc+0x5F8]) as
// the element ids of the level's heroes whose record is in it, in the party's order
void CampState(uint8_t* E, char* out, size_t size) {
    uint8_t* g = GameObj();
    uint8_t* k = *reinterpret_cast<uint8_t* const volatile*>(kAddrCampaignObj);
    if (!E || !g || !k) { std::snprintf(out, size, "camp=? (no level / campaign)"); return; }
    const uint32_t* tb = At<uint32_t*>(k, K_TeamBegin);
    const uint32_t* te = At<uint32_t*>(k, K_TeamEnd);
    const int nTeam = (tb && te >= tb && te - tb <= 64) ? static_cast<int>(te - tb) : -1;
    uint32_t in[16];
    int nIn = 0;
    const int n = TeamCount(E);
    for (int i = 0; i < n && nIn < 16; ++i) {
        const uint8_t* pc = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(At<uint32_t*>(E, E_TeamBegin)[i]));
        if (!pc) continue;
        const uint32_t rec = U32(pc, PC_Record);
        for (int j = 0; j < nTeam; ++j) if (rec && tb[j] == rec) { in[nIn++] = U32(pc, 0x0C); break; }
    }
    char list[128];
    IdList(in, nIn, list, sizeof(list));
    std::snprintf(out, size, "camp=%u mission=%s team=%d heroes=%s", g[G_Camp], U32(k, K_Mission) ? "yes" : "no", nTeam, list);
}

// the icon taken as a command of the local player (Live context: CampIcon, the test helper); check = refused before
// sending when he holds no hero (the execution decides the same on every machine anyway)
bool CaptureCamp(bool check) {
    uint8_t* E = Engine();
    if (!E || !g_live) { NoteLimited(g_camp.notes, 20, "WP-61: the camp's icon - no level, not taken."); return false; }
    const int me = LocalPlayer();
    uint32_t ids[16];
    const int nSel = ReadSelection(E, ids, 16);      // the live view: the local player's selection = the heroes he holds
    if (check && nSel == 0) {
        ++g_camp.refusedLive;
        NoteLimited(g_camp.notes, 40, "WP-61: the camp's icon at player %d - he holds no hero (nothing selected): nothing sent.", me);
        Lan::Notice(Lang::T("ZAZNACZ NAJPIERW SWOICH BOHATEROW", "SELECT YOUR OWN HEROES FIRST"), 3000);
        return false;
    }
    CmdEvent c{};
    c.kind = K_CAMP_ACTION;
    c.cat = 0;
    c.code = kCampSend;
    c.flags = F_HAS_WORLD;
    std::memcpy(c.pointer, g_live + TR_Pointer, 8);
    std::memcpy(c.camera, E + E_Camera, 8);
    std::memcpy(&c.zoom, E + E_Zoom, 4);
    std::memcpy(c.viewport, E + E_Viewport, 8);
    GameFn<PFN_ToWorld>(kAddrScreenToWorld)(E, nullptr, c.world);
    c.nSel = static_cast<uint8_t>(U32(E, E_SelCount) > 255 ? 255 : U32(E, E_SelCount));
    c.selHash = SelectionHash(ids, nSel);
    for (const float* v : { &c.pointer[0], &c.pointer[1], &c.camera[0], &c.camera[1], &c.zoom, &c.viewport[0], &c.viewport[1], &c.world[0], &c.world[1] }) {
        if (!SaneFloat(*v)) { NoteLimited(g_camp.notes, 20, "WP-61: the camp's icon - a value that is not finite, not taken."); return false; }
    }
    if (g_dropLive) { ++g_n.replayDrop; return false; }
    AddOpen(c, 0);
    ++g_camp.taken;
    char list[128];
    IdList(ids, nSel, list, sizeof(list));
    NoteLimited(g_camp.notes, 40, "WP-61: the camp's icon taken as CAMP_ACTION(SEND) of player %d (selected %s; about level tick %u).", me, list,
                g_levelTick + static_cast<uint32_t>(Delay()));
    return true;
}

// CAMP_ACTION(SEND) in the tick: the script's message in the player's view (x.skip when nothing is to run - the same on
// every machine)
void ExecuteCamp(const Item& it, uint8_t* E, ExecInfo& x) {
    if (!InCamp()) {
        x.skip = "WP-61: CAMP_ACTION outside the camp";
        ++g_camp.notInCamp;
        ObsNote(it.frame, "C skip send player=%u: not the camp", it.player);
        return;
    }
    View::Scope view(E, it.player);                  // his selection (E+0x49F8, what #249 / #250 read) = the heroes he holds
    uint32_t ids[16];
    const int n = ReadSelection(E, ids, 16);
    char list[128];
    IdList(ids, n, list, sizeof(list));
    if (n == 0) {
        x.skip = "WP-61: CAMP_ACTION(SEND) - the player holds no hero";
        ObsNote(it.frame, "C skip send player=%u: holds no hero", it.player);
        return;
    }
    {
        ContextScope context(Ctx::Command, it.player);   // the script's rand() from the shared generator (coop_det)
        PairScope pair(g_player[it.player]);
        g_exec = &x;
        GameFn<PFN_ScriptMsg>(kAddrScriptMsg)(0, kCampMsgSend);   // through coop_sync's hook: another call site - as the game
        g_exec = nullptr;
    }
    ++g_camp.executed;
    ObsNote(it.frame, "C run send player=%u seq=%u heroes=%s", it.player, it.seq, list);
}

// ---- 1.4.2: the session requests (coop_proto_cmd.h K_SESSION_REQUEST) ------------------------------------------------
// Any player's quick save / Esc menu save / friendly fire switch, done at the frame's tick on every machine (before 1.4.2
// only the host's quick save key and menu save reached the session; a client's were refused - the user's report).
struct ReqCounters { uint32_t queued, quickSaves, menuSaves, friendlyFire, failed; };
ReqCounters g_req{};

void ExecuteRequest(const Item& it, ExecInfo& x) {
    const uint16_t code = it.ev.code;
    bool ok = true;
    if (code == kReqQuickSave) {
        ok = Sync::SavePoint(nullptr, it.frame, it.player);
        if (ok) { ++g_req.quickSaves; ++g_n.saves; }
        ObsNote(it.frame, "R quick-save player=%u seq=%u ok=%d", it.player, it.seq, ok ? 1 : 0);
    } else if (code == kReqMenuSave) {
        ok = Modal::ExecuteMenuSave(it.frame, it.player);
        if (ok) { ++g_req.menuSaves; ++g_n.saves; }
        ObsNote(it.frame, "R menu-save player=%u seq=%u ok=%d", it.player, it.seq, ok ? 1 : 0);
    } else if (code == kReqFriendlyFire) {
        Ff::Execute(it.ev.param != 0, it.frame, it.player);
        ++g_req.friendlyFire;
        ObsNote(it.frame, "R friendly-fire player=%u seq=%u on=%u", it.player, it.seq, it.ev.param);
    } else {
        x.skip = "1.4.2: a session request this build does not know";
        return;
    }
    if (!ok) ++g_req.failed;
    if (it.player == LocalPlayer() && (code == kReqQuickSave || code == kReqMenuSave)) {
        Lan::Notice(ok ? Lang::T("ZAPISANO - U WSZYSTKICH GRACZY", "SAVED - FOR ALL PLAYERS")
                       : Lang::T("ZAPIS NIE UDAL SIE - SZCZEGOLY W LOGU", "THE SAVE FAILED - SEE THE LOG"), 3000);
    }
}

// test (co campstate T): the camp's state at the command stage of level tick T (before the commands) on every machine that asked
void CampTestStates(uint8_t* E, uint32_t T) {
    if ((T % 25) == 0) CampState(E, g_campLine, sizeof(g_campLine));
    for (int k = 0; k < 4; ++k) {
        if (g_campStateAt[k] < 0 || static_cast<uint32_t>(g_campStateAt[k]) != T) continue;
        g_campStateAt[k] = -1;
        ++g_camp.testStates;
        char line[256];
        CampState(E, line, sizeof(line));
        ObsNote(T, "C state %s", line);
        Logger::Info("Coop: cmd - WP-61 the camp at level tick %u: %s.", T, line);
    }
}

// ---- execution --------------------------------------------------------------------------------------------------
// WP-31b, the target under the pointer of an ARMED ACTION's click (§9 item 18, §4.4): the action functions of cursor modes
// 4, 5, 11, 17 and 19 (0x004DF950, 0x004DFB50, 0x004DF7B0, 0x004DFE70, 0x004DFCF0 - from the release 0x004DE290, 5 and 11
// also from the press 0x004DDFB0) act only when E+0x471A is set, the verdict of the preview 0x004D9700 that the DRAWING's
// hover 0x004DD410 computes every frame from the local pointer (and only while the pointer has rested for two passes:
// [[E+0x68]+0x9C] > 1, counted by Run 0x00547280 on the live translator). With F per player (WP-31a) a player's F never
// sees the drawing's verdict - the action never fired - and before that it was the receiver's drawing (LOCAL -> SIMULATION).
// So a button event of player p in such a mode first gets "one frame" in his view: +0x471A = 0, the hover at the command's
// world point (ScreenToWorld answers it), his translator's +0x9C as the sender's pointer was (F_STILL) - the same verdict on
// every machine, as the drawing would have left it at the click.
bool PreviewMode(uint16_t mode) { return mode == 4 || mode == 5 || mode == 11 || mode == 17 || mode == 19; }
void CallHover(uint8_t* E, const float* world) {
    if (o_Hover) o_Hover(E, nullptr, world);
    else GameFn<PFN_Hover>(kAddrHover)(E, nullptr, world);
}

void ClickPreview(uint8_t* E, uint8_t* tr, const Valid::Exec& v, uint8_t flags, ExecInfo& x) {
    if (!g_hoverOk || !g_previewOn || v.cat != 1 || v.code != 3 || !(v.param & 0x49u) || !v.hasWorld) return;
    uint16_t mode;
    std::memcpy(&mode, tr + TR_Mode, 2);
    if (!PreviewMode(mode)) return;
    uint32_t still;
    std::memcpy(&still, tr + TR_Still, 4);
    const uint32_t s = (flags & F_STILL) ? 2u : 0u;
    std::memcpy(tr + TR_Still, &s, 4);
    E[E_ActionValid] = 0;
    const float world[2] = { v.world[0], v.world[1] };
    CallHover(E, world);
    std::memcpy(tr + TR_Still, &still, 4);
    x.preview = static_cast<uint8_t>(1 + (E[E_ActionValid] ? 1 : 0));
    ++g_n.previews;
    if (E[E_ActionValid]) ++g_n.previewsValid;
}

// WP-31b, THE FRAME'S HOVER of an armed action (§9 item 18). In an action's cursor mode the drawing's hover 0x004DD410
// (every frame, at the local pointer) runs the preview 0x004D9700 and the mode's branch, which act on the first selected
// hero: they turn and pose him (face, animation, +0x13C / +0x148), and with the bow (mode 1) they changed what the tick did
// with him (F2: a shot at the man by the house - the client's hero walked and shot at tick 604, the host's did not; the
// full hash was equal at 603: nothing the hash sees, written between the ticks). In the game the next tick sees "one frame"
// of it; in co-op only the local player's machine drew it. So the live hover is not run in an action's mode (Hook_Hover),
// and at the start of every command phase each player with an armed action gets that frame in HIS view, from his pointer
// as his own commands carry it (the world point and view block of his last pointer event, the ticks since his last move as
// the translator's +0x9C) - the same on every machine, in the players' order. The mouse cursor the hover sets
// (0x005F14C0 and [0x006C11E2] / [0x006C11EC], LOCAL) is the local player's again after the last one. No hover moves this
// machine's camera.
constexpr uintptr_t kAddrSetCursor = 0x005F14C0;       // cdecl(u16 id, u8 arg): the mouse cursor (the hover's last call)
using PFN_SetCursor = void(__cdecl*)(uint32_t id, uint32_t arg);
void FramePreviews(uint8_t* E) {
    if (!g_hoverOk || !g_previewOn) return;
    const int local = LocalPlayer();
    bool cursorLocal = false, cursorOther = false;
    uint16_t curId = 0, cur11E2 = 0, cur11EC = 0;
    uint8_t curArg = 0;
    for (int p = 0; p < kMaxPlayers; ++p) {
        uint8_t* tr = g_player[p];
        PlayerPointer& pp = g_pp[p];
        if (pp.still < 100000) ++pp.still;
        if (!tr || !pp.valid) continue;
        uint16_t mode;
        std::memcpy(&mode, tr + TR_Mode, 2);
        if (mode == 0) continue;
        View::Scope pv(E, p);
        float cam[2], view[2], zoom;
        std::memcpy(cam, E + E_Camera, 8);
        std::memcpy(view, E + E_Viewport, 8);
        std::memcpy(&zoom, E + E_Zoom, 4);
        const uint8_t inputOn = E[E_InputOn];
        std::memcpy(E + E_Camera, pp.camera, 8);
        std::memcpy(E + E_Viewport, pp.viewport, 8);
        std::memcpy(E + E_Zoom, &pp.zoom, 4);
        E[E_InputOn] = 1;
        g_s2wArmed = true;
        std::memcpy(g_s2wWorld, pp.world, 8);
        uint32_t still;
        std::memcpy(&still, tr + TR_Still, 4);
        std::memcpy(tr + TR_Still, &pp.still, 4);
        E[E_ActionValid] = 0;
        // 1.4.2: the frame's hover is no command - a follow it starts (0x004DD508) is nobody's local view's
        Cam::CommandBegin(E);
        if (p == local) Det::LocalMarksBegin();       // 1.4.2: what this preview outlines is the local player's (coop_det.h)
        {
            ContextScope context(Ctx::Command, p);
            PairScope pair(tr);
            CallHover(E, pp.world);
            // ... and what the drawing calls right after the hover (0x004D0A82): the action mode's aim 0x004C9DA0 - with the
            // bow (mode 1) at a man out of range, run by the owner's drawing only, the owner's hero got a new move 30 ticks
            // after the click (F2, b1: tick 190, +0x114 / +0x140 - ids the frames used up)
            if (o_FrameAim) o_FrameAim(E, nullptr);
            else GameFn<PFN_FrameAim>(kAddrFrameAim)(E, nullptr);
        }
        if (p == local) Det::LocalMarksEnd();
        Cam::CommandEnd(E, false);
        if (p == local) {
            curId = *reinterpret_cast<const uint16_t*>(0x006C1216);
            curArg = *reinterpret_cast<const uint8_t*>(0x006C1294);
            cur11E2 = *reinterpret_cast<const uint16_t*>(0x006C11E2);
            cur11EC = *reinterpret_cast<const uint16_t*>(0x006C11EC);
            cursorLocal = true;
            cursorOther = false;
        } else {
            cursorOther = true;
        }
        std::memcpy(tr + TR_Still, &still, 4);
        g_s2wArmed = false;
        // (a camera the hover's follow moved stays where it was for EVERY player here: the frame's hover is no command)
        std::memcpy(E + E_Camera, cam, 8);
        std::memcpy(E + E_Viewport, view, 8);
        std::memcpy(E + E_Zoom, &zoom, 4);
        E[E_InputOn] = inputOn;
        ++g_n.framePreviews;
    }
    if (cursorLocal && cursorOther) {
        // a remote player's hover came after the local one's: the local cursor back (the setter is a no-op for the same id)
        reinterpret_cast<PFN_SetCursor>(kAddrSetCursor)(curId, curArg);
        *reinterpret_cast<uint16_t*>(0x006C11E2) = cur11E2;
        *reinterpret_cast<uint16_t*>(0x006C11EC) = cur11EC;
    }
}

// the hover's live call (the drawing 0x004D0A7B, between the ticks) in an action's cursor mode: not run (FramePreviews);
// 1.4.2: the outline the local player's own preview made in the last command phase is drawn in every frame instead (the
// drawing clears a mark after drawing it - coop_det.h "the hover outline in the drawing")
void __fastcall Hook_Hover(uint8_t* E, void* edx, const float* world) {
    if (g_ok && g_previewOn && OnMainThread() && Context() == Ctx::Live) {
        const uint8_t* tr = GlobalSlot();
        uint16_t mode = 0;
        if (tr) std::memcpy(&mode, tr + TR_Mode, 2);
        if (mode != 0) {
            ++g_n.liveHoversSkipped;
            Det::ApplyLocalMarks();
            return;
        }
    }
    o_Hover(E, edx, world);
}

// the drawing's 0x004C9DA0 in an action's cursor mode: not run between the ticks either (FramePreviews runs it)
void __fastcall Hook_FrameAim(uint8_t* E, void* edx) {
    if (g_ok && g_previewOn && OnMainThread() && Context() == Ctx::Live) {
        const uint8_t* tr = GlobalSlot();
        uint16_t mode = 0;
        if (tr) std::memcpy(&mode, tr + TR_Mode, 2);
        if (mode != 0) { ++g_n.liveHoversSkipped; return; }
    }
    o_FrameAim(E, edx);
}

void Execute(const Item& it, uint8_t* E) {
    ExecInfo x{};
    x.tick = it.frame;
    x.player = it.player;
    x.seq = it.seq;
    x.ev = it.ev;
    uint8_t* obj = it.player < kMaxPlayers ? g_player[it.player] : nullptr;
    alignas(8) uint8_t ev[0x20];
    // WP-21c: the command rebuilt from checked scalars (coop_valid) - the allow-list, the hero of THIS machine's party, his
    // action, the floats bounded and the world point / camera inside the map - the same verdict on every machine; a
    // command a correct player cannot make is also a protocol error of its sender (the session drops him)
    Valid::Exec v{};
    Valid::Info vi{};
    const Valid::Verdict vd = Valid::OnExecute(E, it.ev, it.player, v, vi);
    if (vd != Valid::Verdict::Ok) {
        x.skip = vd == Valid::Verdict::Skip ? "the hero is not in the party any more" : ValidProto::ReasonText(vi.reason);
        if (vd == Valid::Verdict::Refuse) Session::RefuseSender(it.player, vi.reason, vi.why);
    }
    else if (!obj) x.skip = "no translator for that player";
    else if (IsHudKind(it.ev.kind)) {
        // WP-32b: a HUD command - the HUD's own call in the player's view (ExecuteHud: the lock, then the game's checks)
        if (!g_hudHooks) x.skip = "WP-32b: the HUD's calls are not hooked in this process (a HUD command cannot run)";
        else {
            Cam::CommandBegin(E);                     // 1.4.2: a follow / camera target of the command is its sender's view only
            ExecuteHud(it, E, v, x);
            Cam::CommandEnd(E, it.player == LocalPlayer());
        }
        if (!x.skip) {
            x.done = true;
            x.nSel = ReadSelection(E, x.sel, 8);
            std::memcpy(&x.mode, obj + TR_Mode, 2);
            x.sw17 = obj[TR_Switch17];
            ++g_n.executed;
            if (g_obs && g_obs->executed) g_obs->executed(x);
            return;
        }
        ++g_hud.skipped;
    }
    else if (it.ev.kind == K_CAMP_ACTION) {
        // WP-61: CAMP_ACTION(SEND) - the camp script's message 1000 in the player's view (ExecuteCamp)
        Cam::CommandBegin(E);
        ExecuteCamp(it, E, x);
        Cam::CommandEnd(E, it.player == LocalPlayer());
        if (!x.skip) {
            x.done = true;
            x.nSel = ReadSelection(E, x.sel, 8);
            std::memcpy(&x.mode, obj + TR_Mode, 2);
            x.sw17 = obj[TR_Switch17];
            ++g_n.executed;
            if (g_obs && g_obs->executed) g_obs->executed(x);
            return;
        }
        ++g_camp.skipped;
    }
    else if (it.ev.kind == K_SESSION_REQUEST) {
        // 1.4.2: a player's quick save / menu save / friendly fire - the same at this tick on every machine
        ExecuteRequest(it, x);
        if (!x.skip) {
            x.done = true;
            x.nSel = ReadSelection(E, x.sel, 8);
            std::memcpy(&x.mode, obj + TR_Mode, 2);
            x.sw17 = obj[TR_Switch17];
            ++g_n.executed;
            if (g_obs && g_obs->executed) g_obs->executed(x);
            return;
        }
    }
    else if (Lock::DropCommand(E, it.player, v.cat, v.code, v.argPtr, &x.skip)) { /* WP-32 (§5.3): a hero he does not hold */ }
    else if (!BuildEvent(ev, v.cat, v.code, v.param, v.argPtr, v.pos)) x.skip = "category";
    // WP-32b: a whole-party key (category 2 codes 1 / 3 / 4 / 10 with argument 0: the keys +0x17A / +0x17C, the logic's loops
    // over the whole party - the engine's E+0x48DC, RHGame's 0x00513210 / 0x00513390 and its 8(0, slot)) acts on the heroes the
    // player holds: the same event once per hero of his, in the party's order (the HUD's per-hero form) - never on another
    // player's heroes, nor on free ones (docs\COOP_PLAN.md §5.3: a command acts on the heroes in his selection)
    uint32_t party[16];
    int nParty = -1;
    if (!x.skip && v.cat == 2 && !v.argPtr && WholePartyCode(v.code)) {
        ++g_hud.partyKeys;
        nParty = HeldInParty(E, it.player, party, 16);
        if (nParty == 0) { x.skip = "WP-32b: a whole-party key, but the player holds no hero"; ++g_hud.partyEmpty; }
    }
    if (x.skip) {
        ++g_n.skipped;
        NoteLimited(g_n.anomalies, 20, "command %u of player %u (category %u code %u) not executed at tick %u: %s.", it.seq,
                    it.player, it.ev.cat, it.ev.code, it.frame, x.skip);
        if (g_obs && g_obs->executed) g_obs->executed(x);
        return;
    }
    // WP-31a: the player's view - his selection in E+0x49F8 and his F - for the whole command (§3.2, §3.3 step 2); the
    // world's view (the union, the world's F) back at its end
    View::Scope playerView(E, it.player);
    // LOCAL aside, the command's view in (§3.3 "Wykonanie zdarzenia gracza p", steps 1-2)
    float cam[2], view[2], zoom;
    std::memcpy(cam, E + E_Camera, 8);
    std::memcpy(view, E + E_Viewport, 8);
    std::memcpy(&zoom, E + E_Zoom, 4);
    const uint8_t inputOn = E[E_InputOn];
    std::memcpy(E + E_Camera, v.camera, 8);
    std::memcpy(E + E_Viewport, v.viewport, 8);
    std::memcpy(E + E_Zoom, &v.zoom, 4);
    E[E_InputOn] = 1;
    g_s2wArmed = v.hasWorld;
    std::memcpy(g_s2wWorld, v.world, 8);
    g_exec = &x;
    // 1.4.2: the session camera's follow / move / zoom targets a command sets (a hero's key or portrait: RHGame's
    // 0x004D90B0 on the selected hero) stay in the session copy, but only the sender's local view follows them (coop_cam)
    Cam::CommandBegin(E);
    {
        ContextScope context(Ctx::Command, it.player);
        PairScope pair(obj);
        if (nParty > 0) {
            char ids[96];
            size_t pos = 0;
            ids[0] = 0;
            for (int k = 0; k < nParty; ++k) {
                alignas(8) uint8_t one[0x20];
                BuildEvent(one, 2, v.code, v.param, party[k], nullptr);
                o_Translator(obj, nullptr, one);
                if (pos < sizeof(ids)) pos += static_cast<size_t>(std::snprintf(ids + pos, sizeof(ids) - pos, "%s%u", k ? "," : "", U32(reinterpret_cast<const uint8_t*>(party[k]), 0x0C)));
            }
            g_hud.partyHeroes += static_cast<uint32_t>(nParty);
            ObsNote(it.frame, "P party player=%u seq=%u code=%u param=%u heroes=%s", it.player, it.seq, v.code, v.param, ids);
        } else {
            ClickPreview(E, obj, v, it.ev.flags, x);     // WP-31b: an armed action's click - its preview "as one frame"
            o_Translator(obj, nullptr, ev);
        }
    }
    Cam::CommandEnd(E, it.player == LocalPlayer());
    g_exec = nullptr;
    g_s2wArmed = false;
    // step 4: a remote player's command never moves the local camera; the local player's own command keeps a move
    // it made (centring on a hero) when the live camera stood where it was when the command was taken
    float now[2];
    std::memcpy(now, E + E_Camera, 8);
    const bool moved = std::memcmp(now, v.camera, 8) != 0;
    const bool liveWasThere = std::memcmp(cam, v.camera, 8) == 0;
    if (moved && it.player == LocalPlayer() && liveWasThere) x.camKept = true;
    else std::memcpy(E + E_Camera, cam, 8);
    if (moved) {
        // WP-31b (§4.2): a centring of the command itself (category 2 code 19 at the engine's listener -> 0x004C8120) is the
        // sender's view; a move WITHOUT it came from elsewhere in the command - an order of a sequence the handler ran (a jump,
        // type 7) or the hover's follow 0x004D90B0. Both stay LOCAL as before (the session camera does not see a move of the
        // command's camera); counted and noted, so a level that does it shows up (WP-33a)
        if (x.centre) ++g_n.camCentred;
        else {
            NoteLimited(g_n.camOther, 20, "command %u of player %u (category %u code %u) moved the camera without a centring event (an order or the "
                        "hover's follow) to %.1f,%.1f - %s.", it.seq, it.player, it.ev.cat, it.ev.code, now[0], now[1], x.camKept ? "kept (his own)" : "not here");
        }
        ObsNote(it.frame, "C player=%u seq=%u %s cam=%.2f,%.2f %s", it.player, it.seq, x.centre ? "centring" : "other", now[0], now[1],
                x.camKept ? "kept" : "back");
    }
    std::memcpy(E + E_Viewport, view, 8);
    std::memcpy(E + E_Zoom, &zoom, 4);
    E[E_InputOn] = inputOn;
    std::memcpy(x.camAfter, E + E_Camera, 8);
    if (it.ev.cat == 0 && it.ev.code == 39) SyncSwitch(obj);     // one switch for the world
    if (it.player == LocalPlayer() && !NewerWaiting(it.player, it.seq)) AlignLive(obj);
    if (v.cat == 1 && v.hasWorld && it.player < kMaxPlayers) {
        // WP-31b: the player's pointer as his commands carry it (FramePreviews)
        PlayerPointer& pp = g_pp[it.player];
        pp.valid = true;
        std::memcpy(pp.world, v.world, 8);
        std::memcpy(pp.camera, v.camera, 8);
        std::memcpy(pp.viewport, v.viewport, 8);
        pp.zoom = v.zoom;
        if (v.code == 1) pp.still = 0;
    }
    x.done = true;
    x.nSel = ReadSelection(E, x.sel, 8);
    std::memcpy(&x.mode, obj + TR_Mode, 2);
    x.sw17 = obj[TR_Switch17];
    ++g_n.executed;
    if (g_obs && g_obs->executed) g_obs->executed(x);
}

// a session command of the host, before the players' commands of the frame (coop_proto_lockstep.h)
void ExecuteSession(const Item& it, uint8_t* E) {
    if (it.ctl == LockProto::C_SAVE_POINT) {
        // WP-13: the session's own save (coop_sync) - the quick save without the zoom gate 0x004C7C90, the same on
        // every machine; the old way below only when coop_sync cannot
        if (Sync::SavePoint(nullptr, it.frame, it.player)) {
            ++g_n.saves;
            ObsNote(it.frame, "S save-point player=%u seq=%u", it.player, it.seq);
            return;
        }
        // WP-10a: the quick save the host asked for (category 0 code 11), at this tick, through the WORLD's
        // translator (the save resets the translator in E+0x68 - a known object, D17).
        alignas(8) uint8_t ev[0x20];
        BuildEvent(ev, 0, 11, 0, 0, nullptr);
        // the save's Serialize resets the translator in E+0x68 (WP-30a §1.5), which writes the LOCAL pointer
        // [0x006C1300] into its +0x84 / +0x8C - the world's own pointer stays (canonical, §3.2)
        uint8_t ptr[16];
        std::memcpy(ptr, g_world + TR_Pointer, 8);
        std::memcpy(ptr + 8, g_world + TR_PointerPrev, 8);
        {
            ContextScope context(Ctx::Command, it.player);
            PairScope pair(g_world);
            o_Translator(g_world, nullptr, ev);
        }
        std::memcpy(g_world + TR_Pointer, ptr, 8);
        std::memcpy(g_world + TR_PointerPrev, ptr + 8, 8);
        ++g_n.saves;
        Logger::Info("Coop: cmd - SAVE_POINT (the host's quick save) executed at tick %u through the world's translator.", it.frame);
        ObsNote(it.frame, "S save-point player=%u seq=%u", it.player, it.seq);
        return;
    }
    if (it.ctl == LockProto::C_SAVE_NAMED) {
        // WP-40: "Save" of the host's Esc menu - the same named save on every machine at this tick (coop_modal: the host's
        // slot at the host, the slot "CoopGospodarz" of the co-op folder at the others)
        if (Modal::ExecuteMenuSave(it.frame, it.player)) ++g_n.saves;
        ObsNote(it.frame, "S save-named player=%u seq=%u", it.player, it.seq);
        return;
    }
    if (it.ctl == LockProto::C_CONFIRM_CLOSE || it.ctl == LockProto::C_TEST_WIN || it.ctl == LockProto::C_TEST_TAKE) {
        // WP-41 (coop_flow): the host's "no" to a question of a window Tick made / the test triggers - at this tick everywhere
        Flow::ExecuteSession(it.ctl, it.frame, E);
        ObsNote(it.frame, "S flow ctl=%02X player=%u seq=%u", it.ctl, it.player, it.seq);
        return;
    }
    NoteLimited(g_n.anomalies, 20, "session command 0x%02X at tick %u: not executed by this build.", it.ctl, it.frame);
}

// The commands of tick T: the lockstep core's items (coop_session) in the core's order - the host's session commands
// first, then the players in the rotated order (the first is the (T mod n)-th player of the epoch), each player's in the
// order he took them (coop_proto_lockstep.h). A player without a translator object here is skipped with its reason.
void RunFrame(uint32_t T, uint8_t* E) {
    static Item items[kTickItems];
    const int n = Session::TickItems(T, items, kTickItems);
    for (int k = 0; k < n; ++k) {
        if (items[k].ctl) ExecuteSession(items[k], E);
        else Execute(items[k], E);
    }
}

// the first command stage of a level: the six bytes the save file gives the live translator (+0x1A, +0x28, +0x2A,
// +0xA2, +0x17, +0x23 - docs\coop\WP-30a.md §1.5) go to every translator object, so all start where the live one is
void LevelStart(uint8_t* E) {
    (void)E;
    g_levelStarted = true;
    for (uint8_t* o : { g_world, g_player[0], g_player[1], g_player[2], g_player[3] }) {
        if (!o) continue;
        o[0x1A] = g_live[0x1A];
        o[0x28] = g_live[0x28];
        std::memcpy(o + 0x2A, g_live + 0x2A, 2);
        std::memcpy(o + 0xA2, g_live + 0xA2, 2);
        o[0x17] = g_live[0x17];
        o[0x23] = g_live[0x23];
    }
    Logger::Info("Coop: cmd - the level's first command stage: D=%d, %d player(s); the translator objects took the live one's "
                 "saved bytes (+0x17=%u +0x23=%u +0xA2=%u).", Delay(), g_nPlayers, g_live[0x17], g_live[0x23],
                 static_cast<unsigned>(*reinterpret_cast<uint16_t*>(g_live + 0xA2)));
}

// ---- tick stages ------------------------------------------------------------------------------------------------
bool StageCommands(Tick::Info& t) {
    if (!g_ok || !t.engine) return true;
    if (!t.game || t.game != g_game) {
        NoteLimited(g_n.anomalies, 5, "the command stage sees RHGame %p, the objects belong to %p - no commands.", t.game, g_game);
        return true;
    }
    uint8_t* E = t.engine;
    if (g_worldIn) {
        Logger::Error("Coop: cmd - the world's translator was still in place at the command stage - the live one put back.");
        SetPair(E, g_live);
        g_worldIn = false;
    }
    const uint32_t T = g_levelTick;
    if (!g_levelStarted) LevelStart(E);
    // WP-31a: the simulation's view in - the union of the players' selections and the world's F (the live view's working
    // copy of F, which the drawing may have changed, is dropped); every command then runs in its player's view
    View::Enter(E, View::kWorld);
    if (g_obs && g_obs->phaseStart) g_obs->phaseStart(T, E);
    Valid::NoteParty(E);                    // WP-21c: the party's ids join this level's set (a hero who leaves stays known)
    FramePreviews(E);                       // WP-31b: the frame's hover of every player with an armed action, in his view
    HudTestStates(E, T);                    // WP-32b test: "co hudstate N T" (nothing without it)
    CampTestStates(E, T);                   // WP-61 test: "co campstate T" (nothing without it)
    RunFrame(T, E);                         // the frame of T+D was closed at stage 100 (coop_session, WP-21a)
    // the condition of the Tick block 0x004C7633 per player, in his view (his selection): only players whose button is
    // held (+0x1F of their translator) - see StageTickEnd
    for (int p = 0; p < kMaxPlayers; ++p) {
        g_fightBeforeP[p] = false;
        if (!g_player[p] || !g_player[p][TR_Held]) continue;
        View::Scope pv(E, p);
        g_fightBeforeP[p] = Fighting(E);
    }
    View::Enter(E, View::kWorld);
    g_fightBefore = Fighting(E);            // the union's (co session "fight=", coop_test's untilfight)
    {
        char line[320];
        if (View::ViewsChanged(line, sizeof(line))) ObsNote(T, "V %s", line);
    }
    g_levelTick = T + 1;
    // the tick runs with the world's translator (§3.2 TICK VIEW); the mod asks LiveTranslator() for the live one
    SetPair(E, g_world);
    g_worldIn = true;
    return true;
}

void StageTickEnd(Tick::Info& t) {
    if (!g_ok || !t.engine) return;
    uint8_t* E = t.engine;
    if (g_worldIn) {
        SetPair(E, g_live);
        g_worldIn = false;
    }
    const uint32_t T = g_levelTick - 1;
    // The Tick block 0x004C7633 (docs\COOP_PLAN.md §3.2, §12 default 8): when the selected hero stopped fighting in
    // the tick and the button is still held (+0x1F of the translator in E+0x68), the game calls 0x004DE170(E, 1, 1, 1)
    // - the next release is swallowed. In the tick E+0x68 holds the world's translator, whose +0x1F is 0, so the block
    // does not run; here it is seen per player - in HIS view: one of his selected heroes fought at the command stage,
    // none of them fights now, his button held - and (WP-31a: by default; "co tickblock skip" = off) replayed for him
    // after the tick, with his translator and his F (0x004DE170 writes E+0x88..0x8A and the translator's +0xAA ...).
    View::Enter(E, View::kWorld);
    const bool after = Fighting(E);
    g_fightLast = after;
    for (int p = 0; p < kMaxPlayers; ++p) {
        uint8_t* o = g_player[p];
        if (!g_fightBeforeP[p] || !o || !o[TR_Held]) continue;
        View::Scope pv(E, p);
        if (Fighting(E)) continue;
        ++g_n.tickBlocks;
        if (g_tickBlockReplay) {
            PairScope pair(o);
            GameFn<PFN_FightEnd>(kAddrFightEnd)(E, nullptr, 1, 1, 1);
        }
        Logger::Info("Coop: cmd - tick %u: the fight ended with player %d's button held - the Tick block 0x004C7633 %s.", T, p,
                     g_tickBlockReplay ? "replayed for him in his view" : "skipped (co tickblock skip)");
        ObsNote(T, "B tickblock player=%d %s", p, g_tickBlockReplay ? "replayed" : "skipped");
    }
    // §9 item 18 (WP-31a): the drawing's selection-frame function 0x004D0400 as after one frame, on every player's F (the
    // drawing itself only reaches the live view's working copy): the frame cancelled while his hero fights, or marked big
    // enough (+0x74) - else a release after a drag would not select by the frame (N1, tick 1085)
    if (const unsigned fx = View::FrameEffect(E, static_cast<bool (*)(uint8_t*)>(&Fighting))) ObsNote(T, "F frame players=%X", fx);
    {
        char line[320];
        if (View::ViewsChanged(line, sizeof(line))) ObsNote(T, "V %s", line);
    }
    // WP-31b: this machine's player changed (a client that left the session plays on as player 0 of its own epoch - WP-31a's
    // second crash, 0x0045007C: the live view became player 0's selection while the live translator kept player 1's cursor
    // mode): the live translator follows the new local player's translator object
    const int lp = LocalPlayer();
    if (lp != g_lastLocal) {
        if (lp >= 0 && lp < kMaxPlayers && g_player[lp]) AlignLive(g_player[lp]);
        ++g_n.localChanges;
        Logger::Info("Coop: cmd - tick %u: this machine's player is now %d (was %d) - the live translator follows his translator object "
                     "(cursor mode %u).", T, lp, g_lastLocal, static_cast<unsigned>(*reinterpret_cast<uint16_t*>(g_live + TR_Mode)));
        ObsNote(T, "L local player %d (was %d)", lp, g_lastLocal);
        g_lastLocal = lp;
    }
    // between the ticks: the local player's view (his selection, a working copy of his F) - drawing and live input
    View::Enter(E, View::kLive);
    if (g_obs && g_obs->tickDone) g_obs->tickDone(T, E);
}

// ---- the hooks --------------------------------------------------------------------------------------------------
uint32_t Route(uint8_t* tr, uint8_t* ev) {
    // An event the logic sent inside a phase (command, tick, load, PostInitialize; §3.2): to the translator object
    // that must see it. `tr` is the phase's translator (the pair [0x006C0C4C] / E+0x68).
    uint8_t* E = Engine();
    const uint32_t cat = U32(ev, 4), code = U32(ev, 0x0C), arg = cat == 2 ? U32(ev, 0x10) : 0;
    if (!IsOwn(tr)) NoteLimited(g_n.anomalies, 10, "a %s-phase event (category %u code %u) for translator %p, not one of the objects.",
                                Context() == Ctx::Tick ? "tick" : "command", cat, code, tr);
    uint8_t orig[0x18];
    std::memcpy(orig, ev, sizeof(orig));
    if (cat == 2 && arg != 0 && HeroArgCode(code) && E && TeamIndexOf(E, arg) >= 0) {
        // about a hero of the party: in the view of the player who holds him (his translator, his selection, his F -
        // WP-31a). A hero nobody holds: inside a player's view (his command, or an event routed to him) the event stays
        // there - his own handler acts (his frame's 16(pc), "all" 15(pc) ...: a free hero he selects becomes his);
        // in the world's phases it goes to nobody's view (the world's translator and F, only the heroes nobody holds
        // linked - its 22(pc, id) with "more than one selected" can no longer deselect the players through the union)
        int p = HolderOf(E, arg);
        const int cur = View::Current();
        // WP-32 (§5.3): code 29 (a cutscene's end) re-selects the heroes code 28 deselected with 15(pc) - each in the view
        // of the player who held him before (not nobody's)
        if (p < 0 && code == 15) p = Lock::CutOwner(arg);
        // WP-32: a selection (13..16) a player's handler sends about a hero ANOTHER player holds stays in that player's view,
        // where the lock filter refuses it (routed to the holder it would select him again FOR the holder: p's click on q's
        // hero replacing q's selection)
        if (p >= 0 && IsPlayerView(cur) && p != cur && Lock::KeepSelection(E, cur, code, arg)) p = cur;
        const bool player = p >= 0 && p < g_nPlayers && g_player[p];
        int target = View::kNobody;
        uint8_t* h = g_world;
        if (player) { target = p; h = g_player[p]; }
        else if (IsPlayerView(cur) && g_player[cur]) { target = cur; h = g_player[cur]; }
        const bool sameView = cur == target || cur == View::kNone;
        if (h && (h != tr || !sameView)) {
            ++g_n.routed;
            if (g_exec) ++g_exec->routed;
            if (!sameView) ++g_n.viewRoutes;
            View::Scope view(E, target);
            PairScope pair(h);
            return o_Translator(h, nullptr, ev);
        }
        return o_Translator(tr, nullptr, ev);
    }
    if (cat == 0 && (code == 28 || code == 29 || code == 46 || code == 39)) {
        // once with the listeners, then every other translator object and the live one with them hidden: the pointer
        // lock +0x23, the Reset (46) and the switch +0x17 (39, from a script #107) go together. A Reset writes the
        // local pointer [0x006C1300] into +0x84 / +0x8C - an object's own pointer stays (§3.2: canonical)
        uint8_t ptr[16];
        const bool keep = code == 46 && IsOwn(tr);
        if (keep) { std::memcpy(ptr, tr + TR_Pointer, 8); std::memcpy(ptr + 8, tr + TR_PointerPrev, 8); }
        // WP-32 (§5.3): a cutscene keeps the owners - noted before 28 deselects everyone, used by 29's 15(pc) (Route above)
        if (code == 28) Lock::BeforeCut28(E);
        if (code == 29) Lock::Cut29(true);
        const uint32_t r = o_Translator(tr, nullptr, ev);
        if (code == 29) Lock::Cut29(false);
        if (keep) { std::memcpy(tr + TR_Pointer, ptr, 8); std::memcpy(tr + TR_PointerPrev, ptr + 8, 8); }
        for (uint8_t* o : { g_world, g_player[0], g_player[1], g_player[2], g_player[3], g_live }) {
            if (!o || o == tr) continue;
            if (o != g_live && !IsOwn(o)) continue;
            uint8_t copy[0x20]{};
            std::memcpy(copy, orig, sizeof(orig));
            CallHidden(o, copy, code == 46 && o != g_live);
        }
        if (code == 39) SyncSwitch(tr);
        if (g_exec) ++g_exec->routed;
        ++g_n.routed;
        return r;
    }
    if (cat == 2 && arg == 0 && ZeroArgCode(code)) {
        if (IsPlayerView(View::Current()) || View::Current() == View::kNobody) {
            // WP-31a (§3.2, §5.3; docs\coop\WP-30c.md §2, §10 item 10): an event with argument 0 sent from player p's handler
            // (the engine's 13 / 14 sends 18(0) before SelectPC at 0x004DC331, SelectPC 22(0, 0), the listener of 28 ...)
            // stays in p's view - his translator, his selection: his replace-select never deselects another player's heroes.
            // The same in nobody's view (a handler acting on the heroes nobody holds)
            ++g_n.kept0;
            ++g_n.routed;                    // (counted as WP-10a's rule did: the R lines' rt= stay comparable)
            if (g_exec) ++g_exec->routed;
            NoteLimited(g_kept0Notes, 40, "category 2 code %u with argument 0 from the handler of view %d (0-3 a player's, 6 nobody's; %s "
                        "phase) - kept in that view.", code, View::Current(),
                        Context() == Ctx::Tick ? "tick" : (Context() == Ctx::Command ? "command" : "load"));
            return o_Translator(tr, nullptr, ev);
        }
        // "everyone" from the logic (13, 18, 22, 32, 33 with argument 0) in the world's view: every player's translator
        // first, with the listeners hidden and in his own view (his conditions see his selection, still the old one),
        // then this one with the listeners on the union
        for (uint8_t* o : { g_world, g_player[0], g_player[1], g_player[2], g_player[3] }) {
            if (!o || o == tr || !IsOwn(o)) continue;
            int pv = View::kWorld;
            for (int p = 0; p < kMaxPlayers; ++p) if (o == g_player[p]) pv = p;
            uint8_t copy[0x20]{};
            std::memcpy(copy, orig, sizeof(orig));
            View::Scope view(E, pv);
            CallHidden(o, copy, false);
        }
        ++g_n.routed;
        if (g_exec) ++g_exec->routed;
        return o_Translator(tr, nullptr, ev);
    }
    return o_Translator(tr, nullptr, ev);
}

uint32_t TakeSimulation(uint8_t* tr, uint8_t* ev, uint32_t cat, uint32_t code, uint32_t param, bool session) {
    uint8_t* E = Engine();
    if (!E) return o_Translator(tr, nullptr, ev);
    // (WP-INT-1: the stack search for PostInitialize's return address is gone - since WP-13 PostInitialize runs in the
    // context PostInit (coop_sync), so its events never reach this Live-only path; "postInit=" of co session stays 0)
    CmdEvent c{};
    c.kind = K_TRANSLATOR;
    c.cat = static_cast<uint8_t>(cat);
    c.code = static_cast<uint16_t>(code);
    c.param = param;
    if (cat == 2) {
        const uint32_t a = U32(ev, 0x10);
        if (a) {
            if (TeamIndexOf(E, a) < 0) {
                NoteLimited(g_n.argDrop, 10, "category 2 code %u with an argument that is not a hero of the party (%08X) - not taken.", code, a);
                return 0;
            }
            c.arg = U32(reinterpret_cast<const uint8_t*>(a), 0x0C);
            c.flags |= F_ARG_ELEMENT;
        }
    }
    if (cat == 1) std::memcpy(c.pointer, ev + 0x10, 8);
    else std::memcpy(c.pointer, tr + TR_Pointer, 8);
    std::memcpy(c.camera, E + E_Camera, 8);
    std::memcpy(&c.zoom, E + E_Zoom, 4);
    std::memcpy(c.viewport, E + E_Viewport, 8);
    uint32_t ids[16];
    const int nSel = ReadSelection(E, ids, 16);
    c.nSel = static_cast<uint8_t>(U32(E, E_SelCount) > 255 ? 255 : U32(E, E_SelCount));
    c.selHash = SelectionHash(ids, nSel);
    bool send = true;
    if (cat == 1) {
        if (tr[TR_PointerLock] && (code == 1 || code == 3)) send = false;   // the translator drops them itself
        if (!E[E_InputOn]) send = false;     // E+0x6C at the time it was taken is the sender's filter (§3.2)
        // WP-31b: the pointer had rested for two passes (Run's counter 0x00547280 on the live translator) - what the drawing's
        // action preview needed for the verdict the click reads (ClickPreview); read before the live translator sees the event
        if (code == 3 && U32(tr, TR_Still) > 1) c.flags |= F_STILL;
    }
    // the live translator keeps its own state now (the swing's trail, the pointer, the modifiers) - nothing reaches
    // the engine or RHGame. Category 2 does not go there: its translator code writes the simulation itself
    // (0x0049D680, [pc+0x604] ...); the live one follows the player's translator after the command (AlignLive).
    uint32_t r = 0;
    if (cat != 2 && !session) r = CallHidden(tr, ev, false);
    if (g_injectWorld) std::memcpy(c.world, g_injectXY, 8);
    else GameFn<PFN_ToWorld>(kAddrScreenToWorld)(E, nullptr, c.world);    // through the mod's hooks (the smooth zoom)
    c.flags |= F_HAS_WORLD;
    const float* fl[] = { &c.pointer[0], &c.pointer[1], &c.camera[0], &c.camera[1], &c.zoom, &c.viewport[0], &c.viewport[1],
                          &c.world[0], &c.world[1] };
    for (const float* v : fl) {
        if (!SaneFloat(*v)) {
            NoteLimited(g_n.anomalies, 10, "category %u code %u: a value that is not finite - not taken.", cat, code);
            return r;
        }
    }
    if (g_dropLive) { ++g_n.replayDrop; return r; }
    if (!send) { ++g_n.notSent; return r; }
    AddOpen(c, 0);
    return r;
}

uint32_t TakeSession(uint8_t* tr, uint8_t* ev, uint32_t cat, uint32_t code, uint32_t param) {
    if (g_dropLive) { ++g_n.replayDrop; return 0; }
    ++g_n.sessionTaken;
    if (code == 11) {
        // the quick save: a session command of the host at tick T+D (WP-13: the session's save)
        for (int k = 0; k < g_open.n; ++k) if (g_open.item[k].ctl == LockProto::C_SAVE_POINT) return 0;
        CmdEvent none{};
        AddOpen(none, LockProto::C_SAVE_POINT);
        Logger::Info("Coop: cmd - the quick save (category 0 code 11) becomes SAVE_POINT in the next frame closed (about level tick %u).",
                     g_levelTick + static_cast<uint32_t>(Delay()));
        return 0;
    }
    if (code == 12 || code == 41 || code == 44) {
        // the quick load (12), the mission's start (41) and the campaign map (44): at once, locally - never in a frame
        // (docs\COOP_PLAN.md §3.3; WP-21c: the clients' validation refuses them from the network, so the host must not send
        // them); each ends the epoch (a load / another RHGame / the map - the SYNC that follows: WP-22, WP-41a)
        if (code == 12) ++g_n.loads;
        const uint32_t r = o_Translator(tr, nullptr, ev);
        ResetQueue(code == 12 ? "the quick load (category 0 code 12) ran at once" : "category 0 code 41 / 44 ran at once (the host's dialog)");
        return r;
    }
    return TakeSimulation(tr, ev, cat, code, param, true);     // 42: an event of the host's frame
}

uint32_t TopLevel(uint8_t* tr, uint8_t* ev) {
    const uint32_t cat = U32(ev, 4), param = U32(ev, 8), code = U32(ev, 0x0C);
    if (tr != g_live) {
        NoteLimited(g_n.anomalies, 10, "a top-level event (category %u code %u) for translator %p, not the live one %p - passed through.",
                    cat, code, tr, g_live);
        return o_Translator(tr, nullptr, ev);
    }
    switch (Classify(cat, code, g_host)) {
        case Class::Local:
            ++g_n.local;
            return o_Translator(tr, nullptr, ev);
        case Class::Internal: {
            // a load (28 / 29 from the translator's Serialize, 46 from RHGame's) or PostInitialize at the top level -
            // as the game does it; 28 / 29 / 46 also reach the translator objects (hidden): the pointer lock and the
            // Reset go together
            uint8_t orig[0x18];
            std::memcpy(orig, ev, sizeof(orig));
            NoteLimited(g_n.internal, 20, "category %u code %u at the top level (a load or PostInitialize) - passed through.", cat, code);
            const uint32_t r = o_Translator(tr, nullptr, ev);
            if (cat == 0 && (code == 28 || code == 29 || code == 46)) {
                for (uint8_t* o : { g_world, g_player[0], g_player[1], g_player[2], g_player[3] }) {
                    if (!o) continue;
                    uint8_t copy[0x20]{};
                    std::memcpy(copy, orig, sizeof(orig));
                    CallHidden(o, copy, code == 46);
                }
            }
            return r;
        }
        case Class::Block:
            if (cat == 0 && code == 11 && !g_host) {
                // 1.4.2: a client's quick save key - a session request: the quick save at that tick on every machine
                const bool queued = QueueRequest(kReqQuickSave, 0);
                Logger::Info("Coop: cmd - the client's quick save key (category 0 code 11): %s.",
                             queued ? "a session request - every machine saves at that tick" : "not sent (no epoch, or one waits already)");
                Lan::Notice(queued ? Lang::T("SZYBKI ZAPIS SESJI - ZA CHWILE U OBU GRACZY", "SESSION QUICK SAVE - IN A MOMENT FOR BOTH PLAYERS")
                                   : Lang::T("ZAPIS JUZ CZEKA ALBO SESJA NIE TRWA", "A SAVE IS ALREADY WAITING OR NO SESSION RUNS"), 3000);
                return 0;
            }
            NoteLimited(g_n.block, 20, "category %u code %u blocked (%s).", cat, code,
                        (code == 36 || code == 37) ? "the developer console" : (code == 21 ? "the 400 ms tick" : "not the host's"));
            return 0;
        case Class::Unknown:
            NoteLimited(g_n.unknown, 20, "category %u code %u (parameter %X) on no list - dropped.", cat, code, param);
            return 0;
        case Class::Session:
            return TakeSession(tr, ev, cat, code, param);
        case Class::Simulation:
            return TakeSimulation(tr, ev, cat, code, param, false);
    }
    return 0;
}

uint32_t __fastcall Hook_Translator(uint8_t* tr, void* edx, uint8_t* ev) {
    if (!g_ok || !tr || !ev || !OnMainThread()) return o_Translator(tr, edx, ev);
    const auto ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    DepthScope depth;
    // the translator's own follow-up events (it calls itself) and everything inside a hidden call: as they come
    if ((ret >= kAddrTranslatorFn && ret < kAddrTranslatorEnd) || g_hideDepth > 0) return o_Translator(tr, edx, ev);
    if (Context() == Ctx::Live) {
        if (g_depth == 1) return TopLevel(tr, ev);
        return o_Translator(tr, edx, ev);      // what a LOCAL event's listeners send while it runs
    }
    return Route(tr, ev);
}

void NoteListener(int which, const uint8_t* ev) {
    const uint32_t cat = U32(ev, 4), code = U32(ev, 0x0C);
    if (which == 0) ++g_n.evEngine; else ++g_n.evGame;
    if (g_exec) {
        if (which == 0) ++g_exec->engineEvents; else ++g_exec->gameEvents;
        if (which == 0 && cat == 2 && code == 19) g_exec->centre = 1;    // WP-31b: the command's own centring (0x004C8120)
        uint32_t h = g_exec->listenerHash ? g_exec->listenerHash : 2166136261u;
        const uint32_t v[3] = { static_cast<uint32_t>(which), cat, code };
        for (uint32_t w : v) for (int b = 0; b < 4; ++b) { h ^= (w >> (8 * b)) & 0xFFu; h *= 16777619u; }
        g_exec->listenerHash = h;
    } else if (Context() == Ctx::Live && g_hideDepth == 0 && Classify(cat, code, g_host) == Class::Simulation) {
        // a simulation code at a listener in the live context: what a LOCAL or internal event sent (or a leak)
        NoteLimited(g_n.liveSimAtListener, 10, "%s listener got category %u code %u in the live context.", which == 0 ? "the engine's" : "RHGame's", cat, code);
    }
}

uint32_t __fastcall Hook_EngineListener(uint8_t* self, void* edx, uint8_t* ev) {
    if (g_ok && ev && OnMainThread()) NoteListener(0, ev);
    return o_EngineListener(self, edx, ev);
}

uint32_t __fastcall Hook_GameListener(uint8_t* self, void* edx, uint8_t* ev) {
    if (g_ok && ev && OnMainThread()) NoteListener(1, ev);
    return o_GameListener(self, edx, ev);
}

// ScreenToWorld (also called by the HD module's hook through the facade point): a command answers its world point
void OnScreenToWorldPoint(float* out) {
    if (!out || !g_s2wArmed || !OnMainThread() || Context() != Ctx::Command) return;
    out[0] = g_s2wWorld[0];
    out[1] = g_s2wWorld[1];
    ++g_n.s2w;
    if (g_exec) ++g_exec->s2w;
}

uint32_t OnSwingPoint(uint32_t result) {
    if (!OnMainThread()) return result;
    ++g_n.swings;
    if (g_exec && g_exec->nSwing < 8) g_exec->swing[g_exec->nSwing] = result;
    if (g_exec) ++g_exec->nSwing;
    NoteLimited(g_noteBudget, 40, "swing recognised -> %u (%s, player %d).", result, ContextName(), ContextPlayer());
    return result;
}

void __fastcall Hook_ToWorld(uint8_t* e, void* edx, float* out) {
    o_ToWorld(e, edx, out);
    OnScreenToWorldPoint(out);
}

uint32_t __fastcall Hook_Swing(void* tr, void* edx, void* a, void* b) {
    return OnSwingPoint(o_Swing(tr, edx, a, b));
}

uint8_t* MakeTranslator(uint8_t* live) {
    auto* obj = static_cast<uint8_t*>(GameFn<PFN_New>(kAddrNew)(kTranslatorSize));
    if (!obj) return nullptr;
    // zeroed first: the constructor leaves +0x26, +0x2A, +0xA0, +0xA6 ... as the heap had them (WP-30a §1.2)
    std::memset(obj, 0, kTranslatorSize);
    GameFn<PFN_TrCtor>(kAddrTrCtor)(obj, nullptr);
    // the live one's listeners in its order (the engine, then RHGame)
    uint8_t** b = At<uint8_t**>(live, TR_ListenBegin);
    uint8_t** e = At<uint8_t**>(live, TR_ListenEnd);
    for (int i = 0; b && b < e && i < 8; ++b, ++i) GameFn<PFN_AddL>(kAddrAddListener)(obj, nullptr, *b);
    ++g_n.made;
    return obj;
}

void FreeTranslator(uint8_t*& obj) {
    if (!obj) return;
    At<uint8_t*>(obj, TR_ListenEnd) = At<uint8_t*>(obj, TR_ListenBegin);   // no listeners left
    uint8_t* keep = GlobalSlot();
    GameFn<PFN_TrDelete>(kAddrTrDelete)(obj, nullptr, 1);                    // its destructor zeroes [0x006C0C4C]
    GlobalSlot() = keep;
    obj = nullptr;
    ++g_n.freed;
}

void ClearQueue() {
    g_open.n = 0;
}

void MakeObjects(uint8_t* game) {
    uint8_t* live = GlobalSlot();
    if (!live) {
        Logger::Warn("Coop: cmd - RHGame %p made without a translator - no co-op commands in this level.", game);
        return;
    }
    g_game = game;
    g_live = live;
    g_world = MakeTranslator(live);
    for (int p = 0; p < g_nPlayers; ++p) g_player[p] = MakeTranslator(live);
    bool ok = g_world != nullptr;
    for (int p = 0; p < g_nPlayers; ++p) ok = ok && g_player[p] != nullptr;
    // the trial of WP-10a: the constructor locks image 0x46's surface through [0x006C11D0] (our DirectDraw) and builds
    // the swing trail's tables from it - the same tables as the live one's = the lock worked
    const uint16_t w = *reinterpret_cast<uint16_t*>(live + 0x58);
    bool sameTables = ok;
    for (uint8_t* o : { g_world, g_player[0] }) {
        if (!o) continue;
        const uint16_t ow = *reinterpret_cast<uint16_t*>(o + 0x58);
        const auto* lt50 = At<uint8_t*>(live, 0x50); const auto* ot50 = At<uint8_t*>(o, 0x50);
        const auto* lt54 = At<uint8_t*>(live, 0x54); const auto* ot54 = At<uint8_t*>(o, 0x54);
        sameTables = sameTables && ow == w && lt50 && ot50 && lt54 && ot54 && std::memcmp(lt50, ot50, size_t(w) * 64) == 0 &&
                     std::memcmp(lt54, ot54, size_t(w) * 2) == 0;
    }
    const int listeners = static_cast<int>(At<uint8_t**>(live, TR_ListenEnd) - At<uint8_t**>(live, TR_ListenBegin));
    const int ownListeners = g_world ? static_cast<int>(At<uint8_t**>(g_world, TR_ListenEnd) - At<uint8_t**>(g_world, TR_ListenBegin)) : -1;
    ClearQueue();
    g_levelTick = 0;
    g_levelStarted = false;
    g_worldIn = false;
    g_seq = 0;
    g_lastLocal = LocalPlayer();        // WP-31b: the player the live translator follows (a change later: AlignLive)
    std::memset(g_pp, 0, sizeof(g_pp));  // WP-31b: no pointer known in a new level
    Valid::LevelReset();                // WP-21c: a new RHGame - the set of its party's ids starts anew
    g_ok = ok;
    if (ok) SetLiveTranslator(live);     // LiveTranslator() = the live object for the whole level
    if (ok) View::PlayersBegin(Engine());   // WP-31a: the player views of this level (adopted at its first load / tick)
    Logger::Info("Coop: cmd - RHGame %p: translator objects %s - live %p, world %p, player 0 %p; listeners %d (copied %d); the swing "
                 "trail's tables (image 0x46 through our DirectDraw, width %u) %s.", game, ok ? "made" : "NOT all made", live, g_world,
                 g_player[0], listeners, ownListeners, w, sameTables ? "equal to the live one's" : "DIFFERENT from the live one's");
    if (!ok) {
        FreeTranslator(g_world);
        for (int p = 0; p < kMaxPlayers; ++p) FreeTranslator(g_player[p]);
        Logger::Error("Coop: cmd - the translator objects could not be made - commands off in this level.");
    }
}

void FreeObjects(uint8_t* game) {
    if (g_obs && g_obs->levelEnd) g_obs->levelEnd();
    uint8_t* E = Engine();
    if (GlobalSlot() != g_live || (E && At<uint8_t*>(E, E_Translator) != g_live)) {
        Logger::Error("Coop: cmd - at the end of the level the pair [0x006C0C4C] / E+0x68 did not hold the live translator - put back.");
        SetPair(E, g_live);
    }
    View::PlayersEnd(E);                 // WP-31a: the union back in the engine's list (its destructor frees every node)
    SetLiveTranslator(nullptr);
    g_ok = false;
    FreeTranslator(g_world);
    for (int p = 0; p < kMaxPlayers; ++p) FreeTranslator(g_player[p]);
    ClearQueue();
    Logger::Info("Coop: cmd - RHGame %p ends: the translator objects released after %u ticks (%u commands executed in all).", game,
                 g_levelTick, g_n.executed);
    g_game = nullptr;
    g_live = nullptr;
}

void* __fastcall Hook_GameCtor(uint8_t* self, void* edx, uint32_t a, uint32_t b, uint32_t c) {
    void* r = o_GameCtor(self, edx, a, b, c);
    if (OnMainThread()) {
        if (g_ok) FreeObjects(g_game);   // (never seen: a level made before the last one ended)
        MakeObjects(self);
    }
    return r;
}

void __fastcall Hook_GameDtor(uint8_t* self, void* edx) {
    if (OnMainThread() && g_ok && self == g_game) FreeObjects(self);
    o_GameDtor(self, edx);
}

// The dialog loop 0x0053C390 (Hook_DialogLoop, ui_scale.cpp): opened inside a simulation phase - a conversation of
// a sequence in the tick or in a command, a text, "Debrief" - its loop is live input and drawing (§3.3): the phase's
// translator, its context and its world point aside, the live ones in, the depth of the translator calls anew (the
// loop's keys are top-level events); the other modules put their part aside through AddDialogObserver.
void OnDialogPoint(void* dlg, bool entering) {
    if (!OnMainThread()) return;
    if (entering) {
        ++g_n.dialogs;
        const int i = g_dialogDepth++;
        if (i >= static_cast<int>(sizeof(g_dialog) / sizeof(g_dialog[0]))) return;
        DialogFrame& f = g_dialog[i];
        f.dlg = dlg;
        f.depth = g_depth;
        f.s2wArmed = g_s2wArmed;
        f.exec = g_exec;
        f.ctx = Context();
        f.phase = g_ok && f.ctx != Ctx::Live;
        f.pair = GlobalSlot();
        g_depth = 0;
        g_s2wArmed = false;
        g_exec = nullptr;
        if (f.phase) {
            ++g_n.dialogsInPhase;
            SetPair(Engine(), g_live);
            new (f.scope) ContextScope(Ctx::Live);
            for (int k = 0; k < g_dialogObsCount; ++k) g_dialogObs[k](true, f.ctx);
            const bool backdrop = dlg == kBackdropDialog;   // WP-INT-1: Coop::OnBackdrop - the render before the loop
            if (backdrop) {
                NoteLimited(g_n.backdrops, 20, "a dialog's backdrop drawn inside the %s phase (player %d) - in the live context (WP-INT-1).",
                            f.ctx == Ctx::Tick ? "tick" : (f.ctx == Ctx::Command ? "command" : "load / PostInitialize"), ContextPlayer());
            } else {
                Logger::Info("Coop: cmd - dialog %p opened inside the %s phase (player %d) - its loop runs in the live context.", dlg,
                             f.ctx == Ctx::Tick ? "tick" : (f.ctx == Ctx::Command ? "command" : "load / PostInitialize"),
                             ContextPlayer());
            }
            ObsNote(g_worldIn ? g_levelTick - 1 : g_levelTick, "D %s-in %s", backdrop ? "backdrop" : "dialog",
                    f.ctx == Ctx::Tick ? "tick" : (f.ctx == Ctx::Command ? "command" : "load"));
        }
        return;
    }
    if (g_dialogDepth == 0) return;
    const int i = --g_dialogDepth;
    if (i >= static_cast<int>(sizeof(g_dialog) / sizeof(g_dialog[0]))) return;
    DialogFrame& f = g_dialog[i];
    if (f.phase) {
        for (int k = g_dialogObsCount - 1; k >= 0; --k) g_dialogObs[k](false, f.ctx);
        reinterpret_cast<ContextScope*>(f.scope)->~ContextScope();
        SetPair(Engine(), f.pair);
        ObsNote(g_worldIn ? g_levelTick - 1 : g_levelTick, dlg == kBackdropDialog ? "D backdrop-out" : "D dialog-out");
    }
    g_depth = f.depth;
    g_s2wArmed = f.s2wArmed;
    g_exec = f.exec;
}

} // namespace

const char* ContextName();

// ---- public -----------------------------------------------------------------------------------------------------
Class Classify(uint32_t cat, uint32_t code, bool host) {
    if (cat == 1) return (code >= 1 && code <= 3) ? Class::Simulation : Class::Unknown;
    if (cat == 0) {
        switch (code) {
            case 13: case 14: case 15: case 16: case 17: case 18: case 26: case 27: case 39:
                return Class::Simulation;
            case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 19: case 20: case 23:
            case 24: case 35: case 38: case 40: case 45:
                return Class::Local;
            case 11: case 12: case 41: case 42: case 44:
                return host ? Class::Session : Class::Block;
            case 21: case 36: case 37:
                return Class::Block;
            case 28: case 29: case 30: case 31: case 32: case 33: case 34: case 46:
                return Class::Internal;
            default:
                return Class::Unknown;
        }
    }
    if (cat == 2) {
        switch (code) {
            case 1: case 3: case 4: case 5: case 9: case 10: case 13: case 14: case 18: case 21: case 22: case 35: case 36:
            case 37: case 38: case 39:
                return Class::Simulation;
            case 41: case 42:
                return Class::Local;
            case 2: case 6: case 7: case 8: case 11: case 12: case 15: case 16: case 17: case 19: case 20: case 23: case 25:
            case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 33: case 40:
                return Class::Internal;
            default:
                return Class::Unknown;
        }
    }
    return Class::Unknown;
}

const char* ClassName(Class c) {
    switch (c) {
        case Class::Local:      return "LOCAL";
        case Class::Simulation: return "SIMULATION";
        case Class::Session:    return "SESSION";
        case Class::Block:      return "BLOCK";
        case Class::Internal:   return "INTERNAL";
        case Class::Unknown:    return "UNKNOWN";
    }
    return "?";
}

const char* ContextName() {
    switch (Context()) {
        case Ctx::Live:     return "Live";
        case Ctx::Command:  return "Command";
        case Ctx::Tick:     return "Tick";
        case Ctx::Load:     return "Load";
        case Ctx::PostInit: return "PostInit";
    }
    return "?";
}

void SetObserver(const Observer* obs) { g_obs = obs; }
void SetFeed(FeedFn fn) { g_feed = fn; }
void SetLiveInputDropped(bool on) { g_dropLive = on; }

void ResetQueue(const char* why) {
    const int n = g_open.n;
    ClearQueue();
    if (n) Logger::Info("Coop: cmd - %d command(s) of the open frame dropped: %s.", n, why ? why : "-");
    // the frames the lockstep closed already went to the other players: they run (one instance: they are counted here)
    const int closed = Session::QueuedLocal();
    if (closed) Logger::Info("Coop: cmd - %d local command(s) in frames closed already will still run (%s).", closed, why ? why : "-");
}

int FrameInput(uint32_t frame, Item* out, int max) {
    if (!out || max <= 0) return 0;
    if (g_feed) {
        // a replay: the recorded commands of that frame; live input is not taken (SetLiveInputDropped)
        if (g_open.n) {
            NoteLimited(g_n.anomalies, 5, "a replay runs, but the open frame holds %d command(s) - dropped.", g_open.n);
            g_open.n = 0;
        }
        int n = g_feed(frame, out, max);
        if (n < 0) n = 0;
        if (n > max) n = max;
        return n;
    }
    const int n = g_open.n < max ? g_open.n : max;
    std::memcpy(out, g_open.item, sizeof(Item) * static_cast<size_t>(n));
    if (g_open.n > n) NoteLimited(g_n.overflow, 10, "the open frame had %d commands, the frame takes %d - the rest dropped.", g_open.n, n);
    g_open.n = 0;
    return n;
}

void NoteFrameClosed(Item* items, int n, uint32_t frame, uint32_t closedAt) {
    for (int k = 0; k < n; ++k) { items[k].frame = frame; items[k].closedAt = closedAt; }
    if (g_obs && g_obs->frameClosed) g_obs->frameClosed(items, n, frame);
}

bool LevelActive() { return g_ok; }
uint32_t LevelTick() { return g_levelTick; }
int Delay() { return Session::Delay(); }
int LocalPlayer() { return Session::LocalPlayer(); }      // WP-21b: a client's number from AUTH_OK, else 0
uint8_t* LiveObject() { return g_ok ? g_live : nullptr; }
uint8_t* WorldObject() { return g_ok ? g_world : nullptr; }
uint8_t* PlayerObject(int p) { return (g_ok && p >= 0 && p < kMaxPlayers) ? g_player[p] : nullptr; }

void RenumberPlayer(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= kMaxPlayers || to >= kMaxPlayers) return;
    uint16_t modeFrom = 0, modeTo = 0;
    if (g_player[from]) std::memcpy(&modeFrom, g_player[from] + TR_Mode, 2);
    if (g_player[to]) std::memcpy(&modeTo, g_player[to] + TR_Mode, 2);
    uint8_t* const tr = g_player[from]; g_player[from] = g_player[to]; g_player[to] = tr;
    const PlayerPointer pp = g_pp[from]; g_pp[from] = g_pp[to]; g_pp[to] = pp;
    const bool fight = g_fightBeforeP[from]; g_fightBeforeP[from] = g_fightBeforeP[to]; g_fightBeforeP[to] = fight;
    g_pp[from].valid = false;          // the old number's (the departed player's) translator previews nothing any more
    Logger::Info("Coop: cmd - this machine's player %d is player %d now: its translator (mode %u) and pointer go with it; "
                 "the old player %d's (mode %u) is put aside.", from, to, modeFrom, to, modeTo);
}
bool Fighting() { return g_fightLast; }

void Describe(char* out, size_t size) {
    const int queued = Session::QueuedLocal();      // the local commands in frames the lockstep closed, not run yet
    std::snprintf(out, size,
                  "objects=%d live=%08X world=%08X p0=%08X levelTick=%u D=%d open=%d queued=%d captured=%u merged=%u notSent=%u "
                  "local=%u internal=%u block=%u unknown=%u argDrop=%u postInit=%u replayDrop=%u session=%u saves=%u loads=%u "
                  "executed=%u skipped=%u routed=%u hidden=%u injected=%u evEngine=%u evGame=%u liveSimAtListener=%u swings=%u "
                  "s2w=%u dialogs=%u inPhase=%u tickBlocks=%u(%s) fight=%d anomalies=%u made=%u freed=%u kept0=%u viewRoutes=%u "
                  "previews=%u/%u(%s) camCentred=%u camOther=%u localChanges=%u framePreviews=%u liveHoversSkipped=%u",
                  g_ok ? 1 : 0, static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_live)),
                  static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_world)), static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_player[0])),
                  g_levelTick, Delay(), g_open.n, queued, g_n.captured, g_n.merged, g_n.notSent, g_n.local, g_n.internal, g_n.block,
                  g_n.unknown, g_n.argDrop, g_n.postInit, g_n.replayDrop, g_n.sessionTaken, g_n.saves, g_n.loads, g_n.executed,
                  g_n.skipped, g_n.routed, g_n.hidden, g_n.injected, g_n.evEngine, g_n.evGame, g_n.liveSimAtListener, g_n.swings,
                  g_n.s2w, g_n.dialogs, g_n.dialogsInPhase, g_n.tickBlocks, g_tickBlockReplay ? "replay" : "skip", g_fightLast ? 1 : 0,
                  g_n.anomalies, g_n.made, g_n.freed, g_n.kept0, g_n.viewRoutes, g_n.previewsValid, g_n.previews,
                  ClickPreviewOn() ? "on" : "off", g_n.camCentred, g_n.camOther, g_n.localChanges, g_n.framePreviews, g_n.liveHoversSkipped);
}

void DescribeTranslators(char* out, size_t size) {
    // harness thread: guarded reads
    size_t pos = 0;
    out[0] = 0;
    const struct { const char* name; uint8_t* obj; } list[] = { { "live", g_live }, { "world", g_world }, { "p0", g_player[0] }, { "p1", g_player[1] } };
    pos += static_cast<size_t>(std::snprintf(out, size, "ok"));
    for (const auto& l : list) {
        uint8_t b[kTranslatorSize];
        if (!l.obj || !ReadMem(reinterpret_cast<uintptr_t>(l.obj), b, sizeof(b))) {
            pos += static_cast<size_t>(std::snprintf(out + pos, size > pos ? size - pos : 0, " %s=-", l.name));
            continue;
        }
        float ptr[2];
        std::memcpy(ptr, b + TR_Pointer, 8);
        const int listeners = static_cast<int>((U32(b, TR_ListenEnd) - U32(b, TR_ListenBegin)) / 4);
        pos += static_cast<size_t>(std::snprintf(out + pos, size > pos ? size - pos : 0,
                                                 " %s=%08X[mods=%02X%02X%02X sw17=%u held=%u lock=%u special=%u/%u arg26=%u mode=%u "
                                                 "modeClick=%u swallow=%u ptr=%.0f,%.0f listeners=%d]",
                                                 l.name, static_cast<unsigned>(reinterpret_cast<uintptr_t>(l.obj)), b[0x14], b[0x15], b[0x16],
                                                 b[0x17], b[0x1F], b[0x23], b[0x20], b[0x21], static_cast<unsigned>(U32(b, 0x26) & 0xFFFF),
                                                 static_cast<unsigned>(U32(b, 0xA2) & 0xFFFF), static_cast<unsigned>(U32(b, 0xA4) & 0xFFFF),
                                                 b[0xAA], ptr[0], ptr[1], listeners));
        if (pos >= size) break;
    }
}

bool InjectLive(uint32_t cat, uint32_t code, uint32_t param, uint32_t arg, const float* pos, const float* world) {
    if (!g_ok || !OnMainThread() || g_depth != 0 || g_hideDepth != 0 || Context() != Ctx::Live) return false;
    uint8_t* tr = GlobalSlot();
    if (!tr || tr != g_live) return false;
    alignas(8) uint8_t ev[0x20];
    if (!BuildEvent(ev, cat, code, param, arg, pos)) return false;
    g_injectWorld = world != nullptr;
    if (world) std::memcpy(g_injectXY, world, 8);
    ++g_n.injected;
    GameFn<PFN_Translator>(kAddrTranslatorFn)(tr, nullptr, ev);   // through the hook: taken as live input
    g_injectWorld = false;
    return true;
}

int TeamSize() {
    uint8_t* E = Engine();
    return (g_ok && E) ? TeamCount(E) : 0;
}

uint32_t TeamHero(int index) {
    uint8_t* E = Engine();
    if (!g_ok || !E || index < 0 || index >= TeamCount(E)) return 0;
    return At<uint32_t*>(E, E_TeamBegin)[index];
}

uint32_t ElementId(uint32_t element) {
    uint32_t id = 0;
    return (element && ReadMem(element + 0x0C, &id, 4)) ? id : 0;
}

bool HeroPosition(uint32_t hero, float* xy) {
    uint32_t s = 0;
    return hero && ReadMem(hero + 0x50, &s, 4) && s && ReadMem(s + 0x24, xy, 8);
}

bool SetCamera(float x, float y) {
    uint8_t* E = Engine();
    if (!g_ok || !E || !OnMainThread()) return false;
    float view[2], map[2], zoom;
    std::memcpy(view, E + E_Viewport, 8);
    std::memcpy(map, E + E_Map, 8);
    std::memcpy(&zoom, E + E_Zoom, 4);
    if (!(zoom > 0.01f)) return false;
    float maxX = map[0] - view[0] / zoom, maxY = map[1] - view[1] / zoom;
    if (maxX < 0.0f) maxX = 0.0f;
    if (maxY < 0.0f) maxY = 0.0f;
    const float xy[2] = { x < 0.0f ? 0.0f : (x > maxX ? maxX : x), y < 0.0f ? 0.0f : (y > maxY ? maxY : y) };
    GameFn<PFN_SetCamera>(kAddrSetCamera)(E, nullptr, xy);
    // R26: a jump - the world surface drawn anew at the next frame, as the game's own jumps do (0x004CA7C6, 0x004C7FBE).
    // SetCameraPosition alone moves the camera only: the rest state then blitted the old picture under the new camera
    E[0x48D0] = 0;
    return true;
}

void SetTickBlockReplay(bool on) { g_tickBlockReplay = on; }
bool TickBlockReplay() { return g_tickBlockReplay; }
void SetClickPreview(bool on) { g_previewOn = on; }
bool ClickPreviewOn() { return g_previewOn && g_hoverOk; }
uint8_t* GameObject() { return g_ok ? g_game : nullptr; }

bool AddDialogObserver(DialogFn fn) {
    if (!fn) return false;
    if (g_dialogObsCount >= static_cast<int>(sizeof(g_dialogObs) / sizeof(g_dialogObs[0]))) {
        Logger::Error("Coop: cmd - no room for another dialog observer (%d) - that module's part of dialogs is NOT handled.",
                      g_dialogObsCount);
        return false;
    }
    g_dialogObs[g_dialogObsCount++] = fn;
    return true;
}

uint32_t SessionTakenCount() { return g_n.sessionTaken; }
uint32_t DialogsEntered() { return g_n.dialogs; }
bool TopDialogInPhase() {
    const int cap = static_cast<int>(sizeof(g_dialog) / sizeof(g_dialog[0]));
    if (g_dialogDepth <= 0 || g_dialogDepth > cap) return false;
    const DialogFrame& f = g_dialog[g_dialogDepth - 1];
    return f.phase && f.dlg && f.dlg != kBackdropDialog;
}

int OpenDialogs(bool* inPhase, void** top) {
    bool phase = false;
    const int cap = static_cast<int>(sizeof(g_dialog) / sizeof(g_dialog[0]));
    const int n = g_dialogDepth < cap ? g_dialogDepth : cap;
    for (int i = 0; i < n; ++i) phase = phase || g_dialog[i].phase;
    if (g_dialogDepth > n) phase = true;                 // deeper than the frames kept: count it as a phase (never tick there)
    if (inPhase) *inPhase = phase;
    if (top) *top = (n > 0 && g_dialogDepth == n) ? g_dialog[n - 1].dlg : nullptr;
    return g_dialogDepth;
}

bool QueueSessionCommand(uint8_t ctl) {
    if (!OnMainThread() || !g_ok || !g_host || g_dropLive || !LockProto::IsSessionKind(ctl)) return false;
    for (int k = 0; k < g_open.n; ++k) if (g_open.item[k].ctl == ctl) return false;
    CmdEvent none{};
    AddOpen(none, ctl);
    Logger::Info("Coop: cmd - session command 0x%02X goes into the next frame closed (about level tick %u).", ctl,
                 g_levelTick + static_cast<uint32_t>(Delay()));
    return true;
}

bool QueueRequest(uint16_t code, uint32_t param) {
    if (!OnMainThread() || !g_ok || g_dropLive || !Session::InEpoch() || !LevelActive()) return false;
    uint8_t* E = Engine();
    if (!E || !g_live) return false;
    for (int k = 0; k < g_open.n; ++k) {
        const Item& it = g_open.item[k];
        if (!it.ctl && it.ev.kind == K_SESSION_REQUEST && it.ev.code == code) return false;
    }
    CmdEvent c{};
    c.kind = K_SESSION_REQUEST;
    c.cat = 0;
    c.code = code;
    c.param = param;
    c.flags = F_HAS_WORLD;
    std::memcpy(c.pointer, g_live + TR_Pointer, 8);
    std::memcpy(c.camera, E + E_Camera, 8);
    std::memcpy(&c.zoom, E + E_Zoom, 4);
    std::memcpy(c.viewport, E + E_Viewport, 8);
    GameFn<PFN_ToWorld>(kAddrScreenToWorld)(E, nullptr, c.world);
    uint32_t ids[16];
    const int nSel = ReadSelection(E, ids, 16);
    c.nSel = static_cast<uint8_t>(U32(E, E_SelCount) > 255 ? 255 : U32(E, E_SelCount));
    c.selHash = SelectionHash(ids, nSel);
    for (const float* v : { &c.pointer[0], &c.pointer[1], &c.camera[0], &c.camera[1], &c.zoom, &c.viewport[0], &c.viewport[1], &c.world[0], &c.world[1] }) {
        if (!SaneFloat(*v)) return false;
    }
    AddOpen(c, 0);
    ++g_req.queued;
    Logger::Info("Coop: cmd - 1.4.2 session request %u (parameter %u) of player %d goes into the next frame (about level tick %u).", code, param,
                 LocalPlayer(), g_levelTick + static_cast<uint32_t>(Delay()));
    return true;
}

void SetHost(bool host) {
    if (!OnMainThread() || g_host == host) return;
    g_host = host;
    Logger::Info("Coop: cmd - the role is now %s (the F10 page).", host ? "host" : "join");
}

bool Install() {
    if (g_installed) return true;
    const Settings& cfg = Config();
    g_host = cfg.host;
    g_delay = cfg.inputDelay < 1 ? 1 : (cfg.inputDelay > LockProto::kMaxDelay ? LockProto::kMaxDelay : cfg.inputDelay);
    // the five that make the command path: all or none
    const bool tr = HookGame(kAddrTranslatorFn, kPrologTranslator, sizeof(kPrologTranslator), reinterpret_cast<void*>(&Hook_Translator),
                             reinterpret_cast<void**>(&o_Translator), "Translator::HandleEvent", "coop_cmd");
    const bool el = tr && HookGame(kAddrEngineListener, kPrologEngineL, sizeof(kPrologEngineL), reinterpret_cast<void*>(&Hook_EngineListener),
                                   reinterpret_cast<void**>(&o_EngineListener), "RHEngine listener", "coop_cmd");
    const bool gl = el && HookGame(kAddrGameListener, kPrologGameL, sizeof(kPrologGameL), reinterpret_cast<void*>(&Hook_GameListener),
                                   reinterpret_cast<void**>(&o_GameListener), "RHGame listener", "coop_cmd");
    const bool gc = gl && HookGame(kAddrGameCtor, kPrologGameCtor, sizeof(kPrologGameCtor), reinterpret_cast<void*>(&Hook_GameCtor),
                                   reinterpret_cast<void**>(&o_GameCtor), "RHGame::RHGame", "coop_cmd");
    const bool gd = gc && HookGame(kAddrGameDtor, kPrologGameDtor, sizeof(kPrologGameDtor), reinterpret_cast<void*>(&Hook_GameDtor),
                                   reinterpret_cast<void**>(&o_GameDtor), "RHGame::~RHGame", "coop_cmd");
    if (!gd) {
        if (gc) UnhookGame(kAddrGameCtor, "RHGame::RHGame");
        if (gl) UnhookGame(kAddrGameListener, "RHGame listener");
        if (el) UnhookGame(kAddrEngineListener, "RHEngine listener");
        if (tr) UnhookGame(kAddrTranslatorFn, "Translator::HandleEvent");
        Logger::Error("Coop: cmd - the command path could not be hooked - co-op commands OFF (the game's input as without co-op).");
        return false;
    }
    // ScreenToWorld and the swing recognition: the HD module's hooks call the facade points; where nobody hooked
    // them (width < 2048: the mirrors' 1280x720) own hooks (the probe's rule: a jmp 0xE9 = somebody's hook)
    const char* toWorld = "none";
    if (*reinterpret_cast<const uint8_t*>(kAddrScreenToWorld) == 0xE9) {
        if (ClaimScreenToWorld(&OnScreenToWorldPoint, "coop_cmd")) toWorld = "the facade point (view_zoom)";
    } else if (HookGame(kAddrScreenToWorld, kPrologToWorld, sizeof(kPrologToWorld), reinterpret_cast<void*>(&Hook_ToWorld),
                        reinterpret_cast<void**>(&o_ToWorld), "ScreenToWorld", "coop_cmd")) {
        toWorld = "own hook";
    }
    const char* swing = "none";
    if (*reinterpret_cast<const uint8_t*>(kAddrSwing) == 0xE9) {
        if (ClaimSwingRecognised(&OnSwingPoint, "coop_cmd")) swing = "the facade point (ui_scale)";
    } else if (HookGame(kAddrSwing, kPrologSwing, sizeof(kPrologSwing), reinterpret_cast<void*>(&Hook_Swing),
                        reinterpret_cast<void**>(&o_Swing), "swing recognition", "coop_cmd")) {
        swing = "own hook";
    }
    ClaimDialog(&OnDialogPoint, "coop_cmd");
    // WP-31b: the hover 0x004DD410 is called (not hooked) for an armed action's click - its first bytes as read from the file
    g_hoverOk = std::memcmp(reinterpret_cast<const void*>(kAddrHover), kPrologHover, sizeof(kPrologHover)) == 0;
    if (!g_hoverOk) Logger::Error("Coop: cmd - 0x004DD410 (the hover) does not start with the expected bytes - an armed action's click is NOT previewed "
                                  "in the command (its +0x471A stays as F left it).");
    else if (!HookGame(kAddrHover, kPrologHover, sizeof(kPrologHover), reinterpret_cast<void*>(&Hook_Hover), reinterpret_cast<void**>(&o_Hover),
                       "hover (the drawing's call in an action's mode)", "coop_cmd")) {
        o_Hover = nullptr;
        Logger::Error("Coop: cmd - the hover 0x004DD410 could not be hooked - the drawing's hover of an armed action still runs between the ticks "
                      "(a LOCAL -> SIMULATION channel, docs\\coop\\WP-31b.md).");
    }
    if (g_hoverOk && !HookGame(kAddrFrameAim, kPrologFrameAim, sizeof(kPrologFrameAim), reinterpret_cast<void*>(&Hook_FrameAim),
                               reinterpret_cast<void**>(&o_FrameAim), "action aim 0x004C9DA0 (the drawing's call in an action's mode)", "coop_cmd")) {
        o_FrameAim = nullptr;
        Logger::Error("Coop: cmd - 0x004C9DA0 could not be hooked - the drawing's aim of an armed action still runs between the ticks.");
    }
    // WP-32b: the HUD's direct calls - all five or none (without them the HUD's calls stay local, as before WP-32b)
    {
        struct H { uintptr_t a; const uint8_t* p; size_t n; void* d; void** o; const char* name; };
        const H hs[] = {
            { kAddrHeroState, kPrologHeroState, sizeof(kPrologHeroState), reinterpret_cast<void*>(&Hook_HeroState), reinterpret_cast<void**>(&o_HeroState), "HUD: panel button +0x5FC (0x004A05A0)" },
            { kAddrPanelReset, kPrologPanelReset, sizeof(kPrologPanelReset), reinterpret_cast<void*>(&Hook_PanelReset), reinterpret_cast<void**>(&o_PanelReset), "HUD: panel reset (0x005D7530)" },
            { kAddrDrop, kPrologDrop, sizeof(kPrologDrop), reinterpret_cast<void*>(&Hook_HudDrop), reinterpret_cast<void**>(&o_HudDrop), "HUD: action dropped on a portrait (0x004E17C0)" },
            { kAddrFinishSlot, kPrologFinishSlot, sizeof(kPrologFinishSlot), reinterpret_cast<void*>(&Hook_FinishSlot), reinterpret_cast<void**>(&o_FinishSlot), "HUD: the drop's completion (0x004A1900)" },
            { kAddrFinishStop, kPrologFinishStop, sizeof(kPrologFinishStop), reinterpret_cast<void*>(&Hook_FinishStop), reinterpret_cast<void**>(&o_FinishStop), "HUD: the drop's completion (0x0046BB80)" },
        };
        int ok = 0;
        while (ok < 5 && HookGame(hs[ok].a, hs[ok].p, hs[ok].n, hs[ok].d, hs[ok].o, hs[ok].name, "coop_cmd")) ++ok;
        g_hudHooks = ok == 5;
        if (!g_hudHooks) {
            while (ok > 0) { --ok; UnhookGame(hs[ok].a, hs[ok].name); *hs[ok].o = nullptr; }
            Logger::Error("Coop: cmd - WP-32b: the HUD's direct calls could not be hooked - the panel button +0x5FC and an action dropped on a portrait "
                          "change the game on the clicking machine only (a divergence; do not use them in co-op).");
        }
    }
    if (!Tick::AddStage(Tick::kCommands, "cmd: the commands of T from the lockstep (coop_session), world translator in", &StageCommands, nullptr) ||
        !Tick::AddStage(Tick::kLiveBack, "cmd: live translator back, the Tick block seen", nullptr, &StageTickEnd)) {
        Logger::Error("Coop: cmd - a tick stage of the command core could not be registered - see the line above.");
    }
    g_installed = true;
    Logger::Info("Coop: cmd - installed: D0=%d ticks (the lockstep's, coop_session), role %s, ScreenToWorld via %s, swing via %s; the translator objects come with "
                 "each RHGame; WP-32b HUD commands %s.", g_delay, g_host ? "host" : "join", toWorld, swing, g_hudHooks ? "on" : "OFF");
    Lock::Install();                // WP-32: the selection locks (coop_lock) - the filter hook, stage 650, its verbs
    Test::Install();
    return true;
}

bool TestHudButton(uint32_t hero, bool check) {
    if (!g_ok || !g_hudHooks || !OnMainThread() || Context() != Ctx::Live) return false;
    return CaptureHud(K_HUD_HERO_STATE, 0, kHudHeroStateButton, hero, 0, check);
}
bool TestHudDrop(uint32_t target, uint32_t mode) {
    if (!g_ok || !g_hudHooks || !OnMainThread() || Context() != Ctx::Live || !HudDropMode(mode)) return false;
    uint8_t* E = Engine();
    return E && CaptureHud(K_HUD_PANEL_ACTION, static_cast<uint16_t>(mode), 0, FirstSelected(E), target, true);
}
bool TestHudState(int partyIndex, int32_t levelTick) {
    for (int k = 0; k < 4; ++k) {
        if (g_hudStateAt[k] >= 0) continue;
        g_hudStateIdx[k] = partyIndex;
        g_hudStateAt[k] = levelTick;
        return true;
    }
    return false;
}
void DescribeHud(char* out, size_t size) {
    std::snprintf(out, size, "ok hud hooks=%s taken=btn:%u,drop:%u,finish:%u refusedLive=%u notTaken=%u executed=%u refused=%u skipped=%u panelSkips=%u "
                  "partyKeys=%u partyEmpty=%u partyHeroes=%u testStates=%u", g_hudHooks ? "on" : "OFF", g_hud.taken[0], g_hud.taken[1], g_hud.taken[2],
                  g_hud.refusedLive, g_hud.notTaken, g_hud.executed, g_hud.refused, g_hud.skipped, g_hud.panelSkips, g_hud.partyKeys, g_hud.partyEmpty,
                  g_hud.partyHeroes, g_hud.testStates);
}

// WP-61
int CampIcon() {
    if (!g_ok || !OnMainThread() || !LevelActive()) return 0;
    if (Context() != Ctx::Live) {
        // never on one machine only: inside a phase (a dialog loop of the tick) the click is dropped
        ++g_camp.dropped;
        NoteLimited(g_camp.notes, 20, "WP-61: the camp's icon pressed inside the %s context - dropped (it runs only as a command).", ContextName());
        return 1;
    }
    CaptureCamp(true);
    return 1;
}
bool TestCampSend(bool check) {
    if (!g_ok || !OnMainThread() || Context() != Ctx::Live || !LevelActive()) return false;
    return CaptureCamp(check);
}
bool TestCampButton(uint32_t offset) {
    // the camp's buttons as the GUI sends them: 0x005107A0(pGame, {2 = a click, the button}) - the icon +0x21E4, the strip's
    // arrows +0x1C48 / +0x1D14, V +0x27D0 (its window waits for the drawing; the campaign map is modal - not here)
    if (!g_ok || !OnMainThread() || Context() != Ctx::Live || !LevelActive() || !InCamp()) return false;
    if (offset != 0x21E4 && offset != 0x1C48 && offset != 0x1D14 && offset != 0x27D0) return false;
    if (std::memcmp(reinterpret_cast<const void*>(kAddrHudDispatch), kPrologHudDispatch, sizeof(kPrologHudDispatch)) != 0) return false;
    uint8_t* g = GameObj();
    alignas(8) uint32_t notif[8] = {};
    notif[0] = 2;
    notif[1] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g + offset));
    ++g_camp.buttons;
    GameFn<PFN_HudNotify>(kAddrHudDispatch)(g, nullptr, notif);
    return true;
}
bool TestCampState(int32_t levelTick) {
    for (int k = 0; k < 4; ++k) {
        if (g_campStateAt[k] >= 0) continue;
        g_campStateAt[k] = levelTick;
        return true;
    }
    return false;
}
void DescribeCamp(char* out, size_t size) {
    char line[256];
    std::memcpy(line, g_campLine, sizeof(line));     // written by the game's thread (a torn line at worst - a test print)
    line[sizeof(line) - 1] = 0;
    std::snprintf(out, size, "ok camp taken=%u refusedLive=%u dropped=%u executed=%u skipped=%u notInCamp=%u testStates=%u buttons=%u now: %s",
                  g_camp.taken, g_camp.refusedLive, g_camp.dropped, g_camp.executed, g_camp.skipped, g_camp.notInCamp, g_camp.testStates,
                  g_camp.buttons, line);
}

void Note(const char* text) {
    if (!text || !OnMainThread()) return;
    const uint32_t T = Context() == Ctx::Command ? g_levelTick : (Context() == Ctx::Live ? g_levelTick : (g_levelTick ? g_levelTick - 1 : 0));
    ObsNote(T, "%s", text);
}

} // namespace Coop::Cmd
#endif
