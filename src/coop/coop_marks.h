#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// WP-50a (docs\coop\WP-50a.md): who holds which hero - LOCAL drawing only. Nothing is written into the game: the heroes'
// points, the camera, the HUD strip's panels and the lock table (View::HolderOf) are only read; the pictures go into the
// presenter's texture through the facade's DrawOverlay (coop_lan calls Draw before its status line).
//   * WORLD: above every held hero a diamond (like the plumbob of "The Sims") in the holder's colour - player slot 0 (the
//     host) amber, 1 sky blue, 2 pink, 3 lime. Another player's hero: the full diamond with a dark edge and - [Coop]
//     MarkerName=1 (default) - his name on a small plate beside it. This machine's own hero: a smaller diamond with a white
//     edge, no name. The hero's level point (his feet) -> the frame through the engine's render camera (E+0x4740, zoom
//     E+0x4760; 70 level pixels above the feet) -> the output through the smooth zoom's magnification ("lupa",
//     ViewZoom::SeenWorld); the same size on the screen at every zoom; none while the engine's own zoom animation runs.
//   * HUD STRIP ([pGame+0x196C], the shown panels; panel -> hero [panel+0xE1C], rectangle [panel+0x70] - through
//     UiScale::WindowAnchor at the interface scale): a frame in the holder's colour with a small diamond on its top
//     edge. Another player's panel is also dimmed (every other pixel dark) with his name on a plate: the game draws the
//     union of all selections as "selected" (the panels' state is shared, WP-31b §9 item 1 - it must stay as it is), so
//     on this screen only this player's own panels stay bright.
//   * HINT: a refused selection of this player (a portrait click: the live test 0x005D8290 of a collapsed panel, or the
//     command of an expanded panel's face / a key - coop_lock) - for 2 s the hero's panel blinks in the holder's
//     colour and "TRZYMA: <name>" stands above it (and beside his diamond in the world).
// [Coop] Markers=0 switches all of it off, MarkerName=0 leaves the names out of the world markers - this machine's
// settings, never sent. Drawn only in a running epoch (Session::InEpoch), in a level, without a game dialog.
// Verb: co marks [on|off|names on|off] - the state and what the last frame drew (heroes, panels, hints).
namespace Coop::Marks {
    bool Install();                                                     // from Lan::Install (the overlay's owner)
    void Draw(uint8_t* dst, long pitch, bool dst8888, int w, int h);    // presenter, main thread: write only
    void NoteRefused(uintptr_t hero, int holder);                       // coop_lock (game thread): this player's refusal
}
#endif
