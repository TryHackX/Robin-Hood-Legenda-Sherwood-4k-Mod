#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// Loading and saving as phases of the simulation (docs\COOP_PLAN.md §2.1, §2.2, §3.5, §5.2, D7, D14, D17; WP-13;
// notes docs\coop\WP-13.md).
//
// LOAD = context Ctx::Load. Every load of a level while co-op runs (the game's own: Continue, "Wczytaj", the quick
// load, Restart; and this module's: "co load", later SYNC) goes through the hook on RHGame::SaveLoad 0x00511340:
//   * the shared generator from the file: holdrand = CRC-32 of the save file at the phase's entry (the load's own
//     srand(seed from the file) follows inside), the x87 word and the path thread (Det::PhaseEnter / PhaseLeave);
//   * the WORLD translator in [0x006C0C4C] / E+0x68 with its listeners (the load's events 28 / 29 / 46 are routed by
//     coop_cmd: once with the listeners, the players' objects and the live one hidden), its pointer +0x84 / +0x8C kept
//     (canonical); after the load the six bytes the file gave it (+0x1A, +0x28, +0x2A, +0xA2, +0x17, +0x23) go to the
//     players' objects and the live one;
//   * the SESSION CAMERA from the file, before the local view clamps it: the load turns the file's camera into the
//     local one (0x004C5E30 .. 0x004C5F13: + the profile's resolution / 2 - widescreen_patch forces that to the INI's
//     -, clipped by 0x005758D0 with the engine's viewport and the mod's bounds). The file's bytes E+0x4738 .. 0x475F
//     are caught as the archive reads them (coop_hash's raw block hook, Hash::SetRawWatch); the session camera and
//     target are clipped from them to the canonical view 1280 x 720 at zoom 1 (truncated like the game) - the same
//     arithmetic on every machine. Cam::AfterLoad takes the session copy; the local view stays what the game's load
//     made (in place: the camera the player had, put back by Cam);
//   * Cam::BeforeLoad() before a load in place; after the load View::RebuildDrawList and Det::VolatileSnapshot.
// A load of a new level (the main menu, another level: WinMain makes a new RHGame, then Run loads it in state 7)
// takes two more pieces into the phase: the level script's Initialize at the start of Run (0x004C3740, 0x0050F855 -
// in the camp it draws rand()) - seeded with the same CRC - and in the camp the message 1001 Run sends right after the
// load (0x00578D80 from 0x0050FD58, InitializeProductionZones).
// POSTINITIALIZE = context Ctx::PostInit: the hook on 0x00404570 (the level script's PostInitialize, called by Run
// after the first frame of a level whose [pGame+0x58] is 0 - every Restart): the world translator, Det / Cam's phase
// entry and exit, after it the draw list and the volatile snapshot. The GATE (tick stage 250) holds the engine's
// tick while PostInitialize is still to come ([0x006C0691] and [pGame+0x58] == 0), so it always runs before tick 0
// (§3.5 step 5) - one pass later than tick 0 would run in the game alone. When the gate first opens after a load,
// the full hash H0 (Hash::Deep) is taken and logged (§3.5 step 6).
// SAVE_POINT (D17): a save at a tick boundary that every machine makes the same way - in the command phase
// (Ctx::Command, the host = player 0), the world translator, its pointer kept, and WITHOUT the gate 0x004C7C90: its
// four fields (the local zoom animation +0x4768, +0x48C0, +0x4790 / 1) and the animation's two surface pointers
// +0x4788 / +0x478C are the canonical "no animation" for the save and back after it (the save then does not cut the
// local animation, the file holds no stale surface pointers). The id counter [0x006C0BCC] the save bumps AFTER writing
// it into the file (RHFastFindGrid, 0x004C4C4F) is put back: after a SAVE_POINT the session = its file = no save (the
// full hash measured it as the only difference). The quick save (category 0 code 11, coop_cmd's
// C_SAVE_POINT) runs the game's own quick save through the world translator; "co save NAME" calls 0x00511340 with the
// profile's slot NAME. Saves of the game outside SAVE_POINT (Restart at the start of Run, the pause menu's, the
// camp's "Sherwood") also get the world translator (D17) - in a running session they become SAVE_POINT in WP-41 /
// WP-60.
// CONTINUE: loads and saves made by this module (co load, co save; SYNC) do not copy their file onto the profile's
// "Continue" (the hook on 0x0050F1A0, §3.5 step 8). The game's own (its quick save, "Wczytaj") as in the game - in the
// co-op save folder (coop_saveroot).
// PROFILE: the fields that steer the simulation (§2.17: difficulty [profile+0x1C] dword, [profile+0x53] byte;
// +0x51 byte - only the drawing) can be put into the current profile for the session (InsertProfile; the profile's
// own values back with RestoreProfile; WP-22 takes them from SYNC_BEGIN / SYNC_GO, the tests from "co profile").
// WP-22: while the session's values are in, every save of the profiles (0x0055E160: the quick save, the copy onto
// Continue, menus, options) writes the profile's OWN values - the hook puts them in for the write and the session's back
// after it ("co profile save TAG [raw]" - test: the save now, the file copied to tools\out\harness\coop_profiles_TAG.bin;
// raw = without the hook's swap). A load IN PLACE gives the local zoom back (the file carries the saver's E+0x475C, its
// zoom index E+0x4898 is not in the file): the player's zoom from before the load, when no zoom animation ran.
//
// Hooks (Coop::HookGame, prologues from Game.exe with tools\fninfo.py 2026-11-30; owner coop_sync):
//   0x00511340  RHGame::SaveLoad        thiscall(pGame, level, RHSaveGame*, bool save) -> al, ret 0xC
//   0x0050F1A0  copy onto "Continue"    thiscall(pGame, RHSaveGame*), ret 4
//   0x00404570  PostInitialize          thiscall(E+0x64), ret
//   0x0052E1B0  main menu constructor   thiscall(menu, wm), ret 4      - the menu for the load "without a click"
//   0x004C3740  Initialize of the level script  thiscall(E), ret       - (beyond §3.8) only for a Run that loads
//   0x00578D80  script message          cdecl(a, msg)                  - (beyond §3.8) only from 0x0050FD5D (camp, 1001)
//   0x0055E160  the profiles' save      thiscall(mgr), ret             - (WP-22) the own fields for the write
// Tick stages: 250 "before" (the gate; H0), 400 "before" (SAVE_POINT of co save; registered before coop_cmd's).
// Loop pass 660 (a load in a level: state 7 at the end of the pass). Pulse 300 kPulseSync (the main menu's load).
// Log: "Coop: sync - ..."; the events also into <game>\tools\out\harness\coop_sync.txt.
//
// Test verbs (laboratory; any co-op run):
//   co save NAME [T | path [T]]   SAVE_POINT into the profile's slot NAME (file <save folder>\Profile_NNN\NAME) at
//                                 session tick T (the next tick without one); path: at the first tick (>= T) when a
//                                 path result waits to be picked up ([0x006C0D40] = 3)
//   co load NAME [hold]           load the slot NAME: in a level at the end of the next loop pass (state 7, in place
//                                 or via a new RHGame); in the main menu as its "load" result, without a click; hold:
//                                 after the load the gate holds the tick until "co go"
//   co go                         the held tick runs
//   co sync                       the state: the last load (file, size, CRC, how), H0, the last SAVE_POINT, the gate
//   co profile [insert 1C=N 53=N 51=N | restore | own 1C=N 53=N 51=N]   the profile's fields (own: TEST - the profile's
//                                 own values changed, as another profile would have them)
//   co saveroot                   the co-op save folder (coop_saveroot)
//   co synchelp
namespace Coop::Sync {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Contest::Install, BEFORE Cmd::Install

    // ---- SAVE_POINT (coop_cmd's session command C_SAVE_POINT, co save) -----------------------------------------------
    // The quick save (name == nullptr) or the profile's slot `name`, now, at the command stage of level tick `tick`,
    // as `player` (the host). Game thread, a level running. false = not done (the reason is in the log).
    bool SavePoint(const char* name, uint32_t tick, int player);
    // WP-40 (test, "co modal menusave KEY"): the game's save of the profile's slot `key` as the Esc menu's "Save" calls it
    // (0x00511340 with the menu's return address) - everything after the menu's click. Game thread, a level running.
    bool MenuSaveTest(const char* key, char* err, size_t errSize);

    // ---- loads (SYNC, WP-22) ---------------------------------------------------------------------------------------
    enum class Where { Level, Menu };
    // A load of the profile's slot `key` (a file in its folder): in a level at the end of the next loop pass, in the
    // main menu as its result. hold: the tick stays held after it until Go(). Any thread; false = refused (why in `err`).
    bool RequestLoad(const char* key, bool hold, char* err, size_t errSize);
    void Go();
    struct LoadInfo {
        uint32_t serial;        // loads seen by this module since the start (0 = none)
        char     file[96];      // the slot's key
        uint32_t size, crc;
        bool     inPlace, mine; // in place (the same RHGame) / requested by this module
        bool     h0Valid;
        bool     h0Tried;       // WP-LAN-2: H0 was attempted (h0Valid false + h0Tried = it FAILED, not: still to come)
        char     h0Why[40];     // WP-LAN-2: why it failed (the mod's language, ASCII upper case - the status line), "" = taken
        uint64_t h0Total, h0Core, h0Camera;
        uint32_t h0Tick;        // the level tick H0 was taken before
        float    sessionCam[2], localCam[2];
        // WP-22
        char     path[260];     // the file as the game opened it (relative to the working directory)
        uint32_t level;         // the level id of its header (+8)
        bool     ok;            // the game's load said yes
        float    zoomBefore, zoomAfter;   // the local zoom before the load and after it (in place: the player's back)
        double   doneMs;        // QPC milliseconds when the load ended
    };
    bool LastLoad(LoadInfo& out);

    // ---- SYNC (WP-22, docs\COOP_PLAN.md §3.5) ------------------------------------------------------------------------
    // The slot every SYNC file goes into: "CoopSync" in the profile's folder of the CO-OP save folder (never the player's).
    constexpr const char* kSyncSlot = "CoopSync";
    // Its path (relative, as the game opens it). false when the save folder is not the co-op one or no profile is known
    // (a file from the network is then not written anywhere). Game thread.
    bool SyncFilePath(char* out, size_t size, char* err, size_t errSize);
    // Host: a SYNC from the state now - at the end of the next loop pass in a level the state is saved as "CoopSync"
    // (SAVE_POINT, the world's translator) and loaded in place, so the host's state is "after loading its file" (§3.5).
    // Any thread; false = refused (no level / a save or load waits).
    bool RequestResync(char* err, size_t errSize);
    bool ResyncPending();
    // Client: the SYNC's file was stored - load it (in a level at the end of the next pass, in the main menu as its result).
    // A request of the same slot that waits already is kept. Any thread.
    bool RequestSyncLoad(char* err, size_t errSize);

    // ---- the profile's fields (§2.17) -----------------------------------------------------------------------------------
    struct ProfileFields { bool has1C, has51, has53; uint32_t v1C; uint8_t v51, v53; };
    bool InsertProfile(const ProfileFields& f);     // game thread or the harness's; the profile's own values kept
    void RestoreProfile();

    void Describe(char* out, size_t size);          // "co sync"

    // WP-LAN-1 (coop_lan): the game's main menu is up (its object alive; a dialog of it may be open) and no level runs.
    // Game thread.
    bool MainMenuUp();
}
#endif
