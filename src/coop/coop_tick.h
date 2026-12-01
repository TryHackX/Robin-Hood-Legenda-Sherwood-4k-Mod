#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The tick pipeline and the pulse of the game's thread (docs\COOP_PLAN.md §3.3, §3.4, §3.8; WP-00).
//
// Two hooks, both installed only with co-op on (Coop::Enabled()), both owned by coop_tick.cpp:
//   * RHEngine::Tick 0x004C6EF0 - int __thiscall(RHEngine*), ret; one call (0x0050FEE6 in RHGame::Run, which writes
//     the result to [pGame+0x3550] and calls it once per loop pass, never to catch up). Prologue from the file:
//     6A FF 68 10 C4 65 00 64 A1 00 00 00 00. Every module that works at the tick registers a STAGE here;
//   * PumpMessages 0x005E1380 - void __cdecl(), ret: one PeekMessage / Dispatch, called by the mission loop
//     (0x00510135), dialog loops (0x0053C586), menus and loading (0x004012F1, 0x00523521, 0x005E2AE8). Prologue:
//     83 EC 1C 56 8B 35 D0 11 6C 00 8B 86 00 01 00 00. The PULSE: work that must go on in menus and dialogs too
//     (network queues, session, modal state, overlay).
// Modules register stages, pulse and pass functions from their Install(); the priorities are fixed in this file
// (the modules do not change it). The tables are fixed arrays: nothing is made before DllMain.
namespace Coop::Tick {
    // Stages of one tick attempt (§3.3), in this order. A stage has a `before` part (before o_EngineTick) and an
    // `after` part (after it, only when the engine ticked); either may be null.
    enum Priority : int {
        // ---- before o_EngineTick, context Live. Only these may hold the tick (before returns false).
        kCloseFrame  = 100,   // session: the first attempt of T closes the frame T+D (Lockstep::Attempt), INPUT out (WP-21a)
        kGate        = 200,   // session: frames of T from every player? else the tick is skipped (WP-21a); test: co stall
        kLoadGate    = 250,   // sync: PostInitialize before tick 0, co load ... hold until co go; H0 (WP-13)
        kLanStart    = 255,   // lan: [Coop] AutoSession - the host's network starts before the first epoch (WP-LAN-1)
        kEpochStart  = 260,   // session: no epoch and the load gate let the attempt through - an epoch begins (WP-21a)
        kGateLast    = 299,   // barrier: the hash before the next phase (test, WP-12)
        // ---- before o_EngineTick: the command phase, players in rotated order (context Command, set by coop_cmd)
        kDrawList    = 300,   // view: the draw list built again from the true positions, 0x004D1D00 (WP-11b)
        kSessionCam  = 350,   // cam: the session camera block in (WP-11c)
        kTraps       = 390,   // trap: debug registers set, window C (test, WP-11a)
        kContested   = 395,   // contest: S+0x193, the PC / NPC rectangles, the titbits sorted (WP-12b)
        kCommands    = 400,   // cmd: the players' commands executed (WP-10a; lock filters WP-32); before it det, hash, sync
        kTestSession = 410,   // hash: a test session armed by co rec / co play starts (WP-10b)
        kPhaseLine   = 450,   // view: the phase line of the session file (test, WP-11b)
        // ---- from here on context Tick (set by the pipeline before the first stage of this band)
        kTickEnter   = 500,   // det / view: TICK VIEW in, volatile fields canonical, the shared rand(), x87 word (WP-10b, 11b)
        kSessionView = 505,   // cam: the session camera / viewport / zoom into E (WP-11c)
        kTrapsTick   = 599,   // trap: window E (test, WP-11a)
        // ---- o_EngineTick (context Tick); then the `after` parts, still context Tick, then Live again
        kTrapsAfter  = 1,     // trap: window A (test, WP-11a) - the first "after" part
        kCamAfter    = 600,   // cam: camera orders finished, the session block's targets to the local view (WP-11c)
        kLocksAfter  = 650,   // lock: the lock table reconciled with the selection (WP-32)
        kPoke        = 690,   // view: poke (test, WP-11b)
        kTickLeave   = 700,   // det / view: snapshot of volatile fields, TICK VIEW out (WP-10b, 11b)
        kHash        = 800,   // hash: the hash of tick T (WP-10b)
        kBarrier     = 850,   // barrier (WP-12)
        kDeepLine    = 860,   // hash: the full hash's line of the session file (test, WP-12)
        kFlowAfter   = 900,   // session: Complete(hash), notices, the pacer's hint (WP-21a); flow (WP-41)
        kLiveBack    = 990,   // cmd: the live translator back in [0x006C0C4C] / E+0x68 (WP-10a)
        kX87Back     = 995,   // det: the live x87 word back (WP-10b)
        kTrapsOff    = 999,   // trap: debug registers cleared (test, WP-11a)
    };
    // The loop passes (AddPass) as registered: 500 test (co wclick / co hero / co wander), 600 trap, 610 view, 620 cam,
    // 630 hash (co deephash), 640 barrier, 650 contest, 660 sync (co load in a level), 680 session (catch-up ticks
    // without a frame, WP-21a). The modules keep their numbers; the names above document them (WP-INT, WP-21a).

    struct Info {
        uint8_t* engine;      // RHEngine* (this of the call)
        uint8_t* game;        // RHGame* ([0x006C0B3C])
        uint32_t attempt;     // tick attempts seen by the pipeline (this one included)
        uint32_t ran;         // engine ticks run through it before this one
        int      result;      // the `after` parts: what o_EngineTick returned
        bool     catchUp;     // a `before` part may set it: the pacer runs the next pass without waiting
    };
    using BeforeFn = bool (*)(Info& tick);   // false = skip this tick (priorities <= kGateLast only)
    using AfterFn  = void (*)(Info& tick);
    bool AddStage(int priority, const char* name, BeforeFn before, AfterFn after);

    // The pulse: every call of PumpMessages on the game's thread (not re-entered), before the game's own pump.
    enum PulsePriority : int {
        kPulseNet     = 100,  // network queues: Net::Poll (WP-21b)
        kPulseSession = 200,  // session states, epochs, frames passed on (WP-21a/b)
        kPulseSync    = 300,  // SYNC: file transfer, load without the menu (WP-13, WP-22)
        kPulseModal   = 400,  // background without the focus, modal windows, statuses (WP-40)
        kPulseLan     = 450,  // [Coop] AutoSession: the host opens, the client joins and retries; the status line (WP-LAN-1)
        kPulseUi      = 500,  // overlay, panel page (WP-50)
    };
    using PulseFn = void (*)();
    bool AddPulse(int priority, const char* name, PulseFn fn);
    // WP-40: fn(arg) from a pulse function with the guard against re-entry lifted - coop_modal ticks the level from its pulse
    // (the Esc menu), and a window that tick opens must get its pulses as under RHGame::Run (net, session, sync, the line)
    void RunNested(void (*fn)(void*), void* arg);

    // The end of every pass of RHGame::Run (Coop::OnLoopPass from timing.cpp, the paused passes too), before the
    // pacer asks for its hint.
    using PassFn = void (*)(void* pGame);
    bool AddPass(int priority, const char* name, PassFn fn);

    // ---- coop.cpp only
    bool Install();                        // the two hooks + the test stages; false = co-op cannot run
    void OnLoopPass(void* pGame);
    Pace Hint();
    bool SkippedLastPass();
    void Describe(char* out, size_t size); // "attempts=.. ran=.. skipped=.. pulses=.. passes=.. stages=.. hint=.."
    bool Command(const char* verb, const char* args, char* out, size_t size);   // co stall MS, co catchup N
}
#endif
