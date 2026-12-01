#include "coop_lock.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_tick.h"
#include "coop_view.h"
#include "coop_marks.h"
#include "../logger.h"

#include <windows.h>
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

// See coop_lock.h. WP-32 (docs\COOP_PLAN.md §5.3, §8.2). Nothing here is made before DllMain: plain arrays and plain
// values only (docs\COOP_PLAN.md §9 item 10). The game's thread, but the verbs (the harness's thread: plain reads).
namespace Coop::Lock {
namespace {
// ---- Game.exe (GOG). Bytes read from the file with tools\fninfo.py / tools\rh.py, 2026-12-01 ---------------------------
constexpr uintptr_t kAddrEnginePtr  = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrPair       = 0x006C0C4C;   // the translator the game sends to (the pair with E+0x68, WP-30a §1.3)
constexpr uintptr_t kAddrCanSelect  = 0x00493A80;   // "can the hero be selected", thiscall(pc) -> eax 0 / 1, ret (WP-30a §6.2)
const uint8_t kPrologCanSelect[] = { 0x56, 0x8B, 0xF1, 0x8A, 0x46, 0x12, 0x84, 0xC0, 0x75, 0x14 };
constexpr uintptr_t kRetPortraitTest = 0x005D8295;  // WP-50a: after "call 0x00493A80" of the portrait's click (0x005D8290)
constexpr uintptr_t kRetSelectTest   = 0x004C7F59;  // WP-50a: ... of 0x004C7F50 (SelectPC 0x004DBFA5 / 0x004DC022, the translator's
                                                    // click 0x00546540 / 0x005466F5) - not RHGame's look or the strip's loop
constexpr uintptr_t kAddrEvent0Code = 0x005490F0;   // category 0 event, thiscall(ev, code), ret 4 (the script's 0x004CA465)
constexpr uintptr_t kAddrTranslator = 0x005460C0;   // HandleEvent, thiscall(tr, Event*), ret 4 (coop_cmd's hook)
constexpr int E_TeamBegin = 0x493C, E_TeamEnd = 0x4940;
constexpr int kPlayers = Cmd::kMaxPlayers, kNobodyOwner = kPlayers, kMaxTeam = 16, kMaxHeld = 32;
constexpr int kActNobody = -2;                      // the acting "player" of nobody's view

using PFN_CanSelect = uint32_t(__fastcall*)(uint8_t* pc, void* edx);
using PFN_Ev0Code   = void*(__fastcall*)(void* ev, void* edx, uint32_t code);
using PFN_Tr        = uint32_t(__fastcall*)(uint8_t* tr, void* edx, uint8_t* ev);
PFN_CanSelect o_CanSelect = nullptr;

// ---- state --------------------------------------------------------------------------------------------------------
bool     g_installed = false;
volatile bool g_filter = true;                      // co lock filter off (test): the game's own answer everywhere
struct Counters {
    uint32_t refusedCmd, refusedLive, refusedOther, kept, dropped, cut28, cutRoutes, epochs, released, remapped, restored,
             applied, stale, notes;
};
Counters g_n{};
char     g_lastRefusal[96] = {};

// the cutscene: the owners before code 28 (hero -> player), used while code 29 runs
struct CutEntry { uint32_t hero; int owner; };
CutEntry g_cut[kMaxTeam];
int      g_cutN = 0;
bool     g_in29 = false;
volatile int32_t g_cut28At = -1, g_cut29At = -1;    // test: co lock cut (level ticks)

// the host's SYNC save: its table, bound to the load that read that file
enum Saved : int { SV_NONE = 0, SV_PENDING, SV_BOUND };
int      g_savedState = SV_NONE;
uint32_t g_savedSerial = 0;
uint8_t  g_saved[kTableBytes] = {};

int      g_prevLocal = -1;                          // this machine's player in the last epoch
uint64_t g_digest = 0;                              // the owners after the last tick (stage 650)
uint32_t g_digestTick = 0;

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }
int TeamCount(uint8_t* E) {
    const auto* b = *reinterpret_cast<uint32_t* const*>(E + E_TeamBegin);
    const auto* e = *reinterpret_cast<uint32_t* const*>(E + E_TeamEnd);
    if (!b || e < b || e - b > 64) return 0;
    return static_cast<int>(e - b);
}
uint32_t TeamHero(uint8_t* E, int i) { return (*reinterpret_cast<uint32_t* const*>(E + E_TeamBegin))[i]; }
uint32_t IdOf(uint32_t hero) { uint32_t id = 0; return (hero && ReadMem(hero + 0x0C, &id, 4)) ? id : 0; }
bool InTeam(uint8_t* E, uint32_t hero) {
    const int n = TeamCount(E);
    for (int i = 0; i < n; ++i) if (TeamHero(E, i) == hero) return true;
    return false;
}

void Note(const char* fmt, ...) {
    if (++g_n.notes > 400) return;
    char line[200];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    Cmd::Note(line);
}

// the player the running view acts for: 0..3, kActNobody, or -1 = no filter (the world's view, none adopted)
int Acting() {
    const int v = View::Current();
    if (v >= 0 && v < kPlayers) return v;
    if (v == View::kLive) { const int p = Cmd::LocalPlayer(); return (p >= 0 && p < kPlayers) ? p : 0; }
    if (v == View::kNobody) return kActNobody;
    return -1;
}

// ---- the filter ---------------------------------------------------------------------------------------------------
uint32_t __fastcall Hook_CanSelect(uint8_t* pc, void* edx) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uint32_t r = o_CanSelect(pc, edx);
    if (!(r & 0xFF) || !g_filter || !OnMainThread()) return r;
    uint8_t* E = Engine();
    if (!E || !Cmd::LevelActive()) return r;
    const int acting = Acting();
    if (acting == -1) return r;
    const int holder = View::HolderOf(E, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc)));
    if (holder < 0 || holder == acting) return r;
    const Ctx c = Context();
    if (c == Ctx::Live) {
        ++g_n.refusedLive;              // the drawing's cursor test, the HUD's live input: local, counted only
        // WP-50a: the live test of a portrait click (0x005D8290, a collapsed panel: refused -> the camera centres on him)
        // - this player sees the panel flash in the holder's colour (local drawing only)
        if (from == kRetPortraitTest) Marks::NoteRefused(reinterpret_cast<uintptr_t>(pc), holder);
    } else {
        // WP-50a: this machine's player's own selection refused in his command (the face of an expanded panel sends 14
        // without the live test, a key or a click on a held hero) - the same hint, shown by him only; the checks of
        // RHGame's selection look and of the strip's loop (other callers) are no attempt of his
        if (c == Ctx::Command && from == kRetSelectTest && acting == Cmd::LocalPlayer()) Marks::NoteRefused(reinterpret_cast<uintptr_t>(pc), holder);
        if (c == Ctx::Command) ++g_n.refusedCmd; else ++g_n.refusedOther;
        const uint32_t id = IdOf(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pc)));
        std::snprintf(g_lastRefusal, sizeof(g_lastRefusal), "hero %u for %s%d (held by %d, %s)", id, acting == kActNobody ? "nobody " : "player ",
                      acting == kActNobody ? -1 : acting, holder, c == Ctx::Command ? "command" : "logic");
        Note("Q lock refused hero=%u for=%d holder=%d %s", id, acting == kActNobody ? -1 : acting, holder, c == Ctx::Command ? "command" : "logic");
    }
    return 0;
}

// ---- the table: 16 bytes - owner nibbles by party index (0..3 a player, 0xF none), then the cutscene's owners ---------
void PutNib(uint8_t* b, int i, int v) {
    const uint8_t n = static_cast<uint8_t>(v & 0x0F);
    b[i >> 1] = (i & 1) ? static_cast<uint8_t>((b[i >> 1] & 0x0F) | (n << 4)) : static_cast<uint8_t>((b[i >> 1] & 0xF0) | n);
}
int GetNib(const uint8_t* b, int i) { return (i & 1) ? (b[i >> 1] >> 4) : (b[i >> 1] & 0x0F); }

struct Assign { uint32_t hero[kMaxTeam]; int owner[kMaxTeam]; int n; };
int OwnerFromAssign(uint32_t hero, const void* ctx) {
    const Assign* a = static_cast<const Assign*>(ctx);
    for (int i = 0; i < a->n; ++i) if (a->hero[i] == hero) return a->owner[i];
    return -1;
}

void TableText(const uint8_t* t, char* out, size_t size) {
    size_t pos = 0;
    out[0] = 0;
    for (size_t i = 0; i < kTableBytes && pos + 3 < size; ++i) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "%02X", t[i]));
}

// the owners now, as the table (the cutscene's snapshot from g_cut)
void EncodeNow(uint8_t* E, uint8_t* out) {
    std::memset(out, 0xFF, kTableBytes);
    const int n = TeamCount(E);
    for (int i = 0; i < n && i < kMaxTeam; ++i) {
        const uint32_t h = TeamHero(E, i);
        const int o = View::HolderOf(E, h);
        if (o >= 0 && o < kPlayers) PutNib(out, i, o);
        for (int k = 0; k < g_cutN; ++k) if (g_cut[k].hero == h) PutNib(out + 8, i, g_cut[k].owner);
    }
    if (n > kMaxTeam) Logger::Warn("Coop: lock - the party has %d heroes - the table carries the first %d (the rest nobody's after a SYNC).", n, kMaxTeam);
}

// a table onto the union of the engine now (the views re-assigned); `members`: owners outside are nobody's
bool ApplyTable(uint8_t* E, const uint8_t* t, uint8_t members, const char* what, char* why, size_t whySize) {
    Assign a{};
    const int n = TeamCount(E);
    int outside = 0;
    for (int i = 0; i < n && i < kMaxTeam; ++i) {
        int o = GetNib(t, i);
        if (o > 3) continue;
        if (!(members & (1u << o))) { ++outside; continue; }
        a.hero[a.n] = TeamHero(E, i);
        a.owner[a.n] = o;
        ++a.n;
    }
    const int got = View::Reassign(E, &OwnerFromAssign, &a);
    if (got < 0) {
        if (why) std::snprintf(why, whySize, "the player views cannot take it (no level, the list not readable)");
        return false;
    }
    // an owner given for a hero the union does not hold (not selected here): the state differs from the table's
    int stale = 0;
    for (int i = 0; i < a.n; ++i) if (View::HolderOf(E, a.hero[i]) != a.owner[i]) ++stale;
    g_n.stale += static_cast<uint32_t>(stale);
    // the cutscene's owners (a SYNC in the middle of one)
    g_cutN = 0;
    for (int i = 0; i < n && i < kMaxTeam; ++i) {
        const int c = GetNib(t + 8, i);
        if (c <= 3 && g_cutN < kMaxTeam) g_cut[g_cutN++] = CutEntry{ TeamHero(E, i), c };
    }
    char text[40];
    TableText(t, text, sizeof(text));
    Logger::Info("Coop: lock - %s: table %s onto %d selected hero(es) - %d held%s%s; cutscene owners %d.", what, text, got, a.n - stale,
                 stale ? " (heroes NOT selected here: " : "", stale ? "the table does not fit this state)" : "", g_cutN);
    if (outside) Logger::Info("Coop: lock - %s: %d hero(es) of players outside the epoch (0x%X) are nobody's.", what, outside, members);
    if (stale && why) std::snprintf(why, whySize, "%d owner(s) for heroes not selected here", stale);
    return stale == 0;
}

uint64_t DigestNow() {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint32_t v) { for (int b = 0; b < 4; ++b) { h ^= (v >> (8 * b)) & 0xFF; h *= 1099511628211ull; } };
    uint32_t heroes[kMaxHeld];
    for (int o = 0; o <= kNobodyOwner; ++o) {
        const int n = View::Held(o, heroes, kMaxHeld);
        mix(static_cast<uint32_t>(o));
        mix(static_cast<uint32_t>(n));
        for (int k = 0; k < n; ++k) mix(IdOf(heroes[k]));
    }
    return h;
}

// ---- stage 650 (Tick): the test's cutscene before the engine tick; the owners reconciled and hashed after it ---------
bool SendLogic0(uint32_t code) {
    uint8_t* tr = *reinterpret_cast<uint8_t* const volatile*>(kAddrPair);
    if (!tr) return false;
    alignas(8) uint8_t ev[0x20] = {};
    reinterpret_cast<PFN_Ev0Code>(kAddrEvent0Code)(ev, nullptr, code);
    reinterpret_cast<PFN_Tr>(kAddrTranslator)(tr, nullptr, ev);      // coop_cmd's hook: Route (the tick's context)
    return true;
}

bool StageBefore(Tick::Info& t) {
    if (!t.engine || !Cmd::LevelActive()) return true;
    const uint32_t T = Cmd::LevelTick() - 1;          // the tick that runs (the command stage counted it)
    if (g_cut28At >= 0 && T == static_cast<uint32_t>(g_cut28At)) {
        g_cut28At = -1;
        Note("Q lock test: category 0 code 28 (a cutscene's pointer lock) from the logic");
        Logger::Info("Coop: lock - test: category 0 code 28 sent in tick %u (as a cutscene's order type 4).", T);
        SendLogic0(28);
    }
    if (g_cut29At >= 0 && T == static_cast<uint32_t>(g_cut29At)) {
        g_cut29At = -1;
        Note("Q lock test: category 0 code 29 (the cutscene's end) from the logic");
        Logger::Info("Coop: lock - test: category 0 code 29 sent in tick %u (as a cutscene's order type 5).", T);
        SendLogic0(29);
    }
    return true;
}

void StageAfter(Tick::Info& t) {
    if (!t.engine || !Cmd::LevelActive()) return;
    View::Reconcile(t.engine);                         // what the tick's logic did to the list (lost heroes, nobody's additions)
    g_digest = DigestNow();
    g_digestTick = Cmd::LevelTick() - 1;
}

// ---- verbs (harness thread) -----------------------------------------------------------------------------------------
bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "lockhelp")) {
        std::snprintf(out, size, "ok co locks | co lock cut T28 T29 (test: the logic's category 0 codes 28 / 29 in those level ticks) | "
                                 "co lock filter on|off (test)");
        return true;
    }
    if (!std::strcmp(verb, "locks")) {
        Describe(out, size);
        return true;
    }
    if (!std::strcmp(verb, "lock")) {
        char a[16] = {};
        int x = -1, y = -1;
        const int n = std::sscanf(args, "%15s %d %d", a, &x, &y);
        if (n >= 1 && !std::strcmp(a, "filter")) {
            char v[8] = {};
            std::sscanf(args, "%*s %7s", v);
            if (std::strcmp(v, "on") && std::strcmp(v, "off")) { std::snprintf(out, size, "err usage: co lock filter on|off"); return true; }
            g_filter = v[1] == 'n';
            std::snprintf(out, size, "ok the lock filter %s", g_filter ? "on" : "OFF (test: the game's own answer)");
            return true;
        }
        if (n == 3 && !std::strcmp(a, "cut") && x >= 0 && y > x) {
            g_cut28At = x;
            g_cut29At = y;
            std::snprintf(out, size, "ok category 0 code 28 at level tick %d, code 29 at %d (the tick's stage 650, before the engine)", x, y);
            return true;
        }
        std::snprintf(out, size, "err usage: co lock cut T28 T29 | co lock filter on|off");
        return true;
    }
    return false;
}
} // namespace

// ---- public -----------------------------------------------------------------------------------------------------------
bool KeepSelection(uint8_t* engine, int view, uint32_t code, uint32_t hero) {
    if (!g_filter || !engine || view < 0 || view >= kPlayers || code < 13 || code > 16) return false;
    const int holder = View::HolderOf(engine, hero);
    if (holder < 0 || holder == view) return false;
    ++g_n.kept;
    return true;
}

bool DropCommand(uint8_t* engine, int player, uint32_t cat, uint32_t code, uint32_t heroPtr, const char** why) {
    if (!engine || cat != 2 || !heroPtr || player < 0 || player >= kPlayers) return false;
    switch (code) {
        case 1: case 3: case 10: case 22: case 35: case 36: case 39: break;
        default: return false;
    }
    if (!InTeam(engine, heroPtr)) return false;        // (coop_valid refuses those before)
    const int holder = View::HolderOf(engine, heroPtr);
    if (holder == player) return false;
    ++g_n.dropped;
    if (why) *why = holder < 0 ? "the hero is not held by that player (a lock, WP-32)" : "another player holds the hero (a lock, WP-32)";
    if (g_n.dropped <= 40) Logger::Info("Coop: lock - a command of player %d (category 2 code %u) about hero id %u dropped: %s (the same on every machine)%s.",
                                        player, code, IdOf(heroPtr), holder < 0 ? "nobody holds him" : "another player holds him",
                                        g_n.dropped == 40 ? " - no more lines of this kind" : "");
    return true;
}

void BeforeCut28(uint8_t* engine) {
    if (!engine) return;
    // the owners as the tick's view knows them (the union: every player's heroes) - code 28 copies the union and deselects it.
    // A second 28 before 29 (the selection already empty, or heroes taken meanwhile): the noted owners stay, the held join
    View::Reconcile(engine);
    const int n = TeamCount(engine);
    for (int i = 0; i < n; ++i) {
        const uint32_t h = TeamHero(engine, i);
        const int o = View::HolderOf(engine, h);
        if (o < 0 || o >= kPlayers) continue;
        int k = 0;
        while (k < g_cutN && g_cut[k].hero != h) ++k;
        if (k < g_cutN) g_cut[k].owner = o;
        else if (g_cutN < kMaxTeam) g_cut[g_cutN++] = CutEntry{ h, o };
    }
    ++g_n.cut28;
    Logger::Info("Coop: lock - category 0 code 28 (the pointer lock of a cutscene): the owners of %d hero(es) noted - code 29 gives them back.", g_cutN);
}

void Cut29(bool entering) {
    if (entering) { g_in29 = true; return; }
    g_in29 = false;
    if (g_cutN) Logger::Info("Coop: lock - category 0 code 29 (the cutscene ended): the noted owners used and dropped.");
    g_cutN = 0;
}

int CutOwner(uint32_t hero) {
    if (!g_in29) return -1;
    for (int k = 0; k < g_cutN; ++k) {
        if (g_cut[k].hero == hero) { ++g_n.cutRoutes; return g_cut[k].owner; }
    }
    return -1;
}

void NoteSyncSave(uint8_t* engine) {
    if (!engine) return;
    View::Reconcile(engine);
    EncodeNow(engine, g_saved);
    g_savedState = SV_PENDING;
    char text[40];
    TableText(g_saved, text, sizeof(text));
    Logger::Info("Coop: lock - the SYNC's save: table %s noted - back after this file's load.", text);
}

void NoteLoad(uint32_t serial, bool syncFile) {
    g_cutN = 0;                                        // a cutscene's owners go with the state before (a SYNC brings them back)
    g_in29 = false;
    if (syncFile && g_savedState == SV_PENDING) {
        g_savedState = SV_BOUND;
        g_savedSerial = serial;
    } else {
        g_savedState = SV_NONE;
    }
}

bool RestoreSaved(uint8_t* engine, uint32_t loadSerial) {
    if (!engine || g_savedState != SV_BOUND || g_savedSerial != loadSerial) return false;
    char why[96] = {};
    ApplyTable(engine, g_saved, 0x0F, "the host's SYNC load (its save's table back)", why, sizeof(why));
    ++g_n.restored;
    return true;
}

void EpochBegins(uint8_t* engine, uint8_t members, int localPlayer, bool network) {
    ++g_n.epochs;
    const int prev = g_prevLocal;
    g_prevLocal = localPlayer;
    if (!engine || !Cmd::LevelActive()) return;
    // the heroes of players outside the epoch go free; alone (no network) only this machine's former player's stay -
    // under its new number
    struct Ctx2 { uint8_t* E; uint8_t members; int prev, local; bool network; int released, remapped; };
    Ctx2 c{ engine, members, prev < 0 ? localPlayer : prev, localPlayer, network, 0, 0 };
    auto owner = [](uint32_t hero, const void* p) -> int {
        Ctx2* x = const_cast<Ctx2*>(static_cast<const Ctx2*>(p));
        const int o = View::HolderOf(x->E, hero);
        if (o < 0) return -1;
        if (!x->network) {
            if (o == x->prev) { if (o != x->local) ++x->remapped; return x->local; }
            ++x->released;
            return -1;
        }
        if (o < kPlayers && (x->members & (1u << o))) return o;
        ++x->released;
        return -1;
    };
    // nothing to do when every holder is a member (and no renumbering): the views untouched
    bool change = false;
    const int n = TeamCount(engine);
    for (int i = 0; i < n; ++i) {
        const int o = View::HolderOf(engine, TeamHero(engine, i));
        if (o < 0) continue;
        if (network ? !(members & (1u << o)) : o != localPlayer || c.prev != localPlayer) change = true;
    }
    if (!change) return;
    View::Reassign(engine, owner, &c);
    g_n.released += static_cast<uint32_t>(c.released);
    g_n.remapped += static_cast<uint32_t>(c.remapped);
    Logger::Info("Coop: lock - an epoch begins (players 0x%X, %s, this machine player %d, before %d): %d hero(es) released, %d moved to player %d.",
                 members, network ? "the network's" : "without the network", localPlayer, prev, c.released, c.remapped, localPlayer);
}

void Encode(uint8_t* engine, uint8_t out[kTableBytes]) {
    if (!engine) { std::memset(out, 0xFF, kTableBytes); return; }
    EncodeNow(engine, out);
}

bool Apply(uint8_t* engine, const uint8_t in[kTableBytes], uint8_t members, char* why, size_t whySize) {
    if (!engine || !Cmd::LevelActive()) { if (why) std::snprintf(why, whySize, "no level"); return false; }
    ++g_n.applied;
    return ApplyTable(engine, in, members, "SYNC_GO", why, whySize);
}

uint64_t TickDigest() { return g_digest; }

void Describe(char* out, size_t size) {
    size_t pos = static_cast<size_t>(std::snprintf(out, size, "ok locks filter=%s hook=%s", g_filter ? "on" : "OFF", o_CanSelect ? "on" : "off"));
    uint32_t heroes[kMaxHeld];
    for (int o = 0; o <= kNobodyOwner && pos < size; ++o) {
        const int n = View::Held(o, heroes, kMaxHeld);
        static const char* const kLabel[] = { "p0", "p1", "p2", "p3", "none" };
        pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " %s=", kLabel[o]));
        for (int k = 0; k < n && pos < size; ++k) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "%s%u", k ? "," : "", IdOf(heroes[k])));
        if (!n && pos < size) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "-"));
    }
    if (pos < size) {
        pos += static_cast<size_t>(std::snprintf(out + pos, size - pos,
            " refused=cmd:%u,live:%u,logic:%u kept=%u dropped=%u cut28=%u cutRoutes=%u cutNow=%d epochs=%u released=%u remapped=%u restored=%u "
            "applied=%u stale=%u digest=%016llX@%u last='%s'", g_n.refusedCmd, g_n.refusedLive, g_n.refusedOther, g_n.kept, g_n.dropped, g_n.cut28,
            g_n.cutRoutes, g_cutN, g_n.epochs, g_n.released, g_n.remapped, g_n.restored, g_n.applied, g_n.stale,
            static_cast<unsigned long long>(g_digest), g_digestTick, g_lastRefusal));
    }
    // the party's panels on RHGame's strip (test: where a portrait is) - [pc+0x4EC] the panel, +0x70 its rectangle, +0xCA9
    // on the strip
    uint32_t e = 0, b = 0, end = 0;
    if (ReadMem(kAddrEnginePtr, &e, 4) && e && ReadMem(e + E_TeamBegin, &b, 4) && ReadMem(e + E_TeamEnd, &end, 4) && b && end > b) {
        const uint32_t n = (end - b) / 4;
        for (uint32_t i = 0; i < n && i < 8 && pos < size; ++i) {
            uint32_t h = 0, panel = 0, id = 0;
            float r[4] = {};
            uint8_t strip = 0;
            if (!ReadMem(b + 4 * i, &h, 4) || !h) break;
            ReadMem(h + 0x0C, &id, 4);
            ReadMem(h + 0x4EC, &panel, 4);
            if (panel) { ReadMem(panel + 0x70, r, 16); ReadMem(panel + 0xCA9, &strip, 1); }
            pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " panel%u=%u:%d[%.0f,%.0f,%.0f,%.0f]", i + 1, id, strip, r[0], r[1], r[2], r[3]));
        }
    }
}

bool Install() {
    if (g_installed) return true;
    if (!HookGame(kAddrCanSelect, kPrologCanSelect, sizeof(kPrologCanSelect), reinterpret_cast<void*>(&Hook_CanSelect),
                  reinterpret_cast<void**>(&o_CanSelect), "can the hero be selected (the lock filter)", "coop_lock")) {
        o_CanSelect = nullptr;
        Logger::Error("Coop: lock - 0x00493A80 could not be hooked - NO lock filter: a player can select a hero another player holds (he stays the "
                      "holder's, coop_view logs a conflict).");
    }
    if (!Tick::AddStage(Tick::kLocksAfter, "lock: test cutscene codes; the owners reconciled with the selection, their digest", &StageBefore, &StageAfter))
        Logger::Error("Coop: lock - stage 650 could not be registered - no tick digest of the locks.");
    AddCommands("coop_lock", &Verbs);
    g_installed = true;
    Logger::Info("Coop: lock - installed: the filter on 0x00493A80 (%s), commands about a hero not held dropped, cutscenes keep the owners, the table "
                 "in SYNC_GO; stage 650.", o_CanSelect ? "hooked" : "NOT hooked");
    return true;
}

} // namespace Coop::Lock
#endif
