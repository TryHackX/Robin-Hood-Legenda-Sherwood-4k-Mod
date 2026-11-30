#pragma once

// Smooth movement of characters, animals, carts and projectiles between the 25 Hz game ticks.
//
// The game moves every object once per tick. The mod already draws several frames per tick
// (see timing.cpp); before each of them the objects that moved are placed between where they
// were at the previous tick and where they are now, the frame is drawn, and the real positions
// are put back. Game logic never sees the interpolated values. The price is that moving
// objects are shown up to one tick (40 ms) behind their logical position.
//
// Layout and functions used are documented in docs\OBJECT_RENDER.md.
namespace MotionSmooth {
    bool Initialize();

    // Tick's own frame, right after the game logic: remember previous and current positions.
    void CaptureTick();

    // Before a frame: alpha 0 = positions of the previous tick, 1 = current positions.
    void Apply(float alpha);

    // After the frame: restore exactly what Apply changed.
    void Restore();

    bool IsEnabled();

#if SHERWOODFIX_COOP
    // The co-op build only (WP-INT for coop_view, WP-11b; docs\coop\WP-11b.md), called by the co-op code only, so
    // only with co-op on: the sprites a frame overrode and did not put back yet (a frame cut short) - their count,
    // and putting them back now. The co-op command phase calls the second before it reads any position (the hit
    // tests read the sprites' draw anchors S+0x1C / +0x20, which Apply's PI::Update rewrites).
    int  CoopPending();
    int  CoopRestorePending();
#endif
}
