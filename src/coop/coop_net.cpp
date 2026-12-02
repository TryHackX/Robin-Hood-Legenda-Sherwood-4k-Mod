// coop_net.cpp - the co-op transport (WP-02). Interface and threading model: coop_net.h; wire format:
// coop_proto_net.h; design notes and test results: docs\coop\WP-02.md.
//
// The only file of the mod that uses Winsock and BCrypt.

#if SHERWOODFIX_COOP

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <process.h>

#include "coop_net.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace Coop {

using namespace NetProto;

namespace {

constexpr int64_t kCloseLingerUs = 500 * 1000;   // how long a closing connection may take to flush its BYE
constexpr size_t  kTxCoalesce = 64 * 1024;       // frames due at the same time go out in one send()
constexpr int     kRecvChunk = 64 * 1024;
constexpr size_t  kRecvBudget = 512 * 1024;      // per connection per pass, so one peer cannot starve the rest
constexpr size_t  kFileLookahead = 8;            // file chunks queued ahead of the socket
constexpr int32_t kMaxFileJobs = 4;              // files waiting per connection
constexpr size_t  kMaxConns = 16;
constexpr size_t  kBanSlots = 32;
constexpr size_t  kMaxFileRules = 8;
constexpr int     kAcceptBurst = 16;

// ---- crypto (BCrypt) --------------------------------------------------------------------------------

struct Span { const void* p; size_t n; };

class Crypto {
public:
    Crypto() = default;
    ~Crypto() { if (alg_) BCryptCloseAlgorithmProvider(alg_, 0); }
    Crypto(const Crypto&) = delete;
    Crypto& operator=(const Crypto&) = delete;

    bool Open()
    {
        if (alg_) return true;
        return BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr,
                                                          BCRYPT_ALG_HANDLE_HMAC_FLAG));
    }

    bool Hmac(const uint8_t* key, size_t keyLen, const Span* parts, size_t count, uint8_t out[32]) const
    {
        BCRYPT_HASH_HANDLE h = nullptr;
        if (!alg_ || !BCRYPT_SUCCESS(BCryptCreateHash(alg_, &h, nullptr, 0, const_cast<PUCHAR>(key), ULONG(keyLen), 0)))
            return false;
        bool ok = true;
        for (size_t i = 0; i < count && ok; ++i)
            if (parts[i].n)
                ok = BCRYPT_SUCCESS(BCryptHashData(h, static_cast<PUCHAR>(const_cast<void*>(parts[i].p)), ULONG(parts[i].n), 0));
        if (ok) ok = BCRYPT_SUCCESS(BCryptFinishHash(h, out, 32, 0));
        BCryptDestroyHash(h);
        return ok;
    }

    // K = PBKDF2-HMAC-SHA-256(label || password, label || salt, kPbkdf2Iterations)
    bool DeriveKey(const std::string& password, const uint8_t salt[16], uint8_t out[32]) const
    {
        if (!alg_) return false;
        std::string pw(kLabelKey);
        pw += password;
        uint8_t s[sizeof(kLabelSalt) - 1 + 16];
        std::memcpy(s, kLabelSalt, sizeof(kLabelSalt) - 1);
        std::memcpy(s + sizeof(kLabelSalt) - 1, salt, 16);
        const bool ok = BCRYPT_SUCCESS(BCryptDeriveKeyPBKDF2(alg_, reinterpret_cast<PUCHAR>(pw.data()), ULONG(pw.size()),
                                                             s, ULONG(sizeof s), kPbkdf2Iterations, out, 32, 0));
        SecureZeroMemory(pw.data(), pw.size());
        return ok;
    }

    static bool Random(void* p, size_t n)
    {
        return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, static_cast<PUCHAR>(p), ULONG(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    }

private:
    BCRYPT_ALG_HANDLE alg_ = nullptr;
};

bool ConstTimeEq(const uint8_t* a, const uint8_t* b, size_t n)
{
    uint8_t d = 0;
    for (size_t i = 0; i < n; ++i) d |= uint8_t(a[i] ^ b[i]);
    return d == 0;
}

bool AuthMac(const Crypto& cr, const uint8_t key[32], const uint8_t hostNonce[16], const uint8_t* wire, uint8_t out[32])
{
    const Span parts[] = { { kLabelAuth, sizeof(kLabelAuth) - 1 }, { hostNonce, 16 }, { wire, kAuthMacOffset } };
    return cr.Hmac(key, 32, parts, 3, out);
}

bool OkMac(const Crypto& cr, const uint8_t key[32], const uint8_t hostNonce[16], const uint8_t clientNonce[16],
           const uint8_t* wire, uint8_t out[32])
{
    const Span parts[] = { { kLabelOk, sizeof(kLabelOk) - 1 }, { hostNonce, 16 }, { clientNonce, 16 }, { wire, kAuthOkMacOffset } };
    return cr.Hmac(key, 32, parts, 4, out);
}

bool TokenMask(const Crypto& cr, const uint8_t key[32], const char* label, size_t labelLen,
               const uint8_t hostNonce[16], const uint8_t clientNonce[16], uint8_t out[16])
{
    uint8_t full[32];
    const Span parts[] = { { label, labelLen }, { hostNonce, 16 }, { clientNonce, 16 } };
    if (!cr.Hmac(key, 32, parts, 3, full)) return false;
    std::memcpy(out, full, 16);
    SecureZeroMemory(full, sizeof full);
    return true;
}

// ---- addresses --------------------------------------------------------------------------------------

struct AddrKey {
    uint8_t fam = 0;        // 4 or 6
    uint8_t b[8] = {};      // IPv4: the address; IPv6: its /64 prefix (one customer = one key)
    bool operator==(const AddrKey& o) const { return fam == o.fam && std::memcmp(b, o.b, sizeof b) == 0; }
};

void DescribeAddr(const sockaddr* sa, int saLen, AddrKey& key, bool& loopback, char* text, size_t textSize)
{
    key = AddrKey{};
    loopback = false;
    if (text && textSize) text[0] = 0;
    if (!sa) return;
    if (sa->sa_family == AF_INET) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&reinterpret_cast<const sockaddr_in*>(sa)->sin_addr);
        key.fam = 4;
        std::memcpy(key.b, p, 4);
        loopback = p[0] == 127;
    } else if (sa->sa_family == AF_INET6) {
        const uint8_t* p = reinterpret_cast<const sockaddr_in6*>(sa)->sin6_addr.s6_addr;
        static const uint8_t mapped[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF };
        if (std::memcmp(p, mapped, 12) == 0) {
            key.fam = 4;
            std::memcpy(key.b, p + 12, 4);
            loopback = p[12] == 127;
        } else {
            key.fam = 6;
            std::memcpy(key.b, p, 8);
            bool zero = true;
            for (int i = 0; i < 15; ++i) zero = zero && p[i] == 0;
            loopback = zero && p[15] == 1;
        }
    }
    if (text && textSize) {
        if (getnameinfo(sa, saLen, text, DWORD(textSize), nullptr, 0, NI_NUMERICHOST) != 0) text[0] = 0;
        text[textSize - 1] = 0;
    }
}

void HardClose(SOCKET s)
{
    if (s == INVALID_SOCKET) return;
    linger l{ 1, 0 };
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&l), sizeof l);
    closesocket(s);
}

void SetNoDelay(SOCKET s)
{
    BOOL on = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof on);
}

// ---- per-connection state ---------------------------------------------------------------------------

struct Frame {
    std::vector<uint8_t> bytes;   // a complete wire frame
    int64_t due = 0;              // not before this time (simulated lag)
};

struct FileJob {
    std::shared_ptr<const std::vector<uint8_t>> data;
    uint8_t  kind = 0;
    uint32_t tag0 = 0, tag1 = 0, crc = 0;
    size_t   off = 0;
    uint8_t  phase = 0;           // 0 = BEGIN to send, 1 = data, 2 = END to send
};

struct FileRx {
    bool     active = false;
    uint8_t  kind = 0;
    uint32_t tag0 = 0, tag1 = 0, size = 0, crc = 0, got = 0, run = 0;
    const NetFileRule* rule = nullptr;
    bool     magicChecked = false;
    std::vector<uint8_t> buf;
};

enum class St : uint8_t {
    PreAuth,         // host: CHALLENGE sent, waiting for the AUTH block
    Connecting,      // client: connect() in progress
    WaitChallenge,   // client
    WaitAuthOk,      // client
    Active,          // authenticated; frames flow
    Closing,         // flushing a refusal / BYE, then closing
};

struct Conn {
    SOCKET   s = INVALID_SOCKET;
    St       st = St::PreAuth;
    int      slot = 0;            // host: the player's number; client: 0 (the peer is the host)
    uint32_t gen = 0;
    AddrKey  key;
    char     addr[64] = {};
    int64_t  tLastRecv = 0, tNextPing = 0, tDeadline = 0;
    bool     dead = false, hard = false, shut = false;

    // handshake: one fixed block
    uint8_t  pre[kAuthWire] = {};
    size_t   preHave = 0, preNeed = 0;
    uint8_t  hostNonce[16] = {}, clientNonce[16] = {};

    // authenticated
    std::unique_ptr<Decoder> dec;
    std::deque<Frame> q;
    std::vector<uint8_t> tx;
    size_t   txPos = 0;
    int64_t  lastDue = 0;
    std::deque<FileJob> ftx;
    FileRx   frx;
    uint32_t fileTxDone = 0, fileTxTotal = 0;
    uint32_t pingSeq = 0;
    int64_t  pingSent[8] = {};
    uint32_t rttLast = 0, rttAvg = 0;      // microseconds
    uint64_t bytesIn = 0, bytesOut = 0;
    uint32_t msgsIn = 0, msgsOut = 0;
};

enum class SlotSt : uint8_t { Free, Active, Reserved };

struct Slot {
    SlotSt  st = SlotSt::Free;
    Conn*   conn = nullptr;
    uint8_t token[16] = {};
    int64_t until = 0;           // Reserved: the place is kept until then
    char    addr[64] = {};
};

struct Ban {
    bool     used = false;
    AddrKey  key;
    uint32_t bad = 0;
    int64_t  last = 0, until = 0;
};

struct OutItem {
    bool     isFile = false;
    uint8_t  mask = 0;                       // targets (bit = connection index), already counted in outBytes
    uint32_t gens[kMaxPlayers] = {};
    int64_t  t = 0;
    std::vector<uint8_t> bytes;              // frame
    std::shared_ptr<const std::vector<uint8_t>> file;
    uint8_t  kind = 0;
    uint32_t tag0 = 0, tag1 = 0, crc = 0;
};

struct Cmd {
    enum T : uint8_t { Accepting, DropPeer, KillLink, Poison, ResetLimits } t = Accepting;
    int      slot = 0;
    uint32_t gen = 0;
    uint8_t  arg = 0;
};

enum class CPhase : uint8_t { Resolve, Connecting, Handshake, Active, RetryWait, Done };

enum : int { LifeIdle = 0, LifeRunning = 1, LifeThreadDone = 2, LifeOrphaned = 3 };

uint8_t WireReason(Reason r)
{
    if (uint8_t(r) != 0 && uint8_t(r) < 32) return uint8_t(r);
    return uint8_t(Reason::Leaving);
}

} // namespace

// =====================================================================================================

struct Net::Impl {
    // ---- fixed while the thread runs ----
    NetLimits lim;
    bool host = false;
    bool loopbackOnly = false;
    bool autoReconnect = true;
    int  maxPlayers = 2;
    uint16_t cfgPort = 0;
    std::string password, address, localBind;
    void (*logFn)(void*, int, const char*) = nullptr;
    void* logCtx = nullptr;
    NetTypeRule rules[256] = {};
    NetFileRule fileRules[kMaxFileRules] = {};
    size_t nFileRules = 0;
    int64_t qpf = 1;

    HANDLE hThread = nullptr, hWake = nullptr, hTimer = nullptr;
    WSAEVENT hSock = nullptr;
    bool wsaUp = false;
    std::atomic<int> life{ LifeIdle };
    std::atomic<bool> running{ false }, stop{ false };
    std::atomic<uint32_t> flushMs{ 200 };

    // ---- shared, under mx ----
    std::mutex mx;
    std::deque<NetEvent> inq;
    std::vector<OutItem> outq;
    std::vector<Cmd> cmdq;

    // ---- shared, under statMx ----
    mutable std::mutex statMx;
    bool    pubTicket = false;              // WP-43: the client's return ticket (ReturnTicket), under statMx
    uint8_t pubTicketSlot = 0;
    uint8_t pubTicketToken[16] = {};
    NetStats pubStats;
    NetPeerStats pubPeer[kMaxPlayers];
    int64_t pubLastRecv[kMaxPlayers] = {};

    // ---- shared, atomic ----
    std::atomic<uint64_t> window{ 0 };
    std::atomic<bool> windowSet{ false };
    std::atomic<uint64_t> simLag{ 0 };
    std::atomic<int64_t> stallUntil{ 0 };
    std::atomic<int32_t> outBytes[kMaxPlayers], outCount[kMaxPlayers], fileJobs[kMaxPlayers];
    std::atomic<int32_t> inBytes[kMaxPlayers], inCount[kMaxPlayers], inFiles[kMaxPlayers];
    std::atomic<uint32_t> slotGen[kMaxPlayers];
    std::atomic<uint32_t> staleAtPoll{ 0 };
    std::atomic<uint16_t> listenPort{ 0 };
    std::atomic<bool> listening{ false };

    // ---- game thread only ----
    uint32_t ackGen[kMaxPlayers] = {};
    uint32_t poisonGen[kMaxPlayers] = {};

    // ---- network thread only ----
    int64_t now = 0;
    bool moreWork = false, statsDirty = true, shutdownBegun = false;
    int64_t shutdownDeadline = 0, tLastPublish = 0;
    Crypto crypto;
    uint8_t key[32] = {};
    bool keyReady = false;
    uint64_t rng = 0x9E3779B97F4A7C15ull;
    uint32_t nextGen = 1;
    NetStats st;
    std::vector<std::unique_ptr<Conn>> conns;
    std::vector<NetEvent> evBatch;
    std::vector<OutItem> outLocal;
    std::vector<Cmd> cmdLocal;
    std::unique_ptr<uint8_t[]> rbuf;

    // host
    SOCKET listener = INVALID_SOCKET;
    sockaddr_storage bindSa = {};
    int bindLen = 0;
    bool bindDual = false;
    uint16_t boundPort = 0;
    bool accepting = true, lockedOut = false, listenerAnnounced = false, listenFailReported = false;
    int64_t listenRetryAt = 0;
    uint32_t badTotal = 0;
    uint8_t salt[16] = {};
    uint32_t sessionId = 0;
    Slot slots[kMaxPlayers];
    Ban bans[kBanSlots];

    // client
    CPhase cphase = CPhase::Done;
    addrinfo* ai = nullptr;
    addrinfo* aiCur = nullptr;
    Conn* cconn = nullptr;
    bool everJoined = false, haveToken = false;
    bool presetToken = false;           // WP-43: haveToken came from NetConfig (a saved ticket), not confirmed yet
    uint8_t mySlot = 0, myMaxPlayers = 0;
    uint8_t myToken[16] = {};
    uint8_t keySalt[16] = {};
    int64_t retryAt = 0, returnDeadline = 0;

    Impl()
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = f.QuadPart > 0 ? f.QuadPart : 1;
        for (int i = 0; i < kMaxPlayers; ++i) {
            outBytes[i] = 0; outCount[i] = 0; fileJobs[i] = 0;
            inBytes[i] = 0; inCount[i] = 0; inFiles[i] = 0;
            slotGen[i] = 0;
        }
    }

    ~Impl()
    {
        SecureZeroMemory(key, sizeof key);
        SecureZeroMemory(myToken, sizeof myToken);
        for (Slot& s : slots) SecureZeroMemory(s.token, sizeof s.token);
        if (!password.empty()) SecureZeroMemory(password.data(), password.size());
    }

    // ---- helpers usable from both threads ----

    int64_t NowUs() const
    {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return (t.QuadPart / qpf) * 1000000 + (t.QuadPart % qpf) * 1000000 / qpf;
    }

    void Log(int level, const char* fmt, ...) const
    {
        if (!logFn) return;
        char buf[400];
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
        va_end(ap);
        logFn(logCtx, level, buf);
    }

    void CloseHandles()
    {
        if (hThread) { CloseHandle(hThread); hThread = nullptr; }
        if (hWake) { CloseHandle(hWake); hWake = nullptr; }
        if (hTimer) { CloseHandle(hTimer); hTimer = nullptr; }
        if (hSock) { WSACloseEvent(hSock); hSock = nullptr; }
        if (listener != INVALID_SOCKET) { closesocket(listener); listener = INVALID_SOCKET; }
        if (ai) { freeaddrinfo(ai); ai = nullptr; }
        if (wsaUp) { WSACleanup(); wsaUp = false; }
    }

    bool CreateHandles()
    {
        hWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        hSock = WSACreateEvent();
        hTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!hTimer) hTimer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
        return hWake && hSock && hSock != WSA_INVALID_EVENT;
    }

    void ApplyConfig(const NetConfig& cfg, bool asHost)
    {
        host = asHost;
        lim = cfg.limits;
        if (lim.maxPreAuth < 1) lim.maxPreAuth = 1;
        if (lim.maxPreAuth > 8) lim.maxPreAuth = 8;
        if (lim.authTimeoutMs < 100) lim.authTimeoutMs = 100;
        if (lim.maxBadPerAddress < 1) lim.maxBadPerAddress = 1;
        if (lim.maxBadTotal < 1) lim.maxBadTotal = 1;
        if (lim.pingIntervalMs < 20) lim.pingIntervalMs = 20;
        if (lim.recvTimeoutMs < 2 * lim.pingIntervalMs) lim.recvTimeoutMs = 2 * lim.pingIntervalMs;
        if (lim.connectTimeoutMs < 100) lim.connectTimeoutMs = 100;
        if (lim.reconnectIntervalMs < 50) lim.reconnectIntervalMs = 50;
        if (lim.maxSendQueueBytes < 2 * kMaxWire) lim.maxSendQueueBytes = uint32_t(2 * kMaxWire);
        if (lim.maxSendQueueBytes > (64u << 20)) lim.maxSendQueueBytes = 64u << 20;
        if (lim.maxRecvQueueBytes < 2 * kMaxWire) lim.maxRecvQueueBytes = uint32_t(2 * kMaxWire);
        if (lim.maxRecvQueueBytes > (64u << 20)) lim.maxRecvQueueBytes = 64u << 20;
        if (lim.maxSendQueueMsgs < 16) lim.maxSendQueueMsgs = 16;
        if (lim.maxRecvQueueMsgs < 16) lim.maxRecvQueueMsgs = 16;
        if (lim.maxQueuedFiles < 1) lim.maxQueuedFiles = 1;
        loopbackOnly = cfg.loopbackOnly;
        autoReconnect = cfg.autoReconnect;
        maxPlayers = cfg.maxPlayers;
        cfgPort = cfg.port;
        password = cfg.password ? cfg.password : "";
        address = cfg.address ? cfg.address : "";
        localBind = cfg.localBind ? cfg.localBind : "";
        if (!asHost && cfg.returnSlot >= 1 && cfg.returnSlot < kMaxPlayers) {
            // WP-43: the saved ticket of an earlier process - the first AUTH asks for that place
            haveToken = presetToken = true;
            mySlot = cfg.returnSlot;
            std::memcpy(myToken, cfg.returnToken, sizeof myToken);
        }
        logFn = cfg.log;
        logCtx = cfg.logCtx;
    }

    void CopyRulesFrom(const Impl& o)
    {
        std::memcpy(rules, o.rules, sizeof rules);
        std::memcpy(fileRules, o.fileRules, sizeof fileRules);
        nFileRules = o.nFileRules;
    }

    const NetFileRule* FindFileRule(uint8_t kind) const
    {
        for (size_t i = 0; i < nFileRules; ++i)
            if (fileRules[i].kind == kind) return &fileRules[i];
        return nullptr;
    }

    // ---- listener -----------------------------------------------------------------------------------

    NetResult PrepareBind(const char* bind)
    {
        const char* b = bind ? bind : "";
        bool loop = false;
        bindSa = sockaddr_storage{};
        if (!*b || std::strcmp(b, "*") == 0) {
            sockaddr_in6* a = reinterpret_cast<sockaddr_in6*>(&bindSa);
            a->sin6_family = AF_INET6;       // :: with IPV6_V6ONLY off = every IPv4 and IPv6 address
            bindLen = sizeof(sockaddr_in6);
            bindDual = true;
        } else {
            addrinfo hints{};
            hints.ai_flags = AI_NUMERICHOST | AI_PASSIVE;
            hints.ai_family = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            hints.ai_protocol = IPPROTO_TCP;
            addrinfo* res = nullptr;
            if (getaddrinfo(b, nullptr, &hints, &res) != 0 || !res) return NetResult::BindRefused;
            if (res->ai_addrlen > sizeof bindSa) { freeaddrinfo(res); return NetResult::BindRefused; }
            std::memcpy(&bindSa, res->ai_addr, res->ai_addrlen);
            bindLen = int(res->ai_addrlen);
            freeaddrinfo(res);
            bindDual = false;
            AddrKey k;
            DescribeAddr(reinterpret_cast<const sockaddr*>(&bindSa), bindLen, k, loop, nullptr, 0);
        }
        if (loopbackOnly && !loop) return NetResult::BindRefused;
        if (!loop && password.size() < kMinPasswordLen) return NetResult::PasswordRequired;
        return NetResult::Ok;
    }

    static void SetPort(sockaddr_storage& sa, uint16_t port)
    {
        if (sa.ss_family == AF_INET) reinterpret_cast<sockaddr_in*>(&sa)->sin_port = htons(port);
        else reinterpret_cast<sockaddr_in6*>(&sa)->sin6_port = htons(port);
    }

    static uint16_t GetPort(const sockaddr_storage& sa)
    {
        if (sa.ss_family == AF_INET) return ntohs(reinterpret_cast<const sockaddr_in*>(&sa)->sin_port);
        return ntohs(reinterpret_cast<const sockaddr_in6*>(&sa)->sin6_port);
    }

    bool TryListen(const sockaddr_storage& addr, int addrLen, bool dual, int& err)
    {
        // Defence in depth: the address was checked in PrepareBind, check the bytes that are bound.
        {
            AddrKey k; bool loop = false;
            DescribeAddr(reinterpret_cast<const sockaddr*>(&addr), addrLen, k, loop, nullptr, 0);
            if (loopbackOnly && (!loop || dual)) { err = WSAEACCES; return false; }
        }
        SOCKET s = socket(addr.ss_family, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { err = WSAGetLastError(); return false; }
        if (dual) {
            DWORD off = 0;
            setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&off), sizeof off);
        }
        sockaddr_storage a = addr;
        SetPort(a, boundPort ? boundPort : cfgPort);
        if (bind(s, reinterpret_cast<const sockaddr*>(&a), addrLen) != 0 || listen(s, 8) != 0) {
            err = WSAGetLastError();
            closesocket(s);
            return false;
        }
        sockaddr_storage got{};
        int gl = sizeof got;
        if (getsockname(s, reinterpret_cast<sockaddr*>(&got), &gl) == 0) boundPort = GetPort(got);
        if (WSAEventSelect(s, hSock, FD_ACCEPT) != 0) {
            err = WSAGetLastError();
            closesocket(s);
            return false;
        }
        listener = s;
        listenPort.store(boundPort);
        listening.store(true);
        return true;
    }

    bool OpenListener(int& err)
    {
        err = 0;
        if (TryListen(bindSa, bindLen, bindDual, err)) return true;
        if (bindDual) {
            // No IPv6 on this system: all IPv4 addresses.
            sockaddr_storage v4{};
            reinterpret_cast<sockaddr_in*>(&v4)->sin_family = AF_INET;
            int err4 = 0;
            if (TryListen(v4, sizeof(sockaddr_in), false, err4)) return true;
        }
        return false;
    }

    void CloseListener(Reason why, uint32_t detail = 0)
    {
        if (listener == INVALID_SOCKET) return;
        closesocket(listener);
        listener = INVALID_SOCKET;
        listening.store(false);
        PushEvent(NetEventKind::ListenerClosed, 0, 0, uint32_t(why), detail, 0, 0, nullptr, 0);
        Log(0, "net: listener closed (%s)", Net::ReasonText(why));
    }

    // ---- events towards the game thread --------------------------------------------------------------

    void PushEvent(NetEventKind k, int slot, uint8_t type, uint32_t a, uint32_t b, uint32_t c, uint32_t gen,
                   const void* data, size_t n)
    {
        NetEvent e;
        e.kind = k;
        e.slot = uint8_t(slot);
        e.type = type;
        e.a = a; e.b = b; e.c = c;
        e.gen = gen;
        if (data && n) e.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + n);
        evBatch.push_back(std::move(e));
    }

    void FlushEvents()
    {
        if (evBatch.empty()) return;
        {
            std::lock_guard<std::mutex> lk(mx);
            for (NetEvent& e : evBatch) inq.push_back(std::move(e));
        }
        evBatch.clear();
    }

    int Idx(const Conn& c) const { return host ? c.slot : 0; }

    Conn* ConnForIdx(int idx)
    {
        if (host) {
            if (idx < 1 || idx >= kMaxPlayers) return nullptr;
            return slots[idx].st == SlotSt::Active ? slots[idx].conn : nullptr;
        }
        return (cconn && cconn->st == St::Active) ? cconn : nullptr;
    }

    // ---- outgoing queue -------------------------------------------------------------------------------

    int64_t DueFor(Conn& c, int64_t t)
    {
        const uint64_t lag = simLag.load(std::memory_order_relaxed);
        int64_t d = 0;
        if (lag) {
            const int64_t mean = int64_t(lag >> 32) * 1000;
            const int64_t jit = int64_t(lag & 0xFFFFFFFFu) * 1000;
            rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
            d = mean;
            if (jit > 0) d += int64_t((rng >> 11) % uint64_t(2 * jit + 1)) - jit;
            if (d < 0) d = 0;
        }
        int64_t due = t + d;
        if (due < c.lastDue) due = c.lastDue;     // a stream keeps its order
        c.lastDue = due;
        return due;
    }

    void Count(const Conn& c, size_t wire)
    {
        const int i = Idx(c);
        outBytes[i].fetch_add(int32_t(wire), std::memory_order_relaxed);
        outCount[i].fetch_add(1, std::memory_order_relaxed);
    }

    void Uncount(int idx, size_t wire)
    {
        outBytes[idx].fetch_sub(int32_t(wire), std::memory_order_relaxed);
        outCount[idx].fetch_sub(1, std::memory_order_relaxed);
    }

    // Queues a frame made by the network thread itself (PONG, relay, file chunk...).
    void QPushWire(Conn& c, std::vector<uint8_t>&& wire)
    {
        if (c.st != St::Active || c.dead) return;
        const int i = Idx(c);
        if (uint32_t(outBytes[i].load(std::memory_order_relaxed)) > 2 * lim.maxSendQueueBytes ||
            uint32_t(outCount[i].load(std::memory_order_relaxed)) > 2 * lim.maxSendQueueMsgs) {
            Log(1, "net: player %d does not take its data (send queue over the limit)", c.slot);
            Drop(c, Reason::Overflow, 0, true, false);
            return;
        }
        Count(c, wire.size());
        Frame f;
        f.due = DueFor(c, now);
        f.bytes = std::move(wire);
        c.q.push_back(std::move(f));
    }

    void QPush(Conn& c, uint8_t type, const void* payload, size_t len)
    {
        std::vector<uint8_t> w(kFrameHeader + len);
        PutHeader(w.data(), type, len);
        if (len) std::memcpy(w.data() + kFrameHeader, payload, len);
        QPushWire(c, std::move(w));
    }

    void ReleaseQueue(Conn& c)
    {
        const int i = Idx(c);
        for (const Frame& f : c.q) Uncount(i, f.bytes.size());
        c.q.clear();
        if (!c.ftx.empty()) {
            fileJobs[i].fetch_sub(int32_t(c.ftx.size()), std::memory_order_relaxed);
            c.ftx.clear();
        }
        c.frx = FileRx{};
        c.dec.reset();
    }

    void Distribute(OutItem& it)
    {
        const size_t wire = it.bytes.size();
        int last = -1;
        for (int i = 0; i < kMaxPlayers; ++i)
            if (it.mask & (1u << i)) last = i;
        for (int i = 0; i < kMaxPlayers; ++i) {
            if (!(it.mask & (1u << i))) continue;
            Conn* c = ConnForIdx(i);
            const bool ok = c && !c->dead && c->gen == it.gens[i];
            if (it.isFile) {
                if (!ok) { fileJobs[i].fetch_sub(1, std::memory_order_relaxed); continue; }
                FileJob j;
                j.data = it.file;
                j.kind = it.kind; j.tag0 = it.tag0; j.tag1 = it.tag1;
                j.crc = it.crc;
                c->ftx.push_back(std::move(j));
            } else {
                if (!ok) { Uncount(i, wire); continue; }
                Frame f;
                f.due = DueFor(*c, it.t);
                if (i == last) f.bytes = std::move(it.bytes); else f.bytes = it.bytes;
                c->q.push_back(std::move(f));
            }
        }
    }

    void TakeShared()
    {
        {
            std::lock_guard<std::mutex> lk(mx);
            cmdLocal.swap(cmdq);
            outLocal.swap(outq);
        }
        for (const Cmd& c : cmdLocal) Apply(c);
        cmdLocal.clear();
        for (OutItem& it : outLocal) {
            // One checksum for all targets, on this thread (8 MB take a few milliseconds).
            if (it.isFile && it.file) it.crc = Crc32(0, it.file->data(), it.file->size());
            Distribute(it);
        }
        outLocal.clear();
    }

    void Apply(const Cmd& c)
    {
        switch (c.t) {
        case Cmd::Accepting:
            if (host) accepting = c.arg != 0;
            break;
        case Cmd::ResetLimits:
            if (host) { badTotal = 0; lockedOut = false; listenFailReported = false; statsDirty = true; }
            break;
        case Cmd::DropPeer:
            if (host && c.slot >= 1 && c.slot < kMaxPlayers) {
                Slot& sl = slots[c.slot];
                if (sl.st == SlotSt::Active && sl.conn) Drop(*sl.conn, Reason::Kicked, c.arg, true, true, true);
                else if (sl.st == SlotSt::Reserved) {
                    sl.st = SlotSt::Free;
                    PushEvent(NetEventKind::PeerLeft, c.slot, 0, uint32_t(Reason::Kicked), c.arg, 0, 0, nullptr, 0);
                    statsDirty = true;
                }
            }
            break;
        case Cmd::KillLink: {
            Conn* k = ConnForIdx(host ? c.slot : 0);
            if (k) { k->hard = true; Drop(*k, Reason::Reset, 0, false, false); }
            break;
        }
        case Cmd::Poison: {
            Conn* k = ConnForIdx(host ? c.slot : 0);
            if (k && k->gen == c.gen) ProtoFail(*k, ProtoErr(c.arg));
            break;
        }
        }
    }

    // ---- ending a connection --------------------------------------------------------------------------

    void BeginClosing(Conn& c, Reason reason, uint8_t detail)
    {
        c.st = St::Closing;
        c.shut = false;
        c.tDeadline = now + kCloseLingerUs;
        if (c.txPos == c.tx.size()) { c.tx.clear(); c.txPos = 0; }     // else: a frame is half on the wire, finish it
        uint8_t bye[kFrameHeader + kByeSize];
        PutHeader(bye, T_BYE, kByeSize);
        bye[3] = WireReason(reason);
        bye[4] = detail;
        c.tx.insert(c.tx.end(), bye, bye + sizeof bye);
    }

    // Ends a connection. graceful: say BYE and close politely; final: the place is not kept (host) /
    // no return attempts (client); flush (with graceful): what is queued leaves before the BYE,
    // without waiting for the simulated lag (files not started are dropped).
    void Drop(Conn& c, Reason reason, uint8_t detail, bool graceful, bool final, bool flush = false)
    {
        if (c.dead || c.st == St::Closing) return;
        const bool wasActive = c.st == St::Active;
        if (wasActive) {
            const int idx = Idx(c);
            if (graceful && flush) {
                if (c.txPos == c.tx.size()) { c.tx.clear(); c.txPos = 0; }
                for (const Frame& f : c.q) {
                    c.tx.insert(c.tx.end(), f.bytes.begin(), f.bytes.end());
                    ++c.msgsOut;
                }
            }
            ReleaseQueue(c);
            slotGen[idx].store(0);
            if (reason == Reason::Protocol) ++st.protoErrors;
            if (reason == Reason::Overflow) ++st.overflow;
            statsDirty = true;
            if (host) {
                Slot& sl = slots[c.slot];
                sl.conn = nullptr;
                if (final || lim.reconnectWindowMs == 0 || shutdownBegun) {
                    sl.st = SlotSt::Free;
                    PushEvent(NetEventKind::PeerLeft, c.slot, 0, uint32_t(reason), detail, 0, c.gen, nullptr, 0);
                } else {
                    sl.st = SlotSt::Reserved;
                    sl.until = now + int64_t(lim.reconnectWindowMs) * 1000;
                    PushEvent(NetEventKind::PeerLost, c.slot, 0, uint32_t(reason), detail, 0, c.gen, nullptr, 0);
                }
                Log(0, "net: player %d (%s) disconnected: %s/%u", c.slot, c.addr, Net::ReasonText(reason), unsigned(detail));
            } else {
                if (final || !autoReconnect || shutdownBegun) {
                    PushEvent(NetEventKind::Left, mySlot, 0, uint32_t(reason), detail, 0, c.gen, nullptr, 0);
                    cphase = CPhase::Done;
                } else {
                    PushEvent(NetEventKind::LinkLost, mySlot, 0, uint32_t(reason), detail, 0, c.gen, nullptr, 0);
                    cphase = CPhase::RetryWait;
                    int64_t first = int64_t(lim.reconnectIntervalMs) * 1000;
                    if (first > 250000) first = 250000;
                    retryAt = now + first;
                    returnDeadline = now + int64_t(lim.reconnectWindowMs) * 1000;
                }
                Log(0, "net: link to the host lost: %s/%u", Net::ReasonText(reason), unsigned(detail));
            }
        }
        if (graceful && wasActive) BeginClosing(c, reason, detail);
        else c.dead = true;
    }

    void ProtoFail(Conn& c, ProtoErr e)
    {
        if (c.dec) c.dec->Reject();
        Log(1, "net: protocol error from %s: %s", c.addr, Net::ProtoErrText(e));
        Drop(c, Reason::Protocol, uint8_t(e), true, false);
    }

    // ---- attempt limits (host) ------------------------------------------------------------------------

    Ban* FindBan(const AddrKey& k)
    {
        for (Ban& b : bans)
            if (b.used && b.key == k) return &b;
        return nullptr;
    }

    bool IsBanned(const AddrKey& k)
    {
        Ban* b = FindBan(k);
        if (!b) return false;
        if (b->until && now >= b->until) { b->until = 0; b->bad = 0; }     // served
        return b->until != 0;
    }

    Ban& BanFor(const AddrKey& k)
    {
        if (Ban* b = FindBan(k)) return *b;
        Ban* pick = nullptr;
        for (Ban& b : bans)
            if (!b.used) { pick = &b; break; }
        if (!pick) {
            // Full: forget the oldest entry that is not serving a ban, else the oldest of all.
            for (Ban& b : bans)
                if (b.until == 0 && (!pick || b.last < pick->last)) pick = &b;
            if (!pick)
                for (Ban& b : bans)
                    if (!pick || b.last < pick->last) pick = &b;
        }
        *pick = Ban{};
        pick->used = true;
        pick->key = k;
        return *pick;
    }

    enum class AttemptFail { BadMac, Timeout, ClosedEarly };

    void FailAttempt(Conn& c, AttemptFail why)
    {
        if (c.dead) return;
        c.dead = true;
        c.hard = true;
        const char* text = "wrong password";
        switch (why) {
        case AttemptFail::BadMac:      ++st.authBadMac; break;
        case AttemptFail::Timeout:     ++st.authTimeout; text = "no authentication in time"; break;
        case AttemptFail::ClosedEarly: ++st.authClosedEarly; text = "closed before authentication"; break;
        }
        // Only a guess of the password counts towards closing the listener (NetLimits); silent and
        // half-sent connections count against their address only.
        if (why == AttemptFail::BadMac) ++badTotal;
        st.badTotal = badTotal;
        statsDirty = true;
        Ban& b = BanFor(c.key);
        ++b.bad;
        b.last = now;
        Log(1, "net: attempt from %s refused: %s (%u from this address, %u in total)", c.addr, text, b.bad, badTotal);
        if (b.bad >= lim.maxBadPerAddress && !b.until) {
            b.until = now + int64_t(lim.banMs) * 1000;
            if (b.until == 0) b.until = 1;
            ++st.bansStarted;
            Log(1, "net: address %s ignored for %u s", c.addr, lim.banMs / 1000);
        }
        if (badTotal >= lim.maxBadTotal && !lockedOut) {
            lockedOut = true;
            Log(1, "net: %u failed attempts - the listener closes", badTotal);
            CloseListener(Reason::BadAttempts);
            for (auto& o : conns)
                if (o->st == St::PreAuth && !o->dead) { o->dead = true; o->hard = true; }
        }
    }

    // ---- handshake: host ------------------------------------------------------------------------------

    void RefuseAuth(Conn& c, Reason why)
    {
        ++st.authRefused;
        statsDirty = true;
        Log(0, "net: %s authenticated but refused: %s", c.addr, Net::ReasonText(why));
        uint8_t w[kAuthOkWire] = {};
        PutHeader(w, T_AUTH_OK, kAuthOkSize);
        w[3] = uint8_t(why);
        w[4] = kNoSlot;
        w[5] = uint8_t(maxPlayers);
        if (!OkMac(crypto, key, c.hostNonce, c.clientNonce, w, w + kAuthOkMacOffset)) { c.dead = true; return; }
        c.tx.assign(w, w + sizeof w);
        c.txPos = 0;
        c.st = St::Closing;
        c.shut = false;
        c.tDeadline = now + kCloseLingerUs;
    }

    void HostVerifyAuth(Conn& c)
    {
        const uint8_t* w = c.pre;

        // 1. The mac over the raw block. Until it matches, not one byte of the block is interpreted.
        uint8_t mac[32];
        if (!AuthMac(crypto, key, c.hostNonce, w, mac) || !ConstTimeEq(mac, w + kAuthMacOffset, 32)) {
            FailAttempt(c, AttemptFail::BadMac);
            return;
        }

        // 2. The sender knows the password. Now the fields.
        if (Ban* b = FindBan(c.key)) { if (!b->until) b->bad = 0; }
        std::memcpy(c.clientNonce, w + 11, 16);
        if (Get16(w) != kAuthSize + 1 || w[2] != T_AUTH || std::memcmp(w + 3, kMagic, 4) != 0) { RefuseAuth(c, Reason::Format); return; }
        if (Get16(w + 7) != kVersion) { RefuseAuth(c, Reason::Version); return; }
        const uint8_t flags = w[9];
        const uint8_t slotReq = w[10];
        if (flags & ~kAuthFlagReturn) { RefuseAuth(c, Reason::Format); return; }

        int slot = -1;
        bool returned = false;
        if (flags & kAuthFlagReturn) {
            uint8_t mask[16], token[16];
            if (!TokenMask(crypto, key, kLabelTokC, sizeof(kLabelTokC) - 1, c.hostNonce, c.clientNonce, mask)) { c.dead = true; return; }
            for (int i = 0; i < 16; ++i) token[i] = uint8_t(w[27 + i] ^ mask[i]);
            if (slotReq < 1 || slotReq >= maxPlayers) { RefuseAuth(c, Reason::BadToken); return; }
            Slot& sl = slots[slotReq];
            if (sl.st == SlotSt::Free || !ConstTimeEq(token, sl.token, 16)) { RefuseAuth(c, Reason::BadToken); return; }
            // The right player on a new connection. An old connection that still looks alive is a
            // half-open one - the new one replaces it.
            if (sl.st == SlotSt::Active && sl.conn) Drop(*sl.conn, Reason::Replaced, 0, true, false);
            slot = slotReq;
            returned = true;
        } else {
            if (slotReq != kNoSlot) { RefuseAuth(c, Reason::Format); return; }
            if (!accepting) { RefuseAuth(c, Reason::Closed); return; }
            for (int s = 1; s < maxPlayers; ++s)
                if (slots[s].st == SlotSt::Free) { slot = s; break; }
            if (slot < 0) { RefuseAuth(c, Reason::Full); return; }
            if (!Crypto::Random(slots[slot].token, 16)) { c.dead = true; return; }
        }

        // 3. Accepted.
        Slot& sl = slots[slot];
        uint8_t ok[kAuthOkWire] = {};
        PutHeader(ok, T_AUTH_OK, kAuthOkSize);
        ok[3] = 0;
        ok[4] = uint8_t(slot);
        ok[5] = uint8_t(maxPlayers);
        ok[6] = returned ? 1 : 0;
        Put32(ok + 7, sessionId);
        uint8_t mask[16];
        if (!TokenMask(crypto, key, kLabelTokS, sizeof(kLabelTokS) - 1, c.hostNonce, c.clientNonce, mask) ) { c.dead = true; return; }
        for (int i = 0; i < 16; ++i) ok[11 + i] = uint8_t(sl.token[i] ^ mask[i]);
        if (!OkMac(crypto, key, c.hostNonce, c.clientNonce, ok, ok + kAuthOkMacOffset)) { c.dead = true; return; }
        c.tx.assign(ok, ok + sizeof ok);
        c.txPos = 0;

        c.dec.reset(new (std::nothrow) Decoder());
        if (!c.dec) { c.dead = true; return; }
        c.st = St::Active;
        c.slot = slot;
        c.gen = nextGen++;
        c.preHave = 0;
        c.tLastRecv = now;
        c.tNextPing = now + 20000;
        c.lastDue = 0;
        sl.st = SlotSt::Active;
        sl.conn = &c;
        std::memcpy(sl.addr, c.addr, sizeof sl.addr);
        slotGen[slot].store(c.gen);
        ++st.authOk;
        statsDirty = true;
        PushEvent(returned ? NetEventKind::PeerRestored : NetEventKind::PeerJoined, slot, 0, 0, 0, 0, c.gen,
                  c.addr, std::strlen(c.addr));
        Log(0, "net: player %d %s from %s", slot, returned ? "returned" : "joined", c.addr);
    }

    void AcceptAll()
    {
        if (listener == INVALID_SOCKET || !keyReady) return;
        int i = 0;
        for (; i < kAcceptBurst; ++i) {
            sockaddr_storage sa{};
            int sl = sizeof sa;
            SOCKET s = accept(listener, reinterpret_cast<sockaddr*>(&sa), &sl);
            if (s == INVALID_SOCKET) break;
            ++st.accepted;
            statsDirty = true;
            auto c = std::unique_ptr<Conn>(new (std::nothrow) Conn());
            if (!c) { HardClose(s); continue; }
            bool loop = false;
            DescribeAddr(reinterpret_cast<const sockaddr*>(&sa), sl, c->key, loop, c->addr, sizeof c->addr);
            if (IsBanned(c->key)) { ++st.refusedBanned; HardClose(s); continue; }
            size_t pre = 0;
            for (auto& o : conns)
                if (o->st == St::PreAuth && !o->dead) ++pre;
            if (pre >= lim.maxPreAuth || conns.size() >= kMaxConns) { ++st.refusedPending; HardClose(s); continue; }
            if (loopbackOnly && !loop) { HardClose(s); continue; }
            if (!Crypto::Random(c->hostNonce, 16) || WSAEventSelect(s, hSock, FD_READ | FD_WRITE | FD_CLOSE) != 0) { HardClose(s); continue; }
            SetNoDelay(s);
            c->s = s;
            c->st = St::PreAuth;
            c->preNeed = kAuthWire;
            c->tDeadline = now + int64_t(lim.authTimeoutMs) * 1000;
            uint8_t w[kChallengeWire];
            PutHeader(w, T_CHALLENGE, kChallengeSize);
            std::memcpy(w + 3, kMagic, 4);
            Put16(w + 7, kVersion);
            Put16(w + 9, 0);
            std::memcpy(w + 11, salt, 16);
            std::memcpy(w + 27, c->hostNonce, 16);
            c->tx.assign(w, w + sizeof w);
            conns.push_back(std::move(c));
        }
        if (i == kAcceptBurst) moreWork = true;
    }

    void UpdateListener()
    {
        if (!host || shutdownBegun) return;
        int freeSlots = 0, reserved = 0;
        for (int s = 1; s < maxPlayers; ++s) {
            if (slots[s].st == SlotSt::Free) ++freeSlots;
            else if (slots[s].st == SlotSt::Reserved) ++reserved;
        }
        const bool wantNew = accepting && freeSlots > 0;
        const bool want = !lockedOut && (wantNew || reserved > 0);
        if (want && listener == INVALID_SOCKET) {
            if (now < listenRetryAt) return;
            int err = 0;
            if (OpenListener(err)) {
                listenFailReported = false;
                PushEvent(NetEventKind::ListenerOpened, 0, 0, boundPort, wantNew ? 0u : 1u, 0, 0, nullptr, 0);
                Log(0, "net: listening on port %u (%s)", unsigned(boundPort), wantNew ? "new players" : "returning player only");
            } else {
                listenRetryAt = now + 1000000;
                if (!listenFailReported) {
                    listenFailReported = true;
                    PushEvent(NetEventKind::ListenerClosed, 0, 0, uint32_t(Reason::ListenFailed), uint32_t(err), 0, 0, nullptr, 0);
                    Log(2, "net: cannot listen on port %u (error %d)", unsigned(boundPort), err);
                }
            }
        } else if (!want && listener != INVALID_SOCKET) {
            CloseListener(lockedOut ? Reason::BadAttempts : (freeSlots == 0 ? Reason::SessionFull : Reason::HostClosed));
        }
    }

    void ExpireSlots()
    {
        for (int s = 1; s < kMaxPlayers; ++s) {
            Slot& sl = slots[s];
            if (sl.st == SlotSt::Reserved && now >= sl.until) {
                sl.st = SlotSt::Free;
                statsDirty = true;
                PushEvent(NetEventKind::PeerLeft, s, 0, uint32_t(Reason::ReturnWindowOver), 0, 0, 0, nullptr, 0);
                Log(0, "net: player %d did not return in time, the place is free", s);
            }
        }
    }

    // ---- handshake: client ----------------------------------------------------------------------------

    void ClientAttemptFailed(Reason reason, uint32_t detail, bool connectLevel)
    {
        if (shutdownBegun) { cphase = CPhase::Done; return; }
        if (!everJoined) {
            if (presetToken && reason == Reason::BadToken) {
                // WP-43: the saved ticket is not valid any more (another session, the place freed) - a new player, at once
                presetToken = haveToken = false;
                mySlot = 0;
                SecureZeroMemory(myToken, sizeof myToken);
                Log(0, "net: the saved return ticket was refused (BadToken) - joining as a new player");
                StartConnect();                                 // the same address (it answered: the policy passed it)
                return;
            }
            if (connectLevel && aiCur && aiCur->ai_next) {      // the name has another address: try it
                aiCur = aiCur->ai_next;
                StartConnect();
                return;
            }
            PushEvent(NetEventKind::JoinFailed, 0, 0, uint32_t(reason), detail, 0, 0, nullptr, 0);
            Log(1, "net: joining failed: %s/%u", Net::ReasonText(reason), unsigned(detail));
            cphase = CPhase::Done;
            return;
        }
        const bool final = reason == Reason::BadToken || reason == Reason::Full || reason == Reason::Closed ||
                           reason == Reason::Version || reason == Reason::HostAuthFailed || reason == Reason::Format ||
                           reason == Reason::NotCoop || reason == Reason::Internal;
        if (final || now >= returnDeadline) {
            PushEvent(NetEventKind::Left, mySlot, 0, uint32_t(final ? reason : Reason::ReturnWindowOver), detail, 0, 0, nullptr, 0);
            Log(1, "net: return to the session failed: %s", Net::ReasonText(final ? reason : Reason::ReturnWindowOver));
            cphase = CPhase::Done;
        } else {
            cphase = CPhase::RetryWait;
            retryAt = now + int64_t(lim.reconnectIntervalMs) * 1000;
        }
    }

    void StartConnect()
    {
        if (!aiCur) { ClientAttemptFailed(Reason::Resolve, 0, false); return; }
        auto c = std::unique_ptr<Conn>(new (std::nothrow) Conn());
        SOCKET s = c ? socket(aiCur->ai_family, SOCK_STREAM, IPPROTO_TCP) : INVALID_SOCKET;
        if (s == INVALID_SOCKET) { ClientAttemptFailed(Reason::ConnectFailed, uint32_t(WSAGetLastError()), true); return; }
        bool loop = false;
        DescribeAddr(aiCur->ai_addr, int(aiCur->ai_addrlen), c->key, loop, c->addr, sizeof c->addr);
        if (!localBind.empty()) {
            addrinfo hints{};
            hints.ai_flags = AI_NUMERICHOST;
            hints.ai_family = aiCur->ai_family;
            hints.ai_socktype = SOCK_STREAM;
            addrinfo* lb = nullptr;
            if (getaddrinfo(localBind.c_str(), nullptr, &hints, &lb) == 0 && lb) {
                bind(s, lb->ai_addr, int(lb->ai_addrlen));
                freeaddrinfo(lb);
            }
        }
        SetNoDelay(s);
        if (WSAEventSelect(s, hSock, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE) != 0) {
            const int e = WSAGetLastError();
            closesocket(s);
            ClientAttemptFailed(Reason::ConnectFailed, uint32_t(e), true);
            return;
        }
        c->s = s;
        c->slot = 0;
        const int rc = connect(s, aiCur->ai_addr, int(aiCur->ai_addrlen));
        if (rc == 0) {
            c->st = St::WaitChallenge;
            c->preNeed = kChallengeWire;
            c->tDeadline = now + int64_t(lim.authTimeoutMs) * 1000;
            cphase = CPhase::Handshake;
        } else {
            const int e = WSAGetLastError();
            if (e != WSAEWOULDBLOCK) {
                closesocket(s);
                ClientAttemptFailed(Reason::ConnectFailed, uint32_t(e), true);
                return;
            }
            c->st = St::Connecting;
            c->tDeadline = now + int64_t(lim.connectTimeoutMs) * 1000;
            cphase = CPhase::Connecting;
        }
        cconn = c.get();
        conns.push_back(std::move(c));
    }

    void ClientResolve()
    {
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        char port[16];
        _snprintf_s(port, sizeof port, _TRUNCATE, "%u", unsigned(cfgPort));
        hints.ai_flags = AI_NUMERICHOST;
        int rc = getaddrinfo(address.c_str(), port, &hints, &ai);
        if (rc != 0) {
            ai = nullptr;
            hints.ai_flags = 0;
            rc = getaddrinfo(address.c_str(), port, &hints, &ai);    // a name: this may take seconds
            now = NowUs();
        }
        if (rc != 0 || !ai) {
            ai = nullptr;
            ClientAttemptFailed(Reason::Resolve, uint32_t(rc), false);
            return;
        }
        // Policy on what the name resolved to.
        aiCur = nullptr;
        bool anyNonLoop = false;
        for (addrinfo* a = ai; a; a = a->ai_next) {
            AddrKey k; bool loop = false;
            DescribeAddr(a->ai_addr, int(a->ai_addrlen), k, loop, nullptr, 0);
            if (!loop) anyNonLoop = true;
            if (loopbackOnly && !loop) continue;
            if (!aiCur) aiCur = a;
        }
        if (!aiCur) { ClientAttemptFailed(Reason::NotLoopback, 0, false); return; }
        if (loopbackOnly) {
            // Keep only loopback entries reachable: stop at the first non-loopback successor.
            for (addrinfo* a = aiCur; a; a = a->ai_next) {
                if (!a->ai_next) break;
                AddrKey k; bool loop = false;
                DescribeAddr(a->ai_next->ai_addr, int(a->ai_next->ai_addrlen), k, loop, nullptr, 0);
                if (!loop) { freeaddrinfo(a->ai_next); a->ai_next = nullptr; break; }
            }
        } else if (anyNonLoop && password.size() < kMinPasswordLen) {
            ClientAttemptFailed(Reason::PasswordRequired, 0, false);
            return;
        }
        StartConnect();
    }

    void ClientStep()
    {
        switch (cphase) {
        case CPhase::Resolve:
            ClientResolve();
            break;
        case CPhase::Connecting:
            if (cconn && cconn->st == St::Connecting) {
                WSANETWORKEVENTS ne{};
                if (WSAEnumNetworkEvents(cconn->s, nullptr, &ne) == 0 && (ne.lNetworkEvents & FD_CONNECT)) {
                    const int e = ne.iErrorCode[FD_CONNECT_BIT];
                    if (e == 0) {
                        cconn->st = St::WaitChallenge;
                        cconn->preNeed = kChallengeWire;
                        cconn->preHave = 0;
                        cconn->tDeadline = now + int64_t(lim.authTimeoutMs) * 1000;
                        cphase = CPhase::Handshake;
                    } else {
                        cconn->dead = true;
                        ClientAttemptFailed(Reason::ConnectFailed, uint32_t(e), true);
                    }
                }
            }
            break;
        case CPhase::RetryWait:
            if (now >= returnDeadline) {
                PushEvent(NetEventKind::Left, mySlot, 0, uint32_t(Reason::ReturnWindowOver), 0, 0, 0, nullptr, 0);
                cphase = CPhase::Done;
            } else if (now >= retryAt) {
                StartConnect();
            }
            break;
        default:
            break;
        }
    }

    void ClientOnChallenge(Conn& c)
    {
        const uint8_t* w = c.pre;
        if (Get16(w) != kChallengeSize + 1 || w[2] != T_CHALLENGE || std::memcmp(w + 3, kMagic, 4) != 0) {
            c.dead = true;
            ClientAttemptFailed(Reason::NotCoop, 0, false);
            return;
        }
        const uint32_t ver = Get16(w + 7);
        if (ver != kVersion) {
            c.dead = true;
            ClientAttemptFailed(Reason::Version, ver, false);
            return;
        }
        std::memcpy(c.hostNonce, w + 27, 16);
        if (!keyReady || std::memcmp(keySalt, w + 11, 16) != 0) {
            const int64_t t0 = NowUs();
            keyReady = crypto.DeriveKey(password, w + 11, key);
            std::memcpy(keySalt, w + 11, 16);
            now = NowUs();
            st.keyDeriveMs = uint32_t((now - t0) / 1000);
            statsDirty = true;
        }
        uint8_t a[kAuthWire] = {};
        bool ok = keyReady && Crypto::Random(c.clientNonce, 16);
        PutHeader(a, T_AUTH, kAuthSize);
        std::memcpy(a + 3, kMagic, 4);
        Put16(a + 7, kVersion);
        a[9] = 0;
        a[10] = kNoSlot;
        std::memcpy(a + 11, c.clientNonce, 16);
        if (ok && haveToken) {
            uint8_t mask[16];
            ok = TokenMask(crypto, key, kLabelTokC, sizeof(kLabelTokC) - 1, c.hostNonce, c.clientNonce, mask);
            a[9] = kAuthFlagReturn;
            a[10] = mySlot;
            for (int i = 0; i < 16; ++i) a[27 + i] = uint8_t(myToken[i] ^ mask[i]);
        }
        ok = ok && AuthMac(crypto, key, c.hostNonce, a, a + kAuthMacOffset);
        if (!ok) {
            c.dead = true;
            ClientAttemptFailed(Reason::Internal, 0, false);
            return;
        }
        c.tx.assign(a, a + sizeof a);
        c.txPos = 0;
        c.st = St::WaitAuthOk;
        c.preHave = 0;
        c.preNeed = kAuthOkWire;
        c.tDeadline = now + int64_t(lim.authTimeoutMs) * 1000;
    }

    void ClientOnAuthOk(Conn& c)
    {
        const uint8_t* w = c.pre;
        // The host's mac first: nothing in the block counts before the host has proved the password.
        uint8_t mac[32];
        if (!OkMac(crypto, key, c.hostNonce, c.clientNonce, w, mac) || !ConstTimeEq(mac, w + kAuthOkMacOffset, 32)) {
            c.dead = true;
            ClientAttemptFailed(Reason::HostAuthFailed, 0, false);
            return;
        }
        if (Get16(w) != kAuthOkSize + 1 || w[2] != T_AUTH_OK) {
            c.dead = true;
            ClientAttemptFailed(Reason::Format, 0, false);
            return;
        }
        if (w[3] != 0) {
            const uint8_t r = w[3];
            c.dead = true;
            ClientAttemptFailed((r >= uint8_t(Reason::Version) && r <= uint8_t(Reason::Format)) ? Reason(r) : Reason::Format, r, false);
            return;
        }
        const uint8_t slot = w[4], maxP = w[5];
        if (maxP < 2 || maxP > kMaxPlayers || slot < 1 || slot >= maxP || (haveToken && slot != mySlot)) {
            c.dead = true;
            ClientAttemptFailed(Reason::Format, 0, false);
            return;
        }
        uint8_t mask[16];
        if (!TokenMask(crypto, key, kLabelTokS, sizeof(kLabelTokS) - 1, c.hostNonce, c.clientNonce, mask)) {
            c.dead = true;
            ClientAttemptFailed(Reason::Internal, 0, false);
            return;
        }
        c.dec.reset(new (std::nothrow) Decoder());
        if (!c.dec) { c.dead = true; ClientAttemptFailed(Reason::Internal, 0, false); return; }
        for (int i = 0; i < 16; ++i) myToken[i] = uint8_t(w[11 + i] ^ mask[i]);
        haveToken = true;
        presetToken = false;
        mySlot = slot;
        {
            std::lock_guard<std::mutex> lk(statMx);     // WP-43: the ticket for ReturnTicket()
            pubTicket = true;
            pubTicketSlot = slot;
            std::memcpy(pubTicketToken, myToken, sizeof pubTicketToken);
        }
        myMaxPlayers = maxP;
        c.st = St::Active;
        c.gen = nextGen++;
        c.preHave = 0;
        c.tLastRecv = now;
        c.tNextPing = now + 20000;
        c.lastDue = 0;
        cphase = CPhase::Active;
        slotGen[0].store(c.gen);
        statsDirty = true;
        const bool first = !everJoined;
        everJoined = true;
        PushEvent(first ? NetEventKind::Joined : NetEventKind::LinkRestored, slot, 0, maxP, Get32(w + 7), 0, c.gen,
                  c.addr, std::strlen(c.addr));
        Log(0, "net: %s the session at %s as player %u", first ? "joined" : "returned to", c.addr, unsigned(slot));
    }

    // ---- receiving -------------------------------------------------------------------------------------

    void LinkDown(Conn& c, Reason r, uint32_t detail)
    {
        switch (c.st) {
        case St::PreAuth:
            FailAttempt(c, r == Reason::Timeout ? AttemptFail::Timeout : AttemptFail::ClosedEarly);
            break;
        case St::Connecting:
            c.dead = true;
            ClientAttemptFailed(Reason::ConnectFailed, detail, true);
            break;
        case St::WaitChallenge:
        case St::WaitAuthOk:
            c.dead = true;
            // Closed without an answer while we wait for AUTH_OK: the host did not like the mac.
            ClientAttemptFailed(r == Reason::Timeout ? Reason::Timeout : Reason::AuthFailed, detail, c.st == St::WaitChallenge);
            break;
        case St::Active:
            Drop(c, r, uint8_t(detail), false, false);
            break;
        case St::Closing:
            c.dead = true;
            break;
        }
    }

    ProtoErr CheckHeader(const Conn&, uint8_t type, uint32_t len) const
    {
        uint32_t lo = 0, hi = 0;
        if (TransportSize(type, lo, hi)) {
            if (type == T_CHALLENGE || type == T_AUTH || type == T_AUTH_OK) return ProtoErr::BadState;
            if (len < lo || len > hi) return ProtoErr::BadSize;
            return ProtoErr::None;
        }
        if (type < kFirstAppType) return ProtoErr::UnknownType;
        const NetTypeRule& r = rules[type];
        if (!r.flags) return ProtoErr::UnknownType;
        if (!(r.flags & (host ? kNetFromClient : kNetFromHost))) return ProtoErr::Direction;
        if (len < r.minLen || len > r.maxLen) return ProtoErr::BadSize;
        return ProtoErr::None;
    }

    // Returns None when the message may pass; stale = drop it silently.
    ProtoErr CheckWindowed(const uint8_t* p, bool& stale) const
    {
        stale = false;
        const uint64_t w = window.load(std::memory_order_acquire);
        const WindowVerdict v = CheckFrameWindow(windowSet.load(std::memory_order_acquire), uint16_t(w >> 48),
                                                 uint32_t(w), uint32_t((w >> 32) & 0xFFFF), uint16_t(Get16(p)), Get32(p + 2));
        switch (v) {
        case WindowVerdict::Ok:     return ProtoErr::None;
        case WindowVerdict::Stale:  stale = true; return ProtoErr::None;
        case WindowVerdict::Future: return ProtoErr::FrameEpoch;
        case WindowVerdict::TooOld: return ProtoErr::FrameOld;
        case WindowVerdict::TooFar: return ProtoErr::FrameFar;
        default:                    return ProtoErr::WindowClosed;
        }
    }

    void PushMessage(Conn& c, uint8_t type, const uint8_t* payload, uint32_t len)
    {
        const int i = Idx(c);
        if (uint32_t(inCount[i].load(std::memory_order_relaxed)) >= lim.maxRecvQueueMsgs ||
            uint32_t(inBytes[i].load(std::memory_order_relaxed)) + len > lim.maxRecvQueueBytes) {
            Log(1, "net: messages from %s pile up unread (receive queue over the limit)", c.addr);
            Drop(c, Reason::Overflow, 1, true, false);
            return;
        }
        inCount[i].fetch_add(1, std::memory_order_relaxed);
        inBytes[i].fetch_add(int32_t(len), std::memory_order_relaxed);
        PushEvent(NetEventKind::Message, c.slot, type, 0, 0, 0, c.gen, payload, len);
    }

    void FileBegin(Conn& c, const FrameView& f)
    {
        const uint8_t* p = f.payload;
        const NetFileRule* r = FindFileRule(p[0]);
        if (!r || !(r->flags & (host ? kNetFileFromClient : kNetFileFromHost))) { ProtoFail(c, ProtoErr::FileKind); return; }
        if (c.frx.active) { ProtoFail(c, ProtoErr::FileOrder); return; }
        if (p[1] | p[2] | p[3]) { ProtoFail(c, ProtoErr::BadSize); return; }      // the padding is zero
        const uint32_t size = Get32(p + 12);
        if (size == 0 || size < r->minSize || size > r->maxSize || size > kMaxFileSize) { ProtoFail(c, ProtoErr::FileSize); return; }
        if (uint32_t(inFiles[Idx(c)].load(std::memory_order_relaxed)) >= lim.maxQueuedFiles) {
            Drop(c, Reason::Overflow, 2, true, false);
            return;
        }
        FileRx rx;
        rx.active = true;
        rx.kind = p[0];
        rx.tag0 = Get32(p + 4);
        rx.tag1 = Get32(p + 8);
        rx.size = size;
        rx.crc = Get32(p + 16);
        rx.rule = r;
        rx.buf.resize(size);
        c.frx = std::move(rx);
        statsDirty = true;
    }

    void FileData(Conn& c, const FrameView& f)
    {
        FileRx& rx = c.frx;
        if (!rx.active) { ProtoFail(c, ProtoErr::FileOrder); return; }
        const uint32_t off = Get32(f.payload);
        const uint32_t n = f.len - uint32_t(kFileDataHeader);
        if (off != rx.got || n > rx.size - rx.got) { ProtoFail(c, ProtoErr::FileOrder); return; }
        std::memcpy(rx.buf.data() + rx.got, f.payload + kFileDataHeader, n);
        rx.run = Crc32(rx.run, f.payload + kFileDataHeader, n);
        rx.got += n;
        if (!rx.magicChecked && rx.got >= rx.rule->magicLen) {
            rx.magicChecked = true;
            if (rx.rule->magicLen && std::memcmp(rx.buf.data(), rx.rule->magic, rx.rule->magicLen) != 0) {
                ProtoFail(c, ProtoErr::FileMagic);
                return;
            }
        }
    }

    void FileEnd(Conn& c, const FrameView& f)
    {
        FileRx& rx = c.frx;
        if (!rx.active || rx.got != rx.size || Get32(f.payload) != rx.size) { ProtoFail(c, ProtoErr::FileOrder); return; }
        if (!rx.magicChecked && rx.rule->magicLen) { ProtoFail(c, ProtoErr::FileMagic); return; }
        if (rx.run != rx.crc || Get32(f.payload + 4) != rx.crc) { ProtoFail(c, ProtoErr::FileCrc); return; }
        inFiles[Idx(c)].fetch_add(1, std::memory_order_relaxed);
        NetEvent e;
        e.kind = NetEventKind::FileReceived;
        e.slot = uint8_t(c.slot);
        e.type = rx.kind;
        e.a = rx.tag0; e.b = rx.tag1; e.c = rx.crc;
        e.gen = c.gen;
        e.data = std::move(rx.buf);
        evBatch.push_back(std::move(e));
        c.frx = FileRx{};
        statsDirty = true;
    }

    void HandleFrame(Conn& c, const FrameView& f)
    {
        ++c.msgsIn;
        switch (f.type) {
        case T_PING:
            QPush(c, T_PONG, f.payload, f.len);
            return;
        case T_PONG: {
            const uint32_t seq = Get32(f.payload);
            if (c.pingSeq - seq < 8 && c.pingSent[seq & 7]) {
                const uint32_t rtt = uint32_t(now - c.pingSent[seq & 7]);
                c.pingSent[seq & 7] = 0;
                c.rttLast = rtt;
                c.rttAvg = c.rttAvg ? (c.rttAvg * 7 + rtt) / 8 : rtt;
                statsDirty = true;
            }
            return;
        }
        case T_BYE: {
            const uint8_t r = f.payload[0], d = f.payload[1];
            const Reason reason = (r >= 1 && r <= uint8_t(Reason::Overflow)) ? Reason(r) : Reason::Reset;
            // Host: only "I am leaving" frees the place at once. Client: the host's goodbye, a kick and a
            // replaced connection are final.
            const bool final = host ? reason == Reason::Leaving
                                    : (reason == Reason::Leaving || reason == Reason::Kicked || reason == Reason::Replaced);
            Drop(c, reason, d, false, final);
            return;
        }
        case T_FILE_BEGIN: FileBegin(c, f); return;
        case T_FILE_DATA:  FileData(c, f); return;
        case T_FILE_END:   FileEnd(c, f); return;
        case T_FILE_ABORT: c.frx = FileRx{}; statsDirty = true; return;
        default: break;
        }

        // An application message; CheckHeader has admitted its type, direction and size.
        const NetTypeRule& r = rules[f.type];
        if (host) {
            if (r.flags & kNetWindowed) {
                bool stale = false;
                const ProtoErr e = CheckWindowed(f.payload, stale);
                if (e != ProtoErr::None) { ProtoFail(c, e); return; }
                if (stale) { ++st.staleFrames; statsDirty = true; return; }
            }
            if (r.flags & kNetStamp) f.payload[r.stampOffset] = uint8_t(c.slot);     // the connection decides who it is
            if (r.flags & kNetRelay) {
                for (int s = 1; s < maxPlayers; ++s) {
                    if (s == c.slot || slots[s].st != SlotSt::Active || !slots[s].conn) continue;
                    QPushWire(*slots[s].conn, std::vector<uint8_t>(f.wire, f.wire + kFrameHeader + f.len));
                    ++st.relayed;
                }
            }
        }
        PushMessage(c, f.type, f.payload, f.len);
    }

    void Feed(Conn& c, const uint8_t* p, size_t n)
    {
        FrameView f;
        while (!c.dead && c.st == St::Active && c.dec) {
            const Decoder::Step step = c.dec->Consume(p, n, f);
            if (step == Decoder::Step::NeedMore) break;
            if (step == Decoder::Step::Error) { ProtoFail(c, ProtoErr::BadLength); break; }
            if (step == Decoder::Step::Header) {
                const ProtoErr e = CheckHeader(c, f.type, f.len);
                if (e != ProtoErr::None) { ProtoFail(c, e); break; }
                continue;
            }
            HandleFrame(c, f);
        }
    }

    void ServiceRecv(Conn& c)
    {
        size_t budget = kRecvBudget;
        while (!c.dead && budget) {
            int n = 0;
            if (c.st == St::PreAuth || c.st == St::WaitChallenge || c.st == St::WaitAuthOk) {
                // One fixed block; never more bytes than it has.
                n = recv(c.s, reinterpret_cast<char*>(c.pre) + c.preHave, int(c.preNeed - c.preHave), 0);
                if (n > 0) {
                    c.preHave += size_t(n);
                    c.bytesIn += uint64_t(n);
                    st.bytesIn += uint64_t(n);
                    if (c.preHave == c.preNeed) {
                        if (c.st == St::PreAuth) HostVerifyAuth(c);
                        else if (c.st == St::WaitChallenge) ClientOnChallenge(c);
                        else ClientOnAuthOk(c);
                    }
                    continue;
                }
            } else if (c.st == St::Active || c.st == St::Closing) {
                n = recv(c.s, reinterpret_cast<char*>(rbuf.get()), kRecvChunk, 0);
                if (n > 0) {
                    budget -= (size_t(n) < budget) ? size_t(n) : budget;
                    c.bytesIn += uint64_t(n);
                    st.bytesIn += uint64_t(n);
                    if (c.st == St::Active) {
                        c.tLastRecv = now;
                        Feed(c, rbuf.get(), size_t(n));
                    }
                    continue;
                }
            } else {
                return;     // Connecting
            }
            if (n == 0) { LinkDown(c, Reason::Reset, 0); return; }
            const int e = WSAGetLastError();
            if (e == WSAEWOULDBLOCK) return;
            LinkDown(c, e == WSAECONNRESET || e == WSAECONNABORTED ? Reason::Reset : Reason::SocketError, uint32_t(e) & 0xFF);
            return;
        }
        if (!budget) moreWork = true;
    }

    // ---- sending ---------------------------------------------------------------------------------------

    void PumpFiles(Conn& c)
    {
        while (c.st == St::Active && !c.dead && !c.ftx.empty() && c.q.size() < kFileLookahead) {
            FileJob& j = c.ftx.front();
            const std::vector<uint8_t>& d = *j.data;
            if (j.phase == 0) {
                uint8_t p[kFileBeginSize] = {};
                p[0] = j.kind;
                Put32(p + 4, j.tag0);
                Put32(p + 8, j.tag1);
                Put32(p + 12, uint32_t(d.size()));
                Put32(p + 16, j.crc);
                j.phase = 1;
                c.fileTxDone = 0;
                c.fileTxTotal = uint32_t(d.size());
                QPush(c, T_FILE_BEGIN, p, sizeof p);
            } else if (j.off < d.size()) {
                size_t n = d.size() - j.off;
                if (n > kMaxFileChunk) n = kMaxFileChunk;
                std::vector<uint8_t> w(kFrameHeader + kFileDataHeader + n);
                PutHeader(w.data(), T_FILE_DATA, kFileDataHeader + n);
                Put32(w.data() + kFrameHeader, uint32_t(j.off));
                std::memcpy(w.data() + kFrameHeader + kFileDataHeader, d.data() + j.off, n);
                j.off += n;
                c.fileTxDone = uint32_t(j.off);
                QPushWire(c, std::move(w));
            } else {
                uint8_t p[kFileEndSize];
                Put32(p, uint32_t(d.size()));
                Put32(p + 4, j.crc);
                const uint8_t kind = j.kind;
                const uint32_t t0 = j.tag0, t1 = j.tag1;
                QPush(c, T_FILE_END, p, sizeof p);
                if (c.st != St::Active || c.dead) return;      // the queue limit ended the connection
                c.ftx.pop_front();
                fileJobs[Idx(c)].fetch_sub(1, std::memory_order_relaxed);
                PushEvent(NetEventKind::FileSent, c.slot, kind, t0, t1, 0, c.gen, nullptr, 0);
            }
            statsDirty = true;
        }
    }

    void FlushSend(Conn& c)
    {
        if (c.dead || c.s == INVALID_SOCKET || c.st == St::Connecting) return;
        for (;;) {
            if (c.txPos == c.tx.size()) {
                c.tx.clear();
                c.txPos = 0;
                if (c.st == St::Active) {
                    const int i = Idx(c);
                    while (!c.q.empty() && c.q.front().due <= now && c.tx.size() < kTxCoalesce) {
                        Frame& f = c.q.front();
                        c.tx.insert(c.tx.end(), f.bytes.begin(), f.bytes.end());
                        Uncount(i, f.bytes.size());
                        ++c.msgsOut;
                        c.q.pop_front();
                    }
                }
                if (c.tx.empty()) {
                    if (c.st == St::Closing && !c.shut) { shutdown(c.s, SD_SEND); c.shut = true; }
                    break;
                }
            }
            const int n = send(c.s, reinterpret_cast<const char*>(c.tx.data()) + c.txPos, int(c.tx.size() - c.txPos), 0);
            if (n > 0) {
                c.txPos += size_t(n);
                c.bytesOut += uint64_t(n);
                st.bytesOut += uint64_t(n);
                continue;
            }
            const int e = WSAGetLastError();
            if (e == WSAEWOULDBLOCK) return;      // FD_WRITE wakes the thread when there is room again
            LinkDown(c, e == WSAECONNRESET || e == WSAECONNABORTED ? Reason::Reset : Reason::SocketError, uint32_t(e) & 0xFF);
            return;
        }
        if (c.st == St::Active && !c.dead && !c.ftx.empty() && c.q.size() < kFileLookahead) moreWork = true;
    }

    // ---- timers ----------------------------------------------------------------------------------------

    void Timers()
    {
        for (size_t i = 0; i < conns.size(); ++i) {
            Conn& c = *conns[i];
            if (c.dead) continue;
            switch (c.st) {
            case St::PreAuth:
            case St::Connecting:
            case St::WaitChallenge:
            case St::WaitAuthOk:
                if (now >= c.tDeadline) LinkDown(c, Reason::Timeout, uint32_t(WSAETIMEDOUT));
                break;
            case St::Closing:
                if (now >= c.tDeadline) c.dead = true;
                break;
            case St::Active:
                if (now - c.tLastRecv > int64_t(lim.recvTimeoutMs) * 1000) {
                    Drop(c, Reason::Timeout, 0, false, false);
                    break;
                }
                if (now >= c.tNextPing) {
                    c.tNextPing = now + int64_t(lim.pingIntervalMs) * 1000;
                    uint8_t p[kPingSize];
                    ++c.pingSeq;
                    Put32(p, c.pingSeq);
                    Put32(p + 4, uint32_t(now / 1000));
                    c.pingSent[c.pingSeq & 7] = now;
                    QPush(c, T_PING, p, sizeof p);
                }
                break;
            }
        }
    }

    int64_t NextDeadline() const
    {
        int64_t dl = now + 1000000;
        auto take = [&dl](int64_t t) { if (t < dl) dl = t; };
        for (const auto& up : conns) {
            const Conn& c = *up;
            if (c.dead) return now;
            switch (c.st) {
            case St::Active:
                take(c.tNextPing);
                take(c.tLastRecv + int64_t(lim.recvTimeoutMs) * 1000 + 1);
                if (c.txPos == c.tx.size() && !c.q.empty()) take(c.q.front().due);
                break;
            default:
                take(c.tDeadline);
                break;
            }
        }
        if (host) {
            for (int s = 1; s < kMaxPlayers; ++s)
                if (slots[s].st == SlotSt::Reserved) take(slots[s].until);
            if (listenRetryAt > now) take(listenRetryAt);
        } else if (cphase == CPhase::RetryWait) {
            take(retryAt);
            take(returnDeadline);
        }
        if (shutdownBegun) take(shutdownDeadline);
        return dl;
    }

    void Wait()
    {
        if (moreWork) return;
        const int64_t t = NowUs();
        int64_t dt = NextDeadline() - t;
        if (dt <= 0) return;
        if (dt > 1000000) dt = 1000000;
        HANDLE hs[3] = { hSock, hWake, nullptr };
        DWORD n = 2;
        DWORD ms = DWORD((dt + 999) / 1000);
        if (hTimer) {
            LARGE_INTEGER due;
            due.QuadPart = -(dt * 10);
            if (SetWaitableTimer(hTimer, &due, 0, nullptr, nullptr, FALSE)) {
                hs[n++] = hTimer;
                ms += 25;       // the timer is the precise one; this is the fallback
            }
        }
        WaitForMultipleObjects(n, hs, FALSE, ms);
    }

    // ---- bookkeeping -----------------------------------------------------------------------------------

    void Reap()
    {
        for (size_t i = 0; i < conns.size();) {
            Conn& c = *conns[i];
            if (!c.dead) { ++i; continue; }
            if (c.s != INVALID_SOCKET) {
                if (c.hard) HardClose(c.s); else closesocket(c.s);
                c.s = INVALID_SOCKET;
            }
            if (cconn == &c) cconn = nullptr;
            conns.erase(conns.begin() + ptrdiff_t(i));
            statsDirty = true;
        }
    }

    void PublishStats()
    {
        if (!statsDirty && now - tLastPublish < 20000) return;
        statsDirty = false;
        tLastPublish = now;
        std::lock_guard<std::mutex> lk(statMx);
        pubStats = st;
        pubStats.staleFrames = st.staleFrames + staleAtPoll.load(std::memory_order_relaxed);
        for (int i = 0; i < kMaxPlayers; ++i) {
            NetPeerStats p;
            const Conn* c = nullptr;
            if (host) {
                if (i >= 1) {
                    p.state = slots[i].st == SlotSt::Active ? 1 : (slots[i].st == SlotSt::Reserved ? 2 : 0);
                    c = slots[i].st == SlotSt::Active ? slots[i].conn : nullptr;
                    std::memcpy(p.address, slots[i].addr, sizeof p.address);
                }
            } else if (i == 0) {
                c = (cconn && cconn->st == St::Active) ? cconn : nullptr;
                p.state = c ? 1 : (cphase == CPhase::RetryWait || (everJoined && cphase != CPhase::Done) ? 2 : 0);
            }
            pubLastRecv[i] = 0;
            if (c) {
                p.rttMs = (c->rttLast + 500) / 1000;
                p.rttAvgMs = (c->rttAvg + 500) / 1000;
                p.bytesIn = c->bytesIn; p.bytesOut = c->bytesOut;
                p.msgsIn = c->msgsIn; p.msgsOut = c->msgsOut;
                p.fileRxBytes = c->frx.active ? c->frx.got : 0;
                p.fileRxTotal = c->frx.active ? c->frx.size : 0;
                p.fileTxBytes = c->ftx.empty() ? 0 : c->fileTxDone;
                p.fileTxTotal = c->ftx.empty() ? 0 : c->fileTxTotal;
                std::memcpy(p.address, c->addr, sizeof p.address);
                pubLastRecv[i] = c->tLastRecv;
            }
            pubPeer[i] = p;
        }
    }

    void BeginShutdown()
    {
        shutdownBegun = true;
        shutdownDeadline = now + int64_t(flushMs.load()) * 1000;
        if (listener != INVALID_SOCKET) { closesocket(listener); listener = INVALID_SOCKET; listening.store(false); }
        cphase = CPhase::Done;
        for (size_t i = 0; i < conns.size(); ++i) {
            Conn& c = *conns[i];
            if (c.dead) continue;
            if (c.st == St::Active) {
                // What is queued leaves first (no lag, no unstarted files), then BYE.
                Drop(c, Reason::Shutdown, 0, true, true, true);
            } else if (c.st != St::Closing) {
                c.dead = true;
            }
        }
    }

    // ---- the thread ------------------------------------------------------------------------------------

    void Fatal(Reason r)
    {
        try {
            NetEvent e;
            e.kind = NetEventKind::Fatal;
            e.a = uint32_t(r);
            std::lock_guard<std::mutex> lk(mx);
            inq.push_back(std::move(e));
        } catch (...) {
        }
        Log(2, "net: the network thread stopped: %s", Net::ReasonText(r));
    }

    void Run()
    {
        rbuf.reset(new uint8_t[kRecvChunk]);
        now = NowUs();
        rng ^= uint64_t(now) * 0x2545F4914F6CDD1Dull;
        if (!rng) rng = 1;
        if (!crypto.Open()) { Fatal(Reason::Internal); return; }

        if (host) {
            uint8_t sid[4];
            const int64_t t0 = NowUs();
            if (!Crypto::Random(salt, sizeof salt) || !Crypto::Random(sid, sizeof sid) || !crypto.DeriveKey(password, salt, key)) {
                Fatal(Reason::Internal);
                return;
            }
            SecureZeroMemory(password.data(), password.size());
            password.clear();
            sessionId = Get32(sid);
            keyReady = true;
            now = NowUs();
            st.keyDeriveMs = uint32_t((now - t0) / 1000);
            PushEvent(NetEventKind::ListenerOpened, 0, 0, boundPort, 0, 0, 0, nullptr, 0);
            Log(0, "net: session open, listening on port %u, up to %d players", unsigned(boundPort), maxPlayers);
        } else {
            cphase = CPhase::Resolve;
        }

        for (;;) {
            now = NowUs();
            if (stop.load() && !shutdownBegun) {
                TakeShared();      // what Send() queued before Shutdown() still goes out
                BeginShutdown();
            }
            if (shutdownBegun && (conns.empty() || now >= shutdownDeadline)) break;

            const int64_t stall = stallUntil.load(std::memory_order_relaxed);
            if (stall > now && !shutdownBegun) {
                // Playing dead for a test: sockets stay open, nothing is read, written or timed.
                int64_t ms = (stall - now) / 1000 + 1;
                if (ms > 50) ms = 50;
                WaitForSingleObject(hWake, DWORD(ms));
                continue;
            }

            WSAResetEvent(hSock);
            moreWork = false;
            TakeShared();
            if (host) AcceptAll(); else ClientStep();
            for (size_t i = 0; i < conns.size(); ++i) {
                Conn& c = *conns[i];
                if (c.dead) continue;
                ServiceRecv(c);
                if (evBatch.size() >= 256) FlushEvents();
            }
            now = NowUs();
            for (size_t i = 0; i < conns.size(); ++i) {
                Conn& c = *conns[i];
                if (c.dead) continue;
                PumpFiles(c);
                FlushSend(c);
            }
            Timers();
            if (host) { ExpireSlots(); UpdateListener(); }
            Reap();
            FlushEvents();
            PublishStats();
            Wait();
        }

        for (auto& c : conns)
            if (c->s != INVALID_SOCKET) { closesocket(c->s); c->s = INVALID_SOCKET; }
        conns.clear();
        cconn = nullptr;
        FlushEvents();
        statsDirty = true;
        PublishStats();
    }

    static unsigned __stdcall ThreadMain(void* p)
    {
        Impl* m = static_cast<Impl*>(p);
        try {
            m->Run();
        } catch (...) {
            // Out of memory somewhere on this thread: give the sockets back and say so.
            for (auto& c : m->conns)
                if (c && c->s != INVALID_SOCKET) { closesocket(c->s); c->s = INVALID_SOCKET; }
            m->Fatal(Reason::Internal);
        }
        for (int i = 0; i < kMaxPlayers; ++i) m->slotGen[i].store(0);
        m->listening.store(false);
        m->running.store(false);
        if (m->life.exchange(LifeThreadDone) == LifeOrphaned) {
            // Shutdown() gave up waiting (the thread sat in a name lookup): nobody else owns this state.
            m->conns.clear();
            m->CloseHandles();
            delete m;
        }
        return 0;
    }

    NetResult Start()
    {
        stop.store(false);
        running.store(true);
        life.store(LifeRunning);
        const uintptr_t h = _beginthreadex(nullptr, 0, &Impl::ThreadMain, this, 0, nullptr);
        if (!h) {
            running.store(false);
            life.store(LifeIdle);
            return NetResult::SystemError;
        }
        hThread = reinterpret_cast<HANDLE>(h);
        return NetResult::Ok;
    }

    NetResult Enqueue(Cmd c)
    {
        if (!running.load()) return NetResult::BadState;
        {
            std::lock_guard<std::mutex> lk(mx);
            cmdq.push_back(c);
        }
        SetEvent(hWake);
        return NetResult::Ok;
    }
};

// =====================================================================================================
// The public interface (game thread)
// =====================================================================================================

Net::Net() noexcept : m_(new (std::nothrow) Impl()) {}

Net::~Net()
{
    Shutdown(0);
    delete m_;
    m_ = nullptr;
}

NetResult Net::SetTypeRules(const NetTypeRule* rules, size_t count) noexcept
{
    if (!m_) return NetResult::NoMemory;
    if (m_->hThread) return NetResult::BadState;
    if (count && !rules) return NetResult::InvalidArg;
    NetTypeRule table[256] = {};
    for (size_t i = 0; i < count; ++i) {
        const NetTypeRule& r = rules[i];
        if (r.type < kFirstAppType || !(r.flags & (kNetFromClient | kNetFromHost))) return NetResult::InvalidArg;
        if (r.minLen > r.maxLen || r.maxLen > kMaxPayload) return NetResult::InvalidArg;
        if ((r.flags & kNetWindowed) && r.minLen < kWindowedHeader) return NetResult::InvalidArg;
        if ((r.flags & kNetStamp) && r.stampOffset >= r.minLen) return NetResult::InvalidArg;
        if ((r.flags & kNetRelay) && (r.flags & (kNetFromClient | kNetFromHost)) != (kNetFromClient | kNetFromHost)) return NetResult::InvalidArg;
        if ((r.flags & kNetStamp) && !(r.flags & kNetFromClient)) return NetResult::InvalidArg;
        if ((r.flags & kNetStamp) && (r.flags & kNetWindowed) && r.stampOffset < kWindowedHeader) return NetResult::InvalidArg;
        if (table[r.type].flags) return NetResult::InvalidArg;      // the same type twice
        table[r.type] = r;
    }
    std::memcpy(m_->rules, table, sizeof table);
    return NetResult::Ok;
}

NetResult Net::SetFileRules(const NetFileRule* rules, size_t count) noexcept
{
    if (!m_) return NetResult::NoMemory;
    if (m_->hThread) return NetResult::BadState;
    if (count > kMaxFileRules || (count && !rules)) return NetResult::InvalidArg;
    for (size_t i = 0; i < count; ++i) {
        const NetFileRule& r = rules[i];
        if (!(r.flags & (kNetFileFromHost | kNetFileFromClient)) || r.magicLen > sizeof r.magic) return NetResult::InvalidArg;
        if (r.minSize < 1 || r.minSize > r.maxSize || r.maxSize > kMaxFileSize || r.minSize < r.magicLen) return NetResult::InvalidArg;
        for (size_t k = 0; k < i; ++k)
            if (rules[k].kind == r.kind) return NetResult::InvalidArg;
    }
    for (size_t i = 0; i < count; ++i) m_->fileRules[i] = rules[i];
    m_->nFileRules = count;
    return NetResult::Ok;
}

NetResult Net::Host(const NetConfig& cfg) noexcept
{
    try {
        if (!m_) return NetResult::NoMemory;
        Impl& m = *m_;
        if (m.hThread) return NetResult::BadState;
        if (cfg.maxPlayers < 2 || cfg.maxPlayers > kMaxPlayers) return NetResult::InvalidArg;
        if (!cfg.allowElevated && ProcessElevated()) return NetResult::Elevated;
        m.ApplyConfig(cfg, true);
        WSADATA wd;
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return NetResult::SystemError;
        m.wsaUp = true;
        NetResult r = m.PrepareBind(cfg.bind);
        if (r == NetResult::Ok && !m.CreateHandles()) r = NetResult::SystemError;
        int err = 0;
        m.boundPort = 0;
        if (r == NetResult::Ok && !m.OpenListener(err)) {
            m.Log(2, "net: cannot listen on port %u (error %d)", unsigned(cfg.port), err);
            r = NetResult::SystemError;
        }
        if (r == NetResult::Ok) r = m.Start();
        if (r != NetResult::Ok) m.CloseHandles();
        return r;
    } catch (...) {
        return NetResult::NoMemory;
    }
}

NetResult Net::Join(const NetConfig& cfg) noexcept
{
    try {
        if (!m_) return NetResult::NoMemory;
        Impl& m = *m_;
        if (m.hThread) return NetResult::BadState;
        if (!cfg.address || !*cfg.address || cfg.port == 0) return NetResult::InvalidArg;
        if (!cfg.allowElevated && ProcessElevated()) return NetResult::Elevated;
        m.ApplyConfig(cfg, false);
        WSADATA wd;
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return NetResult::SystemError;
        m.wsaUp = true;
        NetResult r = m.CreateHandles() ? NetResult::Ok : NetResult::SystemError;
        if (r == NetResult::Ok) r = m.Start();
        if (r != NetResult::Ok) m.CloseHandles();
        return r;
    } catch (...) {
        return NetResult::NoMemory;
    }
}

void Net::Shutdown(uint32_t flushMs) noexcept
{
    try {
        Impl* m = m_;
        if (!m || !m->hThread) return;
        m->flushMs.store(flushMs);
        m->stop.store(true);
        SetEvent(m->hWake);
        Impl* fresh = new (std::nothrow) Impl();
        if (fresh) fresh->CopyRulesFrom(*m);
        if (WaitForSingleObject(m->hThread, flushMs + 5000) != WAIT_OBJECT_0) {
            // Stuck in a system call (name lookup). Leave the thread its state; it frees it when it ends.
            if (m->life.exchange(LifeOrphaned) != LifeThreadDone) {
                m_ = fresh;
                return;
            }
        }
        m->CloseHandles();
        delete m;
        m_ = fresh;
    } catch (...) {
    }
}

bool Net::Running() const noexcept { return m_ && m_->running.load(); }

bool Net::ReturnTicket(uint8_t& slot, uint8_t token[16]) const noexcept
{
    slot = 0;
    if (!m_ || !token) return false;
    try {
        std::lock_guard<std::mutex> lk(m_->statMx);
        if (!m_->pubTicket) return false;
        slot = m_->pubTicketSlot;
        std::memcpy(token, m_->pubTicketToken, 16);
        return true;
    } catch (...) {
        return false;
    }
}
bool Net::IsHost() const noexcept { return m_ && m_->host; }
uint16_t Net::ListenPort() const noexcept { return m_ ? m_->listenPort.load() : uint16_t(0); }
bool Net::Listening() const noexcept { return m_ && m_->listening.load(); }

bool Net::Poll(NetEvent& ev) noexcept
{
    try {
        if (!m_) return false;
        Impl& m = *m_;
        for (;;) {
            {
                std::lock_guard<std::mutex> lk(m.mx);
                if (m.inq.empty()) return false;
                ev = std::move(m.inq.front());
                m.inq.pop_front();
            }
            const int idx = m.host ? int(ev.slot) : 0;
            switch (ev.kind) {
            case NetEventKind::PeerJoined:
            case NetEventKind::PeerRestored:
            case NetEventKind::Joined:
            case NetEventKind::LinkRestored:
                if (idx >= 0 && idx < kMaxPlayers) m.ackGen[idx] = ev.gen;      // from now on Send() means this connection
                break;
            case NetEventKind::Message: {
                if (idx < 0 || idx >= kMaxPlayers) continue;
                m.inCount[idx].fetch_sub(1, std::memory_order_relaxed);
                m.inBytes[idx].fetch_sub(int32_t(ev.data.size()), std::memory_order_relaxed);
                if (ev.gen && m.poisonGen[idx] == ev.gen) continue;            // this connection was already condemned here
                const NetTypeRule& r = m.rules[ev.type];
                if (r.flags & kNetWindowed) {
                    // In the order of the stream, against the window the game thread has set by now.
                    bool stale = false;
                    const ProtoErr e = ev.data.size() >= kWindowedHeader ? m.CheckWindowed(ev.data.data(), stale) : ProtoErr::BadSize;
                    if (e != ProtoErr::None) {
                        m.poisonGen[idx] = ev.gen;
                        Cmd c;
                        c.t = Cmd::Poison; c.slot = idx; c.gen = ev.gen; c.arg = uint8_t(e);
                        m.Enqueue(c);
                        continue;
                    }
                    if (stale) { m.staleAtPoll.fetch_add(1, std::memory_order_relaxed); continue; }
                }
                break;
            }
            case NetEventKind::FileReceived:
                if (idx < 0 || idx >= kMaxPlayers) continue;
                m.inFiles[idx].fetch_sub(1, std::memory_order_relaxed);
                if (ev.gen && m.poisonGen[idx] == ev.gen) continue;
                break;
            default:
                break;
            }
            return true;
        }
    } catch (...) {
        return false;
    }
}

NetResult Net::Send(int slot, uint8_t type, const void* data, size_t len) noexcept
{
    try {
        if (!m_ || !m_->running.load(std::memory_order_relaxed)) return NetResult::BadState;
        Impl& m = *m_;
        if (type < kFirstAppType || (len && !data)) return NetResult::InvalidArg;
        const NetTypeRule& r = m.rules[type];
        if (!(r.flags & (m.host ? kNetFromHost : kNetFromClient))) return NetResult::InvalidArg;
        if (len > kMaxPayload) return NetResult::TooLarge;
        if (len < r.minLen || len > r.maxLen) return NetResult::InvalidArg;

        OutItem it;
        const size_t wire = kFrameHeader + len;
        if (m.host) {
            if (slot != kNetAll && (slot < 1 || slot >= kMaxPlayers)) return NetResult::InvalidArg;
            for (int i = 1; i < kMaxPlayers; ++i) {
                if (slot != kNetAll && slot != i) continue;
                const uint32_t g = m.slotGen[i].load(std::memory_order_relaxed);
                if (!g || g != m.ackGen[i]) continue;
                it.mask |= uint8_t(1u << i);
                it.gens[i] = g;
            }
        } else {
            const uint32_t g = m.slotGen[0].load(std::memory_order_relaxed);
            if (g && g == m.ackGen[0]) { it.mask = 1; it.gens[0] = g; }
        }
        if (!it.mask) return (m.host && slot == kNetAll) ? NetResult::Ok : NetResult::NotConnected;
        for (int i = 0; i < kMaxPlayers; ++i) {
            if (!(it.mask & (1u << i))) continue;
            if (uint32_t(m.outBytes[i].load(std::memory_order_relaxed)) + wire > m.lim.maxSendQueueBytes ||
                uint32_t(m.outCount[i].load(std::memory_order_relaxed)) >= m.lim.maxSendQueueMsgs)
                return NetResult::QueueFull;
        }
        it.bytes.resize(wire);
        PutHeader(it.bytes.data(), type, len);
        if (len) std::memcpy(it.bytes.data() + kFrameHeader, data, len);
        it.t = m.NowUs();
        for (int i = 0; i < kMaxPlayers; ++i) {
            if (!(it.mask & (1u << i))) continue;
            m.outBytes[i].fetch_add(int32_t(wire), std::memory_order_relaxed);
            m.outCount[i].fetch_add(1, std::memory_order_relaxed);
        }
        {
            std::lock_guard<std::mutex> lk(m.mx);
            m.outq.push_back(std::move(it));
        }
        SetEvent(m.hWake);
        return NetResult::Ok;
    } catch (...) {
        return NetResult::NoMemory;
    }
}

NetResult Net::SendFile(int slot, uint8_t kind, uint32_t tag0, uint32_t tag1, const void* data, size_t len) noexcept
{
    try {
        if (!m_ || !m_->running.load(std::memory_order_relaxed)) return NetResult::BadState;
        Impl& m = *m_;
        const NetFileRule* r = m.FindFileRule(kind);
        if (!r || !data || !(r->flags & (m.host ? kNetFileFromHost : kNetFileFromClient))) return NetResult::InvalidArg;
        if (len > kMaxFileSize || len > r->maxSize) return NetResult::TooLarge;
        if (len == 0 || len < r->minSize) return NetResult::InvalidArg;
        if (r->magicLen && std::memcmp(data, r->magic, r->magicLen) != 0) return NetResult::InvalidArg;

        OutItem it;
        it.isFile = true;
        it.kind = kind;
        it.tag0 = tag0;
        it.tag1 = tag1;
        if (m.host) {
            if (slot != kNetAll && (slot < 1 || slot >= kMaxPlayers)) return NetResult::InvalidArg;
            for (int i = 1; i < kMaxPlayers; ++i) {
                if (slot != kNetAll && slot != i) continue;
                const uint32_t g = m.slotGen[i].load(std::memory_order_relaxed);
                if (!g || g != m.ackGen[i]) continue;
                it.mask |= uint8_t(1u << i);
                it.gens[i] = g;
            }
        } else {
            const uint32_t g = m.slotGen[0].load(std::memory_order_relaxed);
            if (g && g == m.ackGen[0]) { it.mask = 1; it.gens[0] = g; }
        }
        if (!it.mask) return (m.host && slot == kNetAll) ? NetResult::Ok : NetResult::NotConnected;
        for (int i = 0; i < kMaxPlayers; ++i)
            if ((it.mask & (1u << i)) && m.fileJobs[i].load(std::memory_order_relaxed) >= kMaxFileJobs) return NetResult::Busy;
        const uint8_t* p = static_cast<const uint8_t*>(data);
        it.file = std::make_shared<const std::vector<uint8_t>>(p, p + len);
        it.t = m.NowUs();
        for (int i = 0; i < kMaxPlayers; ++i)
            if (it.mask & (1u << i)) m.fileJobs[i].fetch_add(1, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> lk(m.mx);
            m.outq.push_back(std::move(it));
        }
        SetEvent(m.hWake);
        return NetResult::Ok;
    } catch (...) {
        return NetResult::NoMemory;
    }
}

void Net::SetFrameWindow(uint16_t epoch, uint32_t first, uint16_t span) noexcept
{
    if (!m_) return;
    m_->window.store((uint64_t(epoch) << 48) | (uint64_t(span) << 32) | uint64_t(first), std::memory_order_release);
    m_->windowSet.store(true, std::memory_order_release);
}

void Net::ClearFrameWindow() noexcept
{
    if (m_) m_->windowSet.store(false, std::memory_order_release);
}

NetResult Net::SetAccepting(bool open) noexcept
{
    try {
        if (!m_ || !m_->host) return NetResult::BadState;
        Cmd c;
        c.t = Cmd::Accepting;
        c.arg = open ? 1 : 0;
        return m_->Enqueue(c);
    } catch (...) {
        return NetResult::NoMemory;
    }
}

NetResult Net::DropPeer(int slot, uint8_t detail) noexcept
{
    try {
        if (!m_ || !m_->host) return NetResult::BadState;
        if (slot < 1 || slot >= kMaxPlayers) return NetResult::InvalidArg;
        Cmd c;
        c.t = Cmd::DropPeer;
        c.slot = slot;
        c.arg = detail;
        return m_->Enqueue(c);
    } catch (...) {
        return NetResult::NoMemory;
    }
}

NetResult Net::ResetAttemptLimits() noexcept
{
    try {
        if (!m_ || !m_->host) return NetResult::BadState;
        Cmd c;
        c.t = Cmd::ResetLimits;
        return m_->Enqueue(c);
    } catch (...) {
        return NetResult::NoMemory;
    }
}

void Net::GetStats(NetStats& out) const noexcept
{
    out = NetStats{};
    if (!m_) return;
    try {
        std::lock_guard<std::mutex> lk(m_->statMx);
        out = m_->pubStats;
    } catch (...) {
    }
}

bool Net::GetPeerStats(int slot, NetPeerStats& out) const noexcept
{
    out = NetPeerStats{};
    if (!m_) return false;
    const int idx = m_->host ? slot : 0;
    if (idx < 0 || idx >= kMaxPlayers) return false;
    int64_t last = 0;
    try {
        std::lock_guard<std::mutex> lk(m_->statMx);
        out = m_->pubPeer[idx];
        last = m_->pubLastRecv[idx];
    } catch (...) {
        return false;
    }
    const int32_t qb = m_->outBytes[idx].load(std::memory_order_relaxed);
    const int32_t qc = m_->outCount[idx].load(std::memory_order_relaxed);
    out.sendQueueBytes = qb > 0 ? uint32_t(qb) : 0;
    out.sendQueueMsgs = qc > 0 ? uint32_t(qc) : 0;
    if (last) {
        const int64_t age = m_->NowUs() - last;
        out.lastRecvAgeMs = age > 0 ? uint32_t(age / 1000) : 0;
    }
    return true;
}

void Net::SetSimLag(uint32_t meanMs, uint32_t jitterMs) noexcept
{
    if (!m_) return;
    if (jitterMs > meanMs) jitterMs = meanMs;
    m_->simLag.store((uint64_t(meanMs) << 32) | jitterMs, std::memory_order_relaxed);
}

void Net::DebugKillLink(int slot) noexcept
{
    try {
        if (!m_) return;
        Cmd c;
        c.t = Cmd::KillLink;
        c.slot = slot;
        m_->Enqueue(c);
    } catch (...) {
    }
}

NetResult Net::DebugSendRaw(int slot, const void* data, size_t len) noexcept
{
    try {
        if (!m_ || !m_->running.load(std::memory_order_relaxed)) return NetResult::BadState;
        Impl& m = *m_;
        if (!len || !data) return NetResult::InvalidArg;
        if (len > (1u << 20)) return NetResult::TooLarge;
        OutItem it;
        if (m.host) {
            if (slot < 1 || slot >= kMaxPlayers) return NetResult::InvalidArg;
            const uint32_t g = m.slotGen[slot].load(std::memory_order_relaxed);
            if (g && g == m.ackGen[slot]) { it.mask = uint8_t(1u << slot); it.gens[slot] = g; }
        } else {
            const uint32_t g = m.slotGen[0].load(std::memory_order_relaxed);
            if (g && g == m.ackGen[0]) { it.mask = 1; it.gens[0] = g; }
        }
        if (!it.mask) return NetResult::NotConnected;
        const uint8_t* p = static_cast<const uint8_t*>(data);
        it.bytes.assign(p, p + len);
        it.t = m.NowUs();
        for (int i = 0; i < kMaxPlayers; ++i) {
            if (!(it.mask & (1u << i))) continue;
            m.outBytes[i].fetch_add(int32_t(len), std::memory_order_relaxed);
            m.outCount[i].fetch_add(1, std::memory_order_relaxed);
        }
        {
            std::lock_guard<std::mutex> lk(m.mx);
            m.outq.push_back(std::move(it));
        }
        SetEvent(m.hWake);
        return NetResult::Ok;
    } catch (...) {
        return NetResult::NoMemory;
    }
}

void Net::DebugStall(uint32_t ms) noexcept
{
    if (!m_) return;
    m_->stallUntil.store(ms ? m_->NowUs() + int64_t(ms) * 1000 : 0, std::memory_order_relaxed);
    if (m_->hWake) SetEvent(m_->hWake);
}

bool Net::ProcessElevated() noexcept
{
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return true;     // cannot tell: assume the worse
    TOKEN_ELEVATION el{};
    DWORD n = 0;
    const BOOL ok = GetTokenInformation(tok, TokenElevation, &el, sizeof el, &n);
    CloseHandle(tok);
    return !ok || el.TokenIsElevated != 0;
}

bool Net::IsLoopbackAddress(const char* numericAddress) noexcept
{
    if (!numericAddress || !*numericAddress) return false;
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return false;
    bool loop = false;
    addrinfo hints{};
    hints.ai_flags = AI_NUMERICHOST;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(numericAddress, nullptr, &hints, &res) == 0 && res) {
        AddrKey k;
        DescribeAddr(res->ai_addr, int(res->ai_addrlen), k, loop, nullptr, 0);
        freeaddrinfo(res);
    }
    WSACleanup();
    return loop;
}

bool Net::SaveBuffer(const wchar_t* path, const void* data, size_t size) noexcept
{
    try {
        if (!path || !*path || (size && !data)) return false;
        std::wstring tmp(path);
        tmp += L".part";
        HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        const uint8_t* p = static_cast<const uint8_t*>(data);
        bool ok = true;
        size_t left = size;
        while (ok && left) {
            const DWORD part = left > (1u << 20) ? (1u << 20) : DWORD(left);
            DWORD done = 0;
            ok = WriteFile(h, p, part, &done, nullptr) && done == part;
            p += part;
            left -= part;
        }
        ok = CloseHandle(h) && ok;
        if (ok) ok = MoveFileExW(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING) != 0;
        if (!ok) DeleteFileW(tmp.c_str());
        return ok;
    } catch (...) {
        return false;
    }
}

const char* Net::ResultText(NetResult r) noexcept
{
    switch (r) {
    case NetResult::Ok:               return "Ok";
    case NetResult::InvalidArg:       return "InvalidArg";
    case NetResult::BadState:         return "BadState";
    case NetResult::NotConnected:     return "NotConnected";
    case NetResult::QueueFull:        return "QueueFull";
    case NetResult::TooLarge:         return "TooLarge";
    case NetResult::Busy:             return "Busy";
    case NetResult::PasswordRequired: return "PasswordRequired";
    case NetResult::BindRefused:      return "BindRefused";
    case NetResult::Elevated:         return "Elevated";
    case NetResult::SystemError:      return "SystemError";
    case NetResult::NoMemory:         return "NoMemory";
    }
    return "?";
}

const char* Net::ReasonText(NetReason r) noexcept
{
    switch (r) {
    case Reason::None:             return "None";
    case Reason::Leaving:          return "Leaving";
    case Reason::Kicked:           return "Kicked";
    case Reason::Protocol:         return "Protocol";
    case Reason::Version:          return "Version";
    case Reason::Full:             return "Full";
    case Reason::Closed:           return "Closed";
    case Reason::BadToken:         return "BadToken";
    case Reason::Format:           return "Format";
    case Reason::Replaced:         return "Replaced";
    case Reason::Overflow:         return "Overflow";
    case Reason::Timeout:          return "Timeout";
    case Reason::Reset:            return "Reset";
    case Reason::SocketError:      return "SocketError";
    case Reason::ConnectFailed:    return "ConnectFailed";
    case Reason::AuthFailed:       return "AuthFailed";
    case Reason::HostAuthFailed:   return "HostAuthFailed";
    case Reason::NotCoop:          return "NotCoop";
    case Reason::NotLoopback:      return "NotLoopback";
    case Reason::PasswordRequired: return "PasswordRequired";
    case Reason::ReturnWindowOver: return "ReturnWindowOver";
    case Reason::Resolve:          return "Resolve";
    case Reason::BadAttempts:      return "BadAttempts";
    case Reason::SessionFull:      return "SessionFull";
    case Reason::HostClosed:       return "HostClosed";
    case Reason::ListenFailed:     return "ListenFailed";
    case Reason::Shutdown:         return "Shutdown";
    case Reason::Internal:         return "Internal";
    }
    return "?";
}

const char* Net::ProtoErrText(NetProtoErr e) noexcept
{
    switch (e) {
    case ProtoErr::None:         return "None";
    case ProtoErr::BadLength:    return "BadLength";
    case ProtoErr::UnknownType:  return "UnknownType";
    case ProtoErr::BadSize:      return "BadSize";
    case ProtoErr::BadState:     return "BadState";
    case ProtoErr::Direction:    return "Direction";
    case ProtoErr::FileKind:     return "FileKind";
    case ProtoErr::FileSize:     return "FileSize";
    case ProtoErr::FileOrder:    return "FileOrder";
    case ProtoErr::FileCrc:      return "FileCrc";
    case ProtoErr::FileMagic:    return "FileMagic";
    case ProtoErr::FrameOld:     return "FrameOld";
    case ProtoErr::FrameFar:     return "FrameFar";
    case ProtoErr::FrameEpoch:   return "FrameEpoch";
    case ProtoErr::WindowClosed: return "WindowClosed";
    }
    return "?";
}

} // namespace Coop

#endif // SHERWOODFIX_COOP
