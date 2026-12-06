#include "coop_hash.h"

#if SHERWOODFIX_COOP
#include "coop_cam.h"
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_tick.h"
#include "coop_view.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <share.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>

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
constexpr int kStageDeep = 860;                     // WP-12: after the barrier's 850 (it computes the tick's full hash first)
constexpr int kPassDeep = 630;                      // WP-12: loop pass - co deephash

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
uint32_t g_dataDumpTicks[4] = {};          // test: SHERWOODFIX_COOP_DATADUMP=T[,T..] (WP-INT-1)
int      g_dataDumpCount = 0;
constexpr uintptr_t kDataBeginDump = 0x006A6000, kDataEndDump = 0x006C35F8;   // Game.exe .data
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
FILE*    g_deepFile = nullptr;             // WP-12: coop_<s>_<tag>_deep.txt (co deepevery N)
uint32_t g_deepEvery = 0;
uint32_t g_deepLines = 0;
uint32_t g_deepCensusTick = 0xFFFFFFFFu;  // test: SHERWOODFIX_COOP_DEEPCENSUS=T - the census of session tick T
bool     g_keepSeed = false;               // test: SHERWOODFIX_COOP_KEEPSEED=1 - a test session does not reseed (WP-INT-1)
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
    for (FILE** f : { &g_hashFile, &g_randFile, &g_dumpFile, &g_rawFile, &g_deepFile }) {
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
        if (g_deepFile) std::fprintf(g_deepFile, "# end ticks=%u why=%s deep lines=%u\n", g_curTick + 1, why, g_deepLines);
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
        if (g_deepEvery) {
            std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_deep.txt", g_name, g_tag);
            g_deepFile = OpenOut(leaf, "w");
            if (g_deepFile) std::fprintf(g_deepFile, "# coop_hash '%s' tag %s: the full hash (RHEngine::Serialize, masked) after every %u-th tick: "
                                                     "<tick> <total> core= stream= cam= w= b= mw= mb= seq=before/after side= rand= skips= 8e= seg=sound/minimap/ground unseg= ms=\n",
                                         g_name, g_tag, g_deepEvery);
        }
        g_deepLines = 0;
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
    // the session's seed: the shared generator's state at tick 0 (coop_test wrote its kSeed at the stage before);
    // WP-INT-1 (test): SHERWOODFIX_COOP_KEEPSEED=1 keeps the state the epoch began with (a SYNC's seed) - a recording
    // inside a lockstep epoch then plays the very game the session plays without one
    if (!g_keepSeed) Det::SetSessionSeed(Det::SessionSeed());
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
        // WP-INT-1 (test): SHERWOODFIX_COOP_DATADUMP=T[,T..] - Game.exe's .data after session tick T, raw, into
        // coop_<s>_<tag>_data<T>.bin (state outside the serialized world: two processes compared byte by byte)
        for (int k = 0; k < g_dataDumpCount; ++k) {
            if (g_dataDumpTicks[k] != g_curTick) continue;
            char leaf[96];
            std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_data%u.bin", g_name, g_tag, g_curTick);
            if (FILE* f = OpenOut(leaf, "wb")) {
                std::fwrite(reinterpret_cast<const void*>(kDataBeginDump), 1, kDataEndDump - kDataBeginDump, f);
                std::fclose(f);
            }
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

// ---- the light STATE hash now (WP-12: the barrier) -----------------------------------------------------------------
uint64_t LightNowImpl(uint8_t* E, int* nOut) {
    if (nOut) *nOut = 0;
    if (!E) return 0;
    const int n = CollectElements(E);
    if (n < 0) return 0;
    uint64_t all = 0;
    for (int i = 0; i < n; ++i) {
        ElemInfo info{};
        if (ReadElement(g_el[i], info)) all += Mix(info.h);
    }
    const uint32_t hr = Det::SharedState();
    uint32_t ctr[2] = {};
    ReadMem(kAddrCtrElements, &ctr[0], 4);
    ReadMem(kAddrCtrOrders, &ctr[1], 4);
    Fnv f;
    f.Add(&all, 8);
    f.Add(&hr, 4);
    f.Add(ctr, 8);
    f.Add(&n, 4);
    if (nOut) *nOut = n;
    return f.h;
}

// ==== the FULL hash (WP-12; see coop_hash.h) ==========================================================================
constexpr uintptr_t kAddrRawBlock   = 0x005F52B0;   // archive raw block: thiscall(ar, const void* p, uint32 n), ret 8 -> 0 / < 0
constexpr uintptr_t kAddrEngSer     = 0x004C4570;   // RHEngine::Serialize: thiscall(E, archive*), ret 4 -> al
constexpr uintptr_t kSerBegin = 0x004C4570, kSerEnd = 0x004C6040;   // its body (return addresses into it = its calls)
constexpr uintptr_t kAddrCrtFopen   = 0x00643C43;   // the game's CRT: fopen(name, mode), cdecl
constexpr uintptr_t kAddrCrtFtell   = 0x00643A8F;   // ftell(FILE*), cdecl
constexpr uintptr_t kAddrCrtFseek   = 0x006439D6;   // fseek(FILE*, long, int), cdecl
constexpr uintptr_t kAddrApply51    = 0x004C02D0;   // thiscall(E) -> al: [el+0x8E] of the live list = [profile+0x51]
constexpr uintptr_t kAddrProfileSlot = 0x006C0E70;  // the profile: [0x006C0E48 + 0x28] (getter 0x0055DBB0)
constexpr uintptr_t kAddrSaveFlag   = 0x006C0A86;   // zeroed by Serialize (0x004C4592)
constexpr uintptr_t kAddrAiSeed     = 0x006C0784;   // the save's seed (0x00414AB8 time() -> 0x004148B0 -> here)
constexpr uintptr_t kAddrLoadList   = 0x006C0FE8;   // a std::list the save branch erases (0x004C56F2..0x004C5717): head +4, size +8, flag +0x10
constexpr uintptr_t kAddrCtrGrid    = 0x006C0BCC;   // the id counter of class 0x00678B54 (0x00520AE0): RHFastFindGrid's Serialize
                                                    // makes one such object (0x004F97A8) - every save / full hash counts it up
constexpr uintptr_t kDataBegin = 0x006A6000, kDataEnd = 0x006C35F8;   // Game.exe .data (the side-effect check)
constexpr int kESize = 0x4DA0, kGameSize = 0x3560, kTrSize = 0xAC;
constexpr int kSeqMgr = 0x43F8, kSeqMgrSize = 0x28;     // RHSequenceManager in E (its count: u16 at +0xC)
// the body's calls (return addresses) whose writes are masked as a whole, or tell what they are
constexpr uint32_t kRetSound = 0x004C4C2B, kRetElements = 0x004C4C48, kRetArmed = 0x004C4CBF, kRetMinimap = 0x004C4E8A,
                   kRetGround = 0x004C56B4, kRetTwoClick = 0x004C5FE1;
constexpr uint32_t kRetFlagA = 0x004C5BB5, kRetFlagB = 0x004C5C00;   // the waiting order's flag byte (E+0x45AC), a stack byte
// two-argument calls of the body whose field is masked - references written as ids (0x004C3E70, 0x004C3AF0, 0x0058B7C0):
// E+0x471C, E+0x4720 (F: the armed action), E+0xD8 (B), E+0xD4 (F), E+0x4D94 (F), E+0x45AC (B: the waiting order, twice)
constexpr uint32_t kRetMaskedRefs[] = { 0x004C4CCE, 0x004C4CDD, 0x004C568D, 0x004C569C, 0x004C5FF0, 0x004C5BE2, 0x004C5C88 };
bool IsMaskedRef(uint32_t ret) {
    for (uint32_t r : kRetMaskedRefs) if (r == ret) return true;
    return false;
}
// single write sites (the immediate return address) whose bytes are drawing state: RHTitbits' records (0x005C3A60
// copies each to the stack) - +0x24 written and read only between the ticks by the drawing (traps: 0x005C7391,
// 0x005C7512, 0x005C8A8C, 0x005C8C23 from 0x004C92DE). (+0x0A is the tick's: RHTitbits::Update 0x005C7AC0 counts it,
// 0x005C7F0C / 0x005C7F35.) And the PCs' [pc+0x604] (written at 0x00493EB3): the selection fade's "started" flag - the
// PC's draw 0x00491570 sets it (0x0049160B / 0x0049162C) and is its only reader (0x0049161C); the barrier's census.
constexpr uint32_t kRetMaskedSites[] = { 0x005C3C22, 0x005C3C38, 0x00493EB8 };
// RHTitbits' list: the drawing SORTS it every frame (0x004D0C4E -> 0x005C73A5 relinks the nodes: 0x005C8A11, 0x005C8C11,
// 0x005C8D07 - traps, window L), so its order before the next tick depends on the frames drawn. Its records are hashed
// one by one and summed (order-independent): a record starts with the write returning to 0x005C3BB4 and ends with the
// third write of 0x005DF510 (rec+0x1C Vec3; that third component is rec+0x24, the drawing's - masked there too).
// RHTitbits::Update 0x005C7AC0 (the tick) walks the list by index - whether the order changes what it does: [N].
constexpr uint32_t kRetTitbits = 0x004C56C0, kRetTitRec = 0x005C3BB4, kRetTitRecEnd = 0x005DF53C;
bool IsMaskedSite(uint32_t ret) {
    for (uint32_t r : kRetMaskedSites) if (r == ret) return true;
    return false;
}
// RAW POINTERS and garbage inside blocks (two instances at the same tick, census against census - N1 tick 20 / 600, N3
// tick 400, N4 tick 200: these bytes differ between processes, nothing else does): a 16-byte struct {Vec2, pointer, ..}
// written whole at 0x0048B939 (element +0x4DC: the pointer +0x4E4, set by 0x0048D0DE / 0x0048FC94), 0x0056DF81,
// 0x0040F1A3 and 0x004B761B; a human's +0x1D8 (the 28-byte block +0x1D0 at 0x00479FD7; the light hash has always skipped
// it); sequence elements: +0x3C (0x0058504B), +0x94 / +0x8C (0x00589945, 0x0058997C; +0x90 / +0x74 until WP-INT-1),
// 0x0058507C, the two pointers of the 12-byte block at 0x00586B3F; the padding of an AI record
// (0x00415008, a list at +0x34C of 0x004148B0's object: bytes 6..7). Their targets are not compared (a pointer -> id
// translation: [N]).
struct SiteCut { uint32_t ret; uint32_t a, b; };
constexpr SiteCut kSiteCuts[] = {
    { 0x0048B93E, 8, 12 }, { 0x0056DF86, 8, 12 }, { 0x0040F1A8, 8, 12 }, { 0x004B7620, 8, 12 }, { 0x00479FDC, 8, 12 },
    { 0x00585050, 0, 4 },  { 0x0058994A, 0, 4 },  { 0x00589981, 0, 4 },
    // (WP-INT-1: +0x90 / +0x74 of the sequence elements, 0x005899B8 / 0x00589A23, are no longer cut - they were not
    // pointers but u16 fields nine of the ten constructors never set, and the AI reads +0x90 (0x004165E0); coop_det
    // makes both 0 before every constructor, so the core sees them again)
    { 0x00585081, 0, 4 },  { 0x00586B44, 0, 12 }, { 0x0041500D, 6, 8 },   // 0x00586B3F: three pointers (WP-12b: +0 too)
    // WP-12b: the NPC block +0x654 (0x90 B, 0x0048B8E3) holds the POINTER +0x6BC (the object 0x004C3A10 writes as an id
    // right after it, 0x0048B929): its bytes +0x68..+0x6B differed between two processes whose heaps differ (5 ms ticks)
    { 0x0048B8E8, 0x68, 0x6C },
    // ... and the u16 +0x4EA of the 16-byte block +0x4DC (0x0048B939): no reader in Game.exe (only the constructor's write
    // 0x0048F892) - heap garbage in elements made after the load (0x0BB2 / 0x0AC2 between two processes)
    { 0x0048B93E, 14, 16 },
    // ... and the u16 +0x10 of an AI record (0x0040F4F2, RHartificialintelligence.cpp): the tick fills the record with a
    // copy of a 0x2C-byte stack struct (0x0044D834 rep movsd) whose +0x10 is never set - stack bytes the frames left;
    // no reader (write trap on it, ticks 300-649 of N1: only that copy and the hash)
    { 0x0040F4F7, 0, 2 },
    // ... and the u16 +0x02 of a path request (0x0055B089, RHPathFinder's queue: +0x00 its kind, then +0x04, +0x10 ...):
    // no access to it in Game.exe's path code, different between two processes with every other byte equal
    { 0x0055B08E, 0, 2 },
    // WP-INT-1 (docs\coop\WP-22.md §5 item 1, level HE): the u16 +0x0E of the same 16-byte {Vec2, pointer, ..} block
    // written whole at 0x0056DF81 (its +0x08 is cut above) - heap garbage in some elements ("le" / 0x001A between two
    // processes: el109, el160, el161), as +0x0E of 0x0048B939's block
    { 0x0056DF86, 14, 16 },
    // ... and the byte [obj+0x38] of class 0x00678B54's objects (constructor 0x00520AE0), serialized at 0x0052185F and,
    // for the sub-objects, at 0x00521AB0: 0x30 against 0xC0 / 0xB0 between two processes in HE (el161, el165) with
    // every other byte equal and the light hash equal in every tick - uninitialised in the objects of that path
    { 0x00521864, 0, 1 }, { 0x00521AB5, 0, 1 },
    // R25 (docs\coop\R25.md; WP-61 §5): a type-1 RHStimulus (serializer 0x0040F090, case 0x0040F19E) - the u16 +0x0E of its
    // 16-byte {Vec2, pointer, u16, ..} block written whole at 0x0040F1A3 (its +0x08 is cut above) and its u16 +0x16
    // (0x0040F2FF). The AI's last-stimulus record [ai+0x2B0] gets both with the 0x2C-byte copy 0x0044D834 of the message,
    // whose two fields its sender never sets - stack bytes the frames left (A 0x3514 / 0xED12, B 0x4813). No reader: a
    // read / write trap on the record (el51+0x1E18.., WP-61 c1 ticks 0-1543 at both) saw only that copy, the hash and the
    // SYNC's save; the copying function's own test of the record, 0x0040F840, reads +0x00 / +0x04 / +0x10 / +0x1C / +0x20
    // of type 1, never +0x0E / +0x16
    { 0x0040F1A8, 14, 16 }, { 0x0040F304, 0, 2 },
    // LAN5 (docs\coop\LAN5.md; risk R25; LAN test of 2026-12-06, tick 3625 of HB): the AI's remembered point, the Vec2 [ai+0xF4] (with
    // its "valid" byte +0xFD), serialized at 0x004159D5 / 0x00415A0C (RHartificialintelligence.cpp). The message kind 0x16
    // handler 0x0040D32D stores the message's first 8 bytes there as x, y - but its only sender, the alarm relay 0x004235A0,
    // puts the SENDER ELEMENT'S POINTER at +0x00 and leaves +0x04 unset (stack bytes): heap addresses as floats, ~1e-30
    // (A 0x0E0F2848 / 0x0D21E8D0, B 0x0AB934A8 / 0x03A35370), i.e. a point at the map's corner for both machines - the
    // census 50 ticks later differed in nothing else
    { 0x004159DA, 0, 4 }, { 0x00415A11, 0, 4 },
};
void Append(char* out, size_t size, size_t& pos, const char* fmt, ...);
const uint8_t kPrologRaw[] = { 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x06 };
// RHEngine::Serialize up to its last push: the body's ESP = entry - 0x64, so a call of the body with one argument (the
// archive) has [entry-0x6C] = its return address, [entry-0x68] = the archive; a call with two (the archive, a field)
// [entry-0x70] = return, [entry-0x6C] = archive, [entry-0x68] = the field
const uint8_t kPrologEngSer[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0xFE, 0xC1, 0x65, 0x00, 0x50, 0x64, 0x89, 0x25,
                                  0x00, 0x00, 0x00, 0x00, 0x83, 0xEC, 0x48, 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x64, 0x33, 0xDB, 0x57 };
const uint8_t kPrologApply51[] = { 0x53, 0x56, 0x8B, 0xF1, 0x57, 0xB9, 0x48, 0x0E, 0x6C, 0x00 };

struct Range { uint16_t a, b; };   // [a, b)
// E: kept out of the full hash (docs\coop\WP-30b.md §3.6; WP-11c §8). B = the session camera block (its values: Cam::Session)
const Range kEMask[] = {
    {0x006C, 0x0075},   // F: +0x6C, +0x72 / +0x73 (the frame), +0x74
    {0x0088, 0x0094},   // F: dragging +0x88..+0x8A, +0x8C, +0x90
    {0x00C4, 0x00D0},   // L: the zone under the local pointer (ScreenToWorld)
    {0x00D4, 0x00DC},   // F +0xD4 (whose vision cone), B +0xD8 (the followed element)
    {0x45AC, 0x45B6},   // B: the waiting camera order +0x45AC, +0x45B0, +0x45B4
    {0x4718, 0x4728},   // B +0x4719 (follow); F the armed action +0x471A..+0x4727 (+0x471C, +0x4720, object +0x4724)
    {0x4738, 0x4780},   // L camera +0x4738, view copy +0x4740, zoom +0x475C / +0x4760, zoom animation +0x4768..; B +0x4748, +0x4750, +0x4758, +0x4764, +0x476C, +0x477C
    {0x4780, 0x48C0},   // L + W: the raw block 0x140 B (scroll, flags, speeds, the zoom animation's surfaces +0x4788 / +0x478C)
    {0x48C0, 0x48D4},   // L: +0x48C0, +0x48D0
    {0x4D85, 0x4D86},   // F: the two-click action
    {0x4D88, 0x4D98},   // F: its state (+0x4D94 its element)
};
const Range kGameMask[] = { {0x3558, 0x355A} };                    // RHGame: HUD buttons toggled by a dialog's animation
const Range kElMask[] = { {0x70, 0x72}, {0xA0, 0xA6} };             // the move flags, the hover marks (drawing)
const Range kHumanMask[] = { {0x480, 0x484}, {0x488, 0x48B}, {0x48C, 0x490} };   // the selection fade (drawing)
// CONTESTED fields: written by the drawing between the ticks AND read by the tick - in the full hash ("total"), kept
// out of its "core" (WP-12's barrier found them; docs\coop\WP-12.md §4):
//  * the element's sprite object S = [el+0x50]: S+0x193 (frame data valid), S+0x19A / S+0x19C, the rectangle S+0x1A0
//    (0x006079C0, serialized by 0x00607C70 from 0x005B62B4) and S+0x18A - set by 0x005BBA00, which the draw functions
//    of NPCs / soldiers (0x00486CD9) and of PCs (0x0049184E) call; the tick's per-pixel hit test 0x005B9E30 (slot +0x18,
//    called from 0x00470D9D, 0x00483280, 0x0048AFF9 ...) reads S+0x193 (0x005B9FAC), S+0x19A / S+0x19C (0x005BA1F4)
//  * RHTitbits (the whole segment): the drawing re-sorts the list (below) and 0x005C3FC0 (from the titbits' draw
//    0x005C73E0) writes the records' +0x06 / +0x08 / +0x0A, which RHTitbits::Update 0x005C7AC0 (in the tick) counts
const Range kSpriteContested[] = { {0x193, 0x194}, {0x1A0, 0x1B1} };
// WP-12b: the sprite bytes only the drawing reads - LOCAL, kept out of the full hash (docs\coop\WP-12b.md §2): S+0x18A
// (0x005BB5F0: the last frame event the draw functions fired - a latch per drawn frame), S+0x192 (drawn at least once; no
// reader), S+0x19A..0x19D (the drawn frame's size: the drawing's 0x005BA130). S+0x193 and the rectangle S+0x1A0 are
// contested and set canonically by coop_contest before the phases.
const Range kSpriteMask[] = { {0x18A, 0x18C}, {0x192, 0x193}, {0x19A, 0x19E} };
// G0 (H0 for SYNC): S+0x184 (u16, the sprite's current animation frame, written 0x005B5F0B) of a few sprites is left
// different by the load path - in place (the same RHGame) / through a new RHGame (docs\coop\WP-13.md §4.3: the only
// difference of H0's core) - and tick 0 sets it again before anything reads it (the replays: the light hash, rand()
// and the full hash's core equal from tick 0). Out of H0 only (DeepLoad); the hash after a tick keeps it.
const Range kSpriteLoadMask[] = { {0x184, 0x186} };
bool g_loadMask = false;   // set by DeepLoad() for its one hash
// WP-12b: RHTitbits' records whose +0x06 (animation) / +0x08 (frame) / +0x0A (sub-step) are the drawing's - kinds 1, 2,
// 13 (0x005C675F) and 14 (0x005C67C1) step them per drawn frame when on screen, kind 9 (0x005C4FFF) chooses them and
// RHTitbits::Update only cycles them (0x005C7EFA); nothing else reads them. Other kinds' +0x08 is a lifetime counter of
// the tick (removal, rand()) that no drawing writes - hashed.
constexpr uint32_t kTitLocalKinds = (1u << 1) | (1u << 2) | (1u << 9) | (1u << 13) | (1u << 14);
constexpr uint32_t kRetTitA = 0x005C3BCA, kRetTit8 = 0x005C3BE0, kRetTit6 = 0x005C3BF6;   // record +0x0A, +0x08, +0x06
// a write is a field of the element whose base is the nearest below it only inside the element's own memory: every
// element has >= 0xA8 bytes (its Serialize writes +0xA6), every human >= 0x498 (+0x497), every sprite >= 0x1E8 (its
// serializer writes +0x1E4) - so the masks above are exact
constexpr uint32_t kElExact = 0xA8, kHumanExact = 0x498, kSpriteExact = 0x1E8;

bool EMasked(uint32_t off) {
    for (const Range& r : kEMask) if (off >= r.a && off < r.b) return true;
    return false;
}

struct Part { uint32_t key, bytes; uint64_t h; };
constexpr int kMaxParts = 12000;
Part g_parts[2][kMaxParts];
int  g_nParts[2] = {};
bool g_partsOver[2] = {};

uint8_t* g_dEl[kMaxElements];
uint32_t g_dId[kMaxElements];
uint8_t  g_dHuman[kMaxElements];
int      g_dN = 0;
uint8_t* g_dSpr[kMaxElements];            // the elements' sprite objects, sorted
uint32_t g_dSprId[kMaxElements];
int      g_dSprN = 0;

struct DeepRun {
    uint8_t* E;
    uint8_t* game;
    uint64_t h;
    uint64_t core;                        // without RHTitbits and the contested sprite fields
    uint32_t writes, bytes, mWrites, mBytes, cover8E, seg[3], unseg;
    uint32_t aiCanon;                     // WP-12b: AI program counters hashed in the canonical form
    uint32_t titKind;                     // WP-12b: the kind of the titbit record being written
    bool     inTit, inRec;                // inside RHTitbits' segment / one of its records
    uint64_t recH, titSum;
    uint32_t titRecs;
    int      slot, curEl;
    uint32_t curKey;
    Part*    cur;
    FILE*    census;
};
DeepRun g_run;
volatile bool g_running = false;
uintptr_t g_serEntry = 0;                 // ESP at the entry of RHEngine::Serialize while our hash runs
uintptr_t g_serFn = kAddrEngSer;
alignas(16) uint8_t g_ar[0x60];           // our archive (write mode, version 0x30, the FILE = NUL of the game's CRT)
alignas(16) uint8_t g_trCopy[kTrSize + 4];   // the world translator's copy in E+0x68 for the call
uint32_t g_fakeNode[4][3];                // empty std::list sentinels (next = prev = itself)
void*    g_nul = nullptr;
bool     g_deepOk = false;                // the hook and the prologue check passed
bool     g_apply51Ok = false;
uint8_t  g_eBefore[kESize];
uint8_t  g_gBefore[kGameSize];
uint8_t  g_dataBefore[kDataEnd - kDataBegin];
bool     g_gameSaved = false;
struct Saved { uint8_t flag, loadFlag; uint32_t aiSeed, loadHead, loadSize, ctrGrid; } g_saved;
uint32_t g_dataChanged[16];               // .data dwords the last hash changed (after the put-back), for the log
uint32_t g_dataInput = 0, g_dataSeqStl = 0;   // WP-LAN-3: ... of them the input thread's queues / the sequences' STL nil node
int      g_dataChangedN = 0;
uint32_t g_sideOff[4];
uint32_t g_deepCount = 0, g_deepFails = 0;
double   g_deepMsSum = 0, g_deepMsMax = 0;
uint32_t g_cacheAttempt = 0xFFFFFFFFu;
DeepInfo g_cacheInfo;
bool     g_cacheOk = false;

using PFN_Raw = int(__fastcall*)(uint8_t* ar, void* edx, const uint8_t* p, uint32_t n);
PFN_Raw o_Raw = nullptr;
using PFN_Fopen = void*(__cdecl*)(const char*, const char*);
using PFN_Ftell = long(__cdecl*)(void*);
using PFN_Fseek = int(__cdecl*)(void*, long, int);
using PFN_Apply51 = uint8_t(__thiscall*)(void* e);

void MakeEmpty(uint32_t* node) {
    node[0] = node[1] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(node));
    node[2] = 0;
}

inline void Feed(uint64_t& h, const uint8_t* p, uint32_t n) {
    while (n >= 8) {
        uint64_t w;
        std::memcpy(&w, p, 8);
        h = (h ^ w) * 0x100000001B3ULL;
        h ^= h >> 31;
        p += 8;
        n -= 8;
    }
    while (n) { h = (h ^ *p) * 0x100000001B3ULL; ++p; --n; }
}

int FindIn(uint8_t* const* arr, int n, const uint8_t* p) {   // the entry with the largest base <= p (-1: none)
    int lo = 0, hi = n - 1, best = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (arr[mid] <= p) { best = mid; lo = mid + 1; } else hi = mid - 1;
    }
    return best;
}
int FindElement(const uint8_t* p) { return FindIn(g_dEl, g_dN, p); }

const char* SegName(uint32_t key) {
    switch (key) {
    case kRetSound: return "sound";
    case kRetElements: return "elements";
    case kRetArmed: return "armed";
    case kRetMinimap: return "minimap";
    case kRetGround: return "groundmarks";
    case kRetTwoClick: return "twoclick";
    case 0x004C4C1F: return "briefings";
    case 0x004C4C34: return "translator";
    case 0x004C4C40: return "RHGame";
    case 0x004C4C54: return "fastfind";
    case 0x004C4C8A: return "translator2";
    case 0x004C4C96: return "hiking";
    case 0x004C56A8: return "sequences";
    case 0x004C56C0: return "titbits";
    case 0x004C5726: return "scripts";
    case 0x004C5CA4: return "aistatic";
    case 0x004C5D0B: return "paths";
    case 0x004C5D26: return "missionstat";
    default: return nullptr;
    }
}

// the end of RHTitbits' segment: the sum of its records' hashes (and their count) into the stream's hash
void FinishTitbits(DeepRun& d) {
    if (d.inRec) { d.titSum += Mix(d.recH); d.inRec = false; }
    Feed(d.h, reinterpret_cast<const uint8_t*>(&d.titSum), 8);
    Feed(d.h, reinterpret_cast<const uint8_t*>(&d.titRecs), 4);
    d.inTit = false;
    d.titSum = 0;
    d.titRecs = 0;
}

uintptr_t g_lastAi = 0;   // WP-12b: the AI object whose flag +0x70 was written last (0x0041531D)
bool g_aiCanon = true;    // WP-12b: the canonical AI program counter (test: SHERWOODFIX_COOP_AIPC=raw - as the game writes it)
bool g_sprLocal = true;   // WP-12b: the sprites' LOCAL bytes out of the hash (test: SHERWOODFIX_COOP_HASHLOCAL=off - as in WP-12)
bool g_titLocal = true;   // WP-12b: the drawing kinds' titbit animation fields out of the hash (the same switch)
// The AI's program counter [ai+0x78] is a pointer into the command list of a waypoint of its RHPath ([ai+0x34]; the
// waypoints [path+4] .. [path+8], each with its commands at [wp+0x74]); its status [ai+0x30] (RHPath::SerializeStatus
// 0x00550990) holds the current waypoint's index. 0x00415403 writes (u16)(pc - [current waypoint+0x74]) - while the AI
// walks to its next waypoint the counter still points into the LAST one's commands, and the difference is a distance
// between two heap blocks (WP-12's "the AI's program counter depends on the frame count" at 5 ms: a hash artefact).
// The hash takes instead the waypoint whose script holds the counter (its size: [wp+0x70]) and the offset in it, or the
// counter itself when it is no pointer (< 0x10000: a raw offset - e.g. after a load before the AI runs again).
// The interpreter 0x00410010 runs only while the count of command bytes left [ai+0x7C] (i16) is > 0 (0x0041004B) - with
// it at 0 the counter is never read until a new command list sets both again: the counter is then no state at all.
struct AiPcInfo { uint32_t pc, base, k, off, n; int16_t left; bool found; };
bool AiPc(const uint8_t* ai, AiPcInfo& o) {
    o = AiPcInfo{};
    __try {
        o.pc = *reinterpret_cast<const uint32_t*>(ai + 0x78);
        o.left = *reinterpret_cast<const int16_t*>(ai + 0x7C);
        const uint8_t* path = *reinterpret_cast<const uint8_t* const*>(ai + 0x34);
        const uint8_t* const* wb = *reinterpret_cast<const uint8_t* const* const*>(path + 4);
        const uint8_t* const* we = *reinterpret_cast<const uint8_t* const* const*>(path + 8);
        o.base = *reinterpret_cast<const uint32_t*>(wb[ai[0x30]] + 0x74);
        // the waypoint whose script (malloc'd [wp+0x74], its size the u16 [wp+0x70]: 0x00551D56..0x00551D71) holds the
        // counter (0x0041139D..0x00411438: a block [u16 len][commands] inside it - the counter = block + 2, left = len)
        if (we >= wb && we - wb <= 1024) {
            o.n = static_cast<uint32_t>(we - wb);
            for (uint32_t k = 0; k < o.n && !o.found; ++k) {
                if (!wb[k]) continue;
                const uint32_t b = *reinterpret_cast<const uint32_t*>(wb[k] + 0x74);
                const uint32_t sz = *reinterpret_cast<const uint16_t*>(wb[k] + 0x70);
                if (b && o.pc >= b && o.pc - b < sz) { o.k = k; o.off = o.pc - b; o.found = true; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// one raw block of our archive (inside RHEngine::Serialize; game thread)
void OnRawWrite(const uint8_t* p, uint32_t n, uintptr_t ret0) {
    DeepRun& d = g_run;
    ++d.writes;
    d.bytes += n;
    const bool inBody = ret0 >= kSerBegin && ret0 < kSerEnd;
    // the body's call we are in: its return address sits right above its arguments - [entry-0x68] for a call
    // without stack arguments, [entry-0x6C] with one (the archive), [entry-0x70] with two (the archive, a field).
    // Arguments are data (a callee may reuse its argument slots, so they are not checked), never code of the body.
    uint32_t seg1 = 0, seg2 = 0;
    const uint32_t field2 = 0;
    if (!inBody && g_serEntry) {
        const uint32_t* sp = reinterpret_cast<const uint32_t*>(g_serEntry - 0x70);
        if (sp[2] >= kSerBegin && sp[2] < kSerEnd) seg1 = sp[2];
        else if (sp[1] >= kSerBegin && sp[1] < kSerEnd) seg1 = sp[1];
        else if (sp[0] >= kSerBegin && sp[0] < kSerEnd) seg2 = sp[0];
    }
    const uintptr_t E = reinterpret_cast<uintptr_t>(d.E);
    bool masked = false;
    if (seg1 == kRetSound) { masked = true; ++d.seg[0]; }
    else if (seg1 == kRetMinimap) { masked = true; ++d.seg[1]; }
    else if (seg1 == kRetGround) { masked = true; ++d.seg[2]; }
    else if (seg1 == kRetArmed || seg1 == kRetTwoClick) masked = true;
    else if (seg2 && IsMaskedRef(seg2)) masked = true;
    else if (inBody && (ret0 == kRetFlagA || ret0 == kRetFlagB)) masked = true;
    else if (IsMaskedSite(static_cast<uint32_t>(ret0))) masked = true;
    if (!inBody && !seg1 && !seg2) ++d.unseg;
    // RHTitbits: order-independent records
    const bool tit = seg1 == kRetTitbits;
    if (d.inTit && !tit) FinishTitbits(d);
    bool endRec = false;
    if (tit) {
        d.inTit = true;
        if (ret0 == kRetTitRec) {
            if (d.inRec) d.titSum += Mix(d.recH);
            d.recH = 1469598103934665603ULL;
            d.inRec = true;
            ++d.titRecs;
            d.titKind = n >= 4 ? *reinterpret_cast<const uint32_t*>(p) : 0xFFFFFFFFu;
        }
        if (ret0 == kRetTitRecEnd) { masked = true; endRec = true; }
        // WP-12b: a drawing kind's animation fields
        if (g_titLocal && d.inRec && d.titKind < 32 && ((kTitLocalKinds >> d.titKind) & 1u) &&
            (ret0 == kRetTitA || ret0 == kRetTit8 || ret0 == kRetTit6)) masked = true;
    }

    struct Cut { uint32_t a, b; } cuts[8], ccuts[8];   // masked (out of everything) / contested (out of the core)
    int nc = 0, ncc = 0;
    const uintptr_t up = reinterpret_cast<uintptr_t>(p);
    int exact = -1, exactSpr = -1;
    char cls = '?';
    uint32_t clsOff = 0;
    auto cut = [&](const Range* r, size_t nr, uint32_t off) {
        for (size_t i = 0; i < nr && nc < 8; ++i) {
            const uint32_t a = r[i].a > off ? r[i].a : off;
            const uint32_t b = r[i].b < off + n ? r[i].b : off + n;
            if (a < b) cuts[nc++] = { a - off, b - off };
        }
    };
    auto ccut = [&](const Range* r, size_t nr, uint32_t off) {
        for (size_t i = 0; i < nr && ncc < 8; ++i) {
            const uint32_t a = r[i].a > off ? r[i].a : off;
            const uint32_t b = r[i].b < off + n ? r[i].b : off + n;
            if (a < b) ccuts[ncc++] = { a - off, b - off };
        }
    };
    if (!masked) {
        if (up >= E && up < E + kESize) {
            cls = 'E';
            clsOff = static_cast<uint32_t>(up - E);
            cut(kEMask, std::size(kEMask), clsOff);
        } else if (d.game && up >= reinterpret_cast<uintptr_t>(d.game) && up < reinterpret_cast<uintptr_t>(d.game) + kGameSize) {
            cls = 'G';
            clsOff = static_cast<uint32_t>(up - reinterpret_cast<uintptr_t>(d.game));
            cut(kGameMask, std::size(kGameMask), clsOff);
        } else {
            const int el = FindElement(p);
            if (el >= 0) {
                const uint32_t off = static_cast<uint32_t>(up - reinterpret_cast<uintptr_t>(g_dEl[el]));
                if (off < (g_dHuman[el] ? kHumanExact : kElExact)) {
                    exact = el;
                    cls = 'e';
                    clsOff = off;
                    cut(kElMask, std::size(kElMask), off);
                    if (g_dHuman[el]) cut(kHumanMask, std::size(kHumanMask), off);
                    if (off <= 0x8E && 0x8E < off + n) ++d.cover8E;
                }
            }
            if (exact < 0) {
                const int s = FindIn(g_dSpr, g_dSprN, p);
                if (s >= 0) {
                    const uint32_t off = static_cast<uint32_t>(up - reinterpret_cast<uintptr_t>(g_dSpr[s]));
                    if (off < kSpriteExact) {
                        cls = 's';
                        clsOff = off;
                        exactSpr = s;
                        if (g_sprLocal) cut(kSpriteMask, std::size(kSpriteMask), off);
                        if (g_loadMask) cut(kSpriteLoadMask, std::size(kSpriteLoadMask), off);
                        ccut(kSpriteContested, std::size(kSpriteContested), off);
                    }
                }
            }
        }
    }
    if (!masked) {
        for (const SiteCut& sc : kSiteCuts) {
            if (sc.ret == static_cast<uint32_t>(ret0) && n >= sc.b && nc < 8) cuts[nc++] = { sc.a, sc.b };
        }
    }
    // sorted, overlaps merged
    for (int i = 1; i < nc; ++i) {
        for (int j = i; j > 0 && cuts[j].a < cuts[j - 1].a; --j) { const Cut t = cuts[j]; cuts[j] = cuts[j - 1]; cuts[j - 1] = t; }
    }
    if (nc > 1) {
        int m = 0;
        for (int i = 1; i < nc; ++i) {
            if (cuts[i].a <= cuts[m].b) { if (cuts[i].b > cuts[m].b) cuts[m].b = cuts[i].b; }
            else cuts[++m] = cuts[i];
        }
        nc = m + 1;
    }
    // WP-12b: the AI's program counter (0x00415403 writes (u16)([ai+0x78] - [program+0x74]); ai = the block of the flag
    // write 0x0041531D (ai+0x70) right before it)
    AiPcInfo ai{};
    bool aiKnown = false;
    uint8_t aiSub[12];
    if (ret0 == 0x00415322) g_lastAi = reinterpret_cast<uintptr_t>(p) - 0x70;
    else if (ret0 == 0x00415408 && n == 2 && g_lastAi) {
        aiKnown = AiPc(reinterpret_cast<const uint8_t*>(g_lastAi), ai);
        g_lastAi = 0;
        // the canonical form (see AiPc): no command left - no counter at all; a raw counter (no pointer) as it is; a
        // pointer - (the waypoint of the AI's path whose script holds it, the offset in that script), or "elsewhere"
        // (the counter may stay in an earlier script: N1's el81 every ~265 ticks 0x13D bytes before its current one in
        // one process, after it in another; el123's pointed at freed bytes with 6 commands "left")
        if (aiKnown && g_aiCanon) {
            uint16_t k, off = 0;
            if (ai.left <= 0) k = 0xFFFF;
            else if (ai.pc < 0x10000u) { k = 0xFFFE; off = static_cast<uint16_t>(ai.pc); }
            else if (ai.found) { k = static_cast<uint16_t>(ai.k); off = static_cast<uint16_t>(ai.off); }
            else k = 0xFFFD;
            std::memcpy(aiSub, &k, 2);
            std::memcpy(aiSub + 2, &off, 2);
            p = aiSub;
            n = 4;
            ++d.aiCanon;
        }
    }
    uint32_t cutBytes = 0;
    for (int i = 0; i < nc; ++i) cutBytes += cuts[i].b - cuts[i].a;
    if (d.census) {
        char what[48];
        if (cls == 'E') std::snprintf(what, sizeof(what), "E+%X", clsOff);
        else if (cls == 'G') std::snprintf(what, sizeof(what), "G+%X", clsOff);
        else if (cls == 'e') std::snprintf(what, sizeof(what), "el%u+%X", g_dId[exact], clsOff);
        else if (cls == 's') std::snprintf(what, sizeof(what), "spr%u+%X", g_dSprId[exactSpr], clsOff);
        else if (seg1 == kRetElements && d.curEl >= 0) {
            // WP-12b: the element being written, and where the block lies from its base when that is near (its sub-objects)
            const intptr_t rel = static_cast<intptr_t>(up) - reinterpret_cast<intptr_t>(g_dEl[d.curEl]);
            if (rel >= 0 && rel < 0x4000) std::snprintf(what, sizeof(what), "?@el%u+%X", g_dId[d.curEl], static_cast<unsigned>(rel));
            else std::snprintf(what, sizeof(what), "?@el%u", g_dId[d.curEl]);
        }
        else std::snprintf(what, sizeof(what), "?");
        char fld[24] = "-";
        if (seg2) std::snprintf(fld, sizeof(fld), "2arg%s", IsMaskedRef(seg2) ? "-masked" : "");
        (void)field2;
        const char* sn = SegName(seg1 ? seg1 : seg2);
        std::fprintf(d.census, "%06X seg=%06X%s%s f=%s %s n=%u %s", static_cast<unsigned>(ret0 & 0xFFFFFF), (seg1 ? seg1 : seg2) & 0xFFFFFF,
                     sn ? ":" : "", sn ? sn : "", fld, what, n, masked || cutBytes >= n ? "MASKED" : (cutBytes ? "cut" : "hashed"));
        if (cutBytes && cutBytes < n) std::fprintf(d.census, "(%u)", cutBytes);
        std::fputc(' ', d.census);
        // WP-12b: the bytes as hashed - a cut (masked) byte as "__", so that two censuses differ only where the hash does;
        // up to 256 bytes
        for (uint32_t i = 0; i < n && i < 256; ++i) {
            bool isCut = false;
            for (int c = 0; c < nc && !isCut; ++c) isCut = i >= cuts[c].a && i < cuts[c].b;
            if (isCut && !(masked || cutBytes >= n)) std::fputs("__", d.census);
            else std::fprintf(d.census, "%02X", p[i]);
        }
        if (aiKnown) std::fprintf(d.census, " pc=%08X base=%08X left=%d wp=%u/%u+%X%s", ai.pc, ai.base, ai.left, ai.k, ai.n, ai.off, ai.found ? "" : "?");
        if (n > 256) {
            // the whole block's FNV (the census shows 64 bytes)
            uint64_t bh = 1469598103934665603ULL;
            Feed(bh, p, n);
            std::fprintf(d.census, " ..%016llX", static_cast<unsigned long long>(bh));
        }
        std::fputc('\n', d.census);
    }
    if (masked || cutBytes >= n) {
        ++d.mWrites;
        d.mBytes += n;
        if (endRec && d.inRec) { d.titSum += Mix(d.recH); d.inRec = false; }
        return;
    }
    d.mBytes += cutBytes;
    // the part (diagnosis)
    uint32_t key;
    if (exact >= 0) { key = 0x80000000u | (g_dId[exact] & 0x7FFFFFFFu); d.curEl = exact; }
    else if (exactSpr >= 0) key = 0x40000000u | (g_dSprId[exactSpr] & 0x3FFFFFFFu);   // a sprite object's field
    else if (inBody) { key = static_cast<uint32_t>(ret0); d.curEl = -1; }
    else if (seg1 == kRetElements) key = d.curEl >= 0 ? (0x80000000u | (g_dId[d.curEl] & 0x7FFFFFFFu)) : seg1;
    else if (seg1) { key = seg1; d.curEl = -1; }
    else if (seg2) { key = seg2; d.curEl = -1; }
    else key = d.curKey;
    if (d.slot >= 0 && (key != d.curKey || !d.cur)) {
        if (g_nParts[d.slot] < kMaxParts) {
            d.cur = &g_parts[d.slot][g_nParts[d.slot]++];
            d.cur->key = key;
            d.cur->bytes = 0;
            d.cur->h = 1469598103934665603ULL;
        } else {
            g_partsOver[d.slot] = true;
            d.cur = nullptr;
        }
    }
    d.curKey = key;
    // the bytes outside the cuts, in order (the cut lists are sorted and disjoint)
    for (int i = 1; i < nc; ++i) {
        for (int j = i; j > 0 && cuts[j].a < cuts[j - 1].a; --j) { const Cut t = cuts[j]; cuts[j] = cuts[j - 1]; cuts[j - 1] = t; }
    }
    uint64_t& target = d.inRec ? d.recH : d.h;   // a titbit record's bytes go into its own hash
    uint32_t pos = 0;
    for (int i = 0; i <= nc; ++i) {
        const uint32_t end = i < nc ? cuts[i].a : n;
        if (end > pos) {
            Feed(target, p + pos, end - pos);
            if (d.cur) { Feed(d.cur->h, p + pos, end - pos); d.cur->bytes += end - pos; }
        }
        if (i < nc && cuts[i].b > pos) pos = cuts[i].b;
    }
    const uint32_t len = n - cutBytes;
    Feed(target, reinterpret_cast<const uint8_t*>(&len), 4);
    // the core: without RHTitbits and without the contested bytes (cuts and contested cuts together, in order)
    if (!tit) {
        Cut all[16];
        int na = 0;
        for (int i = 0; i < nc; ++i) all[na++] = cuts[i];
        for (int i = 0; i < ncc; ++i) all[na++] = ccuts[i];
        for (int i = 1; i < na; ++i) {
            for (int j = i; j > 0 && all[j].a < all[j - 1].a; --j) { const Cut t = all[j]; all[j] = all[j - 1]; all[j - 1] = t; }
        }
        uint32_t q = 0, kept = 0;
        for (int i = 0; i <= na; ++i) {
            const uint32_t end = i < na ? all[i].a : n;
            if (end > q) { Feed(d.core, p + q, end - q); kept += end - q; }
            if (i < na && all[i].b > q) q = all[i].b;
        }
        Feed(d.core, reinterpret_cast<const uint8_t*>(&kept), 4);
    }
    if (endRec && d.inRec) { d.titSum += Mix(d.recH); d.inRec = false; }
}

RawWatch g_rawWatch = nullptr;          // WP-13: coop_sync's watch during a load (SetRawWatch)

int __fastcall Hook_Raw(uint8_t* ar, void* edx, const uint8_t* p, uint32_t n) {
    if (ar != g_ar || !g_running) {
        const int r = o_Raw(ar, edx, p, n);
        if (g_rawWatch) g_rawWatch(p, n);
        return r;
    }
    OnRawWrite(p, n, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    *reinterpret_cast<uint32_t*>(ar + 0x0C) += n;      // the position, as the original keeps it
    *reinterpret_cast<int32_t*>(ar + 0x14) = 0;
    return 0;
}

uint8_t CallEngineSerialize(uint8_t* e, uint8_t* ar) {
    uint8_t r = 0;
    __asm {
        mov ecx, e
        mov eax, ar
        push eax
        lea edx, [esp - 4]
        mov g_serEntry, edx
        call dword ptr [g_serFn]
        mov r, al
    }
    g_serEntry = 0;
    return r;
}

bool GuardedSerialize(uint8_t* e, uint8_t* ar, uint8_t* result) {
    __try {
        *result = CallEngineSerialize(e, ar);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_serEntry = 0;
        return false;
    }
    return true;
}

int CollectDeep(uint8_t* E) {
    const int n = CollectElements(E);
    if (n < 0) return -1;
    int k = 0;
    for (int i = 0; i < n; ++i) {
        uint32_t type = 0, id = 0;
        if (!ReadMem(reinterpret_cast<uintptr_t>(g_el[i] + 4), &type, 4) || !ReadMem(reinterpret_cast<uintptr_t>(g_el[i] + 0xC), &id, 4)) continue;
        g_dEl[k] = g_el[i];
        g_dId[k] = id;
        g_dHuman[k] = (type & 7) == 4 ? 1 : 0;
        ++k;
    }
    g_dN = k;
    // the sprite objects [el+0x50], sorted by address (each with its element's id)
    int s = 0;
    for (int i = 0; i < k; ++i) {
        uint8_t* spr = nullptr;
        if (!ReadMem(reinterpret_cast<uintptr_t>(g_dEl[i] + 0x50), &spr, 4) || !spr) continue;
        int j = s++;
        while (j > 0 && g_dSpr[j - 1] > spr) { g_dSpr[j] = g_dSpr[j - 1]; g_dSprId[j] = g_dSprId[j - 1]; --j; }
        g_dSpr[j] = spr;
        g_dSprId[j] = g_dId[i];
    }
    g_dSprN = s;
    return k;
}

bool PrepareTranslator(const uint8_t* src) {
    __try {
        std::memcpy(g_trCopy, src, kTrSize);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    // its Reset (0x00547560, the end of its Serialize) empties two lists - the copy gets empty ones of its own:
    // +0x2C (head +0x30, size +0x34) and +0x5C (0x00610AC0: head +0x60, size +0x64)
    MakeEmpty(g_fakeNode[0]);
    MakeEmpty(g_fakeNode[1]);
    *reinterpret_cast<uint32_t*>(g_trCopy + 0x30) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeNode[0]));
    *reinterpret_cast<uint32_t*>(g_trCopy + 0x34) = 0;
    *reinterpret_cast<uint32_t*>(g_trCopy + 0x60) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeNode[1]));
    *reinterpret_cast<uint32_t*>(g_trCopy + 0x64) = 0;
    return true;
}

bool SaveAndSwap(uint8_t* E, uint8_t* game, uint32_t* seqBefore) {
    __try {
        std::memcpy(g_eBefore, E, kESize);
        g_gameSaved = false;
        if (game) { std::memcpy(g_gBefore, game, kGameSize); g_gameSaved = true; }
        std::memcpy(g_dataBefore, reinterpret_cast<const void*>(kDataBegin), kDataEnd - kDataBegin);
        g_saved.ctrGrid = *reinterpret_cast<const uint32_t*>(kAddrCtrGrid);
        g_saved.flag = *reinterpret_cast<const uint8_t*>(kAddrSaveFlag);
        g_saved.aiSeed = *reinterpret_cast<const uint32_t*>(kAddrAiSeed);
        g_saved.loadHead = *reinterpret_cast<const uint32_t*>(kAddrLoadList + 4);
        g_saved.loadSize = *reinterpret_cast<const uint32_t*>(kAddrLoadList + 8);
        g_saved.loadFlag = *reinterpret_cast<const uint8_t*>(kAddrLoadList + 0x10);
        *seqBefore = *reinterpret_cast<const uint16_t*>(E + kSeqMgr + 0xC);
        // the world translator's copy in E+0x68; the zoom flags at 0 (no cut of a zoom animation, 0x004C46C7); the
        // lists E+0x4AB0 (drawing's, 0x004C5D2D..0x004C5DC7) and 0x006C0FE8 (0x004C56F2) as empty sentinels: the save
        // branch frees their nodes
        *reinterpret_cast<uint32_t*>(E + 0x68) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_trCopy));
        E[0x4790] = 0;
        E[0x4791] = 0;
        MakeEmpty(g_fakeNode[2]);
        *reinterpret_cast<uint32_t*>(E + 0x4AB0) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeNode[2]));
        *reinterpret_cast<uint32_t*>(E + 0x4AB4) = 0;
        MakeEmpty(g_fakeNode[3]);
        *reinterpret_cast<uint32_t*>(kAddrLoadList + 4) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeNode[3]));
        *reinterpret_cast<uint32_t*>(kAddrLoadList + 8) = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void RestoreAfter(uint8_t* E, uint8_t* game, uint32_t* seqAfter, uint32_t* sideBytes) {
    *sideBytes = 0;
    __try {
        *seqAfter = *reinterpret_cast<const uint16_t*>(E + kSeqMgr + 0xC);
        // what the save branch writes (and what we swapped), as it was
        // (E+0x4694..0x469F: the cursor cache of RHTitbits' list, which its Serialize walks with 0x005C8E40)
        static const Range kPut[] = { {0x0068, 0x006C}, {0x00C4, 0x00D0}, {0x45AC, 0x45B0}, {0x4694, 0x46A0}, {0x4740, 0x4748},
                                      {0x4760, 0x4764}, {0x4768, 0x4769}, {0x4790, 0x4794}, {0x48C0, 0x48C1}, {0x48D0, 0x48D1},
                                      {0x4AB0, 0x4AC0} };
        for (const Range& r : kPut) std::memcpy(E + r.a, g_eBefore + r.a, r.b - r.a);
        *reinterpret_cast<uint8_t*>(kAddrSaveFlag) = g_saved.flag;
        *reinterpret_cast<uint32_t*>(kAddrAiSeed) = g_saved.aiSeed;
        *reinterpret_cast<uint32_t*>(kAddrCtrGrid) = g_saved.ctrGrid;
        *reinterpret_cast<uint32_t*>(kAddrLoadList + 4) = g_saved.loadHead;
        *reinterpret_cast<uint32_t*>(kAddrLoadList + 8) = g_saved.loadSize;
        *reinterpret_cast<uint8_t*>(kAddrLoadList + 0x10) = g_saved.loadFlag;
        // anything else? (the sequence manager excluded: 0x0058A430 removed the finished sequences)
        for (int i = 0; i < kESize; ++i) {
            if (E[i] == g_eBefore[i] || (i >= kSeqMgr && i < kSeqMgr + kSeqMgrSize)) continue;
            if (*sideBytes < 4) g_sideOff[*sideBytes] = static_cast<uint32_t>(i);
            ++*sideBytes;
        }
        if (game && g_gameSaved) {
            for (int i = 0; i < kGameSize; ++i) {
                if (game[i] == g_gBefore[i]) continue;
                if (*sideBytes < 4) g_sideOff[*sideBytes] = 0x10000u + static_cast<uint32_t>(i);
                ++*sideBytes;
            }
        }
        // Game.exe's .data: what else the call changed (the CRT's heap and FILE bookkeeping live there too)
        // WP-LAN-3 (the LAN test's "differ after it" lines, docs\coop\WP-LAN-3.md §2): two kinds are not the hash's -
        //  * 0x006C1220..0x006C127F and 0x006C1300..0x006C130F: SBInputThreadProc's event queues (0x005F0CB9: count
        //    [0x6C1268]++, flag [0x6C1270], the lock 0x6C1230) - the INPUT THREAD writes them while the hash runs;
        //  * 0x006C1030 / 0x006C1034: the MSVC STL tree's shared nil node of the sequence objects' map (_Nilrefs / _Nil:
        //    0x005865A0 ++, 0x00586790 --, freed at 0) - the bookkeeping of the finished sequences 0x0058A430 deletes (the
        //    one effect that stays, §4.3). Putting them back would leave a freed node in use - they are only counted.
        g_dataChangedN = 0;
        g_dataInput = 0;
        g_dataSeqStl = 0;
        const uint32_t* now = reinterpret_cast<const uint32_t*>(kDataBegin);
        const uint32_t* was = reinterpret_cast<const uint32_t*>(g_dataBefore);
        for (size_t i = 0; i < (kDataEnd - kDataBegin) / 4; ++i) {
            if (now[i] == was[i]) continue;
            const uint32_t a = static_cast<uint32_t>(kDataBegin + i * 4);
            if ((a >= 0x006C1220 && a < 0x006C1280) || (a >= 0x006C1300 && a < 0x006C1310)) { ++g_dataInput; continue; }
            if (a == 0x006C1030 || a == 0x006C1034) { ++g_dataSeqStl; continue; }
            if (g_dataChangedN < 16) g_dataChanged[g_dataChangedN] = a;
            ++g_dataChangedN;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// the session camera's values (WP-11c): what the simulation saw in the phases - E holds the local view now
uint64_t CameraPart() {
    Cam::SessionView sv{};
    if (!Cam::Session(sv) || !sv.valid) return 0;
    uint8_t b[40];
    size_t k = 0;
    uint32_t id = 0;
    if (sv.tracked) ReadMem(static_cast<uintptr_t>(sv.tracked) + 0xC, &id, 4);
    const uint8_t order = sv.order ? 1 : 0;
    std::memcpy(b + k, &id, 4); k += 4;
    b[k++] = sv.follow;
    b[k++] = order;
    std::memcpy(b + k, sv.camera, 8); k += 8;
    std::memcpy(b + k, sv.target, 8); k += 8;
    std::memcpy(b + k, sv.raw, 8); k += 8;
    std::memcpy(b + k, &sv.zoomTarget, 4); k += 4;
    uint64_t h = 1469598103934665603ULL;
    Feed(h, b, static_cast<uint32_t>(k));
    return h;
}

FILE* g_censusFile = nullptr;   // the next Deep() writes every raw block here (co deephash census)
char  g_censusNext[64] = {};    // CensusNext(): the next Deep() writes its census into this file of g_dir
char  g_censusPath[MAX_PATH] = {};   // WP-LAN-3 CensusNextPath(): the same into a full path (the work folder)
uint32_t g_partsTick[2] = {};   // WP-LAN-3: the level tick of the parts slot 0 / 1 holds

bool DeepImpl(uint8_t* E, uint8_t* game, int slot, DeepInfo& o, const char* why) {
    std::memset(&o, 0, sizeof(o));
    if (!g_deepOk || !E || g_running || !OnMainThread()) return false;
    // WP-31a: the session's state - the union of the player views' selections and the world's F - also when it is taken
    // between the ticks (H0, the barrier, co deephash) or inside a player's command; the view before it back after it
    View::Scope worldView(E, View::kWorld);
    bool ownCensus = false;
    if ((g_censusNext[0] || g_censusPath[0]) && !g_censusFile) {
        char path[MAX_PATH];
        if (g_censusPath[0]) std::snprintf(path, sizeof(path), "%s", g_censusPath);
        else std::snprintf(path, sizeof(path), "%s%s", g_dir, g_censusNext);
        g_censusFile = _fsopen(path, "w", _SH_DENYNO);
        g_censusNext[0] = 0;
        g_censusPath[0] = 0;
        ownCensus = g_censusFile != nullptr;
        if (g_censusFile) std::fprintf(g_censusFile, "# census (%s) level tick %u\n", why ? why : "-", Cmd::LevelTick());
    }
    struct CensusClose {
        bool own;
        ~CensusClose() { if (own && g_censusFile) { std::fclose(g_censusFile); g_censusFile = nullptr; } }
    } censusClose{ ownCensus };
    if (!g_nul) {
        // the archive's FILE (the game's CRT): nothing is written into it - our hook takes every raw block - but a
        // sub-serializer may seek over reserved bytes. A file of the instance's own folder (the laboratory refuses
        // paths outside it, NUL included); it stays empty.
        // WP-LAN-2: in the co-op work folder (<game>\coop\), which every machine has - not in tools\ (a player has none)
        char path[MAX_PATH];
        std::snprintf(path, sizeof(path), "%scoop_deep_archive.bin", Coop::WorkDir());
        g_nul = Coop::WorkDir()[0] ? reinterpret_cast<PFN_Fopen>(kAddrCrtFopen)(path, "wb") : nullptr;
        if (!g_nul) {
            Logger::Warn("Coop: hash - the full hash: the game's fopen(\"%s\") failed - no full hash.", path);
            g_deepOk = false;
            return false;
        }
    }
    LARGE_INTEGER q0, q1, fq;
    QueryPerformanceCounter(&q0);
    if (CollectDeep(E) < 0) return false;
    uint8_t* world = Cmd::WorldObject();
    uint8_t* tr68 = nullptr;
    ReadMem(reinterpret_cast<uintptr_t>(E + 0x68), &tr68, 4);
    if (!PrepareTranslator(world ? world : tr68)) return false;
    ContextScope live(Ctx::Live);        // a rand() inside goes to the local generator
    const uint64_t shared0 = Det::SharedTotal();
    if (!SaveAndSwap(E, game, &o.seqBefore)) return false;
    std::memset(g_ar, 0, sizeof(g_ar));
    *reinterpret_cast<void**>(g_ar) = g_nul;
    *reinterpret_cast<uint32_t*>(g_ar + 0x10) = 0x30;   // the version the game writes (0x0056EA84)
    std::memset(&g_run, 0, sizeof(g_run));
    g_run.E = E;
    g_run.game = game;
    g_run.h = 1469598103934665603ULL;
    g_run.core = 1469598103934665603ULL;
    g_run.slot = (slot == 0 || slot == 1) ? slot : -1;
    g_run.curEl = -1;
    g_run.census = g_censusFile;
    if (g_run.slot >= 0) { g_nParts[g_run.slot] = 0; g_partsOver[g_run.slot] = false; g_partsTick[g_run.slot] = Cmd::LevelTick(); }
    g_running = true;
    uint8_t res = 0;
    const bool ran = GuardedSerialize(E, g_ar, &res);
    g_running = false;
    if (g_run.inTit) FinishTitbits(g_run);
    RestoreAfter(E, game, &o.seqAfter, &o.sideBytes);
    o.stream = g_run.h;
    o.camera = CameraPart();
    uint64_t h = g_run.h;
    Feed(h, reinterpret_cast<const uint8_t*>(&o.camera), 8);
    o.total = h;
    uint64_t c = g_run.core;
    Feed(c, reinterpret_cast<const uint8_t*>(&o.camera), 8);
    o.core = c;
    o.writes = g_run.writes;
    o.bytes = g_run.bytes;
    o.maskedWrites = g_run.mWrites;
    o.maskedBytes = g_run.mBytes;
    o.parts = g_run.slot >= 0 ? static_cast<uint32_t>(g_nParts[g_run.slot]) : 0;
    o.elements = static_cast<uint32_t>(g_dN);
    o.cover8E = g_run.cover8E;
    for (int i = 0; i < 3; ++i) o.seg[i] = g_run.seg[i];
    o.unsegmented = g_run.unseg;
    o.randShared = static_cast<uint32_t>(Det::SharedTotal() - shared0);
    const long stray = reinterpret_cast<PFN_Ftell>(kAddrCrtFtell)(g_nul);
    if (stray > 0) {
        o.stray = static_cast<uint32_t>(stray);
        reinterpret_cast<PFN_Fseek>(kAddrCrtFseek)(g_nul, 0, SEEK_SET);
    }
    QueryPerformanceCounter(&q1);
    QueryPerformanceFrequency(&fq);
    o.ms = static_cast<float>(static_cast<double>(q1.QuadPart - q0.QuadPart) * 1000.0 / static_cast<double>(fq.QuadPart));
    o.ok = ran && res != 0;
    ++g_deepCount;
    g_deepMsSum += o.ms;
    if (o.ms > g_deepMsMax) g_deepMsMax = o.ms;
    if (!o.ok) ++g_deepFails;
    static int s_notes = 0;
    // a line in the log: the first hash, and any with something unexpected (side bytes without removed sequences,
    // rand() of the shared generator, writes outside a known call of the body, a failure)
    const bool odd = !o.ok || (o.sideBytes && o.seqBefore == o.seqAfter) || o.randShared || o.unsegmented || !o.seg[0];
    if ((odd || g_deepCount == 1 || o.seqBefore != o.seqAfter) && s_notes < 24) {
        ++s_notes;
        Logger::Warn("Coop: hash - full hash (%s): %s total=%016llX %u writes / %u B, masked %u / %u B, segments sound %u minimap %u ground %u, "
                     "unsegmented %u, 8E %u, sequences %u -> %u, side bytes %u (%X %X %X %X), shared rand %u, seek skips %u B, %.2f ms.", why ? why : "-",
                     !ran ? "SERIALIZE FAULTED" : (o.ok ? "ok" : "Serialize returned 0"), static_cast<unsigned long long>(o.total), o.writes,
                     o.bytes, o.maskedWrites, o.maskedBytes, o.seg[0], o.seg[1], o.seg[2], o.unsegmented, o.cover8E, o.seqBefore, o.seqAfter,
                     o.sideBytes, g_sideOff[0], g_sideOff[1], g_sideOff[2], g_sideOff[3], o.randShared, o.stray, o.ms);
    }
    static uint32_t s_lastData[16];
    static int s_lastDataN = -1, s_dataNotes = 0;
    // WP-LAN-3: the sequences' STL nil node without a removed sequence would be the hash's own - then it is warned as before
    if (g_dataSeqStl && o.seqBefore == o.seqAfter) {
        for (uint32_t a : { 0x006C1030u, 0x006C1034u }) {
            if (*reinterpret_cast<const uint32_t*>(a) != *reinterpret_cast<const uint32_t*>(g_dataBefore + (a - kDataBegin)) && g_dataChangedN < 16)
                g_dataChanged[g_dataChangedN++] = a;
        }
    }
    static bool s_kindsNoted = false;
    if (!s_kindsNoted && (g_dataInput || g_dataSeqStl)) {
        s_kindsNoted = true;
        Logger::Info("Coop: hash - full hash (%s): .data dwords that change meanwhile are not the hash's - %u of the input thread's queues "
                     "(0x6C1220..0x6C127F, 0x6C1300..0x6C130F), %u of the sequences' STL nil node (0x6C1030/34, sequences %u -> %u) - counted, not "
                     "warned (docs\\coop\\WP-LAN-3.md).", why ? why : "-", g_dataInput, g_dataSeqStl, o.seqBefore, o.seqAfter);
    }
    const int nd = g_dataChangedN < 16 ? g_dataChangedN : 16;
    if (g_dataChangedN && s_dataNotes < 12 &&
        (g_dataChangedN != s_lastDataN || std::memcmp(s_lastData, g_dataChanged, sizeof(uint32_t) * static_cast<size_t>(nd)) != 0)) {
        ++s_dataNotes;
        char list[200] = {};
        size_t pos = 0;
        for (int i = 0; i < nd && i < 12; ++i) Append(list, sizeof(list), pos, " %06X", g_dataChanged[i] & 0xFFFFFF);
        Logger::Warn("Coop: hash - full hash (%s): %d dword(s) of Game.exe .data differ after it:%s%s", why ? why : "-", g_dataChangedN, list,
                     g_dataChangedN > 12 ? " ..." : "");
        std::memcpy(s_lastData, g_dataChanged, sizeof(uint32_t) * static_cast<size_t>(nd));
        s_lastDataN = g_dataChangedN;
    }
    return o.ok;
}

void Append(char* out, size_t size, size_t& pos, const char* fmt, ...) {
    if (pos + 1 >= size) return;
    va_list ap;
    va_start(ap, fmt);
    const int w = std::vsnprintf(out + pos, size - pos, fmt, ap);
    va_end(ap);
    if (w > 0) pos += static_cast<size_t>(w) < size - pos ? static_cast<size_t>(w) : size - pos - 1;
}

void PartName(uint32_t key, char* buf, size_t n) {
    if (key & 0x80000000u) std::snprintf(buf, n, "el%u", key & 0x7FFFFFFFu);
    else if (key & 0x40000000u) std::snprintf(buf, n, "spr%u", key & 0x3FFFFFFFu);
    else if (const char* s = SegName(key)) std::snprintf(buf, n, "%s", s);
    else std::snprintf(buf, n, "@%06X", key & 0xFFFFFFu);
}

int DiffPartsImpl(int a, int b, char* out, size_t size) {
    out[0] = 0;
    if (a < 0 || a > 1 || b < 0 || b > 1) return -1;
    size_t pos = 0;
    if (g_partsOver[a] || g_partsOver[b]) Append(out, size, pos, "parts overflow; ");
    const int na = g_nParts[a], nb = g_nParts[b];
    const int n = na < nb ? na : nb;
    int diffs = 0, shown = 0;
    // two rounds: first the parts that are not sprites or RHTitbits (they hold the contested state), then those
    for (int round = 0; round < 2; ++round) {
        for (int i = 0; i < n; ++i) {
            const Part& x = g_parts[a][i];
            const Part& y = g_parts[b][i];
            char kx[24], ky[24];
            if (x.key != y.key) {
                if (round == 0) {
                    PartName(x.key, kx, sizeof(kx));
                    PartName(y.key, ky, sizeof(ky));
                    Append(out, size, pos, "structure differs at part %d (%s / %s); ", i, kx, ky);
                    ++diffs;
                }
                break;
            }
            const bool contested = (x.key & 0xC0000000u) == 0x40000000u || x.key == kRetTitbits;
            if ((round == 0) == contested) continue;
            if (x.h != y.h || x.bytes != y.bytes) {
                if (shown < 12) {
                    PartName(x.key, kx, sizeof(kx));
                    Append(out, size, pos, "%s(#%d %uB) ", kx, i, x.bytes);
                    ++shown;
                }
                ++diffs;
            }
        }
        if (round == 0) Append(out, size, pos, "| ");
    }
    if (na != nb) Append(out, size, pos, "; parts %d / %d", na, nb);
    if (diffs > shown) Append(out, size, pos, "; %d parts differ", diffs);
    return diffs;
}

// ---- requests of the verbs, done on the game's thread at the end of a loop pass ---------------------------------
volatile int  g_deepReq = 0;              // 1 hash, 2 census, 3 flip51
volatile bool g_deepDone = false;
char g_deepResult[1400];

uint8_t* EnginePtr() {
    uint8_t* e = nullptr;
    ReadMem(0x006C0FA8, &e, 4);
    return e;
}
uint8_t* GamePtr() {
    uint8_t* g = nullptr;
    ReadMem(0x006C0B3C, &g, 4);
    return g;
}

int Count8E(uint8_t* E, uint8_t value, int* total) {
    int same = 0, n = 0;
    uint8_t** it = nullptr;
    uint8_t** end = nullptr;
    ReadMem(reinterpret_cast<uintptr_t>(E + 0x48DC), &it, 4);
    ReadMem(reinterpret_cast<uintptr_t>(E + 0x48E0), &end, 4);
    for (; it && it < end && n < 8192; ++it, ++n) {
        uint8_t* el = nullptr;
        uint8_t v = 0;
        if (!ReadMem(reinterpret_cast<uintptr_t>(it), &el, 4) || !el || !ReadMem(reinterpret_cast<uintptr_t>(el + 0x8E), &v, 1)) continue;
        if (v == value) ++same;
    }
    *total = n;
    return same;
}

bool CallApply51(uint8_t* E) {
    __try {
        reinterpret_cast<PFN_Apply51>(kAddrApply51)(E);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void DoDeepRequest(int req) {
    uint8_t* E = EnginePtr();
    uint8_t* game = GamePtr();
    if (!E || !Cmd::LevelActive()) { std::snprintf(g_deepResult, sizeof(g_deepResult), "err no level"); return; }
    if (!g_deepOk) { std::snprintf(g_deepResult, sizeof(g_deepResult), "err the full hash is not available (hook / prologue - see the log)"); return; }
    if (req == 1 || req == 2) {
        if (req == 2) {
            char path[MAX_PATH];
            std::snprintf(path, sizeof(path), "%scoop_deep_census.txt", g_dir);
            g_censusFile = _fsopen(path, "w", _SH_DENYNO);
            if (g_censusFile) std::fprintf(g_censusFile, "# co deephash census: <return> seg=<call of the body> f=<field of a 2-arg call> <what> n= hashed|cut|MASKED <bytes>\n");
        }
        DeepInfo d{};
        const bool ok = DeepImpl(E, game, -1, d, req == 2 ? "census" : "co deephash");
        if (g_censusFile) { std::fclose(g_censusFile); g_censusFile = nullptr; }
        int n = 0;
        const uint64_t light = LightNowImpl(E, &n);
        std::snprintf(g_deepResult, sizeof(g_deepResult),
                      "%s deephash levelTick=%u total=%016llX core=%016llX stream=%016llX cam=%016llX writes=%u bytes=%u masked=%u/%uB elements=%u 8E=%u "
                      "seg=%u/%u/%u unseg=%u seq=%u/%u side=%u rand=%u skips=%u ms=%.2f light=%016llX n=%d%s",
                      ok ? "ok" : "err", Cmd::LevelTick(), static_cast<unsigned long long>(d.total), static_cast<unsigned long long>(d.core),
                      static_cast<unsigned long long>(d.stream),
                      static_cast<unsigned long long>(d.camera), d.writes, d.bytes, d.maskedWrites, d.maskedBytes, d.elements, d.cover8E, d.seg[0],
                      d.seg[1], d.seg[2], d.unsegmented, d.seqBefore, d.seqAfter, d.sideBytes, d.randShared, d.stray, d.ms,
                      static_cast<unsigned long long>(light), n,
                      req == 2 ? " census=coop_deep_census.txt" : "");
        return;
    }
    // 3: flip51 - [profile+0x51] -> [el+0x8E] (0x004C02D0, what the game does after the pause menu) and back
    uint8_t* prof = nullptr;
    ReadMem(kAddrProfileSlot, &prof, 4);
    if (!prof || !g_apply51Ok) { std::snprintf(g_deepResult, sizeof(g_deepResult), "err no profile / 0x004C02D0 not as expected"); return; }
    DeepInfo a{}, b{}, c{};
    int n = 0, total = 0;
    DeepImpl(E, game, -1, a, "flip51 before");
    const uint64_t la = LightNowImpl(E, &n);
    const uint8_t old = prof[0x51];
    const int before = Count8E(E, old, &total);
    prof[0x51] = old ? 0 : 1;
    const bool ap1 = CallApply51(E);
    const int flipped = Count8E(E, prof[0x51], &total);
    DeepImpl(E, game, -1, b, "flip51 flipped");
    const uint64_t lb = LightNowImpl(E, &n);
    prof[0x51] = old;
    const bool ap2 = CallApply51(E);
    const int back = Count8E(E, old, &total);
    DeepImpl(E, game, -1, c, "flip51 back");
    const uint64_t lc = LightNowImpl(E, &n);
    const bool eq = a.ok && b.ok && c.ok && a.total == b.total && b.total == c.total && la == lb && lb == lc;
    std::snprintf(g_deepResult, sizeof(g_deepResult),
                  "ok flip51 +0x51 %u -> %u -> %u (apply %d/%d): [el+0x8E] = +0x51 in %d / %d / %d of %d elements; full %016llX / %016llX / %016llX, "
                  "light %016llX / %016llX / %016llX, 8E-covering writes %u/%u/%u -> %s",
                  old, old ? 0 : 1, old, ap1 ? 1 : 0, ap2 ? 1 : 0, before, flipped, back, total, static_cast<unsigned long long>(a.total),
                  static_cast<unsigned long long>(b.total), static_cast<unsigned long long>(c.total), static_cast<unsigned long long>(la),
                  static_cast<unsigned long long>(lb), static_cast<unsigned long long>(lc), a.cover8E, b.cover8E, c.cover8E,
                  eq ? "EQUAL: [el+0x8E] is not in the full hash" : "DIFFERENT");
    Logger::Warn("Coop: hash - %s", g_deepResult);
}

// loop pass 630: the verbs' requests
void OnPassDeep(void*) {
    const int req = g_deepReq;
    if (!req) return;
    DoDeepRequest(req);
    g_deepReq = 0;
    MemoryBarrier();
    g_deepDone = true;
}

// stage 860 "after": the session's line of the full hash (co deepevery N)
void StageDeep(Tick::Info& t) {
    if (g_mode != S_ON || !g_attemptValid || !g_deepEvery || !t.engine || !g_deepFile) return;
    if ((g_curTick % g_deepEvery) != 0) return;
    if (g_deepCensusTick == g_curTick) {
        // test: this tick's full hash writes its census (two runs compared block by block); computed again if the
        // barrier has it already
        char leaf[64];
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_deepcensus.txt", g_name, g_tag);
        CensusNext(leaf);
        g_cacheAttempt = 0xFFFFFFFFu;
    }
    const DeepInfo* d = DeepOfAttempt(t.engine, t.game, t.attempt);
    Lock lock;
    if (!g_deepFile) return;
    if (!d) {
        std::fprintf(g_deepFile, "%u FAILED\n", g_curTick);
    } else {
        std::fprintf(g_deepFile, "%u %016llX core=%016llX stream=%016llX cam=%016llX w=%u b=%u mw=%u mb=%u seq=%u/%u side=%u rand=%u skips=%u 8e=%u seg=%u/%u/%u unseg=%u ms=%.2f\n",
                     g_curTick, static_cast<unsigned long long>(d->total), static_cast<unsigned long long>(d->core), static_cast<unsigned long long>(d->stream),
                     static_cast<unsigned long long>(d->camera), d->writes, d->bytes, d->maskedWrites, d->maskedBytes, d->seqBefore, d->seqAfter,
                     d->sideBytes, d->randShared, d->stray, d->cover8E, d->seg[0], d->seg[1], d->seg[2], d->unsegmented, d->ms);
    }
    if ((++g_deepLines % 25) == 0) std::fflush(g_deepFile);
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
        std::snprintf(out, size, "ok co hash | co dump [NAME] | co dumpevery N | co randlog shared|all | co deephash [census|flip51] | "
                                 "co deepevery N - and with co rec / co play the files coop_<s>_<tag>_hash.txt, _rand.txt, _dump.txt, _deep.txt");
        return true;
    }
    if (!std::strcmp(verb, "deephash")) {
        int req = 1;
        if (!std::strcmp(args, "census")) req = 2;
        else if (!std::strcmp(args, "flip51")) req = 3;
        else if (*args) { std::snprintf(out, size, "err usage: co deephash [census|flip51]"); return true; }
        if (g_deepReq) { std::snprintf(out, size, "err a request is pending"); return true; }
        g_deepDone = false;
        MemoryBarrier();
        g_deepReq = req;
        for (int i = 0; i < 1000 && !g_deepDone; ++i) Sleep(10);   // the next loop pass of the game's thread
        if (!g_deepDone) { g_deepReq = 0; std::snprintf(out, size, "err no loop pass within 10 s"); return true; }
        MemoryBarrier();
        std::snprintf(out, size, "%s", g_deepResult);
        return true;
    }
    if (!std::strcmp(verb, "deepevery")) {
        char* end = nullptr;
        const long v = std::strtol(args, &end, 10);
        if (end == args || v < 0 || v > 100000) { std::snprintf(out, size, "err usage: co deepevery N (0 = off)"); return true; }
        g_deepEvery = static_cast<uint32_t>(v);
        std::snprintf(out, size, "ok the full hash after every %ld-th tick of the next test session%s", v, v ? "" : " (off)");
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

uint64_t LightNow(uint8_t* engine, int* elements) { return LightNowImpl(engine, elements); }

bool Deep(uint8_t* engine, uint8_t* game, int slot, DeepInfo& out, const char* why) { return DeepImpl(engine, game, slot, out, why); }

bool DeepLoad(uint8_t* engine, uint8_t* game, DeepInfo& out, const char* why) {
    g_loadMask = true;
    const bool ok = DeepImpl(engine, game, -1, out, why);
    g_loadMask = false;
    return ok;
}

const DeepInfo* DeepOfAttempt(uint8_t* engine, uint8_t* game, uint32_t attempt) {
    if (g_cacheAttempt != attempt) {
        g_cacheOk = DeepImpl(engine, game, 0, g_cacheInfo, "tick");
        g_cacheAttempt = attempt;
    }
    return g_cacheOk ? &g_cacheInfo : nullptr;
}

int DiffParts(int a, int b, char* out, size_t size) { return DiffPartsImpl(a, b, out, size); }

bool DeepAvailable() { return g_deepOk; }

void CensusNext(const char* leaf) {
    if (leaf && ValidName(leaf) == false) {
        // a plain file name of letters, digits, '-', '_' and '.' only
        for (const char* p = leaf; *p; ++p) {
            if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.')) return;
        }
    }
    std::snprintf(g_censusNext, sizeof(g_censusNext), "%s", leaf ? leaf : "");
}

void CensusNextPath(const char* path) {
    std::snprintf(g_censusPath, sizeof(g_censusPath), "%s", path ? path : "");
}

int ExportParts(int slot, FILE* f) {
    if (!f || slot < 0 || slot > 1) return -1;
    const int n = g_nParts[slot];
    std::fprintf(f, "# parts of the full hash, slot %d: %d parts%s, taken at level tick %u (Cmd::LevelTick during the hash)\n", slot, n,
                 g_partsOver[slot] ? " (OVERFLOW - the list is cut)" : "", g_partsTick[slot]);
    std::fprintf(f, "# <index> <part: elN = element id, sprN = sprite id, a segment or @site> <bytes> <FNV of its hashed bytes> [C = contested, not in the core]\n");
    for (int i = 0; i < n; ++i) {
        const Part& x = g_parts[slot][i];
        char name[24];
        PartName(x.key, name, sizeof(name));
        const bool contested = (x.key & 0xC0000000u) == 0x40000000u || x.key == kRetTitbits;
        std::fprintf(f, "P %d %s %u %016llX%s\n", i, name, x.bytes, static_cast<unsigned long long>(x.h), contested ? " C" : "");
    }
    return n;
}

bool Session(char* name, size_t nameSize, char* tag, size_t tagSize, uint32_t* sessionTick) {
    if (g_mode != S_ON) return false;
    Lock lock;
    if (name) std::snprintf(name, nameSize, "%s", g_name);
    if (tag) std::snprintf(tag, tagSize, "%s", g_tag);
    if (sessionTick) *sessionTick = g_curTick;
    return true;
}

const char* OutDir() { return g_dir; }

void SetRawWatch(RawWatch fn) { g_rawWatch = fn; }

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
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::TestDir());     // WP-LAN-2: test outputs only (the archive: WorkDir)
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
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_DEEPEVERY", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) {
            g_deepEvery = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
            Logger::Warn("Coop: hash - TEST MODE: the full hash after every %u-th tick of a test session (environment).", g_deepEvery);
        }
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_DEEPCENSUS", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) {
            g_deepCensusTick = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
            Logger::Warn("Coop: hash - TEST MODE: the census of the full hash of session tick %u (environment).", g_deepCensusTick);
        }
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_DATADUMP", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) {
            const char* p = v;
            while (*p && g_dataDumpCount < 4) {
                char* end = nullptr;
                const unsigned long t = std::strtoul(p, &end, 10);
                if (end == p) break;
                g_dataDumpTicks[g_dataDumpCount++] = static_cast<uint32_t>(t);
                p = end;
                while (*p == ',' || *p == ' ') ++p;
            }
            Logger::Warn("Coop: hash - TEST MODE: Game.exe's .data dumped after %d session tick(s) (SHERWOODFIX_COOP_DATADUMP).", g_dataDumpCount);
        }
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_KEEPSEED", v, sizeof(v));
        if (n > 0 && n < sizeof(v) && v[0] == '1') {
            g_keepSeed = true;
            Logger::Warn("Coop: hash - TEST MODE: a test session keeps the shared generator's state at its tick 0 (the epoch's seed; SHERWOODFIX_COOP_KEEPSEED=1).");
        }
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_AIPC", v, sizeof(v));
        if (n > 0 && n < sizeof(v) && !_stricmp(v, "raw")) {
            g_aiCanon = false;
            Logger::Warn("Coop: hash - TEST MODE: the AI program counters hashed as the game writes them (SHERWOODFIX_COOP_AIPC=raw).");
        }
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_HASHLOCAL", v, sizeof(v));
        if (n > 0 && n < sizeof(v) && !_stricmp(v, "off")) {
            g_sprLocal = g_titLocal = false;
            Logger::Warn("Coop: hash - TEST MODE: the sprites' and titbits' drawing bytes hashed as in WP-12 (SHERWOODFIX_COOP_HASHLOCAL=off).");
        }
    }
    // WP-12: the full hash - RHEngine::Serialize must be the one whose stack layout the mask reads; the raw block
    // writer hooked (any other archive than ours: the original)
    if (std::memcmp(reinterpret_cast<const void*>(kAddrEngSer), kPrologEngSer, sizeof(kPrologEngSer)) != 0) {
        Logger::Warn("Coop: hash - RHEngine::Serialize 0x%08X is not the expected code - no full hash.", static_cast<unsigned>(kAddrEngSer));
    } else {
        g_deepOk = HookGame(kAddrRawBlock, kPrologRaw, sizeof(kPrologRaw), reinterpret_cast<void*>(&Hook_Raw), reinterpret_cast<void**>(&o_Raw),
                            "archive raw block (the full hash)", "coop_hash");
    }
    g_apply51Ok = std::memcmp(reinterpret_cast<const void*>(kAddrApply51), kPrologApply51, sizeof(kPrologApply51)) == 0;
    Tick::AddStage(Tick::kCommands, "hash: the attempt's level tick", &StageAttempt, nullptr);
    Tick::AddStage(kStageSession, "hash: a test session starts (co rec / co play seen)", &StageSession, nullptr);
    Tick::AddStage(Tick::kHash, "hash: the light hash of tick T", nullptr, &StageHash);
    Tick::AddStage(kStageDeep, "hash: the full hash of tick T (test session, co deepevery)", nullptr, &StageDeep);
    Tick::AddPass(kPassDeep, "hash: co deephash", &OnPassDeep);
    AddCommands("coop_hash", &Verbs);
    Logger::Info("Coop: hash - installed: the light hash after every engine tick (without the fade, the hover and the move flags); "
                 "the full hash %s; test sessions' files in %s.", g_deepOk ? "ready (co deephash)" : "NOT available", g_dir);
    return true;
}

} // namespace Coop::Hash
#endif
