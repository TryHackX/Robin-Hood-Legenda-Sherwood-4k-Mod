// net_test.cpp - WP-02: the co-op transport (src\coop\coop_net.*) on loopback, criterion A0.4
// (docs\COOP_PLAN.md 6.2, 7). Notes and results: docs\coop\WP-02.md.
//
// One process plays every side. A host Net and up to four client Nets are polled from this thread (the
// "game thread" of each of them); raw sockets play what a hostile peer would send. Only 127.0.0.x is
// used: nothing listens anywhere else, so Windows Firewall never asks.
//
//   net_test.exe [--quick] [--seed N] [--out DIR] [--only T3,T5]
//
// Output: DIR\net_test_result.txt (verdicts and measurements), DIR\net_test_log.txt (transport log),
// DIR\recv_1mb.bin (the received file, under a name this side chose). DIR defaults to the folder above
// the one holding the exe (tools\out\coop\ut_net).

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include "coop_net.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

using namespace Coop;
namespace NP = Coop::NetProto;

// =====================================================================================================
// time, output
// =====================================================================================================

static int64_t g_qpf = 1;
static HANDLE  g_timer = nullptr;

static int64_t NowUs()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (t.QuadPart / g_qpf) * 1000000 + (t.QuadPart % g_qpf) * 1000000 / g_qpf;
}

static void SleepMs(DWORD ms)
{
    if (g_timer) {
        LARGE_INTEGER d;
        d.QuadPart = -int64_t(ms) * 10000;
        if (SetWaitableTimer(g_timer, &d, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(g_timer, INFINITE);
            return;
        }
    }
    Sleep(ms);
}

static FILE*      g_out = nullptr;
static FILE*      g_log = nullptr;
static std::mutex g_logMx;
static std::string g_outDir;
static bool       g_quick = false;
static bool       g_allowElev = false;
static std::mt19937_64 g_rng;

static void Out(const char* fmt, ...)
{
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    fputs(buf, stdout);
    fflush(stdout);
    if (g_out) { fputs(buf, g_out); fflush(g_out); }
}

struct TestRec {
    const char* id;
    const char* title;
    int checks = 0, fails = 0;
    double secs = 0;
};
static TestRec* g_cur = nullptr;

static bool Check(bool ok, const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    if (g_cur) { ++g_cur->checks; if (!ok) ++g_cur->fails; }
    Out("    %s %s\n", ok ? "ok  " : "FAIL", buf);
    return ok;
}

static void Note(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    Out("    .    %s\n", buf);
}

static uint32_t Rnd(uint32_t n) { return n ? uint32_t(g_rng() % n) : 0; }

static void RndBytes(uint8_t* p, size_t n)
{
    size_t i = 0;
    for (; i + 8 <= n; i += 8) { const uint64_t v = g_rng(); std::memcpy(p + i, &v, 8); }
    if (i < n) { const uint64_t v = g_rng(); std::memcpy(p + i, &v, n - i); }
}

static const char* RName(NetReason r) { return Net::ReasonText(r); }
static const char* EName(uint32_t e) { return Net::ProtoErrText(NetProtoErr(uint8_t(e))); }

// =====================================================================================================
// nodes: a Net plus what Poll() returned
// =====================================================================================================

struct Node;
static std::vector<Node*> g_nodes;

static void LogSink(void* ctx, int level, const char* text);

struct Node {
    std::string name;
    bool paused = false;
    uint32_t fatal = 0;
    std::vector<NetEvent> evs;     // everything but messages and files
    std::vector<NetEvent> msgs;    // messages when onMsg is not set
    std::vector<NetEvent> files;
    std::function<void(NetEvent&)> onMsg;
    Net net;                       // last member: destroyed (thread stopped) first

    explicit Node(const char* n) : name(n) { g_nodes.push_back(this); }
    ~Node()
    {
        net.Shutdown(0);
        g_nodes.erase(std::remove(g_nodes.begin(), g_nodes.end(), this), g_nodes.end());
    }
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    static inline int64_t maxPollUs = 0;     // the longest single Poll() call (game thread must not wait)

    void Pump()
    {
        if (paused) return;
        NetEvent e;
        for (;;) {
            const int64_t t0 = NowUs();
            const bool got = net.Poll(e);
            const int64_t dt = NowUs() - t0;
            if (dt > maxPollUs) maxPollUs = dt;
            if (!got) break;
            if (e.kind == NetEventKind::Message) {
                if (onMsg) onMsg(e); else msgs.push_back(std::move(e));
            } else if (e.kind == NetEventKind::FileReceived) {
                files.push_back(std::move(e));
            } else {
                if (e.kind == NetEventKind::Fatal) ++fatal;
                evs.push_back(std::move(e));
            }
        }
    }

    const NetEvent* Find(NetEventKind k, int slot = -1, int a = -1) const
    {
        for (const NetEvent& e : evs)
            if (e.kind == k && (slot < 0 || e.slot == slot) && (a < 0 || e.a == uint32_t(a))) return &e;
        return nullptr;
    }

    bool Take(NetEventKind k, int slot = -1, NetEvent* out = nullptr, int a = -1)
    {
        for (size_t i = 0; i < evs.size(); ++i) {
            const NetEvent& e = evs[i];
            if (e.kind == k && (slot < 0 || e.slot == slot) && (a < 0 || e.a == uint32_t(a))) {
                if (out) *out = e;
                evs.erase(evs.begin() + ptrdiff_t(i));
                return true;
            }
        }
        return false;
    }

    int CountK(NetEventKind k) const
    {
        int n = 0;
        for (const NetEvent& e : evs) n += e.kind == k;
        return n;
    }

    NetStats Stats() const { NetStats s; net.GetStats(s); return s; }
};

static void LogSink(void* ctx, int level, const char* text)
{
    std::lock_guard<std::mutex> lk(g_logMx);
    if (!g_log) return;
    const Node* n = static_cast<const Node*>(ctx);
    fprintf(g_log, "%11.3f %-10s %c %s\n", double(NowUs()) / 1e6, n ? n->name.c_str() : "?", "IWE"[level < 0 || level > 2 ? 2 : level], text);
}

static void LogMark(const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lk(g_logMx);
    if (g_log) { fprintf(g_log, "%11.3f ---------- %s\n", double(NowUs()) / 1e6, buf); fflush(g_log); }
}

static void PumpAll()
{
    for (size_t i = 0; i < g_nodes.size(); ++i) g_nodes[i]->Pump();
}

template <class F>
static bool WaitFor(F pred, DWORD timeoutMs)
{
    const int64_t end = NowUs() + int64_t(timeoutMs) * 1000;
    for (;;) {
        PumpAll();
        if (pred()) return true;
        if (NowUs() > end) return false;
        SleepMs(1);
    }
}

static void PumpFor(DWORD ms)
{
    WaitFor([] { return false; }, ms);
}

// =====================================================================================================
// the protocol of the tests (application types >= 0x20, file kinds)
// =====================================================================================================

enum : uint8_t { T_MSG = 0x20, T_INPUT = 0x21, T_HOSTONLY = 0x22, T_BIG = 0x23 };
constexpr size_t kInputHdr = 9;   // u16 epoch, u32 frame, u8 player (stamped by the host), u16 count

static const NetTypeRule kRules[] = {
    { T_MSG, kNetFromClient | kNetFromHost, 8, 1024, 0 },
    { T_INPUT, kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp | kNetRelay, uint16_t(kInputHdr), uint16_t(kInputHdr + 64 * 56), 6 },
    { T_HOSTONLY, kNetFromHost, 1, 64, 0 },
    { T_BIG, kNetFromClient | kNetFromHost, 1, uint16_t(NP::kMaxPayload), 0 },
};

enum : uint8_t { F_SAVE = 1, F_DATA = 2, F_TEST = 3 };

static void FileRules(NetFileRule (&r)[3])
{
    r[0] = NetFileRule{};
    r[0].kind = F_SAVE; r[0].flags = kNetFileFromHost; r[0].minSize = 64; r[0].maxSize = uint32_t(NP::kMaxFileSize);
    r[0].magicLen = 4; std::memcpy(r[0].magic, "GSHR", 4);
    r[1] = NetFileRule{};
    r[1].kind = F_DATA; r[1].flags = kNetFileFromHost | kNetFileFromClient; r[1].minSize = 1; r[1].maxSize = 2u << 20;
    r[2] = NetFileRule{};
    r[2].kind = F_TEST; r[2].flags = kNetFileFromHost | kNetFileFromClient; r[2].minSize = 8; r[2].maxSize = 65536;
    r[2].magicLen = 4; std::memcpy(r[2].magic, "SHT1", 4);
}

static bool Setup(Node& n)
{
    NetFileRule fr[3];
    FileRules(fr);
    return n.net.SetTypeRules(kRules, sizeof kRules / sizeof kRules[0]) == NetResult::Ok &&
           n.net.SetFileRules(fr, 3) == NetResult::Ok;
}

static const char* kPw = "sherwood-test-pass";

static NetConfig BaseCfg(Node& n, const NetLimits* lim)
{
    NetConfig c;
    c.password = kPw;
    c.loopbackOnly = true;
    c.allowElevated = g_allowElev;
    c.log = LogSink;
    c.logCtx = &n;
    if (lim) c.limits = *lim;
    return c;
}

static NetConfig HostCfg(Node& n, int maxPlayers, const NetLimits* lim = nullptr)
{
    NetConfig c = BaseCfg(n, lim);
    c.port = 0;
    c.bind = "127.0.0.1";
    c.maxPlayers = maxPlayers;
    return c;
}

static NetConfig JoinCfg(Node& n, uint16_t port, const NetLimits* lim = nullptr, const char* local = "", bool autoRe = true)
{
    NetConfig c = BaseCfg(n, lim);
    c.address = "127.0.0.1";
    c.port = port;
    c.localBind = local;
    c.autoReconnect = autoRe;
    return c;
}

static uint16_t StartHost(Node& h, const NetConfig& cfg)
{
    if (!Setup(h)) { Check(false, "%s: rules", h.name.c_str()); return 0; }
    const NetResult r = h.net.Host(cfg);
    if (!Check(r == NetResult::Ok, "%s: Host() -> %s", h.name.c_str(), Net::ResultText(r))) return 0;
    if (!Check(WaitFor([&] { return h.Find(NetEventKind::ListenerOpened) != nullptr; }, 5000), "%s: ListenerOpened", h.name.c_str())) return 0;
    h.Take(NetEventKind::ListenerOpened);
    return h.net.ListenPort();
}

// Joins and returns the player number, or < 0.
static int JoinOk(Node& h, Node& c, const NetConfig& cfg, DWORD timeoutMs = 10000)
{
    if (!Setup(c)) return -10;
    c.evs.clear();
    const NetResult r = c.net.Join(cfg);
    if (r != NetResult::Ok) { Note("%s: Join() -> %s", c.name.c_str(), Net::ResultText(r)); return -1; }
    if (!WaitFor([&] { return c.Find(NetEventKind::Joined) || c.Find(NetEventKind::JoinFailed); }, timeoutMs)) return -2;
    NetEvent je;
    if (!c.Take(NetEventKind::Joined, -1, &je)) {
        const NetEvent* f = c.Find(NetEventKind::JoinFailed);
        Note("%s: JoinFailed %s/%u", c.name.c_str(), f ? RName(NetReason(f->a)) : "?", f ? f->b : 0);
        return -3;
    }
    const int slot = je.slot;
    if (!WaitFor([&] { return h.Find(NetEventKind::PeerJoined, slot) != nullptr; }, 3000)) return -4;
    h.Take(NetEventKind::PeerJoined, slot);
    return slot;
}

// Join that must fail; returns the JoinFailed event (kind None on timeout).
static NetEvent JoinFail(Node& c, const NetConfig& cfg, DWORD timeoutMs = 12000)
{
    NetEvent out;
    Setup(c);
    c.evs.clear();
    if (c.net.Join(cfg) != NetResult::Ok) return out;
    WaitFor([&] { return c.Find(NetEventKind::Joined) || c.Find(NetEventKind::JoinFailed); }, timeoutMs);
    if (!c.Take(NetEventKind::JoinFailed, -1, &out) && c.Find(NetEventKind::Joined)) out.kind = NetEventKind::Joined;
    c.net.Shutdown(0);
    return out;
}

// ---- sequenced test messages ----

static uint8_t Pat(uint32_t seq, size_t i) { return uint8_t(seq * 31u + uint32_t(i) * 7u + (seq >> 8)); }
static size_t SeqSize(uint32_t seq) { return 16 + (seq * 13u) % 241u; }

static int64_t g_maxSendUs = 0;     // the longest single Send() call

static NetResult SendSeq(Node& n, int slot, uint32_t seq)
{
    uint8_t b[16 + 241];
    const size_t len = SeqSize(seq);
    const uint64_t t = uint64_t(NowUs());
    NP::Put32(b, seq);
    NP::Put32(b + 4, uint32_t(t));
    NP::Put32(b + 8, uint32_t(t >> 32));
    NP::Put16(b + 12, uint32_t(len));
    b[14] = b[15] = 0;
    for (size_t i = 16; i < len; ++i) b[i] = Pat(seq, i);
    const NetResult r = n.net.Send(slot, T_MSG, b, len);
    const int64_t dt = NowUs() - int64_t(t);
    if (dt > g_maxSendUs) g_maxSendUs = dt;
    return r;
}

struct SeqRx {
    uint32_t next = 0, got = 0, bad = 0, order = 0;
    std::vector<uint32_t> latUs;
    void On(const NetEvent& e)
    {
        if (e.type != T_MSG || e.data.size() < 16) { ++bad; return; }
        const uint8_t* p = e.data.data();
        const uint32_t seq = NP::Get32(p);
        const uint64_t t = uint64_t(NP::Get32(p + 4)) | (uint64_t(NP::Get32(p + 8)) << 32);
        if (NP::Get16(p + 12) != e.data.size() || e.data.size() != SeqSize(seq)) ++bad;
        for (size_t i = 16; i < e.data.size(); ++i)
            if (p[i] != Pat(seq, i)) { ++bad; break; }
        if (seq != next) ++order;
        next = seq + 1;
        ++got;
        latUs.push_back(uint32_t(NowUs() - int64_t(t)));
    }
};

struct LatStats { double minMs = 0, avgMs = 0, p50 = 0, p99 = 0, maxMs = 0; };
static LatStats Lat(std::vector<uint32_t> v)
{
    LatStats s;
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    double sum = 0;
    for (uint32_t x : v) sum += x;
    s.minMs = v.front() / 1000.0;
    s.maxMs = v.back() / 1000.0;
    s.avgMs = sum / double(v.size()) / 1000.0;
    s.p50 = v[v.size() / 2] / 1000.0;
    s.p99 = v[std::min(v.size() - 1, v.size() * 99 / 100)] / 1000.0;
    return s;
}

// Sends n messages from a to b and from b to a at the same time (as fast as the queues allow) and checks
// them. aSlot / bSlot: the slot each side sends to.
static bool Exchange(Node& a, int aSlot, Node& b, int bSlot, uint32_t n, DWORD timeoutMs, SeqRx& rxA, SeqRx& rxB, double* secs = nullptr)
{
    auto oldA = a.onMsg, oldB = b.onMsg;
    a.onMsg = [&](NetEvent& e) { rxA.On(e); };
    b.onMsg = [&](NetEvent& e) { rxB.On(e); };
    uint32_t sa = 0, sb = 0;
    uint32_t errs = 0;
    const int64_t t0 = NowUs(), end = t0 + int64_t(timeoutMs) * 1000;
    while ((rxA.got < n || rxB.got < n) && NowUs() < end) {
        bool progress = false;
        for (int k = 0; k < 512 && sa < n; ++k) {
            const NetResult r = SendSeq(a, aSlot, sa);
            if (r == NetResult::QueueFull) break;
            if (r != NetResult::Ok) { ++errs; break; }
            ++sa; progress = true;
        }
        for (int k = 0; k < 512 && sb < n; ++k) {
            const NetResult r = SendSeq(b, bSlot, sb);
            if (r == NetResult::QueueFull) break;
            if (r != NetResult::Ok) { ++errs; break; }
            ++sb; progress = true;
        }
        const uint32_t before = rxA.got + rxB.got;
        PumpAll();
        if (rxA.got + rxB.got != before) progress = true;
        if (errs) break;
        if (!progress) SleepMs(1);
    }
    if (secs) *secs = double(NowUs() - t0) / 1e6;
    a.onMsg = oldA;
    b.onMsg = oldB;
    return errs == 0 && rxA.got == n && rxB.got == n && rxA.bad == 0 && rxB.bad == 0 && rxA.order == 0 && rxB.order == 0;
}

static bool QuickExchange(Node& a, int aSlot, Node& b, int bSlot, uint32_t n = 50)
{
    SeqRx ra, rb;
    return Exchange(a, aSlot, b, bSlot, n, 10000, ra, rb);
}

// =====================================================================================================
// raw sockets (the hostile peer) and the protocol's crypto, built from coop_proto_net.h alone
// =====================================================================================================

static void EnsureWsa()
{
    static bool up = false;
    if (!up) { WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd); up = true; }
}

struct Raw {
    SOCKET s = INVALID_SOCKET;
    int lastErr = 0;
    Raw() = default;
    Raw(const Raw&) = delete;
    Raw& operator=(const Raw&) = delete;
    ~Raw() { Close(); }
    void Close() { if (s != INVALID_SOCKET) { closesocket(s); s = INVALID_SOCKET; } }
    void Abort()
    {
        if (s == INVALID_SOCKET) return;
        linger l{ 1, 0 };
        setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&l), sizeof l);
        Close();
    }
    bool Connect(const char* local, uint16_t port)
    {
        EnsureWsa();
        Close();
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { lastErr = WSAGetLastError(); return false; }
        if (local && *local) {
            sockaddr_in la{};
            la.sin_family = AF_INET;
            inet_pton(AF_INET, local, &la.sin_addr);
            if (bind(s, reinterpret_cast<sockaddr*>(&la), sizeof la) != 0) { lastErr = WSAGetLastError(); Close(); return false; }
        }
        BOOL nd = TRUE;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nd), sizeof nd);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { lastErr = WSAGetLastError(); Close(); return false; }
        return true;
    }
    // > 0 bytes, 0 closed (FIN), -1 timeout, -2 reset / error
    int RecvSome(uint8_t* b, int n, DWORD ms)
    {
        if (s == INVALID_SOCKET) return -2;
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(s, &rs);
        timeval tv{ long(ms / 1000), long((ms % 1000) * 1000) };
        const int sr = select(0, &rs, nullptr, nullptr, &tv);
        if (sr == 0) return -1;
        if (sr < 0) { lastErr = WSAGetLastError(); return -2; }
        const int r = recv(s, reinterpret_cast<char*>(b), n, 0);
        if (r >= 0) return r;
        lastErr = WSAGetLastError();
        return -2;
    }
    int RecvExact(uint8_t* b, int n, DWORD ms)
    {
        int got = 0;
        const int64_t end = NowUs() + int64_t(ms) * 1000;
        while (got < n) {
            const int64_t left = (end - NowUs()) / 1000;
            if (left <= 0) return -1;
            const int r = RecvSome(b + got, n - got, DWORD(left));
            if (r <= 0) return r;
            got += r;
        }
        return n;
    }
    bool SendAll(const void* p, size_t n)
    {
        const char* c = static_cast<const char*>(p);
        while (n) {
            const int r = send(s, c, int(n), 0);
            if (r <= 0) { lastErr = WSAGetLastError(); return false; }
            c += r;
            n -= size_t(r);
        }
        return true;
    }
    // Waits for the peer to close: true = closed (FIN or reset); bytes = data that came before.
    bool WaitClose(DWORD ms, int& bytes)
    {
        bytes = 0;
        uint8_t b[4096];
        const int64_t end = NowUs() + int64_t(ms) * 1000;
        for (;;) {
            const int64_t left = (end - NowUs()) / 1000;
            if (left <= 0) return false;
            const int r = RecvSome(b, sizeof b, DWORD(left));
            if (r > 0) { bytes += r; continue; }
            if (r == -1) return false;
            return true;
        }
    }
};

struct RawListener {
    SOCKET s = INVALID_SOCKET;
    uint16_t port = 0;
    ~RawListener() { if (s != INVALID_SOCKET) closesocket(s); }
    bool Open()
    {
        EnsureWsa();
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);     // loopback only
        if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(s, 4) != 0) return false;
        int l = sizeof a;
        getsockname(s, reinterpret_cast<sockaddr*>(&a), &l);
        port = ntohs(a.sin_port);
        return true;
    }
    // Pumps the nodes while waiting (the client under test needs its Poll()).
    SOCKET Accept(DWORD ms)
    {
        const int64_t end = NowUs() + int64_t(ms) * 1000;
        while (NowUs() < end) {
            fd_set rs;
            FD_ZERO(&rs);
            FD_SET(s, &rs);
            timeval tv{ 0, 2000 };
            if (select(0, &rs, nullptr, nullptr, &tv) > 0) return accept(s, nullptr, nullptr);
            PumpAll();
        }
        return INVALID_SOCKET;
    }
};

struct TCrypto {
    BCRYPT_ALG_HANDLE h = nullptr;
    std::map<std::vector<uint8_t>, std::vector<uint8_t>> keyCache;
    ~TCrypto() { if (h) BCryptCloseAlgorithmProvider(h, 0); }
    bool Open()
    {
        return h || BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG));
    }
    void Hmac(const uint8_t* key, std::initializer_list<std::pair<const void*, size_t>> parts, uint8_t out[32])
    {
        BCRYPT_HASH_HANDLE hh = nullptr;
        BCryptCreateHash(h, &hh, nullptr, 0, const_cast<PUCHAR>(key), 32, 0);
        for (const auto& p : parts)
            if (p.second) BCryptHashData(hh, static_cast<PUCHAR>(const_cast<void*>(p.first)), ULONG(p.second), 0);
        BCryptFinishHash(hh, out, 32, 0);
        BCryptDestroyHash(hh);
    }
    // K = PBKDF2-HMAC-SHA-256(kLabelKey || password, kLabelSalt || salt, kPbkdf2Iterations)
    void Key(const char* pw, const uint8_t salt[16], uint8_t out[32])
    {
        std::vector<uint8_t> id(salt, salt + 16);
        id.insert(id.end(), pw, pw + std::strlen(pw));
        auto it = keyCache.find(id);
        if (it != keyCache.end()) { std::memcpy(out, it->second.data(), 32); return; }
        std::string p(NP::kLabelKey);
        p += pw;
        std::vector<uint8_t> s(NP::kLabelSalt, NP::kLabelSalt + sizeof(NP::kLabelSalt) - 1);
        s.insert(s.end(), salt, salt + 16);
        BCryptDeriveKeyPBKDF2(h, reinterpret_cast<PUCHAR>(p.data()), ULONG(p.size()), s.data(), ULONG(s.size()),
                              NP::kPbkdf2Iterations, out, 32, 0);
        keyCache[id] = std::vector<uint8_t>(out, out + 32);
    }
};
static TCrypto g_tc;

static size_t Len(const char* s) { return std::strlen(s); }

// A raw client: reads CHALLENGE, builds AUTH by hand.
struct RawClient {
    Raw r;
    uint8_t ch[NP::kChallengeWire] = {};
    uint8_t key[32] = {}, cn[16] = {};
    const uint8_t* salt() const { return ch + 11; }
    const uint8_t* hn() const { return ch + 27; }

    // false when no complete CHALLENGE came
    bool Start(const char* local, uint16_t port, DWORD ms = 3000)
    {
        if (!r.Connect(local, port)) return false;
        return r.RecvExact(ch, int(sizeof ch), ms) == int(sizeof ch);
    }
    bool ChallengeWellFormed() const
    {
        return NP::Get16(ch) == NP::kChallengeSize + 1 && ch[2] == NP::T_CHALLENGE && std::memcmp(ch + 3, NP::kMagic, 4) == 0 &&
               NP::Get16(ch + 7) == NP::kVersion && NP::Get16(ch + 9) == 0;
    }
    void Auth(uint8_t a[NP::kAuthWire], const char* pw, uint16_t version, uint8_t flags, uint8_t slot, const uint8_t* token, bool goodMac)
    {
        g_tc.Key(pw, salt(), key);
        RndBytes(cn, 16);
        std::memset(a, 0, NP::kAuthWire);
        NP::PutHeader(a, NP::T_AUTH, NP::kAuthSize);
        std::memcpy(a + 3, NP::kMagic, 4);
        NP::Put16(a + 7, version);
        a[9] = flags;
        a[10] = slot;
        std::memcpy(a + 11, cn, 16);
        if (token) {
            uint8_t m[32];
            g_tc.Hmac(key, { { NP::kLabelTokC, Len(NP::kLabelTokC) }, { hn(), 16 }, { cn, 16 } }, m);
            for (int i = 0; i < 16; ++i) a[27 + i] = uint8_t(token[i] ^ m[i]);
        }
        g_tc.Hmac(key, { { NP::kLabelAuth, Len(NP::kLabelAuth) }, { hn(), 16 }, { a, NP::kAuthMacOffset } }, a + NP::kAuthMacOffset);
        if (!goodMac) a[NP::kAuthMacOffset + 5] ^= 0x40;
    }
    bool OkMacValid(const uint8_t ok[NP::kAuthOkWire])
    {
        uint8_t m[32];
        g_tc.Hmac(key, { { NP::kLabelOk, Len(NP::kLabelOk) }, { hn(), 16 }, { cn, 16 }, { ok, NP::kAuthOkMacOffset } }, m);
        return std::memcmp(m, ok + NP::kAuthOkMacOffset, 32) == 0;
    }
};

// =====================================================================================================
// T0 environment, T1 policy
// =====================================================================================================

static bool g_wsBeforeHost = false;

static void T0_Env()
{
    g_wsBeforeHost = GetModuleHandleW(L"ws2_32.dll") != nullptr;
    const bool bcBefore = GetModuleHandleW(L"bcrypt.dll") != nullptr;
    auto h = std::make_unique<Node>("host0");
    const bool wsAfterCtor = GetModuleHandleW(L"ws2_32.dll") != nullptr;
    Check(!g_wsBeforeHost && !wsAfterCtor, "ws2_32.dll not loaded before the first Host() (delay-load; Net objects already constructed): before=%d after ctor=%d",
          int(g_wsBeforeHost), int(wsAfterCtor));
    Note("bcrypt.dll loaded at start: %s (delay-loaded in this exe; another system DLL may load it)", bcBefore ? "yes" : "no");
    const bool elev = Net::ProcessElevated();
    Note("process elevated: %s", elev ? "YES - the rest runs with allowElevated" : "no");
    Setup(*h);
    NetConfig c = HostCfg(*h, 2);
    c.allowElevated = false;
    const NetResult r = h->net.Host(c);
    if (elev) Check(r == NetResult::Elevated, "elevated process, allowElevated=0: Host() -> %s (want Elevated)", Net::ResultText(r));
    else Check(r == NetResult::Ok, "not elevated, allowElevated=0: Host() -> %s", Net::ResultText(r));
    g_allowElev = elev;
    if (r == NetResult::Ok) {
        Check(GetModuleHandleW(L"ws2_32.dll") != nullptr, "ws2_32.dll loaded on demand by Host()");
        WaitFor([&] { return h->Find(NetEventKind::ListenerOpened) != nullptr; }, 3000);
        Check(GetModuleHandleW(L"bcrypt.dll") != nullptr, "bcrypt.dll loaded on demand (by the network thread, key derivation)");
        NetStats s = h->Stats();
        Note("PBKDF2 (%u iterations) took %u ms", NP::kPbkdf2Iterations, s.keyDeriveMs);
        Check(h->net.Listening() && h->net.ListenPort() != 0, "listening on 127.0.0.1:%u", unsigned(h->net.ListenPort()));
    }
    h->net.Shutdown(200);
    Check(!h->net.Running() && !h->net.Listening(), "Shutdown(): thread stopped, listener closed");
}

static void T1_Policy()
{
    {
        Node h("host1");
        Setup(h);
        const char* refused[] = { "", "*", "0.0.0.0", "::", "localhost", "192.0.2.1" };
        for (const char* b : refused) {
            NetConfig c = HostCfg(h, 2);
            c.bind = b;
            const NetResult r = h.net.Host(c);
            Check(r == NetResult::BindRefused && !h.net.Listening() && !h.net.Running(),
                  "loopback-only, bind \"%s\" -> %s, nothing listens", b, Net::ResultText(r));
            if (r == NetResult::Ok) h.net.Shutdown(0);
        }
        NetConfig c6 = HostCfg(h, 2);
        c6.bind = "::1";
        const NetResult r6 = h.net.Host(c6);
        Check(r6 == NetResult::Ok || r6 == NetResult::SystemError, "bind \"::1\" -> %s (Ok, or SystemError without IPv6)", Net::ResultText(r6));
        h.net.Shutdown(0);
        NetConfig cbad = HostCfg(h, 5);
        Check(h.net.Host(cbad) == NetResult::InvalidArg, "maxPlayers 5 -> InvalidArg");
        cbad.maxPlayers = 1;
        Check(h.net.Host(cbad) == NetResult::InvalidArg, "maxPlayers 1 -> InvalidArg");
        uint8_t b8[8] = {};
        Check(h.net.Send(1, T_MSG, b8, 8) == NetResult::BadState, "Send() before Host() -> BadState");
    }
    {
        Node x("rules");
        NetTypeRule bad1[] = { { 0x10, kNetFromClient, 1, 8, 0 } };
        NetTypeRule bad2[] = { { 0x30, kNetFromClient, 9, 8, 0 } };
        NetTypeRule bad3[] = { { 0x30, kNetFromClient | kNetWindowed, 4, 8, 0 } };
        NetTypeRule bad4[] = { { 0x30, kNetFromHost | kNetStamp, 8, 8, 0 } };
        NetTypeRule bad5[] = { { 0x30, kNetFromClient | kNetRelay, 8, 8, 0 } };
        NetTypeRule bad6[] = { { 0x30, kNetFromClient, 1, 8, 0 }, { 0x30, kNetFromHost, 1, 8, 0 } };
        NetTypeRule bad7[] = { { 0x30, kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp, 8, 8, 2 } };
        NetTypeRule bad8[] = { { 0x30, 0, 1, 8, 0 } };
        int refused = 0;
        refused += x.net.SetTypeRules(bad1, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad2, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad3, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad4, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad5, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad6, 2) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad7, 1) == NetResult::InvalidArg;
        refused += x.net.SetTypeRules(bad8, 1) == NetResult::InvalidArg;
        Check(refused == 8, "8 bad type rules refused (type < 0x20, min > max, windowed < 6 B, stamp from host, one-way relay, duplicate, stamp in the window header, no direction): %d", refused);
        NetFileRule f[2];
        f[0] = NetFileRule{}; f[0].kind = 1; f[0].flags = kNetFileFromHost; f[0].maxSize = uint32_t(NP::kMaxFileSize) + 1;
        f[1] = NetFileRule{}; f[1].kind = 1; f[1].flags = kNetFileFromHost; f[1].maxSize = 100; f[1].magicLen = 9;
        Check(x.net.SetFileRules(&f[0], 1) == NetResult::InvalidArg && x.net.SetFileRules(&f[1], 1) == NetResult::InvalidArg,
              "file rules: size above 8 MB, magic longer than 8 B -> InvalidArg");
    }
    {
        Node c("client1");
        Setup(c);
        NetConfig cfg = JoinCfg(c, 28100);
        cfg.address = "192.0.2.1";      // TEST-NET-1: never contacted, refused by the policy before connect()
        const NetEvent e = JoinFail(c, cfg, 5000);
        Check(e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::NotLoopback,
              "loopback-only client, address 192.0.2.1 -> JoinFailed %s", e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "(none)");
    }
    {
        Node h("host1b"), c("client1b");
        const uint16_t port = StartHost(h, HostCfg(h, 2));
        NetConfig cfg = JoinCfg(c, port);
        cfg.address = "localhost";      // ::1 first (nobody there), then 127.0.0.1
        const int64_t t0 = NowUs();
        const int slot = JoinOk(h, c, cfg, 15000);
        Check(slot == 1, "join by name \"localhost\" (next address after a refused one): slot %d in %.0f ms", slot, double(NowUs() - t0) / 1000);
        if (slot == 1) {
            uint8_t b[NP::kMaxPayload + 1] = {};
            Check(c.net.Send(0, 0x30, b, 8) == NetResult::InvalidArg, "Send unregistered type -> InvalidArg");
            Check(c.net.Send(0, T_MSG, b, 7) == NetResult::InvalidArg, "Send T_MSG 7 B (min 8) -> InvalidArg");
            Check(c.net.Send(0, T_MSG, b, 1025) == NetResult::InvalidArg, "Send T_MSG 1025 B (max 1024) -> InvalidArg");
            Check(c.net.Send(0, T_BIG, b, NP::kMaxPayload + 1) == NetResult::TooLarge, "Send 32768 B payload -> TooLarge");
            Check(c.net.Send(0, T_HOSTONLY, b, 4) == NetResult::InvalidArg, "client sends a host-only type -> InvalidArg");
            Check(c.net.Send(0, 0x05, b, 8) == NetResult::InvalidArg, "Send a transport type -> InvalidArg");
            Check(h.net.Send(5, T_MSG, b, 8) == NetResult::InvalidArg, "host Send to slot 5 -> InvalidArg");
            Check(h.net.Send(2, T_MSG, b, 8) == NetResult::NotConnected, "host Send to an empty slot -> NotConnected");
            Check(c.net.Send(0, T_BIG, b, NP::kMaxPayload) == NetResult::Ok, "Send the largest payload (32767 B) -> Ok");
            Check(WaitFor([&] { return !h.msgs.empty(); }, 3000) && h.msgs[0].data.size() == NP::kMaxPayload, "largest payload arrives whole");
        }
    }
}

// =====================================================================================================
// T2 100 000 messages, lag 80 +- 30 ms, in order
// =====================================================================================================

static void T2_Stream()
{
    const uint32_t n = g_quick ? 20000 : 100000;
    Node h("host2"), c("client2");
    const uint16_t port = StartHost(h, HostCfg(h, 2));
    const int slot = JoinOk(h, c, JoinCfg(c, port));
    if (!Check(slot == 1, "client joined as player %d", slot)) return;
    h.net.SetSimLag(80, 30);
    c.net.SetSimLag(80, 30);
    LogMark("T2 stream of %u messages each way, lag 80+-30 on both sides", n);
    SeqRx rxH, rxC;
    double secs = 0;
    g_maxSendUs = 0;
    Node::maxPollUs = 0;
    const bool ok = Exchange(h, slot, c, 0, n, 300000, rxC, rxH, &secs);
    Note("longest single call on the game thread: Send() %.2f ms, Poll() %.2f ms", g_maxSendUs / 1000.0, Node::maxPollUs / 1000.0);
    Check(g_maxSendUs < 20000 && Node::maxPollUs < 20000, "Send() / Poll() never wait for the network (< 20 ms incl. scheduling)");
    // rxC: what the client got (from the host), rxH: what the host got
    Check(ok, "%u messages host->client and %u client->host: got %u / %u, corrupt %u / %u, out of order %u / %u",
          n, n, rxC.got, rxH.got, rxC.bad, rxH.bad, rxC.order, rxH.order);
    const LatStats a = Lat(rxC.latUs), b = Lat(rxH.latUs);
    Note("time %.1f s (%.0f messages/s each way)", secs, secs > 0 ? n / secs : 0.0);
    Note("one-way delay host->client: min %.1f avg %.1f p50 %.1f p99 %.1f max %.1f ms", a.minMs, a.avgMs, a.p50, a.p99, a.maxMs);
    Note("one-way delay client->host: min %.1f avg %.1f p50 %.1f p99 %.1f max %.1f ms", b.minMs, b.avgMs, b.p50, b.p99, b.maxMs);
    Check(a.minMs >= 49.5 && b.minMs >= 49.5, "no message faster than 80 - 30 ms (the lag is applied)");
    Check(a.p50 <= 140 && b.p50 <= 140, "median delay within the simulated range plus queueing (<= 140 ms)");
    NetPeerStats ps;
    h.net.GetPeerStats(slot, ps);
    Note("host sees RTT %u ms (avg %u), %u messages out, %u in, %llu / %llu bytes", ps.rttMs, ps.rttAvgMs, ps.msgsOut, ps.msgsIn,
         (unsigned long long)ps.bytesOut, (unsigned long long)ps.bytesIn);
    Check(ps.rttAvgMs >= 100 && ps.rttAvgMs <= 400, "ping RTT reflects the lag on both sides (100..400 ms): %u", ps.rttAvgMs);
    Check(!h.Find(NetEventKind::PeerLost) && !c.Find(NetEventKind::LinkLost) && h.fatal == 0 && c.fatal == 0, "no link lost, no fatal error");

    // At full speed every message waits for the slowest one before it (a TCP stream keeps its order),
    // so the delays above sit at the top of the range. At a game-like rate the jitter shows.
    {
        const uint32_t m = g_quick ? 100 : 300;
        SeqRx rx;
        c.onMsg = [&](NetEvent& e) { rx.On(e); };
        const int64_t t0 = NowUs();
        for (uint32_t i = 0; i < m; ++i) {
            SendSeq(h, slot, i);
            const int64_t next = t0 + int64_t(i + 1) * 30000;
            while (NowUs() < next) { PumpAll(); SleepMs(1); }
        }
        WaitFor([&] { return rx.got == m; }, 3000);
        const LatStats p = Lat(rx.latUs);
        Check(rx.got == m && rx.order == 0 && rx.bad == 0, "%u messages one every 30 ms (a game tick): all in order", m);
        Note("paced, host->client: min %.1f avg %.1f p50 %.1f p99 %.1f max %.1f ms", p.minMs, p.avgMs, p.p50, p.p99, p.maxMs);
        Check(p.minMs >= 49.5 && p.maxMs <= 140 && p.avgMs >= 70 && p.avgMs <= 105, "paced delays spread over 50..110 ms (+ a pass of the loop)");
        c.onMsg = nullptr;
    }
}

// =====================================================================================================
// T3 files
// =====================================================================================================

static std::vector<uint8_t> MakeFile(size_t n, const char* magic)
{
    std::vector<uint8_t> v(n);
    RndBytes(v.data(), n);
    if (magic) std::memcpy(v.data(), magic, std::strlen(magic));
    return v;
}

static bool ReadFileAll(const std::string& path, std::vector<uint8_t>& out)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(size_t(n));
    const size_t got = n ? fread(out.data(), 1, size_t(n), f) : 0;
    fclose(f);
    return got == size_t(n);
}

static void T3_Files()
{
    Node h("host3"), c("client3");
    const uint16_t port = StartHost(h, HostCfg(h, 2));
    const int slot = JoinOk(h, c, JoinCfg(c, port));
    if (!Check(slot == 1, "client joined")) return;
    h.net.SetSimLag(80, 30);
    c.net.SetSimLag(80, 30);

    // 1 MB host -> client with messages before and after it
    const std::vector<uint8_t> f1 = MakeFile(1u << 20, "GSHR");
    const uint32_t crc1 = NP::Crc32(0, f1.data(), f1.size());
    SeqRx rx;
    c.onMsg = [&](NetEvent& e) { rx.On(e); };
    uint32_t seq = 0;
    for (; seq < 100; ++seq) SendSeq(h, slot, seq);
    const int64_t t0 = NowUs();
    Check(h.net.SendFile(slot, F_SAVE, 0x11112222, 0x33334444, f1.data(), f1.size()) == NetResult::Ok, "SendFile 1 MB (kind SAVE, magic GSHR)");
    for (; seq < 400; ++seq) SendSeq(h, slot, seq);
    const bool got = WaitFor([&] { return !c.files.empty() && rx.got == 400; }, 20000);
    const double ms = double(NowUs() - t0) / 1000;
    if (Check(got && c.files.size() == 1, "1 MB file received in %.0f ms with lag 80+-30 ms, 400 messages around it in order (%u, out of order %u)", ms, rx.got, rx.order)) {
        const NetEvent& e = c.files[0];
        Check(e.type == F_SAVE && e.a == 0x11112222 && e.b == 0x33334444 && e.c == crc1 && e.data == f1,
              "kind, tags, CRC-32 %08X and every byte equal", crc1);
        const std::string path = g_outDir + "\\recv_1mb.bin";
        std::wstring wpath(path.begin(), path.end());
        Check(Net::SaveBuffer(wpath.c_str(), e.data.data(), e.data.size()), "saved under the receiver's own name: %s", path.c_str());
        std::vector<uint8_t> back;
        Check(ReadFileAll(path, back) && back == f1, "file on disk equals the sent one");
        Check(GetFileAttributesW((wpath + L".part").c_str()) == INVALID_FILE_ATTRIBUTES, "no .part left behind");
    }
    Check(WaitFor([&] { return h.Find(NetEventKind::FileSent, slot) != nullptr; }, 2000), "FileSent on the host");
    h.Take(NetEventKind::FileSent);
    c.onMsg = nullptr;
    c.files.clear();

    // 1 MB client -> host
    const std::vector<uint8_t> f2 = MakeFile(1u << 20, nullptr);
    Check(c.net.SendFile(0, F_DATA, 7, 8, f2.data(), f2.size()) == NetResult::Ok, "client SendFile 1 MB (kind DATA)");
    Check(WaitFor([&] { return !h.files.empty(); }, 20000) && h.files[0].data == f2 && h.files[0].slot == slot && h.files[0].c == NP::Crc32(0, f2.data(), f2.size()),
          "client -> host 1 MB arrives whole, from player %d", slot);
    h.files.clear();

    // 8 MB (the limit) host -> client
    const std::vector<uint8_t> f8 = MakeFile(NP::kMaxFileSize, "GSHR");
    const int64_t t8 = NowUs();
    Check(h.net.SendFile(slot, F_SAVE, 1, 2, f8.data(), f8.size()) == NetResult::Ok, "SendFile 8 MB (the limit)");
    const bool got8 = WaitFor([&] { return !c.files.empty(); }, 60000) && c.files[0].data == f8;
    Check(got8, "8 MB arrives whole in %.1f s with the lag", double(NowUs() - t8) / 1e6);
    c.files.clear();

    // the sender's own checks
    uint8_t small[128] = {};
    std::memcpy(small, "GSHR", 4);
    Check(c.net.SendFile(0, F_SAVE, 0, 0, small, sizeof small) == NetResult::InvalidArg, "client may not send a host-only kind -> InvalidArg");
    std::vector<uint8_t> over(NP::kMaxFileSize + 1, 0);
    std::memcpy(over.data(), "GSHR", 4);
    Check(h.net.SendFile(slot, F_SAVE, 0, 0, over.data(), over.size()) == NetResult::TooLarge, "8 MB + 1 -> TooLarge");
    uint8_t wrong[128] = {};
    Check(h.net.SendFile(slot, F_SAVE, 0, 0, wrong, sizeof wrong) == NetResult::InvalidArg, "content without the kind's magic -> InvalidArg");
    Check(h.net.SendFile(slot, F_SAVE, 0, 0, small, 0) == NetResult::InvalidArg, "empty file -> InvalidArg");
    Check(h.net.SendFile(slot, 9, 0, 0, small, sizeof small) == NetResult::InvalidArg, "unregistered kind -> InvalidArg");
    Check(h.net.SendFile(slot, F_SAVE, 0, 0, small, 32) == NetResult::InvalidArg, "below the kind's minimum size -> InvalidArg");

    // at most 4 files waiting per player
    int ok = 0, busy = 0;
    for (int i = 0; i < 6; ++i) {
        const NetResult r = h.net.SendFile(slot, F_SAVE, uint32_t(i), 0, f1.data(), f1.size());
        ok += r == NetResult::Ok;
        busy += r == NetResult::Busy;
    }
    Check(ok == 4 && busy == 2, "6 files at once: %d queued, %d Busy (limit 4)", ok, busy);
    const bool gotAll = WaitFor([&] { return c.files.size() == size_t(ok); }, 30000);
    Check(gotAll, "the queued ones arrive (%zu)", c.files.size());
    bool inOrder = true;
    for (size_t i = 0; i < c.files.size(); ++i) inOrder = inOrder && c.files[i].a == i && c.files[i].data == f1;
    Check(inOrder, "in the order sent, each one whole");
    Check(!c.Find(NetEventKind::LinkLost) && !h.Find(NetEventKind::PeerLost), "link stayed up");
}

// =====================================================================================================
// T4 disconnect, return with the token, half-open link, return window, kick, shutdown flush
// =====================================================================================================

static void T4_Return()
{
    NetLimits L;
    L.reconnectIntervalMs = 100;
    L.pingIntervalMs = 200;
    L.recvTimeoutMs = 1500;

    // (a) connection reset -> return with the token
    {
        LogMark("T4a reset and return");
        Node h("host4"), c("client4");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L));
        const int slot = JoinOk(h, c, JoinCfg(c, port, &L));
        if (!Check(slot == 1, "client joined as player 1")) return;
        Check(WaitFor([&] { return h.Find(NetEventKind::ListenerClosed, -1, int(NetReason::SessionFull)) != nullptr; }, 2000) && !h.net.Listening(),
              "session full: the listener closed (SessionFull)");
        h.evs.clear();
        Check(QuickExchange(h, slot, c, 0), "messages flow");
        const int64_t t0 = NowUs();
        c.net.DebugKillLink(0);
        Check(WaitFor([&] { return c.Find(NetEventKind::LinkLost) && h.Find(NetEventKind::PeerLost, slot); }, 3000),
              "reset: client LinkLost, host PeerLost(player 1)");
        const NetEvent* pl = h.Find(NetEventKind::PeerLost, slot);
        if (pl) Note("host: PeerLost reason %s", RName(NetReason(pl->a)));
        const bool back = WaitFor([&] { return c.Find(NetEventKind::LinkRestored) && h.Find(NetEventKind::PeerRestored, slot); }, 6000);
        Check(back, "returned with the token: LinkRestored + PeerRestored in %.0f ms", double(NowUs() - t0) / 1000);
        const NetEvent* lr = c.Find(NetEventKind::LinkRestored);
        Check(lr && lr->slot == slot, "same player number after the return (%d)", lr ? lr->slot : -1);
        Check(h.Find(NetEventKind::ListenerOpened, -1) && h.Find(NetEventKind::ListenerOpened)->b == 1,
              "listener reopened for the returning player only (ListenerOpened b=1)");
        Check(WaitFor([&] { return !h.net.Listening(); }, 2000), "listener closed again once the place was retaken");
        Check(QuickExchange(h, slot, c, 0), "messages flow after the return");
        Check(!h.Find(NetEventKind::PeerJoined) && !h.Find(NetEventKind::PeerLeft), "no PeerJoined / PeerLeft: the same player came back");
    }

    // (b) return with other connections on the port (the listener is bound again while they live)
    {
        LogMark("T4b return with another player connected");
        Node h("host4b"), c1("c4b1"), c2("c4b2");
        const uint16_t port = StartHost(h, HostCfg(h, 3, &L));
        const int s1 = JoinOk(h, c1, JoinCfg(c1, port, &L));
        const int s2 = JoinOk(h, c2, JoinCfg(c2, port, &L));
        Check(s1 == 1 && s2 == 2, "two clients joined (%d, %d)", s1, s2);
        Check(WaitFor([&] { return !h.net.Listening(); }, 2000), "listener closed (full)");
        c1.net.DebugKillLink(0);
        Check(WaitFor([&] { return c1.Find(NetEventKind::LinkRestored) && h.Find(NetEventKind::PeerRestored, s1); }, 6000),
              "player 1 returned while player 2 stayed connected on the same port");
        Check(!h.Find(NetEventKind::ListenerClosed, -1, int(NetReason::ListenFailed)), "binding the port again worked (no ListenFailed)");
        Check(!c2.Find(NetEventKind::LinkLost) && QuickExchange(h, s2, c2, 0), "player 2 unaffected");
    }

    // (c) half-open: the client's thread plays dead, the host notices by the silence
    {
        LogMark("T4c half-open");
        Node h("host4c"), c("client4c");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L));
        const int slot = JoinOk(h, c, JoinCfg(c, port, &L));
        if (slot == 1) {
            const int64_t t0 = NowUs();
            c.net.DebugStall(3000);
            const bool lost = WaitFor([&] { return h.Find(NetEventKind::PeerLost, slot) != nullptr; }, 4000);
            const double ms = double(NowUs() - t0) / 1000;
            const NetEvent* e = h.Find(NetEventKind::PeerLost, slot);
            Check(lost && e && NetReason(e->a) == NetReason::Timeout, "silent peer with an open socket: host PeerLost(Timeout) after %.0f ms (recvTimeout 1500)", ms);
            const bool back = WaitFor([&] { return c.Find(NetEventKind::LinkRestored) && h.Find(NetEventKind::PeerRestored, slot); }, 8000);
            const NetEvent* ll = c.Find(NetEventKind::LinkLost);
            Check(back, "after the stall the client notices (LinkLost %s) and returns, %.0f ms after the stall began",
                  ll ? RName(NetReason(ll->a)) : "-", double(NowUs() - t0) / 1000);
            Check(QuickExchange(h, slot, c, 0), "messages flow again");
        } else Check(false, "join");
    }

    // (d) the return window runs out; a new player cannot take a kept place
    {
        LogMark("T4d return window");
        NetLimits L2 = L;
        L2.reconnectWindowMs = 1500;
        Node h("host4d"), c1("c4d1"), c3("c4d3");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L2));
        const int slot = JoinOk(h, c1, JoinCfg(c1, port, &L2, "", false));
        if (slot == 1) {
            const int64_t t0 = NowUs();
            h.net.DebugKillLink(slot);
            const bool lost = WaitFor([&] { return h.Find(NetEventKind::PeerLost, slot) && c1.Find(NetEventKind::Left); }, 3000);
            const NetEvent* lf = c1.Find(NetEventKind::Left);
            Check(lost, "host resets player 1 (no auto-return): host PeerLost, client Left(%s)", lf ? RName(NetReason(lf->a)) : "-");
            const NetEvent e = JoinFail(c3, JoinCfg(c3, port, &L2));
            Check(e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::Full, "a new player while the place is kept -> JoinFailed(%s)",
                  e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "none");
            const bool over = WaitFor([&] { return h.Find(NetEventKind::PeerLeft, slot, int(NetReason::ReturnWindowOver)) != nullptr; }, 4000);
            Check(over, "PeerLeft(ReturnWindowOver) %.0f ms after the loss (window 1500 ms)", double(NowUs() - t0) / 1000);
            Check(JoinOk(h, c3, JoinCfg(c3, port, &L2)) == 1, "afterwards the new player gets place 1");
        } else Check(false, "join");
    }

    // (e) wrong / foreign return token (raw client: right password, return flag)
    {
        LogMark("T4e wrong token");
        Node h("host4e"), c("client4e");
        const uint16_t port = StartHost(h, HostCfg(h, 3, &L));     // 3: a free place keeps the listener open
        const int slot = JoinOk(h, c, JoinCfg(c, port, &L));
        g_tc.Open();
        RawClient rc;
        if (slot == 1 && rc.Start("127.0.0.71", port)) {
            uint8_t tok[16];
            RndBytes(tok, 16);
            uint8_t a[NP::kAuthWire];
            rc.Auth(a, kPw, NP::kVersion, NP::kAuthFlagReturn, 1, tok, true);
            rc.r.SendAll(a, sizeof a);
            uint8_t ok[NP::kAuthOkWire];
            const int n = rc.r.RecvExact(ok, int(sizeof ok), 3000);
            Check(n == int(sizeof ok) && ok[3] == uint8_t(NetReason::BadToken) && rc.OkMacValid(ok), "return with a wrong token -> AUTH_OK result BadToken (host mac valid)");
            Check(!c.Find(NetEventKind::LinkLost) && QuickExchange(h, slot, c, 0), "the real player 1 is not disturbed");
        } else Check(false, "raw client");
    }

    // (f) kick
    {
        LogMark("T4f kick");
        Node h("host4f"), c("client4f");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L));
        const int slot = JoinOk(h, c, JoinCfg(c, port, &L));
        if (slot == 1) {
            h.net.DropPeer(slot, 77);
            Check(WaitFor([&] { return c.Find(NetEventKind::Left) && h.Find(NetEventKind::PeerLeft, slot); }, 3000), "DropPeer: client Left, host PeerLeft");
            const NetEvent* e = c.Find(NetEventKind::Left);
            Check(e && NetReason(e->a) == NetReason::Kicked && e->b == 77, "client: Left(Kicked, detail 77) - final, no return attempt");
            PumpFor(500);
            Check(!c.Find(NetEventKind::LinkRestored), "no return after a kick");
        } else Check(false, "join");
    }

    // (g) Shutdown right after Send: everything queued still leaves, then BYE
    {
        LogMark("T4g shutdown flush");
        Node h("host4g"), c("client4g");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L));
        const int slot = JoinOk(h, c, JoinCfg(c, port, &L));
        if (slot == 1) {
            SeqRx rx;
            h.onMsg = [&](NetEvent& e) { rx.On(e); };
            c.net.SetSimLag(80, 30);
            for (uint32_t i = 0; i < 200; ++i) SendSeq(c, 0, i);
            c.net.Shutdown(1000);
            Check(WaitFor([&] { return h.Find(NetEventKind::PeerLeft, slot) != nullptr; }, 3000), "host: PeerLeft after the client's Shutdown()");
            const NetEvent* e = h.Find(NetEventKind::PeerLeft, slot);
            Check(e && NetReason(e->a) == NetReason::Leaving, "reason Leaving (BYE arrived)");
            Check(rx.got == 200 && rx.order == 0 && rx.bad == 0, "all 200 messages sent just before Shutdown() arrived first (%u)", rx.got);
            h.onMsg = nullptr;
        } else Check(false, "join");
    }

    // (h) WP-43: a saved return ticket - the client's process "restarts" (a new Net object) and returns into its kept place
    //     (MaxPlayers 2: no third place); a ticket the host no longer knows - a new player at once
    {
        LogMark("T4h saved return ticket");
        Node h("host4h"), c1("c4h1"), c2("c4h2"), c3("c4h3"), c4("c4h4");
        const uint16_t port = StartHost(h, HostCfg(h, 2, &L));
        const int slot = JoinOk(h, c1, JoinCfg(c1, port, &L, "", false));
        uint8_t ts = 0, tok[16] = {};
        const bool have = slot == 1 && c1.net.ReturnTicket(ts, tok);
        Check(have && ts == 1, "the client's return ticket after AUTH_OK (place %u)", unsigned(ts));
        if (have) {
            h.net.DebugKillLink(slot);          // the old process "dies": no BYE - the host keeps the place
            Check(WaitFor([&] { return h.Find(NetEventKind::PeerLost, slot) && c1.Find(NetEventKind::Left); }, 3000),
                  "host PeerLost(player 1), the old client gone (no return of its own)");
            c1.net.Shutdown(0);
            const NetEvent e3 = JoinFail(c3, JoinCfg(c3, port, &L));
            Check(e3.kind == NetEventKind::JoinFailed && NetReason(e3.a) == NetReason::Full, "a new player without the ticket -> JoinFailed(%s)",
                  e3.kind == NetEventKind::JoinFailed ? RName(NetReason(e3.a)) : "none");
            h.evs.clear();
            NetConfig rc = JoinCfg(c2, port, &L);
            rc.returnSlot = ts;
            std::memcpy(rc.returnToken, tok, 16);
            Setup(c2);
            Check(c2.net.Join(rc) == NetResult::Ok, "the restarted client joins with the saved ticket");
            const bool back = WaitFor([&] { return c2.Find(NetEventKind::Joined) && h.Find(NetEventKind::PeerRestored, slot); }, 6000);
            const NetEvent* j = c2.Find(NetEventKind::Joined);
            Check(back && j && j->slot == slot, "its place given back: Joined as player %d, host PeerRestored (no PeerJoined: %s)", j ? j->slot : -1,
                  h.Find(NetEventKind::PeerJoined) ? "NO" : "yes");
            Check(QuickExchange(h, slot, c2, 0), "messages flow on the returned place");
            // a ticket of another session (a random token) with a free place: refused, then joined as a new player at once
            Node h2("host4h2");
            const uint16_t port2 = StartHost(h2, HostCfg(h2, 2, &L));
            NetConfig bc = JoinCfg(c4, port2, &L);
            bc.returnSlot = 1;
            RndBytes(bc.returnToken, 16);
            Setup(c4);
            Check(c4.net.Join(bc) == NetResult::Ok, "a client with a stale ticket joins another session");
            const bool fresh = WaitFor([&] { return (c4.Find(NetEventKind::Joined) || c4.Find(NetEventKind::JoinFailed)) && h2.Find(NetEventKind::PeerJoined); },
                                       6000);
            const NetEvent* jf = c4.Find(NetEventKind::JoinFailed);
            Check(fresh && !jf && h2.Find(NetEventKind::PeerJoined, 1), "stale ticket: BadToken, then a new player (PeerJoined 1)%s%s",
                  jf ? " - JoinFailed " : "", jf ? RName(NetReason(jf->a)) : "");
        }
    }
}

// =====================================================================================================
// T5 wrong password rejected before anything is parsed
// =====================================================================================================

static void T5_Password()
{
    g_tc.Open();
    NetLimits L;
    L.authTimeoutMs = 2000;
    Node h("host5");
    const uint16_t port = StartHost(h, HostCfg(h, 4, &L));
    if (!port) return;

    // (a) the real client with a wrong password
    {
        Node c("client5a");
        NetConfig cfg = JoinCfg(c, port, &L, "127.0.0.81");
        cfg.password = "not-the-password";
        const int64_t t0 = NowUs();
        const NetEvent e = JoinFail(c, cfg);
        Check(e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::AuthFailed,
              "wrong password -> JoinFailed(%s) in %.0f ms", e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "none", double(NowUs() - t0) / 1000);
        WaitFor([&] { return h.Stats().authBadMac >= 1; }, 2000);
        const NetStats s = h.Stats();
        Check(s.authBadMac == 1 && s.authRefused == 0 && s.authOk == 0 && !h.Find(NetEventKind::PeerJoined),
              "host: authBadMac 1, authRefused 0, authOk 0, no PeerJoined");
    }
    // (b) raw: every field wrong AND a wrong mac -> closed without an answer, fields never looked at
    {
        RawClient rc;
        if (Check(rc.Start("127.0.0.82", port), "raw: CHALLENGE received (%d B)", int(NP::kChallengeWire))) {
            Check(rc.ChallengeWellFormed(), "CHALLENGE: fixed 43-byte block, magic SHCO, version %u", NP::kVersion);
            uint8_t a[NP::kAuthWire];
            RndBytes(a, sizeof a);
            NP::Put16(a, 73);
            a[2] = NP::T_AUTH;
            std::memcpy(a + 3, "XXXX", 4);
            NP::Put16(a + 7, 0xFFFF);
            a[9] = 0xFF;
            a[10] = 0x77;
            const NetStats s0 = h.Stats();
            rc.r.SendAll(a, sizeof a);
            int bytes = -1;
            const bool closed = rc.r.WaitClose(3000, bytes);
            Check(closed && bytes == 0, "garbage fields + wrong mac: connection closed, 0 bytes answered");
            WaitFor([&] { return h.Stats().authBadMac > s0.authBadMac; }, 2000);
            const NetStats s1 = h.Stats();
            Check(s1.authBadMac == s0.authBadMac + 1 && s1.authRefused == s0.authRefused,
                  "counted as a wrong password (authBadMac +1), not as a version / format refusal (authRefused +0): the fields were not parsed");
        }
    }
    // (c) raw: right mac, wrong version / flags / magic -> refused WITH an answer: parsing comes after the mac
    {
        struct V { const char* what; uint16_t ver; uint8_t flags; bool badMagic; NetReason want; };
        const V vs[] = {
            { "version 99", 99, 0, false, NetReason::Version },
            { "flags 0x80", NP::kVersion, 0x80, false, NetReason::Format },
            { "magic XXXX", NP::kVersion, 0, true, NetReason::Format },
        };
        int i = 0;
        for (const V& v : vs) {
            RawClient rc;
            char local[32];
            _snprintf_s(local, sizeof local, _TRUNCATE, "127.0.0.%d", 83 + i++);
            if (!rc.Start(local, port)) { Check(false, "raw connect"); continue; }
            uint8_t a[NP::kAuthWire];
            rc.Auth(a, kPw, v.ver, v.flags, NP::kNoSlot, nullptr, true);
            if (v.badMagic) {
                std::memcpy(a + 3, "XXXX", 4);
                g_tc.Hmac(rc.key, { { NP::kLabelAuth, Len(NP::kLabelAuth) }, { rc.hn(), 16 }, { a, NP::kAuthMacOffset } }, a + NP::kAuthMacOffset);
            }
            rc.r.SendAll(a, sizeof a);
            uint8_t ok[NP::kAuthOkWire];
            const int n = rc.r.RecvExact(ok, int(sizeof ok), 3000);
            Check(n == int(sizeof ok) && ok[3] == uint8_t(v.want) && rc.OkMacValid(ok), "right mac, %s -> AUTH_OK result %s, host mac valid", v.what, RName(v.want));
        }
        const NetStats s = h.Stats();
        Check(s.authRefused == 3, "host: authRefused 3 (%u)", s.authRefused);
    }
    // (d) raw: everything right -> accepted; the spec in coop_proto_net.h is enough to talk to the host
    {
        RawClient rc;
        if (rc.Start("127.0.0.86", port)) {
            uint8_t a[NP::kAuthWire];
            rc.Auth(a, kPw, NP::kVersion, 0, NP::kNoSlot, nullptr, true);
            rc.r.SendAll(a, sizeof a);
            uint8_t ok[NP::kAuthOkWire];
            const int n = rc.r.RecvExact(ok, int(sizeof ok), 3000);
            Check(n == int(sizeof ok) && ok[3] == 0 && ok[4] >= 1 && ok[4] <= 3 && ok[5] == 4 && rc.OkMacValid(ok),
                  "hand-built AUTH accepted: player %u of %u, host mac valid", unsigned(ok[4]), unsigned(ok[5]));
            const int slot = ok[4];
            Check(WaitFor([&] { return h.Find(NetEventKind::PeerJoined, slot) != nullptr; }, 2000), "host: PeerJoined(%d)", slot);
            const NetEvent* pj = h.Find(NetEventKind::PeerJoined, slot);
            Check(pj && std::string(pj->data.begin(), pj->data.end()) == "127.0.0.86", "address of the player: %s",
                  pj ? std::string(pj->data.begin(), pj->data.end()).c_str() : "-");
            rc.r.Abort();
            Check(WaitFor([&] { return h.Find(NetEventKind::PeerLost, slot) != nullptr; }, 3000), "raw player gone: PeerLost");
            h.net.DropPeer(slot);
            WaitFor([&] { return h.Find(NetEventKind::PeerLeft, slot) != nullptr; }, 2000);
        } else Check(false, "raw connect");
    }
    // (e) the client checks the host: a fake host without the password
    {
        RawListener fake;
        Node c("client5e");
        const bool opened = fake.Open();
        if (Check(opened, "fake host listening on 127.0.0.1:%u", unsigned(fake.port))) {
            Setup(c);
            c.net.Join(JoinCfg(c, fake.port, &L));
            SOCKET s = fake.Accept(5000);
            Raw r;
            r.s = s;
            uint8_t ch[NP::kChallengeWire] = {};
            NP::PutHeader(ch, NP::T_CHALLENGE, NP::kChallengeSize);
            std::memcpy(ch + 3, NP::kMagic, 4);
            NP::Put16(ch + 7, NP::kVersion);
            RndBytes(ch + 11, 32);
            r.SendAll(ch, sizeof ch);
            uint8_t a[NP::kAuthWire];
            const int n = r.RecvExact(a, int(sizeof a), 5000);
            // the fake host knows the password here only to check the client's mac
            uint8_t key[32], mac[32];
            g_tc.Key(kPw, ch + 11, key);
            g_tc.Hmac(key, { { NP::kLabelAuth, Len(NP::kLabelAuth) }, { ch + 27, 16 }, { a, NP::kAuthMacOffset } }, mac);
            Check(n == int(sizeof a) && std::memcmp(mac, a + NP::kAuthMacOffset, 32) == 0 && a[10] == NP::kNoSlot,
                  "the client's AUTH matches the spec (mac over hostNonce and bytes +0..+42)");
            uint8_t ok[NP::kAuthOkWire] = {};
            NP::PutHeader(ok, NP::T_AUTH_OK, NP::kAuthOkSize);
            ok[4] = 1;
            ok[5] = 2;
            RndBytes(ok + NP::kAuthOkMacOffset, 32);       // a host that does not know the password
            r.SendAll(ok, sizeof ok);
            WaitFor([&] { return c.Find(NetEventKind::JoinFailed) || c.Find(NetEventKind::Joined); }, 5000);
            const NetEvent* e = c.Find(NetEventKind::JoinFailed);
            Check(e && NetReason(e->a) == NetReason::HostAuthFailed, "AUTH_OK with a wrong mac -> JoinFailed(%s)", e ? RName(NetReason(e->a)) : "none");
            c.net.Shutdown(0);
        }
    }
    // (f) the client against a server that is not a co-op host
    {
        RawListener fake;
        Node c("client5f");
        if (fake.Open()) {
            Setup(c);
            c.net.Join(JoinCfg(c, fake.port, &L));
            Raw r;
            r.s = fake.Accept(5000);
            uint8_t junk[NP::kChallengeWire];
            std::memcpy(junk, "HTTP/1.1 200 OK\r\nServer: x\r\n\r\n<html></html>", sizeof junk);
            r.SendAll(junk, sizeof junk);
            WaitFor([&] { return c.Find(NetEventKind::JoinFailed) || c.Find(NetEventKind::Joined); }, 5000);
            const NetEvent* e = c.Find(NetEventKind::JoinFailed);
            Check(e && NetReason(e->a) == NetReason::NotCoop, "a server that is not a co-op host -> JoinFailed(%s)", e ? RName(NetReason(e->a)) : "none");
            c.net.Shutdown(0);
        }
    }
    Check(h.fatal == 0 && h.net.Running(), "host still running");
    {
        std::lock_guard<std::mutex> lk(g_logMx);
        if (g_log) fflush(g_log);
    }
    std::vector<uint8_t> logText;
    ReadFileAll(g_outDir + "\\net_test_log.txt", logText);
    const std::string lt(logText.begin(), logText.end());
    Check(!logText.empty() && lt.find(kPw) == std::string::npos && lt.find("not-the-password") == std::string::npos,
          "neither password appears in the transport log (%zu B)", logText.size());
}

// =====================================================================================================
// T6 attempt limits
// =====================================================================================================

static void T6_Limits()
{
    NetLimits L;
    L.maxPreAuth = 4;
    L.authTimeoutMs = 600;
    L.maxBadPerAddress = 3;
    L.banMs = 2000;
    L.maxBadTotal = 10;
    Node h("host6");
    const uint16_t port = StartHost(h, HostCfg(h, 4, &L));
    if (!port) return;

    // (a) at most 4 unauthenticated connections; silent ones time out
    {
        LogMark("T6a pre-auth cap");
        Raw r[5];
        int challenged = 0;
        char local[32];
        for (int i = 0; i < 4; ++i) {
            _snprintf_s(local, sizeof local, _TRUNCATE, "127.0.0.%d", 21 + i);
            uint8_t ch[NP::kChallengeWire];
            if (r[i].Connect(local, port) && r[i].RecvExact(ch, int(sizeof ch), 2000) == int(sizeof ch)) ++challenged;
        }
        Check(challenged == 4, "4 silent connections got their CHALLENGE");
        int bytes = -1;
        const bool fifthClosed = r[4].Connect("127.0.0.25", port) && r[4].WaitClose(2000, bytes);
        Check(fifthClosed && bytes == 0, "the 5th is closed at once without a CHALLENGE");
        const int64_t t0 = NowUs();
        int closed = 0;
        for (int i = 0; i < 4; ++i) { int b = 0; closed += r[i].WaitClose(3000, b) ? 1 : 0; }
        Check(closed == 4, "the 4 silent ones closed by the host after %.0f ms (authTimeout 600 ms)", double(NowUs() - t0) / 1000);
        WaitFor([&] { return h.Stats().authTimeout >= 4; }, 1000);
        const NetStats s = h.Stats();
        Check(s.refusedPending >= 1 && s.authTimeout == 4 && s.badTotal == 0,
              "stats: refusedPending %u, authTimeout %u, wrong passwords in total %u (timeouts do not close the session)", s.refusedPending, s.authTimeout, s.badTotal);
    }
    // (b) 3 wrong passwords from one address -> ignored for banMs; other addresses not affected
    {
        LogMark("T6b per-address ban");
        Node bad("bad6b");
        int failed = 0;
        for (int i = 0; i < 3; ++i) {
            NetConfig cfg = JoinCfg(bad, port, &L, "127.0.0.30");
            cfg.password = "guess-guess";
            const NetEvent e = JoinFail(bad, cfg);
            failed += e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::AuthFailed;
        }
        Check(failed == 3, "3 wrong passwords from 127.0.0.30 refused");
        WaitFor([&] { return h.Stats().bansStarted >= 1; }, 1000);
        const NetStats s0 = h.Stats();
        Check(s0.bansStarted == 1 && s0.badTotal == 3, "address banned (bansStarted %u, total %u)", s0.bansStarted, s0.badTotal);
        Raw r;
        int bytes = -1;
        Check(r.Connect("127.0.0.30", port) && r.WaitClose(2000, bytes) && bytes == 0, "4th connection from 127.0.0.30 closed at accept, no CHALLENGE");
        WaitFor([&] { return h.Stats().refusedBanned >= 1; }, 1000);
        Check(h.Stats().refusedBanned >= 1, "refusedBanned %u", h.Stats().refusedBanned);
        Node good("good6b");
        Check(JoinOk(h, good, JoinCfg(good, port, &L, "127.0.0.31")) >= 1, "right password from 127.0.0.31 joins meanwhile");
        Node good2("good6b2");
        const NetEvent e = JoinFail(good2, JoinCfg(good2, port, &L, "127.0.0.30"));
        Check(e.kind == NetEventKind::JoinFailed, "even the right password from the banned address is refused (%s)", e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "joined!");
        PumpFor(2100);
        RawClient rc;
        Check(rc.Start("127.0.0.30", port), "after banMs (2 s) 127.0.0.30 gets a CHALLENGE again");
    }
    // (c) 10 wrong passwords in total -> the listener closes; ResetAttemptLimits opens it again
    {
        LogMark("T6c total limit");
        const char* addrs[] = { "127.0.0.40", "127.0.0.40", "127.0.0.41", "127.0.0.41", "127.0.0.42", "127.0.0.42", "127.0.0.43" };
        Node bad("bad6c");
        for (const char* a : addrs) {
            NetConfig cfg = JoinCfg(bad, port, &L, a);
            cfg.password = "guess-guess";
            JoinFail(bad, cfg);
        }
        Check(WaitFor([&] { return h.Find(NetEventKind::ListenerClosed, -1, int(NetReason::BadAttempts)) != nullptr; }, 3000) && !h.net.Listening(),
              "10th wrong password in total: ListenerClosed(BadAttempts), nothing listens");
        Raw r;
        const int64_t t0 = NowUs();
        const bool conn = r.Connect("127.0.0.44", port);
        Check(!conn && (r.lastErr == WSAECONNREFUSED), "connect now refused by the system (error %d, %.0f ms)", r.lastErr, double(NowUs() - t0) / 1000);
        Node good("good6c");
        const NetEvent e = JoinFail(good, JoinCfg(good, port, &L, "127.0.0.50"));
        Check(e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::ConnectFailed, "right password meanwhile -> JoinFailed(%s)",
              e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "none");
        h.evs.clear();
        h.net.ResetAttemptLimits();
        Check(WaitFor([&] { return h.Find(NetEventKind::ListenerOpened) != nullptr; }, 3000) && h.net.Listening(), "ResetAttemptLimits(): listener open again");
        Check(JoinOk(h, good, JoinCfg(good, port, &L, "127.0.0.50")) >= 1, "and the right password joins");
    }
    // (d) silent connections count against their address too
    {
        LogMark("T6d silent connections from one address");
        for (int i = 0; i < 3; ++i) {
            Raw r;
            int b = 0;
            r.Connect("127.0.0.60", port);
            r.WaitClose(2000, b);
        }
        Raw r;
        int bytes = -1;
        Check(r.Connect("127.0.0.60", port) && r.WaitClose(2000, bytes) && bytes == 0, "3 silent connections from 127.0.0.60 -> the 4th is closed at accept");
        Check(h.Stats().badTotal == 0, "wrong passwords in total still 0 after the reset");
    }
    Check(h.fatal == 0 && h.net.Running(), "host still running");
}

// =====================================================================================================
// T7 malformed and oversized messages
// =====================================================================================================

static std::vector<uint8_t> Fr(uint8_t type, size_t payloadLen, uint8_t fill = 0)
{
    std::vector<uint8_t> v(NP::kFrameHeader + payloadLen, fill);
    NP::PutHeader(v.data(), type, payloadLen);
    return v;
}

static std::vector<uint8_t> Hdr(uint16_t lenField, uint8_t type, size_t tail)
{
    std::vector<uint8_t> v(3 + tail, 0x5A);
    NP::Put16(v.data(), lenField);
    v[2] = type;
    return v;
}

static std::vector<uint8_t> Input(uint16_t epoch, uint32_t frame, uint8_t player = 0xEE)
{
    std::vector<uint8_t> v = Fr(T_INPUT, kInputHdr);
    NP::Put16(v.data() + 3, epoch);
    NP::Put32(v.data() + 5, frame);
    v[9] = player;
    return v;
}

static std::vector<uint8_t> FBegin(uint8_t kind, uint32_t size, uint32_t crc, uint8_t pad = 0)
{
    std::vector<uint8_t> v = Fr(NP::T_FILE_BEGIN, NP::kFileBeginSize);
    v[3] = kind;
    v[4] = pad;
    NP::Put32(v.data() + 3 + 12, size);
    NP::Put32(v.data() + 3 + 16, crc);
    return v;
}

static std::vector<uint8_t> FData(uint32_t off, const uint8_t* p, size_t n)
{
    std::vector<uint8_t> v = Fr(NP::T_FILE_DATA, 4 + n);
    NP::Put32(v.data() + 3, off);
    std::memcpy(v.data() + 7, p, n);
    return v;
}

static std::vector<uint8_t> FEnd(uint32_t size, uint32_t crc)
{
    std::vector<uint8_t> v = Fr(NP::T_FILE_END, NP::kFileEndSize);
    NP::Put32(v.data() + 3, size);
    NP::Put32(v.data() + 7, crc);
    return v;
}

static std::vector<uint8_t> Cat(std::initializer_list<std::vector<uint8_t>> parts)
{
    std::vector<uint8_t> v;
    for (const auto& p : parts) v.insert(v.end(), p.begin(), p.end());
    return v;
}

// Waits for the host to lose the slot; frees a kept place. Returns the PeerLost / PeerLeft event.
static NetEvent WaitHostDrop(Node& h, int slot, DWORD ms = 3000)
{
    NetEvent e;
    WaitFor([&] { return h.Find(NetEventKind::PeerLost, slot) || h.Find(NetEventKind::PeerLeft, slot); }, ms);
    if (h.Take(NetEventKind::PeerLost, slot, &e)) {
        h.net.DropPeer(slot);
        WaitFor([&] { return h.Find(NetEventKind::PeerLeft, slot) != nullptr; }, 2000);
        h.Take(NetEventKind::PeerLeft, slot);
    } else {
        h.Take(NetEventKind::PeerLeft, slot, &e);
    }
    return e;
}

static void T7_Malformed()
{
    NetLimits L;
    L.reconnectWindowMs = 60000;
    Node h("host7"), w("witness7");
    const uint16_t port = StartHost(h, HostCfg(h, 4, &L));
    const int ws = JoinOk(h, w, JoinCfg(w, port, &L));
    if (!Check(ws == 1, "witness joined as player 1")) return;
    h.net.SetFrameWindow(5, 100, 50);
    w.net.SetFrameWindow(5, 100, 50);     // INPUT the host accepts is relayed to the witness too

    uint8_t d100[100];
    RndBytes(d100, sizeof d100);
    const uint32_t crc100 = NP::Crc32(0, d100, 100);
    uint8_t notMagic[16] = { 'N', 'O', 'P', 'E' };

    struct Case { const char* name; std::vector<uint8_t> bytes; NetProtoErr want; bool clearWindow; };
    const std::vector<Case> cases = {
        { "length field 0", Hdr(0, T_MSG, 8), NetProtoErr::BadLength, false },
        { "length field 65535 (oversized)", Hdr(0xFFFF, T_MSG, 200), NetProtoErr::BadLength, false },
        { "length field 32769 (one above the limit)", Hdr(32769, T_BIG, 200), NetProtoErr::BadLength, false },
        { "transport type 0x1F", Fr(0x1F, 4), NetProtoErr::UnknownType, false },
        { "unregistered application type 0x7F", Fr(0x7F, 8), NetProtoErr::UnknownType, false },
        { "T_MSG 7 B (rule 8..1024)", Fr(T_MSG, 7), NetProtoErr::BadSize, false },
        { "T_MSG 1025 B", Fr(T_MSG, 1025), NetProtoErr::BadSize, false },
        { "AUTH after authentication", Fr(NP::T_AUTH, NP::kAuthSize), NetProtoErr::BadState, false },
        { "CHALLENGE from a client", Fr(NP::T_CHALLENGE, NP::kChallengeSize), NetProtoErr::BadState, false },
        { "host-only type from a client", Fr(T_HOSTONLY, 4), NetProtoErr::Direction, false },
        { "PING 7 B", Fr(NP::T_PING, 7), NetProtoErr::BadSize, false },
        { "BYE 3 B", Fr(NP::T_BYE, 3), NetProtoErr::BadSize, false },
        { "FILE_ABORT with payload", Fr(NP::T_FILE_ABORT, 1), NetProtoErr::BadSize, false },
        { "INPUT frame above the window (151 > 100+50)", Input(5, 151), NetProtoErr::FrameFar, false },
        { "INPUT frame below the window (99)", Input(5, 99), NetProtoErr::FrameOld, false },
        { "INPUT epoch from the future (6)", Input(6, 120), NetProtoErr::FrameEpoch, false },
        { "INPUT while no window is set", Input(5, 120), NetProtoErr::WindowClosed, true },
        { "FILE_DATA without FILE_BEGIN", FData(0, d100, 10), NetProtoErr::FileOrder, false },
        { "FILE_BEGIN unregistered kind 9", FBegin(9, 100, 0), NetProtoErr::FileKind, false },
        { "FILE_BEGIN host-only kind from a client", FBegin(F_SAVE, 100, 0), NetProtoErr::FileKind, false },
        { "FILE_BEGIN 3 MB for a 2 MB kind", FBegin(F_DATA, 3u << 20, 0), NetProtoErr::FileSize, false },
        { "FILE_BEGIN 9 MB", FBegin(F_DATA, 9u << 20, 0), NetProtoErr::FileSize, false },
        { "FILE_BEGIN size 0", FBegin(F_DATA, 0, 0), NetProtoErr::FileSize, false },
        { "FILE_BEGIN padding not zero", FBegin(F_DATA, 100, crc100, 1), NetProtoErr::BadSize, false },
        { "file without the kind's magic", Cat({ FBegin(F_TEST, 16, 0), FData(0, notMagic, 16) }), NetProtoErr::FileMagic, false },
        { "file with a wrong CRC", Cat({ FBegin(F_DATA, 100, crc100 ^ 1), FData(0, d100, 100), FEnd(100, crc100 ^ 1) }), NetProtoErr::FileCrc, false },
        { "FILE_END CRC differs from FILE_BEGIN", Cat({ FBegin(F_DATA, 100, crc100), FData(0, d100, 100), FEnd(100, crc100 ^ 2) }), NetProtoErr::FileCrc, false },
        { "FILE_DATA with a gap (offset 50)", Cat({ FBegin(F_DATA, 100, crc100), FData(50, d100, 50) }), NetProtoErr::FileOrder, false },
        { "FILE_DATA beyond the declared size", Cat({ FBegin(F_DATA, 10, 0), FData(0, d100, 20) }), NetProtoErr::FileOrder, false },
        { "FILE_END before all data", Cat({ FBegin(F_DATA, 100, crc100), FData(0, d100, 50), FEnd(100, crc100) }), NetProtoErr::FileOrder, false },
        { "second FILE_BEGIN during a transfer", Cat({ FBegin(F_DATA, 100, crc100), FBegin(F_DATA, 100, crc100) }), NetProtoErr::FileOrder, false },
    };

    int passed = 0, idx = 0;
    for (const Case& k : cases) {
        ++idx;
        LogMark("T7 case %d: %s", idx, k.name);
        Node a("attacker7");
        const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
        if (slot < 1) { Check(false, "%s: attacker join", k.name); continue; }
        if (k.clearWindow) h.net.ClearFrameWindow();
        a.net.DebugSendRaw(0, k.bytes.data(), k.bytes.size());
        const NetEvent e = WaitHostDrop(h, slot);
        if (k.clearWindow) h.net.SetFrameWindow(5, 100, 50);
        WaitFor([&] { return a.Find(NetEventKind::Left) != nullptr; }, 2000);
        const NetEvent* al = a.Find(NetEventKind::Left);
        const bool ok = e.kind == NetEventKind::PeerLost && NetReason(e.a) == NetReason::Protocol && NetProtoErr(uint8_t(e.b)) == k.want &&
                        al && NetReason(al->a) == NetReason::Protocol && NetProtoErr(uint8_t(al->b)) == k.want;
        passed += ok;
        Check(ok, "%-46s -> host drops: %s/%s, attacker told by BYE: %s/%s", k.name,
              e.kind == NetEventKind::None ? "none" : RName(NetReason(e.a)), EName(e.b),
              al ? RName(NetReason(al->a)) : "none", al ? EName(al->b) : "-");
    }
    Note("%d of %zu malformed cases dropped with the expected error", passed, cases.size());

    // positive controls: inside the window passes (stamped), an older epoch is dropped silently
    {
        LogMark("T7 positive controls");
        Node a("attacker7p");
        const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
        h.msgs.clear();
        const NetStats s0 = h.Stats();
        auto ok1 = Input(5, 120, 0xEE);
        auto stale = Input(4, 100);
        a.net.DebugSendRaw(0, ok1.data(), ok1.size());
        a.net.DebugSendRaw(0, stale.data(), stale.size());
        uint8_t m[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        a.net.Send(0, T_MSG, m, 8);
        const bool got = WaitFor([&] { return h.msgs.size() >= 2; }, 3000);
        Check(got && h.msgs[0].type == T_INPUT && h.msgs[0].data[6] == slot && h.msgs[1].type == T_MSG,
              "INPUT inside the window delivered with the player byte stamped by the host (0xEE -> %d)", got ? h.msgs[0].data[6] : -1);
        WaitFor([&] { return h.Stats().staleFrames > s0.staleFrames; }, 1000);
        Check(h.Stats().staleFrames == s0.staleFrames + 1 && !h.Find(NetEventKind::PeerLost, slot), "INPUT of an older epoch dropped silently, link kept");
        a.net.Shutdown(200);
        WaitHostDrop(h, slot);
        h.msgs.clear();
    }

    // truncated frame, then the peer goes away
    {
        LogMark("T7 truncated frame");
        Node a("attacker7t");
        const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
        auto t = Hdr(500, T_BIG, 10);
        a.net.DebugSendRaw(0, t.data(), t.size());
        PumpFor(100);
        a.net.Shutdown(200);
        const NetEvent e = WaitHostDrop(h, slot);
        Check(e.kind != NetEventKind::None, "half a frame and a close: host ends the connection (%s), nothing delivered", e.kind == NetEventKind::None ? "none" : RName(NetReason(e.a)));
    }

    // the host stops reading: the receive queue limit ends the flood
    {
        LogMark("T7 flood");
        Node a("attacker7f");
        const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
        h.paused = true;
        uint8_t m[8] = {};
        uint32_t sent = 0;
        const int64_t end = NowUs() + 10000000;
        while (sent < 9000 && NowUs() < end) {
            const NetResult r = a.net.Send(0, T_MSG, m, 8);
            if (r == NetResult::Ok) ++sent;
            else if (r == NetResult::QueueFull) { a.Pump(); SleepMs(1); }
            else break;
        }
        PumpFor(1500);
        h.paused = false;
        h.msgs.clear();
        const NetEvent e = WaitHostDrop(h, slot, 5000);
        Check(sent > 8192 && e.kind == NetEventKind::PeerLost && NetReason(e.a) == NetReason::Overflow,
              "flood while the host does not poll (limit 8192 waiting): %u sent before the host dropped the sender (%s)", sent,
              e.kind == NetEventKind::None ? "none" : RName(NetReason(e.a)));
        h.msgs.clear();
    }

    // the client side: malformed bytes from the host
    {
        struct HC { const char* name; std::vector<uint8_t> bytes; NetProtoErr want; };
        const std::vector<HC> hc = {
            { "host sends length field 0", Hdr(0, T_MSG, 4), NetProtoErr::BadLength },
            { "host sends an unregistered type", Fr(0x7F, 8), NetProtoErr::UnknownType },
            { "host sends INPUT while the client has no window (checked at Poll)", Input(5, 120), NetProtoErr::WindowClosed },
        };
        for (const HC& k : hc) {
            LogMark("T7 client side: %s", k.name);
            Node a("victim7");
            const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
            h.net.DebugSendRaw(slot, k.bytes.data(), k.bytes.size());
            WaitFor([&] { return a.Find(NetEventKind::Left) != nullptr; }, 3000);
            const NetEvent* al = a.Find(NetEventKind::Left);
            const NetEvent e = WaitHostDrop(h, slot);
            Check(al && NetReason(al->a) == NetReason::Protocol && NetProtoErr(uint8_t(al->b)) == k.want && e.kind != NetEventKind::None,
                  "%s -> client drops: %s/%s", k.name, al ? RName(NetReason(al->a)) : "none", al ? EName(al->b) : "-");
        }
    }

    Check(h.fatal == 0 && w.fatal == 0 && h.net.Running(), "host and witness: no fatal error");
    Check(!w.Find(NetEventKind::LinkLost) && QuickExchange(h, ws, w, 0), "the witness stayed connected through all cases and still talks");
}

// =====================================================================================================
// T8 four players
// =====================================================================================================

static void T8_Four()
{
    NetLimits L;
    Node h("host8"), c1("c8-1"), c2("c8-2"), c3("c8-3");
    Node* cs[3] = { &c1, &c2, &c3 };
    const uint16_t port = StartHost(h, HostCfg(h, 4, &L));
    int slot[3];
    for (int i = 0; i < 3; ++i) slot[i] = JoinOk(h, *cs[i], JoinCfg(*cs[i], port, &L));
    Check(slot[0] == 1 && slot[1] == 2 && slot[2] == 3, "three clients joined as players %d, %d, %d", slot[0], slot[1], slot[2]);
    Check(WaitFor([&] { return h.Find(NetEventKind::ListenerClosed, -1, int(NetReason::SessionFull)) != nullptr; }, 2000) && !h.net.Listening(),
          "four players: listener closed (SessionFull)");
    {
        Node c5("c8-5");
        const NetEvent e = JoinFail(c5, JoinCfg(c5, port, &L));
        Check(e.kind == NetEventKind::JoinFailed && NetReason(e.a) == NetReason::ConnectFailed, "a fifth player cannot even connect (%s)",
              e.kind == NetEventKind::JoinFailed ? RName(NetReason(e.a)) : "none");
    }

    const uint32_t n = g_quick ? 500 : 2000;
    for (Node* x : { &h, &c1, &c2, &c3 }) { x->net.SetSimLag(80, 30); x->net.SetFrameWindow(1, 0, 60000); }

    struct Rx { uint32_t got[4] = {}; uint32_t lastFrame[4] = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF }; uint32_t bad = 0; SeqRx seq; };
    Rx rh, rc[3];
    h.onMsg = [&](NetEvent& e) {
        if (e.type != T_INPUT) { ++rh.bad; return; }
        const uint8_t p = e.data[6];
        const uint32_t f = NP::Get32(e.data.data() + 2);
        if (p != e.slot || p < 1 || p > 3) { ++rh.bad; return; }
        if (rh.lastFrame[p] != 0xFFFFFFFF && f != rh.lastFrame[p] + 1) ++rh.bad;
        rh.lastFrame[p] = f;
        ++rh.got[p];
    };
    for (int i = 0; i < 3; ++i) {
        Rx* r = &rc[i];
        const int me = slot[i];
        cs[i]->onMsg = [r, me](NetEvent& e) {
            if (e.type == T_MSG) { r->seq.On(e); return; }
            if (e.type != T_INPUT || e.slot != 0) { ++r->bad; return; }
            const uint8_t p = e.data[6];
            const uint32_t f = NP::Get32(e.data.data() + 2);
            if (p < 1 || p > 3 || p == me) { ++r->bad; return; }
            if (r->lastFrame[p] != 0xFFFFFFFF && f != r->lastFrame[p] + 1) ++r->bad;
            r->lastFrame[p] = f;
            ++r->got[p];
        };
    }
    uint32_t sent[3] = {}, hs = 0;
    uint8_t buf[kInputHdr + 8 * 56];
    const int64_t t0 = NowUs(), end = t0 + 120000000;
    auto done = [&] {
        for (int p = 1; p <= 3; ++p) if (rh.got[p] < n) return false;
        for (int i = 0; i < 3; ++i) {
            if (rc[i].seq.got < n) return false;
            for (int p = 1; p <= 3; ++p) if (p != slot[i] && rc[i].got[p] < n) return false;
        }
        return true;
    };
    while (!done() && NowUs() < end) {
        for (int i = 0; i < 3; ++i) {
            for (int k = 0; k < 64 && sent[i] < n; ++k) {
                const uint32_t cnt = sent[i] % 8;
                const size_t len = kInputHdr + cnt * 56;
                NP::Put16(buf, 1);
                NP::Put32(buf + 2, sent[i]);
                buf[6] = 0xEE;                 // a lie the host overwrites
                NP::Put16(buf + 7, cnt);
                std::memset(buf + kInputHdr, int(sent[i] & 0xFF), cnt * 56);
                if (cs[i]->net.Send(0, T_INPUT, buf, len) != NetResult::Ok) break;
                ++sent[i];
            }
        }
        for (int k = 0; k < 64 && hs < n; ++k) {
            if (SendSeq(h, kNetAll, hs) != NetResult::Ok) break;
            ++hs;
        }
        PumpAll();
        SleepMs(1);
    }
    const double secs = double(NowUs() - t0) / 1e6;
    Check(done(), "each client sent %u INPUT frames (relayed through the host) and the host broadcast %u messages: all delivered in %.1f s", n, n, secs);
    Check(rh.bad == 0, "host: every frame stamped with its connection's player number, in order (bad %u)", rh.bad);
    uint32_t bad = 0, order = 0;
    for (int i = 0; i < 3; ++i) { bad += rc[i].bad + rc[i].seq.bad; order += rc[i].seq.order; }
    Check(bad == 0 && order == 0, "clients: relayed frames from the two others only, stamped, in order; broadcast in order (bad %u, order %u)", bad, order);
    const LatStats ls = Lat(rc[0].seq.latUs);
    Note("broadcast delay host->client 1: min %.1f p50 %.1f max %.1f ms", ls.minMs, ls.p50, ls.maxMs);
    const NetStats s = h.Stats();
    Check(s.relayed == 3 * n * 2, "host relayed %u frames (3 x %u x 2)", s.relayed, n);

    // one leaves, the listener opens for a new player, who takes the free place
    for (Node* x : { &h, &c1, &c2, &c3 }) { x->net.SetSimLag(0, 0); x->onMsg = nullptr; }
    h.evs.clear();
    c2.net.Shutdown(500);
    Check(WaitFor([&] { return h.Find(NetEventKind::PeerLeft, slot[1], int(NetReason::Leaving)) && h.Find(NetEventKind::ListenerOpened); }, 3000),
          "player %d left: PeerLeft(Leaving), listener open again for new players", slot[1]);
    Node c6("c8-6");
    Check(JoinOk(h, c6, JoinCfg(c6, port, &L)) == slot[1], "a new player takes place %d", slot[1]);
    Check(h.fatal == 0, "no fatal error");
}

// =====================================================================================================
// T9 fuzz
// =====================================================================================================

// Reference parser for the decoder: frames until the first bad length field.
struct RefFrame { uint8_t type; std::vector<uint8_t> payload; };
static void RefParse(const std::vector<uint8_t>& s, std::vector<RefFrame>& out, bool& error)
{
    size_t i = 0;
    error = false;
    while (i + 2 <= s.size()) {
        const uint32_t len = NP::Get16(&s[i]);
        if (len == 0 || len > NP::kMaxFrameLen) { error = true; return; }
        if (i + 2 + len > s.size()) return;
        RefFrame f;
        f.type = s[i + 2];
        f.payload.assign(s.begin() + ptrdiff_t(i + 3), s.begin() + ptrdiff_t(i + 2 + len));
        out.push_back(std::move(f));
        i += 2 + len;
    }
}

static void T9_Fuzz()
{
    // (a) the stream decoder against a reference, random streams cut at random places
    {
        auto dec = std::make_unique<NP::Decoder>();
        const int streams = g_quick ? 3000 : 20000;
        uint64_t frames = 0, bytes = 0, errors = 0;
        int mismatches = 0;
        for (int it = 0; it < streams; ++it) {
            std::vector<uint8_t> s;
            const int mode = int(Rnd(4));
            if (mode == 0) {                       // pure noise
                s.resize(Rnd(70000));
                RndBytes(s.data(), s.size());
            } else {                               // frames, then maybe noise / a bad header / a cut
                const int nf = int(Rnd(40));
                for (int k = 0; k < nf; ++k) {
                    const uint32_t len = Rnd(8) == 0 ? 1 + Rnd(uint32_t(NP::kMaxFrameLen)) : 1 + Rnd(300);
                    const size_t at = s.size();
                    s.resize(at + 2 + len);
                    NP::Put16(&s[at], len);
                    RndBytes(&s[at + 2], len);
                }
                if (mode == 2) { const size_t at = s.size(); s.resize(at + 2); NP::Put16(&s[at], Rnd(2) ? 0 : 32769 + Rnd(30000)); }
                if (mode == 3 && !s.empty()) s.resize(s.size() - Rnd(uint32_t(std::min<size_t>(s.size(), 400))));
                const size_t tail = Rnd(3) == 0 ? Rnd(100) : 0;
                const size_t at = s.size();
                s.resize(at + tail);
                RndBytes(s.data() + at, tail);
            }
            std::vector<RefFrame> ref;
            bool refErr = false;
            RefParse(s, ref, refErr);
            dec->Reset();
            size_t pos = 0, fi = 0;
            bool err = false, headerSeen = false, bad = false;
            NP::FrameView fv;
            while (pos <= s.size() && !err && !bad) {
                size_t chunk = Rnd(4) == 0 ? 1 + Rnd(3) : 1 + Rnd(9000);
                if (chunk > s.size() - pos) chunk = s.size() - pos;
                const uint8_t* p = s.data() + pos;
                size_t n = chunk;
                for (;;) {
                    const NP::Decoder::Step st = dec->Consume(p, n, fv);
                    if (st == NP::Decoder::Step::NeedMore) break;
                    if (st == NP::Decoder::Step::Error) { err = true; break; }
                    if (st == NP::Decoder::Step::Header) {
                        if (headerSeen || fv.len > NP::kMaxPayload) bad = true;
                        headerSeen = true;
                        continue;
                    }
                    if (!headerSeen || fi >= ref.size() || fv.type != ref[fi].type || fv.len != ref[fi].payload.size() ||
                        (fv.len && std::memcmp(fv.payload, ref[fi].payload.data(), fv.len) != 0) || fv.wire + 3 != fv.payload)
                        bad = true;
                    headerSeen = false;
                    ++fi;
                }
                pos += chunk;
                if (chunk == 0) break;
            }
            if (bad || fi != ref.size() || err != refErr) ++mismatches;
            frames += fi;
            bytes += s.size();
            errors += err;
        }
        Check(mismatches == 0, "decoder: %d random streams (%.0f MB, %llu frames, %llu ending in a bad length) cut at random places - equal to the reference: %d mismatches",
              streams, double(bytes) / 1e6, (unsigned long long)frames, (unsigned long long)errors, mismatches);
        // Reject() on Header stops the stream for good
        dec->Reset();
        std::vector<uint8_t> two = Cat({ Fr(T_MSG, 8), Fr(T_MSG, 8) });
        const uint8_t* p = two.data();
        size_t n = two.size();
        NP::FrameView fv;
        const bool hdr = dec->Consume(p, n, fv) == NP::Decoder::Step::Header;
        dec->Reject();
        Check(hdr && dec->Consume(p, n, fv) == NP::Decoder::Step::Error && dec->Consume(p, n, fv) == NP::Decoder::Step::Error,
              "decoder: Reject() after Header -> Error from then on");
    }
    // (b) the frame window against a reference
    {
        int bad = 0;
        for (int i = 0; i < 1000000; ++i) {
            const bool set = Rnd(10) != 0;
            const uint16_t ce = uint16_t(Rnd(4) == 0 ? g_rng() : 100 + Rnd(3));
            const uint16_t e = uint16_t(Rnd(4) == 0 ? g_rng() : ce + int(Rnd(3)) - 1);
            const uint32_t first = uint32_t(Rnd(2) ? g_rng() : 1000 + Rnd(10));
            const uint32_t span = Rnd(70000);
            const uint32_t f = uint32_t(Rnd(3) == 0 ? g_rng() : first + Rnd(span + 3) - 1);
            NP::WindowVerdict want;
            if (!set) want = NP::WindowVerdict::Closed;
            else if (int16_t(uint16_t(e - ce)) < 0) want = NP::WindowVerdict::Stale;
            else if (int16_t(uint16_t(e - ce)) > 0) want = NP::WindowVerdict::Future;
            else if (f < first) want = NP::WindowVerdict::TooOld;
            else if (uint64_t(f) - first > span) want = NP::WindowVerdict::TooFar;
            else want = NP::WindowVerdict::Ok;
            bad += NP::CheckFrameWindow(set, ce, first, span, e, f) != want;
        }
        Check(bad == 0, "frame window: 1 000 000 random cases equal to the reference (%d differ)", bad);
    }
    // (c) live, after authentication: random bytes both ways; nothing may crash, the witness keeps talking
    {
        NetLimits L;
        Node h("host9"), w("witness9");
        const uint16_t port = StartHost(h, HostCfg(h, 4, &L));
        const int ws = JoinOk(h, w, JoinCfg(w, port, &L));
        h.net.SetFrameWindow(1, 0, 1000);
        w.net.SetFrameWindow(1, 0, 1000);     // random INPUT the host accepts reaches the witness by relay
        const int rounds = g_quick ? 30 : 150;
        int toHost = 0, toClient = 0, joined = 0;
        std::map<std::string, int> outcomes;
        for (int r = 0; r < rounds; ++r) {
            Node a("fuzz9");
            const int slot = JoinOk(h, a, JoinCfg(a, port, &L, "", false));
            if (slot < 1) continue;
            ++joined;
            a.net.SetFrameWindow(1, 0, 1000);
            std::vector<uint8_t> g;
            const int mode = int(Rnd(3));
            if (mode == 0) { g.resize(1 + Rnd(4096)); RndBytes(g.data(), g.size()); }
            else if (mode == 1) {
                // plausible frames of every type with random sizes, then noise
                static const uint8_t types[] = { NP::T_PING, NP::T_PONG, NP::T_BYE, NP::T_FILE_BEGIN, NP::T_FILE_DATA, NP::T_FILE_END,
                                                 NP::T_FILE_ABORT, NP::T_AUTH, T_MSG, T_INPUT, T_HOSTONLY, T_BIG, 0x7F, 0x00 };
                const int nf = 1 + int(Rnd(12));
                for (int k = 0; k < nf; ++k) {
                    std::vector<uint8_t> f = Fr(types[Rnd(sizeof types)], Rnd(64));
                    RndBytes(f.data() + 3, f.size() - 3);
                    if (Rnd(3) == 0 && f.size() > 9) { NP::Put16(f.data() + 3, 1); NP::Put32(f.data() + 5, Rnd(1200)); }
                    g.insert(g.end(), f.begin(), f.end());
                }
                const size_t at = g.size();
                g.resize(at + Rnd(64));
                RndBytes(g.data() + at, g.size() - at);
            } else {
                g = Hdr(uint16_t(g_rng()), uint8_t(g_rng()), Rnd(2000));
                RndBytes(g.data() + 3, g.size() - 3);
            }
            if (r % 2 == 0) { a.net.DebugSendRaw(0, g.data(), g.size()); ++toHost; }
            else { h.net.DebugSendRaw(slot, g.data(), g.size()); ++toClient; }
            PumpFor(30);
            a.net.Shutdown(100);
            const NetEvent e = WaitHostDrop(h, slot);
            std::string key = std::string(r % 2 == 0 ? "to host: " : "to client: ") +
                              (e.kind == NetEventKind::None ? "none" : RName(NetReason(e.a)));
            if (e.kind != NetEventKind::None && NetReason(e.a) == NetReason::Protocol) key += std::string("/") + EName(e.b);
            ++outcomes[key];
            h.msgs.clear();
            h.files.clear();
            if (r % 25 == 24 && !QuickExchange(h, ws, w, 0, 20)) { Check(false, "witness after round %d", r); break; }
        }
        Check(joined == rounds && h.fatal == 0 && h.net.Running(), "%d rounds of random bytes after authentication (%d to the host, %d to a client): no crash, no fatal error",
              joined, toHost, toClient);
        for (const auto& kv : outcomes) Note("outcome %-34s %d", kv.first.c_str(), kv.second);
        Check(!w.Find(NetEventKind::LinkLost) && QuickExchange(h, ws, w, 0), "the witness stayed connected and still talks");

        // (d) before authentication: random bytes of random length from many addresses
        NetLimits L2;
        L2.maxBadPerAddress = 1000000;
        L2.maxBadTotal = 1000000;
        L2.authTimeoutMs = 300;
        L2.maxPreAuth = 8;
        Node h2("host9b"), w2("witness9b");
        const uint16_t port2 = StartHost(h2, HostCfg(h2, 2, &L2));
        const int conns = g_quick ? 60 : 300;
        int sent = 0;
        for (int i = 0; i < conns; ++i) {
            Raw r;
            char local[32];
            _snprintf_s(local, sizeof local, _TRUNCATE, "127.0.%u.%u", 1 + Rnd(200), 2 + Rnd(250));
            if (!r.Connect(local, port2)) continue;
            uint8_t ch[NP::kChallengeWire];
            if (Rnd(4)) r.RecvExact(ch, int(sizeof ch), 1000);
            std::vector<uint8_t> g(Rnd(4) == 0 ? NP::kAuthWire : Rnd(160));
            RndBytes(g.data(), g.size());
            if (Rnd(2) && g.size() >= 3) { NP::Put16(g.data(), NP::kAuthSize + 1); g[2] = NP::T_AUTH; }
            if (!g.empty()) r.SendAll(g.data(), g.size());
            ++sent;
            if (Rnd(5) == 0) { int b = 0; r.WaitClose(1000, b); }
            r.Close();
            PumpAll();
        }
        WaitFor([&] { NetStats s = h2.Stats(); return s.authBadMac + s.authTimeout + s.authClosedEarly >= uint32_t(sent); }, 3000);
        const NetStats s = h2.Stats();
        Check(s.authOk == 0 && !h2.Find(NetEventKind::PeerJoined), "%d unauthenticated connections with random bytes: none admitted (bad mac %u, timeout %u, closed early %u)",
              sent, s.authBadMac, s.authTimeout, s.authClosedEarly);
        Check(JoinOk(h2, w2, JoinCfg(w2, port2, &L2)) == 1 && h2.fatal == 0, "the host still admits the right password afterwards");
    }
}

// =====================================================================================================

struct TestDef { const char* id; const char* title; void (*fn)(); };

int main(int argc, char** argv)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpf = f.QuadPart;
    g_timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    if (!g_timer) g_timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);

    uint64_t seed = 20261129;
    std::string only;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--quick")) g_quick = true;
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = _strtoui64(argv[++i], nullptr, 10);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) g_outDir = argv[++i];
        else if (!std::strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
    }
    if (g_outDir.empty()) {
        char exe[MAX_PATH];
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string d(exe);
        d = d.substr(0, d.find_last_of('\\'));      // ...\Release
        g_outDir = d.substr(0, d.find_last_of('\\'));
    }
    g_rng.seed(seed);
    g_out = fopen((g_outDir + "\\net_test_result.txt").c_str(), "wb");
    g_log = fopen((g_outDir + "\\net_test_log.txt").c_str(), "wb");

    SYSTEMTIME lt;
    GetLocalTime(&lt);
    Out("net_test (WP-02, A0.4) %04u-%02u-%02u %02u:%02u:%02u  seed %llu%s\n", lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond,
        (unsigned long long)seed, g_quick ? "  --quick" : "");
    Out("protocol v%u, frame <= %u B, file <= %u B in chunks <= %u B, PBKDF2 %u iterations; loopback only\n\n",
        NP::kVersion, unsigned(NP::kMaxFrameLen), unsigned(NP::kMaxFileSize), unsigned(NP::kMaxFileChunk), NP::kPbkdf2Iterations);

    static TestRec recs[] = {
        { "T0", "environment: delay-loaded ws2_32/bcrypt, elevation" },
        { "T1", "policy: loopback-only bind, argument checks" },
        { "T2", "A0.4  100 000 messages, lag 80+-30 ms, in order" },
        { "T3", "A0.4  file 1 MB (and 8 MB), checks of size and type" },
        { "T4", "A0.4  disconnect, return with the token; half-open; kick" },
        { "T5", "A0.4  wrong password rejected before parsing" },
        { "T6", "A0.4  attempt limits" },
        { "T7", "A0.4  malformed and oversized messages drop the link, no crash" },
        { "T8", "A0.4  four players (star through the host)" },
        { "T9", "fuzz: decoder, frame window, live streams before / after auth" },
    };
    void (*fns[])() = { T0_Env, T1_Policy, T2_Stream, T3_Files, T4_Return, T5_Password, T6_Limits, T7_Malformed, T8_Four, T9_Fuzz };
    const int nt = int(sizeof fns / sizeof fns[0]);
    int failedTests = 0;
    const int64_t tAll = NowUs();
    for (int i = 0; i < nt; ++i) {
        TestRec& t = recs[i];
        if (!only.empty() && i != 0 && only.find(t.id) == std::string::npos) continue;
        g_cur = &t;
        Out("%s  %s\n", t.id, t.title);
        LogMark("==== %s %s", t.id, t.title);
        const int64_t t0 = NowUs();
        fns[i]();
        t.secs = double(NowUs() - t0) / 1e6;
        if (t.fails) ++failedTests;
        Out("  => %s  (%d checks, %d failed, %.1f s)\n\n", t.fails ? "FAIL" : "PASS", t.checks, t.fails, t.secs);
    }
    Out("summary (%.1f s):\n", double(NowUs() - tAll) / 1e6);
    for (int i = 0; i < nt; ++i)
        if (recs[i].checks) Out("  %-4s %s  %s\n", recs[i].id, recs[i].fails ? "FAIL" : "PASS", recs[i].title);
    Out("%s\n", failedTests ? "RESULT: FAIL" : "RESULT: PASS");
    if (g_out) fclose(g_out);
    if (g_log) fclose(g_log);
    return failedTests ? 1 : 0;
}
