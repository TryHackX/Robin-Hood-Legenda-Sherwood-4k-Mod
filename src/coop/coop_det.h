#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The determinism layer (docs\COOP_PLAN.md §2.8, §2.9, §2.11, §2.12, §4.1; WP-10b; notes docs\coop\WP-10b.md).
//
// What keeps the simulation the same in every replay and on every machine, besides the commands themselves:
//   * the RNG FIREWALL. The game's only generator is the CRT's rand() 0x00642A7D (state = holdrand of the calling
//     thread). In the co-op process it serves the simulation only: on the game's thread, in the four phases
//     (Ctx::Command, Tick, Load, PostInit) and there not to the sound code 0x005A6000..0x005B5800. Everything else on
//     the game's thread (drawing, the sound update, menus, the loop of a dialog - Coop::OnDialog puts the context to
//     Live for it) draws from a LOCAL generator of this module; other threads keep their own CRT state as in the
//     game. srand 0x00642A70 always seeds the shared state (only the game's start and the AI's static Serialize
//     0x004148B0 call it);
//   * the SESSION SEED: SetSessionSeed() puts it into the shared state (today at a test session's tick 0, see
//     coop_hash; later SYNC_GO, WP-22);
//   * time() for the save's seed: the call 0x00414AB8 (0x004148B0, the save branch) gets the current shared state
//     instead of the clock - the srand(seed) right after it changes nothing, and loading the file puts back exactly
//     that state (§4.1 item 3). Hooked at time 0x00642A9F and filtered by the return address 0x00414ABD; the game's
//     start (0x0040A29B) keeps the clock;
//   * the x87 control word 0x027F at the entry of every phase (§2.8, §4.1 item 17): at the command stage, at the
//     tick's entry, after a dialog loop inside a phase, and through PhaseEnter() for loading / PostInitialize (WP-13).
//     What the word was before is measured (co det); a word other than 0x027F found between the phases is put back
//     at the end of the tick attempt;
//   * the PATH THREAD synchronised with the tick (§2.11, §4.1 items 7-8): after every order (0x005532A0) and every
//     start of the thread (0x005546E0) - and before 0x005532A0 and at the entry of the command phase - the game's
//     thread waits until the path thread is not computing (state [0x006C0D40] not 2 / 4; 5 s at most, then a log line).
//     0x005532A0 gets a view rectangle that is not valid (+0x10 = 0): every waiting request gets class 3, the order
//     of the requests does not depend on the camera;
//   * the ZOOM FLAGS [E+0x4790] / [E+0x4791] at 0 during o_EngineTick (§2.12, §4.1 item 5): the world does not stop
//     while the zoom is animated; back after it (and around a dialog loop opened in the tick);
//   * the guards' HEARING (§2.9, §4.1 item 33, §12 default 14): the ambient noise of an NPC 0x0048A830 counts no
//     sound source - the variant "a constant": no source registered, the NPC's noise only decays (the game's own
//     decay code; what the game gives without registered sources, e.g. with its sound off). The sources' list is
//     hidden for the call in every context (the drawing calls it too, 0x004D4C81). "co noise game" = the original
//     (for the measurement A1.4 of WP-12);
//   * VOICE LINES with an owner (0x005A8B70, a guard's "Hm?"): the sound module tells the owner that the line is over
//     (owner->vtbl[0x9C], the soldier's 0x0048ED90 puts its AI state back to 0x79) from its update in the loop pass,
//     when timeGetTime says so - real time, live context (found by A1.1 at SHERWOODFIX_TICKMS=5: the state lasted 22
//     ticks at 40 ms, 127 at 5 ms). The game with its sound off calls the handler at once (0x005A8CE9); the co-op
//     process always does that for the logic, the line is still played for the ear (without an owner: no call back).
//     "co voice game" = the original.
// Hooks (Coop::HookGame; prologues read from Game.exe with tools\fninfo.py on 2026-11-30; owner coop_det):
//   0x00642A7D  rand                  cdecl() -> int              E8 B1 2E 00 00 8B 48 14 69 C9 FD 43 03 00
//   0x00642A70  srand                 cdecl(unsigned)             E8 BE 2E 00 00 8B 4C 24 04 89 48 14 C3
//   0x00642A9F  time                  cdecl(time_t*) -> time_t    55 8B EC 81 EC CC 00 00 00   (only the call 0x00414AB8)
//   0x005532A0  path step             thiscall(mgr, a, b, rect), ret 0xC -> al   83 EC 18 A1 40 0D 6C 00 53 25 FF 00 00 00
//   0x005546E0  path thread start     thiscall(this), ret -> al   56 8B F1 8B 46 18 85 C0 75 09 C6 05 40 0D 6C 00
//   0x0048A830  NPC ambient noise     thiscall(npc), ret -> ax    83 EC 10 56 8B F1 8D 4C 24 08 E8 51 96 18 00
//   0x005A8B70  voice line with an owner  thiscall(snd, a1..a5, owner), ret 0x18   64 A1 00 00 00 00 6A FF 68 D8 E1 66 00 50 64 89
//   * the VOLATILE FIELDS (WP-11b; §4.1 items 9 and 13; docs\coop\WP-11b.md): element fields the game's DRAWING
//     writes between the ticks - the move flags +0x70 / +0x71 (pending moves: +0x74 position / +0x80 path target,
//     applied and cleared by the tick's 0x00464230 in the element's Live; zeroed by the draw of a PC 0x004917E9 /
//     an NPC or soldier 0x00486AE9 when [el+0x12] = 0) and the hover marks +0x92, +0xA0 (u32), +0xA4 (u16) (the
//     hover 0x004DD410 from drawing, at the LOCAL pointer; only drawing reads them, +0xA0 / +0xA4 go into the save
//     file). After every tick (stage 700) they are SNAPSHOT; before the command phase (stage 400, before coop_cmd's)
//     the snapshot is PUT BACK and then the one effect a frame of the game has on them is applied: the move flags of
//     a human the frame would draw with [el+0x12] = 0 (draw slot +0x24 = 0x00491570 or 0x00486A80, in the draw list
//     coop_view rebuilt at stage 300) are zeroed. The command phase and the tick so see the same values on every
//     machine whatever frames it drew (none, one, many, a dialog's), and the same as the single-player game, which
//     always draws at least one frame between two ticks (RHGame::Run 0x0050FEE6 -> 0x0050FF05). Around a dialog loop
//     opened inside a phase the phase's values are kept and put back after it (+ the frame's effect).
//     1.4.4 (docs\coop\NET2.md): and an ARROW's flight flag [el+0x12] (vtable 0x00678288, draw slot +0x24 = 0x004A6CB0):
//     the arrow's DRAW stops it (0x004A6CF7: [el+0x12] = 0) when [el+0x12] == 1, [el+0x140] <= 0 and its previous
//     position S+0x2C..+0x34 equals its position S+0x10..+0x18 - one tick after it lands, when the tick's 0x004B8331
//     has copied the position over. MotionSmooth draws a tick's own frame at the PREVIOUS tick's position when the
//     frame comes before the tick's ideal start (alpha 0, timing.cpp MotionAlpha): in the landing tick the arrow then
//     "has not moved" and that machine stops it a tick early (its S+0x2C stays the point before the target, the
//     other machine's is the target) - the divergences of 2026-12-10 and 2026-12-17 at the range of mission HA. Now
//     the flag is snapshot and put back with the rest; the frame's effect applies the draw's rule to the TRUE positions.
//     A tick without a frame before it (a catch-up) no longer keeps an arrow flying either.
// Tick stages: 400 (registered before coop_cmd's: the command phase follows - x87 word, path thread idle, the
// volatile fields put back), 500 kTickEnter (x87 word, zoom flags 0, path thread idle), 700 kTickLeave (zoom flags
// back, the volatile fields' snapshot), 995 (the live x87 word back, if it was another). Dialog observer (coop_cmd):
// zoom flags, the x87 word and the volatile fields around a dialog loop.
namespace Coop::Det {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), BEFORE Cmd::Install

    // ---- the shared generator ---------------------------------------------------------------------------------
    uint32_t SharedState();                  // holdrand of the game's thread (0 before its first rand / srand)
    void     SetSessionSeed(uint32_t seed);  // game thread: the shared state = seed (an epoch / a test session starts)
    uint32_t SessionSeed();                  // the seed SetSessionSeed() is called with by coop_hash (co seed X)
    // A sink for every rand() of the game's thread during a test session (coop_hash writes coop_<s>_<tag>_rand.txt):
    // ctx = 'c' / 't' / 'l' / 'p' for the shared generator (command, tick, load, PostInitialize), 'S' / 'R' / 'L' for
    // the local one (sound code in a phase, Live inside RenderFrame, Live elsewhere) - the local ones only with
    // `local`. nullptr = none.
    using RandSink = void (*)(char ctx, uint32_t caller, int value);
    void SetRandSink(RandSink fn, bool local);

    // ---- phases of other modules (WP-13: loading, PostInitialize) ---------------------------------------------
    void PhaseEnter(Ctx phase);    // x87 word 0x027F (measured), the path thread idle
    void PhaseLeave(Ctx phase);    // the live x87 word back, if it was another

    // ---- counters (since the process started; coop_hash takes differences) -------------------------------------
    struct Stats {
        uint64_t shared[4];        // shared-generator calls: Command, Tick, Load, PostInit
        uint64_t soundInPhase;     // phase calls from the sound code -> local generator
        uint64_t liveRender;       // Live context inside RenderFrame -> local
        uint64_t liveOther;        // Live context elsewhere (menus, sound update, dialog loops ...) -> local
        uint64_t otherThread;      // other threads -> their own CRT state
        uint32_t srandCalls;       // srand on the game's thread (start, saves, loads)
        uint32_t saveSeeds;        // time() of the save's seed answered with the shared state
        uint32_t pathSteps, pathStarts, pathWaits, pathTimeouts;
        uint64_t pathWaitUs, pathWaitMaxUs;
        uint32_t zoomTicks;        // ticks whose zoom flags were set and went to 0 for o_EngineTick
        uint32_t zoomByTick;       // ticks that set the flags themselves (kept)
        uint32_t noisePhase, noiseLive;       // ambient-noise calls in a phase / in Live (drawing)
        uint32_t cwEntries, cwForced;         // phase entries; of those with a word other than 0x027F
        uint16_t cwLast;                      // the word met at the last entry
        uint32_t voicesPhase, voicesLive;     // voice lines with an owner ended at once (in a phase / in Live)
        uint32_t loads;                       // srand of a load (0x00414B4C with a seed from the file)
        uint32_t liveAfterLoad;               // live-context rand() (not the sound code) since the last load's srand -
                                              // draws a load makes after its seed (WP-13: the phase "loading")
    };
    const Stats& Counters();
    uint64_t SharedTotal();                  // shared[0] + .. + shared[3]
    bool     NoiseHookOn();
    void     Describe(char* out, size_t size);   // "co det"
    // the census of rand() (kind, caller, count) -> <game>\tools\out\harness\coop_<session>_<tag>_census.txt
    bool     WriteCensus(const char* session, const char* tag);

    // ---- the volatile fields (WP-11b) ------------------------------------------------------------------------
    struct VolatileStats {
        uint32_t snapshots, restores;
        uint32_t noSnapshot;            // command phases without a valid snapshot (a level's first, after a load)
        uint32_t missing;               // snapshot entries whose element was gone (or had another id)
        uint32_t changed70, changed71, changed92, changedA0, changedA4;   // values put back that differed (drawing)
        uint32_t changedAim;            // WP-31b: a human's aim the drawing's action preview wrote (face, animation, +0x13C / +0x148)
        uint32_t frameZeroed;           // move flags zeroed as the game's frame does
        uint32_t dialogSaves, dialogRestores, dialogSkipped;
        uint32_t lastFlags, lastHover, lastZeroed, lastMissing;          // of the last command phase
        int      elements;              // in the last snapshot
        // 1.4.4: arrows
        uint32_t changedArrow;          // arrows' flight flags put back (a frame stopped them)
        uint32_t frameArrows;           // arrows stopped as the game's frame does (the true positions)
        uint32_t arrowEarly;            // of those put back: still flying by the true positions - a frame stopped them early
        uint32_t lastArrows, lastEarly; // of the last command phase
    };
    const VolatileStats& Volatile();
    void SetVolatileOn(bool on);        // test (coop_view: co view volatile off) - off: as the drawing left them
    bool VolatileOn();
    void SetArrowsOn(bool on);          // test (coop_view: co view arrows off) - off: the arrows' flags as the drawing left them
    bool ArrowsOn();
    // a snapshot now, on the game's thread (WP-13: right after a load / PostInitialize, before any frame is drawn,
    // so that the level's first command phase gets the file's values instead of what the first frames left)
    void VolatileSnapshot(const char* why);

    // ---- the hover outline in the drawing (1.4.2) --------------------------------------------------------------
    // The outline of a character under the pointer is a ONE-FRAME mark: the hover 0x004DD410 sets +0x92 = 1 (+0xA0 the
    // colour's index, +0xA4 the width) and the element's draw clears +0x92 after drawing it (PC 0x00491547, NPC
    // 0x00486DF9). The command phase's hovers (FramePreviews of every player with an armed action, ClickPreview) set
    // marks the snapshot of stage 700 kept and stage 400 put back - so the first frame after EVERY tick drew the
    // outline of whatever another player's armed action pointed at, and the frames after it did not: an endless
    // flicker. Now, after the snapshot (stage 700), +0x92 is cleared for the drawing (the next phase still gets the
    // snapshot's values); the drawing shows only this machine's marks: the live hover's (no action armed) and, in an
    // action's mode (the live hover is not run - coop_cmd's Hook_Hover), the marks the LOCAL player's own preview set in
    // the last command phase, applied in every frame.
    void LocalMarksBegin();             // coop_cmd: before the local player's frame preview hover (command phase)
    void LocalMarksEnd();               // ... and after it: what it marked becomes the local player's marks
    void ApplyLocalMarks();             // coop_cmd: a frame's hover not run in an action's mode - the local marks instead
    void ClearLocalMarks();             // the local player has no armed action any more
}
#endif
