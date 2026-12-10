#include "coop_cam.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_tick.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_cam.h. WP-11c (docs\COOP_PLAN.md §8.2). Nothing here is made before DllMain: plain arrays and plain values
// only (docs\COOP_PLAN.md §9 item 10). Everything runs on the game's thread, but the verbs (harness thread).
namespace Coop::Cam {
namespace {
// ---- Game.exe (GOG). Bytes read from the file with tools\fninfo.py, 2026-11-30 ----------------------------------------
constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrFollow    = 0x004D90B0;   // thiscall(E, el), ret 4: follow el (0 = off), centring when outside
constexpr uintptr_t kAddrClip      = 0x005758D0;   // cdecl(Vec2* out, const Vec2* point) -> out: the camera that shows point
const uint8_t kPrologFollow[] = { 0x6A, 0xFF, 0x68, 0xA0, 0xDF, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologClip[]   = { 0x6A, 0xFF, 0x68, 0x1F, 0xB3, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
constexpr uint32_t kVtTakeable = 0x00678898;       // the takeable object (IsTaken 0x004BA4E0 -> the script): parchments
constexpr uint32_t kVtOrder    = 0x00679D5C;       // a sequence element made by 0x005866A0 (the camera orders' class)
// thiscall(obj, pc), ret 4: what the hero's "take" action calls (0x00497A40): state 3, the take sound, the object's
// IsTaken script with the hero (0x004BA760 -> 0x00404860), state 2 when it answers 1
constexpr uintptr_t kAddrTake  = 0x004BA4E0;
const uint8_t kPrologTake[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x4E, 0x50, 0xC7, 0x86, 0x64, 0x01, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00 };

// engine fields (docs\coop\WP-30a.md §2-§3)
constexpr int E_Tracked = 0xD8, E_Follow = 0x4719, E_Order = 0x45AC, E_SpeedMul = 0x45B0, E_SpeedIdx = 0x45B4,
              E_Target = 0x4748, E_Raw = 0x4750, E_Speed = 0x4758, E_ZoomTarget = 0x4764, E_TrkOffset = 0x476C,
              E_TrkSteps = 0x477C;
// R26 (docs\coop\R26.md): "the world surface is valid" - read ONLY by the drawing (0x004C8482: 0 -> the full redraw), so
// it is the local view's and NOT in the session block: a phase's write of 0 (a centring 0x004C7F60 in a player's command,
// a jump, a load) is the local view's full redraw. In the block it went into the session copy and the local 1 came back
// at stage 600 - the player's own centring left the rest state blitting the old picture under the new camera.
constexpr int E_WorldValid = 0x48D0;
constexpr int E_Viewport = 0x4728, E_Map = 0x4730, E_Camera = 0x4738, E_Zoom = 0x475C;
constexpr int kElementLists[] = { 0x48D8, 0x4918, 0x49D8, 0x49B8, 0x4998 };   // vectors: begin +4, end +8
constexpr float kNone = -1.0f;
// the session's canonical view: the world view of 1280x720 at zoom 1.0 (and of 2560x1440 at 2.0)
constexpr float kCanonViewport[2] = { 1280.0f, 720.0f };
constexpr float kCanonZoom = 1.0f;
constexpr int kStageTriple = 505, kPassPriority = 620;
constexpr int kMaxLines = 4000;
constexpr int kMaxChain = 8;

using PFN_Follow = void(__fastcall*)(uint8_t* e, void* edx, uint32_t el);
using PFN_Clip   = float*(__cdecl*)(float* out, const float* point);
using PFN_Done   = void(__fastcall*)(void* se, void* edx, int state, int flags);
using PFN_Check  = uint8_t(__fastcall*)(void* el, void* edx);
using PFN_Take   = uint8_t(__fastcall*)(uint8_t* obj, void* edx, uint32_t pc);

// ---- the block ------------------------------------------------------------------------------------------------------
struct Block {
    uint32_t tracked;
    uint8_t  follow;
    uint32_t order;
    float    speedMul;
    uint16_t speedIdx;
    float    target[2];
    float    raw[2];
    uint16_t speed;
    float    zoomTarget;
    float    trkOffset[2];
    uint16_t trkSteps;
};
struct Triple { float viewport[2]; float camera[2]; float zoom; };

bool ReadBlock(const uint8_t* E, Block& b) {
    __try {
        b.tracked = *reinterpret_cast<const uint32_t*>(E + E_Tracked);
        b.follow = E[E_Follow];
        b.order = *reinterpret_cast<const uint32_t*>(E + E_Order);
        std::memcpy(&b.speedMul, E + E_SpeedMul, 4);
        std::memcpy(&b.speedIdx, E + E_SpeedIdx, 2);
        std::memcpy(b.target, E + E_Target, 8);
        std::memcpy(b.raw, E + E_Raw, 8);
        std::memcpy(&b.speed, E + E_Speed, 2);
        std::memcpy(&b.zoomTarget, E + E_ZoomTarget, 4);
        std::memcpy(b.trkOffset, E + E_TrkOffset, 8);
        std::memcpy(&b.trkSteps, E + E_TrkSteps, 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool WriteBlock(uint8_t* E, const Block& b) {
    __try {
        *reinterpret_cast<uint32_t*>(E + E_Tracked) = b.tracked;
        E[E_Follow] = b.follow;
        *reinterpret_cast<uint32_t*>(E + E_Order) = b.order;
        std::memcpy(E + E_SpeedMul, &b.speedMul, 4);
        std::memcpy(E + E_SpeedIdx, &b.speedIdx, 2);
        std::memcpy(E + E_Target, b.target, 8);
        std::memcpy(E + E_Raw, b.raw, 8);
        std::memcpy(E + E_Speed, &b.speed, 2);
        std::memcpy(E + E_ZoomTarget, &b.zoomTarget, 4);
        std::memcpy(E + E_TrkOffset, b.trkOffset, 8);
        std::memcpy(E + E_TrkSteps, &b.trkSteps, 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool ReadTriple(const uint8_t* E, Triple& t) {
    __try {
        std::memcpy(t.viewport, E + E_Viewport, 8);
        std::memcpy(t.camera, E + E_Camera, 8);
        std::memcpy(&t.zoom, E + E_Zoom, 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool WriteTriple(uint8_t* E, const Triple& t) {
    __try {
        std::memcpy(E + E_Viewport, t.viewport, 8);
        std::memcpy(E + E_Camera, t.camera, 8);
        std::memcpy(E + E_Zoom, &t.zoom, 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool Same2(const float* a, const float* b) { return std::memcmp(a, b, 8) == 0; }

// ---- state ----------------------------------------------------------------------------------------------------------
bool          g_installed = false;
bool          g_fnOk = false;
volatile bool g_on = true;              // the session camera (co scam on|off)
bool          g_active = false;         // g_on as latched at the last phase start
// the session copy and the level it belongs to
bool          g_valid = false;
uint8_t*      g_E = nullptr;
uint8_t*      g_game = nullptr;
Block         g_sb{};                   // the session block between the phases
float         g_scam[2] = {};           // the session camera's position
uint32_t      g_loadsSeen = 0;
// the local copy while the session values are in E
Block         g_lb{};                   // the local block (from stage 350)
Triple        g_lt{};                   // the local camera / viewport / zoom (from stage 505)
Triple        g_lt350{};                // the live ones at stage 350 (for a dialog inside the command phase)
bool          g_blockIn = false, g_tripleIn = false;
// what the local view has been given in this phase already (a dialog inside the phase gives it first)
Block         g_base{};
float         g_baseCam[2] = {};
bool          g_moveSent = false, g_zoomSent = false;
float         g_moveSentRaw[2] = {}, g_zoomSentValue = 0.0f;
// the live view at the end of the last loop pass (what a load in place puts back)
bool          g_liveValid = false;
float         g_liveCam[2] = {}, g_liveZoom = 0.0f;
uint8_t*      g_liveE = nullptr;
uint8_t*      g_liveGame = nullptr;
bool          g_beforeLoad = false;     // BeforeLoad() took it (WP-13)
// 1.4.2 (coop_cam.h CommandBegin / CommandEnd): what the local player's own commands of this phase set for his view
struct Wish {
    bool follow;  uint8_t followFlag; uint32_t tracked;
    bool move;    float raw[2]; uint16_t speed; float speedMul; uint16_t speedIdx;
    bool zoom;    float zoomTarget;
};
Wish          g_wish{};
Block         g_cmdPre{};
bool          g_cmdPreOk = false;
uint32_t      g_remoteFollow = 0, g_remoteMove = 0, g_remoteZoom = 0, g_ownWishes = 0;
// a dialog loop inside a phase
struct DlgFrame { bool blockIn, tripleIn; Block b; Triple t; };
DlgFrame      g_dlg[4];
int           g_dlgDepth = 0;

struct Counters {
    uint32_t phases, ticks, orders, orders6, orders8, ordersOther, chained, finishFaults, moves, jumps, zooms, followOn, followOff,
             dead, dialogs, dialogsPhaseCmd, loads, restored, localOrder, zoomChanged, levels, notInstalled;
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
volatile LONG g_endReq = 0, g_endDone = 0;
volatile LONG g_objsReq = 0, g_objsDone = 0;
char          g_objsOut[160] = {};
char          g_dir[MAX_PATH] = {};
uint32_t      g_logNotes = 0, g_anomalyNotes = 0;
// test trigger (co scam take ID [T] / take=ID@T): the object's IsTaken run for hero 1 at session tick T, in the tick
volatile int32_t g_takeId = -1, g_takeTick = -1;
bool          g_takeOk = false;

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }

void Note(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: scam - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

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

// the session tick of the phase in progress: before coop_cmd's stage 400 the tick to run, in the "after" parts (coop_cmd
// counted it already) the tick that ran
uint32_t SessTick(uint32_t levelTick) { return g_sess == S_ON ? levelTick - g_tick0 : levelTick; }
uint32_t PhaseTick() { return SessTick(Cmd::LevelTick()); }
uint32_t RanTick() { return SessTick(Cmd::LevelTick() - 1); }

// ---- calls into the game (no C++ object in these functions: SEH) --------------------------------------------------
uint32_t OrderType(uint32_t se) {
    __try {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(se));
        const uint32_t vt = *reinterpret_cast<const uint32_t*>(p);
        const uint32_t type = *reinterpret_cast<const uint32_t*>(p + 0x10);
        return vt == kVtOrder ? type : (0x80000000u | type);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0xFFFFFFFFu;
    }
}
// order->vtbl[3](0, 1): the order is done (what the camera step does when the camera got there)
bool FinishOrder(uint32_t se) {
    __try {
        void* p = reinterpret_cast<void*>(static_cast<uintptr_t>(se));
        PFN_Done done = reinterpret_cast<PFN_Done>((*reinterpret_cast<void***>(p))[3]);
        done(p, nullptr, 0, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
// the camera step's rule (0x004CE013..0x004CE057): a followed NPC / soldier ([el+4] & 0xF == 4) that is down
// (vtbl[0x48]() or [el+0x1CE]) - follow off. 1 = applied, 0 = not, -1 = a fault
int DeadRule(Block& b) {
    if (!b.tracked || b.follow != 1) return 0;
    __try {
        uint8_t* el = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(b.tracked));
        if ((*reinterpret_cast<const uint32_t*>(el + 4) & 0xF) != 4) return 0;
        PFN_Check check = reinterpret_cast<PFN_Check>((*reinterpret_cast<void***>(el))[0x48 / 4]);
        if (!check(el, nullptr) && !el[0x1CE]) return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    b.tracked = 0;
    b.follow = 0;
    return 1;
}
bool Clip(float* out, const float* point) {
    __try {
        float tmp[2] = { 0.0f, 0.0f };
        reinterpret_cast<PFN_Clip>(kAddrClip)(tmp, point);
        out[0] = tmp[0];
        out[1] = tmp[1];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool Follow(uint8_t* E, uint32_t el) {
    __try {
        reinterpret_cast<PFN_Follow>(kAddrFollow)(E, nullptr, el);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
void Put(uint8_t* E, int off, const void* v, size_t n) {
    __try {
        std::memcpy(E + off, v, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// ---- what the local view gets ---------------------------------------------------------------------------------------
struct Changes {
    bool jump;        float center[2];      // the session camera moved: the centre of its view
    bool move;        float raw[2]; uint16_t speed; float speedMul; uint16_t speedIdx;   // a target to drive to
    bool zoom;        float zoomTarget;
    bool followOn;    uint32_t tracked;
    bool followOff;
};

// from the session values `now` (block, camera) against what the local view has had in this phase
Changes Diff(const Block& now, const float* nowCam) {
    Changes c{};
    if (!Same2(nowCam, g_baseCam)) {
        c.jump = true;
        c.center[0] = nowCam[0] + kCanonViewport[0] / (2.0f * kCanonZoom);
        c.center[1] = nowCam[1] + kCanonViewport[1] / (2.0f * kCanonZoom);
    }
    if (now.target[0] != kNone && !(g_moveSent && Same2(now.raw, g_moveSentRaw))) {
        c.move = true;
        std::memcpy(c.raw, now.raw, 8);
        c.speed = now.speed;
        c.speedMul = now.speedMul;
        c.speedIdx = now.speedIdx;
    }
    if (now.zoomTarget != kNone && !(g_zoomSent && now.zoomTarget == g_zoomSentValue)) {
        c.zoom = true;
        c.zoomTarget = now.zoomTarget;
    }
    if (now.follow != g_base.follow || now.tracked != g_base.tracked) {
        if (now.follow == 1 && now.tracked) { c.followOn = true; c.tracked = now.tracked; }
        else if (g_base.follow) c.followOff = true;
    }
    return c;
}

// E holds the local view (context Live): the targets recomputed for its viewport and zoom by the game's own functions
void ApplyToLocal(uint8_t* E, const Changes& c, const char* where) {
    if (!c.jump && !c.move && !c.zoom && !c.followOn && !c.followOff) return;
    ContextScope live(Ctx::Live);
    if (c.followOff) {
        const uint8_t off = 0;
        Put(E, E_Follow, &off, 1);                 // 0x004D90B0(0): the follow flag only
        ++g_n.followOff;
    }
    if (c.jump) {
        float cam[2];
        if (Clip(cam, c.center)) {                 // order 7: camera = 0x005758D0(point), +0x48D0 = 0
            Put(E, E_Camera, cam, 8);
            const uint8_t zero = 0;
            Put(E, E_WorldValid, &zero, 1);        // the local view's full redraw at the new camera
            ++g_n.jumps;
            Line("%u %s jump: the session view's centre %.1f,%.1f -> the local camera %.1f,%.1f", RanTick(), where, c.center[0], c.center[1], cam[0],
                 cam[1]);
        }
    }
    if (c.move) {
        float target[2];
        if (Clip(target, c.raw)) {                 // order 6: +0x4750 point, +0x4748 = 0x005758D0(point), speed, factor
            Put(E, E_Raw, c.raw, 8);
            Put(E, E_Target, target, 8);
            Put(E, E_Speed, &c.speed, 2);
            Put(E, E_SpeedMul, &c.speedMul, 4);
            Put(E, E_SpeedIdx, &c.speedIdx, 2);
            ++g_n.moves;
            g_moveSent = true;
            std::memcpy(g_moveSentRaw, c.raw, 8);
            Line("%u %s move: the point %.1f,%.1f (speed %u, factor %.2f) -> the local target %.1f,%.1f", RanTick(), where, c.raw[0], c.raw[1],
                 c.speed, c.speedMul, target[0], target[1]);
        }
    }
    if (c.zoom) {
        Put(E, E_ZoomTarget, &c.zoomTarget, 4);    // the local camera step zooms there (its zoom events are local)
        ++g_n.zooms;
        g_zoomSent = true;
        g_zoomSentValue = c.zoomTarget;
        Line("%u %s zoom: the local zoom target %.2f", RanTick(), where, c.zoomTarget);
    }
    if (c.followOn) {
        if (Follow(E, c.tracked)) {                // the local view follows (centring when the element is outside it)
            ++g_n.followOn;
            Line("%u %s follow: element %08X on the local view", RanTick(), where, c.tracked);
        }
    }
}

// ---- the session copy ---------------------------------------------------------------------------------------------
void TakeFromEngine(uint8_t* E, uint8_t* game, const char* why) {
    Block b{};
    Triple t{};
    if (!ReadBlock(E, b) || !ReadTriple(E, t)) return;
    g_sb = b;
    std::memcpy(g_scam, t.camera, 8);
    g_E = E;
    g_game = game;
    g_valid = true;
    g_loadsSeen = Det::Counters().loads;
    Line("%u session copy from the engine (%s): camera %.1f,%.1f followed %08X/%u order %08X target %.1f,%.1f zoom target %.2f", PhaseTick(),
         why, g_scam[0], g_scam[1], b.tracked, b.follow, b.order, b.target[0], b.target[1], b.zoomTarget);
    Note(g_logNotes, 20, "the session copy taken from the engine (%s): camera %.1f,%.1f, followed %08X/%u, waiting order %08X.", why, g_scam[0],
         g_scam[1], b.tracked, b.follow, b.order);
}

// a load put the file's view into E (outside a phase): the session copy from it; in place, the local camera back
void HandleLoad(uint8_t* E, bool inPlace, const char* why) {
    uint8_t* game = *reinterpret_cast<uint8_t* const volatile*>(0x006C0B3C);
    TakeFromEngine(E, game, why);
    ++g_n.loads;
    // the local view: the file's, without its waiting order (the session finishes it in the tick)
    const uint32_t zero = 0;
    Put(E, E_Order, &zero, 4);
    if (inPlace && g_liveValid && g_liveE == E && (g_beforeLoad || g_liveGame == game)) {
        Triple t{};
        ReadTriple(E, t);
        // the camera only: the zoom is not asked back - a zoom target set right after the load (a first version) left
        // the engine at zoom 1.0 with the zoom step index +0x4898 at 2, the target pending and the player's wheel doing
        // nothing; without it the wheel works (measured, WP-11c) - the local zoom after a load is WP-22's
        const bool cam = !Same2(t.camera, g_liveCam);
        if (cam) Cmd::SetCamera(g_liveCam[0], g_liveCam[1]);
        ++g_n.restored;
        Line("%u load (%s): the local camera back %.1f,%.1f -> %.1f,%.1f%s (zoom: the file's %.2f, before the load %.2f - not touched)", PhaseTick(),
             why, t.camera[0], t.camera[1], g_liveCam[0], g_liveCam[1], cam ? "" : " (the same)", t.zoom, g_liveZoom);
        Logger::Info("Coop: scam - after a load (%s): the local camera put back %.1f,%.1f -> %.1f,%.1f (zoom %.2f, before the load %.2f - "
                     "not touched).", why, t.camera[0], t.camera[1], g_liveCam[0], g_liveCam[1], t.zoom, g_liveZoom);
    } else {
        Line("%u load (%s): the file's view stays the local one (%s)", PhaseTick(), why, inPlace ? "no live view before it" : "a new level");
    }
    g_beforeLoad = false;
}

// ---- the session's file -------------------------------------------------------------------------------------------
void StartSession(uint8_t* game) {
    g_tick0 = Cmd::LevelTick();
    g_sessGame = game;
    g_sess = S_ON;
    g_n0 = g_n;
    g_lines = 0;
    g_dropped = 0;
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%scoop_%s_%s_cam.txt", g_dir, g_name, g_tag);
    g_file = std::fopen(path, "w");
    Line("# coop_cam (WP-11c) session '%s' tag %s from level tick %u: session camera %s; canonical view %.0fx%.0f zoom %.2f; calls %s", g_name,
         g_tag, g_tick0, g_on ? "on" : "OFF", kCanonViewport[0], kCanonViewport[1], kCanonZoom, g_fnOk ? "as expected" : "NOT recognised");
    Line("# lines: <session tick> order | jump | move | zoom | follow | dead | dialog | load | session ...");
    Logger::Info("Coop: scam - session '%s' tag %s from level tick %u (session camera %s) -> %s.", g_name, g_tag, g_tick0, g_on ? "on" : "off",
                 g_file ? path : "(no file)");
}

void Summary(const Counters& a, const Counters& b, char* out, size_t size) {
    std::snprintf(out, size,
                  "ticks=%u orders=%u (move %u, zoom %u, other %u; chained %u, faults %u) local: moves=%u jumps=%u zooms=%u follow on=%u off=%u "
                  "dead=%u dialogs=%u (in commands %u) loads=%u restored=%u localOrder=%u zoomChanged=%u",
                  b.ticks - a.ticks, b.orders - a.orders, b.orders6 - a.orders6, b.orders8 - a.orders8, b.ordersOther - a.ordersOther,
                  b.chained - a.chained, b.finishFaults - a.finishFaults, b.moves - a.moves, b.jumps - a.jumps, b.zooms - a.zooms,
                  b.followOn - a.followOn, b.followOff - a.followOff, b.dead - a.dead, b.dialogs - a.dialogs, b.dialogsPhaseCmd - a.dialogsPhaseCmd,
                  b.loads - a.loads, b.restored - a.restored, b.localOrder - a.localOrder, b.zoomChanged - a.zoomChanged);
}

void EndSession(const char* why) {
    if (g_sess != S_ON) { g_sess = S_OFF; return; }
    char summary[600];
    Summary(g_n0, g_n, summary, sizeof(summary));
    EndLine("# end (%s) at session tick %u: %s (%u line(s) over the limit not written)", why, Cmd::LevelTick() - g_tick0, summary, g_dropped);
    if (g_file) { std::fclose(g_file); g_file = nullptr; }
    Logger::Info("Coop: scam - session '%s' tag %s ends (%s): %s.", g_name, g_tag, why, summary);
    g_sess = S_OFF;
}

// ---- a phase's entry and exit (the tick's stages; PhaseEnter / PhaseLeave for WP-13) ---------------------------------
// the local block aside, the session block in (the level's first phase / a load seen: the session copy taken first)
void EnterBlock(uint8_t* E, uint8_t* game) {
    if (g_blockIn) {
        // (never seen: the last phase did not end) - what is in E is the session's
        Note(g_anomalyNotes, 10, "the session block was still in the engine at the phase of level tick %u - taken as the session's.",
             Cmd::LevelTick());
        ReadBlock(E, g_sb);
        if (g_tripleIn) { Triple st{}; ReadTriple(E, st); std::memcpy(g_scam, st.camera, 8); WriteTriple(E, g_lt); }
        WriteBlock(E, g_lb);
        g_blockIn = g_tripleIn = false;
    }
    if (!g_valid || E != g_E || game != g_game) {
        ++g_n.levels;
        TakeFromEngine(E, game, g_valid ? "another level" : "the level's first phase");
    } else if (Det::Counters().loads != g_loadsSeen) {
        HandleLoad(E, true, "a load seen at the phase start");
    }
    if (!ReadBlock(E, g_lb) || !ReadTriple(E, g_lt350)) return;
    if (g_lb.order) {
        // an order in the local copy (a load restored one, or the session camera was off): the session finishes it
        ++g_n.localOrder;
        if (!g_sb.order) g_sb.order = g_lb.order;
        Line("%u the local copy held order %08X (type %08X) - moved to the session copy", PhaseTick(), g_lb.order, OrderType(g_lb.order));
        g_lb.order = 0;
    }
    WriteBlock(E, g_sb);
    g_blockIn = true;
    g_active = true;
    g_base = g_sb;
    std::memcpy(g_baseCam, g_scam, 8);
    g_moveSent = g_zoomSent = false;
    g_wish = Wish{};
    g_cmdPreOk = false;
    ++g_n.phases;
}

// the live camera / viewport / zoom aside, the session ones in
void InstallTriple(uint8_t* E) {
    if (!g_blockIn || !E || E != g_E || g_tripleIn || !ReadTriple(E, g_lt)) return;
    Triple st{};
    std::memcpy(st.viewport, kCanonViewport, 8);
    std::memcpy(st.camera, g_scam, 8);
    st.zoom = kCanonZoom;
    WriteTriple(E, st);
    g_tripleIn = true;
}

// ---- stages (game thread) -----------------------------------------------------------------------------------------
// 350 kSessionCam "before" (context Live; the command phase follows): the local block aside, the session block in
bool StageEnter(Tick::Info& t) {
    if (g_sess == S_ON && t.game != g_sessGame) EndSession("the level ended");
    if (g_sess == S_ARMED && Cmd::LevelActive() && t.engine) StartSession(t.game);
    g_active = false;
    if (!g_on || !g_fnOk || !t.engine || !Cmd::LevelActive()) {
        if (g_on && !g_fnOk) ++g_n.notInstalled;
        g_valid = g_valid && g_on;
        return true;
    }
    EnterBlock(t.engine, t.game);
    return true;
}

// the takeable element with this id (vtable 0x678898) in the level's lists, nullptr if none
uint8_t* FindTakeable(uint8_t* E, uint32_t id) {
    __try {
        for (int off : kElementLists) {
            uint8_t** it  = *reinterpret_cast<uint8_t***>(E + off + 4);
            uint8_t** end = *reinterpret_cast<uint8_t***>(E + off + 8);
            if (!it || end < it || end - it > 4096) continue;
            for (; it < end; ++it) {
                uint8_t* el = *it;
                if (el && *reinterpret_cast<const uint32_t*>(el) == kVtTakeable && *reinterpret_cast<const uint32_t*>(el + 0x0C) == id) return el;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return nullptr;
}
// 0x004BA4E0(obj, hero): 0/1 = the script's answer, -1 = a fault
int Take(uint8_t* obj, uint32_t hero, uint32_t* stateAfter) {
    __try {
        const int r = reinterpret_cast<PFN_Take>(kAddrTake)(obj, nullptr, hero) ? 1 : 0;
        *stateAfter = *reinterpret_cast<const uint32_t*>(obj + 0x164);
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// TEST (the laboratory): at the armed session tick, the object's IsTaken script runs for hero 1 as the hero's "take"
// action would run it - in the tick (context Tick, the world's translator in E+0x68, the shared rand()), so every run
// that arms the same tick gets the same: the level's own script records its sequence (camera orders and all) and the
// game's sequence code executes it. Only the walk to the object is left out (in the fixtures the guards stand there).
void TestTake(uint8_t* E) {
    const int32_t id = g_takeId, when = g_takeTick;
    if (id < 0) return;
    if (when >= 0 && (g_sess != S_ON || RanTick() != static_cast<uint32_t>(when))) return;
    g_takeId = -1;
    uint8_t* obj = g_takeOk ? FindTakeable(E, static_cast<uint32_t>(id)) : nullptr;
    const uint32_t hero = Cmd::TeamHero(0);
    uint32_t state = 0;
    const int r = (obj && hero) ? Take(obj, hero, &state) : -2;
    Line("%u TEST take: object id %d (%08X) by hero %08X -> IsTaken %s, state %u", RanTick(), id, static_cast<unsigned>(reinterpret_cast<uintptr_t>(obj)),
         hero, r == 1 ? "1 (taken)" : (r == 0 ? "0" : (r == -1 ? "FAULT" : "not run (no object / hero / function)")), state);
    Logger::Info("Coop: scam - TEST take at level tick %u: object id %d by hero %08X -> %d (state %u).", Cmd::LevelTick() - 1, id, hero, r, state);
}

// 505 "before" (context Tick): the live camera / viewport / zoom aside, the session ones in for o_EngineTick
bool StageTriple(Tick::Info& t) {
    InstallTriple(t.engine);
    if (t.engine && Cmd::LevelActive()) TestTake(t.engine);     // the tick's view is in (session camera on)
    return true;
}

// the phase's end (the context of the phase): orders finished, the session camera takes its targets, the local view
// back with the targets
void LeaveAll(uint8_t* E, const char* where) {
    if (!g_blockIn || !E || E != g_E) return;
    Block b{};
    Triple tr{};
    if (!ReadBlock(E, b)) return;
    if (g_tripleIn) ReadTriple(E, tr);
    else { std::memcpy(tr.viewport, kCanonViewport, 8); std::memcpy(tr.camera, g_scam, 8); tr.zoom = kCanonZoom; }
    // 1. a waiting order is finished in the tick that issued it (the field first: an order its end starts stays)
    for (int k = 0; b.order && k < kMaxChain; ++k) {
        const uint32_t se = b.order;
        const uint32_t type = OrderType(se);
        const uint32_t zero = 0;
        Put(E, E_Order, &zero, 4);
        const bool ok = FinishOrder(se);
        ++g_n.orders;
        if (type == 6) ++g_n.orders6;
        else if (type == 8) ++g_n.orders8;
        else ++g_n.ordersOther;
        if (k) ++g_n.chained;
        if (!ok) ++g_n.finishFaults;
        Line("%u order %08X type %u finished in the tick%s (target %.1f,%.1f zoom target %.2f)", RanTick(), se, type, ok ? "" : " - FAULT", b.target[0],
             b.target[1], b.zoomTarget);
        if (!ok) Note(g_anomalyNotes, 10, "finishing order %08X (type %u) at level tick %u faulted.", se, type, Cmd::LevelTick() - 1);
        ReadBlock(E, b);                           // its end may have started the sequence's next element
        if (g_tripleIn) ReadTriple(E, tr);
    }
    // 2. what the local view gets (the changes since the phase began or the dialog inside it); 1.4.2: the commands'
    // changes are in the base already (CommandEnd) - the local player's own ones come from his wish, unless the tick
    // changed the same thing after them
    Changes ch = Diff(b, tr.camera);
    if (g_wish.follow && !ch.followOn && !ch.followOff) {
        if (g_wish.followFlag == 1 && g_wish.tracked) { ch.followOn = true; ch.tracked = g_wish.tracked; }
        else ch.followOff = true;
    }
    if (g_wish.move && !ch.move) {
        ch.move = true;
        std::memcpy(ch.raw, g_wish.raw, 8);
        ch.speed = g_wish.speed;
        ch.speedMul = g_wish.speedMul;
        ch.speedIdx = g_wish.speedIdx;
    }
    if (g_wish.zoom && !ch.zoom) { ch.zoom = true; ch.zoomTarget = g_wish.zoomTarget; }
    g_wish = Wish{};
    // 3. the session copy takes its targets at once
    Block s = b;
    float scam[2];
    std::memcpy(scam, tr.camera, 8);
    if (b.target[0] != kNone) {
        std::memcpy(scam, b.target, 8);            // the move's end (0x004CEBC6): camera = target, targets none
        s.target[0] = s.target[1] = kNone;
        s.speedMul = 1.0f;                         // (its +0x48D0 = 0 is a redraw: the local view's, R26)
    }
    if (b.zoomTarget != kNone) s.zoomTarget = kNone;
    if (g_tripleIn && (tr.zoom != kCanonZoom || !Same2(tr.viewport, kCanonViewport))) {
        ++g_n.zoomChanged;
        Line("%u the tick changed the session's zoom / viewport to %.2f %.0fx%.0f - canonical again", RanTick(), tr.zoom, tr.viewport[0], tr.viewport[1]);
    }
    const int dead = DeadRule(s);
    if (dead > 0) {
        ++g_n.dead;
        Line("%u dead: the followed element %08X is down - the session's follow off", RanTick(), b.tracked);
    }
    g_sb = s;
    std::memcpy(g_scam, scam, 8);
    if (ch.jump || ch.move || ch.zoom || ch.followOn || ch.followOff || b.order) {
        Line("%u session: camera %.1f,%.1f followed %08X/%u order %08X", RanTick(), scam[0], scam[1], s.tracked, s.follow, s.order);
    }
    // 4. the local view back, then its targets
    WriteBlock(E, g_lb);
    if (g_tripleIn) WriteTriple(E, g_lt);
    g_blockIn = g_tripleIn = false;
    ApplyToLocal(E, ch, where);
}

// 600 kCamAfter "after" (context Tick)
void StageLeave(Tick::Info& t) {
    if (!g_blockIn || !t.engine || t.engine != g_E) return;
    ++g_n.ticks;
    LeaveAll(t.engine, "tick");
}

// a dialog loop inside a phase (coop_cmd's observer; context Live already): its frames run the camera step - the local
// view in (with the targets set so far), the phase's values aside; back after it
void OnDialogLoop(bool entering, Ctx phase) {
    if (entering) {
        if (g_dlgDepth >= static_cast<int>(sizeof(g_dlg) / sizeof(g_dlg[0]))) { ++g_dlgDepth; return; }
        DlgFrame& f = g_dlg[g_dlgDepth++];
        f.blockIn = g_blockIn;
        f.tripleIn = g_tripleIn;
        if (!g_blockIn) return;
        uint8_t* E = Engine();
        if (!E || E != g_E || !ReadBlock(E, f.b) || !ReadTriple(E, f.t)) { f.blockIn = false; return; }
        const float* nowCam = f.tripleIn ? f.t.camera : g_baseCam;
        const Changes ch = Diff(f.b, nowCam);
        Block local = g_lb;
        local.order = 0;
        WriteBlock(E, local);
        WriteTriple(E, f.tripleIn ? g_lt : g_lt350);
        g_blockIn = g_tripleIn = false;
        ++g_n.dialogs;
        if (phase == Ctx::Command) ++g_n.dialogsPhaseCmd;
        Line("%u dialog in (%s phase): the local view in, the session's aside (order %08X)", phase == Ctx::Tick ? RanTick() : PhaseTick(),
             phase == Ctx::Tick ? "tick" : (phase == Ctx::Command ? "command" : "load"), f.b.order);
        ApplyToLocal(E, ch, "dialog");
        // given now - not again at the phase's end
        g_base = f.b;
        std::memcpy(g_baseCam, nowCam, 8);
        return;
    }
    if (g_dlgDepth == 0) return;
    const int i = --g_dlgDepth;
    if (i >= static_cast<int>(sizeof(g_dlg) / sizeof(g_dlg[0]))) return;
    DlgFrame& f = g_dlg[i];
    if (!f.blockIn) return;
    uint8_t* E = Engine();
    if (!E || E != g_E) return;
    ReadBlock(E, g_lb);
    g_lb.order = 0;
    if (f.tripleIn) ReadTriple(E, g_lt);
    else ReadTriple(E, g_lt350);
    WriteBlock(E, f.b);
    WriteTriple(E, f.t);
    g_blockIn = true;
    g_tripleIn = f.tripleIn;
    Line("%u dialog out: the session's values back", phase == Ctx::Tick ? RanTick() : PhaseTick());
}

// the takeable objects of the level -> a file (test aid: where the parchments with IsTaken scripts are). The map point
// is (x, y - z) - what "co wclick" takes
int WriteObjects(uint8_t* E, FILE* f) {
    int n = 0;
    __try {
        for (int off : kElementLists) {
            uint8_t** it  = *reinterpret_cast<uint8_t***>(E + off + 4);
            uint8_t** end = *reinterpret_cast<uint8_t***>(E + off + 8);
            if (!it || end < it || end - it > 4096) continue;
            for (; it < end; ++it) {
                uint8_t* el = *it;
                if (!el || *reinterpret_cast<const uint32_t*>(el) != kVtTakeable) continue;
                const uint8_t* S = *reinterpret_cast<uint8_t* const*>(el + 0x50);
                float pos[3] = {};
                if (S) std::memcpy(pos, S + 4 + 0x0C, 12);
                std::fprintf(f, "list %04X el %08X id=%u type=%X act=%u pos=%.1f,%.1f,%.1f map=%.1f,%.1f script=%u state=%u\n", off,
                             static_cast<unsigned>(reinterpret_cast<uintptr_t>(el)), *reinterpret_cast<const uint32_t*>(el + 0x0C),
                             *reinterpret_cast<const uint32_t*>(el + 4), el[0x12], pos[0], pos[1], pos[2], pos[0], pos[1] - pos[2], el[0x158],
                             *reinterpret_cast<const uint32_t*>(el + 0x164));
                ++n;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// the end of every loop pass (context Live): the live view (what a load in place puts back), a load seen, files
void OnPass(void* pGame) {
    if (g_endReq) {
        EndSession("co stop");
        InterlockedExchange(&g_endReq, 0);
        InterlockedExchange(&g_endDone, 1);
    }
    uint8_t* E = Engine();
    if (g_objsReq) {
        char path[MAX_PATH];
        std::snprintf(path, sizeof(path), "%scoop_scam_objs.txt", g_dir);
        FILE* f = (E && Cmd::LevelActive()) ? std::fopen(path, "w") : nullptr;
        const int n = f ? WriteObjects(E, f) : -2;
        if (f) std::fclose(f);
        std::snprintf(g_objsOut, sizeof(g_objsOut), n >= 0 ? "ok %d takeable object(s) -> %s" : "err no level (%d)", n, path);
        InterlockedExchange(&g_objsReq, 0);
        InterlockedExchange(&g_objsDone, 1);
    }
    if (!Cmd::LevelActive()) {
        // between levels (a new level, or a reload with a new RHGame): nothing of this one is put back there
        g_valid = false;
        g_liveValid = false;
        return;
    }
    if (!g_on || !g_fnOk || !E || g_blockIn) return;
    uint8_t* game = static_cast<uint8_t*>(pGame);
    if (g_valid && E == g_E && game == g_game && Det::Counters().loads != g_loadsSeen) {
        HandleLoad(E, true, "a load seen at the pass end");
        return;
    }
    if (g_beforeLoad) return;                      // WP-13 took the view before its load
    Triple t{};
    if (!ReadTriple(E, t)) return;
    std::memcpy(g_liveCam, t.camera, 8);
    g_liveZoom = t.zoom;
    g_liveE = E;
    g_liveGame = game;
    g_liveValid = true;
}

// ---- verbs (harness thread) -----------------------------------------------------------------------------------------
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

void ApplyTokens(const char* s) {
    char list[128];
    std::snprintf(list, sizeof(list), "%s", s);
    char* save = nullptr;
    for (char* c = strtok_s(list, " ;", &save); c; c = strtok_s(nullptr, " ;", &save)) {
        int id = -1, when = -1;
        if (!std::strcmp(c, "on")) g_on = true;
        else if (!std::strcmp(c, "off")) g_on = false;
        else if (std::sscanf(c, "take=%d@%d", &id, &when) == 2 && id >= 0 && when >= 0) { g_takeTick = when; g_takeId = id; }
        else Logger::Warn("Coop: scam - SHERWOODFIX_COOP_SCAM: '%s' not understood (on | off | take=ID@T).", c);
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
    if (!std::strcmp(verb, "scamhelp")) {
        std::snprintf(out, size, "ok co scam | co scam on|off | co scam objs | co scam take ID [T] (TEST: IsTaken for hero 1 at session tick T, "
                                 "else the next tick) ; SHERWOODFIX_COOP_SCAM=\"on|off take=ID@T\" ; test sessions: coop_<s>_<tag>_cam.txt");
        return true;
    }
    if (std::strcmp(verb, "scam")) return false;
    char key[16] = {};
    if (std::sscanf(args, "%15s", key) < 1) { Describe(out, size); return true; }
    if (!std::strcmp(key, "take")) {
        int id = -1, when = -1;
        const int n = std::sscanf(args, "%*15s %d %d", &id, &when);
        if (n < 1 || id < 0) { std::snprintf(out, size, "err usage: co scam take ID [T]"); return true; }
        g_takeTick = n > 1 ? when : -1;
        g_takeId = id;
        std::snprintf(out, size, "ok object id %d taken by hero 1 at %s", id, n > 1 ? "the armed session tick" : "the next tick");
        return true;
    }
    if (!std::strcmp(key, "on") || !std::strcmp(key, "off")) {
        g_on = key[1] == 'n';
        std::snprintf(out, size, "ok the session camera %s from the next phase", g_on ? "on" : "OFF (the game's camera as before WP-11c)");
        return true;
    }
    if (!std::strcmp(key, "objs")) {
        InterlockedExchange(&g_objsDone, 0);
        InterlockedExchange(&g_objsReq, 1);
        for (int i = 0; i < 300 && !g_objsDone; ++i) Sleep(10);
        if (!g_objsDone) { InterlockedExchange(&g_objsReq, 0); std::snprintf(out, size, "err no loop pass in 3 s"); return true; }
        std::snprintf(out, size, "%s", g_objsOut);
        return true;
    }
    std::snprintf(out, size, "err usage: co scamhelp");
    return true;
}
} // namespace

// ---- public -----------------------------------------------------------------------------------------------------------
void BeforeLoad() {
    if (!OnMainThread() || !g_installed) return;
    uint8_t* E = Engine();
    Triple t{};
    if (!E || g_blockIn || !ReadTriple(E, t)) return;
    std::memcpy(g_liveCam, t.camera, 8);
    g_liveZoom = t.zoom;
    g_liveE = E;
    g_liveGame = *reinterpret_cast<uint8_t* const volatile*>(0x006C0B3C);
    g_liveValid = true;
    g_beforeLoad = true;
}

void AfterLoad(bool inPlace, const char* why) {
    if (!OnMainThread() || !g_installed || !g_on || !g_fnOk) return;
    uint8_t* E = Engine();
    if (!E || g_blockIn) return;
    if (!inPlace) g_liveValid = false;
    HandleLoad(E, inPlace, why ? why : "AfterLoad");
}

bool SessionOn() { return g_installed && g_on && g_fnOk; }

void CommandBegin(uint8_t* engine) {
    g_cmdPreOk = g_blockIn && engine && engine == g_E && OnMainThread() && ReadBlock(engine, g_cmdPre);
}

void CommandEnd(uint8_t* engine, bool own) {
    if (!g_cmdPreOk) return;
    g_cmdPreOk = false;
    Block post{};
    if (!g_blockIn || !engine || engine != g_E || !ReadBlock(engine, post)) return;
    const Block& pre = g_cmdPre;
    // the follow: in the base now - Diff no longer sees it; the sender's view gets it from his wish
    if (post.follow != pre.follow || post.tracked != pre.tracked) {
        g_base.follow = post.follow;
        g_base.tracked = post.tracked;
        if (own) { g_wish.follow = true; g_wish.followFlag = post.follow; g_wish.tracked = post.tracked; ++g_ownWishes; }
        else ++g_remoteFollow;
        Line("%u command: follow %08X/%u -> %08X/%u (%s)", PhaseTick(), pre.tracked, pre.follow, post.tracked, post.follow,
             own ? "this player's - his view follows" : "another player's - not this view");
    }
    // a move target (order 6's +0x4748 / +0x4750)
    if (post.target[0] != kNone && (!Same2(post.raw, pre.raw) || !Same2(post.target, pre.target))) {
        g_moveSent = true;
        std::memcpy(g_moveSentRaw, post.raw, 8);
        if (own) {
            g_wish.move = true;
            std::memcpy(g_wish.raw, post.raw, 8);
            g_wish.speed = post.speed;
            g_wish.speedMul = post.speedMul;
            g_wish.speedIdx = post.speedIdx;
            ++g_ownWishes;
        } else ++g_remoteMove;
        Line("%u command: move target %.1f,%.1f (%s)", PhaseTick(), post.raw[0], post.raw[1], own ? "this player's" : "another player's - not this view");
    }
    // a zoom target
    if (post.zoomTarget != kNone && post.zoomTarget != pre.zoomTarget) {
        g_zoomSent = true;
        g_zoomSentValue = post.zoomTarget;
        if (own) { g_wish.zoom = true; g_wish.zoomTarget = post.zoomTarget; ++g_ownWishes; }
        else ++g_remoteZoom;
        Line("%u command: zoom target %.2f (%s)", PhaseTick(), post.zoomTarget, own ? "this player's" : "another player's - not this view");
    }
}

// WP-13: a simulation phase outside the tick (PostInitialize) - the same as the tick's stages 350 + 505 and 600
void PhaseEnter(Ctx phase) {
    if (!OnMainThread() || !g_installed || !g_on || !g_fnOk || !Cmd::LevelActive()) return;
    uint8_t* E = Engine();
    if (!E || g_blockIn) return;
    EnterBlock(E, *reinterpret_cast<uint8_t* const volatile*>(0x006C0B3C));
    InstallTriple(E);
    Line("%u phase %s: the session camera in", PhaseTick(), phase == Ctx::PostInit ? "PostInitialize" : (phase == Ctx::Load ? "load" : "other"));
}

void PhaseLeave(Ctx phase) {
    if (!OnMainThread() || !g_installed || !g_blockIn) return;
    LeaveAll(Engine(), phase == Ctx::PostInit ? "PostInitialize" : (phase == Ctx::Load ? "load" : "phase"));
}

bool Session(SessionView& out) {
    out = SessionView{};
    if (!g_installed || !g_valid) return false;
    out.valid = true;
    out.tracked = g_sb.tracked;
    out.follow = g_sb.follow;
    out.order = g_sb.order;
    std::memcpy(out.camera, g_scam, 8);
    std::memcpy(out.target, g_sb.target, 8);
    std::memcpy(out.raw, g_sb.raw, 8);
    out.zoomTarget = g_sb.zoomTarget;
    out.viewport[0] = kCanonViewport[0];
    out.viewport[1] = kCanonViewport[1];
    out.zoom = kCanonZoom;
    out.inEngine = g_blockIn;
    return true;
}

void Describe(char* out, size_t size) {
    uint8_t* E = Engine();
    Triple t{};
    Block b{};
    const bool have = E && ReadTriple(E, t) && ReadBlock(E, b);
    // the local zoom animation's state (what 0x004C7C90 and the zoom functions ask)
    uint8_t anim[4] = {}, flags[4] = {};
    uint32_t refresh = 0;
    uint16_t step = 0;
    if (have) {
        ReadMem(reinterpret_cast<uintptr_t>(E) + 0x4768, anim, 1);
        ReadMem(reinterpret_cast<uintptr_t>(E) + 0x4790, flags, 4);
        ReadMem(reinterpret_cast<uintptr_t>(E) + 0x48C0, &refresh, 4);
        ReadMem(reinterpret_cast<uintptr_t>(E) + 0x4898, &step, 2);
    }
    const char* sess[] = { "off", "armed", "on" };
    std::snprintf(out, size,
                  "ok scam=%s calls=%s valid=%d session: camera %.1f,%.1f followed %08X/%u order %08X | engine now (%s): camera %.1f,%.1f zoom %.3f "
                  "viewport %.0fx%.0f followed %08X/%u order %08X target %.1f,%.1f zoom target %.2f anim=%u flags=%u%u%u%u refresh=%u step=%u | "
                  "phases=%u ticks=%u orders=%u (6:%u 8:%u other:%u "
                  "chained %u faults %u) moves=%u jumps=%u zooms=%u follow=%u/%u dead=%u dialogs=%u loads=%u restored=%u localOrder=%u levels=%u | "
                  "session %s '%s' %s | commands: own wishes %u, another player's follow %u move %u zoom %u (not this view)",
                  g_on ? "on" : "OFF", g_fnOk ? "ok" : "NOT-RECOGNISED", g_valid ? 1 : 0, g_scam[0], g_scam[1], g_sb.tracked, g_sb.follow, g_sb.order,
                  g_blockIn ? "session values in" : "local", have ? t.camera[0] : 0.0f, have ? t.camera[1] : 0.0f, have ? t.zoom : 0.0f,
                  have ? t.viewport[0] : 0.0f, have ? t.viewport[1] : 0.0f, b.tracked, b.follow, b.order, b.target[0], b.target[1], b.zoomTarget,
                  anim[0], flags[0], flags[1], flags[2], flags[3], refresh, step, g_n.phases, g_n.ticks, g_n.orders, g_n.orders6, g_n.orders8, g_n.ordersOther, g_n.chained, g_n.finishFaults, g_n.moves, g_n.jumps,
                  g_n.zooms, g_n.followOn, g_n.followOff, g_n.dead, g_n.dialogs, g_n.loads, g_n.restored, g_n.localOrder, g_n.levels,
                  sess[g_sess >= 0 && g_sess <= 2 ? g_sess : 0], g_name[0] ? g_name : "-", g_tag[0] ? g_tag : "-", g_ownWishes, g_remoteFollow,
                  g_remoteMove, g_remoteZoom);
}

bool Install() {
    if (g_installed) return true;
    // 0x005758D0 is hooked by widescreen_patch.cpp (Hook_ClampCameraAndZoom, MinHook: E9 at the start) - calling it
    // through the hook is what the game's own calls do; 0x004D90B0 nobody hooks
    const uint8_t* clip = reinterpret_cast<const uint8_t*>(kAddrClip);
    const bool clipOrig = std::memcmp(clip, kPrologClip, sizeof(kPrologClip)) == 0;
    const bool clipHooked = clip[0] == 0xE9;
    g_fnOk = std::memcmp(reinterpret_cast<const void*>(kAddrFollow), kPrologFollow, sizeof(kPrologFollow)) == 0 && (clipOrig || clipHooked);
    g_takeOk = std::memcmp(reinterpret_cast<const void*>(kAddrTake), kPrologTake, sizeof(kPrologTake)) == 0;
    if (!g_fnOk) Logger::Error("Coop: scam - 0x004D90B0 / 0x005758D0 do not start with the expected bytes - NO session camera (the game's camera).");
    else Logger::Info("Coop: scam - 0x005758D0 %s.", clipOrig ? "as in the file" : "hooked by another module (jmp) - called through its hook as the game does");
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::TestDir());     // WP-LAN-2: test outputs (tools\ only in test mode)
    char env[128] = {};
    if (TestHarness::Enabled()) {
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_SCAM", env, sizeof(env));
        if (n > 0 && n < sizeof(env)) ApplyTokens(env);
        else env[0] = 0;
    }
    Tick::AddStage(Tick::kSessionCam, "cam: the session camera block in (the local one aside)", &StageEnter, nullptr);
    Tick::AddStage(kStageTriple, "cam: the session camera / viewport / zoom in for the tick", &StageTriple, nullptr);
    Tick::AddStage(Tick::kCamAfter, "cam: orders finished in the tick, the targets to the local view", nullptr, &StageLeave);
    Cmd::AddDialogObserver(&OnDialogLoop);
    Tick::AddPass(kPassPriority, "cam: the live view, loads, the session's file", &OnPass);
    AddCommands("coop_cam", &Verbs);
    g_installed = true;
    Logger::Info("Coop: scam - installed: the session camera block %s (canonical view %.0fx%.0f zoom %.2f; calls 0x004D90B0 / 0x005758D0 %s)%s%s.",
                 g_on ? "on" : "OFF", kCanonViewport[0], kCanonViewport[1], kCanonZoom, g_fnOk ? "recognised" : "NOT recognised",
                 env[0] ? "; SHERWOODFIX_COOP_SCAM=" : "", env);
    return g_fnOk;
}

} // namespace Coop::Cam
#endif
