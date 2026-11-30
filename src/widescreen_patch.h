#pragma once

namespace WidescreenPatch {
    void Initialize();
    void Shutdown();

    // Main thread, once per game tick with the RHEngine pointer: "HD view" (see the .cpp).
    void OnGameTick(unsigned char* engine);

    // Full-height view: the bottom rows the hedge covers, in frame pixels (80 x interface scale; 0 off) -
    // the camera may bring the level's bottom edge above them.
    float CameraStrip();

    // the game's text routine (0x005E23D0) is hooked here (the resolution labels; KeyDialog's row labels go through it)
    bool TextHookInstalled();

#if SHERWOODFIX_COOP
    // Co-op (docs\coop\WP-INT-1.md §3; the build ON only): while a simulation phase runs (Coop::Context() != Live) the
    // camera limits use the canonical band of the game, 80 px - the session camera is clamped alike on every machine,
    // whatever its UIScale and FullHeightView. Called by Coop::ContextScope at every change of the context.
    void SetCoopSimBand(bool sim);
#endif
}
