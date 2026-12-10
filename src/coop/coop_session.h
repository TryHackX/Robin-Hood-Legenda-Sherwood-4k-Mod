#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"

// The session (docs\COOP_PLAN.md §3.4 - §3.7, §4.7, §3.8; WP-21a, WP-21b; notes docs\coop\WP-21a.md, docs\coop\WP-21b.md).
// WP-21a put the lockstep core (coop_lockstep, WP-20) into the DLL in ONE instance, instead of WP-10a's local queue;
// WP-21b gives it the real transport (coop_net, WP-02): two (up to four) instances over TCP.
//   * an EPOCH begins when the load gate opens (tick stage 260, right after coop_sync's gate 250: PostInitialize done,
//     "co load ... hold" released, H0 taken) - epoch tick 0 is the first tick after the load; it ends at a load (in
//     WP-22: SYNC), at the level's end, at another RHGame or when the core failed. Alone (no "co host" / "co join"):
//     the host (0, this instance) and - test mode only - a VIRTUAL PEER (player 1, a second Lockstep object in this
//     process, frames through an in-memory wire with the transport's frame-window check), as in WP-21a;
//   * WITH THE NETWORK (WP-21b): "co host" / "co join" start coop_net (a pointer made then - never a static object;
//     ws2_32 / bcrypt delay-loaded, Winsock starts in Host() / Join()). In test mode the host listens on 127.0.0.1 only
//     and the client joins loopback addresses only. After the transport's PBKDF2 / AUTH_OK handshake the client sends
//     HELLO (session protocol, the build of winmm.dll, Game.exe, x87 word, CPU, name), the host answers WELCOME (D0, N
//     of the hash) or REJECT (reason in the host's language) and drops the link. Stage 260 never begins an epoch alone then: the
//     client sends SYNC_READY with H0 (core + session camera, from Sync::LastLoad()) once its load gate opened, and
//     holds tick 0; the host holds tick 0 until every connected client is ready with ITS H0 core and camera, then
//     BeginEpoch (members, D0, N), SYNC_GO to every member (SYNC_ABORT to a client whose H0 differs) and its tick 0;
//     the client begins the same epoch when SYNC_GO is polled, before the next message is polled. Frames: INPUT to
//     every member (the host) / to the host (a client), received INPUT -> Lockstep::OnInput(slot), Rejected -> the host
//     drops that client, a client ends its epoch; the transport's frame window = Lockstep::Window(), set before
//     anything closed goes out, after Complete, BeginEpoch, EndEpoch, and parked before Join;
//   * stage 100 kCloseFrame: the first attempt of tick T closes the local frame T + D (Lockstep::Attempt): the local input
//     of that frame - the live open frame of coop_cmd or the replay's recorded commands (co play) - goes in with
//     AddEvent (CmdEvent bytes, coop_proto_cmd.h) / AddSessionCommand; the frame window is set before what was closed
//     goes out (WP-20 §6 item 1);
//   * stage 200 kGate: the tick runs only with the frames of T from every player of the epoch (Wait / NoEpoch: held);
//   * stage 400 (coop_cmd): the items of T in the core's order (session commands, then the players rotated) executed in
//     the command context - TickItems(); a player without a translator object here (a client's, until WP-31a) is
//     skipped on every machine the same way;
//   * stage 900 (after the tick): Complete(hash) - the light hash of the tick (coop_hash, stage 800), every N-th tick
//     mixed with the full hash's CORE (never the total: G0 §6 item 1); N is the host's (WELCOME / SYNC_GO) - the same
//     on every machine; notices polled and logged; the pacer's hint (Lockstep::Hint -> Tick::Info::catchUp);
//   * loop pass 680: CATCH-UP - while another player is >= 2 ticks ahead (Hint() == CatchUp) the next ticks run at once,
//     in this pass, WITHOUT a frame drawn between them (the engine's tick called through its hook: the whole pipeline);
//     test: "co ls burst K" forces K such ticks per pass;
//   * pulse 100 kPulseNet: the verbs' requests, Net::Poll (throttled to 1 ms - the pulse comes up to ~730 000 times a
//     second), the host's HELLO deadline; pulse 200 kPulseSession: the virtual peer, notices.
// No game hook of its own. Nothing here is made before DllMain: the cores and the transport are pointers made in
// Install() / on "co host" / "co join" (never static objects, docs\COOP_PLAN.md §9 item 10).
//
// Test verbs (any co-op run; the virtual peer only in test mode):
//   co ls                        the state: epoch, D, ticks, waits, catch-up, frames, hashes, notices, the peer
//   co ls peer echo|off          the virtual peer of the NEXT epoch: echo = its hashes are this instance's own
//   co ls peer ref NAME TAG      ... its hashes from coop_<NAME>_<TAG>_ls.txt (a reference run): it may run ahead, and every
//                                tick of this run is compared with the reference in the lockstep itself
//   co ls peer freeze MS         the peer stands for MS ms (this instance's gate waits after D ticks)
//   co ls peer lag MS            the wire's delay, both ways
//   co ls delay D [at T]         SET_DELAY: D from epoch tick T on (the frame T carries it; T omitted: the next frame) - a manual
//                                D switches the host's D from the RTT off (WP-21c, §3.4); co ls autodelay on|off
//   co ls inject T               the peer's hash of epoch tick T flipped: the divergence must be reported at T
//   co ls burst K [PASSES]       K extra ticks without a frame per loop pass (0 = off)
//   co ls deep N                 the core of the full hash mixed into the lockstep hash every N ticks (0 = light only);
//                                with the network: the host's value for its next epoch
//   co host                      the network session as the host ([Coop] Port, Bind, Password, MaxPlayers; test mode:
//                                127.0.0.1 only)
//   co join [ADDR] [badpass]     ... as a client ([Coop] Address / ADDR; test mode: 127.0.0.1 by default, loopback only);
//                                badpass (test): a wrong password on purpose
//   co leave                     the network session ends (BYE, the network thread stops)
//   co net                       the network's state: role, players, handshake, SYNC, counters, RTT
//   co lag MS [JITTER]           the transport delays what this side sends (Net::SetSimLag); co freeze MS - its thread
//                                plays dead (Net::DebugStall)
//   co corrupt raw | ev CAT CODE PARAM ARG [FLAGS]   (test) 16 bytes without framing (Net::DebugSendRaw) / one event that
//                                skips the sender's check, in the next frame - the receivers must refuse it (WP-21c)
//   co valid                     the validation's counters (coop_valid)
//   co lshelp, co nethelp
// WP-21c: HELLO protocol 2 (coop_valid.h) - Game.exe by its code and data, the language folder, the data manifest of
// DATA\ and the language folder, Renderer, the HUD band (FullHeightView x UIScale); REJECT with the reason on both sides;
// WELCOME with the host's identity digest (the client checks it too); the session's messages in their order (INPUT and
// SYNC_READY only after WELCOME, one HELLO per connection); every received frame through Valid::OnReceipt before the core,
// every local command through Valid::OnSend before it goes into a frame.
// Test mode: SHERWOODFIX_COOP_PEER=echo|ref:NAME:TAG, SHERWOODFIX_COOP_LSDEEP=N, SHERWOODFIX_COOP_LSLAG=MS; the network's
// settings: SHERWOODFIX_COOP_ADDR, _PORT, _PASSWORD (coop.cpp).
// During a test session (co rec / co play, coop_hash's) every tick goes into <game>\tools\out\harness\
// coop_<s>_<tag>_ls.txt: "<epoch tick> <lockstep hash> light= core= lt= st= D= w= a= nf= b= cu=", notices "N ...", events "E ...".
namespace Coop::Session {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp), after Cmd::Install

    // coop_cmd, stage 400 of level tick T: the items of that tick in the core's order (session commands of the host,
    // then the players in the rotated order), decoded. 0 when the session has no tick running.
    int  TickItems(uint32_t levelTick, Cmd::Item* out, int max);
    bool InEpoch();
    int  Delay();                                   // D of the next frame closed (the configured D0 outside an epoch)
    bool LocalSeqWaitingAfter(uint32_t seq, bool ignoreMoves = false);   // a newer local command is in a closed frame not
                                                    // executed yet (1.4.2: ignoreMoves - plain pointer moves do not count)
    int  QueuedLocal();                             // local commands in closed frames not executed yet
    void Describe(char* out, size_t size);          // "co ls"

    // WP-21b
    int  LocalPlayer();                             // this machine's player: 0 alone and at the host, a client's number
                                                    // from AUTH_OK (Cmd::LocalPlayer)
    // WP-50a: player `player`'s name to show (game / presenter thread): this machine's [Coop] Name, the host's from
    // WELCOME, a client's from his HELLO (at the host) - printable ASCII, at most 15 characters; "Gracz <player+1>" when
    // not known (a third player at a client, no name sent)
    void PlayerName(int player, char* out, size_t size);
    // The network session ends now: BYE, the queue flushed (200 ms), the network thread stopped; the epoch ends. Game
    // thread only, never from DllMain (docs\COOP_PLAN.md §3.6). "co leave" asks for it; the game's exit calls it from
    // watchdog's ExitProcess hook (WP-21c, a WP-INT line) - the other side sees BYE(Leaving), not a lost link.
    void Shutdown(const char* why);

    // WP-40 (coop_modal): RHGame::Run waits in a modal window of this machine (the Esc menu, context Live, no simulation
    // phase on the stack). tick: the level's tick as Run makes it (Run's conditions, the engine's tick through the
    // pipeline), the result into RHGame's state; then the loop pass (Tick::OnLoopPass: frames out, catch-up, the sync's
    // loads). 0 = no tick (none asked, no epoch, Run would not tick), 1 = ticked, 2 = held by a gate. Game thread.
    int  ModalPass(void* pGame, bool tick);

    // WP-INT-1 ("co stat"): the running epoch's number and its next tick; false outside an epoch
    bool EpochTick(uint32_t& epoch, uint32_t& next);

    // WP-21c: coop_cmd's command stage refused a command at its execution (Valid::OnExecute -> Refuse: a protocol error of
    // its sender). The host drops that client in the next pulse; a client leaves a host that sent it. Game thread.
    void RefuseSender(int player, uint8_t reason, const char* why);

    // WP-LAN-1 (coop_lan, docs\coop\WP-LAN-1.md): the session without the harness. Game thread only.
    struct LanState {
        int      role;          // 0 off, 1 host, 2 client
        bool     listening;     // host: the listener is open
        int      authed;        // host: clients in the handshake (before WELCOME)
        int      welcomed;      // host: clients welcomed; client: 1 after WELCOME
        int      lost;          // host: places waiting for a return; client: 1 while the link is lost
        bool     inEpoch;
        int      members;       // players of the running epoch
        int      delay;         // D of the running epoch
        unsigned rttMs;         // client: to the host; host: the largest of its clients
        bool     syncing;       // host: a SYNC offered and not decided / asked; client: SYNC_BEGIN came, its epoch not begun
        unsigned waitMs;        // the gate has waited this long for the others' frames (0 = it runs)
        unsigned ends;          // the network ended this many times in this process
        int      endKind;       // the last end: 0 none, 1 joining failed, 2 left the session, 3 refused (REJECT, protocol,
                                // identity), 4 other
        unsigned endReason;     // its NetReason (1, 2) / the REJECT's code (3)
        char     endText[160];  // its text (REJECT: the host's reason, in the host's language, ASCII)
        char     syncFail[112]; // WP-LAN-2: the last SYNC that failed and why (the mod's language, ASCII upper case), "" = none
        // WP-41
        uint8_t  waitMask;      // the gate waits for these players' frames (bit p; 0 = it does not wait)
        uint8_t  syncWaitMask;  // host: clients offered a SYNC whose SYNC_READY has not come; client: 1 = its SYNC_READY went
                                // out, SYNC_GO not yet
        bool     syncOwnReady;  // host: its own load's H0 is there (past its PostInitialize) - it waits for the others only
        uint8_t  status[4];     // the last STATUS of every player (ValidProto ST_*), this machine's own at its index
        // WP-43 / WP-44 (docs\coop\WP-43-44.md)
        char     goneName[24];  // host: the last player who left / was lost / came back ("" = none)
        int      goneKind;      // 1 left the game, 2 link lost (his place waits), 3 back, 4 did not come back (place free)
        unsigned goneAgoMs;     // since then
        unsigned graceLeftMs;   // host: a lost player of the running epoch - it goes on without him in this many ms (0 = none)
        unsigned returnLeftMs;  // host: a lost player's place waits this much longer (about; 0 = none)
        int      hostEnded;     // client: the session ended because the host did: 1 its BYE, 2 its link did not come back
        unsigned hostLostMs;    // client: the link to the host lost this long (0 = not lost)
        bool     elevated;      // WP-44: administrator rights - the network refused for this machine's role
        // WP-50 (the F10 page): who is there (bit p = player p)
        uint8_t  memberMask;    // the running epoch's players
        uint8_t  peerMask;      // host: itself + its welcomed clients; client: the host + itself once welcomed
        uint8_t  lostMask;      // host: places waiting for a lost player's return
    };
    void GetLanState(LanState& out);
    // As "co host" / "co join" now ([Coop] and the test variables; a client joins [Coop] Address). false = the network
    // runs already or did not start (the log says why).
    bool StartNet(bool host);
    // Host: an epoch waits at its load for the first client (no epoch of the host alone) until an epoch with a client began.
    void SetHoldForPlayer(bool on);

    // ---- WP-41 (coop_flow; docs\coop\WP-41.md): windows for both players, the mission's start and end ----------------------
    // This machine's STATUS (ValidProto ST_*: reading a window of the level, the host chooses, the host goes on) - sent when it
    // changes (host: to every welcomed client, with its [Coop] StoryClose; client: to the host). Game thread.
    void    SetLocalStatus(uint8_t kind);
    uint8_t PeerStatus(int player);                 // the last STATUS of that player (ST_NONE when none)
    int     StoryCloseSec();                        // the host's [Coop] StoryClose (host: its own, client: from the host's STATUS)
    // coop_sync's PostInitialize hook, BEFORE the level script's PostInitialize (docs\COOP_PLAN.md §3.5 step 5, §5.2). Host
    // with welcomed clients: fresh (this RHGame's load waits for its H0) - the SYNC of that load goes out NOW, so every machine
    // runs PostInitialize and sees its windows; not fresh (a level that began without a load: the mission's start from the
    // camp, the next level) - false: the caller skips PostInitialize for now ([pGame+0x58] back to 0), the SYNC's save and
    // its load in place come first, and PostInitialize runs after that load at every machine. true otherwise. Game thread.
    bool    PostInitFirst(bool fresh);
    // host: a SYNC from the state now (coop_flow: after the campaign map); false = not asked
    bool    HostResync(const char* why);
    // client: its epoch ends here (coop_flow: the mission ended at this machine - the host goes on and his SYNC brings it)
    void    EndEpochHere(const char* why);
}
#endif
