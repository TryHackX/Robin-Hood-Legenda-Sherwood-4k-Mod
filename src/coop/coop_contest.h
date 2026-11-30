#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The CONTESTED state (WP-12b; docs\COOP_PLAN.md §3.2, §4.1; notes docs\coop\WP-12b.md): what the game's DRAWING writes
// between the ticks into structures the SIMULATION also has. Each field is either made canonical for the simulation
// phases here, or - when nothing of the simulation reads it - left to the drawing and kept out of the full hash (coop_hash:
// LOCAL). Here:
//   * SPRITES (S = [el+0x50] of every element): the per-pixel hit test 0x005B9E30 (slot +0x18: clicks in the command
//     phase, the hover in drawing) reads a pixel of the element's own surface [el+0x54] - which holds the LAST DRAWN
//     image (an older frame when the element was not drawn since - out of view, fewer frames than ticks -, the draw's +1
//     frame variant, a tinted copy) - unless S+0x193 == 1, when it first renders the CURRENT frame (S+0x184 / S+0x186)
//     into it. The draw 0x005BBA00 sets S+0x193 to 0, or to 1 when the image is a composition with the level's overlays.
//     Before the command phase (and after a dialog loop inside a phase) S+0x193 = 1 for every sprite: the hit test
//     answers from the simulation's state alone. The drawing rewrites S+0x193 before it uses it - nothing visible changes.
//     The sprite's world rectangle S+0x1A0..0x1B0 is computed only by 0x005B9CE0, from the drawing (measured: after any
//     frame every PC's / NPC's rectangle is the one of the state after the last tick; tick 0 after a load - no frame yet -
//     keeps the file's); the frame selection of the command phase (0x004CDCC0) reads it. Before the command phase (and
//     after a dialog loop) 0x005B9CE0 for every PC and NPC: one frame's rectangle, whether a frame came or not.
//   * RHTitbits (E+0x4668, the action markers): the drawing's 0x005C72A0 computes a depth key per record (+0x24 of the
//     record = node+8) and SORTS the list (std::list::sort 0x005C8980, stable); RHTitbits::Update 0x005C7AC0 (the tick)
//     walks it by index and draws rand() for kinds 5 / 6 - the order decides which record gets which value. Before the
//     command phase (and after a dialog loop inside a phase) the list gets the order one drawn frame gives it: the game's
//     own 0x005C72A0, its per-frame counters +0x00 / +0xA4 / +0xA8 put back. Sorting a sorted list changes nothing
//     (stable, keys from the simulation), so the order no longer depends on whether a frame came between two ticks.
//
// ONE stage of its own (the pipeline holds 24 and has 23): priority 395 - its "before" part (context Live, after
// coop_view 300, coop_cam 350, coop_trap 390, before coop_det / coop_hash / coop_cmd at 400) does the above; its "after"
// part takes the test snapshots. A dialog loop opened inside a phase (Cmd's observer) draws frames: after it again.
//
// Test (test mode): a CENSUS of the inter-tick changes - every byte of every sprite (0x1E8), titbit record (0x30), the
// titbits' header (0xB0) and element (0xA8 / human 0x498) after the tick and again before the next command phase: which
// offsets the frames in between changed, how often, in which elements -> coop_<s>_<tag>_contest.txt at the session's end.
//   co contest [stat]                 counters
//   co contest fix sprite|titbits|all on|off
//   co contest census on|off          the inter-tick census (test sessions)
//   co contest ai ID[,ID..]           an NPC's AI object and its script's program counter (address, value)
//   co contest trapai X[,X..]         write traps (coop_trap, "always") from the next tick; X = ID (that NPC's AI program
//                                     counter) | ID+HEX[:LEN] (an element's field) | IDs+HEX[:LEN] (its sprite's field)
// Test mode: SHERWOODFIX_COOP_CONTEST="sprite=0|1 titbits=0|1 census=0|1 trapai=X,X@T ailog=N sprrestore=1 recrestore=1"
// at the process start; ailog=N hooks the AI interpreter 0x00410010 and writes every call that moves a program counter in
// the first N session ticks into coop_<s>_<tag>_ai.txt.
namespace Coop::Contest {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Barrier::Install, BEFORE Cmd::Install

    struct Stats {
        uint32_t phases;            // simulation phases prepared (the "before" part ran in a level)
        uint32_t snapshots;         // after-tick snapshots taken (test restores only)
        uint32_t noSnapshot;        // phases without a valid snapshot (test restores only)
        uint32_t sprites;           // sprites in the last snapshot
        uint32_t spriteBytes;       // sprite bytes put back that the drawing had changed (test restores only)
        uint32_t spritesChanged;
        uint32_t overlayForced;     // S+0x193 found != 1 and set (all phases)
        uint32_t spriteMissing;
        uint32_t titSorts;          // titbits sorted at a phase boundary
        uint32_t titReordered;      // ... of those, the order before differed from the order after (no frame since the tick)
        uint32_t titRecords;
        uint32_t titBytes;
        uint32_t titMissing;
        uint32_t dialogs;           // dialog loops inside a phase (S+0x193 and the order again after them)
        uint32_t faults;
        uint32_t rects;             // sprite rectangles computed at a phase boundary (0x005B9CE0, PCs and NPCs)
    };
    const Stats& Counters();
    void Describe(char* out, size_t size);   // "co contest"
}
#endif
