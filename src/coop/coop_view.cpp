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
    std::snprintf(out, size, "drawlist=%s guard=%s volatile=%s fault=%s poke=%d", g_fixDrawList ? "on" : "off", g_fixGuard ? "on" : "off",
                  Det::VolatileOn() ? "on" : "off", faults, static_cast<int>(g_poke));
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
    char summary[900];
    std::snprintf(summary, sizeof(summary),
                  "phases=%u rebuilt=%u stale=%u (other elements %u, lost %u; order only %u) guard=%u phases/%u sprites "
                  "faults drawlist=%u flags=%u cutframe=%u (%u sprites) pokes=%u dialogRebuilds=%u notBuilt=%u | volatile: snapshots=%u "
                  "restores=%u noSnapshot=%u put-back 70=%u 71=%u 92=%u A0=%u A4=%u frameZeroed=%u missing=%u dialogs=%u/%u",
                  b.phases - a.phases, b.rebuilt - a.rebuilt, b.stale - a.stale, b.staleMembers - a.staleMembers, b.staleLost - a.staleLost,
                  b.staleOrder - a.staleOrder, b.guardPhases - a.guardPhases, b.guardSprites - a.guardSprites, b.faultDrawList - a.faultDrawList,
                  b.faultFlags - a.faultFlags, b.faultCut - a.faultCut, b.cutSprites - a.cutSprites, b.pokes - a.pokes,
                  b.dialogRebuilds - a.dialogRebuilds, b.notBuilt - a.notBuilt, v.snapshots - v0.snapshots, v.restores - v0.restores,
                  v.noSnapshot - v0.noSnapshot, v.changed70 - v0.changed70, v.changed71 - v0.changed71, v.changed92 - v0.changed92,
                  v.changedA0 - v0.changedA0, v.changedA4 - v0.changedA4, v.frameZeroed - v0.frameZeroed, v.missing - v0.missing,
                  v.dialogSaves - v0.dialogSaves, v.dialogRestores - v0.dialogRestores);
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

// a dialog loop inside a phase is over: its frames rebuilt the list from the state in the middle of the phase - built
// again from that same state on every machine (also where the dialog drew no frame)
void OnDialogLoop(bool entering, Ctx phase) {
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
        g_fixDrawList = b; g_fixGuard = b; Det::SetVolatileOn(b);
        return true;
    }
    if (!std::strcmp(key, "drawlist")) { if (!OnOff(value, &b)) return false; g_fixDrawList = b; return true; }
    if (!std::strcmp(key, "guard"))    { if (!OnOff(value, &b)) return false; g_fixGuard = b; return true; }
    if (!std::strcmp(key, "volatile")) { if (!OnOff(value, &b)) return false; Det::SetVolatileOn(b); return true; }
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
        std::snprintf(out, size, "ok co view | co view fix|drawlist|guard|volatile on|off | co view fault none|drawlist|flags|cutframe[,..] | "
                                 "co view poke T|off ; test sessions: coop_<s>_<tag>_view.txt");
        return true;
    }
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
}

bool Install() {
    if (g_installed) return true;
    g_fnOk = std::memcmp(reinterpret_cast<const void*>(kAddrBuildDrawList), kPrologDrawList, sizeof(kPrologDrawList)) == 0;
    if (!g_fnOk) Logger::Error("Coop: view - 0x004D1D00 (the draw list's builder) does not start with the expected bytes - the draw list is NOT built "
                               "again at the command phase.");
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%stools\\out\\harness\\", exe);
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
