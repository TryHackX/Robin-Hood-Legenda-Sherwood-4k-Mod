#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The session camera (docs\COOP_PLAN.md §2.12, §4.2, §5.4; WP-11c; notes docs\coop\WP-11c.md).
//
// The game's camera is local (every player has his own), but the simulation reads and writes camera fields: the camera
// orders of a script's sequence (executor 0x004CA410: type 6 move to a point and type 8 zoom to a value WAIT in
// [E+0x45AC] until the camera step 0x004CDFC0 - called from the DRAWING, RHEngine::Update - reaches the target and calls
// order->vtbl[3](0, 1); type 7 jump, 13 follow an element, 14 stop following), the natives #18-#21 (targets written
// straight), the follow function 0x004D90B0 (view rectangle from the camera, viewport and zoom; centring 0x004C8120),
// the target clip 0x005758D0 (viewport, zoom, map; zoom 1.0 in the extreme case), the type-8 markers 0x005C7AC0 (read
// [E+0xD8] / [E+0x4719]) and the centring at the end of a mission. A script so waited as many FRAMES as the local camera
// needed, and the tick saw what the local drawing left - different on every machine.
//
// So the session has its own virtual camera, the SESSION CAMERA BLOCK - values only the simulation changes, the same on
// every machine:
//   +0xD8 followed element, +0x4719 follow flag, +0x45AC waiting order, the targets +0x4748 (clipped) / +0x4750 (raw) /
//   +0x4758 (speed) / +0x4764 (zoom target) / +0x45B0 / +0x45B4, and what the follow function and the orders write
//   beside them (+0x476C, +0x477C); with it the session camera's position and a fixed viewport and zoom
//   (canonical: 1280 x 720 at zoom 1.0 - the world view of both laboratory configurations).
//   * stage 350 kSessionCam "before" (the command phase follows): the local block aside, the session block in; the
//     camera / viewport / zoom stay the live ones for the commands (coop_cmd puts each command's own view in, §3.3);
//   * stage 505 "before" (context Tick): the live camera / viewport / zoom aside, the session ones in for o_EngineTick;
//   * stage 600 kCamAfter "after": a waiting order is FINISHED in the tick that issued it (vtbl[3](0, 1), the field
//     zeroed first - the scripted camera "jumps", §12 default 5), the session camera takes its targets at once (the
//     move's target becomes its position, the zoom target is dropped - its zoom stays canonical; zoom never stops the
//     world, §12 default 6), the camera step's rule "the followed NPC / soldier is dead -> follow off" is applied once
//     per tick (what the frame between two ticks does in the game); then the local view goes back into E and gets only
//     the TARGETS, recomputed for the local viewport and zoom by the game's own functions (context Live): the point to
//     show (move: raw target -> 0x005758D0 -> the local camera step drives there; jump: the session view's centre ->
//     0x005758D0 -> the local camera), the zoom target (the local step zooms, its zoom events are local), follow on
//     (0x004D90B0 on the local view) or off. Whatever the local camera step finishes or zeroes now touches only the
//     local copy (its +0x45AC is always 0);
//   * a dialog loop opened inside a phase (coop_cmd's observer; its frames run the camera step): the session values set
//     aside and the local view in, with the targets set so far (the dialog's background shows what the script wanted),
//     back after it;
//   * a level's first phase: the session copy taken from the engine (the file's values); a LOAD seen since the last
//     phase or pass (coop_det's load counter, the same level and RHGame): the session copy from the file again, the
//     local camera put back where the player had it before the load (§3.5 item 7). Its zoom is NOT asked back: a zoom
//     target set right after the load left the engine at zoom 1.0 with the zoom step index +0x4898 at 2 and the wheel
//     dead (measured) - the local zoom after a load is WP-22's. WP-13 / WP-22 call AfterLoad() at the exact moment
//     instead (and for a reload with a new RHGame).
// Not in the block (local, the drawing's): the zoom animation (+0x4768, +0x4790 / 1 - coop_det zeroes those for the
// tick, +0x48C0), the scroll state (+0x4774, +0x48B8), the camera copy +0x4740, and (R26, docs\coop\R26.md) +0x48D0
// "the world surface is valid": only the drawing reads it (0x004C8482), every 0 written in a phase is the local view's
// full redraw - in the block (until R26) the centring of a player's own command (0x004C7F60 writes 0 and moves the
// camera, the move stays his) left the old picture under the new camera.
//
// Test (laboratory; "co scam ..." and in test mode SHERWOODFIX_COOP_SCAM="tokens" at the process's start):
//   co scam                      the state: session and local camera, counters
//   co scam on|off               the session camera on (default) / off = the game's camera as before WP-11c (the
//                                targeted test: orders wait for the local camera step)
//   co scam objs                 the takeable objects (vtable 0x678898: parchments, items - IsTaken scripts) of the level
//                                -> <game>\tools\out\harness\coop_scam_objs.txt (id, map point, state 0 hidden / 1 there /
//                                2 taken / 3 tried)
//   co scam take ID [T]          TEST: the object's IsTaken script for hero 1 (0x004BA4E0, what the hero's "take" action
//                                calls) in the tick of session tick T (else the next tick) - a scripted camera on demand
//                                (N4: object 144 of F1 = zoom 1.0, three popups, a camera move, a jump back)
//   co scamhelp
//   tokens of SHERWOODFIX_COOP_SCAM: on | off | take=ID@T
// Test sessions: the module sees "co rec NAME" / "co play NAME [TAG]" / "co stop" of coop_test (asked before it, answers
// nothing) and writes <game>\tools\out\harness\coop_<s>_<tag>_cam.txt: a line per event (order finished, target to
// the local view, follow, dead rule, dialog, load) and the counters at the end.
//
// No hook (0x004CDFC0 is not needed). Calls into the game (the first bytes checked at Install): 0x004D90B0 follow
// (thiscall(E, el), ret 4), 0x005758D0 target clip (cdecl(Vec2* out, Vec2* point) -> out), order->vtbl[3] (thiscall(se,
// state, flags), ret 8), element->vtbl[0x48] (thiscall(el) -> al). Tick stages 350 / 505 "before", 600 "after";
// dialog observer (coop_cmd); loop pass 620 (live camera, loads, the session's file).
namespace Coop::Cam {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after View::Install, BEFORE Cmd::Install

    // WP-13 / WP-22: right after a load (and after PostInitialize), on the game's thread, before any frame is drawn:
    // the session copy from the engine (= the file's values); inPlace (the same level: SYNC in place, the host's own
    // reload) - the local camera put back where it was before the load (not the zoom, see above); else (a new level)
    // the file's view stays the local one. Before the load: BeforeLoad() remembers the local view (else the last loop
    // pass's is used).
    void BeforeLoad();
    void AfterLoad(bool inPlace, const char* why);
    // WP-13: a simulation phase outside the tick that does not replace the world (PostInitialize; a load is
    // BeforeLoad / AfterLoad): the session block and the session camera / viewport / zoom in at its entry, at its end
    // a waiting order finished and the targets to the local view - what stages 350 + 505 and 600 do for the tick.
    // Game thread, a level running; nothing when the session camera is off. Not tried in WP-11c (no such phase yet).
    void PhaseEnter(Ctx phase);
    void PhaseLeave(Ctx phase);
    bool SessionOn();

    // 1.4.2 (R1 "a camera order executed in a command"; the user's report: the other player's hero key pulled every
    // player's camera to his hero): around every command (and every frame preview) of the command phase. A change it makes
    // to the session block's follow (E+0xD8 / +0x4719 - RHGame's hero keys and portrait call 0x004D90B0 on the selected
    // hero), move target (+0x4748 / +0x4750) or zoom target (+0x4764) stays in the session copy - the same on every
    // machine - but at stage 600 only the SENDER's local view takes it (own = the local player's command); the changes of
    // the tick (scripts, cutscenes) still go to every local view.
    void CommandBegin(uint8_t* engine);
    void CommandEnd(uint8_t* engine, bool own);

    // WP-12 (the full hash): between the phases the engine holds the LOCAL camera block and camera / viewport / zoom;
    // the session's are here (the values the simulation saw) - mask the engine's or hash these.
    struct SessionView {
        bool     valid;           // a level runs and the copy belongs to it
        bool     inEngine;        // now in E (inside a phase)
        uint32_t tracked;         // E+0xD8
        uint8_t  follow;          // E+0x4719
        uint32_t order;           // E+0x45AC (0 between the phases, unless a load brought one)
        float    camera[2];       // the session camera (E+0x4738 inside the phases)
        float    target[2];       // E+0x4748 (-1 none)
        float    raw[2];          // E+0x4750
        float    zoomTarget;      // E+0x4764 (-1 none)
        float    viewport[2];     // canonical
        float    zoom;            // canonical
    };
    bool Session(SessionView& out);
    void Describe(char* out, size_t size);   // "co scam"
}
#endif
