#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// WP-40 (docs\coop\WP-40.md, docs\COOP_PLAN.md §5.5, §5.6): the game in the background and the Esc menu in a co-op
// session - no player stops the others.
//   * Focus: owner of the facade's KeepRunningInBackground ([Coop] BackgroundRun, default 1): window_manager.cpp lets the
//     game's own deactivation run (DirectInput let go, the pointer shown, the sound paused) and puts its "active" flag
//     [0x006A6D27] back to 1 - RHGame::Run never blocks in GetMessage, the ticks and the lockstep go on. The game's import
//     SetCursorPos (0x006772A8: Run centres the pointer on every pass, 0x0050F98E) does nothing while the game's window
//     is not in front; Game.exe imports no ClipCursor, and its ShowCursor stays the game's (balanced by its own
//     deactivation / activation; the counter belongs to the game's thread only).
//     WP-40b (docs\coop\WP-40b.md): only while a session plays a level (an epoch, or the network open in a level); the
//     main menu keeps the game's own Alt+Tab. On WM_ACTIVATEAPP(TRUE) window_manager.cpp puts the game's 0 back first,
//     so its whole activation runs (0x004095F0: Acquire(1) at 0x00409660, the sound, the ShowCursor(0) loop) - with
//     the flag already 1 the game skipped all of it and the mouse and keys stayed dead.
//   * The Esc menu (RHGame 0x00512310, thiscall(pGame), ret - category 0 code 38 and Run after a "Continue" load): while it
//     is open and no simulation phase is on the stack below (Cmd::OpenDialogs), the pulse 400 makes the level's ticks as
//     Run would (Session::ModalPass: Run's conditions, the engine's tick through the pipeline, the loop pass) every tick
//     length - the world goes on on this machine in step with the others, the player in the menu sends empty frames. A
//     state the level sets meanwhile (a load / SYNC: 7, the mission's end: 1..3) is kept when the menu then returns
//     "continue" (0x00512482 would erase it). The menu's choices in a session:
//       - Save (state 8, 0x00511340 from 0x005124B3; coop_sync asks MenuSave): the host's becomes the session command
//         C_SAVE_NAMED - every machine saves at that tick (the host its slot, the others "CoopGospodarz" of the co-op
//         folder); a client's is refused with a notice;
//       - Load (7) / "Powtorz misje" (5): the host's as the game does (the session's SYNC follows the load), a client's
//         refused (state 0, a notice);
//       - Exit (6): a client leaves the session (BYE) and stops joining; the host's level ends as the game does.
//   * The game has no pause key: [translator+0x1B] is only ever cleared by the game (0x00545C20, 0x0054757B); only the
//     test harness's "pause" sets it.
// Pulse 400 kPulseModal. Verbs: "co modal" (the state), "co focus off|on" (test: WM_ACTIVATEAPP posted to the game's
// window - the path a real Alt+Tab takes), "co modal menusave KEY" (test: the menu's "Save" of slot KEY after the click).
namespace Coop::Modal {
    bool Install();     // from Coop::Install(), after Lan::Install

    enum : int { kMenuSaveGame = 0, kMenuSaveQueued = 1, kMenuSaveRefused = 2 };
    // coop_sync: the Esc menu's "Save" of the profile's slot `key` - as the game does / became C_SAVE_NAMED (do not save
    // now) / refused (a client). Game thread.
    int  MenuSave(const char* key);
    // coop_cmd: C_SAVE_NAMED at level tick `tick` (the host's player number) - the named save of this machine. Game thread.
    bool ExecuteMenuSave(uint32_t tick, int player);
    bool MenuOpen();    // the Esc menu is open on this machine (game thread)
}
#endif
