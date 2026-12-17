#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The command phase's view of the world (docs\COOP_PLAN.md §3.2, §3.3, §4.1 items 9, 11, 13, §4.4; WP-11b; notes
// docs\coop\WP-11b.md).
//
// A command (coop_cmd) brings its own view block - camera, zoom, viewport, E+0x6C, the world point under the pointer
// (WP-10a) - and is executed in the tick on every machine; what the receiver's LAST FRAME left in the engine must
// not change its outcome. This module puts the world into the state the frame would leave on every machine:
//   * the DRAW LIST E+0x48F8 (begin +0x48FC, end +0x4900) is built again at the start of the command phase (stage
//     300 kDrawList) with the game's own 0x004D1D00 (thiscall(E), ret; it sorts the master list E+0x49D8 by the depth
//     [S+0x1C4] and the id, then merges the effects E+0x4998) - from the true positions: the click's hit test
//     0x004CCAD0 / "element at the point" 0x004C7D80 walk this list (WP-30a §4, WP-11a §5.2). The game builds it only
//     while drawing; a machine whose last frame came before the last change of the world (a load, PostInitialize, a
//     tick without a frame) would have another list, with freed elements in it. Again after a dialog loop inside a
//     phase (its frames rebuilt it from the state in the middle of the phase - now from the same state everywhere);
//   * MOTIONSMOOTH's overrides (the mod's in-between positions, src\motion_smooth.cpp: the world position and the
//     draw anchor S+0x1C / +0x20 the hit test reads) are put back before that, if a frame was cut short and left them
//     (the guard: MotionSmooth::CoopRestorePending, a WP-INT function of the co-op build);
//   * the VOLATILE FIELDS of the elements (the move flags +0x70 / +0x71, the hover marks +0x92 / +0xA0 / +0xA4) are
//     coop_det's part (stage 400 before coop_cmd; the snapshot at 700): the hover the command phase sees is the
//     simulation's, not what the receiver's pointer hovered in its last frame. The target under the pointer itself is
//     computed in the command from the command's world point (coop_cmd's ScreenToWorld answer) on this list.
//
// Test (laboratory; "co view ..." and in test mode SHERWOODFIX_COOP_VIEW="tokens" at the process's start):
//   co view                      the state and the counters
//   co view fix on|off           all three (draw list, MotionSmooth guard, volatile fields) - off = WP-10a/11a as was
//   co view drawlist|guard|volatile|arrows|hudmask on|off   (1.4.4: arrows = an arrow's flight flag in coop_det's volatile
//                                fields; hudmask = another player's armed action not marked on the HUD)
//   co view fault none|drawlist|flags|cutframe[,..]   receiver-only faults at the start of every command phase, BEFORE
//                                the fixes - what a missing or broken frame would leave: drawlist = the draw list empty
//                                (no frame since the elements came), flags = the party's move flags zeroed (a drawing
//                                that zeroed them), cutframe = MotionSmooth's overrides applied (alpha 0.5) and left
//                                (a frame cut short without its restore)
//   co view poke T|off           after the session's tick T hero 1 of the party gets a pending move (+0x70 = 1, +0x74 =
//                                his position + 12 px on x) - what the game's own setters do (0x00496DCA) - applied by
//                                his Live in the next tick (0x00464230)
//   co viewhelp
//   tokens of SHERWOODFIX_COOP_VIEW: fix=on|off drawlist=on|off guard=on|off volatile=on|off arrows=on|off hudmask=on|off
//                                fault=a,b poke=T
// Test sessions: the module sees "co rec NAME" / "co play NAME [TAG]" / "co stop" of coop_test (asked before it,
// answers nothing) and writes <game>\tools\out\harness\coop_<s>_<tag>_view.txt (the counters, and a line per tick in
// which a list differed, an override was put back, a move flag was put back or zeroed, a fault or the poke acted).
//
// No hook. Tick stages: 300 kDrawList "before" (guard, draw list; faults first), 450 "before" (the command phase's
// log line: what coop_det put back), 690 "after" (the poke, before coop_det's snapshot at 700). Dialog observer
// (coop_cmd): the draw list rebuilt after a dialog loop inside a phase. Loop pass 610: the session's file.
//
// PLAYER VIEWS (WP-31a, docs\COOP_PLAN.md §3.2 "WIDOK GRACZA p", §5.3): every player has his own SELECTION and his own
// copy of the engine's input fields F; the simulation's selection (E+0x49F8, in the hash and in the save) is their UNION.
//   * the selection list E+0x49F8 is the game's std::list (+4 the head node {next, prev, hero}, +8 the count; +0xC .. +0x20
//     its cursor and last search). Its nodes are the game's (12 bytes, operator new 0x006428B5 / delete 0x0064158F); a view
//     LINKS a subset of them into the head: player p's view his nodes in his order, the world's (the tick, a load,
//     PostInitialize, a save, a full hash) every owner's in the order players 0..3, then "nobody's" (heroes selected by the
//     logic or by a load - free for every player, §12 to confirm item 4). Nothing is allocated here; a relink sets the
//     cursor dirty (+0x10 = 1), so an index walk of the game recomputes it from the head. A hero belongs to one owner (the
//     lock table, WP-32: coop_lock's filter keeps a player from selecting a hero another player holds); should a player's
//     list still hold one (a path past the filter), he stays the holder's and the new node goes - logged as a conflict;
//   * F (§3.2: +0x71..+0x74, the frame +0x78..+0x87, dragging +0x88..+0x93, the zone +0xC4..+0xCF, the cone +0xD4,
//     +0x4718, the armed action +0x471A..+0x4727, the two-click action +0x4D85, +0x4D88..+0x4D97; not E+0x6C, which coop_cmd
//     sets for a command, and not the session camera's +0xD8 / +0x4719) is kept per player and for the world; the LIVE
//     view (between the ticks: drawing, live input) has the local player's selection and a working copy of his F, which
//     the drawing may change - never taken back. After a load every F is the file's, canonical (the fields the load
//     derives from the local pointer, and those the drawing writes, zero) and every selected hero is nobody's.
// The translator objects (the pair [0x006C0C4C] / E+0x68) stay coop_cmd's; a view is the selection and F only.
namespace Coop::View {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Trap::Install, BEFORE Cmd::Install

    // The draw list built again now (game thread, a level running): false when it could not be (no engine, the
    // function's bytes not the expected ones). WP-13: after a load / PostInitialize.
    bool RebuildDrawList(const char* why);
    void Describe(char* out, size_t size);   // "co view"

    // ---- player views (WP-31a; game thread) -------------------------------------------------------------------------
    constexpr int kNone = -1, kWorld = 4, kLive = 5, kNobody = 6;
                                                       // view ids: 0..3 a player's, kWorld the union + the world's F,
                                                       // kLive the local player's selection + the working copy of his F,
                                                       // kNobody the heroes nobody holds + the world's F (the logic's
                                                       // events about such a hero in the world's phases)
    void PlayersBegin(uint8_t* engine);                // coop_cmd: a new RHGame's engine - the views wait for adoption
    void PlayersEnd(uint8_t* engine);                  // coop_cmd: RHGame ends - the union back (the game frees its nodes)
    // 1.4.4 (docs\coop\NET2.md): around a frame of the game (Coop::OnRenderFrame from timing.cpp): the checked action buttons
    // on the panels of the heroes ANOTHER player holds are drawn unchecked (the game's 0x005169F0), every byte back after it
    void HudMask(bool begin);
    void SetHudMaskOn(bool on);                        // test: co view hudmask on|off (SHERWOODFIX_COOP_VIEW hudmask=off)
    bool HudMaskOn();
    void HudMaskCounters(uint32_t& frames, uint32_t& masked, uint32_t& faults);
    void PlayersReset(uint8_t* engine, const char* why);   // coop_sync, after a load (the world's view in): all anew
    int  Current();                                    // the view in the engine now (kNone: none adopted yet)
    void Enter(uint8_t* engine, int view);             // the current view captured into its store, `view` in
    int  HolderOf(uint8_t* engine, uint32_t hero);     // the player who holds the hero now (-1: nobody)
    int  Held(int player, uint32_t* heroes, int max);  // a player's heroes (pointers) in his order, as last captured
                                                       // (player 4 = nobody's)
    // WP-32 (coop_lock): the owners re-assigned - every hero of the union (the engine's list in the world's view) goes to
    // owner(hero) (0..3; anything else: nobody's), asked for every hero BEFORE anything changes (HolderOf answers the old
    // table); the union relinked in the owners' order; the view that was in comes back. -1: the views cannot (no level).
    using OwnerFn = int (*)(uint32_t hero, const void* ctx);
    int  Reassign(uint8_t* engine, OwnerFn owner, const void* ctx);
    // WP-32: the owners brought up to date with the engine's list now, the view kept (stage 650: what the tick's logic did)
    void Reconcile(uint8_t* engine);
    // a view for a scope - the previous one back at its end (nested scopes; one already in changes nothing)
    class Scope {
    public:
        Scope(uint8_t* engine, int view);
        ~Scope();
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    private:
        uint8_t* e_;
        int prev_;
    };
    // §9 item 18: the drawing's selection-frame function 0x004D0400 (called by the drawing while E+0x72 / +0x73 is set)
    // is a one-frame effect on F that the next command reads - a selected hero fights: the frame cancelled (+0x72 = +0x73
    // = 0); else the frame big enough (|+0x80 - +0x78|^2 > [0x006775C4]): +0x74 = 1, which makes the release a frame
    // selection. After every tick it is applied here to every player's F, in his view (`fighting` = 0x004E1890 on the
    // selection in the engine). Returns the players it changed (a bit each).
    unsigned FrameEffect(uint8_t* engine, bool (*fighting)(uint8_t* engine));
    // test / evidence: the owners' selections (element ids) when they changed since the last call -> true and a line
    bool ViewsChanged(char* out, size_t size);
    void DescribePlayers(char* out, size_t size);      // "co views"
}
#endif
