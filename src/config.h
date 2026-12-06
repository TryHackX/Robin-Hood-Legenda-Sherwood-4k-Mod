#pragma once
#include <string>

struct SherwoodConfig {
    // [Display]
    int width = 2560;     // the release defaults (release\SherwoodFix.ini): HD mode
    int height = 1440;
    bool replace1024x768 = true;
    bool windowedBorderless = true;
    // with windowedBorderless: the window's size on the monitor (0 = the whole monitor) and position
    // (-1 = centred) - a borderless window smaller than the screen (2026-11-17, a YouTuber's wish)
    int windowWidth = 0, windowHeight = 0;
    int windowX = -1, windowY = -1;
    // the mod's own texts (lang.h): 0 auto = as the game's language (its folder 1045 Polish, any other English), 1 pl, 2 en
    int language = 0;
    bool vsync = true;
    int maxFPS = 120;
    int shaderFilter = 1; // 0 = nearest, 1 = sharp bilinear, 2 = bilinear
    bool fixAspectRatio = true;
    int renderer = 1;     // 1 = own in-memory DirectDraw + Direct3D 11, 0 = GOG wrapper (ddraw.dll)
    int presenter = 0;    // 0 = Direct3D 11 (GDI if it fails), 1 = force GDI
    int gpu = 0;          // graphics card: 0 = the most powerful one, 1 = Windows' choice (up to 1.2.5)
    bool allowTearing = false; // with VSync=0: present immediately even if that tears
    bool fullHeightView = true;  // draw the world in the bottom 80 rows too (HUD corners on top of it)
    bool hdBackgrounds = true;   // at zoom 2.0 take the background from hd\maps\<variant>\*.hdmap when present
    bool hdLevelLayer = true;    // zoomed out below 2.0: the level's picture straight from its HD picture (presenter)
    int  hdMaps4k = 1;           // the level's 4x picture (hd\maps4k): 0 off, 1 where the output shows the level larger
                                 // than its HD picture (zoom beyond 2.0, 4K screens), 2 also below that (supersampled)
    std::string hdVariant;       // folder under hd\maps shown at start ("" = first one, "off" = original pixels)
    int hdKeyToggle = 0x77;      // virtual key: original <-> HD background (F8); 0 = none
    int hdKeyNext = 0x76;        // next HD variant (F7)
    int hdKeyPrev = 0x75;        // previous HD variant (F6)
    bool hdView = true;          // internal width >= 2048: start levels at the 2.0 zoom (framing of 1280x720)
    bool smoothSprites = true;   // 2.0 zoom: magnify sprites with filtering instead of 2x2 blocks
    int hdWater = 2;             // on HD backgrounds: 2 = the HD water moved by waves, 3 = stronger waves, 1 = still water
                                 // from the HD picture, 0 = the game's low-res ground animations as they are
                                 // (chimney smoke: 1..3 = over the HD picture)
    bool hdSprites = true;       // 2.0 zoom: draw upscaled sprite frames from hd\sprites\<variant>\ where they exist
    bool hdInBetween = true;     // generated in-between frames of sprite animations (hd\sprites\_between)
    int  hdInBetweenQuality = 17; // ... only those whose two moved source frames differ by at most this (of 255; 32 = all)
    int uiScale = 2;             // internal width >= 2048: 2 = the game's windows (HUD, map, dialogs) drawn x2 from their screen corners
    int mapPosition = 1;         // with uiScale: where the opened map lies - 0 where the game puts it (top, middle), 1 top-right corner
    bool mapDragCamera = true;   // dragging on the opened map's picture moves the camera (the window is moved by its edges)
    int mapScale = 200;          // with uiScale: the opened map's size in percent (150..500; 200 = as the rest of the interface)
    int minimapHd = 3;           // the opened map's picture: 0 = the game's, 1 = the game's upscaled (hd\menu_parts),
                                 // 2 = made from the level's HD picture (hd\minimap\clean), 3 = ... tinted like old
                                 // parchment, as the game's (hd\minimap\parchment)
    int minimapCamp = 0;         // the Sherwood camp, whose own map picture is another (a forest path, maybe on
                                 // purpose): 0 = that picture, upscaled (hd\minimap\classic), 1 = as the other levels
    bool smoothZoom = true;      // HD view: any zoom from "the level fills the screen" to zoomMax (view_zoom.h)
    int zoomStep = 115;          // one zoom step, percent
    int zoomMax = 400;           // largest zoom, percent (200 = the engine's 2.0)
    bool menuZoom = true;        // Direct3D 11, internal height >= 960: menus and dialogs (laid out for 1024x768) shown on the whole window
    int settingsKey = 0x79;      // virtual key of the mod's settings panel (F10); 0 = no panel
    bool hdMenu = true;          // with menuZoom: upscaled menu pictures (hd\menu\<variant>\) where they exist
    bool hdMenuRemake = true;    // ... and remade ones (hd\menu\remake\, tools\hd\import_menu_remake.py) before those
    int hdKeyBetween = 0x78;     // virtual key that switches them on and off (F9); 0 = none
    // the mod's own keys as DirectInput scan codes (ModKeys::Action: settings panel, HD background original / HD,
    // next and previous HD variant, in-between frames; 0 = none) - the virtual keys above follow them (ModKeys::Set).
    // In the INI: a key's name (F10, Insert, A ...), its scan code (0x44) or, as written before 1.3.6, its decimal
    // Windows key code (121 = F10).
    int modKeys[5] = { 0x44, 0x42, 0x41, 0x40, 0x43 };

    // [Performance]
    bool highResolutionTimer = true;
    bool smoothCameraScroll = true;
    bool smoothCursor = true;  // redraw the frame between ticks so the software cursor moves smoothly
    bool smoothMotion = true;  // interpolate object positions between ticks (needs extra frames)
    int framesPerTick = 0;     // frames per 40 ms game tick; 0 = display refresh rate / 25
    bool optimizeFogOfWar = true;
    bool threadOptimization = false; // pin threads to fixed cores (measured to cause erratic slowdowns; off)
    bool useSSE2Blit = true;
    bool forceSystemMemorySurfaces = true;
    // the sprite bank Data\RobinHood.bks (565 MB) read from the file - the game's own way when its whole-file view does
    // not fit - instead of mapped whole: 1 only with 2 GB of address space (Game.exe without LARGE_ADDRESS_AWARE),
    // 0 never, 2 always (docs\MEMORY_2GB.md)
    int spriteBankFromFile = 1;

    // [Input]
    bool rawMouseInput = true;       // unused (kept so old INI files still read)
    bool windowsKey = true;      // the Windows key works while the game is in front (no DISCL_NOWINKEY)
    bool lockCursorToWindow = true;  // unused (kept so old INI files still read)
    int edgeScrollSpeed = 0; // map scroll speed in percent; 0 = scale with the internal width (width / 1024)
    int mouseReportRateHz = 125; // max mouse movement reports/s handed to the game (0 = unlimited/original)
    int mouseSensitivity = 0;    // cursor speed in percent; 0 = internal width / window width (same speed on screen)
    // keys of the game's quick save / quick load (DirectInput scan code): -1 = as in the game's own key
    // settings, 0 = none (the action has no key), else that key (QuickSaveKey= / QuickLoadKey= in the INI)
    int quickSaveKey = -1;
    int quickLoadKey = -1;

    // [Audio]
    int audioBufferMs = 0; // minimum FMOD mixing buffer in ms (0 = leave the game's own setting)
    int hearingRangePercent = 0; // range of positional sounds in percent; 0 = scale with the internal width

    // [Debug]
    bool enableLogging = true;
    bool showFPSOverlay = false;
    bool perfLog = true;   // Perf(5s)/Spike lines in SherwoodFix.log
    bool profiler = false; // 1 kHz sampling profiler of the main thread (Prof.* lines)
    bool hangWatchdog = true; // log the main thread's stack when the game hangs; end a process that will not exit

    std::string iniPath;      // the file these settings came from (a few of them are written back)
    static SherwoodConfig& Get();
    void Load(const std::string& iniPath);

    // key names of QuickSaveKey / QuickLoadKey (F1..F12, letters, digits, Insert, Num0 ...): the DirectInput
    // scan code of a name or "0x3F" (0 = unknown) and the name of a code (nullptr = none in the list)
    static int KeyFromName(const char* name);
    static const char* KeyName(int code);
    // DirectInput scan code <-> Windows virtual key (0 = none / unknown)
    static int VkFromDik(int dik);
    static int DikFromVk(int vk);
};
