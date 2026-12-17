#include "coop_det.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../timing.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#pragma intrinsic(_ReturnAddress)

// See coop_det.h. WP-10b (docs\COOP_PLAN.md §8.2). Nothing here is made before DllMain: plain arrays and plain values
// only (docs\COOP_PLAN.md §9 item 10). Every hook works on the game's thread only; other threads get the game's code.
namespace Coop::Det {
namespace {
// ---- Game.exe (GOG). Prologues read from the file with tools\fninfo.py, 2026-11-30 ---------------------------------
constexpr uintptr_t kAddrRand      = 0x00642A7D;   // rand, cdecl() -> int (holdrand at [_getptd()+0x14])
constexpr uintptr_t kAddrSrand     = 0x00642A70;   // srand, cdecl(unsigned)
constexpr uintptr_t kAddrTime      = 0x00642A9F;   // time, cdecl(time_t*) -> time_t
constexpr uintptr_t kRetSaveSeed   = 0x00414ABD;   // after `call time` at 0x00414AB8 (0x004148B0, its save branch)
constexpr uintptr_t kRetAiSrand    = 0x00414B51;   // after `call srand` at 0x00414B4C (0x004148B0: save and load)
constexpr uintptr_t kAddrPathStep  = 0x005532A0;   // path manager [E+0x45B8]: thiscall(mgr, a, b, rect), ret 0xC -> al
constexpr uintptr_t kAddrPathStart = 0x005546E0;   // the path thread's start: thiscall(this), ret -> al
constexpr uintptr_t kAddrNoise     = 0x0048A830;   // NPC ambient noise: thiscall(npc), ret -> ax
constexpr uintptr_t kAddrSay       = 0x005A8B70;   // a voice line with an owner: thiscall(snd, a1..a5, owner), ret 0x18
constexpr int kVoiceEndSlot = 0x9C;                // owner->vtbl[0x9C](id): "your line is over" (soldier: 0x0048ED90)
constexpr uintptr_t kAddrPathState = 0x006C0D40;   // byte: 0 end, 1 idle, 2 ordered, 4 computing, 3 done
constexpr uintptr_t kAddrSound     = 0x006C1070;   // the sound manager; [+0x200] = its sources (begin +8, end +0xC)
constexpr uintptr_t kCrtTlsSlot    = 0x006BFAA0;   // TLS index of the CRT's per-thread data (_getptd 0x00645933)
constexpr uintptr_t kSoundBegin    = 0x005A6000;   // RHSound*.cpp (strings RHSound .. RHSoundSourceManager)
constexpr uintptr_t kSoundEnd      = 0x005B5800;
constexpr int E_ZoomA = 0x4790, E_ZoomB = 0x4791;  // the zoom animation runs: Tick skips its logic (0x004C7248..)
constexpr uint16_t kCw = 0x027F;                   // the game's x87 word: 53 bits, nearest, all exceptions masked
constexpr int kStageCwBack = 995;                  // after every other "after" part (coop_cmd's live translator: 990)

const uint8_t kPrologRand[]  = { 0xE8, 0xB1, 0x2E, 0x00, 0x00, 0x8B, 0x48, 0x14, 0x69, 0xC9, 0xFD, 0x43, 0x03, 0x00 };
const uint8_t kPrologSrand[] = { 0xE8, 0xBE, 0x2E, 0x00, 0x00, 0x8B, 0x4C, 0x24, 0x04, 0x89, 0x48, 0x14, 0xC3 };
const uint8_t kPrologTime[]  = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xCC, 0x00, 0x00, 0x00 };
const uint8_t kPrologStep[]  = { 0x83, 0xEC, 0x18, 0xA1, 0x40, 0x0D, 0x6C, 0x00, 0x53, 0x25, 0xFF, 0x00, 0x00, 0x00 };
const uint8_t kPrologStart[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x18, 0x85, 0xC0, 0x75, 0x09, 0xC6, 0x05, 0x40, 0x0D, 0x6C, 0x00 };
const uint8_t kPrologNoise[] = { 0x83, 0xEC, 0x10, 0x56, 0x8B, 0xF1, 0x8D, 0x4C, 0x24, 0x08, 0xE8, 0x51, 0x96, 0x18, 0x00 };
const uint8_t kPrologSay[]   = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0xD8, 0xE1, 0x66, 0x00, 0x50, 0x64, 0x89 };

using PFN_Rand  = int(__cdecl*)();
using PFN_Srand = void(__cdecl*)(unsigned seed);
using PFN_Time  = uint32_t(__cdecl*)(uint32_t* out);
using PFN_Step  = uint32_t(__fastcall*)(void* mgr, void* edx, void* a, void* b, void* rect);
using PFN_Start = uint32_t(__fastcall*)(void* self, void* edx);
using PFN_Noise = uint32_t(__fastcall*)(uint8_t* npc, void* edx);
using PFN_Say   = uint32_t(__fastcall*)(void* snd, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint8_t* owner);
using PFN_VoiceEnd = void(__fastcall*)(uint8_t* owner, void* edx, uint32_t id);

PFN_Say   o_say = nullptr;
PFN_Rand  o_rand = nullptr;
PFN_Srand o_srand = nullptr;
PFN_Time  o_time = nullptr;
PFN_Step  o_step = nullptr;
PFN_Start o_start = nullptr;
PFN_Noise o_noise = nullptr;

// ---- state (game thread unless noted) ---------------------------------------------------------------------------
bool     g_installed = false;
bool     g_hRand = false, g_hSrand = false, g_hTime = false, g_hStep = false, g_hStart = false, g_hNoise = false, g_hSay = false;
volatile bool g_voiceGame = false;     // co voice game: voice lines end as the sound module says (real time)
uint32_t g_local = 1;                  // the local generator (the CRT's formula; serves nothing that must repeat)
uint32_t g_seed = 0x5EED1234u;         // the session seed (co seed); the same value coop_test writes at tick 0
RandSink g_sink = nullptr;
bool     g_sinkLocal = false;
volatile bool g_noiseGame = false;     // co noise game: the original noise (for A1.4)
Stats    g_st{};
std::atomic<uint32_t> g_otherThread{ 0 };

// the zoom flags of the tick in progress
bool     g_zoomActive = false;
uint8_t* g_zoomE = nullptr;
uint8_t  g_zoomLocal[2] = {};          // the local (live) values, back after the tick
uint8_t  g_zoomTick[2] = {};           // the tick's values while a dialog loop runs inside it

// the x87 word: where it was measured, what it was
enum Point : int { P_INSTALL = 0, P_CMD, P_TICK, P_DIALOG, P_API, P_LIVE_RAND, P_PHASE_RAND, P_COUNT };
const char* const kPointName[P_COUNT] = { "DllMain", "command-stage entry", "tick entry", "after a dialog loop in a phase",
                                          "PhaseEnter (load / PostInitialize)", "rand() in the live context",
                                          "rand() in a phase" };
struct CwSeen { uint16_t value[4]; uint32_t count[4]; int n; uint32_t other; };
CwSeen   g_cw[P_COUNT] = {};
bool     g_cwRestore = false;          // the attempt met another word: put it back at its end
uint16_t g_cwLive = kCw;
bool     g_cwApiRestore = false;
uint16_t g_cwApiLive = kCw;

// waiting for the path thread
enum Where : int { W_CMD = 0, W_TICK, W_STEP_BEFORE, W_STEP_AFTER, W_START, W_API, W_COUNT };
const char* const kWhereName[W_COUNT] = { "command entry", "tick entry", "before 0x005532A0", "after 0x005532A0",
                                          "after the thread's start 0x005546E0", "PhaseEnter" };
uint32_t g_waitBy[W_COUNT] = {};
bool     g_pathStuck = false;          // a wait timed out: no more waiting until the thread is seen idle again
volatile LONG g_seqZeroed = 0;          // WP-INT-1: sequence elements whose +0x74 / +0x90 were set to 0 (co det seqZeroed=)
volatile LONG g_newZeroed = 0;          // WP-31b: blocks of the game's operator new set to 0 (co det newZeroed=)
uint32_t g_rectValid = 0;              // path steps whose rectangle from the game was valid (+0x10 != 0)
uint32_t g_stepOutsideTick = 0;
uint32_t g_noiseSourcesMax = 0;        // the most sound sources hidden from one noise call
bool     g_afterLoad = false;          // between a load's srand and the next command stage

// rand() by (kind, caller): 0..3 shared per phase, 4 sound code in a phase, 5 live in RenderFrame, 6 live elsewhere
enum Kind : int { K_CMD = 0, K_TICK, K_LOAD, K_POST, K_SOUND, K_RENDER, K_LIVE, K_COUNT };
const char kKindLetter[K_COUNT] = { 'c', 't', 'l', 'p', 'S', 'R', 'L' };
const char* const kKindName[K_COUNT] = { "shared/command", "shared/tick", "shared/load", "shared/postinit",
                                         "local/sound-in-phase", "local/live-render", "local/live-other" };
struct Slot { uint32_t key, count; };
constexpr uint32_t kCensus = 4096;
Slot     g_census[kCensus] = {};
uint32_t g_notes[8] = {};              // log lines of kinds that can repeat

const char* CtxName(Ctx c) {
    switch (c) {
        case Ctx::Live:     return "Live";
        case Ctx::Command:  return "Command";
        case Ctx::Tick:     return "Tick";
        case Ctx::Load:     return "Load";
        case Ctx::PostInit: return "PostInit";
    }
    return "?";
}

void NoteLimited(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: det - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

uint16_t ReadCw() {
    uint16_t cw = 0;
    __asm { fnstcw cw }
    return cw;
}
void WriteCw(uint16_t cw) {
    __asm { fldcw cw }
}

void NoteCw(int point, uint16_t cw) {
    CwSeen& s = g_cw[point];
    for (int i = 0; i < s.n; ++i) {
        if (s.value[i] == cw) { ++s.count[i]; return; }
    }
    if (s.n < 4) {
        s.value[s.n] = cw;
        s.count[s.n] = 1;
        ++s.n;
        Logger::Info("Coop: det - the x87 control word at the %s: 0x%04X%s.", kPointName[point], cw,
                     cw == kCw ? " (the game's own)" : (point == P_PHASE_RAND ? " - NOT 0x027F inside a phase" : ", forced to 0x027F for the phase"));
        return;
    }
    ++s.other;
}

// at the entry of a phase: the word measured and set to 0x027F; returns what it was
uint16_t ForceCw(int point) {
    const uint16_t cw = ReadCw();
    NoteCw(point, cw);
    ++g_st.cwEntries;
    g_st.cwLast = cw;
    if (cw != kCw) {
        ++g_st.cwForced;
        WriteCw(kCw);
    }
    return cw;
}

// the CRT's rand() state of the GAME'S thread: read through the TLS on that thread (the CRT's per-thread data stays
// where it is for the thread's life), remembered for the other threads ("co det" runs on the harness's thread)
uint32_t* volatile g_hrMain = nullptr;
uint32_t* Holdrand() {
    if (!OnMainThread()) return g_hrMain;
    if (g_hrMain) return g_hrMain;
    const DWORD err = GetLastError();
    auto* ptd = static_cast<uint8_t*>(TlsGetValue(*reinterpret_cast<const DWORD*>(kCrtTlsSlot)));
    SetLastError(err);
    if (ptd) g_hrMain = reinterpret_cast<uint32_t*>(ptd + 0x14);
    return g_hrMain;
}

uint64_t NowUs() {
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<uint64_t>(c.QuadPart) * 1000000ull / static_cast<uint64_t>(freq.QuadPart);
}

// ---- the path thread (docs\COOP_PLAN.md §2.11) -----------------------------------------------------------------------
bool PathBusy() {
    const uint8_t s = *reinterpret_cast<const volatile uint8_t*>(kAddrPathState);
    return s == 2 || s == 4;
}

// The result of every order is in before the game's thread goes on: then it reaches the logic at the same tick on
// every machine and in every replay, whatever the speed of the processor (§4.1 item 8). The path thread computes
// from its order and its own statics only (no engine, no rand() - WP-30a Q11), so waiting cannot dead-lock it.
void WaitPathIdle(int where) {
    if (!PathBusy()) {
        g_pathStuck = false;
        return;
    }
    if (g_pathStuck) return;
    const uint64_t t0 = NowUs();
    uint32_t spins = 0;
    for (;;) {
        if (!PathBusy()) break;
        const uint64_t waited = NowUs() - t0;
        if (waited > 5000000ull) {
            ++g_st.pathTimeouts;
            g_pathStuck = true;
            Logger::Error("Coop: det - the path thread did not finish its order within 5 s (state %u, %s) - going on without waiting "
                          "until it is seen idle again (its result may reach the logic at another tick).",
                          static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(kAddrPathState)), kWhereName[where]);
            break;
        }
        if (++spins < 64) YieldProcessor();
        else if (waited < 20000ull) SwitchToThread();
        else Sleep(1);
    }
    const uint64_t us = NowUs() - t0;
    ++g_st.pathWaits;
    ++g_waitBy[where];
    g_st.pathWaitUs += us;
    if (us > g_st.pathWaitMaxUs) g_st.pathWaitMaxUs = us;
}

// ---- the census of rand() ----------------------------------------------------------------------------------------
bool Census(int kind, uint32_t ret) {
    const uint32_t key = (static_cast<uint32_t>(kind + 1) << 24) | (ret & 0x00FFFFFFu);
    const uint32_t h = (key * 2654435761u) >> 20;
    for (uint32_t i = 0; i < kCensus; ++i) {
        Slot& s = g_census[(h + i) & (kCensus - 1)];
        if (s.key == key) { ++s.count; return false; }
        if (s.key == 0) { s.key = key; s.count = 1; return true; }
    }
    return false;
}

int PhaseKind(Ctx c) {
    switch (c) {
        case Ctx::Command:  return K_CMD;
        case Ctx::Tick:     return K_TICK;
        case Ctx::Load:     return K_LOAD;
        case Ctx::PostInit: return K_POST;
        default:            return K_TICK;
    }
}

// ---- the hooks ---------------------------------------------------------------------------------------------------------
// rand: the shared generator (the CRT's, holdrand of the game's thread) in the four phases, not to the sound code;
// the local generator everywhere else on the game's thread (§4.1 item 1)
int __cdecl Hook_Rand() {
    const uint32_t ret = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
    if (!OnMainThread()) {
        g_otherThread.fetch_add(1, std::memory_order_relaxed);
        return o_rand();
    }
    const Ctx c = Context();
    const bool sound = ret >= kSoundBegin && ret < kSoundEnd;
    if (c != Ctx::Live && !sound) {
        const int v = o_rand();
        const int k = PhaseKind(c);
        ++g_st.shared[k];
        Census(k, ret);
        if ((g_st.shared[k] & 0x3F) == 1) NoteCw(P_PHASE_RAND, ReadCw());
        if (g_sink) g_sink(kKindLetter[k], ret, v);
        return v;
    }
    int kind;
    if (c != Ctx::Live) { kind = K_SOUND; ++g_st.soundInPhase; }
    else if (Timing::InRenderFrame()) { kind = K_RENDER; ++g_st.liveRender; }
    else { kind = K_LIVE; ++g_st.liveOther; }
    g_local = g_local * 214013u + 2531011u;
    const int v = static_cast<int>((g_local >> 16) & 0x7FFF);
    if (Census(kind, ret)) {
        if (kind == K_SOUND) NoteLimited(g_notes[0], 24, "rand() of the sound code from %06X inside the %s phase -> the local generator.", ret, CtxName(c));
        else if (kind == K_LIVE) NoteLimited(g_notes[1], 40, "rand() from %06X in the live context outside RenderFrame -> the local generator.", ret);
    }
    if (c == Ctx::Live && !sound && g_afterLoad) {
        // a draw after a load's seed, before the next tick: the load's own (0x0047EF70 ... - WP-13 makes it a phase)
        if (++g_st.liveAfterLoad <= 16) {
            NoteLimited(g_notes[7], 16, "rand() from %06X in the live context %u after the last load's srand (%s) -> the local generator.", ret,
                        g_st.liveAfterLoad, kind == K_RENDER ? "inside RenderFrame" : "outside RenderFrame");
        }
    }
    if (c == Ctx::Live && ((g_st.liveRender + g_st.liveOther) & 0xFF) == 1) NoteCw(P_LIVE_RAND, ReadCw());
    if (g_sink && g_sinkLocal) g_sink(kKindLetter[kind], ret, v);
    return v;
}

// srand: only the game's start (0x0040A2A1) and the AI's static Serialize (0x00414B4C: save - with the hook of time
// below the seed is the state itself - and load: the file's seed) call it. Always the shared state.
void __cdecl Hook_Srand(unsigned seed) {
    if (OnMainThread()) {
        const uint32_t ret = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
        const uint32_t* hr = Holdrand();
        const uint32_t before = hr ? *hr : 0;
        ++g_st.srandCalls;
        if (ret == kRetAiSrand && seed != before) {
            // the AI's static Serialize while loading (the save branch passes the state itself): the file's seed
            ++g_st.loads;
            g_st.liveAfterLoad = 0;
            g_notes[7] = 0;
            g_afterLoad = true;
        }
        NoteLimited(g_notes[2], 200, "srand(%08X) from %06X (%s context): the shared state %s (was %08X).", seed, ret, CtxName(Context()),
                    seed == before ? "unchanged" : "set", before);
    }
    o_srand(seed);
}

// time: the save's seed (the call 0x00414AB8 only) = the shared state - the file then holds the state the
// generator had at the save, the srand after it is a no-op (§4.1 item 3)
uint32_t __cdecl Hook_Time(uint32_t* out) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kRetSaveSeed && OnMainThread()) {
        const uint32_t v = SharedState();
        if (out) *out = v;
        ++g_st.saveSeeds;
        NoteLimited(g_notes[3], 64, "the save's seed (time() at 0x00414AB8) = the shared state %08X instead of the clock (%s context).", v,
                    CtxName(Context()));
        return v;
    }
    return o_time(out);
}

// the per-tick path step (Tick -> 0x004C755D -> 0x004D23D0): the thread idle before and after; a view rectangle that
// is not valid - the order of the requests does not depend on the camera (§4.1 item 7)
alignas(4) uint8_t g_noRect[0x14] = {};
uint32_t __fastcall Hook_PathStep(void* mgr, void* edx, void* a, void* b, void* rect) {
    if (!OnMainThread()) return o_step(mgr, edx, a, b, rect);
    ++g_st.pathSteps;
    if (rect && reinterpret_cast<const uint8_t*>(rect)[0x10]) ++g_rectValid;
    if (Context() != Ctx::Tick) {
        ++g_stepOutsideTick;
        NoteLimited(g_notes[4], 5, "the path step 0x005532A0 in the %s context (expected: the tick).", CtxName(Context()));
    }
    WaitPathIdle(W_STEP_BEFORE);
    const uint32_t r = o_step(mgr, edx, a, b, g_noRect);
    WaitPathIdle(W_STEP_AFTER);
    return r;
}

// the path thread's start (level, load 0x0055AED5, map change in the tick 0x004D2962): with a non-empty queue it
// orders the head at once - wait for it (§2.11)
uint32_t __fastcall Hook_PathStart(void* self, void* edx) {
    const uint32_t r = o_start(self, edx);
    if (OnMainThread()) {
        ++g_st.pathStarts;
        WaitPathIdle(W_START);
    }
    return r;
}

// G0 (A1.4): the noise probe - what the hidden sources WOULD have given an NPC in a phase: the game's own query
// 0x005B3C40 (thiscall(source, float pos[3]), ret 4 -> ax; reads the source's flag +0x4C and points, writes nothing) at
// the NPC's position [S+0x10] (as 0x0048A8CA..0x0048A938 does) for each source of the list (0x005B4E00, thiscall(list,
// i), ret 4). Diagnosis only (co noise probe on|off, test: SHERWOODFIX_COOP_NOISEPROBE=1): a scene exercises the guards'
// hearing when a source reaches an NPC above its decayed noise ("raised").
using PFN_SrcAt  = uint8_t*(__fastcall*)(uint8_t* list, void* edx, uint32_t i);
using PFN_SrcVol = uint32_t(__fastcall*)(uint8_t* src, void* edx, const float* pos);
constexpr uintptr_t kAddrSrcAt = 0x005B4E00, kAddrSrcVol = 0x005B3C40;
struct NoiseProbe {
    bool     on;
    uint32_t calls, hits, raised, maxVol, firstTick, nNpc;
    uint32_t npc[32];
};
NoiseProbe g_probe{};

void ProbeSources(uint8_t* npc, uint8_t* list, uint32_t noise) {
    const uint32_t b = *reinterpret_cast<const uint32_t*>(list + 8), e = *reinterpret_cast<const uint32_t*>(list + 0xC);
    if (!b || e <= b) return;
    const uint32_t n = (e - b) / 4;
    const uint8_t* S = *reinterpret_cast<uint8_t* const*>(npc + 0x50);
    if (!S) return;
    float pos[3];
    std::memcpy(pos, S + 0x10, sizeof(pos));
    ++g_probe.calls;
    uint32_t best = 0, bestI = 0;
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t* src = reinterpret_cast<PFN_SrcAt>(kAddrSrcAt)(list, nullptr, i);
        if (!src) continue;
        const uint32_t v = reinterpret_cast<PFN_SrcVol>(kAddrSrcVol)(src, nullptr, pos) & 0xFFFFu;
        if (v > best) { best = v; bestI = i; }
    }
    if (!best) return;
    ++g_probe.hits;
    if (best > g_probe.maxVol) g_probe.maxVol = best;
    if (best <= (noise & 0xFFFFu)) return;
    if (!g_probe.raised) g_probe.firstTick = Cmd::LevelTick();
    ++g_probe.raised;
    const uint32_t id = *reinterpret_cast<const uint32_t*>(npc + 0xC);
    for (uint32_t k = 0; k < g_probe.nNpc; ++k) if (g_probe.npc[k] == id) return;
    if (g_probe.nNpc < std::size(g_probe.npc)) {
        g_probe.npc[g_probe.nNpc++] = id;
        Logger::Info("Coop: det - noise probe: NPC %u at %.0f,%.0f - source %u of %u would give %u over its noise %u (level tick %u).",
                     id, pos[0], pos[1], bestI, n, best, noise & 0xFFFFu, Cmd::LevelTick());
    }
}

// the NPC's ambient noise (§2.9): the sources' list hidden for the call - no source counts, the noise only decays (the
// game's own code: the same value whoever asks first at a tick - the tick's NPC step or the drawing 0x004D4C81)
uint32_t __fastcall Hook_Noise(uint8_t* npc, void* edx) {
    if (g_noiseGame || !OnMainThread()) return o_noise(npc, edx);
    if (Context() == Ctx::Live) ++g_st.noiseLive; else ++g_st.noisePhase;
    uint8_t* snd = *reinterpret_cast<uint8_t* const volatile*>(kAddrSound);
    uint8_t* src = snd ? *reinterpret_cast<uint8_t* const*>(snd + 0x200) : nullptr;
    if (!src) return o_noise(npc, edx);
    auto* begin = reinterpret_cast<uint32_t*>(src + 8);
    auto* end = reinterpret_cast<uint32_t*>(src + 0xC);
    const uint32_t keep = *end;
    if (*begin && keep > *begin) {
        const uint32_t n = (keep - *begin) / 4;
        if (n > g_noiseSourcesMax) g_noiseSourcesMax = n;
    }
    *end = *begin;
    const uint32_t r = o_noise(npc, edx);
    *end = keep;
    if (g_probe.on && Context() != Ctx::Live) ProbeSources(npc, src, r);
    return r;
}

// A voice line with an owner (0x005A8B70; the AI 0x00419374 - "Hm?" of a guard -, the heroes 0x0049C137). The sound
// module calls owner->vtbl[0x9C](id) when the line is over - from its update in the loop pass (0x005A97A5), when
// timeGetTime minus the start reaches the line's length: a moment of REAL time, in the live context; the handler
// changes the AI (the soldier's 0x0048ED90: its state back to 0x79). With its sound off the game calls the handler at
// once, inside 0x005A8B70 (0x005A8CE9). In the co-op process the logic always runs that way: the line is played for
// the ear without an owner (nothing calls back later) and the owner hears at once that it is over - as the game
// does with its sound off, the same on every machine, whatever the tick's length or the sound options.
uint32_t __fastcall Hook_Say(void* snd, void* edx, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint8_t* owner) {
    if (g_voiceGame || !owner || !OnMainThread()) return o_say(snd, edx, a1, a2, a3, a4, a5, owner);
    const uint32_t r = o_say(snd, edx, a1, a2, a3, a4, a5, nullptr);
    if (Context() == Ctx::Live) ++g_st.voicesLive; else ++g_st.voicesPhase;
    auto* vt = *reinterpret_cast<uint8_t* const*>(owner);
    const auto fn = *reinterpret_cast<const PFN_VoiceEnd*>(vt + kVoiceEndSlot);
    fn(owner, nullptr, a3);
    return r;
}

// ---- the volatile fields (WP-11b; see coop_det.h) ----------------------------------------------------------------------
// The element lists of the hash (live, actors, the sorted master list, two of effects): every element once.
constexpr int kVolLists[] = { 0x48D8, 0x4918, 0x49D8, 0x49B8, 0x4998 };
constexpr int kVolMax = 6000;
constexpr int E_DrawBegin = 0x48FC, E_DrawEnd = 0x4900;       // the draw list (rebuilt by coop_view at stage 300)
constexpr int EL_Id = 0x0C, EL_Shown = 0x12, EL_Move = 0x70, EL_MovePath = 0x71, EL_Hover = 0x92, EL_HoverA0 = 0xA0,
              EL_HoverA4 = 0xA4;
constexpr int kDrawSlot = 0x24;                               // the element's draw method (0x004D121D: call [vtbl+0x24])
constexpr uintptr_t kDrawPc  = 0x00491570;                    // PC draw: [el+0x12] == 0 -> +0x71 = +0x70 = 0 (0x004917E9)
constexpr uintptr_t kDrawNpc = 0x00486A80;                    // NPC / soldier draw (3 vtables): the same (0x00486AE9)
// 1.4.4 (coop_det.h, docs\coop\NET2.md): an arrow's draw (vtable 0x00678288) stops a landed arrow - [el+0x12] == 1,
// [el+0x140] <= 0 (signed) and S+0x2C..+0x34 == S+0x10..+0x18 (each fcomp's C3: equal or unordered) -> [el+0x12] = 0
constexpr uintptr_t kDrawArrow = 0x004A6CB0;
constexpr int EL_ArrowWait = 0x140, S_Pos = 0x10, S_PrevPos = 0x2C;
// 0x004A6CB0 .. 0x004A6CFA: the rule (read from Game.exe on 2026-12-17) - cmp [esi+0x12],1 / mov eax,[esi+0x140] ... jg /
// fld [S+0x2C] fcomp [S+0x10] .. [S+0x34] / [S+0x18] (fnstsw; test ah,0x40; je) / mov byte [esi+0x12],0
const uint8_t kArrowDrawRule[] = {
    0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1, 0x80, 0x7E, 0x12, 0x01, 0x0F, 0x85, 0x43, 0x01, 0x00, 0x00, 0x8B, 0x86, 0x40, 0x01,
    0x00, 0x00, 0x53, 0x55, 0x57, 0x85, 0xC0, 0x7F, 0x33, 0x8B, 0x4E, 0x50, 0xD9, 0x41, 0x2C, 0xD8, 0x59, 0x10, 0xDF, 0xE0,
    0xF6, 0xC4, 0x40, 0x74, 0x23, 0xD9, 0x41, 0x30, 0xD8, 0x59, 0x14, 0xDF, 0xE0, 0xF6, 0xC4, 0x40, 0x74, 0x16, 0xD9, 0x41,
    0x34, 0xD8, 0x59, 0x18, 0xDF, 0xE0, 0xF6, 0xC4, 0x40, 0x74, 0x09, 0xC6, 0x46, 0x12, 0x00 };
constexpr uintptr_t kArrowVtable = 0x00678288;
bool g_arrowOk = false;                                       // checked once (Install); off: no arrow is touched
volatile bool g_arrowsOn = true;

// WP-31b: and a hero's AIM (PCs, type 0xC) - the armed action's preview 0x004D9700, run by the DRAWING's hover 0x004DD410 for the local
// player, turns his first selected hero towards the pointer and poses him (measured on F2 after arming by key: the sprite's
// facing S+0xD8 and animation S+0x184..0x189, +0x13C, +0x148 - in the light hash - and S+0xDA (the full hash); a remote player's hero was never posed
// here, the local one only here). Between the ticks that is the local view; the tick must not see it (an action's click
// poses the hero in the command, ClickPreview in coop_cmd, the same on every machine)
struct Vol { uint8_t* el; uint32_t id; uint32_t a0; uint16_t a4; uint8_t f70, f71, b92; uint8_t aim; uint8_t face[4]; uint8_t anim[6]; uint8_t f13C, f148;
             uint8_t arrow, f12; };
constexpr int EL_Type = 0x04, EL_Sprite = 0x50, EL_Aim13C = 0x13C, EL_Aim148 = 0x148, S_Face = 0xD8, S_Anim = 0x184;
Vol      g_vol[kVolMax];                 // the snapshot after the last tick
int      g_volN = 0;
bool     g_volValid = false;
uint8_t* g_volE = nullptr;
uint32_t g_volTick = 0, g_volLoads = 0;
Vol      g_volDlg[kVolMax];              // the phase's values while a dialog loop inside it runs (one level)
int      g_volDlgN = -1;
int      g_volDlgDepth = 0;
uint8_t* g_volCur[kVolMax];              // the elements now, sorted by address
int      g_volCurN = 0;
volatile bool g_volOn = true;
VolatileStats g_vs{};
bool     g_volFirstNoted = false;
uint32_t g_volNotes = 0;

// 1.4.2, the hover outline in the drawing (coop_det.h): the local player's preview marks of the last command phase
struct Mark { uint8_t* el; uint32_t id; uint32_t a0; uint16_t a4; };
struct MarkSave { uint8_t* el; uint8_t b92; };
constexpr int kMarkMax = 16;
Mark     g_mark[kMarkMax];
int      g_markN = 0;
bool     g_markValid = false;           // checked against the elements at stage 700 - for the frames until the next phase
uint8_t* g_markE = nullptr;
uint32_t g_markTick = 0, g_markLoads = 0;
MarkSave g_markSave[kVolMax];           // LocalMarksBegin: every element's +0x92 before the local preview
int      g_markSaveN = -1;
volatile bool g_hoverClear = true;      // co det marks off (test): the drawing sees the phases' marks as before 1.4.2
struct MarkStats { uint32_t ticks, cleared, phases, recorded, frames, applied, dropped; };
MarkStats g_ms{};

// the elements of the lists, raw (no C++ object here: SEH)
int CollectRaw(uint8_t* E, uint8_t** out, int max) {
    int n = 0;
    __try {
        for (int off : kVolLists) {
            uint8_t** it  = *reinterpret_cast<uint8_t***>(E + off + 4);
            uint8_t** end = *reinterpret_cast<uint8_t***>(E + off + 8);
            if (!it || end < it || end - it > 4096) continue;
            for (; it < end && n < max; ++it) if (*it) out[n++] = *it;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

bool CollectCurrent(uint8_t* E) {
    const int n = CollectRaw(E, g_volCur, kVolMax);
    if (n < 0) { g_volCurN = 0; return false; }
    std::sort(g_volCur, g_volCur + n);
    g_volCurN = static_cast<int>(std::unique(g_volCur, g_volCur + n) - g_volCur);
    return true;
}

bool Present(const uint8_t* el) { return std::binary_search(g_volCur, g_volCur + g_volCurN, const_cast<uint8_t*>(el)); }

// the element's draw method (vtable slot +0x24); the caller holds an SEH frame
uintptr_t DrawOf(const uint8_t* el) {
    const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(el);
    return vt ? *reinterpret_cast<const uintptr_t*>(vt + kDrawSlot) : 0;
}
bool IsArrow(const uint8_t* el) { return g_arrowOk && DrawOf(el) == kDrawArrow; }

// the arrow draw's rule on the values in memory (the caller holds an SEH frame): true = the draw would stop it now
bool SameAsDraw(float a, float b) { return !(a < b) && !(a > b); }   // fcomp + "test ah, 0x40": equal or unordered
bool ArrowWouldStop(const uint8_t* el) {
    if (el[EL_Shown] != 1 || *reinterpret_cast<const int32_t*>(el + EL_ArrowWait) > 0) return false;
    const uint8_t* S = *reinterpret_cast<uint8_t* const*>(el + EL_Sprite);
    if (!S) return false;
    for (int k = 0; k < 3; ++k) {
        float prev, cur;
        std::memcpy(&prev, S + S_PrevPos + 4 * k, 4);
        std::memcpy(&cur, S + S_Pos + 4 * k, 4);
        if (!SameAsDraw(prev, cur)) return false;
    }
    return true;
}

// the fields of the current elements into buf; -1 on a fault
int ReadVolatile(Vol* buf) {
    int n = 0;
    __try {
        for (int i = 0; i < g_volCurN; ++i) {
            uint8_t* el = g_volCur[i];
            Vol& v = buf[n++];
            v.el = el;
            v.id = *reinterpret_cast<const uint32_t*>(el + EL_Id);
            v.f70 = el[EL_Move];
            v.f71 = el[EL_MovePath];
            v.b92 = el[EL_Hover];
            v.a0 = *reinterpret_cast<const uint32_t*>(el + EL_HoverA0);
            v.a4 = *reinterpret_cast<const uint16_t*>(el + EL_HoverA4);
            const uint8_t* S = *reinterpret_cast<uint8_t* const*>(el + EL_Sprite);
            v.aim = ((*reinterpret_cast<const uint32_t*>(el + EL_Type) & 0xF) == 0xC && S) ? 1 : 0;  // a PC (a hero) with a sprite
            if (v.aim) {
                std::memcpy(v.face, S + S_Face, 4);
                std::memcpy(v.anim, S + S_Anim, 6);
                v.f13C = el[EL_Aim13C];
                v.f148 = el[EL_Aim148];
            }
            v.arrow = IsArrow(el) ? 1 : 0;
            v.f12 = el[EL_Shown];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// buf back into the elements still there (same address, same id); the counters say what differed
// 1.4.4: the arrows whose flight flag went back to 1 (checked after the frame's effect: still flying = stopped early)
constexpr int kArrowBackMax = 64;
struct BackCount { uint32_t f70, f71, b92, a0, a4, missing, aim, arrow; uint8_t* arrowBack[kArrowBackMax]; int arrowBackN; };
bool WriteVolatile(const Vol* buf, int n, BackCount& c) {
    __try {
        for (int i = 0; i < n; ++i) {
            const Vol& v = buf[i];
            uint8_t* el = v.el;
            if (!Present(el) || *reinterpret_cast<const uint32_t*>(el + EL_Id) != v.id) { ++c.missing; continue; }
            if (el[EL_Move] != v.f70) { el[EL_Move] = v.f70; ++c.f70; }
            if (el[EL_MovePath] != v.f71) { el[EL_MovePath] = v.f71; ++c.f71; }
            if (el[EL_Hover] != v.b92) { el[EL_Hover] = v.b92; ++c.b92; }
            if (*reinterpret_cast<uint32_t*>(el + EL_HoverA0) != v.a0) { *reinterpret_cast<uint32_t*>(el + EL_HoverA0) = v.a0; ++c.a0; }
            if (*reinterpret_cast<uint16_t*>(el + EL_HoverA4) != v.a4) { *reinterpret_cast<uint16_t*>(el + EL_HoverA4) = v.a4; ++c.a4; }
            uint8_t* S = *reinterpret_cast<uint8_t**>(el + EL_Sprite);
            if (v.aim && S) {
                bool back = false;
                if (std::memcmp(S + S_Face, v.face, 4) != 0) { std::memcpy(S + S_Face, v.face, 4); back = true; }
                if (std::memcmp(S + S_Anim, v.anim, 6) != 0) { std::memcpy(S + S_Anim, v.anim, 6); back = true; }
                if (el[EL_Aim13C] != v.f13C) { el[EL_Aim13C] = v.f13C; back = true; }
                if (el[EL_Aim148] != v.f148) { el[EL_Aim148] = v.f148; back = true; }
                if (back) ++c.aim;
            }
            if (v.arrow && g_arrowsOn && IsArrow(el) && el[EL_Shown] != v.f12) {
                el[EL_Shown] = v.f12;
                ++c.arrow;
                if (v.f12 == 1 && c.arrowBackN < kArrowBackMax) c.arrowBack[c.arrowBackN++] = el;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// What one frame of the game does to the move flags: every element of the draw list is drawn through its slot +0x24;
// the PC's and the NPC / soldier's draw zero +0x70 / +0x71 when [el+0x12] == 0 (an element hidden / not shown). The
// draw list is the one the next frame draws (coop_view rebuilt it at stage 300; otherwise the last frame's - an entry
// not among the elements now is skipped, never read). Returns the elements zeroed, -1 on a fault.
// 1.4.4: and an arrow's draw stops a landed arrow (ArrowWouldStop - here on the true positions: MotionSmooth's overrides
// are back since stage 300, or a dialog's frames restored theirs); *arrows = the arrows stopped.
int FrameEffect(uint8_t* E, uint32_t* arrows = nullptr) {
    int zeroed = 0;
    uint32_t stopped = 0;
    if (arrows) *arrows = 0;
    __try {
        uint8_t** it  = *reinterpret_cast<uint8_t***>(E + E_DrawBegin);
        uint8_t** end = *reinterpret_cast<uint8_t***>(E + E_DrawEnd);
        if (!it || end < it || end - it > 4096) return 0;
        for (; it < end; ++it) {
            uint8_t* el = *it;
            if (!el || !Present(el)) continue;
            const uintptr_t draw = DrawOf(el);
            if ((draw == kDrawPc || draw == kDrawNpc) && el[EL_Shown] == 0 && (el[EL_Move] || el[EL_MovePath])) {
                el[EL_Move] = 0;
                el[EL_MovePath] = 0;
                ++zeroed;
            } else if (draw == kDrawArrow && g_arrowOk && g_arrowsOn && ArrowWouldStop(el)) {
                el[EL_Shown] = 0;
                ++stopped;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (arrows) *arrows = stopped;
        return -1;
    }
    if (arrows) *arrows = stopped;
    return zeroed;
}

// 1.4.4: after the snapshot was put back and the frame's effect applied - the arrows put back to "flying" that the true
// positions keep flying: this machine's drawing had stopped them early (MotionSmooth's alpha-0 frame). Counted, noted.
uint32_t g_arrowNotes = 0;
void CountEarlyArrows(const BackCount& c, uint32_t* early) {
    uint32_t n = 0;
    __try {
        for (int i = 0; i < c.arrowBackN; ++i) {
            uint8_t* el = c.arrowBack[i];
            if (el[EL_Shown] != 1) continue;
            ++n;
            NoteLimited(g_arrowNotes, 12, "an arrow (element %u) this machine's drawing stopped a tick early (smooth motion's frame at the "
                        "previous position) flies on - the tick stops it, from the true positions, on every machine (level tick %u).",
                        *reinterpret_cast<const uint32_t*>(el + EL_Id), Cmd::LevelTick());
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    *early = n;
}

void TakeSnapshot(uint8_t* E, const char* why) {
    g_volValid = false;
    if (!E || !CollectCurrent(E)) { NoteLimited(g_volNotes, 10, "the volatile fields: the element lists could not be read (%s) - no snapshot.", why); return; }
    const int n = ReadVolatile(g_vol);
    if (n < 0) { NoteLimited(g_volNotes, 10, "the volatile fields: a fault reading the elements (%s) - no snapshot.", why); return; }
    g_volN = n;
    g_volE = E;
    g_volTick = Cmd::LevelTick();
    g_volLoads = g_st.loads;
    g_volValid = true;
    ++g_vs.snapshots;
    g_vs.elements = n;
}

// before the command phase: the snapshot back, then the frame's effect (stage 400, before coop_cmd)
void RestoreVolatile(uint8_t* E) {
    g_vs.lastFlags = g_vs.lastHover = g_vs.lastZeroed = g_vs.lastMissing = 0;
    g_markN = 0;            // 1.4.2: this phase's local preview (coop_cmd's FramePreviews) makes them anew
    g_markValid = false;
    if (!g_volOn || !E || !Cmd::LevelActive()) return;
    if (!CollectCurrent(E)) return;
    ++g_vs.restores;
    BackCount c{};
    const bool valid = g_volValid && g_volE == E && g_volTick == Cmd::LevelTick() && g_volLoads == g_st.loads;
    if (valid) {
        if (!WriteVolatile(g_vol, g_volN, c)) NoteLimited(g_volNotes, 10, "the volatile fields: a fault putting the snapshot back at tick %u.", Cmd::LevelTick());
    } else {
        ++g_vs.noSnapshot;
        if (!g_volFirstNoted) {
            g_volFirstNoted = true;
            Logger::Info("Coop: det - the volatile fields at level tick %u: no snapshot of the last tick (%s) - taken as found, the frame's "
                         "effect applied (WP-13: a snapshot right after the load).", Cmd::LevelTick(),
                         !g_volValid ? "none yet" : (g_volLoads != g_st.loads ? "a load since" : "another level or tick"));
        }
    }
    g_volValid = false;     // one use: the next command phase needs the next tick's snapshot
    uint32_t arrows = 0, early = 0;
    const int z = FrameEffect(E, &arrows);
    CountEarlyArrows(c, &early);
    g_vs.changed70 += c.f70; g_vs.changed71 += c.f71; g_vs.changed92 += c.b92; g_vs.changedA0 += c.a0; g_vs.changedA4 += c.a4;
    g_vs.changedAim += c.aim;
    g_vs.missing += c.missing;
    g_vs.lastFlags = c.f70 + c.f71;
    g_vs.lastHover = c.b92 + c.a0 + c.a4;
    g_vs.lastMissing = c.missing;
    if (z > 0) { g_vs.frameZeroed += static_cast<uint32_t>(z); g_vs.lastZeroed = static_cast<uint32_t>(z); }
    g_vs.changedArrow += c.arrow;
    g_vs.frameArrows += arrows;
    g_vs.arrowEarly += early;
    g_vs.lastArrows = arrows;
    g_vs.lastEarly = early;
}

// a dialog loop inside a phase: the phase's values kept, put back after it (+ the frame's effect - the dialog's
// frames are frames of the game); one level (a dialog inside a dialog keeps the outer one's)
void VolatileDialog(bool entering, Ctx phase) {
    if (phase == Ctx::Live || !g_volOn) return;
    uint8_t* E = *reinterpret_cast<uint8_t* const volatile*>(0x006C0FA8);
    if (entering) {
        if (g_volDlgDepth++ > 0) { ++g_vs.dialogSkipped; return; }
        g_volDlgN = -1;
        if (!E || !CollectCurrent(E)) return;
        g_volDlgN = ReadVolatile(g_volDlg);
        if (g_volDlgN >= 0) ++g_vs.dialogSaves;
        return;
    }
    if (g_volDlgDepth == 0 || --g_volDlgDepth > 0) return;
    if (g_volDlgN < 0 || !E || !CollectCurrent(E)) { g_volDlgN = -1; return; }
    BackCount c{};
    WriteVolatile(g_volDlg, g_volDlgN, c);
    uint32_t arrows = 0, early = 0;
    const int z = FrameEffect(E, &arrows);
    CountEarlyArrows(c, &early);
    if (z > 0) g_vs.frameZeroed += static_cast<uint32_t>(z);
    g_vs.changedArrow += c.arrow;
    g_vs.frameArrows += arrows;
    g_vs.arrowEarly += early;
    g_vs.missing += c.missing;
    ++g_vs.dialogRestores;
    g_volDlgN = -1;
}

// ---- the hover outline in the drawing (1.4.2; coop_det.h; the state is above RestoreVolatile) ----------------------------
uint8_t* EngineNow() { return *reinterpret_cast<uint8_t* const volatile*>(0x006C0FA8); }

// stage 700, after the snapshot (g_volCur is the elements now): the drawing starts without the phases' marks; the
// local player's preview marks checked against the elements that are still there
void HoverAfterTick(uint8_t* E) {
    ++g_ms.ticks;
    uint32_t cleared = 0;
    __try {
        for (int i = 0; i < g_volCurN; ++i) {
            uint8_t* el = g_volCur[i];
            if (el[EL_Hover]) { el[EL_Hover] = 0; ++cleared; }
        }
        int k = 0;
        for (int i = 0; i < g_markN; ++i) {
            const Mark& m = g_mark[i];
            if (Present(m.el) && *reinterpret_cast<const uint32_t*>(m.el + EL_Id) == m.id) g_mark[k++] = m;
            else ++g_ms.dropped;
        }
        g_markN = k;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_markN = 0;
    }
    g_ms.cleared += cleared;
    g_markValid = g_markN > 0;
    g_markE = E;
    g_markTick = Cmd::LevelTick();
    g_markLoads = g_st.loads;
}

// ---- tick stages -------------------------------------------------------------------------------------------------------
// 400, before coop_cmd's stage: the command phase comes next
bool StageCmdEntry(Tick::Info& t) {
    const uint16_t cw = ForceCw(P_CMD);
    if (cw != kCw) {
        g_cwRestore = true;
        g_cwLive = cw;
    }
    WaitPathIdle(W_CMD);
    RestoreVolatile(t.engine);
    if (g_afterLoad) {
        g_afterLoad = false;
        Logger::Info("Coop: det - the first tick after a load: %u rand() of the live context (not the sound code) came between the load's "
                     "srand and it (the local generator; WP-13's phase \"loading\" makes them shared).", g_st.liveAfterLoad);
    }
    return true;
}

// 500 kTickEnter (context Tick): the TICK VIEW's part of det
bool StageTickEnter(Tick::Info& t) {
    ForceCw(P_TICK);
    WaitPathIdle(W_TICK);
    g_zoomActive = false;
    g_zoomE = t.engine;
    if (!t.engine) return true;
    uint8_t* E = t.engine;
    g_zoomLocal[0] = E[E_ZoomA];
    g_zoomLocal[1] = E[E_ZoomB];
    g_zoomActive = true;
    if (g_zoomLocal[0] || g_zoomLocal[1]) {
        E[E_ZoomA] = 0;
        E[E_ZoomB] = 0;
        ++g_st.zoomTicks;
        NoteLimited(g_notes[5], 10, "the zoom animation runs (flags %u/%u) - 0 for the tick, the world goes on.", g_zoomLocal[0], g_zoomLocal[1]);
    }
    return true;
}

// 700 kTickLeave: the local zoom flags back, unless the tick set them itself; the volatile fields' snapshot
void StageTickLeave(Tick::Info& t) {
    if (g_zoomActive && g_zoomE) {
        uint8_t* E = g_zoomE;
        if (E[E_ZoomA] == 0 && E[E_ZoomB] == 0) {
            E[E_ZoomA] = g_zoomLocal[0];
            E[E_ZoomB] = g_zoomLocal[1];
        } else {
            ++g_st.zoomByTick;
            NoteLimited(g_notes[6], 10, "the tick set the zoom flags itself (%u/%u) - they stay.", E[E_ZoomA], E[E_ZoomB]);
        }
    }
    g_zoomActive = false;
    if (g_volOn && t.engine && Cmd::LevelActive()) {
        TakeSnapshot(t.engine, "after the tick");
        // 1.4.2: the phase's hover marks stay the snapshot's (the next phase), the drawing gets only this machine's
        if (g_volValid && g_hoverClear) HoverAfterTick(t.engine);
    }
}

// 995: the live x87 word back (only when the attempt met another one)
void StageCwBack(Tick::Info&) {
    if (g_cwRestore) {
        WriteCw(g_cwLive);
        g_cwRestore = false;
    }
}

// a dialog loop opened inside a phase (coop_cmd's OnDialog; the context is Live for it): its drawing steps the local
// zoom - the local flags in for its time; after it the x87 word of the phase again
void OnDialogInPhase(bool entering, Ctx phase) {
    uint8_t* E = g_zoomE;
    const bool zoom = phase == Ctx::Tick && g_zoomActive && E;
    if (entering) {
        if (zoom) {
            g_zoomTick[0] = E[E_ZoomA];
            g_zoomTick[1] = E[E_ZoomB];
            E[E_ZoomA] = g_zoomLocal[0];
            E[E_ZoomB] = g_zoomLocal[1];
        }
        VolatileDialog(true, phase);
        return;
    }
    if (zoom) {
        g_zoomLocal[0] = E[E_ZoomA];
        g_zoomLocal[1] = E[E_ZoomB];
        E[E_ZoomA] = g_zoomTick[0];
        E[E_ZoomB] = g_zoomTick[1];
    }
    VolatileDialog(false, phase);
    ForceCw(P_DIALOG);
}

// ---- "co" verbs (the harness's thread) -------------------------------------------------------------------------------
void HarnessDir(char* out, size_t size) {
    std::snprintf(out, size, "%s", Coop::TestDir());                // WP-LAN-2: test outputs (tools\ only in test mode)
}

bool ValidLabel(const char* s) {
    if (!s[0] || std::strlen(s) > 24) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) return false;
    }
    return true;
}

// the census into `path`: rows written, -1 = the file could not be written
int WriteCensusTo(const char* path) {
    FILE* f = std::fopen(path, "w");
    if (!f) return -1;
    std::fprintf(f, "# rand() on the game's thread since the start, by kind and return address (coop_det, WP-10b)\n");
    for (int k = 0; k < K_COUNT; ++k) {
        uint64_t sum = 0;
        uint32_t callers = 0;
        for (const Slot& s : g_census) if (s.key && static_cast<int>(s.key >> 24) == k + 1) { sum += s.count; ++callers; }
        std::fprintf(f, "# %-22s calls=%llu callers=%u\n", kKindName[k], static_cast<unsigned long long>(sum), callers);
    }
    std::fprintf(f, "# other threads=%u (their own CRT state)\n", g_otherThread.load());
    int rows = 0;
    for (int k = 0; k < K_COUNT; ++k) {
        // by count, largest first (a plain selection: the table is small)
        static bool used[kCensus];
        std::memset(used, 0, sizeof(used));
        for (;;) {
            int best = -1;
            for (uint32_t i = 0; i < kCensus; ++i) {
                const Slot& s = g_census[i];
                if (!s.key || used[i] || static_cast<int>(s.key >> 24) != k + 1) continue;
                if (best < 0 || s.count > g_census[best].count) best = static_cast<int>(i);
            }
            if (best < 0) break;
            used[best] = true;
            std::fprintf(f, "%-22s %06X %u\n", kKindName[k], g_census[best].key & 0x00FFFFFFu, g_census[best].count);
            ++rows;
        }
    }
    std::fclose(f);
    return rows;
}

void WriteCensus(const char* name, char* out, size_t size) {
    char path[MAX_PATH];
    HarnessDir(path, sizeof(path));
    const size_t len = std::strlen(path);
    std::snprintf(path + len, sizeof(path) - len, "coop_rand_%s.txt", name);
    const int rows = WriteCensusTo(path);
    if (rows < 0) std::snprintf(out, size, "err cannot write %s", path);
    else std::snprintf(out, size, "ok %d rows -> %s", rows, path);
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "dethelp")) {
        std::snprintf(out, size, "ok co det | co det marks on|off | co seed [X] | co noise det|game | co voice det|game | co randdump [NAME] | "
                                 "co hash | co dump [NAME] | co dumpevery N | co randlog shared|all | co rawdump off|IDS | co hashhelp");
        return true;
    }
    if (!std::strcmp(verb, "det")) {
        // 1.4.2: "co det marks on|off" - the drawing without the phases' hover marks (on) or as before (off)
        char sub[16] = {}, val[8] = {};
        if (std::sscanf(args, "%15s %7s", sub, val) == 2 && !std::strcmp(sub, "marks")) {
            g_hoverClear = !std::strcmp(val, "on");
            if (!g_hoverClear) { g_markN = 0; g_markValid = false; }
        }
        Describe(out, size);
        return true;
    }
    if (!std::strcmp(verb, "seed")) {
        if (*args) {
            char* end = nullptr;
            const unsigned long v = std::strtoul(args, &end, 0);
            if (end == args) { std::snprintf(out, size, "err usage: co seed [X] (0x... or decimal)"); return true; }
            g_seed = static_cast<uint32_t>(v);
        }
        std::snprintf(out, size, "ok seed=%08X (the shared state at a test session's tick 0); the shared state now %08X", g_seed, SharedState());
        return true;
    }
    if (!std::strcmp(verb, "noise")) {
        if (!std::strcmp(args, "det")) g_noiseGame = false;
        else if (!std::strcmp(args, "game")) g_noiseGame = true;
        else if (!std::strcmp(args, "probe on")) g_probe.on = true;
        else if (!std::strcmp(args, "probe off")) g_probe.on = false;
        else if (*args) { std::snprintf(out, size, "err usage: co noise det|game|probe on|probe off"); return true; }
        std::snprintf(out, size, "ok noise=%s (%s)", g_noiseGame ? "game" : "det",
                      g_noiseGame ? "the original: the sound sources registered by drawing count" : "no sound source counts - the NPC's noise only decays");
        return true;
    }
    if (!std::strcmp(verb, "voice")) {
        if (!std::strcmp(args, "det")) g_voiceGame = false;
        else if (!std::strcmp(args, "game")) g_voiceGame = true;
        else if (*args) { std::snprintf(out, size, "err usage: co voice det|game"); return true; }
        std::snprintf(out, size, "ok voice=%s (%s)", g_voiceGame ? "game" : "det",
                      g_voiceGame ? "the original: a line's owner hears its end from the sound update, in real time"
                                  : "a line is over at once for the logic, as with the game's sound off; the ear hears it all");
        return true;
    }
    if (!std::strcmp(verb, "randdump")) {
        char name[32] = "det";
        if (*args && std::sscanf(args, "%31s", name) == 1 && !ValidLabel(name)) { std::snprintf(out, size, "err usage: co randdump [NAME]"); return true; }
        WriteCensus(name, out, size);
        return true;
    }
    return false;
}
} // namespace

// ---- public ------------------------------------------------------------------------------------------------------------
uint32_t SharedState() {
    const uint32_t* hr = Holdrand();
    return hr ? *hr : 0;
}

void SetSessionSeed(uint32_t seed) {
    if (!OnMainThread()) return;
    const uint32_t before = SharedState();
    if (o_srand) o_srand(seed);
    else if (uint32_t* hr = Holdrand()) *hr = seed;
    Logger::Info("Coop: det - the session seed %08X is the shared generator's state now (was %08X).", seed, before);
}

uint32_t SessionSeed() { return g_seed; }

void SetRandSink(RandSink fn, bool local) {
    g_sinkLocal = local;
    g_sink = fn;
}

void PhaseEnter(Ctx phase) {
    if (!g_installed || !OnMainThread()) return;
    const uint16_t cw = ForceCw(P_API);
    if (cw != kCw) {
        g_cwApiRestore = true;
        g_cwApiLive = cw;
    }
    WaitPathIdle(W_API);
    (void)phase;
}

void PhaseLeave(Ctx phase) {
    if (!g_installed || !OnMainThread()) return;
    WaitPathIdle(W_API);
    if (g_cwApiRestore) {
        WriteCw(g_cwApiLive);
        g_cwApiRestore = false;
    }
    (void)phase;
}

const Stats& Counters() {
    g_st.otherThread = g_otherThread.load(std::memory_order_relaxed);
    return g_st;
}

uint64_t SharedTotal() { return g_st.shared[0] + g_st.shared[1] + g_st.shared[2] + g_st.shared[3]; }
bool NoiseHookOn() { return g_hNoise && !g_noiseGame; }

bool WriteCensus(const char* session, const char* tag) {
    char path[MAX_PATH];
    HarnessDir(path, sizeof(path));
    const size_t len = std::strlen(path);
    std::snprintf(path + len, sizeof(path) - len, "coop_%s_%s_census.txt", session, tag);
    return WriteCensusTo(path) >= 0;
}

const VolatileStats& Volatile() { return g_vs; }
void SetVolatileOn(bool on) { g_volOn = on; if (!on) g_volValid = false; }
bool VolatileOn() { return g_volOn; }
void SetArrowsOn(bool on) { g_arrowsOn = on; }
bool ArrowsOn() { return g_arrowsOn && g_arrowOk; }
void VolatileSnapshot(const char* why) {
    if (!g_installed || !OnMainThread()) return;
    TakeSnapshot(*reinterpret_cast<uint8_t* const volatile*>(0x006C0FA8), why ? why : "VolatileSnapshot");
}

// ---- the hover outline in the drawing (1.4.2) --------------------------------------------------------------------------
// Before the local player's frame preview: every element's +0x92 noted and set to 0, so that the hover's own marks show;
// after it: the marked ones are the local player's marks, every other element gets its +0x92 back - the elements end
// exactly as the hover alone leaves them (it only ever SETS a mark: +0x92 = 1 with +0xA0 / +0xA4).
void LocalMarksBegin() {
    g_markSaveN = -1;
    if (!g_installed || !g_hoverClear || !OnMainThread()) return;
    uint8_t* E = EngineNow();
    if (!E || !CollectCurrent(E)) return;
    int n = 0;
    __try {
        for (int i = 0; i < g_volCurN && n < kVolMax; ++i) {
            g_markSave[n].el = g_volCur[i];
            g_markSave[n].b92 = g_volCur[i][EL_Hover];
            ++n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    __try {
        for (int i = 0; i < n; ++i) g_markSave[i].el[EL_Hover] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_markSaveN = n;
}

void LocalMarksEnd() {
    if (g_markSaveN < 0) return;
    const int n = g_markSaveN;
    g_markSaveN = -1;
    g_markN = 0;
    __try {
        for (int i = 0; i < n; ++i) {
            uint8_t* el = g_markSave[i].el;
            if (el[EL_Hover]) {
                if (g_markN < kMarkMax) {
                    Mark& m = g_mark[g_markN++];
                    m.el = el;
                    m.id = *reinterpret_cast<const uint32_t*>(el + EL_Id);
                    m.a0 = *reinterpret_cast<const uint32_t*>(el + EL_HoverA0);
                    m.a4 = *reinterpret_cast<const uint16_t*>(el + EL_HoverA4);
                }
            } else {
                el[EL_Hover] = g_markSave[i].b92;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_markN = 0;
    }
    ++g_ms.phases;
    if (g_markN) ++g_ms.recorded;
}

// a frame in an action's cursor mode (the live hover not run): the local player's marks, as the live hover would set them
void ApplyLocalMarks() {
    ++g_ms.frames;
    if (!g_markValid || !g_markN || !g_hoverClear || !OnMainThread()) return;
    if (EngineNow() != g_markE || Cmd::LevelTick() != g_markTick || g_st.loads != g_markLoads) { g_markValid = false; return; }
    __try {
        for (int i = 0; i < g_markN; ++i) {
            const Mark& m = g_mark[i];
            if (*reinterpret_cast<const uint32_t*>(m.el + EL_Id) != m.id) continue;
            m.el[EL_Hover] = 1;
            *reinterpret_cast<uint32_t*>(m.el + EL_HoverA0) = m.a0;
            *reinterpret_cast<uint16_t*>(m.el + EL_HoverA4) = m.a4;
            ++g_ms.applied;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_markValid = false;
    }
}

void ClearLocalMarks() { g_markN = 0; g_markValid = false; }

void Describe(char* out, size_t size) {
    const Stats& s = Counters();
    int pos = std::snprintf(out, size,
                            "ok det hooks=rand:%d srand:%d time:%d step:%d start:%d noise:%d voice:%d seed=%08X state=%08X "
                            "shared=c%llu/t%llu/l%llu/p%llu local=sound%llu/render%llu/live%llu otherThreads=%llu srand=%u saveSeeds=%u "
                            "path=steps%u/starts%u/waits%u(cmd%u tick%u before%u after%u start%u api%u)/timeouts%u/avg%.1fus/max%lluus "
                            "rectValid=%u stepOutsideTick=%u zoomTicks=%u zoomByTick=%u noise=%s(phase%u/live%u, sources hidden up to %u) "
                            "voice=%s(phase%u/live%u) loads=%u liveAfterLoad=%u seqZeroed=%ld newZeroed=%ld x87 entries=%u forced=%u last=%04X",
                            g_hRand ? 1 : 0, g_hSrand ? 1 : 0, g_hTime ? 1 : 0, g_hStep ? 1 : 0, g_hStart ? 1 : 0, g_hNoise ? 1 : 0,
                            g_hSay ? 1 : 0, g_seed,
                            SharedState(), static_cast<unsigned long long>(s.shared[0]), static_cast<unsigned long long>(s.shared[1]),
                            static_cast<unsigned long long>(s.shared[2]), static_cast<unsigned long long>(s.shared[3]),
                            static_cast<unsigned long long>(s.soundInPhase), static_cast<unsigned long long>(s.liveRender),
                            static_cast<unsigned long long>(s.liveOther), static_cast<unsigned long long>(s.otherThread), s.srandCalls,
                            s.saveSeeds, s.pathSteps, s.pathStarts, s.pathWaits, g_waitBy[W_CMD], g_waitBy[W_TICK], g_waitBy[W_STEP_BEFORE],
                            g_waitBy[W_STEP_AFTER], g_waitBy[W_START], g_waitBy[W_API], s.pathTimeouts,
                            s.pathWaits ? static_cast<double>(s.pathWaitUs) / s.pathWaits : 0.0, static_cast<unsigned long long>(s.pathWaitMaxUs),
                            g_rectValid, g_stepOutsideTick, s.zoomTicks, s.zoomByTick, g_noiseGame ? "game" : "det", s.noisePhase, s.noiseLive,
                            g_noiseSourcesMax, g_voiceGame ? "game" : "det", s.voicesPhase, s.voicesLive, s.loads, s.liveAfterLoad,
                            static_cast<long>(g_seqZeroed), static_cast<long>(g_newZeroed), s.cwEntries, s.cwForced, s.cwLast);
    for (int p = 0; p < P_COUNT && pos > 0 && static_cast<size_t>(pos) < size; ++p) {
        const CwSeen& c = g_cw[p];
        pos += std::snprintf(out + pos, size - static_cast<size_t>(pos), " cw[%d]=", p);
        for (int i = 0; i < c.n && static_cast<size_t>(pos) < size; ++i) {
            pos += std::snprintf(out + pos, size - static_cast<size_t>(pos), "%s%04Xx%u", i ? "," : "", c.value[i], c.count[i]);
        }
        if (c.n == 0 && static_cast<size_t>(pos) < size) pos += std::snprintf(out + pos, size - static_cast<size_t>(pos), "-");
        if (c.other && static_cast<size_t>(pos) < size) pos += std::snprintf(out + pos, size - static_cast<size_t>(pos), "+%u", c.other);
    }
    if (pos > 0 && static_cast<size_t>(pos) < size) {
        const VolatileStats& v = g_vs;
        std::snprintf(out + pos, size - static_cast<size_t>(pos),
                      " volatile=%s(snapshots%u restores%u noSnapshot%u elements%d put-back 70:%u 71:%u 92:%u A0:%u A4:%u aim:%u frameZeroed%u missing%u "
                      "dialogs%u/%u/%u) arrows=%s(put-back%u stopped%u early%u)", g_volOn ? "on" : "off", v.snapshots, v.restores, v.noSnapshot,
                      v.elements, v.changed70, v.changed71, v.changed92, v.changedA0, v.changedA4, v.changedAim, v.frameZeroed, v.missing,
                      v.dialogSaves, v.dialogRestores, v.dialogSkipped, !g_arrowOk ? "unknown-code" : (g_arrowsOn ? "on" : "off"),
                      v.changedArrow, v.frameArrows, v.arrowEarly);
    }
    size_t used = std::strlen(out);
    if (used < size) {
        std::snprintf(out + used, size - used, " marks=%s(ticks%u cleared%u phases%u recorded%u frames%u applied%u dropped%u now%d%s)",
                      g_hoverClear ? "on" : "off", g_ms.ticks, g_ms.cleared, g_ms.phases, g_ms.recorded, g_ms.frames, g_ms.applied,
                      g_ms.dropped, g_markN, g_markValid ? " valid" : "");
        used = std::strlen(out);
    }
    if (g_probe.on && used < size) {
        std::snprintf(out + used, size - used, " probe=calls%u/hits%u/raised%u/npcs%u/max%u/first%u", g_probe.calls, g_probe.hits,
                      g_probe.raised, g_probe.nNpc, g_probe.maxVol, g_probe.firstTick);
    }
}

// ---- WP-INT-1: the sequence element's fields its constructors leave unset (docs\coop\WP-INT-1.md §1) -----------------
// An element's current order step (RHSequence element, vtable 0x00679D88, the object at [el+0x130]) has ten
// constructors (0x00588270 .. 0x005888D0). Only 0x00588770 sets its u16 +0x90 and only 0x005885E0 its u16 +0x74; after
// the other ones both hold what the heap left there. The group leader's formation check reads +0x90 of its member's step
// (0x0041A530 -> 0x004165E0: cmp word [seq+0x90], 0 - the step's end point or its start point), so a member was "out of
// its place" (message 0x2D) on one machine and not on the other: SAStart, level tick 504 against 512 - the divergence
// at 516 of WP-22. In co-op both fields are 0 before every one of those constructors runs (the value fresh memory has;
// the two that set them still do, the copy 0x005898C3 copies them).
// WP-31b: and EVERY block of the game's operator new (0x006428B5 = _nh_malloc(size, 1)) starts at 0. The first armed
// actions in two instances (F2: a bow shot, a thrown stone) made the full hash's core differ with the light hash equal in
// every tick: the arrow / stone element (el+0x74 Vec3 via 0x005DF510, its sprite +0xF8, +0xFC, +0x11C, +0x190, +0x1CC)
// and the shot's trajectory held by the hero (a node's u32 at 0x004B777F, the path object 0x00521210 at +0xBC:
// +0x24 / +0x28 / +0x2C / +0x34 ...) were serialized with what the heap left there - a pointer on one machine, 0x16 on the
// other. Fresh memory set to 0 is what those constructors leave nothing in, the same everywhere (and reads of such
// fields by the logic - the AI's +0x90 above - see the same value); a block that is filled anyway costs a memset.
constexpr uintptr_t kAddrNew = 0x006428B5;
const uint8_t kPrologNew[] = { 0x6A, 0x01, 0xFF, 0x74, 0x24, 0x08 };
using PFN_New = void*(__cdecl*)(uint32_t size);
PFN_New o_new = nullptr;
bool g_hNew = false;
void* __cdecl Hook_New(uint32_t size) {
    void* p = o_new(size);
    if (p && size) {
        std::memset(p, 0, size);
        InterlockedIncrement(&g_newZeroed);
    }
    return p;
}

struct SeqCtorDef { uintptr_t addr; uint8_t h0, h1; int args; };
constexpr SeqCtorDef kSeqCtors[] = {
    { 0x00588270, 0x38, 0xC3, 0 }, { 0x00588310, 0x58, 0xC3, 3 }, { 0x005883A0, 0x83, 0xC3, 8 }, { 0x00588460, 0x98, 0xC3, 7 },
    { 0x00588530, 0xB8, 0xC3, 7 }, { 0x005885E0, 0xE3, 0xC3, 9 }, { 0x005886B0, 0x03, 0xC4, 8 }, { 0x00588770, 0x23, 0xC4, 7 },
    { 0x00588830, 0x38, 0xC4, 5 }, { 0x005888D0, 0x63, 0xC4, 0 },
};
constexpr int kSeqCtorCount = static_cast<int>(sizeof(kSeqCtors) / sizeof(kSeqCtors[0]));
void* g_oSeq[kSeqCtorCount] = {};
inline void SeqFieldsZero(uint8_t* s) {
    *reinterpret_cast<uint16_t*>(s + 0x74) = 0;
    *reinterpret_cast<uint16_t*>(s + 0x90) = 0;
    InterlockedIncrement(&g_seqZeroed);
}
using U = uint32_t;
template <int I> void* __fastcall Seq0(uint8_t* s, void* e) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*)>(g_oSeq[I])(s, e);
}
template <int I> void* __fastcall Seq3(uint8_t* s, void* e, U a, U b, U c) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*, U, U, U)>(g_oSeq[I])(s, e, a, b, c);
}
template <int I> void* __fastcall Seq5(uint8_t* s, void* e, U a, U b, U c, U d, U f) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*, U, U, U, U, U)>(g_oSeq[I])(s, e, a, b, c, d, f);
}
template <int I> void* __fastcall Seq7(uint8_t* s, void* e, U a, U b, U c, U d, U f, U g, U h) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*, U, U, U, U, U, U, U)>(g_oSeq[I])(s, e, a, b, c, d, f, g, h);
}
template <int I> void* __fastcall Seq8(uint8_t* s, void* e, U a, U b, U c, U d, U f, U g, U h, U i) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*, U, U, U, U, U, U, U, U)>(g_oSeq[I])(s, e, a, b, c, d, f, g, h, i);
}
template <int I> void* __fastcall Seq9(uint8_t* s, void* e, U a, U b, U c, U d, U f, U g, U h, U i, U j) {
    SeqFieldsZero(s); return reinterpret_cast<void*(__fastcall*)(uint8_t*, void*, U, U, U, U, U, U, U, U, U)>(g_oSeq[I])(s, e, a, b, c, d, f, g, h, i, j);
}
void* const kSeqDetours[kSeqCtorCount] = {
    reinterpret_cast<void*>(&Seq0<0>), reinterpret_cast<void*>(&Seq3<1>), reinterpret_cast<void*>(&Seq8<2>), reinterpret_cast<void*>(&Seq7<3>),
    reinterpret_cast<void*>(&Seq7<4>), reinterpret_cast<void*>(&Seq9<5>), reinterpret_cast<void*>(&Seq8<6>), reinterpret_cast<void*>(&Seq7<7>),
    reinterpret_cast<void*>(&Seq5<8>), reinterpret_cast<void*>(&Seq0<9>),
};
int InstallSeqCtors() {
    int n = 0;
    for (int i = 0; i < kSeqCtorCount; ++i) {
        const SeqCtorDef& d = kSeqCtors[i];
        const uint8_t prolog[] = { 0x6A, 0xFF, 0x68, d.h0, d.h1, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
        char name[64];
        std::snprintf(name, sizeof(name), "sequence element ctor (%d args): +0x74 / +0x90 set to 0", d.args);
        if (HookGame(d.addr, prolog, sizeof(prolog), kSeqDetours[i], &g_oSeq[i], name, "coop_det")) ++n;
    }
    return n;
}

bool Install() {
    if (g_installed) return true;
    LARGE_INTEGER q{};
    QueryPerformanceCounter(&q);
    g_local = static_cast<uint32_t>(q.LowPart) ^ (GetCurrentProcessId() * 2654435761u);
    NoteCw(P_INSTALL, ReadCw());
    g_hRand  = HookGame(kAddrRand, kPrologRand, sizeof(kPrologRand), reinterpret_cast<void*>(&Hook_Rand),
                        reinterpret_cast<void**>(&o_rand), "rand", "coop_det");
    g_hSrand = HookGame(kAddrSrand, kPrologSrand, sizeof(kPrologSrand), reinterpret_cast<void*>(&Hook_Srand),
                        reinterpret_cast<void**>(&o_srand), "srand", "coop_det");
    g_hTime  = HookGame(kAddrTime, kPrologTime, sizeof(kPrologTime), reinterpret_cast<void*>(&Hook_Time),
                        reinterpret_cast<void**>(&o_time), "time (the save's seed, the call 0x00414AB8)", "coop_det");
    g_hStep  = HookGame(kAddrPathStep, kPrologStep, sizeof(kPrologStep), reinterpret_cast<void*>(&Hook_PathStep),
                        reinterpret_cast<void**>(&o_step), "path step", "coop_det");
    g_hStart = HookGame(kAddrPathStart, kPrologStart, sizeof(kPrologStart), reinterpret_cast<void*>(&Hook_PathStart),
                        reinterpret_cast<void**>(&o_start), "path thread start", "coop_det");
    g_hNoise = HookGame(kAddrNoise, kPrologNoise, sizeof(kPrologNoise), reinterpret_cast<void*>(&Hook_Noise),
                        reinterpret_cast<void**>(&o_noise), "NPC ambient noise", "coop_det");
    g_hSay   = HookGame(kAddrSay, kPrologSay, sizeof(kPrologSay), reinterpret_cast<void*>(&Hook_Say),
                        reinterpret_cast<void**>(&o_say), "voice line with an owner", "coop_det");
    g_hNew   = HookGame(kAddrNew, kPrologNew, sizeof(kPrologNew), reinterpret_cast<void*>(&Hook_New),
                        reinterpret_cast<void**>(&o_new), "operator new (fresh blocks at 0, WP-31b)", "coop_det");
    if (!g_hNew) Logger::Warn("Coop: det - operator new 0x006428B5 not hooked: fresh game objects keep the heap's bytes (the full hash may differ).");
    const int seqHooks = InstallSeqCtors();   // WP-INT-1
    if (seqHooks != kSeqCtorCount) Logger::Warn("Coop: det - only %d of %d sequence element constructors hooked: +0x74 / +0x90 may hold heap garbage.", seqHooks, kSeqCtorCount);
    // 1.4.4: the arrow draw's rule, applied by the frame's effect - only when the game's bytes are the ones read
    g_arrowOk = std::memcmp(reinterpret_cast<const void*>(kDrawArrow), kArrowDrawRule, sizeof(kArrowDrawRule)) == 0 &&
                *reinterpret_cast<const uintptr_t*>(kArrowVtable + kDrawSlot) == kDrawArrow;
    if (!g_arrowOk) Logger::Warn("Coop: det - the arrow's draw 0x004A6CB0 is not the expected code: an arrow's flight flag stays as the drawing leaves it "
                                 "(a divergence at a landing arrow is possible).");
    Tick::AddStage(Tick::kCommands, "det: x87 word, path thread idle (before the command phase)", &StageCmdEntry, nullptr);
    Tick::AddStage(Tick::kTickEnter, "det: x87 word, zoom flags 0, path thread idle", &StageTickEnter, nullptr);
    Tick::AddStage(Tick::kTickLeave, "det: zoom flags back", nullptr, &StageTickLeave);
    Tick::AddStage(kStageCwBack, "det: the live x87 word back (if another)", nullptr, &StageCwBack);
    Cmd::AddDialogObserver(&OnDialogInPhase);
    AddCommands("coop_det", &Verbs);
    if (TestHarness::Enabled()) {
        char v[8] = {};
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_NOISEPROBE", v, sizeof(v));
        g_probe.on = n > 0 && n < sizeof(v) && v[0] == '1';
    }
    g_installed = true;
    const bool all = g_hRand && g_hSrand && g_hTime && g_hStep && g_hStart && g_hNoise && g_hSay && seqHooks == kSeqCtorCount;
    if (all) {
        Logger::Info("Coop: det - installed: the RNG firewall (shared generator in the phases, local for the sound code and the live "
                     "context), the save's seed = the shared state, x87 word 0x027F at every phase (now 0x%04X), the path thread waited "
                     "for, the path step's view rectangle not valid, the zoom flags 0 during the tick, no sound source in the NPCs' "
                     "ambient noise, voice lines over at once for the logic (as with the game's sound off), the sequence elements' +0x74 / +0x90 "
                     "0 before their constructors (WP-INT-1).", ReadCw());
    } else {
        Logger::Warn("Coop: det - NOT every hook installed (rand %d, srand %d, time %d, path step %d, path start %d, noise %d, voice %d): "
                     "the simulation is not deterministic in what is missing.", g_hRand, g_hSrand, g_hTime, g_hStep, g_hStart, g_hNoise, g_hSay);
    }
    return all;
}

} // namespace Coop::Det
#endif
