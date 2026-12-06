SherwoodEngineFix - a modification for **Robin Hood: The Legend of Sherwood, GOG edition**: smooth play on today's
PCs (own DirectDraw + Direct3D 11 presentation, borderless window, Alt+Tab, extra frames between game ticks), HD mode
for **Full HD, 1440p and 4K** monitors with HD graphics from AI-upscaled game files, maps in native 4K, 2x interface
with HD fonts, full-screen menus in HD, smooth zoom, smoother animations (in-between frames), F10 settings panel - and
since 1.4.0 **co-op: the campaign for two players on two PCs**, at home or over the internet. Full description:
[README](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#readme).

## Installation (short)
1. **GOG edition only** - Steam / CD editions and changed `Game.exe` files are not supported (the mod says so at start
   and stays off).
2. HD graphics: the archives of [HD graphics pack 1](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/tag/hd-pack-1)
   (3 required, the in-between frames and the native 4K maps optional) - unpack each **into the game folder** (next to
   `Game.exe`).
3. Then unpack `SherwoodEngineFix-v1.4.0.zip` (below) into the game folder - after the HD archives. Updating from an
   earlier version: unpack it over the old files and confirm replacing them; the HD packs stay as they are. Your
   `SherwoodFix.ini` can stay (new options get their defaults; the release's `SherwoodFix.ini` describes them, the
   co-op ones in its `[Coop]` section).
4. Optional: new menu backgrounds - [remade menu backgrounds 2](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod/releases/tag/menu-remake-2).
5. Start the game. In a mission `GRAFIKA HD: DAT2` appears at the top for 3 s = everything is in place. F10 = settings.

**Windows "Extract All" adds the archive's name to the target path** - delete that part, the files must land right
next to `Game.exe`. Keep the resolution at 2560x1440 on every monitor (Full HD, 1440p, 4K - the picture is scaled to
the screen). Not working? See [If it does not work](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#if-it-does-not-work)
and attach `SherwoodFix.log` from the game folder.

## What's new in 1.4.0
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
  [Co-op in the README](https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod#co-op--two-players-new-in-140).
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

## What's new in 1.3.9
- **No more "out of memory" with the full HD mode on a clean GOG `Game.exe`.** The game is a 32-bit program; without
  the so-called 4 GB flag (LARGE_ADDRESS_AWARE) it has only 2 GB of address space, and after a while in the full HD
  mode (HD characters, HD and 4K maps) the game could quit with its own out-of-memory message. The mod now adapts by
  itself when the flag is missing: the game's sprite file is read from the disk instead of being held whole in
  memory, only the current level's HD picture is kept, the HD frame cache is smaller, and when memory still runs
  short the mod frees its own buffers first instead of letting the game quit. Measured over long sessions with many
  level changes: peak 1.27 GB instead of 1.95 GB of the 2 GB. With the 4 GB flag nothing changes. The log
  (`SherwoodFix.log`) says `LARGE_ADDRESS_AWARE=ENABLED` or `DISABLED` and records the memory use every few minutes;
  the new `SpriteBankFromFile` option is described in the release's `SherwoodFix.ini`.

## What's new in 1.3.8
- **Proper pictures of the saved games.** The game made a save's picture from the whole screen squeezed into
  160x120 - with black bands beside and below a small map (the camp of Sherwood, which the smooth zoom magnifies
  on the screen), the hedge and the portraits. The picture now shows the world as you saw it: the part the smooth
  zoom shows, without the interface and the mouse cursor, in the picture's own 4:3. Saves made earlier keep their
  old pictures until they are saved again.
- **Date and time of a save** on the Load and Save screens: under the save's picture when you click it.

## What's new in 1.3.7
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

## What's new in 1.3.6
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

## What's new in 1.3.5
- **The interface you see blocks clicks.** With the 2x interface, the visible parts of the interface that lie outside
  the game's own windows - the hedge's curled-up leaves in both bottom corners, the top row of its leaves, the black
  strip between the portraits, the ornaments in the top corners - let a click through to the world, and to a wrong
  point: the character walked somewhere other than under the cursor, often behind the hedge (from its middle pieces
  even far to the left). Now these parts take the click like the rest of the interface. The portraits and buttons work
  as before, and so do edge scrolling and the selection frame; the see-through parts above the leaves stay part of the
  world (1.3.4).

## What's new in 1.3.4
- **You can walk where you point, right next to the interface.** With the 2x interface the right end of the
  hedge along the bottom edge reaches high above its leaves, and the pointer over that empty part was handled as
  if it were on the interface: the game got a point beyond the map's edge and showed "cannot go there". On the
  carriage map the grass below the open gate in the bottom-right corner could not be walked on. Now the see-through
  part of an enlarged interface picture belongs to the world (the game's own windows keep everything they cover):
  the grass is walkable, the hedge's leaves still keep the very edge of the map behind them.

## What's new in 1.3.3
- **Tree crowns look like the map's own leaves.** The game draws the crowns of the trees once more over the level -
  every other pixel left out, so that a character behind a tree shows through half the leaves. In HD that pattern
  became a coarse checkerboard of blocks and the leaves looked blocky. Now such a crown is laid over smoothly, its
  colour taken from the level's own HD picture: over the bare ground the crown is exactly the map (at zoom beyond
  2.0 also in native 4K), and a character behind a tree still shows through - without the checkerboard. Also when
  zoomed out below 2.0. (The leaves' slight shimmer goes; the crowns are still.)

## What's new in 1.3.2
- **The bow's sight shows the target again.** With the bow (and the smooth zoom) the inside of the aiming circle
  showed another part of the level, or plain black near the level's edge, instead of the soldier you aim at. The
  circle is the game's cursor with a large shadow; the mod now lays the whole cursor over the picture as you see it,
  so its shadow darkens the right place - the target shows through, as in the original game.
- **A game resolution larger than the screen** (for example 3840x2160 set in the game's options on a 2560x1440
  monitor, or 2560x1440 on a 1920x1080 one) is scaled down smoothly: leaves and edges no longer flicker and look
  jagged. Recommended remains 2560x1440 in the game (sharpest on a 1440p screen; the native 4K maps show when you zoom
  in beyond 2.0).

## What's new in 1.3.1
- **The last two pieces of the mission interface in HD**: the red seal on the right and the corner with the hunting
  horn at the bottom right were still magnified from the original pixels (the horn even looked faded). The game
  magnifies them with its own sprite routine, which now takes them from their HD pictures as well.

## What's new in 1.3.0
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

## 1.2.10
- A crash fixed for good (access violation at `0x0058C88B`, enemies' fields of view past the level's edge); the mouse
  cursor in menus and dialogs in HD; Robin's eyebrow in the top right corner whole.

## 1.2.9
- A crash fixed (the first case of the one above); the mouse cursor and its action icons in a mission in HD.
- "Quit the game?" in the main menu and "Save over an existing game?" over the HD menu.
- In-between frames and a smooth flight path for the level's own animations (birds, flags, smoke...) and ~11,400 more
  for the characters - in `SherwoodHD-4-klatki-posrednie-2.zip` of HD graphics pack 1.

## Recent changes (1.2.0 - 1.2.8)
- 1.2.8: dialogs in a mission darken the whole level; the green patches with left Shift explained.
- 1.2.7: sword gestures work again (each point of a stroke recorded once, as in the original game).
- 1.2.6: the game draws on the most powerful graphics card; recording with OBS explained in the README.
- 1.2.5: minimap in five sizes and four pictures (F10), quick save / quick load keys.
- 1.2.4: the whole interface in HD (about 940 pictures).
- 1.2.3: the camp's question backdrop whole, first briefing without a black band, portraits in an even row.
- 1.2.2 / 1.2.1 / 1.2.0: portraits evenly spaced, black screen when loading, the camp's questions, seals and campaign
  map in HD, the hedge whole at every zoom, a borderless window smaller than the screen.

Uninstall: delete `winmm.dll` (and the `hd` folder). Co-op's own saves are in `Data\Savegame_coop` (delete it too if
you do not want them).

