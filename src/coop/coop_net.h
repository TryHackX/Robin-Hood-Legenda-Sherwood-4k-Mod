#pragma once
// coop_net.h - the co-op transport (work package WP-02): TCP with its own framing, authentication of
// the session password, limits against strangers, heartbeat, file transfer, up to four players as a
// star through the host.
//
// Threads. Host() / Join() start one network thread per Net object. It owns every socket. The game
// thread talks to it only through queues: Send() / SendFile() append to an outgoing queue and wake the
// thread, Poll() takes one item from the incoming queue. No call of this class touches a socket, so
// the game thread never waits for the network (the one exception: Host() binds the listening socket,
// which does not block). All methods are for ONE thread - the game thread - except where noted.
//
// Nothing here throws. Winsock and BCrypt are used only inside coop_net.cpp and only from Host() /
// Join() on - there are no static objects, so ws2_32.dll and bcrypt.dll can be delay-loaded.
//
// Do not call Shutdown() (or destroy a running Net) from DllMain: it waits for the thread.

#if SHERWOODFIX_COOP

#include "coop_proto_net.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Coop {

using NetReason = NetProto::Reason;
using NetProtoErr = NetProto::ProtoErr;

inline constexpr int kNetAll = -1;          // Send / SendFile: every connected player

enum class NetResult : uint8_t {
    Ok,
    InvalidArg,          // type / kind not registered for this direction, size outside its rule, bad slot
    BadState,            // not running / already running
    NotConnected,        // the addressed player has no connection (or its return was not polled yet)
    QueueFull,           // the outgoing queue of a target is at its limit; nothing was queued
    TooLarge,
    Busy,                // too many files waiting for that player
    PasswordRequired,    // a non-loopback address needs a password of kMinPasswordLen characters
    BindRefused,         // loopback-only mode and the address is not a loopback one / address not numeric
    Elevated,            // the process runs with administrator rights and allowElevated is off
    SystemError,         // socket / bind / listen / thread creation failed
    NoMemory,
};

// ---- rules for application messages ----------------------------------------------------------------

enum : uint8_t {
    kNetFromClient = 0x01,   // a client may send it; the host accepts it
    kNetFromHost   = 0x02,   // the host may send it; clients accept it
    kNetWindowed   = 0x04,   // payload starts with u16 epoch, u32 frame - checked against the frame window
    kNetStamp      = 0x08,   // host: payload[stampOffset] := player number of the sending connection
    kNetRelay      = 0x10,   // host: forwarded to every other client by the network thread
};

struct NetTypeRule {
    uint8_t  type = 0;          // >= NetProto::kFirstAppType
    uint8_t  flags = 0;
    uint16_t minLen = 0;        // payload bytes
    uint16_t maxLen = 0;        // <= NetProto::kMaxPayload
    uint8_t  stampOffset = 0;   // kNetStamp: < minLen
};

enum : uint8_t {
    kNetFileFromHost   = 0x01,
    kNetFileFromClient = 0x02,
};

struct NetFileRule {
    uint8_t  kind = 0;          // the only "name" a file has on the wire
    uint8_t  flags = 0;
    uint32_t minSize = 1;
    uint32_t maxSize = 0;       // <= NetProto::kMaxFileSize
    uint8_t  magicLen = 0;      // 0..8: the content must start with these bytes
    uint8_t  magic[8] = {};
};

// ---- limits (defaults: docs\COOP_PLAN.md 3.7, 5.9) --------------------------------------------------

// A "failed attempt" from one address: a complete AUTH block with a wrong mac, no complete block within
// authTimeoutMs, or a close before the block was complete. Towards maxBadTotal only the wrong macs
// count (guesses of the password) - otherwise any port scanner on the internet could close the session.
struct NetLimits {
    uint32_t maxPreAuth = 4;              // unauthenticated connections at once
    uint32_t authTimeoutMs = 5000;        // time to authenticate; also the client's handshake deadline
    uint32_t maxBadPerAddress = 3;        // failed attempts from one address ...
    uint32_t banMs = 600000;              // ... and how long the address is ignored afterwards
    uint32_t maxBadTotal = 10;            // wrong passwords in total -> the listener closes
    uint32_t pingIntervalMs = 1000;
    uint32_t recvTimeoutMs = 5000;        // silence that ends a connection (half-open detection)
    uint32_t connectTimeoutMs = 5000;
    uint32_t reconnectWindowMs = 120000;  // how long a lost player's place waits for the return
    uint32_t reconnectIntervalMs = 2000;  // client: pause between return attempts
    uint32_t maxSendQueueBytes = 4u << 20;
    uint32_t maxSendQueueMsgs = 8192;
    uint32_t maxRecvQueueBytes = 4u << 20;   // messages waiting for Poll(), per connection
    uint32_t maxRecvQueueMsgs = 8192;
    uint32_t maxQueuedFiles = 2;             // received files waiting for Poll(), per connection
};

struct NetConfig {
    // both roles
    const char* password = "";     // UTF-8; copied; never sent, never logged
    uint16_t    port = NetProto::kDefaultPort;   // host: 0 = any free port (tests)
    NetLimits   limits;
    bool        loopbackOnly = false;   // lab and tests: refuse every non-loopback address
    bool        allowElevated = false;  // [Coop] AllowElevated: diagnostics only
    // Log lines of the transport. Called from the network thread - must be thread-safe.
    void      (*log)(void* ctx, int level, const char* text) = nullptr;   // level: 0 info, 1 warning, 2 error
    void*       logCtx = nullptr;

    // host
    const char* bind = "";         // numeric address; "" or "*" = all addresses (IPv4 and IPv6)
    int         maxPlayers = 2;    // 2..4 including the host

    // client
    const char* address = "";      // host name or numeric address
    const char* localBind = "";    // optional local source address (tests)
    bool        autoReconnect = true;
    // WP-43: a saved return ticket (ReturnTicket() of an earlier process of this player): the first attempt asks for that
    // place with that token - the host restores it (PeerRestored) while it waits for the return. A refused ticket
    // (BadToken: the host restarted, the place is gone) is dropped and the join goes on at once as a new player.
    uint8_t     returnSlot = 0;    // 1..3; 0 = none
    uint8_t     returnToken[16] = {};
};

// ---- what Poll() returns ---------------------------------------------------------------------------

enum class NetEventKind : uint8_t {
    None,

    // both roles
    Message,          // slot = connection it came from (client: always 0, the host), type, data
    FileReceived,     // slot, type = file kind, a = tag0, b = tag1, c = crc32, data = the file
    FileSent,         // slot, type = file kind, a = tag0, b = tag1: every chunk and FILE_END are queued for
                      // that connection (they leave in order; delivery is not confirmed)
    Fatal,            // the network thread stopped (a = NetReason); only Shutdown() is left

    // host
    ListenerOpened,   // a = port, b = 1 when only returning players are admitted
    ListenerClosed,   // a = NetReason (SessionFull, HostClosed, BadAttempts, ListenFailed), b = Winsock error
    PeerJoined,       // slot, data = address text
    PeerLost,         // slot, a = NetReason, b = detail; the place waits reconnectWindowMs for the return
    PeerRestored,     // slot: the same player is back on a new connection (nothing was replayed)
    PeerLeft,         // slot, a = NetReason (Leaving, Kicked, ReturnWindowOver); the place is free

    // client
    Joined,           // slot = my player number, a = maxPlayers, b = sessionId
    JoinFailed,       // a = NetReason, b = detail (Version: host's version; ConnectFailed: Winsock error)
    LinkLost,         // a = NetReason, b = detail; return attempts follow (autoReconnect)
    LinkRestored,     // slot = my player number
    Left,             // a = NetReason: final, no more attempts
};

struct NetEvent {
    NetEventKind kind = NetEventKind::None;
    uint8_t  slot = 0;
    uint8_t  type = 0;
    uint32_t a = 0, b = 0, c = 0;
    uint32_t gen = 0;               // connection generation (diagnostics)
    std::vector<uint8_t> data;
};

// ---- counters ---------------------------------------------------------------------------------------

struct NetStats {
    uint32_t accepted = 0;          // TCP connections taken from the listener
    uint32_t refusedBanned = 0;     // closed at accept: address ignored
    uint32_t refusedPending = 0;    // closed at accept: too many unauthenticated connections
    uint32_t authOk = 0;
    uint32_t authBadMac = 0;        // complete AUTH block, wrong mac: closed without an answer, nothing parsed
    uint32_t authTimeout = 0;       // no complete AUTH block in time
    uint32_t authClosedEarly = 0;   // closed by the peer before a complete AUTH block
    uint32_t authRefused = 0;       // right mac, then refused: version, full, closed, token, format
    uint32_t badTotal = 0;          // wrong passwords counted towards maxBadTotal
    uint32_t bansStarted = 0;
    uint32_t protoErrors = 0;       // connections ended for a protocol error
    uint32_t staleFrames = 0;       // windowed messages of an older epoch, dropped silently
    uint32_t relayed = 0;           // frames forwarded to other clients
    uint32_t overflow = 0;          // connections ended for a queue limit
    uint64_t bytesIn = 0, bytesOut = 0;
    uint32_t keyDeriveMs = 0;       // duration of the last key derivation
};

struct NetPeerStats {
    uint8_t  state = 0;             // 0 = free / not connected, 1 = connected, 2 = lost, place kept
    uint32_t rttMs = 0, rttAvgMs = 0;
    uint32_t lastRecvAgeMs = 0;
    uint32_t sendQueueBytes = 0, sendQueueMsgs = 0;
    uint64_t bytesIn = 0, bytesOut = 0;
    uint32_t msgsIn = 0, msgsOut = 0;
    uint32_t fileRxBytes = 0, fileRxTotal = 0;
    uint32_t fileTxBytes = 0, fileTxTotal = 0;
    char     address[64] = {};
};

// ---- the transport ----------------------------------------------------------------------------------

class Net {
public:
    Net() noexcept;
    ~Net();
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    // Which application messages and files exist. Call before Host() / Join(); kept across Shutdown().
    // Everything not listed is a protocol error on receipt and InvalidArg on Send.
    NetResult SetTypeRules(const NetTypeRule* rules, size_t count) noexcept;
    NetResult SetFileRules(const NetFileRule* rules, size_t count) noexcept;

    // Host: binds and listens at once (result tells), then ListenerOpened arrives through Poll().
    // The listener closes by itself when every place is taken and reopens for reconnectWindowMs when
    // a player is lost - then only for that player (password + return token).
    NetResult Host(const NetConfig& cfg) noexcept;
    // Client: returns at once; Joined or JoinFailed arrives through Poll().
    NetResult Join(const NetConfig& cfg) noexcept;
    // Sends what is queued (without the simulated lag), says BYE, waits up to flushMs for the queues to
    // drain, stops the thread. Files not yet sent are dropped. Events not polled before are lost. The
    // object can be started again afterwards. Never from DllMain.
    void      Shutdown(uint32_t flushMs = 200) noexcept;

    bool      Running() const noexcept;
    bool      IsHost() const noexcept;
    uint16_t  ListenPort() const noexcept;     // host: the bound port (useful with port 0)
    bool      Listening() const noexcept;      // host: is the listening socket open now
    // WP-43, client: the place and the return token of the last AUTH_OK (false before the first one) - kept by the caller
    // across a restart of its process and handed back in NetConfig::returnSlot / returnToken
    bool      ReturnTicket(uint8_t& slot, uint8_t token[16]) const noexcept;

    // One event or message per call, in the order of arrival; false = nothing waiting.
    bool      Poll(NetEvent& ev) noexcept;

    // slot: host - 1..3 or kNetAll; client - ignored (always the host).
    NetResult Send(int slot, uint8_t type, const void* data, size_t len) noexcept;
    // The data is copied. Chunks travel between ordinary messages, so a message sent after SendFile
    // may arrive before FileReceived.
    NetResult SendFile(int slot, uint8_t kind, uint32_t tag0, uint32_t tag1, const void* data, size_t len) noexcept;

    // Frame-number window for kNetWindowed messages: frames first..first+span of the given epoch are
    // accepted, older epochs are dropped silently, everything else ends the connection.
    // Set it BEFORE sending the message that lets the peers use the new range.
    void      SetFrameWindow(uint16_t epoch, uint32_t first, uint16_t span) noexcept;
    void      ClearFrameWindow() noexcept;

    // Host.
    NetResult SetAccepting(bool open) noexcept;        // new players: on / off (returning players are not affected)
    NetResult DropPeer(int slot, uint8_t detail = 0) noexcept;   // BYE(Kicked) or frees a waiting place
    NetResult ResetAttemptLimits() noexcept;           // after ListenerClosed(BadAttempts): count from zero again

    void      GetStats(NetStats& out) const noexcept;
    bool      GetPeerStats(int slot, NetPeerStats& out) const noexcept;   // client: slot ignored (the host link)

    // Testing ("co lag", "co freeze" and the programs in tools\cooptest\net).
    void      SetSimLag(uint32_t meanMs, uint32_t jitterMs) noexcept;   // delays everything this side sends, order kept
    void      DebugKillLink(int slot) noexcept;        // resets the connection as a broken network would
    void      DebugStall(uint32_t ms) noexcept;        // the network thread plays dead (sockets stay open)
    // Puts raw bytes into the authenticated stream, in order with Send() ("co corrupt", the fuzz test).
    // No framing, no rules - the receiver is expected to drop the connection.
    NetResult DebugSendRaw(int slot, const void* data, size_t len) noexcept;

    // Helpers.
    static bool ProcessElevated() noexcept;
    static bool IsLoopbackAddress(const char* numericAddress) noexcept;
    // Writes a received file under a name chosen by the caller: <path>.part, then an atomic rename.
    static bool SaveBuffer(const wchar_t* path, const void* data, size_t size) noexcept;
    static const char* ResultText(NetResult r) noexcept;
    static const char* ReasonText(NetReason r) noexcept;
    static const char* ProtoErrText(NetProtoErr e) noexcept;

private:
    struct Impl;
    Impl* m_;
};

} // namespace Coop

#endif // SHERWOODFIX_COOP
