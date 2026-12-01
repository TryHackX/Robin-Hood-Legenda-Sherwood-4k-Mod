#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The selection locks (docs\COOP_PLAN.md §5.3, §3.8; WP-32; notes docs\coop\WP-32.md).
//
// A hero in player p's selection is HELD by p: no other player can select him until p lets him go (a replace-select of
// p, a deselect, the logic's deselect - dead, a cutscene ... - or p leaving the session). The LOCK TABLE is the owners of
// coop_view's player views (WP-31a: every player's selection; the union is the engine's E+0x49F8) - shared state, changed
// only by what runs in the ticks (commands, the logic), the same on every machine.
//   * the FILTER: the game's "can this hero be selected" 0x00493A80 (thiscall(pc) -> eax 0/1, ret; every path goes
//     through it - the translator 0x00546540 / 0x005466F5 and SelectPC 0x004DBFA5 / 0x004DC022 via 0x004C7F50, RHGame's
//     appearance handler 0x00513520 (3x), the strip 0x0055ECD9, the portrait's live click 0x005D8290, the hero's cursor
//     test 0x00493876 (mode 1)) answers false for a hero another player holds, in the view that runs: a player's view
//     (his command, an event routed to him) - that player; the live view (drawing, the HUD's live input) - the local
//     player; nobody's view (the logic about free heroes) - nobody; the world's view (the union) - no filter. Keys,
//     portraits, clicks, the selection frame and "select all" all end there: a held hero is skipped, a free one is taken;
//   * the TIE: two players selecting the same free hero in one tick - the first in the tick's rotated order (coop_lockstep:
//     the first is the (T mod n)-th player) takes him, the second's selection is refused by the filter (no code here);
//   * ROUTING (coop_cmd Route, R1 refined): a selection event (category 2 codes 13-16) a player's handler sends about a
//     hero another player holds stays in that player's view - refused there (routed to the holder it would re-select him
//     FOR the holder: p's click on q's hero replacing q's selection);
//   * COMMANDS about a hero (§5.3: category 2 codes 1, 3, 10, 22, 35, 36, 39 with a hero argument) from a player who does
//     not hold that hero are dropped at execution, the same way on every machine (coop_cmd Execute);
//   * CUTSCENES keep the owners: category 0 code 28 (the logic's pointer lock) copies the selection into E+0x4A1C and
//     deselects everyone - the owners are noted first; code 29 re-selects them with 15(pc), each routed to the player who
//     held him (not to nobody's view);
//   * EPOCHS: at every epoch start the heroes of players outside the epoch are released (a disconnect: the host's new
//     epoch without him - WP-43 makes it automatic; today "co resync"); without the network (an instance alone after
//     "co leave") this machine's former player's heroes go to its new number, the rest are released;
//   * SYNC: the host notes the table at its SYNC save and puts it back after loading that file (RestoreSaved), SYNC_GO
//     carries it (16 bytes at +48, protocol 5: owner nibbles by party index + the cutscene's owners), the client applies
//     it before the epoch begins - H0 covers the selection it partitions (the same union list in the same order);
//   * the TICK DIGEST: after every tick (stage 650 kLocksAfter) the owners are brought up to date with the engine's list
//     (the logic's changes) and hashed; with the network coop_session mixes the digest into the lockstep's hash.
// Verbs: co locks (the table, the counters), co lock cut S28 S29 (test: the logic's codes 28 / 29 at those session ticks,
// in the tick, as a cutscene does), co lock filter on|off (test), co lockhelp.
namespace Coop::Lock {
    bool Install();     // from Cmd::Install (after coop_view's): the filter hook, stage 650, the verbs

    // ---- coop_cmd -------------------------------------------------------------------------------------------------
    // Route: a selection event (category 2 code 13..16) about `hero` from the handler of player view `view` - true = it
    // stays in that view (another player holds the hero: the filter refuses him there)
    bool KeepSelection(uint8_t* engine, int view, uint32_t code, uint32_t hero);
    // Execute: player `player`'s command about a hero he does not hold (§5.3) - true = dropped, `why` the reason
    bool DropCommand(uint8_t* engine, int player, uint32_t cat, uint32_t code, uint32_t heroPtr, const char** why);
    // the cutscene: BeforeCut28 before code 28's handlers run (the owners noted); Cut29(true / false) around code 29's
    // handlers; CutOwner(hero) - while code 29 runs, the player who held the hero before the cutscene (-1 none)
    void BeforeCut28(uint8_t* engine);
    void Cut29(bool entering);
    int  CutOwner(uint32_t hero);

    // ---- coop_sync ------------------------------------------------------------------------------------------------
    void NoteSyncSave(uint8_t* engine);                 // the SYNC's save was written (the world's view in): the table then
    void NoteLoad(uint32_t serial, bool syncFile);      // a load is done (its serial; the SYNC's own file or not)

    // ---- coop_session ---------------------------------------------------------------------------------------------
    constexpr size_t kTableBytes = 16;                  // SYNC_GO +48
    bool RestoreSaved(uint8_t* engine, uint32_t loadSerial);   // the host: its SYNC save's table, when that load read it
    void EpochBegins(uint8_t* engine, uint8_t members, int localPlayer, bool network);   // at every epoch start
    void Encode(uint8_t* engine, uint8_t out[kTableBytes]);    // the host, for SYNC_GO
    bool Apply(uint8_t* engine, const uint8_t in[kTableBytes], uint8_t members, char* why, size_t whySize);   // a client
    uint64_t TickDigest();                              // the owners after the last tick (0: none yet)
    void Describe(char* out, size_t size);              // "co locks"
}
#endif
