# NET2 - the second co-op game over the internet (2026-12-17), release 1.4.4

The same two players and settings as NET1 (2560x1440, the HD view, SmoothMotion, the smooth zoom), both on 1.4.3, about
two hours: mission 1 (HA), the camp and the level SA. Three reports, one more thing found in the logs and one in the lab:

| # | Report | Cause | 1.4.4 |
|---|--------|-------|-------|
| A | The game still re-synchronises now and then (`ROZJAZD STANU - GOSPODARZ SYNCHRONIZUJE GRE`) | A landing arrow stopped by the drawing a tick early on one PC (below) | the arrow's flight flag in coop_det's volatile fields |
| B | Sometimes the camera jerks (no longer dropping the selection) | Every jerk is a re-synchronisation (the host's save, both loads, the camera put back) | goes with A |
| C | When one player arms an action (the bow, the fist), the other sees it on the cards at the bottom | The armed action checks its button on the hero's card; the card is the simulation's, so it is checked on every PC | the other player's checked buttons drawn unchecked |
| D | (the logs) Now and then the other PC waits 5 to 22 s | A player's game stops while its window is in the background | where it stops is logged |
| E | (the lab) The partner's game fails when the host ends the session while both have an action armed | The partner, alone as player 0, got the host's translator (the bow armed) for its own hero | its own translator and pointer go with it |

## A - the cause
**The captures** (`coop\coop_div_e<E>_t<T>_p<P>_ring.txt` / `_census.txt` of both PCs): 40 SYNCs; in mission HA the first
four diverged 444 / 338 / 333 / 300 ticks after their SYNC, in SA every few hundred ticks. In every census of HA only one
sprite differed - a NEW projectile (elements 159, 162, 169), at the target of the archery range (2177, 1152.75, 236.38):
its previous position `S+0x2C..0x34` (and its projection `S+0x40/0x44`) was the point before the target (2148, 1171.5,
244.25) at the host, the target itself at the partner. These are the very fields of NET1 #2 (2026-12-10). The x87 maths
of 1.4.3 was not their cause.

**The arrow's life** (Game.exe, vtable `0x00678288`):
- the tick (`0x004B8323`, from the element update `0x00471B63`): while `[el+0x12]` (flying) is 1, the previous position
  becomes the position (`0x004B8331`), then the arrow moves;
- the DRAW (slot `+0x24` = `0x004A6CB0`, called for every element of the draw list by `0x004D121D`): when `[el+0x12]` is
  1, `[el+0x140]` <= 0 (landed) and the previous position equals the position (three `fcomp`), it sets `[el+0x12] = 0`
  (`0x004A6CF7`) - the arrow stops one tick after landing, in the first frame after the tick that copied the position over.

So a simulation flag changes in the drawing. Two ways for the PCs to differ:
1. **MotionSmooth** draws a tick's own frame at the PREVIOUS tick's position when the frame comes before the tick's ideal
   start (`MotionAlpha` gives 0; the co-op pacer moves the ideal start, and a mouse move delays the pass). In the landing
   tick the arrow then "has not moved": the draw stops it a tick early and its `S+0x2C` keeps the point before the
   target. That PC alone differs - the host in all three HA captures, and every first differing tick of the rings carried
   a pointer move of the host.
2. A tick with no frame before it (a catch-up) keeps a landed arrow flying for one more tick on that PC.

**Reproduced** in the lab: fixture `F1S` (F1's mission start `Restart` as the slot `HAStart`; `coop_lab.ps1 -CloseDialog`
now closes the script's window when it opens before the epoch's `co ls`), the archers shoot at ticks ~440 and ~1240. The
lab's hidden instances draw no extra frames and so never smooth; the test switch `SHERWOODFIX_SMOOTH_ALPHA0=1` (test mode
only, `timing.cpp`) draws every tick's own frame at alpha 0. Write traps on the new arrow (`f1_rangetrap.pscn`):
only the tick's `0x004B8331` writes `S+0x2C`; the frame reads it at `0x004A6CD0`.

## A - the fix (coop_det, the volatile fields)
The arrow's flight flag joins the volatile fields (WP-11b): snapshot after every tick (stage 700), put back before the
command phase (stage 400), then the frame's effect - the draw's rule on the TRUE positions (MotionSmooth's overrides are
back since stage 300) for the arrows of the draw list. Every PC stops an arrow in the same tick, the same as the
single-player game with a frame between the ticks. Only when the 75 bytes of the rule at `0x004A6CB0` are the ones read
(otherwise a warning, nothing touched). An arrow a frame stopped early and the tick keeps flying is logged ("... stopped a
tick early ... flies on"). Test switch: `co view arrows on|off` (token `arrows=off`). Protocol 12.

## C - the fix (coop_view, drawing only)
Arming checks the action's button (`0x005169F0`: `+0xCC` = 1, the look `+0x7C` 6 -> 9 - the green marks) on the card
`[pc+0x4EC]` (buttons `+0x344` / `+0x42C` / `+0x514`, vtable `0x0067A3D0`) in the command phase, on every PC (RHGame's
handlers run for every player, WP-31b §4 item 2). A dump of the card before and after the host armed the bow
(`co paneldump`, `f2_paneldump.pscn`): the same four bytes changed on both PCs. Now around every frame
(`Coop::OnRenderFrame` from `timing.cpp`, the backdrop of a dialog too) the checked buttons of the heroes ANOTHER player
holds are unchecked by the game's own function and get all 0xE8 bytes back right after the frame; the tick never sees it.
Test switch: `co view hudmask on|off`.

## D - a game stopping in the background (not fixed yet: logged)
The other stalls of the game ("has waited N ms for the frame of player(s) X", the other PC waiting) were not repairs:
a player's window was in the background (Alt+Tab, another window clicked) and that player's game stopped for the whole
time, although co-op keeps the game's active flag at 1 there (WP-40b, "the game runs on in the background" logged
every time). Both PCs, 8 times: the partner 9.6 and 9.9 s, the host 4.9 / 4.8 / 6.7 / 9.2 / 15.1 / 21.7 s; the
`Perf` line after it has one tick whose work lasted exactly the time in the background, outside the present (`Flip`),
the drawing and the sound. Other stays in the background of 2 to 254 s ran on at 25 ticks/s (and with the Esc menu
open the level ticks on under it - its `max` is the dialog's time, not a stop). The game's own waits (GetMessage at
`0x005E1418`, called from `0x005101DB`, `0x0052354E`, `0x0052FD0B`, `0x0053C592`, `0x005E2B2B/6D`) all need the flag
at 0, and the only writes of 0 in the background need `IsIconic`, which the borderless window answers "no" - so the
stop is elsewhere. Not reproduced: the lab's hidden windows have no foreground to lose. 1.4.4 logs where it stands:
the watchdog now also reports a co-op game in the background (`WindowManager::CoopHeldActive`) silent for 3 s - the
main thread's EIP and stack - and every drawn frame counts as a sign of life (a dialog's loop has no pacer).

## E - the partner's game failing when the host leaves (since 1.4.0, fixed)
Found by the HUD tests (`f2_hudmask*`): the host ended the session with Robin's bow armed, the partner with Sly's first
action armed. The partner plays on alone as player 0 (WP-43) - and failed at once: `ACCESS_VIOLATION` reading
`0x00000004` at `0x0045007C` (`[pc+0x258]` = 0: Sly has no bow), from the frame's preview of player 0 (`FramePreviews`:
the hover and the action mode's aim `0x004C9DA0` with each player's translator, pointer and selection). Player 0's
translator was still the HOST's (mode 1, the bow) while player 0's selection was now the partner's hero (coop_lock
`EpochBegins` moves it). The same with the 1.4.3 release (`f2_hostleave.pscn`). 1.4.4: when this machine's player gets
a new number without the network, `Cmd::RenumberPlayer` swaps the translators, pointers and fight flags of the two
numbers and the old number's pointer previews nothing any more. Checked: `f2_hostleave` (no fault, the partner's
translator kept mode 20), `f2_hostleave2.pscn` (the host leaves with `co leave` at tick 200; the partner alone fires
Sly's action, takes Robin - free, the bow still armed - and shoots: 300 ticks, no fault).

## Lab checks (2026-12-17, build `tools\out\coop\net2\`)
| Run | What | Result |
|-----|------|--------|
| `ao1` | `F1S`, `f1_range`, the client at alpha 0, `arrows=off` | DIVERGENCE at ticks 444 and 1244; the client's arrow 159 kept `S+0x2C` = (2148, 1171.5, 244.25) - the game's signature |
| `ao2` | the same with the fix | PASS, light and core equal in 1735 ticks; the client logged arrows 159 and 160 put back |
| `ca1` | the camp (`F3`), the client at alpha 0 | equal (no arrow flies there) |
| `sa1` | level SA (`F5`: a copy of the players' quick save), the client at alpha 0 | equal in 1600 ticks (no fight, no arrow) |
| `hm1` | `F2`, `f2_hudmask`: the host arms Robin's bow, the client Sly's action | the bow's marks only at the host (also after the client armed); 142 / 79 buttons masked, no fault |
| `hm2` | `f2_hudmask2`, the mask off: both cards dumped after each arming | the client's arming leaves Robin's button checked on both PCs (the marks are the shared card's) |

The release build (`tools\out\coop\net2\final_checks.ps1`, the full hash every tick, strict verdicts):

| Run | What | Result |
|-----|------|--------|
| `q2`-`q5` | the regressions of 1.4.2: `f2_two`, `f2_act`, `f2_lock`, `f2_marks` | PASS (2750 / 2744 / 1352 / 777 ticks) |
| `q8` | `f2_focus`: each player ~6 s in the background | PASS (1044 ticks); the game ran on, no watchdog report |
| `q6` / `q7` | `F1S`, `f1_range`, the client at alpha 0: the arrows' fix on / off | PASS (1738 ticks) / 8 differing hashes, as it must |
| `hv1` / `hv2` | `f2_hostleave` (E) with the 1.4.3 release / 1.4.4 | 1.4.3: the partner fails at `0x0045007C`; 1.4.4: no fault |
| `hv3` | `f2_hostleave2`: the host leaves at tick 200, the partner plays on | no fault in 300 ticks alone (its own action, then Robin's bow) |
| `ls1` | `f2_lock_sync`: a disconnect and the hero locks (WP-32) | the partner keeps 273, 274 as player 0, the host takes 273; no fault |
