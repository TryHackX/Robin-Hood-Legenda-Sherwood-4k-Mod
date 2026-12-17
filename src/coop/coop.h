#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

// Co-op (lockstep) - the facade (docs\COOP_PLAN.md §3.8, WP-00). The rest of the mod talks to the co-op code only
// through the functions of the first part below; the co-op modules (src\coop\*.cpp) also use the second part.
//
// Two builds:
//   * without the CMake option SHERWOODFIX_COOP (the default; every public release): the inline versions at the
//     end of this file - constants and empty bodies, no co-op code in the DLL at all;
//   * with SHERWOODFIX_COOP=ON: the functions are in coop.cpp. Co-op runs only with [Coop] Enabled=1 in
//     SherwoodFix.ini (in test mode also SHERWOODFIX_COOP=1), decided once in DllMain; with Enabled=0 every
//     function here behaves as its inline version and no co-op hook is installed.
//
// Contexts (§3.2): every co-op hook asks Context(). Live = live input and drawing (everything outside the phases
// below), Command = a player's command executed (ContextPlayer() = that player), Tick = the engine's tick, Load =
// loading a save, PostInit = the level script's PostInitialize called by RHGame::Run after a frame.
#ifndef SHERWOODFIX_COOP
#define SHERWOODFIX_COOP 0
#endif

namespace Coop {
    enum class Ctx { Live, Command, Tick, Load, PostInit };
    // what the game loop's pacer (timing.cpp) should do after this pass: as always; the tick was held by the gate
    // (wait at most one refresh, then the loop tries again); the others' frames are more than a tick ahead (no
    // waiting and no frames between ticks)
    enum class Pace { Normal, RetrySoon, CatchUp };

    // the game's input translator: the live object of the level ([0x006C0C4C], also in RHEngine+0x68) - the one
    // RHGame::Run keeps in its frame
    constexpr uintptr_t kAddrTranslator = 0x006C0C4C;

#if SHERWOODFIX_COOP
    // ================= part 1: the facade for the rest of the mod ==================================================
    bool Enabled();                     // a build with SHERWOODFIX_COOP and [Coop] Enabled=1; fixed in DllMain
    void EarlyInit();                   // DllMain, before WinMain: settings ([Coop]); later the save folder (WP-13)
    void Install();                     // DllMain after InputFix: the co-op hooks (only when Enabled())
    void LateInit();                    // Game.exe entry point: hooks in other DLLs; no network - it starts on command
    Ctx  Context();                     // main thread
    int  ContextPlayer();               // the player of Ctx::Command, else -1
    // The live translator object - also while the co-op code has put another one into [0x006C0C4C] / E+0x68
    // (a player's or the world's translator during the phases). The mod's own uses: the test command "pause"
    // (+0x1B, test_harness.cpp) and the HUD's zoom buttons (category 0 code 9, view_zoom.cpp RefreshHud) - those
    // act in the Live context only. Any thread; nullptr outside a level.
    void* LiveTranslator();
    // false while the input mapping of the mod's local view must not apply: in every context but Live - the smooth
    // zoom ("lupa") does not remap ScreenToWorld (view_zoom.cpp) nor the sword swing's trail (ui_scale.cpp
    // Hook_SwingRecognise); the command's own block of view is in force there (§3.3)
    bool ModInputMappingActive();
    Pace PacerHint();                   // timing.cpp, after OnLoopPass: for the pass that just ended
    bool TickSkippedThisPass();         // timing.cpp: the gate held the engine's tick in the pass that just ended
    unsigned TickMs();                  // timing.cpp: the tick's length in ms - 40, or SHERWOODFIX_TICKMS (test mode, co-op on)
    void OnLoopPass(void* pGame);       // timing.cpp: end of every pass of RHGame::Run, the paused ones too
    bool KeepRunningInBackground();     // window_manager.cpp: swallow the game's deactivation (WM_ACTIVATEAPP FALSE)
    void OnScreenToWorld(float* out);   // view_zoom.cpp: after ScreenToWorld 0x004DEE70 (out = the world point)
    uint32_t OnSwingRecognised(uint32_t result);    // ui_scale.cpp: after the swing recognition 0x00547600 (plan B, §3.3)
    void OnDialog(void* dlg, bool entering);        // ui_scale.cpp: around the game's dialog loop 0x0053C390
    // timing.cpp: around a dialog's backdrop render (RenderFrame(0, 0) returning to 0x0053B6D2) - the window draws it
    // BEFORE its loop, so a window opened in a simulation phase drew its first frame in that phase (docs\COOP_PLAN.md
    // §4.1 item 39, R22); routed to the owner of OnDialog with the marker kBackdropDialog (WP-INT-1)
    void OnBackdrop(bool entering);
    // timing.cpp: around every frame the game draws (RenderFrame, a dialog's backdrop too) - 1.4.4: another player's
    // armed action is not marked on the HUD of this machine (coop_view HudMask, docs\coop\NET2.md)
    void OnRenderFrame(bool entering);
    // the presenter (ddm_present.cpp), after the frame went into its picture and before the F10 panel: the co-op
    // overlay. dst is RGB565 or XRGB8888 (dst8888); in the Direct3D 11 path it is the mapped texture - write only
    // (reading write-combined memory costs tens of ms per frame)
    void DrawOverlay(uint8_t* dst, long pitch, bool dst8888, int w, int h);
    void Command(const char* args, char* out, size_t outSize);   // test_harness.cpp: "co ..." (any thread)

    // ================= part 2: for the co-op modules (src\coop\*) ==================================================
    // [Coop] of SherwoodFix.ini (docs\COOP_PLAN.md appendix C); in test mode (SHERWOODFIX_TEST=1) the variables
    // SHERWOODFIX_COOP, _COOP_ADDR, _COOP_PORT, _COOP_ROLE, _COOP_PASSWORD (WP-21b), _COOP_MAXPLAYERS (WP-21c), SHERWOODFIX_SAVEROOT and
    // SHERWOODFIX_TICKMS take precedence.
    struct Settings {
        bool enabled;
        bool host;                      // Role=host (default) / join
        char address[128];              // the host to join
        int  port;                      // 28100
        char bind[64];                  // the host's listening address ("" = all)
        char password[128];             // never logged, never sent
        int  maxPlayers;                // 2..4
        char name[64];                  // the player's name ("" = the profile's)
        int  inputDelay;                // D0 in ticks, 1..15 (the host sets it; the lockstep core's largest D is 15)
        bool autoResync;
        char saveRoot[260];             // the co-op process's save folder
        bool backgroundRun;             // the game does not stop without the focus
        bool allowElevated;             // WP-44: a CLIENT may connect out from a process with administrator rights (own risk);
                                        // the host never listens from one
        unsigned tickMs;                // test mode: SHERWOODFIX_TICKMS (0 = the game's 40 ms)
        char enabledBy[16];             // "ini" / "env" / "default" (the log, "co stat")
        // WP-LAN-1 (coop_lan): [Coop] AutoSession - the session without the harness: the host opens it at its first level,
        // a client joins from the main menu (default 1; in test mode 0 unless the INI or SHERWOODFIX_COOP_AUTO=1 says so)
        bool autoSession;
        // WP-50a / WP-LAN-3 (coop_marks): [Coop] Markers - the diamonds above held heroes and on the HUD strip's portraits
        // (default 1); MarkerName=1 - another player's name above his heroes' diamonds all the time (default 0: only for
        // 2 s after a click on his hero). This machine's display only: read here, never sent
        bool markers;
        bool markerName;
        // WP-41 (coop_flow): [Coop] StoryClose - the HOST's setting: a window the level's script opens (the mission's start
        // text, a conversation in the tick) closes by itself at every machine after this many seconds (0 = off, the default:
        // each player closes his own); the host sends it to the clients (STATUS)
        int  storyClose;
        // 1.4.2 (coop_ff): [Coop] FriendlyFire - the HOST's value at a session's start: 1 = the heroes of the party can harm
        // each other as in the game (default), 0 = not; changed in a running session by any player from the F10 page
        bool friendlyFire;
    };
    const Settings& Config();
    // WP-50 (coop_ui, the F10 page): [Coop] changed while the game runs - game thread only. What the session reads when it
    // starts (Address, Port, Password, Name) applies from its next start; the page itself says what needs a new start.
    Settings& EditConfig();
    bool OnMainThread();                // the game's thread (the one DllMain ran on)
    // WP-LAN-2: the co-op work folder - every file a REAL session needs (the full hash's archive, coop_sync.txt):
    // <game>\coop\, made on demand; when it cannot be made or written, %TEMP%\SherwoodCoop\. With the backslash, "" only
    // when neither works. Never the developer's tools\ folder (a player's machine has none). Any thread.
    const char* WorkDir();
    // Test outputs (dumps, censuses, recordings, the test sessions' files): <game>\tools\out\harness\ in test mode (the
    // harness makes that folder), otherwise WorkDir().
    const char* TestDir();

    // The context of a phase, put back when the scope ends (phases nest: a command can open a dialog).
    class ContextScope {
    public:
        explicit ContextScope(Ctx c, int player = -1);
        ~ContextScope();
        ContextScope(const ContextScope&) = delete;
        ContextScope& operator=(const ContextScope&) = delete;
    private:
        int prevCtx_, prevPlayer_;
    };

    // While [0x006C0C4C] / E+0x68 hold another translator: the live one (LiveTranslator() answers it); nullptr when
    // the live one is back in both places.
    void SetLiveTranslator(void* live);

    // A hook in Game.exe as docs\COOP_PLAN.md §9 item 9 asks: the first n bytes at addr must be `prolog` (read from
    // the file: tools\fninfo.py) - otherwise a log line and no hook. One address - one hook - the owner of §3.8.
    // Every co-op hook goes through here or PatchGameImport, so the log has a "Coop: hook ..." line for each.
    bool HookGame(uintptr_t addr, const uint8_t* prolog, size_t n, void* detour, void** original, const char* name, const char* owner);
    // the game's import slot (IAT) replaced; *original = what was there
    bool PatchGameImport(uintptr_t slot, void* replacement, void** original, const char* name, const char* owner);
    void UnhookGame(uintptr_t addr, const char* name);   // a hook of HookGame taken out again (the original bytes back)
    int  HooksInstalled();

    // The facade's points (part 1) - one owner each (§3.8; the others get callbacks from the owner). false (and a
    // log line) when another module has it already.
    bool ClaimScreenToWorld(void (*fn)(float* out), const char* owner);                  // coop_cmd (WP-10a)
    bool ClaimSwingRecognised(uint32_t (*fn)(uint32_t result), const char* owner);       // coop_cmd (plan B only)
    bool ClaimDialog(void (*fn)(void* dlg, bool entering), const char* owner);           // coop_cmd (WP-10a); observers: AddDialogObserver
    // OnBackdrop (WP-INT-1) reaches the OnDialog owner with this dlg: a dialog's backdrop render, before its loop
    inline void* const kBackdropDialog = reinterpret_cast<void*>(static_cast<uintptr_t>(1));
    bool ClaimBackgroundRun(bool (*fn)(), const char* owner);                            // coop_modal (WP-40)
    bool ClaimOverlay(void (*fn)(uint8_t* dst, long pitch, bool dst8888, int w, int h), const char* owner);  // coop_ui (WP-50)

    // "co VERB ARGS": a module answers the verbs it knows (true = handled, out = the answer: "ok ..." / "err ...").
    // Asked in the order of registration, after coop.cpp's own verbs (stat, help) and coop_tick's (stall, catchup);
    // the test commands of §6.3 come with coop_test.cpp (WP-10a). Runs on the harness's reader thread.
    using CommandFn = bool (*)(const char* verb, const char* args, char* out, size_t outSize);
    bool AddCommands(const char* owner, CommandFn fn);

    // guarded reads of game memory that may be gone (ReadProcessMemory: no exception, also not a caught one)
    bool ReadMem(uintptr_t addr, void* out, size_t n);
#else
    // ================= a build without SHERWOODFIX_COOP: no co-op code =============================================
    inline bool Enabled() { return false; }
    inline void EarlyInit() {}
    inline void Install() {}
    inline void LateInit() {}
    inline Ctx  Context() { return Ctx::Live; }
    inline int  ContextPlayer() { return -1; }
    inline void* LiveTranslator() { return *reinterpret_cast<void* const volatile*>(kAddrTranslator); }
    inline bool ModInputMappingActive() { return true; }
    inline Pace PacerHint() { return Pace::Normal; }
    inline bool TickSkippedThisPass() { return false; }
    inline unsigned TickMs() { return 40u; }
    inline void OnLoopPass(void*) {}
    inline bool KeepRunningInBackground() { return false; }
    inline void OnScreenToWorld(float*) {}
    inline uint32_t OnSwingRecognised(uint32_t result) { return result; }
    inline void OnDialog(void*, bool) {}
    inline void OnBackdrop(bool) {}
    inline void OnRenderFrame(bool) {}
    inline void DrawOverlay(uint8_t*, long, bool, int, int) {}
    inline void Command(const char*, char* out, size_t outSize) {
        std::snprintf(out, outSize, "err co-op is not in this build (CMake option SHERWOODFIX_COOP=OFF)");
    }
#endif
}
