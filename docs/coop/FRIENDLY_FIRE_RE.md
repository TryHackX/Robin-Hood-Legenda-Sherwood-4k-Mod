# Friendly fire (hero-on-hero harm): static analysis of Game.exe

Status: 2026-12-10. Only `tools\out\Game.exe.asm` and `Game.exe` were used. Nothing was built or run, and no source
file was changed. Bytes come from `Game.exe` via `tools\rh.py bytes/dis` (the listing has no bytes). Working files:
`tools\out\ff\` (`switch.py` decodes MSVC two-level switches; dumps `f_*.asm`, `sw_*.txt`, `ctor_sites.txt`,
`vcalls_*.txt`, `prologues.txt`).

Legend: **[L]** read in the listing at the cited address. **[I]** inferred from code shape or strings.
**[U]** unverified, needs a runtime check.

`E` = engine object. `[0x006C0FA8]` (written at `0x004BED0F`) and `[0x006C0A88]` (written at `0x004BF092`) hold the
same object: both are written from `ebp` in the same function `0x004BE6D0` [L].

---

## 0. Result in one screen

* **All attacker-attributed harm reaches the victim as one sequence element ("damage message").** This covers
  wounds, knock-out (KO) stun, instant kill and the net message. Every character class executes it in the base
  dispatcher **`0x00472070`** (Human `vtbl+0x78`), which applies it [L, §2]. There is no other path that applies
  life or KO loss with an attacker [L, §1.3].
* **Hook A (required): `0x00472070`.** If the element is a damage message, the victim (`this`) is a hero and the
  attacker is a hero, cancel the element exactly as the game does for an inactive victim (`elem->vtbl[3](0, 1)`,
  copied from `0x0047311D`) and return. This suppresses damage, KO, death, hit reactions, sounds and voice lines.
* **Hook B (recommended for area melee): `0x00483070`**, the melee "can this strike hit that actor" filter. It has
  **no friend/foe test at all** [L]. All multi-target melee victim selection goes through it. It has 8 call sites:
  the gesture sweeps, the cone and area strikes, and the collectors behind `0x00482FD0`. If it returns 0 for
  hero/hero, no message is created for a fellow hero, so nothing reaches that hero.
* **Patch C (required for nets): the net capture loop `0x004B0FB3`.** A net changes its victims directly at capture
  time (`[victim+0x23C]++` and `0x0047CA50(victim)`) before it posts its message. The counter only goes back down
  when the net itself is released (`0x004B1270`). Hook A therefore cannot undo it [L, §3.3].
* **Hero test:** `([el+4] & 0xF) == 0xC` is the PC class type, the game's own idiom (`0x004735BC`, `0x004A6A17`,
  `0x004B7D41`). An equivalent test is membership in the party vector `E+0x493C..E+0x4940`. Do not use the side
  getter `vtbl[0x130]`: PCs share side 0 with neutral NPCs and friendly soldiers [L, §4].
* **Attacker of a message:** `[elem+0x64]`. For the net message (kind `0x2C`) that field holds the net itself, so
  the thrower is `[[elem+0x64]+0x12C]` [L].

---

## 1. Damage primitives (character vtable slots)

Vtables: Human `0x006779D0`, NPC `0x00677BF8`, Civilian `0x00677824`, Soldier `0x00677FF4`, PC `0x00677DFC`
(`tools\out\ff\ff_vt_*.txt`). All are thiscall; `this` = victim.

| Slot | Meaning | Human (shared) | Overrides | Args / ret |
|---|---|---|---|---|
| `+0xCC` | GetLife → `ax` | — (purecall) | NPC/Civ/Sol `0x0048E610` (`[el+0x4C8]`), PC `0x0049F500` (`[[pc+0x600]+0x14]`) | — |
| `+0xC4` | SetLifeRaw(v) | — | NPC `0x0048E620`, PC `0x0049F6A0` | `ret 4` |
| `+0xD4` | **SetLife(short newLife, El* attacker, bool marker)** | `0x00482150` | PC `0x0049B930` (calls `0x00482150`, then HUD `0x005D8ED0` and voice `vtbl[0x104](8 or 10)`) | `ret 0xC` |
| `+0xBC` | **Wound(short dmg, El* attacker)** = SetLife(GetLife()−dmg, attacker, 1) | `0x0047E9A0` | PC `0x0049FA20`, Civ `0x00471420`, Sol `0x004A5A00` | `ret 8` |
| `+0xD8` | **AddKO(short delta, El* attacker)** | `0x00471E50` (Human/NPC/PC/Sol) | Civ `0x00471400` → `0x00471E50` | `ret 8` |
| `+0xDC` | SetKO(u16 v, El* attacker, flag) | `0x00471C00` | NPC/Civ/Sol `0x0048D990`, PC `0x0049B9C0` (both call `0x00471C00`) | `ret 0xC` |
| `+0x48` | IsDead → `al` | | | |
| `+0x5C` | OnDeath(killer), called by SetLife when life reaches 0 (`0x00482234`) | | | `ret 4` |

### 1.1 Fields and behaviour [L]

* Life: NPCs use the word at `[el+0x4C8]`; PCs use the word at `[[pc+0x600]+0x14]` (the persistent hero record).
  The maximum is 100 (Heal `0x00484360` caps at `0x64`).
* KO level: the word at `[el+0x1C8]`, clamped to 0..300 (`0x00471C5A`). `[el+0x1CE]` is the "unconscious" flag:
  it is set when the level is ≥ 70 and cleared when it is < 30 (`0x00471DE2`, `0x00471CD7`). KO recovery is
  `AddKO(-1, 0)` from Live (`0x00471B2E`).
* `[el+0x496]` is a god-mode byte (the debug cheat HIGHLANDER `0x0045D840` sets it for the side-0 list). SetLife
  then writes 100, AddKO returns, and SetKO refuses increases. It blocks all harm, so it cannot serve as a
  friendly-fire switch.
* PC Wound `0x0049FA20` has a special lethal path:
  * if `0x0049F510(pc)` is true → nothing happens;
  * if `vtbl[0xF8]()==1` (the byte `[[pc+0x5FC]+0x35]`) and `0x00452030([0x6C07FC],0) ≥ 1` → life is set to 5
    (`0x0049FAA4`), KO to 300 (`0x0049FAB6`), then three events `0x005492A0(3, …)`, `0x005D73D0`, `vtbl[0x44](3)`
    and `0x00450B60` follow;
  * otherwise the base Wound runs.

### 1.2 Who calls the slots [L] (`tools\out\ff\vcalls_*.txt`, `prim_xrefs.txt`)

* `+0xBC` Wound has exactly 4 call sites: `0x004732B8` and `0x00473812` (dispatcher cases 0x26 and 0x4A),
  `0x0047E88A` (strike resolver), `0x0047E9F1` (`0x0047E9D0`).
* `+0xD8` AddKO:
  * dispatcher cases `0x0047329B` (0x26) and `0x0047367F` (0x2A);
  * the resolver `0x0047E933` and `0x0047EA08`;
  * KO recovery `0x00471B2E`;
  * `0x00477538` (no attacker).

### 1.3 Direct SetLife/SetKO callers outside the message path: none is an attack with an attacker

The call sites are [L] (`tools\out\ff\vcalls_d4_d8_dc.txt`, `direct_sites.txt`). The attacker argument is 0 or a
register at a heal. The meaning column is [I].

| Call site (function) | What it is |
|---|---|
| SetLife `0x0040DE72` (`0x0040DE30`) | AI, life 100, attacker 0 |
| SetLife `0x00435ED8` (`0x00435C80`) | AI life scaling, attacker 0 |
| SetLife `0x00484381`, `0x0048438E` (`0x00484360`) | `Heal(n)`: `min(life+n, 100)`, attacker 0 |
| SetLife `0x0049374C`, `0x0049376E`, `0x004937D4` (`0x004936F0`) | PC regeneration |
| SetLife `0x0049474F` (`0x00493DA0`) | load |
| SetLife `0x00497BE2`, SetKO `0x00497E99` (`0x00496510`) | heal (+40, max 100) / KO reset |
| SetKO `0x004A05B5`, SetLife `0x004A05D8` (`0x004A05A0`) | hero state reset |
| SetLife `0x005142BF` (`0x00514140`) | refresh |
| SetLife `0x005723F9`, SetKO `0x0057243A` (`0x00572300`); SetLife `0x005765CF`, SetKO `0x0057648B`, `0x005764BE`, `0x00576502`, `0x0057655A`, `0x0057658B` (`0x005763E0`) | script natives |
| SetKO `0x004146FB` (`0x00414550`) | AI KO 300, attacker 0 |
| SetKO `0x00477A02` (stepper `0x00475BD0`) | KO reset |
| `0x0045D826`, `0x0045E36E`, `0x0045E745`, `0x0045E835` | debug console |

Apart from the wrappers in §1, nothing calls the primitives by address (no direct calls, only vtable entries)
[L, `prim_xrefs.txt`].

---

## 2. The damage message and its dispatcher

### 2.1 Classes [L]

**`RHSequenceElementDamage`** (its source file name `RHSequenceElementDamage.cpp` is at `0x006B7524`), vtable
**`0x00679D30`**, `new 0x7C`, class byte `[e+4]=1`. The base sequence element is `0x00584D60(channel, kind, El* target)`, `ret 0xC`. It sets:
* `+0x10` kind;
* `+0x14` channel;
* `+0x48` **target = victim**;
* `+0x58` state (3 = new);
* `+0x5C` = 0xB (priority not yet classified).

Damage fields (getters `0x005864A0` +0x64, `0x005864B0` +0x70, `0x005864C0` +0x78, `0x005864D0` +0x74,
`0x005864E0` +0x6C):
* `+0x64` **attacker**;
* `+0x68` damage (u16);
* `+0x6A` stun (u16);
* `+0x6C` flag;
* `+0x70` weapon / fight data;
* `+0x74` strike kind;
* `+0x78` second element (the arrow).

| Ctor (thiscall) | `ret` | Sets |
|---|---|---|
| `0x00586050` | 0 | default, all fields 0, strike kind 0xB |
| `0x005860B0(ch, kind, victim, atk)` | `0x10` | atk |
| `0x00586100(ch, kind, victim, atk, dmg, stun)` | `0x18` | atk, dmg, stun |
| `0x00586160(ch, kind, victim, atk, other, dmg)` | `0x18` | atk, `+0x78`, dmg |
| `0x005861C0(ch, kind, victim, dmg, stun)` | `0x14` | **atk = 0** |
| `0x00586210(ch, kind, victim, atk, stun, f)` | `0x18` | atk, stun, `+0x6C = (f==3)` |
| `0x00586270(ch, kind, victim, atk, weapon, strikeKind)` | `0x18` | atk, `+0x70`, `+0x74` |
| `0x005862C0` | — | clone (vtable slot 1) |

**Kill-on-ground element**: kind `0x4A` uses the generic "element with a second actor" class, vtable
**`0x00679D04`**, `new 0x68`, `[e+4]=3`. Its ctor `0x00585EA0(ch, kind, target, El* other)` (`ret 0x10`) stores the
other actor (here the killer) at **`+0x64`** [L].
* The ctor has about 90 callers with many kinds [L].
* The only caller that passes kind `0x4A` as an immediate is the stepper at `0x0047718E` (`push 0x4a` at
  `0x00477188`) [L].
* 14 callers pass the kind in a register; they were not traced [U]. Hook A treats any `0x679D04` element of kind
  0x4A the same way, so this does not matter for the hook.

The only places that set vtable `0x00679D30` are the 7 ctors above (grep) [L].

### 2.2 Delivery [L, partly I]

1. The poster calls `[0x6C1040]->0x0058A940(&0x6C0560, 0, e)`, or uses an element's own executor `[el+0x5C]`
   instead of the global one (the net uses its own, `0x004B1198`). This wraps `e` in a new one-element sequence
   (`0x00582220`, `0x00585500`) and posts it (`0x0058A3D0`, then `0x00582530`/`0x00582560`).
2. `0x0058BB80` asks `0x00585B70`. That function returns 0 (`0x00585BBA`) for kinds `0x26..0x2C` and `0x4A` (byte
   table `0x00585BD0`, decoded with `switch.py`), so the element waits in the executor's pending list
   `[exec+0x28]`.
3. `Tick` processes the pending list (`0x0058BA60` from `0x004C761F`). `0x00585450` (`[e+0x5C]==0xB`) asks the
   victim to classify the element through `vtbl[0x94]` (`0x0058546A`) [L]:
   * Human `0x00471F20`: priority 5 for kinds 0x26..0x2C, 2 for 0x4A.
   * PC `0x00494850`: its own table sends these kinds to the Human function.
   * NPC `0x0048D100`, Civilian `0x004712B0` and Soldier `0x004A56D0` have their own slot (not decoded).
4. The element ends up in `victim->vtbl[0x78](e, 0)` [I: the generic start paths are `0x00464908` and `0x0046BC9A`,
   both `push 0`].
5. Slot `+0x78` per class:
   * Human: `0x00472070`.
   * NPC: `0x0048D1B0` (kinds 0x77..0x90 only; the default branch `0x0048D346` calls `0x00472070`).
   * Civilian: `0x004712E0` (kind 0x76 only; otherwise calls `0x0048D1B0`).
   * Soldier: `0x004A2590` (default `0x004A2D0C` calls `0x0048D1B0`).
   * PC: `0x00494920` (default `0x00495DF3` calls `0x00472070`).

   All damage kinds fall into those default branches (decoded tables: `tools\out\ff\sw_4a2590.txt`,
   `sw_494920.txt`) [L].

### 2.3 Dispatcher `0x00472070`

`thiscall(Human* this, RHSeqElem* e, int kindOverride)`; the single `ret 8` is at `0x004745D6`.
* Before the switch it only builds a local object (`0x005FC3B0` at `0x00472095`), which the epilogue destroys
  (`0x005FC080` at `0x004745B9`) [L].
* Effective kind = `kindOverride ? kindOverride : [e+0x10]` (`0x004720A1..0x004720C6`). The switch tables are bytes
  at `0x004746A0` and targets at `0x004745DC`; kinds outside the table go to `0x004745A1` → `0x00467A50`.
* The return value is not used [L]:
  * `eax` is not set on return.
  * None of the 27 `call [reg+0x78]` sites in character code (`0x00464908..0x004A5436`) reads `eax` afterwards.
  * `0x0046BBF0` passes it on as its own return value, but its only caller (`0x004D29FC`) ignores it.
* Only two call sites pass override 0, the generic starts `0x00464908` and `0x0046BC9A`. All others pass one of
  `0x1D, 0x20, 0x21, 0x22, 0x24, 0x25, 0x36, 0x47, 0x4D, 0x4E, 0x5E, 0x60, 0x62, 0x66, 0x83, 0x84, 0x8B, 0x8E`.
  None of those is a damage kind [L].

| Kind | Case | What it does [L] |
|---|---|---|
| 0x26 | `0x0047328A` | `AddKO([+0x6A], atk)`, `Wound([+0x68], atk)`, reaction `vtbl[0xA8](e)` |
| 0x2B | `0x00473262` | turns the victim to face the attacker's direction, then continues as 0x26 |
| 0x27 | `0x004732CE` | sword strike, described below |
| 0x28 | `0x00473976` | arrow, described below |
| 0x29 | `0x004739F0` | if the victim is active: `0x0047E9D0`, reaction `vtbl[0xA8]` |
| 0x2A | `0x00473665` | `AddKO([+0x6A], atk)` (`0x0047367F`); NPC brain notices; PC attacker voice `vtbl[0x104](5)` (`0x004737BE`); KO animation `vtbl[0xB0]`, or `e->vtbl[3](0,1)` (`0x004737D7`) |
| 0x2C | `0x004743DA` | net: posture "under net" `0x0046BCF0(0x11,0)` (`0x00474437`), order 0x144, PC voice `vtbl[0x104](0x19)` (`0x004744E7`) plus events |
| 0x4A | `0x004737FE` (class `0x00679D04`) | `Wound(GetLife(), [e+0x64])` = kill, then a die order or `e->vtbl[3](0,1)` |

Kind 0x27 (sword strike), in order:
1. If the victim is inactive → `0x0047311D`.
2. Resolve the strike with `0x0047E7D0(e)` (`ret 4`) [L]:
   * a hit roll (`0x005C1B70`);
   * `Wound(damage from 0x005C1DD0, atk)` (`0x0047E88A`), then an attacker credit `atk->vtbl[0xC8](0, n)`
     (`0x0047E8D1`);
   * `AddKO(stun from 0x005C1DB0, atk)` (`0x0047E933`).

   It returns a flag word (1 after a wound, `0x0047E8DB`), or 3 / 4 from two early exits (`0x0047E94A`,
   `0x0047E97D`); what those mean was not traced [U].
3. Reaction `vtbl[0xB4]` (`0x0047332E`) or `vtbl[0xB8]` (`0x0047349B`).
4. If the victim is a soldier, it remembers the attacker (`0x0044D400` at `0x00473395`).
5. Sounds through `[0x6C1070]`: `0x005A8330` (`0x0047340C`) and `0x005A8220` (`0x0047347C`).
6. A test of whether the attacker is in the **selection list `E+0x49F8`** (`0x0047353D`), or, with no attacker,
   whether the selection count `[E+0x4A00]` is non-zero (`0x0047354D`) [L].
   * If the test fails, the victim posts a new base element `0x00584D60(1, 0x46, attacker)` on its own executor
     `[victim+0x5C]` (`0x0047355A..0x0047359E`) [L]. Its purpose is not traced [U].
   * This reads the selection inside the simulation. If the selection can differ between peers, that is a lockstep
     hazard in vanilla code, independent of friendly fire [I].
7. Voice lines of a PC attacker `vtbl[0x104](5, 2 or 7)` (`0x0047361D..0x0047365A`), only when the victim's side
   `vtbl[0x130]` is 1 (`0x004735BC..0x004735DA`).

Kind 0x28 (arrow), in order:
1. If the victim is active: `0x0047E9D0` (`Wound([+0x68])`, `AddKO([+0x6A])`).
2. Reaction `vtbl[0xAC]`.
3. If the victim died: `atk->vtbl[0xC8](1, 0x14)` (`0x004739AF`; a kill credit [I]).
4. The victim is turned to the arrow's direction `[[e+0x78]+0x128]` (`0x004739CB`).

**Cancel path used by the game itself** (victim inactive, cases 0x27, 0x28, 0x29): `0x0047311D`:
`mov eax,[edi]; push 1; push 0; mov ecx,edi; call [eax+0xC]`, which is `e->SetState(0, 1)` = `0x00585320` (`ret 8`).
State 0 means "cancelled". If the old state was 2..4 (`0x0058541F..0x00585446`) [L], it:
1. notifies the target with `vtbl[0x4C]` (Human `0x00479970`, PC `0x0049D450`; "element ended" [I]);
2. unlinks the element from its sequence (`0x00582620`);
3. cleans up (`0x00585710`).

Leaving state 2 also decrements the sequence's running counter `[seq+0x32]` (`0x00585349`). No successor is started
[L]. Cases 0x2A (`0x004737D7`) and 0x4A (`0x0047396E`) use the same call.

---

## 3. Damage sources (who creates the message, victim selection, attacker)

Source of the ctor calls: `tools\out\ff\dmg_ctor_callers.txt` and `ctor_sites.txt` [L unless marked].

| Source | Builder / poster | Kind | Victim selection | `[e+0x64]` | Hero→hero? |
|---|---|---|---|---|---|
| Gesture sweep, shape A | `0x0047F520` (from `0x00480E90` ← stepper `0x00476F56`) | 0x27 @`0x0047F8A8` | all actors `E+0x4918` → **`0x00483070`** (`0x0047F5CB`) → weapon reach window (`0x005C1E80`/`0x005C1EA0`) → candidate list `[atk+0x20C]`; each tick, those crossed by the arc (`0x005FCD70`) are hit once | striker (`this`) | **yes** |
| Gesture sweep, shape B | `0x0047FAF0` (same caller) | 0x27 @`0x0047FF90` | same, filter `0x0047FC41` | striker | **yes** |
| Strike type (stepper `0x00476F3A`) | `0x004801D0` | 0x27 @`0x004806BE` | all actors → filter `0x00480346` → geometry | striker | **yes** |
| Cone strike (stepper `0x00476F48`) | `0x004808F0` | 0x27 @`0x00480C8A` | all actors → filter `0x00480A95` → cone ±π/2 (`0x3FC90FDB`) | striker | **yes** |
| Area strike, strike kind 9 | `0x00481150` (only from Soldier `0x004A42AD`) | 0x27 @`0x00481A70` | all actors → filter `0x00481580` → same level `[S+0xDE]` → zone `0x0060BE00` | soldier | no |
| Victim collector for the stepper / AI | `0x00482FD0` → `0x00482390`, `0x00482600`, `0x00482B90` (+ `0x00482E50`, `0x004828B0`) | — | filter `0x00482404`, `0x0048271E`, `0x00482CB8` | — | (collection only) |
| Single strike at the order target | stepper `0x00476CE1`, `0x00481EF0`→`0x004820A1` | 0x27 | `[order+0x30]` | striker | only if a hero is ordered to attack a hero |
| Soldier strike | `0x004A3E2F` | 0x27 | opponent | soldier | no |
| Kill on ground | stepper `0x0047718E` | 0x4A (`0x00679D04`) | `[order+0x30]` | killer | only if ordered |
| Fist | stepper `0x00477C07` | 0x2A | `[order+0x30]` (`0x00477BFA`) | puncher | only if ordered |
| "Domino" stun of a falling body | `0x00463DA0` (from the fall steppers `0x004839D0`@`0x00483C67`, `0x00484050`@`0x0048433E`) | 0x2A, stun 3 @`0x0046403E` | NPC list `E+0x495C`, then PC list `E+0x493C`; walking (`[S+0x8C]==1`), same `[S+0xE0]`, close | the argument = `[x+0x30]` of the falling actor's element (`0x00483C5D`, `0x00484338`) [I: the one who caused the fall] | **yes** |
| Arrow | arrow vtable `0x00678288` slot `+0x78` = `0x004A68E0` | 0x28 @`0x004A6981` | first actor along the flight, from `0x004B7B30` | shooter `[arrow+0x12C]` | **yes**, see 3.1 |
| Stone [I: name] | vtable `0x0067890C` slot `+0x78` = `0x004BAA30` | 0x29, 10 dmg / 100 stun @`0x004BAACE` | same collision; skipped if `victim->vtbl[0xF8]()` (PC byte `[[+0x5FC]+0x35]`) | thrower `[stone+0x12C]` | **yes** |
| Apple [I: name] | vtable `0x006781F8` `+0x78` = `0x004A6450` | none (soldier AI only) | — | — | no |
| Wasps | `0x004BCBA0` | none | only soldiers (type 0x14) with side 1 (`0x004BCC5A..0x004BCC75`) | — | no |
| **Net** | net Live `0x004B0A90` (vtable `0x006785DC` `+0x28`) → `0x004B0E50` | 0x2C @`0x004B1183` **plus direct effects** | all actors `E+0x4918`, active humans (`(type&7)==4`) within the distance `[0x6775C4]` (`0x004B0F5D`); PCs unless they have ability 0x11 (`0x0049D4F0`; such a hero in range aborts the whole capture) | **the net element** (thrower `[net+0x12C]`) | **yes** |
| Moving `Mobile` | `0x004D9420` (from `Tick` `0x004C7564`) | 0x2B, 50/50 or 10/10 | actors inside a moving Mobile | the Mobile | no |
| Kill zone | `0x004D28E0` | 0x26, 1000/1000, atk 0 | — | 0 | no |
| Kill helper | `0x004D9330` (@`0x004D9385`; callers: debug console and `0x004DCA27`) | 0x26, 10000/0, atk 0 | — | 0 | no |
| Fall / self | `0x00478661` (damage computed with `0x00642B7C`; a fall [I]), `0x00496875` (0 dmg, victim `[pc+0x5CC]`), `0x0049A9AE` (dmg = the victim's own life) | 0x26, atk 0 | — | 0 | no |
| Script "inflict pain" | `0x00577500` (`0x005775B6`/`E3`) | 0x26, atk 0 | — | 0 | no |
| Debug console | `0x0045D6F5`, `0x0045DE02`, `0x0045EA24`, `0x0045EC01` | 0x26 | — | — | n/a |

Punch stun values (`0x00477B7E..0x00477BD8`) [L]:
* non-PC puncher: 40;
* PC puncher: 150 with ability 3 (`0x0049D4F0(3)` at `0x00477B87`), otherwise 80.

For a PC puncher, the value is multiplied by the float `[0x677594]` when `[0x0055DBB0(0x6C0E48)+0x1C] == 2`
(a game setting [I]).

The projectile base ctor `0x004B4020(flag, El* thrower)` (`ret 8`) stores the **thrower at `+0x12C`**. It has 12
callers, and the type is 7 (`push 7` @`0x004B4042`) [L].

### 3.1 Projectile collision `0x004B7B30` [L]

* It walks all actors and skips the thrower (`0x004B7C46`).
* A soldier thrower skips actors with `(type&0x1F)==4` and actors of its own side. The side flag is
  `side(victim)==side(thrower)`, set at `0x004B7CC4` and tested at `0x004B7D32`; the type test is
  `0x004B7D1A..0x004B7D28`.
* **A PC thrower skips a PC only when that PC is in state `[+0x144]` 0xC, 0xD or 0xE** (`0x004B7D3E..0x004B7D6B`).

So a hero standing in the flight path can be hit. The arrow handler `0x004A68E0(victim)`:
1. Returns 0 if `[arrow+0x161]` is set, or if `victim->vtbl[0xF8]()` is true and `([victim+4]&0xF)==4` (NPC,
   civilian or soldier).
2. If `victim->vtbl[0x10C](arrow)` is true, it posts kind 0x28 and returns 1 (`0x004A6A0E`). The attacker is
   `[arrow+0x12C]` (`0x004A696B`).
3. Otherwise, for a PC or soldier victim, it deflects (`0x004A6B80` at `0x004A6A2B`); in every case it returns 0.

The flight code checks the result (`0x004B861E`) [L for the branches, I for their meaning]:
* 1: the flight ends at the actor (`0x004B8629..`).
* 0: `0x004B8860(actor position, 0)` (`0x004B86DC`), a bounce or drop.

So a friendly arrow is used up on the hero either way. Hook A only removes its effect.

### 3.2 Sweep filter `0x00483070` [L]

`thiscall(Human* attacker, El* cand)` → `al`, `ret 4`. It returns true when the candidate:
* is a human (`(type&7)==4`), active (`[+0x12]`), and not the attacker;
* is not KO'd and not dead;
* has `[S+0x8C] != 0x16` and `[+0x23C]==0`;
* is not a special soldier with `vtbl[0xF8]` facing a PC that lacks `vtbl[0x168]`;
* is in line of sight (`0x004EFF80`).

**There is no side test.** The AI strike evaluator `0x00485590` adds its own friend check after collecting: if
any collected victim has the attacker's side (`vtbl[0x130]`, `0x00485650`), it rejects the strike (result
`0xFFFF` at `0x00485717`). The exception is a soldier attacker whose `vtbl[0x158]` is true (`0x004855E6..0x00485603`).
Player gestures do not go through that evaluator.

### 3.3 Net capture `0x004B0E50` (thiscall(net), `ret`) [L]

The loop runs from `0x004B0EEE` to `0x004B0FE8` (`inc edi` at `0x004B0FE5`). The PC branch is:

```
004B0FB3: 6A 11             push 0x11
004B0FB5: 8B CE             mov ecx, esi          ; esi = candidate (a PC here)
004B0FB7: E8 34 C5 FE FF    call 0x0049D4F0       ; hero has ability 0x11?
004B0FBC: 84 C0             test al, al
004B0FBE: 0F 85 BD 00 00 00 jne 0x004B1081        ; yes -> abort the capture ([net+0xB4] = 0xE0)
004B0FC4: ...                                     ; no  -> add to the capture list
```

Registers at `0x004B0FB3` [L]:
* `ebx` = the net. It is also kept at `[esp+0x14]` (stored at `0x004B0E76`). The paths that overwrite `bl`
  (`0x004B0F83`, `0x004B0FAD`) either restore `ebx` from there (`0x004B0F93`) or leave the loop (`0x004B1064`).
* `esi` = the candidate.
* `edi` / `ebp` = the loop index and its end.
* `eax`, `ecx`, `edx` are dead there.

A second loop (`0x004B1012..0x004B11A8`, `esi` = `net+0x19C`) handles each collected victim that is not yet in the
net's list. For each such victim, in order (`0x004B1130..0x004B11A0`):
1. adds the victim to the net's list `[net+0x19C]` (`0x00424410` at `0x004B1140`);
2. **`inc word [victim+0x23C]`** (`0x004B114D`);
3. calls **`0x0047CA50(victim)`** (`0x004B1158`). For a live PC this calls `0x0049D780` (`0x0047CAC7`). The same
   helper runs when a character is knocked out (`0x00471DF5`), so it probably drops what the character is doing [I];
4. posts kind 0x2C, attacker = the net, on **the net's** executor `[net+0x5C]` (`0x004B118D..0x004B11A0`).

`[+0x23C]` goes back down only in the net release `0x004B1270` (`dec` at `0x004B129F`) [L]:
* It walks `[net+0x19C]`.
* For a victim that reaches 0, it restores the posture (`vtbl[0x44](3)` if `[S+0x8C]==0x11`, then
  `0x0046BCB0(5)`, `0x00464630`).
* Callers: `0x0047853C`, and Human `vtbl[0x4C]` `0x00479970` (at `0x004799A6`). The latter runs when a kind-0x54
  element whose `[e+0x64]` is a net (`[+0xB0]==9`) ends.

Many places test `[+0x23C]` (about 20 readers). Among them are the sweep filter (`0x004830C9`), `0x00493AE0`
(`0x00493AF6`) and the PC function `0x004937E0` (`0x00493904`, `0x004939F9`), which also calls the "can be
selected" check `0x00493A80`.

If only the message were cancelled, a fellow hero would sit in the net's list with the counter raised. It would
not be in the "under net" posture that leads to the normal release. What each reader does with the counter was not
traced [U]; the safe course is to keep the hero out of the capture (Patch C).

---

## 4. Friend or foe

* Side getter `vtbl[0x130]` [L]:
  * Human/NPC/PC: `0x00486790` = `xor eax,eax` (always 0).
  * Civilian: `0x00470460` = `[[+0x708]+0x34]==0 ? 1 : 0`.
  * Soldier: `0x004A5D30` = bit 0 of `[[+0xA1C]+0x5C]`.
  * 1 = hostile. The debug cheat "Stun all opponents" (`0x0045E359`) and the wasps use `==1`.
* Per-side AI lists: `E+0x4CC8 + side*0x20` (vector: `+4` begin, `+8` end; index `shl 5` at `0x004301E4`).
  HIGHLANDER calls side 0 "Friends" [L].
* Element type `[el+4]` [L]: PC **0xC** (`0x0048F2A6`), NPC/Civilian 4 (`0x00470060`), Soldier 0x14
  (`0x004A1C22`), projectiles 7. Only the PC ctor passes 0xC:
  * The Human ctor `0x00471630` has exactly two callers: the NPC ctor `0x004863F0` (itself called only by the
    Civilian and Soldier ctors) and the PC ctor.
  * Every other type passed to a base ctor is 1, 2, 3, 5, 7, 9 or 0xB [L]. That covers the callers of
    `0x00462010`, of `0x004A8130` and of `0x004B1EB0`.
  * So no non-PC element has `(type & 0xF) == 0xC`.
* **Recommended test:** `IsHero(el) = el && (([el+4] & 0xF) == 0xC)`. It is O(1), deterministic and matches the
  game's own "is PC" test. An alternative is membership in the party vector `E+0x493C..E+0x4940`: the caller
  identified that vector as the party, and the domino loop walks it as the PC list.

---

## 5. Hooks

### 5.1 Hook A (required): `0x00472070`, damage-message choke point

* Prologue (Game.exe): `6A FF 68 C5 66 65 00 64 A1 00 00 00 00 50 64 89` (`push -1; push 0x6566C5;
  mov eax, fs:[0]; push eax; mov fs:[0], esp`). MinHook copies the first 7 bytes, which contain no relative
  operands.
* Convention: thiscall, `ret 8`. Project style:
  `void __fastcall Hook(uint8_t* self, void* edx, uint8_t* e, int kindOverride)`. The return value is unused.

```cpp
const int kind = kindOverride ? kindOverride : *(int*)(e + 0x10);
const uint32_t vt = *(uint32_t*)e;
uint8_t* atk = nullptr;
if (vt == 0x00679D30 && kind >= 0x26 && kind <= 0x2C) {          // RHSequenceElementDamage
    atk = *(uint8_t**)(e + 0x64);
    if (kind == 0x2C && atk) atk = *(uint8_t**)(atk + 0x12C);     // net -> thrower
} else if (vt == 0x00679D04 && kind == 0x4A) {                    // kill on ground
    atk = *(uint8_t**)(e + 0x64);
}
if (g_ffOff && atk && IsHero(self) && IsHero(atk)) {
    using SetState = void(__fastcall*)(uint8_t*, void*, int, int); // 0x00585320, ret 8
    (*(SetState**)e)[3](e, nullptr, 0, 1);                         // same as 0x0047311D
    return;
}
s_orig(self, edx, e, kindOverride);
```

* Check `g_ffOff` and the vtable first: the hook runs for every sequence element of every actor.
* `self` is the victim (`== [e+0x48]`).
* Not calling the original at all is safe: before its switch it only builds a local object, which its epilogue
  destroys (§2.3) [L].
* In practice kind 0x26 has no attacker (only the debug console passes one) and kind 0x2B has a Mobile. Both pass
  through unless the attacker is a hero.
* What is suppressed:
  * life and KO loss, death and `OnDeath`;
  * the PC lethal→KO conversion and its HUD events;
  * the red damage marker (`0x005C2EC0` kind 4 in SetLife) and the HUD portrait update;
  * hit, parry, fall and "under net" reactions;
  * facing changes;
  * hit sounds;
  * the attacker credits `atk->vtbl[0xC8]` and the voice lines;
  * the selection-dependent follow-up element (kind 0x46).
* What remains: everything that happened before the message reached the victim.
  * the attacker's swing, throw or shot animation and sound;
  * the projectile stops or deflects at the hero (§3.1). The stone handler first calls
    `[stone+0x50]->0x005B76E0(0xC5, 0)` (`0x004BAA56`), an animation or sound of the stone [I];
  * the net's direct effects (hence Patch C).
* Can the attacker get stuck? No. Posting is fire-and-forget (`0x0058A940` returns at once), and the handler sends
  nothing back to the attacker [L].
* The victim's queue uses the game's own cancel path (same as an inactive victim) [L]. Whether activating a
  priority-5 element briefly interrupts the hero's current order before the handler runs is **[U]** (§7.1).
  Hook B and Patch C avoid that question for sweeps and nets.

### 5.2 Hook B (recommended): `0x00483070`, melee area victim filter

* Prologue: `83 EC 18 56 8B 74 24 20 57 8B F9 8B 46 04 83 E0` (`sub esp,0x18; push esi;
  mov esi,[esp+0x20]; push edi; mov edi,ecx`…). MinHook copies 8 bytes, which contain no relative operands.
* Convention: thiscall `(attacker, cand)`, `ret 4`. Callers test `al`.
* Hook: `uint32_t __fastcall(uint8_t* atk, void*, uint8_t* cand)`. Return 0 when `g_ffOff && IsHero(atk) &&
  IsHero(cand)`, else call the original.
* Effect: a hero is never put on a fellow hero's candidate list (sweeps A and B, cone, `0x004801D0`, the
  `0x00482FD0` collectors). No message is created, so nothing at all happens to that hero.
* The attacker's swing is unaffected. In sweep A, for example, the second phase walks the candidates
  (`0x0047F79A..0x0047F856`, count `[atk+0x214]`) and tests the arc (`0x005FCD70`). For a hit it creates and posts
  the message (`0x0047F87F..0x0047F8C4`) [L]. Hook B only shortens that list. The swing animation does not depend on
  hits [I].
* All 8 call sites are melee victim collection; no other user exists [L].

### 5.3 Patch C (required for nets): `0x004B0FB3`, mid-function

Overwrite `0x004B0FB3` with a 5-byte `jmp stub`, NOP the rest up to `0x004B0FC4`, and verify the 17 original
bytes `6A 11 8B CE E8 34 C5 FE FF 84 C0 0F 85 BD 00 00 00` first. The relative `call` and `jne` must be
re-emitted with absolute targets:

```
stub: push 0x11 ; mov ecx, esi ; call 0x0049D4F0 ; test al, al ; jne 0x004B1081  ; vanilla: ability-0x11 hero aborts
      pushad ; push esi ; push ebx ; call FF_NetSkip ; add esp, 8 ; test al, al ; popad   ; popad keeps flags
      jne 0x004B0FE5      ; skip this hero (loop: inc edi; cmp edi, ebp; jb 0x004B0EEE)
      jmp 0x004B0FC4      ; vanilla: capture
FF_NetSkip(net, pc) = g_ffOff && IsHero(pc) && IsHero(*(El**)(net + 0x12C))   // cdecl
```

Register use is described in §3.3: `ebx` = net, `esi` = candidate, `eax`/`ecx`/`edx` are dead [L]. `0x004B0FE5` is
the loop's own "skip candidate" target, used by every filter above it, so the stack depth matches [L].

Alternative (simpler, more hacky): hook the prologue of `0x004B0E50`
(`6A FF 68 33 A9 65 00 64 A1 00 00 00 00 50 64 89`, thiscall(net), plain `ret`). When the thrower is a hero:
1. clear `[hero+0x12]` for every PC;
2. call the original;
3. restore `[hero+0x12]`.

The loop skips inactive actors (`0x004B0F05`), and that is the only read of `+0x12` in `0x004B0E50..0x004B126F`
[L]. Callees were not checked [U]. Unlike Patch C, this also changes vanilla behaviour when a hero with ability 0x11
is in range: such a hero no longer aborts the capture.

### 5.4 Not recommended (alternatives considered)

* Lower-level hooks, documented for completeness:
  * PC Wound `0x0049FA20` (`64 A1 00 00 00 00 6A FF 68 C8 92 65 00 50 64 89`, `(dmg, atk)`, `ret 8`);
  * AddKO `0x00471E50` (`56 8B F1 57 8A 86 96 04 00 00 84 C0 75 6C 8B 44`, `(delta, atk)`, `ret 8`; also used
    for recovery with `atk=0, delta=-1`).

  They stop life and KO loss but keep reactions, sounds, facing changes and the net's effects; the resolver
  `0x0047E7D0` would still report a "hit".
* Hooking the posters (`0x0058A940`, `0x0058A3D0`, the `[el+0x5C]` executors) or the 7 ctors: there are several
  posting paths, and the callers post the ctor result unconditionally.
* Filtering inside the projectile collision `0x004B7B30` (mid-function; the hit result does not allow a
  pass-through anyway, §3.1). Hook A neutralises the hit.

---

## 6. Co-op notes

* Hooks A, B and C read only simulation state (element type, message fields, `[proj+0x12C]`) and the switch.
  Hook A runs from `Tick`'s pending-list pass (`0x004C761F`) [L]. Hooks B and C run from the action stepper and the
  net's Live slot, both simulation code [I].
* **The switch must be a session setting.** The host decides it at session start (e.g. carried in `SYNC_GO` or
  `WELCOME`, compared like the other session parameters). It must never be a value each peer reads from its own INI.
  Changing it mid-session must be a lockstep command applied at a tick boundary. Otherwise one peer applies the
  damage and the other does not, which desyncs immediately.
* Side benefit: for hero/hero hits, Hook A skips one vanilla read of the **selection list `E+0x49F8`** inside the
  simulation (`0x0047353D`/`0x0047354D`, case 0x27, §2.3). That read stays for all other sword hits. Check whether
  the co-op layer keeps that list identical on all peers [U].

---

## 7. Open points (runtime checks)

1. **[U]** Does the activation of a damage element (priority 5) pre-empt the victim's current order before
   `0x00472070` runs (`0x00585450`, `0x0058BBE0`)? Test: hero B walks while hero A's arrow hits B with Hook A on;
   does B keep walking?
2. **[I]** The domino-stun attacker (`[x+0x30]` of the falling actor's element) is assumed to be the one who caused
   the fall.
3. **[U]** Which heroes throw or pick up nets (ability 0x11, `0x004B14A0`), and whether in vanilla a hero's net
   really nets a fellow hero (the code allows it: §3.3). Also unchecked: how a netted hero gets free in vanilla
   (`0x004B1270` callers).
4. **[U]** Whether the UI lets a player order a hero-on-hero single-target attack, punch or kill-on-ground. Hook A
   covers it either way.
5. Check values in game:
   * hero life `[[pc+0x600]+0x14]` (0..100);
   * KO level `[pc+0x1C8]` (0..300) and KO flag `[pc+0x1CE]`;
   * netted counter `[pc+0x23C]`.

---

## 8. Test plan (with the switch off, then on)

Each step names what to check while friendly fire is off. With the switch on, every step must behave as in vanilla.

1. **Gesture sweep.** Hero A swings through a soldier with hero B beside it. The soldier is hit; B shows no
   reaction, no damage and no KO change (Hook B).
2. **Arrow.** Hero A shoots at a soldier with B in the line of fire. The arrow stops at B, and B shows no damage
   and no reaction (Hook A, kind 0x28).
3. **Stone.** A stone thrown at B causes no stun (Hook A, kind 0x29).
4. **Net.** A hero's net covers soldiers and B. The soldiers are netted and B is not; `[B+0x23C]` stays 0
   (Patch C). Repeat with a hero that has ability 0x11 in range: the vanilla abort must still happen.
5. **Domino.** A soldier knocked down falls onto walking B. B gets no stun (Hook A, kind 0x2A).
6. **Targeted attacks.** If the UI allows it, a single strike, punch and kill on ground ordered against B do
   nothing to B.
7. **Enemies.** Attacks by soldiers still hurt heroes as in vanilla.
8. **Two peers.** Run with the same setting: no desync. A peer with a different setting must be refused at session
   start.
