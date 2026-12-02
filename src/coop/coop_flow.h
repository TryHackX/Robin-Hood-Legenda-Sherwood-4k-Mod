#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include <cstdint>
// WP-41 (docs\COOP_PLAN.md §5.2, §5.5, §5.7, §5.8; notes docs\coop\WP-41.md): windows for both players, the host's questions,
// the mission's start and end in a session.
//   * STATUS (coop_session, protocol 7): this machine reads a window of the level (a dialog loop opened inside a simulation
//     phase: the mission's start text of PostInitialize, a conversation in the tick) / the host chooses (its question, the
//     campaign map) / the host goes on (its level ended) - the other's status line says so (coop_lan: "CZEKAM NA: <name>");
//   * [Coop] StoryClose=N (the host's, sent with its STATUS): such a window closes by itself after N s at every machine
//     (0 = off, the default: each player closes his own; the epoch / the tick waits for the slower one);
//   * the question of the message / confirmation window 0x005368D0 (one object [pGame+0x29A8], made by Tick at every machine
//     - "objectives done" - or by a HUD button at the one who clicked): the host answers (its STATUS "chooses" meanwhile); at
//     a client it never opens - the window waits ("GOSPODARZ WYBIERA"); the host's "yes" is the game's event (41 / 44 at once
//     at the host, 42 in its frame - coop_cmd), its "no" to a window Tick made is the session command CONFIRM_CLOSE (every
//     machine closes it at that tick);
//   * a client's HUD buttons that open the host's windows (0x0050EA80 from 0x00510AF2 / 0x00510B7D / 0x00510BF4: the camp's
//     V and map question, the mission's end / abort) and the campaign map 0x0050E880 are refused with a notice; after the
//     host's campaign map (the level going on) a SYNC (§5.8);
//   * the mission's end: a client whose tick returns 1..3 (the host's 42 executed at every machine) keeps its level, its
//     result 0 and its epoch ended - the host's next level comes as a SYNC (before PostInitialize: coop_session).
// Hooks (prologues from Game.exe with tools\fninfo.py 2026-12-02; owner coop_flow):
//   0x005368D0  the question of the message window   thiscall(window), ret
//   0x0050EA80  the message window made and shown     thiscall(pGame, text, code, flag), ret 0xC
//   0x0050E880  the campaign map                      thiscall(pGame), ret
// Tick stage 905 "after" (the mission's end); pulse 420 (STATUS, StoryClose, the client's end of epoch, the test script).
// Test (SHERWOODFIX_TEST=1): SHERWOODFIX_COOP_STORYCLOSE_MS=N - this machine closes such windows after N ms (instead of the
// host's StoryClose); SHERWOODFIX_COOP_ANSWER=yes|no[:MS] - the host's questions answered after MS ms (3000): a pumped wait as
// the modal loop, then the game's "yes" / "no"; SHERWOODFIX_COOP_FLOWTEST="ask41@E:T;loadSLOT@E:T;take@E:T;win@E:T" - the
// host at tick T of its E-th epoch with others: the camp's V question (0x0050EA80(text object of 0xFD, 41, 1)) / its load of
// the slot SLOT (a SYNC) / the test object taken (C_TEST_TAKE, SHERWOODFIX_COOP_TAKEID, 144 - the parchment of F1 / N4) /
// "objectives done, ask" (C_TEST_WIN). The lab's driver: tools\out\coop\wp41\flowrun.ps1 (docs\coop\WP-41.md §3).
// Verbs: co flow (the state), co flow ask CODE, co flow win, co flow take.
namespace Coop::Flow {
    bool Install();     // from Coop::Install() after Modal::Install
    // coop_cmd's command stage: C_CONFIRM_CLOSE, C_TEST_WIN, C_TEST_TAKE at level tick `levelTick` (every machine)
    void ExecuteSession(uint8_t ctl, uint32_t levelTick, uint8_t* E);
    bool ClientWaitsForHost();          // a client's question waits for the host's answer (coop_lan)
    bool ClientMissionEnded();          // a client's mission ended: it waits for the host's next level (coop_lan)
}
#endif
