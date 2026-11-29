#pragma once
// coop_proto_net.h - the co-op wire protocol, transport part (work package WP-02; frozen after it).
//
// Owner: coop_net.*. The lockstep, session and command messages live in coop_proto_lockstep.h and
// coop_proto_cmd.h; on the wire they are "application" messages with a type >= kFirstAppType and the
// transport treats their payload as opaque bytes (it only applies the rules registered with
// Coop::Net::SetTypeRules).
//
// This header is pure C++: no Windows headers, no allocation, no global state. The test programs in
// tools\cooptest\ include it directly.
//
// Byte order: little-endian everywhere.
//
//   frame      = u16 len, u8 type, payload[len - 1]          1 <= len <= kMaxFrameLen
//
// Before authentication both sides read blocks of a fixed size and nothing else (no length field is
// looked at, no buffer is sized from the wire):
//
//   CHALLENGE  host -> client, kChallengeWire bytes
//       +0  u16 len (= 41), u8 type (= T_CHALLENGE)
//       +3  u8  magic[4] = "SHCO"
//       +7  u16 version
//       +9  u16 flags (0)
//       +11 u8  salt[16]        per session; input of the key derivation
//       +27 u8  hostNonce[16]   per connection
//
//   AUTH       client -> host, kAuthWire bytes
//       +0  u16 len (= 73), u8 type (= T_AUTH)
//       +3  u8  magic[4]
//       +7  u16 version
//       +9  u8  flags           bit 0 = returning player (slot and token given)
//       +10 u8  slot            player number claimed by a returning player, else 0xFF
//       +11 u8  clientNonce[16]
//       +27 u8  token[16]       return token XOR mask (never in the clear); zeros for a new player
//       +43 u8  mac[32]         HMAC-SHA-256(K, kLabelAuth || hostNonce || bytes +0..+42)
//
//   AUTH_OK    host -> client, kAuthOkWire bytes; also carries a refusal (result != 0)
//       +0  u16 len (= 57), u8 type (= T_AUTH_OK)
//       +3  u8  result          0 = accepted, else a Reason
//       +4  u8  slot            player number of this connection (1..3; the host is 0)
//       +5  u8  maxPlayers
//       +6  u8  flags           bit 0 = returned to the old place
//       +7  u32 sessionId
//       +11 u8  token[16]       return token XOR mask
//       +27 u8  mac[32]         HMAC-SHA-256(K, kLabelOk || hostNonce || clientNonce || bytes +0..+26)
//
//   K     = PBKDF2-HMAC-SHA-256(kLabelKey || password, kLabelSalt || salt, kPbkdf2Iterations, 32 bytes)
//   mask  = first 16 bytes of HMAC-SHA-256(K, kLabelTokC or kLabelTokS || hostNonce || clientNonce)
//
// The host checks the AUTH mac over the raw 43 bytes first; only a block with a correct mac is
// interpreted. A wrong mac closes the connection without an answer.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Coop::NetProto {

// ---- constants -----------------------------------------------------------------------------------

inline constexpr uint8_t  kMagic[4] = { 'S', 'H', 'C', 'O' };
inline constexpr uint16_t kVersion = 1;
inline constexpr uint16_t kDefaultPort = 28100;

inline constexpr int      kMaxPlayers = 4;            // the host is player 0, clients are 1..3
inline constexpr size_t   kMinPasswordLen = 8;        // outside the loopback
inline constexpr uint32_t kPbkdf2Iterations = 100000;

inline constexpr size_t   kFrameHeader = 3;           // u16 len, u8 type
inline constexpr size_t   kMaxFrameLen = 32768;       // largest value of the length field (type + payload)
inline constexpr size_t   kMaxPayload = kMaxFrameLen - 1;
inline constexpr size_t   kMaxWire = 2 + kMaxFrameLen;

inline constexpr size_t   kMaxFileSize = 8u * 1024u * 1024u;
inline constexpr size_t   kFileDataHeader = 4;        // u32 offset
inline constexpr size_t   kMaxFileChunk = 32u * 1024u - 16u;   // file bytes in one FILE_DATA (frame <= 32 KB)

inline constexpr uint8_t  kFirstAppType = 0x20;       // 0x00..0x1F belong to the transport

inline constexpr char kLabelKey[]  = "SherwoodCoop/1/pw:";
inline constexpr char kLabelSalt[] = "SherwoodCoop/1/salt:";
inline constexpr char kLabelAuth[] = "SHCO/1/auth";
inline constexpr char kLabelOk[]   = "SHCO/1/ok";
inline constexpr char kLabelTokC[] = "SHCO/1/tok-c";
inline constexpr char kLabelTokS[] = "SHCO/1/tok-s";

// Message types of the transport.
enum : uint8_t {
    T_CHALLENGE  = 0x01,   // host -> client, fixed block (see above)
    T_AUTH       = 0x02,   // client -> host, fixed block
    T_AUTH_OK    = 0x03,   // host -> client, fixed block
    T_PING       = 0x04,   // both: u32 seq, u32 sender clock [ms]
    T_PONG       = 0x05,   // both: the PING payload echoed
    T_BYE        = 0x06,   // both: u8 reason, u8 detail; the sender closes afterwards
    T_FILE_BEGIN = 0x07,   // u8 kind, u8 zero[3], u32 tag0, u32 tag1, u32 size, u32 crc32
    T_FILE_DATA  = 0x08,   // u32 offset, 1..kMaxFileChunk bytes; offsets strictly sequential
    T_FILE_END   = 0x09,   // u32 size, u32 crc32
    T_FILE_ABORT = 0x0A,   // sender gave the transfer up; empty payload
};

inline constexpr size_t kChallengeSize = 40;
inline constexpr size_t kAuthSize = 72;
inline constexpr size_t kAuthOkSize = 56;
inline constexpr size_t kChallengeWire = kFrameHeader + kChallengeSize;   // 43
inline constexpr size_t kAuthWire = kFrameHeader + kAuthSize;             // 75
inline constexpr size_t kAuthOkWire = kFrameHeader + kAuthOkSize;         // 59
inline constexpr size_t kAuthMacOffset = kAuthWire - 32;                  // 43
inline constexpr size_t kAuthOkMacOffset = kAuthOkWire - 32;              // 27
inline constexpr size_t kPingSize = 8;
inline constexpr size_t kByeSize = 2;
inline constexpr size_t kFileBeginSize = 20;
inline constexpr size_t kFileEndSize = 8;

inline constexpr uint8_t kAuthFlagReturn = 0x01;
inline constexpr uint8_t kNoSlot = 0xFF;

// Why a connection ended or was refused. Values below 32 travel in BYE (reason) and AUTH_OK (result);
// the rest exist only locally.
enum class Reason : uint8_t {
    None = 0,
    Leaving = 1,          // the other side closed the session on purpose
    Kicked = 2,           // the host removed the player
    Protocol = 3,         // protocol error; detail = ProtoErr
    Version = 4,          // protocol version differs
    Full = 5,             // no free place
    Closed = 6,           // joining is closed; only returning players are admitted
    BadToken = 7,         // place / return token not accepted
    Format = 8,           // AUTH fields wrong although the mac was right
    Replaced = 9,         // a newer connection with the same token took this place
    Overflow = 10,        // queue limits exceeded
    // local only
    Timeout = 32,         // nothing received for the heartbeat timeout / handshake deadline
    Reset = 33,           // connection closed or reset by the network / the peer's system
    SocketError = 34,     // detail = low byte of the Winsock error
    ConnectFailed = 35,   // could not connect
    AuthFailed = 36,      // the host closed the connection during the handshake (wrong password, ban, busy)
    HostAuthFailed = 37,  // the host did not prove that it knows the password
    NotCoop = 38,         // the other side does not speak this protocol
    NotLoopback = 39,     // loopback-only mode and the address is not a loopback one
    PasswordRequired = 40,
    ReturnWindowOver = 41,
    Resolve = 42,         // name resolution failed
    BadAttempts = 43,     // listener closed: too many failed attempts
    SessionFull = 44,     // listener closed: all places taken
    HostClosed = 45,      // listener closed on the host's command
    ListenFailed = 46,    // listener could not be (re)opened
    Shutdown = 47,        // local Shutdown()
    Internal = 48,        // out of memory, system failure
};

// Detail of Reason::Protocol.
enum class ProtoErr : uint8_t {
    None = 0,
    BadLength = 1,        // length field 0 or above kMaxFrameLen
    UnknownType = 2,      // type neither a transport message nor registered
    BadSize = 3,          // payload size outside the limits of the type
    BadState = 4,         // message not allowed in this state (handshake message after the handshake...)
    Direction = 5,        // type not accepted from this side
    FileKind = 6,         // file kind not registered or not accepted from this side
    FileSize = 7,         // declared size outside the limits of the kind
    FileOrder = 8,        // FILE_* out of order, wrong offset, more data than declared
    FileCrc = 9,
    FileMagic = 10,       // content does not start with the bytes required for the kind
    FrameOld = 11,        // frame number below the window
    FrameFar = 12,        // frame number above the window
    FrameEpoch = 13,      // epoch from the future
    WindowClosed = 14,    // windowed message while no window is set
};

// ---- little-endian helpers ------------------------------------------------------------------------

inline void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void Put32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24); }
inline uint32_t Get16(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8); }
inline uint32_t Get32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

// Writes the 3-byte frame header for a payload of payloadLen bytes (payloadLen <= kMaxPayload).
inline void PutHeader(uint8_t* p, uint8_t type, size_t payloadLen) { Put16(p, uint32_t(payloadLen + 1)); p[2] = type; }

// ---- sizes of the transport's own messages --------------------------------------------------------

// Payload limits of a transport message. Returns false when the type is not a transport message.
constexpr bool TransportSize(uint8_t type, uint32_t& lo, uint32_t& hi)
{
    switch (type) {
    case T_CHALLENGE:  lo = hi = uint32_t(kChallengeSize); return true;
    case T_AUTH:       lo = hi = uint32_t(kAuthSize); return true;
    case T_AUTH_OK:    lo = hi = uint32_t(kAuthOkSize); return true;
    case T_PING:
    case T_PONG:       lo = hi = uint32_t(kPingSize); return true;
    case T_BYE:        lo = hi = uint32_t(kByeSize); return true;
    case T_FILE_BEGIN: lo = hi = uint32_t(kFileBeginSize); return true;
    case T_FILE_DATA:  lo = uint32_t(kFileDataHeader + 1); hi = uint32_t(kFileDataHeader + kMaxFileChunk); return true;
    case T_FILE_END:   lo = hi = uint32_t(kFileEndSize); return true;
    case T_FILE_ABORT: lo = hi = 0; return true;
    default:           lo = hi = 0; return false;
    }
}

// ---- frame-number window ---------------------------------------------------------------------------

// A "windowed" application message starts with: u16 epoch, u32 frame.
inline constexpr size_t kWindowedHeader = 6;

enum class WindowVerdict : uint8_t {
    Ok,
    Stale,     // older epoch: in flight across a SYNC - dropped silently
    Future,    // newer epoch: never legitimate
    TooOld,    // same epoch, frame < first
    TooFar,    // same epoch, frame > first + span
    Closed,    // no window set
};

constexpr WindowVerdict CheckFrameWindow(bool windowSet, uint16_t curEpoch, uint32_t first, uint32_t span,
                                         uint16_t epoch, uint32_t frame)
{
    if (!windowSet) return WindowVerdict::Closed;
    const int16_t d = int16_t(uint16_t(epoch - curEpoch));    // serial-number arithmetic
    if (d < 0) return WindowVerdict::Stale;
    if (d > 0) return WindowVerdict::Future;
    if (frame < first) return WindowVerdict::TooOld;
    if (uint64_t(frame) > uint64_t(first) + span) return WindowVerdict::TooFar;
    return WindowVerdict::Ok;
}

// ---- CRC-32 (IEEE 802.3, reflected, polynomial 0xEDB88320) -----------------------------------------

namespace detail {
constexpr std::array<uint32_t, 256> MakeCrcTable()
{
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        t[i] = c;
    }
    return t;
}
inline constexpr std::array<uint32_t, 256> kCrcTable = MakeCrcTable();
} // namespace detail

// Incremental: start with crc = 0, feed the pieces in order.
inline uint32_t Crc32(uint32_t crc, const uint8_t* p, size_t n)
{
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = detail::kCrcTable[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

// ---- stream decoder --------------------------------------------------------------------------------

struct FrameView {
    uint8_t  type = 0;
    uint8_t* payload = nullptr;   // inside the decoder; valid until the next Consume()
    uint32_t len = 0;             // payload bytes
    uint8_t* wire = nullptr;      // the whole frame with its header (len + kFrameHeader bytes)
};

// Cuts a byte stream into frames. One fixed buffer of the largest frame; nothing is allocated and
// nothing is sized from the wire. The length field is checked as soon as its two bytes are in.
class Decoder {
public:
    enum class Step : uint8_t {
        NeedMore,   // input used up, no complete frame yet
        Header,     // returned once per frame when its header is complete: out.type / out.len are set,
                    // the payload is not there yet. The caller may Reject() it.
        Frame,      // a complete frame is in out
        Error,      // bad length field or rejected by the caller; the stream cannot be continued
    };

    void Reset() { have_ = 0; announced_ = false; error_ = false; }
    void Reject() { error_ = true; }
    bool Failed() const { return error_; }

    // Takes bytes from [p, p + n) and advances p / n. Call again after Header and Frame (also when
    // n == 0) until NeedMore or Error.
    Step Consume(const uint8_t*& p, size_t& n, FrameView& out)
    {
        if (error_) return Step::Error;
        if (have_ < 2) {
            Take(p, n, 2);
            if (have_ < 2) return Step::NeedMore;
        }
        const uint32_t flen = Get16(buf_);
        if (flen == 0 || flen > kMaxFrameLen) { error_ = true; return Step::Error; }
        if (have_ < kFrameHeader) {
            Take(p, n, kFrameHeader);
            if (have_ < kFrameHeader) return Step::NeedMore;
        }
        out.type = buf_[2];
        out.len = flen - 1;
        out.payload = buf_ + kFrameHeader;
        out.wire = buf_;
        if (!announced_) { announced_ = true; return Step::Header; }
        const size_t total = 2 + size_t(flen);
        Take(p, n, total);
        if (have_ < total) return Step::NeedMore;
        have_ = 0;
        announced_ = false;
        return Step::Frame;
    }

private:
    void Take(const uint8_t*& p, size_t& n, size_t upTo)
    {
        size_t take = upTo - have_;
        if (take > n) take = n;
        if (take) {
            std::memcpy(buf_ + have_, p, take);
            have_ += take; p += take; n -= take;
        }
    }

    uint8_t buf_[kMaxWire];
    size_t  have_ = 0;
    bool    announced_ = false;
    bool    error_ = false;
};

} // namespace Coop::NetProto
