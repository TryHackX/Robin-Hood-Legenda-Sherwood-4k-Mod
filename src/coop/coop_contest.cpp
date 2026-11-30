#include "coop_contest.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_hash.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_contest.h. WP-12b (docs\COOP_PLAN.md §8.2). Nothing here is made before DllMain: plain arrays and plain values
// only (docs\COOP_PLAN.md §9 item 10). Everything runs on the game's thread, but the verbs (harness thread).
namespace Coop::Contest {
namespace {
// ---- Game.exe (GOG). Bytes read from the file with tools\rh.py, 2026-11-30 ----------------------------------------------
constexpr uintptr_t kAddrEnginePtr  = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrTitPrepare = 0x005C72A0;   // RHTitbits: depth keys + std::list::sort; thiscall(T), ret
const uint8_t kPrologTitPrepare[] = { 0x55, 0x8B, 0xE9, 0x56, 0x8B, 0x85, 0xA4, 0x00, 0x00, 0x00, 0x85, 0xC0 };
using PFN_TitPrepare = void(__fastcall*)(uint8_t* t, void* edx);

constexpr int kStage = 395, kPassPriority = 650;
constexpr int kLists[] = { 0x48D8, 0x4918, 0x49D8, 0x49B8, 0x4998 };   // live, actors, master (sorted), effects x2
constexpr int kMaxEl = 2048;
constexpr int EL_Type = 4, EL_Id = 0x0C, EL_Sprite = 0x50;
constexpr int E_Titbits = 0x4668;
constexpr int T_List = 0x20;                 // std::list: +4 head (sentinel), +8 size, +0xC cursor node, +0x10 cursor stale
constexpr int T_Count = 0x00, T_Blink = 0xA4, T_Phase = 0xA8;   // the drawing's per-frame counters (0x005C72A0)
constexpr int kRecOff = 8, kRecSize = 0x30;  // a record = node + 8 (0x005C3A60 copies 0x30 bytes)
constexpr int kMaxRec = 2048;
constexpr int kSprSize = 0x1E8, kElSize = 0xA8, kHumanSize = 0x498, kTitHdr = 0xB0;
constexpr int S_Overlay = 0x193;
constexpr int AI_Vb = 0x49C, AI_Owner = 4, AI_Pc = 0x78;   // NPC: AI object = el + 0x49C + [[el+0x49C]+4]; [ai+4] = el

struct Range { uint16_t a, b; };   // [a, b)
// TEST ONLY (sprrestore=1): the drawn frame's size S+0x19A..0x19D (the draw 0x005BBACF / 0x005BBADB) put back to the last
// tick's values in the phases - a check that the simulation does not read it (WP-12b.md §4). (The first version put the
// rectangle S+0x1A0..0x1B0 back too: the frame selection of N1's tick 1085 then selected nobody - the reason for
// 0x005B9CE0 at the boundary instead.)
const Range kSprRanges[] = { {0x19A, 0x19E} };
constexpr int kSprBytes = 4;
// TEST ONLY (recrestore=1): the titbit record bytes (record = node + 8) +0x06..+0x0B put back to the last tick's values -
// the drawing's animation of kinds 1, 2, 9, 13, 14 (WP-12b.md §2.2): the simulation would see none of it and kind 9's
// animation would stop (the tick cycles it only while the drawing's +0x06 is set) - the reason it is NOT the fix
const Range kRecRanges[] = { {0x06, 0x0C} };
constexpr int kRecBytes = 6;

// ---- state ---------------------------------------------------------------------------------------------------------
bool          g_installed = false;
bool          g_titOk = false;
volatile bool g_fixSprite = true;       // S+0x193 = 1 in the simulation phases
volatile bool g_fixTitbits = true;      // the titbits sorted at the phase boundary (one frame's order)
volatile bool g_sprRestore = false;     // test
volatile bool g_recRestore = false;     // test
volatile bool g_census = false;
Stats         g_st{};
uint32_t      g_notes = 0;

uint8_t* g_el[kMaxEl];
int      g_elN = 0;

struct SprSnap { uint8_t* s; uint32_t id; uint8_t v[kSprBytes]; };
SprSnap  g_spr[kMaxEl];                 // sorted by sprite address
int      g_sprN = 0;
struct RecSnap { uint8_t* node; uint8_t v[kRecBytes]; };
RecSnap  g_rec[kMaxRec];                // sorted by node address
int      g_recN = 0;
bool     g_snapValid = false;
uint8_t* g_snapE = nullptr;
uint32_t g_snapTick = 0, g_snapLoads = 0;
// a dialog loop inside a phase: the phase's values aside (one level)
SprSnap  g_dSpr[kMaxEl];
int      g_dSprN = -1;
RecSnap  g_dRec[kMaxRec];
int      g_dRecN = -1;
int      g_dDepth = 0;
bool     g_firstNoted = false;

// the census of inter-tick changes (test): full copies after the tick, compared before the next phase
enum Cls : int { C_SPR = 0, C_REC, C_HDR, C_EL, C_N };
const int   kClsSize[C_N] = { kSprSize, kRecSize, kTitHdr, kHumanSize };
const char* kClsName[C_N] = { "sprite", "titbit-record", "titbit-header", "element" };
struct Full { uint8_t* p; uint32_t id; uint32_t off; uint16_t n; uint8_t cls; };
constexpr int kMaxFull = 6000;
constexpr int kPool = 3 << 20;
Full     g_full[kMaxFull];
int      g_fullN = 0;
uint8_t  g_pool[kPool];
uint32_t g_poolUsed = 0;
bool     g_fullValid = false;
uint32_t g_fullTick = 0, g_fullLoads = 0;
uint8_t* g_fullE = nullptr;
uint32_t g_hist[C_N][kHumanSize];
uint32_t g_histId[C_N][kHumanSize][3];  // the first three ids (element / record index) per offset, +1 (0 = none)
uint32_t g_histObj[C_N];                // objects with at least one changed byte
uint32_t g_histSeen[C_N];               // objects compared
uint32_t g_censusPhases = 0;

// the test session (coop_hash's), for the census file
bool     g_sessOn = false;
char     g_sName[32] = {}, g_sTag[32] = {};
volatile LONG g_writeReq = 0;

// trapai (test): the ids, armed at the next "before" part
volatile LONG g_trapReq = 0;
char     g_trapIds[80] = {};
int32_t  g_trapAt = -1;                 // the session tick (env), -1 = none

// ailog (test): the AI interpreter 0x00410010 (thiscall(ai, u8), ret 4) hooked - every call that moves an AI's program
// counter in the first N session ticks -> coop_<s>_<tag>_ai.txt (tick, context, element, offsets in its program, caller)
constexpr uintptr_t kAddrInterp = 0x00410010;
const uint8_t kPrologInterp[] = { 0x53, 0x8A, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x8B, 0xF1 };
using PFN_Interp = uint32_t(__fastcall*)(uint8_t* ai, void* edx, uint32_t arg);
PFN_Interp o_Interp = nullptr;
volatile int32_t g_aiLogTicks = 0;        // 0 = off
FILE*    g_aiFile = nullptr;
uint32_t g_aiLines = 0;
uint32_t g_aiTick = 0;                    // the session tick (set by the stage)

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }

// steplog (test, WP-INT-1): the NPC's tick step 0x0048A980 (thiscall(npc), ret) and the AI's vision query 0x00551530
// (thiscall(vision, out, a2, count, el), ret 0x10) hooked - in session ticks T1..T2 every step (element id, in order)
// and every query (its element, the first bytes of its out list) -> coop_<s>_<tag>_step.txt
constexpr uintptr_t kAddrNpcStep = 0x0048A980, kAddrVision = 0x00551530;
const uint8_t kPrologNpcStep[] = { 0x6A, 0xFF, 0x68, 0x30, 0x7C, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologVision[] = { 0x6A, 0xFF, 0x68, 0x39, 0x8B, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
using PFN_NpcStep = void(__fastcall*)(uint8_t* npc, void* edx);
using PFN_Vision = void(__fastcall*)(uint8_t* vis, void* edx, uint8_t* out, uint32_t a2, uint32_t count, uint8_t* el);
PFN_NpcStep o_NpcStep = nullptr;
PFN_Vision o_Vision = nullptr;
uint32_t g_stepFrom = 0, g_stepTo = 0;    // session ticks, 0/0 = off
FILE*    g_stepFile = nullptr;
uint32_t IdOf(uint8_t* el);
bool StepWindow() { return g_stepFile && g_aiTick >= g_stepFrom && g_aiTick <= g_stepTo; }
uint32_t g_stepWatch = 0;                 // steplog: this element's path follower ([el+0x130]) +0x90 / +0x7C before and after its step
uint32_t g_foPtr = 0, g_foVt = 0;          // steplog: the last follower read (its address, its first dword)
bool Follower(uint8_t* el, uint16_t& f90, uint32_t& f7c, float seg[4]) {
    __try {
        const uint8_t* fo = *reinterpret_cast<uint8_t* const*>(el + 0x130);
        g_foPtr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(fo));
        if (!fo) return false;
        g_foVt = *reinterpret_cast<const uint32_t*>(fo);
        f90 = *reinterpret_cast<const uint16_t*>(fo + 0x90);
        f7c = *reinterpret_cast<const uint32_t*>(fo + 0x7C);
        const uint8_t* s = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(f7c));
        if (s) { std::memcpy(seg, s + 0x18, 8); std::memcpy(seg + 2, s + 0x20, 8); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}
void __fastcall Hook_NpcStep(uint8_t* npc, void* edx) {
    const bool w = StepWindow();
    const uint32_t id = w ? IdOf(npc) : 0;
    uint16_t a90 = 0; uint32_t a7c = 0; float as[4] = {};
    const bool watch = w && g_stepWatch && id == g_stepWatch && Follower(npc, a90, a7c, as);
    if (w) std::fprintf(g_stepFile, "%u S el%u\n", g_aiTick, id);
    o_NpcStep(npc, edx);
    if (watch) {
        uint16_t b90 = 0; uint32_t b7c = 0; float bs[4] = {};
        Follower(npc, b90, b7c, bs);
        std::fprintf(g_stepFile, "%u F el%u f90 %u->%u seg %.1f,%.1f-%.1f,%.1f -> %.1f,%.1f-%.1f,%.1f (thread state %u)\n", g_aiTick, id, a90, b90,
                     as[0], as[1], as[2], as[3], bs[0], bs[1], bs[2], bs[3], static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(0x006C0D40)));
    }
}
void __fastcall Hook_Vision(uint8_t* vis, void* edx, uint8_t* out, uint32_t a2, uint32_t count, uint8_t* el) {
    o_Vision(vis, edx, out, a2, count, el);
    if (!StepWindow()) return;
    uint32_t o[3] = {};
    uint32_t nodes[4][4] = {};
    int nn = 0;
    __try {
        std::memcpy(o, out, sizeof(o));
        // the out list's nodes (next, prev, 16 bytes of data): the formation slots
        const uint8_t* head = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(o[1]));
        const uint8_t* n = head ? *reinterpret_cast<const uint8_t* const*>(head) : nullptr;
        while (n && n != head && nn < 4) { std::memcpy(nodes[nn++], n + 8, 16); n = *reinterpret_cast<const uint8_t* const*>(n); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    std::fprintf(g_stepFile, "%u V el%u count=%u size=%u", g_aiTick, IdOf(el), count & 0xFFFF, o[2]);
    for (int k = 0; k < nn; ++k) std::fprintf(g_stepFile, " [%08X %08X %08X %08X]", nodes[k][0], nodes[k][1], nodes[k][2], nodes[k][3]);
    std::fputc('\n', g_stepFile);
}
// the member's position for the formation check (0x004165E0: thiscall(ai, out, member, flag), ret 0xC)
constexpr uintptr_t kAddrMemberPos = 0x004165E0;
const uint8_t kPrologMemberPos[] = { 0x8A, 0x44, 0x24, 0x0C, 0x83, 0xEC, 0x20, 0x84, 0xC0, 0x56 };
using PFN_MemberPos = uint8_t*(__fastcall*)(uint8_t* ai, void* edx, uint8_t* out, uint8_t* member, uint32_t flag);
PFN_MemberPos o_MemberPos = nullptr;
uint8_t* __fastcall Hook_MemberPos(uint8_t* ai, void* edx, uint8_t* out, uint8_t* member, uint32_t flag) {
    uint8_t* r = o_MemberPos(ai, edx, out, member, flag);
    if (StepWindow()) {
        uint32_t v[4] = {};
        __try { std::memcpy(v, out, sizeof(v)); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        std::fprintf(g_stepFile, "%u M el%u flag=%u [%08X %08X %08X %08X]\n", g_aiTick, IdOf(member), flag & 0xFF, v[0], v[1], v[2], v[3]);
    }
    return r;
}

// the AI's program counter as an offset in its program ([[[ai+0x34]+4] + [ai+0x30]*4] = program, base [program+0x74];
// 0x004153E1..0x004153F8), its owner's id; false on a fault
bool AiState(uint8_t* ai, uint32_t& off, uint32_t& owner, uint16_t& budget) {
    __try {
        const uint8_t idx = ai[0x30];
        const uint8_t* ctx = *reinterpret_cast<uint8_t* const*>(ai + 0x34);
        const uint8_t* const* progs = *reinterpret_cast<uint8_t* const* const*>(ctx + 4);
        const uint8_t* prog = progs[idx];
        const uint32_t base = *reinterpret_cast<const uint32_t*>(prog + 0x74);
        off = *reinterpret_cast<const uint32_t*>(ai + AI_Pc) - base;
        const uint8_t* el = *reinterpret_cast<uint8_t* const*>(ai + AI_Owner);
        owner = el ? *reinterpret_cast<const uint32_t*>(el + EL_Id) : 0xFFFFFFFFu;
        budget = *reinterpret_cast<const uint16_t*>(ai + 0x7C);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

uint32_t __fastcall Hook_Interp(uint8_t* ai, void* edx, uint32_t arg) {
    if (!g_aiLogTicks || !g_aiFile || g_aiTick >= static_cast<uint32_t>(g_aiLogTicks) || g_aiLines > 200000) return o_Interp(ai, edx, arg);
    uint32_t off0 = 0, owner = 0, off1 = 0, owner1 = 0;
    uint16_t b0 = 0, b1 = 0;
    const bool ok0 = AiState(ai, off0, owner, b0);
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const uint32_t r = o_Interp(ai, edx, arg);
    const bool ok1 = AiState(ai, off1, owner1, b1);
    if (ok0 && ok1 && off0 != off1) {
        const Ctx c = Context();
        std::fprintf(g_aiFile, "%u %c el%u %X->%X b%u->%u arg%u ret %06X\n", g_aiTick, c == Ctx::Tick ? 'T' : c == Ctx::Command ? 'C' : c == Ctx::Live ? 'L' : 'O',
                     owner, off0 & 0xFFFF, off1 & 0xFFFF, b0, b1, arg & 0xFF, static_cast<unsigned>(ret & 0xFFFFFF));
        ++g_aiLines;
    }
    return r;
}

void NoteLimited(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: contest - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

// ---- elements, sprites, titbit nodes (SEH: no C++ object in these functions) ------------------------------------------
int CollectElements(uint8_t* E) {
    int n = 0;
    __try {
        for (int off : kLists) {
            uint8_t** it  = *reinterpret_cast<uint8_t***>(E + off + 4);
            uint8_t** end = *reinterpret_cast<uint8_t***>(E + off + 8);
            if (!it || end < it || end - it > 4096) continue;
            for (; it < end && n < kMaxEl; ++it) if (*it) g_el[n++] = *it;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    std::sort(g_el, g_el + n);
    return static_cast<int>(std::unique(g_el, g_el + n) - g_el);
}

uint8_t* SpriteOf(uint8_t* el) {
    __try {
        return *reinterpret_cast<uint8_t**>(el + EL_Sprite);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

uint32_t IdOf(uint8_t* el) {
    __try {
        return *reinterpret_cast<const uint32_t*>(el + EL_Id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0xFFFFFFFFu;
    }
}

// the titbit list's nodes in order into out; -1 on a fault
int TitNodes(uint8_t* E, uint8_t** out, int max) {
    int n = 0;
    __try {
        uint8_t* L = E + E_Titbits + T_List;
        uint8_t* head = *reinterpret_cast<uint8_t**>(L + 4);
        const uint32_t size = *reinterpret_cast<const uint32_t*>(L + 8);
        if (!head || size > static_cast<uint32_t>(max)) return -1;
        for (uint8_t* p = *reinterpret_cast<uint8_t**>(head); p && p != head && n < max; p = *reinterpret_cast<uint8_t**>(p)) out[n++] = p;
        if (static_cast<uint32_t>(n) != size) return -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// ---- the snapshot (after the tick) and putting it back (before a phase) ------------------------------------------------
bool CopySprite(uint8_t* s, uint8_t* v, bool toObject) {
    __try {
        int k = 0;
        for (const Range& r : kSprRanges) {
            const int len = r.b - r.a;
            if (toObject) std::memcpy(s + r.a, v + k, len); else std::memcpy(v + k, s + r.a, len);
            k += len;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool CopyRecord(uint8_t* node, uint8_t* v, bool toObject) {
    __try {
        int k = 0;
        for (const Range& r : kRecRanges) {
            const int len = r.b - r.a;
            if (toObject) std::memcpy(node + kRecOff + r.a, v + k, len); else std::memcpy(v + k, node + kRecOff + r.a, len);
            k += len;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

uint8_t* g_nodes[kMaxRec];

// the sprites' and the records' drawing bytes now -> spr / rec (sorted by address); false on a fault
bool Take(uint8_t* E, SprSnap* spr, int& sprN, RecSnap* rec, int& recN) {
    sprN = recN = 0;
    const int n = CollectElements(E);
    if (n < 0) return false;
    g_elN = n;
    for (int i = 0; i < n; ++i) {
        uint8_t* s = SpriteOf(g_el[i]);
        if (!s) continue;
        SprSnap& x = spr[sprN];
        x.s = s;
        x.id = IdOf(g_el[i]);
        if (!CopySprite(s, x.v, false)) return false;
        ++sprN;
    }
    std::sort(spr, spr + sprN, [](const SprSnap& a, const SprSnap& b) { return a.s < b.s; });
    const int m = TitNodes(E, g_nodes, kMaxRec);
    if (m < 0) return false;
    for (int i = 0; i < m; ++i) {
        RecSnap& r = rec[recN];
        r.node = g_nodes[i];
        if (!CopyRecord(g_nodes[i], r.v, false)) return false;
        ++recN;
    }
    std::sort(rec, rec + recN, [](const RecSnap& a, const RecSnap& b) { return a.node < b.node; });
    return true;
}

struct PutCount { uint32_t sprBytes, sprChanged, forced, sprMissing, recBytes, recMissing, rects; };

uint32_t PutSprite(uint8_t* s, const uint8_t* v) {
    uint32_t changed = 0;
    __try {
        int k = 0;
        for (const Range& r : kSprRanges) {
            for (int o = r.a; o < r.b; ++o, ++k) {
                if (s[o] != v[k]) { s[o] = v[k]; ++changed; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return changed;
}

bool ForceOverlay(uint8_t* s) {
    __try {
        if (s[S_Overlay] != 1) { s[S_Overlay] = 1; return true; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// The sprite's rectangle S+0x1A0..0x1B0 (world: the anchor S+0x1C + the current frame's offset and size) is computed only
// by 0x005B9CE0, from the drawing (direct calls: the PC draw 0x004918A3 and the NPC draw 0x00486B21, the branches of a hidden
// element; measured: after any frame every PC's / NPC's rectangle is the one of the state after the last tick, tick 0 after
// a load keeps the file's). The frame selection of the command phase (0x004CDCC0: every hero of E+0x493C whose rectangle
// 0x004622D0 = S+0x1A0 meets the frame) reads it - so in the game it depends on whether a frame came since the state changed.
// In the phases: one frame's rectangle for every PC and NPC (the elements with those draw methods), on every machine.
constexpr uintptr_t kAddrUpdateRect = 0x005B9CE0;   // thiscall(S), ret
const uint8_t kPrologUpdateRect[] = { 0x6A, 0xFF, 0x68, 0x60, 0xF2, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50 };
using PFN_UpdateRect = void(__fastcall*)(uint8_t* s, void* edx);
constexpr int kDrawSlot = 0x24;
constexpr uintptr_t kDrawPc = 0x00491570, kDrawNpc = 0x00486A80;
bool g_rectOk = false;
volatile bool g_fixRect = true;

bool IsActor(uint8_t* el) {
    __try {
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(el);
        const uintptr_t draw = vt ? *reinterpret_cast<const uintptr_t*>(vt + kDrawSlot) : 0;
        return draw == kDrawPc || draw == kDrawNpc;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool UpdateRect(uint8_t* s) {
    __try {
        reinterpret_cast<PFN_UpdateRect>(kAddrUpdateRect)(s, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

uint32_t PutRecord(uint8_t* node, const uint8_t* v) {
    uint32_t changed = 0;
    __try {
        int k = 0;
        for (const Range& r : kRecRanges) {
            for (int o = r.a; o < r.b; ++o, ++k) {
                uint8_t* p = node + kRecOff + o;
                if (*p != v[k]) { *p = v[k]; ++changed; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return changed;
}

// spr / rec (sorted) back into the objects of now: a sprite of the same address under an element of the same id, a node
// of the same address in the list; then S+0x193 = 1 for every sprite of now (with or without a snapshot)
void Put(uint8_t* E, bool sprites, const SprSnap* spr, int sprN, const RecSnap* rec, int recN, PutCount& c) {
    const int n = CollectElements(E);
    if (n < 0) { ++g_st.faults; return; }
    g_elN = n;
    for (int i = 0; sprites && i < n; ++i) {
        uint8_t* s = SpriteOf(g_el[i]);
        if (!s) continue;
        if (spr) {
            const SprSnap key{ s, 0, {} };
            const SprSnap* f = std::lower_bound(spr, spr + sprN, key, [](const SprSnap& a, const SprSnap& b) { return a.s < b.s; });
            if (f != spr + sprN && f->s == s && f->id == IdOf(g_el[i])) {
                const uint32_t ch = PutSprite(s, f->v);
                if (ch) { c.sprBytes += ch; ++c.sprChanged; }
            } else {
                ++c.sprMissing;
            }
        }
        if (ForceOverlay(s)) ++c.forced;
        if (g_fixRect && g_rectOk && IsActor(g_el[i])) {
            if (UpdateRect(s)) ++c.rects; else ++g_st.faults;
        }
    }
    if (rec) {
        const int m = TitNodes(E, g_nodes, kMaxRec);
        if (m < 0) { ++g_st.faults; return; }
        for (int i = 0; i < m; ++i) {
            const RecSnap key{ g_nodes[i], {} };
            const RecSnap* f = std::lower_bound(rec, rec + recN, key, [](const RecSnap& a, const RecSnap& b) { return a.node < b.node; });
            if (f != rec + recN && f->node == g_nodes[i]) c.recBytes += PutRecord(g_nodes[i], f->v);
            else ++c.recMissing;
        }
    }
}

// ---- test: fault=surface - the first hero's surface as if the receiver had not drawn him (no image, S+0x193 = 0) -----------
// SBDrawManager [S+0x1D8]: Lock 0x005E5A00 thiscall(dm, surface id, out, flags), ret 0xC -> al; out: +4 width (u16), +6
// height (u16), +8 pitch (bytes), +0xC bits per pixel (u16), +0x10 the bits; Unlock 0x005E5EA0 thiscall(dm, out), ret 4.
// The hit test 0x005B9E30 takes a pixel equal to the colour key (0x07C0 at 16 bpp, else 0x03E0) as "nothing there".
constexpr uintptr_t kAddrLock = 0x005E5A00, kAddrUnlock = 0x005E5EA0;
const uint8_t kPrologLock[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x0B, 0x28, 0x67, 0x00, 0x50 };
const uint8_t kPrologUnlock[] = { 0x8B, 0x44, 0x24, 0x04, 0xC6, 0x40, 0x14, 0x00, 0x8B, 0x00, 0x50, 0xE8 };
using PFN_Lock = uint8_t(__fastcall*)(void* dm, void* edx, uint32_t surface, uint8_t* out, uint32_t flags);
using PFN_Unlock = void(__fastcall*)(void* dm, void* edx, uint8_t* out);
constexpr int EL_Surface = 0x54, S_DrawMgr = 0x1D8;
volatile bool g_faultSurface = false;
bool g_lockOk = false;
uint32_t g_faultCount = 0, g_faultFail = 0;

bool BlankSurface(uint8_t* el) {
    __try {
        uint8_t* s = *reinterpret_cast<uint8_t**>(el + EL_Sprite);
        void* dm = *reinterpret_cast<void**>(s + S_DrawMgr);
        const uint32_t surf = *reinterpret_cast<const uint32_t*>(el + EL_Surface);
        if (!dm) return false;
        alignas(8) uint8_t lk[0x40] = {};
        if (!reinterpret_cast<PFN_Lock>(kAddrLock)(dm, nullptr, surf, lk, 0)) return false;
        const uint32_t w = *reinterpret_cast<const uint16_t*>(lk + 4), h = *reinterpret_cast<const uint16_t*>(lk + 6);
        const int32_t pitch = *reinterpret_cast<const int32_t*>(lk + 8);
        const uint16_t bpp = *reinterpret_cast<const uint16_t*>(lk + 0xC);
        uint8_t* bits = *reinterpret_cast<uint8_t**>(lk + 0x10);
        const uint16_t key = bpp == 16 ? 0x07C0 : 0x03E0;
        if (bits && w && h && w <= 4096 && h <= 4096 && pitch >= static_cast<int32_t>(w * 2)) {
            for (uint32_t y = 0; y < h; ++y) {
                uint16_t* row = reinterpret_cast<uint16_t*>(bits + static_cast<intptr_t>(y) * pitch);
                for (uint32_t x = 0; x < w; ++x) row[x] = key;
            }
        }
        reinterpret_cast<PFN_Unlock>(kAddrUnlock)(dm, nullptr, lk);
        s[S_Overlay] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void FaultSurface() {
    if (!g_lockOk) return;
    const uint32_t hero = Cmd::TeamHero(0);
    if (!hero) return;
    if (BlankSurface(reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(hero)))) ++g_faultCount; else ++g_faultFail;
}

// ---- the titbits' order: what one frame does (0x005C72A0), its per-frame counters kept ------------------------------------
uint8_t* g_before[kMaxRec];
bool CallPrepare(uint8_t* T) {
    __try {
        reinterpret_cast<PFN_TitPrepare>(kAddrTitPrepare)(T, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool SaveCounters(uint8_t* T, uint16_t& c0, uint32_t& blink, uint32_t& phase) {
    __try {
        c0 = *reinterpret_cast<uint16_t*>(T + T_Count);
        blink = *reinterpret_cast<uint32_t*>(T + T_Blink);
        phase = *reinterpret_cast<uint32_t*>(T + T_Phase);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void PutCounters(uint8_t* T, uint16_t c0, uint32_t blink, uint32_t phase) {
    __try {
        *reinterpret_cast<uint16_t*>(T + T_Count) = c0;
        *reinterpret_cast<uint32_t*>(T + T_Blink) = blink;
        *reinterpret_cast<uint32_t*>(T + T_Phase) = phase;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void SortTitbits(uint8_t* E) {
    if (!g_titOk) return;
    uint8_t* T = E + E_Titbits;
    const int nb = TitNodes(E, g_before, kMaxRec);
    if (nb < 0) { ++g_st.faults; return; }
    if (nb < 2) return;
    uint16_t c0 = 0;
    uint32_t blink = 0, phase = 0;
    if (!SaveCounters(T, c0, blink, phase)) { ++g_st.faults; return; }
    const bool ok = CallPrepare(T);
    PutCounters(T, c0, blink, phase);
    if (!ok) { ++g_st.faults; NoteLimited(g_notes, 10, "the titbits' sort 0x005C72A0 faulted."); return; }
    ++g_st.titSorts;
    const int na = TitNodes(E, g_nodes, kMaxRec);
    if (na != nb || std::memcmp(g_nodes, g_before, sizeof(uint8_t*) * static_cast<size_t>(na)) != 0) ++g_st.titReordered;
}

// ---- the census of inter-tick changes (test) ----------------------------------------------------------------------------
bool CopyFull(uint8_t* dst, const uint8_t* src, int n) {
    __try {
        std::memcpy(dst, src, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

uint32_t TypeOf(uint8_t* el) {
    __try {
        return *reinterpret_cast<const uint32_t*>(el + EL_Type);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void AddFull(uint8_t* p, uint32_t id, int n, Cls cls) {
    if (g_fullN >= kMaxFull || g_poolUsed + n > kPool) return;
    Full& f = g_full[g_fullN];
    if (!CopyFull(g_pool + g_poolUsed, p, n)) return;
    f.p = p; f.id = id; f.off = g_poolUsed; f.n = static_cast<uint16_t>(n); f.cls = static_cast<uint8_t>(cls);
    g_poolUsed += n;
    ++g_fullN;
}

void CensusTake(uint8_t* E) {
    g_fullValid = false;
    g_fullN = 0;
    g_poolUsed = 0;
    const int n = CollectElements(E);
    if (n < 0) return;
    for (int i = 0; i < n; ++i) {
        uint8_t* el = g_el[i];
        const uint32_t id = IdOf(el);
        AddFull(el, id, (TypeOf(el) & 7) == 4 ? kHumanSize : kElSize, C_EL);
        if (uint8_t* s = SpriteOf(el)) AddFull(s, id, kSprSize, C_SPR);
    }
    AddFull(E + E_Titbits, 0, kTitHdr, C_HDR);
    const int m = TitNodes(E, g_nodes, kMaxRec);
    for (int i = 0; i < m; ++i) AddFull(g_nodes[i] + kRecOff, static_cast<uint32_t>(i), kRecSize, C_REC);
    g_fullE = E;
    g_fullTick = Cmd::LevelTick();
    g_fullLoads = Det::Counters().loads;
    g_fullValid = true;
}

uint8_t g_cmp[kHumanSize];
void CensusCompare(uint8_t* E) {
    if (!g_fullValid || g_fullE != E || g_fullTick != Cmd::LevelTick() || g_fullLoads != Det::Counters().loads) return;
    g_fullValid = false;
    const int n = CollectElements(E);
    if (n < 0) return;
    const int m = TitNodes(E, g_nodes, kMaxRec);
    ++g_censusPhases;
    for (int i = 0; i < g_fullN; ++i) {
        const Full& f = g_full[i];
        bool there = false;
        if (f.cls == C_EL) there = std::binary_search(g_el, g_el + n, f.p) && IdOf(f.p) == f.id;
        else if (f.cls == C_SPR) there = true;    // checked through its element below
        else if (f.cls == C_HDR) there = true;
        else for (int k = 0; k < m && !there; ++k) there = g_nodes[k] + kRecOff == f.p;
        if (f.cls == C_SPR) {
            there = false;
            for (int k = 0; k < n && !there; ++k) there = SpriteOf(g_el[k]) == f.p && IdOf(g_el[k]) == f.id;
        }
        if (!there || !CopyFull(g_cmp, f.p, f.n)) continue;
        ++g_histSeen[f.cls];
        bool any = false;
        const uint8_t* was = g_pool + f.off;
        for (int o = 0; o < f.n; ++o) {
            if (g_cmp[o] == was[o]) continue;
            ++g_hist[f.cls][o];
            any = true;
            uint32_t* ids = g_histId[f.cls][o];
            for (int k = 0; k < 3; ++k) {
                if (ids[k] == f.id + 1) break;
                if (!ids[k]) { ids[k] = f.id + 1; break; }
            }
        }
        if (any) ++g_histObj[f.cls];
    }
}

void CensusWrite() {
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%scoop_%s_%s_contest.txt", Hash::OutDir(), g_sName, g_sTag);
    FILE* f = std::fopen(path, "w");
    if (!f) return;
    std::fprintf(f, "# coop_contest '%s' tag %s: the bytes the frames between two ticks changed (after the tick -> before the next command "
                    "phase), %u phases compared. Per class: objects compared, objects with a change; then offset ranges with the count of "
                    "phases x objects in which each byte changed\n", g_sName, g_sTag, g_censusPhases);
    for (int c = 0; c < C_N; ++c) {
        std::fprintf(f, "%s: compared %u changed %u\n", kClsName[c], g_histSeen[c], g_histObj[c]);
        int o = 0;
        while (o < kClsSize[c]) {
            if (!g_hist[c][o]) { ++o; continue; }
            int e = o;
            while (e + 1 < kClsSize[c] && g_hist[c][e + 1]) ++e;
            std::fprintf(f, "  +%03X..+%03X", o, e);
            for (int k = o; k <= e && k < o + 12; ++k) std::fprintf(f, " %u", g_hist[c][k]);
            std::fprintf(f, "  ids");
            for (int k = 0; k < 3 && g_histId[c][o][k]; ++k) std::fprintf(f, " %u", g_histId[c][o][k] - 1);
            std::fputc('\n', f);
            o = e + 1;
        }
    }
    const Stats& s = g_st;
    std::fprintf(f, "# counters: phases %u snapshots %u noSnapshot %u sprites %u spriteBytes %u spritesChanged %u overlayForced %u spriteMissing %u "
                    "titSorts %u titReordered %u titRecords %u titBytes %u titMissing %u dialogs %u faults %u\n", s.phases, s.snapshots,
                 s.noSnapshot, s.sprites, s.spriteBytes, s.spritesChanged, s.overlayForced, s.spriteMissing, s.titSorts, s.titReordered,
                 s.titRecords, s.titBytes, s.titMissing, s.dialogs, s.faults);
    std::fclose(f);
}

// ---- trapai (test) ---------------------------------------------------------------------------------------------------------
bool AiOf(uint8_t* el, uint8_t*& ai, uint32_t& pc) {
    __try {
        const uint8_t* vbt = *reinterpret_cast<uint8_t* const*>(el + AI_Vb);
        if (!vbt) return false;
        ai = el + AI_Vb + *reinterpret_cast<const int32_t*>(vbt + 4);
        if (*reinterpret_cast<uint8_t* const*>(ai + AI_Owner) != el) return false;
        pc = *reinterpret_cast<const uint32_t*>(ai + AI_Pc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// "ID,ID": the elements' AI program counters -> text (and the trap spec when spec != nullptr)
void DescribeAi(uint8_t* E, const char* ids, char* out, size_t size, char* spec, size_t specSize) {
    size_t pos = 0;
    out[0] = 0;
    if (spec) spec[0] = 0;
    size_t sp = 0;
    const int n = CollectElements(E);
    if (n < 0) { std::snprintf(out, size, "err the element lists could not be read"); return; }
    char buf[80];
    std::snprintf(buf, sizeof(buf), "%s", ids);
    int fields = 0;
    char* save = nullptr;
    for (char* t = strtok_s(buf, ",", &save); t; t = strtok_s(nullptr, ",", &save)) {
        char* rest = nullptr;
        const uint32_t id = static_cast<uint32_t>(std::strtoul(t, &rest, 10));
        uint8_t* el = nullptr;
        for (int i = 0; i < n && !el; ++i) if (IdOf(g_el[i]) == id) el = g_el[i];
        uint8_t* ai = nullptr;
        uint32_t pc = 0;
        int w;
        // "ID+HEX[:LEN]" an element's field, "IDs+HEX[:LEN]" its sprite's field
        const bool spr = rest && *rest == 's';
        if (rest && (*rest == '+' || (spr && rest[1] == '+'))) {
            char* p = rest + (spr ? 2 : 1);
            const uint32_t off = static_cast<uint32_t>(std::strtoul(p, &p, 16));
            const int len = (p && *p == ':') ? std::atoi(p + 1) : 4;
            uint8_t* base = el ? (spr ? SpriteOf(el) : el) : nullptr;
            if (!base) w = std::snprintf(out + pos, size - pos, " %s=none", t);
            else {
                w = std::snprintf(out + pos, size - pos, " %s@%08X", t, static_cast<unsigned>(reinterpret_cast<uintptr_t>(base + off)));
                if (spec && fields < 4) {
                    const int x = std::snprintf(spec + sp, specSize - sp, "%sA+%X:%d", fields ? "," : "",
                                                static_cast<unsigned>(reinterpret_cast<uintptr_t>(base + off)), len);
                    if (x > 0) sp += static_cast<size_t>(x);
                    ++fields;
                }
            }
            if (w > 0) pos += static_cast<size_t>(w) < size - pos ? static_cast<size_t>(w) : size - pos - 1;
            continue;
        }
        if (!el) w = std::snprintf(out + pos, size - pos, " el%u=none", id);
        else if (!AiOf(el, ai, pc)) w = std::snprintf(out + pos, size - pos, " el%u@%08X no-ai", id, static_cast<unsigned>(reinterpret_cast<uintptr_t>(el)));
        else {
            w = std::snprintf(out + pos, size - pos, " el%u@%08X ai@%08X pc[%08X]=%08X", id, static_cast<unsigned>(reinterpret_cast<uintptr_t>(el)),
                              static_cast<unsigned>(reinterpret_cast<uintptr_t>(ai)), static_cast<unsigned>(reinterpret_cast<uintptr_t>(ai + AI_Pc)), pc);
            if (spec && fields < 4) {
                const int x = std::snprintf(spec + sp, specSize - sp, "%sA+%X:4", fields ? "," : "", static_cast<unsigned>(reinterpret_cast<uintptr_t>(ai + AI_Pc)));
                if (x > 0) sp += static_cast<size_t>(x);
                ++fields;
            }
        }
        if (w > 0) pos += static_cast<size_t>(w) < size - pos ? static_cast<size_t>(w) : size - pos - 1;
    }
}

void ArmTrapAi(uint8_t* E) {
    char ids[80];
    std::snprintf(ids, sizeof(ids), "%s", g_trapIds);
    char text[400], spec[200];
    DescribeAi(E, ids, text, sizeof(text), spec, sizeof(spec));
    if (!spec[0]) { Logger::Warn("Coop: contest - trapai %s: no AI found:%s", ids, text); return; }
    char cmd[260], out[300];
    std::snprintf(cmd, sizeof(cmd), "trap set %s always", spec);
    Coop::Command(cmd, out, sizeof(out));
    Logger::Info("Coop: contest - trapai at level tick %u:%s -> co %s -> %s", Cmd::LevelTick(), text, cmd, out);
}

// ---- the stage ------------------------------------------------------------------------------------------------------------
void SessionPoll() {
    char name[32], tag[32];
    uint32_t st = 0;
    const bool on = Hash::Session(name, sizeof(name), tag, sizeof(tag), &st);
    if (on && !g_sessOn) {
        g_sessOn = true;
        std::snprintf(g_sName, sizeof(g_sName), "%s", name);
        std::snprintf(g_sTag, sizeof(g_sTag), "%s", tag);
        std::memset(g_hist, 0, sizeof(g_hist));
        std::memset(g_histId, 0, sizeof(g_histId));
        std::memset(g_histObj, 0, sizeof(g_histObj));
        std::memset(g_histSeen, 0, sizeof(g_histSeen));
        g_censusPhases = 0;
        g_st = Stats{};
        if (g_aiLogTicks && o_Interp && !g_aiFile) {
            char path[MAX_PATH];
            std::snprintf(path, sizeof(path), "%scoop_%s_%s_ai.txt", Hash::OutDir(), g_sName, g_sTag);
            g_aiFile = std::fopen(path, "w");
            g_aiLines = 0;
            if (g_aiFile) std::fprintf(g_aiFile, "# the AI interpreter 0x00410010: calls that moved a program counter in the first %d session ticks: "
                                                  "<tick> <ctx> <element> <pc before>-><pc after> (offsets in the program) b<budget> arg ret <caller>\n",
                                       static_cast<int>(g_aiLogTicks));
        }
        if (g_stepTo > 0 && o_NpcStep && !g_stepFile) {
            char path[MAX_PATH];
            std::snprintf(path, sizeof(path), "%scoop_%s_%s_step.txt", Hash::OutDir(), g_sName, g_sTag);
            g_stepFile = std::fopen(path, "w");
            if (g_stepFile) std::fprintf(g_stepFile, "# NPC tick steps (S) and AI vision queries (V, count = its out list's size) in session ticks %u..%u\n", g_stepFrom, g_stepTo);
        }
        Logger::Info("Coop: contest - session '%s' tag %s: sprite fix %s, titbits fix %s, census %s.", g_sName, g_sTag, g_fixSprite ? "on" : "off",
                     g_fixTitbits ? "on" : "off", g_census ? "on" : "off");
    } else if (!on && g_sessOn) {
        g_sessOn = false;
        if (g_census) CensusWrite();
        if (g_aiFile) { std::fclose(g_aiFile); g_aiFile = nullptr; }
        if (g_stepFile) { std::fclose(g_stepFile); g_stepFile = nullptr; }
        char d[400];
        Describe(d, sizeof(d));
        Logger::Info("Coop: contest - session '%s' tag %s ends: %s", g_sName, g_sTag, d);
    }
    if (on) g_aiTick = st + 1;   // the attempt about to run (coop_hash counts it at its stage 400, after this one)
    if (on && g_stepWatch && StepWindow()) {
        // steplog: the watched element's path follower at the stage (before the command phase), and the path thread
        uint8_t* E = Engine();
        const int n = E ? CollectElements(E) : -1;
        for (int i = 0; i < n; ++i) {
            if (IdOf(g_el[i]) != g_stepWatch) continue;
            uint16_t f90 = 0; uint32_t f7c = 0; float sg[4] = {};
            if (Follower(g_el[i], f90, f7c, sg))
                std::fprintf(g_stepFile, "%u P el%u fo=%08X vt=%08X f7c=%08X f90=%u seg %.1f,%.1f-%.1f,%.1f thread %u\n", g_aiTick, g_stepWatch, g_foPtr, g_foVt, f7c, f90, sg[0], sg[1], sg[2], sg[3],
                             static_cast<unsigned>(*reinterpret_cast<const volatile uint8_t*>(0x006C0D40)));
        }
    }
    if (on && g_trapAt >= 0 && st >= static_cast<uint32_t>(g_trapAt)) {
        g_trapAt = -1;
        InterlockedExchange(&g_trapReq, 1);
    }
}

// before (priority 395, context Live): the simulation's values in for the command phase and the tick
bool StageBefore(Tick::Info& t) {
    uint8_t* E = t.engine;
    SessionPoll();
    if (!E || !Cmd::LevelActive()) return true;
    if (InterlockedExchange(&g_trapReq, 0)) ArmTrapAi(E);
    if (g_census && g_sessOn) CensusCompare(E);
    if (g_faultSurface && g_sessOn) FaultSurface();      // test: before the fix, as the receiver's missing frames would leave it
    ++g_st.phases;
    const bool valid = g_snapValid && g_snapE == E && g_snapTick == Cmd::LevelTick() && g_snapLoads == Det::Counters().loads;
    if (!valid) {
        ++g_st.noSnapshot;
        if (!g_firstNoted) {
            g_firstNoted = true;
            Logger::Info("Coop: contest - level tick %u: no snapshot of the last tick (%s) - the sprites' and titbits' bytes as found, S+0x193 = 1, "
                         "the titbits sorted (WP-13: Contest::Snapshot right after the load).", Cmd::LevelTick(),
                         !g_snapValid ? "none yet" : (g_snapLoads != Det::Counters().loads ? "a load since" : "another level or tick"));
        }
    }
    g_snapValid = false;   // one use
    PutCount c{};
    if (g_fixSprite || g_recRestore) {
        Put(E, g_fixSprite, (g_sprRestore && valid) ? g_spr : nullptr, g_sprN, (g_recRestore && valid) ? g_rec : nullptr, g_recN, c);
    }
    if (g_fixTitbits) SortTitbits(E);
    g_st.spriteBytes += c.sprBytes;
    g_st.spritesChanged += c.sprChanged;
    g_st.overlayForced += c.forced;
    g_st.spriteMissing += c.sprMissing;
    g_st.titBytes += c.recBytes;
    g_st.titMissing += c.recMissing;
    g_st.rects += c.rects;
    return true;
}

// Put() also forces S+0x193 - only when the sprite fix is on
void StageAfter(Tick::Info& t) {
    uint8_t* E = t.engine;
    if (!E || !Cmd::LevelActive()) return;
    if (g_sprRestore || g_recRestore) {
        if (Take(E, g_spr, g_sprN, g_rec, g_recN)) {
            g_snapValid = true;
            g_snapE = E;
            g_snapTick = Cmd::LevelTick();
            g_snapLoads = Det::Counters().loads;
            ++g_st.snapshots;
            g_st.sprites = static_cast<uint32_t>(g_sprN);
            g_st.titRecords = static_cast<uint32_t>(g_recN);
        } else {
            ++g_st.faults;
            NoteLimited(g_notes, 10, "the snapshot after level tick %u could not be taken.", Cmd::LevelTick());
        }
    }
    if (g_census && g_sessOn) CensusTake(E);
}

// a dialog loop inside a phase: its frames draw - the phase's values aside, back after it (+ the titbits' order)
void OnDialog(bool entering, Ctx phase) {
    if (phase == Ctx::Live || (!g_fixSprite && !g_fixTitbits)) return;
    uint8_t* E = Engine();
    if (entering) {
        if (g_dDepth++ > 0) return;
        g_dSprN = g_dRecN = -1;
        if (!E || (!g_sprRestore && !g_recRestore)) return;
        int sn = 0, rn = 0;
        if (Take(E, g_dSpr, sn, g_dRec, rn)) { g_dSprN = sn; g_dRecN = rn; }
        return;
    }
    if (g_dDepth == 0 || --g_dDepth > 0) return;
    if (!E) return;
    // the dialog's frames drew: S+0x193 again, the titbits in one frame's order again
    PutCount c{};
    Put(E, g_fixSprite, (g_sprRestore && g_dSprN >= 0) ? g_dSpr : nullptr, g_dSprN, (g_recRestore && g_dRecN >= 0) ? g_dRec : nullptr, g_dRecN, c);
    if (g_fixTitbits) SortTitbits(E);
    ++g_st.dialogs;
    g_dSprN = g_dRecN = -1;
}

// ---- verbs ------------------------------------------------------------------------------------------------------------------
volatile LONG g_aiReq = 0;
char g_aiIds[80] = {};
char g_aiOut[400] = {};
volatile LONG g_aiDone = 0;

void Pass(void*) {
    if (InterlockedExchange(&g_aiReq, 0)) {
        uint8_t* E = Engine();
        if (E && Cmd::LevelActive()) DescribeAi(E, g_aiIds, g_aiOut, sizeof(g_aiOut), nullptr, 0);
        else std::snprintf(g_aiOut, sizeof(g_aiOut), "err no level");
        InterlockedExchange(&g_aiDone, 1);
    }
}

void ParseEnv(const char* v) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), "%s", v);
    char* save = nullptr;
    for (char* t = strtok_s(buf, " ", &save); t; t = strtok_s(nullptr, " ", &save)) {
        if (!std::strncmp(t, "sprite=", 7)) g_fixSprite = t[7] != '0';
        else if (!std::strncmp(t, "titbits=", 8)) g_fixTitbits = t[8] != '0';
        else if (!std::strncmp(t, "rect=", 5)) g_fixRect = t[5] != '0';
        else if (!std::strncmp(t, "census=", 7)) g_census = t[7] != '0';
        else if (!std::strncmp(t, "sprrestore=", 11)) g_sprRestore = t[11] != '0';
        else if (!std::strcmp(t, "fault=surface")) g_faultSurface = true;
        else if (!std::strncmp(t, "recrestore=", 11)) g_recRestore = t[11] != '0';
        else if (!std::strncmp(t, "ailog=", 6)) g_aiLogTicks = std::atoi(t + 6);
        else if (!std::strncmp(t, "steplog=", 8)) {
            const char* dash = std::strchr(t + 8, '-');
            g_stepFrom = static_cast<uint32_t>(std::atoi(t + 8));
            g_stepTo = dash ? static_cast<uint32_t>(std::atoi(dash + 1)) : g_stepFrom;
        }
        else if (!std::strncmp(t, "stepwatch=", 10)) g_stepWatch = static_cast<uint32_t>(std::atoi(t + 10));
        else if (!std::strncmp(t, "trapai=", 7)) {
            const char* at = std::strchr(t + 7, '@');
            const size_t len = at ? static_cast<size_t>(at - (t + 7)) : std::strlen(t + 7);
            std::snprintf(g_trapIds, sizeof(g_trapIds), "%.*s", static_cast<int>(len < 70 ? len : 70), t + 7);
            g_trapAt = at ? std::atoi(at + 1) : 0;
        }
    }
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "contesthelp")) {
        std::snprintf(out, size, "ok co contest [stat] | fix sprite|titbits|all on|off | census on|off | ai ID[,ID..] | trapai ID[,ID..]");
        return true;
    }
    if (std::strcmp(verb, "contest") != 0) return false;
    char sub[16] = {}, a1[80] = {}, a2[16] = {};
    const int k = std::sscanf(args, "%15s %79s %15s", sub, a1, a2);
    if (k < 1 || !std::strcmp(sub, "stat")) { Describe(out, size); return true; }
    if (!std::strcmp(sub, "fix") && k == 3) {
        const bool on = !std::strcmp(a2, "on");
        if (!std::strcmp(a1, "sprite") || !std::strcmp(a1, "all")) g_fixSprite = on;
        if (!std::strcmp(a1, "rect") || !std::strcmp(a1, "all")) g_fixRect = on;
        if (!std::strcmp(a1, "titbits") || !std::strcmp(a1, "all")) g_fixTitbits = on;
        std::snprintf(out, size, "ok sprite %s rect %s titbits %s", g_fixSprite ? "on" : "off", g_fixRect ? "on" : "off", g_fixTitbits ? "on" : "off");
        return true;
    }
    if (!std::strcmp(sub, "census") && k >= 2) {
        g_census = !std::strcmp(a1, "on");
        std::snprintf(out, size, "ok census %s (test sessions)", g_census ? "on" : "off");
        return true;
    }
    if (!std::strcmp(sub, "ai") && k >= 2) {
        std::snprintf(g_aiIds, sizeof(g_aiIds), "%s", a1);
        InterlockedExchange(&g_aiDone, 0);
        InterlockedExchange(&g_aiReq, 1);
        for (int i = 0; i < 200 && !g_aiDone; ++i) Sleep(10);
        std::snprintf(out, size, "%s%s", g_aiDone ? "ok" : "err no loop pass in 2 s", g_aiDone ? g_aiOut : "");
        return true;
    }
    if (!std::strcmp(sub, "trapai") && k >= 2) {
        std::snprintf(g_trapIds, sizeof(g_trapIds), "%s", a1);
        InterlockedExchange(&g_trapReq, 1);
        std::snprintf(out, size, "ok write traps on the AI program counters of %s from the next tick (co trap stat)", a1);
        return true;
    }
    std::snprintf(out, size, "err co contesthelp");
    return true;
}
} // namespace

const Stats& Counters() { return g_st; }

void Describe(char* out, size_t size) {
    const Stats& s = g_st;
    std::snprintf(out, size, "ok contest sprite=%s rect=%s titbits=%s census=%s phases=%u rects=%u snapshots=%u noSnapshot=%u sprites=%u put-back %u B in %u sprites, "
                  "0x193 forced %u, missing %u; titbits sorts %u reordered %u records %u put-back %u B missing %u; dialogs %u faults %u; "
                  "test fault=surface %s %u (failed %u)",
                  g_fixSprite ? "on" : "off", g_fixRect ? "on" : "off", g_fixTitbits ? "on" : "off", g_census ? "on" : "off", s.phases, s.rects, s.snapshots, s.noSnapshot, s.sprites,
                  s.spriteBytes, s.spritesChanged, s.overlayForced, s.spriteMissing, s.titSorts, s.titReordered, s.titRecords, s.titBytes,
                  s.titMissing, s.dialogs, s.faults, g_faultSurface ? "on" : "off", g_faultCount, g_faultFail);
}

bool Install() {
    if (g_installed) return true;
    g_titOk = std::memcmp(reinterpret_cast<const void*>(kAddrTitPrepare), kPrologTitPrepare, sizeof(kPrologTitPrepare)) == 0;
    g_rectOk = std::memcmp(reinterpret_cast<const void*>(kAddrUpdateRect), kPrologUpdateRect, sizeof(kPrologUpdateRect)) == 0;
    if (!g_rectOk) Logger::Warn("Coop: contest - 0x005B9CE0 (the sprite's rectangle) has other bytes - the rectangles are not computed at the phase boundary.");
    g_lockOk = std::memcmp(reinterpret_cast<const void*>(kAddrLock), kPrologLock, sizeof(kPrologLock)) == 0 &&
               std::memcmp(reinterpret_cast<const void*>(kAddrUnlock), kPrologUnlock, sizeof(kPrologUnlock)) == 0;
    if (!g_titOk) Logger::Warn("Coop: contest - 0x005C72A0 (RHTitbits' sort) has other bytes - the titbits are not sorted at the phase boundary.");
    if (TestHarness::Enabled()) {
        char v[200];
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_CONTEST", v, sizeof(v));
        if (n > 0 && n < sizeof(v)) ParseEnv(v);
        if (g_aiLogTicks > 0 && !HookGame(kAddrInterp, kPrologInterp, sizeof(kPrologInterp), reinterpret_cast<void*>(&Hook_Interp),
                                          reinterpret_cast<void**>(&o_Interp), "AI interpreter (test: ailog)", "coop_contest")) g_aiLogTicks = 0;
        if (g_stepTo > 0 && (!HookGame(kAddrNpcStep, kPrologNpcStep, sizeof(kPrologNpcStep), reinterpret_cast<void*>(&Hook_NpcStep),
                                       reinterpret_cast<void**>(&o_NpcStep), "NPC tick step (test: steplog)", "coop_contest") ||
                             !HookGame(kAddrVision, kPrologVision, sizeof(kPrologVision), reinterpret_cast<void*>(&Hook_Vision),
                                       reinterpret_cast<void**>(&o_Vision), "AI vision query (test: steplog)", "coop_contest") ||
                             !HookGame(kAddrMemberPos, kPrologMemberPos, sizeof(kPrologMemberPos), reinterpret_cast<void*>(&Hook_MemberPos),
                                       reinterpret_cast<void**>(&o_MemberPos), "AI member position (test: steplog)", "coop_contest"))) g_stepTo = 0;
        // (the sequence element's constructors: coop_det's since WP-INT-1 - one address, one hook)
    }
    Tick::AddStage(kStage, "contest: the simulation's sprite / titbit bytes in (before), their snapshot (after)", &StageBefore, &StageAfter);
    Tick::AddPass(kPassPriority, "contest: co contest ai", &Pass);
    Cmd::AddDialogObserver(&OnDialog);
    AddCommands("coop_contest", &Verbs);
    g_installed = true;
    Logger::Info("Coop: contest - installed: sprite fix %s, titbits fix %s%s, census %s%s%s.", g_fixSprite ? "on" : "off",
                 g_fixTitbits ? "on" : "off", g_titOk ? "" : " (no sort)", g_census ? "on" : "off", g_trapIds[0] ? ", trapai " : "", g_trapIds);
    return true;
}
} // namespace Coop::Contest
#endif
