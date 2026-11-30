#include "coop_hash.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <share.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

// See coop_hash.h. WP-10b (docs\COOP_PLAN.md §4.3). Nothing here is made before DllMain: plain arrays and plain values
// only (docs\COOP_PLAN.md §9 item 10). The game's memory is read inside __try (an element may go away).
namespace Coop::Hash {
namespace {
constexpr uintptr_t kAddrCtrElements = 0x006C081C;   // the next element id (el+0xC)
constexpr uintptr_t kAddrCtrOrders   = 0x006C0C6C;   // the next RHOrder number (RHOrder+0x34)
// the engine's element lists: live, actors, the draw list, two of effects (the probe's set; an element in several
// lists counts once)
constexpr int kElementLists[] = { 0x48D8, 0x4918, 0x49D8, 0x49B8, 0x4998 };
constexpr int kStageSession = 410;                  // after coop_cmd's 400 (coop_test has started its session there)

struct Field { uint16_t off, size; };
// RHElement::Serialize (0x00462337): the probe's base fields without the move flags +0x70 / +0x71 (drawing zeroes
// them: 0x00486AE9, 0x004917E9) and the hover marks +0xA0 / +0xA4 (drawing writes them: §4.1 item 9)
constexpr Field kBaseFields[] = {
    {0x04, 4}, {0x08, 1}, {0x0C, 4}, {0x10, 2}, {0x12, 1}, {0x88, 1}, {0x8A, 2}, {0x8C, 2}, {0x94, 10}, {0xA6, 1},
};
// RHElementActor::Serialize (0x0046345E) and RHElementActorHuman::Serialize (0x004799EC): the humans' plain fields
// ((type & 7) == 4: NPC 4, PC 0xC, soldier 0x14) - the probe's list in its order (tools\coop_compare.py HUMAN_FIELDS);
// the dump writes all of them, the light hash skips the selection fade (IsFade)
constexpr Field kHumanFields[] = {
    {0x10C, 4}, {0x110, 1}, {0x114, 4}, {0x118, 1}, {0x119, 1}, {0x124, 4}, {0x13C, 1}, {0x140, 4},
    {0x144, 4}, {0x148, 1}, {0x149, 1}, {0x14C, 4}, {0x160, 4}, {0x164, 1}, {0x165, 1}, {0x16C, 2},
    {0x16E, 1}, {0x16F, 1}, {0x1A4, 1},
    {0x1C8, 2}, {0x1CA, 2}, {0x1CC, 2}, {0x1CE, 1}, {0x1D0, 8}, {0x1DC, 0x10}, {0x230, 4}, {0x234, 4},
    {0x238, 4}, {0x23C, 2}, {0x23E, 1}, {0x23F, 1}, {0x240, 2}, {0x288, 1}, {0x289, 1}, {0x28A, 2},
    {0x28C, 4}, {0x47C, 1}, {0x480, 4}, {0x484, 4}, {0x488, 2}, {0x48A, 1}, {0x48C, 4}, {0x490, 1},
    {0x492, 2}, {0x494, 2}, {0x496, 1}, {0x497, 1},
};
// the selection fade: stepped by the logic (0x0047A8A0) and by every draw of the character (§4.1 item 12)
bool IsFade(uint16_t off) { return off == 0x480 || off == 0x488 || off == 0x48A || off == 0x48C; }

struct Fnv {
    uint64_t h = 1469598103934665603ULL;
    void Add(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ULL; }
    }
};
uint64_t Mix(uint64_t x) {
    x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33;
    return x;
}

// ---- reading the world (functions with __try hold no C++ object with a destructor) --------------------------------
constexpr int kMaxElements = 6000;
uint8_t* g_el[kMaxElements];

int CollectElements(uint8_t* E) {
    int n = 0;
    __try {
        for (int off : kElementLists) {
            uint8_t** it  = *reinterpret_cast<uint8_t***>(E + off + 4);
            uint8_t** end = *reinterpret_cast<uint8_t***>(E + off + 8);
            if (!it || end < it || end - it > 4096) continue;
            for (; it < end && n < kMaxElements; ++it) {
                if (*it) g_el[n++] = *it;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    std::sort(g_el, g_el + n);
    return static_cast<int>(std::unique(g_el, g_el + n) - g_el);
}

struct ElemInfo {
    uint32_t id, type;
    uint8_t  active;
    float    pos[3];
    uint16_t facing, anim, frame, sub;
    bool     human;
    uint64_t h;              // the light hash of the element
    uint32_t noise;          // NPCs: FNV of the ambient noise [+0x4FA] u16, [+0x4FC] u32 (0 otherwise)
};
ElemInfo g_info[kMaxElements];

bool ReadElement(uint8_t* el, ElemInfo& o) {
    __try {
        Fnv f;
        for (const Field& fl : kBaseFields) f.Add(el + fl.off, fl.size);
        o.type = *reinterpret_cast<const uint32_t*>(el + 0x04);
        o.id = *reinterpret_cast<const uint32_t*>(el + 0x0C);
        o.active = el[0x12];
        o.pos[0] = o.pos[1] = o.pos[2] = 0.0f;
        o.facing = o.anim = o.frame = o.sub = 0;
        const uint8_t* S = *reinterpret_cast<uint8_t* const*>(el + 0x50);
        if (S) {
            const uint8_t* P = S + 4;
            std::memcpy(o.pos, P + 0x0C, 12);
            o.facing = *reinterpret_cast<const uint16_t*>(P + 0xD4);
            o.anim = *reinterpret_cast<const uint16_t*>(S + 0x184);
            o.frame = *reinterpret_cast<const uint16_t*>(S + 0x186);
            o.sub = *reinterpret_cast<const uint16_t*>(S + 0x188);
            f.Add(P + 0x0C, 12);
            f.Add(P + 0xD4, 2);
            f.Add(S + 0x184, 6);
        }
        o.human = (o.type & 7) == 4;
        o.noise = 0;
        if (o.human) {
            for (const Field& fl : kHumanFields) {
                if (!IsFade(fl.off)) f.Add(el + fl.off, fl.size);
            }
            if ((o.type & 0xF) == 4) {     // NPC 4 / soldier 0x14 (not a PC 0xC): the ambient noise and its tick
                uint32_t n = 2166136261u;
                for (int i = 0; i < 6; ++i) { n ^= el[0x4FA + i]; n *= 16777619u; }
                o.noise = n;
            }
        }
        o.h = f.h;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool ReadHumanHex(uint8_t* el, char* out, size_t outSize) {
    __try {
        static const char kHex[] = "0123456789ABCDEF";
        size_t pos = 0;
        for (const Field& fl : kHumanFields) {
            for (int i = 0; i < fl.size && pos + 3 < outSize; ++i) {
                out[pos++] = kHex[el[fl.off + i] >> 4];
                out[pos++] = kHex[el[fl.off + i] & 15];
            }
            if (pos + 2 < outSize) out[pos++] = '.';
        }
        out[pos] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
    return true;
}

// ---- raw dumps of chosen elements (co rawdump: finding the first field in which two runs part) ---------------------
// A soldier (type 0x14) carries its AI inside the element: a virtual base at +0xA44 (vbptrs +0x49C, +0x6E8), with the
// element at base+4 and the AI state at base+0x258 = element+0xC9C (0x0040DBE0, 0x00418DDE, 0x0048ED90) [K, WP-10b] -
// the 0x1000 bytes dumped cover it. AI objects OUTSIDE the element are looked for too (FindBrains: heap objects the
// element points to whose +4 is the element; objects of the AI list [0x006C06D4]..[0x006C06D8] holding the element's
// address) - for the guards of N1 there were none [Z].
constexpr uintptr_t kAddrAiBegin = 0x006C06D4, kAddrAiEnd = 0x006C06D8;
constexpr int kRawElementBytes = 0x1000, kRawBrainBytes = 0x400;
uint32_t g_rawIds[8] = {};
volatile int g_rawCount = 0;
FILE*    g_rawFile = nullptr;

// copy n bytes of game memory (0 where it cannot be read)
bool ReadRaw(const uint8_t* p, uint8_t* out, int n) {
    __try {
        std::memcpy(out, p, static_cast<size_t>(n));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::memset(out, 0, static_cast<size_t>(n));
        return false;
    }
    return true;
}

bool Readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return reinterpret_cast<const uint8_t*>(p) + n <= reinterpret_cast<const uint8_t*>(mbi.BaseAddress) + mbi.RegionSize;
}

// Objects that belong to `element` (its AI): (1) a heap object the element points to whose +4 is the element (the AI
// base, 0x00418DDE: [base+4] = element); (2) an object of the AI list holding the element's address in its first
// 0x400 bytes. `offs` = where the link was found (1: the element's offset of the pointer; 2: the AI object's offset
// of the element pointer, + 0x10000).
int FindBrains(uint8_t* element, uint8_t** brains, int* offs, int max) {
    int n = 0;
    for (int o = 0; o + 4 <= kRawElementBytes && n < max; o += 4) {
        uint8_t* p = nullptr;
        if (!ReadRaw(element + o, reinterpret_cast<uint8_t*>(&p), 4)) break;
        const auto v = reinterpret_cast<uintptr_t>(p);
        if (v < 0x00800000 || v >= 0x7FFF0000 || (v & 3) || p == element || !Readable(p, kRawBrainBytes)) continue;
        uint8_t* back = nullptr;
        if (ReadRaw(p + 4, reinterpret_cast<uint8_t*>(&back), 4) && back == element) {
            bool dup = false;
            for (int k = 0; k < n; ++k) dup = dup || brains[k] == p;
            if (!dup) { brains[n] = p; offs[n] = o; ++n; }
        }
    }
    uint8_t* const* it = nullptr;
    uint8_t* const* end = nullptr;
    if (!ReadRaw(reinterpret_cast<const uint8_t*>(kAddrAiBegin), reinterpret_cast<uint8_t*>(&it), 4) ||
        !ReadRaw(reinterpret_cast<const uint8_t*>(kAddrAiEnd), reinterpret_cast<uint8_t*>(&end), 4)) return n;
    for (int k = 0; it && it < end && k < 4096 && n < max; ++it, ++k) {
        uint8_t* ai = nullptr;
        if (!ReadRaw(reinterpret_cast<const uint8_t*>(it), reinterpret_cast<uint8_t*>(&ai), 4) || !ai || !Readable(ai, kRawBrainBytes)) continue;
        static uint8_t words[kRawBrainBytes];
        ReadRaw(ai, words, kRawBrainBytes);
        for (int o = 0; o + 4 <= kRawBrainBytes; o += 4) {
            uint8_t* w = nullptr;
            std::memcpy(&w, words + o, 4);
            if (w != element) continue;
            bool dup = false;
            for (int j = 0; j < n; ++j) dup = dup || brains[j] == ai;
            if (!dup && n < max) { brains[n] = ai; offs[n] = 0x10000 + o; ++n; }
            break;
        }
    }
    return n;
}

void HexOut(FILE* f, const uint8_t* p, int n) {
    static const char kHex[] = "0123456789ABCDEF";
    static char line[2 * 0x1000 + 1];
    int pos = 0;
    for (int i = 0; i < n && pos + 2 < static_cast<int>(sizeof(line)); ++i) { line[pos++] = kHex[p[i] >> 4]; line[pos++] = kHex[p[i] & 15]; }
    line[pos] = 0;
    std::fputs(line, f);
}

// ---- state ---------------------------------------------------------------------------------------------------------
// the session's files and mode: the verbs (the harness's thread) and the stages and rand() (the game's thread)
SRWLOCK g_lock = SRWLOCK_INIT;
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};
enum Mode : int { S_OFF = 0, S_ARMED, S_ON };
volatile int g_mode = S_OFF;
char     g_name[32] = {};
char     g_tag[32] = {};
char     g_dir[MAX_PATH] = {};         // <game dir>\tools\out\harness\ (coop_test's folder)
FILE*    g_hashFile = nullptr;
FILE*    g_randFile = nullptr;
FILE*    g_dumpFile = nullptr;
uint32_t g_tick0 = 0;                  // the level tick of the session's tick 0
uint8_t* g_game = nullptr;             // the session's RHGame
volatile uint32_t g_curTick = 0;       // the session tick of the attempt in progress
uint32_t g_lines = 0, g_dumps = 0;
uint64_t g_shared0 = 0, g_sound0 = 0, g_render0 = 0, g_live0 = 0;   // Det's counters at the session's tick 0
uint32_t g_pathWaits0 = 0, g_lastPathWaits = 0;
uint32_t g_dumpEvery = 50;
volatile bool g_dumpReq = false;
char     g_dumpName[32] = {};          // a dump outside a session: coop_dump_<name>.txt
bool     g_randLocal = false;
int      g_lastResult = -1;

// the attempt in progress
bool     g_attemptValid = false;       // a level runs (coop_cmd's objects exist)
uint32_t g_attemptTick = 0;            // its level tick (before coop_cmd's stage counts it)

// the last hash
volatile uint64_t g_light = 0;
volatile uint32_t g_lightTick = 0;
volatile bool g_valid = false;
uint8_t* g_lightGame = nullptr;
uint64_t g_lastAll = 0, g_lastHumans = 0;
int      g_lastN = 0, g_lastHumansN = 0, g_lastBad = 0;
uint32_t g_lastNoise = 0;

FILE* OpenOut(const char* leaf, const char* mode) {
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%s%s", g_dir, leaf);
    return _fsopen(path, mode, _SH_DENYNO);
}

bool ValidName(const char* s) {
    if (!s[0] || std::strlen(s) > 24) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) return false;
    }
    return true;
}

void CloseFiles() {
    for (FILE** f : { &g_hashFile, &g_randFile, &g_dumpFile, &g_rawFile }) {
        if (*f) { std::fclose(*f); *f = nullptr; }
    }
}

// the lock is held
void EndSessionLocked(const char* why) {
    if (g_mode == S_ON) {
        static char det[2048];
        Det::Describe(det, sizeof(det));
        if (g_hashFile) {
            std::fprintf(g_hashFile, "# %s\n", det);
            std::fprintf(g_hashFile, "# end ticks=%u why=%s lines=%u dumps=%u\n", g_curTick + 1, why, g_lines, g_dumps);
        }
        const bool census = Det::WriteCensus(g_name, g_tag);
        Logger::Warn("Coop: hash - session '%s' tag %s ended (%s) after %u hash lines, %u dumps%s.", g_name, g_tag, why, g_lines, g_dumps,
                     census ? ", the rand() census in coop_<s>_<tag>_census.txt" : "");
        Logger::Info("Coop: hash - at the end: %s", det);
    }
    CloseFiles();
    g_mode = S_OFF;
}

// the shared generator's calls of the session (Det's sink; the game's thread, inside rand())
void OnRand(char ctx, uint32_t caller, int value) {
    if (g_mode != S_ON) return;
    Lock lock;
    if (g_randFile) std::fprintf(g_randFile, "%u %c %06X %d\n", g_curTick, ctx, caller & 0x00FFFFFFu, value);
}

void StartSession(uint32_t T, uint8_t* E, uint8_t* game) {
    {
        Lock lock;
        CloseFiles();
        char leaf[96];
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_hash.txt", g_name, g_tag);
        g_hashFile = OpenOut(leaf, "w");
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_rand.txt", g_name, g_tag);
        g_randFile = OpenOut(leaf, "w");
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_dump.txt", g_name, g_tag);
        g_dumpFile = OpenOut(leaf, "w");
        g_tick0 = T;
        g_curTick = 0;
        g_game = game;
        g_lines = g_dumps = 0;
        g_lastResult = -1;
        const Det::Stats& s = Det::Counters();
        g_shared0 = Det::SharedTotal();
        g_sound0 = s.soundInPhase;
        g_render0 = s.liveRender;
        g_live0 = s.liveOther;
        g_pathWaits0 = g_lastPathWaits = s.pathWaits;
        g_mode = S_ON;
    }
    // the session's seed: the shared generator's state at tick 0 (coop_test wrote its kSeed at the stage before)
    Det::SetSessionSeed(Det::SessionSeed());
    Det::SetRandSink(&OnRand, g_randLocal);
    uint32_t engineTick = 0;
    std::memcpy(&engineTick, E + 0x4A94, 4);
    Lock lock;
    for (FILE* f : { g_hashFile, g_randFile, g_dumpFile }) {
        if (!f) continue;
        std::fprintf(f, "# coop_hash '%s' tag %s: level tick %u = session tick 0, engine tick %u, seed=%08X, rand firewall on, "
                        "noise=%s, x87 0x027F at the phases, light hash without the fade +0x480/+0x488/+0x48A/+0x48C, the hover "
                        "+0xA0/+0xA4 and the move flags +0x70/+0x71; rand file: %s\n",
                     g_name, g_tag, T, engineTick, Det::SharedState(), Det::NoiseHookOn() ? "det" : "game",
                     g_randLocal ? "shared (lower case) and local (upper case)" : "the shared generator only");
    }
    Logger::Warn("Coop: hash - session '%s' tag %s started at level tick %u (engine tick %u): hash lines, rand() of the shared generator "
                 "and element dumps every %u ticks into %scoop_%s_%s_*.txt.", g_name, g_tag, T, engineTick, g_dumpEvery, g_dir, g_name, g_tag);
    static char det[2048];
    Det::Describe(det, sizeof(det));
    Logger::Info("Coop: hash - at the start: %s", det);
}

// one dump of the elements read by TakeHash (the lock is held)
void WriteDump(FILE* f, uint32_t tick, int n) {
    std::fprintf(f, "== tick %u elements %d\n", tick, n);
    static char hex[1024];
    for (int i = 0; i < n; ++i) {
        const ElemInfo& o = g_info[i];
        hex[0] = 0;
        if (o.human) ReadHumanHex(g_el[i], hex, sizeof(hex));
        std::fprintf(f, "%u id=%u type=%X act=%u pos=%.3f,%.3f,%.3f face=%u anim=%u/%u/%u h=%016llX noise=%08X %s\n", tick, o.id, o.type,
                     o.active, o.pos[0], o.pos[1], o.pos[2], o.facing, o.anim, o.frame, o.sub, static_cast<unsigned long long>(o.h), o.noise, hex);
    }
    std::fflush(f);
}

// the light hash of the world as the tick left it
int TakeHash(uint8_t* E, int result) {
    const int n = CollectElements(E);
    uint64_t all = 0, humans = 0, noiseSum = 0;
    int nHumans = 0, nBad = 0;
    for (int i = 0; i < n && i >= 0; ++i) {
        if (!ReadElement(g_el[i], g_info[i])) { g_info[i].h = 0; g_info[i].human = false; g_info[i].noise = 0; ++nBad; continue; }
        const uint64_t m = Mix(g_info[i].h);
        all += m;
        if (g_info[i].human) { humans += m; ++nHumans; }
        // a sum like `all`: the elements come in the order of their addresses, which differ from process to process
        if (g_info[i].noise) noiseSum += Mix((static_cast<uint64_t>(g_info[i].id) << 32) | g_info[i].noise);
    }
    const uint32_t noise = static_cast<uint32_t>(noiseSum ^ (noiseSum >> 32));
    const uint32_t hr = Det::SharedState();
    const uint32_t ctr[2] = { *reinterpret_cast<const uint32_t*>(kAddrCtrElements), *reinterpret_cast<const uint32_t*>(kAddrCtrOrders) };
    Fnv f;
    f.Add(&all, 8);
    f.Add(&hr, 4);
    f.Add(ctr, 8);
    f.Add(&result, 4);
    f.Add(&n, 4);
    g_lastAll = all;
    g_lastHumans = humans;
    g_lastN = n;
    g_lastHumansN = nHumans;
    g_lastBad = nBad;
    g_lastNoise = noise;
    g_light = f.h;
    g_valid = true;
    return n;
}

// ---- tick stages -----------------------------------------------------------------------------------------------------
// 400, before coop_cmd's stage: the attempt's level tick (the rand file's lines of the command phase belong to it)
bool StageAttempt(Tick::Info& t) {
    g_attemptValid = Cmd::LevelActive();
    g_attemptTick = Cmd::LevelTick();
    if (g_mode == S_ON) {
        if (!g_attemptValid || t.game != g_game || g_attemptTick < g_tick0) {
            Lock lock;
            EndSessionLocked("another level");
        } else {
            g_curTick = g_attemptTick - g_tick0;
        }
    }
    if (g_lightGame != t.game) {
        g_lightGame = t.game;
        g_valid = false;
    }
    return true;
}

// 410, after coop_cmd's stage: a session armed by "co rec" / "co play" starts with coop_test's (same tick 0)
bool StageSession(Tick::Info& t) {
    if (g_mode != S_ARMED || !g_attemptValid || !t.game || !t.engine) return true;
    StartSession(g_attemptTick, t.engine, t.game);
    return true;
}

// 800 kHash: the hash of the tick just run; in a session its line and the dumps
void StageHash(Tick::Info& t) {
    if (!t.engine) return;
    const int n = TakeHash(t.engine, t.result);
    g_lightTick = g_attemptTick;
    const bool dumpOut = g_dumpReq && g_mode != S_ON;
    if (g_mode == S_ON && g_attemptValid) {
        const Det::Stats& s = Det::Counters();
        const uint64_t logic = Det::SharedTotal() - g_shared0;
        const uint64_t sound = s.soundInPhase - g_sound0;
        const uint64_t live = (s.liveRender - g_render0) + (s.liveOther - g_live0);
        const uint32_t pathWait = s.pathWaits - g_lastPathWaits;
        g_lastPathWaits = s.pathWaits;
        const uint32_t ctr[2] = { *reinterpret_cast<const uint32_t*>(kAddrCtrElements), *reinterpret_cast<const uint32_t*>(kAddrCtrOrders) };
        Lock lock;
        if (g_hashFile) {
            if (t.result != g_lastResult) {
                std::fprintf(g_hashFile, "# tick %u: RHEngine::Tick returned %d (was %d)\n", g_curTick, t.result, g_lastResult);
                g_lastResult = t.result;
            }
            std::fprintf(g_hashFile, "%u %016llX %016llX %08X n=%d h=%d bad=%d light=%016llX logic=%llu local=%llu sound=%llu live=%llu "
                                     "res=%d ctr=%X/%X noise=%08X cw=%04X pathwait=%u\n",
                         g_curTick, static_cast<unsigned long long>(g_lastAll), static_cast<unsigned long long>(g_lastHumans),
                         Det::SharedState(), n, g_lastHumansN, g_lastBad, static_cast<unsigned long long>(g_light),
                         static_cast<unsigned long long>(logic), static_cast<unsigned long long>(sound + live),
                         static_cast<unsigned long long>(sound), static_cast<unsigned long long>(live), t.result, ctr[0], ctr[1], g_lastNoise,
                         s.cwLast, pathWait);
            ++g_lines;
            if ((g_lines % 25) == 0) {
                std::fflush(g_hashFile);
                if (g_randFile) std::fflush(g_randFile);
            }
        }
        const bool due = g_dumpEvery && (g_curTick % g_dumpEvery) == 0;
        if (g_dumpFile && n > 0 && (due || g_dumpReq)) {
            g_dumpReq = false;
            WriteDump(g_dumpFile, g_curTick, n);
            ++g_dumps;
        }
        if (g_rawCount > 0 && n > 0) {
            if (!g_rawFile) {
                char leaf[96];
                std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_raw.txt", g_name, g_tag);
                g_rawFile = OpenOut(leaf, "w");
                if (g_rawFile) std::fprintf(g_rawFile, "# co rawdump: per tick E <id> <bytes 0..0x%X of the element> / B <id> <off> <bytes of its AI object>\n",
                                            kRawElementBytes - 1);
            }
            if (g_rawFile) {
                static uint8_t buf[0x1000];
                for (int i = 0; i < n; ++i) {
                    bool want = false;
                    for (int k = 0; k < g_rawCount; ++k) if (g_info[i].id == g_rawIds[k]) want = true;
                    if (!want) continue;
                    ReadRaw(g_el[i], buf, kRawElementBytes);
                    std::fprintf(g_rawFile, "%u E %u ", g_curTick, g_info[i].id);
                    HexOut(g_rawFile, buf, kRawElementBytes);
                    std::fputc('\n', g_rawFile);
                    uint8_t* brains[6];
                    int offs[6];
                    const int nb = FindBrains(g_el[i], brains, offs, 6);
                    for (int b = 0; b < nb; ++b) {
                        ReadRaw(brains[b], buf, kRawBrainBytes);
                        // the link (where found) is the line's key: the same object in both runs, whatever its address
                        std::fprintf(g_rawFile, "%u B %u.%X ", g_curTick, g_info[i].id, static_cast<unsigned>(offs[b]));
                        HexOut(g_rawFile, buf, kRawBrainBytes);
                        std::fputc('\n', g_rawFile);
                    }
                }
            }
        }
    }
    if (dumpOut && n > 0) {
        Lock lock;
        g_dumpReq = false;
        char leaf[96];
        std::snprintf(leaf, sizeof(leaf), "coop_dump_%s.txt", g_dumpName[0] ? g_dumpName : "now");
        if (FILE* f = OpenOut(leaf, "a")) {
            WriteDump(f, g_attemptTick, n);
            std::fclose(f);
        }
        Logger::Info("Coop: hash - the elements of level tick %u dumped into %s%s.", g_attemptTick, g_dir, leaf);
    }
}

// ---- "co" verbs (the harness's thread) ------------------------------------------------------------------------------
// coop_test's "co rec NAME" / "co play NAME [TAG] [cam=rec|local]": the same reading of the arguments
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
    Lock lock;
    EndSessionLocked("a new session was armed");
    std::snprintf(g_name, sizeof(g_name), "%s", name);
    std::snprintf(g_tag, sizeof(g_tag), "%s", play ? tag : "rec");
    g_mode = S_ARMED;
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    // coop_test's session verbs: seen, not answered (coop_test answers them)
    if (!std::strcmp(verb, "rec") || !std::strcmp(verb, "play")) {
        ObserveArm(verb[0] == 'p', args);
        return false;
    }
    if (!std::strcmp(verb, "stop")) {
        Lock lock;
        EndSessionLocked("co stop");
        return false;
    }
    if (!std::strcmp(verb, "hashhelp")) {
        std::snprintf(out, size, "ok co hash | co dump [NAME] | co dumpevery N | co randlog shared|all - and with co rec / co play the "
                                 "files coop_<s>_<tag>_hash.txt, _rand.txt, _dump.txt");
        return true;
    }
    if (!std::strcmp(verb, "hash")) {
        Describe(out, size);
        return true;
    }
    if (!std::strcmp(verb, "dump")) {
        char name[32] = {};
        if (*args && (std::sscanf(args, "%31s", name) != 1 || !ValidName(name))) { std::snprintf(out, size, "err usage: co dump [NAME]"); return true; }
        {
            Lock lock;
            std::snprintf(g_dumpName, sizeof(g_dumpName), "%s", name[0] ? name : "now");
            g_dumpReq = true;
        }
        std::snprintf(out, size, "ok the elements of the next tick -> %s", g_mode == S_ON ? "the session's dump file" : "coop_dump_<NAME>.txt");
        return true;
    }
    if (!std::strcmp(verb, "dumpevery")) {
        char* end = nullptr;
        const long v = std::strtol(args, &end, 10);
        if (end == args || v < 0 || v > 100000) { std::snprintf(out, size, "err usage: co dumpevery N (0 = on demand only)"); return true; }
        g_dumpEvery = static_cast<uint32_t>(v);
        std::snprintf(out, size, "ok element dumps every %ld ticks of a session%s", v, v ? "" : " (0: only co dump)");
        return true;
    }
    if (!std::strcmp(verb, "rawdump")) {
        // co rawdump off | ID[,ID..]: every tick of the session the raw bytes of these elements and their AI objects
        // (coop_<s>_<tag>_raw.txt) - to find the first field in which two runs part
        if (!std::strcmp(args, "off") || !*args) {
            g_rawCount = 0;
            std::snprintf(out, size, "ok raw dumps off");
            return true;
        }
        uint32_t ids[8] = {};
        int n = 0;
        const char* p = args;
        while (*p && n < 8) {
            char* end = nullptr;
            const unsigned long v = std::strtoul(p, &end, 10);
            if (end == p) break;
            ids[n++] = static_cast<uint32_t>(v);
            p = end;
            while (*p == ',' || *p == ' ') ++p;
        }
        if (!n) { std::snprintf(out, size, "err usage: co rawdump off | ID[,ID..] (element ids)"); return true; }
        Lock lock;
        for (int k = 0; k < n; ++k) g_rawIds[k] = ids[k];
        g_rawCount = n;
        std::snprintf(out, size, "ok raw dumps of %d element(s) and their AI objects every tick of the session", n);
        return true;
    }
    if (!std::strcmp(verb, "randlog")) {
        if (!std::strcmp(args, "all")) g_randLocal = true;
        else if (!std::strcmp(args, "shared")) g_randLocal = false;
        else { std::snprintf(out, size, "err usage: co randlog shared|all"); return true; }
        if (g_mode == S_ON) Det::SetRandSink(&OnRand, g_randLocal);
        std::snprintf(out, size, "ok the rand file gets %s", g_randLocal ? "every call (local ones upper case)" : "the shared generator's calls");
        return true;
    }
    return false;
}
} // namespace

uint64_t Light() { return g_light; }
uint32_t LightTick() { return g_lightTick; }
bool Valid() { return g_valid; }

void DumpNext(const char* why) {
    Lock lock;
    std::snprintf(g_dumpName, sizeof(g_dumpName), "%s", (why && ValidName(why)) ? why : "now");
    g_dumpReq = true;
}

void Describe(char* out, size_t size) {
    const char* modes[] = { "off", "armed", "on" };
    const int m = g_mode;
    std::snprintf(out, size, "ok hash levelTick=%u light=%016llX all=%016llX humans=%016llX n=%d h=%d bad=%d noise=%08X valid=%d session=%s name=%s "
                             "tag=%s sessionTick=%u lines=%u dumps=%u dumpEvery=%u randlog=%s dir=%s",
                  g_lightTick, static_cast<unsigned long long>(g_light), static_cast<unsigned long long>(g_lastAll),
                  static_cast<unsigned long long>(g_lastHumans), g_lastN, g_lastHumansN, g_lastBad, g_lastNoise, g_valid ? 1 : 0,
                  modes[m >= 0 && m <= 2 ? m : 0], g_name[0] ? g_name : "-", g_tag[0] ? g_tag : "-", g_curTick, g_lines, g_dumps, g_dumpEvery,
                  g_randLocal ? "all" : "shared", g_dir);
}

bool Install() {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%stools\\out\\harness\\", exe);
    if (TestHarness::Enabled()) {
        // test mode: what "co dumpevery N" / "co rawdump IDS" would set, already for the session's tick 0 (the
        // laboratory sends its first "co" command only after the start of the mission)
        char v[128] = {};
        DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_DUMPEVERY", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) g_dumpEvery = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_RAWDUMP", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) {
            const char* p = v;
            int k = 0;
            while (*p && k < 8) {
                char* end = nullptr;
                const unsigned long id = std::strtoul(p, &end, 10);
                if (end == p) break;
                g_rawIds[k++] = static_cast<uint32_t>(id);
                p = end;
                while (*p == ',' || *p == ' ') ++p;
            }
            g_rawCount = k;
        }
        if (g_dumpEvery != 50 || g_rawCount) Logger::Warn("Coop: hash - TEST MODE: element dumps every %u ticks, raw dumps of %d element(s) (environment).", g_dumpEvery, g_rawCount);
    }
    Tick::AddStage(Tick::kCommands, "hash: the attempt's level tick", &StageAttempt, nullptr);
    Tick::AddStage(kStageSession, "hash: a test session starts (co rec / co play seen)", &StageSession, nullptr);
    Tick::AddStage(Tick::kHash, "hash: the light hash of tick T", nullptr, &StageHash);
    AddCommands("coop_hash", &Verbs);
    Logger::Info("Coop: hash - installed: the light hash after every engine tick (without the fade, the hover and the move flags); "
                 "test sessions' files in %s.", g_dir);
    return true;
}

} // namespace Coop::Hash
#endif
