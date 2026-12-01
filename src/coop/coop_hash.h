#pragma once
#include "coop.h"
#include <cstdio>

#if SHERWOODFIX_COOP
// The light hash of every tick and the element dumps (docs\COOP_PLAN.md §4.3, §4.1 items 9 and 12; WP-10b; notes
// docs\coop\WP-10b.md).
//
// The LIGHT HASH (64 bits, after every engine tick, stage 800 kHash): every element of the engine's lists (live,
// actors, draw list, effects - each once) with the plain fields its Serialize writes, its position, facing and
// animation, the humans' plain fields - WITHOUT what drawing writes: the selection fade +0x480 / +0x488 / +0x48A /
// +0x48C (stepped by every drawn frame), the hover marks +0xA0 / +0xA4 and the move flags +0x70 / +0x71 with their
// pending positions (§4.1 items 9, 13) - plus the shared generator's state, the creation counters of elements and
// orders, the element count and what the tick returned. Light() gives it to the lockstep (WP-21a: Complete()).
//
// Test sessions: the module sees the verbs "co rec NAME" / "co play NAME [TAG]" / "co stop" of coop_test (it is asked
// first - installed before coop_cmd - and answers nothing) and writes, from the same tick 0 on, beside coop_test's
// files in <game>\tools\out\harness\ (the probe's formats, so tools\coop_compare.py reads them):
//   coop_<s>_<tag>_hash.txt   "<tick> <all> <humans> <holdrand> n= h= bad= light= logic= local= sound= live= res= ctr=
//                             noise= cw= pathwait=" - all / humans: sums over the elements' light hashes; logic = the
//                             shared generator's calls since tick 0; local / sound / live = the local generator's
//                             (they may differ between runs); noise = the NPCs' ambient noise fields (informative)
//   coop_<s>_<tag>_rand.txt   every rand() of the shared generator: "<tick> <c|t|l|p> <caller> <value>" (co randlog
//                             all: the local ones too, upper case S / R / L)
//   coop_<s>_<tag>_dump.txt   element dumps (every 50 ticks - co dumpevery N - and on demand: co dump)
// At the session's tick 0 the shared generator gets Det::SessionSeed() (co seed X; 0x5EED1234 as coop_test writes).
// Verbs: co hash | co dump [NAME] | co dumpevery N | co randlog shared|all | co hashhelp.
// Tick stages: 400 (before coop_cmd's: the attempt's tick), 410 (after it: a session armed by the verbs starts),
// 800 kHash (the hash, the session's lines, dumps), 860 (the full hash of the tick in a session, WP-12).
//
// The FULL HASH (WP-12, docs\COOP_PLAN.md §4.3, docs\coop\WP-30b.md §3, notes docs\coop\WP-12.md): the game's own
// RHEngine::Serialize 0x004C4570 in WRITE mode into an archive of this module, with a hook on the raw block writer
// 0x005F52B0 (thiscall(archive, p, n), ret 8) that HASHES the bytes instead of writing them (any other archive: the
// original). What is LOCAL in the stream is kept out (the MASK): the engine's camera / zoom / view block, the raw block
// E+0x4780..0x48BF, the zone under the pointer, the F fields (the armed action, the two-click action E+0x4D85,
// E+0x4D88..0x4D97, "whose cone" E+0xD4), the session camera block's fields in E (their values come from
// Cam::Session() instead), RHGame +0x3558 / +0x3559, in every element the move flags +0x70 / +0x71 and the hover marks
// +0xA0 / +0xA4, in humans the selection fade (and the PCs' [pc+0x604], its "started" flag), in RHTitbits' records
// +0x24, and whole sub-serializers: the sound manager, RHMinimap, RHGroundMark (the drawing removes ground marks:
// 0x0051C0D0 -> 0x0051C780 at the animation's frame 6), the armed action object. The CONTESTED state - written by the
// drawing between the ticks and read by the tick: the sprites' S+0x18A, +0x193, +0x19A..0x19D, +0x1A0..0x1B0 and
// RHTitbits (records hashed order-independently: the drawing re-sorts the list) - is in the total, not in the CORE.
// Always with the WORLD translator (a copy of Cmd::WorldObject() in E+0x68: its six bytes go into the stream; the
// translator's Reset 0x00547560 runs on the copy, whose two lists are empty sentinels of this module). The save
// branch's side effects are put back after the hash ([0x006C0A86], [0x006C0784], E+0x48D0, E+0xC4..0xCF, the list
// E+0x4AB0 and the list 0x006C0FE8 - both swapped for empty sentinels during the call -, the zoom flags E+0x4790 / 1 at 0
// during the call so that the zoom animation is not cut, the view fields); 0x0058A430 (finished sequences removed) is
// the one effect that stays (§4.3: "after 0x0058A430 on every machine"). rand() during the hash runs in the Live
// context (local generator).
//   co deephash [census]     the full hash now (the next loop pass); census: every raw block into
//                            <game>\tools\out\harness\coop_deep_census.txt (site, segment, field, masked)
//   co deephash flip51       [profile+0x51] -> [el+0x8E] of every element (0x004C02D0, as after the pause menu) flipped
//                            and back: the full and light hashes before / flipped / back (is +0x8E in the full hash?)
//   co deepevery N           in a test session the full hash after every N-th tick (stage 860) into
//                            coop_<s>_<tag>_deep.txt (0 = off; test mode: SHERWOODFIX_COOP_DEEPEVERY); test mode
//                            SHERWOODFIX_COOP_DEEPCENSUS=T: that session tick's census -> coop_<s>_<tag>_deepcensus.txt
namespace Coop::Hash {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Det::Install, BEFORE Cmd::Install

    uint64_t Light();                    // the light hash of the last engine tick (0 before the first)
    uint32_t LightTick();                // that tick's number in the level (coop_cmd's LevelTick numbering)
    bool     Valid();                    // a hash was taken in this level
    void     DumpNext(const char* why);  // the next tick's elements into the session's dump file
    void     Describe(char* out, size_t size);   // "co hash"

    // ---- WP-12 ------------------------------------------------------------------------------------------------
    // The light STATE hash now (game thread): the elements' light hashes, the shared generator, the creation
    // counters, the element count - what Light() holds without the tick's result. 0 when it cannot be read.
    uint64_t LightNow(uint8_t* engine, int* elements);

    struct DeepInfo {
        bool     ok;
        uint64_t total;            // the full hash: the masked stream + the session camera
        uint64_t core;             // the same without the CONTESTED state (written by the drawing and read by the
                                   // tick: RHTitbits, the sprites' S+0x18A, +0x193, +0x19A..0x19D, +0x1A0..0x1B0)
        uint64_t stream, camera;
        uint32_t writes, bytes;            // raw blocks seen
        uint32_t maskedWrites, maskedBytes;
        uint32_t parts;                    // parts kept (slot 0 / 1)
        uint32_t elements;                 // elements known to the mask
        uint32_t cover8E;                  // raw blocks that covered [el+0x8E] of an element
        uint32_t seg[3];                   // writes in the masked segments: sound manager, minimap, ground marks
        uint32_t unsegmented;              // writes from below the body whose call of the body was not found
        uint32_t randShared;               // rand() of the shared generator during the hash (must be 0)
        uint32_t seqBefore, seqAfter;      // sequences in RHSequenceManager before / after (0x0058A430)
        uint32_t sideBytes;                // bytes of E / RHGame the hash changed and did not put back (besides the
                                           // sequence manager) - must be 0
        uint32_t stray;                    // the archive FILE's (NUL) position after the hash: seeks over reserved bytes
                                           // (e.g. 0x0054F8C5 seek(4, SEEK_CUR)) - no data bypasses 0x005F52B0
        float    ms;
    };
    // The full hash now. Game thread, a level running, not inside a dialog loop. slot 0 / 1 keeps its parts (per
    // element, per sub-serializer, per field of the engine) for DiffParts(); -1 keeps none.
    bool Deep(uint8_t* engine, uint8_t* game, int slot, DeepInfo& out, const char* why);
    // G0: H0 of a load - the full hash without the sprites' S+0x184 (the animation frame tick 0 sets again; the load
    // path - in place or a new RHGame - leaves it different). SYNC compares H0's core and camera (docs\coop\G0.md).
    bool DeepLoad(uint8_t* engine, uint8_t* game, DeepInfo& out, const char* why);
    // The full hash of the tick of this attempt (after the tick; computed once per attempt, slot 0) - the barrier's
    // and the session's line share it.
    const DeepInfo* DeepOfAttempt(uint8_t* engine, uint8_t* game, uint32_t attempt);
    // What differs between the parts of slot a and slot b (elements by id, sub-serializers and fields by the site).
    int  DiffParts(int a, int b, char* out, size_t size);
    bool DeepAvailable();                // the hook and the prologue check passed
    void CensusNext(const char* leaf);   // test: the next full hash writes every raw block into <OutDir()><leaf>
    // WP-LAN-3 (the divergence capture, coop_session): the next full hash writes its census into this full path (the co-op
    // work folder - every machine has it); and the parts slot 0 / 1 keeps (its level tick first) as lines into f.
    void CensusNextPath(const char* path);
    int  ExportParts(int slot, FILE* f);

    // WP-13 (WP-INT): every raw block the game's own archives move through 0x005F52B0 (not this module's hash), after
    // the original - a load fills the engine's fields from the file there, so coop_sync takes the session camera from
    // the file's bytes before the load clamps them to the local view. nullptr = none. Game thread.
    using RawWatch = void (*)(const uint8_t* p, uint32_t n);
    void SetRawWatch(RawWatch fn);

    // The test session (co rec / co play) as this module runs it, for the barrier's file: false = none.
    bool Session(char* name, size_t nameSize, char* tag, size_t tagSize, uint32_t* sessionTick);
    const char* OutDir();                // test outputs: Coop::TestDir() (WP-LAN-2: tools\out\harness\ in test mode only)
}
#endif
