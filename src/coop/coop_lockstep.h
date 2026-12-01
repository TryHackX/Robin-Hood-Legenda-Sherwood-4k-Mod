#pragma once
// coop_lockstep.h - the lockstep core (work package WP-20): input frames of 2-4 players, the input delay D,
// the tick gate, catch-up, the rotated order of the players' commands, the exchange and comparison of
// state hashes, epochs. Notes, API walk-through and test results: docs\coop\WP-20.md. Wire format:
// coop_proto_lockstep.h.
//
// Pure logic, one thread (the game thread): no sockets, no game addresses, no threads, no locks, no
// static objects. Nothing here throws. Time comes from an injectable millisecond clock (LsConfig).
// The core decides only lockstep questions; what to do about a stalled player, a divergence or a lost
// connection is reported upward (LsNotice, LsGateInfo) and left to the session layer.
//
// Model (docs\COOP_PLAN.md 3.4, 3.5). An epoch starts at tick 0 from the same state on every machine and
// has a fixed set of players (join and leave happen only between epochs, through SYNC). At the first
// attempt of tick T this player closes its frame T + D: the commands added since the previous frame
// plus the hashes of the ticks it executed since then (normally tick T-1). Tick T may run when the
// frames T of every player of the epoch are here. Frames 0..D0-1 are empty and never sent.
//
// One pass of the game loop:
//     while (net.Poll(ev)) ... if (ev is INPUT) ls.OnInput(data, len, ev.slot)   // Rejected -> drop the link
//     ls.AddEvent(...)                       // commands captured from the input, any time
//     LsGateInfo g = ls.Attempt();           // the first call for a tick closes the local frame(s)
//     net.SetFrameWindow(ls.Window())        // BEFORE sending what Attempt closed
//     while (ls.NextOutgoing(p, n)) net.Send(<host: every player of the epoch / client: 0>, T_INPUT, p, n);
//     if (g.gate == LsGate::Run) { for (item : ls.Items()) execute; run the engine tick; ls.Complete(hash); }
//     pacer: ls.Hint()                       // Normal / RetrySoon (gate closed) / CatchUp (others ahead)

#if SHERWOODFIX_COOP

#include "coop_proto_lockstep.h"

#include <cstddef>
#include <cstdint>

namespace Coop {

enum class LsResult : uint8_t {
    Ok,
    BadState,      // no epoch / Complete without a Run / object without memory
    InvalidArg,    // size, value or epoch configuration out of range
    Full,          // the next frame already has kMaxEvents events / kMaxCtl control records
    NotHost,       // session commands and SET_DELAY come from the host only
    NoMemory,
};

// What OnInput did with a received INPUT payload.
enum class LsInput : uint8_t {
    Accepted,
    Ignored,       // an older epoch, or no epoch running (in flight across a SYNC): drop it silently
    Rejected,      // protocol error - the session drops the connection (LsInputInfo says why)
};

enum class LsError : uint8_t {
    None = 0,
    Malformed,     // structure (LsInputInfo::parse)
    FutureEpoch,   // an epoch this side has not begun
    NotMember,     // player not in this epoch
    FromSelf,      // a frame claiming to be this player's
    WrongSource,   // host: the player byte is not the connection's slot; client: not from the host
    Sequence,      // not the next frame of that player (duplicate or gap)
    TooFar,        // beyond what lockstep allows: frame > (frames this side closed) + kMaxDelay
    ClosedAt,      // closedAt above the frame / more than kMaxDelay below it / going back / a tick this side has not allowed yet
    HashOrder,     // hash ticks not strictly increasing or not below closedAt
    CtlNotHost,    // control records from a client
    CtlKind,       // unknown control kind
    CtlValue,      // SET_DELAY of a wrong size or above kMaxDelay
    NoMemory,
};

struct LsInputInfo {
    LsError             error = LsError::None;
    LockProto::InputErr parse = LockProto::InputErr::None;
    uint16_t            epoch = 0;
    uint8_t             player = 0xFF;
    uint32_t            frame = 0;
};

enum class LsGate : uint8_t {
    NoEpoch,       // no epoch running (before the first SYNC, during a SYNC): no tick
    Run,           // tick `tick` may run now: Items(), then Complete(hash)
    Wait,          // frames of `waitMask` missing: skip the tick, draw, try again
};

struct LsGateInfo {
    LsGate   gate = LsGate::NoEpoch;
    uint32_t tick = 0;        // the tick asked about (the next one to run)
    uint8_t  waitMask = 0;    // Wait: bit p = frame `tick` of player p is missing
    uint32_t waitMs = 0;      // Wait: since the first attempt of `tick`; Run: how long it waited
    uint32_t ready = 0;       // ticks from `tick` on whose frames are complete (0 when Wait)
    int32_t  ahead = 0;       // the most advanced other player is this many ticks ahead of `tick`
                              // (from the closedAt of its newest frame - a lower bound)
};

enum class LsPace : uint8_t {
    Normal,        // follow the usual tick schedule
    RetrySoon,     // the gate is closed on this tick: try again after at most one refresh
    CatchUp,       // the next tick can run and another player is >= 2 ticks ahead: run it without waiting
};

enum class LsItemKind : uint8_t {
    Session,       // a session command of the host (code = control kind, C_DROP_PLAYER ...)
    Event,         // a player's command (opaque bytes, coop_proto_cmd.h)
};

// One thing to execute in the current tick, in order. data points into the core: valid until
// Complete(), EndEpoch() or BeginEpoch().
struct LsItem {
    LsItemKind     kind = LsItemKind::Event;
    uint8_t        player = 0;     // Event: whose command; Session: the host
    uint8_t        code = 0;       // Session: control kind; Event: 0
    uint8_t        len = 0;
    uint16_t       index = 0;      // position inside that player's frame
    const uint8_t* data = nullptr;
};

enum class LsNoticeKind : uint8_t {
    Stall,           // the gate has waited stallNoticeMs on `tick`; players = the missing ones
    StallTimeout,    // ... and stallTimeoutMs: the session decides (wait, resync without them, leave)
    StallEnd,        // `tick` ran after a Stall notice; ms = the whole wait
    Divergence,      // the hash of `tick` differs from player `players` (one bit); local, remote. Once per
                     // player and epoch; the earliest differing tick is FirstDivergence()
    DelayChanged,    // SET_DELAY carried by frame `tick`: oldDelay -> newDelay from tick + 1 on
};

struct LsNotice {
    LsNoticeKind kind = LsNoticeKind::Stall;
    uint16_t     epoch = 0;
    uint32_t     tick = 0;
    uint8_t      players = 0;
    uint8_t      oldDelay = 0, newDelay = 0;
    uint32_t     ms = 0;
    uint64_t     local = 0, remote = 0;
};

struct LsConfig {
    uint64_t (*clockMs)(void* ctx) = nullptr;   // monotonic milliseconds; nullptr = std::chrono::steady_clock
    void*    clockCtx = nullptr;
    uint32_t stallNoticeMs = 1000;
    uint32_t stallTimeoutMs = 5000;             // docs\COOP_PLAN.md 5.9
};

struct LsEpoch {
    uint16_t epoch = 1;          // newer than the previous one (serial arithmetic, as the transport)
    uint8_t  members = 0;        // bit p = player p takes part; must contain the host (0) and localPlayer
    uint8_t  localPlayer = 0;
    uint8_t  delay = LockProto::kDefaultDelay;   // D0, the same on every machine (SYNC_GO)
};

// The frame window for Coop::Net::SetFrameWindow. In an epoch: [first, first + span] =
// [next tick, frames this side closed + kMaxDelay] - nothing outside it can come from a correct peer.
// Outside an epoch: "parked" - an epoch number that makes every realistic epoch older, so the transport
// drops INPUT silently (a joining or returning player, a player left out of an epoch, a SYNC).
struct LsWindow {
    uint16_t epoch = 0;
    uint32_t first = 0;
    uint16_t span = 0;
    bool     parked = true;
};

struct LsStats {
    uint32_t ticks = 0;             // Complete() calls
    uint32_t attempts = 0;
    uint32_t blockedAttempts = 0;   // Attempt() returning Wait
    uint32_t waitedTicks = 0;       // ticks that had at least one blocked attempt
    uint32_t maxWaitMs = 0;
    uint64_t totalWaitMs = 0;
    uint32_t catchUpTicks = 0;      // ticks run while another player was >= 2 ticks ahead
    uint32_t framesClosed = 0;      // local frames (sent payloads)
    uint32_t gapFrames = 0;         // ... of them empty fillers after D grew
    uint32_t framesReceived = 0;
    uint32_t ignored = 0;           // OnInput -> Ignored
    uint32_t rejected = 0;          // OnInput -> Rejected
    uint64_t bytesOut = 0, bytesIn = 0;
    uint32_t eventsAdded = 0;
    uint32_t itemsDelivered = 0;
    uint32_t hashesCompared = 0;
    uint32_t hashMismatches = 0;
    uint32_t delayChanges = 0;
    uint32_t noticesDropped = 0;
    uint32_t epochs = 0;
};

class Lockstep {
public:
    Lockstep() noexcept;
    ~Lockstep();
    Lockstep(const Lockstep&) = delete;
    Lockstep& operator=(const Lockstep&) = delete;

    bool     Valid() const noexcept;                       // false only if the constructor had no memory
    bool     Failed() const noexcept;                      // an allocation failed in this epoch: gate NoEpoch until the next BeginEpoch
    LsResult Configure(const LsConfig& cfg) noexcept;      // any time

    // ---- epochs -----------------------------------------------------------------------------------
    // Ends the running epoch, if any, and starts the new one at tick 0. Call it on every machine with
    // the same members and delay, after loading the epoch's start state (host: before sending SYNC_GO,
    // client: when SYNC_GO arrives, before polling the next message).
    LsResult BeginEpoch(const LsEpoch& e) noexcept;
    // Frames, pending commands and the outbox are dropped; Window() parks. Divergence info is kept.
    void     EndEpoch() noexcept;

    // ---- local input: goes into the next frame this player closes -------------------------------------
    LsResult AddEvent(const void* data, size_t len) noexcept;                             // 1..kMaxEventBytes
    LsResult AddSessionCommand(uint8_t kind, const void* data, size_t len) noexcept;     // host; IsSessionKind
    LsResult RequestDelay(uint8_t delay) noexcept;                                       // host; 0..kMaxDelay
    size_t   PendingEvents() const noexcept;

    // ---- received frames --------------------------------------------------------------------------
    // payload = the whole T_INPUT payload. fromSlot = the connection it came from (NetEvent::slot), or
    // -1 not to check it. The frame is checked completely before anything changes.
    LsInput  OnInput(const void* payload, size_t len, int fromSlot, LsInputInfo* info = nullptr) noexcept;

    // ---- the tick ---------------------------------------------------------------------------------
    LsGateInfo    Attempt() noexcept;                      // closes the local frame(s) at the first call for a tick
    const LsItem* Items(size_t& count) const noexcept;     // after Attempt() == Run, until Complete()
    LsResult      Complete(uint64_t hash) noexcept;        // tick executed; hash of the state after it
    LsGateInfo    Peek() const noexcept;                   // the gate now, without closing anything
    LsPace        Hint() const noexcept;

    // ---- to the transport -------------------------------------------------------------------------
    // One INPUT payload per call, in order; data valid until the next call of a non-const method.
    bool     NextOutgoing(const uint8_t*& data, size_t& len) noexcept;
    LsWindow Window() const noexcept;

    // ---- reports ----------------------------------------------------------------------------------
    bool     PollNotice(LsNotice& n) noexcept;

    bool     InEpoch() const noexcept;
    uint16_t Epoch() const noexcept;                       // running epoch, or the last one
    uint8_t  Members() const noexcept;
    uint8_t  LocalPlayer() const noexcept;
    uint32_t NextTick() const noexcept;
    uint32_t ClosedFrames() const noexcept;                // frames this player has closed (0..n-1)
    uint8_t  Delay() const noexcept;                       // D used for the next frame closed
    uint32_t ReceivedFrames(int player) const noexcept;    // frames of that player here (implicit ones counted)
    uint32_t SilenceMs(int player) const noexcept;         // since its last frame (0 for self / non-member)
    bool     FirstDivergence(uint32_t& tick, uint8_t& player) const noexcept;
    // WP-LAN-3: EVERY differing tick, in the order compared (the Divergence notice comes once per player and epoch) - the
    // session tells a light tick from a core tick and heals a later divergence too. The last 64 kept; cleared by the epochs.
    bool     PollMismatch(uint32_t& tick, uint8_t& player) noexcept;
    bool     LocalHash(uint32_t tick, uint64_t& hash) const noexcept;               // the last kHashRingLen ticks
    uint32_t ExportHashes(uint32_t fromTick, uint64_t* out, uint32_t max) const noexcept;   // consecutive, for HASH_RING
    // First tick in [firstTick, firstTick + count) whose hash differs from the local one (ticks known on
    // both sides only); false when none differs. compared = how many ticks could be compared.
    bool     CompareHashes(uint32_t firstTick, const uint64_t* hashes, uint32_t count, uint32_t& firstDiff,
                           uint32_t* compared = nullptr) const noexcept;
    void     GetStats(LsStats& s) const noexcept;

    // The order rule (players of `members` sorted by number, the first is the (tick mod n)-th); returns n.
    static uint8_t RotatedOrder(uint8_t members, uint32_t tick, uint8_t out[LockProto::kMaxPlayers]) noexcept;

    static const char* ResultText(LsResult r) noexcept;
    static const char* ErrorText(LsError e) noexcept;
    static const char* GateText(LsGate g) noexcept;
    static const char* PaceText(LsPace p) noexcept;
    static const char* NoticeText(LsNoticeKind k) noexcept;

private:
    struct Impl;
    Impl* m_;
};

} // namespace Coop

#endif // SHERWOODFIX_COOP
