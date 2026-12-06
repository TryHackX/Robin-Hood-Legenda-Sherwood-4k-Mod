# Robin Hood: The Legend of Sherwood — 4K / 1440p / Full HD mod with HD graphics, smooth animations and co-op (SherwoodEngineFix)

An unofficial modification for **Robin Hood: The Legend of Sherwood** (Spellbound, 2002), **GOG** edition. The mod is
a single `winmm.dll` placed next to `Game.exe` — the game loads it by itself, no game files are changed.

Goal: smooth and sharp gameplay on today's PCs and monitors (Full HD, 1440p, 4K, 60–240 Hz), without the stutter of
the original DirectDraw wrapper, optional HD graphics prepared with AI models from the original game files — and,
since 1.4.0, **co-op: the campaign for two players** on two PCs, at home or over the internet.

## At a glance

**Every screen, one setting.** The game draws its picture at 2560×1440 (the mod's HD mode) and the graphics card
scales it to your monitor — leave the resolution at 2560×1440 whatever screen you have:

| Monitor | What you get |
|---|---|
| **Full HD** 1920×1080 | the 2560×1440 picture scaled down smoothly — sharper than the game drawn at 1080p; HD map, characters, 2× interface, smooth zoom |
| **1440p** 2560×1440 | pixel for pixel, the sharpest picture |
| **4K** 3840×2160 | the picture enlarged 1.5× with a filter of your choice (F10); with the optional **native 4K map packs** the ground is drawn in real 4K detail already at the default zoom |
| ultrawide, 16:10, other | scaled to fit, black bars at the sides or top |

The game's own Options → Graphics offers 1920×1080, 2560×1440 and 3840×2160; below a width of 2048 the HD mode
(HD graphics, 2× interface, smooth zoom) switches off — that is why 2560×1440 is the recommended setting everywhere.

**Smooth motion and animations.**
- Map scrolling, characters, arrows and the cursor move smoothly **at your monitor's refresh rate** (60, 120, 144,
  240 Hz) — the game still runs its logic 25 times a second, the mod draws the frames in between. Game speed unchanged.
- **In-between animation frames** (AI-made, optional HD packs 3 and 4): the characters' animations about 2× smoother,
  the level's own animations too — birds, ducks, hens, flags, smoke — and what flies or swims follows a smooth path.
  F9 switches them.
- **Water with waves and chimney smoke** on the HD map backgrounds, **smooth zoom** (mouse wheel, from the whole level
  to 4× closer).

**Co-op — new in 1.4.0.** Two players, two PCs, the same mission: each with their own camera and their own heroes,
on a home network or over the internet (port forwarding or a gaming VPN). Set up in the game's F10 panel — see
[Co-op](#co-op--two-players-new-in-140).

## What's new in 1.4.0

- **Co-op for two players** in the public mod (until now only in test packages). It is off until you switch it on
  (F10 → "KOOPERACJA", or `[Coop] Enabled=1` in `SherwoodFix.ini`); with co-op off the mod sets nothing of it up
  and the game plays exactly as in 1.3.9.
- **The selection frame follows the mouse smoothly.** Dragging a frame to select characters drew its corner under the
  cursor in most frames, but in the frame of each game tick where the game last read the mouse — in single player a
  dozen pixels behind when the mouse moved fast; in co-op, where the game learns about the drag 3 ticks later, up to
  a few hundred pixels, so the frame seemed to lag and show two or three times at once. Now every frame draws the
  corner under the cursor while the button is held, and where you let go after that.
- **Co-op fixes from the LAN tests:** characters no longer appear beside the map after centring the camera on a hero
  (the map picture was not redrawn); one false "out of sync" alarm (a guard's AI point made of memory addresses)
  removed; clearer log lines. A safety net in both modes redraws the map whenever its picture would not match the
  camera (`WorldGuard` in `SherwoodFix.log`).

## Features

**Performance and stability**
- Own in-memory DirectDraw + Direct3D 11 presentation (flip model) instead of the slow wrapper — no more lag in
  fights and while scrolling the camera.
- Borderless full-screen window, working Alt+Tab (the game no longer freezes after switching back), VSync, image
  scaling by shader (sharp pixels / sharp bilinear / soft). Optionally a borderless window smaller than the screen
  (`WindowWidth`, `WindowHeight`, `WindowX`, `WindowY` in `SherwoodFix.ini`).
- Extra frames between game ticks (the game runs its logic 25 times per second): smooth map scrolling, smooth cursor,
  smooth movement of characters and projectiles — at the monitor's refresh rate; game speed unchanged.
- The enlarged interface is filtered once and kept (it was filtered again in every frame): a frame at 2560×1440 costs
  about 4.5 ms of processor time instead of 10 ms, so the game holds the monitor's refresh rate. HD characters,
  trees and objects are drawn 8 pixels at a time (SSE2): on wooded levels a frame takes ~7 ms instead of ~11 ms
  (140 instead of 86 frames a second).
- If the graphics driver resets (update, sleep, a GPU hiccup), Direct3D 11 comes back by itself after a few seconds.
- The Windows key works while playing (the game blocked it; `WindowsKey` in `SherwoodFix.ini`).
- Input fixes (high polling rate mice, mouse re-acquired after Alt+Tab), audio fixes (hearing range on wide screens),
  hang watchdog, removed thread deadlock when scrolling with the screen edge.

**Graphics**
- High resolutions in the game's own menu (buttons 1920×1080, 2560×1440, 3840×2160).
- **HD mode** (internal width 2048 or more): the game composes the picture at full resolution and shows the map at
  zoom 2.0 (framing of a 1280×720 screen) — interface, texts and cursor stay sharp; the map reaches the bottom edge.
- **HD map backgrounds**, **HD characters and objects**, **HD icons**, **HD menu backgrounds** — from pictures
  prepared with AI models (4 variants, switchable while playing), colours matched to the original. Download them as
  ready-made packs — see "HD graphics" below.
- **Level in HD at every zoom** (1.3.0): below zoom 2.0 the map background is no longer enlarged original pixels but
  the HD picture (`HDLevelLayer=1` in the INI). Above 2.0, and already at 2.0 on a 4K monitor, the map background can
  be shown from **native 4K pictures** (4× the original, optional packs, `HDMaps4k=1`): blades of grass instead of
  enlarged pixels. Characters, objects and the interface are still drawn by the game in its 2× picture.
- Optional in-between frames for character animations (RIFE model) — animations 2× smoother. Since 2026-11-15 the
  frames are **sharp** (every pixel taken from one of the two moved frames instead of mixing them), so all accepted
  ones are shown — about 3× more transitions than before (`SherwoodHD-3-klatki-posrednie.zip`, updated in HD graphics
  pack 1; the quality lists for both the new and the first pack come with the mod archive). Since 1.2.9 also the
  level's own animations — pigeons, crows, ducks, hens, flags, smoke, flies… — have in-between frames, and what flies
  or swims moves along a smooth path instead of jumping every 80–160 ms; a second try added about 11,400 frames to the
  characters' moves the first pack had to skip (`SherwoodHD-4-klatki-posrednie-2.zip`).
- **Smooth zoom** (magnifier): zoom in and out in small steps (game keys, mouse wheel — about the cursor, the buttons
  in the corner), from "the whole level fills the screen" (no black bands) up to 4× closer. The engine renders at 1.0
  or 2.0 (HD pictures) and the graphics card magnifies the rest — only the world, the interface keeps its size; clicks
  land where you see them, the view reaches every edge of the level. Zooms started by the game itself (scripted
  scenes) are followed.
- **Water with waves and chimney smoke on HD backgrounds**: the game's water and smoke animations are tiny, heavily
  compressed pictures that repaint the ground under them. The water of the HD picture is moved by slow waves instead —
  reflections wobble and the light shifts with the waves, while the fine texture stays sharp (only the smooth part of
  the picture moves); the loop is prepared in the background when water comes into view. The smoke is drawn as its
  difference to the ground, blended over the HD picture and cross-faded between animation frames (no blurry patch, no
  jumps). F10 / `HDWater`: waves, stronger waves, still HD water, or the game's own frames.

**Interface**
- Mission interface 2× larger (each window grows from its own screen corner, clicks land where you see them), with an
  **HD font**: the letters of tooltips, messages, money and names come from upscaled versions of the game's own fonts
  (`hd\fonts\`, included in the mod archive) instead of being magnified 2×. **Its pictures are HD too** (since
  1.2.4): the portraits on their parchments, action and item icons, buttons, the hedge, the minimap's frame and the
  corner icons come from AI-upscaled versions of every picture in the game's interface file
  (`DATA\Interface\Default.res` → `hd\menu_parts\`, in the mod archive) instead of being smoothed 2×. The hedge along
  the bottom runs along the whole width with any number of characters; sword swings (hold the left button and draw)
  work at every zoom and are recognised as in the original game (before 1.2.7 the extra frames between game ticks
  made almost every line a normal strike). Green patches while **left Shift** is held are the game's own view of
  the places your men can reach behind obstacles or on top of rocks and stumps (manual p. 16), not a mod error.
- Minimap in the top-right corner; dragging on it moves the camera, the map window is moved by its edges. **Its size
  and picture can be chosen** (since 1.2.5, F10 → "MINIMAPA - WIELKOSC" / "MINIMAPA - OBRAZ"): classic 2× (as the
  rest of the interface), smaller 1.5×, larger 2.5×, large 3× or very large 5× (the tall maps of Nottingham and
  Derby stop at what fits above the hedge, about 4.4×); the classic picture, the classic picture upscaled, a **new
  picture made from the level's HD background**, or the new one **tinted like the old map on parchment** (the
  default). The new pictures are ready files in the mod archive (`hd\minimap\`, made with `tools\hd\make_minimaps.py`)
  — nothing is generated while you play. The Sherwood camp's own map picture shows a forest path, not the camp
  (perhaps on purpose; the camp itself shows no minimap): it stays, upscaled 4× (`MinimapCamp=1` in the INI: the
  real camp like the other levels).
- Menus and game dialogs (briefing, Esc menu, save/load, options) shown full-screen instead of a small 1024×768 box
  in the middle — **in HD**: menu backgrounds upscaled by AI (HD pack), and the letters, buttons, the briefing's
  parchment, seals (also highlighted under the cursor), portraits, the mouse cursor with its action icons (in a
  mission since 1.2.9, in menus and dialogs since 1.2.10) and the campaign map drawn from HD versions
  (`hd\fonts\`, `hd\menu_parts\`, in the mod archive). The campaign map is HD in every state of the campaign: all
  five castles (drawn and coloured, with their glow), flags, path markers and the Sheriff's army arrows — taken
  straight from the game's `DATA\Interface\Default.res` (`tools\hd\res_pictures.py`). Questions asked during a
  mission (mission won, start the chosen mission in the Sherwood camp) show the level behind them exactly as it was
  on the screen, tree tops and the hedge included, also at any zoom; the first briefing of a level shows the level at
  the zoom you will play with (no black band beside small levels). The portraits of the selected characters stand in
  an even row along the bottom (all of them, also with four or five selected); the skills tooltip of a merry man
  sits next to the pointer. Loading a saved game or a mission shows a black screen as in the original. The pictures
  of saved games show the world as you saw it (the smooth zoom's view, 4:3, without the interface - the game
  squeezed the whole screen into them, black bands included), and the load / save screens show the date and time
  of the save clicked under its picture. Optional
  **remade menu backgrounds** that fill the whole widescreen (`hd\menu\remake\`, made with `tools\hd\menu_remake.py`
  from pictures painted by an image AI; F10 → "MENU W HD"). The in-game menu (Esc) opens in ~0.08 s instead of ~0.4 s.
- **In-game settings panel — F10** (HD graphics, interface, minimap, smooth zoom, menus, VSync, filter, FPS counter,
  cursor speed); changes apply at once and are saved to `SherwoodFix.ini`.
- The game's options screen shows the real processor name and memory size (it showed "GenuineIntel" and at most
  4095 MB).

## Requirements

- Robin Hood: The Legend of Sherwood from **GOG** (installed with GOG Galaxy or with the installer from gog.com). The
  mod is made for the code of exactly that `Game.exe` (2 899 968 bytes). **Other editions (Steam, CD / DVD releases)
  and changed `Game.exe` files (cracks, other patches) are not supported**: the mod then shows a message at start,
  stays off and the game runs as without it.
- Windows 10 or 11, a graphics card with Direct3D 11. Nothing else to install (since 1.1.9 the mod needs no Visual C++
  redistributable).
- For co-op: a second PC with the same game and **the same mod version**, a network connection between the two (a
  home network, or the internet with a forwarded port or a gaming VPN) — see [Co-op](#co-op--two-players-new-in-140).

## Installation — the complete HD version, step by step

You need three things from the **Releases** page (right side of the repository page). Download the files listed
under **Assets** — not "Source code (zip)" / "Source code (tar.gz)": GitHub adds those two to every release by
itself, they hold only the source code and are not needed to play.
- [**the mod — newest version**](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/latest):
  `SherwoodEngineFix-v….zip` (about 144 MB),
- [**HD graphics pack 1**](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/tag/hd-pack-1):
  the HD pictures (7 archives, 3 of them required),
- optional: [**remade menu backgrounds 2**](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/tag/menu-remake-2)
  (`SherwoodEngineFix-menu-remake-2.zip`, 54 MB).

**Step 1 — find the game folder.** The folder with `Game.exe`, by default
`C:\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood`
(in GOG Galaxy: the game → ⚙ → Manage installation → Show folder).

**How to unpack into the game folder (all steps below).** Right-click the archive → *Extract All…* → *Browse…* →
choose the game folder → *Extract*. **Careful: Windows adds the archive's name to the path** (for example
`…\Robin Hood - The Legend of Sherwood\SherwoodHD-1-postacie-a`) — delete that last part, so that the path ends
with the game folder itself. The archives already contain the folder `hd` and the files of the mod; they must land
**right next to `Game.exe`**, not in a folder of their own. 7-Zip ("Extract here") or WinRAR work too. If Windows asks
whether to replace files, answer yes.

**Step 2 — the HD pictures.** Download these archives from *HD graphics pack 1*:

| Archive | Download | Unpacked | Contents | |
|---|---|---|---|---|
| `SherwoodHD-1-postacie-a.zip` | 1.1 GB | 2.0 GB | characters and all their animations (part 1), icons | **required** |
| `SherwoodHD-1-postacie-b.zip` | 1.1 GB | 2.0 GB | characters and all their animations (part 2) | **required** |
| `SherwoodHD-2-tla-dat2.zip` | 0.7 GB | 1.1 GB | all 20 map backgrounds, roofs, trees, objects, menu backgrounds (default variant `dat2`) | **required** |
| `SherwoodHD-3-klatki-posrednie.zip` | 1.6 GB | 3.0 GB | in-between frames: character animations 2× smoother (F9); new sharp frames since 2026-11-15 | recommended |
| `SherwoodHD-4-klatki-posrednie-2.zip` | 0.1 GB | 0.2 GB | in-between frames of the level's animations (birds, flags, smoke…) with a smooth flight path, and a second try for the characters (mod 1.2.9 or newer) | recommended |
| `SherwoodHD-5-mapy-4k-a.zip` | 1.16 GB | 1.7 GB | native 4K map backgrounds: crossroads, Sherwood camp, Derby, Leicester, Lincoln (mod 1.3.0 or newer) | optional |
| `SherwoodHD-5-mapy-4k-b.zip` | 1.19 GB | 1.7 GB | native 4K map backgrounds: Nottingham, York (mod 1.3.0 or newer) | optional |
| `SherwoodHD-wariant-aomr.zip` | 0.7 GB | 1.1 GB | another look of the backgrounds (F6 / F7) | optional |
| `SherwoodHD-wariant-sgi.zip` | 0.7 GB | 1.4 GB | another look of the backgrounds (F6 / F7) | optional |
| `SherwoodHD-wariant-ultrasharp.zip` | 0.7 GB | 1.1 GB | another look of the backgrounds (F6 / F7) | optional |

Required only: 2.9 GB to download, 5.1 GB on disk. Everything: 8.9 GB to download, 15.1 GB on disk.

Unpack **each** archive into the game folder (see above). Afterwards the game folder holds `hd\maps\…`,
`hd\sprites\…` and `hd\menu\…`. Check: `hd\sprites\_common\` must contain `sprites.idx`, `sprites.dat` **and**
`sprites.dat.2` (from the two character archives). The downloaded `.zip` files can be deleted afterwards.

**Step 3 — the mod (after the HD pictures).** Unpack `SherwoodEngineFix-v….zip` (the newest release) into the game
folder — **after** the HD archives: it carries newer versions of some small HD files of the pack. Afterwards
`winmm.dll` and `SherwoodFix.ini` lie **right next to `Game.exe`**. (The archive holds: `winmm.dll`, `SherwoodFix.ini`,
`README.md`, `URUCHOM_COOP.cmd` (starts the game without administrator rights, for co-op), the HD fonts `hd\fonts\`,
HD pictures of the interface, menus and dialogs `hd\menu_parts\` (about 960),
the HD pictures of the opened minimap `hd\minimap\`,
run-time icons `hd\sprites\_icons\`, small files and the credits' background in `hd\menu\<variant>\`, and the lists of
the in-between frames `hd\sprites\_between\between.q`, `between.v1.q`, `between.t`.) Updating from an older version:
unpack the new archive over it; keep your `SherwoodFix.ini` if you changed settings (answer "skip" for that one file).

**Step 4 (optional) — new menu backgrounds.** `SherwoodEngineFix-menu-remake-2.zip` from
[remade menu backgrounds 2](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/tag/menu-remake-2):
six backgrounds (main menu, options, sound and graphics options, load / save, the parchment screen and the credits)
painted anew by an image AI after the original ones, filling the whole widescreen screen; the question whether to
quit shows the main menu's. Unpack into the game folder (it adds `hd\menu\remake\`). In the game: F10 →
"MENU W HD (TLA, NAPISY)" switches between the new backgrounds, the upscaled originals and the original menus.

**Step 5 — play.** Start the game as usual (GOG Galaxy or the shortcut). At the start of a mission the name of the HD
variant appears at the top of the screen for 3 s (for example `GRAFIKA HD: DAT2`) — that is the sign that everything
is in place. F8 compares with the original graphics, F10 opens the mod's settings.

**Monitor resolution — leave it as it is.** The game renders at 2560×1440 (HD mode) and the picture is scaled to your
screen, whatever its resolution (1080p, 1440p, 4K, other aspect ratios with black bars). Do **not** set a smaller
`Width` in `SherwoodFix.ini` and do not choose 1920×1080 in the game's own Options → Graphics: below a width of 2048
the HD mode (HD graphics, 2× interface, smooth zoom) switches off.
Every option is described in the INI file itself (comments in Polish); the most important ones can be changed in the
F10 panel.

**Uninstall:** delete `winmm.dll` and the `hd` folder (and optionally `SherwoodFix.ini`, `SherwoodFix.log`).

## Co-op — two players (new in 1.4.0)

Two PCs play **the same mission in one game world**. Each player has their own camera, zoom and selection; the
merry men are shared out between you — a hero the other player has selected cannot be selected until they let go of
him. The game stays the original: both PCs run the whole simulation in lockstep (the same commands at the same game
tick), so there is no "server picture" — every PC draws its own view, in its own HD settings.

**What both players need**
- the GOG game and **the same mod version** (1.4.0 on both — a different `winmm.dll` is refused with the reason on
  the screen). The HD packs and display settings are each player's own (they only change the picture); 2560×1440
  is recommended on both;
- the game **without administrator rights**: co-op refuses a game running as administrator (network safety) and says
  `CO-OP WYLACZONE - GRA JAKO ADMINISTRATOR` at the top. The GOG installer marks `Game.exe` "Run as administrator".
  Start the game with **`URUCHOM_COOP.cmd`** from the game folder (in the mod archive; it starts `Game.exe` without
  administrator rights and changes nothing), or untick *Run this program as an administrator* in `Game.exe` →
  *Properties* → *Compatibility* (also under *Change settings for all users*);
- a game in `C:\Program Files (x86)\…` works too, but there Windows keeps what a game without administrator rights
  writes into its folder — the co-op saves, `SherwoodFix.log`, the F10 changes — in
  `%LOCALAPPDATA%\VirtualStore\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood\` (paste
  that into Explorer's address bar; the game started as administrator does not see those files). A game folder outside
  *Program Files* (for example `C:\GOG Games\…`, chosen when installing) avoids that.

**Setting up — the F10 panel.** F10 → the last row **"KOOPERACJA (GRA WE DWOJE)"** (or the Tab key) opens the co-op
page; arrows / click choose a row, Enter changes it, text is typed with the keyboard (Enter saves, Esc cancels).
Everything is saved into `SherwoodFix.ini` (section `[Coop]`, described there).

*The host (opens the session):*
1. F10 → KOOPERACJA: **ROLA** = `GOSPODARZ`; **HASLO - WYGENERUJ NOWE** makes a session password (at least 8
   characters; **HASLO - POKAZ** shows it); **IMIE** = the name the other player sees. The first time co-op is
   switched on, the role row says `PO RESTARCIE` — quit and start the game again (with `URUCHOM_COOP.cmd`).
2. Load a game — *Play → Continue* or *Load*, a mission or the Sherwood camp. The session opens by itself:
   `CO-OP: CZEKAM NA GRACZA` at the top; the world waits until the partner has joined. Windows may ask about its
   firewall for `Game.exe` — allow it (tick both network types).
3. Give the partner your **address**, the **port** (28100) and the **password** — privately (a message, not a public
   chat or a stream). The address: on a home network your PC's local IPv4 address (`ipconfig`, e.g. `192.168.1.10`);
   over the internet your public address (any "what is my IP" page) or your address in the gaming VPN.

*The partner (joins):*
1. F10 → KOOPERACJA: **ROLA** = `DOLACZ`, **ADRES GOSPODARZA**, **HASLO SESJI** (the host's), **IMIE**. The first
   time: quit and start the game again (with `URUCHOM_COOP.cmd`).
2. Stay in the **main menu** and click nothing: `CO-OP: LACZENIE...`, then `SYNCHRONIZACJA` — the game loads the
   host's game by itself. `CO-OP: GRA - D=3, PING .. MS` at the top means you play together. (A wrong password: fix
   it on the same page and press **DOLACZ** — no restart needed.)

The page also shows the session's state, the players, the ping, and has **OTWORZ SESJE**, **DOLACZ** and
**ROZLACZ** (leave the session — the other one plays on alone).

**Over the internet.** The partner connects to the host's PC through the host's router:
- the **host** forwards **TCP port 28100** in the router to the PC's local address (one rule, TCP only, no DMZ, no
  "UPnP for everything") and gives the PC a fixed local address there (DHCP reservation); the partner opens nothing;
- if the router's WAN address differs from the one "what is my IP" shows (or starts with `100.64.`–`100.127.`, `10.`,
  `172.16.`–`172.31.`, `192.168.`), the internet provider shares one address between customers (CGNAT) and port
  forwarding cannot work — then both install the same **gaming VPN** (Tailscale, ZeroTier, Radmin VPN…) and the
  partner types the host's VPN address; no port forwarding needed;
- the game listens only while a session waits for the partner (and for 2 minutes after a lost connection, only for
  that partner) — nothing answers on the port in the menus or after the game. Switch the router rule off when you are
  done anyway;
- the password never travels in the clear, but the connection is **not encrypted** (commands and the saved game can be
  seen on the way) — play with people you trust, from home networks. Do not share `SherwoodFix.ini` (it holds the
  password).

**How it plays**
- Each player selects **their own heroes**; a diamond in the player's colour hangs over every hero someone holds
  (host amber, partner blue; yours smaller with a white rim), the portrait strip shows the same. Clicking a hero the
  other one holds is refused and shows the holder's name. Keys for "the whole party" act on your own heroes.
- **The Esc menu and Alt+Tab do not pause the other player** — the world goes on, as in other multiplayer games.
- **The host decides**: saving, loading and "Restart mission" (they apply to both), starting a mission from the camp
  (V), the campaign map and the question at the end of a mission. The partner sees `CO-OP: GOSPODARZ WYBIERA...`
  meanwhile; "Exit" at the partner's means leaving the session.
- **Mission texts and dialogues** open for both at the same moment; the game goes on when both have closed theirs
  (`CZEKAM NA: <name> - CZYTA OKNO` shows who is still reading). The host can make them close by themselves after N
  seconds (`StoryClose` in the INI, or on the F10 page).
- In the **Sherwood camp** both select their heroes and send them to the exit with the green "Select team" icon.
- Commands take effect **3 game ticks (~0.12 s)** after you give them, on both PCs at once — the price of lockstep;
  on a slow connection the delay grows by itself. When one PC stalls (a long load, a busy laptop), the other one waits.
- **Saves:** co-op uses its own folder, `Data\Savegame_coop`. The first time co-op is switched on, your profiles and
  saves are copied there from `Data\Savegame`; from then on the co-op campaign has its own saves and your single-player
  saves are never touched.
- **If someone drops out:** the partner quits or loses the connection → the host plays on alone (after ~3 s), the
  partner's heroes are free; the partner starts the game again and returns **to their place** (within 2 minutes,
  short synchronisation). The host quits → the partner sees `CO-OP: GOSPODARZ ZAKONCZYL SESJE` and can play on alone.
- **If the two games ever drift apart** (`CO-OP: ROZJAZD STANU...`), the host re-synchronises both by itself after
  2–3 s (a short pause, `SYNCHRONIZACJA`) — click nothing. Please send `SherwoodFix.log` from both PCs (and the
  `coop\coop_div_*` files from the game folders) if that happens.

## If it does not work

1. **Start the game once, then look into the game folder: is there a file `SherwoodFix.log`?**
   - **No** — the mod is not loaded. `winmm.dll` is not right next to `Game.exe` (most often it was unpacked into a
     folder of its own, see "How to unpack" above), or an antivirus program removed it (the mod is an unsigned DLL
     that changes the game's code in memory; restore it from the quarantine and allow it).
   - **Yes** — open it: the first lines say what the mod found.
2. **A message "this Game.exe is not the GOG edition"** (log: `Game.exe is not the GOG edition`) — the game is not the
   GOG edition, or `Game.exe` was changed by another program. The mod works only with the original GOG `Game.exe`
   (2 899 968 bytes); reinstall the game from GOG.
3. **The game starts, but looks like the original** (small picture, no HD): check that `Width=2560` and `Height=1440`
   are in `SherwoodFix.ini` (or at least a width of 2048; the game's Options → Graphics → 2560*1440 sets it back), and
   that the `hd` folder lies next to `Game.exe` (not
   `hd\hd\…` or `SherwoodHD-…\hd\…`): `hd\maps\dat2\` must hold `.hdmap` files and `hd\sprites\_common\` the files
   named in step 2. F8 must not be switched to "ORYGINAL".
4. **The game quits after a while with "out of memory"** (older versions, full HD mode): update to 1.3.9 or newer. A
   clean GOG `Game.exe` has only 2 GB of address space (log: `LARGE_ADDRESS_AWARE=DISABLED`); since 1.3.9 the mod
   adapts to it by itself. Optionally the 4 GB flag can be set on `Game.exe` with a "4GB patch" tool (make a copy of
   `Game.exe` first) - it gives the game twice the room, but the mod does not need it.
5. **Co-op does not start or connect:**
   - `CO-OP WYLACZONE - GRA JAKO ADMINISTRATOR` → start the game with `URUCHOM_COOP.cmd` (see "Co-op" above);
   - the F10 page says `WYLACZONA` or `PO RESTARCIE` → choose the role, then quit and start the game again;
   - the partner stays at `CO-OP: LACZENIE ...` → the host has not loaded a game yet (no `CZEKAM NA GRACZA` at the
     top), the address is wrong (on a home network the host's local `192.168.…` address, over the internet the public or
     VPN one), Windows' firewall blocks `Game.exe` on the host (Control Panel → Windows Defender Firewall → *Allow an app*
     → `Game.exe` → both boxes), or the router has no TCP 28100 rule (CGNAT: use a gaming VPN);
   - a refusal naming another version → both PCs need the same mod archive;
   - a wrong password → correct it on the F10 page and press DOLACZ.
6. **When asking for help, attach `SherwoodFix.log`** from the game folder (it is written anew at every start) — for
   co-op from both PCs. A game in *Program Files* started without administrator rights (co-op) writes it into the
   `VirtualStore` folder named in "Co-op" above.

## Recording and streaming (OBS)

Tested with OBS 33: **Game Capture records the mod's picture.** Four things get in the way:

1. **The game runs as administrator** — the GOG installer marks `game.exe` so (that is why Windows asks for
   permission when the game starts). OBS without administrator rights cannot hook into it, and its hotkeys do not
   react while the game is in front (only after Alt+Tab). → **Start OBS as administrator** (right-click its shortcut →
   *Run as administrator*; for good: *Properties → Compatibility → Run this program as an administrator*).
   `SherwoodFix.log` says at the start whether the game runs as administrator.
2. **The game pauses whenever its window is not in front** (as it always did): while you click around in OBS, the
   game draws nothing and the capture's preview stays black or frozen. Back in the game, the picture is there — start
   and stop the recording with OBS's hotkeys.
3. In the Game Capture's properties, **untick "Use anti-cheat compatibility hook"**. That hook waits for a message to
   the game's thread, and the game only reads its own window's messages, so it hooks late or not at all; without it,
   OBS hooked at once in every test.
4. **Two graphics units** (a processor with graphics of its own, e.g. AMD Ryzen 7000/9000, or a laptop): since 1.2.6 the
   mod draws on the most powerful card (`SherwoodFix.log`: `Present: Direct3D 11 on …`; `GPU=1` in the INI = Windows'
   choice as before). If the game and OBS still run on different cards, tick *SLI/Crossfire Capture Mode (Slow)* in the
   Game Capture's properties.

Window Capture with the capture method *Modern (WGC)* (older OBS: *Windows 10 (1903 and up)*) records only the game's
window too. Display Capture always works, but records the whole screen.

## Mod keys

| Key | Action |
|---|---|
| F10 | mod settings panel (in menus, game dialogs and missions); its second page, **co-op**, with Tab or the last row |
| F8 | HD background ↔ original (quick comparison) |
| F7 / F6 | next / previous HD graphics variant |
| F9 | in-between frames of animations — characters and the level's own (when installed) |

These keys can be changed in the game's own **Options → Keyboard** (since 1.3.6 the rows "Mod: …" at the end of the
list — click a row, press a key; "Domyślne 1 / 2" also put the mod's defaults back) or in the F10 panel (rows
"KLAWISZ: …", Enter or click, then the key; "KLAWISZE - PRZYWROC DOMYSLNE" resets them). The bottom-right corner of
the menus shows the mod's version and the panel's key.

Quick save and quick load are the game's own keys (F1 and F5, unless changed in the game's Options → Keyboard). The
F10 panel ("KLAWISZ SZYBKIEGO ZAPISU" / "KLAWISZ SZYBKIEGO ODCZYTU") or `QuickSaveKey=` / `QuickLoadKey=` in
`SherwoodFix.ini` move them to another key, or leave an action without any key (`none` — for example so that a game
is never loaded by accident). The game's own key settings stay as they are.

## HD graphics — how they were made

The HD packs (installation above) need mod version 1.1.0 or newer (the characters' store comes in two parts). Without
HD pictures the mod works normally (original graphics, sharply enlarged).

The pictures were made from the original game files with the tools in `tools\hd\` (Python 3 + PyTorch), which can
also rebuild them from your own copy of the game:

- `extract_maps.py`, `upscale_variants.py` — map backgrounds (variants: `dat2`, `sgi`, `ultrasharp`, `aomr`),
- `extract_sprites.py`, `upscale_sprites.py`, `upscale_icons.py` — characters, objects, icons,
- `upscale_menu.py` — menu backgrounds (the mod collects them into `hd\work\menu_frames\` by itself),
- `res_pictures.py`, `upscale_menu_parts.py` — the pictures of the interface, menus and dialogs,
- `minimap_pictures.py`, `make_minimaps.py` — the opened minimap: the game's map pictures (`DATA\Levels\*\*.min`)
  and new ones made from the levels' HD backgrounds,
- `make_inbetweens.py` + `rife_net.py` — in-between animation frames,
- `tools\make_hd_packs.py` — packs them into the archives above.

AI models used (they are not included; licences and sources: `docs\UPSCALE_MODELS.md`): 4xNomos2_hq_dat2 and
2xAoMR_mosr by Phhofm (CC-BY-4.0), 4x SGI by ChrisNonyminus (GPL-3.0), 4x-UltraSharp by Kim2091 (CC-BY-NC-SA-4.0 —
the `ultrasharp` variant and the icons are for non-commercial use), RIFE by hzwer et al. (MIT). The layout of the
`hd\` folder is described in `hd\CZYTAJ.txt`, the whole HD mode in `docs\HD_MODE.md` (documentation is in Polish).

## Known limitations

- The engine itself has only three zoom levels (0.5 / 1 / 2); the smooth zoom magnifies its 1.0 or 2.0 picture. Below
  2.0 the level's background is shown from the HD picture (since 1.3.0, `HDLevelLayer=1`; before, original pixels), while
  characters and objects, drawn by the engine at 1.0, are magnified. Above 2.0 the background comes from the native 4K
  picture when the optional 4K map packs are installed (`HDMaps4k=1`: on a 2560×1440 monitor from zoom about 2.2,
  on a 4K monitor from 2.0; 0 = off, 2 = also below that, for comparison) and from the magnified HD picture otherwise.
  Characters, trees, shadows and the interface cannot be native 4K — the game draws them into its 2× picture.
- Behind the game's questions and briefings in a mission the level is shown from the game's own picture, magnified
  — a little softer than the HD view around it while the question is up.
- **Co-op is new.** It was tested on a home network (two PCs, missions and the Sherwood camp) and in automated
  two-instance runs; play over the internet works the same way but has seen less testing so far. Two players.
  Commands act ~0.12 s after you give them (lockstep). If the two games ever drift apart, the host re-synchronises
  them by itself (a pause of about a second). Only the host saves and loads. The connection is not encrypted.

## Building from source

Visual Studio 2022 or newer (C++, CMake), configuration **Win32 / Release**. MinHook is fetched by CMake
(FetchContent).

```
cmake -S src -B src/build -A Win32
cmake --build src/build --config Release
```

Output: `src\build\Release\winmm.dll`. The script `tools\deploy.ps1` builds and copies the library into the game
folder; `tools\make_release.ps1` packs the release archive. The co-op code is built in by default since 1.4.0
(`-DSHERWOODFIX_COOP=OFF` builds the mod without it; with it, co-op still runs only with `[Coop] Enabled=1`).

## Documentation (in Polish)

- `docs\PLAN.md` — plan, course of work and test results,
- `docs\HD_MODE.md` — HD mode, 2× interface, menus, F10 panel, background test mode,
- `docs\RE_NOTES.md`, `docs\DDRAW_USAGE.md`, `docs\OBJECT_RENDER.md`, `docs\ZOOM_CAMERA.md`, `docs\HUD_STRIP.md`,
  `docs\SPRITE_BANK.md` — verified addresses and structure of `Game.exe` (partly in English),
- `docs\COOP_PLAN.md` and `docs\coop\` — the co-op: design (lockstep, player views, synchronisation), work packages,
  test results; `docs\coop\INTERNET_PL.md` — port, firewall, address and password for play over the internet,
- `tools\` — disassembler helper (`rh.py`), control of a hidden game instance for background tests, HD tools.

## Disclaimer

A fan project, not affiliated with Spellbound Entertainment, GOG or the rights holders of the game. The repository
contains no game files and no graphics derived from them. You need a legal copy of the game. Use at your own risk —
back up your save games.
