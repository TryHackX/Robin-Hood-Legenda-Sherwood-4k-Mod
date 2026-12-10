# NET1 - the first long co-op game over the internet (2026-12-10) and release 1.4.2

Two players, both at 2560x1440 with the HD view, the smooth zoom and the menu zoom; about an hour (missions 1 and 2, the
Sherwood camp). Nine reports; what each was, what 1.4.2 changed, how it was checked.

| # | Report | Cause | 1.4.2 |
|---|--------|-------|-------|
| 1 | Characters (heroes, soldiers, stunned or dead) blink in a loop with a coloured outline | The hover outline (element `+0x92`, colour `+0xA0`, width `+0xA4`) is set by the game's hover pass, which in co-op runs in every player's command phase (the preview of a command, with that player's pointer) and in the tick; the drawing between ticks showed whichever phase set it last | `coop_det`: after the tick (stage 700, after the volatile snapshot) the drawing starts without the phases' outlines; the local player's preview outlines (`FramePreviews`, recorded by `LocalMarksBegin/End`) are drawn in every frame by `ApplyLocalMarks` from the live hover hook. The tick still sees the snapshot (stage 400) |
| 2 | "Desynchronisation" now and then (the game re-synchronises by itself: `ROZJAZD STANU - SYNCHRONIZUJE GRE`) | ~15 divergences in the game; the first at level tick 149 of mission 1 **with no command at all** (the ring shows n=0 up to it): a difference of the simulation itself, not of the commands. The first six were captured (`<game>\coop\coop_div_e*_p0_*`) | **Open** - needs the partner's `coop_div_*_p1_*` files; compare with `tools\coop_lan_divdiff.ps1`. Also from the friendly-fire RE: sword hits read the selection list `E+0x49F8` inside the simulation (`0x0047353D` / `0x0047354D`) - check that coop_view keeps it equal on both |
| 3 | The cursor vanished after the sound settings (Esc menu) until the next mission | The Esc menu saves the cursor flag `[0x006C12AC]` when it opens and puts it back when it closes; in co-op the world goes on under the menu, and a cutscene that began or ended under it (codes 28 / 29, `[pGame+0x19CD]`) was undone by the menu's restore | `coop_modal::CursorAfterMenu`: after the menu, the flag follows `[pGame+0x19CD]` (through `0x005F4900`) when the level ticked under the menu |
| 4 | Fist / bow / an action starts seconds late and cannot be cancelled | `NewerWaiting` held every live alignment (`AlignLive`) while a newer command of the same player waited - and every pointer move (K_TRANSLATOR cat 1 code 1) is a command | Plain pointer moves no longer count as "newer commands waiting" (`coop_cmd`, `LocalSeqWaitingAfter(seq, true)`) |
| 5 | One player switching heroes drops the other's selection and cards | A selection change runs the HUD strip's "every panel" calls (`0x0055ECB0` with flag 0, `0x0055EBC0`), which close every card - the other players' too | `coop_lock`: both hooked; in a command phase only the acting player's panels and nobody's are closed |
| 6 | The camera jumps to the other player's hero on their switch | A command's follow / move / zoom change (`0x004D90B0` and the camera block) landed in the session block and from there in every view | `coop_cam::CommandBegin/End`: another player's change stays in the session block only; the local player's own is kept as a wish and applied to the local view after the tick |
| 7 | A friendly-fire switch, live in the game | - | `coop_ff`: session value (host's `[Coop] FriendlyFire` at the epoch start, SYNC_GO flags bit 1; any player's change = `K_SESSION_REQUEST` code 3 at a tick); harm filter per `docs\coop\FRIENDLY_FIRE_RE.md`: hook A `0x00472070` (damage messages hero -> hero cancelled), hook B `0x00483070` (melee victim filter), patch C `0x004B0FB3` (a hero's net skips heroes). F10 row; `co ff [on|off]` |
| 8 | A dialog's backdrop with a black band at the right and a "see-through" glitch | Band: a backdrop without the magnified world (`HD menu: dialog start - level copied ...` without "with the magnified world") shows the engine's zoom-1.0 frame - on mission 2's level (2304 wide) the band at x >= 2304. In the host's log every Esc menu after an Alt+Tab, until the next zoom change; not reproduced in the lab (hidden windows lose no device) | `ViewZoom::FallbackView` + `NoteDialogStart`: without a world copy, the frame itself magnified as the last frame was shown (HUD corners and the hedge rows kept); the log names why the copy was missing. Test switch `SHERWOODFIX_TEST_NOWORLDCOPY=1`. The speckled backdrop of the options window (3rd screenshot) **not reproduced** |
| 9 | Both players should be able to save; quick save seemed not to work | The host's quick save did work (QuickSave / ExQuickSave in the co-op profile); the client's key and menu save were refused | `K_SESSION_REQUEST` codes 1 (quick save) and 2 (menu save): any player's request, done at one tick on every machine (`Sync::SavePoint`); the copies' names `CoopGospodarz` / `CoopGracz<N>` |

Protocol 10 (`kSessionProto`): `K_SESSION_REQUEST` (kind 5) and the friendly-fire bit in SYNC_GO - both PCs need 1.4.2.

## Lab checks (2026-12-10)
- Strict pair verdicts on F2 at 1280x720 (`tools\out\dlg_test\regress.ps1`): f2_two, f2_act, f2_lock, f2_marks - the full
  hash equal in every tick.
- HD pairs (2560x1440, UI scale 2, smooth zoom 1.9, menu zoom; INIs `tools\out\dlg_test\hdm_A.ini` / `hdm_B.ini`): the Esc
  menu's backdrop magnified at host and client (`tools\coop_scn\f2_esc_hd.pscn`), also after a focus loss
  (`f2_esc_hd2.pscn`); the fallback forced by `SHERWOODFIX_TEST_NOWORLDCOPY=1` looks like the real copy.
- Friendly fire:
  - `tools\coop_scn\f2_ff.pscn` (OFF by the host, ON by the client, OFF again): the switch changes at the same level
    tick on both machines, the strict verdict is equal in all 1543 ticks. The hooks install on both (damage, sweep, net).
  - `tools\coop_scn\ff_fight.scn` (single run on F1, OFF): the damage hook sees the fight's blows (1275 dispatcher calls,
    40 damage messages with an attacker), none cancelled - the guard's blows still hurt Robin.
  - A hero's harm to another hero was **not produced in the lab**: a throw or a shot ordered at an ally is not taken by
    the game (the click on a hero), and in `f2_ffa.pscn` Robin aimed at the soldier on the bridge but did not shoot (the
    night?). The net patch was checked against the disassembly only (`ebx` = the net, `esi` = the candidate, the skip
    to `0x004B0FE5` = the loop's next candidate). The log notes every kept hit (the first five of a kind, then every
    50th): `Coop: ff - friendly fire off: ...`.
- `co ff` was an unknown verb at first: the co-op command table held 16 modules and coop_ff was the 17th (now 32, and
  a refused registration is logged).
- The harness's `moveto` inside a dialog moves the cursor non-linearly at 2560x1440 - clicks on menu buttons there are
  unreliable (the options window was not reached).
