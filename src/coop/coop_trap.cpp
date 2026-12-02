#include "coop_trap.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_trap.h. Everything lives on the game's thread except the verbs (the harness's reader thread): they only
// leave requests, which the game's thread takes at the next tick stage / loop pass. The exception handler touches
// plain arrays and counters only. Nothing here is made before DllMain (plain values, no object with a constructor or
// destructor at file scope).
namespace Coop::Trap {
namespace {
constexpr uintptr_t kAddrSoundPtr = 0x006C1070;      // the sound manager (RHGame +0x1C holds the same object)
constexpr uintptr_t kSoundStop    = 0x005A79F0;      // thiscall(snd, int), ret 4: [snd+0x20B] = 0, sources released
constexpr uintptr_t kSoundStart   = 0x005A7900;      // thiscall(snd, a, b), ret 8: on again when [snd+0x20A]
const uint8_t kStopProlog[]  = { 0x51, 0x56, 0x8B, 0xF1, 0x8B, 0x8E, 0x54, 0x02, 0x00, 0x00 };
const uint8_t kStartProlog[] = { 0x53, 0x56, 0x8B, 0xF1, 0x33, 0xDB, 0x38, 0x9E, 0x0A, 0x02, 0x00, 0x00 };
constexpr DWORD kArmCode = 0xE0C0DB57;               // our software exception (method B): the pending registers in
constexpr int kStageArm = 390, kStageEngine = 599, kStageEngineOver = 1, kStageDisarm = 999, kPassPriority = 600;

enum Base : uint8_t { B_E = 0, B_L, B_W, B_P, B_H, B_A, B_S, B_O, B_X };
const char kBaseChar[] = "ELWPHASOX";   // S[n] = the sprite object of hero n ([hero+0x50]: position, animation);
                                         // O = the armed action's object [E+0x4724] (WP-31b);
                                         // X<id> = the element whose id [el+0xC] is <id> (decimal; R25: the census's "el51")

struct Known { const char* name; uint8_t base; uint32_t off; uint8_t len; const char* what; };
const Known kKnown[] = {
    // the engine's view block (docs\coop\WP-30a.md §2) and other LOCAL fields of the plan (§2.12, §2.13, §4.1)
    { "vpw",     B_E, 0x4728, 4, "viewport w" },
    { "vph",     B_E, 0x472C, 4, "viewport h" },
    { "camx",    B_E, 0x4738, 4, "camera x" },
    { "camy",    B_E, 0x473C, 4, "camera y" },
    { "cam2x",   B_E, 0x4740, 4, "copy of the camera x" },
    { "camtx",   B_E, 0x4748, 4, "camera target x (clipped, -1 none)" },
    { "camrx",   B_E, 0x4750, 4, "camera target x (raw)" },
    { "camspd",  B_E, 0x4758, 4, "camera speed of the order" },
    { "zoom",    B_E, 0x475C, 4, "zoom" },
    { "zoomp",   B_E, 0x4760, 4, "previous zoom" },
    { "zoomt",   B_E, 0x4764, 4, "zoom target (-1 none)" },
    { "zanim",   B_E, 0x4768, 4, "zoom animation runs" },
    { "trkoff",  B_E, 0x476C, 4, "tracked element's offset on the screen x" },
    { "scroll",  B_E, 0x4774, 4, "scroll speed x" },
    { "trkn",    B_E, 0x477C, 4, "follow steps" },
    { "zflags",  B_E, 0x4790, 4, "+0x4790/1 zoom in progress, +0x4792/3 zoom further" },
    { "zstep",   B_E, 0x4898, 4, "zoom step index" },
    { "scrstep", B_E, 0x48B8, 4, "scroll step x" },
    { "refresh", B_E, 0x48C0, 4, "refresh state" },
    { "e48d0",   B_E, 0x48D0, 4, "E+0x48D0" },
    { "follow",  B_E, 0x4718, 4, "+0x4719 the camera follows, +0x471A" },
    { "tracked", B_E, 0x00D8, 4, "the followed element" },
    { "cone",    B_E, 0x00D4, 4, "the element whose vision cone is shown" },
    { "zonep",   B_E, 0x00C4, 4, "E+0xC4 (zone under the pointer, world point)" },
    { "zone",    B_E, 0x00C8, 4, "E+0xC8 zone under the pointer" },
    { "zonec",   B_E, 0x00CC, 4, "E+0xCC" },
    { "frame",   B_E, 0x0070, 4, "E+0x70..0x73 (+0x72 / +0x73 the selection frame)" },
    { "frame2",  B_E, 0x0074, 4, "E+0x74..0x77" },
    { "e6c",     B_E, 0x006C, 4, "E+0x6C the pointer over the world (not over a window)" },
    { "drag",    B_E, 0x0088, 4, "E+0x88..0x8B (drag state, the Tick block)" },
    { "dlb",     B_E, 0x48FC, 4, "the draw list: begin" },
    { "dle",     B_E, 0x4900, 4, "the draw list: end" },
    // the LIVE translator (the local player's input state; in the tick the world's object stands in the pair)
    { "l14",     B_L, 0x14, 4, "live tr +0x14..0x17 (+0x15, +0x16, +0x17 blood switch)" },
    { "l18",     B_L, 0x18, 4, "live tr +0x18..0x1B (+0x19, +0x1A, +0x1B pause)" },
    { "l1c",     B_L, 0x1C, 4, "live tr +0x1C..0x1F (+0x1F button held in a fight)" },
    { "l20",     B_L, 0x20, 4, "live tr +0x20..0x23 (+0x20 action, +0x21, +0x23 pointer lock)" },
    { "l24",     B_L, 0x24, 4, "live tr +0x24..0x27 (+0x26)" },
    { "l84",     B_L, 0x84, 4, "live tr pointer x" },
    { "l88",     B_L, 0x88, 4, "live tr pointer y" },
    { "la0",     B_L, 0xA0, 4, "live tr +0xA0..0xA3 (+0xA2 cursor mode)" },
    { "la4",     B_L, 0xA4, 4, "live tr +0xA4..0xA7" },
    { "la8",     B_L, 0xA8, 4, "live tr +0xA8..0xAB (+0xAA swallow)" },
    // the world's translator object (what the tick reads instead - informative)
    { "w14",     B_W, 0x14, 4, "world tr +0x14..0x17" },
    { "w18",     B_W, 0x18, 4, "world tr +0x18..0x1B" },
    { "w1c",     B_W, 0x1C, 4, "world tr +0x1C..0x1F" },
    { "w20",     B_W, 0x20, 4, "world tr +0x20..0x23" },
    { "w24",     B_W, 0x24, 4, "world tr +0x24..0x27" },
    { "wa0",     B_W, 0xA0, 4, "world tr +0xA0..0xA3" },
    // hero 1 of the party: what drawing writes into elements (§4.1 items 9, 12, 13)
    { "h70",     B_H, 0x070, 4, "hero 1 +0x70/+0x71 move flags" },
    { "h90",     B_H, 0x090, 4, "hero 1 +0x90..0x93 (+0x92 hovered)" },
    { "ha0",     B_H, 0x0A0, 4, "hero 1 +0xA0 hover" },
    { "ha4",     B_H, 0x0A4, 4, "hero 1 +0xA4 hover kind" },
    { "h480",    B_H, 0x480, 4, "hero 1 +0x480 selection fade" },
    { "h488",    B_H, 0x488, 4, "hero 1 +0x488 / +0x48A fade" },
    { "h48c",    B_H, 0x48C, 4, "hero 1 +0x48C fade" },
    // hero 1's sprite object [hero+0x50] - what the hit test of slot +0x18 (0x00470D00 -> 0x005B9E30) reads
    { "s10",     B_S, 0x010, 4, "hero 1 sprite +0x10 position x (P+0x0C)" },
    { "s1c",     B_S, 0x01C, 4, "hero 1 sprite +0x1C (P+0x18, the hit test's point)" },
    { "s20",     B_S, 0x020, 4, "hero 1 sprite +0x20 (P+0x1C)" },
    { "s184",    B_S, 0x184, 4, "hero 1 sprite +0x184 animation / +0x186 frame" },
};

// nine groups: the view block, the camera's follow state, the live translator, the zone / frame, hero 1's drawn fields
const char kDefaultSpec[] = "camx,camy,zoom,vpw;vph,zoomt,camtx,zflags;follow,tracked,refresh,e6c;l1c,l14,l20,la0;"
                            "l24,l84,l18,zone;cone,cam2x,zoomp,dlb;h90,ha0,ha4,h70;h480,h488,trkoff,zonep;frame,drag,camrx,dle";

struct Field { uint8_t base, len, hero, pad; uint32_t off; uint32_t id; char name[20]; };
constexpr int kMaxGroups = 16, kPerGroup = 4;
// always: the registers stay set outside the tick too (window L: drawing, menus, the sound update) - to see who
// WRITES a field between the ticks; the dialog loops are not suspended then
struct Spec { Field f[kMaxGroups][kPerGroup]; int n[kMaxGroups]; int groups; uint32_t every; bool always; char text[600]; };

// ---- state -----------------------------------------------------------------------------------------------------
SRWLOCK g_lock = SRWLOCK_INIT;           // the requests of the verbs (pending spec, sound, dump, end)
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

DWORD    g_thread = 0;                   // the game's thread (DllMain)
int      g_method = 0;                   // 0 unusable, 1 SetThreadContext of the current thread, 2 software exception
char     g_selfTest[160] = "not run";
uintptr_t g_gameLo = 0, g_gameHi = 0, g_textLo = 0, g_textHi = 0, g_modLo = 0, g_modHi = 0;
char     g_dir[MAX_PATH] = {};           // <game dir>\tools\out\harness\ (the harness's folder)
PVOID    g_veh = nullptr;

Spec     g_spec{};                       // game thread
Spec     g_pending{};                    // verbs -> game thread (g_lock)
bool     g_pendingSet = false;
Spec     g_envSpec{};                    // SHERWOODFIX_COOP_TRAP: the spec of every test session
bool     g_envSpecSet = false;
bool     g_envSoundOff = false;          // SHERWOODFIX_COOP_SOUND=off: the sound switched off at a session's tick 0
char     g_atStart[256] = {};            // SHERWOODFIX_COOP_ATSTART="verb args;..": "co" commands at a session's tick 0
                                         // (e.g. "noise game" of coop_det - the original noise from the first tick)
int      g_soundReq = 0;                 // 1 off, 2 on (g_lock)
bool     g_clearReq = false;             // (g_lock)
char     g_dumpReq[48] = {};             // (g_lock) "" = none
volatile LONG g_endReq = 0, g_endDone = 0;

// the session (verbs of coop_test seen)
enum SessMode : int { S_OFF = 0, S_ARMED, S_ON };
volatile int g_sess = S_OFF;
char     g_name[32] = {}, g_tag[32] = {};
uint32_t g_tick0 = 0;
uint8_t* g_sessGame = nullptr;           // the RHGame of the session's level
char     g_soundNote[96] = "sound as the game has it";

// the field registry of the table (game thread; the sites point into it)
constexpr int kMaxFields = 64;
Field    g_reg[kMaxFields];
int      g_regCount = 0;
uint32_t g_regTicks[kMaxFields];
uint32_t g_regGame[kMaxFields][4];       // hits of Game.exe code per window C / E / A / L (always: outside the tick)
uint32_t g_regMod[kMaxFields];           // hits of this DLL's code
uint32_t g_regOther[kMaxFields];
uint32_t g_groupTicks[kMaxGroups];

// the armed set (game thread; the handler reads it)
struct ArmedSet { uintptr_t addr[4]; uint8_t len[4]; int reg[4]; int group; };
ArmedSet g_armed{};
volatile bool g_isArmed = false;
volatile bool g_suspended = false;       // a dialog loop inside the phase: registers cleared for its time
volatile char g_win = 0;                 // 'C' / 'E' / 'A', 0 = not armed
char     g_winSaved = 0;
int      g_dialogDepth = 0;
volatile uint32_t g_tickNow = 0;         // the session's tick (else the level's)

// method B
uintptr_t g_pendDr[4] = {};
uint32_t  g_pendDr7 = 0;
volatile bool g_pendValid = false;
volatile LONG g_armApplied = 0;

// self-test
volatile uint32_t g_probe = 0, g_probeSink = 0;
volatile bool g_selfTesting = false;
volatile LONG g_selfHits = 0;
volatile uint32_t g_selfEip = 0;

// the sites
struct Site {
    uint32_t eip;            // the instruction AFTER the access (a data breakpoint traps after it)
    uint8_t  field;          // registry index, 0xFF = a register without a field
    uint8_t  win;            // 1 C, 2 E, 4 A, 8 L (outside the tick: only with `always`)
    uint8_t  ctx;            // 1 << Coop::Ctx
    uint8_t  nStack;
    uint32_t count, first, last;
    uint32_t stack[6];       // return addresses in Game.exe at the first hit
};
constexpr int kMaxSites = 4096, kIndexSize = 8192;
Site     g_sites[kMaxSites];
std::atomic<int> g_siteCount{ 0 };
uint16_t g_index[kIndexSize];

// counters (game thread; read by the verbs)
volatile uint32_t g_hits = 0, g_hitsGame = 0, g_hitsMod = 0, g_hitsOther = 0, g_dropped = 0, g_foreignSteps = 0;
volatile uint32_t g_armCalls = 0, g_armFails = 0, g_dialogSuspends = 0, g_unresolved = 0, g_anomalies = 0, g_dr6Slow = 0;

// ---- helpers ---------------------------------------------------------------------------------------------------
bool ValidName(const char* s) {
    if (!s[0] || std::strlen(s) > 24) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) return false;
    }
    return true;
}

void ImageRange(HMODULE m, uintptr_t& lo, uintptr_t& hi, uintptr_t* textLo, uintptr_t* textHi) {
    lo = hi = 0;
    if (!m) return;
    auto* base = reinterpret_cast<uint8_t*>(m);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    lo = reinterpret_cast<uintptr_t>(base);
    hi = lo + nt->OptionalHeader.SizeOfImage;
    if (!textLo) return;
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (s[i].Characteristics & IMAGE_SCN_CNT_CODE) {
            *textLo = lo + s[i].VirtualAddress;
            *textHi = *textLo + s[i].Misc.VirtualSize;
            return;
        }
    }
}

const char* WinText(uint8_t m, char* b) {
    int k = 0;
    if (m & 1) b[k++] = 'C';
    if (m & 2) b[k++] = 'E';
    if (m & 4) b[k++] = 'A';
    if (m & 8) b[k++] = 'L';
    b[k] = 0;
    return b;
}

const char* CtxText(uint8_t m, char* b) {
    const char letters[] = "LCTlp";     // Live, Command, Tick, Load, PostInit
    int k = 0;
    for (int i = 0; i < 5; ++i) if (m & (1u << i)) b[k++] = letters[i];
    b[k] = 0;
    return b;
}

void FieldText(const Field& f, char* out, size_t size) {
    if (f.base == B_H || f.base == B_S) std::snprintf(out, size, "%c%u+%X/%u", kBaseChar[f.base], f.hero, f.off, f.len);
    else if (f.base == B_X) std::snprintf(out, size, "X%u+%X/%u", f.id, f.off, f.len);
    else std::snprintf(out, size, "%c+%X/%u", kBaseChar[f.base], f.off, f.len);
}

// ---- the debug registers (game thread) --------------------------------------------------------------------------
uint32_t Dr7For(const uintptr_t addr[4], const uint8_t len[4]) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        if (!addr[i] || !len[i]) continue;
        const uint32_t lenBits = len[i] == 1 ? 0u : (len[i] == 2 ? 1u : 3u);
        v |= 1u << (2 * i);                     // L0..L3
        v |= 3u << (16 + 4 * i);                // R/W = 11: reads and writes
        v |= lenBits << (18 + 4 * i);
    }
    return v;
}

bool ApplyDr(const uintptr_t addr[4], const uint8_t len[4], int method) {
    const uint32_t dr7 = Dr7For(addr, len);
    if (method == 1) {
        CONTEXT c;
        std::memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        c.Dr0 = addr[0]; c.Dr1 = addr[1]; c.Dr2 = addr[2]; c.Dr3 = addr[3];
        c.Dr6 = 0;
        c.Dr7 = dr7;
        return SetThreadContext(GetCurrentThread(), &c) != FALSE;
    }
    if (method == 2) {
        for (int i = 0; i < 4; ++i) g_pendDr[i] = addr[i];
        g_pendDr7 = dr7;
        g_pendValid = true;
        const LONG before = g_armApplied;
        RaiseException(kArmCode, 0, 0, nullptr);
        return g_armApplied != before;
    }
    return false;
}

bool ClearDr() {
    const uintptr_t z[4] = {};
    const uint8_t zl[4] = {};
    return ApplyDr(z, zl, g_method);
}

// ---- the exception handler -------------------------------------------------------------------------------------
int ModuleOf(uint32_t a) {
    if (a >= g_gameLo && a < g_gameHi) return 0;
    if (a >= g_modLo && a < g_modHi) return 1;
    return 2;
}

bool LooksLikeReturn(uint32_t v) {
    if (v < g_textLo + 8 || v >= g_textHi) return false;
    const auto* b = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(v));
    if (b[-5] == 0xE8) return true;                                                  // call rel32
    if (b[-2] == 0xFF && (b[-1] & 0xF8) == 0xD0) return true;                        // call reg
    if (b[-2] == 0xFF && (b[-1] & 0xF8) == 0x10 && (b[-1] & 7) != 4 && (b[-1] & 7) != 5) return true;   // call [reg]
    if (b[-3] == 0xFF && (b[-2] & 0xF8) == 0x50 && (b[-2] & 7) != 4) return true;    // call [reg+d8]
    if (b[-4] == 0xFF && b[-3] == 0x54) return true;                                 // call [sib+d8]
    if (b[-3] == 0xFF && b[-2] == 0x14) return true;                                 // call [sib]
    if (b[-6] == 0xFF && (b[-5] == 0x15 || ((b[-5] & 0xF8) == 0x90 && (b[-5] & 7) != 4))) return true;   // call [abs] / [reg+d32]
    if (b[-7] == 0xFF && b[-6] == 0x94) return true;                                 // call [sib+d32]
    return false;
}

uint8_t ScanStack(const CONTEXT* c, uint32_t* out, int max) {
    const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    const uintptr_t lo = c->Esp, top = reinterpret_cast<uintptr_t>(tib->StackBase);
    const uintptr_t hi = (top > lo && top - lo > 2048) ? lo + 2048 : top;
    int n = 0;
    for (uintptr_t p = lo; p + 4 <= hi && n < max; p += 4) {
        const uint32_t v = *reinterpret_cast<const uint32_t*>(p);
        if (LooksLikeReturn(v)) out[n++] = v;
    }
    return static_cast<uint8_t>(n);
}

void Touch(Site& s, int w) {
    ++s.count;
    s.last = g_tickNow;
    s.win |= static_cast<uint8_t>(1u << w);
    s.ctx |= static_cast<uint8_t>(1u << static_cast<int>(Coop::Context()));
}

void Record(int dr, const CONTEXT* c) {
    const int reg = g_armed.reg[dr];
    const uint32_t eip = c->Eip;
    ++g_hits;
    const int mod = ModuleOf(eip);
    if (mod == 0) ++g_hitsGame; else if (mod == 1) ++g_hitsMod; else ++g_hitsOther;
    const char wc = g_win;
    const int w = wc == 'C' ? 0 : (wc == 'E' ? 1 : (wc == 'A' ? 2 : 3));
    if (reg >= 0) {
        if (mod == 0) ++g_regGame[reg][w];
        else if (mod == 1) ++g_regMod[reg];
        else ++g_regOther[reg];
    }
    const uint8_t f = reg >= 0 ? static_cast<uint8_t>(reg) : 0xFF;
    uint32_t h = (eip * 2654435761u) ^ (static_cast<uint32_t>(f) * 0x9E3779B9u);
    h = (h >> 13) & (kIndexSize - 1);
    for (int probe = 0; probe < kIndexSize; ++probe) {
        uint16_t& slot = g_index[(h + static_cast<uint32_t>(probe)) & (kIndexSize - 1)];
        if (slot == 0) {
            const int n = g_siteCount.load(std::memory_order_relaxed);
            if (n >= kMaxSites) { ++g_dropped; return; }
            Site& s = g_sites[n];
            std::memset(&s, 0, sizeof(s));
            s.eip = eip;
            s.field = f;
            s.first = g_tickNow;
            s.nStack = ScanStack(c, s.stack, 6);
            Touch(s, w);
            slot = static_cast<uint16_t>(n + 1);
            g_siteCount.store(n + 1, std::memory_order_release);
            return;
        }
        Site& s = g_sites[slot - 1];
        if (s.eip == eip && s.field == f) { Touch(s, w); return; }
    }
    ++g_dropped;
}

LONG CALLBACK Veh(PEXCEPTION_POINTERS ep) {
    EXCEPTION_RECORD* r = ep ? ep->ExceptionRecord : nullptr;
    CONTEXT* c = ep ? ep->ContextRecord : nullptr;
    if (!r || !c) return EXCEPTION_CONTINUE_SEARCH;
    if (r->ExceptionCode == kArmCode) {
        if (GetCurrentThreadId() != g_thread || !g_pendValid) return EXCEPTION_CONTINUE_SEARCH;
        c->Dr0 = g_pendDr[0]; c->Dr1 = g_pendDr[1]; c->Dr2 = g_pendDr[2]; c->Dr3 = g_pendDr[3];
        c->Dr6 = 0;
        c->Dr7 = g_pendDr7;
        c->ContextFlags |= CONTEXT_DEBUG_REGISTERS;
        g_pendValid = false;
        InterlockedIncrement(&g_armApplied);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (r->ExceptionCode != EXCEPTION_SINGLE_STEP || GetCurrentThreadId() != g_thread) return EXCEPTION_CONTINUE_SEARCH;
    const bool inCtx = (c->ContextFlags & CONTEXT_DEBUG_REGISTERS) == CONTEXT_DEBUG_REGISTERS;
    DWORD dr6 = inCtx ? c->Dr6 : 0;
    CONTEXT t;
    bool fromGet = false;
    if (!(dr6 & 0xF)) {
        std::memset(&t, 0, sizeof(t));
        t.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(GetCurrentThread(), &t)) { dr6 = t.Dr6; fromGet = (dr6 & 0xF) != 0; }
    }
    if (!(dr6 & 0xF)) { ++g_foreignSteps; return EXCEPTION_CONTINUE_SEARCH; }
    if (g_selfTesting) {
        InterlockedIncrement(&g_selfHits);
        g_selfEip = c->Eip;
    } else {
        for (int i = 0; i < 4; ++i) if (dr6 & (1u << i)) Record(i, c);
    }
    // B0-B3 are sticky: cleared here (the context carries the registers back), or by hand when it did not have them
    if (inCtx && !fromGet) c->Dr6 = 0;
    else if (fromGet) {
        t.Dr6 = 0;
        t.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        SetThreadContext(GetCurrentThread(), &t);
        ++g_dr6Slow;
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

bool SelfTest(int method, char* note, size_t size) {
    g_selfHits = 0;
    g_selfEip = 0;
    const uintptr_t a[4] = { reinterpret_cast<uintptr_t>(&g_probe), 0, 0, 0 };
    const uint8_t l[4] = { 4, 0, 0, 0 };
    g_selfTesting = true;
    const bool set = ApplyDr(a, l, method);
    DWORD dr7 = 0;
    if (set) {
        CONTEXT c;
        std::memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(GetCurrentThread(), &c)) dr7 = c.Dr7;
        g_probeSink = g_probe;                 // the read the trap must see
    }
    const uintptr_t z[4] = {};
    const uint8_t zl[4] = {};
    ApplyDr(z, zl, method);
    g_selfTesting = false;
    const bool ok = set && g_selfHits > 0;
    std::snprintf(note, size, "method %c (%s): set=%d dr7=%08lX hits=%ld at %08X - %s", method == 1 ? 'A' : 'B',
                  method == 1 ? "SetThreadContext" : "exception context", set ? 1 : 0, static_cast<unsigned long>(dr7),
                  static_cast<long>(g_selfHits), static_cast<unsigned>(g_selfEip), ok ? "works" : "does not work");
    return ok;
}

// ---- spec ------------------------------------------------------------------------------------------------------
bool ParseField(const char* tok, Field& f, char* err, size_t errSize) {
    std::memset(&f, 0, sizeof(f));
    for (const Known& k : kKnown) {
        if (!_stricmp(tok, k.name)) {
            f.base = k.base; f.off = k.off; f.len = k.len; f.hero = 1;
            std::snprintf(f.name, sizeof(f.name), "%s", k.name);
            return true;
        }
    }
    const char* p = tok;
    const char* bases = std::strchr(kBaseChar, std::toupper(static_cast<unsigned char>(*p)));
    if (!*p || !bases) { std::snprintf(err, errSize, "unknown field '%s' (co trap list)", tok); return false; }
    f.base = static_cast<uint8_t>(bases - kBaseChar);
    ++p;
    long hero = 1;
    char* end = nullptr;
    if ((f.base == B_H || f.base == B_S) && std::isdigit(static_cast<unsigned char>(*p))) {
        hero = std::strtol(p, &end, 10);
        p = end;
        if (hero < 1 || hero > 8) { std::snprintf(err, errSize, "hero 1..8 in '%s'", tok); return false; }
    }
    if (f.base == B_X) {
        const unsigned long id = std::isdigit(static_cast<unsigned char>(*p)) ? std::strtoul(p, &end, 10) : 0;
        if (!id) { std::snprintf(err, errSize, "'%s': X<element id>+HEX[:LEN]", tok); return false; }
        p = end;
        f.id = static_cast<uint32_t>(id);
    }
    if (*p != '+') { std::snprintf(err, errSize, "'%s': BASE+HEX[:LEN]", tok); return false; }
    ++p;
    const unsigned long off = std::strtoul(p, &end, 16);
    if (end == p) { std::snprintf(err, errSize, "'%s': no offset", tok); return false; }
    p = end;
    long len = 4;
    if (*p == ':') { len = std::strtol(p + 1, &end, 10); p = end; }
    if (*p || (len != 1 && len != 2 && len != 4)) { std::snprintf(err, errSize, "'%s': LEN 1, 2 or 4", tok); return false; }
    f.off = static_cast<uint32_t>(off);
    f.len = static_cast<uint8_t>(len);
    f.hero = static_cast<uint8_t>(hero);
    std::snprintf(f.name, sizeof(f.name), "%.19s", tok);
    return true;
}

bool ParseSpec(const char* text, Spec& s, char* err, size_t errSize) {
    std::memset(&s, 0, sizeof(s));
    s.every = 1;
    char buf[600];
    std::snprintf(buf, sizeof(buf), "%s", text);
    if (char* al = std::strstr(buf, " always")) { s.always = true; std::memmove(al, al + 7, std::strlen(al + 7) + 1); }
    if (char* ev = std::strstr(buf, " every ")) {
        const long n = std::strtol(ev + 7, nullptr, 10);
        if (n < 1 || n > 100000) { std::snprintf(err, errSize, "every N: 1..100000"); return false; }
        s.every = static_cast<uint32_t>(n);
        *ev = 0;
    }
    char* b = buf;
    while (*b == ' ') ++b;
    size_t L = std::strlen(b);
    while (L && b[L - 1] == ' ') b[--L] = 0;
    char expanded[600];
    std::snprintf(expanded, sizeof(expanded), "%s", !_stricmp(b, "default") ? kDefaultSpec : b);
    std::snprintf(s.text, sizeof(s.text), "%s", expanded);
    char* save1 = nullptr;
    for (char* g = strtok_s(expanded, ";/", &save1); g; g = strtok_s(nullptr, ";/", &save1)) {
        if (s.groups >= kMaxGroups) { std::snprintf(err, errSize, "at most %d groups", kMaxGroups); return false; }
        char* save2 = nullptr;
        int n = 0;
        for (char* t = strtok_s(g, ", ", &save2); t; t = strtok_s(nullptr, ", ", &save2)) {
            if (n >= kPerGroup) { std::snprintf(err, errSize, "at most %d fields in a group (four debug registers)", kPerGroup); return false; }
            if (!ParseField(t, s.f[s.groups][n], err, errSize)) return false;
            ++n;
        }
        if (n) s.n[s.groups++] = n;
    }
    if (!s.groups) { std::snprintf(err, errSize, "no field"); return false; }
    return true;
}

// ---- the table (game thread) -----------------------------------------------------------------------------------
void ClearTable() {
    std::memset(g_index, 0, sizeof(g_index));
    g_siteCount.store(0, std::memory_order_release);
    g_regCount = 0;
    std::memset(g_regTicks, 0, sizeof(g_regTicks));
    std::memset(g_regGame, 0, sizeof(g_regGame));
    std::memset(g_regMod, 0, sizeof(g_regMod));
    std::memset(g_regOther, 0, sizeof(g_regOther));
    std::memset(g_groupTicks, 0, sizeof(g_groupTicks));
    g_hits = g_hitsGame = g_hitsMod = g_hitsOther = g_dropped = g_foreignSteps = 0;
    g_armCalls = g_armFails = g_dialogSuspends = g_unresolved = g_anomalies = g_dr6Slow = 0;
}

int RegIndex(const Field& f) {
    for (int i = 0; i < g_regCount; ++i) {
        const Field& r = g_reg[i];
        if (r.base == f.base && r.off == f.off && r.len == f.len && r.hero == f.hero && r.id == f.id) return i;
    }
    if (g_regCount >= kMaxFields) return -1;
    g_reg[g_regCount] = f;
    return g_regCount++;
}

uintptr_t Resolve(const Field& f, uint8_t* E) {
    uintptr_t b = 0;
    switch (f.base) {
        case B_E: b = reinterpret_cast<uintptr_t>(E); break;
        case B_L: b = reinterpret_cast<uintptr_t>(Cmd::LiveObject()); break;
        case B_W: b = reinterpret_cast<uintptr_t>(Cmd::WorldObject()); break;
        case B_P: b = reinterpret_cast<uintptr_t>(Cmd::PlayerObject(0)); break;
        case B_H: b = Cmd::TeamHero(f.hero - 1); break;
        case B_A: return f.off & ~static_cast<uintptr_t>(f.len - 1);
        case B_S: {
            const uint32_t hero = Cmd::TeamHero(f.hero - 1);
            if (!hero || !ReadMem(hero + 0x50, &b, sizeof(b))) return 0;
            break;
        }
        case B_O:
            if (!E || !ReadMem(reinterpret_cast<uintptr_t>(E) + 0x4724, &b, sizeof(b))) return 0;
            break;
        case B_X: {
            // R25: the engine's element lists (coop_hash's set: live, actors, the draw list, two of effects)
            if (!E) return 0;
            for (int off : { 0x48D8, 0x4918, 0x49D8, 0x49B8, 0x4998 }) {
                uintptr_t it = 0, end = 0;
                if (!ReadMem(reinterpret_cast<uintptr_t>(E) + off + 4, &it, 4) || !ReadMem(reinterpret_cast<uintptr_t>(E) + off + 8, &end, 4)) continue;
                if (!it || end < it || end - it > 4 * 4096) continue;
                for (; it < end && !b; it += 4) {
                    uintptr_t el = 0;
                    uint32_t id = 0;
                    if (ReadMem(it, &el, 4) && el && ReadMem(el + 0x0C, &id, 4) && id == f.id) b = el;
                }
                if (b) break;
            }
            break;
        }
        default: return 0;
    }
    if (!b) return 0;
    return (b + f.off) & ~static_cast<uintptr_t>(f.len - 1);
}

void DisarmNow() {
    if (g_isArmed) ClearDr();
    g_isArmed = false;
    g_suspended = false;
    g_win = 0;
}

// ---- the sound switch (A1.2 f; game thread) --------------------------------------------------------------------
bool SoundSwitch(bool on, char* note, size_t size) {
    uint8_t* snd = *reinterpret_cast<uint8_t* const volatile*>(kAddrSoundPtr);
    if (!snd) { std::snprintf(note, size, "no sound manager"); return false; }
    if (std::memcmp(reinterpret_cast<const void*>(kSoundStop), kStopProlog, sizeof(kStopProlog)) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(kSoundStart), kStartProlog, sizeof(kStartProlog)) != 0) {
        std::snprintf(note, size, "the bytes at 0x005A79F0 / 0x005A7900 are not the expected ones - nothing done");
        return false;
    }
    const int before = snd[0x20B];
    if (!on && snd[0x20B]) {
        using Stop = void(__fastcall*)(void* snd, void* edx, int a);
        reinterpret_cast<Stop>(kSoundStop)(snd, nullptr, 0);
    } else if (on && !snd[0x20B]) {
        using Start = void(__fastcall*)(void* snd, void* edx, int a, int b);
        reinterpret_cast<Start>(kSoundStart)(snd, nullptr, 0, snd[0x213]);
    }
    std::snprintf(note, size, "sound %s: [snd+0x20A]=%u [snd+0x20B] %d -> %u", on ? "on" : "off", snd[0x20A], before, snd[0x20B]);
    return true;
}

// ---- the file --------------------------------------------------------------------------------------------------
int g_order[kMaxSites];

int CompareSites(const void* a, const void* b) {
    const Site& x = g_sites[*static_cast<const int*>(a)];
    const Site& y = g_sites[*static_cast<const int*>(b)];
    if (x.field != y.field) return x.field < y.field ? -1 : 1;
    if (x.count != y.count) return x.count > y.count ? -1 : 1;
    return x.eip < y.eip ? -1 : (x.eip > y.eip ? 1 : 0);
}

void WriteOut(const char* leaf, const char* why) {
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%s%s", g_dir, leaf);
    FILE* f = std::fopen(path, "w");
    if (!f) { Logger::Warn("Coop: trap - cannot write %s.", path); return; }
    const int n = g_siteCount.load(std::memory_order_acquire);
    std::fprintf(f, "# coop_trap '%s' tag %s (%s): %s; debug registers by method %c; %s\n", g_name[0] ? g_name : "-", g_tag[0] ? g_tag : "-",
                 why, g_sess == S_ON ? "session" : "no session", g_method == 1 ? 'A' : (g_method == 2 ? 'B' : '-'), g_soundNote);
    std::fprintf(f, "# spec (every %u ticks%s): %s\n# armed ticks per group:", g_spec.every,
                 g_spec.always ? ", always: also between the ticks" : "", g_spec.text);
    for (int g = 0; g < g_spec.groups; ++g) std::fprintf(f, " g%d=%u", g, g_groupTicks[g]);
    std::fprintf(f, "\n# hits %u: Game.exe %u, this DLL %u, other %u; sites %d, dropped %u; single steps not ours %u; arm calls %u, "
                    "failed %u; dialog suspensions %u; unresolved fields %u; anomalies %u; DR6 by GetThreadContext %u\n",
                 g_hits, g_hitsGame, g_hitsMod, g_hitsOther, n, g_dropped, g_foreignSteps, g_armCalls, g_armFails, g_dialogSuspends,
                 g_unresolved, g_anomalies, g_dr6Slow);
    std::fprintf(f, "# windows: C = stage 390 .. the 599 'before' (the command phase: ctx C; other stages: ctx L / T), E = o_EngineTick "
                    "(ctx T), A = the 'after' parts (ctx T), L = between the ticks (only with `always`); ctx: L Live, C Command, T Tick\n");
    std::fprintf(f, "# F <name> <base+off/len> armed=<ticks> game C=<hits> E=<hits> A=<hits> L=<hits> mod=<hits> other=<hits>\n");
    for (int i = 0; i < g_regCount; ++i) {
        char ft[32];
        FieldText(g_reg[i], ft, sizeof(ft));
        std::fprintf(f, "F %s %s armed=%u game C=%u E=%u A=%u L=%u mod=%u other=%u\n", g_reg[i].name, ft, g_regTicks[i], g_regGame[i][0],
                     g_regGame[i][1], g_regGame[i][2], g_regGame[i][3], g_regMod[i], g_regOther[i]);
    }
    std::fprintf(f, "# S <name> <base+off/len> <eip after the access> <game|mod|other> n=<hits> first=<tick> last=<tick> win=<CEA> "
                    "ctx=<LCT> stack=<return addresses in Game.exe at the first hit>\n");
    for (int i = 0; i < n; ++i) g_order[i] = i;
    std::qsort(g_order, static_cast<size_t>(n), sizeof(int), &CompareSites);
    for (int k = 0; k < n; ++k) {
        const Site& s = g_sites[g_order[k]];
        char ft[32] = "?", wt[8], ct[8], st[96];
        const char* name = "?";
        if (s.field < g_regCount) { FieldText(g_reg[s.field], ft, sizeof(ft)); name = g_reg[s.field].name; }
        int pos = 0;
        st[0] = 0;
        for (int j = 0; j < s.nStack && pos < static_cast<int>(sizeof(st)) - 10; ++j) pos += std::snprintf(st + pos, sizeof(st) - pos, "%s%08X", j ? "," : "", s.stack[j]);
        const int mod = ModuleOf(s.eip);
        std::fprintf(f, "S %s %s %08X %s n=%u first=%u last=%u win=%s ctx=%s stack=%s\n", name, ft, s.eip, mod == 0 ? "game" : (mod == 1 ? "mod" : "other"),
                     s.count, s.first, s.last, WinText(s.win, wt), CtxText(s.ctx, ct), st[0] ? st : "-");
    }
    std::fclose(f);
    Logger::Info("Coop: trap - %s: %d sites, %u hits (Game.exe %u) -> %s.", why, n, g_hits, g_hitsGame, path);
}

void EndSessionHere(const char* why) {
    if (g_sess == S_ON) {
        char leaf[96];
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_trap.txt", g_name, g_tag);
        WriteOut(leaf, why);
    }
    g_sess = S_OFF;
}

// ---- stages (game thread) --------------------------------------------------------------------------------------
void TakeRequests() {
    bool clear = false, specSet = false;
    int sound = 0;
    char dump[48] = {};
    {
        Lock lock;
        if (g_pendingSet) { g_spec = g_pending; g_pendingSet = false; specSet = true; }
        clear = g_clearReq; g_clearReq = false;
        sound = g_soundReq; g_soundReq = 0;
        std::memcpy(dump, g_dumpReq, sizeof(dump)); g_dumpReq[0] = 0;
    }
    if (specSet) Logger::Info("Coop: trap - spec (every %u ticks): %s", g_spec.every, g_spec.groups ? g_spec.text : "off");
    if (clear) ClearTable();
    if (sound) {
        char note[160];
        SoundSwitch(sound == 2, note, sizeof(note));
        std::snprintf(g_soundNote, sizeof(g_soundNote), "%s (co sound, level tick %u)", note, Cmd::LevelTick());
        Logger::Warn("Coop: trap - %s.", g_soundNote);
    }
    if (dump[0]) {
        char leaf[96];
        if (g_sess == S_ON) std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_trap.txt", g_name, g_tag);
        else std::snprintf(leaf, sizeof(leaf), "coop_trap_%s.txt", dump);
        WriteOut(leaf, "co trap dump");
    }
}

bool StageArm(Tick::Info& t) {
    if (g_isArmed && !g_spec.always) { DisarmNow(); ++g_anomalies; }   // left armed by an attempt that did not end (must not happen)
    TakeRequests();
    if (g_sess == S_ON && t.game != g_sessGame) EndSessionHere("the level ended");   // as coop_test: a session = one level
    if (g_sess == S_ARMED && Cmd::LevelActive() && t.engine) {
        g_tick0 = Cmd::LevelTick();
        g_sessGame = t.game;
        g_sess = S_ON;
        ClearTable();
        if (g_envSpecSet) g_spec = g_envSpec;
        std::snprintf(g_soundNote, sizeof(g_soundNote), "sound as the game has it");
        if (g_envSoundOff) {
            char note[160];
            SoundSwitch(false, note, sizeof(note));
            std::snprintf(g_soundNote, sizeof(g_soundNote), "%s (SHERWOODFIX_COOP_SOUND=off at the session's tick 0)", note);
        }
        if (g_atStart[0]) {
            char list[256], answer[256];
            std::snprintf(list, sizeof(list), "%s", g_atStart);
            char* save = nullptr;
            for (char* c = strtok_s(list, ";", &save); c; c = strtok_s(nullptr, ";", &save)) {
                while (*c == ' ') ++c;
                if (!*c || !std::strncmp(c, "rec", 3) || !std::strncmp(c, "play", 4) || !std::strncmp(c, "stop", 4)) continue;
                Coop::Command(c, answer, sizeof(answer));
                Logger::Warn("Coop: trap - at the session's tick 0: co %s -> %s", c, answer);
            }
        }
        Logger::Warn("Coop: trap - session '%s' tag %s from level tick %u: %s (every %u ticks); %s.", g_name, g_tag, g_tick0,
                     g_spec.groups ? g_spec.text : "no traps", g_spec.every, g_soundNote);
    }
    const uint32_t T = Cmd::LevelTick();
    g_tickNow = g_sess == S_ON ? T - g_tick0 : T;
    if (!g_method || !g_spec.groups || !t.engine || !Cmd::LevelActive()) return true;
    const uint32_t every = g_spec.every ? g_spec.every : 1;
    const int g = static_cast<int>((g_tickNow / every) % static_cast<uint32_t>(g_spec.groups));
    ArmedSet a{};
    a.group = g;
    for (int k = 0; k < 4; ++k) a.reg[k] = -1;
    for (int k = 0; k < g_spec.n[g]; ++k) {
        const Field& f = g_spec.f[g][k];
        a.addr[k] = Resolve(f, t.engine);
        if (!a.addr[k]) { ++g_unresolved; continue; }
        a.len[k] = f.len;
        a.reg[k] = RegIndex(f);
    }
    g_armed = a;
    g_win = 'C';
    ++g_armCalls;
    if (!ApplyDr(a.addr, a.len, g_method)) { ++g_armFails; g_win = 0; return true; }
    g_isArmed = true;
    ++g_groupTicks[g];
    for (int k = 0; k < 4; ++k) if (a.reg[k] >= 0) ++g_regTicks[a.reg[k]];
    return true;
}

bool StageEngine(Tick::Info&) {
    if (g_isArmed) g_win = 'E';
    return true;
}

void StageEngineOver(Tick::Info&) {
    if (g_isArmed) g_win = 'A';
}

void StageDisarm(Tick::Info&) {
    if (g_isArmed && g_spec.always) g_win = 'L';     // armed on until the next tick's stage 390
    else if (g_isArmed) DisarmNow();
}

// a dialog loop opened inside a phase: its own game loop (drawing, the camera step) - not the simulation
void OnDialogLoop(bool entering, Ctx) {
    if (entering) {
        if (g_dialogDepth++ == 0 && g_isArmed && !g_suspended && !g_spec.always) {
            ClearDr();
            g_suspended = true;
            g_winSaved = g_win;
            g_win = 0;
            ++g_dialogSuspends;
        }
    } else if (g_dialogDepth > 0 && --g_dialogDepth == 0 && g_suspended) {
        g_suspended = false;
        g_win = g_winSaved;
        ApplyDr(g_armed.addr, g_armed.len, g_method);
    }
}

void OnPass(void*) {
    if (g_isArmed && !g_suspended && !g_spec.always) { DisarmNow(); ++g_anomalies; }
    if (g_endReq) {
        EndSessionHere("co stop");
        InterlockedExchange(&g_endReq, 0);
        InterlockedExchange(&g_endDone, 1);
    }
    TakeRequests();
}

// ---- verbs (harness thread) ------------------------------------------------------------------------------------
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
    if (g_sess == S_ON) {
        // a session still on: its file first (the game's thread takes it at the next pass; else here)
        InterlockedExchange(&g_endDone, 0);
        InterlockedExchange(&g_endReq, 1);
        for (int i = 0; i < 150 && !g_endDone; ++i) Sleep(10);
        if (!g_endDone) { InterlockedExchange(&g_endReq, 0); EndSessionHere("a new session was armed"); }
    }
    std::snprintf(g_name, sizeof(g_name), "%s", name);
    std::snprintf(g_tag, sizeof(g_tag), "%s", play ? tag : "rec");
    g_sess = S_ARMED;
}

void Describe(char* out, size_t size) {
    const char* sess[] = { "off", "armed", "on" };
    uint8_t* snd = nullptr;
    ReadMem(kAddrSoundPtr, &snd, sizeof(snd));
    uint8_t s20a = 0xFF, s20b = 0xFF;
    if (snd) { ReadMem(reinterpret_cast<uintptr_t>(snd) + 0x20A, &s20a, 1); ReadMem(reinterpret_cast<uintptr_t>(snd) + 0x20B, &s20b, 1); }
    std::snprintf(out, size, "ok trap method=%c armed=%d win=%c session=%s '%s' %s tick=%u groups=%d every=%u hits=%u game=%u mod=%u other=%u "
                             "sites=%d dropped=%u foreign=%u armCalls=%u armFails=%u dialogs=%u unresolved=%u anomalies=%u dr6slow=%u "
                             "sound20A=%u sound20B=%u self-test: %s",
                  g_method == 1 ? 'A' : (g_method == 2 ? 'B' : '-'), g_isArmed ? 1 : 0, g_win ? g_win : '-', sess[g_sess >= 0 && g_sess <= 2 ? g_sess : 0],
                  g_name[0] ? g_name : "-", g_tag[0] ? g_tag : "-", g_tickNow, g_spec.groups, g_spec.every, g_hits, g_hitsGame, g_hitsMod,
                  g_hitsOther, g_siteCount.load(), g_dropped, g_foreignSteps, g_armCalls, g_armFails, g_dialogSuspends, g_unresolved,
                  g_anomalies, g_dr6Slow, s20a, s20b, g_selfTest);
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "rec") || !std::strcmp(verb, "play")) {
        ObserveArm(verb[0] == 'p', args);
        return false;
    }
    if (!std::strcmp(verb, "stop")) {
        if (g_sess == S_ON) {
            InterlockedExchange(&g_endDone, 0);
            InterlockedExchange(&g_endReq, 1);
            for (int i = 0; i < 150 && !g_endDone; ++i) Sleep(10);      // the game's thread writes the file at its next pass
            if (!g_endDone) { InterlockedExchange(&g_endReq, 0); EndSessionHere("co stop (written by the harness's thread)"); }
        } else {
            g_sess = S_OFF;
        }
        return false;
    }
    if (!std::strcmp(verb, "sound")) {
        char a[16] = {};
        std::sscanf(args, "%15s", a);
        if (!std::strcmp(a, "state") || !a[0]) { Describe(out, size); return true; }
        if (std::strcmp(a, "off") && std::strcmp(a, "on")) { std::snprintf(out, size, "err usage: co sound off|on|state"); return true; }
        { Lock lock; g_soundReq = a[1] == 'n' ? 2 : 1; }
        std::snprintf(out, size, "ok the game's sound %s at the next tick (0x005A79F0 / 0x005A7900 on [0x006C1070])", a);
        return true;
    }
    if (std::strcmp(verb, "trap")) return false;
    char sub[16] = {};
    int used = 0;
    if (std::sscanf(args, "%15s%n", sub, &used) < 1) sub[0] = 0;
    const char* rest = args + used;
    while (*rest == ' ') ++rest;
    if (!sub[0] || !std::strcmp(sub, "help")) {
        std::snprintf(out, size, "ok co trap set SPEC [every N] | off | list | stat | dump [NAME] | clear ; SPEC = default | G[;G..], G = F[,F..] "
                                 "(<= 4), F = name | E+HEX[:LEN] | L+.. (live tr) | W+.. (world tr) | P+.. (player 0 tr) | H[n]+.. (hero n) | "
                                 "A+ADDR ; co sound off|on|state ; test sessions: coop_<s>_<tag>_trap.txt");
        return true;
    }
    if (!std::strcmp(sub, "stat")) { Describe(out, size); return true; }
    if (!std::strcmp(sub, "list")) {
        int pos = std::snprintf(out, size, "ok");
        for (const Known& k : kKnown) {
            if (pos >= static_cast<int>(size) - 40) break;
            pos += std::snprintf(out + pos, size - pos, " %s=%c+%X/%u", k.name, kBaseChar[k.base], k.off, k.len);
        }
        return true;
    }
    if (!std::strcmp(sub, "set") || !std::strcmp(sub, "off")) {
        Spec s{};
        char err[128] = {};
        if (sub[1] == 'e') {
            if (!ParseSpec(rest, s, err, sizeof(err))) { std::snprintf(out, size, "err %s", err); return true; }
        }
        if (!g_method && s.groups) { std::snprintf(out, size, "err the debug registers do not work here (%s)", g_selfTest); return true; }
        { Lock lock; g_pending = s; g_pendingSet = true; }
        std::snprintf(out, size, "ok traps %s from the next tick: %d groups every %u ticks%s: %s", s.groups ? "on" : "off", s.groups, s.every,
                      s.always ? ", always" : "", s.groups ? s.text : "-");
        return true;
    }
    if (!std::strcmp(sub, "dump")) {
        char name[32] = {};
        if (*rest && (std::sscanf(rest, "%31s", name) != 1 || !ValidName(name))) { std::snprintf(out, size, "err usage: co trap dump [NAME]"); return true; }
        { Lock lock; std::snprintf(g_dumpReq, sizeof(g_dumpReq), "%s", name[0] ? name : "now"); }
        std::snprintf(out, size, "ok the table -> %s at the next loop pass", g_sess == S_ON ? "the session's trap file" : "coop_trap_<NAME>.txt");
        return true;
    }
    if (!std::strcmp(sub, "clear")) {
        { Lock lock; g_clearReq = true; }
        std::snprintf(out, size, "ok the table is cleared at the next tick");
        return true;
    }
    std::snprintf(out, size, "err unknown: co trap %s (co trap help)", sub);
    return true;
}
} // namespace

bool Install() {
    if (!TestHarness::Enabled()) {
        Logger::Info("Coop: trap - not installed (the hardware traps are for the test mode only).");
        return false;
    }
    g_thread = GetCurrentThreadId();
    ImageRange(GetModuleHandleA(nullptr), g_gameLo, g_gameHi, &g_textLo, &g_textHi);
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&Install), &self);
    ImageRange(self, g_modLo, g_modHi, nullptr, nullptr);
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::TestDir());     // WP-LAN-2: test outputs (tools\ only in test mode)

    g_veh = AddVectoredExceptionHandler(1, &Veh);
    if (!g_veh) {
        std::snprintf(g_selfTest, sizeof(g_selfTest), "no vectored handler");
    } else {
        char a[160], b[160] = "";
        if (SelfTest(1, a, sizeof(a))) g_method = 1;
        else if (SelfTest(2, b, sizeof(b))) g_method = 2;
        std::snprintf(g_selfTest, sizeof(g_selfTest), "%s%s%s", a, b[0] ? "; " : "", b);
    }

    char v[600];
    DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_TRAP", v, sizeof(v));
    if (n > 0 && n < sizeof(v)) {
        char err[128] = {};
        if (ParseSpec(v, g_envSpec, err, sizeof(err))) g_envSpecSet = true;
        else Logger::Warn("Coop: trap - SHERWOODFIX_COOP_TRAP ignored: %s.", err);
        n = GetEnvironmentVariableA("SHERWOODFIX_COOP_TRAPEVERY", v, 32);
        if (g_envSpecSet && n > 0 && n < 32) {
            const long e = std::strtol(v, nullptr, 10);
            if (e >= 1 && e <= 100000) g_envSpec.every = static_cast<uint32_t>(e);
        }
    }
    n = GetEnvironmentVariableA("SHERWOODFIX_COOP_SOUND", v, 32);
    g_envSoundOff = n > 0 && n < 32 && !_stricmp(v, "off");
    n = GetEnvironmentVariableA("SHERWOODFIX_COOP_ATSTART", g_atStart, sizeof(g_atStart));
    if (n == 0 || n >= sizeof(g_atStart)) g_atStart[0] = 0;

    Tick::AddStage(kStageArm, "trap: debug registers set (window C), a test session starts", &StageArm, nullptr);
    Tick::AddStage(kStageEngine, "trap: window E (o_EngineTick)", &StageEngine, nullptr);
    Tick::AddStage(kStageEngineOver, "trap: window A (the after parts)", nullptr, &StageEngineOver);
    Tick::AddStage(kStageDisarm, "trap: debug registers cleared", nullptr, &StageDisarm);
    Cmd::AddDialogObserver(&OnDialogLoop);
    Tick::AddPass(kPassPriority, "trap: files", &OnPass);
    AddCommands("coop_trap", &Verbs);
    Logger::Info("Coop: trap - installed (test mode): self-test %s; game %08X..%08X, code %08X..%08X; env spec %s%s%s.", g_selfTest,
                 static_cast<unsigned>(g_gameLo), static_cast<unsigned>(g_gameHi), static_cast<unsigned>(g_textLo), static_cast<unsigned>(g_textHi),
                 g_envSpecSet ? g_envSpec.text : "none", g_envSoundOff ? ", the sound off at a session's tick 0" : "", g_method ? "" : " - TRAPS UNUSABLE");
    return g_method != 0;
}

} // namespace Coop::Trap
#endif
