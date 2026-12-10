#include "coop_session.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_hash.h"
#include "coop_det.h"
#include "coop_sync.h"
#include "coop_lock.h"
#include "coop_ff.h"
#include "coop_lan.h"
#include "coop_lockstep.h"
#include "coop_net.h"
#include "coop_proto_lockstep.h"
#include "coop_proto_net.h"
#include "coop_proto_cmd.h"
#include "coop_valid.h"
#include "coop_saveroot.h"
#include "../config.h"
#include "../lang.h"
#include "../logger.h"
#include "../test_harness.h"
#include "../ui_scale.h"

#include <windows.h>
#include <intrin.h>
#include <share.h>
#include <cstddef>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

// See coop_session.h. WP-21a (docs\COOP_PLAN.md §8.2): the lockstep core in the DLL, one instance; the epoch on the
// load gate; the virtual peer (test) so that the gate, the catch-up, SET_DELAY and the hash exchange run as with a second
// player. WP-21b: the transport (coop_net) - the handshake, SYNC_READY / SYNC_GO with H0, frames over TCP. Nothing here
// is made before DllMain: plain values, plain arrays and pointers only (§9 item 10) - the two cores, the wire's buffers
// and the transport are made in Install() / on "co host" / "co join".
namespace Coop::Session {
namespace {
using namespace LockProto;
using Cmd::Item;

// ---- Game.exe ---------------------------------------------------------------------------------------------------
// RHEngine::Tick, thiscall(E) -> int. coop_tick hooks it: a call to this address runs the whole tick pipeline (stages,
// contexts, the engine's tick, the "after" parts), exactly what RHGame::Run's call 0x0050FEE6 does.
constexpr uintptr_t kAddrEngineTick = 0x004C6EF0;
constexpr uintptr_t kAddrGame = 0x006C0B3C;     // RHGame*
constexpr uintptr_t kAddrEngine = 0x006C0FA8;   // RHEngine* (WP-32: the lock table at an epoch's start)
constexpr int G_Engine = 0x18;      // RHGame: the engine (Run: mov ecx, [ebp+0x18] before the call)
constexpr int G_State = 0x3550;     // RHGame::Run's state; the tick's result goes here (0x0050FEEB)
constexpr int G_MsgBox = 0x29A8;    // the message box made from the tick; [box+0xC8] = its animation runs (0x0050FEBF)
constexpr int MB_Anim = 0xC8;
constexpr int TR_Paused = 0x1B;     // the live translator: pause (0x0050FEB4)
using PFN_EngineTick = int(__fastcall*)(uint8_t* engine, void* edx);

constexpr int kLocalRing = 64;         // local frames closed, not executed yet (at most kMaxDelay + 2 of them)
constexpr int kWire = 64;               // messages in flight per direction
constexpr int kMaxCatchUpPass = 15;     // catch-up ticks in one loop pass
constexpr int kPassPriority = 680;      // after sync's 660 (a "co load" request sets the state first)

enum PeerMode : int { P_OFF = 0, P_ECHO = 1, P_REF = 2 };

SRWLOCK g_lock = SRWLOCK_INIT;          // the verbs' requests and the descriptions (harness thread <-> game thread)
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

// ---- the session's messages on the wire (docs\COOP_PLAN.md appendix B: application types 0x30..0x4F; WP-21b) -------
// Little-endian, fixed sizes (REJECT: a text of 1..200 bytes). The transport checks type, direction and size before
// anything here reads a byte (NetTypeRule); every field is checked again here. The numbers, the HELLO / WELCOME layout
// (protocol 2, WP-21c: Game.exe by its code and data, the language, the data manifest, the settings) and the REJECT
// reasons are in coop_valid.h (ValidProto) - the hostile test client of A2.5 (tools\cooptest\net) uses the same.
//   T_HELLO      client -> host: who I am (kHelloLen; a protocol-1 HELLO of 112 bytes still passes the transport and is
//                refused with its reason)
//   T_WELCOME    host -> client: accepted (player number, D0, N of the hash, the host's name, its identity digest)
//   T_REJECT     host -> client: refused - u8 reason, u8 0, the reason in the host's language (lang.h); the host drops the link
//   T_SYNC_BEGIN host -> client: a SYNC begins (WP-22): its id, the reason, the file's level, size and CRC, the host's
//                profile fields - the file follows as FILE_* of kind kFileSave (tag0 = the id, tag1 = the level)
//   T_SYNC_READY client -> host: the SYNC's file is loaded - H0 (core and session camera; total for the log), or why not
//   T_SYNC_GO    host -> client: the epoch begins - number, players, D0, N, seed, the host's H0, the profile fields
//   T_SYNC_ABORT host -> client: your H0 differs from mine (or your load failed) - no epoch with this file; a retry follows
//   T_PARK       host -> client: an epoch began without you - your frame window stays parked
// The layouts of protocol 3 (WP-22) are in coop_valid.h (kSyncBeginLen, kSyncReadyLen, kSyncGoLen, kSyncAbortLen).
using ValidProto::T_HELLO;
using ValidProto::T_WELCOME;
using ValidProto::T_REJECT;
using ValidProto::T_SYNC_READY;
using ValidProto::T_SYNC_GO;
using ValidProto::T_SYNC_ABORT;
using ValidProto::T_PARK;
using ValidProto::T_SYNC_BEGIN;
using ValidProto::kSessionProto;
using ValidProto::kHelloLen;
using ValidProto::kWelcomeLen;
constexpr size_t kRejectMin = 3, kRejectMax = 202;
constexpr double kHelloDeadlineMs = 10000.0;

using namespace ValidProto;     // RJ_* reasons, H_* / W_* offsets, kGroups, IdentityDigest

constexpr NetTypeRule kRules[] = {
    { T_INPUT, static_cast<uint8_t>(kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp | kNetRelay),
      static_cast<uint16_t>(kInputMinLen), static_cast<uint16_t>(kInputMaxLen), static_cast<uint8_t>(kInputStampOffset) },
    { T_HELLO,      kNetFromClient, static_cast<uint16_t>(kHelloV1Len), static_cast<uint16_t>(kHelloLen), 0 },
    { T_WELCOME,    kNetFromHost,   static_cast<uint16_t>(kWelcomeV1Len), static_cast<uint16_t>(kWelcomeLen), 0 },
    { T_REJECT,     kNetFromHost,   static_cast<uint16_t>(kRejectMin), static_cast<uint16_t>(kRejectMax), 0 },
    { T_SYNC_READY, kNetFromClient, static_cast<uint16_t>(kSyncReadyLen), static_cast<uint16_t>(kSyncReadyLen), 0 },
    { T_SYNC_GO,    kNetFromHost,   static_cast<uint16_t>(kSyncGoLen),    static_cast<uint16_t>(kSyncGoLen),    0 },
    { T_SYNC_ABORT, kNetFromHost,   static_cast<uint16_t>(kSyncAbortLen), static_cast<uint16_t>(kSyncAbortLen), 0 },
    { T_PARK,       kNetFromHost,   static_cast<uint16_t>(kParkLen),      static_cast<uint16_t>(kParkLen),      0 },
    { T_SYNC_BEGIN, kNetFromHost,   static_cast<uint16_t>(kSyncBeginLen), static_cast<uint16_t>(kSyncBeginLen), 0 },
    { T_STATUS,     static_cast<uint8_t>(kNetFromClient | kNetFromHost), static_cast<uint16_t>(kStatusLen), static_cast<uint16_t>(kStatusLen), 0 },  // WP-41
};
// WP-22: the only file kind - a save of the game ("GSHR" 0x30), from the host, 64 B .. 8 MB
NetFileRule FileRule() {
    NetFileRule r;
    r.kind = kFileSave;
    r.flags = kNetFileFromHost;
    r.minSize = kFileSaveMin;
    r.maxSize = kFileSaveMax;
    r.magicLen = 8;
    std::memcpy(r.magic, kSaveMagic, 8);
    return r;
}

// ---- state (game thread unless noted) -----------------------------------------------------------------------------
bool      g_installed = false;
bool      g_test = false;               // test mode: the virtual peer can exist, the network is loopback only
Lockstep* g_ls = nullptr;               // this instance's core
uint8_t   g_d0 = kDefaultDelay;         // [Coop] InputDelay (1..15)
volatile LONG g_deepEvery = 25;         // the core mixed into the lockstep hash every N epoch ticks (0 = never)
LARGE_INTEGER g_qpf;

// the epoch
uint16_t  g_epochNo = 0;                // the last epoch this instance began
uint8_t   g_epochD0 = kDefaultDelay;
uint16_t  g_epochDeep = 25;             // N of the running epoch (with the network: the host's)
uint32_t  g_base = 0;                   // the level tick (coop_cmd's numbering) of epoch tick 0
uint8_t*  g_game = nullptr;             // the epoch's RHGame
uint32_t  g_loadSerial = 0;             // Sync::LastLoad's serial when it began
// the attempt
bool      g_firstDone = false;          // the first attempt of tick g_firstTick happened: its frame is closed
uint32_t  g_firstTick = 0;
uint32_t  g_gateAttempt = 0;            // Tick::Info::attempt of the last Attempt()
uint8_t   g_gateKind = 0;               // LsGate of it
uint32_t  g_gateWaitMs = 0;
int32_t   g_gateAhead = 0;
uint8_t   g_gateMask = 0;
bool      g_runPending = false;         // Attempt() said Run; Complete() follows the engine's tick
bool      g_inBurst = false;            // the tick runs from the catch-up loop (no frame before it in this pass)
bool      g_framedSinceTick = true;     // RHGame::Run drew a frame since the last tick
double    g_lastPulse = 0.0;

// this instance's transport window (Net::SetFrameWindow): set after Attempt() before sending, after Complete(), after
// BeginEpoch / EndEpoch, parked before Join (docs\coop\WP-20.md §6 item 1)
bool      g_winSet = false;
uint16_t  g_winEpoch = 0;
uint32_t  g_winFirst = 0;
uint16_t  g_winSpan = 0;

// the local frames closed: the players' command numbers (coop_cmd's seq) and the tick that closed them - the core
// carries only the command bytes; the numbers go into the execution log, and "a newer command is on the way" needs them
struct LocalFrame {
    bool     used;
    uint32_t frame;                     // epoch tick it runs at
    uint32_t closedAt;                  // level tick that closed it
    uint8_t  nEv, nCtl;
    uint32_t evSeq[kMaxEvents];
    uint8_t  evMove[kMaxEvents];        // 1.4.2: a plain pointer move (category 1 subtype 1) - AlignLive does not wait for it
    uint32_t ctlSeq[kMaxCtl];
};
LocalFrame g_local[kLocalRing];
uint32_t   g_remoteSeq[kMaxPlayers];

// the virtual peer (test): player 1, a second core in this process
Lockstep* g_peerLs = nullptr;
bool      g_peerOn = false;             // a player of the running epoch
int       g_peerMode = P_OFF;           // of the running epoch
volatile LONG g_peerModeNext = P_OFF;   // for the next epoch (verb / SHERWOODFIX_COOP_PEER)
char      g_refName[32] = {}, g_refTag[32] = {};     // (g_lock)
uint64_t* g_ref = nullptr;              // the reference run's lockstep hash per epoch tick
uint8_t*  g_refOk = nullptr;
uint32_t  g_refCount = 0;
double    g_peerDue = 0.0;              // ref mode: when its next tick is due (ms)
bool      g_peerFrozen = false;
double    g_peerFrozenUntil = 0.0;
bool      g_pwinSet = false;
uint16_t  g_pwinEpoch = 0;
uint32_t  g_pwinFirst = 0;
uint16_t  g_pwinSpan = 0;
uint32_t  g_peerTicks = 0, g_peerRefUsed = 0, g_peerEchoUsed = 0, g_peerWaitHash = 0;
volatile LONG g_freezeReq = 0;          // ms
volatile LONG g_lagMs = 0;
volatile LONG g_injectReq = -1;         // an epoch tick
bool      g_injectArmed = false;
uint32_t  g_injectTick = 0;

// the in-memory wire of the virtual peer: INPUT payloads with the time they may be polled
struct WireMsg { double due; uint32_t len; uint8_t data[kInputMaxLen]; };
WireMsg*  g_toPeer = nullptr;
int       g_toPeerHead = 0, g_toPeerCount = 0;
WireMsg*  g_toUs = nullptr;
int       g_toUsHead = 0, g_toUsCount = 0;

// requests of the verbs (g_lock)
LONG      g_delayReqD = -1;             // SET_DELAY wanted ...
LONG      g_delayReqAt = -1;            // ... carried by the frame of this epoch tick (or the first one after it)
volatile LONG g_burstK = 0;             // test: extra ticks without a frame per loop pass
volatile LONG g_burstPasses = 0;        // ... for so many passes (0 = until "co ls burst 0")

struct Stats {
    uint32_t epochs, ticks, held, netHeld, waitAttempts, noEpochAttempts, burstForced, burstCatchUp, burstHeld, noFrameTicks,
             closes, closesEmpty, eventsIn, ctlIn, addFail, decodeFail, sent, linkDrops, stale, wireFull, rejected, ignored,
             peerRejected, peerIgnored, hashNoLight, deepMixed, deepFail, delayRequests, injected, anomalies, noticeKinds[5],
             peerNoticeKinds[5];
    uint64_t bytesSent;
};
Stats     g_st;

// ---- the network (WP-21b) ---------------------------------------------------------------------------------------------
enum NetRole : int { NR_OFF = 0, NR_HOST = 1, NR_CLIENT = 2 };
enum PeerSt : uint8_t { PS_FREE = 0, PS_AUTHED, PS_WELCOMED, PS_LOST, PS_REJECTED };   // PS_REJECTED: REJECT sent, dropped at dropAt
enum NetReq : LONG { REQ_NONE = 0, REQ_HOST, REQ_JOIN, REQ_JOIN_BAD, REQ_LEAVE };
struct Peer {                           // the host's view of client slot s
    uint8_t  st;
    bool     ready;                     // a SYNC_READY not used by an epoch yet
    uint32_t readySerial, fileSize, fileCrc, h0Tick;
    uint64_t core, camera, total;
    uint16_t lastEpoch;
    double   since;                     // PS_AUTHED: since when (HELLO deadline)
    double   dropAt;                    // PS_REJECTED: the link is dropped then, unless the client left after the REJECT
    uint8_t  dropDetail;
    bool     returned;                  // WP-22: back on a new connection (PeerRestored) - his SYNC is a return
    uint32_t abortedCore;               // the last H0 refused (one log line per H0)
    char     name[32];
    char     file[28];
};
struct Ident {                          // who this machine is (HELLO); computed once, at the first start of the network
    bool     done;
    uint32_t buildCrc, buildSize;
    uint16_t x87;
    char     cpu[48];
    uint8_t  hello[kHelloLen];          // this machine's HELLO (protocol 2) without the epoch and the name - WP-21c
    uint64_t digest;                    // IdentityDigest(hello): the hard part in one number (WELCOME carries the host's)
};
struct NetCount {
    uint32_t polled, msgs, inputs, hellos, welcomes, rejects, readies, gos, aborts, parks, sendFail, rejectedFrames, inputsIgnored,
             lost, restored, joinFails, fatal, refusedGo, dropped, validDrops, orderDrops, relayIgnored, execDrops;
};
Net*      g_net = nullptr;              // made on the first "co host" / "co join"; Shutdown() and reused - never deleted
int       g_role = NR_OFF;              // while the transport runs
uint8_t   g_me = 0;                     // this machine's player number (a client: from Joined)
bool      g_joined = false;             // client: authenticated (Joined / LinkRestored)
bool      g_welcomed = false;           // client: WELCOME came
bool      g_everLost = false;           // client: the link was lost at least once
uint8_t   g_hostD0 = 0;
uint16_t  g_hostDeep = 0;
char      g_hostName[32] = {};
uint32_t  g_readySerial = 0;            // client: the load whose SYNC_READY went out (0 = none)
uint8_t   g_goHeld[kSyncGoLen];         // client: a SYNC_GO that cannot be applied yet - nothing after it is polled
bool      g_goHeldValid = false;
// WP-22: the SYNC. Host: the file of its last load goes to the clients (SYNC_BEGIN + FILE_*), each loads it and answers
// SYNC_READY with H0; the epoch begins (SYNC_GO / PARK) when every client offered is decided. Client: the file stored as
// "CoopSync" in the co-op save folder and loaded; SYNC_READY once per SYNC.
struct HostSync {
    uint32_t serial;                    // the host's load whose file was offered (0 = none yet)
    uint32_t usedSerial;                // the load the last epoch began from - an epoch never begins twice from one load
    uint8_t  reason;                    // SR_* of the next offer (the trigger), 0 = the host's own load
    bool     resyncAsked;               // Sync::RequestResync() asked, its load not there yet
    double   askedMs;                   // when the trigger came (the SYNC's duration)
    double   offeredMs;
    uint8_t* data;                      // the offered file (kept for a client that joins meanwhile, and the retry)
    uint32_t size, crc, level, cap;
    uint32_t done, aborts, retries, parks, timeouts, alone, divResyncs, readFails;
    double   lastMs, maxMs;             // the last / longest SYNC: trigger -> SYNC_GO
    double   divWindowMs;               // divergence resyncs: at most kMaxDivResyncs per kDivWindowMs
    uint32_t divInWindow;
};
HostSync  g_hs = {};
uint32_t  g_syncNo = 0;                 // host: the last sync id given
struct PeerSync {                       // host: client s in the SYNC
    uint32_t id;                        // the sync id offered to it (0 = none)
    bool     offered, decided, member;
    uint8_t  retries;
    uint8_t  status;
};
PeerSync  g_ps[kMaxPlayers] = {};
// WP-41: the players' STATUS (what each does: reading a window of the level, the host chooses / goes on) - game thread
uint8_t   g_peerStatus[kMaxPlayers] = {};   // the last STATUS kind of each player (a client: index 0 = the host)
uint8_t   g_myStatus = 0;                   // this machine's, as last sent
uint16_t  g_hostStoryClose = 0;             // client: the host's [Coop] StoryClose (seconds) from its STATUS
bool      g_earlyOffer = false;             // host: the last offer went out before its own PostInitialize (WP-41)
uint32_t  g_deferred = 0, g_earlyOffers = 0;
struct ClientSync {
    bool     pending;                   // a SYNC_BEGIN came; its epoch has not begun
    bool     fileOk, readySent, loadAsked;
    uint32_t id, level, size, crc, v1C;
    uint8_t  reason, flags, v53, status;
    uint32_t loadSerialBefore;          // Sync::LastLoad's serial when the file was stored: the SYNC's load is a later one
    double   beginMs, fileMs, loadMs;
    uint32_t begins, files, fileRefused, readies, epochs;
    double   lastMs, maxMs;             // SYNC_BEGIN -> the epoch begun
    bool     h0Bad;                     // test (co sync h0bad): the next SYNC_READY carries a wrong H0
};
ClientSync g_cs = {};
// WP-LAN-2: no silent SYNC stall - the last SYNC that failed and why, for the status line on both screens (coop_lan via
// GetLanState; the mod's language, ASCII upper case - the panel's font). "" = none; cleared by an epoch with the others and by the
// next SYNC (host: a new load's offer; client: SYNC_BEGIN). Game thread.
char      g_syncFail[112] = {};
void NoteSyncFail(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(g_syncFail, sizeof(g_syncFail), fmt, ap);
    va_end(ap);
    Logger::Warn("Coop: session - the status line: the SYNC failed - %s.", g_syncFail);
}
// SYNC_READY's status (host: what the client said) / SYNC_ABORT's reason (client: what the host said)
const char* ReadyStatusText(uint8_t st) {
    switch (st) {
        case RS_FILE:  return Lang::T("PLIK STANU DOTARL USZKODZONY", "THE STATE FILE ARRIVED DAMAGED");
        case RS_STORE: return Lang::T("NIE MOZNA ZAPISAC PLIKU STANU", "THE STATE FILE COULD NOT BE SAVED");
        case RS_LOAD:  return Lang::T("GRA NIE WCZYTALA STANU", "THE GAME DID NOT LOAD THE STATE");
        case RS_H0:    return Lang::T("BRAK HASZU H0 PO WCZYTANIU", "NO H0 HASH AFTER THE LOAD");
        default:       return Lang::T("INNY STAN PO WCZYTANIU (H0)", "DIFFERENT STATE AFTER THE LOAD (H0)");
    }
}
const char* AbortReasonText(uint8_t r) {
    switch (r) {
        case SA_H0:      return Lang::T("INNY STAN NIZ U GOSPODARZA (H0)", "NOT THE SAME STATE AS THE HOST (H0)");
        case SA_CLIENT:  return Lang::T("TEN KOMPUTER NIE WCZYTAL STANU", "THIS COMPUTER DID NOT LOAD THE STATE");
        case SA_TIMEOUT: return Lang::T("BRAK ODPOWIEDZI W 90 S", "NO ANSWER IN 90 S");
        default:         return Lang::T("GOSPODARZ NIE MA HASZU H0", "THE HOST HAS NO H0 HASH");
    }
}
volatile LONG g_syncNowReq = 0;         // host: "co sync now"
volatile LONG g_corruptSeedReq = 0;     // test: "co corrupt seed" - the shared generator flipped before the next tick
volatile LONG g_h0BadReq = 0;           // test: "co sync h0bad"
uint32_t  g_epochMisBase = 0;           // hashMismatches of the core when the running epoch began
LsStats   g_epochBase{};                // LAN5: the core's counters (they count the whole session) when the running epoch began
constexpr double kSyncTimeoutMs = 90000.0;
constexpr int    kMaxDivResyncs = 5;
constexpr double kDivWindowMs = 120000.0;
uint8_t*  g_holdGame = nullptr;         // the RHGame whose tick 0 stage 260 holds for the network
Peer      g_peer[kMaxPlayers];
bool      g_listening = false;
uint32_t  g_waitSig = 0;                // the host's "waiting for ..." line: logged when this signature changes
bool      g_stopReq = false;            // the transport ended for good (Fatal, REJECT, JoinFailed, Left): stop it in the pulse
char      g_stopWhy[160] = {};
char      g_netEnd[200] = "-";          // the last reason the network ended (co net)
// WP-LAN-1: how the network ended last (coop_lan's status line and its retry rule) - the events set the "next" pair, NetStop
// moves it into the last end
int       g_endKindNext = 4, g_endKind = 0;
unsigned  g_endReasonNext = 0, g_endReason = 0, g_netEnds = 0;
bool      g_holdForPlayer = false;      // host: the first epoch waits for a client (SetHoldForPlayer)
uint32_t  g_holdLogged = 0;             // the load whose hold was logged
// WP-43 (docs\coop\WP-43-44.md): disconnects and returns. Host: a member of the running epoch who LEFT (BYE, kicked) - the
// epoch goes on without him at once (a SYNC from the host's state: a new epoch of the others, his heroes free); whose link
// was LOST - after kLostGraceMs, unless he is back; his place waits for the return (the transport, 120 s) and a return is a
// SYNC with him (the place's token - also from a restarted process: the client's saved ticket). Client: the host's BYE =
// the session ended; a link to the host lost for kHostGoneMs = the session ended too (the epochs go on alone, locally).
constexpr double kLostGraceMs = 3000.0;
constexpr double kHostGoneMs = 15000.0;
constexpr double kGoneShownMs = 15000.0;    // the host's line names who left / came back this long
struct Gone { bool pending; double lostMs; };
Gone      g_gone[kMaxPlayers] = {};     // host: a lost member's grace
char      g_goneName[24] = {};          // host: the last player who left / was lost / came back
int       g_goneKind = 0;               // 1 left, 2 link lost (his place waits), 3 back, 4 did not come back (place free)
double    g_goneMs = 0.0;
uint32_t  g_wentOn = 0;                 // host: epochs that went on without a player
double    g_hostLostMs = 0.0;           // client: the link to the host lost since (0 = not lost)
int       g_hostEnded = 0;              // client: the network ended because the host did: 1 its BYE, 2 its link did not come back
uint32_t  g_ticketSaves = 0, g_ticketUses = 0;
// WP-44: co-op never networks from a process with administrator rights as the HOST; a client only with [Coop] AllowElevated=1
bool      g_fakeElevated = false;       // test: SHERWOODFIX_COOP_FAKEELEVATED=1 - this process counts as elevated (Elevated())
bool      g_elevRefused = false;        // the network was refused for it (sticky: the status line says how to start)
double    g_lastNetPoll = 0.0, g_lastNetDesc = 0.0;
NetCount  g_nc;
Ident     g_id;
volatile LONG g_netReq = REQ_NONE;      // verbs -> game thread
char      g_reqAddr[128] = {};          // (g_lock) co join ADDR
volatile LONG g_lagReqMean = -1, g_lagReqJitter = 0, g_netFreezeReq = 0;
char      g_netDesc[2000] = "net role=off";   // "co net" (g_lock)
// WP-21c: protocol errors found while a tick runs (Valid::OnExecute in the command stage) - acted on in the pulse
volatile LONG g_execDropMask = 0;       // host: players to drop
volatile LONG g_execDropReason = 0;
// WP-21c: D from the measured RTT (docs\COOP_PLAN.md §3.4) - the host, once a second in an epoch: per client the last 8
// RTT samples of the transport; RTT = their median, jitter = the mean deviation from it without the largest sample (one
// stall or freeze is no latency); D = ceil((RTT + 2 jitter) / tick) + 1 within [D0, 15]; raised at once, lowered after 10
// seconds of a lower value; "co ls delay" (a manual D) switches it off, "co ls autodelay on|off"
struct RttHist { uint32_t s[8]; int n, pos; };
RttHist   g_rtt[kMaxPlayers];
bool      g_autoDelay = true;
double    g_lastAutoDelay = 0.0;
int       g_lowerVotes = 0;
uint32_t  g_autoChanges = 0;
uint32_t  g_autoRtt = 0, g_autoJitter = 0, g_autoTarget = 0;
// "co corrupt" (test): a raw garbage block, or one event that skips the sender's check, into the next frame closed
volatile LONG g_corruptRaw = 0;
bool      g_corruptEvPending = false;   // (g_lock)
CmdProto::CmdEvent g_corruptEv;

// the test session's file coop_<s>_<tag>_ls.txt
FILE*     g_lsFile = nullptr;
char      g_lsName[32] = {}, g_lsTag[32] = {};
uint32_t  g_lsLines = 0;

char      g_desc[1400] = "ls not installed";  // "co ls" (g_lock)

// ---- helpers ------------------------------------------------------------------------------------------------------
double NowMs() {
    if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * 1000.0 / static_cast<double>(g_qpf.QuadPart);
}

void NoteLimited(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Warn("Coop: session - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

void LsLine(const char* fmt, ...) {
    if (!g_lsFile) return;
    va_list args;
    va_start(args, fmt);
    std::vfprintf(g_lsFile, fmt, args);
    va_end(args);
    ++g_lsLines;
}

bool ValidName(const char* s) {
    if (!s[0] || std::strlen(s) > 24) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) return false;
    }
    return true;
}

const char* PeerModeName(int m) { return m == P_ECHO ? "echo" : (m == P_REF ? "ref" : "off"); }
const char* RoleName(int r) { return r == NR_HOST ? "host" : (r == NR_CLIENT ? "client" : "off"); }

void MaskText(uint8_t mask, char* out, size_t size) {
    size_t pos = 0;
    out[0] = 0;
    for (int p = 0; p < kMaxPlayers && pos + 4 < size; ++p) {
        if (mask & (1u << p)) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, pos ? ",%d" : "%d", p));
    }
    if (!pos) std::snprintf(out, size, "-");
}

// a name from the wire: printable ASCII only, always terminated
void CopyName(char* dst, size_t size, const uint8_t* src, size_t n) {
    size_t k = 0;
    for (; k < n && k + 1 < size && src[k]; ++k) dst[k] = (src[k] >= 0x20 && src[k] < 0x7F) ? static_cast<char>(src[k]) : '?';
    dst[k] = 0;
}

// The test session's file: open while coop_hash runs a session (co rec / co play), named like its files. `tick` = the
// epoch tick just completed.
void LsSync(uint32_t tick, uint32_t* sessionTick) {
    char name[32] = {}, tag[32] = {};
    uint32_t st = 0;
    const bool on = Hash::Session(name, sizeof(name), tag, sizeof(tag), &st);
    if (sessionTick) *sessionTick = on ? st : 0;
    if (g_lsFile && (!on || std::strcmp(name, g_lsName) || std::strcmp(tag, g_lsTag))) {
        std::fprintf(g_lsFile, "# end lines=%u\n", g_lsLines);
        std::fclose(g_lsFile);
        g_lsFile = nullptr;
    }
    if (!on || g_lsFile || !ValidName(name) || !ValidName(tag)) return;
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%scoop_%s_%s_ls.txt", Hash::OutDir(), name, tag);
    g_lsFile = _fsopen(path, "w", _SH_DENYNO);
    if (!g_lsFile) return;
    std::snprintf(g_lsName, sizeof(g_lsName), "%s", name);
    std::snprintf(g_lsTag, sizeof(g_lsTag), "%s", tag);
    g_lsLines = 0;
    char players[16];
    MaskText(g_ls->Members(), players, sizeof(players));
    std::fprintf(g_lsFile, "# coop_session '%s' tag %s: epoch %u (players %s, D0=%u, local %u, network %s), epoch tick 0 = level tick %u; "
                           "session tick %u = epoch tick %u; peer %s%s%s%s; the core of the full hash mixed in every %u ticks; tick %u ms\n",
                 name, tag, g_epochNo, players, g_epochD0, g_ls->LocalPlayer(), RoleName(g_role), g_base, st, tick, PeerModeName(g_peerMode),
                 g_peerMode == P_REF ? " (" : "", g_peerMode == P_REF ? g_refName : "", g_peerMode == P_REF ? ")" : "",
                 g_role != NR_OFF ? static_cast<unsigned>(g_epochDeep) : static_cast<unsigned>(g_deepEvery), Coop::TickMs());
    std::fprintf(g_lsFile, "# <epoch tick> <lockstep hash> light= core= lt=<level tick> st=<session tick> D=<delay after the tick> w=<ms "
                           "waited> a=<ahead> nf=<1: no frame drawn since the tick before> b=<1: a catch-up / burst tick> cu=<hint CatchUp>\n");
}

void NetPump(int budget);
void AskResync(uint8_t reason, const char* why);
void HostWelcomed(int s, bool returned);
void DivergenceResync(const char* why);
struct CoreDiv { bool on; uint32_t tick, mis; };
CoreDiv   g_coreDiv = {};                 // host: a divergence at a core tick, the light hash to decide
uint32_t  g_coreOnly = 0;               // host: divergences of the core alone (no SYNC)
struct Peer;
const char* PeerStName(const Peer& p);
uint8_t   g_lastD = 0;                  // D at the end of the last epoch: D0 of the next one (§3.5)

// ---- WP-LAN-3: heal and capture a divergence (part of WP-42; docs\coop\WP-LAN-3.md §1) ---------------------------------
// Every machine keeps the last kCapRing ticks: the commands as executed (player, S/E, code, length, bytes) and the hashes
// (light, the lockstep's, the core where mixed in). At the first differing tick of an epoch (Lockstep::PollMismatch -
// every one, the notice comes once) it writes <work>\coop_div_e<epoch>_t<first>_p<player>_ring.txt with the ring and the
// parts of the last full hash (slot 0: per element / sub-serializer / field), and the full hash of epoch tick
// censusTick (the same tick on every machine: ((first + 40) / N + 1) * N) writes its census of every raw block into
// ..._census.txt. The host's SYNC waits for that tick + D + 2 (the client has run it then), then heals from its state.
constexpr int      kCapRing = 256;
constexpr int      kCapCmdBytes = 160;
constexpr uint32_t kCapFilesMax = 6;          // captures per run of the game (a census is a few MB)
constexpr uint32_t kCapNone = 0xFFFFFFFFu;
struct CapTick {
    uint16_t epoch;
    uint32_t T, cmdT, level;
    uint64_t light, h, core;
    uint8_t  coreOk, items, cut, nb;
    uint8_t  cmd[kCapCmdBytes];
};
CapTick   g_cap[kCapRing];
struct CapState {
    bool     seen;                          // the first differing tick of this epoch handled
    bool     file;                          // ... and its ring file written
    uint32_t first, censusTick;
    uint32_t misLight, misCore;             // differing ticks of this epoch
    char     stem[MAX_PATH];
};
CapState  g_capSt = {};
uint32_t  g_capFiles = 0;
struct DivPend { bool on; char why[96]; };
DivPend   g_divPend = {};                   // host: the divergence's SYNC, due after the census tick
uint32_t  g_coreSyncLevel = 0;              // host: the level whose core-only divergence had its one SYNC (0 = none)
uint32_t  g_lastEpochLevel = 0;
uint32_t  g_coreSyncs = 0, g_coreNoSync = 0;
volatile LONG g_corruptCoreReq = 0;         // test: "co corrupt core"

void CapCommands(uint32_t T, uint32_t level, const LsItem* items, size_t count) {
    CapTick& c = g_cap[T % kCapRing];
    c.cmdT = T;
    c.level = level;
    c.items = static_cast<uint8_t>(count > 255 ? 255 : count);
    c.cut = 0;
    size_t k = 0;
    for (size_t i = 0; i < count; ++i) {
        const LsItem& it = items[i];
        if (k + 4u + it.len > sizeof(c.cmd)) { c.cut = 1; break; }
        c.cmd[k++] = it.player;
        c.cmd[k++] = it.kind == LsItemKind::Session ? 'S' : 'E';
        c.cmd[k++] = it.code;
        c.cmd[k++] = it.len;
        if (it.len && it.data) std::memcpy(c.cmd + k, it.data, it.len);
        k += it.len;
    }
    c.nb = static_cast<uint8_t>(k);
}

void CapHashes(uint32_t T, uint32_t level, uint64_t light, uint64_t h, uint64_t core, bool coreOk) {
    CapTick& c = g_cap[T % kCapRing];
    if (c.cmdT != T || c.epoch != g_epochNo) { c.items = 0; c.nb = 0; c.cut = 0; if (c.cmdT != T) c.cmdT = kCapNone; }
    c.epoch = g_epochNo;
    c.T = T;
    c.level = level;
    c.light = light;
    c.h = h;
    c.core = core;
    c.coreOk = coreOk ? 1 : 0;
}

// the ring file of this machine (both roles); nowT = the epoch tick just completed
void CapWrite(uint32_t first, uint32_t nowT) {
    g_capSt.file = false;
    g_capSt.censusTick = kCapNone;
    if (g_capFiles >= kCapFilesMax || !Coop::WorkDir()[0]) {
        Logger::Warn("Coop: session - divergence capture: none (%s).", g_capFiles >= kCapFilesMax ? "6 in this run already" : "no work folder");
        return;
    }
    ++g_capFiles;
    std::snprintf(g_capSt.stem, sizeof(g_capSt.stem), "%scoop_div_e%u_t%u_p%u", Coop::WorkDir(), g_epochNo, first, g_ls->LocalPlayer());
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%s_ring.txt", g_capSt.stem);
    FILE* f = _fsopen(path, "w", _SH_DENYNO);
    if (!f) { Logger::Warn("Coop: session - divergence capture: %s cannot be written.", path); return; }
    const uint32_t N = g_epochDeep;
    if (N > 0 && g_capFiles <= 3) g_capSt.censusTick = ((first + 40u) / N + 1u) * N;    // a census (~6 MB) for the first 3 only
    const char* leaf = std::strrchr(g_capSt.stem, '\\');
    leaf = leaf ? leaf + 1 : g_capSt.stem;
    char players[16];
    MaskText(g_ls->Members(), players, sizeof(players));
    std::fprintf(f, "# SherwoodFix co-op divergence capture (WP-LAN-3): %s, player %u, epoch %u (players %s), D=%u, N=%u (the core of the "
                    "full hash in the lockstep hash every N ticks), epoch tick 0 = level tick %u\n", RoleName(g_role), g_ls->LocalPlayer(),
                 g_epochNo, players, g_ls->Delay(), N, g_base);
    std::fprintf(f, "# first differing epoch tick %u (level %u, %s), seen after epoch tick %u; the census of epoch tick %s%u goes to %s_census.txt\n",
                 first, g_base + first, (N > 1 && (first % N) == 0) ? "a core tick" : "a light tick", nowT, g_capSt.censusTick == kCapNone ? "- " : "",
                 g_capSt.censusTick == kCapNone ? 0u : g_capSt.censusTick, leaf);
    std::fprintf(f, "# T <epoch tick> lt=<level tick> light=<light hash> h=<lockstep hash> core=<core|-> n=<commands> : <player> <S|E> <code> <len> <bytes> | ...\n");
    const uint32_t from = nowT + 1 > static_cast<uint32_t>(kCapRing) ? nowT + 1 - kCapRing : 0;
    uint32_t lines = 0;
    for (uint32_t T = from; T <= nowT; ++T) {
        const CapTick& c = g_cap[T % kCapRing];
        if (c.epoch != g_epochNo || c.T != T) continue;
        char core[20];
        if (c.coreOk) std::snprintf(core, sizeof(core), "%016llX", static_cast<unsigned long long>(c.core));
        else std::snprintf(core, sizeof(core), "-");
        std::fprintf(f, "T %u lt=%u light=%016llX h=%016llX core=%s n=%s%u%s :", T, c.level, static_cast<unsigned long long>(c.light),
                     static_cast<unsigned long long>(c.h), core, c.cmdT == kCapNone ? "?" : "", c.items, c.cut ? " cut" : "");
        for (size_t k = 0; k + 4 <= c.nb;) {
            const uint8_t len = c.cmd[k + 3];
            std::fprintf(f, " %u %c %u %u ", c.cmd[k], c.cmd[k + 1], c.cmd[k + 2], len);
            for (uint8_t i = 0; i < len && k + 4 + i < c.nb; ++i) std::fprintf(f, "%02X", c.cmd[k + 4 + i]);
            std::fputs(" |", f);
            k += 4u + len;
        }
        std::fputs(T == first ? "  <<< FIRST DIFF\n" : "\n", f);
        ++lines;
    }
    const int parts = Hash::ExportParts(0, f);
    std::fclose(f);
    g_capSt.file = true;
    Logger::Warn("Coop: session - divergence capture: %s (%u ticks, %d parts of the last full hash); the census of epoch tick %u -> %s_census.txt.",
                 path, lines, parts, g_capSt.censusTick == kCapNone ? 0u : g_capSt.censusTick, g_capSt.stem);
}

// host: the divergence's SYNC - due once the census tick has run here and at the client (else at once)
void ScheduleDivResync(const char* why) {
    if (g_role != NR_HOST || g_divPend.on || g_hs.resyncAsked) return;
    g_divPend.on = true;
    std::snprintf(g_divPend.why, sizeof(g_divPend.why), "%s", why);
}

// ---- the transport window and the frames ----------------------------------------------------------------------------
void SetOurWindow() {
    const LsWindow w = g_ls->Window();
    g_winSet = true;
    g_winEpoch = w.epoch;
    g_winFirst = w.first;
    g_winSpan = w.span;
    if (g_net) g_net->SetFrameWindow(w.epoch, w.first, w.span);
}

void SetPeerWindow() {
    if (!g_peerLs) return;
    const LsWindow w = g_peerLs->Window();
    g_pwinSet = true;
    g_pwinEpoch = w.epoch;
    g_pwinFirst = w.first;
    g_pwinSpan = w.span;
}

void Push(WireMsg* q, int& head, int& count, const uint8_t* p, size_t n) {
    if (!q) return;
    if (count >= kWire || n > kInputMaxLen) {
        NoteLimited(g_st.wireFull, 5, "the wire to the %s is full (%d messages) - an INPUT dropped (the link would break).",
                    q == g_toPeer ? "peer" : "host", count);
        return;
    }
    WireMsg& m = q[(head + count) % kWire];
    m.due = NowMs() + static_cast<double>(g_lagMs);
    m.len = static_cast<uint32_t>(n);
    std::memcpy(m.data, p, n);
    ++count;
}

// What the attempt / Complete closed goes out: with the network to every other member of the epoch (the host) or to
// the host (a client) - the transport's window was set before (SetOurWindow); alone to the virtual peer's wire.
void SendOurs() {
    const uint8_t* p = nullptr;
    size_t n = 0;
    while (g_ls->NextOutgoing(p, n)) {
        ++g_st.sent;
        g_st.bytesSent += n;
        if (g_role == NR_HOST) {
            const uint8_t members = g_ls->Members();
            for (int s = 1; s < kMaxPlayers; ++s) {
                if (!(members & (1u << s))) continue;
                const NetResult r = g_net->Send(s, T_INPUT, p, n);
                if (r != NetResult::Ok) NoteLimited(g_nc.sendFail, 10, "INPUT (%u bytes) to player %d not queued: %s.", static_cast<unsigned>(n), s,
                                                    Net::ResultText(r));
            }
        } else if (g_role == NR_CLIENT) {
            const NetResult r = g_net->Send(0, T_INPUT, p, n);
            if (r != NetResult::Ok) NoteLimited(g_nc.sendFail, 10, "INPUT (%u bytes) to the host not queued: %s.", static_cast<unsigned>(n),
                                                Net::ResultText(r));
        } else if (g_peerOn) {
            Push(g_toPeer, g_toPeerHead, g_toPeerCount, p, n);
        }
    }
}

void SendPeer() {
    const uint8_t* p = nullptr;
    size_t n = 0;
    while (g_peerLs->NextOutgoing(p, n)) Push(g_toUs, g_toUsHead, g_toUsCount, p, n);
}

// what coop_net does with a windowed message at the receiver's Poll (NetProto::CheckFrameWindow)
bool WindowOk(bool set, uint16_t ep, uint32_t first, uint16_t span, const WireMsg& m, const char* who) {
    if (m.len < NetProto::kWindowedHeader) {
        NoteLimited(g_st.linkDrops, 10, "%s: an INPUT of %u bytes - the transport would drop the link.", who, m.len);
        return false;
    }
    const uint16_t e = static_cast<uint16_t>(Get16(m.data));
    const uint32_t f = Get32(m.data + 2);
    const NetProto::WindowVerdict v = NetProto::CheckFrameWindow(set, ep, first, span, e, f);
    if (v == NetProto::WindowVerdict::Ok) return true;
    if (v == NetProto::WindowVerdict::Stale) { ++g_st.stale; return false; }
    static const char* kWhy[] = { "ok", "stale", "a newer epoch", "below the window", "beyond the window", "no window" };
    NoteLimited(g_st.linkDrops, 10, "%s: INPUT epoch %u frame %u against the frame window epoch %u, %u..%u: %s - the transport would drop the link.",
                who, e, f, ep, first, first + span, kWhy[static_cast<int>(v) < 6 ? static_cast<int>(v) : 0]);
    return false;
}

void DeliverToUs() {
    if (!g_toUs || !g_ls->InEpoch()) return;
    const double now = NowMs();
    while (g_toUsCount > 0) {
        WireMsg& m = g_toUs[g_toUsHead];
        if (m.due > now) break;
        if (WindowOk(g_winSet, g_winEpoch, g_winFirst, g_winSpan, m, "this instance")) {
            LsInputInfo info;
            const LsInput r = g_ls->OnInput(m.data, m.len, 1, &info);      // the host: the slot of the connection = player 1
            if (r == LsInput::Rejected) {
                NoteLimited(g_st.rejected, 10, "this instance REJECTED the peer's frame %u (epoch %u): %s / %s - the session would drop the link.",
                            info.frame, info.epoch, Lockstep::ErrorText(info.error), InputErrText(info.parse));
            } else if (r == LsInput::Ignored) {
                ++g_st.ignored;
            }
        }
        g_toUsHead = (g_toUsHead + 1) % kWire;
        --g_toUsCount;
    }
}

void DeliverToPeer() {
    if (!g_toPeer || !g_peerOn) return;
    const double now = NowMs();
    while (g_toPeerCount > 0) {
        WireMsg& m = g_toPeer[g_toPeerHead];
        if (m.due > now) break;
        if (WindowOk(g_pwinSet, g_pwinEpoch, g_pwinFirst, g_pwinSpan, m, "the peer")) {
            LsInputInfo info;
            const LsInput r = g_peerLs->OnInput(m.data, m.len, 0, &info);   // a client: everything comes from the host
            if (r == LsInput::Rejected) {
                NoteLimited(g_st.peerRejected, 10, "the peer REJECTED this instance's frame %u (epoch %u): %s / %s - the session would drop the link.",
                            info.frame, info.epoch, Lockstep::ErrorText(info.error), InputErrText(info.parse));
            } else if (r == LsInput::Ignored) {
                ++g_st.peerIgnored;
            }
        }
        g_toPeerHead = (g_toPeerHead + 1) % kWire;
        --g_toPeerCount;
    }
}

void ClearWire() {
    g_toPeerHead = g_toPeerCount = 0;
    g_toUsHead = g_toUsCount = 0;
}

// ---- notices --------------------------------------------------------------------------------------------------------
void Notice(bool peer, const LsNotice& n) {
    char me[48];
    if (peer) std::snprintf(me, sizeof(me), "the virtual peer (player 1)");
    else std::snprintf(me, sizeof(me), "this instance (player %u)", g_ls->LocalPlayer());
    const char* who = me;
    const uint32_t level = g_base + n.tick;
    char players[16];
    MaskText(n.players, players, sizeof(players));
    char text[420];
    bool warn = false;
    switch (n.kind) {
        case LsNoticeKind::Stall:
            std::snprintf(text, sizeof(text), "%s: Stall - epoch tick %u (level %u) has waited %u ms for the frame of player(s) %s", who,
                          n.tick, level, n.ms, players);
            warn = true;
            break;
        case LsNoticeKind::StallTimeout:
            std::snprintf(text, sizeof(text), "%s: StallTimeout - epoch tick %u (level %u) has waited %u ms for player(s) %s (the session "
                          "decides: WP-43; today it waits on)", who, n.tick, level, n.ms, players);
            warn = true;
            break;
        case LsNoticeKind::StallEnd:
            std::snprintf(text, sizeof(text), "%s: StallEnd - epoch tick %u (level %u) ran after %u ms of waiting", who, n.tick, level, n.ms);
            break;
        case LsNoticeKind::Divergence: {
            uint32_t first = 0;
            uint8_t fp = 0;
            const Lockstep* ls = peer ? g_peerLs : g_ls;
            const bool any = ls && ls->FirstDivergence(first, fp);
            std::snprintf(text, sizeof(text), "%s: DIVERGENCE - the hash of epoch tick %u (level %u) differs from player(s) %s: local %016llX, "
                          "remote %016llX; the first differing tick known %s%u", who, n.tick, level, players,
                          static_cast<unsigned long long>(n.local), static_cast<unsigned long long>(n.remote), any ? "" : "?", any ? first : 0u);
            warn = true;
            break;
        }
        case LsNoticeKind::DelayChanged:
            std::snprintf(text, sizeof(text), "%s: DelayChanged - SET_DELAY carried by frame %u (level %u): D %u -> %u, from tick %u on the "
                          "frames close as T + %u", who, n.tick, level, n.oldDelay, n.newDelay, n.tick + 1, n.newDelay);
            break;
    }
    const int k = static_cast<int>(n.kind);
    if (k >= 0 && k < 5) ++(peer ? g_st.peerNoticeKinds[k] : g_st.noticeKinds[k]);
    if (warn) Logger::Warn("Coop: session - %s.", text);
    else Logger::Info("Coop: session - %s.", text);
    if (g_lsFile) {
        LsLine("N %u %s %s\n", n.tick, peer ? "peer" : "self", text);
        std::fflush(g_lsFile);
    }
    // WP-22 (§4.3, §5.9): a divergence the host's core sees - a SYNC from the host's state (at most kMaxDivResyncs in
    // kDivWindowMs: a divergence that comes back after every SYNC is a bug to find, not to hide)
    if (!peer && n.kind == LsNoticeKind::Divergence && g_role == NR_HOST && g_ls->InEpoch() && g_epochDeep > 1 && (n.tick % g_epochDeep) == 0 &&
        !g_coreDiv.on) {
        // a tick that mixes the CORE of the full hash in: the light hash decides - a difference in the core alone
        // (bytes the full hash should not see: HE, docs\coop\WP-22.md §5) is reported, a SYNC follows only when the
        // light hash of a later tick differs too (StageAfter: CoreDivCheck)
        LsStats s;
        g_ls->GetStats(s);
        g_coreDiv.on = true;
        g_coreDiv.tick = n.tick;
        g_coreDiv.mis = s.hashMismatches;
        LsLine("E core-div tick=%u\n", n.tick);
        return;
    }
    // WP-LAN-3: the SYNC waits for the capture's census tick (StageAfter: CapAfterTick)
    if (!peer && n.kind == LsNoticeKind::Divergence && g_role == NR_HOST && g_ls->InEpoch()) ScheduleDivResync("a divergence");
}

// host: a divergence the light hash confirms - a SYNC (at most kMaxDivResyncs within kDivWindowMs)
void DivergenceResync(const char* why) {
    const double now = NowMs();
    if (now - g_hs.divWindowMs > kDivWindowMs) { g_hs.divWindowMs = now; g_hs.divInWindow = 0; }
    if (g_hs.divInWindow < static_cast<uint32_t>(kMaxDivResyncs)) {
        ++g_hs.divInWindow;
        ++g_hs.divResyncs;
        AskResync(SR_DIVERGENCE, why);
        if (g_hs.resyncAsked) Lan::Notice(Lang::T("ROZJAZD STANU - SYNCHRONIZUJE GRE", "OUT OF SYNC - SYNCING THE GAME"), 3500);    // WP-LAN-3: the client's line comes with SYNC_BEGIN
    } else {
        NoteLimited(g_st.anomalies, 5, "a divergence again - %d SYNCs for divergences within %.0f s already: no more (the session waits).",
                    kMaxDivResyncs, kDivWindowMs / 1000.0);
    }
}

// host, after every tick: a divergence first seen at a tick with the core (g_coreDiv) - when the next core tick comes, the
// light hashes compared since then decide: differing ones = the simulation diverged (SYNC); none = the core alone differs
void CoreDivCheck(uint32_t T) {
    if (!g_coreDiv.on || T + 1 < g_coreDiv.tick + g_epochDeep) return;
    g_coreDiv.on = false;
    LsStats s;
    g_ls->GetStats(s);
    const uint32_t light = s.hashMismatches - g_coreDiv.mis;
    if (light) {
        Logger::Warn("Coop: session - the divergence at epoch tick %u (a core tick) is confirmed by %u differing light hashes after it - SYNC.",
                     g_coreDiv.tick, light);
        ScheduleDivResync("a divergence (the light hash after a core tick)");
    } else if (g_coreSyncLevel != g_lastEpochLevel || !g_lastEpochLevel) {
        // WP-LAN-3 (LAN test 3, HB: the core alone from epoch tick 2625 on, never healed): ONE SYNC per level for the core
        // alone - a real difference the light hash does not see yet (the AI) is healed; bytes the full hash should not
        // see (HE's garbage, docs\coop\WP-22.md §5) come back after it and get no second one (no loop)
        ++g_coreOnly;
        ++g_coreSyncs;
        g_coreSyncLevel = g_lastEpochLevel ? g_lastEpochLevel : 1;
        Logger::Warn("Coop: session - the divergence at epoch tick %u is in the CORE of the full hash only (the light hashes of epoch ticks %u..%u "
                     "are equal) - ONE SYNC on this level (a second core-only one on it gets none; the capture's census shows the bytes).",
                     g_coreDiv.tick, g_coreDiv.tick + 1, T);
        LsLine("E core-only tick=%u sync=1\n", g_coreDiv.tick);
        ScheduleDivResync("a divergence of the core alone (one SYNC per level)");
    } else {
        ++g_coreOnly;
        ++g_coreNoSync;
        Logger::Warn("Coop: session - the divergence at epoch tick %u is in the CORE of the full hash only: the light hashes of epoch ticks %u..%u "
                     "are equal - no SYNC (this level had its core-only SYNC already: bytes the full hash should not see; the light hash "
                     "still heals any later divergence).", g_coreDiv.tick, g_coreDiv.tick + 1, T);
        LsLine("E core-only tick=%u sync=0\n", g_coreDiv.tick);
    }
}

// WP-LAN-3, after every tick (both roles): every differing tick - the capture at the first; the host heals a light one
// at any time of the epoch (the notice came once); the census armed for its tick; the SYNC when it is due
void CapAfterTick(uint32_t T) {
    uint32_t mt = 0;
    uint8_t mp = 0;
    while (g_ls->PollMismatch(mt, mp)) {
        const bool coreTick = g_epochDeep > 1 && (mt % g_epochDeep) == 0;
        if (coreTick) ++g_capSt.misCore;
        else ++g_capSt.misLight;
        if (!g_capSt.seen) {
            g_capSt.seen = true;
            uint32_t first = mt;
            uint8_t fp = 0;
            if (!g_ls->FirstDivergence(first, fp)) first = mt;
            g_capSt.first = first;
            CapWrite(first, T);
            if (g_role == NR_CLIENT) Lan::Notice(Lang::T("ROZJAZD STANU - ZAPISUJE DANE DIAGNOSTYCZNE", "OUT OF SYNC - SAVING DIAGNOSTIC DATA"), 3000);
        }
        if (g_role == NR_HOST && !coreTick && g_ls->InEpoch()) ScheduleDivResync("a divergence (the light hash)");
    }
    if (g_capSt.file && g_capSt.censusTick != kCapNone && T + 1 == g_capSt.censusTick) {
        char path[MAX_PATH];
        std::snprintf(path, sizeof(path), "%s_census.txt", g_capSt.stem);
        Hash::CensusNextPath(path);             // the full hash of the next tick (a core tick) writes it
    }
    if (g_role == NR_HOST && g_divPend.on && g_ls->InEpoch()) {
        const uint32_t due = (g_capSt.file && g_capSt.censusTick != kCapNone) ? g_capSt.censusTick + g_ls->Delay() + 2u : 0u;
        if (T >= due) {
            g_divPend.on = false;
            DivergenceResync(g_divPend.why);
        }
    }
}

void PollNotices() {
    LsNotice n;
    while (g_ls->PollNotice(n)) Notice(false, n);
    if (g_peerLs) {
        while (g_peerLs->PollNotice(n)) Notice(true, n);
    }
}

// ---- the virtual peer -----------------------------------------------------------------------------------------------
// The reference run's lockstep hashes (its coop_<s>_<tag>_ls.txt, the first epoch): the ref peer may run ahead of this
// instance, and the lockstep compares every tick of this run with them.
bool LoadRef(const char* name, const char* tag) {
    delete[] g_ref;
    delete[] g_refOk;
    g_ref = nullptr;
    g_refOk = nullptr;
    g_refCount = 0;
    if (!ValidName(name) || !ValidName(tag)) return false;
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%scoop_%s_%s_ls.txt", Hash::OutDir(), name, tag);
    FILE* f = _fsopen(path, "r", _SH_DENYNO);
    if (!f) {
        Logger::Warn("Coop: session - the peer's reference %s is missing - the peer echoes this instance's hashes.", path);
        return false;
    }
    static char line[512];
    uint32_t maxTick = 0, last = 0, lines = 0;
    bool any = false;
    while (std::fgets(line, sizeof(line), f)) {
        unsigned t = 0;
        unsigned long long h = 0;
        if (line[0] < '0' || line[0] > '9' || std::sscanf(line, "%u %llX", &t, &h) != 2) continue;
        if (any && t < last) break;                       // a second epoch
        any = true;
        last = t;
        if (t > maxTick) maxTick = t;
        ++lines;
    }
    if (!any || maxTick > (1u << 20)) {
        std::fclose(f);
        Logger::Warn("Coop: session - the peer's reference %s has no usable lines - the peer echoes.", path);
        return false;
    }
    g_refCount = maxTick + 1;
    g_ref = new (std::nothrow) uint64_t[g_refCount];
    g_refOk = new (std::nothrow) uint8_t[g_refCount];
    if (!g_ref || !g_refOk) {
        std::fclose(f);
        delete[] g_ref;
        delete[] g_refOk;
        g_ref = nullptr;
        g_refOk = nullptr;
        g_refCount = 0;
        return false;
    }
    std::memset(g_refOk, 0, g_refCount);
    std::rewind(f);
    any = false;
    last = 0;
    while (std::fgets(line, sizeof(line), f)) {
        unsigned t = 0;
        unsigned long long h = 0;
        if (line[0] < '0' || line[0] > '9' || std::sscanf(line, "%u %llX", &t, &h) != 2) continue;
        if (any && t < last) break;
        any = true;
        last = t;
        if (t < g_refCount) { g_ref[t] = h; g_refOk[t] = 1; }
    }
    std::fclose(f);
    Logger::Info("Coop: session - the peer's reference: %s, %u ticks (0..%u).", path, lines, maxTick);
    return true;
}

bool PeerHash(uint32_t tick, uint64_t& h) {
    if (g_peerMode == P_REF && g_ref && tick < g_refCount && g_refOk[tick]) {
        h = g_ref[tick];
        ++g_peerRefUsed;
        return true;
    }
    if (g_ls->LocalHash(tick, h)) {        // echo: this instance's own hash - only once its tick has run
        ++g_peerEchoUsed;
        return true;
    }
    return false;
}

// One step of the peer: frames in, then its ticks - echo: as soon as this instance has run them (it never gets ahead);
// ref: on its own clock (Coop::TickMs), at once while it is behind (its Hint CatchUp), never catching up lost time.
void PeerStep() {
    if (!g_peerOn || !g_peerLs || !g_peerLs->InEpoch()) return;
    DeliverToPeer();
    const double now = NowMs();
    const LONG fr = InterlockedExchange(&g_freezeReq, 0);
    if (fr > 0) {
        g_peerFrozen = true;
        g_peerFrozenUntil = now + static_cast<double>(fr);
        Logger::Info("Coop: session - the virtual peer stands for %ld ms from its tick %u (this instance at epoch tick %u).", fr,
                     g_peerLs->NextTick(), g_ls->NextTick());
        LsLine("E peer-freeze ms=%ld peer=%u self=%u\n", fr, g_peerLs->NextTick(), g_ls->NextTick());
    }
    const LONG ij = InterlockedExchange(&g_injectReq, -1);
    if (ij >= 0) {
        g_injectTick = static_cast<uint32_t>(ij);
        g_injectArmed = true;
    }
    if (g_peerFrozen) {
        if (now < g_peerFrozenUntil) return;
        g_peerFrozen = false;
        g_peerDue = now;
        Logger::Info("Coop: session - the virtual peer goes on at its tick %u (this instance at epoch tick %u).", g_peerLs->NextTick(),
                     g_ls->NextTick());
        LsLine("E peer-resume peer=%u self=%u\n", g_peerLs->NextTick(), g_ls->NextTick());
    }
    const double tickMs = static_cast<double>(Coop::TickMs());
    for (int k = 0; k < 64; ++k) {
        const bool catchUp = g_peerLs->Hint() == LsPace::CatchUp;
        if (g_peerMode == P_REF && !catchUp && now < g_peerDue) break;
        const LsGateInfo g = g_peerLs->Attempt();
        SetPeerWindow();
        SendPeer();
        if (g.gate != LsGate::Run) break;
        uint64_t h = 0;
        if (!PeerHash(g.tick, h)) { ++g_peerWaitHash; break; }
        if (g_injectArmed && g.tick == g_injectTick) {
            h ^= 1u;
            g_injectArmed = false;
            ++g_st.injected;
            Logger::Warn("Coop: session - TEST: the virtual peer's hash of epoch tick %u (level %u) flipped (co ls inject).", g.tick, g_base + g.tick);
            LsLine("E inject tick=%u\n", g.tick);
        }
        g_peerLs->Complete(h);
        SetPeerWindow();
        SendPeer();
        ++g_peerTicks;
        if (g_peerMode == P_REF) {
            g_peerDue += tickMs;
            if (g_peerDue < now - 3.0 * tickMs) g_peerDue = now;
        }
    }
}

// The frames and messages that came meanwhile: the transport (with the network) or the virtual peer's wire.
void Exchange() {
    if (g_role != NR_OFF) { NetPump(64); return; }
    DeliverToUs();
    PeerStep();
    DeliverToUs();
}

// ---- epochs ---------------------------------------------------------------------------------------------------------
void EndEpochNow(const char* why) {
    if (!g_ls->InEpoch()) return;
    LsStats s;
    g_ls->GetStats(s);
    uint32_t divTick = 0;
    uint8_t divPlayer = 0;
    const bool div = g_ls->FirstDivergence(divTick, divPlayer);
    // LAN5 (docs\coop\LAN5.md): the core's counters run over the whole session - the line said "3 differ" for an epoch without a divergence
    // (the LAN test of 2026-12-06, epoch 2) and a level range past the epoch's end; this epoch's share (the longest wait
    // is the session's)
    const LsStats& b = g_epochBase;
    const uint32_t ticks = s.ticks - b.ticks;
    Logger::Info("Coop: session - epoch %u ends (%s) after %u ticks (level %u..%u): %u blocked attempts in %u ticks (the session's max %u ms), "
                 "%u catch-up ticks, %u frames out, %u in, %u hashes compared, %u differ%s.", g_epochNo, why, ticks, g_base, g_base + ticks,
                 s.blockedAttempts - b.blockedAttempts, s.waitedTicks - b.waitedTicks, s.maxWaitMs, s.catchUpTicks - b.catchUpTicks,
                 s.framesClosed - b.framesClosed, s.framesReceived - b.framesReceived, s.hashesCompared - b.hashesCompared,
                 s.hashMismatches - b.hashMismatches, div ? " - there was a divergence" : "");
    LsLine("E epoch-end why=%s ticks=%u\n", why, s.ticks);
    if (g_capSt.seen)
        Logger::Info("Coop: session - epoch %u's differing ticks: %u light, %u core (first %u)%s.", g_epochNo, g_capSt.misLight, g_capSt.misCore,
                     g_capSt.first, g_capSt.file ? " - captured" : "");
    g_coreDiv = CoreDiv{};
    g_divPend = DivPend{};
    g_lastD = g_ls->Delay();
    g_ls->EndEpoch();
    SetOurWindow();
    if (g_peerLs) {
        g_peerLs->EndEpoch();
        SetPeerWindow();
    }
    g_peerOn = false;
    ClearWire();
    g_runPending = false;
    g_firstDone = false;
    std::memset(g_local, 0, sizeof(g_local));
}

// An epoch with the network: what SYNC_GO carries (the host makes it, a client takes it from the wire).
struct EpochPlan {
    uint16_t epoch;
    uint8_t  members;
    uint8_t  local;
    uint8_t  d0;
    uint16_t deep;
};

// The epoch begins on the load gate (stage 260, right after coop_sync's 250): the level's state "after the load and
// PostInitialize" is the start state; epoch tick 0 is the next level tick (docs\COOP_PLAN.md §3.5). plan == nullptr:
// alone (WP-21a), with the virtual peer in test mode; else the network's epoch.
bool g_goFriendlyFire = true;           // 1.4.2: the friendly fire of the SYNC_GO a client applies (its flags bit 1 = OFF)

bool BeginEpochNow(uint8_t* game, const EpochPlan* plan) {
    // 1.4.2: the epoch's friendly fire - the host's own value; a client's from the host's SYNC_GO (ClientApplyGo)
    Ff::EpochStart((plan && plan->local != 0) ? g_goFriendlyFire : Ff::HostValue());
    int mode = P_OFF;
    LsEpoch e;
    if (plan) {
        e.epoch = plan->epoch;
        e.localPlayer = plan->local;
        e.delay = plan->d0;
        e.members = plan->members;
        g_peerOn = false;
        if (g_peerLs && g_peerLs->InEpoch()) g_peerLs->EndEpoch();
    } else {
        mode = g_peerModeNext;
        char refName[32], refTag[32];
        {
            Lock lock;
            std::snprintf(refName, sizeof(refName), "%s", g_refName);
            std::snprintf(refTag, sizeof(refTag), "%s", g_refTag);
        }
        if (!g_test || !g_peerLs) mode = P_OFF;
        if (mode == P_REF && !LoadRef(refName, refTag)) mode = P_ECHO;
        uint16_t no = static_cast<uint16_t>(g_epochNo + 1);
        if (no == 0) no = 1;
        e.epoch = no;
        e.localPlayer = 0;
        e.delay = g_d0;
        e.members = 0x1;
        // the peer first: if its epoch cannot begin, this one runs alone (a member without frames would hold the gate)
        g_peerOn = false;
        if (mode != P_OFF) {
            LsEpoch pe = e;
            pe.members = 0x3;
            pe.localPlayer = 1;
            if (g_peerLs->BeginEpoch(pe) == LsResult::Ok) {
                g_peerOn = true;
                e.members = 0x3;
            } else {
                NoteLimited(g_st.anomalies, 5, "the virtual peer's epoch %u could not begin - this epoch runs without it.", no);
                mode = P_OFF;
            }
        }
    }
    const LsResult r = g_ls->BeginEpoch(e);
    if (r != LsResult::Ok) {
        if (g_peerOn) g_peerLs->EndEpoch();
        g_peerOn = false;
        NoteLimited(g_st.anomalies, 5, "BeginEpoch(%u, players 0x%X, local %u, D0 %u) refused: %s - the tick is held.", e.epoch, e.members,
                    e.localPlayer, e.delay, Lockstep::ResultText(r));
        return false;
    }
    g_epochNo = e.epoch;
    g_epochD0 = e.delay;
    g_epochDeep = plan ? plan->deep : static_cast<uint16_t>(g_deepEvery < 0 ? 0 : (g_deepEvery > 0xFFFF ? 0xFFFF : g_deepEvery));
    g_peerMode = mode;
    g_base = Cmd::LevelTick();
    g_game = game;
    Sync::LoadInfo li{};
    g_loadSerial = Sync::LastLoad(li) ? li.serial : 0;
    g_hs.usedSerial = g_loadSerial;             // WP-22: no second epoch from this load (with the network: a SYNC first)
    g_coreDiv = CoreDiv{};
    g_capSt = CapState{};                       // WP-LAN-3: a new epoch's capture; another level = its core-only SYNC again
    g_capSt.censusTick = kCapNone;
    g_divPend = DivPend{};
    if (g_loadSerial && li.level != g_lastEpochLevel) {
        g_lastEpochLevel = li.level;
        g_coreSyncLevel = 0;
    }
    std::memset(g_local, 0, sizeof(g_local));
    std::memset(g_remoteSeq, 0, sizeof(g_remoteSeq));
    g_firstDone = false;
    g_runPending = false;
    g_peerFrozen = false;
    g_peerDue = NowMs();
    g_peerTicks = g_peerRefUsed = g_peerEchoUsed = g_peerWaitHash = 0;
    ClearWire();
    SetOurWindow();                             // before SYNC_GO goes out / before the next Poll (WP-20 §6 item 1)
    if (g_peerLs) SetPeerWindow();
    ++g_st.epochs;
    {
        LsStats es;
        g_ls->GetStats(es);
        g_epochMisBase = es.hashMismatches;    // WP-22: the differing hashes of THIS epoch (co ls epochMis=)
        g_epochBase = es;                      // LAN5: the epoch's end line counts this epoch only
    }
    // input taken outside an epoch is dropped (docs\COOP_PLAN.md §3.5)
    Cmd::ResetQueue("an epoch begins - input from before it is dropped");
    // WP-32 (§5.3): the heroes of players outside the epoch go free (a disconnect: the next epoch is without him); without the
    // network this machine's former player's heroes go to its new number
    Coop::Lock::EpochBegins(*reinterpret_cast<uint8_t* const volatile*>(kAddrEngine), e.members, e.localPlayer, plan != nullptr);
    char players[16];
    MaskText(e.members, players, sizeof(players));
    if (plan) {
        Logger::Info("Coop: session - epoch %u begins at level tick %u (%s): players %s, D0=%u, N=%u, this instance = player %u (%s); last load %u "
                     "'%s' (%s, %u bytes, CRC %08X), H0 %s core %016llX camera %016llX before level tick %u; frame window %u/%u+%u.",
                     e.epoch, g_base, g_role == NR_HOST ? "every client's SYNC_READY matched - SYNC_GO goes out" : "the host's SYNC_GO", players,
                     e.delay, g_epochDeep, e.localPlayer, RoleName(g_role), li.serial, li.file, li.inPlace ? "in place" : "a new RHGame", li.size,
                     li.crc, li.h0Valid ? "taken" : "NOT taken", static_cast<unsigned long long>(li.h0Core),
                     static_cast<unsigned long long>(li.h0Camera), li.h0Tick, g_winEpoch, g_winFirst, g_winSpan);
    } else {
        Logger::Info("Coop: session - epoch %u begins at level tick %u (the load gate opened): players %s, D0=%u, this instance = player 0 (host)%s%s%s; "
                     "last load %u '%s' (%s, %u bytes, CRC %08X), H0 %s core %016llX camera %016llX before level tick %u; frame window %u/%u+%u.",
                     e.epoch, g_base, g_peerOn ? "0 and 1 (the virtual peer)" : "0", g_d0, g_peerOn ? ", peer " : "", g_peerOn ? PeerModeName(mode) : "",
                     mode == P_REF ? " (reference loaded)" : "", li.serial, li.file, li.inPlace ? "in place" : "a new RHGame", li.size, li.crc,
                     li.h0Valid ? "taken" : "NOT taken", static_cast<unsigned long long>(li.h0Core), static_cast<unsigned long long>(li.h0Camera),
                     li.h0Tick, g_winEpoch, g_winFirst, g_winSpan);
    }
    return true;
}

void CheckEpochEnd(const uint8_t* game) {
    if (!g_ls->InEpoch()) return;
    if (!Cmd::LevelActive()) { EndEpochNow("the level ended"); return; }
    if (game && game != g_game) { EndEpochNow("another RHGame"); return; }
    Sync::LoadInfo li{};
    if (Sync::LastLoad(li) && li.serial != g_loadSerial) {
        EndEpochNow("a load - the next epoch begins at the load gate (with peers: SYNC, WP-22)");
        return;
    }
    if (g_ls->Failed()) EndEpochNow("the core failed (no memory) - a new epoch at the gate (one instance: its own resync)");
}

// ---- the network: identity, messages, handshake, SYNC ----------------------------------------------------------------
void NetLog(void*, int level, const char* text) {      // the network thread (Logger is thread-safe)
    if (level >= 2) Logger::Error("Coop: net - %s", text);
    else if (level == 1) Logger::Warn("Coop: net - %s", text);
    else Logger::Info("Coop: net - %s", text);
}

// CRC-32 and size of a file (zeroAt: that byte taken as 0, -1 = none)
bool FileCrc(const wchar_t* path, long long zeroAt, uint32_t& crc, uint32_t& size) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    static uint8_t buf[64 * 1024];
    uint32_t c = 0;
    long long pos = 0;
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got) {
        if (zeroAt >= pos && zeroAt < pos + got) buf[zeroAt - pos] = 0;
        c = NetProto::Crc32(c, buf, got);
        pos += got;
    }
    CloseHandle(h);
    crc = c;
    size = static_cast<uint32_t>(pos);
    return true;
}

// The profile's fields the plan wants in the log (§4.7; binding are the host's in SYNC_GO): [[0x006C0E48]+0x28]
void ProfileFields(uint32_t& v1C, uint8_t& v51, uint8_t& v53) {
    v1C = 0; v51 = v53 = 0;
    uint32_t prof = 0;
    if (!ReadMem(0x006C0E48 + 0x28, &prof, 4) || !prof) return;
    ReadMem(prof + 0x1C, &v1C, 4);
    ReadMem(prof + 0x51, &v51, 1);
    ReadMem(prof + 0x53, &v53, 1);
}

// This machine's HELLO (protocol 2, coop_valid.h): Game.exe by its code and data (not the whole file: a "4GB patch" flips
// one bit of the PE header - the coordinator, 2026-11-30), the language, the data manifest, the settings that reach the
// simulation. Hard conditions at the host (HostHello): protocol, build, Game.exe's code, language, manifest, Renderer = 1.
// The HUD band (FullHeightView x UIScale) only goes to the log since protocol 4 (WP-INT-1: the canonical band in the
// simulation's contexts, widescreen_patch SetCoopSimBand).
void BuildIdentityHello() {
    uint8_t* m = g_id.hello;
    std::memset(m, 0, kHelloLen);
    Put16(m + H_VERSION, kSessionProto);
    Put32(m + H_BUILD_CRC, g_id.buildCrc);
    Put32(m + H_BUILD_SIZE, g_id.buildSize);
    const ExeId& exe = Valid::GetExeId();
    Put32(m + H_EXE_SIZE, exe.size);
    Put32(m + H_EXE_STAMP, exe.stamp);
    Put32(m + H_EXE_CODE, exe.codeCrc);
    Put16(m + H_X87, g_id.x87);
    m[H_DELAY] = g_d0;
    m[H_FLAGS] = g_test ? 1 : 0;
    std::memcpy(m + H_CPU, g_id.cpu, std::strlen(g_id.cpu) < 47 ? std::strlen(g_id.cpu) : 47);
    Put16(m + H_EXE_CHAR, exe.characteristics);
    const Valid::Manifest& man = Valid::GetManifest();
    Put16(m + H_LANG, man.lang);
    const SherwoodConfig& cfg = SherwoodConfig::Get();
    const int factor = UiScale::Factor();
    m[H_RENDERER] = static_cast<uint8_t>(cfg.renderer);
    m[H_FULLH] = cfg.fullHeightView ? 1 : 0;
    m[H_UISCALE] = static_cast<uint8_t>(cfg.uiScale < 0 ? 0 : (cfg.uiScale > 255 ? 255 : cfg.uiScale));
    m[H_UIFACTOR] = static_cast<uint8_t>(factor);
    Put16(m + H_BAND, cfg.fullHeightView ? 80u * static_cast<unsigned>(factor) : 80u);     // widescreen_patch.cpp: hudStrip
    Put16(m + H_WIDTH, static_cast<uint32_t>(cfg.width));
    Put16(m + H_HEIGHT, static_cast<uint32_t>(cfg.height));
    m[H_HDVIEW] = cfg.hdView ? 1 : 0;
    m[H_SMOOTHZOOM] = cfg.smoothZoom ? 1 : 0;
    uint32_t p1C; uint8_t p51, p53;
    ProfileFields(p1C, p51, p53);
    Put32(m + H_PROF1C, p1C);
    m[H_PROF51] = p51;
    m[H_PROF53] = p53;
    Put32(m + H_FILES, man.files);
    Put64(m + H_MANIFEST, man.all);
    m[H_NGROUPS] = static_cast<uint8_t>(kGroups);
    for (int g = 0; g < kGroups; ++g) Put64(m + H_GROUPS + 8 * g, man.group[g]);
    Put32(m + H_TICKMS, Coop::TickMs());
    g_id.digest = IdentityDigest(m);
    Put64(m + H_DIGEST, g_id.digest);
}

void ComputeIdentity() {
    if (g_id.done) return;
    g_id.done = true;
    wchar_t path[MAX_PATH];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&ComputeIdentity), &self) &&
        GetModuleFileNameW(self, path, MAX_PATH)) {
        FileCrc(path, -1, g_id.buildCrc, g_id.buildSize);
    }
    uint16_t cw = 0;
    __asm fnstcw cw;
    g_id.x87 = cw;
    int regs[4] = {};
    __cpuid(regs, static_cast<int>(0x80000000));
    if (static_cast<unsigned>(regs[0]) >= 0x80000004u) {
        char brand[49] = {};
        for (int i = 0; i < 3; ++i) {
            __cpuid(regs, static_cast<int>(0x80000002 + i));
            std::memcpy(brand + 16 * i, regs, 16);
        }
        const char* b = brand;
        while (*b == ' ') ++b;
        std::snprintf(g_id.cpu, sizeof(g_id.cpu), "%s", b);
    } else {
        std::snprintf(g_id.cpu, sizeof(g_id.cpu), "?");
    }
    BuildIdentityHello();
    const uint8_t* m = g_id.hello;
    Logger::Info("Coop: session - this machine: winmm.dll %u bytes CRC %08X, Game.exe code %08X (PE Characteristics %04X), language %u, data %016llX "
                 "(%u files), Renderer %u, FullHeightView %u, UIScale %u (in force %u) -> HUD band %u, %ux%u, x87 %04X, CPU '%s'; profile +0x1C=%u "
                 "+0x51=%u +0x53=%u; identity digest %016llX.", g_id.buildSize, g_id.buildCrc, Get32(m + H_EXE_CODE), Get16(m + H_EXE_CHAR),
                 Get16(m + H_LANG), static_cast<unsigned long long>(Get64(m + H_MANIFEST)), Get32(m + H_FILES), m[H_RENDERER], m[H_FULLH],
                 m[H_UISCALE], m[H_UIFACTOR], Get16(m + H_BAND), Get16(m + H_WIDTH), Get16(m + H_HEIGHT), g_id.x87, g_id.cpu, Get32(m + H_PROF1C),
                 m[H_PROF51], m[H_PROF53], static_cast<unsigned long long>(g_id.digest));
    if (g_test) {
        // test mode: this machine's HELLO for the hostile client of A2.5 (tools\cooptest\net coop_attack - it presents the
        // same identity, so the host welcomes it and its frames reach the validation)
        char file[MAX_PATH];
        const char* lab = TestHarness::LabName();
        std::snprintf(file, sizeof(file), "%scoop_hello_%s.bin", Hash::OutDir(), (lab && lab[0]) ? lab : "self");
        FILE* f = _fsopen(file, "wb", _SH_DENYNO);
        if (f) {
            std::fwrite(m, 1, kHelloLen, f);
            std::fclose(f);
        }
    }
}

// WP-50a: a player's name as shown and sent - printable ASCII only (the panel's letters; never a Windows user name: it
// comes from [Coop] Name or the peer's HELLO / WELCOME only), spaces trimmed, at most 15 characters; "" = not known
void CleanName(const char* in, char* out, size_t size) {
    size_t n = 0;
    const size_t cap = size < 16 ? size : 16;
    for (const char* p = in; p && *p && n + 1 < cap; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 32 || c > 126 || (c == ' ' && (n == 0 || out[n - 1] == ' '))) continue;
        out[n++] = static_cast<char>(c);
    }
    while (n && out[n - 1] == ' ') --n;
    if (size) out[n] = 0;
}

void MyName(char* out, size_t size) {
    const Settings& c = Config();
    char clean[16];
    CleanName(c.name, clean, sizeof(clean));
    if (clean[0]) { std::snprintf(out, size, "%s", clean); return; }
    const char* lab = g_test ? TestHarness::LabName() : nullptr;
    if (lab && lab[0]) { std::snprintf(out, size, "%s", lab); return; }
    // WP-50a: "Gracz 1" at the host, "Gracz <n+1>" at client n (HELLO goes after AUTH_OK: the number is known); 1.4.1:
    // "Player <n>" in English (the name is not a part of the identity digest)
    std::snprintf(out, size, Lang::T("Gracz %d", "Player %d"), (g_role == NR_CLIENT ? static_cast<int>(g_me) : 0) + 1);
}

bool SendMsg(int slot, uint8_t type, const uint8_t* p, size_t n, const char* what) {
    const NetResult r = g_net->Send(slot, type, p, n);
    if (r == NetResult::Ok) return true;
    NoteLimited(g_nc.sendFail, 10, "%s to %s%d not queued: %s.", what, g_role == NR_HOST ? "player " : "the host ", g_role == NR_HOST ? slot : 0,
                Net::ResultText(r));
    return false;
}

// WP-41: this machine's STATUS to `slot` (the host adds its [Coop] StoryClose, seconds)
void SendStatusTo(int slot) {
    uint8_t m[kStatusLen] = {};
    m[0] = g_myStatus;
    if (g_role == NR_HOST) {
        const int sc = Config().storyClose;
        Put16(m + 2, static_cast<uint16_t>(sc < 0 ? 0 : (sc > 3600 ? 3600 : sc)));
    }
    SendMsg(slot, T_STATUS, m, sizeof(m), "STATUS");
}

void SendHello() {
    uint8_t m[kHelloLen];
    std::memcpy(m, g_id.hello, kHelloLen);
    Put16(m + H_EPOCH, g_ls->Epoch());
    char name[32];
    MyName(name, sizeof(name));
    std::memcpy(m + H_NAME, name, std::strlen(name) < 31 ? std::strlen(name) : 31);
    if (SendMsg(0, T_HELLO, m, sizeof(m), "HELLO")) {
        Logger::Info("Coop: session - HELLO to the host (player %u, '%s', last epoch %u, protocol %u, identity digest %016llX).", g_me, name, g_ls->Epoch(),
                     kSessionProto, static_cast<unsigned long long>(g_id.digest));
    }
}

// A refusal of the session (the order of its messages) or of the validation (coop_valid) at the host: player `slot` is
// dropped - BYE(Kicked) with detail `detail` (0x40 + reason / 0x80 + the core's error) - and his place is free.
void DropForProtocol(int slot, uint8_t detail, const char* what, const char* why) {
    if (slot < 1 || slot >= kMaxPlayers || !g_net) return;
    ++g_nc.validDrops;
    Logger::Warn("Coop: session - player %d DROPPED for a protocol error: %s - %s (BYE detail 0x%02X).", slot, what, why, detail);
    LsLine("E protocol-drop player=%d detail=0x%02X what=%s\n", slot, detail, what);
    g_net->DropPeer(slot, detail);
    g_peer[slot] = Peer{};
}

// client: the host broke the protocol - the session leaves it (the pulse stops the transport)
void LeaveForProtocol(const char* what, const char* why) {
    ++g_nc.validDrops;
    std::snprintf(g_stopWhy, sizeof(g_stopWhy), "the host broke the protocol: %s - %.100s", what, why);
    g_stopReq = true;
    Logger::Warn("Coop: session - %s.", g_stopWhy);
}

void SendReject(int slot, uint8_t reason, const char* text) {
    uint8_t m[kRejectMax] = {};
    m[0] = reason;
    size_t n = std::strlen(text);
    if (n > kRejectMax - 2) n = kRejectMax - 2;
    if (n == 0) { text = "?"; n = 1; }
    std::memcpy(m + 2, text, n);
    SendMsg(slot, T_REJECT, m, n + 2, "REJECT");
    ++g_nc.rejects;
    Logger::Warn("Coop: session - player %d REFUSED (%u): %s - the link is dropped.", slot, reason, text);
    // WP-21c: not at once - the transport applies a DropPeer before the messages queued with it (coop_net: commands, then
    // the outgoing items), so the REJECT would never arrive (measured: handshake_20261130_185703.txt, 3 of 4 refusals came
    // to the client as a bare "Kicked"). The client leaves by itself after the REJECT; whoever does not is dropped in 1.5 s.
    g_peer[slot] = Peer{};
    g_peer[slot].st = PS_REJECTED;
    g_peer[slot].dropAt = NowMs() + 1500.0;
    g_peer[slot].dropDetail = reason;
}

// host: HELLO of client `slot` (n bytes: protocol 2 has kHelloLen; a protocol-1 HELLO is refused by its version)
void HostHello(int slot, const uint8_t* m, size_t n) {
    ++g_nc.hellos;
    Peer& p = g_peer[slot];
    const uint8_t* me = g_id.hello;
    const uint16_t ver = static_cast<uint16_t>(Get16(m + H_VERSION));
    char name[32], cpu[48];
    CopyName(name, sizeof(name), m + H_NAME, 32);
    CopyName(cpu, sizeof(cpu), m + H_CPU, 48);
    char text[200];
    if (ver != kSessionProto || n != kHelloLen) {
        Logger::Info("Coop: session - HELLO from player %d '%s': session protocol %u (%u bytes).", slot, name, ver, static_cast<unsigned>(n));
        std::snprintf(text, sizeof(text), Lang::T("Inna wersja protokolu sesji: gospodarz %u, klient %u - zainstaluj te sama wersje moda.",
                                                  "Different session protocol: host %u, client %u - install the same version of the mod."), kSessionProto, ver);
        SendReject(slot, RJ_VERSION, text);
        return;
    }
    Logger::Info("Coop: session - HELLO from player %d '%s': winmm.dll %u bytes CRC %08X, Game.exe code %08X (%u bytes, stamp %08X, PE Characteristics "
                 "%04X; here %04X), language %u, data %016llX (%u files), Renderer %u, FullHeightView %u, UIScale %u (in force %u) -> HUD band %u, "
                 "%ux%u, x87 %04X (here %04X), CPU '%s', InputDelay %u, tick %u ms, profile +0x1C=%u +0x51=%u +0x53=%u, last epoch %u, digest %016llX.",
                 slot, name, Get32(m + H_BUILD_SIZE), Get32(m + H_BUILD_CRC), Get32(m + H_EXE_CODE), Get32(m + H_EXE_SIZE), Get32(m + H_EXE_STAMP),
                 Get16(m + H_EXE_CHAR), Get16(me + H_EXE_CHAR), Get16(m + H_LANG), static_cast<unsigned long long>(Get64(m + H_MANIFEST)),
                 Get32(m + H_FILES), m[H_RENDERER], m[H_FULLH], m[H_UISCALE], m[H_UIFACTOR], Get16(m + H_BAND), Get16(m + H_WIDTH),
                 Get16(m + H_HEIGHT), Get16(m + H_X87), g_id.x87, cpu, m[H_DELAY], Get32(m + H_TICKMS), Get32(m + H_PROF1C), m[H_PROF51],
                 m[H_PROF53], Get16(m + H_EPOCH), static_cast<unsigned long long>(Get64(m + H_DIGEST)));
    if (Get32(m + H_BUILD_CRC) != g_id.buildCrc || Get32(m + H_BUILD_SIZE) != g_id.buildSize) {
        std::snprintf(text, sizeof(text), Lang::T("Inna budowa moda (winmm.dll): gospodarz %08X/%u B, klient %08X/%u B - obaj musza miec ten sam plik.",
                                                  "Different build of the mod (winmm.dll): host %08X/%u B, client %08X/%u B - both need the same file."),
                      g_id.buildCrc, g_id.buildSize, Get32(m + H_BUILD_CRC), Get32(m + H_BUILD_SIZE));
        SendReject(slot, RJ_BUILD, text);
        return;
    }
    if (Get32(m + H_EXE_CODE) != Get32(me + H_EXE_CODE)) {
        std::snprintf(text, sizeof(text), Lang::T("Inny Game.exe (kod i dane programu): gospodarz %08X, klient %08X - potrzebna ta sama wersja gry (GOG).",
                                                  "Different Game.exe (program code and data): host %08X, client %08X - the same version of the game is needed (GOG)."),
                      Get32(me + H_EXE_CODE), Get32(m + H_EXE_CODE));
        SendReject(slot, RJ_EXE, text);
        return;
    }
    if (Get16(m + H_LANG) != Get16(me + H_LANG)) {
        std::snprintf(text, sizeof(text), Lang::T("Inny jezyk gry: gospodarz %u, klient %u - obaj musza miec ta sama wersje jezykowa.",
                                                  "Different game language: host %u, client %u - both need the same language version."), Get16(me + H_LANG),
                      Get16(m + H_LANG));
        SendReject(slot, RJ_LANG, text);
        return;
    }
    if (Get64(m + H_MANIFEST) != Get64(me + H_MANIFEST) || Get32(m + H_FILES) != Get32(me + H_FILES)) {
        int g = 0;
        while (g < kGroups && Get64(m + H_GROUPS + 8 * g) == Get64(me + H_GROUPS + 8 * g)) ++g;
        char group[40];
        std::snprintf(group, sizeof(group), "%s", g < kGroups ? GroupName(g) : Lang::T("liczba plikow", "number of files"));
        if (g == 9 || g == 10) {        // the language folder's groups: its real name
            char* lt = std::strstr(group, "<lang>");
            if (lt) {
                char tail[32];
                std::snprintf(tail, sizeof(tail), "%s", lt + 6);
                std::snprintf(lt, sizeof(group) - static_cast<size_t>(lt - group), "%u%s", Get16(me + H_LANG), tail);
            }
        }
        std::snprintf(text, sizeof(text), Lang::T("Inne pliki danych gry w %s (gospodarz %016llX, klient %016llX; plikow %u / %u) - potrzebna ta sama instalacja.",
                                                  "Different game data files in %s (host %016llX, client %016llX; files %u / %u) - the same installation is needed."),
                      group, static_cast<unsigned long long>(g < kGroups ? Get64(me + H_GROUPS + 8 * g) : Get64(me + H_MANIFEST)),
                      static_cast<unsigned long long>(g < kGroups ? Get64(m + H_GROUPS + 8 * g) : Get64(m + H_MANIFEST)), Get32(me + H_FILES),
                      Get32(m + H_FILES));
        SendReject(slot, RJ_DATA, text);
        return;
    }
    if (m[H_RENDERER] != 1 || me[H_RENDERER] != 1) {
        std::snprintf(text, sizeof(text), Lang::T("Renderer musi byc 1 u obu (gospodarz %u, klient %u) - ustaw Renderer=1 w SherwoodFix.ini.",
                                                  "Renderer must be 1 on both (host %u, client %u) - set Renderer=1 in SherwoodFix.ini."), me[H_RENDERER],
                      m[H_RENDERER]);
        SendReject(slot, RJ_SETTINGS, text);
        return;
    }
    // WP-INT-1 (protocol 4): FullHeightView / UIScale may differ - the simulation's camera limits use the canonical band
    // (widescreen_patch SetCoopSimBand); the local bands are in the HELLO line of the log
    if (IdentityDigest(m) != g_id.digest) {             // (every hard field compared above; a guard for a field added later)
        std::snprintf(text, sizeof(text), Lang::T("Inna tozsamosc (%016llX, gospodarz %016llX).", "Different identity (%016llX, host %016llX)."),
                      static_cast<unsigned long long>(IdentityDigest(m)), static_cast<unsigned long long>(g_id.digest));
        SendReject(slot, RJ_SETTINGS, text);
        return;
    }
    p.st = PS_WELCOMED;
    p.ready = false;
    p.lastEpoch = static_cast<uint16_t>(Get16(m + H_EPOCH));
    std::snprintf(p.name, sizeof(p.name), "%s", name);
    uint8_t w[kWelcomeLen] = {};
    Put16(w + W_VERSION, kSessionProto);
    w[W_PLAYER] = static_cast<uint8_t>(slot);
    w[W_D0] = g_d0;
    const uint16_t deep = static_cast<uint16_t>(g_deepEvery < 0 ? 0 : (g_deepEvery > 0xFFFF ? 0xFFFF : g_deepEvery));
    Put16(w + W_DEEP, deep);
    char hn[32];
    MyName(hn, sizeof(hn));
    std::memcpy(w + W_NAME, hn, std::strlen(hn) < 31 ? std::strlen(hn) : 31);
    Put64(w + W_DIGEST, g_id.digest);
    if (SendMsg(slot, T_WELCOME, w, sizeof(w), "WELCOME")) {
        ++g_nc.welcomes;
        Logger::Info("Coop: session - WELCOME to player %d '%s' (D0=%u, the core every %u ticks; the same build, Game.exe code, language, data and "
                     "settings).", slot, name, g_d0, deep);
        g_peerStatus[slot] = 0;
        SendStatusTo(slot);                     // WP-41: the host's STATUS and StoryClose before any SYNC_BEGIN
        HostWelcomed(slot, p.returned);         // WP-22: a SYNC brings him in (join / return)
        p.returned = false;
    }
}

// ---- WP-22: the SYNC (docs\COOP_PLAN.md §3.5, §5.2, §5.9, appendix B) --------------------------------------------------
// Host: every epoch begins from a LOAD no epoch began from yet - its own load (the game's or "co load") or the SYNC's save
// ("CoopSync": Sync::RequestResync - saved and loaded in place at the end of the next pass). The file of that load goes to
// every welcomed client (SYNC_BEGIN + FILE_* of kind kFileSave), each stores it as "CoopSync" in its co-op save folder,
// loads it (in its level or from the main menu) and answers SYNC_READY with H0 (core + session camera); the host compares
// them with its own: equal - a member; different or failed - SYNC_ABORT and one retry with the same file, then PARK; no
// answer within kSyncTimeoutMs - PARK. When every client offered is decided: BeginEpoch, SYNC_GO to the members, PARK to
// the welcomed others. Without welcomed clients the host's epoch begins alone. Triggers of a SYNC: the host's own load,
// a player welcomed (joined / returned) while a level runs, a divergence the host's core reports, "co resync".

// host: client `slot`'s SYNC_READY (stored; HostTryStart decides at the load gate)
void HostReady(int slot, const uint8_t* m) {
    ++g_nc.readies;
    Peer& p = g_peer[slot];
    if (p.st != PS_WELCOMED) {
        // WP-21c: the order of the session's messages (§3.7 item 5) - a protocol error
        ++g_nc.orderDrops;
        Valid::CountOrder();
        DropForProtocol(slot, static_cast<uint8_t>(kDropDetail + V_ORDER), "SYNC_READY before WELCOME", "the order of the session's messages");
        return;
    }
    if (m[42] > RS_LAST) {
        // WP-LAN-2 (protocol 6): the status byte is RS_OK .. RS_H0
        DropForProtocol(slot, static_cast<uint8_t>(kDropDetail + V_CTL), "SYNC_READY with an unknown status", "the SYNC's fields");
        return;
    }
    const uint32_t id = Get32(m + 0);
    PeerSync& ps = g_ps[slot];
    CopyName(p.file, sizeof(p.file), m + 44, 28);
    if (!ps.offered || id != ps.id || ps.decided) {
        // a READY of an earlier offer (crossed a new SYNC_BEGIN): not this SYNC's
        Logger::Info("Coop: session - SYNC_READY from player %d for SYNC %u (its offer now %u%s) - not this SYNC's, ignored.", slot, id, ps.id,
                     ps.decided ? ", decided" : "");
        return;
    }
    p.ready = true;
    p.readySerial = id;
    p.fileSize = Get32(m + 4);
    p.fileCrc = Get32(m + 8);
    p.core = Get64(m + 12);
    p.camera = Get64(m + 20);
    p.total = Get64(m + 28);
    p.h0Tick = Get32(m + 36);
    p.lastEpoch = static_cast<uint16_t>(Get16(m + 40));
    ps.status = m[42];
    Logger::Info("Coop: session - SYNC_READY from player %d for SYNC %u: status %u, its load of '%s' (%u bytes, CRC %08X), H0 core %016llX camera %016llX "
                 "(total %016llX) before its level tick %u, last epoch %u.", slot, id, ps.status, p.file, p.fileSize, p.fileCrc,
                 static_cast<unsigned long long>(p.core), static_cast<unsigned long long>(p.camera), static_cast<unsigned long long>(p.total), p.h0Tick,
                 p.lastEpoch);
}

// the host's next epoch: newer than its own last one and than every member's (serial arithmetic, as the core checks)
uint16_t NextEpochNumber(uint8_t members) {
    uint16_t cur = g_epochNo;
    bool any = g_epochNo != 0;
    for (int s = 1; s < kMaxPlayers; ++s) {
        if (!(members & (1u << s)) || !g_peer[s].lastEpoch) continue;
        if (!any || int16_t(uint16_t(g_peer[s].lastEpoch - cur)) > 0) cur = g_peer[s].lastEpoch;
        any = true;
    }
    uint16_t next = static_cast<uint16_t>(cur + 1);
    if (next == 0) next = 1;
    return next;
}

// host: a SYNC from the state now (the running epoch ends; the save and its load in place come at the end of the next pass)
void AskResync(uint8_t reason, const char* why) {
    if (g_role != NR_HOST || g_hs.resyncAsked) return;
    char err[160] = {};
    if (!Sync::RequestResync(err, sizeof(err))) {
        NoteLimited(g_st.anomalies, 20, "no SYNC now (%s: %s) - the next load of the host brings one.", SyncReasonText(reason), err);
        return;
    }
    if (g_ls->InEpoch()) {
        char text[160];
        std::snprintf(text, sizeof(text), "SYNC: %s", why);
        EndEpochNow(text);
    }
    g_hs.resyncAsked = true;
    g_hs.reason = reason;
    g_hs.askedMs = NowMs();
    Logger::Info("Coop: session - SYNC asked (%s: %s): the host saves '%s' at the end of the next pass and loads it in place; its file goes to the "
                 "clients.", SyncReasonText(reason), why, Sync::kSyncSlot);
    LsLine("E sync-asked reason=%u why=%s\n", reason, why);
}

// host: the file of load `li` read for the offer (it must be what the load read: size and CRC)
bool ReadOffer(const Sync::LoadInfo& li) {
    HANDLE h = CreateFileA(li.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { ++g_hs.readFails; Logger::Warn("Coop: session - the load's file '%s' cannot be read for the SYNC.", li.path); return false; }
    const DWORD size = GetFileSize(h, nullptr);
    bool ok = size != INVALID_FILE_SIZE && size >= kFileSaveMin && size <= kFileSaveMax && size == li.size;
    if (ok && size > g_hs.cap) {
        delete[] g_hs.data;
        g_hs.data = new (std::nothrow) uint8_t[size];
        g_hs.cap = g_hs.data ? size : 0;
        ok = g_hs.data != nullptr;
    }
    DWORD got = 0;
    if (ok) ok = ReadFile(h, g_hs.data, size, &got, nullptr) && got == size;
    CloseHandle(h);
    const uint32_t crc = ok ? NetProto::Crc32(0, g_hs.data, size) : 0;
    const uint32_t level = ok ? Get32(g_hs.data + 8) : 0;
    if (ok && (crc != li.crc || std::memcmp(g_hs.data, kSaveMagic, 8) != 0 || !LevelIdOk(level))) ok = false;
    if (!ok) {
        ++g_hs.readFails;
        Logger::Warn("Coop: session - the load's file '%s' (%u bytes, CRC %08X) is not what load %u read (%u bytes, CRC %08X) - a SYNC from a new save.",
                     li.path, static_cast<unsigned>(size), crc, li.serial, li.size, li.crc);
        return false;
    }
    g_hs.size = size;
    g_hs.crc = crc;
    g_hs.level = level;
    return true;
}

// host: the offered file to client s (a new sync id: SYNC_BEGIN, then the file)
bool OfferTo(int s, uint8_t reason) {
    PeerSync& ps = g_ps[s];
    const uint8_t retries = ps.retries;
    ps = PeerSync{};
    ps.retries = retries;
    ps.id = ++g_syncNo;
    ps.offered = true;
    g_peer[s].ready = false;
    uint32_t v1C = 0;
    uint8_t v51 = 0, v53 = 0;
    ProfileFields(v1C, v51, v53);
    uint8_t b[kSyncBeginLen] = {};
    Put32(b + 0, ps.id);
    b[4] = reason;
    b[5] = 1;                                   // the profile's fields: +0x1C and +0x53 (never +0x51 - drawing only, WP-12)
    Put16(b + 6, g_epochNo);
    Put32(b + 8, g_hs.level);
    Put32(b + 12, g_hs.size);
    Put32(b + 16, g_hs.crc);
    Put32(b + 20, v1C);
    b[24] = v53;
    if (!SendMsg(s, T_SYNC_BEGIN, b, sizeof(b), "SYNC_BEGIN")) return false;
    const NetResult r = g_net->SendFile(s, kFileSave, ps.id, g_hs.level, g_hs.data, g_hs.size);
    if (r != NetResult::Ok) {
        Logger::Warn("Coop: session - the SYNC file to player %d not queued: %s.", s, Net::ResultText(r));
        return false;
    }
    char lv[3] = { static_cast<char>(g_hs.level & 0xFF), static_cast<char>((g_hs.level >> 8) & 0xFF), 0 };
    Logger::Info("Coop: session - SYNC %u to player %d '%s' (%s): level %s, %u bytes, CRC %08X, profile +0x1C=%u +0x53=%u - SYNC_BEGIN and the file "
                 "queued.", ps.id, s, g_peer[s].name, SyncReasonText(reason), lv, g_hs.size, g_hs.crc, v1C, v53);
    LsLine("E sync-offer id=%u player=%d reason=%u level=%s size=%u crc=%08X\n", ps.id, s, reason, lv, g_hs.size, g_hs.crc);
    return true;
}

// host: player s was welcomed (joined or returned) - he gets a SYNC
void HostWelcomed(int s, bool returned) {
    const uint8_t reason = returned ? SR_RETURN : SR_JOIN;
    g_ps[s] = PeerSync{};
    if (!Cmd::LevelActive()) {
        Logger::Info("Coop: session - player %d welcomed while no level runs here - the SYNC comes with the host's next load.", s);
        return;
    }
    Sync::LoadInfo li{};
    const bool have = Sync::LastLoad(li);
    if (!g_ls->InEpoch() && have && g_hs.data && g_hs.serial == li.serial && li.serial != g_hs.usedSerial) {
        OfferTo(s, reason);                     // a SYNC is on: he joins it with the same file
        return;
    }
    if (!g_ls->InEpoch() && have && li.h0Valid && li.serial != g_hs.serial && li.serial != g_hs.usedSerial) return;   // the gate offers it
    AskResync(reason, returned ? "a player returned" : "a player joined");
}

// WP-LAN-2: H0 of the host's own load could not be taken - no SYNC can come from it. Never a frozen tick 0: every
// welcomed client hears why at once (SYNC_ABORT reason 4, sync id 0), the host's epoch begins alone (the welcomed are
// parked), the status line says why; the host's next load (or a resync) tries again.
bool HostAloneNoH0(Tick::Info& t, const Sync::LoadInfo& li) {
    int told = 0;
    for (int s = 1; s < kMaxPlayers; ++s) {
        if (g_ps[s].offered && !g_ps[s].decided) g_ps[s].decided = true;     // an earlier load's offer ends here too
        if (g_peer[s].st != PS_WELCOMED) continue;
        uint8_t a[kSyncAbortLen] = {};
        a[0] = SA_HOST_H0;
        Put32(a + 4, li.crc);
        if (SendMsg(s, T_SYNC_ABORT, a, sizeof(a), "SYNC_ABORT")) { ++told; ++g_nc.aborts; ++g_hs.aborts; }
    }
    Logger::Warn("Coop: session - H0 of the host's load %u ('%s') was NOT taken (%s) - no SYNC from it: %d client(s) told at once (SYNC_ABORT 4), "
                 "the host's epoch begins alone; its next load tries again.", li.serial, li.file, li.h0Why[0] ? li.h0Why : "?", told);
    NoteSyncFail(Lang::T("GOSPODARZ: BRAK HASZU H0 (%s) - GRASZ SAM; WCZYTAJ ZAPIS PONOWNIE", "HOST: NO H0 HASH (%s) - YOU PLAY ALONE; LOAD THE SAVE AGAIN"),
                 li.h0Why[0] ? li.h0Why : "?");
    EpochPlan plan{};
    plan.epoch = NextEpochNumber(1);
    plan.members = 1;
    plan.local = 0;
    plan.d0 = g_lastD ? g_lastD : g_d0;
    plan.deep = static_cast<uint16_t>(g_deepEvery < 0 ? 0 : (g_deepEvery > 0xFFFF ? 0xFFFF : g_deepEvery));
    Coop::Lock::RestoreSaved(t.engine, li.serial);
    if (!BeginEpochNow(t.game, &plan)) return false;
    for (int s = 1; s < kMaxPlayers; ++s) {
        if (g_peer[s].st != PS_WELCOMED) continue;
        uint8_t park[kParkLen] = {};
        Put16(park, plan.epoch);
        if (SendMsg(s, T_PARK, park, sizeof(park), "PARK")) { ++g_nc.parks; ++g_hs.parks; }
    }
    g_hs.serial = g_hs.usedSerial = li.serial;
    g_hs.reason = 0;
    g_hs.askedMs = 0.0;
    g_hs.resyncAsked = false;
    ++g_hs.alone;
    LsLine("E sync-noh0-alone epoch=%u load=%u told=%d\n", plan.epoch, li.serial, told);
    Sync::Go();
    return true;
}

// host, stage 260 with the network: the SYNC of the last load - see above. true = the epoch has begun.
bool HostTryStart(Tick::Info& t) {
    Sync::LoadInfo li{};
    const bool have = Sync::LastLoad(li);
    const double now = NowMs();
    if (have && li.h0Tried && !li.h0Valid) {
        // WP-LAN-2: the load is there, its H0 failed (not: still to come) - never a silent hold of tick 0
        if (li.serial != g_hs.usedSerial) return HostAloneNoH0(t, li);
        // the alone epoch of that load ended without a new load: a new save and its load in place (H0 again)
        if (g_hs.resyncAsked && !Sync::ResyncPending() && now - g_hs.askedMs > 15000.0) g_hs.resyncAsked = false;
        if (!g_hs.resyncAsked) AskResync(SR_RESYNC, "the epoch ended without a new load");
        return false;
    }
    if (!have || !li.h0Valid) {
        const uint32_t sig = 0x80000000u | li.serial;
        if (sig != g_waitSig) {
            g_waitSig = sig;
            Logger::Info("Coop: session - the host holds level tick %u: no H0 of a load yet (last load %u) - an epoch begins only from a load.",
                         Cmd::LevelTick(), li.serial);
        }
        // WP-LAN-1: the first level of this process began without a load (a mission started, not loaded): the SYNC's own
        // save and its load in place make that load (docs\COOP_PLAN.md §5.2 - CoopSync instead of Restart)
        if (!have) {
            if (g_hs.resyncAsked && !Sync::ResyncPending() && now - g_hs.askedMs > 15000.0) g_hs.resyncAsked = false;
            if (!g_hs.resyncAsked) AskResync(SR_START, "the level began without a load");
        }
        return false;
    }
    // never twice from one load (§3.5: never from the live state) - a new save and its load first
    if (li.serial == g_hs.usedSerial) {
        // (a SYNC's save that never came - refused or failed in coop_sync - is asked again after 15 s)
        if (g_hs.resyncAsked && !Sync::ResyncPending() && now - g_hs.askedMs > 15000.0) g_hs.resyncAsked = false;
        if (!g_hs.resyncAsked) AskResync(SR_RESYNC, "the epoch ended without a new load");
        return false;
    }
    g_hs.resyncAsked = false;                   // the load is here (the SYNC's or another of the host - a fresh file either way)
    if (g_hs.serial != li.serial) {
        // a new load: its file to every welcomed client
        int welcomed = 0;
        for (int s = 1; s < kMaxPlayers; ++s) {
            g_ps[s] = PeerSync{};
            if (g_peer[s].st == PS_WELCOMED) ++welcomed;
        }
        const uint8_t reason = g_hs.reason ? g_hs.reason : SR_START;
        if (!g_hs.askedMs) g_hs.askedMs = li.doneMs;
        if (welcomed == 0 && g_holdForPlayer) {
            // WP-LAN-1: the host waits at tick 0 of its load for the first client - his WELCOME brings the offer here
            if (g_holdLogged != li.serial) {
                g_holdLogged = li.serial;
                Logger::Info("Coop: session - the host holds level tick %u (load %u '%s', H0 taken) for the first player - the SYNC of this "
                             "load goes to him when he is welcomed.", Cmd::LevelTick(), li.serial, li.file);
                LsLine("E hold-for-player load=%u\n", li.serial);
            }
            return false;
        }
        if (welcomed == 0) {
            EpochPlan plan{};
            plan.epoch = NextEpochNumber(1);
            plan.members = 1;
            plan.local = 0;
            plan.d0 = g_lastD ? g_lastD : g_d0;
            plan.deep = static_cast<uint16_t>(g_deepEvery < 0 ? 0 : (g_deepEvery > 0xFFFF ? 0xFFFF : g_deepEvery));
            Coop::Lock::RestoreSaved(t.engine, li.serial);      // WP-32: the SYNC save's lock table, when this load read that file
            if (!BeginEpochNow(t.game, &plan)) return false;
            g_hs.serial = g_hs.usedSerial = li.serial;
            g_hs.reason = 0;
            g_hs.askedMs = 0.0;
            ++g_hs.alone;
            LsLine("E sync-alone epoch=%u\n", plan.epoch);
            Sync::Go();
            return true;
        }
        if (!ReadOffer(li)) {
            AskResync(SR_RESYNC, "the load's file is not readable as it was loaded");
            return false;
        }
        g_hs.serial = li.serial;
        g_hs.offeredMs = now;
        g_syncFail[0] = 0;                      // WP-LAN-2: a new SYNC - the last failure is no longer the state
        for (int s = 1; s < kMaxPlayers; ++s) {
            if (g_peer[s].st == PS_WELCOMED) OfferTo(s, reason);
        }
        return false;
    }
    // offered: every client offered decided?
    if (g_earlyOffer) {
        // WP-41: offered before the host's own PostInitialize (its windows) - the 90 s count from now, when the host is ready
        g_earlyOffer = false;
        g_hs.offeredMs = now;
    }
    bool waiting = false;
    uint8_t members = 1;
    int nOffered = 0, nReady = 0;
    for (int s = 1; s < kMaxPlayers; ++s) {
        PeerSync& ps = g_ps[s];
        Peer& p = g_peer[s];
        if (!ps.offered) continue;
        ++nOffered;
        if (ps.decided) { if (ps.member) { members |= static_cast<uint8_t>(1u << s); ++nReady; } continue; }
        if (p.st != PS_WELCOMED) {
            ps.decided = true;
            Logger::Warn("Coop: session - player %d left the SYNC %u (%s) - the epoch begins without him.", s, ps.id, PeerStName(p));
            continue;
        }
        if (!p.ready) {
            if (g_peerStatus[s] == ST_READING) {
                // WP-41: he reads a window of the level's start (PostInitialize) - no timeout while he reads
                waiting = true;
                g_hs.offeredMs = now;
                continue;
            }
            if (now - g_hs.offeredMs > kSyncTimeoutMs) {
                ps.decided = true;
                ++g_hs.timeouts;
                uint8_t a[kSyncAbortLen] = {};
                a[0] = 3;
                Put32(a + 4, li.crc);
                Put64(a + 8, li.h0Core);
                Put64(a + 16, li.h0Camera);
                Put32(a + 24, ps.id);
                SendMsg(s, T_SYNC_ABORT, a, sizeof(a), "SYNC_ABORT");
                Logger::Warn("Coop: session - player %d gave no SYNC_READY for SYNC %u within %.0f s - the epoch begins without him (PARK).", s, ps.id,
                             kSyncTimeoutMs / 1000.0);
                NoteSyncFail(Lang::T("GRACZ %d NIE ODPOWIEDZIAL W 90 S - GRASZ SAM; WCZYTAJ ZAPIS, BY SPROBOWAC PONOWNIE",
                                     "PLAYER %d DID NOT ANSWER IN 90 S - YOU PLAY ALONE; LOAD A SAVE TO TRY AGAIN"), s);
            } else {
                waiting = true;
            }
            continue;
        }
        p.ready = false;
        const bool equal = ps.status == RS_OK && p.core == li.h0Core && p.camera == li.h0Camera;
        if (!equal) {
            // a load error (§3.5 step 6): SYNC_ABORT; one retry with the same file, then the epoch goes without him.
            // WP-LAN-2: a failure of the client's own machine (it could not store / load the file or take H0) is
            // aborted at once - the same file would fail the same way; a different H0 or a damaged file get the retry
            const bool retry = ps.retries < 1 && (ps.status == RS_OK || ps.status == RS_FILE);
            uint8_t a[kSyncAbortLen] = {};
            a[0] = ps.status != RS_OK ? SA_CLIENT : SA_H0;
            if (retry) NoteSyncFail(Lang::T("GRACZ %d: %s - PONOWNA PROBA", "PLAYER %d: %s - TRYING AGAIN"), s, ReadyStatusText(ps.status));
            else NoteSyncFail(Lang::T("GRACZ %d: %s - GRASZ SAM; WCZYTAJ ZAPIS, BY SPROBOWAC PONOWNIE", "PLAYER %d: %s - YOU PLAY ALONE; LOAD A SAVE TO TRY AGAIN"),
                              s, ReadyStatusText(ps.status));
            a[1] = retry ? 1 : 0;
            Put32(a + 4, li.crc);
            Put64(a + 8, li.h0Core);
            Put64(a + 16, li.h0Camera);
            Put32(a + 24, ps.id);
            SendMsg(s, T_SYNC_ABORT, a, sizeof(a), "SYNC_ABORT");
            ++g_nc.aborts;
            ++g_hs.aborts;
            Logger::Warn("Coop: session - SYNC %u: player %d %s (status %u; its H0 core %016llX camera %016llX, the host's core %016llX camera %016llX) - "
                         "SYNC_ABORT%s.", ps.id, s, ps.status != RS_OK ? "could not load the file" : "has ANOTHER H0", ps.status,
                         static_cast<unsigned long long>(p.core), static_cast<unsigned long long>(p.camera), static_cast<unsigned long long>(li.h0Core),
                         static_cast<unsigned long long>(li.h0Camera), retry ? ", the retry follows" : ", no more retries - the epoch begins without him");
            LsLine("E sync-abort id=%u player=%d status=%u retry=%d\n", ps.id, s, ps.status, retry ? 1 : 0);
            if (retry) {
                ++ps.retries;
                ++g_hs.retries;
                if (OfferTo(s, SR_RETRY)) { waiting = true; g_hs.offeredMs = now; }
                else ps.decided = true;
            } else {
                ps.decided = true;
            }
            continue;
        }
        ps.decided = true;
        ps.member = true;
        members |= static_cast<uint8_t>(1u << s);
        ++nReady;
    }
    if (waiting) {
        const uint32_t sig = (li.serial << 12) | (static_cast<uint32_t>(nOffered) << 4) | static_cast<uint32_t>(nReady);
        if (sig != g_waitSig) {
            g_waitSig = sig;
            Logger::Info("Coop: session - the host holds level tick %u (load %u '%s', H0 taken): SYNC offered to %d client(s), %d ready with an equal H0 - "
                         "the epoch begins when every one is decided.", Cmd::LevelTick(), li.serial, li.file, nOffered, nReady);
        }
        return false;
    }
    EpochPlan plan{};
    plan.epoch = NextEpochNumber(members);
    plan.members = members;
    plan.local = 0;
    plan.d0 = g_lastD ? g_lastD : g_d0;
    plan.deep = static_cast<uint16_t>(g_deepEvery < 0 ? 0 : (g_deepEvery > 0xFFFF ? 0xFFFF : g_deepEvery));
    Coop::Lock::RestoreSaved(t.engine, li.serial);            // WP-32: the SYNC save's lock table, when this load read that file
    if (!BeginEpochNow(t.game, &plan)) return false;    // the window is set inside, before SYNC_GO goes out
    if (members != 1) g_syncFail[0] = 0;                    // WP-LAN-2: an epoch with the others - no failure to show
    if (members != 1 && g_holdForPlayer) {
        g_holdForPlayer = false;                            // WP-LAN-1: the first epoch with a client began
        Logger::Info("Coop: session - the first epoch with a client began - the host no longer waits for a player at its loads.");
    }
    const uint32_t seed = Det::SharedState();
    uint8_t lockTable[Coop::Lock::kTableBytes];
    Coop::Lock::Encode(t.engine, lockTable);                  // WP-32: the table of the epoch's start (non-members already free)
    uint32_t v1C = 0;
    uint8_t v51 = 0, v53 = 0;
    ProfileFields(v1C, v51, v53);
    int parked = 0;
    for (int s = 1; s < kMaxPlayers; ++s) {
        Peer& p = g_peer[s];
        if (members & (1u << s)) {
            uint8_t go[kSyncGoLen] = {};
            Put16(go + 0, plan.epoch);
            go[2] = plan.members;
            go[3] = plan.d0;
            Put16(go + 4, plan.deep);
            Put16(go + 6, Ff::SessionOn() ? 1 : 3);   // the profile's fields; 1.4.2: bit 1 = the friendly fire is OFF
            Put32(go + 8, seed);
            Put64(go + 12, li.h0Core);
            Put64(go + 20, li.h0Camera);
            Put32(go + 28, li.crc);
            Put32(go + 32, li.size);
            Put32(go + 36, g_ps[s].id);
            Put32(go + 40, v1C);
            go[44] = v53;
            std::memcpy(go + 48, lockTable, Coop::Lock::kTableBytes);   // WP-32: protocol 5
            p.ready = false;
            if (SendMsg(s, T_SYNC_GO, go, sizeof(go), "SYNC_GO")) {
                ++g_nc.gos;
                Logger::Info("Coop: session - SYNC_GO to player %d '%s' (SYNC %u): epoch %u, players 0x%X, D0=%u, N=%u, seed %08X, lock table "
                             "%02X%02X%02X%02X%02X%02X%02X%02X/%02X%02X%02X%02X%02X%02X%02X%02X.", s, p.name, g_ps[s].id, plan.epoch, plan.members, plan.d0,
                             plan.deep, seed, lockTable[0], lockTable[1], lockTable[2], lockTable[3], lockTable[4], lockTable[5], lockTable[6], lockTable[7],
                             lockTable[8], lockTable[9], lockTable[10], lockTable[11], lockTable[12], lockTable[13], lockTable[14], lockTable[15]);
            }
        } else if (p.st == PS_WELCOMED) {
            uint8_t park[kParkLen] = {};
            Put16(park, plan.epoch);
            if (SendMsg(s, T_PARK, park, sizeof(park), "PARK")) { ++g_nc.parks; ++g_hs.parks; ++parked; }
            Logger::Warn("Coop: session - PARK to player %d: the epoch %u begins without him.", s, plan.epoch);
        }
    }
    g_hs.usedSerial = li.serial;
    ++g_hs.done;
    const double from = g_hs.askedMs > 0.0 ? g_hs.askedMs : g_hs.offeredMs;
    g_hs.lastMs = now - from;
    if (g_hs.lastMs > g_hs.maxMs) g_hs.maxMs = g_hs.lastMs;
    Logger::Info("Coop: session - SYNC done (%s, load %u '%s' %s): epoch %u with players 0x%X (%d parked) - %.0f ms from the trigger, %.0f ms from the "
                 "offer.", SyncReasonText(g_hs.reason ? g_hs.reason : SR_START), li.serial, li.file, li.inPlace ? "in place" : "a new RHGame", plan.epoch,
                 plan.members, parked, g_hs.lastMs, now - g_hs.offeredMs);
    LsLine("E sync-go epoch=%u members=%u d0=%u deep=%u ms=%.0f\n", plan.epoch, plan.members, plan.d0, plan.deep, g_hs.lastMs);
    g_hs.reason = 0;
    g_hs.askedMs = 0.0;
    Sync::Go();                                 // (the load gate's hold was released before H0 could be taken: no effect)
    return true;
}

// client: SYNC_READY (status RS_OK with H0, or why not)
void SendReady(uint8_t status, const Sync::LoadInfo* li) {
    uint8_t m[kSyncReadyLen] = {};
    Put32(m + 0, g_cs.id);
    Put32(m + 4, li ? li->size : g_cs.size);
    Put32(m + 8, li ? li->crc : g_cs.crc);
    if (li) {
        uint64_t core = li->h0Core;
        if (g_cs.h0Bad) { core ^= 0x0123456789ABCDEFull; g_cs.h0Bad = false; Logger::Warn("Coop: session - TEST: this SYNC_READY carries a WRONG H0 core."); }
        Put64(m + 12, core);
        Put64(m + 20, li->h0Camera);
        Put64(m + 28, li->h0Total);
        Put32(m + 36, li->h0Tick);
        std::memcpy(m + 44, li->file, std::strlen(li->file) < 27 ? std::strlen(li->file) : 27);
    }
    Put16(m + 40, g_ls->Epoch());
    m[42] = status;
    if (!SendMsg(0, T_SYNC_READY, m, sizeof(m), "SYNC_READY")) return;
    g_cs.readySent = true;
    g_cs.status = status;
    ++g_cs.readies;
    ++g_nc.readies;
    if (li && status == RS_OK) {
        g_readySerial = li->serial;
        g_cs.loadMs = NowMs();
        Logger::Info("Coop: session - SYNC_READY to the host (SYNC %u): load %u '%s' (%u bytes, CRC %08X), H0 core %016llX camera %016llX before level tick %u - "
                     "%.0f ms after SYNC_BEGIN; tick 0 held until SYNC_GO.", g_cs.id, li->serial, li->file, li->size, li->crc,
                     static_cast<unsigned long long>(li->h0Core), static_cast<unsigned long long>(li->h0Camera), li->h0Tick, NowMs() - g_cs.beginMs);
    } else {
        Logger::Warn("Coop: session - SYNC_READY to the host (SYNC %u) with status %u (%s) - this machine has no H0 of the file; the host aborts "
                     "this SYNC for it at once.", g_cs.id, status, ReadyStatusText(status));
    }
}

// client, stage 260 with the network: the SYNC's load is done (H0 taken) - SYNC_READY once per SYNC. WP-LAN-2: never a
// silent stall - a load the game refused (RS_LOAD) or an H0 that could not be taken (RS_H0) is said at once, also from
// the pulse (failuresOnly: a refused load leaves no level, so stage 260 never comes)
void ClientReady(bool failuresOnly = false) {
    if (!g_welcomed || !g_cs.pending || !g_cs.fileOk || g_cs.readySent) return;
    Sync::LoadInfo li{};
    if (!Sync::LastLoad(li) || li.serial <= g_cs.loadSerialBefore || _stricmp(li.file, Sync::kSyncSlot) != 0 || li.crc != g_cs.crc) return;
    if (!li.ok) {
        NoteSyncFail("%s", Lang::T("GRA NIE WCZYTALA STANU GOSPODARZA - CZEKAM NA PONOWNA PROBE GOSPODARZA",
                                   "THE GAME DID NOT LOAD THE HOST STATE - WAITING FOR THE HOST TO RETRY"));
        SendReady(RS_LOAD, &li);
        return;
    }
    if (!li.h0Valid) {
        if (!li.h0Tried) return;                // H0 still to come (the load gate)
        NoteSyncFail(Lang::T("BRAK HASZU H0 PO WCZYTANIU (%s)", "NO H0 HASH AFTER THE LOAD (%s)"), li.h0Why[0] ? li.h0Why : "?");
        SendReady(RS_H0, &li);
        return;
    }
    if (failuresOnly) return;
    SendReady(RS_OK, &li);
}

// client: SYNC_BEGIN - the epoch ends, the file is awaited
void ClientBegin(const uint8_t* m) {
    const uint32_t id = Get32(m + 0), level = Get32(m + 8), size = Get32(m + 12);
    const uint8_t reason = m[4];
    if (!id || reason < SR_START || reason > SR_DIVERGENCE || !LevelIdOk(level) || size < kFileSaveMin || size > kFileSaveMax) {
        LeaveForProtocol("a SYNC_BEGIN out of its bounds", "the SYNC's fields");
        return;
    }
    if (g_ls->InEpoch()) EndEpochNow("SYNC_BEGIN from the host");
    g_goHeldValid = false;
    g_syncFail[0] = 0;                          // WP-LAN-2: a new SYNC (also the retry) - the last failure is no longer the state
    const uint32_t begins = g_cs.begins, files = g_cs.files, refused = g_cs.fileRefused, readies = g_cs.readies, epochs = g_cs.epochs;
    const double lastMs = g_cs.lastMs, maxMs = g_cs.maxMs;
    const bool h0Bad = g_cs.h0Bad;
    g_cs = ClientSync{};
    g_cs.begins = begins + 1; g_cs.files = files; g_cs.fileRefused = refused; g_cs.readies = readies; g_cs.epochs = epochs;
    g_cs.lastMs = lastMs; g_cs.maxMs = maxMs; g_cs.h0Bad = h0Bad;
    g_cs.pending = true;
    g_cs.id = id;
    g_cs.reason = reason;
    g_cs.flags = m[5];
    g_cs.level = level;
    g_cs.size = size;
    g_cs.crc = Get32(m + 16);
    g_cs.v1C = Get32(m + 20);
    g_cs.v53 = m[24];
    g_cs.beginMs = NowMs();
    char lv[3] = { static_cast<char>(level & 0xFF), static_cast<char>((level >> 8) & 0xFF), 0 };
    Logger::Info("Coop: session - SYNC_BEGIN %u from the host (%s): level %s, %u bytes, CRC %08X, its profile +0x1C=%u +0x53=%u - the epoch ended, the file "
                 "comes.", id, SyncReasonText(reason), lv, size, g_cs.crc, g_cs.v1C, g_cs.v53);
    if (reason == SR_DIVERGENCE) Lan::Notice(Lang::T("ROZJAZD STANU - GOSPODARZ SYNCHRONIZUJE GRE", "OUT OF SYNC - THE HOST SYNCS THE GAME"), 3500);   // WP-LAN-3: both screens
    LsLine("E sync-begin id=%u reason=%u level=%s size=%u\n", id, reason, lv, size);
}

// client: the SYNC's file - checked (size, CRC, "GSHR" 0x30, the level), stored as "CoopSync" in the co-op save folder,
// the host's profile fields in, the load asked
void ClientFile(const NetEvent& ev) {
    if (!g_welcomed) { LeaveForProtocol("a file before WELCOME", "the order of the session's messages"); return; }
    if (ev.type != kFileSave) { LeaveForProtocol("a file of an unknown kind", "the SYNC's file"); return; }
    if (!g_cs.pending || ev.a != g_cs.id) {
        Logger::Info("Coop: session - the file of SYNC %u (now %u%s) - an earlier SYNC's, ignored.", ev.a, g_cs.id, g_cs.pending ? "" : ", none pending");
        return;
    }
    const uint8_t* d = ev.data.data();
    const size_t n = ev.data.size();
    const char* bad = nullptr;
    if (g_cs.fileOk) bad = "a second file for this SYNC";
    else if (n != g_cs.size) bad = "its size is not SYNC_BEGIN's";
    else if (NetProto::Crc32(0, d, n) != g_cs.crc || ev.c != g_cs.crc) bad = "its CRC is not SYNC_BEGIN's";
    else if (std::memcmp(d, kSaveMagic, 8) != 0) bad = "not a save of the game (GSHR 0x30)";
    else if (Get32(d + 8) != g_cs.level || ev.b != g_cs.level) bad = "its level is not SYNC_BEGIN's";
    if (bad) {
        ++g_cs.fileRefused;
        Logger::Warn("Coop: session - the file of SYNC %u (%u bytes) REFUSED: %s.", g_cs.id, static_cast<unsigned>(n), bad);
        SendReady(RS_FILE, nullptr);
        return;
    }
    char path[MAX_PATH] = {}, err[200] = {};
    wchar_t wpath[MAX_PATH] = {};
    uint8_t status = RS_OK;
    if (!Sync::SyncFilePath(path, sizeof(path), err, sizeof(err))) status = RS_STORE;
    else if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH) || !Net::SaveBuffer(wpath, d, n)) {
        status = RS_STORE;
        std::snprintf(err, sizeof(err), "%s could not be written", path);
    }
    if (status == RS_OK && (g_cs.flags & 1)) {
        // the host's fields that steer the simulation (§2.17), before the load (WP-13: the load and the ticks with them)
        Sync::ProfileFields f{};
        f.has1C = f.has53 = true;
        f.v1C = g_cs.v1C;
        f.v53 = g_cs.v53;
        Sync::InsertProfile(f);
    }
    Sync::LoadInfo li{};
    g_cs.loadSerialBefore = Sync::LastLoad(li) ? li.serial : 0;
    if (status == RS_OK && !Sync::RequestSyncLoad(err, sizeof(err))) status = RS_LOAD;
    if (status != RS_OK) {
        ++g_cs.fileRefused;
        Logger::Warn("Coop: session - the file of SYNC %u not loaded here: %s.", g_cs.id, err);
        SendReady(status, nullptr);
        return;
    }
    g_cs.fileOk = true;
    g_cs.loadAsked = true;
    g_cs.fileMs = NowMs();
    ++g_cs.files;
    Logger::Info("Coop: session - the file of SYNC %u stored as %s (%u bytes, CRC %08X) %.0f ms after SYNC_BEGIN - its load asked (%s).", g_cs.id, path,
                 static_cast<unsigned>(n), g_cs.crc, g_cs.fileMs - g_cs.beginMs, Cmd::LevelActive() ? "in the level" : "from the main menu");
}

// client: the held SYNC_GO - true when it is done with (applied or refused), false = not now (a tick or a phase runs)
bool ClientApplyGo() {
    const uint8_t* m = g_goHeld;
    if (g_runPending || Coop::Context() != Ctx::Live) return false;
    EpochPlan plan{};
    plan.epoch = static_cast<uint16_t>(Get16(m + 0));
    plan.members = m[2];
    plan.d0 = m[3];
    plan.deep = static_cast<uint16_t>(Get16(m + 4));
    plan.local = g_me;
    const uint16_t flags = static_cast<uint16_t>(Get16(m + 6));
    const uint32_t seed = Get32(m + 8);
    const uint64_t hCore = Get64(m + 12), hCam = Get64(m + 20);
    const uint32_t id = Get32(m + 36);
    Sync::LoadInfo li{};
    const bool have = Sync::LastLoad(li) && li.h0Valid;
    uint8_t* game = *reinterpret_cast<uint8_t* const volatile*>(kAddrGame);
    const char* why = nullptr;
    if (!g_welcomed) why = "before WELCOME";
    else if (!g_cs.pending || id != g_cs.id || !g_cs.readySent || g_cs.status != RS_OK) why = "not the SYNC this machine answered";
    else if (!Cmd::LevelActive() || !game || game != g_holdGame) why = "no level held at tick 0 here";
    else if (!have || li.serial != g_readySerial) why = "not the load this machine reported";
    else if (hCore != li.h0Core || hCam != li.h0Camera) why = "the host's H0 differs from this machine's";
    else if (!(plan.members & 1u) || !(plan.members & (1u << g_me)) || (plan.members & ~0x0Fu)) why = "the players do not hold the host and this machine";
    else if (plan.d0 < 1 || plan.d0 > kMaxDelay) why = "D0 out of 1..15";
    if (why) {
        ++g_nc.refusedGo;
        Logger::Warn("Coop: session - SYNC_GO (SYNC %u, epoch %u, players 0x%X, D0 %u, host's H0 core %016llX camera %016llX) REFUSED: %s (this SYNC %u, "
                     "load %u, H0 core %016llX camera %016llX) - no epoch here.", id, plan.epoch, plan.members, plan.d0,
                     static_cast<unsigned long long>(hCore), static_cast<unsigned long long>(hCam), why, g_cs.id, li.serial,
                     static_cast<unsigned long long>(li.h0Core), static_cast<unsigned long long>(li.h0Camera));
        return true;
    }
    if (flags & 1) {
        Sync::ProfileFields f{};
        f.has1C = f.has53 = true;
        f.v1C = Get32(m + 40);
        f.v53 = m[44];
        if (f.v1C != g_cs.v1C || f.v53 != g_cs.v53) Sync::InsertProfile(f);
    }
    if (seed) Det::SetSessionSeed(seed);        // the shared generator at the epoch's start = the host's
    {
        // WP-32 (protocol 5): the host's lock table - the owners of the selection H0 covered, each hero to his player again
        char lw[96] = {};
        if (!Coop::Lock::Apply(*reinterpret_cast<uint8_t* const volatile*>(kAddrEngine), m + 48, plan.members, lw, sizeof(lw)))
            Logger::Warn("Coop: session - SYNC_GO (SYNC %u): the host's lock table does not fit this machine's state: %s - what fits is applied.", id, lw);
    }
    if (g_ls->InEpoch()) EndEpochNow("the host began a new epoch");
    g_goFriendlyFire = (flags & 2) == 0;        // 1.4.2 (protocol 10)
    if (!BeginEpochNow(game, &plan)) return true;
    g_cs.pending = false;
    g_syncFail[0] = 0;                          // WP-LAN-2: an epoch with the host - no failure to show
    ++g_cs.epochs;
    g_cs.lastMs = NowMs() - g_cs.beginMs;
    if (g_cs.lastMs > g_cs.maxMs) g_cs.maxMs = g_cs.lastMs;
    Logger::Info("Coop: session - SYNC %u done here: epoch %u begins %.0f ms after SYNC_BEGIN (file %.0f ms, load + H0 %.0f ms); seed %08X.", id, plan.epoch,
                 g_cs.lastMs, g_cs.fileMs - g_cs.beginMs, g_cs.loadMs - g_cs.fileMs, seed);
    LsLine("E sync-go epoch=%u members=%u d0=%u deep=%u ms=%.0f\n", plan.epoch, plan.members, plan.d0, plan.deep, g_cs.lastMs);
    Sync::Go();                                 // (no effect unless the load gate still holds)
    return true;
}

// A received INPUT (WP-21c): first the session's order (the host: only from a welcomed client), then coop_valid - every
// command and control record by the allow-list, the hero ids and actions (Valid::OnReceipt) - and only then the lockstep
// core, which checks the frame whole (WP-20 §2.7). A refusal at the host drops that client (BYE Kicked, detail 0x40 +
// reason / 0x80 + the core's error); at a client a frame of the host ends the session with it, a frame of another client
// (relayed by the host's transport before the host's game thread saw it) is dropped here - the host drops its sender.
void OnNetInput(const NetEvent& ev) {
    ++g_nc.inputs;
    const uint8_t* p = ev.data.data();
    const size_t n = ev.data.size();
    const uint8_t player = n > kInputStampOffset ? p[kInputStampOffset] : 0xFF;     // stamped by the host's transport
    if (g_role == NR_HOST && (ev.slot < 1 || ev.slot >= kMaxPlayers || g_peer[ev.slot].st != PS_WELCOMED)) {
        ++g_nc.orderDrops;
        Valid::CountOrder();
        DropForProtocol(ev.slot, static_cast<uint8_t>(kDropDetail + V_ORDER), "INPUT before WELCOME", "the order of the session's messages");
        return;
    }
    if (!g_ls->InEpoch()) { ++g_nc.inputsIgnored; return; }
    // the validation of the content: only frames of the running epoch (older ones the core drops silently; the
    // transport's window already refused newer ones)
    if (n >= kInputHeader && static_cast<uint16_t>(Get16(p)) == g_ls->Epoch()) {
        Valid::Info vi;
        if (!Valid::OnReceipt(p, n, player, vi)) {
            char what[96];
            std::snprintf(what, sizeof(what), "frame %u: %s (category %u code %u param %u arg %u, event %d)", Get32(p + 2),
                          ValidProto::ReasonText(vi.reason), vi.cat, vi.code, vi.param, vi.arg, vi.event);
            if (g_role == NR_HOST) {
                DropForProtocol(ev.slot, static_cast<uint8_t>(kDropDetail + vi.reason), what, vi.why);
            } else if (player == kHostPlayer) {
                LeaveForProtocol(what, vi.why);
            } else {
                ++g_nc.relayIgnored;
                NoteLimited(g_st.anomalies, 20, "a frame of player %u relayed by the host REFUSED here (%s: %s) - dropped; the host drops its sender.",
                            player, what, vi.why);
            }
            return;
        }
    }
    LsInputInfo info;
    const int from = g_role == NR_HOST ? static_cast<int>(ev.slot) : 0;
    const LsInput r = g_ls->OnInput(p, n, from, &info);
    if (r == LsInput::Ignored) { ++g_st.ignored; return; }
    if (r != LsInput::Rejected) return;
    ++g_nc.rejectedFrames;
    Logger::Warn("Coop: session - the frame %u (epoch %u) of player %u from %s REJECTED by the lockstep core: %s / %s.", info.frame, info.epoch, info.player,
                 g_role == NR_HOST ? "a client" : "the host", Lockstep::ErrorText(info.error), InputErrText(info.parse));
    if (g_role == NR_HOST) {
        Valid::CountCore();
        char what[64];
        std::snprintf(what, sizeof(what), "frame %u rejected by the lockstep core", info.frame);
        DropForProtocol(from, static_cast<uint8_t>(kCoreDetail + static_cast<uint8_t>(info.error)), what, Lockstep::ErrorText(info.error));
    } else if (info.player != kHostPlayer && info.player != 0xFF) {
        // another client's frame (relayed): not the host's fault - the host's core rejects it too and drops its sender
        ++g_nc.relayIgnored;
        NoteLimited(g_st.anomalies, 20, "a relayed frame of player %u rejected by the core here (%s) - ignored; the host drops its sender.", info.player,
                    Lockstep::ErrorText(info.error));
    } else {
        EndEpochNow("a frame of the host was rejected (the resync: WP-22)");
    }
}

// ---- WP-43: who left, the game goes on; the client's return ticket -------------------------------------------------------
// host: the name of player s for the status line (before his Peer is cleared)
void NoteGone(int s, int kind) {
    CleanName(g_peer[s].name, g_goneName, sizeof(g_goneName));
    if (!g_goneName[0]) std::snprintf(g_goneName, sizeof(g_goneName), Lang::T("Gracz %d", "Player %d"), s + 1);
    g_goneKind = kind;
    g_goneMs = NowMs();
}
bool MemberNow(int s) { return g_ls->InEpoch() && (g_ls->Members() & (1u << s)) != 0; }

// host: the running epoch goes on without player s - a SYNC from the host's state (§3.5: the players change only through a
// SYNC; with nobody else connected the host's next epoch is its own), his heroes go free when that epoch begins (coop_lock)
void GoOnWithout(int s, const char* what) {
    if (!MemberNow(s)) return;
    char why[128];
    std::snprintf(why, sizeof(why), "player %d '%s' %s - the game goes on without him", s, g_goneName, what);
    ++g_wentOn;
    Logger::Warn("Coop: session - WP-43: %s (epoch %u ends at level tick %u; a SYNC from the host's state, his heroes go free).", why, g_epochNo,
                 Cmd::LevelTick());
    LsLine("E went-on player=%d what=%s\n", s, what);
    AskResync(SR_RESYNC, why);
}

// client: the ticket file in the co-op save folder - the place and token of the last AUTH_OK, so that a restarted game returns
// into its place (the transport's return) instead of joining as a new player while that place waits (docs\coop\WP-22.md §8.5)
struct TicketFile {
    char     magic[4];                  // "SFRT"
    uint16_t version, port;
    uint32_t addrHash;                  // the host's address as typed and the port
    uint8_t  slot, pad[3];
    uint8_t  token[16];
    uint64_t savedAt;                   // FILETIME (UTC)
    uint32_t crc;                       // CRC-32 of the bytes before it
};
constexpr uint64_t kTicketMaxAge = 30ull * 60ull * 10000000ull;     // 30 minutes (the host's place waits 120 s anyway)
char      g_joinAddr[128] = {};
unsigned  g_joinPort = 0;

bool TicketPath(char* out, size_t size) {
    const char* root = SaveRoot::FullPath();
    if (!root || !root[0]) return false;
    std::snprintf(out, size, "%s\\coop_return.bin", root);
    return true;
}
uint32_t AddrHash(const char* a, unsigned port) {
    uint32_t h = 2166136261u;
    for (; a && *a; ++a) h = (h ^ static_cast<uint8_t>(*a >= 'A' && *a <= 'Z' ? *a - 'A' + 'a' : *a)) * 16777619u;
    return h ^ (port * 0x9E3779B1u);
}
uint64_t NowFileTime() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}
uint32_t TicketCrc(const TicketFile& t) { return NetProto::Crc32(0, reinterpret_cast<const uint8_t*>(&t), offsetof(TicketFile, crc)); }

void SaveTicket() {
    TicketFile t{};
    uint8_t slot = 0;
    char path[MAX_PATH];
    if (!g_net || !g_net->ReturnTicket(slot, t.token) || !TicketPath(path, sizeof(path))) return;
    std::memcpy(t.magic, "SFRT", 4);
    t.version = 1;
    t.port = static_cast<uint16_t>(g_joinPort);
    t.addrHash = AddrHash(g_joinAddr, g_joinPort);
    t.slot = slot;
    t.savedAt = NowFileTime();
    t.crc = TicketCrc(t);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = h != INVALID_HANDLE_VALUE;
    DWORD n = 0;
    if (ok) ok = WriteFile(h, &t, sizeof(t), &n, nullptr) && n == sizeof(t);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    SecureZeroMemory(&t, sizeof(t));
    if (ok) {
        ++g_ticketSaves;
        Logger::Info("Coop: session - the return ticket (player %u) kept in the co-op save folder: a restarted game returns into this place.", slot);
    } else {
        NoteLimited(g_st.anomalies, 3, "the return ticket could not be written (error %lu) - a restarted game joins as a new player.", GetLastError());
    }
}

bool LoadTicket(uint8_t& slot, uint8_t token[16], unsigned& ageSec) {
    char path[MAX_PATH];
    if (!TicketPath(path, sizeof(path))) return false;
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    TicketFile t{};
    DWORD n = 0;
    const bool read = ReadFile(h, &t, sizeof(t), &n, nullptr) && n == sizeof(t) && GetFileSize(h, nullptr) == sizeof(t);
    CloseHandle(h);
    const uint64_t now = NowFileTime();
    const bool ok = read && !std::memcmp(t.magic, "SFRT", 4) && t.version == 1 && t.crc == TicketCrc(t) && t.slot >= 1 && t.slot < kMaxPlayers &&
                    t.port == g_joinPort && t.addrHash == AddrHash(g_joinAddr, g_joinPort) && t.savedAt <= now && now - t.savedAt <= kTicketMaxAge;
    if (ok) {
        slot = t.slot;
        std::memcpy(token, t.token, 16);
        ageSec = static_cast<unsigned>((now - t.savedAt) / 10000000ull);
    }
    SecureZeroMemory(&t, sizeof(t));
    return ok;
}

void DeleteTicket(const char* why) {
    char path[MAX_PATH];
    if (TicketPath(path, sizeof(path)) && DeleteFileA(path)) Logger::Info("Coop: session - the return ticket removed (%s).", why);
}

// WP-44: administrator rights (asked once, on the game thread - never from DllMain)
bool Elevated() {
    static int cached = -1;
    if (cached < 0) cached = (Net::ProcessElevated() || g_fakeElevated) ? 1 : 0;
    return cached == 1;
}
// WP-44 (docs\COOP_PLAN.md §5.1): the game's "-GAMEPAD" option among the arguments (not the program's own path)
bool GamepadMode() {
    const char* p = GetCommandLineA();
    if (!p) return false;
    if (*p == '"') { ++p; while (*p && *p != '"') ++p; if (*p) ++p; }      // the program, quoted ...
    else while (*p && *p != ' ' && *p != '\t') ++p;                         // ... or not
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        const char* t = p;
        while (*p && *p != ' ' && *p != '\t') ++p;
        if (p - t == 8 && !_strnicmp(t, "-gamepad", 8)) return true;
    }
    return false;
}

void HostEvent(const NetEvent& ev) {
    const int s = ev.slot;
    const bool slotOk = s >= 1 && s < kMaxPlayers;
    switch (ev.kind) {
        case NetEventKind::ListenerOpened:
            g_listening = true;
            Logger::Info("Coop: session - the host listens on port %u%s.", ev.a, ev.b ? " (only for a returning player)" : "");
            break;
        case NetEventKind::ListenerClosed:
            g_listening = false;
            Logger::Info("Coop: session - the listener closed: %s.", Net::ReasonText(static_cast<NetReason>(ev.a)));
            break;
        case NetEventKind::PeerJoined:
            if (!slotOk) break;
            g_peer[s] = Peer{};
            g_rtt[s] = RttHist{};
            g_peer[s].st = PS_AUTHED;
            g_peer[s].since = NowMs();
            Logger::Info("Coop: session - player %d joined (%.*s) - waiting for its HELLO.", s, static_cast<int>(ev.data.size() < 60 ? ev.data.size() : 60),
                         ev.data.empty() ? "" : reinterpret_cast<const char*>(ev.data.data()));
            break;
        case NetEventKind::PeerRestored:
            if (!slotOk) break;
            ++g_nc.restored;
            g_peer[s].st = PS_AUTHED;
            g_peer[s].ready = false;
            g_peer[s].since = NowMs();
            g_peer[s].returned = true;
            g_ps[s] = PeerSync{};
            g_gone[s] = Gone{};
            NoteGone(s, 3);
            Logger::Warn("Coop: session - player %d '%s' is back on a new connection (his place's token) - HELLO again; %s.", s, g_goneName,
                         g_ls->InEpoch() ? "a SYNC takes him back into a new epoch after his WELCOME" : "a SYNC brings him in after his WELCOME");
            break;
        case NetEventKind::PeerLost: {
            if (!slotOk) break;
            ++g_nc.lost;
            const bool member = MemberNow(s);
            const bool known = g_peer[s].st == PS_WELCOMED;
            g_peer[s].st = PS_LOST;
            g_peer[s].ready = false;
            if (known) NoteGone(s, 2);
            if (member) g_gone[s] = Gone{ true, NowMs() };          // WP-43: the epoch goes on without him after the grace
            Logger::Warn("Coop: session - player %d '%s' LOST (%s/%u) - his place waits for the return; %s.", s, g_peer[s].name,
                         Net::ReasonText(static_cast<NetReason>(ev.a)), ev.b,
                         member ? "the epoch goes on without him in 3 s unless he is back (WP-43)" : "not a player of the running epoch");
            break;
        }
        case NetEventKind::PeerLeft: {
            if (!slotOk) break;
            const bool member = MemberNow(s);
            const NetReason why = static_cast<NetReason>(ev.a);
            if (g_peer[s].st == PS_WELCOMED || g_peer[s].st == PS_LOST) NoteGone(s, why == NetReason::ReturnWindowOver ? 4 : 1);
            g_peer[s] = Peer{};
            g_peerStatus[s] = 0;
            g_gone[s] = Gone{};
            Logger::Warn("Coop: session - player %d left (%s); his place is free.", s, Net::ReasonText(why));
            // WP-43: a member who left (BYE, kicked) - the game goes on without him NOW (it waited for his frames until WP-43)
            if (member) GoOnWithout(s, why == NetReason::Leaving ? "left the game" : "was dropped");
            break;
        }
        case NetEventKind::Message:
            ++g_nc.msgs;
            if (ev.type == T_INPUT) { OnNetInput(ev); break; }
            if (!slotOk) break;
            if (ev.type == T_HELLO && ev.data.size() >= kHelloV1Len && ev.data.size() <= kHelloLen) {
                // one HELLO per connection (Joined / LinkRestored): a second one is out of the session's order (WP-21c)
                if (g_peer[s].st == PS_AUTHED) HostHello(s, ev.data.data(), ev.data.size());
                else {
                    ++g_nc.orderDrops;
                    Valid::CountOrder();
                    DropForProtocol(s, static_cast<uint8_t>(kDropDetail + V_ORDER), "a second HELLO", "the order of the session's messages");
                }
            } else if (ev.type == T_SYNC_READY && ev.data.size() == kSyncReadyLen) {
                HostReady(s, ev.data.data());
            } else if (ev.type == T_STATUS && ev.data.size() == kStatusLen) {
                // WP-41: a client's STATUS (before WELCOME: ignored); a kind out of bounds is a protocol error
                const uint8_t* m = ev.data.data();
                if (g_peer[s].st != PS_WELCOMED) break;
                if (m[0] > ST_LAST || m[1] != 0 || Get16(m + 2) != 0 || Get32(m + 4) != 0) {
                    DropForProtocol(s, static_cast<uint8_t>(kDropDetail + V_CTL), "a STATUS out of its bounds", "the STATUS's fields");
                    break;
                }
                if (g_peerStatus[s] != m[0]) Logger::Info("Coop: session - STATUS of player %d: %u -> %u.", s, g_peerStatus[s], m[0]);
                g_peerStatus[s] = m[0];
            } else {
                NoteLimited(g_st.anomalies, 10, "message 0x%02X (%u bytes) from player %d not expected - ignored.", ev.type,
                            static_cast<unsigned>(ev.data.size()), s);
            }
            break;
        default:
            break;
    }
}

void ClientEvent(const NetEvent& ev) {
    switch (ev.kind) {
        case NetEventKind::Joined:
            g_me = ev.slot;
            g_joined = true;
            g_welcomed = false;
            g_readySerial = 0;
            g_cs.pending = false;
            g_hostLostMs = 0.0;
            Logger::Info("Coop: session - joined the host as player %u (session %08X, up to %u players).", ev.slot, ev.b, ev.a);
            SendHello();
            SaveTicket();                       // WP-43: a restarted game returns into this place
            break;
        case NetEventKind::LinkRestored:
            ++g_nc.restored;
            g_me = ev.slot;
            g_joined = true;
            g_welcomed = false;
            g_readySerial = 0;
            g_cs.pending = false;
            g_hostLostMs = 0.0;
            Logger::Warn("Coop: session - the link to the host is back (player %u) - HELLO again.", ev.slot);
            SendHello();
            SaveTicket();
            break;
        case NetEventKind::LinkLost:
            ++g_nc.lost;
            g_joined = false;
            g_welcomed = false;
            g_everLost = true;
            g_readySerial = 0;
            g_goHeldValid = false;
            g_cs.pending = false;
            g_hostLostMs = NowMs();
            Logger::Warn("Coop: session - the link to the host LOST (%s/%u) - the transport tries to return; after %.0f s without it the session "
                         "ends here and this game goes on alone (WP-43).", Net::ReasonText(static_cast<NetReason>(ev.a)), ev.b, kHostGoneMs / 1000.0);
            EndEpochNow("the link to the host was lost (the window parks; after the return a SYNC)");
            break;
        case NetEventKind::JoinFailed:
        case NetEventKind::Left: {
            if (ev.kind == NetEventKind::JoinFailed) ++g_nc.joinFails;
            const NetReason r = static_cast<NetReason>(ev.a);
            if (ev.kind == NetEventKind::Left) {
                // WP-43: the host ended the session (its BYE) / a return to it ended (the window, the host restarted, ...)
                if (r == NetReason::Leaving) g_hostEnded = 1;
                else if (g_hostLostMs > 0.0) g_hostEnded = 2;
                if (r == NetReason::Leaving || r == NetReason::Kicked) DeleteTicket(r == NetReason::Leaving ? "the host ended the session" : "dropped by the host");
            }
            g_endKindNext = ev.kind == NetEventKind::JoinFailed ? 1 : 2;
            g_endReasonNext = ev.a;
            std::snprintf(g_stopWhy, sizeof(g_stopWhy), "%s: %s/%u%s", ev.kind == NetEventKind::JoinFailed ? "joining failed" : "left the session",
                          Net::ReasonText(r), ev.b, r == NetReason::AuthFailed ? Lang::T(" - zle haslo albo gospodarz odrzuca polaczenia",
                                                                                         " - wrong password or the host refuses connections") : "");
            g_stopReq = true;
            Logger::Warn("Coop: session - %s.", g_stopWhy);
            break;
        }
        case NetEventKind::Message:
            ++g_nc.msgs;
            if (ev.type == T_INPUT) { OnNetInput(ev); break; }
            if (ev.type == T_WELCOME && ev.data.size() >= kWelcomeV1Len && ev.data.size() <= kWelcomeLen) {
                const uint8_t* m = ev.data.data();
                ++g_nc.welcomes;
                if (g_welcomed || !g_joined) { LeaveForProtocol("a WELCOME out of order", "the order of the session's messages"); break; }
                g_hostD0 = m[W_D0];
                g_hostDeep = static_cast<uint16_t>(Get16(m + W_DEEP));
                CopyName(g_hostName, sizeof(g_hostName), m + W_NAME, 32);
                if (Get16(m) != kSessionProto || ev.data.size() != kWelcomeLen || m[W_PLAYER] != g_me) {
                    Logger::Warn("Coop: session - WELCOME with protocol %u (%u bytes) / player %u (this side %u / %u) - the session leaves.",
                                 static_cast<unsigned>(Get16(m)), static_cast<unsigned>(ev.data.size()), m[W_PLAYER], kSessionProto, g_me);
                    std::snprintf(g_stopWhy, sizeof(g_stopWhy), Lang::T("Inna wersja protokolu sesji u gospodarza (%u, tu %u) - zainstaluj te sama wersje moda.",
                                                                        "Different session protocol at the host (%u, here %u) - install the same version of the mod."),
                                  static_cast<unsigned>(Get16(m)), kSessionProto);
                    g_endKindNext = 3;
                    g_stopReq = true;
                    break;
                }
                // the client's own check of the host (§4.7 "on both sides"): the host's identity digest = this machine's
                const uint64_t hd = Get64(m + W_DIGEST);
                if (hd != g_id.digest) {
                    Logger::Warn("Coop: session - WELCOME from the host '%s' with identity digest %016llX, this machine %016llX - the host did not "
                                 "check the handshake: the session leaves.", g_hostName, static_cast<unsigned long long>(hd),
                                 static_cast<unsigned long long>(g_id.digest));
                    std::snprintf(g_stopWhy, sizeof(g_stopWhy), Lang::T("Gospodarz ma inna gre, dane albo ustawienia (tozsamosc %016llX, tu %016llX).",
                                                                        "The host has a different game, data or settings (identity %016llX, here %016llX)."),
                                  static_cast<unsigned long long>(hd), static_cast<unsigned long long>(g_id.digest));
                    g_endKindNext = 3;
                    g_stopReq = true;
                    break;
                }
                g_welcomed = true;
                Logger::Info("Coop: session - WELCOME from the host '%s': player %u, D0=%u, the core every %u ticks; the host's identity = this "
                             "machine's (%016llX).", g_hostName, g_me, g_hostD0, g_hostDeep, static_cast<unsigned long long>(hd));
            } else if (!g_welcomed && (ev.type == T_SYNC_GO || ev.type == T_SYNC_ABORT || ev.type == T_PARK || ev.type == T_SYNC_BEGIN)) {
                LeaveForProtocol("SYNC_BEGIN / SYNC_GO / SYNC_ABORT / PARK before WELCOME", "the order of the session's messages");
            } else if (ev.type == T_STATUS && ev.data.size() == kStatusLen) {
                // WP-41: the host's STATUS and its [Coop] StoryClose (before WELCOME: ignored)
                const uint8_t* m = ev.data.data();
                if (!g_welcomed) break;
                if (m[0] > ST_LAST || m[1] != 0 || Get16(m + 2) > 3600 || Get32(m + 4) != 0) {
                    LeaveForProtocol("a STATUS out of its bounds", "the STATUS's fields");
                    break;
                }
                if (g_peerStatus[0] != m[0]) Logger::Info("Coop: session - STATUS of the host: %u -> %u.", g_peerStatus[0], m[0]);
                g_peerStatus[0] = m[0];
                if (g_hostStoryClose != Get16(m + 2)) Logger::Info("Coop: session - the host's StoryClose: %u s.", Get16(m + 2));
                g_hostStoryClose = static_cast<uint16_t>(Get16(m + 2));
            } else if (ev.type == T_SYNC_BEGIN && ev.data.size() == kSyncBeginLen) {
                ClientBegin(ev.data.data());
            } else if (ev.type == T_REJECT && ev.data.size() >= kRejectMin) {
                ++g_nc.rejects;
                char text[204];
                CopyName(text, sizeof(text), ev.data.data() + 2, ev.data.size() - 2);
                std::snprintf(g_stopWhy, sizeof(g_stopWhy), "REJECT %u: %.140s", ev.data[0], text);
                g_endKindNext = 3;
                g_endReasonNext = ev.data[0];
                g_stopReq = true;
                Logger::Warn("Coop: session - the host REFUSED this machine (%u): %s", ev.data[0], text);
            } else if (ev.type == T_SYNC_GO && ev.data.size() == kSyncGoLen) {
                ++g_nc.gos;
                std::memcpy(g_goHeld, ev.data.data(), kSyncGoLen);
                g_goHeldValid = true;
                if (ClientApplyGo()) g_goHeldValid = false;
            } else if (ev.type == T_SYNC_ABORT && ev.data.size() == kSyncAbortLen && (ev.data[0] < SA_H0 || ev.data[0] > SA_LAST || ev.data[1] > 1)) {
                LeaveForProtocol("a SYNC_ABORT out of its bounds", "the SYNC's fields");     // WP-LAN-2 (protocol 6): reason 1..4, retry 0 / 1
            } else if (ev.type == T_SYNC_ABORT && ev.data.size() == kSyncAbortLen) {
                ++g_nc.aborts;
                const uint8_t* a = ev.data.data();
                Logger::Warn("Coop: session - SYNC_ABORT from the host for SYNC %u (reason %u): its H0 core %016llX camera %016llX (file CRC %08X) - no "
                             "epoch with this load%s.", Get32(a + 24), a[0], static_cast<unsigned long long>(Get64(a + 8)),
                             static_cast<unsigned long long>(Get64(a + 16)), Get32(a + 4), a[1] ? "; the retry follows" : "; no retry");
                if (Get32(a + 24) == g_cs.id) g_cs.pending = false;
                // WP-LAN-2: the reason on this screen too (this machine's own words when it was its failure)
                char why[sizeof(g_syncFail)];
                std::snprintf(why, sizeof(why), "%s", (a[0] == SA_CLIENT && g_syncFail[0]) ? g_syncFail : AbortReasonText(a[0]));
                if (a[1]) NoteSyncFail(Lang::T("%.70s - PONOWNA PROBA", "%.70s - TRYING AGAIN"), why);
                else NoteSyncFail(Lang::T("%.60s - GOSPODARZ GRA SAM; PONOWI PRZY SWOIM WCZYTANIU", "%.60s - HOST PLAYS ALONE, TRIES AGAIN AT THE NEXT LOAD"), why);
            } else if (ev.type == T_PARK && ev.data.size() == kParkLen) {
                g_cs.pending = false;
                ++g_nc.parks;
                Logger::Warn("Coop: session - PARK: the host's epoch %u begins without this machine (the window stays parked).",
                             static_cast<unsigned>(Get16(ev.data.data())));
                EndEpochNow("PARK from the host");
            } else {
                NoteLimited(g_st.anomalies, 10, "message 0x%02X (%u bytes) from the host not expected - ignored.", ev.type,
                            static_cast<unsigned>(ev.data.size()));
            }
            break;
        default:
            break;
    }
}

// The transport's events, in their order. A held SYNC_GO stops the polling: what follows it (the host's frames of the
// new epoch) must meet the new epoch and window, not the parked ones (they would be dropped as stale).
void NetPump(int budget) {
    if (!g_net || g_role == NR_OFF) return;
    if (g_goHeldValid) {
        if (!ClientApplyGo()) return;
        g_goHeldValid = false;
    }
    NetEvent ev;
    for (int k = 0; k < budget; ++k) {
        if (!g_net->Poll(ev)) break;
        ++g_nc.polled;
        if (ev.kind == NetEventKind::Fatal) {
            ++g_nc.fatal;
            std::snprintf(g_stopWhy, sizeof(g_stopWhy), "the network thread stopped: %s", Net::ReasonText(static_cast<NetReason>(ev.a)));
            g_stopReq = true;
            Logger::Warn("Coop: session - %s.", g_stopWhy);
            break;
        }
        if (ev.kind == NetEventKind::FileSent) continue;
        if (ev.kind == NetEventKind::FileReceived) {
            // WP-22: only the SYNC's file exists (SetFileRules: from the host, kFileSave) - the host never gets one
            if (g_role == NR_CLIENT) ClientFile(ev);
            if (g_goHeldValid || g_stopReq) break;
            continue;
        }
        if (g_role == NR_HOST) HostEvent(ev);
        else ClientEvent(ev);
        if (g_goHeldValid || g_stopReq) break;
    }
}

void NetStop(const char* why) {
    if (!g_net || g_role == NR_OFF) return;
    EndEpochNow(why);
    NetStats s;
    g_net->GetStats(s);
    g_net->Shutdown(200);
    Logger::Info("Coop: session - the network ends (%s): role %s, polled %u, messages %u (INPUT %u), %llu bytes in, %llu out; authenticated %u, wrong "
                 "passwords %u.", why, RoleName(g_role), g_nc.polled, g_nc.msgs, g_nc.inputs, static_cast<unsigned long long>(s.bytesIn),
                 static_cast<unsigned long long>(s.bytesOut), s.authOk, s.authBadMac);
    std::snprintf(g_netEnd, sizeof(g_netEnd), "%s", why);
    g_endKind = g_endKindNext;
    g_endReason = g_endReasonNext;
    g_endKindNext = 4;
    g_endReasonNext = 0;
    ++g_netEnds;
    g_role = NR_OFF;
    g_me = 0;
    g_joined = g_welcomed = false;
    g_readySerial = 0;
    g_goHeldValid = false;
    g_listening = false;
    g_stopReq = false;
    for (Peer& p : g_peer) p = Peer{};
    for (PeerSync& x : g_ps) x = PeerSync{};
    g_cs.pending = false;
    g_hs.serial = 0;
    g_hs.resyncAsked = false;
    g_hs.reason = 0;
    g_hs.askedMs = 0.0;
    SetOurWindow();
}

// "co host" / "co join" on the game thread: [Coop] (and the test variables), the window parked before Join
void NetStart(LONG req) {
    const bool host = req == REQ_HOST;
    if (g_role != NR_OFF) {
        Logger::Warn("Coop: session - co %s ignored: the network runs already as %s (co leave first).", host ? "host" : "join", RoleName(g_role));
        return;
    }
    // WP-44 (docs\COOP_PLAN.md §3.7 item 1, docs\coop\WP-43-44.md §2): never a listener in a process with administrator rights;
    // a client connects out from one only with [Coop] AllowElevated=1 (its own risk: it loads the host's save files)
    if (Elevated() && (host || !Config().allowElevated)) {
        g_elevRefused = true;
        std::snprintf(g_netEnd, sizeof(g_netEnd), "co %s refused: the game runs with administrator rights", host ? "host" : "join");
        Logger::Warn("Coop: session - %s%s. Co-op never %s from such a process (a memory error reachable from the network would give the whole "
                     "computer away). Start the game WITHOUT them: URUCHOM_HOST.cmd / URUCHOM_KLIENT.cmd of the co-op package (they start it with "
                     "RunAsInvoker), or untick \"Run this program as an administrator\" in Game.exe > Properties > Compatibility (also under "
                     "\"Change settings for all users\").%s", g_netEnd, g_fakeElevated ? " (TEST: SHERWOODFIX_COOP_FAKEELEVATED=1)" : "",
                     host ? "listens" : "connects out", host ? "" : " A client may connect out anyway with [Coop] AllowElevated=1 - at its own risk.");
        g_endKind = 3;
        g_endReason = static_cast<unsigned>(NetResult::Elevated);
        ++g_netEnds;
        return;
    }
    if (GamepadMode()) {
        // WP-44 (§5.1): the gamepad object keeps its own copy of the translator pointer and calls the engine outside the events
        std::snprintf(g_netEnd, sizeof(g_netEnd), "%s", Lang::T("GRA URUCHOMIONA Z -GAMEPAD - CO-OP TEGO NIE OBSLUGUJE; URUCHOM BEZ TEJ OPCJI",
                                                                "GAME STARTED WITH -GAMEPAD - CO-OP DOES NOT SUPPORT IT; START WITHOUT THIS OPTION"));
        Logger::Warn("Coop: session - co %s refused: the game was started with -GAMEPAD, which co-op does not support (docs\\COOP_PLAN.md §5.1).",
                     host ? "host" : "join");
        g_endKind = 3;
        g_endReason = static_cast<unsigned>(NetResult::InvalidArg);
        ++g_netEnds;
        return;
    }
    if (Elevated())
        Logger::Warn("Coop: session - the client connects out from a process WITH administrator rights ([Coop] AllowElevated=1%s) - at its own risk: "
                     "the host's save files are loaded by the game's own code. Better: start the game without them (URUCHOM_KLIENT.cmd).",
                     g_fakeElevated ? ", TEST: SHERWOODFIX_COOP_FAKEELEVATED=1" : "");
    g_hostEnded = 0;
    g_hostLostMs = 0.0;
    if (!g_net) {
        g_net = new (std::nothrow) Net();
        if (!g_net) { Logger::Warn("Coop: session - the transport could not be made (no memory)."); return; }
        const NetResult tr = g_net->SetTypeRules(kRules, sizeof(kRules) / sizeof(kRules[0]));
        if (tr != NetResult::Ok) Logger::Warn("Coop: session - SetTypeRules: %s.", Net::ResultText(tr));
        const NetFileRule fr = FileRule();      // WP-22: the SYNC's file
        const NetResult fres = g_net->SetFileRules(&fr, 1);
        if (fres != NetResult::Ok) Logger::Warn("Coop: session - SetFileRules: %s.", Net::ResultText(fres));
    }
    ComputeIdentity();
    const Settings& c = Config();
    char password[136];
    std::snprintf(password, sizeof(password), "%s%s", c.password, req == REQ_JOIN_BAD ? "#wrong" : "");
    char addr[128];
    {
        Lock lock;
        std::snprintf(addr, sizeof(addr), "%s", g_reqAddr[0] ? g_reqAddr : c.address);
    }
    if (!addr[0] && g_test) std::snprintf(addr, sizeof(addr), "127.0.0.1");
    NetConfig nc;
    nc.password = password;
    nc.port = static_cast<uint16_t>(c.port);
    nc.loopbackOnly = g_test;                   // the laboratory: 127.0.0.1 only - no firewall question on the player's screen
    nc.allowElevated = host ? false : c.allowElevated;     // WP-44: the host never (the transport checks it too)
    nc.log = &NetLog;
    nc.bind = g_test ? "127.0.0.1" : c.bind;
    nc.maxPlayers = c.maxPlayers;
    nc.address = addr;
    nc.autoReconnect = true;
    unsigned ticketAge = 0;
    if (!host) {
        // WP-43: the return ticket of an earlier run of this game (killed / crashed while the host keeps its place)
        std::snprintf(g_joinAddr, sizeof(g_joinAddr), "%s", addr);
        g_joinPort = static_cast<unsigned>(c.port);
        if (LoadTicket(nc.returnSlot, nc.returnToken, ticketAge)) ++g_ticketUses;
        else nc.returnSlot = 0;
    }
    // a running epoch of this instance alone ends: from now on the epochs are the network's
    EndEpochNow("the network session starts");
    for (Peer& p : g_peer) p = Peer{};
    for (PeerSync& x : g_ps) x = PeerSync{};
    g_cs.pending = false;
    g_hs.serial = 0;
    g_hs.resyncAsked = false;
    g_hs.reason = 0;
    g_hs.askedMs = 0.0;
    g_me = 0;
    g_joined = g_welcomed = false;
    g_readySerial = 0;
    g_goHeldValid = false;
    g_stopReq = false;
    g_listening = false;
    g_waitSig = 0;
    g_role = host ? NR_HOST : NR_CLIENT;        // before the window: SetOurWindow parks the transport's window
    SetOurWindow();                             // parked before Join / Host (WP-20 §6 item 1)
    const NetResult r = host ? g_net->Host(nc) : g_net->Join(nc);
    SecureZeroMemory(password, sizeof(password));
    if (nc.returnSlot && r == NetResult::Ok)
        Logger::Info("Coop: session - the return ticket of an earlier run goes with the join (player %u, %u s old): the host gives back that place "
                     "while it waits; a ticket it no longer knows - a new player.", nc.returnSlot, ticketAge);
    SecureZeroMemory(nc.returnToken, sizeof(nc.returnToken));
    if (r != NetResult::Ok) {
        g_role = NR_OFF;
        std::snprintf(g_netEnd, sizeof(g_netEnd), "co %s refused: %s", host ? "host" : "join", Net::ResultText(r));
        Logger::Warn("Coop: session - %s.", g_netEnd);
        g_endKind = 3;                          // WP-LAN-1: refused here (no password, an elevated process ...) - no retry
        g_endReason = static_cast<unsigned>(r);
        ++g_netEnds;
        return;
    }
    g_endKindNext = 4;
    g_endReasonNext = 0;
    std::snprintf(g_netEnd, sizeof(g_netEnd), "-");
    Logger::Info("Coop: session - the network starts as the %s: %s %s:%u, up to %d players, password %s, %s; D0=%u, the core every %ld ticks%s.",
                 host ? "HOST" : "CLIENT", host ? "listening on" : "joining", host ? (nc.bind[0] ? nc.bind : "*") : addr,
                 host ? static_cast<unsigned>(g_net->ListenPort()) : static_cast<unsigned>(nc.port), nc.maxPlayers, c.password[0] ? "set" : "none",
                 g_test ? "loopback only (test mode)" : "any address", g_d0, g_deepEvery, req == REQ_JOIN_BAD ? " - TEST: a WRONG password on purpose" : "");
}

// ---- the tick: close, gate, complete --------------------------------------------------------------------------------
// The attempt of tick `next`: the first one closes the local frame next + D with the local input of that frame (the live
// open frame of coop_cmd or the replay's recording), later ones only ask the gate again.
void CloseAndAttempt(uint32_t attempt) {
    static Item items[Cmd::kFrameItems];
    const uint32_t next = g_ls->NextTick();
    const bool first = !g_firstDone || g_firstTick != next;
    LsGateInfo g;
    if (first) {
        g_firstDone = true;
        g_firstTick = next;
        const uint32_t d = g_ls->Delay();
        const uint32_t closed = g_ls->ClosedFrames();
        const uint32_t target = next + d;
        if (target >= closed) {
            int n = Cmd::FrameInput(g_base + target, items, Cmd::kFrameItems);
            if (n < 0) n = 0;
            LocalFrame& lf = g_local[target % kLocalRing];
            if (lf.used) NoteLimited(g_st.anomalies, 10, "local frame %u still unexecuted where frame %u goes.", lf.frame, target);
            std::memset(&lf, 0, sizeof(lf));
            bool ok[Cmd::kFrameItems];
            // the host's session commands first (their own block), then the players' events - each in its order
            for (int k = 0; k < n; ++k) {
                ok[k] = false;
                if (!items[k].ctl) continue;
                const LsResult r = g_ls->AddSessionCommand(items[k].ctl, nullptr, 0);
                if (r == LsResult::Ok && lf.nCtl < kMaxCtl) { lf.ctlSeq[lf.nCtl++] = items[k].seq; ok[k] = true; ++g_st.ctlIn; }
                else NoteLimited(g_st.addFail, 10, "session command 0x%02X of frame %u not taken by the core: %s.", items[k].ctl, target, Lockstep::ResultText(r));
            }
            for (int k = 0; k < n; ++k) {
                if (items[k].ctl) continue;
                // WP-21c: the sender's side of the validation - what the others would refuse is not sent (a replay's
                // recording, a live command the allow-list does not know)
                Valid::Info vi;
                if (!Valid::OnSend(items[k].ev, g_ls->LocalPlayer(), vi)) {
                    NoteLimited(g_st.addFail, 20, "command %u of frame %u (category %u code %u param %u arg %u) NOT SENT - the others would refuse it: %s (%s).",
                                items[k].seq, target, vi.cat, vi.code, vi.param, vi.arg, ValidProto::ReasonText(vi.reason), vi.why);
                    continue;
                }
                uint8_t raw[CmdProto::kCmdEventSize];
                CmdProto::Encode(items[k].ev, raw);
                const LsResult r = g_ls->AddEvent(raw, sizeof(raw));
                if (r == LsResult::Ok && lf.nEv < kMaxEvents) {
                    lf.evMove[lf.nEv] = (items[k].ev.kind == CmdProto::K_TRANSLATOR && items[k].ev.cat == 1 && items[k].ev.code == 1) ? 1 : 0;
                    lf.evSeq[lf.nEv++] = items[k].seq;
                    ok[k] = true;
                    ++g_st.eventsIn;
                }
                else NoteLimited(g_st.addFail, 10, "command %u of frame %u not taken by the core: %s.", items[k].seq, target, Lockstep::ResultText(r));
            }
            // "co corrupt ev" (test): one event that skips the sender's check - the receivers must refuse it
            {
                Lock lock;
                if (g_corruptEvPending && g_test) {
                    g_corruptEvPending = false;
                    uint8_t raw[CmdProto::kCmdEventSize];
                    CmdProto::Encode(g_corruptEv, raw);
                    const LsResult r = g_ls->AddEvent(raw, sizeof(raw));
                    if (r == LsResult::Ok && lf.nEv < kMaxEvents) lf.evSeq[lf.nEv++] = 0xFFFFFFFFu;
                    Logger::Warn("Coop: session - TEST: co corrupt - category %u code %u param %u arg %u (flags %02X) put into frame %u unchecked: %s.",
                                 g_corruptEv.cat, g_corruptEv.code, g_corruptEv.param, g_corruptEv.arg, g_corruptEv.flags, target, Lockstep::ResultText(r));
                    LsLine("E corrupt frame=%u cat=%u code=%u param=%u arg=%u\n", target, g_corruptEv.cat, g_corruptEv.code, g_corruptEv.param, g_corruptEv.arg);
                }
            }
            int kept = 0;
            for (int k = 0; k < n; ++k) if (ok[k]) items[kept++] = items[k];
            // a SET_DELAY the verbs asked for: in the frame of its tick (or the first frame closed after it)
            {
                Lock lock;
                if (g_delayReqD >= 0 && (g_delayReqAt < 0 || target >= static_cast<uint32_t>(g_delayReqAt))) {
                    const LsResult r = g_ls->RequestDelay(static_cast<uint8_t>(g_delayReqD));
                    ++g_st.delayRequests;
                    Logger::Info("Coop: session - SET_DELAY %ld goes into frame %u (level %u, wanted from tick %ld): %s.", g_delayReqD, target,
                                 g_base + target, g_delayReqAt, Lockstep::ResultText(r));
                    LsLine("E set-delay D=%ld frame=%u wanted=%ld result=%s\n", g_delayReqD, target, g_delayReqAt, Lockstep::ResultText(r));
                    g_delayReqD = -1;
                    g_delayReqAt = -1;
                }
            }
            g = g_ls->Attempt();
            if (g_ls->ClosedFrames() == target + 1) {
                lf.used = true;
                lf.frame = target;
                lf.closedAt = g_base + next;
                ++g_st.closes;
                if (kept == 0) ++g_st.closesEmpty;
                Cmd::NoteFrameClosed(items, kept, g_base + target, g_base + next);
            } else if (g.gate != LsGate::NoEpoch) {
                NoteLimited(g_st.anomalies, 10, "attempt of epoch tick %u: frame %u expected closed, the core has %u.", next, target,
                            g_ls->ClosedFrames());
            }
        } else {
            g = g_ls->Attempt();                // D fell: no frame closes in this attempt; the open frame waits for the next
        }
    } else {
        g = g_ls->Attempt();                    // a later attempt of the same tick: the gate again, nothing closes
    }
    g_gateAttempt = attempt;
    g_gateKind = static_cast<uint8_t>(g.gate);
    g_gateWaitMs = g.waitMs;
    g_gateAhead = g.ahead;
    g_gateMask = g.waitMask;
    // the window before what the attempt closed goes out (docs\coop\WP-20.md §6 item 1)
    SetOurWindow();
    SendOurs();
    if (g.gate == LsGate::Run) g_runPending = true;
    else if (g.gate == LsGate::Wait) ++g_st.waitAttempts;
    else ++g_st.noEpochAttempts;
}

// 100 kCloseFrame
bool StageClose(Tick::Info& t) {
    if (!g_ls) return true;
    CheckEpochEnd(t.game);
    if (!g_ls->InEpoch()) return true;          // no epoch: the load gate (250) and the epoch's start (260) decide
    if (g_corruptSeedReq && InterlockedExchange(&g_corruptSeedReq, 0)) {
        // WP-22 (test, "co corrupt seed"): this machine's state diverges now - the shared generator flipped before the tick
        const uint32_t before = Det::SharedState();
        Det::SetSessionSeed(before ^ 0x13579BDFu);
        Logger::Warn("Coop: session - TEST: co corrupt seed - the shared generator %08X -> %08X before epoch tick %u (a divergence must follow).", before,
                     Det::SharedState(), g_ls->NextTick());
        LsLine("E corrupt-seed tick=%u\n", g_ls->NextTick());
    }
    Exchange();                                 // frames that came meanwhile (the transport / the peer's step)
    if (!g_ls->InEpoch()) return true;          // (a rejected frame of the host ended it)
    CloseAndAttempt(t.attempt);
    return true;
}

// 200 kGate: frames of T from every player of the epoch - else the tick is skipped (the loop draws on)
bool StageGate(Tick::Info& t) {
    if (!g_ls || !g_ls->InEpoch()) return true;
    if (g_gateAttempt != t.attempt) CloseAndAttempt(t.attempt);   // (not expected: 100 asked in this attempt)
    if (static_cast<LsGate>(g_gateKind) == LsGate::Run) return true;
    ++g_st.held;
    return false;
}

// 260 kEpochStart: the load gate (250) let this attempt through and no epoch runs - one begins, and its tick 0 is asked.
// With the network the epoch is the host's SYNC_GO: the host begins it when every client is ready with an equal H0, a
// client when SYNC_GO is polled; until then tick 0 is held here.
bool StageEpochStart(Tick::Info& t) {
    if (!g_ls || g_ls->InEpoch()) return true;
    if (!t.game || !t.engine || !Cmd::LevelActive()) return true;      // not a co-op level (no translator objects): as the game
    if (g_role != NR_OFF) {
        g_holdGame = t.game;
        if (g_role == NR_CLIENT) {
            ClientReady();
            ++g_st.netHeld;
            return false;
        }
        if (!HostTryStart(t)) { ++g_st.netHeld; return false; }
    } else if (!BeginEpochNow(t.game, nullptr)) {
        ++g_st.noEpochAttempts;
        return false;
    }
    CloseAndAttempt(t.attempt);
    if (static_cast<LsGate>(g_gateKind) == LsGate::Run) return true;
    ++g_st.held;
    return false;
}

// 900 (after the tick): Complete(hash) - the light hash of the tick, every N-th tick with the core of the full hash
void StageAfter(Tick::Info& t) {
    if (!g_ls || !g_runPending || g_gateAttempt != t.attempt || !g_ls->InEpoch()) return;
    const uint32_t T = g_ls->NextTick();
    const uint32_t level = g_base + T;
    uint64_t light = 0, core = 0;
    bool coreOk = false;
    if (Hash::Valid() && Hash::LightTick() == level) light = Hash::Light();
    else NoteLimited(g_st.hashNoLight, 5, "no light hash of level tick %u (coop_hash has %u, valid %d) - 0 goes to the lockstep.", level,
                     Hash::LightTick(), Hash::Valid() ? 1 : 0);
    uint64_t h = light;
    // N: with the network the epoch's (the host's, the same on every machine - docs\coop\WP-21a.md §6 item 4)
    const LONG every = g_role != NR_OFF ? static_cast<LONG>(g_epochDeep) : g_deepEvery;
    if (every > 0 && (T % static_cast<uint32_t>(every)) == 0 && Hash::DeepAvailable()) {
        const Hash::DeepInfo* d = Hash::DeepOfAttempt(t.engine, t.game, t.attempt);
        if (d && d->ok) {
            core = d->core;
            coreOk = true;
            if (g_corruptCoreReq && InterlockedExchange(&g_corruptCoreReq, 0)) {
                // WP-LAN-3 (test, "co corrupt core"): a divergence of the core alone - only the value mixed in, not the game
                Logger::Warn("Coop: session - TEST: co corrupt core - the core of epoch tick %u flipped (%016llX) in this machine's lockstep hash.", T,
                             static_cast<unsigned long long>(core));
                core ^= 0x00C0FFEE00C0FFEEull;
                LsLine("E corrupt-core tick=%u\n", T);
            }
            h = light ^ (core * 0x9E3779B97F4A7C15ull);     // the CORE, never the total (docs\coop\G0.md §6 item 1)
            ++g_st.deepMixed;
        } else {
            ++g_st.deepFail;
        }
    }
    // WP-32 (§5.3): the lock table is shared state - with the network its digest (the owners after this tick, coop_lock's stage
    // 650) goes into the hash every tick; the recorded light hash (coop_hash's files) stays without it
    if (g_role != NR_OFF) h ^= Coop::Lock::TickDigest() * 0xC2B2AE3D27D4EB4Full;
    CapHashes(T, level, light, h, core, coreOk);    // WP-LAN-3: the ring
    const LsResult r = g_ls->Complete(h);
    if (r != LsResult::Ok) NoteLimited(g_st.anomalies, 10, "Complete(epoch tick %u) -> %s.", T, Lockstep::ResultText(r));
    g_runPending = false;
    SetOurWindow();
    SendOurs();
    const bool nf = !g_framedSinceTick;
    if (nf) ++g_st.noFrameTicks;
    g_framedSinceTick = false;
    ++g_st.ticks;
    Exchange();
    const bool catchUp = g_ls->InEpoch() && g_ls->Hint() == LsPace::CatchUp;
    t.catchUp = catchUp;                        // the pacer: no waiting, no frames between ticks (Coop::PacerHint)
    uint32_t st = 0;
    LsSync(T, &st);
    if (g_role == NR_HOST) CoreDivCheck(T);
    if (g_lsFile) {
        char coreText[20];
        if (coreOk) std::snprintf(coreText, sizeof(coreText), "%016llX", static_cast<unsigned long long>(core));
        else std::snprintf(coreText, sizeof(coreText), "-");
        LsLine("%u %016llX light=%016llX core=%s lt=%u st=%u D=%u w=%u a=%d nf=%d b=%d cu=%d\n", T, static_cast<unsigned long long>(h),
               static_cast<unsigned long long>(light), coreText, level, st, g_ls->Delay(), g_gateWaitMs, g_gateAhead, nf ? 1 : 0,
               g_inBurst ? 1 : 0, catchUp ? 1 : 0);
        if ((g_lsLines % 25) == 0) std::fflush(g_lsFile);
    }
    PollNotices();
    if (g_ls->InEpoch()) CapAfterTick(T);
}

// ---- the loop pass: catch-up without frames, the description ---------------------------------------------------------
// RHGame::Run's own conditions for a tick (0x0050FEB4..0x0050FEE1) - and its state at "nothing to do" (0)
bool CanTickNow(uint8_t* pGame) {
    if (!pGame || pGame != g_game || !Cmd::LevelActive() || g_runPending) return false;
    if (*reinterpret_cast<const int*>(pGame + G_State) != 0) return false;
    const uint8_t* live = Cmd::LiveObject();
    if (!live || live[TR_Paused]) return false;
    const uint8_t* box = *reinterpret_cast<uint8_t* const*>(pGame + G_MsgBox);
    if (box && box[MB_Anim]) return false;
    return *reinterpret_cast<uint8_t* const*>(pGame + G_Engine) != nullptr;
}

// CATCH-UP (docs\COOP_PLAN.md §3.4): while another player is >= 2 ticks ahead and the next tick's frames are here, the
// next ticks run now, at the end of this pass - no frame is drawn between them (R23: the volatile fields, the contested
// state and the titbits' order must hold without frames). "co ls burst K" forces K such ticks per pass (test).
void CatchUp(uint8_t* pGame) {
    const LONG forced = g_burstK;
    if (forced > 0 && g_burstPasses > 0 && InterlockedDecrement(&g_burstPasses) == 0) {
        InterlockedExchange(&g_burstK, 0);
        Logger::Info("Coop: session - the forced ticks without a frame end (co ls burst: the passes are over).");
    }
    int budget = forced > 0 ? static_cast<int>(forced) : kMaxCatchUpPass;
    for (; budget > 0; --budget) {
        if (!g_ls->InEpoch()) break;
        if (forced <= 0 && g_ls->Hint() != LsPace::CatchUp) break;
        if (!CanTickNow(pGame)) break;
        if (g_ls->Peek().gate != LsGate::Run) break;
        uint8_t* E = *reinterpret_cast<uint8_t**>(pGame + G_Engine);
        const uint32_t before = g_st.ticks;
        g_inBurst = true;
        const int r = reinterpret_cast<PFN_EngineTick>(kAddrEngineTick)(E, nullptr);
        g_inBurst = false;
        *reinterpret_cast<int*>(pGame + G_State) = r;       // as RHGame::Run does with the tick's result (0x0050FEEB)
        if (g_st.ticks == before) { ++g_st.burstHeld; break; }   // another gate held it
        if (forced > 0) ++g_st.burstForced; else ++g_st.burstCatchUp;
        if (r != 0) break;                                  // the state machine has something to do: Run's next pass
        Exchange();
    }
}

void UpdateDescription() {
    char buf[sizeof(g_desc)];
    LsStats s;
    g_ls->GetStats(s);
    uint32_t divTick = 0;
    uint8_t divPlayer = 0;
    const bool div = g_ls->FirstDivergence(divTick, divPlayer);
    char divText[32];
    if (div) std::snprintf(divText, sizeof(divText), "%u(p%u)", divTick, divPlayer);
    else std::snprintf(divText, sizeof(divText), "-");
    const LsWindow w = g_ls->Window();
    char players[16];
    MaskText(g_ls->Members(), players, sizeof(players));
    std::snprintf(buf, sizeof(buf),
                  "ls epoch=%u in=%d players=%s me=%u net=%s D=%u D0=%u N=%u next=%u closed=%u base=%u gate=%s wait=%ums ahead=%d hint=%s win=%u/%u+%u%s "
                  "peer=%s(on=%d next=%u ticks=%u ref=%u echo=%u waitHash=%u frozen=%d lag=%ld) ticks=%u held=%u netHeld=%u waitAttempts=%u "
                  "waitedTicks=%u maxWaitMs=%u catchUpTicks=%u bursts=%u+%u(held %u) noFrame=%u framesOut=%u(empty %u gaps %u) in=%u "
                  "rejected=%u/%u ignored=%u/%u linkDrops=%u stale=%u hashes=%u mismatches=%u firstDiv=%s delayChanges=%u "
                  "notices=%u/%u/%u/%u/%u peerNotices=%u/%u/%u/%u/%u deep=%u/%u every=%ld injected=%u events=%u ctl=%u decodeFail=%u "
                  "anomalies=%u epochs=%u epochMis=%u coreOnly=%u",
                  g_epochNo, g_ls->InEpoch() ? 1 : 0, players, g_ls->LocalPlayer(), RoleName(g_role), g_ls->Delay(), g_epochD0, g_epochDeep,
                  g_ls->NextTick(), g_ls->ClosedFrames(), g_base, Lockstep::GateText(static_cast<LsGate>(g_gateKind)), g_gateWaitMs, g_gateAhead,
                  Lockstep::PaceText(g_ls->Hint()), w.epoch, w.first, w.span, w.parked ? "(parked)" : "", PeerModeName(g_peerMode), g_peerOn ? 1 : 0,
                  g_peerLs ? g_peerLs->NextTick() : 0u, g_peerTicks, g_peerRefUsed, g_peerEchoUsed, g_peerWaitHash, g_peerFrozen ? 1 : 0, g_lagMs,
                  g_st.ticks, g_st.held, g_st.netHeld, g_st.waitAttempts, s.waitedTicks, s.maxWaitMs, s.catchUpTicks, g_st.burstCatchUp, g_st.burstForced,
                  g_st.burstHeld, g_st.noFrameTicks, s.framesClosed, g_st.closesEmpty, s.gapFrames, s.framesReceived, g_st.rejected, g_st.peerRejected,
                  g_st.ignored, g_st.peerIgnored, g_st.linkDrops, g_st.stale, s.hashesCompared, s.hashMismatches, divText, s.delayChanges,
                  g_st.noticeKinds[0], g_st.noticeKinds[1], g_st.noticeKinds[2], g_st.noticeKinds[3], g_st.noticeKinds[4],
                  g_st.peerNoticeKinds[0], g_st.peerNoticeKinds[1], g_st.peerNoticeKinds[2], g_st.peerNoticeKinds[3], g_st.peerNoticeKinds[4],
                  g_st.deepMixed, g_st.deepFail, g_deepEvery, g_st.injected, g_st.eventsIn, g_st.ctlIn, g_st.decodeFail, g_st.anomalies,
                  g_st.epochs, s.hashMismatches - g_epochMisBase, g_coreOnly);
    Lock lock;
    std::memcpy(g_desc, buf, sizeof(g_desc));
}

const char* PeerStName(const Peer& p) {
    switch (p.st) {
        case PS_AUTHED:   return "authed";
        case PS_WELCOMED: return p.ready ? "ready" : "welcomed";
        case PS_LOST:     return "lost";
        case PS_REJECTED: return "rejected";
        default:          return "free";
    }
}

// "co net" - built on the game thread (the transport's counters are the game thread's to read)
void UpdateNetDescription() {
    char buf[sizeof(g_netDesc)];
    NetStats s{};
    if (g_net) g_net->GetStats(s);
    char peers[300] = "";
    size_t pos = 0;
    if (g_role == NR_HOST) {
        for (int k = 1; k < kMaxPlayers && pos + 80 < sizeof(peers); ++k) {
            NetPeerStats ps{};
            const bool have = g_net->GetPeerStats(k, ps);
            pos += static_cast<size_t>(std::snprintf(peers + pos, sizeof(peers) - pos, " peer%d=%s:%s:rtt=%u", k, PeerStName(g_peer[k]),
                                                     g_peer[k].name[0] ? g_peer[k].name : "-", have ? ps.rttAvgMs : 0u));
        }
    }
    const char* state = "off";
    if (g_role == NR_HOST) state = g_listening ? "listening" : "hosting";
    else if (g_role == NR_CLIENT) state = g_welcomed ? "welcomed" : (g_joined ? "authed" : (g_everLost ? "lost" : "connecting"));
    else if (g_net && std::strcmp(g_netEnd, "-") != 0) state = "ended";
    uint32_t rtt = 0;
    if (g_role == NR_CLIENT) {
        NetPeerStats ps{};
        if (g_net->GetPeerStats(0, ps)) rtt = ps.rttAvgMs;
    }
    std::snprintf(buf, sizeof(buf),
                  "net role=%s state=%s me=%u port=%u%s epoch=%u in=%d readySent=%u goHeld=%d host='%s' D0=%u N=%u rtt=%u end='%s' polled=%u msgs=%u "
                  "inputs=%u(ignored %u, rejected %u) hellos=%u welcomes=%u rejects=%u readies=%u gos=%u(refused %u) aborts=%u parks=%u sendFail=%u "
                  "lost=%u restored=%u joinFails=%u fatal=%u protoDrops=%u orderDrops=%u execDrops=%u relayIgnored=%u autoD=%s(rtt %u jitter %u "
                  "target %u changes %u) syncHost=%u/%u/%u/%u/%u/%u/%u/%u last=%.0f max=%.0f asked=%d syncClient=%u/%u/%u/%u/%u last=%.0f max=%.0f "
                  "pending=%d id=%u | accepted=%u authOk=%u "
                  "badMac=%u authTimeout=%u closedEarly=%u refused=%u banned=%u "
                  "proto=%u stale=%u relayed=%u overflow=%u bytesIn=%llu bytesOut=%llu keyMs=%u wentOn=%u ticket=%u/%u hostEnded=%d elevated=%d",
                  RoleName(g_role), state, g_me, g_net ? static_cast<unsigned>(g_net->ListenPort()) : 0u, peers, g_epochNo,
                  g_ls->InEpoch() ? 1 : 0, g_readySerial, g_goHeldValid ? 1 : 0, g_hostName, g_hostD0, g_hostDeep, rtt, g_netEnd, g_nc.polled, g_nc.msgs,
                  g_nc.inputs, g_nc.inputsIgnored, g_nc.rejectedFrames, g_nc.hellos, g_nc.welcomes, g_nc.rejects, g_nc.readies, g_nc.gos, g_nc.refusedGo,
                  g_nc.aborts, g_nc.parks, g_nc.sendFail, g_nc.lost, g_nc.restored, g_nc.joinFails, g_nc.fatal, g_nc.validDrops, g_nc.orderDrops,
                  g_nc.execDrops, g_nc.relayIgnored, g_autoDelay ? "on" : "off", g_autoRtt, g_autoJitter, g_autoTarget, g_autoChanges,
                  g_hs.done, g_hs.alone, g_hs.aborts, g_hs.retries, g_hs.parks, g_hs.timeouts, g_hs.divResyncs, g_hs.readFails, g_hs.lastMs, g_hs.maxMs,
                  g_hs.resyncAsked ? 1 : 0, g_cs.begins, g_cs.files, g_cs.fileRefused, g_cs.readies, g_cs.epochs, g_cs.lastMs, g_cs.maxMs,
                  g_cs.pending ? 1 : 0, g_cs.id, s.accepted,
                  s.authOk, s.authBadMac,
                  s.authTimeout, s.authClosedEarly, s.authRefused, s.refusedBanned, s.protoErrors, s.staleFrames, s.relayed, s.overflow,
                  static_cast<unsigned long long>(s.bytesIn), static_cast<unsigned long long>(s.bytesOut), s.keyDeriveMs, g_wentOn, g_ticketSaves,
                  g_ticketUses, g_hostEnded, g_elevRefused ? 1 : 0);
    Lock lock;
    std::memcpy(g_netDesc, buf, sizeof(g_netDesc));
}

// 680: the end of every pass of RHGame::Run (after its frame)
void PassSession(void* pGameV) {
    if (!g_ls) return;
    auto* pGame = static_cast<uint8_t*>(pGameV);
    if (g_ls->InEpoch() && !Cmd::LevelActive()) EndEpochNow("the level ended");
    if (g_ls->InEpoch()) {
        const uint8_t* live = Cmd::LiveObject();
        if (!(live && live[TR_Paused])) g_framedSinceTick = true;   // Run drew this pass's frame (0x0050FF05) after its tick
        Exchange();
        CatchUp(pGame);
        PollNotices();
    }
    UpdateDescription();
}

// WP-21c: the host's D from the clients' RTT (see g_rtt) - SET_DELAY into the next frame closed, the same tick everywhere
void AutoDelay(double now) {
    if (g_role != NR_HOST || !g_autoDelay || !g_ls->InEpoch() || now - g_lastAutoDelay < 1000.0) return;
    g_lastAutoDelay = now;
    const uint8_t members = g_ls->Members();
    uint32_t need = 0, rttW = 0, jitW = 0;
    int worst = -1, samples = 0;
    for (int s = 1; s < kMaxPlayers; ++s) {
        NetPeerStats ps{};
        if (!(members & (1u << s)) || !g_net->GetPeerStats(s, ps) || !ps.rttMs) continue;
        RttHist& h = g_rtt[s];
        h.s[h.pos] = ps.rttMs;
        h.pos = (h.pos + 1) % 8;
        if (h.n < 8) ++h.n;
        uint32_t v[8];
        std::memcpy(v, h.s, sizeof(v));
        for (int i = 1; i < h.n; ++i) for (int k = i; k > 0 && v[k - 1] > v[k]; --k) { const uint32_t t = v[k]; v[k] = v[k - 1]; v[k - 1] = t; }
        const uint32_t med = v[h.n / 2];
        uint32_t dev = 0;
        for (int i = 0; i + 1 < h.n; ++i) dev += v[i] > med ? v[i] - med : med - v[i];     // without the largest (v[n-1])
        const uint32_t jit = h.n > 1 ? dev / static_cast<uint32_t>(h.n - 1) : 0;
        if (med + 2 * jit >= need) { need = med + 2 * jit; rttW = med; jitW = jit; worst = s; samples = h.n; }
    }
    if (worst < 0 || samples < 3) return;
    const uint32_t tick = Coop::TickMs() ? Coop::TickMs() : 40u;
    uint32_t target = (need + tick - 1) / tick + 1;
    if (target < g_d0) target = g_d0;
    if (target > kMaxDelay) target = kMaxDelay;
    g_autoRtt = rttW;
    g_autoJitter = jitW;
    g_autoTarget = target;
    const uint32_t cur = g_ls->Delay();
    bool change = false;
    if (target > cur) { change = true; g_lowerVotes = 0; }
    else if (target < cur) { if (++g_lowerVotes >= 10) { change = true; g_lowerVotes = 0; } }
    else g_lowerVotes = 0;
    if (!change) return;
    {
        Lock lock;
        g_delayReqD = static_cast<LONG>(target);
        g_delayReqAt = -1;
    }
    ++g_autoChanges;
    Logger::Info("Coop: session - D %u -> %u from the RTT of player %d: median %u ms, jitter %u ms (D = ceil((RTT + 2 jitter) / %u ms) + 1, "
                 "within %u..%u) - SET_DELAY in the next frame.", cur, target, worst, rttW, jitW, tick, g_d0, kMaxDelay);
    LsLine("E auto-delay D=%u->%u rtt=%u jitter=%u player=%d\n", cur, target, rttW, jitW, worst);
}

// pulse 100 kPulseNet: the verbs' requests, then the transport (throttled: the pulse comes up to ~730 000 times a second)
void PulseNet() {
    if (!g_ls) return;
    const double now = NowMs();
    if (now - g_lastNetPoll < 1.0) return;
    g_lastNetPoll = now;
    const LONG req = InterlockedExchange(&g_netReq, REQ_NONE);
    if (req == REQ_HOST || req == REQ_JOIN || req == REQ_JOIN_BAD) NetStart(req);
    else if (req == REQ_LEAVE) {
        if (g_role == NR_CLIENT && g_joined) DeleteTicket("co leave");
        NetStop("co leave");
    }
    if (g_net && g_role != NR_OFF) {
        const LONG lag = InterlockedExchange(&g_lagReqMean, -1);
        if (lag >= 0) {
            g_net->SetSimLag(static_cast<uint32_t>(lag), static_cast<uint32_t>(g_lagReqJitter));
            Logger::Info("Coop: session - TEST: the transport delays what this side sends by %ld +- %ld ms.", lag, g_lagReqJitter);
        }
        const LONG fz = InterlockedExchange(&g_netFreezeReq, 0);
        if (fz > 0) {
            g_net->DebugStall(static_cast<uint32_t>(fz));
            Logger::Info("Coop: session - TEST: the network thread plays dead for %ld ms.", fz);
            LsLine("E net-freeze ms=%ld tick=%u\n", fz, g_ls->NextTick());
        }
        if (InterlockedExchange(&g_corruptRaw, 0)) {
            // "co corrupt raw" (test): bytes without framing into the authenticated stream - the peer's transport ends the link
            static const uint8_t kJunk[16] = { 0xFF, 0x7F, 0x01, 0xEE, 0x13, 0x37, 0x00, 0x00, 0xDE, 0xAD, 0xBE, 0xEF, 0x42, 0x42, 0x42, 0x42 };
            const NetResult r = g_net->DebugSendRaw(g_role == NR_HOST ? 1 : 0, kJunk, sizeof(kJunk));
            Logger::Warn("Coop: session - TEST: co corrupt raw - 16 bytes without framing to %s: %s.", g_role == NR_HOST ? "player 1" : "the host",
                         Net::ResultText(r));
        }
        // WP-21c: commands refused at execution (Valid::OnExecute in the command stage) - their senders now
        const LONG mask = InterlockedExchange(&g_execDropMask, 0);
        if (mask && g_role == NR_HOST) {
            for (int s = 1; s < kMaxPlayers; ++s) {
                if (!(mask & (1L << s)) || g_peer[s].st == PS_FREE) continue;
                ++g_nc.execDrops;
                DropForProtocol(s, static_cast<uint8_t>(kDropDetail + static_cast<uint8_t>(g_execDropReason)), "a command refused at its execution",
                                ValidProto::ReasonText(static_cast<uint8_t>(g_execDropReason)));
            }
        }
        if (InterlockedExchange(&g_syncNowReq, 0)) {
            if (g_role == NR_HOST) AskResync(SR_RESYNC, "co resync");
            else Logger::Warn("Coop: session - co resync: only the host makes a SYNC.");
        }
        NetPump(256);
        AutoDelay(now);
        if (g_role == NR_CLIENT) ClientReady(true);     // WP-LAN-2: a refused load / no H0 is said at once (also outside a level)
        if (g_role == NR_HOST) {
            for (int s = 1; s < kMaxPlayers; ++s) {
                if (g_peer[s].st == PS_REJECTED && now >= g_peer[s].dropAt) {
                    g_net->DropPeer(s, g_peer[s].dropDetail);
                    g_peer[s] = Peer{};
                    continue;
                }
                if (g_peer[s].st != PS_AUTHED || now - g_peer[s].since < kHelloDeadlineMs) continue;
                Logger::Warn("Coop: session - player %d sent no HELLO within %.0f s - the link is dropped.", s, kHelloDeadlineMs / 1000.0);
                g_net->DropPeer(s, RJ_STATE);
                g_peer[s] = Peer{};
            }
            // WP-43: a lost member's grace is over and he is not back - the epoch goes on without him (his place still waits)
            for (int s = 1; s < kMaxPlayers; ++s) {
                Gone& g = g_gone[s];
                if (!g.pending) continue;
                if (g_peer[s].st != PS_LOST) { g.pending = false; continue; }     // back (his SYNC) or gone (PeerLeft went on)
                if (now - g.lostMs < kLostGraceMs) continue;
                g.pending = false;
                GoOnWithout(s, "lost his link and is not back within 3 s");
            }
        }
        if (g_role == NR_CLIENT && g_hostLostMs > 0.0 && !g_joined && !g_stopReq && now - g_hostLostMs >= kHostGoneMs) {
            // WP-43: the host did not come back - the session ends HERE, this game goes on alone (the transport's 120 s are the
            // host's to keep the place: rejoining from the main menu with the ticket brings this player back into it)
            g_hostEnded = 2;
            std::snprintf(g_stopWhy, sizeof(g_stopWhy), "the host did not come back within %.0f s", kHostGoneMs / 1000.0);
            g_endKindNext = 2;
            g_endReasonNext = static_cast<unsigned>(NetReason::ReturnWindowOver);
            g_stopReq = true;
            Logger::Warn("Coop: session - WP-43: %s - the session ends here; this game goes on alone (GOSPODARZ ZAKONCZYL SESJE).", g_stopWhy);
        }
        if (g_stopReq) {
            char why[sizeof(g_stopWhy)];
            std::snprintf(why, sizeof(why), "%s", g_stopWhy);
            NetStop(why);
        }
    }
    if (now - g_lastNetDesc >= 250.0 || req) {
        g_lastNetDesc = now;
        if (g_net) UpdateNetDescription();
    }
}

// pulse 200 kPulseSession: also in menus and dialog loops (the peer goes on meanwhile, as another player would)
void PulseSession() {
    if (!g_ls || !g_ls->InEpoch()) return;
    const double now = NowMs();
    if (now - g_lastPulse < 1.0) return;        // the pulse comes up to ~730 000 times a second (WP-00 §7.2)
    g_lastPulse = now;
    if (!Cmd::LevelActive()) { EndEpochNow("the level ended"); return; }
    if (g_role == NR_OFF) Exchange();           // (the network's frames: pulse 100)
    PollNotices();
}

// ---- the verbs (harness thread) -------------------------------------------------------------------------------------
bool NetVerbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "nethelp")) {
        std::snprintf(out, size, "ok co host | co join [ADDR] [badpass] | co leave | co net | co lag MS [JITTER] | co freeze MS | "
                                 "co corrupt raw | co corrupt seed | co corrupt ev CAT CODE PARAM ARG [FLAGS] | co valid | co resync | co syncbad");
        return true;
    }
    if (!std::strcmp(verb, "corrupt")) {
        // WP-21c (test): what a hostile player would send - "raw": 16 bytes without framing (the transport's protocol
        // error); "ev": one event that skips the sender's check, in the next frame closed (the receivers refuse it)
        if (!g_test) { std::snprintf(out, size, "err test mode only"); return true; }
        char kind[8] = {};
        unsigned cat = 0, code = 0, param = 0, arg = 0, flags = CmdProto::F_HAS_WORLD;
        const int n = std::sscanf(args, "%7s %u %u %u %u %x", kind, &cat, &code, &param, &arg, &flags);
        if (n >= 1 && !std::strcmp(kind, "raw")) {
            InterlockedExchange(&g_corruptRaw, 1);
            std::snprintf(out, size, "ok 16 raw bytes go out at the next pulse");
            return true;
        }
        if (n >= 1 && !std::strcmp(kind, "seed")) {
            // WP-22: this machine's simulation diverges (the shared generator flipped before its next tick)
            InterlockedExchange(&g_corruptSeedReq, 1);
            std::snprintf(out, size, "ok the shared generator is flipped before the next tick of the epoch");
            return true;
        }
        if (n >= 1 && !std::strcmp(kind, "core")) {
            // WP-LAN-3: a divergence of the CORE alone (as in HE / HB): the next core this machine mixes into the lockstep hash is
            // flipped - the game's state is not touched, the light hash stays equal
            InterlockedExchange(&g_corruptCoreReq, 1);
            std::snprintf(out, size, "ok the next core of the full hash mixed in here is flipped (N=%u, epoch tick now %u)", g_epochDeep,
                          g_ls ? g_ls->NextTick() : 0u);
            return true;
        }
        if (n < 5 || std::strcmp(kind, "ev") || cat > 255 || code > 0xFFFF) {
            std::snprintf(out, size, "err usage: co corrupt raw | co corrupt seed | co corrupt ev CAT CODE PARAM ARG [FLAGS hex]");
            return true;
        }
        Lock lock;
        std::memset(&g_corruptEv, 0, sizeof(g_corruptEv));
        g_corruptEv.kind = CmdProto::K_TRANSLATOR;
        g_corruptEv.cat = static_cast<uint8_t>(cat);
        g_corruptEv.code = static_cast<uint16_t>(code);
        g_corruptEv.param = param;
        g_corruptEv.arg = arg;
        g_corruptEv.flags = static_cast<uint8_t>(n >= 6 ? flags : (CmdProto::F_HAS_WORLD | (cat == 2 && arg ? CmdProto::F_ARG_ELEMENT : 0)));
        g_corruptEv.pointer[0] = 640.0f; g_corruptEv.pointer[1] = 360.0f;
        g_corruptEv.zoom = 1.0f;
        g_corruptEv.viewport[0] = 1280.0f; g_corruptEv.viewport[1] = 720.0f;
        g_corruptEv.world[0] = 100.0f; g_corruptEv.world[1] = 100.0f;
        g_corruptEvPending = true;
        std::snprintf(out, size, "ok category %u code %u param %u arg %u goes into the next frame unchecked", cat, code, param, arg);
        return true;
    }
    if (!std::strcmp(verb, "net")) {
        Lock lock;
        std::snprintf(out, size, "ok %s", g_netDesc);
        return true;
    }
    if (!std::strcmp(verb, "resync")) {
        // WP-22: the host's SYNC from its state now (save "CoopSync", load it in place, the file to every client)
        InterlockedExchange(&g_syncNowReq, 1);
        std::snprintf(out, size, "ok a SYNC from the host's state at the next pulse - see co net");
        return true;
    }
    if (!std::strcmp(verb, "census")) {
        // WP-22 (test): the census of the next full hash (the lockstep's core at the next N-th epoch tick) into
        // <game>\tools\out\harness\NAME - to find the block that makes the core differ between two machines
        char leaf[48] = {};
        if (!g_test || std::sscanf(args, "%47s", leaf) != 1) { std::snprintf(out, size, "err usage (test mode): co census NAME"); return true; }
        Hash::CensusNext(leaf);
        std::snprintf(out, size, "ok the next full hash writes its census into %s (epoch tick now %u, N=%u)", leaf, g_ls->NextTick(), g_epochDeep);
        return true;
    }
    if (!std::strcmp(verb, "syncbad")) {
        // WP-22 (test): this client's next SYNC_READY carries a wrong H0 - the host must answer SYNC_ABORT and retry
        if (!g_test) { std::snprintf(out, size, "err test mode only"); return true; }
        g_cs.h0Bad = true;
        std::snprintf(out, size, "ok the next SYNC_READY carries a wrong H0 core");
        return true;
    }
    if (!std::strcmp(verb, "host")) {
        InterlockedExchange(&g_netReq, REQ_HOST);
        std::snprintf(out, size, "ok the network as the host - see co net");
        return true;
    }
    if (!std::strcmp(verb, "join")) {
        char a[128] = {}, b[32] = {};
        const int n = std::sscanf(args, "%127s %31s", a, b);
        bool bad = false;
        {
            Lock lock;
            g_reqAddr[0] = 0;
            if (n >= 1 && !std::strcmp(a, "badpass")) bad = true;
            else if (n >= 1) std::snprintf(g_reqAddr, sizeof(g_reqAddr), "%s", a);
            if (n >= 2 && !std::strcmp(b, "badpass")) bad = true;
        }
        if (bad && !g_test) { std::snprintf(out, size, "err badpass: test mode only"); return true; }
        InterlockedExchange(&g_netReq, bad ? REQ_JOIN_BAD : REQ_JOIN);
        std::snprintf(out, size, "ok the network as a client%s - see co net", bad ? " (a WRONG password on purpose)" : "");
        return true;
    }
    if (!std::strcmp(verb, "leave")) {
        InterlockedExchange(&g_netReq, REQ_LEAVE);
        std::snprintf(out, size, "ok the network session ends - see co net");
        return true;
    }
    if (!std::strcmp(verb, "lag") || !std::strcmp(verb, "freeze")) {
        if (!g_test) { std::snprintf(out, size, "err test mode only"); return true; }
        long ms = -1, jitter = 0;
        if (std::sscanf(args, "%ld %ld", &ms, &jitter) < 1 || ms < 0 || ms > 60000 || jitter < 0) {
            std::snprintf(out, size, "err usage: co lag MS [JITTER] | co freeze MS (0..60000)");
            return true;
        }
        if (verb[0] == 'l') {
            InterlockedExchange(&g_lagReqJitter, jitter > ms ? ms : jitter);
            InterlockedExchange(&g_lagReqMean, ms);
        } else {
            InterlockedExchange(&g_netFreezeReq, ms);
        }
        std::snprintf(out, size, "ok %s %ld ms", verb, ms);
        return true;
    }
    return false;
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (NetVerbs(verb, args, out, size)) return true;
    if (!std::strcmp(verb, "lshelp")) {
        std::snprintf(out, size, "ok co ls | co ls peer echo|off|ref NAME TAG (next epoch) | co ls peer freeze MS | co ls peer lag MS | "
                                 "co ls delay D [at T] | co ls autodelay on|off | co ls inject T | co ls burst K [PASSES] | co ls deep N | co nethelp");
        return true;
    }
    if (std::strcmp(verb, "ls")) return false;
    char a[16] = {}, b[64] = {}, c[64] = {}, d[64] = {};
    const int n = std::sscanf(args, "%15s %63s %63s %63s", a, b, c, d);
    if (n < 1 || !std::strcmp(a, "stat")) {
        Lock lock;
        std::snprintf(out, size, "ok %s", g_desc);
        return true;
    }
    if (!std::strcmp(a, "peer")) {
        if (!g_test) { std::snprintf(out, size, "err the virtual peer exists in test mode only"); return true; }
        if (!std::strcmp(b, "echo") || !std::strcmp(b, "off")) {
            InterlockedExchange(&g_peerModeNext, b[0] == 'e' ? P_ECHO : P_OFF);
            std::snprintf(out, size, "ok the peer of the next epoch: %s", b);
        } else if (!std::strcmp(b, "ref")) {
            if (!ValidName(c) || !ValidName(d)) { std::snprintf(out, size, "err usage: co ls peer ref NAME TAG"); return true; }
            {
                Lock lock;
                std::snprintf(g_refName, sizeof(g_refName), "%s", c);
                std::snprintf(g_refTag, sizeof(g_refTag), "%s", d);
            }
            InterlockedExchange(&g_peerModeNext, P_REF);
            std::snprintf(out, size, "ok the peer of the next epoch: ref coop_%s_%s_ls.txt", c, d);
        } else if (!std::strcmp(b, "freeze") || !std::strcmp(b, "lag")) {
            const long ms = std::strtol(c, nullptr, 10);
            if (ms < 0 || ms > 600000) { std::snprintf(out, size, "err usage: co ls peer freeze|lag MS (0..600000)"); return true; }
            if (b[0] == 'f') InterlockedExchange(&g_freezeReq, ms);
            else InterlockedExchange(&g_lagMs, ms);
            std::snprintf(out, size, "ok peer %s %ld ms", b, ms);
        } else {
            std::snprintf(out, size, "err usage: co ls peer echo|off|ref NAME TAG|freeze MS|lag MS");
        }
        return true;
    }
    if (!std::strcmp(a, "delay")) {
        const long dv = std::strtol(b, nullptr, 10);
        long at = -1;
        if (!b[0] || dv < 0 || dv > kMaxDelay || (n >= 3 && (std::strcmp(c, "at") || (at = std::strtol(d, nullptr, 10)) < 0))) {
            std::snprintf(out, size, "err usage: co ls delay D [at T] (D 0..15, T an epoch tick)");
            return true;
        }
        {
            Lock lock;
            g_delayReqD = dv;
            g_delayReqAt = at;
        }
        g_autoDelay = false;                    // a manual D: the RTT rule stays off until "co ls autodelay on"
        std::snprintf(out, size, "ok SET_DELAY %ld in the frame of epoch tick %ld (or the first frame closed after it); D from the RTT off", dv, at);
        return true;
    }
    if (!std::strcmp(a, "autodelay")) {
        if (std::strcmp(b, "on") && std::strcmp(b, "off")) { std::snprintf(out, size, "err usage: co ls autodelay on|off"); return true; }
        g_autoDelay = b[1] == 'n';
        std::snprintf(out, size, "ok D from the RTT (the host, §3.4) %s", b);
        return true;
    }
    if (!std::strcmp(a, "inject")) {
        if (!g_test) { std::snprintf(out, size, "err test mode only"); return true; }
        const long t = std::strtol(b, nullptr, 10);
        if (!b[0] || t < 0) { std::snprintf(out, size, "err usage: co ls inject T (an epoch tick)"); return true; }
        InterlockedExchange(&g_injectReq, t);
        std::snprintf(out, size, "ok the virtual peer's hash of epoch tick %ld will be flipped", t);
        return true;
    }
    if (!std::strcmp(a, "burst")) {
        if (!g_test) { std::snprintf(out, size, "err test mode only"); return true; }
        const long k = std::strtol(b, nullptr, 10), p = c[0] ? std::strtol(c, nullptr, 10) : 0;
        if (!b[0] || k < 0 || k > 15 || p < 0) { std::snprintf(out, size, "err usage: co ls burst K [PASSES] (K 0..15)"); return true; }
        InterlockedExchange(&g_burstPasses, p);
        InterlockedExchange(&g_burstK, k);
        std::snprintf(out, size, "ok %ld extra ticks without a frame per loop pass%s", k, p ? " for the given passes" : "");
        return true;
    }
    if (!std::strcmp(a, "deep")) {
        const long k = std::strtol(b, nullptr, 10);
        if (!b[0] || k < 0 || k > 0xFFFF) { std::snprintf(out, size, "err usage: co ls deep N (0 = the light hash only)"); return true; }
        InterlockedExchange(&g_deepEvery, k);
        std::snprintf(out, size, "ok the core of the full hash in the lockstep hash every %ld ticks%s", k,
                      g_role != NR_OFF ? " (with the network: the host's next epoch)" : "");
        return true;
    }
    std::snprintf(out, size, "err unknown: co ls %s (co lshelp)", a);
    return true;
}

bool Env(const char* name, char* out, size_t size) {
    const DWORD n = GetEnvironmentVariableA(name, out, static_cast<DWORD>(size));
    return n > 0 && n < size;
}
} // namespace

// ---- public -----------------------------------------------------------------------------------------------------------
int TickItems(uint32_t levelTick, Cmd::Item* out, int max) {
    if (!g_ls || !g_ls->InEpoch() || !g_runPending) {
        if (g_ls && g_ls->InEpoch()) NoteLimited(g_st.anomalies, 10, "the command stage of level tick %u without a tick of the lockstep.", levelTick);
        return 0;
    }
    const uint32_t T = g_ls->NextTick();
    if (g_base + T != levelTick) {
        NoteLimited(g_st.anomalies, 10, "the command stage runs level tick %u, the lockstep epoch tick %u = level tick %u.", levelTick, T, g_base + T);
    }
    size_t count = 0;
    const LsItem* items = g_ls->Items(count);
    CapCommands(T, levelTick, items, count);        // WP-LAN-3: the ring (as executed, every machine the same)
    LocalFrame& lf = g_local[T % kLocalRing];
    const bool haveLocal = lf.used && lf.frame == T;
    const uint8_t me = g_ls->LocalPlayer();
    int n = 0;
    for (size_t i = 0; i < count && n < max; ++i) {
        const LsItem& it = items[i];
        Item x;
        std::memset(&x, 0, sizeof(x));
        x.frame = levelTick;
        x.player = it.player;
        x.closedAt = (haveLocal && it.player == me) ? lf.closedAt : levelTick;
        if (it.kind == LsItemKind::Session) {
            x.ctl = it.code;
            x.seq = (haveLocal && it.player == me && it.index < lf.nCtl) ? lf.ctlSeq[it.index] : 0;
        } else {
            const CmdProto::DecodeResult d = CmdProto::Decode(it.data, it.len, x.ev);   // the receiver's check
            if (d != CmdProto::D_OK) {
                NoteLimited(g_st.decodeFail, 10, "player %u's event %u of epoch tick %u refused (%s) - not executed.", it.player, it.index, T,
                            CmdProto::DecodeText(d));
                continue;
            }
            if (it.player == me) x.seq = (haveLocal && it.index < lf.nEv) ? lf.evSeq[it.index] : 0;
            else x.seq = g_remoteSeq[it.player % kMaxPlayers]++;
        }
        out[n++] = x;
    }
    if (haveLocal) lf.used = false;
    return n;
}

bool InEpoch() { return g_ls && g_ls->InEpoch(); }

// WP-40: RHGame::Run waits in a modal window of this machine (the Esc menu) - the level's tick as Run would make it (its own
// conditions, the engine's tick through the pipeline: the gate decides), the result into the state as Run does
// (0x0050FEEB), then the loop pass (frames out, catch-up). Not a frame of Run: the pass does not count as one drawn.
int ModalPass(void* pGameV, bool tick) {
    auto* pGame = static_cast<uint8_t*>(pGameV);
    if (!pGame || !OnMainThread() || Context() != Ctx::Live) return 0;
    int how = 0;
    if (tick && g_ls && g_ls->InEpoch() && CanTickNow(pGame)) {
        uint8_t* E = *reinterpret_cast<uint8_t**>(pGame + G_Engine);
        const uint32_t before = g_st.ticks;
        const int r = reinterpret_cast<PFN_EngineTick>(kAddrEngineTick)(E, nullptr);
        *reinterpret_cast<int*>(pGame + G_State) = r;
        how = g_st.ticks != before ? 1 : 2;
    }
    const bool framed = g_framedSinceTick;
    Tick::OnLoopPass(pGame);
    g_framedSinceTick = framed;                        // no frame of Run was drawn after this tick
    return how;
}

bool EpochTick(uint32_t& epoch, uint32_t& next) {
    epoch = g_epochNo;
    next = 0;
    if (!g_ls || !g_ls->InEpoch()) return false;
    next = g_ls->NextTick();
    return true;
}

int Delay() { return (g_ls && g_ls->InEpoch()) ? g_ls->Delay() : g_d0; }

bool LocalSeqWaitingAfter(uint32_t seq, bool ignoreMoves) {
    if (!g_ls || !g_ls->InEpoch()) return false;
    for (const LocalFrame& lf : g_local) {
        if (!lf.used) continue;
        for (int k = 0; k < lf.nEv; ++k) if (lf.evSeq[k] > seq && !(ignoreMoves && lf.evMove[k])) return true;
        for (int k = 0; k < lf.nCtl; ++k) if (lf.ctlSeq[k] > seq) return true;
    }
    return false;
}

int QueuedLocal() {
    int n = 0;
    for (const LocalFrame& lf : g_local) if (lf.used) n += lf.nEv + lf.nCtl;
    return n;
}

void Describe(char* out, size_t size) {
    Lock lock;
    std::snprintf(out, size, "%s", g_desc);
}

int LocalPlayer() { return (g_role == NR_CLIENT && g_joined) ? g_me : 0; }

// ---- WP-41 (coop_flow) ----------------------------------------------------------------------------------------------------
void SetLocalStatus(uint8_t kind) {
    if (!g_installed || !g_ls || !Coop::OnMainThread() || kind > ST_LAST || kind == g_myStatus) return;
    Logger::Info("Coop: session - this machine's STATUS: %u -> %u.", g_myStatus, kind);
    g_myStatus = kind;
    if (g_role == NR_HOST) {
        for (int s = 1; s < kMaxPlayers; ++s) if (g_peer[s].st == PS_WELCOMED) SendStatusTo(s);
    } else if (g_role == NR_CLIENT && g_welcomed) {
        SendStatusTo(0);
    }
}

uint8_t PeerStatus(int player) {
    if (player < 0 || player >= kMaxPlayers) return ST_NONE;
    if (g_ls && player == static_cast<int>(LocalPlayer())) return g_myStatus;
    return g_peerStatus[player];
}

int StoryCloseSec() {
    if (g_role == NR_CLIENT) return g_hostStoryClose;
    const int sc = Config().storyClose;
    return sc < 0 ? 0 : (sc > 3600 ? 3600 : sc);
}

bool PostInitFirst(bool fresh) {
    if (!g_installed || !g_ls || !g_net || g_role != NR_HOST || !Coop::OnMainThread()) return true;
    int welcomed = 0;
    for (int s = 1; s < kMaxPlayers; ++s) if (g_peer[s].st == PS_WELCOMED) ++welcomed;
    if (welcomed == 0) return true;             // nobody to show the windows to: as before (a later player gets a SYNC)
    Sync::LoadInfo li{};
    const bool have = Sync::LastLoad(li);
    if (fresh) {
        // the load's file goes out now - every client loads it while the host's own PostInitialize (and its windows) runs;
        // the epoch begins at the host's gate when every one answered SYNC_READY (each after closing his windows)
        if (!have || !li.ok || li.serial == g_hs.serial || li.serial == g_hs.usedSerial) return true;
        if (!ReadOffer(li)) return true;        // HostTryStart asks a new save after H0, as before
        const uint8_t reason = g_hs.reason ? g_hs.reason : SR_START;
        if (!g_hs.askedMs) g_hs.askedMs = li.doneMs;
        g_hs.resyncAsked = false;
        g_hs.serial = li.serial;
        g_hs.offeredMs = NowMs();
        g_syncFail[0] = 0;
        g_earlyOffer = true;
        ++g_earlyOffers;
        int offered = 0;
        for (int s = 1; s < kMaxPlayers; ++s) {
            if (g_peer[s].st != PS_WELCOMED) continue;
            g_ps[s] = PeerSync{};
            if (OfferTo(s, reason)) ++offered;
        }
        Logger::Info("Coop: session - WP-41: the SYNC of load %u ('%s') offered to %d client(s) BEFORE the host's PostInitialize - every machine runs "
                     "it and sees its windows; tick 0 when every one closed them.", li.serial, li.file, offered);
        LsLine("E sync-early load=%u offered=%d\n", li.serial, offered);
        return true;
    }
    // a level without a load of its own (the mission started from the camp, the next level): its SYNC's save first
    AskResync(SR_START, "the level began without a load - its SYNC goes before PostInitialize");
    if (!g_hs.resyncAsked) return true;         // not asked: PostInitialize now, the SYNC after it (as before WP-41)
    ++g_deferred;
    Logger::Info("Coop: session - WP-41: PostInitialize of a level that began without a load waits for the SYNC's save and its load in place "
                 "(deferred %u time(s)).", g_deferred);
    return false;
}

bool HostResync(const char* why) {
    if (!g_installed || !g_ls || g_role != NR_HOST || !Coop::OnMainThread() || !g_ls->InEpoch()) return false;
    AskResync(SR_RESYNC, why ? why : "coop_flow");
    return g_hs.resyncAsked;
}

void EndEpochHere(const char* why) {
    if (!g_installed || !g_ls || !Coop::OnMainThread() || !g_ls->InEpoch()) return;
    EndEpochNow(why ? why : "coop_flow");
}

void PlayerName(int player, char* out, size_t size) {
    if (!out || !size) return;
    char raw[64] = {};
    if (player == LocalPlayer()) MyName(raw, sizeof(raw));
    else if (g_role == NR_CLIENT && player == 0) std::snprintf(raw, sizeof(raw), "%s", g_hostName);
    else if (g_role == NR_HOST && player > 0 && player < kMaxPlayers && g_peer[player].st != PS_REJECTED) std::snprintf(raw, sizeof(raw), "%s", g_peer[player].name);
    char clean[16];
    CleanName(raw, clean, sizeof(clean));
    if (clean[0]) std::snprintf(out, size, "%s", clean);
    else std::snprintf(out, size, Lang::T("Gracz %d", "Player %d"), player + 1);
}

void RefuseSender(int player, uint8_t reason, const char* why) {
    if (g_role == NR_HOST && player >= 1 && player < kMaxPlayers) {
        // dropped in the pulse (not inside the tick's command stage)
        InterlockedExchange(&g_execDropReason, reason);
        InterlockedOr(&g_execDropMask, 1L << player);
        Logger::Warn("Coop: session - a command of player %d refused at its execution (%s: %s) - he is dropped.", player,
                     ValidProto::ReasonText(reason), why ? why : "-");
    } else if (g_role == NR_CLIENT && player == kHostPlayer) {
        char what[64];
        std::snprintf(what, sizeof(what), "a command refused at its execution (%s)", ValidProto::ReasonText(reason));
        LeaveForProtocol(what, why ? why : "-");
    }
}

void Shutdown(const char* why) {
    if (!g_installed || !Coop::OnMainThread()) return;
    // WP-43: this side says BYE (the game ends, the player left) - the host frees the place: the ticket is no use any more
    // (while the link is lost no BYE arrives and the host keeps the place: the ticket stays for the next start)
    if (g_role == NR_CLIENT && g_joined) DeleteTicket("this player left the session");
    NetStop(why && why[0] ? why : "the session ends");
}

// ---- WP-LAN-1 (coop_lan) --------------------------------------------------------------------------------------------
void GetLanState(LanState& o) {
    o = LanState{};
    if (!g_installed || !g_ls) return;
    o.role = g_role == NR_HOST ? 1 : (g_role == NR_CLIENT ? 2 : 0);
    o.inEpoch = g_ls->InEpoch();
    if (o.inEpoch) {
        for (uint8_t m = g_ls->Members(); m; m &= static_cast<uint8_t>(m - 1)) ++o.members;
        o.delay = static_cast<int>(g_ls->Delay());
        if (static_cast<LsGate>(g_gateKind) == LsGate::Wait) o.waitMs = g_gateWaitMs;
    }
    if (g_role == NR_HOST) {
        o.listening = g_listening;
        for (int s = 1; s < kMaxPlayers; ++s) {
            const Peer& p = g_peer[s];
            if (p.st == PS_AUTHED) ++o.authed;
            else if (p.st == PS_WELCOMED) ++o.welcomed;
            else if (p.st == PS_LOST) ++o.lost;
            if (g_ps[s].offered && !g_ps[s].decided) o.syncing = true;
            NetPeerStats ps{};
            if (p.st == PS_WELCOMED && g_net && g_net->GetPeerStats(s, ps) && ps.rttAvgMs > o.rttMs) o.rttMs = ps.rttAvgMs;
        }
        if (g_hs.resyncAsked) o.syncing = true;
    } else if (g_role == NR_CLIENT) {
        o.welcomed = g_welcomed ? 1 : 0;
        o.lost = (!g_joined && g_everLost) ? 1 : 0;
        o.syncing = g_cs.pending;
        NetPeerStats ps{};
        if (g_net && g_net->GetPeerStats(0, ps)) o.rttMs = ps.rttAvgMs;
    }
    o.ends = g_netEnds;
    o.endKind = g_netEnds ? g_endKind : 0;
    o.endReason = g_endReason;
    std::snprintf(o.endText, sizeof(o.endText), "%s", g_netEnd);
    if (g_role != NR_OFF) std::snprintf(o.syncFail, sizeof(o.syncFail), "%s", g_syncFail);
    // WP-41
    if (o.inEpoch && static_cast<LsGate>(g_gateKind) == LsGate::Wait) o.waitMask = static_cast<uint8_t>(g_gateMask);
    if (g_role == NR_HOST) {
        for (int s = 1; s < kMaxPlayers && s < 8; ++s) {
            if (g_ps[s].offered && !g_ps[s].decided && !g_peer[s].ready) o.syncWaitMask |= static_cast<uint8_t>(1u << s);
        }
        Sync::LoadInfo li{};
        o.syncOwnReady = Sync::LastLoad(li) && li.h0Valid && li.serial == g_hs.serial;
    } else if (g_role == NR_CLIENT && g_cs.pending && g_cs.readySent) {
        o.syncWaitMask = 1;
    }
    for (int p = 0; p < 4 && p < kMaxPlayers; ++p) o.status[p] = PeerStatus(p);
    // WP-43 / WP-44
    const double now = NowMs();
    if (g_goneKind && g_role == NR_HOST) {
        std::snprintf(o.goneName, sizeof(o.goneName), "%s", g_goneName);
        o.goneKind = g_goneKind;
        o.goneAgoMs = static_cast<unsigned>(now - g_goneMs);
        for (int s = 1; s < kMaxPlayers; ++s) {
            if (g_gone[s].pending) {
                const double left = kLostGraceMs - (now - g_gone[s].lostMs);
                o.graceLeftMs = left > 0.0 ? static_cast<unsigned>(left) : 1u;
            }
        }
        if (g_goneKind == 2 && o.lost > 0) {
            const double left = 120000.0 - (now - g_goneMs);     // the transport's reconnectWindowMs (default)
            o.returnLeftMs = left > 0.0 ? static_cast<unsigned>(left) : 0u;
        }
    }
    o.hostEnded = g_hostEnded;
    if (g_role == NR_CLIENT && g_hostLostMs > 0.0) o.hostLostMs = static_cast<unsigned>(now - g_hostLostMs);
    // WP-50
    if (o.inEpoch) o.memberMask = static_cast<uint8_t>(g_ls->Members());
    if (g_role == NR_HOST) {
        o.peerMask = 1;
        for (int s = 1; s < kMaxPlayers && s < 8; ++s) {
            if (g_peer[s].st == PS_WELCOMED) o.peerMask |= static_cast<uint8_t>(1u << s);
            else if (g_peer[s].st == PS_LOST) o.lostMask |= static_cast<uint8_t>(1u << s);
        }
    } else if (g_role == NR_CLIENT && g_welcomed && g_me < 8) {
        o.peerMask = static_cast<uint8_t>(1u | (1u << g_me));
    }
    const Settings& c = Config();
    o.elevated = g_elevRefused || (Elevated() && (c.host || !c.allowElevated));
}

bool StartNet(bool host) {
    if (!g_installed || !g_ls || g_role != NR_OFF || !Coop::OnMainThread()) return false;
    {
        Lock lock;
        g_reqAddr[0] = 0;                       // a client joins [Coop] Address (test mode without one: 127.0.0.1)
    }
    NetStart(host ? REQ_HOST : REQ_JOIN);
    return g_role != NR_OFF;
}

void SetHoldForPlayer(bool on) { g_holdForPlayer = on; }

bool Install() {
    if (g_installed) return true;
    const Settings& cfg = Config();
    g_d0 = static_cast<uint8_t>(cfg.inputDelay < 1 ? 1 : (cfg.inputDelay > kMaxDelay ? kMaxDelay : cfg.inputDelay));
    g_ls = new (std::nothrow) Lockstep();
    if (!g_ls || !g_ls->Valid()) {
        delete g_ls;
        g_ls = nullptr;
        Logger::Error("Coop: session - the lockstep core could not be made (no memory) - no co-op commands in this run.");
        return false;
    }
    LsConfig lc;                                // steady_clock, Stall after 1 s, StallTimeout after 5 s (§5.9)
    g_ls->Configure(lc);
    SetOurWindow();                             // parked: no epoch yet
    g_test = TestHarness::Enabled();
    if (g_test) {
        char v[128];
        if (Env("SHERWOODFIX_COOP_PEER", v, sizeof(v))) {
            if (!_stricmp(v, "echo")) g_peerModeNext = P_ECHO;
            else if (!_strnicmp(v, "ref:", 4)) {
                char name[64] = {}, tag[64] = {};
                const char* colon = std::strchr(v + 4, ':');
                if (colon) {
                    std::snprintf(name, sizeof(name), "%.*s", static_cast<int>(colon - (v + 4)), v + 4);
                    std::snprintf(tag, sizeof(tag), "%s", colon + 1);
                }
                if (ValidName(name) && ValidName(tag)) {
                    std::snprintf(g_refName, sizeof(g_refName), "%s", name);
                    std::snprintf(g_refTag, sizeof(g_refTag), "%s", tag);
                    g_peerModeNext = P_REF;
                } else {
                    Logger::Warn("Coop: session - SHERWOODFIX_COOP_PEER=%s ignored (ref:NAME:TAG).", v);
                }
            }
        }
        if (Env("SHERWOODFIX_COOP_LSDEEP", v, sizeof(v))) g_deepEvery = std::atoi(v) < 0 ? 0 : std::atoi(v);
        if (Env("SHERWOODFIX_COOP_LSLAG", v, sizeof(v))) g_lagMs = std::atoi(v) < 0 ? 0 : std::atoi(v);
        // WP-44 (test): this process counts as one with administrator rights (the refusal and the status line without UAC)
        if (Env("SHERWOODFIX_COOP_FAKEELEVATED", v, sizeof(v)) && v[0] == '1') {
            g_fakeElevated = true;
            Logger::Warn("Coop: session - TEST: SHERWOODFIX_COOP_FAKEELEVATED=1 - this process counts as one with administrator rights.");
        }
        g_peerLs = new (std::nothrow) Lockstep();
        g_toPeer = new (std::nothrow) WireMsg[kWire];
        g_toUs = new (std::nothrow) WireMsg[kWire];
        if (!g_peerLs || !g_peerLs->Valid() || !g_toPeer || !g_toUs) {
            delete g_peerLs;
            delete[] g_toPeer;
            delete[] g_toUs;
            g_peerLs = nullptr;
            g_toPeer = g_toUs = nullptr;
            g_peerModeNext = P_OFF;
            Logger::Warn("Coop: session - the virtual peer could not be made (no memory) - epochs of this instance alone.");
        } else {
            g_peerLs->Configure(lc);
            SetPeerWindow();                    // a client's window parked before it joins (WP-20 §6 item 1)
        }
    }
    bool ok = Tick::AddStage(Tick::kCloseFrame, "session: the frame T+D closed (Lockstep::Attempt), INPUT out", &StageClose, nullptr);
    ok = Tick::AddStage(Tick::kGate, "session: the lockstep gate (the frames of T from every player)", &StageGate, nullptr) && ok;
    ok = Tick::AddStage(Tick::kEpochStart, "session: an epoch begins when the load gate opened (network: SYNC_READY / SYNC_GO)", &StageEpochStart, nullptr) && ok;
    ok = Tick::AddStage(Tick::kFlowAfter, "session: Complete(hash), notices, the pacer's hint", nullptr, &StageAfter) && ok;
    const bool pulseNet = Tick::AddPulse(Tick::kPulseNet, "session: the network (co host / co join, Net::Poll every 1 ms)", &PulseNet);
    const bool pulse = Tick::AddPulse(Tick::kPulseSession, "session: the virtual peer, notices", &PulseSession);
    const bool pass = Tick::AddPass(kPassPriority, "session: catch-up ticks without a frame", &PassSession);
    AddCommands("coop_session", &Verbs);
    Valid::Install();                           // WP-21c: "co valid" (the checks themselves are called from here and coop_cmd)
    if (!ok || !pulse || !pass || !pulseNet) {
        Logger::Error("Coop: session - not every stage / pulse / pass could be registered (stages %d, pulses %d/%d, pass %d) - see the lines above.",
                      ok ? 1 : 0, pulseNet ? 1 : 0, pulse ? 1 : 0, pass ? 1 : 0);
    }
    g_installed = true;
    UpdateDescription();
    Logger::Info("Coop: session - installed: the lockstep core (WP-20) in place of the local queue, D0=%u (InputDelay %d), the core of the full "
                 "hash in the lockstep hash every %ld ticks%s%s%s; the network (coop_net) starts on co host / co join only.", g_d0, cfg.inputDelay,
                 g_deepEvery, g_test ? "; test mode: the virtual peer " : "", g_test ? PeerModeName(g_peerModeNext) : "",
                 (g_test && g_peerModeNext == P_REF) ? " (reference at the epoch's start)" : "");
    return true;
}

} // namespace Coop::Session
#endif
