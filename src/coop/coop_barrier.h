#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The WRITE BARRIER (docs\COOP_PLAN.md §4.3, A1.3; WP-12; notes docs\coop\WP-12.md).
//
// The simulation may change only in the phases: the command phase (stage 400) and the tick (o_EngineTick and its
// "after" parts - stage 600 of coop_cam finishes camera orders and runs further elements of their sequences, so it IS
// the tick). Between the end of tick T and the command phase of T+1 the game draws frames, reads the input, runs the
// HUD, dialog loops of the live context (the pause menu), the mod's panel - none of that may change the simulation.
// The barrier hashes the world at the end of tick T (stage 850 kBarrier "after") and again before the command phase of
// T+1 (stage 299 "before" - after the gate, before the draw list, the session camera and the commands); the two must be
// equal. A difference is a VIOLATION: something wrote into the simulation outside the phases - e.g. the HUD calling the
// simulation straight, bypassing the translator (docs\COOP_PLAN.md §2.16).
//   light  the light state hash (Coop::Hash::LightNow: the elements' plain fields, positions, animations, the shared
//          generator, the counters) - cheap
//   deep   the full hash too (Coop::Hash::Deep: RHEngine::Serialize with the mask - the AI, the scripts, the
//          sequences, the paths ...): a VIOLATION is a change of the light hash or of the full hash's CORE; a change of
//          the CONTESTED state alone (the sprites' display fields and RHTitbits - the drawing writes them every frame and
//          the tick reads them, docs\coop\WP-12.md §4) is counted ("C" lines, the first 3). A violation names the PARTS
//          that differ (elements by id, sprites by their element's id, sub-serializers, fields of the engine by site)
//   passes the light hash also at the end of every loop pass in between: the pass in which it changed
// Not compared (counted as skipped): the first command phase of a level, after a load (coop_det's counter), after a
// tick attempt whose command phase ran without its tick.
//
// The HUD control test (A1.3): "co barrier hud show N" makes the portrait button panel+0x5FC of hero N visible the way
// the game does it (0x005D8E7D..0x005D8EB2: the button's vtbl[0x54](1) + the panel's vtbl[0x3C], the button +0x6C8
// hidden) and answers its rectangle; a click on it runs the HUD's own path 0x005D8340..0x005D835A: 0x004A05A0(hero),
// 0x005D7530(panel) - a change of the hero outside the phases. "co barrier hud press N" runs that path's two calls
// itself (the same code, without the mouse). "co barrier hud rect N" only answers the rectangle.
//
// Verbs: co barrier [off|light|deep] [passes|nopasses] | co barrier hud rect|show|press N | co barrier census [auto]
// (the full hash's every raw block at the next end / check - or, with auto, kept for the first 4 violations -
// coop_barrier_census_end[_vio<k>].txt / _pre[_vio<k>].txt; slow: ~150 ms a census) | co barrierhelp.
// Test mode: SHERWOODFIX_COOP_BARRIER="light|deep [passes]" at the process's start.
// Test sessions (co rec / co play, as coop_hash runs them): <game>\tools\out\harness\coop_<s>_<tag>_barrier.txt - a line
// per violation, per HUD action, the counters at the end.
// No hook. Tick stages: 299 "before", 850 kBarrier "after". Loop pass 640 (per-pass hash, HUD requests, the file).
// Dialog observer (coop_cmd): dialog loops counted per gap.
namespace Coop::Barrier {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Cam::Install, BEFORE Cmd::Install
    void Describe(char* out, size_t size);   // "co barrier"
}
#endif
