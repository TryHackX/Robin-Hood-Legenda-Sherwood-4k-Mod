# NET1 - the first long co-op game over the internet (2026-12-10), releases 1.4.2 and 1.4.3

Two players, both at 2560x1440 with the HD view, the smooth zoom and the menu zoom; about an hour (missions 1 and 2, the
Sherwood camp). Nine reports; what each was, what 1.4.2 changed, how it was checked.

| # | Report | Cause | 1.4.2 / 1.4.3 |
|---|--------|-------|-------|
| 1 | Characters (heroes, soldiers, stunned or dead) blink in a loop with a coloured outline | The hover outline (element `+0x92`, colour `+0xA0`, width `+0xA4`) is set by the game's hover pass, which in co-op runs in every player's command phase (the preview of a command, with that player's pointer) and in the tick; the drawing between ticks showed whichever phase set it last | `coop_det`: after the tick (stage 700, after the volatile snapshot) the drawing starts without the phases' outlines; the local player's preview outlines (`FramePreviews`, recorded by `LocalMarksBegin/End`) are drawn in every frame by `ApplyLocalMarks` from the live hover hook. The tick still sees the snapshot (stage 400) |
| 2 | "Desynchronisation" now and then (the game re-synchronises by itself: `ROZJAZD STANU - SYNCHRONIZUJE GRE`) | ~15 divergences in the game; the first at level tick 149 of mission 1 **with no command at all** (the ring shows n=0 up to it): a difference of the simulation itself, not of the commands. The first six were captured (`<game>\coop\coop_div_e*_p0_*`) | **1.4.3** - the partner's files showed the cause: the x87 sine / cosine / tangent / arc functions give other last bits on an Intel and an AMD processor; `coop_fpu` computes them in software, the same bits everywhere (below: *#2 - the cause and the fix*) |
| 3 | The cursor vanished after the sound settings (Esc menu) until the next mission | The Esc menu saves the cursor flag `[0x006C12AC]` when it opens and puts it back when it closes; in co-op the world goes on under the menu, and a cutscene that began or ended under it (codes 28 / 29, `[pGame+0x19CD]`) was undone by the menu's restore | `coop_modal::CursorAfterMenu`: after the menu, the flag follows `[pGame+0x19CD]` (through `0x005F4900`) when the level ticked under the menu |
| 4 | Fist / bow / an action starts seconds late and cannot be cancelled | `NewerWaiting` held every live alignment (`AlignLive`) while a newer command of the same player waited - and every pointer move (K_TRANSLATOR cat 1 code 1) is a command | Plain pointer moves no longer count as "newer commands waiting" (`coop_cmd`, `LocalSeqWaitingAfter(seq, true)`) |
| 5 | One player switching heroes drops the other's selection and cards | A selection change runs the HUD strip's "every panel" calls (`0x0055ECB0` with flag 0, `0x0055EBC0`), which close every card - the other players' too | `coop_lock`: both hooked; in a command phase only the acting player's panels and nobody's are closed |
| 6 | The camera jumps to the other player's hero on their switch | A command's follow / move / zoom change (`0x004D90B0` and the camera block) landed in the session block and from there in every view | `coop_cam::CommandBegin/End`: another player's change stays in the session block only; the local player's own is kept as a wish and applied to the local view after the tick |
| 7 | A friendly-fire switch, live in the game | - | `coop_ff`: session value (host's `[Coop] FriendlyFire` at the epoch start, SYNC_GO flags bit 1; any player's change = `K_SESSION_REQUEST` code 3 at a tick); harm filter per `docs\coop\FRIENDLY_FIRE_RE.md`: hook A `0x00472070` (damage messages hero -> hero cancelled), hook B `0x00483070` (melee victim filter), patch C `0x004B0FB3` (a hero's net skips heroes). F10 row; `co ff [on|off]` |
| 8 | A dialog's backdrop with a black band at the right and a "see-through" glitch | Band: a backdrop without the magnified world (`HD menu: dialog start - level copied ...` without "with the magnified world") shows the engine's zoom-1.0 frame - on mission 2's level (2304 wide) the band at x >= 2304. In the host's log every Esc menu after an Alt+Tab, until the next zoom change; not reproduced in the lab (hidden windows lose no device) | `ViewZoom::FallbackView` + `NoteDialogStart`: without a world copy, the frame itself magnified as the last frame was shown (HUD corners and the hedge rows kept); the log names why the copy was missing. Test switch `SHERWOODFIX_TEST_NOWORLDCOPY=1`. The speckled backdrop of the options window (3rd screenshot) **not reproduced** |
| 9 | Both players should be able to save; quick save seemed not to work | The host's quick save did work (QuickSave / ExQuickSave in the co-op profile); the client's key and menu save were refused | `K_SESSION_REQUEST` codes 1 (quick save) and 2 (menu save): any player's request, done at one tick on every machine (`Sync::SavePoint`); the copies' names `CoopGospodarz` / `CoopGracz<N>` |

Protocol 10 (`kSessionProto`): `K_SESSION_REQUEST` (kind 5) and the friendly-fire bit in SYNC_GO - both PCs need 1.4.2.
Protocol 11 (1.4.3): `coop_fpu` - both PCs need 1.4.3.

## #2 - the cause and the fix (1.4.3)
> **2026-12-17 (NET2.md):** the x87 maths below was not the cause of these divergences - the repairs went on with 1.4.3. The
> fields here are a landing arrow's, stopped by the drawing a tick early on one PC (MotionSmooth's frame at the previous
> position); 1.4.4 fixes that. The software maths stays.

**The partner's files** (`coop\coop_div_e<E>_t<T>_p1_ring.txt` / `_census.txt`) against the host's, compared by the
epoch's tick (the level tick `lt` of the two differs after a SYNC; `tools\out\coop\net1\ringcmp.py`, kept out of git):

| Epoch | First difference | What differs |
|-------|------------------|--------------|
| e1 | tick 149 light hash (no command up to it), tick 150 core | sprite of element 175: the previous position `S+0x2C..0x34` and its projection `S+0x40/0x44` |
| e2 | tick 743 light | the same, element 184 |
| e3 | tick 560 light | the same, element 195 (and titbits) |
| e4 / e5 / e7 | ticks 325 / 7500 / 1950 core | elements 195 / 254 / 285 (and titbits) |

Every one is a **projectile** (class `0x3001`; in fixture F1 the pooled projectiles 159-192 wait at one spot by the
archery range). Its current position is equal on both; the previous position (the start of the swept collision test
`0x004B7BBB` -> `0x004B7FC0`) is on one PC one flight step back (`2148, 1171.5, 244.25`) and on the other equal to the
current one (the sprite's reset `0x005B6EC9`): **a projectile flew on one PC and not on the other**, with no command
anywhere near, again after every SYNC. Two instances on one PC never do that (the lab: the idle pair at the range
`tools\coop_scn\f1_range.pscn`, 1754 ticks equal), so the difference is the processors': the host an Intel, the client
an AMD.

**What in the game depends on the processor.** IEEE defines the x87's `+ - * /` and `fsqrt` exactly (the control word
is forced to `0x027F` at every phase by `coop_det`), but not the transcendental instructions: `fsin`, `fcos`, `fptan`,
`fpatan`, `fyl2x`, `f2xm1` are each maker's own microcode, and Intel and AMD return other last bits. The game runs them at:

| Site | Code | Run in the lab |
|------|------|----------------|
| `0x005FC9AC` | the rotation `0x005FC9A0`: `fsin` / `fcos` of `[esp+4]` | - |
| `0x005FCA20` | the rotation `0x005FC9E0`: `fcos` / `fsin` of `[esp+0x28]` | ~100 times a tick on F1 with nobody moving, ~350 on F2 (each a sine and a cosine) |
| `0x005FCB6C` | the angle between vectors `0x005FCA90`: `fld1; fpatan` | at F1's load (111 runs) and when Robin turned to shoot from the tower |
| `0x004878E8`, `0x00487914` | the four phases `[esi+0x6D0..0x6DC]`: `fcos` / `fsin` | - |
| `0x004A17AE` | the aim's tangent in `0x004A16C0` (from `0x0049C680`, `0x004DD9xx`): `fptan` | - |
| `0x004864DB`, `0x0047B958` | `cos 0.5`, `tan 0.30000001192092896` of constants | - |
| `_CIacos` `0x006432E0` | one caller, `0x004A682D` (an arrow's angle in whole degrees, at most 60) | - |
| `_CIpow` `0x00643030` | seven callers (`0x0045DECD` = `pow(2, 5)`, `0x004617FC` ...); inside: `fyl2x`, `f2xm1` | - |
| `0x00506460` | `fyl2x` of a texture size (callers `0x0050683E`, `0x0050687D`) | drawing only - left |

The rest of the binary's transcendentals are the CRT's (`_adj_fpatan` / `_adj_fptan` `0x0064D655` and the dispatcher
pieces at `0x006475A0`, reached only from `_CIpow`) or data read as code (`femms` at `0x00468E46` is a jump table, `fcos`
at `0x00647203` a string). No SSE estimates (`rcpss`, `rsqrtss`), no 3DNow!; the game's CPU check (`cpuid` / `rdtsc` in
`0x0060F2B0`) fills a global object (`0x006C0AF0`) that nothing reads; no maths is imported from a DLL.

**The fix: `src\coop\coop_fpu.cpp`.** With co-op on (`[Coop] Enabled=1`), the 10 sites above go through software
functions built from IEEE `+ - * /` and the square root only (SSE2, MXCSR `0x1F80` while they run) - the same bits on
every processor: `sin` / `cos` / `tan` (Cody-Waite reduction by pi/2 in three parts, Taylor to r^19 / r^20), `atan2` with
`fpatan`'s quadrants and signed zeros (reduction to |t| <= 2 - sqrt 3, series to u^33), `acos` = `atan2(sqrt((1+x)(1-x)), x)`
as the CRT does, `pow` (whole powers by squaring, so `pow(2, 5)` = 32 exactly; else `2^(y log2 x)`). The sites jump to
small routines that hold the displaced loads, the helpers keep every register and the flags, and the x87 stack never
grows beyond the original instruction's. The constants are computed once (`cos 0.5`, `tan 0.3`) and loaded in place.
The functions are `__vectorcall` (the result in `xmm0`): with a `cdecl` result in `st(0)` the compiler finished some
expressions with x87 `fmul` / `fadd` (equal under the control word `0x027F`, but bound to it); the disassembly of the
build (`dumpbin -disasm`) shows no x87 instruction in them now - only the sites' loads and the hand-over of the result.
Against this PC's x87 (`co fpu test`): at most 3 units in the last place of a double (sin, cos, tan), 2 (atan2, acos),
1 (log2) - the game rounds most results to float. The cost (`co fpu bench`, `tools\coop_scn\f2_fpubench.scn`): one
sine 25 ns by the x87, 35 ns by a site's helper with the software function; F2's ~710 calls a tick (25 ticks a second)
take ~0.6 ms of a second - ~0.2 ms more than the x87, below 0.1 % of one core. `co fpu` lists the sites and their
runs; `co fpu selftest` calls the
patched `_CIacos` / `_CIpow` entries and the helpers as the game does and checks the results, the registers, the carry
and the x87 stack. Protocol 11: a 1.4.2 partner (with the processor's own maths) is refused.

**Checked in the lab** (one processor - it cannot show the Intel / AMD difference itself), on the release build: the
10 sites patched on F1 and F2; `co fpu test` and `co fpu selftest` pass in the game (`tools\coop_scn\f1_fpu.scn`); strict
pair verdicts (the full hash every tick) equal: `tools\coop_scn\f2_bowfpu.pscn` (a bow shot, 1048 ticks),
`tools\coop_scn\f1_range.pscn` (mission 1 at the archery range, 1844 ticks) and the four of
`tools\out\dlg_test\regress.ps1` (f2_two 2744, f2_act 2748, f2_lock 1345, f2_marks 792 ticks). The aim's tangent,
`_CIacos`, the rotation `0x005FC9A0` and the phases did not run in these scenes (a hero's bow shot uses none of them);
the patched `_CIacos` / `_CIpow` entries and the helpers are exercised by `co fpu selftest`.
The next game of an Intel and an AMD PC will tell; if `OUT OF SYNC` still comes,
the `coop\coop_div_*` files of both PCs show where. The partner can also run the x87 table of `docs\coop\WP-03.md`
(`tools\cooptest\x87\CZYTAJ.txt`) - it lists the instructions' results to compare with the host's.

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
