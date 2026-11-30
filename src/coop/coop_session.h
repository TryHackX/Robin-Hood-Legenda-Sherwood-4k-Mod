#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"

// The session (docs\COOP_PLAN.md §3.4, §3.5, §3.8; WP-21a; notes docs\coop\WP-21a.md). WP-21a puts the lockstep core
// (coop_lockstep, WP-20) into the DLL in ONE instance, instead of WP-10a's local queue:
//   * an EPOCH begins when the load gate opens (tick stage 260, right after coop_sync's gate 250: PostInitialize done,
//     "co load ... hold" released, H0 taken) - epoch tick 0 is the first tick after the load; it ends at a load (in
//     WP-22: SYNC), at the level's end, at another RHGame or when the core failed. Players of the epoch: the host (0,
//     this instance) and - test mode only - a VIRTUAL PEER (player 1, a second Lockstep object in this process, frames
//     through an in-memory wire with the transport's frame-window check), so that the game plays against itself;
//   * stage 100 kCloseFrame: the first attempt of tick T closes the local frame T + D (Lockstep::Attempt): the local input
//     of that frame - the live open frame of coop_cmd or the replay's recorded commands (co play) - goes in with
//     AddEvent (CmdEvent bytes, coop_proto_cmd.h) / AddSessionCommand; the frame window is set before what was closed
//     goes out (WP-20 §6 item 1);
//   * stage 200 kGate: the tick runs only with the frames of T from every player of the epoch (Wait / NoEpoch: held);
//   * stage 400 (coop_cmd): the items of T in the core's order (session commands, then the players rotated) executed in
//     the command context - TickItems();
//   * stage 900 (after the tick): Complete(hash) - the light hash of the tick (coop_hash, stage 800), every N-th tick
//     mixed with the full hash's CORE (never the total: G0 §6 item 1); notices polled and logged; the pacer's hint
//     (Lockstep::Hint -> Tick::Info::catchUp -> Coop::PacerHint);
//   * loop pass 680: CATCH-UP - while another player is >= 2 ticks ahead (Hint() == CatchUp) the next ticks run at once,
//     in this pass, WITHOUT a frame drawn between them (the engine's tick called through its hook: the whole pipeline);
//     test: "co ls burst K" forces K such ticks per pass;
//   * pulse 200 kPulseSession: frames delivered, the virtual peer stepped, notices.
// No game hook of its own. Nothing here is made before DllMain: the cores are pointers made in Install() (never static
// objects, docs\COOP_PLAN.md §9 item 10).
//
// Test verbs (any co-op run; the virtual peer only in test mode):
//   co ls                        the state: epoch, D, ticks, waits, catch-up, frames, hashes, notices, the peer
//   co ls peer echo|off          the virtual peer of the NEXT epoch: echo = its hashes are this instance's own
//   co ls peer ref NAME TAG      ... its hashes from coop_<NAME>_<TAG>_ls.txt (a reference run): it may run ahead, and every
//                                tick of this run is compared with the reference in the lockstep itself
//   co ls peer freeze MS         the peer stands for MS ms (this instance's gate waits after D ticks)
//   co ls peer lag MS            the wire's delay, both ways
//   co ls delay D [at T]         SET_DELAY: D from epoch tick T on (the frame T carries it; T omitted: the next frame)
//   co ls inject T               the peer's hash of epoch tick T flipped: the divergence must be reported at T
//   co ls burst K [PASSES]       K extra ticks without a frame per loop pass (0 = off)
//   co ls deep N                 the core of the full hash mixed into the lockstep hash every N ticks (0 = light only)
//   co lshelp
// Test mode: SHERWOODFIX_COOP_PEER=echo|ref:NAME:TAG, SHERWOODFIX_COOP_LSDEEP=N, SHERWOODFIX_COOP_LSLAG=MS.
// During a test session (co rec / co play, coop_hash's) every tick goes into <game>\tools\out\harness\
// coop_<s>_<tag>_ls.txt: "<epoch tick> <lockstep hash> light= core= lt= st= D= w= a= nf= b= cu=", notices "N ...", events "E ...".
namespace Coop::Session {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Cmd::Install

    // coop_cmd, stage 400 of level tick T: the items of that tick in the core's order (session commands of the host,
    // then the players in the rotated order), decoded. 0 when the session has no tick running.
    int  TickItems(uint32_t levelTick, Cmd::Item* out, int max);
    bool InEpoch();
    int  Delay();                                   // D of the next frame closed (the configured D0 outside an epoch)
    bool LocalSeqWaitingAfter(uint32_t seq);        // a newer local command is in a closed frame not executed yet
    int  QueuedLocal();                             // local commands in closed frames not executed yet
    void Describe(char* out, size_t size);          // "co ls"
}
#endif
