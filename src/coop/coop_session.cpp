#include "coop_session.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_hash.h"
#include "coop_sync.h"
#include "coop_lockstep.h"
#include "coop_proto_lockstep.h"
#include "coop_proto_net.h"
#include "coop_proto_cmd.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <share.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

// See coop_session.h. WP-21a (docs\COOP_PLAN.md §8.2): the lockstep core in the DLL, one instance; the epoch on the
// load gate; the virtual peer (test) so that the gate, the catch-up, SET_DELAY and the hash exchange run as with a second
// player. Nothing here is made before DllMain: plain values, plain arrays and pointers only (§9 item 10) - the two cores
// and the wire's buffers are made in Install().
namespace Coop::Session {
namespace {
using namespace LockProto;
using Cmd::Item;

// ---- Game.exe ---------------------------------------------------------------------------------------------------
// RHEngine::Tick, thiscall(E) -> int. coop_tick hooks it: a call to this address runs the whole tick pipeline (stages,
// contexts, the engine's tick, the "after" parts), exactly what RHGame::Run's call 0x0050FEE6 does.
constexpr uintptr_t kAddrEngineTick = 0x004C6EF0;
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

SRWLOCK g_lock = SRWLOCK_INIT;          // the verbs' requests and the description (harness thread <-> game thread)
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

// ---- state (game thread unless noted) -----------------------------------------------------------------------------
bool      g_installed = false;
bool      g_test = false;               // test mode: the virtual peer can exist
Lockstep* g_ls = nullptr;               // this instance's core: player 0, the host
uint8_t   g_d0 = kDefaultDelay;         // [Coop] InputDelay (1..15)
volatile LONG g_deepEvery = 25;         // the core mixed into the lockstep hash every N epoch ticks (0 = never)
LARGE_INTEGER g_qpf;

// the epoch
uint16_t  g_epochNo = 0;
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

// this instance's transport window (Net::SetFrameWindow in WP-21b): set after Attempt() before sending, after Complete(),
// after BeginEpoch / EndEpoch (docs\coop\WP-20.md §6 item 1)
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

// the in-memory wire (instead of coop_net in WP-21b): INPUT payloads with the time they may be polled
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
    uint32_t epochs, ticks, held, waitAttempts, noEpochAttempts, burstForced, burstCatchUp, burstHeld, noFrameTicks,
             closes, closesEmpty, eventsIn, ctlIn, addFail, decodeFail, sent, linkDrops, stale, wireFull, rejected, ignored,
             peerRejected, peerIgnored, hashNoLight, deepMixed, deepFail, delayRequests, injected, anomalies, noticeKinds[5],
             peerNoticeKinds[5];
    uint64_t bytesSent;
};
Stats     g_st;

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

void MaskText(uint8_t mask, char* out, size_t size) {
    size_t pos = 0;
    out[0] = 0;
    for (int p = 0; p < kMaxPlayers && pos + 4 < size; ++p) {
        if (mask & (1u << p)) pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, pos ? ",%d" : "%d", p));
    }
    if (!pos) std::snprintf(out, size, "-");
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
    std::fprintf(g_lsFile, "# coop_session '%s' tag %s: epoch %u (players %s, D0=%u, local 0 = host), epoch tick 0 = level tick %u; session "
                           "tick %u = epoch tick %u; peer %s%s%s%s; the core of the full hash mixed in every %ld ticks; tick %u ms\n",
                 name, tag, g_epochNo, g_peerOn ? "0,1" : "0", g_d0, g_base, st, tick, PeerModeName(g_peerMode),
                 g_peerMode == P_REF ? " (" : "", g_peerMode == P_REF ? g_refName : "", g_peerMode == P_REF ? ")" : "", g_deepEvery,
                 Coop::TickMs());
    std::fprintf(g_lsFile, "# <epoch tick> <lockstep hash> light= core= lt=<level tick> st=<session tick> D=<delay after the tick> w=<ms "
                           "waited> a=<ahead> nf=<1: no frame drawn since the tick before> b=<1: a catch-up / burst tick> cu=<hint CatchUp>\n");
}

// ---- the transport (in-memory wire; coop_net in WP-21b) --------------------------------------------------------------
void SetOurWindow() {
    const LsWindow w = g_ls->Window();
    g_winSet = true;
    g_winEpoch = w.epoch;
    g_winFirst = w.first;
    g_winSpan = w.span;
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

void SendOurs() {
    const uint8_t* p = nullptr;
    size_t n = 0;
    while (g_ls->NextOutgoing(p, n)) {
        ++g_st.sent;
        g_st.bytesSent += n;
        if (g_peerOn) Push(g_toPeer, g_toPeerHead, g_toPeerCount, p, n);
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
    const char* who = peer ? "the virtual peer (player 1)" : "this instance (player 0)";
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
                          "decides: WP-43; one instance - it waits on)", who, n.tick, level, n.ms, players);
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

void Exchange() {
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
    Logger::Info("Coop: session - epoch %u ends (%s) after %u ticks (level %u..%u): %u blocked attempts in %u ticks (max %u ms), %u catch-up "
                 "ticks, %u frames out, %u in, %u hashes compared, %u differ%s.", g_epochNo, why, s.ticks, g_base, g_base + s.ticks, s.blockedAttempts,
                 s.waitedTicks, s.maxWaitMs, s.catchUpTicks, s.framesClosed, s.framesReceived, s.hashesCompared, s.hashMismatches,
                 div ? " - there was a divergence" : "");
    LsLine("E epoch-end why=%s ticks=%u\n", why, s.ticks);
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

// The epoch begins on the load gate (stage 260, right after coop_sync's 250): the level's state "after the load and
// PostInitialize" is the start state; epoch tick 0 is the next level tick (docs\COOP_PLAN.md §3.5).
bool BeginEpochNow(Tick::Info& t) {
    int mode = g_peerModeNext;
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
    LsEpoch e;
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
    const LsResult r = g_ls->BeginEpoch(e);
    if (r != LsResult::Ok) {
        if (g_peerOn) g_peerLs->EndEpoch();
        g_peerOn = false;
        NoteLimited(g_st.anomalies, 5, "BeginEpoch(%u) refused: %s - the tick is held.", no, Lockstep::ResultText(r));
        return false;
    }
    g_epochNo = no;
    g_peerMode = mode;
    g_base = Cmd::LevelTick();
    g_game = t.game;
    Sync::LoadInfo li{};
    g_loadSerial = Sync::LastLoad(li) ? li.serial : 0;
    std::memset(g_local, 0, sizeof(g_local));
    std::memset(g_remoteSeq, 0, sizeof(g_remoteSeq));
    g_firstDone = false;
    g_runPending = false;
    g_peerFrozen = false;
    g_peerDue = NowMs();
    g_peerTicks = g_peerRefUsed = g_peerEchoUsed = g_peerWaitHash = 0;
    ClearWire();
    SetOurWindow();
    if (g_peerLs) SetPeerWindow();
    ++g_st.epochs;
    // input taken outside an epoch is dropped (docs\COOP_PLAN.md §3.5)
    Cmd::ResetQueue("an epoch begins - input from before it is dropped");
    Logger::Info("Coop: session - epoch %u begins at level tick %u (the load gate opened): players %s, D0=%u, this instance = player 0 (host)%s%s%s; "
                 "last load %u '%s' (%s, %u bytes, CRC %08X), H0 %s core %016llX camera %016llX before level tick %u; frame window %u/%u+%u.",
                 no, g_base, g_peerOn ? "0 and 1 (the virtual peer)" : "0", g_d0, g_peerOn ? ", peer " : "", g_peerOn ? PeerModeName(mode) : "",
                 mode == P_REF ? " (reference loaded)" : "", li.serial, li.file, li.inPlace ? "in place" : "a new RHGame", li.size, li.crc,
                 li.h0Valid ? "taken" : "NOT taken", static_cast<unsigned long long>(li.h0Core), static_cast<unsigned long long>(li.h0Camera),
                 li.h0Tick, g_winEpoch, g_winFirst, g_winSpan);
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
                uint8_t raw[CmdProto::kCmdEventSize];
                CmdProto::Encode(items[k].ev, raw);
                const LsResult r = g_ls->AddEvent(raw, sizeof(raw));
                if (r == LsResult::Ok && lf.nEv < kMaxEvents) { lf.evSeq[lf.nEv++] = items[k].seq; ok[k] = true; ++g_st.eventsIn; }
                else NoteLimited(g_st.addFail, 10, "command %u of frame %u not taken by the core: %s.", items[k].seq, target, Lockstep::ResultText(r));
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
    Exchange();                                 // frames that came meanwhile, the peer's step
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

// 260 kEpochStart: the load gate (250) let this attempt through and no epoch runs - one begins, and its tick 0 is asked
bool StageEpochStart(Tick::Info& t) {
    if (!g_ls || g_ls->InEpoch()) return true;
    if (!t.game || !t.engine || !Cmd::LevelActive()) return true;      // not a co-op level (no translator objects): as the game
    if (!BeginEpochNow(t)) { ++g_st.noEpochAttempts; return false; }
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
    const LONG every = g_deepEvery;
    if (every > 0 && (T % static_cast<uint32_t>(every)) == 0 && Hash::DeepAvailable()) {
        const Hash::DeepInfo* d = Hash::DeepOfAttempt(t.engine, t.game, t.attempt);
        if (d && d->ok) {
            core = d->core;
            coreOk = true;
            h = light ^ (core * 0x9E3779B97F4A7C15ull);     // the CORE, never the total (docs\coop\G0.md §6 item 1)
            ++g_st.deepMixed;
        } else {
            ++g_st.deepFail;
        }
    }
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
    const bool catchUp = g_ls->Hint() == LsPace::CatchUp;
    t.catchUp = catchUp;                        // the pacer: no waiting, no frames between ticks (Coop::PacerHint)
    uint32_t st = 0;
    LsSync(T, &st);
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
    std::snprintf(buf, sizeof(buf),
                  "ls epoch=%u in=%d players=%s D=%u D0=%u next=%u closed=%u base=%u gate=%s wait=%ums ahead=%d hint=%s win=%u/%u+%u%s "
                  "peer=%s(on=%d next=%u ticks=%u ref=%u echo=%u waitHash=%u frozen=%d lag=%ld) ticks=%u held=%u waitAttempts=%u "
                  "waitedTicks=%u maxWaitMs=%u catchUpTicks=%u bursts=%u+%u(held %u) noFrame=%u framesOut=%u(empty %u gaps %u) in=%u "
                  "rejected=%u/%u ignored=%u/%u linkDrops=%u stale=%u hashes=%u mismatches=%u firstDiv=%s delayChanges=%u "
                  "notices=%u/%u/%u/%u/%u peerNotices=%u/%u/%u/%u/%u deep=%u/%u every=%ld injected=%u events=%u ctl=%u decodeFail=%u "
                  "anomalies=%u epochs=%u",
                  g_epochNo, g_ls->InEpoch() ? 1 : 0, g_peerOn ? "0,1" : "0", g_ls->Delay(), g_d0, g_ls->NextTick(), g_ls->ClosedFrames(), g_base,
                  Lockstep::GateText(static_cast<LsGate>(g_gateKind)), g_gateWaitMs, g_gateAhead, Lockstep::PaceText(g_ls->Hint()), w.epoch,
                  w.first, w.span, w.parked ? "(parked)" : "", PeerModeName(g_peerMode), g_peerOn ? 1 : 0, g_peerLs ? g_peerLs->NextTick() : 0u,
                  g_peerTicks, g_peerRefUsed, g_peerEchoUsed, g_peerWaitHash, g_peerFrozen ? 1 : 0, g_lagMs, g_st.ticks, g_st.held,
                  g_st.waitAttempts, s.waitedTicks, s.maxWaitMs, s.catchUpTicks, g_st.burstCatchUp, g_st.burstForced, g_st.burstHeld,
                  g_st.noFrameTicks, s.framesClosed, g_st.closesEmpty, s.gapFrames, s.framesReceived, g_st.rejected, g_st.peerRejected,
                  g_st.ignored, g_st.peerIgnored, g_st.linkDrops, g_st.stale, s.hashesCompared, s.hashMismatches, divText, s.delayChanges,
                  g_st.noticeKinds[0], g_st.noticeKinds[1], g_st.noticeKinds[2], g_st.noticeKinds[3], g_st.noticeKinds[4],
                  g_st.peerNoticeKinds[0], g_st.peerNoticeKinds[1], g_st.peerNoticeKinds[2], g_st.peerNoticeKinds[3], g_st.peerNoticeKinds[4],
                  g_st.deepMixed, g_st.deepFail, g_deepEvery, g_st.injected, g_st.eventsIn, g_st.ctlIn, g_st.decodeFail, g_st.anomalies,
                  g_st.epochs);
    Lock lock;
    std::memcpy(g_desc, buf, sizeof(g_desc));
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

// pulse 200 kPulseSession: also in menus and dialog loops (the peer goes on meanwhile, as another player would)
void PulseSession() {
    if (!g_ls || !g_ls->InEpoch()) return;
    const double now = NowMs();
    if (now - g_lastPulse < 1.0) return;        // the pulse comes up to ~730 000 times a second (WP-00 §7.2)
    g_lastPulse = now;
    if (!Cmd::LevelActive()) { EndEpochNow("the level ended"); return; }
    Exchange();
    PollNotices();
}

// ---- the verbs (harness thread) -------------------------------------------------------------------------------------
bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "lshelp")) {
        std::snprintf(out, size, "ok co ls | co ls peer echo|off|ref NAME TAG (next epoch) | co ls peer freeze MS | co ls peer lag MS | "
                                 "co ls delay D [at T] | co ls inject T | co ls burst K [PASSES] | co ls deep N");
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
        std::snprintf(out, size, "ok SET_DELAY %ld in the frame of epoch tick %ld (or the first frame closed after it)", dv, at);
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
        if (!b[0] || k < 0) { std::snprintf(out, size, "err usage: co ls deep N (0 = the light hash only)"); return true; }
        InterlockedExchange(&g_deepEvery, k);
        std::snprintf(out, size, "ok the core of the full hash in the lockstep hash every %ld ticks", k);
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

int Delay() { return (g_ls && g_ls->InEpoch()) ? g_ls->Delay() : g_d0; }

bool LocalSeqWaitingAfter(uint32_t seq) {
    if (!g_ls || !g_ls->InEpoch()) return false;
    for (const LocalFrame& lf : g_local) {
        if (!lf.used) continue;
        for (int k = 0; k < lf.nEv; ++k) if (lf.evSeq[k] > seq) return true;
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
    ok = Tick::AddStage(Tick::kEpochStart, "session: an epoch begins when the load gate opened", &StageEpochStart, nullptr) && ok;
    ok = Tick::AddStage(Tick::kFlowAfter, "session: Complete(hash), notices, the pacer's hint", nullptr, &StageAfter) && ok;
    const bool pulse = Tick::AddPulse(Tick::kPulseSession, "session: frames in, the virtual peer, notices", &PulseSession);
    const bool pass = Tick::AddPass(kPassPriority, "session: catch-up ticks without a frame", &PassSession);
    AddCommands("coop_session", &Verbs);
    if (!ok || !pulse || !pass) {
        Logger::Error("Coop: session - not every stage / pulse / pass could be registered (stages %d, pulse %d, pass %d) - see the lines above.",
                      ok ? 1 : 0, pulse ? 1 : 0, pass ? 1 : 0);
    }
    g_installed = true;
    UpdateDescription();
    Logger::Info("Coop: session - installed: the lockstep core (WP-20) in place of the local queue, D0=%u (InputDelay %d), the core of the full "
                 "hash in the lockstep hash every %ld ticks%s%s%s.", g_d0, cfg.inputDelay, g_deepEvery, g_test ? "; test mode: the virtual peer " : "",
                 g_test ? PeerModeName(g_peerModeNext) : "", (g_test && g_peerModeNext == P_REF) ? " (reference at the epoch's start)" : "");
    return true;
}

} // namespace Coop::Session
#endif
