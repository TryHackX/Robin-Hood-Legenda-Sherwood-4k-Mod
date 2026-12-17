# Changelog - SherwoodEngineFix

Every version of the mod for Robin Hood: The Legend of Sherwood (GOG edition), newest first. Download: the
[newest release](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/latest); how to install: [README -> Installation](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#installation).

## 1.4.4 - 2026-12-17
Co-op: the real cause of the "out of sync" repairs, and the partner's actions on your cards. **Both PCs need 1.4.4** —
an older partner is refused when joining.
- **No more repairs when an arrow lands.** The `OUT OF SYNC` repairs (a short stutter, and often a jerk of the camera)
  came when an arrow landed: at the archery range of the first mission, and in every fight with archers. The game stops
  a landed arrow while it draws a picture, and the mod's smooth motion sometimes draws the arrow one step back - so one
  PC stopped the arrow a moment earlier than the other. Arrows now stop at the same moment on both PCs, whatever they
  draw. (1.4.3 made the maths the same on Intel and AMD processors; the repairs went on because of this.)
- **The partner's armed action is not lit on your cards.** When the partner armed an action (the bow, the fist), its
  button on the partner's hero card at the bottom of the screen lit up on your screen too, as if it were yours. Each
  player now sees only their own armed actions.
- **Fewer camera jerks.** The jerks of the camera came with the repairs; with the repairs gone they are gone too.
- **No crash when the host leaves.** When the host ended the session while both players had an action armed (say,
  the host the bow, the partner Sly's), the partner's game could fail just as it went on alone. It now keeps the
  partner's own actions.

## 1.4.3 - 2026-12-10
Co-op: the cause of the "out of sync" repairs during a game over the internet. **Both PCs need 1.4.3** — an older
partner is refused when joining.
- **Intel and AMD processors now compute the same world.** The game works out sines, cosines, tangents and angles
  (turning directions, aiming, an arrow's angle) with the processor's own maths instructions, and their last digits are
  not the same on Intel and AMD processors. Both co-op PCs simulate the same world and compare it all the time, so such
  a tiny difference — once it decided, say, whether an arrow flew — was found as `OUT OF SYNC` and repaired by a
  re-synchronisation, again and again, with no command given. With co-op on, the mod now computes these functions
  itself, bit for bit the same on every processor (they differ from the processor's own only in the last digits, far
  below anything you could see).

## 1.4.2 - 2026-12-10
Co-op fixes after the first long game over the internet (thanks to the two players who reported them). **Both PCs need
1.4.2** — an older partner is refused when joining.
- **No more flickering outlines.** A character — a hero or a soldier, standing, stunned or dead — could blink in a loop
  with its coloured outline (red, yellow, blue). The outline the mouse pointer gives a character in your own view was
  made by the game's tick, which in co-op runs for every player's commands, so outlines of the commands' pointers
  came and went from frame to frame. Your view now draws only your own pointer's outline, steadily.
- **Actions start at once and can be stopped.** Arming the fist, the bow or another action, and cancelling it again,
  could take several seconds — long enough to lose a fight after a failed sneak attack: every move of the mouse kept
  your later commands waiting behind it. Mouse moves no longer hold back the commands that follow them.
- **The other player's hero switch leaves your heroes alone.** When the partner picked another hero, your own selection
  could drop and your cards at the bottom of the screen closed (you had to select your heroes again), and your camera
  jumped — a little or across the map — to the partner's hero. Each player's selection, cards and camera now stay their
  own.
- **Both players can save.** The quick save key and *Save* in the Esc menu work for the partner too; the save is made at
  the same moment on both PCs (it was the host's alone before, and the partner's key did nothing). The host's quick
  save worked before too — it is the quick save slot of the co-op profile.
- **The cursor after the Esc menu.** When a cutscene began or ended while a player had the Esc menu open (in co-op the
  world goes on under it), the mouse cursor could stay hidden until the next mission.
- **Friendly fire switch** (players' request). The co-op page has a new row **FRIENDLY FIRE**: `ON` as in the game,
  `OFF` your own heroes never harm each other — sweeps and area strikes, arrows, stones, nets and strikes on the ground
  pass them by. It switches during the game for both players at once; `FriendlyFire` in `SherwoodFix.ini` is the
  host's choice for the start of a session.
- **The dialog's backdrop as you saw the level.** When the copy of the zoomed-in world could not be made for a dialog
  (seen in co-op after Alt+Tab), its backdrop showed the level small — on a narrow level with a black band at the
  right. It now shows the level zoomed in as it was on the screen; the log says why the copy was missing.

## 1.4.1 - 2026-12-06
- **The mod in English.** All of the mod's own texts — the F10 settings panel and its co-op page, the notices and
  status lines on the screen (HD graphics, in-between frames, co-op), the mod's rows in the game's Options → Keyboard
  and its message boxes — now come in English as well as in Polish. The language follows the game's own (its
  language folder: `1045` = Polish, any other = English); the new F10 row "JEZYK MODA / MOD LANGUAGE" (auto / Polski /
  English) or `[Display] Language=auto|pl|en` in `SherwoodFix.ini` chooses it, and a change applies at once. The
  Polish texts are unchanged; the log stays in English.
- Co-op: the two players' mods may show different languages (the game itself must be the same language on both); the
  host's refusal reasons arrive in the host's language. Both PCs need 1.4.1.
- `URUCHOM_COOP.cmd` also explains in English what to do when the game does not start without administrator rights.
- The README is one installation guide with a link to every file and names the mod's English texts; the release pages
  only say what to download; the full history moved to `CHANGELOG.md`.

## 1.4.0 - 2026-12-06
- **Co-op for two players.** Two PCs play the same mission in one game world - each player with their own camera,
  zoom and selection, the merry men shared out between you (a hero the other player holds cannot be selected; a
  diamond in the player's colour marks who holds whom). Both PCs run the whole game in lockstep, so the game stays the
  original one - missions, the Sherwood camp and the campaign map. The Esc menu and Alt+Tab no longer pause the other
  player; the host decides on saving, loading and starting missions; mission texts open for both and the game goes on
  when both have read them; a player who drops out can come back to their place. Set it up in the game: **F10 -> the
  last row "KOOPERACJA"** (role, the host's address, password, name). Start the game with the new
  **`URUCHOM_COOP.cmd`** (in the archive): co-op refuses a game running as administrator, and the GOG installer marks
  `Game.exe` so. On a home network it works right away (allow `Game.exe` in Windows' firewall on the host); over the
  internet the host forwards TCP port 28100 in the router, or both use a gaming VPN (Tailscale, ZeroTier, Radmin VPN).
  Co-op keeps its own saves (`Data\Savegame_coop`, your profiles copied there the first time) and is **off until you
  switch it on** - with it off nothing of it is set up and the game plays as in 1.3.9. Step by step:
  [Co-op in the README](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#co-op-for-two-players).
  Co-op is new: tested on a home network and in automated two-PC runs, less over the internet so far - reports with
  `SherwoodFix.log` from both PCs are welcome.
- **The selection frame follows the mouse smoothly.** Dragging a frame to select your men drew its corner under the
  cursor in most frames, but in the frame of each game tick where the game had last read the mouse - in co-op, where
  the game sees a command a few ticks later, up to a few hundred pixels behind, so the frame seemed to lag and to
  show two or three times at once; in single player a dozen pixels when the mouse moved fast. Every frame now draws
  the corner under the cursor while the button is held.
- **A map picture that does not match the camera is redrawn in full** (a new safety net, `WorldGuard` in the log).
  In co-op, centring the camera on a hero could leave the map's old picture under the characters - they stood beside
  the map until the next zoom change.

## 1.3.9 - 2026-12-02
- **No more "out of memory" with the full HD mode on a clean GOG `Game.exe`.** The game is a 32-bit program; without
  the so-called 4 GB flag (LARGE_ADDRESS_AWARE) it has only 2 GB of address space, and after a while in the full HD
  mode (HD characters, HD and 4K maps) the game could quit with its own out-of-memory message. The mod now adapts by
  itself when the flag is missing: the game's sprite file is read from the disk instead of being held whole in
  memory, only the current level's HD picture is kept, the HD frame cache is smaller, and when memory still runs
  short the mod frees its own buffers first instead of letting the game quit. Measured over long sessions with many
  level changes: peak 1.27 GB instead of 1.95 GB of the 2 GB. With the 4 GB flag nothing changes. The log
  (`SherwoodFix.log`) says `LARGE_ADDRESS_AWARE=ENABLED` or `DISABLED` and records the memory use every few minutes;
  the new `SpriteBankFromFile` option is described in the release's `SherwoodFix.ini`.

## 1.3.8 - 2026-11-24
- **Proper pictures of the saved games.** The game made a save's picture from the whole screen squeezed into
  160x120 - with black bands beside and below a small map (the camp of Sherwood, which the smooth zoom magnifies
  on the screen), the hedge and the portraits. The picture now shows the world as you saw it: the part the smooth
  zoom shows, without the interface and the mouse cursor, in the picture's own 4:3. Saves made earlier keep their
  old pictures until they are saved again.
- **Date and time of a save** on the Load and Save screens: under the save's picture when you click it.

## 1.3.7 - 2026-11-23
- **HD also on maps a mission put its objects into.** Some missions - and every saved game loaded in them - draw
  their objects (fallen branches, heaps of leaves) straight into the map's picture before its first frame. That
  picture had no HD version of its own, so the whole map showed in the original pixels (a YouTuber's forest
  crossroads: a coarse bush, blocky leaves). The mod now keeps the map's picture as the game loaded it, finds the HD
  picture by it and shows only the mission's objects from the game's picture - smoothed instead of 2x2 blocks (the
  carriage on the carriage map too).
- **No stretching at the bottom of small maps without HD graphics.** With the original graphics (F8) or a map
  without an HD picture, the part of the view below the map's bottom edge (behind the hedge) made the map 9/8
  taller than everything drawn on it: when zoomed in near the bottom of a map, the Shift preview of reachable places
  (flat rock tops, stumps) sat above its rock, and figures and bushes were off their places. The map is now drawn at
  its true size, the rest black.

## 1.3.6 - 2026-11-23
- **The mod's keys in the game's own Options -> Keyboard.** Below the game's 28 actions there are now five rows of the
  mod - the settings panel (F10), HD background / original (F8), next / previous HD variant (F7 / F6), in-between
  frames (F9). They are bound exactly like the game's own: click the row, press a key. A key another action had is
  taken from it (as the game does), "Default 1 / 2" also put the mod's keys back, "OK" keeps them, "Cancel" drops
  them. The mod's rows also take F10, F11, Home and Scroll Lock, which the game keeps off its own actions.
- **The same keys in the F10 panel** (rows "KLAWISZ: ...": Enter or a click, then the key; Esc cancels, the left
  arrow gives the row its default) and a row "KLAWISZE - PRZYWROC DOMYSLNE" that resets all of the mod's keys and the
  quick save / load keys. A key the game or another of the mod's actions has is refused there.
- **Version and key in the menus:** the bottom-right corner of the menus now reads "SHERWOODENGINEFIX 1.3.6   F10 -
  USTAWIENIA MODA" with the key the panel really has; the panel's title, its hints and the notice at the start of a
  mission show the bound keys too. `SherwoodFix.ini` writes the keys by name (`HDKeyToggle=F8`); the old decimal
  codes (`119`) still work. The log's first line names the version.

## 1.3.5 - 2026-11-22
- **The interface you see blocks clicks.** With the 2x interface, the visible parts of the interface that lie outside
  the game's own windows - the hedge's curled-up leaves in both bottom corners, the top row of its leaves, the black
  strip between the portraits, the ornaments in the top corners - let a click through to the world, and to a wrong
  point: the character walked somewhere other than under the cursor, often behind the hedge (from its middle pieces
  even far to the left). Now these parts take the click like the rest of the interface. The portraits and buttons work
  as before, and so do edge scrolling and the selection frame; the see-through parts above the leaves stay part of the
  world (1.3.4).

## 1.3.4 - 2026-11-22
- **You can walk where you point, right next to the interface.** With the 2x interface the right end of the
  hedge along the bottom edge reaches high above its leaves, and the pointer over that empty part was handled as
  if it were on the interface: the game got a point beyond the map's edge and showed "cannot go there". On the
  carriage map the grass below the open gate in the bottom-right corner could not be walked on. Now the see-through
  part of an enlarged interface picture belongs to the world (the game's own windows keep everything they cover):
  the grass is walkable, the hedge's leaves still keep the very edge of the map behind them.

## 1.3.3 - 2026-11-22
- **Tree crowns look like the map's own leaves.** The game draws the crowns of the trees once more over the level -
  every other pixel left out, so that a character behind a tree shows through half the leaves. In HD that pattern
  became a coarse checkerboard of blocks and the leaves looked blocky. Now such a crown is laid over smoothly, its
  colour taken from the level's own HD picture: over the bare ground the crown is exactly the map (at zoom beyond
  2.0 also in native 4K), and a character behind a tree still shows through - without the checkerboard. Also when
  zoomed out below 2.0. (The leaves' slight shimmer goes; the crowns are still.)

## 1.3.2 - 2026-11-22
- **The bow's sight shows the target again.** With the bow (and the smooth zoom) the inside of the aiming circle
  showed another part of the level, or plain black near the level's edge, instead of the soldier you aim at. The
  circle is the game's cursor with a large shadow; the mod now lays the whole cursor over the picture as you see it,
  so its shadow darkens the right place - the target shows through, as in the original game.
- **A game resolution larger than the screen** (for example 3840x2160 set in the game's options on a 2560x1440
  monitor, or 2560x1440 on a 1920x1080 one) is scaled down smoothly: leaves and edges no longer flicker and look
  jagged. Recommended remains 2560x1440 in the game (sharpest on a 1440p screen; the native 4K maps show when you zoom
  in beyond 2.0).

## 1.3.1 - 2026-11-22
- **The last two pieces of the mission interface in HD**: the red seal on the right and the corner with the hunting
  horn at the bottom right were still magnified from the original pixels (the horn even looked faded). The game
  magnifies them with its own sprite routine, which now takes them from their HD pictures as well.

## 1.3.0 - 2026-11-22
- **Maps in native 4K.** All 20 map backgrounds were upscaled 4x (`dat2`) - with the two new packs the game shows
  them wherever the screen shows the level larger than its HD picture: zoomed in beyond 2.0 (up to 4.0), and on 4K
  monitors already at 2.0. Blades of grass, stones and planks instead of a magnified picture. Characters, trees,
  shadows and the interface stay as the game draws them. `HDMaps4k=1` in `SherwoodFix.ini` (0 = off, 2 = also when
  zoomed out). The 4K map loads in the background for about a second after a level starts.
- **Zoomed out below 2.0 the ground is HD too.** The game draws the level in its original pixels below 2.0; now the
  terrain and everything painted on the map comes straight from the HD picture at every zoom (`HDLevelLayer=1`).
  Characters and objects below 2.0 stay as the game draws them there.
- **The flash before a scroll is gone** - at the end of a raid (and with other questions in a mission) a scroll cut
  off on the right over the bright level showed for a split second before the right one.
- **Pause:** the paused game no longer keeps a CPU core at 100 % (it ran some 47,000 loops a second); F6-F9 and the
  F10 panel work while paused.
- **F6 / F7 in the carriage mission** (and other missions that change their map while you play) no longer leave the
  level in the original pixels.
- **A full code audit, and its fixes:** the game's own quick save / quick load keys are saved into the profile even
  when you quit with Alt+F4 in a level; a rare memory error when a question ends the level; smooth scrolling no longer
  switches itself off after one slow frame (VSync=0); the HUD's HD pictures no longer switch off after a long session;
  the F10 switches for HD menus and HD characters work even when they were off at the start; the mod no longer makes a copy
  `Game.exe.bak` (it can be deleted) and nothing is written into an `hd\work` folder on players' PCs any more (it can be
  deleted too); crashes inside the mod are now written to the log; the
  fallback presenter shows the F10 panel; unused code removed.

## 1.2.10 - 2026-11-22
- **A crash fixed for good** (access violation at `0x0058C88B`): the enemies' fields of view (the eye button in the
  top right corner, then a soldier) read the level's picture past its edge when the view is larger than the level -
  zoomed out on the crossroads maps or in Nottingham. 1.2.9 only gave the game more room there; now every field of
  view is cut to the level.
- **The mouse cursor in menus and dialogs in HD** - on the scrolls in the camp, in the Esc menu, in questions and on
  the save screen it was still the old small picture enlarged (in a mission it was HD since 1.2.9).
- **Robin's eyebrow and the leaves around his eye** (top right corner) no longer show the ground through them: on a
  small level zoomed out, black pixels of the interface over the band beyond the level were taken for the level.

## 1.2.9 - 2026-11-22
- **A crash fixed** (access violation at `0x0058C88B`, Nottingham): the game now and then reads a little past the end
  of the level's picture; with the original DirectDraw that went unnoticed, with the mod it could end the game. Every
  picture the mod keeps for the game now has a margin around it.
- **The mouse cursor and its action icons in HD** - the arrow, the fists, tie up, open, pick up, the cross... no
  longer have a cut-out outline of an odd colour: they are drawn from their HD versions.
- **"Quit the game?" in the main menu** (after playing a mission) and **"Save over an existing game?"** on the save
  screen show the HD menu behind them instead of the old small picture.
- **The level's own animations are smoother**: pigeons, crows, ducks, hens, flags, smoke, flies... get in-between
  frames (F9), and what flies or swims moves along a smooth path instead of jumping every 80-160 ms. Needs the new
  archive `SherwoodHD-4-klatki-posrednie-2.zip` from HD graphics pack 1 - without it everything works as in 1.2.8.
- **More in-between frames for the characters**: a second try with other settings of the frame generator gave about
  11,400 frames to moves the first pack had to skip (falls, quick strikes, bending down) - in the same new archive.

## 1.2.8 - 2026-11-21
- **Dialogs in a mission: the whole level behind them is darkened.** A YouTuber saw a strip of the level on the
  right side - not darkened and larger - behind a question in Nottingham. Where the game leaves a part of the
  level behind a dialog undarkened, the mod now shows it darkened like the rest. If such a strip still shows up,
  `SherwoodFix.log` names its place (`HD menu: dialog backdrop - level the game left undarkened ...`) - please
  attach it.
- Green patches while **left Shift** is held are the game's own view of the places your men can reach behind
  obstacles or on top of rocks and stumps (manual p. 16) - checked on the same save with the original graphics
  (F8): the same places. Not a mod error.

## 1.2.7 - 2026-11-19
- **Sword gestures work again.** With the mod's extra frames between game ticks the game recorded the same point of a
  sword stroke 4-5 times in a row; its own test then took every stroke for a loop, so almost every line became a
  normal strike (a YouTuber's recordings with and without the mod, on the training dummy). Each point is now recorded
  once, as in the original game: lines forward / back / left / right give their attacks again. The orange trail and its
  smooth fading are unchanged. `SherwoodFix.log` shows the first sword strokes (`Swing:`, with the points of the first
  10) - attach it if a gesture still does not come out.

## 1.2.6 - 2026-11-18
- **The game draws on the most powerful graphics card.** On computers with two graphics units - a processor with
  graphics of its own (e.g. AMD Ryzen 7000/9000) or a laptop - Windows often gave the game the weaker one: slower, and
  OBS's Game Capture stayed black. When the game's monitor is connected to that card (or the same model), the picture
  goes straight to it. `SherwoodFix.log` lists every card and names the one used (`Present: Direct3D 11 on ...`);
  `GPU=1` in `SherwoodFix.ini` = Windows' choice as before.
- **Recording with OBS** - tested with OBS 33: Game Capture records the mod's picture. The README's OBS section explains
  what gets in the way: start OBS as administrator (the game runs as administrator), the game pauses while its window
  is not in front (OBS's preview is black then - use OBS's hotkeys), untick "Use anti-cheat compatibility hook" in the
  Game Capture's properties, and "SLI/Crossfire Capture Mode" when the game and OBS run on different cards.

## 1.2.5 - 2026-11-18
- **Minimap - size and picture to choose** (F10 → "MINIMAPA - WIELKOSC" / "MINIMAPA - OBRAZ", or `MapScale` /
  `MinimapHD` in `SherwoodFix.ini`):
  - size: classic 2x (as the rest of the interface), smaller 1.5x, larger 2.5x, large 3x, very large 5x (the tall
    maps of Nottingham and Derby stop at what fits above the hedge, about 4.4x); clicking and dragging on the map work
    at every size;
  - picture: the classic one, the classic one upscaled by AI, a **new picture made from the level's HD background**
    (sharp at every size), or the new one **tinted like the old map on parchment** - the default. Every level in
    day, night and fog has its own (the fog maps keep their sketch look).
  - The Sherwood camp's own map picture shows a forest path, not the camp - perhaps on purpose (the camp itself shows
    no minimap), so it stays, upscaled 4x (`MinimapCamp=1` in the INI: the real camp like the other levels).
  - The pictures are ready files in the archive (`hd\minimap\`) - nothing is generated while playing; the mod reads
    the level's picture once when the map is opened and keeps it at the chosen size.
- **Quick save / quick load keys** (F10 → "KLAWISZ SZYBKIEGO ZAPISU" / "... ODCZYTU", or `QuickSaveKey` /
  `QuickLoadKey`): another key, or **no key at all** (`none` - no more loading a game by accident). The game's own
  key settings stay as they are. Keys the mod itself uses (F6-F10) and keys of other actions are skipped.
- The first briefing of a level no longer shows a black band on the right after the mouse wheel was turned in the
  menu or while loading.
- Zoomed out, the bottom of the level is no longer hidden behind the hedge with the portraits: the view goes down
  until the level's bottom edge meets the hedge.
- **Recording with OBS**: the GOG installer makes the game run as administrator, so OBS must run as administrator
  too - then Game Capture, Window Capture and the OBS hotkeys work (without it only Display Capture works, and the
  hotkeys only after Alt+Tab). `SherwoodFix.log` now says at the start whether the game runs as administrator.
- Fighting: the log records the first 60 sword gestures of a session (`Swing:` lines) - for a report when drawn
  moves are not recognised. (Lines and half circles are drawn relative to the fighter, see the game's manual p. 27.)
- The archive is larger because of the minimap pictures.

## 1.2.4 - 2026-11-17
- **The whole interface in HD**: every picture of the game's interface file (`DATA\Interface\Default.res`) - about
  940 of them, from the portraits on their parchments, action and item icons, buttons, seals and the hedge down to the
  smallest markers - has an AI-upscaled version in the mod archive (`hd\menu_parts\`). The 2x mission interface now
  draws them instead of smoothing the original pictures, and menus and dialogs use them as before. Pictures the game
  composes while playing (health, numbers) keep the smoothing.
- **Load / save screen after loading a game**: when the loaded game was on another level, the remade full-screen
  background of the load and save screens showed only in a box in the middle (since 1.2.2) - whole again.
- Checked on the saved games of a whole campaign: every level loads at your zoom, without a black band.
- The archive is larger because of the new pictures.

## 1.2.3 - 2026-11-17
From a YouTuber's third report (screenshots from 1.2.1 and their saved games - checked on those saves).
- **"Start the chosen mission?" in the Sherwood camp, zoomed out**: the tree tops and bushes behind the question came
  apart and pictures of two sizes overlapped. The game draws the camp once more for the question's backdrop, from
  inside the drawing of its own window; the mod took the translucent tree tops for parts of that window. The backdrop
  is now exactly the camp as it was on the screen - tree tops, hedge and all, at any zoom. A question that opened
  between two game ticks also runs as a normal frame now.
- **The first briefing of a mission** no longer shows a black band on the right (levels narrower than the screen), and
  the first picture of a new level is no longer shown small for a moment: the level starts at your zoom before its
  first frame.
- **Portraits of the selected characters**: an even row along the bottom without gaps - and all of them: with four
  selected, sometimes only three were shown (hidden portrait windows of the camp were counted along).
- **Loading a saved game or a mission**: black screen as in the original (checked again for both).
- **Campaign map in HD in every state of the campaign**: all five castles (drawn and coloured, with their glow), the
  flags, the path markers and the Sheriff's army arrows - taken straight from the game's interface file, so they are
  sharp also in states a playthrough had not shown yet.
- Without object smoothing (`SmoothMotion=0`) the fixes of dialog backdrops from 1.2.1 were not active - they are now.
- Audit: a 4-minute test with interface use - no errors, no warnings.

## 1.2.2 - 2026-11-17
From a YouTuber's second report (screenshots and a video).
- **Portraits of several selected characters**: the game spreads them evenly over the whole width; they grew from the
  screen's thirds and the last two touched. Each now grows from its own middle - evenly spaced, as the game put them.
  (A bookkeeping error since 1.0.0 also made the layout depend on earlier frames - fixed.)
- **Skills tooltip in the camp** (hover over a merry man): it sometimes flickered or appeared away from the pointer
  (it kept the place it had first appeared at). It now follows the pointer and sits to its right, as in the original.
- **Loading a saved game**: a black screen as in the original, no ragged black box over the menu background.
- **The Windows key works while playing** (the game blocked it - only Alt+Tab got out). `WindowsKey=0` in
  `SherwoodFix.ini` brings back the old behaviour.
- **Recording with OBS**: the GOG installer marks the game to run as administrator, so OBS's Game Capture stays black.
  Use Window Capture with the method "Windows 10 (1903 and up)" (only the game window is recorded), or start OBS as
  administrator - see [Recording and streaming](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#recording-and-streaming-obs).
- The "start the chosen mission?" question in the Sherwood camp was already fixed in 1.2.1 (the parchment squares
  behind the cursor in the report's video were recorded with 1.2.0).
- Audit: a 4-minute test with interface use - no errors, no warnings, ~143 frames a second.

## 1.2.1 - 2026-11-17
A full audit of the mod's code and a play-through of the campaign up to the Sherwood camp in the background test.
- **The "freeze" after choosing a mission in the Sherwood camp is fixed.** The question "start the chosen mission?"
  (and "mission won - leave the level?") is opened by a window of the mission while the mission's interface is being
  drawn 2x larger - the question was enlarged along with it: the parchment appeared twice, and every move of the cursor
  left a square of parchment behind ("you can draw with pixels"), so the screen looked frozen. The level behind such
  questions is now shown as it was on the screen, also when zoomed out, without the smeared stream at the right edge
  of the camp.
- **Statistics page after a mission**: no more dark dots in the parchment.
- **Seals in HD also when highlighted** under the cursor, plus 30 more menu pictures in HD: the campaign map, the
  portraits of the briefings, the parchment of the questions, map markers.
- **Faster on wooded levels**: HD characters, trees and objects are drawn 8 pixels at a time - in the forest of the
  first mission from the camp a frame takes ~7 ms instead of ~11 ms (140 instead of 86 frames a second).
- **Cursor speed**: the same as Windows' own pointer also with 2560x1440 on a 1080p monitor or in a smaller window
  (it was up to 40 % slower).
- Robustness: Direct3D 11 comes back by itself after a graphics driver reset (it stayed in a plain fallback mode
  until a restart); Esc that closes the F10 panel no longer opens the game's menu as well; safer handling of the
  minimap dragged while a mission ends, of the hearing range between levels and of memory for enlarged pictures.
- Audit: a 4-minute test with interface use - no errors, no warnings, ~143 frames a second.

## 1.2.0 - 2026-11-17
Thanks to a YouTuber who tried the mod and reported what he saw.
- **The hedge along the bottom is whole again.** The game draws one middle piece of the hedge per character in the
  team - with fewer characters the bar had a hole in the middle (black in the original, the map with the mod), and the
  map showed through the gaps between the leaves; zooming the view, the bushes seemed to dissolve. Now the bar runs
  along the whole width with a dark base, as in the original, and stays the same at every zoom.
- **Sword swings at any zoom.** In a fight you hold the left button and draw the swing with the mouse. At zooms other
  than 2x the orange trail appeared somewhere else and the swing was not recognised properly (the game compared the
  pointer's screen position with the fighter's position in the zoomed picture). Both are now measured in the same
  picture.
- **Portraits no longer rearrange** when another character of the team is selected (the selected portrait is wider -
  the interface 2x switched between two layouts of the row).
- **Borderless window smaller than the screen** (for recording, or next to other windows): `WindowWidth`,
  `WindowHeight` (and optionally `WindowX`, `WindowY`) in `SherwoodFix.ini`, `0` = the whole monitor (default).
- Audit: a 4-minute test with fights, map, menus, F10 and background variants - no errors, no warnings, ~143 frames a
  second.

## 1.1.9 - 2026-11-16
- **No Visual C++ redistributable needed any more**: the C/C++ runtime is built into `winmm.dll`. Before, a PC without
  the 32-bit Visual C++ 2015-2022 runtime could not load the mod - the game did not start at all.
- **The edition is checked at start**: the mod compares the code of the routines it changes with the GOG `Game.exe`.
  Another edition or a changed file: a message (Polish / English), the mod stays off, the game runs as without it, and
  `SherwoodFix.log` names the file (size, time stamp). Before, such a game got some patches and not others.
- **A missing `SherwoodFix.ini` is written with the release's settings** (HD mode 2560x1440). Before, the mod wrote a
  short file with 1920x1080 - the HD mode stayed off for anyone who unpacked only `winmm.dll`.
- **Instructions rewritten**: the "Extract All" trap, the resolution (the old advice "1920x1080 on a 1080p monitor"
  switched the HD mode off - the picture is scaled to any monitor), a "If it does not work" section.

## 1.1.8 - 2026-11-16
- **The question whether to quit shows the HD menu.** Behind the "Quit the game?" parchment the game shows the main
  menu - so far as the old picture at its original size, because the mod did not recognise the menu with a dialog
  drawn over it. Now a screen the mod has no picture of, which is mostly the last menu screen with something drawn
  over it, keeps that menu's HD or remade picture everywhere except where the dialog lies. This works for the other
  dialogs over menu screens too.
- **Credits in HD.** The credits scroll their text over a forest picture; the mod now finds that picture by the fixed
  surface the game copies it from every frame and shows its HD version - or a remade one - under the text. The HD
  versions of this picture for all four background variants are in this archive (`hd\menu\<variant>\2ef7a848bc09b885.mhd`).
- **Credits run smoothly**: 70-90 frames a second (before 40-50) - per frame only the changed column of text is
  compared, the HD picture is uploaded to the graphics card once.
- **New remade backgrounds pack** `SherwoodEngineFix-menu-remake-2.zip` (release "Remade menu backgrounds 2"): the five menu backgrounds of pack 1
  plus a new one for the credits - six in all, painted anew by an image AI after the originals, filling the whole
  widescreen screen. Replaces pack 1.
- `tools\hd\menu_remake.py import --only 06` imports one screen of remade backgrounds; screen `06_tworcy` = the credits.

## 1.1.7 - 2026-11-16
- **The options open at once.** Every time the options menu opened (from the main menu or in a mission) the game
  measured the processor's clock by waiting a whole second - the picture stood still. The mod measures it once, in
  25 ms: the options now open in about 85 ms instead of 1.1 s, and the game starts a second sooner.
- **In-between frames: smoother where it matters, calm where it does not.**
  - Most animation steps last 2-3 game ticks (crouching, getting out from under the cloak, many fight moves). The
    in-between frame was shown only in the first ~20 ms of such a step, so these moves still looked choppy. It now
    stays for the first half of every step (the steps' lengths come from the animations themselves:
    `hd\sprites\_between\between.t`, in this archive).
  - Steps without real movement - Robin standing and breathing, for example - no longer get an in-between frame:
    there it was only a patchwork of the two frames and made the clothes seem to flicker. 35 597 such transitions are
    left out (measured by optical flow); 285 049 in-between frames remain.
- **Smooth zoom: sharper.** Between zoom 1x and 2x (and between 2x and 4x) the picture is enlarged with a Catmull-Rom
  filter instead of a bilinear one: walls, animals and clothes are visibly sharper. Below zoom 2 the game itself draws
  the world at its original size, so the HD pictures are only shown from zoom 2 up.
- **Credits screen**: the mod wrote every frame of the scrolling credits to `hd\work\menu_frames` (2 MB each, up to
  1 GB per visit) - fixed, and the credits run smoothly again. If that folder holds hundreds of `.mnf` files on your
  PC, you can delete them: they are only work files.
- **Sword swing line**: the first lines of every kind the game draws are now noted in `SherwoodFix.log` (who draws them
  and where, next to the pointer). If the orange swing line is still away from the pointer at some zoom, the log
  shows why.

## 1.1.6 - 2026-11-15
- **Sharp in-between frames, 3x more of them.** The AI-made frames between two animation frames were soft wherever the
  two frames disagreed (the network mixed them), so only about a third of them were shown. They are now made anew so
  that every pixel comes from one of the two moved frames instead of their mix: as sharp as the HD frames, no ghosts,
  swords and spears kept better. All 320 646 accepted frames are shown (before: 100 722) - fights and fast moves too.
  **Download the new `SherwoodHD-3-klatki-posrednie.zip`** from the HD graphics pack 1 release (replaced 2026-11-15)
  and unpack it into the game folder. With the old pack the mod keeps showing only its clean frames.
- **Lists in HD**: the list of key bindings and the list of saved games (written by Windows in Arial) are drawn again
  twice as large and smoothed, like the rest of the menus.
- **Night and fog** checked: all night and fog maps have HD backgrounds; 17 small pictures the game makes while playing
  (lights at night and others) now have HD versions too (`hd\sprites\_icons\`, in this archive).

## 1.1.5 - 2026-11-15
- **Menus and dialogs in HD.** With the full-screen menus the game draws its menus at their original size and the mod
  enlarged them - letters, buttons and pictures were blurry. Now everything the game draws there is drawn a second
  time from HD versions: the letters of all menu fonts, the buttons (all states), the briefing's parchment, the wax
  seals and the portraits - in the main menu, the options, save/load, the in-game menu (Esc) and the briefing. The HD
  pictures are small files in `hd\fonts\` and `hd\menu_parts\` and come with this archive.
- **Smooth black outline of the HD font** (the money and portrait-name letters had pixelated dark edges).
- **The in-game menu opens without the hitch**: ~0.08 s instead of ~0.4 s. The game colours the level behind its
  dialogs green pixel by pixel with slow floating-point code (290 ms at 2560x1440); the mod now does the same through
  a table of all colours - checked to give exactly the same picture.
- HD menu backgrounds also in menus opened during a mission (options, save/load from the in-game menu), and a fix for
  dots of the level showing through those screens.
- **Remade menu backgrounds** (optional): new pictures that fill the whole widescreen instead of the old picture with
  black bars. `tools\hd\menu_remake.py export` prepares the backgrounds, layout screenshots and prompts for an image
  AI; `import` fits the painted pictures and puts them into `hd\menu\remake\`. F10 -> "MENU W HD (TLA, NAPISY)" chooses
  between the original, HD and remade backgrounds (`HDMenuRemake=1` in `SherwoodFix.ini`).

## 1.1.4 - 2026-11-15
- **HD font in the mission interface.** The game's fonts are small bitmaps (16 x 20 px cells); with the interface
  enlarged 2x every letter was magnified into blocks. The mod now recognises the game's font pictures by their
  content and draws the letters from versions made twice as large with an AI model (SGI) - tooltips, messages, the
  money counter, names: sharp letters with the same shape, colour and outline as the original.
  The HD fonts are small files in `hd\fonts\` and come with this archive.
- Fonts the mod has not seen yet (other missions, other situations) are collected while playing (only where the HD
  work folder `hd\work` exists) for the next update.
- Menus and dialogs (main menu, briefing, in-game menu) still show the original letters, enlarged with the rest of
  the dialog - that needs a separate text layer in the presenter (planned).

## 1.1.3 - 2026-11-15
Fixes from a player's report on 1.1.2:

- **Character animations "now HD, now not"**: the generated in-between frames (RIFE) were accepted by the generator up
  to a fairly large difference between the two source frames; half of them came out soft and alternated with the sharp
  HD frames - the figure flickered between sharp and soft, with ghosts in fast moves (e.g. Robin's idle animation, or
  fights at a large zoom looking "drawn in another place"). Only the clean in-between frames are shown now
  (`HDInBetweenQuality=17`, about a third of them); fast moves run as in the original. Needs the small quality list
  `hd\sprites\_between\between.q`, included in this archive.
- **Spots in the dark parts of the interface at a large zoom, and in the menus**: a pixel of a translucent interface
  picture can be equal to the world under it by chance (black stays black when darkened); it was then taken for the
  world and showed a dot of the magnified picture. A pixel now counts as world only when most of its neighbours do.
- **Settings panel (F10) at a large zoom**: the picture behind the panel showed through at another scale - the panel
  now has a plain dark background whenever the screen is magnified.
- **Opening the in-game menu (Esc) at a large zoom**: the hitch is shorter - about 55 ms instead of about 200 ms (the
  magnified backdrop is built with integer arithmetic on several threads).
- Items on the ground (arrows, scrolls ...) are drawn from the HD pictures already - nothing changed there.

## 1.1.2 - 2026-11-15
- **Water with waves on HD backgrounds** (new default). The game's own water animation is a tiny, heavily compressed
  picture without any real waves - drawn over the HD background it looked like a mosaic, which is why 1.1.0 showed the
  still water of the HD picture. Now that still water is moved by slow waves: the reflections of trees and sky wobble
  and the light shifts with the waves, while the fine texture of the water stays sharp (only the smooth part of the
  picture moves). Reeds standing in a pond sway a little with it. The loop is prepared in the background when water
  comes into view (about half a second for a pond) and fades in; drawing it costs next to nothing.
- F10 panel → water: **waves** (default), **stronger waves**, **still HD water**, or **the game's own frames**
  (`HDWater=2 / 3 / 1 / 0` in `SherwoodFix.ini`).
- Chimney smoke as in 1.1.1 (over the HD picture, cross-faded between frames).

## 1.1.1 - 2026-11-15
Fixes from a player's report on 1.1.0 (smooth zoom and HD mode):

- **Zoom with the mouse wheel** (it zooms about the cursor): characters, roofs and the green hints no longer drift away
  from the background while zooming — the engine kept the old background until Alt+Tab.
- **Tooltips and messages over the magnified world**: no more "dotted" boxes and no "old map" under the letters. The
  game blended its 2× enlarged text once per 2×2 block, which turned the world under every letter into blocks; it is
  now blended pixel by pixel.
- **Zoom-outs started by the game itself** (scripted scenes that show you something) are followed — the picture no
  longer looks low-resolution until you touch the zoom.
- **Chimney smoke is back on HD backgrounds** (it was taken for water and left out). The game's smoke frames are tiny
  and heavily compressed and repaint the ground under them, so the smoke is drawn as its difference to the ground,
  blended over the HD picture and cross-faded between animation frames: a soft column of smoke, no blurry patch, no
  jumps.
- **Water**: new option `HDWater=2` (F10 panel → water) — the HD water with the shimmer of the game's own water
  animation on top. The default stays the still water of the HD picture; `HDWater=0` shows the game's frames as they are.
- **Performance**: the enlarged interface is no longer filtered again in every frame. At 2560×1440 a frame costs
  about 4.5 ms of processor time instead of 10 ms, so the game holds the monitor's refresh rate (the drops to about
  110 fps are gone).
- Fixed a crash when leaving a mission to the main menu.

## 1.1.0 - 2026-11-14
- **Smooth zoom (magnifier)** — zoom in and out in small steps (game keys, mouse wheel, the buttons in the corner),
  from "the whole level fills the screen" (no more black band on narrow levels such as Nottingham) up to 4× closer.
  Only the world is magnified, the interface keeps its size; clicks land where you see them and the view reaches every
  edge of the level. Settings in the F10 panel: on/off, step size (110–200 %), largest zoom (3×–8×).
- **Minimap**: dragging on its picture moves the camera; the map window is dragged by its edges with the left or the
  right button and follows the cursor smoothly; a right click on it still closes it.
- **Briefing with several pages**: from the second page the parchment stayed small and the text spilled over the
  background — fixed.
- **Options screen** shows the real processor name and memory size (instead of "GenuineIntel" and 4095 MB).
- HD stores may come in parts (`sprites.dat`, `sprites.dat.2`, …) — needed for the HD graphics pack.
- README in English.

## 1.0.0 - 2026-11-14
- First public release.
- Own in-memory DirectDraw + Direct3D 11 presentation instead of the slow wrapper: no lag, borderless window,
  working Alt+Tab, VSync.
- Smooth map scrolling, cursor and character movement at the monitor's refresh rate (the game's logic still runs 25
  times a second).
- HD mode (2560x1440): the map at zoom 2.0, a sharp interface, the map down to the bottom edge; HD graphics made with
  the tools in `tools\hd\` from one's own copy of the game.
- Mission interface 2x, minimap in the corner, full-screen menus and dialogs, F10 settings panel; the real processor
  and memory size in the game's options.
