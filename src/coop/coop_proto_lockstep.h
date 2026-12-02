#pragma once
// coop_proto_lockstep.h - the co-op wire protocol, lockstep part (work package WP-20): input frames,
// the hashes they carry, the host's session commands, the hash ring. Notes: docs\coop\WP-20.md.
//
// Owner: coop_lockstep.*. The transport (coop_proto_net.h) sees these payloads as opaque application
// messages (type >= 0x20) and applies only the rules registered with Coop::Net::SetTypeRules - the
// numbers for those rules are below (kInputMinLen, kInputMaxLen, kInputStampOffset).
//
// This header is pure C++: no Windows headers, no allocation, no global state. The test programs in
// tools\cooptest\ include it directly. Byte order: little-endian everywhere.
//
// ---- INPUT (T_INPUT), one frame of one player ------------------------------------------------------
//
//   +0  u16 epoch          the epoch the frame belongs to (the transport's frame window checks it)
//   +2  u32 frame          frame number = the tick (epoch-relative) whose commands it carries
//   +6  u8  player         the sender writes its own number; the host's transport overwrites it with
//                          the number of the connection it came from (kNetStamp, offset 6)
//   +7  u8  flags          0 (reserved)
//   +8  u32 closedAt       the tick the sender was about to run when it closed this frame; the sender
//                          has executed every tick below it. frame = closedAt + D for the frame that
//                          carries the commands; a frame closed in the same attempt to fill a gap
//                          after D grew has the same closedAt
//   +12 u8  nHash          0..kMaxHashes hash entries
//   +13 u8  nCtl           0..kMaxCtl control records (only in the host's frames)
//   +14 u16 nEvents        0..kMaxEvents events
//   +16 nHash   x { u32 tick, u64 hash }            state hash after `tick`; ticks strictly increasing,
//                                                   all below closedAt (normally one entry: closedAt-1)
//       nCtl    x { u8 kind, u8 len, len bytes }    len <= kMaxCtlBytes; kinds below
//       nEvents x { u8 len, len bytes }             1 <= len <= kMaxEventBytes; opaque here
//                                                   (the CmdEvent format is coop_proto_cmd.h)
//   nothing may follow the last event.
//
// Frames 0..D0-1 of an epoch (D0 = the delay the epoch starts with) are empty for every player and
// never sent: the first frame a player sends in an epoch is frame D0.
//
// Order of execution in tick T (the same on every machine):
//   1. the session commands (kinds C_FIRST_SESSION..C_LAST_SESSION) of the host's frame T, in their order;
//   2. the events of every player of the epoch, players in the rotated order: the epoch's players sorted
//      by number, the first one is the (T mod n)-th, then cyclically; one player's events in the order
//      he added them.
//   Core kinds (C_SET_DELAY) are consumed by the lockstep core and are not delivered.
//
// ---- HASH_RING (T_HASH_RING), diagnostics after a divergence ---------------------------------------
//
//   +0  u16 epoch
//   +2  u32 firstTick
//   +6  u16 count          0..kHashRingLen
//   +8  count x u64        the state hashes after firstTick, firstTick+1, ... (consecutive ticks)

#include <cstddef>
#include <cstdint>

namespace Coop::LockProto {

// ---- message types (application range, coop_proto_net.h kFirstAppType = 0x20) ----------------------

enum : uint8_t {
    T_INPUT     = 0x20,   // both directions; windowed, stamped at kInputStampOffset, relayed by the host
    T_HASH_RING = 0x21,   // both directions; not windowed
};
// Proposed allocation of the rest (not used by the lockstep core): 0x22..0x2F lockstep reserve,
// 0x30..0x4F session (HELLO, WELCOME, REJECT, STATUS, SYNC_BEGIN/END/READY/GO, DUMP_AT, MODAL_RESULT;
// coop_session), 0x50..0x5F commands outside INPUT (coop_proto_cmd.h).

// ---- limits -----------------------------------------------------------------------------------------

inline constexpr int      kMaxPlayers = 4;         // the host is player 0, clients are 1..3
inline constexpr uint8_t  kHostPlayer = 0;
inline constexpr uint8_t  kMaxDelay = 15;          // D in ticks (600 ms at 25 ticks/s)
inline constexpr uint8_t  kDefaultDelay = 3;
inline constexpr uint16_t kMaxEvents = 64;         // per frame (docs\COOP_PLAN.md 3.4)
inline constexpr uint8_t  kMaxEventBytes = 128;    // one event
inline constexpr uint8_t  kMaxCtl = 8;             // control records per frame
inline constexpr uint8_t  kMaxCtlBytes = 32;       // payload of one control record
inline constexpr uint8_t  kMaxHashes = 32;         // hash entries per frame (D falling from 15 to 0 needs 16)
inline constexpr uint32_t kHashRingLen = 512;      // local hashes kept (docs\COOP_PLAN.md 4.3)

// ---- INPUT layout -----------------------------------------------------------------------------------

inline constexpr size_t kInputHeader = 16;
inline constexpr size_t kInputStampOffset = 6;     // NetTypeRule::stampOffset (>= the 6-byte window header)
inline constexpr size_t kHashEntrySize = 12;
inline constexpr size_t kMaxCtlBlock = size_t(kMaxCtl) * (2 + kMaxCtlBytes);
inline constexpr size_t kMaxEventBlock = size_t(kMaxEvents) * (1 + kMaxEventBytes);
inline constexpr size_t kMaxInputPayload = kInputHeader + size_t(kMaxHashes) * kHashEntrySize + kMaxCtlBlock + kMaxEventBlock;
inline constexpr size_t kInputMinLen = kInputHeader;          // NetTypeRule::minLen
inline constexpr size_t kInputMaxLen = kMaxInputPayload;      // NetTypeRule::maxLen
static_assert(kMaxInputPayload <= 32767, "an INPUT payload must fit one transport frame");

// The transport rule for T_INPUT (coop_net.h): kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp |
// kNetRelay, minLen kInputMinLen, maxLen kInputMaxLen, stampOffset kInputStampOffset.
// The frame window the transport must be given is Coop::Lockstep::Window() (docs\coop\WP-20.md).

// ---- control records --------------------------------------------------------------------------------

enum : uint8_t {
    // core kinds: consumed by the lockstep core
    C_SET_DELAY    = 0x01,   // u8 D (0..kMaxDelay): from tick T+1 on every player closes frames T'+D;
                             // T = the frame (tick) that carries the record
    // session commands (docs\COOP_PLAN.md appendix B): host only, delivered to the caller in the tick,
    // payload checked by the session layer, not here
    C_FIRST_SESSION = 0x40,
    C_DROP_PLAYER  = 0x40,   // u8 player
    C_DESELECT_ALL = 0x41,   // -
    C_SAVE_POINT   = 0x42,   // session-defined
    C_TEST_CHEAT   = 0x43,   // session-defined
    C_SAVE_NAMED   = 0x44,   // WP-40: "Save" of the host's Esc menu - a named save on every machine, no payload
    C_CONFIRM_CLOSE = 0x45,  // WP-41: the host said "no" to the question of a window Tick made - every machine closes it, no payload
    C_TEST_WIN     = 0x46,   // WP-41 (test mode only): "objectives done, ask" (0x004E3220(E, 1)) at that tick, no payload
    C_TEST_TAKE    = 0x47,   // WP-41 (test mode only): coop_cam's "take" of the test object at that tick, no payload
    C_LAST_SESSION = 0x7F,
};

constexpr bool IsSessionKind(uint8_t k) { return k >= C_FIRST_SESSION && k <= C_LAST_SESSION; }
constexpr bool IsCoreKind(uint8_t k) { return k == C_SET_DELAY; }

// ---- little-endian helpers --------------------------------------------------------------------------

inline void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void Put32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24); }
inline void Put64(uint8_t* p, uint64_t v) { Put32(p, uint32_t(v)); Put32(p + 4, uint32_t(v >> 32)); }
inline uint32_t Get16(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8); }
inline uint32_t Get32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
inline uint64_t Get64(const uint8_t* p) { return uint64_t(Get32(p)) | (uint64_t(Get32(p + 4)) << 32); }

// ---- INPUT: parse (structure only) ------------------------------------------------------------------

struct InputHeader {
    uint16_t epoch = 0;
    uint32_t frame = 0;
    uint8_t  player = 0;
    uint8_t  flags = 0;
    uint32_t closedAt = 0;
    uint8_t  nHash = 0;
    uint8_t  nCtl = 0;
    uint16_t nEvents = 0;
};

struct InputView {
    InputHeader    h;
    const uint8_t* hashes = nullptr;    // nHash x 12 bytes
    const uint8_t* ctl = nullptr;       // the control block as on the wire
    size_t         ctlLen = 0;
    const uint8_t* events = nullptr;    // the event block as on the wire
    size_t         eventsLen = 0;
};

enum class InputErr : uint8_t {
    None = 0,
    Short,        // shorter than the header
    Long,         // longer than kMaxInputPayload
    Flags,        // reserved flags set
    Counts,       // nHash / nCtl / nEvents above the limits
    HashBlock,    // hash entries cut off
    CtlBlock,     // control record cut off
    CtlLen,       // control record longer than kMaxCtlBytes
    EventBlock,   // event cut off
    EventLen,     // event of length 0 or above kMaxEventBytes
    Trailing,     // bytes after the last event
};

// Checks every length and count; nothing is read beyond p + n. Semantics (epoch, sequence, who may send
// control records, hash ticks) are checked by the lockstep core.
inline InputErr ParseInput(const uint8_t* p, size_t n, InputView& v)
{
    if (n < kInputHeader) return InputErr::Short;
    if (n > kMaxInputPayload) return InputErr::Long;
    v.h.epoch = uint16_t(Get16(p + 0));
    v.h.frame = Get32(p + 2);
    v.h.player = p[6];
    v.h.flags = p[7];
    v.h.closedAt = Get32(p + 8);
    v.h.nHash = p[12];
    v.h.nCtl = p[13];
    v.h.nEvents = uint16_t(Get16(p + 14));
    if (v.h.flags != 0) return InputErr::Flags;
    if (v.h.nHash > kMaxHashes || v.h.nCtl > kMaxCtl || v.h.nEvents > kMaxEvents) return InputErr::Counts;
    size_t off = kInputHeader;
    const size_t hashBytes = size_t(v.h.nHash) * kHashEntrySize;
    if (n - off < hashBytes) return InputErr::HashBlock;
    v.hashes = p + off;
    off += hashBytes;
    v.ctl = p + off;
    for (unsigned i = 0; i < v.h.nCtl; ++i) {
        if (n - off < 2) return InputErr::CtlBlock;
        const size_t len = p[off + 1];
        if (len > kMaxCtlBytes) return InputErr::CtlLen;
        if (n - off - 2 < len) return InputErr::CtlBlock;
        off += 2 + len;
    }
    v.ctlLen = size_t(p + off - v.ctl);
    v.events = p + off;
    for (unsigned i = 0; i < v.h.nEvents; ++i) {
        if (n - off < 1) return InputErr::EventBlock;
        const size_t len = p[off];
        if (len == 0 || len > kMaxEventBytes) return InputErr::EventLen;
        if (n - off - 1 < len) return InputErr::EventBlock;
        off += 1 + len;
    }
    v.eventsLen = size_t(p + off - v.events);
    if (off != n) return InputErr::Trailing;
    return InputErr::None;
}

inline void PutInputHeader(uint8_t* p, const InputHeader& h)
{
    Put16(p + 0, h.epoch);
    Put32(p + 2, h.frame);
    p[6] = h.player;
    p[7] = h.flags;
    Put32(p + 8, h.closedAt);
    p[12] = h.nHash;
    p[13] = h.nCtl;
    Put16(p + 14, h.nEvents);
}

inline const char* InputErrText(InputErr e)
{
    switch (e) {
    case InputErr::None:       return "None";
    case InputErr::Short:      return "Short";
    case InputErr::Long:       return "Long";
    case InputErr::Flags:      return "Flags";
    case InputErr::Counts:     return "Counts";
    case InputErr::HashBlock:  return "HashBlock";
    case InputErr::CtlBlock:   return "CtlBlock";
    case InputErr::CtlLen:     return "CtlLen";
    case InputErr::EventBlock: return "EventBlock";
    case InputErr::EventLen:   return "EventLen";
    case InputErr::Trailing:   return "Trailing";
    }
    return "?";
}

// ---- HASH_RING ----------------------------------------------------------------------------------------

inline constexpr size_t kHashRingHeader = 8;
inline constexpr size_t kMaxHashRingPayload = kHashRingHeader + size_t(kHashRingLen) * 8;

// Writes a HASH_RING payload; returns its size, 0 when it does not fit cap or count is too large.
inline size_t PutHashRing(uint8_t* p, size_t cap, uint16_t epoch, uint32_t firstTick, const uint64_t* hashes, uint32_t count)
{
    if (count > kHashRingLen) return 0;
    const size_t need = kHashRingHeader + size_t(count) * 8;
    if (cap < need) return 0;
    Put16(p + 0, epoch);
    Put32(p + 2, firstTick);
    Put16(p + 6, count);
    for (uint32_t i = 0; i < count; ++i) Put64(p + kHashRingHeader + size_t(i) * 8, hashes[i]);
    return need;
}

// Checks the size against count; on success hashes points at count x u64 (read them with Get64).
inline bool ParseHashRing(const uint8_t* p, size_t n, uint16_t& epoch, uint32_t& firstTick, uint32_t& count, const uint8_t*& hashes)
{
    if (n < kHashRingHeader) return false;
    epoch = uint16_t(Get16(p + 0));
    firstTick = Get32(p + 2);
    count = Get16(p + 6);
    if (count > kHashRingLen || n != kHashRingHeader + size_t(count) * 8) return false;
    hashes = p + kHashRingHeader;
    return true;
}

} // namespace Coop::LockProto
