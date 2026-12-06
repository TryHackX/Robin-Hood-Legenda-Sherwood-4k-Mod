#pragma once
#include <cstdint>

// The stale world picture guard (docs\coop\R26.md; the bug class of view_zoom.cpp's anchor, user report 2026-11-14).
//
// RHEngine::Update 0x004C8380 draws the world by its camera state E+0x48C0 (jump table 0x004C94A8 by state - 1):
// 1 = rest (0x004C929B: the world surface [E+0x48CC] blitted AS IT IS, then the camera noted as the last render's -
// E+0x4740 = E+0x4738, E+0x4760 = E+0x475C - and the figures drawn at the camera), 2 = scroll (the surface moved by
// camera - E+0x4740, the uncovered strips drawn), 3 / 4 = zoom animation, 5 = full redraw (0x004C867C; also taken when
// E+0x48D0 "world surface valid" is 0). Every camera move of the game raises the state or clears E+0x48D0 (a jump
// 0x004CA7C6, a centring 0x004C7FBE, a script's #19 / #20, a load). A camera moved WITHOUT that is shown by the rest
// state over the old camera's picture: the background stays where it was, the figures are drawn at the new camera -
// and every later scroll moves that stale picture on (every sprite off the map by one common vector, until a full
// redraw: Alt+Tab, an engine zoom switch).
//
// The guard: the jump table's entry of state 1 leads through a check - camera == the last render's camera and zoom ==
// the last render's zoom (the engine's own invariant at rest). When not, the case is counted and logged (the last
// SetCameraPosition 0x004DB7F0 caller and its co-op context) and the full redraw is drawn instead - the code the engine
// itself runs for E+0x48D0 = 0, with the state 5 it would have. Nothing else of the frame changes.
// Test mode (SHERWOODFIX_TEST=1) only: SHERWOODFIX_WORLDGUARD=log (detect, log, draw as the game would) | off (not installed).
namespace WorldGuard {
    void Install();                                 // DllMain (any configuration), after the WidescreenPatch hooks
    // widescreen_patch.cpp's SetCameraPosition hook, game thread: who moved the camera last (for the guard's log)
    void NoteSetCamera(const void* returnAddress, const uint8_t* engine);
    uint32_t Hits();                                // frames the guard found stale (since the start)
}
