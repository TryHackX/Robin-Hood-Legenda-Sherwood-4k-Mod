#include "coop.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_hash.h"
#include "coop_trap.h"
#include "coop_view.h"
#include "coop_cam.h"
#include "coop_barrier.h"
#include "coop_contest.h"
#include "coop_sync.h"
#include "coop_saveroot.h"
#include "coop_session.h"
#include "coop_lan.h"
#include "coop_modal.h"
#include "coop_flow.h"
#include "coop_ff.h"
#include "coop_fpu.h"
#include "../config.h"
#include "../logger.h"
#include "../test_harness.h"
#include "../widescreen_patch.h"

#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

// See coop.h. WP-00 (docs\COOP_PLAN.md §8.2): the facade, the contexts, [Coop], the order of installation, the
// facade's points (owned by the modules that come later) and the "co ..." dispatcher. Nothing here is made before
// DllMain (plain arrays and atomics only - no object with a constructor or destructor at file scope).
namespace Coop {
namespace {
    constexpr uintptr_t kAddrEngine = 0x006C0FA8;     // RHEngine*
    constexpr uintptr_t kAddrGame   = 0x006C0B3C;     // RHGame*

    Settings g_cfg{};
    bool  g_enabled = false;
    bool  g_early = false;
    bool  g_localBandTest = false;      // test: SHERWOODFIX_COOP_LOCALBAND=1 - the band as before WP-INT-1 (the control run)
    DWORD g_mainThread = 0;
    std::atomic<int>   g_ctx{ static_cast<int>(Ctx::Live) };
    std::atomic<int>   g_ctxPlayer{ -1 };
    std::atomic<void*> g_liveTranslator{ nullptr };
    std::atomic<int>   g_hooks{ 0 };

    // the facade's points: one owner each
    void     (*g_ptScreenToWorld)(float*) = nullptr;
    uint32_t (*g_ptSwing)(uint32_t) = nullptr;
    void     (*g_ptDialog)(void*, bool) = nullptr;
    bool     (*g_ptBackground)() = nullptr;
    void     (*g_ptOverlay)(uint8_t*, long, bool, int, int) = nullptr;
    const char* g_ownScreenToWorld = nullptr;
    const char* g_ownSwing = nullptr;
    const char* g_ownDialog = nullptr;
    const char* g_ownBackground = nullptr;
    const char* g_ownOverlay = nullptr;

    // "co ..." verbs of the modules: appended on the game's thread (Install), read by the harness's thread
    struct CommandReg { const char* owner; CommandFn fn; };
    CommandReg g_commands[32];          // 1.4.2: 17 modules (coop_ff was the 17th - refused by a table of 16)
    std::atomic<int> g_commandCount{ 0 };

    const char* CtxName(Ctx c) {
        switch (c) {
            case Ctx::Live:     return "Live";
            case Ctx::Command:  return "Command";
            case Ctx::Tick:     return "Tick";
            case Ctx::Load:     return "Load";
            case Ctx::PostInit: return "PostInit";
        }
        return "?";
    }

    void ReadText(const char* key, const char* def, char* out, size_t size, const char* ini) {
        GetPrivateProfileStringA("Coop", key, def, out, static_cast<DWORD>(size), ini);
    }

    // a test-mode variable: true (and its value) if set and not empty
    bool Env(const char* name, char* out, size_t size) {
        const DWORD n = GetEnvironmentVariableA(name, out, static_cast<DWORD>(size));
        return n > 0 && n < size;
    }

    void LoadSettings() {
        Settings& c = g_cfg;
        const char* ini = SherwoodConfig::Get().iniPath.c_str();
        // appendix C of the plan
        const int fromIni = static_cast<int>(GetPrivateProfileIntA("Coop", "Enabled", -1, ini));
        c.enabled = fromIni == 1;
        std::snprintf(c.enabledBy, sizeof(c.enabledBy), "%s", fromIni < 0 ? "default" : "ini");
        char role[16]{};
        ReadText("Role", "host", role, sizeof(role), ini);
        c.host = _stricmp(role, "join") != 0;
        ReadText("Address", "", c.address, sizeof(c.address), ini);
        c.port = static_cast<int>(GetPrivateProfileIntA("Coop", "Port", 28100, ini));
        ReadText("Bind", "", c.bind, sizeof(c.bind), ini);
        if (!c.bind[0]) ReadText("BindAddress", "", c.bind, sizeof(c.bind), ini);    // WP-LAN-1: the name of the LAN package
        if (!std::strcmp(c.bind, "*")) c.bind[0] = 0;                                 // "*" = every address (appendix C)
        // WP-LAN-1: the session without the harness (coop_lan); the laboratory's instances drive theirs with "co host / join"
        c.autoSession = GetPrivateProfileIntA("Coop", "AutoSession", TestHarness::Enabled() ? 0 : 1, ini) != 0;
        ReadText("Password", "", c.password, sizeof(c.password), ini);
        c.maxPlayers = static_cast<int>(GetPrivateProfileIntA("Coop", "MaxPlayers", 2, ini));
        ReadText("Name", "", c.name, sizeof(c.name), ini);
        c.inputDelay = static_cast<int>(GetPrivateProfileIntA("Coop", "InputDelay", 3, ini));
        c.autoResync = GetPrivateProfileIntA("Coop", "AutoResync", 1, ini) != 0;
        ReadText("SaveRoot", "Data\\Savegame_coop", c.saveRoot, sizeof(c.saveRoot), ini);
        c.backgroundRun = GetPrivateProfileIntA("Coop", "BackgroundRun", 1, ini) != 0;
        c.allowElevated = GetPrivateProfileIntA("Coop", "AllowElevated", 0, ini) != 0;
        c.markers = GetPrivateProfileIntA("Coop", "Markers", 1, ini) != 0;            // WP-50a: local display only
        c.markerName = GetPrivateProfileIntA("Coop", "MarkerName", 0, ini) != 0;   // WP-LAN-3: 1 = the names always; default 0
        c.storyClose = static_cast<int>(GetPrivateProfileIntA("Coop", "StoryClose", 0, ini));   // WP-41: seconds, 0 = off (the host's)
        if (c.storyClose < 0 || c.storyClose > 3600) c.storyClose = 0;
        c.friendlyFire = GetPrivateProfileIntA("Coop", "FriendlyFire", 1, ini) != 0;   // 1.4.2: the host's, at a session's start
        c.tickMs = 0;

        // test mode (SHERWOODFIX_TEST=1): the laboratory switches an instance without editing its INI
        if (TestHarness::Enabled()) {
            char v[MAX_PATH]{};
            if (Env("SHERWOODFIX_COOP", v, sizeof(v))) {
                c.enabled = v[0] == '1';
                std::snprintf(c.enabledBy, sizeof(c.enabledBy), "env");
            }
            if (Env("SHERWOODFIX_COOP_ADDR", v, sizeof(v))) std::snprintf(c.address, sizeof(c.address), "%s", v);
            if (Env("SHERWOODFIX_COOP_PORT", v, sizeof(v))) c.port = std::atoi(v);
            // WP-21b (WP-INT): the laboratory's host / client (co host / co join) - the role and the session password
            // (a test value; never logged, the buffer wiped)
            if (Env("SHERWOODFIX_COOP_ROLE", v, sizeof(v))) c.host = _stricmp(v, "join") != 0;
            if (Env("SHERWOODFIX_COOP_MAXPLAYERS", v, sizeof(v))) c.maxPlayers = std::atoi(v);   // WP-21c (WP-INT): the A2.5 attacker's place
            if (Env("SHERWOODFIX_COOP_ALLOWELEVATED", v, sizeof(v))) c.allowElevated = v[0] == '1';   // WP-44: [Coop] AllowElevated
            if (Env("SHERWOODFIX_COOP_AUTO", v, sizeof(v))) c.autoSession = v[0] == '1';     // WP-LAN-1: the INI flow in the laboratory
            if (Env("SHERWOODFIX_COOP_NAME", v, sizeof(v))) std::snprintf(c.name, sizeof(c.name), "%s", v);   // WP-50a: [Coop] Name
            if (Env("SHERWOODFIX_COOP_MARKERS", v, sizeof(v))) c.markers = v[0] == '1';                      // WP-50a: [Coop] Markers
            if (Env("SHERWOODFIX_COOP_MARKERNAME", v, sizeof(v))) c.markerName = v[0] == '1';                // WP-50a: [Coop] MarkerName
            if (Env("SHERWOODFIX_COOP_FRIENDLYFIRE", v, sizeof(v))) c.friendlyFire = v[0] == '1';          // 1.4.2: [Coop] FriendlyFire
            if (Env("SHERWOODFIX_COOP_STORYCLOSE", v, sizeof(v))) {                                        // WP-41: [Coop] StoryClose
                const int sc = std::atoi(v);
                c.storyClose = (sc >= 0 && sc <= 3600) ? sc : 0;
            }
            if (Env("SHERWOODFIX_COOP_PASSWORD", v, sizeof(v))) {
                std::snprintf(c.password, sizeof(c.password), "%s", v);
                SecureZeroMemory(v, sizeof(v));
            }
            if (Env("SHERWOODFIX_SAVEROOT", v, sizeof(v))) std::snprintf(c.saveRoot, sizeof(c.saveRoot), "%s", v);
            if (Env("SHERWOODFIX_TICKMS", v, sizeof(v))) {
                const int ms = std::atoi(v);
                if (ms >= 1 && ms <= 1000) c.tickMs = static_cast<unsigned>(ms);
                else Logger::Warn("Coop: SHERWOODFIX_TICKMS=%s ignored (1..1000 ms).", v);
            }
            // WP-INT-1 (test, the control run): the camera limits keep the LOCAL HUD band in the simulation's
            // contexts as before WP-INT-1 (widescreen_patch SetCoopSimBand not called)
            if (Env("SHERWOODFIX_COOP_LOCALBAND", v, sizeof(v)) && v[0] == '1') {
                g_localBandTest = true;
                Logger::Warn("Coop: TEST MODE - the camera limits use the local HUD band in the simulation too (SHERWOODFIX_COOP_LOCALBAND=1).");
            }
        }
        // WP-50: the password is not case-sensitive - the F10 page's letters are capitals only and its keys type small ones,
        // so both sides use it in small letters (ASCII) whatever the INI, the LAN script or the page wrote
        for (char* p = c.password; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p = static_cast<char>(*p - 'A' + 'a');
        if (c.port <= 0 || c.port > 65535) c.port = 28100;
        if (c.maxPlayers < 2) c.maxPlayers = 2;
        if (c.maxPlayers > 4) c.maxPlayers = 4;
        if (c.inputDelay < 1) c.inputDelay = 1;
        if (c.inputDelay > 15) c.inputDelay = 15;     // WP-21a (WP-INT): the lockstep core's largest D (coop_proto_lockstep.h kMaxDelay)
    }

    template <class F> bool Claim(F& slot, const char*& slotOwner, F fn, const char* owner, const char* what) {
        if (!fn) return false;
        if (slot && slot != fn) {
            Logger::Error("Coop: the point %s belongs to %s - %s may not take it (one owner, docs\\COOP_PLAN.md section 3.8).",
                          what, slotOwner ? slotOwner : "?", owner ? owner : "?");
            return false;
        }
        slot = fn;
        slotOwner = owner;
        Logger::Info("Coop: the point %s -> %s.", what, owner ? owner : "?");
        return true;
    }

    void Hex(const uint8_t* p, size_t n, char* out, size_t size) {
        size_t pos = 0;
        out[0] = 0;
        for (size_t i = 0; i < n && pos + 4 < size; ++i) pos += std::snprintf(out + pos, size - pos, i ? " %02X" : "%02X", p[i]);
    }

    // "co stat": the facade's state and the view in one line (camera and zoom as floats)
    void Stat(char* out, size_t size) {
        uintptr_t engine = 0, game = 0, e68 = 0;
        ReadMem(kAddrEngine, &engine, sizeof(engine));
        ReadMem(kAddrGame, &game, sizeof(game));
        float cam[2]{}, view[2]{}, map[2]{}, zoom = 0.0f;
        uint32_t tick = 0;
        int state = -1;
        if (engine) {
            ReadMem(engine + 0x4738, cam, sizeof(cam));
            ReadMem(engine + 0x4728, view, sizeof(view));
            ReadMem(engine + 0x4730, map, sizeof(map));
            ReadMem(engine + 0x475C, &zoom, sizeof(zoom));
            ReadMem(engine + 0x4A94, &tick, sizeof(tick));
            ReadMem(engine + 0x68, &e68, sizeof(e68));
        }
        if (game) ReadMem(game + 0x3550, &state, sizeof(state));
        const uintptr_t tr = reinterpret_cast<uintptr_t>(*reinterpret_cast<void* const volatile*>(kAddrTranslator));
        char pipe[320] = "pipeline=off";
        if (g_enabled) Tick::Describe(pipe, sizeof(pipe));
        // WP-INT-1: the session's ticks - the level tick of the command stage (coop_cmd) and the epoch's (coop_session)
        uint32_t epoch = 0, etick = 0;
        const bool inEpoch = g_enabled && Session::EpochTick(epoch, etick);
        const uint32_t ltick = g_enabled ? Cmd::LevelTick() : 0;
        std::snprintf(out, size,
                      "ok coop=build enabled=%d by=%s role=%s ctx=%s player=%d engine=%d tick=%u level=%u epoch=%u etick=%s%u cam=%.3f,%.3f "
                      "zoom=%.4f viewport=%.0fx%.0f map=%.0fx%.0f state=%d tr=%08X e68=%08X live=%08X hooks=%d tickMs=%u %s",
                      g_enabled ? 1 : 0, g_cfg.enabledBy, g_cfg.host ? "host" : "join", CtxName(Context()), ContextPlayer(),
                      engine ? 1 : 0, tick, ltick, static_cast<unsigned>(epoch), inEpoch ? "" : "-", etick, cam[0], cam[1], zoom,
                      view[0], view[1], map[0], map[1], state, static_cast<unsigned>(tr), static_cast<unsigned>(e68),
                      static_cast<unsigned>(reinterpret_cast<uintptr_t>(LiveTranslator())), g_hooks.load(), TickMs(), pipe);
    }
}

// ---- part 1 ----------------------------------------------------------------------------------------------------
bool Enabled() { return g_enabled; }

void EarlyInit() {
    if (g_early) return;
    g_early = true;
    g_mainThread = GetCurrentThreadId();     // DllMain of a DLL Game.exe imports: the game's own thread
    LoadSettings();
    g_enabled = g_cfg.enabled;
    if (!g_enabled) {
        Logger::Info("Coop: this build has the co-op code (SHERWOODFIX_COOP=ON) - co-op OFF ([Coop] Enabled=0, %s): "
                     "no co-op hook, the game as without it.", g_cfg.enabledBy);
        return;
    }
    Logger::Warn("Coop: co-op ON ([Coop] Enabled=1, %s) - role %s, port %d%s%s, input delay %d ticks, up to %d players, "
                 "save folder %s, password %s; %s.",
                 g_cfg.enabledBy, g_cfg.host ? "host" : "join", g_cfg.port, g_cfg.address[0] ? ", host address " : "",
                 g_cfg.address, g_cfg.inputDelay, g_cfg.maxPlayers, g_cfg.saveRoot, g_cfg.password[0] ? "set" : "none",
                 g_cfg.autoSession ? (g_cfg.host ? "AutoSession: the session opens at the host's first level (coop_lan)"
                                                 : "AutoSession: this client joins from the main menu (coop_lan)")
                                   : "the network starts on command only");
    if (g_cfg.tickMs) {
        Logger::Warn("Coop: TEST MODE: the engine's tick every %u ms (SHERWOODFIX_TICKMS) instead of 40 ms.", g_cfg.tickMs);
    }
}

void Install() {
    if (!g_enabled) return;          // co-op off: no co-op hook at all
    // The order of installation (§3.8). First the tick pipeline and the pulse (coop_tick): every module's work at
    // the tick and in the message pump hangs on those two hooks. Then each module's Install() in the order below: the
    // modules that see "co rec / play / stop" or own a stage 400 part come BEFORE cmd (its verbs and its stage 400
    // part run after theirs) - det, hash, trap, view, cam, barrier, contest, saveroot, sync, then cmd (with coop_test),
    // then session (lockstep, network; coop_valid is its library). Still to come: lock (WP-32), modal (WP-40), flow
    // (WP-41), camp (WP-60), ui (WP-50) - each puts its line where its stages and verbs need it. A module registers its
    // stages, pulse functions, the facade's points it owns and its "co" verbs from there.
    if (!Tick::Install()) {
        g_enabled = false;
        Logger::Error("Coop: the tick pipeline could not be installed - co-op OFF for this run (the game as without it).");
        return;
    }
    // WP-LAN-2: the work folder first - the modules below build their paths from it
    if (WorkDir()[0]) Logger::Info("Coop: the work folder (the full hash's archive, coop_sync.txt) is %s; test outputs into %s.", WorkDir(), TestDir());
    else Logger::Error("Coop: NO work folder - neither <game>\\coop\\ nor %%TEMP%%\\SherwoodCoop\\ can be written: no full hash, no SYNC (the session "
                       "says so to the others).");
    Det::Install();                 // WP-10b (WP-INT): the determinism layer (coop_det) - before cmd: its stage 400 and verbs first
    Fpu::Install();                 // 1.4.3: the x87 sin / cos / tan / atan / acos / pow in software - the same bits on every processor
    Hash::Install();                 // WP-10b (WP-INT): the light hash, dumps, the test sessions' hash files (coop_hash) - before cmd
    Trap::Install();                 // WP-11a (WP-INT): hardware read traps, test mode only (coop_trap) - before cmd: it sees co rec / play / stop
    View::Install();                 // WP-11b (WP-INT): the command phase's view of the world (coop_view) - before cmd: it sees co rec / play / stop
    Cam::Install();                  // WP-11c (WP-INT): the session camera block (coop_cam) - before cmd: it sees co rec / play / stop
    Barrier::Install();              // WP-12 (WP-INT): the write barrier and the HUD control test (coop_barrier) - before cmd
    Contest::Install();              // WP-12b (WP-INT): the contested state - sprites, titbits (coop_contest) - before cmd
    SaveRoot::Install();             // WP-13 (WP-INT): the co-op save folder - six operands of WinMain (coop_saveroot)
    Sync::Install();                 // WP-13 (WP-INT): loads, PostInitialize, SAVE_POINT as phases (coop_sync) - before cmd: its stage 400 first
    Cmd::Install();                 // WP-10a (WP-INT): the command core and its test verbs (coop_cmd, coop_test)
    Session::Install();             // WP-21a (WP-INT): the lockstep core in place of the local queue, epochs (coop_session) - after cmd;
                                    // WP-21b: its transport (coop_net) starts on co host / co join only
    Lan::Install();                 // WP-LAN-1: [Coop] AutoSession - the session without the harness, the status line (coop_lan) - after session
    Modal::Install();               // WP-40: the background without the focus, the level ticking under the Esc menu (coop_modal) - after lan
    Flow::Install();                // WP-41: windows for both, the host's questions, the mission's start and end (coop_flow) - after modal
    Ff::Install();                  // 1.4.2: the friendly fire switch (coop_ff) - after flow
    Logger::Info("Coop: installed - %d hooks.", g_hooks.load());
}

void LateInit() {
    if (!g_enabled) return;
    SaveRoot::LateInit();            // WP-13 (WP-INT): the profile copied into the co-op save folder (before WinMain reads it)
    Logger::Info("Coop: Game.exe starts - no listening socket and no connection until the session is opened on command.");
}

Ctx Context() { return static_cast<Ctx>(g_ctx.load(std::memory_order_relaxed)); }
int ContextPlayer() { return g_ctxPlayer.load(std::memory_order_relaxed); }

void* LiveTranslator() {
    if (void* live = g_liveTranslator.load(std::memory_order_acquire)) return live;
    return *reinterpret_cast<void* const volatile*>(kAddrTranslator);
}

bool ModInputMappingActive() { return !g_enabled || Context() == Ctx::Live; }
Pace PacerHint() { return g_enabled ? Tick::Hint() : Pace::Normal; }
bool TickSkippedThisPass() { return g_enabled && Tick::SkippedLastPass(); }
unsigned TickMs() { return (g_enabled && g_cfg.tickMs) ? g_cfg.tickMs : 40u; }

void OnLoopPass(void* pGame) {
    if (g_enabled) Tick::OnLoopPass(pGame);
}

bool KeepRunningInBackground() { return g_enabled && g_ptBackground && g_ptBackground(); }

void OnScreenToWorld(float* out) {
    if (g_enabled && g_ptScreenToWorld) g_ptScreenToWorld(out);
}

uint32_t OnSwingRecognised(uint32_t result) { return (g_enabled && g_ptSwing) ? g_ptSwing(result) : result; }

void OnDialog(void* dlg, bool entering) {
    if (g_enabled && g_ptDialog) g_ptDialog(dlg, entering);
}

// WP-INT-1 (§4.1 item 39, R22): a dialog's backdrop render goes to the OnDialog owner as a dialog of its own - opened
// in a simulation phase it runs in Live with every observer's part of the phase put aside, as the loop after it does
void OnBackdrop(bool entering) {
    if (g_enabled && g_ptDialog) g_ptDialog(kBackdropDialog, entering);
}

// 1.4.4: around every frame of the game - another player's armed action not marked on this machine's HUD
void OnRenderFrame(bool entering) {
    if (g_enabled) View::HudMask(entering);
}

void DrawOverlay(uint8_t* dst, long pitch, bool dst8888, int w, int h) {
    if (g_enabled && g_ptOverlay) g_ptOverlay(dst, pitch, dst8888, w, h);
}

void Command(const char* args, char* out, size_t outSize) {
    char verb[32]{};
    int used = 0;
    if (std::sscanf(args, "%31s%n", verb, &used) < 1) verb[0] = 0;
    const char* rest = args + used;
    while (*rest == ' ' || *rest == '\t') ++rest;
    if (!verb[0] || !std::strcmp(verb, "help")) {
        std::snprintf(out, outSize, "ok co stat | co stall MS | co catchup PASSES%s (co-op %s)",
                      g_commandCount.load() ? " | the modules' verbs" : "", g_enabled ? "on" : "off");
        return;
    }
    if (!std::strcmp(verb, "stat")) {
        Stat(out, outSize);
        return;
    }
    if (Tick::Command(verb, rest, out, outSize)) return;
    const int n = g_commandCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        if (g_commands[i].fn(verb, rest, out, outSize)) return;
    }
    std::snprintf(out, outSize, "err unknown: co %s (co help)%s", verb, g_enabled ? "" : " - co-op is off");
}

// ---- part 2 ----------------------------------------------------------------------------------------------------
const Settings& Config() { return g_cfg; }
Settings& EditConfig() { return g_cfg; }
bool OnMainThread() { return g_mainThread != 0 && GetCurrentThreadId() == g_mainThread; }

// ---- WP-LAN-2: the co-op work folder ----------------------------------------------------------------------------
namespace {
char      g_workDir[MAX_PATH] = {};
char      g_testDir[MAX_PATH] = {};
INIT_ONCE g_dirsOnce = INIT_ONCE_STATIC_INIT;

// the folder exists (made now if not) and a file can be made in it
bool UsableDir(const char* dir) {
    if (!dir[0]) return false;
    if (!CreateDirectoryA(dir, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    const DWORD a = GetFileAttributesA(dir);
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return false;
    char probe[MAX_PATH];
    if (std::snprintf(probe, sizeof(probe), "%s_coop_probe.tmp", dir) >= static_cast<int>(sizeof(probe))) return false;
    HANDLE h = CreateFileA(probe, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

BOOL CALLBACK MakeDirs(PINIT_ONCE, PVOID, PVOID*) {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    char dir[MAX_PATH] = {};
    std::snprintf(dir, sizeof(dir), "%scoop\\", exe);
    bool ok = UsableDir(dir);
    if (!ok) {
        char tmp[MAX_PATH] = {};
        const DWORD n = GetTempPathA(MAX_PATH, tmp);
        if (n > 0 && n < MAX_PATH - 16) {
            std::snprintf(dir, sizeof(dir), "%sSherwoodCoop\\", tmp);
            ok = UsableDir(dir);
        }
    }
    std::snprintf(g_workDir, sizeof(g_workDir), "%s", ok ? dir : "");
    if (TestHarness::Enabled()) std::snprintf(g_testDir, sizeof(g_testDir), "%stools\\out\\harness\\", exe);
    else std::snprintf(g_testDir, sizeof(g_testDir), "%s", g_workDir);
    return TRUE;
}
}

const char* WorkDir() {
    InitOnceExecuteOnce(&g_dirsOnce, &MakeDirs, nullptr, nullptr);
    return g_workDir;
}

const char* TestDir() {
    InitOnceExecuteOnce(&g_dirsOnce, &MakeDirs, nullptr, nullptr);
    return g_testDir;
}

ContextScope::ContextScope(Ctx c, int player)
    : prevCtx_(g_ctx.load(std::memory_order_relaxed)), prevPlayer_(g_ctxPlayer.load(std::memory_order_relaxed)) {
    g_ctx.store(static_cast<int>(c), std::memory_order_relaxed);
    g_ctxPlayer.store(c == Ctx::Command ? player : -1, std::memory_order_relaxed);
    // WP-INT-1: the camera limits of widescreen_patch use the canonical HUD band in the simulation's contexts
    if (!g_localBandTest) WidescreenPatch::SetCoopSimBand(c != Ctx::Live);
}

ContextScope::~ContextScope() {
    g_ctx.store(prevCtx_, std::memory_order_relaxed);
    g_ctxPlayer.store(prevPlayer_, std::memory_order_relaxed);
    if (!g_localBandTest) WidescreenPatch::SetCoopSimBand(static_cast<Ctx>(prevCtx_) != Ctx::Live);
}

void SetLiveTranslator(void* live) { g_liveTranslator.store(live, std::memory_order_release); }

bool HookGame(uintptr_t addr, const uint8_t* prolog, size_t n, void* detour, void** original, const char* name, const char* owner) {
    const auto* at = reinterpret_cast<const uint8_t*>(addr);
    if (!prolog || n == 0) {
        Logger::Warn("Coop: hook %s @ 0x%08X (%s) NOT installed - no prologue to check against.", name, static_cast<unsigned>(addr), owner);
        return false;
    }
    if (std::memcmp(at, prolog, n) != 0) {
        char have[64], want[64];
        Hex(at, n < 16 ? n : 16, have, sizeof(have));
        Hex(prolog, n < 16 ? n : 16, want, sizeof(want));
        Logger::Warn("Coop: hook %s @ 0x%08X (%s) NOT installed - the bytes there are %s, expected %s.", name,
                     static_cast<unsigned>(addr), owner, have, want);
        return false;
    }
    const MH_STATUS created = MH_CreateHook(reinterpret_cast<LPVOID>(addr), detour, original);
    const MH_STATUS enabled = created == MH_OK ? MH_EnableHook(reinterpret_cast<LPVOID>(addr)) : created;
    if (enabled != MH_OK) {
        if (created == MH_OK) MH_RemoveHook(reinterpret_cast<LPVOID>(addr));
        Logger::Warn("Coop: hook %s @ 0x%08X (%s) NOT installed - MinHook: %s.", name, static_cast<unsigned>(addr), owner,
                     MH_StatusToString(enabled));
        return false;
    }
    g_hooks.fetch_add(1, std::memory_order_relaxed);
    Logger::Info("Coop: hook %s @ 0x%08X (%s) installed.", name, static_cast<unsigned>(addr), owner);
    return true;
}

bool PatchGameImport(uintptr_t slot, void* replacement, void** original, const char* name, const char* owner) {
    auto** p = reinterpret_cast<void**>(slot);
    DWORD old = 0;
    if (!*p || !VirtualProtect(p, sizeof(void*), PAGE_READWRITE, &old)) {
        Logger::Warn("Coop: import %s @ 0x%08X (%s) NOT replaced.", name, static_cast<unsigned>(slot), owner);
        return false;
    }
    if (original) *original = *p;
    *p = replacement;
    VirtualProtect(p, sizeof(void*), old, &old);
    g_hooks.fetch_add(1, std::memory_order_relaxed);
    Logger::Info("Coop: hook %s (import slot 0x%08X, %s) installed.", name, static_cast<unsigned>(slot), owner);
    return true;
}

void UnhookGame(uintptr_t addr, const char* name) {
    MH_DisableHook(reinterpret_cast<LPVOID>(addr));
    if (MH_RemoveHook(reinterpret_cast<LPVOID>(addr)) == MH_OK) g_hooks.fetch_sub(1, std::memory_order_relaxed);
    Logger::Warn("Coop: hook %s @ 0x%08X taken out again.", name, static_cast<unsigned>(addr));
}

int HooksInstalled() { return g_hooks.load(); }

bool ClaimScreenToWorld(void (*fn)(float*), const char* owner) {
    return Claim(g_ptScreenToWorld, g_ownScreenToWorld, fn, owner, "OnScreenToWorld");
}
bool ClaimSwingRecognised(uint32_t (*fn)(uint32_t), const char* owner) {
    return Claim(g_ptSwing, g_ownSwing, fn, owner, "OnSwingRecognised");
}
bool ClaimDialog(void (*fn)(void*, bool), const char* owner) {
    return Claim(g_ptDialog, g_ownDialog, fn, owner, "OnDialog");
}
bool ClaimBackgroundRun(bool (*fn)(), const char* owner) {
    return Claim(g_ptBackground, g_ownBackground, fn, owner, "KeepRunningInBackground");
}
bool ClaimOverlay(void (*fn)(uint8_t*, long, bool, int, int), const char* owner) {
    return Claim(g_ptOverlay, g_ownOverlay, fn, owner, "DrawOverlay");
}

bool AddCommands(const char* owner, CommandFn fn) {
    const int n = g_commandCount.load(std::memory_order_relaxed);
    if (!fn || n >= static_cast<int>(std::size(g_commands))) {
        Logger::Warn("Coop: \"co\" verbs of %s NOT registered - the table holds %d.", owner ? owner : "?", static_cast<int>(std::size(g_commands)));
        return false;
    }
    g_commands[n] = CommandReg{ owner, fn };
    g_commandCount.store(n + 1, std::memory_order_release);
    Logger::Info("Coop: \"co\" verbs of %s.", owner ? owner : "?");
    return true;
}

bool ReadMem(uintptr_t addr, void* out, size_t n) {
    SIZE_T done = 0;
    return addr && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(addr), out, n, &done) && done == n;
}

} // namespace Coop
#endif
