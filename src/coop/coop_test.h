#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The co-op test commands "co ..." (docs\COOP_PLAN.md §6.3; WP-10a; notes docs\coop\WP-10a.md) and the recording
// and replay of commands through the co-op module (coop_cmd). Test mode only matters for the laboratory; the verbs
// answer in any co-op run.
//
//   co rec NAME                      a recording starts at the next tick: the commands as their frames close
//                                    (coop_NAME_cmds.txt: C / S lines, the camera per tick V) and the execution log
//                                    coop_NAME_rec_exec.txt (X = the command as executed, R = what it did, N = trials)
//   co play NAME [TAG] [cam=rec|local]   the replay of coop_NAME_cmds.txt from the next tick: live simulation input is
//                                    not executed; the local camera follows the recording's (cam=rec, default) or
//                                    stays this instance's (cam=local); the log coop_NAME_TAG_exec.txt, compared line
//                                    by line with coop_NAME_rec_exec.txt as it goes (co session: misX / misR)
//   co stop                          the session ends (its files closed)
//   co session                       one line: the session, its tick, the camera (float), the zoom, coop_cmd's counters
//   co wclick X Y [R]                a click at the world point X Y (R = the right button) - straight into the
//                                    translator as input, the pointer from ScreenToWorld reversed; no camera move,
//                                    no Windows cursor
//   co cam X Y                       the camera (the frame's top left corner, world pixels) at the next tick
//   co hero N                        hero N of the party selected (as his key does); the answer: his id and position
//   co wander on|off [SEED]          the local camera and the pointer move at random (a local generator)
//   co tr                            the translator objects' fields (live, world, player 0)
//   co tickblock replay|skip         trial: the Tick block 0x004C7633 replayed per player after the tick, or not
//   co testhelp                      this list
namespace Coop::Test {
    bool Install();     // from Coop::Cmd::Install
}
#endif
