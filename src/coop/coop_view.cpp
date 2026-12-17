#include "coop_view.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../motion_smooth.h"
#include "../test_harness.h"

#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_view.h. WP-11b (docs\COOP_PLAN.md §8.2). Nothing here is made before DllMain: plain arrays and plain values
// only (docs\COOP_PLAN.md §9 item 10). Everything below runs on the game's thread, but the verbs (harness thread).
namespace Coop::View {
namespace {
// ---- Game.exe (GOG). Bytes read from the file with tools\fninfo.py / tools\rh.py, 2026-11-30 ---------------------------
constexpr uintptr_t kAddrEnginePtr     = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrBuildDrawList = 0x004D1D00;   // thiscall(E), ret: E+0x49D8 sorted, E+0x48F8 refilled (WP-30a §4)
const uint8_t kPrologDrawList[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x28, 0xD4, 0x65, 0x00 };
constexpr int E_DrawBegin = 0x48FC, E_DrawEnd = 0x4900;
constexpr int EL_Sprite = 0x50, EL_Move = 0x70, EL_MovePath = 0x71, EL_MoveTo = 0x74;
constexpr int P_World = 0x0C;                          // P = S + 4: world x, y, z
constexpr int kStageLog = 450, kStagePoke = 690, kPassPriority = 610;
constexpr int kMaxList = 4096;
constexpr int kMaxLines = 4000;
constexpr float kPokeDx = 12.0f;
using PFN_Build = void(__fastcall*)(uint8_t* e, void* edx);

enum Fault : uint32_t { F_DRAWLIST = 1, F_FLAGS = 2, F_CUTFRAME = 4 };

// ---- state ------------------------------------------------------------------------------------------------------
bool          g_installed = false;
bool          g_fnOk = false;
volatile bool g_fixDrawList = true;
volatile bool g_fixGuard = true;
volatile uint32_t g_faults = 0;
volatile int32_t  g_poke = -1;          // the session tick after which hero 1 gets a pending move (-1 = none)
uint8_t*      g_before[kMaxList];       // the list before the rebuild: pointers only (some may be freed - never read)
uint8_t*      g_sortA[kMaxList];
uint8_t*      g_sortB[kMaxList];

struct Counters {
    uint32_t phases, rebuilt, stale, staleMembers, staleOrder, staleLost, guardPhases, guardSprites, faultDrawList,
             faultFlags, faultCut, cutSprites, pokes, dialogRebuilds, notBuilt, faults;
};
Counters g_n{};

// the test session (the verbs of coop_test, seen before it)
enum Sess : int { S_OFF = 0, S_ARMED, S_ON };
volatile int  g_sess = S_OFF;
char          g_name[32] = {}, g_tag[32] = {};
uint32_t      g_tick0 = 0;
uint8_t*      g_sessGame = nullptr;
FILE*         g_file = nullptr;
int           g_lines = 0;
uint32_t      g_dropped = 0;
Counters      g_n0{};
Det::VolatileStats g_v0{};
volatile LONG g_endReq = 0, g_endDone = 0;
char          g_dir[MAX_PATH] = {};
uint32_t      g_logNotes = 0;

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }

void NoteLimited(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: view - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

// a line of the session's file (game thread); at most kMaxLines of them, the end line always
void LineV(bool always, const char* fmt, va_list args) {
    if (!g_file) return;
    if (!always && g_lines >= kMaxLines) { ++g_dropped; return; }
    std::vfprintf(g_file, fmt, args);
    std::fputc('\n', g_file);
    ++g_lines;
}
void Line(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    LineV(false, fmt, args);
    va_end(args);
}
void EndLine(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    LineV(true, fmt, args);
    va_end(args);
}

// the session tick of the command phase about to run (before coop_cmd's stage 400: LevelTick() = the tick to run)
uint32_t PhaseTick() { const uint32_t T = Cmd::LevelTick(); return g_sess == S_ON ? T - g_tick0 : T; }
// the session tick of the tick that just ran ("after" parts: coop_cmd counted it already)
uint32_t RanTick() { const uint32_t T = Cmd::LevelTick() - 1; return g_sess == S_ON ? T - g_tick0 : T; }

void FaultText(uint32_t f, char* out, size_t size) {
    std::snprintf(out, size, "%s%s%s%s", f ? "" : "none", (f & F_DRAWLIST) ? "drawlist " : "", (f & F_FLAGS) ? "flags " : "",
                  (f & F_CUTFRAME) ? "cutframe " : "");
    const size_t n = std::strlen(out);
    if (n > 1 && out[n - 1] == ' ') out[n - 1] = 0;
}

// ---- the draw list ----------------------------------------------------------------------------------------------
// the list's pointers into out (no C++ object here: SEH); -1 on a fault
int CopyList(uint8_t* E, uint8_t** out, int max) {
    int n = 0;
    __try {
        uint8_t** it  = *reinterpret_cast<uint8_t***>(E + E_DrawBegin);
        uint8_t** end = *reinterpret_cast<uint8_t***>(E + E_DrawEnd);
        if (!it || end < it || end - it > max) return it ? -1 : 0;
        for (; it < end; ++it) out[n++] = *it;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

int ClearList(uint8_t* E) {
    __try {
        uint8_t** b = *reinterpret_cast<uint8_t***>(E + E_DrawBegin);
        uint8_t** e = *reinterpret_cast<uint8_t***>(E + E_DrawEnd);
        if (!b || e <= b) return 0;
        *reinterpret_cast<uint8_t***>(E + E_DrawEnd) = b;
        return static_cast<int>(e - b);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The game's builder, from the state of now. `measure`: compared with what was there (the receiver's last frame's list):
// the pointers in order; the same set in another order, or another set (+ added / - lost).
bool Rebuild(uint8_t* E, bool measure) {
    if (!g_fnOk || !E) { ++g_n.notBuilt; return false; }
    const int nb = measure ? CopyList(E, g_before, kMaxList) : -1;
    reinterpret_cast<PFN_Build>(kAddrBuildDrawList)(E, nullptr);
    ++g_n.rebuilt;
    if (nb < 0) return true;
    const int na = CopyList(E, g_sortB, kMaxList);
    if (na < 0) return true;
    if (na == nb && std::memcmp(g_before, g_sortB, sizeof(uint8_t*) * static_cast<size_t>(na)) == 0) return true;
    // another list: the same elements in another order, or other elements
    ++g_n.stale;
    std::memcpy(g_sortA, g_before, sizeof(uint8_t*) * static_cast<size_t>(nb));
    std::sort(g_sortA, g_sortA + nb);
    std::sort(g_sortB, g_sortB + na);
    int lost = 0, added = 0;
    for (int i = 0, j = 0; i < nb || j < na;) {
        if (j >= na || (i < nb && g_sortA[i] < g_sortB[j])) { ++lost; ++i; }
        else if (i >= nb || g_sortB[j] < g_sortA[i]) { ++added; ++j; }
        else { ++i; ++j; }
    }
    if (lost || added) { ++g_n.staleMembers; g_n.staleLost += static_cast<uint32_t>(lost); }
    else ++g_n.staleOrder;
    Line("%u drawlist the receiver's list differed: %d -> %d elements, %s (+%d -%d)", PhaseTick(), nb, na,
         (lost || added) ? "other elements" : "the same elements in another order", added, lost);
    NoteLimited(g_logNotes, 10, "the draw list at the command phase of level tick %u was not the true one: %d -> %d elements (+%d -%d) - "
                "built again.", Cmd::LevelTick(), nb, na, added, lost);
    return true;
}

// ---- faults and the poke (test) -----------------------------------------------------------------------------------
int ZeroPartyFlags() {
    int n = 0;
    const int count = Cmd::TeamSize();
    __try {
        for (int i = 0; i < count; ++i) {
            auto* el = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(Cmd::TeamHero(i)));
            if (!el) continue;
            if (el[EL_Move] || el[EL_MovePath]) ++n;
            el[EL_Move] = 0;
            el[EL_MovePath] = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// hero 1 of the party: a pending move as the game sets one (0x00496DCA: +0x70 = 1, +0x74 = the new position)
bool PokeMove(uint32_t* id, float* to) {
    __try {
        auto* el = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(Cmd::TeamHero(0)));
        if (!el) return false;
        const uint8_t* S = *reinterpret_cast<uint8_t* const*>(el + EL_Sprite);
        if (!S) return false;
        std::memcpy(to, S + 4 + P_World, 12);
        to[0] += kPokeDx;
        std::memcpy(el + EL_MoveTo, to, 12);
        el[EL_Move] = 1;
        *id = *reinterpret_cast<const uint32_t*>(el + 0x0C);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// ---- the session ------------------------------------------------------------------------------------------------
void Settings(char* out, size_t size) {
    char faults[48];
    FaultText(g_faults, faults, sizeof(faults));
    std::snprintf(out, size, "drawlist=%s guard=%s volatile=%s arrows=%s hudmask=%s fault=%s poke=%d", g_fixDrawList ? "on" : "off",
                  g_fixGuard ? "on" : "off", Det::VolatileOn() ? "on" : "off", Det::ArrowsOn() ? "on" : "off", HudMaskOn() ? "on" : "off", faults,
                  static_cast<int>(g_poke));
}

void StartSession(uint8_t* game) {
    g_tick0 = Cmd::LevelTick();
    g_sessGame = game;
    g_sess = S_ON;
    g_n0 = g_n;
    g_v0 = Det::Volatile();
    g_lines = 0;
    g_dropped = 0;
    char path[MAX_PATH], set[160];
    std::snprintf(path, sizeof(path), "%scoop_%s_%s_view.txt", g_dir, g_name, g_tag);
    g_file = std::fopen(path, "w");
    Settings(set, sizeof(set));
    Line("# coop_view (WP-11b) session '%s' tag %s from level tick %u: %s; the builder 0x004D1D00 %s", g_name, g_tag, g_tick0, set,
         g_fnOk ? "as expected" : "NOT the expected bytes (no rebuild)");
    Line("# lines: <session tick> drawlist | guard | volatile | fault | poke | dialog ...");
    Logger::Info("Coop: view - session '%s' tag %s from level tick %u: %s -> %s.", g_name, g_tag, g_tick0, set, g_file ? path : "(no file)");
}

void EndSession(const char* why) {
    if (g_sess != S_ON) { g_sess = S_OFF; return; }
    const Counters& a = g_n0;
    const Counters& b = g_n;
    const Det::VolatileStats& v0 = g_v0;
    const Det::VolatileStats& v = Det::Volatile();
    char summary[1200];
    std::snprintf(summary, sizeof(summary),
                  "phases=%u rebuilt=%u stale=%u (other elements %u, lost %u; order only %u) guard=%u phases/%u sprites "
                  "faults drawlist=%u flags=%u cutframe=%u (%u sprites) pokes=%u dialogRebuilds=%u notBuilt=%u | volatile: snapshots=%u "
                  "restores=%u noSnapshot=%u put-back 70=%u 71=%u 92=%u A0=%u A4=%u frameZeroed=%u missing=%u dialogs=%u/%u | arrows: "
                  "put-back=%u stopped=%u early=%u",
                  b.phases - a.phases, b.rebuilt - a.rebuilt, b.stale - a.stale, b.staleMembers - a.staleMembers, b.staleLost - a.staleLost,
                  b.staleOrder - a.staleOrder, b.guardPhases - a.guardPhases, b.guardSprites - a.guardSprites, b.faultDrawList - a.faultDrawList,
                  b.faultFlags - a.faultFlags, b.faultCut - a.faultCut, b.cutSprites - a.cutSprites, b.pokes - a.pokes,
                  b.dialogRebuilds - a.dialogRebuilds, b.notBuilt - a.notBuilt, v.snapshots - v0.snapshots, v.restores - v0.restores,
                  v.noSnapshot - v0.noSnapshot, v.changed70 - v0.changed70, v.changed71 - v0.changed71, v.changed92 - v0.changed92,
                  v.changedA0 - v0.changedA0, v.changedA4 - v0.changedA4, v.frameZeroed - v0.frameZeroed, v.missing - v0.missing,
                  v.dialogSaves - v0.dialogSaves, v.dialogRestores - v0.dialogRestores, v.changedArrow - v0.changedArrow,
                  v.frameArrows - v0.frameArrows, v.arrowEarly - v0.arrowEarly);
    EndLine("# end (%s) at session tick %u: %s (%u line(s) over the limit not written)", why, Cmd::LevelTick() - g_tick0, summary, g_dropped);
    if (g_file) { std::fclose(g_file); g_file = nullptr; }
    Logger::Info("Coop: view - session '%s' tag %s ends (%s): %s.", g_name, g_tag, why, summary);
    g_sess = S_OFF;
}

// ---- stages (game thread) ---------------------------------------------------------------------------------------
// 300 kDrawList: the receiver-only faults (test), MotionSmooth's overrides back, the draw list from the true positions
bool StageDrawList(Tick::Info& t) {
    if (g_sess == S_ON && t.game != g_sessGame) EndSession("the level ended");
    if (g_sess == S_ARMED && Cmd::LevelActive() && t.engine) StartSession(t.game);
    if (!t.engine || !Cmd::LevelActive()) return true;
    uint8_t* E = t.engine;
    ++g_n.phases;
    const uint32_t T = PhaseTick();
    const uint32_t f = g_faults;
    if (f) {
        ++g_n.faults;
        if ((f & F_CUTFRAME) && MotionSmooth::IsEnabled()) {
            MotionSmooth::Apply(0.5f);
            const int k = MotionSmooth::CoopPending();
            if (k > 0) { ++g_n.faultCut; g_n.cutSprites += static_cast<uint32_t>(k); Line("%u fault cutframe: %d sprites left at alpha 0.5", T, k); }
        }
        if (f & F_DRAWLIST) {
            const int k = ClearList(E);
            if (k > 0) { ++g_n.faultDrawList; Line("%u fault drawlist: %d elements taken out of the list", T, k); }
        }
        if (f & F_FLAGS) {
            const int k = ZeroPartyFlags();
            if (k > 0) { ++g_n.faultFlags; Line("%u fault flags: the move flags of %d hero(es) zeroed", T, k); }
        }
    }
    if (g_fixGuard) {
        const int k = MotionSmooth::CoopRestorePending();
        if (k > 0) {
            ++g_n.guardPhases;
            g_n.guardSprites += static_cast<uint32_t>(k);
            Line("%u guard: %d MotionSmooth override(s) put back before the command phase", T, k);
            NoteLimited(g_logNotes, 10, "MotionSmooth had %d override(s) not put back at the command phase of level tick %u - put back.", k,
                        Cmd::LevelTick());
        }
    }
    if (g_fixDrawList) Rebuild(E, true);
    return true;
}

// 450 (after coop_det's and coop_cmd's 400): what coop_det put back for this command phase
bool StageLog(Tick::Info& t) {
    if (g_sess != S_ON || !t.engine) return true;
    const Det::VolatileStats& v = Det::Volatile();
    if (v.lastFlags || v.lastZeroed || v.lastMissing) {
        Line("%u volatile: move flags put back %u, zeroed as a frame does %u, hover marks put back %u, entries gone %u", PhaseTick() - 1,
             v.lastFlags, v.lastZeroed, v.lastHover, v.lastMissing);
    }
    if (v.lastArrows || v.lastEarly) {
        Line("%u arrows: stopped as a frame does (true positions) %u, put back to flying (this machine's frame stopped them early) %u",
             PhaseTick() - 1, v.lastArrows, v.lastEarly);
    }
    return true;
}

// 690 "after" (before coop_det's snapshot at 700): the poke of the move-flag test
void StagePoke(Tick::Info& t) {
    if (g_sess != S_ON || g_poke < 0 || !t.engine || !Cmd::LevelActive()) return;
    const uint32_t T = RanTick();
    if (T != static_cast<uint32_t>(g_poke)) return;
    uint32_t id = 0;
    float to[3] = {};
    if (PokeMove(&id, to)) {
        ++g_n.pokes;
        Line("%u poke: hero id %u +0x70 = 1, +0x74 = %.2f,%.2f,%.2f (his position + %.0f px on x) - pending for the next tick", T, id, to[0],
             to[1], to[2], kPokeDx);
        Logger::Info("Coop: view - test poke after session tick %u: hero id %u gets a pending move to %.2f,%.2f,%.2f.", T, id, to[0], to[1], to[2]);
    }
}

// ---- player views (WP-31a; see coop_view.h) ------------------------------------------------------------------------
constexpr uintptr_t kAddrDelete = 0x0064158F;          // operator delete, cdecl(p): the list's nodes (0x0046EB30, 0x0044E8B0)
using PFN_Delete = void(__cdecl*)(void*);
// the selection list E+0x49F8 (docs\coop\WP-30a.md §6.2; 0x004DC190, 0x004C785D): +4 head, +8 count, +0xC cursor node,
// +0x10 "dirty" (the cursor recomputed from the head), +0x14 the cursor's index, +0x1C the last search's index
constexpr int L_Head = 0x49FC, L_Count = 0x4A00, L_Cursor = 0x4A04, L_Dirty = 0x4A08, L_CursorIndex = 0x4A0C, L_Found = 0x4A14;
constexpr int kPlayers = Cmd::kMaxPlayers, kOwnNobody = kPlayers, kOwners = kPlayers + 1, kMaxSel = 32, kUnion = 100;
struct Node { Node* next; Node* prev; uint32_t hero; };
struct Owner { int n; Node* node[kMaxSel]; uint32_t hero[kMaxSel]; };
struct FRange { uint16_t off, size; };
// F (docs\COOP_PLAN.md §3.2; the full hash's mask kEMask in coop_hash.cpp): without E+0x6C (coop_cmd's, LOCAL between the
// ticks), +0x6D..+0x70 (the scroll, LOCAL), +0xD8 and +0x4719 (the session camera block, coop_cam)
constexpr FRange kF[] = { {0x71, 4}, {0x78, 16}, {0x88, 12}, {0xC4, 12}, {0xD4, 4}, {0x4718, 1}, {0x471A, 14}, {0x4D85, 1}, {0x4D88, 16} };
constexpr int kFRangeBytes = 80;
// WP-31b: and the TYPE of the armed action's object [E+0x4724] (+0xB0, set by 0x004B2390): the engine makes that element
// once (0x004BF168) and the code-22 handler 0x004DCFD0 writes the type of the action it arms (0x004DD2E3..0x004DD356), the
// cursor 0x004CC100 type 1. The preview 0x004D9700 (hover 0x004DD410, cursor 0x004CC731) switches on it and reads what that
// type needs - with one object for everybody a remote player's arming left a type the local cursor mode does not expect
// (WP-31a: type 5 read a target element 0 at 0x004D9844). The rest of the object (its target list +0x138, the arc) is what
// the preview computes for drawing and starts anew every call (cleared at 0x004D9785..0x004D97D7); no action function reads
// the object (only the preview, the cursor, the drawing 0x004D12E1 / 0x004D7DD0, the save 0x004C4CB3 and 0x004DCFD0)
constexpr int E_ActionObj = 0x4724, AO_Type = 0xB0;
constexpr int kFBytes = kFRangeBytes + 4;
constexpr int kB471A = 4 + 16 + 12 + 12 + 4 + 1, kB4D85 = kB471A + 14;     // blob offsets of +0x471A and +0x4D85 (co views)
// canonical after a load: zero where the load derives it from the local pointer (the zone) or the drawing writes it
// (+0x4718 = 1, +0x471A = 0 every frame), and the frame / drag state the load does not carry; the rest is the file's
constexpr FRange kFZero[] = { {0x71, 4}, {0x78, 16}, {0x88, 12}, {0xC4, 12}, {0x4718, 1}, {0x471A, 1} };

uint8_t* g_pe = nullptr;              // the engine the views belong to (PlayersBegin .. PlayersEnd)
int      g_cur = kNone;               // the view in the engine
int      g_linked = -1;               // linked into the head: kUnion or a player's list (-1: not adopted)
int      g_fIn = -1;                  // whose F is in E: a player, kWorld, kLive (a working copy - never stored), -1 none
Owner    g_own[kOwners];
uint8_t  g_F[kPlayers + 1][kFBytes];  // the players' and (last) the world's
uint8_t  g_fStack[8][kFBytes];        // a dialog loop inside a phase: the phase's F aside (its frames draw)
int      g_fDepth = 0;
uint32_t g_shown[kOwners][kMaxSel];   // ViewsChanged: the ids last reported
int      g_shownN[kOwners] = {};
bool     g_shownValid = false;
struct PCounters { uint32_t enters, adoptions, resets, relinks, taken, conflicts, lost, badList, dialogF; };
PCounters g_pn{};

void CopyFOut(const uint8_t* E, uint8_t* dst) {
    int k = 0;
    for (const FRange& r : kF) { std::memcpy(dst + k, E + r.off, r.size); k += r.size; }
    const uint8_t* obj = *reinterpret_cast<uint8_t* const*>(E + E_ActionObj);
    uint32_t type = 0;
    if (obj) std::memcpy(&type, obj + AO_Type, 4);
    std::memcpy(dst + k, &type, 4);
}
void CopyFIn(uint8_t* E, const uint8_t* src) {
    int k = 0;
    for (const FRange& r : kF) { std::memcpy(E + r.off, src + k, r.size); k += r.size; }
    if (uint8_t* obj = *reinterpret_cast<uint8_t**>(E + E_ActionObj)) std::memcpy(obj + AO_Type, src + k, 4);
}
uint8_t* FStore(int view) {
    if (view == kWorld || view == kNobody) return g_F[kPlayers];   // nobody's view works with the world's F
    return (view >= 0 && view < kPlayers) ? g_F[view] : nullptr;
}
int LocalP() { const int p = Cmd::LocalPlayer(); return (p >= 0 && p < kPlayers) ? p : 0; }

// the engine's list: its nodes in order; -1 = not a list to trust (the count, the links)
int Walk(uint8_t* E, Node** out, int max) {
    Node* head = *reinterpret_cast<Node**>(E + L_Head);
    const uint32_t count = *reinterpret_cast<uint32_t*>(E + L_Count);
    if (!head || count > static_cast<uint32_t>(max)) return -1;
    int n = 0;
    for (Node* nd = head->next; nd != head; nd = nd->next) {
        if (!nd || n >= max) return -1;
        out[n++] = nd;
    }
    return n == static_cast<int>(count) ? n : -1;
}
void Link(uint8_t* E, Node* const* nodes, int n) {
    Node* head = *reinterpret_cast<Node**>(E + L_Head);
    Node* prev = head;
    for (int i = 0; i < n; ++i) { prev->next = nodes[i]; nodes[i]->prev = prev; prev = nodes[i]; }
    prev->next = head;
    head->prev = prev;
    *reinterpret_cast<uint32_t*>(E + L_Count) = static_cast<uint32_t>(n);
    *reinterpret_cast<Node**>(E + L_Cursor) = head->next;
    E[L_Dirty] = 1;
    *reinterpret_cast<int32_t*>(E + L_CursorIndex) = 0;
    *reinterpret_cast<int32_t*>(E + L_Found) = -1;
    ++g_pn.relinks;
}
void LinkLinked(uint8_t* E) {
    Node* nodes[kOwners * kMaxSel];
    int n = 0;
    if (g_linked == kUnion) {
        for (int o = 0; o < kOwners; ++o) for (int k = 0; k < g_own[o].n; ++k) nodes[n++] = g_own[o].node[k];
    } else if (g_linked >= 0 && g_linked < kOwners) {   // one owner's: a player's or nobody's
        for (int k = 0; k < g_own[g_linked].n; ++k) nodes[n++] = g_own[g_linked].node[k];
    } else {
        return;
    }
    Link(E, nodes, n > kMaxSel ? kMaxSel : n);
}
int Find(const Owner& w, uint32_t hero) {
    for (int k = 0; k < w.n; ++k) if (w.hero[k] == hero) return k;
    return -1;
}
void RemoveAt(Owner& w, int k) {
    for (int i = k; i + 1 < w.n; ++i) { w.node[i] = w.node[i + 1]; w.hero[i] = w.hero[i + 1]; }
    --w.n;
}
uint32_t IdOf(uint32_t hero) { uint32_t id = 0; return (hero && ReadMem(hero + 0x0C, &id, 4)) ? id : 0; }

// every hero the engine's list holds now is nobody's, every F the canonical one from E (a load, a level's first view)
void Adopt(uint8_t* E) {
    for (Owner& w : g_own) w.n = 0;
    Node* walked[kMaxSel];
    const int n = Walk(E, walked, kMaxSel);
    if (n < 0) {
        ++g_pn.badList;
        Logger::Error("Coop: view - the selection list E+0x49F8 is not one the player views can take (count %u) - left as it is.",
                      *reinterpret_cast<uint32_t*>(E + L_Count));
    }
    Owner& nb = g_own[kOwnNobody];
    for (int j = 0; j < n; ++j) { nb.node[nb.n] = walked[j]; nb.hero[nb.n] = walked[j]->hero; ++nb.n; }
    uint8_t canon[kFBytes];
    CopyFOut(E, canon);
    int k = 0;
    for (const FRange& r : kF) {
        for (const FRange& z : kFZero) if (z.off == r.off) std::memset(canon + k, 0, z.size);
        k += r.size;
    }
    for (auto& f : g_F) std::memcpy(f, canon, kFBytes);
    g_linked = kUnion;
    g_cur = kNone;
    g_fIn = -1;
    g_fDepth = 0;
    ++g_pn.adoptions;
}

// the engine's list read back into its owner(s)
void Capture(uint8_t* E) {
    Node* walked[kMaxSel];
    const int n = Walk(E, walked, kMaxSel);
    if (n < 0) {
        if (++g_pn.badList <= 5) Logger::Error("Coop: view - the selection list E+0x49F8 cannot be read back (count %u) - the views keep what they had.",
                                               *reinterpret_cast<uint32_t*>(E + L_Count));
        return;
    }
    if (g_linked == kUnion) {
        // the union after a phase of the world: every owner keeps the heroes still in it (by hero - the game may have made
        // a new node), the logic's additions are nobody's
        bool used[kMaxSel] = {};
        for (int o = 0; o < kOwners; ++o) {
            Owner& w = g_own[o];
            int m = 0;
            for (int k = 0; k < w.n; ++k) {
                for (int j = 0; j < n; ++j) {
                    if (used[j] || walked[j]->hero != w.hero[k]) continue;
                    used[j] = true;
                    w.node[m] = walked[j];
                    w.hero[m] = w.hero[k];
                    ++m;
                    break;
                }
            }
            g_pn.lost += static_cast<uint32_t>(w.n - m);
            w.n = m;
        }
        Owner& nb = g_own[kOwnNobody];
        for (int j = 0; j < n; ++j) {
            if (used[j] || nb.n >= kMaxSel) continue;
            nb.node[nb.n] = walked[j];
            nb.hero[nb.n] = walked[j]->hero;
            ++nb.n;
        }
        return;
    }
    if (g_linked < 0 || g_linked >= kOwners) return;
    // one owner's view (a player's, or nobody's): his selection is what the engine holds now
    const int p = g_linked;
    Owner& w = g_own[p];
    w.n = 0;
    bool relink = false;
    for (int j = 0; j < n; ++j) {
        const uint32_t h = walked[j]->hero;
        int other = -1, at = -1;
        for (int o = 0; o < kOwners && other < 0; ++o) {
            if (o == p) continue;
            const int k = Find(g_own[o], h);
            if (k >= 0) { other = o; at = k; }
        }
        if (other == kOwnNobody) {
            // a player took a free hero: nobody's (parked) node goes
            reinterpret_cast<PFN_Delete>(kAddrDelete)(g_own[kOwnNobody].node[at]);
            RemoveAt(g_own[kOwnNobody], at);
            ++g_pn.taken;
        } else if (other >= 0) {
            // held by a player: stays his - this owner's new node goes (coop_lock's filter should have refused him)
            ++g_pn.conflicts;
            if (g_pn.conflicts <= 20) Logger::Warn("Coop: view - %s%d selected hero id %u, which player %d holds - he stays player %d's "
                                                  "(a path past the lock filter).", p == kOwnNobody ? "the logic (nobody's view) " : "player ",
                                                  p == kOwnNobody ? -1 : p, IdOf(h), other, other);
            reinterpret_cast<PFN_Delete>(kAddrDelete)(walked[j]);
            relink = true;
            continue;
        }
        if (w.n < kMaxSel) { w.node[w.n] = walked[j]; w.hero[w.n] = h; ++w.n; }
    }
    if (relink) Link(E, w.node, w.n);
}

// a dialog loop inside a phase: its frames draw (+0x4718, +0x471A, the zone ...) - the phase's F aside and back after it
void DialogF(bool entering) {
    uint8_t* E = Engine();
    if (!E || E != g_pe || g_linked < 0) return;
    if (entering) {
        if (g_fDepth < 8) CopyFOut(E, g_fStack[g_fDepth]);
        ++g_fDepth;
        ++g_pn.dialogF;
        return;
    }
    if (g_fDepth <= 0) return;
    --g_fDepth;
    if (g_fDepth < 8) CopyFIn(E, g_fStack[g_fDepth]);
}

// a dialog loop inside a phase is over: its frames rebuilt the list from the state in the middle of the phase - built
// again from that same state on every machine (also where the dialog drew no frame)
void OnDialogLoop(bool entering, Ctx phase) {
    if (phase != Ctx::Live) DialogF(entering);
    if (entering || phase == Ctx::Live || !g_fixDrawList) return;
    uint8_t* E = Engine();
    if (!E || !Cmd::LevelActive()) return;
    if (Rebuild(E, false)) {
        ++g_n.dialogRebuilds;
        if (g_sess == S_ON) Line("%u dialog: the draw list built again after a dialog loop inside the %s phase", PhaseTick(),
                                 phase == Ctx::Tick ? "tick" : (phase == Ctx::Command ? "command" : "load"));
    }
}

void OnPass(void*) {
    if (g_endReq) {
        EndSession("co stop");
        InterlockedExchange(&g_endReq, 0);
        InterlockedExchange(&g_endDone, 1);
    }
}

// ---- verbs (harness thread) -------------------------------------------------------------------------------------
bool ValidName(const char* s) {
    if (!s[0] || std::strlen(s) > 24) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_')) return false;
    }
    return true;
}

void EndFromHarness(const char* why) {
    if (g_sess != S_ON) { g_sess = S_OFF; return; }
    InterlockedExchange(&g_endDone, 0);
    InterlockedExchange(&g_endReq, 1);
    for (int i = 0; i < 150 && !g_endDone; ++i) Sleep(10);      // the game's thread writes the file at its next pass
    if (!g_endDone) { InterlockedExchange(&g_endReq, 0); EndSession(why); }
}

void ObserveArm(bool play, const char* args) {
    char name[64] = {}, a2[64] = {}, a3[64] = {};
    std::sscanf(args, "%63s %63s %63s", name, a2, a3);
    char tag[64] = {};
    for (const char* a : { a2, a3 }) {
        if (!a[0] || !std::strcmp(a, "cam=rec") || !std::strcmp(a, "cam=local")) continue;
        if (!tag[0]) std::snprintf(tag, sizeof(tag), "%s", a);
    }
    if (!tag[0]) std::snprintf(tag, sizeof(tag), "play");
    if (!ValidName(name) || (play && (!ValidName(tag) || !std::strcmp(tag, "rec")))) return;   // coop_test refuses it
    EndFromHarness("a new session was armed");
    std::snprintf(g_name, sizeof(g_name), "%s", name);
    std::snprintf(g_tag, sizeof(g_tag), "%s", play ? tag : "rec");
    g_sess = S_ARMED;
}

bool OnOff(const char* v, bool* out) {
    if (!std::strcmp(v, "on") || !std::strcmp(v, "1")) { *out = true; return true; }
    if (!std::strcmp(v, "off") || !std::strcmp(v, "0")) { *out = false; return true; }
    return false;
}

bool ParseFaults(const char* v, uint32_t* out) {
    uint32_t f = 0;
    char list[64];
    std::snprintf(list, sizeof(list), "%s", v);
    char* save = nullptr;
    for (char* c = strtok_s(list, ",+", &save); c; c = strtok_s(nullptr, ",+", &save)) {
        if (!std::strcmp(c, "none")) continue;
        if (!std::strcmp(c, "drawlist")) f |= F_DRAWLIST;
        else if (!std::strcmp(c, "flags")) f |= F_FLAGS;
        else if (!std::strcmp(c, "cutframe")) f |= F_CUTFRAME;
        else return false;
    }
    *out = f;
    return true;
}

// one setting "key value" (verbs) - false = not understood
bool Set(const char* key, const char* value) {
    bool b = false;
    if (!std::strcmp(key, "fix")) {
        if (!OnOff(value, &b)) return false;
        g_fixDrawList = b; g_fixGuard = b; Det::SetVolatileOn(b); Det::SetArrowsOn(b); SetHudMaskOn(b);
        return true;
    }
    if (!std::strcmp(key, "drawlist")) { if (!OnOff(value, &b)) return false; g_fixDrawList = b; return true; }
    if (!std::strcmp(key, "guard"))    { if (!OnOff(value, &b)) return false; g_fixGuard = b; return true; }
    if (!std::strcmp(key, "volatile")) { if (!OnOff(value, &b)) return false; Det::SetVolatileOn(b); return true; }
    if (!std::strcmp(key, "arrows"))   { if (!OnOff(value, &b)) return false; Det::SetArrowsOn(b); return true; }
    if (!std::strcmp(key, "hudmask"))  { if (!OnOff(value, &b)) return false; SetHudMaskOn(b); return true; }
    if (!std::strcmp(key, "fault")) {
        uint32_t f = 0;
        if (!ParseFaults(value, &f)) return false;
        g_faults = f;
        return true;
    }
    if (!std::strcmp(key, "poke")) {
        if (!std::strcmp(value, "off")) { g_poke = -1; return true; }
        char* end = nullptr;
        const long t = std::strtol(value, &end, 10);
        if (end == value || t < 0 || t > 1000000) return false;
        g_poke = static_cast<int32_t>(t);
        return true;
    }
    return false;
}

// SHERWOODFIX_COOP_VIEW="key=value key=value ..."
void ApplyTokens(const char* s) {
    char list[256];
    std::snprintf(list, sizeof(list), "%s", s);
    char* save = nullptr;
    for (char* c = strtok_s(list, " ;", &save); c; c = strtok_s(nullptr, " ;", &save)) {
        char* eq = std::strchr(c, '=');
        if (!eq) { Logger::Warn("Coop: view - SHERWOODFIX_COOP_VIEW: '%s' ignored (key=value).", c); continue; }
        *eq = 0;
        if (!Set(c, eq + 1)) Logger::Warn("Coop: view - SHERWOODFIX_COOP_VIEW: '%s=%s' not understood.", c, eq + 1);
    }
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "rec") || !std::strcmp(verb, "play")) {
        ObserveArm(verb[0] == 'p', args);
        return false;
    }
    if (!std::strcmp(verb, "stop")) {
        EndFromHarness("co stop (written by the harness's thread)");
        return false;
    }
    if (!std::strcmp(verb, "viewhelp")) {
        std::snprintf(out, size, "ok co view | co view fix|drawlist|guard|volatile|arrows|hudmask on|off | co view fault none|drawlist|flags|cutframe[,..] | "
                                 "co view poke T|off ; test sessions: coop_<s>_<tag>_view.txt");
        return true;
    }
    if (!std::strcmp(verb, "views")) { DescribePlayers(out, size); return true; }
    if (std::strcmp(verb, "view")) return false;
    char key[16] = {}, value[64] = {};
    const int got = std::sscanf(args, "%15s %63s", key, value);
    if (got < 1) { Describe(out, size); return true; }
    if (got < 2 || !Set(key, value)) { std::snprintf(out, size, "err usage: co viewhelp"); return true; }
    char set[160];
    Settings(set, sizeof(set));
    std::snprintf(out, size, "ok view %s", set);
    return true;
}
} // namespace

// ---- public -----------------------------------------------------------------------------------------------------
bool RebuildDrawList(const char* why) {
    if (!OnMainThread() || !Cmd::LevelActive()) return false;
    const bool ok = Rebuild(Engine(), false);
    if (ok && g_sess == S_ON) Line("%u drawlist built again: %s", PhaseTick(), why ? why : "-");
    return ok;
}

void Describe(char* out, size_t size) {
    char set[160];
    Settings(set, sizeof(set));
    const char* sess[] = { "off", "armed", "on" };
    std::snprintf(out, size, "ok view builder=%s %s session=%s '%s' %s phases=%u rebuilt=%u stale=%u(members %u lost %u order %u) guard=%u/%u "
                             "faults=%u(drawlist %u flags %u cutframe %u/%u) pokes=%u dialogRebuilds=%u notBuilt=%u motionSmooth=%s",
                  g_fnOk ? "ok" : "NOT-RECOGNISED", set, sess[g_sess >= 0 && g_sess <= 2 ? g_sess : 0], g_name[0] ? g_name : "-",
                  g_tag[0] ? g_tag : "-", g_n.phases, g_n.rebuilt, g_n.stale, g_n.staleMembers, g_n.staleLost, g_n.staleOrder, g_n.guardPhases,
                  g_n.guardSprites, g_n.faults, g_n.faultDrawList, g_n.faultFlags, g_n.faultCut, g_n.cutSprites, g_n.pokes, g_n.dialogRebuilds,
                  g_n.notBuilt, MotionSmooth::IsEnabled() ? "on" : "off");
    uint32_t hf = 0, hm = 0, hx = 0;
    HudMaskCounters(hf, hm, hx);
    const size_t used = std::strlen(out);
    if (used < size) std::snprintf(out + used, size - used, " hudmask=%s(frames%u buttons%u faults%u)", HudMaskOn() ? "on" : "off", hf, hm, hx);
}

// ---- player views (WP-31a) ------------------------------------------------------------------------------------------
void PlayersBegin(uint8_t* engine) {
    g_pe = engine;
    for (Owner& w : g_own) w.n = 0;
    g_linked = -1;
    g_cur = kNone;
    g_fIn = -1;
    g_fDepth = 0;
    g_shownValid = false;
}

void PlayersEnd(uint8_t* engine) {
    if (engine && engine == g_pe && g_linked >= 0 && OnMainThread()) {
        Enter(engine, kWorld);          // every node linked: the engine's destructor frees them all
        Logger::Info("Coop: view - the level ends: the union of the player views back in the engine's list (%u view changes, %u relinks, "
                     "%u heroes taken from nobody, %u lock conflicts, %u lost by the logic).", g_pn.enters, g_pn.relinks, g_pn.taken,
                     g_pn.conflicts, g_pn.lost);
    }
    g_pe = nullptr;
    g_linked = -1;
    g_cur = kNone;
    g_fIn = -1;
}

void PlayersReset(uint8_t* engine, const char* why) {
    if (!engine || engine != g_pe || !OnMainThread()) return;
    Adopt(engine);
    CopyFIn(engine, g_F[kPlayers]);    // the canonical F in the engine at once (the world's view is the one in)
    g_cur = kWorld;
    g_fIn = kWorld;
    ++g_pn.resets;
    if (g_pn.resets <= 40) Logger::Info("Coop: view - %s: the player views anew - %d selected hero(es) nobody's, every F the file's (canonical).",
                                        why ? why : "a load", g_own[kOwnNobody].n);
}

int Current() { return g_cur; }

void Enter(uint8_t* engine, int view) {
    if (!engine || engine != g_pe || !OnMainThread()) return;
    if (view != kWorld && view != kLive && view != kNobody && (view < 0 || view >= kPlayers)) return;
    if (g_linked < 0) Adopt(engine);
    if (view == g_cur) return;
    if (uint8_t* store = FStore(g_fIn)) CopyFOut(engine, store);      // the live working copy is never taken back
    Capture(engine);
    const int sel = view == kWorld ? kUnion : (view == kLive ? LocalP() : (view == kNobody ? kOwnNobody : view));
    g_linked = sel;
    LinkLinked(engine);
    const int fv = view == kLive ? LocalP() : view;
    if (const uint8_t* store = FStore(fv)) CopyFIn(engine, store);
    g_fIn = view;
    g_cur = view;
    ++g_pn.enters;
}

// ---- 1.4.4: another player's armed action on the HUD (docs\coop\NET2.md) ------------------------------------------
// An armed action CHECKS its button on the hero's panel ([pc+0x4EC], buttons +0x344 / +0x42C / +0x514, vtable 0x0067A3D0;
// 0x005169F0 SetChecked: +0xCC = 1, the look +0x7C 6 -> 9, 5 -> 8 - the green marks) - in the command phase, on every
// machine: RHGame's handlers run for every player's commands (WP-31b §4 item 2, the panel is the simulation's). So the
// other player saw the marks of an action they had not armed (the report of 2026-12-17). For the DRAWING only: the checked
// buttons of the heroes another player holds look unchecked (the game's own SetChecked(false)) and get every byte back
// right after the frame - nothing of it is left for the tick.
namespace {
constexpr uintptr_t kAddrSetChecked = 0x005169F0;   // thiscall(button, bool on), ret 4
const uint8_t kSetCheckedCode[] = {
    0x8A, 0x44, 0x24, 0x04, 0x3C, 0x01, 0x75, 0x30, 0x8A, 0x81, 0xCC, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x75, 0x5A, 0x8B, 0x41,
    0x7C, 0xC6, 0x81, 0xCC, 0x00, 0x00, 0x00, 0x01, 0x83, 0xF8, 0x05, 0x75, 0x07, 0xC7, 0x41, 0x7C, 0x08, 0x00, 0x00, 0x00,
    0x83, 0x79, 0x7C, 0x06, 0x75, 0x3E, 0xC7, 0x41, 0x7C, 0x09, 0x00, 0x00, 0x00, 0xC2, 0x04, 0x00, 0x33, 0xD2, 0x3A, 0xC2,
    0x75, 0x2E, 0x80, 0xB9, 0xCC, 0x00, 0x00, 0x00, 0x01, 0x75, 0x25, 0x8B, 0x41, 0x7C, 0x88, 0x91, 0xCC, 0x00, 0x00, 0x00,
    0x83, 0xF8, 0x08, 0x89, 0x51, 0x4C, 0x75, 0x07, 0xC7, 0x41, 0x7C, 0x05, 0x00, 0x00, 0x00, 0x83, 0x79, 0x7C, 0x09, 0x75,
    0x07, 0xC7, 0x41, 0x7C, 0x06, 0x00, 0x00, 0x00, 0xC2, 0x04, 0x00 };
using PFN_SetChecked = uint8_t(__fastcall*)(void* button, void* edx, uint8_t on);
constexpr uintptr_t kButtonVtable = 0x0067A3D0;
constexpr int PC_Panel = 0x4EC, BTN_Checked = 0xCC, kButtonBytes = 0xE8, kHudMaxSaved = 24;
constexpr int kPanelButtons[3] = { 0x344, 0x42C, 0x514 };
constexpr int E_Party = 0x493C;                     // the party: begin +0x493C, end +0x4940 (coop_test ReadHero)
struct HudSave { uint8_t* button; uint8_t bytes[kButtonBytes]; };
HudSave g_hudSave[kHudMaxSaved];
int      g_hudSaveN = 0;
int      g_hudDepth = 0;
bool     g_hudOk = false;                           // the function's bytes checked (Install)
volatile bool g_hudOn = true;                       // co view hudmask on|off (test)
struct HudCounters { uint32_t frames, masked, faults; };
HudCounters g_hudN{};

// the party's heroes now (game thread, guarded); -1 on a fault
int PartyNow(uint8_t* E, uint8_t** out, int max) {
    int n = 0;
    __try {
        uint8_t** it  = *reinterpret_cast<uint8_t***>(E + E_Party);
        uint8_t** end = *reinterpret_cast<uint8_t***>(E + E_Party + 4);
        if (!it || end < it || end - it > 16) return 0;
        for (; it < end && n < max; ++it) if (*it) out[n++] = *it;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// the checked buttons of one hero's panel saved and unchecked; false on a fault
bool MaskPanel(uint8_t* pc) {
    __try {
        uint8_t* panel = *reinterpret_cast<uint8_t**>(pc + PC_Panel);
        if (!panel) return true;
        for (int off : kPanelButtons) {
            uint8_t* b = panel + off;
            if (*reinterpret_cast<const uintptr_t*>(b) != kButtonVtable || b[BTN_Checked] != 1) continue;
            if (g_hudSaveN >= kHudMaxSaved) return true;
            HudSave& s = g_hudSave[g_hudSaveN++];
            s.button = b;
            std::memcpy(s.bytes, b, kButtonBytes);
            reinterpret_cast<PFN_SetChecked>(kAddrSetChecked)(b, nullptr, 0);
            ++g_hudN.masked;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool UnmaskAll() {
    __try {
        for (int i = g_hudSaveN - 1; i >= 0; --i) std::memcpy(g_hudSave[i].button, g_hudSave[i].bytes, kButtonBytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hudSaveN = 0;
        return false;
    }
    g_hudSaveN = 0;
    return true;
}
} // namespace

void SetHudMaskOn(bool on) { g_hudOn = on; }
bool HudMaskOn() { return g_hudOn && g_hudOk; }
void HudMaskCounters(uint32_t& frames, uint32_t& masked, uint32_t& faults) { frames = g_hudN.frames; masked = g_hudN.masked; faults = g_hudN.faults; }

int HolderOf(uint8_t* engine, uint32_t hero) {
    if (!engine || engine != g_pe || g_linked < 0 || !hero) return -1;
    Node* walked[kMaxSel];
    const int n = Walk(engine, walked, kMaxSel);
    bool inEngine = false;
    for (int j = 0; j < n; ++j) if (walked[j]->hero == hero) inEngine = true;
    if (g_linked != kUnion) {
        // one owner's list is in (a player's, or nobody's): his selection is the engine's (perhaps not captured yet)
        if (inEngine) return g_linked == kOwnNobody ? -1 : g_linked;
        for (int o = 0; o < kPlayers; ++o) if (o != g_linked && Find(g_own[o], hero) >= 0) return o;
        return -1;
    }
    if (!inEngine) return -1;          // the union does not hold him (any more)
    for (int o = 0; o < kPlayers; ++o) if (Find(g_own[o], hero) >= 0) return o;
    return -1;
}

// 1.4.4: around a frame of the game (timing.cpp RenderFrame, through Coop::OnRenderFrame) - see MaskPanel
void HudMask(bool begin) {
    if (begin) {
        if (g_hudDepth++ > 0) return;              // a frame inside a frame: the outer one's mask stays
        g_hudSaveN = 0;
        if (!g_hudOk || !g_hudOn || !g_pe || g_linked < 0) return;
        uint8_t* E = *reinterpret_cast<uint8_t* const volatile*>(0x006C0FA8);
        if (E != g_pe) return;
        uint8_t* party[16];
        const int n = PartyNow(E, party, 16);
        if (n <= 0) return;
        const int me = LocalP();
        ++g_hudN.frames;
        for (int i = 0; i < n; ++i) {
            const int holder = HolderOf(E, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(party[i])));
            if (holder < 0 || holder == me) continue;
            if (!MaskPanel(party[i])) { ++g_hudN.faults; break; }
        }
        return;
    }
    if (g_hudDepth == 0 || --g_hudDepth > 0) return;
    if (g_hudSaveN > 0 && !UnmaskAll()) ++g_hudN.faults;
}

int Held(int player, uint32_t* heroes, int max) {
    if (player < 0 || player >= kOwners || !heroes) return 0;
    const Owner& w = g_own[player];
    int n = 0;
    for (int k = 0; k < w.n && n < max; ++k) heroes[n++] = w.hero[k];
    return n;
}

int Reassign(uint8_t* engine, OwnerFn owner, const void* ctx) {
    if (!engine || engine != g_pe || !owner || !OnMainThread()) return -1;
    const int prev = g_cur;
    Enter(engine, kWorld);                     // the view in captured, the union linked
    if (g_linked != kUnion) return -1;
    Node* walked[kMaxSel];
    const int n = Walk(engine, walked, kMaxSel);
    if (n < 0) {
        ++g_pn.badList;
        return -1;
    }
    int to[kMaxSel];
    for (int j = 0; j < n; ++j) {              // every answer first: the callback may ask HolderOf (the table as it was)
        const int o = owner(walked[j]->hero, ctx);
        to[j] = (o >= 0 && o < kPlayers) ? o : kOwnNobody;
    }
    for (Owner& w : g_own) w.n = 0;
    for (int j = 0; j < n; ++j) {
        Owner& w = g_own[to[j]];
        if (w.n < kMaxSel) { w.node[w.n] = walked[j]; w.hero[w.n] = walked[j]->hero; ++w.n; }
    }
    LinkLinked(engine);                        // the union in the owners' order (players 0..3, nobody's)
    if (prev != kNone && prev != kWorld) Enter(engine, prev);
    return n;
}

void Reconcile(uint8_t* engine) {
    if (!engine || engine != g_pe || g_linked < 0 || !OnMainThread()) return;
    Capture(engine);
}

Scope::Scope(uint8_t* engine, int view) : e_(engine), prev_(kNone) {
    if (!e_ || e_ != g_pe || !OnMainThread()) { e_ = nullptr; return; }
    prev_ = g_cur;
    Enter(e_, view);
}

Scope::~Scope() {
    if (!e_ || e_ != g_pe) return;     // the level ended meanwhile
    Enter(e_, prev_ == kNone ? kLive : prev_);
}

unsigned FrameEffect(uint8_t* engine, bool (*fighting)(uint8_t* engine)) {
    if (!engine || engine != g_pe || g_linked < 0 || !fighting || !OnMainThread()) return 0;
    // the blob offsets of +0x72 and +0x73 (kF[0] = +0x71..+0x74)
    constexpr int b72 = 1, b73 = 2;
    float threshold = 0.0f;
    std::memcpy(&threshold, reinterpret_cast<const void*>(0x006775C4), 4);   // the game's constant (.rdata), read where it is
    unsigned changed = 0;
    for (int p = 0; p < kPlayers; ++p) {
        const uint8_t* f = g_F[p];
        if (!f[b72] && !f[b73]) continue;            // the drawing calls 0x004D0400 only then (0x004C93F5 .. 0x004C9407)
        Scope view(engine, p);
        uint8_t* E = engine;
        if (fighting(E)) {
            E[0x72] = 0;
            E[0x73] = 0;
            changed |= 1u << p;
        } else if (!E[0x74]) {
            // 0x005FC110: the difference of the two points as floats; 0x005FC6D0(.., 1.0): x*x + y*y (x87, 53 bits - the
            // products of floats are exact in a double, the sum rounded once: the same in SSE2 doubles)
            float a[2], b[2];
            std::memcpy(a, E + 0x78, 8);
            std::memcpy(b, E + 0x80, 8);
            const float dx = a[0] - b[0], dy = a[1] - b[1];
            const double len2 = static_cast<double>(dx) * dx + static_cast<double>(dy) * dy;
            if (len2 > static_cast<double>(threshold)) { E[0x74] = 1; changed |= 1u << p; }
        }
    }
    return changed;
}

bool ViewsChanged(char* out, size_t size) {
    if (!g_pe || g_linked < 0) return false;
    uint32_t ids[kOwners][kMaxSel];
    int n[kOwners];
    bool changed = !g_shownValid;
    for (int o = 0; o < kOwners; ++o) {
        n[o] = g_own[o].n;
        for (int k = 0; k < n[o]; ++k) ids[o][k] = IdOf(g_own[o].hero[k]);
        if (n[o] != g_shownN[o] || std::memcmp(ids[o], g_shown[o], sizeof(uint32_t) * static_cast<size_t>(n[o])) != 0) changed = true;
    }
    if (!changed) return false;
    size_t pos = 0;
    out[0] = 0;
    for (int o = 0; o < kOwners; ++o) {
        pos += static_cast<size_t>(std::snprintf(out + pos, size > pos ? size - pos : 0, "%s%s=", o ? " " : "", o == kOwnNobody ? "none" : (o == 0 ? "p0" : (o == 1 ? "p1" : (o == 2 ? "p2" : "p3")))));
        for (int k = 0; k < n[o]; ++k) pos += static_cast<size_t>(std::snprintf(out + pos, size > pos ? size - pos : 0, "%s%u", k ? "," : "", ids[o][k]));
        if (!n[o]) pos += static_cast<size_t>(std::snprintf(out + pos, size > pos ? size - pos : 0, "-"));
        g_shownN[o] = n[o];
        std::memcpy(g_shown[o], ids[o], sizeof(uint32_t) * static_cast<size_t>(n[o]));
        if (pos >= size) break;
    }
    g_shownValid = true;
    return true;
}

// test (co views, 1.4.4): the engine's own armed action now - +0x471A, the action object's type, +0x4D85 (harness thread, guarded)
bool ReadEngineAct(const uint8_t* E, uint8_t& a, uint32_t& type, uint8_t& b) {
    __try {
        a = E[0x471A];
        b = E[0x4D85];
        const uint8_t* obj = *reinterpret_cast<uint8_t* const*>(E + E_ActionObj);
        type = obj ? *reinterpret_cast<const uint32_t*>(obj + AO_Type) : 0xFFFFFFFFu;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void DescribePlayers(char* out, size_t size) {
    // the harness's thread: the owners as last captured (element ids read guarded)
    size_t pos = static_cast<size_t>(std::snprintf(out, size, "ok views engine=%08X cur=%d linked=%d fIn=%d",
                                                   static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_pe)), g_cur, g_linked, g_fIn));
    for (int o = 0; o < kOwners && pos < size; ++o) {
        pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " %s=", o == kOwnNobody ? "none" : (o == 0 ? "p0" : (o == 1 ? "p1" : (o == 2 ? "p2" : "p3")))));
        const int n = g_own[o].n;
        for (int k = 0; k < n && k < kMaxSel && pos < size; ++k) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "%s%u", k ? "," : "", IdOf(g_own[o].hero[k])));
        if (!n && pos < size) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "-"));
    }
    if (pos < size) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " enters=%u relinks=%u adoptions=%u resets=%u taken=%u conflicts=%u lost=%u badList=%u dialogF=%u",
                                  g_pn.enters, g_pn.relinks, g_pn.adoptions, g_pn.resets, g_pn.taken, g_pn.conflicts, g_pn.lost, g_pn.badList, g_pn.dialogF));
    // WP-31b: each F's armed action - +0x471A (the preview's verdict), the object's type, +0x4D85 (a two-click action)
    for (int v = 0; v <= kPlayers && pos < size; ++v) {
        uint32_t type = 0;
        std::memcpy(&type, g_F[v] + kFRangeBytes, 4);
        pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "%s%s:%u/%u/%u", v ? "," : " act=", v == kPlayers ? "w" : (v == 0 ? "p0" : (v == 1 ? "p1" : (v == 2 ? "p2" : "p3"))),
                                                 g_F[v][kB471A], type, g_F[v][kB4D85]));
    }
    uint8_t a = 0, b = 0;
    uint32_t type = 0;
    const uint8_t* E = *reinterpret_cast<uint8_t* const volatile*>(0x006C0FA8);
    if (pos < size && E && ReadEngineAct(E, a, type, b)) {
        pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " eng=%u/%d/%u", a, static_cast<int>(type), b));
    }
}

bool Install() {
    if (g_installed) return true;
    g_fnOk = std::memcmp(reinterpret_cast<const void*>(kAddrBuildDrawList), kPrologDrawList, sizeof(kPrologDrawList)) == 0;
    if (!g_fnOk) Logger::Error("Coop: view - 0x004D1D00 (the draw list's builder) does not start with the expected bytes - the draw list is NOT built "
                               "again at the command phase.");
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::TestDir());     // WP-LAN-2: test outputs (tools\ only in test mode)
    // 1.4.4: another player's armed action on the HUD - only with the game's SetChecked as read
    g_hudOk = std::memcmp(reinterpret_cast<const void*>(kAddrSetChecked), kSetCheckedCode, sizeof(kSetCheckedCode)) == 0;
    if (!g_hudOk) Logger::Warn("Coop: view - 0x005169F0 (a HUD button's check) is not the expected code: another player's armed action stays "
                               "marked on that player's hero card.");
    char env[256] = {};
    if (TestHarness::Enabled()) {
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_VIEW", env, sizeof(env));
        if (n > 0 && n < sizeof(env)) ApplyTokens(env);
        else env[0] = 0;
    }
    Tick::AddStage(Tick::kDrawList, "view: MotionSmooth's overrides back, the draw list built again (0x004D1D00)", &StageDrawList, nullptr);
    Tick::AddStage(kStageLog, "view: the command phase's line (what coop_det put back)", &StageLog, nullptr);
    Tick::AddStage(kStagePoke, "view: test poke (a pending move)", nullptr, &StagePoke);
    Cmd::AddDialogObserver(&OnDialogLoop);
    Tick::AddPass(kPassPriority, "view: the session's file", &OnPass);
    AddCommands("coop_view", &Verbs);
    g_installed = true;
    char set[160];
    Settings(set, sizeof(set));
    Logger::Info("Coop: view - installed: the draw list built again at every command phase (0x004D1D00 %s), MotionSmooth's overrides put back "
                 "before it, the volatile fields by coop_det; %s%s%s.", g_fnOk ? "recognised" : "NOT recognised", set,
                 env[0] ? "; SHERWOODFIX_COOP_VIEW=" : "", env);
    return g_fnOk;
}

} // namespace Coop::View
#endif
