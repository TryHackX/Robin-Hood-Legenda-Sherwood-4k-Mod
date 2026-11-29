// lockstep_test.cpp - WP-20: the co-op lockstep core (src\coop\coop_lockstep.*) without the game
// (docs\COOP_PLAN.md 6.2, 8.2; notes and results: docs\coop\WP-20.md).
//
// L0..L7 drive the core in a virtual world: an artificial deterministic simulation (integer units, an
// MSVC-style rand(), exclusive locks taken in command order, a hash of every command applied) played by
// 2-4 players; a virtual star network (every link in order, with lag and jitter; the host relays INPUT at
// arrival and stamps the player byte, like coop_net; the frame window checked at the host's receipt and
// at every Poll with NetProto::CheckFrameWindow); and a virtual clock. L8 runs the same simulation over
// the real transport (src\coop\coop_net.*) on 127.0.0.1, in real time.
//
//   lockstep_test.exe [--quick] [--seed N] [--out DIR] [--only L2,L8]
//
// Output: DIR\lockstep_test_result.txt (verdicts and measurements), DIR\lockstep_test_log.txt (notices of
// the cores, the transport log of L8). DIR defaults to the folder above the exe's (tools\out\coop\ut_lockstep).

#include <windows.h>

#include "coop_lockstep.h"
#include "coop_net.h"
#include "coop_proto_lockstep.h"
#include "coop_proto_net.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace Coop;
namespace LP = Coop::LockProto;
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

static FILE*       g_out = nullptr;
static FILE*       g_log = nullptr;
static std::mutex  g_logMx;
static std::string g_outDir;
static bool        g_quick = false;
static uint64_t    g_seed = 20261129;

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

static void LogLine(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lk(g_logMx);
    if (g_log) { fputs(buf, g_log); fputc('\n', g_log); }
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

static std::string Fmt(const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    return buf;
}

static std::string NoticeLine(const LsNotice& n)
{
    std::string s = Fmt("%-12s epoch %u tick %u", Lockstep::NoticeText(n.kind), n.epoch, n.tick);
    switch (n.kind) {
    case LsNoticeKind::Stall:
    case LsNoticeKind::StallTimeout: s += Fmt(" missing 0x%X, waiting %u ms", n.players, n.ms); break;
    case LsNoticeKind::StallEnd:     s += Fmt(" ran after %u ms", n.ms); break;
    case LsNoticeKind::Divergence:   s += Fmt(" player 0x%X: local %016llX remote %016llX", n.players, (unsigned long long)n.local,
                                          (unsigned long long)n.remote); break;
    case LsNoticeKind::DelayChanged: s += Fmt(" D %u -> %u from tick %u", n.oldDelay, n.newDelay, n.tick + 1); break;
    }
    return s;
}

// =====================================================================================================
// the artificial simulation
// =====================================================================================================

struct Fnv {
    uint64_t h = 1469598103934665603ull;
    void Byte(uint8_t b) { h ^= b; h *= 1099511628211ull; }
    void U32(uint32_t v) { for (int i = 0; i < 4; ++i) Byte(uint8_t(v >> (8 * i))); }
    void U64(uint64_t v) { U32(uint32_t(v)); U32(uint32_t(v >> 32)); }
    void Bytes(const uint8_t* p, size_t n) { for (size_t i = 0; i < n; ++i) Byte(p[i]); }
};

constexpr int kUnits = 24;
constexpr int kContests = 8;

enum : uint8_t { OP_SELECT = 1, OP_RELEASE, OP_MOVE, OP_STRIKE, OP_CONTEST, OP_NOISE, OP_TAG };

struct Unit {
    int32_t  x, y, tx, ty, hp;
    uint32_t kills;
    uint8_t  holder, pad[3];
};

// Everything a SYNC carries; no pointers.
struct SimState {
    Unit     u[kUnits];
    uint32_t holdrand;
    uint32_t ticks;
    uint32_t sessions;
    uint32_t contestTick[kContests];
    uint8_t  contestWinner[kContests];
    uint64_t cmdHash;
};
static_assert(std::is_trivially_copyable_v<SimState>, "SimState travels as bytes");

// What the harness wants to see of the execution (not part of the state).
struct SimTrace {
    struct Contest { uint16_t epoch; uint32_t tick; uint8_t player; bool won; };
    struct Tag { uint16_t epoch; uint8_t player; uint32_t addTick, execTick, seq; };
    std::vector<Contest> contests;
    std::vector<Tag> tags;
    uint16_t epoch = 0;
};

struct Sim {
    SimState  s;
    SimTrace* trace = nullptr;

    void Init(uint32_t seed)
    {
        std::memset(&s, 0, sizeof s);
        s.holdrand = seed;
        s.cmdHash = 1469598103934665603ull;
        for (Unit& a : s.u) {
            a.x = Rand() % 1000;
            a.y = Rand() % 1000;
            a.tx = a.x;
            a.ty = a.y;
            a.hp = 100;
            a.holder = 0xFF;
        }
    }

    int32_t Rand()          // the game's rand(): MSVC LCG
    {
        s.holdrand = s.holdrand * 214013u + 2531011u;
        return int32_t((s.holdrand >> 16) & 0x7FFF);
    }

    void Mix(uint32_t a, uint32_t b, const uint8_t* d, size_t n)
    {
        Fnv f;
        f.h = s.cmdHash;
        f.U32(a);
        f.U32(b);
        f.U32(uint32_t(n));
        f.Bytes(d, n);
        s.cmdHash = f.h;
    }

    void ApplyEvent(uint8_t player, const uint8_t* d, size_t n, uint32_t tick)
    {
        Mix(tick, player, d, n);
        if (n < 1) return;
        switch (d[0]) {
        case OP_SELECT:
            if (n >= 2) {
                Unit& a = s.u[d[1] % kUnits];
                if (a.holder == 0xFF && a.hp > 0) a.holder = player;      // exclusive: the first one takes it
            }
            break;
        case OP_RELEASE:
            if (n >= 2) {
                Unit& a = s.u[d[1] % kUnits];
                if (a.holder == player) a.holder = 0xFF;
            }
            break;
        case OP_MOVE:
            if (n >= 5) {
                const int32_t x = int16_t(LP::Get16(d + 1)), y = int16_t(LP::Get16(d + 3));
                for (int i = 0; i < kUnits; ++i)
                    if (s.u[i].holder == player) { s.u[i].tx = x + (i % 5) * 9; s.u[i].ty = y + (i / 5) * 9; }
            }
            break;
        case OP_STRIKE:
            if (n >= 2) {
                const int t = d[1] % kUnits;
                for (int i = 0; i < kUnits; ++i) {
                    Unit& a = s.u[i];
                    Unit& b = s.u[t];
                    if (a.holder != player || i == t || b.hp <= 0) continue;
                    if (std::abs(a.x - b.x) + std::abs(a.y - b.y) >= 700) continue;
                    b.hp -= 1 + Rand() % 12;
                    if (b.hp <= 0) ++a.kills;
                }
            }
            break;
        case OP_CONTEST:
            if (n >= 2) {
                const int c = d[1] % kContests;
                const bool won = s.contestTick[c] != tick + 1;
                if (won) { s.contestTick[c] = tick + 1; s.contestWinner[c] = player; }
                if (trace) trace->contests.push_back({ trace->epoch, tick, player, won });
            }
            break;
        case OP_TAG:
            if (n >= 9 && trace) trace->tags.push_back({ trace->epoch, player, LP::Get32(d + 1), tick, LP::Get32(d + 5) });
            break;
        default:
            break;          // OP_NOISE: only hashed
        }
    }

    void ApplySession(uint8_t kind, const uint8_t* d, size_t n, uint32_t tick)
    {
        Mix(tick, 0x100u + kind, d, n);
        ++s.sessions;
        if (kind == LP::C_DESELECT_ALL) {
            for (Unit& a : s.u) a.holder = 0xFF;
        } else if (kind == LP::C_TEST_CHEAT) {
            for (Unit& a : s.u) if (a.hp > 0) a.hp = 100;
        }
    }

    void Step()
    {
        ++s.ticks;
        for (Unit& a : s.u) {
            if (a.hp <= 0) {
                a.x = Rand() % 1000;
                a.y = Rand() % 1000;
                a.tx = a.x;
                a.ty = a.y;
                a.hp = 100;
                a.holder = 0xFF;
                continue;
            }
            a.x += std::clamp(a.tx - a.x, -3, 3);
            a.y += std::clamp(a.ty - a.y, -3, 3);
        }
        if (s.ticks % 7 == 0) {
            const int j = Rand() % kUnits;
            s.u[j].hp -= Rand() % 6;
        }
    }

    uint64_t Hash() const
    {
        Fnv f;
        for (const Unit& a : s.u) {
            f.U32(uint32_t(a.x)); f.U32(uint32_t(a.y)); f.U32(uint32_t(a.tx)); f.U32(uint32_t(a.ty));
            f.U32(uint32_t(a.hp)); f.U32(a.kills); f.Byte(a.holder);
        }
        f.U32(s.holdrand);
        f.U32(s.ticks);
        f.U32(s.sessions);
        for (int i = 0; i < kContests; ++i) { f.U32(s.contestTick[i]); f.Byte(s.contestWinner[i]); }
        f.U64(s.cmdHash);
        return f.h;
    }
};

static std::vector<uint8_t> RandomEvent(std::mt19937_64& r)
{
    std::vector<uint8_t> e;
    const uint32_t k = uint32_t(r() % 100);
    if (k < 25) {
        e = { OP_SELECT, uint8_t(r() % kUnits) };
    } else if (k < 40) {
        e = { OP_RELEASE, uint8_t(r() % kUnits) };
    } else if (k < 65) {
        const uint32_t x = uint32_t(r() % 1000), y = uint32_t(r() % 1000);
        e = { OP_MOVE, uint8_t(x), uint8_t(x >> 8), uint8_t(y), uint8_t(y >> 8) };
    } else if (k < 85) {
        e = { OP_STRIKE, uint8_t(r() % kUnits) };
    } else {
        e.resize(1 + size_t(r() % LP::kMaxEventBytes));
        e[0] = OP_NOISE;
        for (size_t i = 1; i < e.size(); ++i) e[i] = uint8_t(r());
    }
    return e;
}

// Session messages of the tests (the real ones belong to coop_session): SYNC carries the state of the
// host after its last tick, PARK tells a connected player that it is not in the next epoch.
enum : uint8_t { T_SYNC = 0x30, T_PARK = 0x31 };
constexpr size_t kSyncHeader = 8;     // u16 epoch, u8 members, u8 delay, u32 state size

static std::vector<uint8_t> MakeSync(uint16_t epoch, uint8_t members, uint8_t delay, const SimState& s)
{
    std::vector<uint8_t> b(kSyncHeader + sizeof(SimState));
    LP::Put16(b.data(), epoch);
    b[2] = members;
    b[3] = delay;
    LP::Put32(b.data() + 4, uint32_t(sizeof(SimState)));
    std::memcpy(b.data() + kSyncHeader, &s, sizeof(SimState));
    return b;
}

static bool ParseSync(const uint8_t* p, size_t n, uint16_t& epoch, uint8_t& members, uint8_t& delay, SimState& s)
{
    if (n != kSyncHeader + sizeof(SimState) || LP::Get32(p + 4) != sizeof(SimState)) return false;
    epoch = uint16_t(LP::Get16(p));
    members = p[2];
    delay = p[3];
    std::memcpy(&s, p + kSyncHeader, sizeof(SimState));
    return true;
}

// =====================================================================================================
// L0 units: the wire format and the checks of the core
// =====================================================================================================

struct TF {      // an INPUT payload built by hand
    uint16_t epoch = 5;
    uint32_t frame = 0;
    uint8_t  player = 1;
    uint8_t  flags = 0;
    uint32_t closedAt = 0;
    std::vector<std::pair<uint32_t, uint64_t>> hashes;
    std::vector<std::vector<uint8_t>> ctl;      // kind, then payload
    std::vector<std::vector<uint8_t>> ev;

    std::vector<uint8_t> Bytes() const
    {
        std::vector<uint8_t> b(LP::kInputHeader);
        LP::InputHeader h;
        h.epoch = epoch;
        h.frame = frame;
        h.player = player;
        h.flags = flags;
        h.closedAt = closedAt;
        h.nHash = uint8_t(hashes.size());
        h.nCtl = uint8_t(ctl.size());
        h.nEvents = uint16_t(ev.size());
        LP::PutInputHeader(b.data(), h);
        for (const auto& x : hashes) {
            uint8_t q[12];
            LP::Put32(q, x.first);
            LP::Put64(q + 4, x.second);
            b.insert(b.end(), q, q + 12);
        }
        for (const auto& c : ctl) {
            b.push_back(c[0]);
            b.push_back(uint8_t(c.size() - 1));
            b.insert(b.end(), c.begin() + 1, c.end());
        }
        for (const auto& e : ev) {
            b.push_back(uint8_t(e.size()));
            b.insert(b.end(), e.begin(), e.end());
        }
        return b;
    }
};

static uint64_t g_fakeMs = 1000;
static uint64_t FakeClock(void*) { return g_fakeMs; }

static LsConfig FakeCfg()
{
    LsConfig c;
    c.clockMs = FakeClock;
    return c;
}

static LsEpoch Ep(uint16_t epoch, uint8_t members, uint8_t local, uint8_t delay)
{
    LsEpoch e;
    e.epoch = epoch;
    e.members = members;
    e.localPlayer = local;
    e.delay = delay;
    return e;
}

static void L0_Units()
{
    using IE = LP::InputErr;
    // ---- ParseInput ----
    {
        TF f;
        f.frame = 7; f.player = 2; f.closedAt = 4;
        f.hashes = { { 2, 0x1122334455667788ull }, { 3, 0x99ull } };
        f.ctl = { { LP::C_SET_DELAY, 5 } };
        f.ev = { { 1, 2, 3 }, { 9 }, std::vector<uint8_t>(LP::kMaxEventBytes, 0xAB) };
        const auto b = f.Bytes();
        LP::InputView v;
        const IE e = LP::ParseInput(b.data(), b.size(), v);
        Check(e == IE::None && v.h.frame == 7 && v.h.player == 2 && v.h.closedAt == 4 && v.h.nHash == 2 && v.h.nCtl == 1 &&
              v.h.nEvents == 3 && LP::Get64(v.hashes + 4) == 0x1122334455667788ull && v.ctlLen == 3 && v.eventsLen == 4 + 2 + 129,
              "ParseInput: 2 hashes, 1 control record, 3 events (one of %u B) - %zu B parsed back", unsigned(LP::kMaxEventBytes), b.size());

        struct M { const char* what; std::vector<uint8_t> bytes; IE want; };
        std::vector<M> ms;
        { auto x = b; x.resize(15); ms.push_back({ "15 bytes", x, IE::Short }); }
        { ms.push_back({ "kMaxInputPayload + 1 bytes", std::vector<uint8_t>(LP::kMaxInputPayload + 1, 0), IE::Long }); }
        { TF g = f; g.flags = 1; ms.push_back({ "flags 1", g.Bytes(), IE::Flags }); }
        { TF g; g.ev.assign(65, { 1 }); ms.push_back({ "65 events", g.Bytes(), IE::Counts }); }
        { TF g; for (uint32_t i = 0; i < 33; ++i) g.hashes.push_back({ i, i }); ms.push_back({ "33 hashes", g.Bytes(), IE::Counts }); }
        { TF g; g.ctl.assign(9, { LP::C_DESELECT_ALL }); ms.push_back({ "9 control records", g.Bytes(), IE::Counts }); }
        { TF g; g.hashes = { { 1, 2 } }; auto x = g.Bytes(); x.resize(x.size() - 6); ms.push_back({ "hash entry cut", x, IE::HashBlock }); }
        { TF g; std::vector<uint8_t> c(1 + 33, 7); c[0] = LP::C_DESELECT_ALL; g.ctl = { c }; ms.push_back({ "control record of 33 B", g.Bytes(), IE::CtlLen }); }
        { TF g; g.ctl = { { LP::C_DESELECT_ALL, 1, 2, 3 } }; auto x = g.Bytes(); x.resize(x.size() - 1); ms.push_back({ "control record cut", x, IE::CtlBlock }); }
        { TF g; g.ev = { {} }; ms.push_back({ "event of 0 B", g.Bytes(), IE::EventLen }); }
        { TF g; g.ev = { std::vector<uint8_t>(LP::kMaxEventBytes + 1u, 1) }; ms.push_back({ "event of 129 B", g.Bytes(), IE::EventLen }); }
        { TF g; g.ev = { { 1, 2, 3 } }; auto x = g.Bytes(); x.resize(x.size() - 1); ms.push_back({ "event cut", x, IE::EventBlock }); }
        { TF g; g.ev = { { 1 } }; auto x = g.Bytes(); x.push_back(0); ms.push_back({ "one byte after the last event", x, IE::Trailing }); }
        size_t good = 0;
        for (const M& m : ms) {
            LP::InputView w;
            const IE r = LP::ParseInput(m.bytes.data(), m.bytes.size(), w);
            if (r == m.want) ++good; else Note("%s: %s instead of %s", m.what, LP::InputErrText(r), LP::InputErrText(m.want));
        }
        Check(good == ms.size(), "ParseInput refuses %zu malformed payloads, each with the expected error", ms.size());
        Check(LP::kMaxInputPayload <= NP::kMaxPayload && LP::kInputStampOffset >= NP::kWindowedHeader && LP::kMaxPlayers == NP::kMaxPlayers &&
              LP::T_INPUT >= NP::kFirstAppType,
              "INPUT fits a transport frame (%zu <= %zu B), stamp offset %zu after the window header, type 0x%02X in the application range",
              LP::kMaxInputPayload, NP::kMaxPayload, LP::kInputStampOffset, LP::T_INPUT);
    }
    // ---- HASH_RING ----
    {
        uint64_t hs[5] = { 1, 2, 3, 0xFFFFFFFFFFFFFFFFull, 5 };
        uint8_t buf[LP::kHashRingHeader + 5 * 8];
        const size_t n = LP::PutHashRing(buf, sizeof buf, 9, 700, hs, 5);
        uint16_t e = 0; uint32_t ft = 0, cnt = 0; const uint8_t* q = nullptr;
        const bool ok = n == sizeof buf && LP::ParseHashRing(buf, n, e, ft, cnt, q) && e == 9 && ft == 700 && cnt == 5 &&
                        LP::Get64(q + 24) == 0xFFFFFFFFFFFFFFFFull;
        const bool bad = !LP::ParseHashRing(buf, n - 1, e, ft, cnt, q) && LP::PutHashRing(buf, sizeof buf - 1, 9, 700, hs, 5) == 0;
        Check(ok && bad, "HASH_RING: written and parsed back; a cut payload and a too small buffer refused");
    }
    // ---- OnInput: every check ----
    {
        Lockstep H;
        H.Configure(FakeCfg());
        Check(H.BeginEpoch(Ep(5, 0x07, 0, 3)) == LsResult::Ok, "host core: epoch 5, players {0,1,2}, D 3");
        struct C { const char* what; TF f; int from; LsInput want; LsError err; };
        auto mk = [](uint8_t player, uint32_t frame, uint32_t closedAt) { TF f; f.player = player; f.frame = frame; f.closedAt = closedAt; return f; };
        std::vector<C> cs;
        cs.push_back({ "player 1 frame 3 (its first)", mk(1, 3, 0), 1, LsInput::Accepted, LsError::None });
        cs.push_back({ "the same frame again", mk(1, 3, 0), 1, LsInput::Rejected, LsError::Sequence });
        cs.push_back({ "a gap (frame 5)", mk(1, 5, 1), 1, LsInput::Rejected, LsError::Sequence });
        { TF f = mk(1, 4, 1); f.epoch = 6; cs.push_back({ "epoch 6 (not begun)", f, 1, LsInput::Rejected, LsError::FutureEpoch }); }
        { TF f = mk(1, 4, 1); f.epoch = 4; cs.push_back({ "epoch 4 (older)", f, 1, LsInput::Ignored, LsError::None }); }
        cs.push_back({ "player 3 (not in the epoch)", mk(3, 3, 0), 3, LsInput::Rejected, LsError::NotMember });
        cs.push_back({ "player 0 (this side)", mk(0, 3, 0), 0, LsInput::Rejected, LsError::FromSelf });
        cs.push_back({ "player 2 on connection 1", mk(2, 3, 0), 1, LsInput::Rejected, LsError::WrongSource });
        cs.push_back({ "closedAt above the frame", mk(1, 4, 5), 1, LsInput::Rejected, LsError::ClosedAt });
        cs.push_back({ "closedAt 4: a tick this side has no frame for yet", mk(1, 4, 4), 1, LsInput::Rejected, LsError::ClosedAt });
        cs.push_back({ "player 1 frame 4, closedAt 1", mk(1, 4, 1), 1, LsInput::Accepted, LsError::None });
        cs.push_back({ "closedAt going back (0 after 1)", mk(1, 5, 0), 1, LsInput::Rejected, LsError::ClosedAt });
        { TF f = mk(1, 5, 2); f.hashes = { { 2, 7 } }; cs.push_back({ "hash of tick 2 in a frame closed at 2", f, 1, LsInput::Rejected, LsError::HashOrder }); }
        { TF f = mk(1, 5, 2); f.hashes = { { 1, 7 }, { 0, 7 } }; cs.push_back({ "hash ticks going down", f, 1, LsInput::Rejected, LsError::HashOrder }); }
        { TF f = mk(1, 5, 2); f.hashes = { { 1, 7 } }; cs.push_back({ "player 1 frame 5 with the hash of tick 1", f, 1, LsInput::Accepted, LsError::None }); }
        { TF f = mk(1, 6, 2); f.hashes = { { 1, 7 } }; cs.push_back({ "the hash of tick 1 again", f, 1, LsInput::Rejected, LsError::HashOrder }); }
        { TF f = mk(1, 6, 2); f.ctl = { { LP::C_DESELECT_ALL } }; cs.push_back({ "control record from a client", f, 1, LsInput::Rejected, LsError::CtlNotHost }); }
        { TF f = mk(1, 6, 2); f.flags = 1; cs.push_back({ "malformed (flags)", f, 1, LsInput::Rejected, LsError::Malformed }); }
        cs.push_back({ "player 1 frame 6 after all the refusals", mk(1, 6, 2), 1, LsInput::Accepted, LsError::None });
        for (uint32_t fr = 3; fr <= 18; ++fr) cs.push_back({ nullptr, mk(2, fr, 3), 2, LsInput::Accepted, LsError::None });
        cs.push_back({ "player 2 frame 19 (> 3 closed + kMaxDelay 15)", mk(2, 19, 4), 2, LsInput::Rejected, LsError::TooFar });
        int good = 0, total = 0;
        for (C& c : cs) {
            const auto b = c.f.Bytes();
            LsInputInfo info;
            const LsInput r = H.OnInput(b.data(), b.size(), c.from, &info);
            const bool ok = r == c.want && info.error == c.err;
            ++total;
            if (ok) ++good;
            if (!c.what) continue;
            if (!ok) Note("%s: %d/%s instead of %d/%s", c.what, int(r), Lockstep::ErrorText(info.error), int(c.want), Lockstep::ErrorText(c.err));
        }
        Check(good == total, "host core: %d frames, each accepted / ignored / refused as expected (Sequence, FutureEpoch, NotMember, FromSelf, "
              "WrongSource, ClosedAt x3, HashOrder x3, CtlNotHost, Malformed, TooFar)", total);
        Check(H.ReceivedFrames(1) == 7 && H.ReceivedFrames(2) == 19, "refused frames changed nothing: player 1 has frames 0..6, player 2 0..18 (%u, %u)",
              H.ReceivedFrames(1), H.ReceivedFrames(2));
        const LsWindow w = H.Window();
        Check(!w.parked && w.epoch == 5 && w.first == 0 && w.span == 18,
              "window before the first attempt: epoch 5, frames 0..18 (D 3 implicit frames + kMaxDelay 15) - got %u, %u..%u",
              w.epoch, w.first, w.first + w.span);

        Lockstep Cl;
        Cl.Configure(FakeCfg());
        Cl.BeginEpoch(Ep(5, 0x07, 1, 3));
        std::vector<C> cc;
        { TF f = mk(0, 3, 0); f.ctl = { { 0x20 } }; cc.push_back({ "host frame with an unknown control kind", f, 0, LsInput::Rejected, LsError::CtlKind }); }
        { TF f = mk(0, 3, 0); f.ctl = { { LP::C_SET_DELAY, 16 } }; cc.push_back({ "SET_DELAY 16", f, 0, LsInput::Rejected, LsError::CtlValue }); }
        { TF f = mk(0, 3, 0); f.ctl = { { LP::C_SET_DELAY, 1, 2 } }; cc.push_back({ "SET_DELAY of 2 bytes", f, 0, LsInput::Rejected, LsError::CtlValue }); }
        cc.push_back({ "player 2 on connection 2 (a client hears only the host)", mk(2, 3, 0), 2, LsInput::Rejected, LsError::WrongSource });
        { TF f = mk(0, 3, 0); f.ctl = { { LP::C_DESELECT_ALL }, { LP::C_SET_DELAY, 4 } }; cc.push_back({ "host frame: session command + SET_DELAY 4", f, 0, LsInput::Accepted, LsError::None }); }
        cc.push_back({ "player 2 relayed by the host (connection 0)", mk(2, 3, 0), 0, LsInput::Accepted, LsError::None });
        int g2 = 0;
        for (C& c : cc) {
            const auto b = c.f.Bytes();
            LsInputInfo info;
            const LsInput r = Cl.OnInput(b.data(), b.size(), c.from, &info);
            if (r == c.want && info.error == c.err) ++g2;
            else Note("%s: %d/%s instead of %d/%s", c.what, int(r), Lockstep::ErrorText(info.error), int(c.want), Lockstep::ErrorText(c.err));
        }
        Check(g2 == int(cc.size()), "client core: %zu frames as expected (CtlKind, CtlValue x2, WrongSource; session command and relayed frame accepted)", cc.size());

        Lockstep X;
        const auto b = mk(1, 3, 0).Bytes();
        Check(X.OnInput(b.data(), b.size(), 1) == LsInput::Ignored && X.Attempt().gate == LsGate::NoEpoch && X.Complete(1) == LsResult::BadState,
              "no epoch: frames ignored, gate NoEpoch, Complete refused");
    }
    // ---- the local API ----
    {
        Lockstep H, C;
        H.Configure(FakeCfg());
        C.Configure(FakeCfg());
        int bad = 0;
        bad += H.BeginEpoch(Ep(1, 0x00, 0, 3)) != LsResult::InvalidArg;
        bad += H.BeginEpoch(Ep(1, 0x06, 1, 3)) != LsResult::InvalidArg;      // no host
        bad += H.BeginEpoch(Ep(1, 0x03, 2, 3)) != LsResult::InvalidArg;      // local not a member
        bad += H.BeginEpoch(Ep(1, 0x13, 0, 3)) != LsResult::InvalidArg;      // player 4
        bad += H.BeginEpoch(Ep(1, 0x03, 0, 16)) != LsResult::InvalidArg;     // D above kMaxDelay
        bad += H.BeginEpoch(Ep(7, 0x03, 0, 3)) != LsResult::Ok;
        bad += H.BeginEpoch(Ep(7, 0x03, 0, 3)) != LsResult::InvalidArg;      // not newer
        bad += H.BeginEpoch(Ep(6, 0x03, 0, 3)) != LsResult::InvalidArg;      // older
        bad += H.BeginEpoch(Ep(8, 0x03, 0, 3)) != LsResult::Ok;
        Check(bad == 0, "BeginEpoch refuses: no players, no host, local not a member, player 4, D 16, an epoch not newer than the last");
        C.BeginEpoch(Ep(8, 0x03, 1, 3));
        const uint8_t e1[1] = { 1 };
        const std::vector<uint8_t> e128(LP::kMaxEventBytes, 2), e129(LP::kMaxEventBytes + 1u, 3);
        int ok = 0;
        ok += H.AddEvent(e1, 0) == LsResult::InvalidArg;
        ok += H.AddEvent(e129.data(), e129.size()) == LsResult::InvalidArg;
        ok += H.AddEvent(e128.data(), e128.size()) == LsResult::Ok;
        for (int i = 1; i < LP::kMaxEvents; ++i) ok += H.AddEvent(e1, 1) == LsResult::Ok;
        ok += H.AddEvent(e1, 1) == LsResult::Full;
        ok += H.PendingEvents() == LP::kMaxEvents;
        ok += C.AddSessionCommand(LP::C_DESELECT_ALL, nullptr, 0) == LsResult::NotHost;
        ok += C.RequestDelay(4) == LsResult::NotHost;
        ok += H.AddSessionCommand(LP::C_SET_DELAY, e1, 1) == LsResult::InvalidArg;       // a core kind is not a session command
        ok += H.AddSessionCommand(LP::C_DESELECT_ALL, nullptr, 0) == LsResult::Ok;
        ok += H.RequestDelay(16) == LsResult::InvalidArg;
        ok += H.RequestDelay(5) == LsResult::Ok;
        ok += H.RequestDelay(6) == LsResult::Ok;                                          // replaces the 5
        Check(ok == 12 + LP::kMaxEvents - 1, "AddEvent: 0 and 129 B refused, %u events then Full; session command / SET_DELAY only on the host; "
              "core kind refused as a session command; SET_DELAY 16 refused (%d/%d)", unsigned(LP::kMaxEvents), ok, 12 + LP::kMaxEvents - 1);
        const LsGateInfo g = H.Attempt();
        const uint8_t* d = nullptr;
        size_t n = 0;
        LP::InputView v;
        const bool got = H.NextOutgoing(d, n) && LP::ParseInput(d, n, v) == LP::InputErr::None;
        Check(g.gate == LsGate::Run && got && v.h.frame == 3 && v.h.closedAt == 0 && v.h.nEvents == LP::kMaxEvents && v.h.nCtl == 2 &&
              v.ctl[0] == LP::C_DESELECT_ALL && v.ctl[2] == LP::C_SET_DELAY && v.ctl[4] == 6 && v.h.nHash == 0 && !H.NextOutgoing(d, n),
              "first attempt of tick 0 (D 3): one frame 3, closedAt 0, %u events, the session command and one SET_DELAY 6 (the later request), no hash; "
              "tick 0 runs at once (implicit frames)", unsigned(LP::kMaxEvents));
        size_t ni = 99;
        H.Items(ni);
        const LsGateInfo g2 = H.Attempt();
        Check(ni == 0 && g2.gate == LsGate::Run && g2.tick == 0 && H.Complete(0x42) == LsResult::Ok && H.Complete(0x43) == LsResult::BadState,
              "tick 0 has no items (implicit frames); a second Attempt() before Complete() repeats Run; Complete() twice refused");
        uint64_t hh = 0;
        Check(H.LocalHash(0, hh) && hh == 0x42 && H.NextTick() == 1 && H.Delay() == 3, "hash of tick 0 kept; next tick 1; D still 3 (the change rides in frame 3)");
    }
    // ---- the window and the parking epoch against the transport's own check ----
    {
        Lockstep A;
        A.Configure(FakeCfg());
        const LsWindow w0 = A.Window();
        int stale = 0, ok = 0;
        for (uint32_t e : { 0u, 1u, 2u, 100u, 30000u, 0x7FFEu })
            stale += NP::CheckFrameWindow(true, w0.epoch, w0.first, w0.span, uint16_t(e), 0) == NP::WindowVerdict::Stale;
        Check(w0.parked && stale == 6, "fresh core parks the window at epoch 0x%04X: INPUT of epochs 0..0x7FFE dropped silently by the transport (%d/6)",
              w0.epoch, stale);
        A.BeginEpoch(Ep(5, 0x03, 1, 3));
        const LsWindow w1 = A.Window();
        ok += NP::CheckFrameWindow(true, w1.epoch, w1.first, w1.span, 5, 3) == NP::WindowVerdict::Ok;
        ok += NP::CheckFrameWindow(true, w1.epoch, w1.first, w1.span, 5, 18) == NP::WindowVerdict::Ok;
        ok += NP::CheckFrameWindow(true, w1.epoch, w1.first, w1.span, 5, 19) == NP::WindowVerdict::TooFar;
        ok += NP::CheckFrameWindow(true, w1.epoch, w1.first, w1.span, 4, 3) == NP::WindowVerdict::Stale;
        ok += NP::CheckFrameWindow(true, w1.epoch, w1.first, w1.span, 6, 3) == NP::WindowVerdict::Future;
        A.EndEpoch();
        const LsWindow w2 = A.Window();
        for (uint32_t e : { 4u, 5u, 6u, 7u, 1000u })
            ok += NP::CheckFrameWindow(true, w2.epoch, w2.first, w2.span, uint16_t(e), 3) == NP::WindowVerdict::Stale;
        Check(ok == 10 && w2.parked, "in epoch 5: frames 0..18 Ok, 19 TooFar, epoch 4 Stale, epoch 6 Future; after EndEpoch parked: epochs 4..1000 Stale");
    }
    // ---- D = 0: no implicit frames, the tick waits for everyone's frame 0 ----
    {
        Lockstep A, B;
        A.Configure(FakeCfg());
        B.Configure(FakeCfg());
        A.BeginEpoch(Ep(1, 0x03, 0, 0));
        B.BeginEpoch(Ep(1, 0x03, 1, 0));
        const LsGateInfo a = A.Attempt(), b = B.Attempt();
        const uint8_t* d = nullptr;
        size_t n = 0;
        int moved = 0;
        while (A.NextOutgoing(d, n)) moved += B.OnInput(d, n, 0) == LsInput::Accepted;
        while (B.NextOutgoing(d, n)) moved += A.OnInput(d, n, 1) == LsInput::Accepted;
        const LsGateInfo a2 = A.Attempt(), b2 = B.Attempt();
        Check(a.gate == LsGate::Wait && a.waitMask == 0x02 && b.gate == LsGate::Wait && b.waitMask == 0x01 && moved == 2 &&
              a2.gate == LsGate::Run && b2.gate == LsGate::Run, "D 0: both wait for the other's frame 0 (masks 0x2 / 0x1), run after one exchange");
    }
}

// =====================================================================================================
// L1 the order of commands in a tick
// =====================================================================================================

// Every member closes, all frames go to everyone at once, every member runs - the items of each tick are
// compared with an order computed here independently of the core.
static bool OrderRun(uint8_t members, uint8_t D, uint32_t ticks, std::mt19937_64& rng, std::string& why, uint32_t& itemsChecked)
{
    Lockstep c[4];
    std::vector<int> list;
    for (int p = 0; p < 4; ++p) if (members & (1u << p)) list.push_back(p);
    const uint32_t n = uint32_t(list.size());
    for (int p : list) {
        c[p].Configure(FakeCfg());
        if (c[p].BeginEpoch(Ep(1, members, uint8_t(p), D)) != LsResult::Ok) { why = "BeginEpoch"; return false; }
    }
    std::map<uint32_t, std::vector<std::vector<uint8_t>>> added[4], sess;
    for (uint32_t T = 0; T < ticks; ++T) {
        for (int p : list) {
            const uint32_t k = uint32_t(rng() % 4);
            for (uint32_t j = 0; j < k; ++j) {
                std::vector<uint8_t> e = { uint8_t(p), uint8_t(T), uint8_t(j) };
                e.resize(3 + size_t(rng() % 20), uint8_t(rng()));
                if (c[p].AddEvent(e.data(), e.size()) != LsResult::Ok) { why = "AddEvent"; return false; }
                added[p][T + D].push_back(e);
            }
        }
        if (T % 3 == 0) {
            const uint8_t kind = T % 2 ? LP::C_DESELECT_ALL : LP::C_TEST_CHEAT;
            const uint8_t arg = uint8_t(T);
            c[0].AddSessionCommand(kind, &arg, 1);
            sess[T + D].push_back({ kind, arg });
        }
        for (int p : list) {
            // D 0: frame T is closed only now, so the others' frames are missing; D >= 1: frames T went out D steps ago
            const LsGateInfo g = c[p].Attempt();
            if (D == 0 && n > 1 && g.gate != LsGate::Wait) { why = Fmt("tick %u ran before the exchange", T); return false; }
            if (D > 0 && g.gate != LsGate::Run) { why = Fmt("tick %u waits although its frames were exchanged", T); return false; }
        }
        for (int p : list) {
            const uint8_t* d = nullptr;
            size_t len = 0;
            while (c[p].NextOutgoing(d, len))
                for (int q : list)
                    if (q != p && c[q].OnInput(d, len, -1) != LsInput::Accepted) { why = Fmt("frame refused at tick %u", T); return false; }
        }
        // the expected order, computed here
        std::vector<std::pair<int, std::vector<uint8_t>>> want;     // (-1 - kind) for session commands
        for (const auto& s : sess[T]) want.push_back({ -1 - int(s[0]), std::vector<uint8_t>(s.begin() + 1, s.end()) });
        const uint32_t first = T % n;
        for (uint32_t k = 0; k < n; ++k) {
            const int p = list[(first + k) % n];
            for (const auto& e : added[p][T]) want.push_back({ p, e });
        }
        uint8_t ro[4];
        const uint8_t rn = Lockstep::RotatedOrder(members, T, ro);
        if (rn != n || ro[0] != list[first]) { why = Fmt("RotatedOrder at tick %u", T); return false; }
        std::vector<uint8_t> ref;
        for (int p : list) {
            const LsGateInfo g = c[p].Attempt();
            if (g.gate != LsGate::Run) { why = Fmt("tick %u not ready after the exchange", T); return false; }
            size_t ni = 0;
            const LsItem* it = c[p].Items(ni);
            if (ni != want.size()) { why = Fmt("tick %u player %d: %zu items, want %zu", T, p, ni, want.size()); return false; }
            Fnv f;
            for (size_t i = 0; i < ni; ++i) {
                const auto& w = want[i];
                const bool isSess = w.first < 0;
                const bool match = isSess ? (it[i].kind == LsItemKind::Session && it[i].player == 0 && int(it[i].code) == -1 - w.first)
                                          : (it[i].kind == LsItemKind::Event && int(it[i].player) == w.first);
                if (!match || it[i].len != w.second.size() || std::memcmp(it[i].data, w.second.data(), w.second.size()) != 0) {
                    why = Fmt("tick %u player %d item %zu out of order", T, p, i);
                    return false;
                }
                f.Byte(it[i].player);
                f.Bytes(it[i].data, it[i].len);
                ++itemsChecked;
            }
            if (p == list[0]) ref.assign(reinterpret_cast<const uint8_t*>(&f.h), reinterpret_cast<const uint8_t*>(&f.h) + 8);
            c[p].Complete(f.h);
        }
        added[0].erase(T); added[1].erase(T); added[2].erase(T); added[3].erase(T); sess.erase(T);
    }
    LsStats s;
    c[list[0]].GetStats(s);
    if (n > 1 && (s.hashesCompared == 0 || s.hashMismatches != 0)) { why = "hash exchange"; return false; }
    return true;
}

static void L1_Order()
{
    std::mt19937_64 rng(g_seed ^ 0x1111);
    const uint32_t ticks = g_quick ? 60 : 200;
    struct S { uint8_t members; const char* name; };
    const S sets[] = { { 0x03, "{0,1}" }, { 0x07, "{0,1,2}" }, { 0x0F, "{0,1,2,3}" }, { 0x0D, "{0,2,3}" }, { 0x09, "{0,3}" }, { 0x01, "{0}" } };
    for (const S& s : sets) {
        for (uint8_t D : { uint8_t(0), uint8_t(1), uint8_t(3), uint8_t(7) }) {
            std::string why;
            uint32_t items = 0;
            const bool ok = OrderRun(s.members, D, ticks, rng, why, items);
            Check(ok, "players %-9s D %u: %u ticks, %u items - session commands of the host first, then players from (T mod n), each in "
                  "the order added%s%s", s.name, D, ticks, items, ok ? "" : " - ", why.c_str());
        }
    }
    uint8_t o[4];
    const uint8_t n0 = Lockstep::RotatedOrder(0x0D, 0, o);
    const bool a = n0 == 3 && o[0] == 0 && o[1] == 2 && o[2] == 3;
    Lockstep::RotatedOrder(0x0D, 1, o);
    const bool b = o[0] == 2 && o[1] == 3 && o[2] == 0;
    Lockstep::RotatedOrder(0x0D, 5, o);
    const bool c = o[0] == 3 && o[1] == 0 && o[2] == 2;
    Check(a && b && c, "rotation with a gap in the numbers {0,2,3}: tick 0 -> 0,2,3; tick 1 -> 2,3,0; tick 5 -> 3,0,2");

    // what the core costs the game thread: 4 players, 4 events of 53 B (CmdEvent size, appendix B) per frame
    {
        Lockstep cs[4];
        for (int p = 0; p < 4; ++p) {
            cs[p].Configure(FakeCfg());
            cs[p].BeginEpoch(Ep(1, 0x0F, uint8_t(p), 3));
        }
        const std::vector<uint8_t> ev(53, 0x5A);
        const uint32_t benchTicks = g_quick ? 2000 : 20000;
        uint32_t items = 0;
        const int64_t t0 = NowUs();
        for (uint32_t T = 0; T < benchTicks; ++T) {
            for (int p = 0; p < 4; ++p)
                for (int k = 0; k < 4; ++k) cs[p].AddEvent(ev.data(), ev.size());
            for (int p = 0; p < 4; ++p) cs[p].Attempt();
            for (int p = 0; p < 4; ++p) {
                const uint8_t* d = nullptr;
                size_t len = 0;
                while (cs[p].NextOutgoing(d, len))
                    for (int q = 0; q < 4; ++q) if (q != p) cs[q].OnInput(d, len, -1);
            }
            for (int p = 0; p < 4; ++p) {
                cs[p].Attempt();
                size_t ni = 0;
                cs[p].Items(ni);
                items += uint32_t(ni);
                cs[p].Complete(T);
            }
        }
        const double us = double(NowUs() - t0) / double(benchTicks) / 4.0;
        Check(us < 100.0 && items >= (benchTicks - 3) * 4u * 16u, "cost: %.2f us per tick per player (4 x AddEvent, 2 x Attempt, 3 x OnInput, "
              "Items, Complete; frames of 4 x 53 B; %u ticks, %u items delivered)", us, benchTicks, items);
    }
}

// =====================================================================================================
// the virtual world (L2..L7)
// =====================================================================================================

enum : uint8_t { V_LINKLOST = 0xF0, V_LINKRESTORED = 0xF1, V_PEERLOST = 0xF2, V_PEERRESTORED = 0xF3 };

struct VMsg {
    int64_t at = 0;
    uint8_t type = 0;
    uint8_t from = 0;
    std::vector<uint8_t> data;
};

struct Lag { int64_t meanUs = 0, jitterUs = 0; };

// One direction of one TCP connection: in order, lag + jitter, a stall holds everything.
struct VLink {
    std::deque<VMsg> q;
    int64_t lastAt = 0;
    int64_t holdUntil = 0;
    Lag     lag;
    bool    alive = true;
    std::mt19937_64* rng = nullptr;

    void Push(int64_t t, uint8_t type, uint8_t from, std::vector<uint8_t>&& d)
    {
        if (!alive) return;
        int64_t delay = lag.meanUs;
        if (lag.jitterUs > 0) delay += int64_t((*rng)() % uint64_t(2 * lag.jitterUs + 1)) - lag.jitterUs;
        if (delay < 0) delay = 0;
        int64_t at = t + delay;
        if (at < lastAt) at = lastAt;
        lastAt = at;
        VMsg m;
        m.at = at;
        m.type = type;
        m.from = from;
        m.data = std::move(d);
        q.push_back(std::move(m));
    }
    int64_t Next() const { return q.empty() ? INT64_MAX : std::max(q.front().at, holdUntil); }
};

struct VPlayer {
    int      id = 0;
    Lockstep core;
    Sim      sim;
    SimTrace trace;
    std::mt19937_64 rng;
    // the transport's frame window as the session set it
    bool     twSet = false;
    uint16_t twEpoch = 0;
    uint32_t twFirst = 0;
    uint16_t twSpan = 0;
    std::deque<VMsg> inbox;      // arrived, waiting for Poll
    // pacing
    int64_t  nextPass = 0, tickDue = 0, frozenUntil = 0;
    int64_t  passUs = 4000, passJitterUs = 1500;
    LsPace   hint = LsPace::Normal;
    uint64_t lastAttemptKey = ~0ull;
    bool     linkUp = true;
    // records
    std::map<uint16_t, std::vector<uint64_t>> hashes;
    std::map<uint16_t, uint64_t> h0;
    std::vector<std::pair<int64_t, LsNotice>> notices;
    std::vector<uint32_t> firstDivAtNotice;
    std::function<bool(VPlayer&, uint32_t)> injectIf;
    std::vector<std::pair<uint16_t, uint32_t>> injected;
    std::function<void(VPlayer&, uint32_t)> onTick;
    uint32_t lastDelayTick = 0;
    uint8_t  lastDelayNew = 0xFF;
    uint32_t tagSeq = 0;
    // counters
    uint32_t staleAtPoll = 0, staleAtRecv = 0, windowErrors = 0, rejected = 0, ignored = 0, full = 0;
    uint32_t catchUpRuns = 0, maxWindowUse = 0, maxHashesPerFrame = 0, recordErrors = 0, passes = 0, syncs = 0, parks = 0;
    uint32_t framesOut = 0;
    std::vector<std::string> errs;

    void Err(const std::string& s) { if (errs.size() < 6) errs.push_back(s); }
};

struct WorldCfg {
    int      players = 2;
    uint8_t  delay = 3;
    Lag      lag{ 20000, 5000 };
    int64_t  tickUs = 40000;
    int64_t  passUs = 4000, passJitterUs = 1500;
    int64_t  catchUpUs = 300;
    double   eventRate = 0.06;      // per pass
    uint32_t contestEvery = 25;     // ticks (0 = no contests)
    bool     tagEveryTick = false;
    uint32_t sessionEvery = 150;    // host session command about every N ticks (0 = none)
    uint64_t seed = 1;
    uint32_t stallNoticeMs = 1000, stallTimeoutMs = 5000;
    bool     ignoreCatchUp = false;
    int64_t  detectUs = 0;          // how late a broken link is reported
};

static uint64_t WorldClock(void* ctx);

struct World {
    WorldCfg cfg;
    int      n = 2;
    std::vector<std::unique_ptr<VPlayer>> P;
    VLink    up[4], down[4];
    std::mt19937_64 netRng;
    int64_t  now = 0;
    uint16_t epoch = 0;
    bool     hostConn[4] = {};
    uint8_t  excluded = 0;
    // the host's session policy
    bool     resyncOnLost = true;
    bool     resyncOnLostAfterTimeout = false;
    bool     resyncOnRestore = true;
    bool     resyncOnDivergence = false;
    bool     excludeOnStallTimeout = false;
    bool     parkNonMembers = true;
    int64_t  divergenceResyncDelayUs = 300000;
    bool     resyncPending = false;
    int64_t  resyncAt = 0;
    std::map<uint16_t, uint8_t> epochMembers;
    std::map<uint16_t, int64_t> epochStart;
    std::vector<std::pair<int64_t, std::pair<int, VMsg>>> delayed;
    std::function<void(World&, const LsNotice&)> onHostNotice;
    uint32_t lostInFlight = 0, peerLost = 0, peerRestored = 0;

    void Init(const WorldCfg& c)
    {
        cfg = c;
        n = c.players;
        netRng.seed(c.seed ^ 0x9E3779B97F4A7C15ull);
        for (int i = 0; i < n; ++i) {
            auto p = std::make_unique<VPlayer>();
            p->id = i;
            p->rng.seed(c.seed * 1000003ull + uint64_t(i) * 7919ull);
            p->passUs = c.passUs;
            p->passJitterUs = c.passJitterUs;
            LsConfig lc;
            lc.clockMs = WorldClock;
            lc.clockCtx = this;
            lc.stallNoticeMs = c.stallNoticeMs;
            lc.stallTimeoutMs = c.stallTimeoutMs;
            p->core.Configure(lc);
            p->sim.trace = &p->trace;
            p->sim.Init(uint32_t(c.seed) + uint32_t(i) * 101u);    // clients start from other states: SYNC must replace them
            p->nextPass = int64_t(i) * 1237;
            P.push_back(std::move(p));
            SetWindow(*P.back());
        }
        for (int i = 1; i < n; ++i) {
            up[i].lag = down[i].lag = c.lag;
            up[i].rng = down[i].rng = &netRng;
            hostConn[i] = true;
        }
        Resync();
    }

    VPlayer& H() { return *P[0]; }

    uint8_t ConnectedMask() const
    {
        uint8_t m = 1;
        for (int c = 1; c < n; ++c) if (hostConn[c]) m = uint8_t(m | (1u << c));
        return m;
    }

    static void SetWindow(VPlayer& p)
    {
        const LsWindow w = p.core.Window();
        p.twSet = true;
        p.twEpoch = w.epoch;
        p.twFirst = w.first;
        p.twSpan = w.span;
    }

    void Resync()
    {
        resyncPending = false;
        VPlayer& h = H();
        uint8_t members = 1;
        for (int c = 1; c < n; ++c)
            if (hostConn[c] && !(excluded & (1u << c))) members = uint8_t(members | (1u << c));
        const uint8_t d = epoch == 0 ? cfg.delay : h.core.Delay();
        h.core.EndEpoch();
        ++epoch;
        const LsResult r = h.core.BeginEpoch(Ep(epoch, members, 0, d));
        if (r != LsResult::Ok) h.Err(Fmt("host BeginEpoch(%u) -> %s", epoch, Lockstep::ResultText(r)));
        h.h0[epoch] = h.sim.Hash();
        h.hashes[epoch].clear();
        SetWindow(h);
        const std::vector<uint8_t> payload = MakeSync(epoch, members, d, h.sim.s);
        for (int c = 1; c < n; ++c) {
            if (!hostConn[c] || !down[c].alive) continue;
            if (members & (1u << c)) down[c].Push(now, T_SYNC, 0, std::vector<uint8_t>(payload));
            else if (parkNonMembers) down[c].Push(now, T_PARK, 0, {});
        }
        epochMembers[epoch] = members;
        epochStart[epoch] = now;
        h.tickDue = now;
        h.lastAttemptKey = ~0ull;
        LogLine("%10.3f  host: epoch %u, players 0x%X, D %u", double(now) / 1e6, epoch, members, d);
    }

    void SetLink(int c, bool alive)
    {
        VLink& u = up[c];
        VLink& d = down[c];
        if (!alive) {
            u.alive = d.alive = false;
            lostInFlight += uint32_t(u.q.size() + d.q.size());
            u.q.clear();
            d.q.clear();
            VMsg a;
            a.type = V_LINKLOST;
            delayed.push_back({ now + cfg.detectUs, { c, a } });
            VMsg b;
            b.type = V_PEERLOST;
            b.from = uint8_t(c);
            delayed.push_back({ now + cfg.detectUs, { 0, b } });
        } else {
            u.alive = d.alive = true;
            u.lastAt = d.lastAt = now;
            u.holdUntil = d.holdUntil = 0;
            VMsg a;
            a.type = V_LINKRESTORED;
            delayed.push_back({ now, { c, a } });
            VMsg b;
            b.type = V_PEERRESTORED;
            b.from = uint8_t(c);
            delayed.push_back({ now, { 0, b } });
        }
    }

    // The host's network thread: window check at receipt, stamp, relay at arrival, then the poll queue.
    void HostReceive(int c, VMsg&& m)
    {
        VPlayer& h = H();
        if (m.type == LP::T_INPUT) {
            const uint16_t e = uint16_t(LP::Get16(m.data.data()));
            const uint32_t f = LP::Get32(m.data.data() + 2);
            const NP::WindowVerdict v = NP::CheckFrameWindow(h.twSet, h.twEpoch, h.twFirst, h.twSpan, e, f);
            if (v == NP::WindowVerdict::Stale) { ++h.staleAtRecv; return; }
            if (v != NP::WindowVerdict::Ok) {
                ++h.windowErrors;
                h.Err(Fmt("host receipt: frame %u epoch %u of player %d outside the window (epoch %u, %u..%u), verdict %d", f, e, c,
                          h.twEpoch, h.twFirst, h.twFirst + h.twSpan, int(v)));
                return;
            }
            if (f - h.twFirst > h.maxWindowUse) h.maxWindowUse = f - h.twFirst;
            m.data[LP::kInputStampOffset] = uint8_t(c);
            for (int c2 = 1; c2 < n; ++c2)
                if (c2 != c && down[c2].alive) down[c2].Push(m.at, LP::T_INPUT, 0, std::vector<uint8_t>(m.data));
        }
        m.from = uint8_t(c);
        h.inbox.push_back(std::move(m));
    }

    void DeliverLinks()
    {
        for (size_t i = 0; i < delayed.size();) {
            if (delayed[i].first <= now) {
                P[size_t(delayed[i].second.first)]->inbox.push_back(std::move(delayed[i].second.second));
                delayed.erase(delayed.begin() + ptrdiff_t(i));
            } else {
                ++i;
            }
        }
        for (int c = 1; c < n; ++c) {
            VLink& u = up[c];
            while (u.alive && !u.q.empty() && u.q.front().at <= now && now >= u.holdUntil) {
                VMsg m = std::move(u.q.front());
                u.q.pop_front();
                HostReceive(c, std::move(m));
            }
            VLink& d = down[c];
            while (d.alive && !d.q.empty() && d.q.front().at <= now && now >= d.holdUntil) {
                P[size_t(c)]->inbox.push_back(std::move(d.q.front()));
                d.q.pop_front();
            }
        }
    }

    void PollInput(VPlayer& p, VMsg& m)
    {
        const uint16_t e = uint16_t(LP::Get16(m.data.data()));
        const uint32_t f = LP::Get32(m.data.data() + 2);
        const NP::WindowVerdict v = NP::CheckFrameWindow(p.twSet, p.twEpoch, p.twFirst, p.twSpan, e, f);
        if (v == NP::WindowVerdict::Stale) { ++p.staleAtPoll; return; }
        if (v != NP::WindowVerdict::Ok) {
            ++p.windowErrors;
            p.Err(Fmt("Poll: frame %u epoch %u (player %u) outside the window (epoch %u, %u..%u), verdict %d", f, e, m.data[6], p.twEpoch,
                      p.twFirst, p.twFirst + p.twSpan, int(v)));
            return;
        }
        if (f - p.twFirst > p.maxWindowUse) p.maxWindowUse = f - p.twFirst;
        LsInputInfo info;
        const LsInput r = p.core.OnInput(m.data.data(), m.data.size(), p.id == 0 ? int(m.from) : 0, &info);
        if (r == LsInput::Rejected) {
            ++p.rejected;
            p.Err(Fmt("OnInput refused frame %u of player %u: %s", info.frame, info.player, Lockstep::ErrorText(info.error)));
        } else if (r == LsInput::Ignored) {
            ++p.ignored;
        }
    }

    void OnSync(VPlayer& p, VMsg& m)
    {
        uint16_t e = 0;
        uint8_t mem = 0, d = 0;
        SimState s;
        if (!ParseSync(m.data.data(), m.data.size(), e, mem, d, s)) { p.Err("bad SYNC"); return; }
        p.core.EndEpoch();
        p.sim.s = s;
        const LsResult r = p.core.BeginEpoch(Ep(e, mem, uint8_t(p.id), d));
        if (r != LsResult::Ok) p.Err(Fmt("player %d BeginEpoch(%u) -> %s", p.id, e, Lockstep::ResultText(r)));
        p.h0[e] = p.sim.Hash();
        p.hashes[e].clear();
        SetWindow(p);
        p.tickDue = now;
        p.lastAttemptKey = ~0ull;
        ++p.syncs;
    }

    void Flush(VPlayer& p)
    {
        const uint8_t* d = nullptr;
        size_t len = 0;
        while (p.core.NextOutgoing(d, len)) {
            LP::InputView v;
            if (LP::ParseInput(d, len, v) == LP::InputErr::None && v.h.nHash > p.maxHashesPerFrame) p.maxHashesPerFrame = v.h.nHash;
            ++p.framesOut;
            if (p.id == 0) {
                for (int c = 1; c < n; ++c)
                    if (hostConn[c] && down[c].alive) down[c].Push(now, LP::T_INPUT, 0, std::vector<uint8_t>(d, d + len));
            } else if (up[p.id].alive) {
                up[p.id].Push(now, LP::T_INPUT, uint8_t(p.id), std::vector<uint8_t>(d, d + len));
            }
        }
    }

    void RandomInput(VPlayer& p)
    {
        std::uniform_real_distribution<double> u(0.0, 1.0);
        if (u(p.rng) < cfg.eventRate) {
            const int k = 1 + int(p.rng() % 2);
            for (int i = 0; i < k; ++i) {
                const auto e = RandomEvent(p.rng);
                if (p.core.AddEvent(e.data(), e.size()) == LsResult::Full) ++p.full;
            }
        }
        if (p.id == 0 && cfg.sessionEvery && p.rng() % (uint64_t(cfg.sessionEvery) * 10u) == 0) {
            const uint8_t arg = uint8_t(p.rng());
            p.core.AddSessionCommand(p.rng() % 2 ? LP::C_DESELECT_ALL : LP::C_TEST_CHEAT, &arg, 1);
        }
    }

    void FirstAttemptInput(VPlayer& p, uint32_t T)
    {
        if (cfg.contestEvery && T % cfg.contestEvery == 0) {
            const uint8_t e[2] = { OP_CONTEST, uint8_t(T / cfg.contestEvery) };
            p.core.AddEvent(e, 2);
        }
        if (cfg.tagEveryTick) {
            uint8_t e[9];
            e[0] = OP_TAG;
            LP::Put32(e + 1, T);
            LP::Put32(e + 5, p.tagSeq++);
            p.core.AddEvent(e, 9);
        }
    }

    void Execute(VPlayer& p, uint32_t T)
    {
        size_t ni = 0;
        const LsItem* it = p.core.Items(ni);
        p.trace.epoch = p.core.Epoch();
        for (size_t i = 0; i < ni; ++i) {
            if (it[i].kind == LsItemKind::Session) p.sim.ApplySession(it[i].code, it[i].data, it[i].len, T);
            else p.sim.ApplyEvent(it[i].player, it[i].data, it[i].len, T);
        }
        p.sim.Step();
        if (p.injectIf && p.injectIf(p, T)) {
            p.sim.s.u[0].hp ^= 0x40;
            p.injected.push_back({ p.core.Epoch(), T });
        }
        const uint64_t h = p.sim.Hash();
        std::vector<uint64_t>& v = p.hashes[p.core.Epoch()];
        if (v.size() != T) { ++p.recordErrors; p.Err(Fmt("epoch %u: tick %u recorded at %zu", p.core.Epoch(), T, v.size())); }
        v.push_back(h);
        if (p.core.Complete(h) != LsResult::Ok) p.Err("Complete refused");
        SetWindow(p);
        if (p.onTick) p.onTick(p, T);
    }

    void HostNotice(const LsNotice& nt)
    {
        if (onHostNotice) onHostNotice(*this, nt);
        if (nt.kind == LsNoticeKind::Divergence && resyncOnDivergence && !resyncPending) {
            resyncPending = true;
            resyncAt = now + divergenceResyncDelayUs;
        }
        if (nt.kind == LsNoticeKind::StallTimeout) {
            const uint8_t conn = ConnectedMask();
            if (resyncOnLostAfterTimeout && (nt.players & ~conn)) { resyncPending = true; resyncAt = now; }
            const uint8_t ex = uint8_t(nt.players & conn & ~1u);
            if (excludeOnStallTimeout && ex) { excluded = uint8_t(excluded | ex); resyncPending = true; resyncAt = now; }
        }
    }

    void DrainNotices(VPlayer& p)
    {
        LsNotice nt;
        while (p.core.PollNotice(nt)) {
            p.notices.push_back({ now, nt });
            if (nt.kind == LsNoticeKind::DelayChanged) { p.lastDelayTick = nt.tick; p.lastDelayNew = nt.newDelay; }
            if (nt.kind == LsNoticeKind::Divergence) {
                uint32_t t = 0;
                uint8_t pl = 0;
                if (p.core.FirstDivergence(t, pl)) p.firstDivAtNotice.push_back(t);
            }
            LogLine("%10.3f  player%d  %s", double(now) / 1e6, p.id, NoticeLine(nt).c_str());
            if (p.id == 0) HostNotice(nt);
        }
    }

    void Pass(VPlayer& p)
    {
        ++p.passes;
        while (!p.inbox.empty()) {
            VMsg m = std::move(p.inbox.front());
            p.inbox.pop_front();
            switch (m.type) {
            case LP::T_INPUT:     PollInput(p, m); break;
            case T_SYNC:          OnSync(p, m); break;
            case T_PARK:          p.core.EndEpoch(); SetWindow(p); ++p.parks; break;
            case V_LINKLOST:      p.core.EndEpoch(); SetWindow(p); p.linkUp = false; break;
            case V_LINKRESTORED:  p.linkUp = true; break;
            case V_PEERLOST:      hostConn[m.from] = false; ++peerLost; if (resyncOnLost) { resyncPending = true; resyncAt = now; } break;
            case V_PEERRESTORED:  hostConn[m.from] = true; ++peerRestored; if (resyncOnRestore) { resyncPending = true; resyncAt = now; } break;
            default:              p.Err(Fmt("message type 0x%02X", m.type)); break;
            }
        }
        if (p.core.InEpoch()) {
            RandomInput(p);
            const bool fast = p.hint == LsPace::CatchUp && !cfg.ignoreCatchUp;
            if (now >= p.tickDue || p.hint == LsPace::RetrySoon || fast) {
                const uint32_t T = p.core.NextTick();
                const uint64_t key = (uint64_t(p.core.Epoch()) << 32) | T;
                if (key != p.lastAttemptKey) { p.lastAttemptKey = key; FirstAttemptInput(p, T); }
                const LsGateInfo g = p.core.Attempt();
                SetWindow(p);
                Flush(p);
                if (g.gate == LsGate::Run) {
                    if (fast) ++p.catchUpRuns;
                    Execute(p, T);
                    p.tickDue = now + cfg.tickUs;
                }
            }
        }
        p.hint = p.core.Hint();
        DrainNotices(p);
        const bool fast = p.hint == LsPace::CatchUp && !cfg.ignoreCatchUp;
        int64_t step = fast ? cfg.catchUpUs : p.passUs;
        if (!fast && p.passJitterUs) step += int64_t(p.rng() % uint64_t(2 * p.passJitterUs + 1)) - p.passJitterUs;
        if (step < 100) step = 100;
        p.nextPass = now + step;
    }

    // Runs until stop() is true or limitUs of virtual time passed; script() sees every millisecond.
    bool Run(int64_t limitUs, const std::function<bool(World&)>& stop, const std::function<void(World&)>& script = {})
    {
        const int64_t end = now + limitUs;
        while (now < end) {
            if (stop && stop(*this)) return true;
            int64_t t = end;
            for (auto& pp : P) t = std::min(t, std::max(pp->nextPass, pp->frozenUntil));
            for (int c = 1; c < n; ++c) { t = std::min(t, up[c].Next()); t = std::min(t, down[c].Next()); }
            for (const auto& d : delayed) t = std::min(t, d.first);
            if (resyncPending) t = std::min(t, std::max(resyncAt, now));
            t = std::min(t, now + 1000);
            if (t < now) t = now;
            now = t;
            DeliverLinks();
            for (auto& pp : P)
                if (now >= pp->frozenUntil && pp->nextPass <= now) Pass(*pp);
            if (resyncPending && now >= resyncAt) Resync();
            if (script) script(*this);
        }
        return stop ? stop(*this) : true;
    }

    uint32_t HostTicks() { return H().core.InEpoch() ? H().core.NextTick() : 0; }
};

static uint64_t WorldClock(void* ctx) { return uint64_t(static_cast<World*>(ctx)->now / 1000); }

struct VerifyOut {
    uint32_t epochs = 0;
    uint64_t compared = 0;       // (tick, player) pairs compared with the reference player
    uint32_t mismatches = 0, h0Mismatch = 0, missing = 0, injectedSeen = 0;
    uint32_t windowErrors = 0, rejected = 0, recordErrors = 0, errs = 0;
    uint32_t staleAtPoll = 0, staleAtRecv = 0, ignored = 0;
    uint32_t minEpochTicks = 0xFFFFFFFFu;
    std::string first;
};

// expDiv: epoch -> (player, tick): that player differs from that tick on (injected) - checked, then left out.
static VerifyOut VerifyWorld(World& w, const std::map<uint16_t, std::pair<int, uint32_t>>* expDiv = nullptr)
{
    VerifyOut o;
    for (const auto& [e, mem] : w.epochMembers) {
        std::vector<int> who;
        for (int p = 0; p < w.n; ++p) {
            if (!(mem & (1u << p))) continue;
            if (w.P[size_t(p)]->hashes.find(e) == w.P[size_t(p)]->hashes.end()) { ++o.missing; continue; }
            who.push_back(p);
        }
        if (who.empty()) continue;
        ++o.epochs;
        int divP = -1;
        uint32_t divT = 0xFFFFFFFFu;
        if (expDiv) {
            const auto it = expDiv->find(e);
            if (it != expDiv->end()) { divP = it->second.first; divT = it->second.second; }
        }
        int ref = who[0];
        for (int p : who) if (p != divP) { ref = p; break; }
        const auto& rv = w.P[size_t(ref)]->hashes[e];
        size_t common = rv.size();
        for (int p : who) {
            common = std::min(common, w.P[size_t(p)]->hashes[e].size());
            if (w.P[size_t(p)]->h0[e] != w.P[size_t(ref)]->h0[e]) ++o.h0Mismatch;
        }
        if (who.size() > 1 && common < o.minEpochTicks) o.minEpochTicks = uint32_t(common);
        for (int p : who) {
            if (p == ref) continue;
            const auto& v = w.P[size_t(p)]->hashes[e];
            for (size_t t = 0; t < common; ++t) {
                if (p == divP && t >= divT) {
                    if (t == divT && v[t] != rv[t]) ++o.injectedSeen;
                    continue;
                }
                ++o.compared;
                if (v[t] != rv[t]) {
                    if (!o.mismatches) o.first = Fmt("epoch %u tick %zu: player %d %016llX, player %d %016llX", e, t, p,
                                                     (unsigned long long)v[t], ref, (unsigned long long)rv[t]);
                    ++o.mismatches;
                }
            }
        }
    }
    for (auto& pp : w.P) {
        o.windowErrors += pp->windowErrors;
        o.rejected += pp->rejected;
        o.recordErrors += pp->recordErrors;
        o.errs += uint32_t(pp->errs.size());
        o.staleAtPoll += pp->staleAtPoll;
        o.staleAtRecv += pp->staleAtRecv;
        o.ignored += pp->ignored;
    }
    return o;
}

static void ShowErrors(World& w)
{
    for (auto& pp : w.P)
        for (const auto& s : pp->errs) Note("player %d: %s", pp->id, s.c_str());
}

static LsStats SumStats(World& w)
{
    LsStats t;
    for (auto& pp : w.P) {
        LsStats s;
        pp->core.GetStats(s);
        t.ticks += s.ticks;
        t.attempts += s.attempts;
        t.blockedAttempts += s.blockedAttempts;
        t.waitedTicks += s.waitedTicks;
        t.maxWaitMs = std::max(t.maxWaitMs, s.maxWaitMs);
        t.totalWaitMs += s.totalWaitMs;
        t.catchUpTicks += s.catchUpTicks;
        t.framesClosed += s.framesClosed;
        t.gapFrames += s.gapFrames;
        t.framesReceived += s.framesReceived;
        t.ignored += s.ignored;
        t.rejected += s.rejected;
        t.bytesOut += s.bytesOut;
        t.bytesIn += s.bytesIn;
        t.eventsAdded += s.eventsAdded;
        t.itemsDelivered += s.itemsDelivered;
        t.hashesCompared += s.hashesCompared;
        t.hashMismatches += s.hashMismatches;
        t.delayChanges += s.delayChanges;
        t.noticesDropped += s.noticesDropped;
        t.epochs += s.epochs;
    }
    return t;
}

// The common checks of a run without injected divergence.
static bool CheckClean(World& w, const char* label, uint32_t minTicks)
{
    const VerifyOut v = VerifyWorld(w);
    const LsStats s = SumStats(w);
    const bool ok = v.mismatches == 0 && v.h0Mismatch == 0 && v.missing == 0 && v.windowErrors == 0 && v.rejected == 0 &&
                    v.recordErrors == 0 && v.errs == 0 && s.hashMismatches == 0 && v.minEpochTicks >= minTicks;
    Check(ok, "%s: %u epoch(s), %llu (tick, player) states equal to the reference, 0 different (%u), H0 equal, in-band hashes "
          "%u compared / %u different, window errors %u, refused %u", label, v.epochs, (unsigned long long)v.compared, v.mismatches,
          s.hashesCompared, s.hashMismatches, v.windowErrors, v.rejected);
    if (!ok) {
        if (!v.first.empty()) Note("first difference: %s", v.first.c_str());
        Note("missing %u, h0 %u, records %u, shortest epoch %u ticks (want >= %u)", v.missing, v.h0Mismatch, v.recordErrors, v.minEpochTicks, minTicks);
        ShowErrors(w);
    }
    return ok;
}

// =====================================================================================================
// L2 the simulation with 2, 3 and 4 players, random commands, lag and jitter
// =====================================================================================================

static void L2_Sim()
{
    struct Prof { const char* name; Lag lag; uint8_t D; };
    const Prof profs[] = {
        { "LAN 5+-2 ms", { 5000, 2000 }, 3 },
        { "net 40+-15 ms", { 40000, 15000 }, 3 },
        { "bad 80+-30 ms", { 80000, 30000 }, 3 },
        { "bad 80+-30 ms", { 80000, 30000 }, 6 },
    };
    const uint32_t ticks = g_quick ? 800 : 3000;
    int run = 0;
    for (int players = 2; players <= 4; ++players) {
        for (const Prof& pr : profs) {
            World w;
            WorldCfg c;
            c.players = players;
            c.delay = pr.D;
            c.lag = pr.lag;
            c.seed = g_seed + uint64_t(++run) * 977u;
            w.Init(c);
            const bool done = w.Run(int64_t(ticks) * 400000, [&](World& x) { return x.HostTicks() >= ticks; });
            const std::string label = Fmt("%d players, %s, D %u", players, pr.name, pr.D);
            Check(done, "%s: the host reached tick %u (virtual %.1f s)", label.c_str(), ticks, double(w.now) / 1e6);
            CheckClean(w, label.c_str(), ticks - 10);
            // contests: everybody grabs the same contest slot at the same tick; the first in the rotated order wins
            uint32_t contests = 0, wrong = 0, disagree = 0;
            uint32_t wins[4] = {};
            std::map<uint32_t, int> winnerAt;
            for (auto& pp : w.P) {
                for (const auto& ct : pp->trace.contests) {
                    if (!ct.won) continue;
                    uint8_t ro[4];
                    Lockstep::RotatedOrder(w.epochMembers[ct.epoch], ct.tick, ro);
                    if (ct.player != ro[0]) ++wrong;
                    auto it = winnerAt.find(ct.tick);
                    if (it == winnerAt.end()) {
                        winnerAt[ct.tick] = ct.player;
                        ++contests;
                        ++wins[ct.player];
                    } else if (it->second != ct.player) {
                        ++disagree;
                    }
                }
            }
            Check(contests >= ticks / c.contestEvery - 2 && wrong == 0 && disagree == 0,
                  "%s: %u contested grabs of one slot in one tick - each won by the first player of the rotation (wins %u/%u/%u/%u), same on all",
                  label.c_str(), contests, wins[0], wins[1], wins[2], wins[3]);
            const LsStats s = SumStats(w);
            uint32_t maxUse = 0;
            for (auto& pp : w.P) maxUse = std::max(maxUse, pp->maxWindowUse);
            Note("ticks %u in %.1f s virtual (%.1f/s); blocked attempts %u, ticks that waited %u (%.1f%%), longest wait %u ms; items %u; "
                 "frames %u out / %u in; furthest frame seen %u ahead of the window start (span %u)",
                 w.HostTicks(), double(w.now) / 1e6, double(w.HostTicks()) * 1e6 / double(w.now), s.blockedAttempts, s.waitedTicks,
                 100.0 * double(s.waitedTicks) / double(std::max<uint32_t>(1, s.ticks)), s.maxWaitMs, s.itemsDelivered, s.framesClosed,
                 s.framesReceived, maxUse, unsigned(w.H().twSpan));
        }
    }
}

// =====================================================================================================
// L3 the gate under a stalled player, L4 catch-up
// =====================================================================================================

struct StallResult {
    uint32_t violations = 0, othersAtStop = 0, p2ClosedAtStop = 0;
    int32_t  maxGap = -100, gapAtThaw = 0;
    uint32_t silenceMs = 0, peekMask = 0;
    int64_t  catchUpUs = -1;
    uint32_t catchUpTicks = 0, catchUpFast = 0, hostWaitedAfter = 0;
    uint64_t hostWaitMsAfter = 0;
    double   meanGapAfter = 0;
};

static int32_t Gap(World& x, int a, int b) { return int32_t(int64_t(x.P[size_t(a)]->core.NextTick()) - int64_t(x.P[size_t(b)]->core.NextTick())); }

static StallResult StallRun(bool catchUp, uint64_t seed, World& w)
{
    WorldCfg c;
    c.players = 3;
    c.delay = 5;
    c.lag = { 20000, 5000 };
    c.seed = seed;
    c.stallNoticeMs = 1000;
    c.stallTimeoutMs = 3000;
    c.ignoreCatchUp = !catchUp;
    w.Init(c);
    StallResult r;
    w.Run(60000000, [](World& x) { return x.HostTicks() >= 300; });
    VPlayer& p2 = *w.P[2];
    const int64_t tFreeze = w.now;
    p2.frozenUntil = w.now + 4000000;
    w.Run(4000000, {}, [&](World& x) {
        for (int i = 0; i < 2; ++i) {
            if (x.P[size_t(i)]->core.NextTick() > p2.core.ClosedFrames()) ++r.violations;
            r.maxGap = std::max(r.maxGap, Gap(x, i, 2));
        }
        if (x.now - tFreeze > 3900000 && !r.silenceMs) {
            r.silenceMs = x.H().core.SilenceMs(2);
            r.peekMask = x.H().core.Peek().waitMask;
            r.othersAtStop = x.H().core.NextTick();
            r.p2ClosedAtStop = p2.core.ClosedFrames();
        }
    });
    // thawed now: how fast does player 2 come back, and how close does it stay
    const int64_t tThaw = w.now;
    r.gapAtThaw = Gap(w, 0, 2);
    const uint32_t p2At = p2.core.NextTick();
    const uint32_t fast0 = p2.catchUpRuns;
    w.Run(30000000, [&](World& x) {
        if (Gap(x, 0, 2) <= 1 && x.now > tThaw) {
            r.catchUpUs = x.now - tThaw;
            r.catchUpTicks = p2.core.NextTick() - p2At;
            r.catchUpFast = p2.catchUpRuns - fast0;
            return true;
        }
        return x.now - tThaw > 20000000;
    });
    const uint32_t base = w.HostTicks() + 20;
    w.Run(30000000, [&](World& x) { return x.HostTicks() >= base; });
    LsStats h0s, h1s;
    w.H().core.GetStats(h0s);
    double sum = 0;
    uint64_t samples = 0;
    w.Run(60000000, [&](World& x) { return x.HostTicks() >= base + 200; }, [&](World& x) { sum += Gap(x, 0, 2); ++samples; });
    w.H().core.GetStats(h1s);
    r.meanGapAfter = samples ? sum / double(samples) : 0;
    r.hostWaitedAfter = h1s.waitedTicks - h0s.waitedTicks;
    r.hostWaitMsAfter = h1s.totalWaitMs - h0s.totalWaitMs;
    w.Run(60000000, [&](World& x) { return x.HostTicks() >= r.othersAtStop + 600; });
    return r;
}

static void L3L4_Stall()
{
    World w;
    const StallResult r = StallRun(true, g_seed + 31, w);
    const uint8_t D = w.cfg.delay;
    Check(r.violations == 0, "frozen player 2 (4 s, D %u): no other player ever ran a tick whose frame player 2 had not closed (0 violations)", D);
    Check(r.maxGap <= int32_t(D) + 1 && r.othersAtStop <= r.p2ClosedAtStop,
          "the others stopped at most D+1 = %u ticks ahead of player 2 (max gap %d; host stopped at tick %u, player 2 had closed frames 0..%u)",
          D + 1u, r.maxGap, r.othersAtStop, r.p2ClosedAtStop - 1);
    Check(r.peekMask == 0x04 && r.silenceMs >= 3500, "the host's gate names the missing player (mask 0x%X) and its silence %u ms", r.peekMask, r.silenceMs);
    // notices of the host and player 1: Stall at 1 s, StallTimeout at 3 s, StallEnd after the thaw
    for (int i = 0; i < 2; ++i) {
        VPlayer& p = *w.P[size_t(i)];
        const LsNotice* st = nullptr;
        const LsNotice* to = nullptr;
        const LsNotice* en = nullptr;
        for (const auto& x : p.notices) {
            if (x.second.kind == LsNoticeKind::Stall && !st) st = &x.second;
            if (x.second.kind == LsNoticeKind::StallTimeout && !to) to = &x.second;
            if (x.second.kind == LsNoticeKind::StallEnd && st && !en) en = &x.second;
        }
        Check(st && to && en && st->players == 0x04 && to->players == 0x04 && st->ms >= 1000 && st->ms < 1100 && to->ms >= 3000 &&
              to->ms < 3100 && en->ms >= 3000 && st->tick == to->tick && en->tick == st->tick,
              "player %d: Stall (players 0x%X, tick %u, %u ms), StallTimeout (%u ms), StallEnd (%u ms) - reported, nothing decided", i,
              st ? st->players : 0, st ? st->tick : 0, st ? st->ms : 0, to ? to->ms : 0, en ? en->ms : 0);
    }
    // catch-up: the first tick after the thaw runs in an ordinary pass, the rest back to back (CatchUp)
    Check(r.gapAtThaw >= int32_t(D) - 1 && r.catchUpUs >= 0 && r.catchUpTicks == uint32_t(r.gapAtThaw - 1) &&
              r.catchUpFast + 1 >= r.catchUpTicks && r.catchUpUs <= int64_t(r.catchUpTicks) * 1000,
          "catch-up: player 2 thawed %d ticks behind the host, back within 1 tick after %u ticks in %.1f ms (%u of them on CatchUp, "
          "no waiting between)", r.gapAtThaw, r.catchUpTicks, double(r.catchUpUs) / 1000.0, r.catchUpFast);
    CheckClean(w, "stall + catch-up run", 800);

    World w2;
    const StallResult r2 = StallRun(false, g_seed + 31, w2);
    Check(r2.meanGapAfter > r.meanGapAfter,
          "control without catch-up (same seed): in 200 ticks after the return player 2 is %.2f ticks behind the host on average, with "
          "catch-up %.2f - without it the slack of D stays used up; the host waited on %u ticks (%llu ms) there, with catch-up %u (%llu ms)",
          r2.meanGapAfter, r.meanGapAfter, r2.hostWaitedAfter, (unsigned long long)r2.hostWaitMsAfter, r.hostWaitedAfter,
          (unsigned long long)r.hostWaitMsAfter);
    CheckClean(w2, "control run", 800);

    // a stalled network instead of a frozen machine: player 1 hears nothing for 2 s
    World w3;
    WorldCfg c;
    c.players = 3;
    c.delay = 3;
    c.lag = { 20000, 5000 };
    c.seed = g_seed + 77;
    w3.Init(c);
    w3.Run(60000000, [](World& x) { return x.HostTicks() >= 300; });
    w3.down[1].holdUntil = w3.now + 2000000;
    int32_t gap = -100;
    uint32_t viol = 0;
    VPlayer& p1 = *w3.P[1];
    w3.Run(2000000, {}, [&](World& x) {
        for (int i : { 0, 2 }) {
            if (x.P[size_t(i)]->core.NextTick() > p1.core.ClosedFrames()) ++viol;
            gap = std::max(gap, Gap(x, i, 1));
        }
    });
    const int64_t t0 = w3.now;
    int64_t back = -1;
    const uint32_t runs0 = p1.catchUpRuns;
    w3.Run(60000000, [&](World& x) {
        if (back < 0 && x.now > t0 + 1000 && Gap(x, 0, 1) <= 1) back = x.now - t0;
        return back >= 0 && x.HostTicks() >= 900;
    });
    Check(viol == 0 && gap <= int32_t(c.delay) + 1 && back >= 0 && back < 200000,
          "network stall of 2 s towards player 1 (D %u): the others stopped (gap %d <= D+1), player 1 back within 1 tick %.1f ms after the "
          "stall (%u CatchUp ticks)", c.delay, gap, double(back) / 1000.0, p1.catchUpRuns - runs0);
    CheckClean(w3, "network stall run", 800);
}

// =====================================================================================================
// L5 a change of D at an agreed tick
// =====================================================================================================

static void L5_Delay()
{
    World w;
    WorldCfg c;
    c.players = 3;
    c.delay = 3;
    c.lag = { 10000, 3000 };
    c.seed = g_seed + 55;
    c.tagEveryTick = true;
    w.Init(c);
    struct Req { uint32_t atTick; uint8_t d; bool sent; };
    std::vector<Req> reqs = { { 200, 6, false }, { 500, 1, false }, { 800, 0, false }, { 1100, 15, false }, { 1500, 3, false } };
    const uint32_t endTick = 1900;
    std::vector<uint32_t> reqTick;
    w.Run(int64_t(endTick) * 400000, [&](World& x) { return x.HostTicks() >= endTick; }, [&](World& x) {
        for (Req& r : reqs) {
            if (!r.sent && x.HostTicks() >= r.atTick) {
                r.sent = true;
                reqTick.push_back(x.HostTicks());
                x.H().core.RequestDelay(r.d);
            }
        }
    });
    // DelayChanged: the same list on every player
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> lists(size_t(w.n));
    for (int i = 0; i < w.n; ++i)
        for (const auto& x : w.P[size_t(i)]->notices)
            if (x.second.kind == LsNoticeKind::DelayChanged) lists[size_t(i)].push_back({ x.second.tick, (uint32_t(x.second.oldDelay) << 8) | x.second.newDelay });
    bool same = true;
    for (int i = 1; i < w.n; ++i) same = same && lists[size_t(i)] == lists[0];
    std::string seq;
    bool valuesOk = lists[0].size() == reqs.size();
    for (size_t i = 0; i < lists[0].size(); ++i) {
        seq += Fmt("%s%u->%u at %u", i ? ", " : "", lists[0][i].second >> 8, lists[0][i].second & 0xFF, lists[0][i].first);
        if (i < reqs.size()) {
            valuesOk = valuesOk && (lists[0][i].second & 0xFF) == reqs[i].d;
            const uint32_t oldD = lists[0][i].second >> 8;
            // the request rides in the next frame the host closes: within [request tick, request tick + old D + 1]
            valuesOk = valuesOk && lists[0][i].first >= reqTick[i] && lists[0][i].first <= reqTick[i] + oldD + 1;
        }
    }
    Check(same && valuesOk, "DelayChanged on all %d players at the same ticks: %s (each within old D + 1 ticks of the request)", w.n, seq.c_str());
    // the exact tick of execution of every tagged command, from the D schedule
    auto delayAt = [&](uint32_t a) {
        uint32_t d = c.delay;
        for (const auto& ch : lists[0]) if (ch.first < a) d = ch.second & 0xFF;
        return d;
    };
    const uint32_t maxA = endTick + 64;
    std::vector<uint32_t> execOf(maxA + 1, 0xFFFFFFFFu);
    {
        int64_t last = int64_t(c.delay) - 1;
        std::vector<uint32_t> closeAt(maxA + 1, 0xFFFFFFFFu);
        for (uint32_t a = 0; a <= maxA; ++a) {
            const int64_t target = int64_t(a) + delayAt(a);
            if (target > last) { closeAt[a] = uint32_t(target); last = target; }
        }
        uint32_t next = 0xFFFFFFFFu;
        for (int64_t a = maxA; a >= 0; --a) {
            if (closeAt[size_t(a)] != 0xFFFFFFFFu) next = closeAt[size_t(a)];
            execOf[size_t(a)] = next;
        }
    }
    uint32_t tags = 0, wrongExec = 0;
    std::map<uint32_t, uint32_t> latency;     // latency -> count
    for (const auto& t : w.P[1]->trace.tags) {
        if (t.addTick > maxA) continue;
        ++tags;
        if (t.execTick != execOf[t.addTick]) {
            if (!wrongExec) Note("tag of player %u added at tick %u ran at %u, expected %u", t.player, t.addTick, t.execTick, execOf[t.addTick]);
            ++wrongExec;
        }
        ++latency[t.execTick - t.addTick];
    }
    std::string hist;
    for (const auto& kv : latency) hist += Fmt("%s%u:%u", hist.empty() ? "" : " ", kv.first, kv.second);
    Check(tags > 3u * (endTick - 20) && wrongExec == 0,
          "%u tagged commands (one per player per tick): each ran exactly at the tick the D schedule gives (closing rule replayed); "
          "latency in ticks:count %s", tags, hist.c_str());
    uint32_t gap = 0, maxH = 0, maxUse = 0;
    for (auto& pp : w.P) {
        LsStats s;
        pp->core.GetStats(s);
        gap = std::max(gap, s.gapFrames);
        maxH = std::max(maxH, pp->maxHashesPerFrame);
        maxUse = std::max(maxUse, pp->maxWindowUse);
    }
    Check(gap >= 15 && maxH >= 13, "D 0 -> 15 sent %u empty gap frames per player; D 15 -> 3 put %u hashes into one frame (every tick still carried)", gap, maxH);
    Check(maxUse <= 2u * LP::kMaxDelay + 1u, "furthest frame seen %u ahead of the window start (bound 2 x kMaxDelay + 1 = %u), no window error", maxUse,
          2u * LP::kMaxDelay + 1u);
    CheckClean(w, "D changes 3 -> 6 -> 1 -> 0 -> 15 -> 3", endTick - 20);
}

// =====================================================================================================
// L6 an injected hash difference
// =====================================================================================================

static void L6_Divergence()
{
    World w;
    WorldCfg c;
    c.players = 4;
    c.delay = 3;
    c.lag = { 20000, 8000 };
    c.seed = g_seed + 66;
    w.Init(c);
    w.resyncOnDivergence = true;
    const uint32_t X = 777;
    w.P[2]->injectIf = [X](VPlayer& p, uint32_t T) { return p.core.Epoch() == 1 && T == X; };
    uint32_t ringDiff = 0xFFFFFFFFu, ringCompared = 0;
    int64_t tHostSaw = -1;
    int64_t tInjected = -1;
    w.P[2]->onTick = [&](VPlayer& p, uint32_t T) { if (p.core.Epoch() == 1 && T == X) tInjected = w.now; };
    bool ringDone = false;
    w.onHostNotice = [&](World& x, const LsNotice& nt) {
        if (nt.kind != LsNoticeKind::Divergence || ringDone || nt.epoch != 1) return;
        ringDone = true;
        tHostSaw = x.now;
        // HASH_RING from the diverged player, as it would travel
        uint64_t hs[LP::kHashRingLen];
        const uint32_t from = X - 100;
        const uint32_t cnt = x.P[2]->core.ExportHashes(from, hs, 200);
        std::vector<uint8_t> buf(LP::kMaxHashRingPayload);
        const size_t len = LP::PutHashRing(buf.data(), buf.size(), 1, from, hs, cnt);
        uint16_t e = 0;
        uint32_t ft = 0, n2 = 0;
        const uint8_t* q = nullptr;
        if (len && LP::ParseHashRing(buf.data(), len, e, ft, n2, q)) {
            std::vector<uint64_t> got(n2);
            for (uint32_t i = 0; i < n2; ++i) got[i] = LP::Get64(q + size_t(i) * 8);
            x.H().core.CompareHashes(ft, got.data(), n2, ringDiff, &ringCompared);
        }
    };
    // epoch 2: a second injection inside a D decrease (6 -> 1), where one frame carries several hashes
    bool req6 = false, req1 = false;
    uint32_t X2 = 0;
    w.P[1]->injectIf = [&](VPlayer& p, uint32_t T) {
        if (p.core.Epoch() != 2 || p.lastDelayNew != 1 || X2) return false;
        if (T != p.lastDelayTick + 3) return false;
        X2 = T;
        return true;
    };
    w.Run(120000000, [&](World& x) { return x.epoch >= 3 && x.HostTicks() >= 400; }, [&](World& x) {
        if (x.epoch == 2 && !req6 && x.HostTicks() >= 100) { req6 = true; x.H().core.RequestDelay(6); }
        if (x.epoch == 2 && !req1 && x.HostTicks() >= 300) { req1 = true; x.H().core.RequestDelay(1); }
    });
    // epoch 1
    for (int i = 0; i < 4; ++i) {
        VPlayer& p = *w.P[size_t(i)];
        uint8_t seen = 0;
        bool tickOk = true;
        for (const auto& x : p.notices) {
            if (x.second.kind != LsNoticeKind::Divergence || x.second.epoch != 1) continue;
            seen = uint8_t(seen | x.second.players);
            tickOk = tickOk && x.second.tick == X;
        }
        const uint8_t want = i == 2 ? uint8_t(0x0F & ~0x04) : uint8_t(0x04);
        bool firstOk = !p.firstDivAtNotice.empty();
        for (uint32_t t : p.firstDivAtNotice) if (t != X && t != X2) firstOk = false;
        Check(seen == want && tickOk && firstOk, "player %d: Divergence at tick %u against players 0x%X (want 0x%X); FirstDivergence() = %u", i, X,
              seen, want, p.firstDivAtNotice.empty() ? 0 : p.firstDivAtNotice[0]);
    }
    Check(ringDiff == X && ringCompared >= 100, "HASH_RING of player 2 (from tick %u) compared with the host's own hashes: first different tick "
          "%u (%u ticks known on both sides)", X - 100, ringDiff, ringCompared);
    Check(tHostSaw >= 0 && tInjected >= 0 && tHostSaw - tInjected <= 400000,
          "the host saw it %.0f ms after player 2 ran tick %u (D 3, lag 20+-8 ms per hop)", double(tHostSaw - tInjected) / 1000.0, X);
    // epoch 2
    uint32_t maxH = w.P[1]->maxHashesPerFrame;
    bool e2 = X2 != 0;
    for (int i = 0; i < 4; ++i) {
        if (i == 1) continue;
        bool got = false;
        for (const auto& x : w.P[size_t(i)]->notices)
            if (x.second.kind == LsNoticeKind::Divergence && x.second.epoch == 2) got = got || (x.second.tick == X2 && x.second.players == 0x02);
        e2 = e2 && got;
    }
    Check(e2 && maxH >= 5, "epoch 2, divergence injected by player 1 at tick %u, 3 ticks into D 6 -> 1 (frames with up to %u hashes): "
          "every other player reports exactly tick %u", X2, maxH, X2);
    std::map<uint16_t, std::pair<int, uint32_t>> exp;
    exp[1] = { 2, X };
    exp[2] = { 1, X2 };
    const VerifyOut v = VerifyWorld(w, &exp);
    Check(v.mismatches == 0 && v.injectedSeen == 2 && v.windowErrors == 0 && v.rejected == 0 && v.errs == 0 && w.epoch == 3,
          "states: the injected player differs from its tick on, all the others stay equal (%llu comparisons, %u differences); "
          "after the host's resync (epoch 3) all equal again", (unsigned long long)v.compared, v.mismatches);
    if (v.mismatches) Note("first difference: %s", v.first.c_str());
    ShowErrors(w);
    uint32_t div3 = 0;
    for (auto& pp : w.P)
        for (const auto& x : pp->notices) div3 += x.second.kind == LsNoticeKind::Divergence && x.second.epoch == 3;
    Check(div3 == 0 && w.HostTicks() >= 400, "epoch 3: %u ticks, no divergence", w.HostTicks());
}

// =====================================================================================================
// L7 a disconnect and a rejoin at an epoch; a connected player left out of an epoch
// =====================================================================================================

static void L7_Epochs()
{
    World w;
    WorldCfg c;
    c.players = 4;
    c.delay = 4;
    c.lag = { 30000, 10000 };
    c.seed = g_seed + 77;
    c.stallNoticeMs = 1000;
    c.stallTimeoutMs = 2500;
    w.Init(c);
    w.resyncOnLost = false;
    w.resyncOnLostAfterTimeout = true;     // the session waits for the core's timeout before going on without him
    w.resyncOnRestore = true;
    // phase A: epoch 1
    w.Run(60000000, [](World& x) { return x.HostTicks() >= 400; });
    const uint32_t lostAt = w.HostTicks();
    w.SetLink(3, false);
    const int64_t tLost = w.now;
    w.Run(20000000, [](World& x) { return x.epoch >= 2; });
    const int64_t tE2 = w.now;
    const LsNotice* to = nullptr;
    for (const auto& x : w.H().notices)
        if (x.second.kind == LsNoticeKind::StallTimeout && x.second.epoch == 1) to = &x.second;
    Check(w.epoch == 2 && w.epochMembers[2] == 0x07 && to && to->players == 0x08,
          "player 3 lost at host tick %u: the host's core reported StallTimeout (players 0x%X, %u ms), the session began epoch 2 without "
          "him %.0f ms after the loss", lostAt, to ? to->players : 0, to ? to->ms : 0, double(tE2 - tLost) / 1000.0);
    // phase B: epoch 2 with three players, player 3 parked
    w.Run(60000000, [](World& x) { return x.HostTicks() >= 300; });
    Check(!w.P[3]->core.InEpoch() && w.P[3]->core.Window().parked, "player 3 outside the epoch, window parked");
    w.SetLink(3, true);
    w.Run(10000000, [](World& x) { return x.epoch >= 3; });
    w.Run(60000000, [](World& x) { return x.HostTicks() >= 300 && x.P[3]->core.InEpoch(); });
    Check(w.epochMembers[3] == 0x0F && w.P[3]->core.Epoch() == 3 && w.P[3]->syncs >= 2,
          "player 3 back: epoch 3 with all four (SYNC carried the host's state), player 3 at tick %u", w.P[3]->core.NextTick());
    const uint32_t staleBefore = w.P[3]->staleAtPoll;
    // phase C: player 1 frozen (connected); the host's session leaves him out after the timeout
    w.excludeOnStallTimeout = true;
    w.P[1]->frozenUntil = w.now + 5000000;
    const uint32_t stale1 = w.P[1]->staleAtPoll;
    w.Run(10000000, [](World& x) { return x.epoch >= 4; });
    Check(w.epochMembers[4] == 0x0D, "player 1 frozen but connected: after StallTimeout the session began epoch 4 with {0,2,3} and sent him PARK");
    w.Run(8000000, [&](World& x) { return x.now > x.P[1]->frozenUntil + 500000; });
    Check(w.P[1]->parks == 1 && !w.P[1]->core.InEpoch() && w.P[1]->windowErrors == 0 && w.P[1]->staleAtPoll > stale1,
          "player 1 thawed: old frames, then PARK, then %u relayed frames of epoch 4 dropped silently by the parked window, no error",
          w.P[1]->staleAtPoll - stale1);
    w.excludeOnStallTimeout = false;
    w.excluded = 0;
    w.Resync();
    w.Run(60000000, [](World& x) { return x.epoch == 5 && x.HostTicks() >= 300 && x.P[1]->core.InEpoch(); });
    Check(w.epochMembers[5] == 0x0F && w.P[1]->core.Epoch() == 5, "player 1 taken back: epoch 5 with all four");
    const VerifyOut v = VerifyWorld(w);
    Check(v.staleAtPoll + v.staleAtRecv > 0 && w.P[3]->staleAtPoll >= staleBefore,
          "frames of ended epochs in flight: %u dropped at Poll, %u at the host's receipt (silently), %u lost with the broken link",
          v.staleAtPoll, v.staleAtRecv, w.lostInFlight);
    std::string tl;
    for (const auto& [e, mem] : w.epochMembers) tl += Fmt("%s%u: 0x%X %zu ticks", tl.empty() ? "" : "; ", e, mem, w.H().hashes[e].size());
    Note("epochs (players, host ticks): %s", tl.c_str());
    CheckClean(w, "5 epochs (leave, rejoin, exclusion, return)", 50);

    // negative control: the same exclusion without PARK - the left-out player's old window meets newer epochs
    World n;
    WorldCfg c2 = c;
    c2.players = 3;
    c2.seed = g_seed + 78;
    n.Init(c2);
    n.parkNonMembers = false;
    n.Run(60000000, [](World& x) { return x.HostTicks() >= 300; });
    n.excludeOnStallTimeout = true;
    n.P[1]->frozenUntil = n.now + 4000000;
    n.Run(10000000, [&](World& x) { return x.now > x.P[1]->frozenUntil + 300000; });
    Check(n.P[1]->windowErrors > 0, "control without PARK: the left-out player sees %u frames of the new epoch as 'Future' - over coop_net that "
          "ends its connection; hence the rule: every connected player gets SYNC or PARK before frames of a new epoch", n.P[1]->windowErrors);
}

// =====================================================================================================
// L8 integration over coop_net on 127.0.0.1
// =====================================================================================================

enum : uint8_t { T_NSYNC = 0x30, T_NPARK = 0x31 };

static uint64_t RealClockMs(void*) { return uint64_t(NowUs() / 1000); }

struct NPlayer {
    std::string tname;     // name in the transport log (read by the network thread: set once, before Host / Join)
    std::string name;      // "player N" once the slot is known (main thread only)
    int      id = -1;
    Lockstep core;
    Sim      sim;
    SimTrace trace;
    std::mt19937_64 rng;
    int64_t  tickDue = 0;
    LsPace   hint = LsPace::Normal;
    uint64_t lastAttemptKey = ~0ull;
    int64_t  frozenUntil = 0;
    bool     joined = false;
    std::map<uint16_t, std::vector<uint64_t>> hashes;
    std::map<uint16_t, uint64_t> h0;
    std::vector<std::pair<int64_t, LsNotice>> notices;
    uint32_t rejected = 0, ignored = 0, sendFail = 0, recordErrors = 0, linkLost = 0, linkRestored = 0, syncs = 0, parks = 0;
    uint32_t catchUpRuns = 0;
    std::vector<std::string> errs;
    Net      net;          // last member: destroyed (thread stopped) first

    void Err(const std::string& s) { if (errs.size() < 8) errs.push_back(s); }
};

static void NetLogSink(void* ctx, int level, const char* text)
{
    const NPlayer* p = static_cast<const NPlayer*>(ctx);
    LogLine("%11.3f %-8s %c %s", double(NowUs()) / 1e6, p ? p->tname.c_str() : "?", "IWE"[level < 0 || level > 2 ? 2 : level], text);
}

struct NWorld {
    std::vector<std::unique_ptr<NPlayer>> P;
    bool     conn[4] = {};
    uint16_t epoch = 0;
    uint8_t  D = 4;
    int64_t  tickUs = 15000;
    bool     resyncPending = false;
    std::map<uint16_t, uint8_t> epochMembers;
    uint32_t peerLost = 0, peerRestored = 0, peerLeft = 0, fatal = 0, protoBye = 0;

    NPlayer& H() { return *P[0]; }

    static void SetWin(NPlayer& p)
    {
        const LsWindow w = p.core.Window();
        p.net.SetFrameWindow(w.epoch, w.first, w.span);
    }

    void Resync()
    {
        resyncPending = false;
        NPlayer& h = H();
        uint8_t members = 1;
        for (int c = 1; c < 4; ++c) if (conn[c]) members = uint8_t(members | (1u << c));
        const uint8_t d = epoch == 0 ? D : h.core.Delay();
        h.core.EndEpoch();
        ++epoch;
        if (h.core.BeginEpoch(Ep(epoch, members, 0, d)) != LsResult::Ok) h.Err("host BeginEpoch");
        h.h0[epoch] = h.sim.Hash();
        h.hashes[epoch].clear();
        SetWin(h);                                   // before anything that lets the others use the new epoch
        const std::vector<uint8_t> payload = MakeSync(epoch, members, d, h.sim.s);
        for (int c = 1; c < 4; ++c) {
            if (!conn[c]) continue;
            const NetResult r = (members & (1u << c)) ? h.net.Send(c, T_NSYNC, payload.data(), payload.size())
                                                      : h.net.Send(c, T_NPARK, &epoch, 2);
            if (r != NetResult::Ok) h.Err(Fmt("SYNC to %d -> %s", c, Net::ResultText(r)));
        }
        epochMembers[epoch] = members;
        h.tickDue = NowUs();
        h.lastAttemptKey = ~0ull;
        LogLine("%11.3f host: epoch %u players 0x%X D %u", double(NowUs()) / 1e6, epoch, members, d);
    }

    void OnSync(NPlayer& p, const NetEvent& e)
    {
        uint16_t ep = 0;
        uint8_t mem = 0, d = 0;
        SimState s;
        if (!ParseSync(e.data.data(), e.data.size(), ep, mem, d, s)) { p.Err("bad SYNC"); return; }
        p.core.EndEpoch();
        p.sim.s = s;
        if (p.core.BeginEpoch(Ep(ep, mem, uint8_t(p.id), d)) != LsResult::Ok) p.Err(Fmt("BeginEpoch(%u)", ep));
        p.h0[ep] = p.sim.Hash();
        p.hashes[ep].clear();
        SetWin(p);                                   // before the next Poll
        p.tickDue = NowUs();
        p.lastAttemptKey = ~0ull;
        ++p.syncs;
    }

    void Pump(NPlayer& p)
    {
        NetEvent e;
        while (p.net.Poll(e)) {
            switch (e.kind) {
            case NetEventKind::Message:
                if (e.type == LP::T_INPUT) {
                    LsInputInfo info;
                    const LsInput r = p.core.OnInput(e.data.data(), e.data.size(), int(e.slot), &info);
                    if (r == LsInput::Rejected) { ++p.rejected; p.Err(Fmt("refused frame %u of %u: %s", info.frame, info.player, Lockstep::ErrorText(info.error))); }
                    else if (r == LsInput::Ignored) ++p.ignored;
                } else if (e.type == T_NSYNC && p.id != 0) {
                    OnSync(p, e);
                } else if (e.type == T_NPARK && p.id != 0) {
                    p.core.EndEpoch();
                    SetWin(p);
                    ++p.parks;
                }
                break;
            case NetEventKind::PeerJoined:   conn[e.slot] = true; break;
            case NetEventKind::PeerLost:     conn[e.slot] = false; ++peerLost; resyncPending = true; break;
            case NetEventKind::PeerRestored: conn[e.slot] = true; ++peerRestored; resyncPending = true; break;
            case NetEventKind::PeerLeft:     conn[e.slot] = false; ++peerLeft; resyncPending = true; break;
            case NetEventKind::Joined:       p.id = e.slot; p.joined = true; break;
            case NetEventKind::LinkLost:
                ++p.linkLost;
                if (NetReason(e.a) == NetReason::Protocol) ++protoBye;
                p.core.EndEpoch();
                SetWin(p);
                break;
            case NetEventKind::LinkRestored: ++p.linkRestored; break;
            case NetEventKind::Left:
            case NetEventKind::JoinFailed:   p.Err(Fmt("%s %s", e.kind == NetEventKind::Left ? "Left" : "JoinFailed", Net::ReasonText(NetReason(e.a)))); break;
            case NetEventKind::Fatal:        ++fatal; break;
            default: break;
            }
        }
    }

    void Flush(NPlayer& p)
    {
        const uint8_t* d = nullptr;
        size_t len = 0;
        while (p.core.NextOutgoing(d, len)) {
            const NetResult r = p.net.Send(p.id == 0 ? kNetAll : 0, LP::T_INPUT, d, len);
            if (r != NetResult::Ok && !(p.id == 0 && r == NetResult::NotConnected)) ++p.sendFail;
        }
    }

    void Execute(NPlayer& p, uint32_t T)
    {
        size_t ni = 0;
        const LsItem* it = p.core.Items(ni);
        p.trace.epoch = p.core.Epoch();
        for (size_t i = 0; i < ni; ++i) {
            if (it[i].kind == LsItemKind::Session) p.sim.ApplySession(it[i].code, it[i].data, it[i].len, T);
            else p.sim.ApplyEvent(it[i].player, it[i].data, it[i].len, T);
        }
        p.sim.Step();
        const uint64_t h = p.sim.Hash();
        auto& v = p.hashes[p.core.Epoch()];
        if (v.size() != T) ++p.recordErrors;
        v.push_back(h);
        p.core.Complete(h);
        SetWin(p);
    }

    void Pass(NPlayer& p, int64_t now)
    {
        if (p.core.InEpoch()) {
            if (p.rng() % 16 == 0) {
                const auto e = RandomEvent(p.rng);
                p.core.AddEvent(e.data(), e.size());
            }
            const bool fast = p.hint == LsPace::CatchUp;
            if (now >= p.tickDue || p.hint == LsPace::RetrySoon || fast) {
                const uint32_t T = p.core.NextTick();
                const uint64_t key = (uint64_t(p.core.Epoch()) << 32) | T;
                if (key != p.lastAttemptKey) {
                    p.lastAttemptKey = key;
                    if (T % 25 == 0) {
                        const uint8_t e[2] = { OP_CONTEST, uint8_t(T / 25) };
                        p.core.AddEvent(e, 2);
                    }
                }
                const LsGateInfo g = p.core.Attempt();
                SetWin(p);                           // before sending what Attempt() closed
                Flush(p);
                if (g.gate == LsGate::Run) {
                    if (fast) ++p.catchUpRuns;
                    Execute(p, T);
                    p.tickDue = now + tickUs;
                }
            }
        }
        p.hint = p.core.Hint();
        LsNotice nt;
        while (p.core.PollNotice(nt)) {
            p.notices.push_back({ now, nt });
            LogLine("%11.3f %-8s %s", double(now) / 1e6, p.name.c_str(), NoticeLine(nt).c_str());
        }
    }
};

static void L8_Net()
{
    NWorld w;
    LsConfig lc;
    lc.clockMs = RealClockMs;
    lc.stallNoticeMs = 500;
    lc.stallTimeoutMs = 1200;
    for (int i = 0; i < 4; ++i) {
        auto p = std::make_unique<NPlayer>();
        p->tname = i ? Fmt("client%d", i) : std::string("host");
        p->name = p->tname;
        p->id = i ? -1 : 0;
        p->rng.seed(g_seed * 31u + uint64_t(i));
        p->core.Configure(lc);
        p->sim.trace = &p->trace;
        p->sim.Init(uint32_t(g_seed) + uint32_t(i) * 17u);
        w.P.push_back(std::move(p));
    }
    const NetTypeRule rules[] = {
        { LP::T_INPUT, uint8_t(kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp | kNetRelay), uint16_t(LP::kInputMinLen),
          uint16_t(LP::kInputMaxLen), uint8_t(LP::kInputStampOffset) },
        { T_NSYNC, kNetFromHost, uint16_t(kSyncHeader), 4096, 0 },
        { T_NPARK, kNetFromHost, 2, 2, 0 },
    };
    bool rulesOk = true;
    for (auto& p : w.P) rulesOk = rulesOk && p->net.SetTypeRules(rules, 3) == NetResult::Ok;
    Check(rulesOk, "transport rule for T_INPUT from coop_proto_lockstep.h accepted: windowed, stamp at %zu, relayed, %zu..%zu B",
          LP::kInputStampOffset, LP::kInputMinLen, LP::kInputMaxLen);
    NetConfig hc;
    hc.password = "lockstep-test-pass";
    hc.loopbackOnly = true;
    hc.port = 0;
    hc.bind = "127.0.0.1";
    hc.maxPlayers = 4;
    hc.log = NetLogSink;
    hc.logCtx = w.P[0].get();
    NWorld::SetWin(w.H());                           // parked until epoch 1
    const NetResult hr = w.H().net.Host(hc);
    const uint16_t port = w.H().net.ListenPort();
    if (!Check(hr == NetResult::Ok && port != 0, "host listening on 127.0.0.1:%u", unsigned(port))) return;
    for (int i = 1; i < 4; ++i) {
        NPlayer& c = *w.P[size_t(i)];
        NWorld::SetWin(c);                           // parked BEFORE Join: relayed INPUT may come before SYNC
        NetConfig jc;
        jc.password = hc.password;
        jc.loopbackOnly = true;
        jc.address = "127.0.0.1";
        jc.port = port;
        jc.log = NetLogSink;
        jc.logCtx = &c;
        c.net.Join(jc);
    }
    const int64_t tj = NowUs();
    for (;;) {
        for (auto& p : w.P) w.Pump(*p);
        bool all = w.conn[1] && w.conn[2] && w.conn[3];
        for (int i = 1; i < 4; ++i) all = all && w.P[size_t(i)]->joined;
        if (all || NowUs() - tj > 15000000) break;
        SleepMs(2);
    }
    const int ids[3] = { w.P[1]->id, w.P[2]->id, w.P[3]->id };
    // the transport numbers the players in the order they authenticated: index the players by that number from now on
    std::sort(w.P.begin() + 1, w.P.end(), [](const std::unique_ptr<NPlayer>& a, const std::unique_ptr<NPlayer>& b) { return a->id < b->id; });
    for (auto& p : w.P) {
        p->name = Fmt("player%d", p->id);
        LogLine("%11.3f %s is %s", double(NowUs()) / 1e6, p->tname.c_str(), p->name.c_str());
    }
    if (!Check(w.conn[1] && w.conn[2] && w.conn[3] && w.P[1]->id == 1 && w.P[2]->id == 2 && w.P[3]->id == 3,
               "three clients joined (%s, %s, %s became players %d, %d, %d) in %.0f ms", "client1", "client2", "client3", ids[0], ids[1], ids[2],
               double(NowUs() - tj) / 1000.0)) {
        for (auto& p : w.P) p->net.Shutdown(0);
        return;
    }
    for (auto& p : w.P) p->net.SetSimLag(40, 15);
    w.Resync();

    // the script
    int phase = 0;
    int64_t freezeAt = 0, thawAt = 0, catchUpUs = -1;
    int32_t freezeMaxGap = -100, gapAtThaw = 0;
    uint32_t freezeViol = 0, freezeEndTick = 0, catchUpRuns0 = 0, catchUpTicks = 0, p2AtThaw = 0;
    uint8_t freezeD = 0;
    uint32_t e1Ticks = 0;
    int64_t tE1 = NowUs(), tE2 = 0, tKill = 0, tE4 = 0;
    const int64_t tStart = NowUs();
    const int64_t limit = tStart + (g_quick ? 60000000 : 90000000);
    const uint32_t e1Len = g_quick ? 450 : 800;
    bool done = false;
    auto gap2 = [&](int i) { return int32_t(int64_t(w.P[size_t(i)]->core.NextTick()) - int64_t(w.P[2]->core.NextTick())); };
    while (!done && NowUs() < limit) {
        const int64_t now = NowUs();
        for (auto& pp : w.P) {
            NPlayer& p = *pp;
            if (p.frozenUntil > now) continue;
            w.Pump(p);
            w.Pass(p, now);
        }
        if (w.resyncPending) w.Resync();
        NPlayer& h = w.H();
        const uint32_t ht = h.core.InEpoch() ? h.core.NextTick() : 0;
        switch (phase) {
        case 0: if (ht >= 200) { h.core.RequestDelay(7); phase = 1; } break;
        case 1:
            if (ht >= 320) {                         // D is 7 by now: the others may run up to 8 ticks past client 2
                freezeAt = now;
                freezeD = h.core.Delay();
                w.P[2]->frozenUntil = now + 1500000;
                phase = 2;
            }
            break;
        case 2:
            if (now < w.P[2]->frozenUntil) {
                for (int i : { 0, 1, 3 }) {
                    if (w.P[size_t(i)]->core.NextTick() > w.P[2]->core.ClosedFrames()) ++freezeViol;
                    freezeMaxGap = std::max(freezeMaxGap, gap2(i));
                }
            } else {
                thawAt = now;
                freezeEndTick = ht;
                gapAtThaw = gap2(0);
                p2AtThaw = w.P[2]->core.NextTick();
                catchUpRuns0 = w.P[2]->catchUpRuns;
                phase = 3;
            }
            break;
        case 3:
            if (catchUpUs < 0 && now > thawAt && gap2(0) <= 1) {
                catchUpUs = now - thawAt;
                catchUpTicks = w.P[2]->core.NextTick() - p2AtThaw;
            }
            if (ht >= freezeEndTick + 100) { h.core.RequestDelay(2); phase = 4; }
            break;
        case 4: if (ht >= freezeEndTick + 250) { h.core.RequestDelay(5); phase = 5; } break;
        case 5:
            // the D 5 change must have run before the epoch ends (a pending change dies with its epoch)
            if (ht >= std::max(e1Len, freezeEndTick + 400)) {
                e1Ticks = ht;
                w.Resync();                          // a planned resync: epoch 2
                tE2 = now;
                phase = 6;
            }
            break;
        case 6:
            if (w.epoch == 2 && ht >= 150) {
                h.net.DebugKillLink(3);              // the link to player 3 breaks; it returns by itself
                tKill = now;
                phase = 7;
            }
            break;
        case 7:
            if (w.epoch >= 4 && w.P[3]->core.InEpoch() && w.P[3]->core.Epoch() == w.epoch) { tE4 = now; phase = 8; }
            break;
        case 8:
            if (ht >= (g_quick ? 150u : 300u)) done = true;
            break;
        default: break;
        }
        SleepMs(1);
    }
    const double secs = double(NowUs() - tStart) / 1e6;
    Check(done, "the script ran to its end in %.1f s (phase %d)", secs, phase);
    (void)tE1;
    // results
    Check(freezeViol == 0 && freezeMaxGap <= int32_t(freezeD) + 1 && freezeD == 7,
          "client 2 frozen for 1.5 s at D %u: no tick ran without its frame, the others stopped at most %d ticks ahead (D+1 = %u)", freezeD,
          freezeMaxGap, freezeD + 1u);
    const LsNotice* st = nullptr;
    const LsNotice* to = nullptr;
    const LsNotice* en = nullptr;
    for (const auto& x : w.H().notices) {
        if (x.first < freezeAt) continue;
        if (x.second.kind == LsNoticeKind::Stall && !st) st = &x.second;
        if (x.second.kind == LsNoticeKind::StallTimeout && !to) to = &x.second;
        if (x.second.kind == LsNoticeKind::StallEnd && st && !en) en = &x.second;
    }
    Check(st && to && en && st->players == 0x04 && to->players == 0x04, "host: Stall (players 0x%X, %u ms), StallTimeout (%u ms), StallEnd "
          "(%u ms) for the frozen client", st ? st->players : 0, st ? st->ms : 0, to ? to->ms : 0, en ? en->ms : 0);
    Check(catchUpUs >= 0 && catchUpUs < 200000 && gapAtThaw >= 3,
          "client 2 thawed %d ticks behind the host, back within 1 tick %.1f ms later: %u ticks run, %u of them on CatchUp (no waiting between)",
          gapAtThaw, double(catchUpUs) / 1000.0, catchUpTicks, w.P[2]->catchUpRuns - catchUpRuns0);
    // D changes on all four at the same ticks
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> dl(4);
    for (int i = 0; i < 4; ++i)
        for (const auto& x : w.P[size_t(i)]->notices)
            if (x.second.kind == LsNoticeKind::DelayChanged && x.second.epoch == 1) dl[size_t(i)].push_back({ x.second.tick, x.second.newDelay });
    std::string ds;
    for (const auto& x : dl[0]) ds += Fmt("%s->%u at %u", ds.empty() ? "" : ", ", x.second, x.first);
    Check(dl[0].size() == 3 && dl[1] == dl[0] && dl[2] == dl[0] && dl[3] == dl[0], "D changes in epoch 1 at the same ticks on all four: %s", ds.c_str());
    Check(w.peerLost == 1 && w.peerRestored == 1 && w.P[3]->linkLost == 1 && w.P[3]->linkRestored == 1 && w.epoch == 4 &&
          w.epochMembers[3] == 0x07 && w.epochMembers[4] == 0x0F,
          "killed link to player 3: PeerLost -> epoch 3 with {0,1,2}, PeerRestored -> epoch 4 with all four, back %.0f ms after the kill",
          double(tE4 - tKill) / 1000.0);
    // equality per epoch
    uint64_t compared = 0;
    uint32_t mism = 0, h0m = 0, missing = 0, rej = 0, recErr = 0, errs = 0, sendFail = 0;
    std::string firstDiff;
    for (const auto& [e, mem] : w.epochMembers) {
        std::vector<int> who;
        for (int p = 0; p < 4; ++p) {
            if (!(mem & (1u << p))) continue;
            if (w.P[size_t(p)]->hashes.find(e) == w.P[size_t(p)]->hashes.end()) { ++missing; continue; }
            who.push_back(p);
        }
        if (who.size() < 2) continue;
        size_t common = SIZE_MAX;
        for (int p : who) common = std::min(common, w.P[size_t(p)]->hashes[e].size());
        const auto& rv = w.P[size_t(who[0])]->hashes[e];
        for (int p : who) {
            if (w.P[size_t(p)]->h0[e] != w.P[size_t(who[0])]->h0[e]) ++h0m;
            if (p == who[0]) continue;
            const auto& v = w.P[size_t(p)]->hashes[e];
            for (size_t t = 0; t < common; ++t) {
                ++compared;
                if (v[t] != rv[t]) { if (!mism) firstDiff = Fmt("epoch %u tick %zu player %d", e, t, p); ++mism; }
            }
        }
        Note("epoch %u: players 0x%X, %zu common ticks", e, mem, common);
    }
    uint32_t inbandCmp = 0, inbandBad = 0, stale = 0, proto = 0;
    for (auto& pp : w.P) {
        LsStats s;
        pp->core.GetStats(s);
        inbandCmp += s.hashesCompared;
        inbandBad += s.hashMismatches;
        rej += pp->rejected;
        recErr += pp->recordErrors;
        errs += uint32_t(pp->errs.size());
        sendFail += pp->sendFail;
        NetStats ns;
        pp->net.GetStats(ns);
        stale += ns.staleFrames;
        proto += ns.protoErrors;
    }
    const uint64_t minCmp = g_quick ? 1500 : 3000;
    Check(mism == 0 && h0m == 0 && missing == 0 && compared > minCmp && inbandBad == 0 && inbandCmp > minCmp,
          "every tick of every epoch equal on all its players: %llu comparisons, %u different; in-band hashes %u compared, %u different%s%s",
          (unsigned long long)compared, mism, inbandCmp, inbandBad, mism ? " - first: " : "", firstDiff.c_str());
    Check(rej == 0 && proto == 0 && w.protoBye == 0 && w.fatal == 0 && w.peerLeft == 0 && recErr == 0 && errs == 0,
          "no frame refused by a core, no protocol error in the transport (frame window right on every client), no fatal error; "
          "%u stale frames of ended epochs dropped silently", stale);
    for (auto& pp : w.P) for (const auto& s : pp->errs) Note("%s: %s", pp->name.c_str(), s.c_str());
    LsStats hs;
    w.H().core.GetStats(hs);
    Note("host: %u ticks in %.1f s, epoch 1 %u ticks; ticks that waited %u, longest wait %u ms, CatchUp ticks %u; frames out %u / in %u; "
         "send failures %u (during the broken link)", hs.ticks, secs, e1Ticks, hs.waitedTicks, hs.maxWaitMs, hs.catchUpTicks, hs.framesClosed,
         hs.framesReceived, sendFail);
    (void)tE2;
    for (auto& p : w.P) p->net.Shutdown(200);
}

// =====================================================================================================

int main(int argc, char** argv)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpf = f.QuadPart;
    g_timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    if (!g_timer) g_timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);

    std::string only;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--quick")) g_quick = true;
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) g_seed = _strtoui64(argv[++i], nullptr, 10);
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) g_outDir = argv[++i];
        else if (!std::strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
    }
    if (g_outDir.empty()) {
        char exe[MAX_PATH];
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string d(exe);
        d = d.substr(0, d.find_last_of('\\'));       // ...\Release
        g_outDir = d.substr(0, d.find_last_of('\\'));
    }
    g_out = fopen((g_outDir + "\\lockstep_test_result.txt").c_str(), "wb");
    g_log = fopen((g_outDir + "\\lockstep_test_log.txt").c_str(), "wb");

    SYSTEMTIME lt;
    GetLocalTime(&lt);
    Out("lockstep_test (WP-20) %04u-%02u-%02u %02u:%02u:%02u  seed %llu%s\n", lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond,
        (unsigned long long)g_seed, g_quick ? "  --quick" : "");
    Out("INPUT <= %zu B (<= %u events of <= %u B, <= %u hashes), kMaxDelay %u, frame window [next tick, closed + kMaxDelay]; "
        "virtual world L2-L7, coop_net on 127.0.0.1 L8\n\n",
        LP::kMaxInputPayload, unsigned(LP::kMaxEvents), unsigned(LP::kMaxEventBytes), unsigned(LP::kMaxHashes), unsigned(LP::kMaxDelay));

    static TestRec recs[] = {
        { "L0", "units: wire format, every check of OnInput, local API, window and parking" },
        { "L1", "ordering: host's session commands first, players rotated from (T mod n)" },
        { "L2", "simulation, 2/3/4 players, random commands, lag and jitter: equal state every tick" },
        { "L3", "gate under a stalled player; L4 catch-up after the stall" },
        { "L5", "change of D at an agreed tick" },
        { "L6", "injected hash difference detected at the right tick" },
        { "L7", "disconnect and rejoin at an epoch; a connected player left out" },
        { "L8", "integration over coop_net on 127.0.0.1" },
    };
    void (*fns[])() = { L0_Units, L1_Order, L2_Sim, L3L4_Stall, L5_Delay, L6_Divergence, L7_Epochs, L8_Net };
    const int nt = int(sizeof fns / sizeof fns[0]);
    int failedTests = 0;
    const int64_t tAll = NowUs();
    for (int i = 0; i < nt; ++i) {
        TestRec& t = recs[i];
        if (!only.empty() && only.find(t.id) == std::string::npos) continue;
        g_cur = &t;
        Out("%s  %s\n", t.id, t.title);
        LogLine("==== %s %s", t.id, t.title);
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
