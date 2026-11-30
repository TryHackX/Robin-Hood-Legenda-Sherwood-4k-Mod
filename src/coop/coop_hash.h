#pragma once
#include "coop.h"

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
// 800 kHash (the hash, the session's lines, dumps).
namespace Coop::Hash {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Det::Install, BEFORE Cmd::Install

    uint64_t Light();                    // the light hash of the last engine tick (0 before the first)
    uint32_t LightTick();                // that tick's number in the level (coop_cmd's LevelTick numbering)
    bool     Valid();                    // a hash was taken in this level
    void     DumpNext(const char* why);  // the next tick's elements into the session's dump file
    void     Describe(char* out, size_t size);   // "co hash"
}
#endif
