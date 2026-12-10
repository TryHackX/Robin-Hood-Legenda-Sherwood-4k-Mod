# Robin Hood: The Legend of Sherwood — 4K / 1440p / Full HD mod with HD graphics, smooth animations and co-op (SherwoodEngineFix)

An unofficial modification for **Robin Hood: The Legend of Sherwood** (Spellbound, 2002), **GOG** edition: smooth and
sharp play on today's PCs and monitors (Full HD, 1440p, 4K, 60–240 Hz), HD graphics made with AI models from the
original game files, smoother animations — and **co-op: the campaign for two players** on two PCs, at home or over the
internet. The mod is a single `winmm.dll` next to `Game.exe`; no game files are changed.

**[Download](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/latest)** ·
**[How to install](#installation)** · [Co-op](#co-op-for-two-players) · [Keys and settings](#keys-and-settings) ·
[If it does not work](#if-it-does-not-work) ·
[Changelog](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/blob/main/CHANGELOG.md)

## Support the project

The mod is free. If you enjoy it and would like to support further work on it, a donation is very welcome — thank
you!

<table>
  <thead>
    <tr><th>Currency</th><th>Network</th></tr>
  </thead>
  <tbody>
    <tr><td><b>Monero</b> (XMR)</td><td>Monero</td></tr>
    <tr><td colspan="2"><code>45hvee4Jv7qeAm6SrBzXb9YVjb8DkHtFtFh7qkDMxS9zYX3NRi1dV27MtSdVC5X8T1YVoiG8XFiJkh4p9UncqWGxHi4tiwk</code></td></tr>
    <tr><td><b>Bitcoin</b> (BTC)</td><td>Bitcoin (on-chain)</td></tr>
    <tr><td colspan="2"><code>bc1qncavcek4kknpvykedxas8kxash9kdng990qed2</code></td></tr>
    <tr><td><b>Ethereum</b> (ETH)</td><td>Ethereum (mainnet)</td></tr>
    <tr><td colspan="2"><code>0xa3d38d5Cf202598dd782C611e9F43f342C967cF5</code></td></tr>
  </tbody>
</table>

## At a glance

**Every screen, one setting.** The game draws its picture at 2560×1440 (the mod's HD mode) and the graphics card
scales it to your monitor — leave the resolution at 2560×1440 whatever screen you have:

| Monitor | What you get |
|---|---|
| **Full HD** 1920×1080 | the 2560×1440 picture scaled down smoothly — sharper than the game drawn at 1080p; HD map, characters, 2× interface, smooth zoom |
| **1440p** 2560×1440 | pixel for pixel, the sharpest picture |
| **4K** 3840×2160 | the picture enlarged 1.5× with a filter of your choice (F10); with the optional **native 4K map packs** the ground is drawn in real 4K detail already at the default zoom |
| ultrawide, 16:10, other | scaled to fit, black bars at the sides or top |

**Smooth motion and animations.**
- Map scrolling, characters, arrows and the cursor move smoothly **at your monitor's refresh rate** (60, 120, 144,
  240 Hz) — the game still runs its logic 25 times a second, the mod draws the frames in between. Game speed unchanged.
- **In-between animation frames** (AI-made, optional HD archives 3 and 4): the characters' animations about 2×
  smoother, the level's own animations too — birds, ducks, hens, flags, smoke — and what flies or swims follows a
  smooth path. F9 switches them.
- **Water with waves and chimney smoke** on the HD map backgrounds, **smooth zoom** (mouse wheel, from the whole level
  to 4× closer).

**Co-op for two players — new in 1.4.0.** Two PCs, the same mission: each player with their own camera and their own
heroes, on a home network or over the internet. Off until you switch it on — see [Co-op](#co-op-for-two-players).

## Installation

**You need:** Robin Hood: The Legend of Sherwood from **GOG** (GOG Galaxy or the installer from gog.com), Windows 10
or 11, a graphics card with Direct3D 11, and about 6 GB of free disk space (15 GB with everything optional). Nothing
else to install. Other editions of the game (Steam, CD / DVD) and changed `Game.exe` files are not supported — the mod
then says so at the start and stays off.

**Languages:** the GOG game has one `Game.exe` for all its language versions (the language is a separate folder, e.g.
`1045` for Polish), so the mod works with each of them and the game keeps its language. The mod's own texts — the F10
panel and its messages on the screen — are in **English or Polish**: Polish with the Polish game, English with any
other. To choose: F10 → the row **"JEZYK MODA / MOD LANGUAGE"** (auto / Polski / English), or `Language=auto|pl|en`
in `SherwoodFix.ini`. This README names the English texts, the Polish ones in brackets where it helps.

### Step 1 — download

Everything comes from this repository's Releases. Take the files from the **Assets** list — never "Source code (zip)"
or "Source code (tar.gz)": GitHub adds those two to every release, they are not needed to play.

| | File | Size | What it is |
|---|---|---|---|
| **required** | **`SherwoodEngineFix-v….zip`** from the [**newest release**][mod] | 144 MB | **the mod itself** |
| **required** | [`SherwoodHD-1-postacie-a.zip`][1a] | 1.07 GB | HD characters and their animations, part 1; icons |
| **required** | [`SherwoodHD-1-postacie-b.zip`][1b] | 1.08 GB | HD characters and their animations, part 2 |
| **required** | [`SherwoodHD-2-tla-dat2.zip`][2] | 725 MB | HD map backgrounds, roofs, trees, objects, menu backgrounds |
| recommended | [`SherwoodHD-3-klatki-posrednie.zip`][3] | 1.62 GB | in-between frames: the characters' animations 2× smoother |
| recommended | [`SherwoodHD-4-klatki-posrednie-2.zip`][4] | 110 MB | in-between frames of the level's animations (birds, flags, smoke…) |
| optional | [`SherwoodHD-5-mapy-4k-a.zip`][5a] + [`SherwoodHD-5-mapy-4k-b.zip`][5b] | 1.13 + 1.16 GB | the maps in native 4K — for 4K monitors and close zoom |
| optional | [`SherwoodEngineFix-menu-remake-2.zip`][menu] | 51 MB | new menu backgrounds that fill the widescreen |
| optional | [`aomr`][va], [`sgi`][vs], [`ultrasharp`][vu] (`SherwoodHD-wariant-….zip`) | ~0.7 GB each | other looks of the map backgrounds (F6 / F7) |

The required files: about 3 GB to download, 5 GB on disk. Everything: about 9 GB to download, 15 GB on disk.

[mod]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/latest
[1a]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-1-postacie-a.zip
[1b]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-1-postacie-b.zip
[2]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-2-tla-dat2.zip
[3]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-3-klatki-posrednie.zip
[4]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-4-klatki-posrednie-2.zip
[5a]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-5-mapy-4k-a.zip
[5b]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-5-mapy-4k-b.zip
[menu]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/menu-remake-2/SherwoodEngineFix-menu-remake-2.zip
[va]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-wariant-aomr.zip
[vs]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-wariant-sgi.zip
[vu]: https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/download/hd-pack-1/SherwoodHD-wariant-ultrasharp.zip

### Step 2 — find the game folder

The folder with `Game.exe` — by default
`C:\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood`
(in GOG Galaxy: the game → ⚙ → *Manage installation* → *Show folder*).

### Step 3 — unpack everything into the game folder, the mod last

Every archive is unpacked **into the game folder itself** — the archives already hold the `hd` folder and the mod's
files at the right places. Order: **first the HD archives** (in any order) and the menu backgrounds, **then the mod
archive** — it carries newer versions of some small HD files. When Windows asks whether to replace files: **yes**.

With Windows: right-click the archive → *Extract All…* → *Browse…* → choose the game folder → **delete the archive's
name that Windows adds at the end of the path** → *Extract*.

```text
wrong:  C:\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood\SherwoodHD-1-postacie-a
right:  C:\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood
```

With 7-Zip or WinRAR: copy the archives into the game folder, select **all the HD archives** → *Extract Here*, then
the **mod archive** on its own → *Extract Here* → overwrite all; the `.zip` files can be deleted afterwards. A game in
*Program Files*: Windows asks for administrator permission to write there — allow it.

### Step 4 — check the folder

```text
Robin Hood - The Legend of Sherwood\         <- the game folder
├── Game.exe, Data\, …                       <- the game
├── winmm.dll                                <- the mod
├── SherwoodFix.ini                          <- the mod's settings
├── URUCHOM_COOP.cmd                         <- starts the game for co-op
├── README.md
└── hd\                                      <- the HD graphics
    ├── maps\dat2\                           <- map backgrounds (.hdmap files)
    ├── sprites\_common\                     <- characters: sprites.idx, sprites.dat, sprites.dat.2
    ├── sprites\dat2\  sprites\_icons\  menu\dat2\  fonts\  menu_parts\  minimap\
    ├── sprites\_between\ …                  <- in-between frames (archives 3 and 4)
    └── maps4k\dat2\                         <- the native 4K maps (archives 5a and 5b)
```

`winmm.dll` must lie right next to `Game.exe`. If you see `…\SherwoodHD-1-postacie-a\hd\…` or `…\hd\hd\…`, an
archive went into a folder of its own — move its `hd` folder into the game folder (merge it with the one there).

### Step 5 — play

Start the game as usual (GOG Galaxy or the shortcut). The mod starts the game at **2560×1440** — keep that on every
monitor, Full HD, 1440p or 4K (the picture is scaled to your screen; if you changed it in the game's **Options →
Graphics**, choose 2560×1440 there again — below a width of 2048 the HD mode switches off). At the start of a mission
`HD GRAPHICS: DAT2` (Polish: `GRAFIKA HD: DAT2`) appears at the top for a few seconds — everything is in place.
**F10** opens the mod's settings, F8 compares with the original graphics.

### Updating to a new version

Download only the newest `SherwoodEngineFix-v….zip` and unpack it into the game folder over the old files (answer
"skip" for `SherwoodFix.ini` if you changed settings in it — new options get their defaults). The HD archives stay;
download one again only when a release says so.

### Only the mod, without the HD graphics

Unpack just the mod archive: smooth play, Alt+Tab, high resolutions, the 2× interface with its HD pictures and fonts,
full-screen menus, smooth zoom and co-op all work; the maps and characters stay the original pictures, sharply
enlarged.

### Uninstall

Delete `winmm.dll`, `SherwoodFix.ini`, `URUCHOM_COOP.cmd` and the `hd` folder (and `SherwoodFix.log`; the co-op saves
are in `Data\Savegame_coop`).

## Co-op for two players

Two PCs play **the same mission in one game world**. Each player has their own camera, zoom and selection; the
merry men are shared out between you — a hero the other player has selected cannot be selected until they let go of
him. The game stays the original: both PCs run the whole simulation in lockstep (the same commands at the same game
tick), so there is no "server picture" — every PC draws its own view, in its own HD settings.

**What both players need**
- the GOG game in **the same language** and **the same mod version** on both PCs (a different `winmm.dll` or another
  language of the game is refused with the reason on the screen). The HD packs, display settings and the mod's own
  language are each player's own (they only change the picture); 2560×1440 is recommended on both;
- the game **without administrator rights**: co-op refuses a game running as administrator (network safety) and says
  `CO-OP OFF - GAME RUNS AS ADMINISTRATOR` at the top. The GOG installer marks `Game.exe` "Run as administrator".
  Start the game with **`URUCHOM_COOP.cmd`** from the game folder (in the mod archive; it starts `Game.exe` without
  administrator rights and changes nothing), or untick *Run this program as an administrator* in `Game.exe` →
  *Properties* → *Compatibility* (also under *Change settings for all users*);
- a game in `C:\Program Files (x86)\…` works too, but there Windows keeps what a game without administrator rights
  writes into its folder — the co-op saves, `SherwoodFix.log`, the F10 changes — in
  `%LOCALAPPDATA%\VirtualStore\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood\` (paste
  that into Explorer's address bar; the game started as administrator does not see those files). A game folder outside
  *Program Files* (for example `C:\GOG Games\…`, chosen when installing) avoids that.

**Setting up — the F10 panel.** F10 → the last row **"CO-OP (TWO PLAYERS)"** (Polish: "KOOPERACJA (GRA WE DWOJE)";
or the Tab key) opens the co-op page; arrows / click choose a row, Enter changes it, text is typed with the keyboard
(Enter saves, Esc cancels). Everything is saved into `SherwoodFix.ini` (section `[Coop]`, described there).

*The host (opens the session):*
1. F10 → CO-OP: **ROLE** = `HOST` (`GOSPODARZ`); **PASSWORD - GENERATE NEW** makes a session password (at least 8
   characters; **PASSWORD - SHOW** shows it); **NAME** = the name the other player sees. The first time co-op is
   switched on, the role row says `AFTER RESTART` — quit and start the game again (with `URUCHOM_COOP.cmd`).
2. Load a game — *Play → Continue* or *Load*, a mission or the Sherwood camp. The session opens by itself:
   `CO-OP: WAITING FOR PLAYER` at the top; the world waits until the partner has joined. Windows may ask about its
   firewall for `Game.exe` — allow it (tick both network types).
3. Give the partner your **address**, the **port** (28100) and the **password** — privately (a message, not a public
   chat or a stream). The address: on a home network your PC's local IPv4 address (`ipconfig`, e.g. `192.168.1.10`);
   over the internet your public address (any "what is my IP" page) or your address in the gaming VPN.

*The partner (joins):*
1. F10 → CO-OP: **ROLE** = `JOIN` (`DOLACZ`), **HOST ADDRESS**, **SESSION PASSWORD** (the host's), **NAME**. The
   first time: quit and start the game again (with `URUCHOM_COOP.cmd`).
2. Stay in the **main menu** and click nothing: `CO-OP: CONNECTING...`, then `CO-OP: SYNCING...` — the game loads
   the host's game by itself. `CO-OP: PLAYING - D=3, PING .. MS` at the top means you play together. (A wrong
   password: fix it on the same page and choose **JOIN** — no restart needed.)

The page also shows the session's state, the players, the ping, and has **OPEN SESSION**, **JOIN** and
**DISCONNECT** (leave the session — the other one plays on alone).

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
- **Saving:** either player saves — the quick save key or *Save* in the Esc menu; the save is made at the same moment on
  both PCs. A quick save lands in the quick save slot of both; a save from the menu keeps its name on the PC that made
  it, and the other PC keeps its copy as `CoopGospodarz` (the host's) or `CoopGracz2` (the partner's).
- **The host decides**: loading and "Restart mission" (they apply to both), starting a mission from the camp (V), the
  campaign map and the question at the end of a mission. The partner sees `CO-OP: HOST IS CHOOSING...` meanwhile;
  "Exit" at the partner's means leaving the session.
- **Friendly fire:** the co-op page's row **FRIENDLY FIRE** switches it during the game, for both at once — `ON` as in
  the game (a sweep, an arrow or a net can hurt your own heroes), `OFF` your heroes never harm each other. The host's
  setting (`FriendlyFire` in the INI) applies when a session starts.
- **Mission texts and dialogues** open for both at the same moment; the game goes on when both have closed theirs
  (`WAITING FOR: <name> - READING` shows who is still reading). The host can make them close by themselves after N
  seconds (the F10 row **AUTO-CLOSE MISSION WINDOWS**, or `StoryClose` in the INI).
- In the **Sherwood camp** both select their heroes and send them to the exit with the green "Select team" icon.
- Commands take effect **3 game ticks (~0.12 s)** after you give them, on both PCs at once — the price of lockstep;
  on a slow connection the delay grows by itself. When one PC stalls (a long load, a busy laptop), the other one waits.
- **Saves:** co-op uses its own folder, `Data\Savegame_coop`. The first time co-op is switched on, your profiles and
  saves are copied there from `Data\Savegame`; from then on the co-op campaign has its own saves and your single-player
  saves are never touched.
- **If someone drops out:** the partner quits or loses the connection → the host plays on alone (after ~3 s), the
  partner's heroes are free; the partner starts the game again and returns **to their place** (within 2 minutes,
  short synchronisation). The host quits → the partner sees `CO-OP: HOST ENDED THE SESSION` and can play on alone.
- **If the two games ever drift apart** (`OUT OF SYNC`), the host re-synchronises both by itself after 2–3 s (a short
  pause, `CO-OP: SYNCING...`) — click nothing. Please send `SherwoodFix.log` from both PCs (and the
  `coop\coop_div_*` files from the game folders) if that happens.

## Keys and settings

| Key | Action |
|---|---|
| F10 | the mod's settings panel (in menus, game dialogs and missions); its second page, **co-op**, with Tab or the last row |
| F8 | HD background ↔ original (quick comparison) |
| F7 / F6 | next / previous HD graphics variant |
| F9 | in-between frames of animations — characters and the level's own (when installed) |

The **F10 panel** holds the most important options — HD graphics, interface, minimap, smooth zoom, menus, VSync,
filter, FPS counter, cursor speed, keys, the mod's language and co-op; changes apply at once and are saved to
`SherwoodFix.ini`. Every option is described in `SherwoodFix.ini` itself (comments in Polish). The panel speaks
English or Polish — its row **"JEZYK MODA / MOD LANGUAGE"** switches (auto = as the game's language).

The keys above can be changed in the game's own **Options → Keyboard** (the rows "Mod: …" at the end of the list —
click a row, press a key; the game's "Default 1 / 2" buttons also put the mod's defaults back) or in the F10 panel
(rows "KEY: …", Enter or click, then the key; "KEYS - RESTORE DEFAULTS" resets them). The bottom-right corner of the
menus shows the mod's version and the panel's key.

Quick save and quick load are the game's own keys (F1 and F5, unless changed in the game's Options → Keyboard). The
F10 panel ("QUICK SAVE KEY" / "QUICK LOAD KEY") or `QuickSaveKey=` / `QuickLoadKey=` in `SherwoodFix.ini` move them to
another key, or leave an action without any key (`none` — for example so that a game is never loaded by accident). The
game's own key settings stay as they are.

## If it does not work

1. **Start the game once, then look into the game folder: is there a file `SherwoodFix.log`?**
   - **No** — the mod is not loaded. `winmm.dll` is not right next to `Game.exe` (most often it was unpacked into a
     folder of its own, see [Installation](#installation), step 3), or an antivirus program removed it (the mod is an
     unsigned DLL that changes the game's code in memory; restore it from the quarantine and allow it).
   - **Yes** — open it: the first lines say what the mod found.
2. **A message "this Game.exe is not the GOG edition"** (log: `Game.exe is not the GOG edition`) — the game is not the
   GOG edition, or `Game.exe` was changed by another program. The mod works only with the original GOG `Game.exe`
   (2 899 968 bytes); reinstall the game from GOG.
3. **The game starts, but looks like the original** (small picture, no HD): check that `Width=2560` and `Height=1440`
   are in `SherwoodFix.ini` (or at least a width of 2048; the game's Options → Graphics → 2560*1440 sets it back), and
   that the `hd` folder lies next to `Game.exe` (not `hd\hd\…` or `SherwoodHD-…\hd\…`): `hd\maps\dat2\` must hold
   `.hdmap` files and `hd\sprites\_common\` the files `sprites.idx`, `sprites.dat` and `sprites.dat.2`. F8 must not be
   switched to the original (`HD GRAPHICS: OFF (ORIGINAL)`).
4. **The game quits after a while with "out of memory"** (older versions, full HD mode): update to 1.3.9 or newer. A
   clean GOG `Game.exe` has only 2 GB of address space (log: `LARGE_ADDRESS_AWARE=DISABLED`); since 1.3.9 the mod
   adapts to it by itself. Optionally the 4 GB flag can be set on `Game.exe` with a "4GB patch" tool (make a copy of
   `Game.exe` first) — it gives the game twice the room, but the mod does not need it.
5. **Co-op does not start or connect:**
   - `CO-OP OFF - GAME RUNS AS ADMINISTRATOR` → start the game with `URUCHOM_COOP.cmd` (see
     [Co-op](#co-op-for-two-players));
   - the F10 page says `OFF` or `AFTER RESTART` → choose the role, then quit and start the game again;
   - the partner stays at `CO-OP: CONNECTING ...` → the host has not loaded a game yet (no `WAITING FOR PLAYER` at the
     top), the address is wrong (on a home network the host's local `192.168.…` address, over the internet the public or
     VPN one), Windows' firewall blocks `Game.exe` on the host (Control Panel → Windows Defender Firewall → *Allow an app*
     → `Game.exe` → both boxes), or the router has no TCP 28100 rule (CGNAT: use a gaming VPN);
   - a refusal naming another version or build → both PCs need the same mod archive; `Different game language` →
     both need the game in the same language (GOG Galaxy can change a game's language in its installation settings);
   - a wrong password → correct it on the F10 page and choose JOIN.
6. **When asking for help, attach `SherwoodFix.log`** from the game folder (it is written anew at every start) — for
   co-op from both PCs. A game in *Program Files* started without administrator rights (co-op) writes it into the
   `VirtualStore` folder named in [Co-op](#co-op-for-two-players).

## Features in detail

**Performance and stability**
- Own in-memory DirectDraw + Direct3D 11 presentation (flip model) instead of the slow wrapper — no lag in fights or
  while scrolling the camera.
- Borderless full-screen window (or a smaller borderless window: `WindowWidth`, `WindowHeight`, `WindowX`, `WindowY`
  in `SherwoodFix.ini`), working Alt+Tab (the game no longer freezes after switching back), VSync, image scaling by
  shader (sharp pixels / sharp bilinear / soft).
- Frames between game ticks: the game runs its logic 25 times a second, the mod draws map scrolling, the cursor and
  the movement of characters and projectiles at the monitor's refresh rate; game speed unchanged.
- Fast drawing: the enlarged interface is filtered once and kept, HD characters, trees and objects are drawn 8 pixels
  at a time (SSE2) — on wooded levels about 140 instead of 86 frames a second. The game draws on the most powerful
  graphics card.
- The full HD mode fits into the 2 GB of address space a clean GOG `Game.exe` has (no "out of memory").
- If the graphics driver resets (update, sleep, a GPU hiccup), Direct3D 11 comes back by itself; the Windows key works
  while playing (`WindowsKey`); input fixes (high polling rate mice, the mouse after Alt+Tab), the hearing range on
  wide screens, a hang watchdog, a deadlock when scrolling with the screen edge removed.

**Graphics**
- High resolutions in the game's own menu (1920×1080, 2560×1440, 3840×2160).
- **HD mode** (width 2048 or more): the game composes its picture at full resolution and shows the map at zoom 2.0
  (the framing of a 1280×720 screen) — interface, texts and cursor stay sharp; the map reaches the bottom edge.
- **HD map backgrounds, characters, objects, icons and menu backgrounds** from pictures prepared with AI models
  (4 variants, switchable while playing with F6 / F7), colours matched to the original. The ground is HD at every zoom;
  with the optional 4K archives the map backgrounds are **native 4K** when zoomed in beyond 2.0 and on 4K monitors.
- **In-between frames** (RIFE model): the characters' animations about 2× smoother; the level's own animations —
  pigeons, crows, ducks, hens, flags, smoke, flies… — too, and what flies or swims moves along a smooth path instead of
  jumping every 80–160 ms.
- **Smooth zoom** (magnifier): small steps with the game's keys, the mouse wheel (about the cursor) or the buttons in
  the corner, from "the whole level fills the screen" up to 4× closer. Only the world is magnified, the interface keeps
  its size; clicks land where you see them; zooms started by the game's own scripted scenes are followed.
- **Water with slow waves and chimney smoke** on the HD backgrounds: reflections wobble and the light shifts while the
  fine texture stays sharp; the smoke is blended over the HD picture without blurry patches (F10 / `HDWater`: waves,
  stronger waves, still water, or the game's own frames). Tree crowns are laid over smoothly, taken from the map's own
  HD leaves.

**Interface**
- Mission interface 2× larger with **HD pictures** (portraits, action and item icons, buttons, the hedge, the minimap
  frame — AI-upscaled from the game's interface file) and an **HD font** (upscaled versions of the game's own fonts).
  Each window grows from its own screen corner and clicks land where you see them; the hedge runs along the whole width
  with any number of characters; sword swings work at every zoom. Green patches while **left Shift** is held are the
  game's own view of the places your men can reach (manual p. 16), not a mod error.
- **Minimap** in the top-right corner — dragging on it moves the camera; five sizes and four pictures (F10 →
  "MINIMAP - SIZE" / "MINIMAP - PICTURE"): the classic picture, the classic upscaled, a new picture made from the
  level's HD background, or the new one tinted like the old map on parchment (the default).
- **Menus and dialogs full-screen in HD** instead of a small 1024×768 box: AI-upscaled backgrounds, HD letters,
  buttons, the briefing's parchment, seals, portraits, the mouse cursor, and the campaign map in every state of the
  campaign. Optional **remade menu backgrounds** that fill the whole widescreen. The in-game menu (Esc) opens in
  ~0.08 s instead of ~0.4 s.
- The pictures of saved games show the world as you saw it; the load / save screens show the date and time of a save.
- The game's options screen shows the real processor name and memory size (it showed "GenuineIntel" and at most
  4095 MB).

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
4. **Two graphics units** (a processor with graphics of its own, e.g. AMD Ryzen 7000/9000, or a laptop): the mod draws
   on the most powerful card (`SherwoodFix.log`: `Present: Direct3D 11 on …`; `GPU=1` in the INI = Windows' choice).
   If the game and OBS still run on different cards, tick *SLI/Crossfire Capture Mode (Slow)* in the Game Capture's
   properties.

Window Capture with the capture method *Modern (WGC)* (older OBS: *Windows 10 (1903 and up)*) records only the game's
window too. Display Capture always works, but records the whole screen.

## HD graphics — how they were made

The HD archives need mod version 1.1.0 or newer. Without HD pictures the mod works normally (original graphics,
sharply enlarged).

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
  2.0 the level's background is shown from the HD picture (`HDLevelLayer=1`), while characters and objects, drawn by
  the engine at 1.0, are magnified. Above 2.0 the background comes from the native 4K picture when the optional 4K map
  archives are installed (`HDMaps4k=1`: on a 2560×1440 monitor from zoom about 2.2, on a 4K monitor from 2.0; 0 = off,
  2 = also below that, for comparison) and from the magnified HD picture otherwise. Characters, trees, shadows and the
  interface cannot be native 4K — the game draws them into its 2× picture.
- Behind the game's questions and briefings in a mission the level is shown from the game's own picture, magnified
  — a little softer than the HD view around it while the question is up.
- **Co-op is new.** It was tested on a home network (two PCs, missions and the Sherwood camp) and in automated
  two-instance runs; play over the internet works the same way but has seen less testing so far. Two players.
  Commands act ~0.12 s after you give them (lockstep). If the two games ever drift apart, the host re-synchronises
  them by itself (a pause of about a second). Both players can save; only the host loads. The connection is not
  encrypted.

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

## Documentation

[`CHANGELOG.md`](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/blob/main/CHANGELOG.md) — every
version of the mod. The technical documentation is in Polish:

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
