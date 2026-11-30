#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The command phase's view of the world (docs\COOP_PLAN.md §3.2, §3.3, §4.1 items 9, 11, 13, §4.4; WP-11b; notes
// docs\coop\WP-11b.md).
//
// A command (coop_cmd) brings its own view block - camera, zoom, viewport, E+0x6C, the world point under the pointer
// (WP-10a) - and is executed in the tick on every machine; what the receiver's LAST FRAME left in the engine must
// not change its outcome. This module puts the world into the state the frame would leave on every machine:
//   * the DRAW LIST E+0x48F8 (begin +0x48FC, end +0x4900) is built again at the start of the command phase (stage
//     300 kDrawList) with the game's own 0x004D1D00 (thiscall(E), ret; it sorts the master list E+0x49D8 by the depth
//     [S+0x1C4] and the id, then merges the effects E+0x4998) - from the true positions: the click's hit test
//     0x004CCAD0 / "element at the point" 0x004C7D80 walk this list (WP-30a §4, WP-11a §5.2). The game builds it only
//     while drawing; a machine whose last frame came before the last change of the world (a load, PostInitialize, a
//     tick without a frame) would have another list, with freed elements in it. Again after a dialog loop inside a
//     phase (its frames rebuilt it from the state in the middle of the phase - now from the same state everywhere);
//   * MOTIONSMOOTH's overrides (the mod's in-between positions, src\motion_smooth.cpp: the world position and the
//     draw anchor S+0x1C / +0x20 the hit test reads) are put back before that, if a frame was cut short and left them
//     (the guard: MotionSmooth::CoopRestorePending, a WP-INT function of the co-op build);
//   * the VOLATILE FIELDS of the elements (the move flags +0x70 / +0x71, the hover marks +0x92 / +0xA0 / +0xA4) are
//     coop_det's part (stage 400 before coop_cmd; the snapshot at 700): the hover the command phase sees is the
//     simulation's, not what the receiver's pointer hovered in its last frame. The target under the pointer itself is
//     computed in the command from the command's world point (coop_cmd's ScreenToWorld answer) on this list.
//
// Test (laboratory; "co view ..." and in test mode SHERWOODFIX_COOP_VIEW="tokens" at the process's start):
//   co view                      the state and the counters
//   co view fix on|off           all three (draw list, MotionSmooth guard, volatile fields) - off = WP-10a/11a as was
//   co view drawlist|guard|volatile on|off
//   co view fault none|drawlist|flags|cutframe[,..]   receiver-only faults at the start of every command phase, BEFORE
//                                the fixes - what a missing or broken frame would leave: drawlist = the draw list empty
//                                (no frame since the elements came), flags = the party's move flags zeroed (a drawing
//                                that zeroed them), cutframe = MotionSmooth's overrides applied (alpha 0.5) and left
//                                (a frame cut short without its restore)
//   co view poke T|off           after the session's tick T hero 1 of the party gets a pending move (+0x70 = 1, +0x74 =
//                                his position + 12 px on x) - what the game's own setters do (0x00496DCA) - applied by
//                                his Live in the next tick (0x00464230)
//   co viewhelp
//   tokens of SHERWOODFIX_COOP_VIEW: fix=on|off drawlist=on|off guard=on|off volatile=on|off fault=a,b poke=T
// Test sessions: the module sees "co rec NAME" / "co play NAME [TAG]" / "co stop" of coop_test (asked before it,
// answers nothing) and writes <game>\tools\out\harness\coop_<s>_<tag>_view.txt (the counters, and a line per tick in
// which a list differed, an override was put back, a move flag was put back or zeroed, a fault or the poke acted).
//
// No hook. Tick stages: 300 kDrawList "before" (guard, draw list; faults first), 450 "before" (the command phase's
// log line: what coop_det put back), 690 "after" (the poke, before coop_det's snapshot at 700). Dialog observer
// (coop_cmd): the draw list rebuilt after a dialog loop inside a phase. Loop pass 610: the session's file.
namespace Coop::View {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Trap::Install, BEFORE Cmd::Install

    // The draw list built again now (game thread, a level running): false when it could not be (no engine, the
    // function's bytes not the expected ones). WP-13: after a load / PostInitialize.
    bool RebuildDrawList(const char* why);
    void Describe(char* out, size_t size);   // "co view"
}
#endif
