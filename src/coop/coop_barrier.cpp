#include "coop_barrier.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_hash.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <share.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_barrier.h. WP-12 (docs\COOP_PLAN.md §4.3, A1.3). Nothing here is made before DllMain: plain values only
// (docs\COOP_PLAN.md §9 item 10). The game's memory is read through ReadMem / inside __try.
namespace Coop::Barrier {
namespace {
constexpr int kStagePre = 299;                          // "before": after the gate, before the draw list (300)
constexpr int kPassPriority = 640;
constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;
constexpr uintptr_t kAddrHeroReset = 0x004A05A0;        // thiscall(pc), ret - the portrait button panel+0x5FC (0x005D8353)
constexpr uintptr_t kAddrPanelRefresh = 0x005D7530;     // thiscall(panel), ret - right after it (0x005D835A)
const uint8_t kPrologHeroReset[] = { 0x56, 0x8B, 0xF1, 0x6A, 0x01, 0x6A, 0x00, 0x8B, 0x86, 0x00, 0x06, 0x00, 0x00 };
const uint8_t kPrologPanelRefresh[] = { 0x56, 0x8B, 0xF1, 0x6A, 0x01, 0x8B, 0x86, 0xA0, 0x00, 0x00, 0x00 };
constexpr int kPcPanel = 0x4EC;        // the hero's portrait panel (0x005D9160([pc+0x4EC]) from the tick)
constexpr int kPanelHero = 0xE1C;      // the panel's hero
constexpr int kPanelBtn = 0x5FC;       // the button -> 0x004A05A0 (shown while [[pc+0x600]+0x16] and [pc+0x5E8] == 0)
constexpr int kPanelBtn2 = 0x6C8;      // the button in its place while [pc+0x5E8] != 0 (camera to it)
constexpr int kWidgetRect = 0x70;      // a widget's rectangle: float left, top, right, bottom; +0x10 valid (0x00608400)

enum Mode : int { M_OFF = 0, M_LIGHT = 1, M_DEEP = 2 };
const char* const kModeName[] = { "off", "light", "deep" };
volatile int  g_mode = M_OFF;
volatile bool g_passes = false;
bool g_hudOk = false;

struct End {                           // the world at the end of the last tick (stage 850)
    bool     valid;
    uint8_t* game;
    uint32_t attempt, levelTick, sessionTick;
    uint64_t light;
    bool     deepOk;
    uint64_t deep, core;
    uint32_t loads;
    int      mode;
};
End g_end{};
bool g_preSinceEnd = false;            // a command phase (stage 299) ran since the last end
uint32_t g_passCount = 0;              // loop passes since the end
int      g_firstChangePass = -1;       // the first of them whose end saw another light hash (passes on)
uint64_t g_passLight = 0;
uint32_t g_dialogs = 0;                // dialog loops entered since the end

struct Counters {
    uint32_t checks, equal, violLight, violDeep, violCore, contested, skipNoRef, skipLoad, skipPhase, deepFail, hud;
    double   msSum, msMax;
};
Counters g_c{};
uint32_t g_logged = 0;

SRWLOCK g_lock = SRWLOCK_INIT;
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};
FILE* g_file = nullptr;                // coop_<s>_<tag>_barrier.txt
char  g_sName[32] = {}, g_sTag[32] = {};

volatile int  g_censusReq = 0;         // co barrier census: 2 = the next end's full hash, 1 = then the next check's
volatile bool g_censusAuto = false;    // co barrier census auto: every pair; the violating ones kept as *_vio<k>.txt
volatile int  g_censusKept = 0;        // ... up to 4
volatile int  g_hudReq = 0;            // 1 rect, 2 show, 3 press
volatile int  g_hudHero = 1;
volatile bool g_hudDone = false;
char g_hudOut[480];

using PFN_VInt = void(__thiscall*)(void* self, int a);
using PFN_VPtr = void(__thiscall*)(void* self, void* a);
using PFN_This = void(__thiscall*)(void* self);

double Ms(const LARGE_INTEGER& a, const LARGE_INTEGER& b) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return static_cast<double>(b.QuadPart - a.QuadPart) * 1000.0 / static_cast<double>(f.QuadPart);
}

void Report(const char* line) {
    {
        Lock lock;
        if (g_file) {
            std::fprintf(g_file, "%s\n", line);
            std::fflush(g_file);
        }
    }
    if (g_logged < 60) {
        ++g_logged;
        Logger::Warn("Coop: barrier - %s", line);
    }
}

void DescribeImpl(char* out, size_t size) {
    const int m = g_mode;
    std::snprintf(out, size,
                  "ok barrier mode=%s passes=%d checks=%u equal=%u VIOLATIONS light=%u core=%u; contested only=%u (full hash with them differed %u) "
                  "skipped noref=%u load=%u phase=%u deepFail=%u hud=%u "
                  "ms avg=%.2f max=%.2f end: valid=%d levelTick=%u light=%016llX deep=%016llX (deep %d) full hash %s, HUD test %s",
                  kModeName[m >= 0 && m <= 2 ? m : 0], g_passes ? 1 : 0, g_c.checks, g_c.equal, g_c.violLight, g_c.violCore, g_c.contested, g_c.violDeep,
                  g_c.skipNoRef,
                  g_c.skipLoad, g_c.skipPhase, g_c.deepFail, g_c.hud, g_c.checks ? g_c.msSum / g_c.checks : 0.0, g_c.msMax, g_end.valid ? 1 : 0,
                  g_end.levelTick, static_cast<unsigned long long>(g_end.light), static_cast<unsigned long long>(g_end.deep), g_end.deepOk ? 1 : 0,
                  Hash::DeepAvailable() ? "ready" : "NOT available", g_hudOk ? "ready" : "NOT available");
}

// ---- tick stages -------------------------------------------------------------------------------------------------
// 850 kBarrier "after": the world as tick T left it (coop_cam's 600 included - it is the tick)
void StageEnd(Tick::Info& t) {
    const int mode = g_mode;
    if (mode == M_OFF || !t.engine || !Cmd::LevelActive()) {
        g_end.valid = false;
        return;
    }
    LARGE_INTEGER q0, q1;
    QueryPerformanceCounter(&q0);
    int n = 0;
    g_end.light = Hash::LightNow(t.engine, &n);
    g_end.deepOk = false;
    g_end.deep = 0;
    if (mode == M_DEEP) {
        if (g_censusReq == 2 || g_censusAuto) {
            Hash::CensusNext("coop_barrier_census_end.txt");
            g_censusReq = 1;
        }
        if (const Hash::DeepInfo* d = Hash::DeepOfAttempt(t.engine, t.game, t.attempt)) {
            g_end.deepOk = true;
            g_end.deep = d->total;
            g_end.core = d->core;
        } else {
            ++g_c.deepFail;
        }
    }
    g_end.valid = g_end.light != 0;
    g_end.game = t.game;
    g_end.attempt = t.attempt;
    g_end.levelTick = Hash::LightTick();
    g_end.sessionTick = 0;
    Hash::Session(nullptr, 0, nullptr, 0, &g_end.sessionTick);
    g_end.loads = Det::Counters().loads;
    g_end.mode = mode;
    g_preSinceEnd = false;
    g_passCount = 0;
    g_firstChangePass = -1;
    g_passLight = g_end.light;
    g_dialogs = 0;
    QueryPerformanceCounter(&q1);
    const double ms = Ms(q0, q1);
    g_c.msSum += ms;
    if (ms > g_c.msMax) g_c.msMax = ms;
}

// 299 "before" of the next attempt: the world before its command phase must be the one tick T left
bool StagePre(Tick::Info& t) {
    const int mode = g_mode;
    if (mode == M_OFF || !t.engine) return true;
    if (g_preSinceEnd) {                       // the last command phase ran without its tick: no reference
        ++g_c.skipPhase;
        return true;
    }
    g_preSinceEnd = true;
    if (!g_end.valid || g_end.game != t.game || !Cmd::LevelActive() || g_end.mode != mode) {
        ++g_c.skipNoRef;
        return true;
    }
    if (Det::Counters().loads != g_end.loads) {  // a load replaced the world
        ++g_c.skipLoad;
        g_end.valid = false;
        return true;
    }
    LARGE_INTEGER q0, q1;
    QueryPerformanceCounter(&q0);
    int n = 0;
    const uint64_t light = Hash::LightNow(t.engine, &n);
    uint64_t deep = 0, core = 0;
    bool deepOk = false;
    if (mode == M_DEEP && g_end.deepOk) {
        if (g_censusReq == 1) {
            Hash::CensusNext("coop_barrier_census_pre.txt");
            g_censusReq = 0;
        }
        Hash::DeepInfo d{};
        deepOk = Hash::Deep(t.engine, t.game, 1, d, "barrier");
        deep = d.total;
        core = d.core;
        if (!deepOk) ++g_c.deepFail;
    }
    QueryPerformanceCounter(&q1);
    const double ms = Ms(q0, q1);
    g_c.msSum += ms;
    if (ms > g_c.msMax) g_c.msMax = ms;
    ++g_c.checks;
    const bool lightBad = light != g_end.light;
    const bool deepBad = deepOk && deep != g_end.deep;
    const bool coreBad = deepOk && core != g_end.core;
    if (!lightBad && !deepBad) {
        ++g_c.equal;
        return true;
    }
    if (deepBad) ++g_c.violDeep;      // the full hash with the contested state (the drawing changes it every frame)
    if (!lightBad && !coreBad) {
        // only the CONTESTED state changed (sprites' display fields, RHTitbits - written by the drawing, read by the
        // tick): counted, the first few described
        ++g_c.contested;
        if (g_c.contested > 3) return true;
    } else {
        if (lightBad) ++g_c.violLight;
        if (coreBad) ++g_c.violCore;
    }
    static char diff[900];
    diff[0] = 0;
    if (deepBad) Hash::DiffParts(0, 1, diff, sizeof(diff));
    if (g_censusAuto && (coreBad || lightBad)) {
        const int k = ++g_censusKept;
        if (k >= 4) g_censusAuto = false;
        char a[MAX_PATH], b[MAX_PATH];
        for (const char* side : { "end", "pre" }) {
            std::snprintf(a, sizeof(a), "%scoop_barrier_census_%s.txt", Hash::OutDir(), side);
            std::snprintf(b, sizeof(b), "%scoop_barrier_census_%s_vio%d.txt", Hash::OutDir(), side, k);
            MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING);
        }
    }
    static char line[1400];
    std::snprintf(line, sizeof(line),
                  "%c after session tick %u (level tick %u): light %016llX -> %016llX%s, deep %016llX -> %016llX%s, core %s; %u loop passes, first "
                  "change seen at the end of pass %d%s, %u dialog loop(s) | parts: %s",
                  (lightBad || coreBad) ? 'V' : 'C', g_end.sessionTick, g_end.levelTick, static_cast<unsigned long long>(g_end.light), static_cast<unsigned long long>(light),
                  lightBad ? " DIFFERENT" : "", static_cast<unsigned long long>(g_end.deep), static_cast<unsigned long long>(deep),
                  deepBad ? " DIFFERENT" : (deepOk ? "" : " (not taken)"), !deepOk ? "-" : (coreBad ? "DIFFERENT" : "equal (contested state only)"),
                  g_passCount, g_firstChangePass,
                  g_passes ? "" : " (passes off)", g_dialogs, diff[0] ? diff : "-");
    Report(line);
    return true;
}

// ---- the HUD control test (the game's thread, end of a loop pass: between the phases, context Live) --------------
bool CallInt(uint8_t* obj, int slot, int a) {
    __try {
        void** vt = *reinterpret_cast<void***>(obj);
        reinterpret_cast<PFN_VInt>(vt[slot / 4])(obj, a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool CallPtr(uint8_t* obj, int slot, void* a) {
    __try {
        void** vt = *reinterpret_cast<void***>(obj);
        reinterpret_cast<PFN_VPtr>(vt[slot / 4])(obj, a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool Press(uint8_t* pc, uint8_t* panel) {
    __try {
        reinterpret_cast<PFN_This>(kAddrHeroReset)(pc);
        reinterpret_cast<PFN_This>(kAddrPanelRefresh)(panel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void DoHud(int req, int hero) {
    static const char* const kWhat[] = { "-", "rect", "show", "press" };
    const char* what = kWhat[req >= 1 && req <= 3 ? req : 0];
    if (!g_hudOk) { std::snprintf(g_hudOut, sizeof(g_hudOut), "err the HUD path's code is not as expected (see the log)"); return; }
    if (!Cmd::LevelActive()) { std::snprintf(g_hudOut, sizeof(g_hudOut), "err no level"); return; }
    uint8_t* pc = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(Cmd::TeamHero(hero - 1)));
    if (!pc) { std::snprintf(g_hudOut, sizeof(g_hudOut), "err no hero %d in the party", hero); return; }
    uint8_t* panel = nullptr;
    uint8_t* back = nullptr;
    if (!ReadMem(reinterpret_cast<uintptr_t>(pc + kPcPanel), &panel, 4) || !panel ||
        !ReadMem(reinterpret_cast<uintptr_t>(panel + kPanelHero), &back, 4) || back != pc) {
        std::snprintf(g_hudOut, sizeof(g_hudOut), "err hero %d (%p): no portrait panel at +0x%X", hero, pc, kPcPanel);
        return;
    }
    uint8_t* btn = panel + kPanelBtn;
    bool ok = true;
    if (req == 2) {
        // as the panel's update does it (0x005D8E7D..0x005D8EB2): the button +0x5FC shown, +0x6C8 hidden
        ok = CallInt(btn, 0x54, 1) && CallPtr(panel, 0x3C, btn) && CallInt(panel + kPanelBtn2, 0x54, 0) && CallPtr(panel, 0x38, panel + kPanelBtn2);
    } else if (req == 3) {
        ok = Press(pc, panel);
    }
    // the button (base class 0x0060CFB0: flags +4..+8, rectangles 0x006079C0 at +0x30 and +0x60) and the panel's own
    // rectangle (a window: +0x70, 0x0061A6E0)
    float r[4] = {}, r2[4] = {}, pr[4] = {};
    uint8_t valid = 0, valid2 = 0, flags[5] = {}, state16 = 0;
    uint8_t* attr = nullptr;
    uint32_t link = 0;
    ReadMem(reinterpret_cast<uintptr_t>(btn + 0x30), r, 16);
    ReadMem(reinterpret_cast<uintptr_t>(btn + 0x40), &valid, 1);
    ReadMem(reinterpret_cast<uintptr_t>(btn + 0x60), r2, 16);
    ReadMem(reinterpret_cast<uintptr_t>(btn + 0x70), &valid2, 1);
    ReadMem(reinterpret_cast<uintptr_t>(btn + 4), flags, 5);
    ReadMem(reinterpret_cast<uintptr_t>(panel + kWidgetRect), pr, 16);
    if (ReadMem(reinterpret_cast<uintptr_t>(pc + 0x600), &attr, 4) && attr) ReadMem(reinterpret_cast<uintptr_t>(attr + 0x16), &state16, 1);
    ReadMem(reinterpret_cast<uintptr_t>(pc + 0x5E8), &link, 4);
    std::snprintf(g_hudOut, sizeof(g_hudOut),
                  "%s hud %s hero %d pc=%p panel=%p button+0x5FC r30=%.1f,%.1f,%.1f,%.1f/%u r60=%.1f,%.1f,%.1f,%.1f/%u flags=%u%u%u%u%u center=%d,%d "
                  "panel=%.1f,%.1f,%.1f,%.1f hero [+0x600]+0x16=%u [+0x5E8]=%08X",
                  ok ? "ok" : "err (a call faulted)", what, hero, pc, panel, r[0], r[1], r[2], r[3], valid, r2[0], r2[1], r2[2], r2[3], valid2,
                  flags[0], flags[1], flags[2], flags[3], flags[4], static_cast<int>((r[0] + r[2]) * 0.5f), static_cast<int>((r[1] + r[3]) * 0.5f),
                  pr[0], pr[1], pr[2], pr[3], state16, link);
    if (req >= 2) {
        ++g_c.hud;
        uint32_t st = 0;
        Hash::Session(nullptr, 0, nullptr, 0, &st);
        char line[600];
        std::snprintf(line, sizeof(line), "H session tick %u (level tick %u): %s", st, Cmd::LevelTick(), g_hudOut);
        Report(line);
    }
}

// ---- loop pass 640: the HUD requests, the per-pass hash, the session's file ---------------------------------------
void CloseFileLocked(const char* why) {
    if (!g_file) return;
    char d[700];
    DescribeImpl(d, sizeof(d));
    std::fprintf(g_file, "# end (%s): %s\n", why, d);
    std::fclose(g_file);
    g_file = nullptr;
}

void OnPass(void*) {
    if (const int req = g_hudReq) {
        DoHud(req, g_hudHero);
        g_hudReq = 0;
        MemoryBarrier();
        g_hudDone = true;
    }
    if (g_mode != M_OFF && g_passes && g_end.valid && !g_preSinceEnd) {
        ++g_passCount;
        uint8_t* E = nullptr;
        ReadMem(kAddrEnginePtr, &E, 4);
        const uint64_t l = Hash::LightNow(E, nullptr);
        if (l != g_passLight) {
            if (g_firstChangePass < 0) g_firstChangePass = static_cast<int>(g_passCount);
            g_passLight = l;
        }
    }
    char name[32] = {}, tag[32] = {};
    uint32_t st = 0;
    const bool on = Hash::Session(name, sizeof(name), tag, sizeof(tag), &st);
    Lock lock;
    if (g_file && (!on || std::strcmp(name, g_sName) || std::strcmp(tag, g_sTag))) CloseFileLocked(on ? "another session" : "the session ended");
    if (on && !g_file && g_mode != M_OFF) {
        std::snprintf(g_sName, sizeof(g_sName), "%s", name);
        std::snprintf(g_sTag, sizeof(g_sTag), "%s", tag);
        char path[MAX_PATH];
        std::snprintf(path, sizeof(path), "%scoop_%s_%s_barrier.txt", Hash::OutDir(), name, tag);
        g_file = _fsopen(path, "w", _SH_DENYNO);
        if (g_file) {
            const Counters zero{};
            g_c = zero;
            std::fprintf(g_file, "# coop_barrier '%s' tag %s from session tick %u: mode %s, passes %s - the hash at the end of tick T (stage 850) "
                                 "against the hash before the command phase of T+1 (stage 299); V = violation (light or core), C = only the "
                                 "contested state changed (the first 3), H = HUD test action\n",
                         name, tag, st, kModeName[g_mode >= 0 && g_mode <= 2 ? g_mode : 0], g_passes ? "on" : "off");
            std::fflush(g_file);
        }
    }
}

void OnDialogLoop(bool entering, Ctx) {
    if (entering) ++g_dialogs;
}

// ---- "co" verbs (the harness's thread) ------------------------------------------------------------------------------
bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "barrierhelp")) {
        std::snprintf(out, size, "ok co barrier [off|light|deep] [passes|nopasses] | co barrier hud rect|show|press N (hero N's portrait button "
                                 "panel+0x5FC: the HUD control test) - files coop_<s>_<tag>_barrier.txt");
        return true;
    }
    if (std::strcmp(verb, "barrier") != 0) return false;
    char a[3][32] = {};
    const int na = std::sscanf(args, "%31s %31s %31s", a[0], a[1], a[2]);
    if (na >= 1 && !std::strcmp(a[0], "hud")) {
        int req = 0;
        if (!std::strcmp(a[1], "rect")) req = 1;
        else if (!std::strcmp(a[1], "show")) req = 2;
        else if (!std::strcmp(a[1], "press")) req = 3;
        const int hero = na >= 3 ? std::atoi(a[2]) : 1;
        if (!req || hero < 1 || hero > 8) { std::snprintf(out, size, "err usage: co barrier hud rect|show|press N"); return true; }
        if (g_hudReq) { std::snprintf(out, size, "err a HUD request is pending"); return true; }
        g_hudDone = false;
        g_hudHero = hero;
        MemoryBarrier();
        g_hudReq = req;
        for (int i = 0; i < 1000 && !g_hudDone; ++i) Sleep(10);
        if (!g_hudDone) { g_hudReq = 0; std::snprintf(out, size, "err no loop pass within 10 s"); return true; }
        MemoryBarrier();
        std::snprintf(out, size, "%s", g_hudOut);
        return true;
    }
    if (na >= 1 && !std::strcmp(a[0], "census")) {
        if (na >= 2 && !std::strcmp(a[1], "auto")) {
            g_censusKept = 0;
            g_censusAuto = true;
            std::snprintf(out, size, "ok every pair writes its census; the first 4 violating pairs are kept as coop_barrier_census_end_vio<k>.txt / _pre_vio<k>.txt");
            return true;
        }
        g_censusReq = 2;
        std::snprintf(out, size, "ok the next tick's end and the check after it write coop_barrier_census_end.txt / _pre.txt (deep mode)");
        return true;
    }
    for (int i = 0; i < na && i < 3; ++i) {
        if (!std::strcmp(a[i], "off")) g_mode = M_OFF;
        else if (!std::strcmp(a[i], "light")) g_mode = M_LIGHT;
        else if (!std::strcmp(a[i], "deep")) g_mode = Hash::DeepAvailable() ? M_DEEP : M_LIGHT;
        else if (!std::strcmp(a[i], "passes")) g_passes = true;
        else if (!std::strcmp(a[i], "nopasses")) g_passes = false;
        else { std::snprintf(out, size, "err usage: co barrier [off|light|deep] [passes|nopasses] | co barrier hud rect|show|press N"); return true; }
        g_end.valid = false;
    }
    DescribeImpl(out, size);
    return true;
}
} // namespace

void Describe(char* out, size_t size) { DescribeImpl(out, size); }

bool Install() {
    g_hudOk = std::memcmp(reinterpret_cast<const void*>(kAddrHeroReset), kPrologHeroReset, sizeof(kPrologHeroReset)) == 0 &&
              std::memcmp(reinterpret_cast<const void*>(kAddrPanelRefresh), kPrologPanelRefresh, sizeof(kPrologPanelRefresh)) == 0;
    if (!g_hudOk) Logger::Warn("Coop: barrier - 0x004A05A0 / 0x005D7530 are not the expected code - no HUD control test.");
    if (TestHarness::Enabled()) {
        char v[128] = {};
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_BARRIER", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) {
            char out[700];
            Verbs("barrier", v, out, sizeof(out));
            Logger::Warn("Coop: barrier - TEST MODE (SHERWOODFIX_COOP_BARRIER=\"%s\"): %s", v, out);
        }
    }
    Tick::AddStage(kStagePre, "barrier: the world before the command phase = the world after the last tick?", &StagePre, nullptr);
    Tick::AddStage(Tick::kBarrier, "barrier: the world after the tick", nullptr, &StageEnd);
    Tick::AddPass(kPassPriority, "barrier: per-pass hash, the HUD test, the session's file", &OnPass);
    Cmd::AddDialogObserver(&OnDialogLoop);
    AddCommands("coop_barrier", &Verbs);
    Logger::Info("Coop: barrier - installed (mode %s): the hash after the tick against the hash before the next command phase; co barrier.",
                 kModeName[g_mode >= 0 && g_mode <= 2 ? g_mode : 0]);
    return true;
}

} // namespace Coop::Barrier
#endif
