#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include "coop_proto_cmd.h"

// The command core (docs\COOP_PLAN.md §3.2, §3.3, §3.8; WP-10a; notes docs\coop\WP-10a.md).
//
// A player's input becomes a COMMAND at the entry of the game's input translator (0x005460C0) and is executed in
// the tick, D ticks later, by the original translator code on a translator object of that player, with both
// listeners (the engine 0x004DC2C0 and RHGame 0x00512580) - the same way on every machine. Since WP-21a the frames
// are the lockstep core's (coop_session, coop_lockstep): the input taken here waits in the OPEN frame until the first
// attempt of tick T closes the frame T+D (FrameInput, stage 100), and at tick T+D the core's items - the host's session
// commands, then every player's commands in the rotated order - are executed here (Session::TickItems, stage 400). A
// replay feeds the recorded commands into the frame being closed instead of the live input.
//
// Hooks (all through Coop::HookGame, prologues read from the file with tools\fninfo.py; owner coop_cmd):
//   0x005460C0  translator HandleEvent  thiscall(tr, Event*), ret 4  - capture, classes, routing of the logic's events
//   0x004DC2C0  engine listener         thiscall(E+0x60, Event*), ret 4 - observed (commands' listener events)
//   0x00512580  RHGame listener         thiscall(pGame, Event*), ret 4  - observed
//   0x0050B640  RHGame constructor      thiscall(pGame, a, b, c), ret 0xC - after it: the translator objects made
//   0x0050A020  RHGame destructor       thiscall(pGame), ret            - before it: the objects released
//   0x004DEE70  ScreenToWorld           thiscall(E, Vec2*), ret 4  - only where nobody else hooks it (width < 2048);
//                                       in the HD mode the facade's point Coop::OnScreenToWorld (view_zoom.cpp)
//   0x00547600  swing recognition       thiscall(tr, Vec2*, Vec2*), ret 8 - the same rule (ui_scale.cpp in HD)
// Facade points: OnScreenToWorld, OnSwingRecognised (HD mode), OnDialog (every configuration).
// WP-31a: a translator object for each of the four players on every machine, and the PLAYER VIEWS (coop_view: the
// selection E+0x49F8 and F per player, their union for the world): every command runs in its player's view; the
// logic's events are routed by the hero's holder (a hero nobody holds: inside a player's view his, in the world's phases
// nobody's view); an event with argument 0 sent from a handler stays in that view (the replace-select's 18(0)).
// Tick stages: 400 kCommands (the commands of T run, then the WORLD translator goes into [0x006C0C4C] / E+0x68 for the
// tick) and 990 (after every other "after" part: the live translator back).
namespace Coop::Cmd {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp); installs coop_test too

    // ---- the classes of an event at the translator's entry (§3.3) ------------------------------------------------
    enum class Class : uint8_t {
        Local,          // live translator at once, nothing in the frame (camera keys, zoom, HUD look, pause menu ...)
        Simulation,     // into the frame, executed in the tick on the player's translator
        Session,        // host only: 11 -> SAVE_POINT, 12 executed at once (a load), 41 / 42 / 44 into his frame
        Block,          // dropped: 21 (400 ms tick), 36 / 37 (developer console); at a client 11, 12, 41, 42, 44
        Internal,       // made only inside the game (28-34, 46 ...): at the top level they come from a load or
                        // PostInitialize (no context of their own before WP-13) - passed through as the game does
        Unknown,        // on no list: dropped with a log line
    };
    Class Classify(uint32_t cat, uint32_t code, bool host);
    const char* ClassName(Class c);

    // ---- a command in the queue / in a recording ----------------------------------------------------------------
    constexpr int kMaxPlayers = 4;
    struct Item {
        uint32_t frame;            // the level tick that runs it
        uint32_t closedAt;         // the level tick at whose start its frame was closed (frame - D)
        uint8_t  player;
        uint8_t  ctl;              // 0: a command (ev); else a session command of the host (coop_proto_lockstep.h
                                   // C_SAVE_POINT ...), run before every player's commands of the frame
        uint32_t seq;              // the player's number of the command (in the order taken)
        CmdProto::CmdEvent ev;
    };
    // what one executed command did (for the execution log; filled by the hooks while it runs)
    struct ExecInfo {
        uint32_t tick;             // level tick
        uint8_t  player;
        uint32_t seq;
        CmdProto::CmdEvent ev;
        bool     done;             // false: not executed, `skip` says why
        const char* skip;
        int      s2w;              // ScreenToWorld calls answered with the command's world point
        int      nSwing;           // swing recognitions (0x00547600) and their results
        uint32_t swing[8];
        int      engineEvents, gameEvents;     // events that reached the engine's / RHGame's listener
        uint32_t listenerHash;     // FNV-1a over (listener, category, code) of those events in order
        int      routed;           // the logic's events routed to another translator object meanwhile
        int      nSel;             // the selection after it (element ids, first 8)
        uint32_t sel[8];
        uint16_t mode;             // the player's translator: cursor mode +0xA2 after it
        uint8_t  sw17;             // and the switch +0x17 (category 0 code 39)
        bool     camKept;          // the command moved the camera and the change stayed (the local player's centring)
        float    camAfter[2];
        uint8_t  centre;           // WP-31b: category 2 code 19 (centring on a hero) reached the engine's listener
        uint8_t  preview;          // WP-31b: an armed action's click previewed first (ClickPreview): 0 no, 1 verdict 0, 2 verdict 1
    };
    struct Observer {
        void (*frameClosed)(const Item* items, int n, uint32_t frame);   // the local player's frame closed (n may be 0)
        void (*phaseStart)(uint32_t tick, uint8_t* engine);              // tick `tick`: before its frame is closed
        void (*executed)(const ExecInfo& x);                             // after each command (also not executed ones)
        void (*tickDone)(uint32_t tick, uint8_t* engine);                // after the tick (end of its "after" parts)
        void (*levelEnd)();                                              // the RHGame destructor
        void (*note)(uint32_t tick, const char* line);                   // trials: lines for the execution log
    };
    void SetObserver(const Observer* obs);      // coop_test only (one observer)

    // ---- a replay: the commands come from a recording, live simulation input is not executed -----------------------
    using FeedFn = int (*)(uint32_t tick, Item* out, int max);          // the commands of level tick `tick`
    void SetFeed(FeedFn fn);                    // nullptr = the live input
    void SetLiveInputDropped(bool on);          // live SIMULATION / SESSION input: the live translator only, no frame
    void ResetQueue(const char* why);           // the open frame dropped (a session or an epoch starts, a quick load);
                                                // frames the lockstep closed already run (they went to the other players)

    // ---- the lockstep's side (coop_session, WP-21a) ----------------------------------------------------------------------
    constexpr int kFrameItems = 72;             // one local frame: 64 events + 8 session commands (coop_proto_lockstep.h)
    constexpr int kTickItems = kMaxPlayers * 64 + 8;   // one tick: every player's frame and the host's session commands
    // The local input of the frame being closed (stage 100): in a replay the recorded commands of level frame `frame`
    // (the live open frame is empty then), else the live open frame - taken out. Game thread.
    int  FrameInput(uint32_t frame, Item* out, int max);
    // The items that went into the local frame `frame`, closed at level tick `closedAt` (the observer: co rec).
    void NoteFrameClosed(Item* items, int n, uint32_t frame, uint32_t closedAt);

    // ---- state ---------------------------------------------------------------------------------------------------
    bool  LevelActive();                        // the translator objects exist (a level runs)
    uint32_t LevelTick();                       // the next tick of this level (counted by the command stage)
    int   Delay();                              // D
    int   LocalPlayer();                        // this machine's player: 0 alone / at the host, a client's number (WP-21b)
    // WP-50 (the F10 page): the role ([Coop] Role) for the classification of commands - only outside a level, with no
    // network session (coop_ui checks that). Game thread.
    void  SetHost(bool host);
    uint8_t* LiveObject();
    uint8_t* WorldObject();
    uint8_t* PlayerObject(int p);
    // 1.4.4 (docs\coop\NET2.md): alone after the host left, this machine's player gets a new number (a client 1 -> 0): its
    // translator, pointer and fight flag go with it (swapped with the old number's - the host's, which previews nothing
    // any more). Before it player 0's translator - the host's, perhaps with the bow armed - aimed with the client's hero
    // (Sly has no bow: [pc+0x258] = 0, a fault at 0x0045007C). Game thread (coop_lock EpochBegins).
    void  RenumberPlayer(int from, int to);
    bool  Fighting();                           // the selected hero fights (0x004E1890) - at the last command stage
    void  Describe(char* out, size_t size);     // counters for "co session"
    void  DescribeTranslators(char* out, size_t size);   // "co tr"

    // ---- test helpers (coop_test; game thread, Live context, outside any translator call) -------------------------
    // An event at the translator's entry as if it came from the input; `world` (optional) is used as the world point
    // instead of the sender's ScreenToWorld (co wclick: a world point exactly). Returns false when it cannot be sent.
    bool InjectLive(uint32_t cat, uint32_t code, uint32_t param, uint32_t arg, const float* pos, const float* world);
    int   TeamSize();
    uint32_t TeamHero(int index);               // the hero (pointer) at E+0x493C[index], 0 = none
    uint32_t ElementId(uint32_t element);
    bool  HeroPosition(uint32_t hero, float* xy);   // [hero+0x50]+0x24
    bool  SetCamera(float x, float y);          // 0x004DB7F0 with the point inside the map, the world surface redrawn (R26); game thread
    void  SetTickBlockReplay(bool on);          // the Tick block 0x004C7633 replayed per player after the tick, in his
    bool  TickBlockReplay();                    // view - on by default since WP-31a (§12 default 8); co tickblock skip = off
    void  SetClickPreview(bool on);             // WP-31b: an armed action's click previewed in the command (default on)
    bool  ClickPreviewOn();
    uint8_t* GameObject();                      // the RHGame the translator objects belong to (nullptr outside a level)

    // WP-32: a line for the execution log of a test session (coop_test "N T text") - T the tick of the phase that runs
    // (between the ticks: the next one)
    void Note(const char* text);

    // WP-32b: the HUD's commands (docs\coop\WP-32b.md). The hooks of 0x004A05A0 / 0x005D7530 / 0x004E17C0 / 0x004A1900 /
    // 0x0046BB80 take the HUD's direct calls (recognised by the call site, live context) as K_HUD_HERO_STATE /
    // K_HUD_PANEL_ACTION commands; a whole-party key (category 2 codes 1 / 3 / 4 / 10 with argument 0) runs once per hero the
    // player holds. Test helpers (coop_test; game thread, Live context, as the hooks take them): the button +0x5FC of a
    // hero's panel (`check` false = no lock check before sending: the execution's refusal is tested), an armed action
    // dropped on a hero's portrait (the actor = the local player's first selected), the button's state at a level tick
    // (party index; the command stage of that tick, before the commands - every machine that asked).
    bool TestHudButton(uint32_t hero, bool check);
    bool TestHudDrop(uint32_t target, uint32_t mode);
    bool TestHudState(int partyIndex, int32_t levelTick);
    void DescribeHud(char* out, size_t size);           // "co hud"

    // WP-61 (docs\coop\WP-61.md): the camp's icon "Wybierz druzyne" (+0x21E4). coop_sync's hook of 0x00578D80 asks this at the
    // icon's call site 0x00510CBD: 1 = taken as CAMP_ACTION(SEND) of the local player (or refused / dropped) - the game's call
    // is skipped; 0 = as the game does (no level of the co-op layer). Test helpers (coop_test; game thread, Live context): the
    // icon as the hook takes it (`check` false = sent even when nothing is selected: the execution's skip is tested), a camp
    // button through RHGame's HUD notifications 0x005107A0 (the real call sites: +0x21E4, +0x1C48 / +0x1D14, +0x27D0), the
    // camp's state (the team) at the command stage of a level tick on every machine that asked.
    int  CampIcon();
    bool TestCampSend(bool check);
    bool TestCampButton(uint32_t offset);
    bool TestCampState(int32_t levelTick);
    void DescribeCamp(char* out, size_t size);          // "co camp"

    // ---- for later modules: the dialog loop opened inside a phase (§3.3; det / cam / view put their part aside) ----
    using DialogFn = void (*)(bool entering, Ctx phase);
    bool AddDialogObserver(DialogFn fn);
    // WP-40 (coop_modal): the dialog loops open now (backdrops included); *inPhase = one of them was opened inside a
    // simulation phase (a tick, a command, a load, PostInitialize is on the stack below it); *top = the innermost loop's
    // window manager (this of 0x0053C390; nullptr when none is kept). Game thread.
    int  OpenDialogs(bool* inPhase, void** top = nullptr);
    // WP-40: a session command of the host (coop_proto_lockstep.h C_SAVE_NAMED ...) into the next frame closed - once per
    // frame; false = not the host / no level / one is there already. Game thread, context Live.
    bool QueueSessionCommand(uint8_t ctl);
    // 1.4.2: a session request of the LOCAL player (coop_proto_cmd.h K_SESSION_REQUEST: kReqQuickSave, kReqMenuSave,
    // kReqFriendlyFire) into its next frame - any player, the host too; done at the frame's tick on every machine. false =
    // no session epoch / no level / the same request waits already. Game thread, context Live.
    bool QueueRequest(uint16_t code, uint32_t param);
    // WP-41 (coop_flow): the top-level events of the SESSION class taken so far (the host's codes 11 / 12 / 41 / 42 / 44) -
    // grows when the host's answer "yes" of a question went to the translator. Game thread.
    uint32_t SessionTakenCount();
    // WP-41: dialog loops entered so far (backdrops too) - a new window when it changes; the innermost open loop was opened
    // inside a simulation phase (a window of the level's script: PostInitialize's text, a conversation of the tick). Game thread.
    uint32_t DialogsEntered();
    bool     TopDialogInPhase();
}
#endif
