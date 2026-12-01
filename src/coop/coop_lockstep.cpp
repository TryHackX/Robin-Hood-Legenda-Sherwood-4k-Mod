// coop_lockstep.cpp - the lockstep core (work package WP-20). See coop_lockstep.h and docs\coop\WP-20.md.
//
// Invariants (per epoch, all frame and tick numbers epoch-relative):
//   - P[p].have = frames of player p present or consumed: 0..have-1 (frames below D0 are implicit and
//     empty). For the local player it is the number of frames closed.
//   - every frame below nextTick has been received from every member and consumed; so a correct peer
//     never sends a frame below nextTick, and at most (closed + kMaxDelay): it can only run ticks whose
//     local frame exists (< closed) and closes frame tick + D <= closed + kMaxDelay at the next attempt.
//     Frames kept per player therefore lie in [nextTick, nextTick + 2 * kMaxDelay + 1] - kRing slots.
//   - a remote hash for tick t comes from a peer that executed t, which needs the local frame t, so
//     t < closed <= nextTick + kMaxDelay + 1; and it arrives at the latest with that peer's frame
//     t + 1 + D, which the local side needs before running tick t + 1 + D - so t >= nextTick - kMaxDelay - 2.
//     Pending remote hashes fit kPend slots, and the local ring (kHashRingLen) always holds tick t.

#if SHERWOODFIX_COOP

#include "coop_lockstep.h"

#include <chrono>
#include <cstring>
#include <new>
#include <vector>

namespace Coop {

using namespace LockProto;

namespace {

constexpr uint32_t kRing = 64;
constexpr uint32_t kPend = 64;
constexpr size_t   kMaxNotices = 256;
constexpr uint16_t kParkOffset = 0x7FFF;

static_assert(kRing > 2u * kMaxDelay + 2u, "the frame ring must hold the whole window");
static_assert(kPend > 2u * kMaxDelay + 4u, "pending remote hashes must fit");
static_assert(kHashRingLen > 2u * kMaxDelay + 4u, "the local hash ring must cover late remote hashes");

uint64_t SteadyMs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Slot {
    bool     present = false;
    uint32_t frame = 0;
    uint32_t closedAt = 0;
    uint16_t nEvents = 0;
    uint8_t  nCtl = 0;
    std::vector<uint8_t> ev;    // event block as on the wire: { u8 len, bytes }*
    std::vector<uint8_t> ctl;   // control block as on the wire: { u8 kind, u8 len, bytes }*
};

struct PendHash {
    bool     valid = false;
    uint32_t tick = 0;
    uint64_t hash = 0;
};

struct PlayerState {
    bool     member = false;
    uint32_t have = 0;
    bool     anyClosedAt = false;
    uint32_t lastClosedAt = 0;
    bool     anyHash = false;
    uint32_t lastHashTick = 0;
    uint64_t lastRecvMs = 0;
    Slot     ring[kRing];
    PendHash pend[kPend];
};

struct RingHash {
    bool     valid = false;
    uint32_t tick = 0;
    uint64_t hash = 0;
};

} // namespace

struct Lockstep::Impl {
    LsConfig cfg;

    // epoch
    bool     inEpoch = false;
    bool     hadEpoch = false;
    uint16_t epoch = 0;
    uint8_t  members = 0;
    uint8_t  local = 0;
    uint8_t  nMembers = 0;
    uint8_t  order[kMaxPlayers] = {};
    uint8_t  delay = kDefaultDelay;
    uint32_t implicitFrames = 0;
    uint32_t nextTick = 0;
    bool     attempted = false;     // the first attempt of nextTick happened (its local frame is closed)
    bool     runPending = false;    // Attempt() returned Run; Complete() expected
    LsGateInfo lastRun;             // what that Attempt() returned

    // waiting on nextTick
    bool     waiting = false;
    uint64_t waitSince = 0;
    uint8_t  stallLevel = 0;        // 0 none, 1 Stall reported, 2 StallTimeout reported

    PlayerState P[kMaxPlayers];

    // local input for the next frame
    std::vector<uint8_t> pendEv;
    uint16_t pendEvCount = 0;
    std::vector<uint8_t> pendCtl;
    uint8_t  pendCtlCount = 0;

    // hashes not sent yet (ascending ticks)
    uint32_t sendTick[kMaxHashes] = {};
    uint64_t sendHash[kMaxHashes] = {};
    uint8_t  nSend = 0;

    RingHash ring[kHashRingLen];

    // outbox: { u16 len, payload }*; outRead = first unread byte
    std::vector<uint8_t> out;
    size_t   outRead = 0;

    std::vector<LsItem> items;

    LsNotice notices[kMaxNotices];
    size_t   noticeHead = 0, noticeCount = 0;

    bool     diverged = false;
    uint32_t divTick = 0;
    uint8_t  divPlayer = 0;
    uint8_t  divReported = 0;       // players with a Divergence notice in this epoch
    static constexpr size_t kMisRing = 64;   // WP-LAN-3: every differing tick (PollMismatch), the newest kept
    uint32_t misTick[kMisRing] = {};
    uint8_t  misPlayer[kMisRing] = {};
    size_t   misHead = 0, misCount = 0;

    bool     failed = false;       // an allocation failed: the epoch cannot go on (session: resync)

    LsStats  st;

    uint64_t Now() const { return cfg.clockMs ? cfg.clockMs(cfg.clockCtx) : SteadyMs(); }

    void Notice(const LsNotice& n)
    {
        if (noticeCount == kMaxNotices) {        // keep the newest
            noticeHead = (noticeHead + 1) % kMaxNotices;
            --noticeCount;
            ++st.noticesDropped;
        }
        notices[(noticeHead + noticeCount) % kMaxNotices] = n;
        ++noticeCount;
    }

    void ResetEpochState()
    {
        for (int p = 0; p < kMaxPlayers; ++p) {
            PlayerState& s = P[p];
            s.member = false;
            s.have = 0;
            s.anyClosedAt = false;
            s.lastClosedAt = 0;
            s.anyHash = false;
            s.lastHashTick = 0;
            s.lastRecvMs = 0;
            for (Slot& sl : s.ring) { sl.present = false; sl.nEvents = 0; sl.nCtl = 0; sl.ev.clear(); sl.ctl.clear(); }
            for (PendHash& ph : s.pend) ph.valid = false;
        }
        for (RingHash& r : ring) r.valid = false;
        pendEv.clear();
        pendEvCount = 0;
        pendCtl.clear();
        pendCtlCount = 0;
        nSend = 0;
        out.clear();
        outRead = 0;
        items.clear();
        nextTick = 0;
        attempted = false;
        runPending = false;
        lastRun = LsGateInfo{};
        waiting = false;
        waitSince = 0;
        stallLevel = 0;
        failed = false;
        misHead = misCount = 0;
    }

    uint8_t MissingMask(bool countLocal) const
    {
        uint8_t mask = 0;
        for (int i = 0; i < nMembers; ++i) {
            const int p = order[i];
            if (p == local && !countLocal) continue;
            if (P[p].have <= nextTick) mask = uint8_t(mask | (1u << p));
        }
        return mask;
    }

    uint32_t Ready(bool countLocal) const
    {
        uint32_t lo = 0xFFFFFFFFu;
        for (int i = 0; i < nMembers; ++i) {
            const int p = order[i];
            if (p == local && !countLocal) continue;
            if (P[p].have < lo) lo = P[p].have;
        }
        if (lo == 0xFFFFFFFFu) return 1;            // alone: nothing to wait for
        return lo > nextTick ? lo - nextTick : 0;
    }

    int32_t Ahead() const
    {
        int32_t best = 0;
        bool any = false;
        for (int i = 0; i < nMembers; ++i) {
            const int p = order[i];
            if (p == local || !P[p].anyClosedAt) continue;
            const int32_t a = int32_t(int64_t(P[p].lastClosedAt) - int64_t(nextTick));
            if (!any || a > best) { best = a; any = true; }
        }
        return any ? best : 0;
    }

    void CompareHash(int p, uint32_t tick, uint64_t localHash, uint64_t remoteHash)
    {
        ++st.hashesCompared;
        if (localHash == remoteHash) return;
        ++st.hashMismatches;
        if (misCount == kMisRing) { misHead = (misHead + 1) % kMisRing; --misCount; }
        misTick[(misHead + misCount) % kMisRing] = tick;
        misPlayer[(misHead + misCount) % kMisRing] = uint8_t(p);
        ++misCount;
        if (!diverged || tick < divTick) { diverged = true; divTick = tick; divPlayer = uint8_t(p); }
        if (!(divReported & (1u << p))) {
            divReported = uint8_t(divReported | (1u << p));
            LsNotice n;
            n.kind = LsNoticeKind::Divergence;
            n.epoch = epoch;
            n.tick = tick;
            n.players = uint8_t(1u << p);
            n.local = localHash;
            n.remote = remoteHash;
            Notice(n);
        }
    }

    // Copies a block into a slot vector; false on allocation failure.
    static bool Assign(std::vector<uint8_t>& dst, const uint8_t* p, size_t n)
    {
        try {
            dst.assign(p, p + n);
            return true;
        } catch (...) {
            return false;
        }
    }

    // Closes local frames up to nextTick + delay (first attempt of nextTick). False on allocation failure.
    bool CloseFrames()
    {
        PlayerState& me = P[local];
        const uint32_t target = nextTick + delay;
        if (target < me.have) return true;          // D fell: that frame exists already, commands wait
        if (outRead == out.size()) { out.clear(); outRead = 0; }
        try {
            while (me.have <= target) {
                const uint32_t f = me.have;
                const bool last = f == target;
                InputHeader h;
                h.epoch = epoch;
                h.frame = f;
                h.player = local;
                h.flags = 0;
                h.closedAt = nextTick;
                h.nHash = last ? nSend : 0;
                h.nCtl = last ? pendCtlCount : 0;
                h.nEvents = last ? pendEvCount : 0;
                const size_t hashBytes = size_t(h.nHash) * kHashEntrySize;
                const size_t ctlBytes = last ? pendCtl.size() : 0;
                const size_t evBytes = last ? pendEv.size() : 0;
                const size_t len = kInputHeader + hashBytes + ctlBytes + evBytes;
                const size_t at = out.size();
                out.resize(at + 2 + len);
                uint8_t* w = out.data() + at;
                Put16(w, uint32_t(len));
                w += 2;
                PutInputHeader(w, h);
                uint8_t* q = w + kInputHeader;
                for (unsigned i = 0; i < h.nHash; ++i, q += kHashEntrySize) {
                    Put32(q, sendTick[i]);
                    Put64(q + 4, sendHash[i]);
                }
                if (ctlBytes) std::memcpy(q, pendCtl.data(), ctlBytes);
                q += ctlBytes;
                if (evBytes) std::memcpy(q, pendEv.data(), evBytes);

                Slot& s = me.ring[f % kRing];
                if (last) {
                    s.ev.assign(pendEv.begin(), pendEv.end());
                    s.ctl.assign(pendCtl.begin(), pendCtl.end());
                } else {
                    s.ev.clear();
                    s.ctl.clear();
                }
                s.present = true;
                s.frame = f;
                s.closedAt = nextTick;
                s.nEvents = h.nEvents;
                s.nCtl = h.nCtl;
                me.have = f + 1;
                ++st.framesClosed;
                if (!last) ++st.gapFrames;
                st.bytesOut += len;
                if (last) {
                    pendEv.clear();
                    pendEvCount = 0;
                    pendCtl.clear();
                    pendCtlCount = 0;
                    nSend = 0;
                }
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    void BuildItems() noexcept
    {
        try {
            BuildItemsInner();
        } catch (...) {            // capacity is reserved in the constructor: push_back never allocates
            items.clear();
            failed = true;
        }
    }

    void BuildItemsInner()
    {
        items.clear();
        const uint32_t T = nextTick;
        if (T < implicitFrames) return;
        // 1. the host's session commands
        if (members & (1u << kHostPlayer)) {
            const Slot& hs = P[kHostPlayer].ring[T % kRing];
            const uint8_t* c = hs.ctl.data();
            const uint8_t* end = c + hs.ctl.size();
            uint16_t idx = 0;
            while (c < end) {
                const uint8_t kind = c[0];
                const uint8_t len = c[1];
                if (IsSessionKind(kind)) {
                    LsItem it;
                    it.kind = LsItemKind::Session;
                    it.player = kHostPlayer;
                    it.code = kind;
                    it.len = len;
                    it.index = idx;
                    it.data = c + 2;
                    items.push_back(it);
                }
                ++idx;
                c += 2 + len;
            }
        }
        // 2. the players' events in the rotated order
        const uint32_t first = T % nMembers;
        for (uint32_t k = 0; k < nMembers; ++k) {
            const uint8_t p = order[(first + k) % nMembers];
            const Slot& s = P[p].ring[T % kRing];
            const uint8_t* e = s.ev.data();
            const uint8_t* end = e + s.ev.size();
            uint16_t idx = 0;
            while (e < end) {
                const uint8_t len = e[0];
                LsItem it;
                it.kind = LsItemKind::Event;
                it.player = p;
                it.code = 0;
                it.len = len;
                it.index = idx++;
                it.data = e + 1;
                items.push_back(it);
                e += 1 + len;
            }
        }
        st.itemsDelivered += uint32_t(items.size());
    }
};

// =====================================================================================================

Lockstep::Lockstep() noexcept
    : m_(nullptr)
{
    Impl* m = new (std::nothrow) Impl;
    if (!m) return;
    try {
        m->pendEv.reserve(kMaxEventBlock);
        m->pendCtl.reserve(kMaxCtlBlock);
        m->items.reserve(size_t(kMaxPlayers) * kMaxEvents + kMaxCtl);
        m->out.reserve(4096);
    } catch (...) {
        delete m;
        return;
    }
    m_ = m;
}

Lockstep::~Lockstep()
{
    delete m_;
}

bool Lockstep::Valid() const noexcept { return m_ != nullptr; }
bool Lockstep::Failed() const noexcept { return m_ && m_->failed; }

LsResult Lockstep::Configure(const LsConfig& cfg) noexcept
{
    if (!m_) return LsResult::BadState;
    m_->cfg = cfg;
    return LsResult::Ok;
}

LsResult Lockstep::BeginEpoch(const LsEpoch& e) noexcept
{
    if (!m_) return LsResult::BadState;
    Impl& m = *m_;
    if (e.members == 0 || (e.members & ~0x0Fu) || !(e.members & (1u << kHostPlayer))) return LsResult::InvalidArg;
    if (e.localPlayer >= kMaxPlayers || !(e.members & (1u << e.localPlayer))) return LsResult::InvalidArg;
    if (e.delay > kMaxDelay) return LsResult::InvalidArg;
    if (m.hadEpoch && int16_t(uint16_t(e.epoch - m.epoch)) <= 0) return LsResult::InvalidArg;

    m.ResetEpochState();
    m.epoch = e.epoch;
    m.members = e.members;
    m.local = e.localPlayer;
    m.delay = e.delay;
    m.implicitFrames = e.delay;
    m.nMembers = 0;
    const uint64_t now = m.Now();
    for (int p = 0; p < kMaxPlayers; ++p) {
        if (!(e.members & (1u << p))) continue;
        m.order[m.nMembers++] = uint8_t(p);
        m.P[p].member = true;
        m.P[p].have = e.delay;
        m.P[p].lastRecvMs = now;
    }
    m.diverged = false;
    m.divTick = 0;
    m.divPlayer = 0;
    m.divReported = 0;
    m.inEpoch = true;
    m.hadEpoch = true;
    ++m.st.epochs;
    return LsResult::Ok;
}

void Lockstep::EndEpoch() noexcept
{
    if (!m_) return;
    Impl& m = *m_;
    if (!m.inEpoch) return;
    m.inEpoch = false;
    m.pendEv.clear();
    m.pendEvCount = 0;
    m.pendCtl.clear();
    m.pendCtlCount = 0;
    m.nSend = 0;
    m.out.clear();
    m.outRead = 0;
    m.items.clear();
    m.runPending = false;
    m.attempted = false;
    m.waiting = false;
    m.stallLevel = 0;
}

// ---- local input ------------------------------------------------------------------------------------

LsResult Lockstep::AddEvent(const void* data, size_t len) noexcept
{
    if (!m_ || !m_->inEpoch) return LsResult::BadState;
    Impl& m = *m_;
    if (!data || len == 0 || len > kMaxEventBytes) return LsResult::InvalidArg;
    if (m.pendEvCount >= kMaxEvents) return LsResult::Full;
    try {
        m.pendEv.push_back(uint8_t(len));
        const uint8_t* p = static_cast<const uint8_t*>(data);
        m.pendEv.insert(m.pendEv.end(), p, p + len);
    } catch (...) {
        return LsResult::NoMemory;
    }
    ++m.pendEvCount;
    ++m.st.eventsAdded;
    return LsResult::Ok;
}

LsResult Lockstep::AddSessionCommand(uint8_t kind, const void* data, size_t len) noexcept
{
    if (!m_ || !m_->inEpoch) return LsResult::BadState;
    Impl& m = *m_;
    if (m.local != kHostPlayer) return LsResult::NotHost;
    if (!IsSessionKind(kind) || len > kMaxCtlBytes || (len && !data)) return LsResult::InvalidArg;
    if (m.pendCtlCount >= kMaxCtl) return LsResult::Full;
    try {
        m.pendCtl.push_back(kind);
        m.pendCtl.push_back(uint8_t(len));
        const uint8_t* p = static_cast<const uint8_t*>(data);
        if (len) m.pendCtl.insert(m.pendCtl.end(), p, p + len);
    } catch (...) {
        return LsResult::NoMemory;
    }
    ++m.pendCtlCount;
    return LsResult::Ok;
}

LsResult Lockstep::RequestDelay(uint8_t delay) noexcept
{
    if (!m_ || !m_->inEpoch) return LsResult::BadState;
    Impl& m = *m_;
    if (m.local != kHostPlayer) return LsResult::NotHost;
    if (delay > kMaxDelay) return LsResult::InvalidArg;
    // one SET_DELAY per frame: a second request before the frame closes replaces the first
    for (size_t i = 0; i + 1 < m.pendCtl.size(); i += 2u + m.pendCtl[i + 1]) {
        if (m.pendCtl[i] == C_SET_DELAY) { m.pendCtl[i + 2] = delay; return LsResult::Ok; }
    }
    if (m.pendCtlCount >= kMaxCtl) return LsResult::Full;
    try {
        m.pendCtl.push_back(C_SET_DELAY);
        m.pendCtl.push_back(1);
        m.pendCtl.push_back(delay);
    } catch (...) {
        return LsResult::NoMemory;
    }
    ++m.pendCtlCount;
    return LsResult::Ok;
}

size_t Lockstep::PendingEvents() const noexcept { return m_ ? m_->pendEvCount : 0; }

// ---- received frames ----------------------------------------------------------------------------------

LsInput Lockstep::OnInput(const void* payload, size_t len, int fromSlot, LsInputInfo* info) noexcept
{
    LsInputInfo tmp;
    LsInputInfo& inf = info ? *info : tmp;
    inf = LsInputInfo{};
    if (!m_) { inf.error = LsError::NoMemory; return LsInput::Rejected; }
    Impl& m = *m_;
    auto reject = [&](LsError e) { inf.error = e; ++m.st.rejected; return LsInput::Rejected; };

    InputView v;
    const InputErr pe = payload ? ParseInput(static_cast<const uint8_t*>(payload), len, v) : InputErr::Short;
    if (pe != InputErr::None) { inf.parse = pe; return reject(LsError::Malformed); }
    inf.epoch = v.h.epoch;
    inf.player = v.h.player;
    inf.frame = v.h.frame;

    if (!m.inEpoch) { ++m.st.ignored; return LsInput::Ignored; }
    const int16_t d = int16_t(uint16_t(v.h.epoch - m.epoch));
    if (d < 0) { ++m.st.ignored; return LsInput::Ignored; }
    if (d > 0) return reject(LsError::FutureEpoch);

    const uint8_t p = v.h.player;
    if (p >= kMaxPlayers || !m.P[p].member) return reject(LsError::NotMember);
    if (p == m.local) return reject(LsError::FromSelf);
    if (fromSlot >= 0) {
        if (m.local == kHostPlayer ? fromSlot != int(p) : fromSlot != int(kHostPlayer)) return reject(LsError::WrongSource);
    }
    PlayerState& pl = m.P[p];
    const uint32_t closed = m.P[m.local].have;
    const uint32_t f = v.h.frame;
    if (f != pl.have) return reject(LsError::Sequence);
    if (uint64_t(f) > uint64_t(closed) + kMaxDelay) return reject(LsError::TooFar);
    if (f < m.nextTick || f - m.nextTick >= kRing) return reject(LsError::TooFar);     // follows from the above
    const uint32_t ca = v.h.closedAt;
    if (ca > f || f - ca > kMaxDelay) return reject(LsError::ClosedAt);
    if (pl.anyClosedAt && ca < pl.lastClosedAt) return reject(LsError::ClosedAt);
    if (ca > closed) return reject(LsError::ClosedAt);          // it ran ticks this side has no frame for

    {
        bool any = pl.anyHash;
        uint32_t prev = pl.lastHashTick;
        for (unsigned i = 0; i < v.h.nHash; ++i) {
            const uint32_t t = Get32(v.hashes + size_t(i) * kHashEntrySize);
            if ((any && t <= prev) || t >= ca) return reject(LsError::HashOrder);
            any = true;
            prev = t;
        }
    }
    if (v.h.nCtl) {
        if (p != kHostPlayer) return reject(LsError::CtlNotHost);
        const uint8_t* c = v.ctl;
        for (unsigned i = 0; i < v.h.nCtl; ++i) {
            const uint8_t kind = c[0];
            const uint8_t clen = c[1];
            if (kind == C_SET_DELAY) {
                if (clen != 1 || c[2] > kMaxDelay) return reject(LsError::CtlValue);
            } else if (!IsSessionKind(kind)) {
                return reject(LsError::CtlKind);
            }
            c += 2 + clen;
        }
    }

    Slot& s = pl.ring[f % kRing];
    if (s.present) return reject(LsError::Sequence);            // cannot happen: the window is smaller than the ring
    if (!Impl::Assign(s.ev, v.events, v.eventsLen) || !Impl::Assign(s.ctl, v.ctl, v.ctlLen)) {
        s.ev.clear();
        s.ctl.clear();
        m.failed = true;
        return reject(LsError::NoMemory);
    }
    s.present = true;
    s.frame = f;
    s.closedAt = ca;
    s.nEvents = v.h.nEvents;
    s.nCtl = v.h.nCtl;
    pl.have = f + 1;
    pl.anyClosedAt = true;
    pl.lastClosedAt = ca;
    pl.lastRecvMs = m.Now();
    ++m.st.framesReceived;
    m.st.bytesIn += len;

    for (unsigned i = 0; i < v.h.nHash; ++i) {
        const uint8_t* q = v.hashes + size_t(i) * kHashEntrySize;
        const uint32_t t = Get32(q);
        const uint64_t h = Get64(q + 4);
        pl.anyHash = true;
        pl.lastHashTick = t;
        if (t < m.nextTick) {
            const RingHash& r = m.ring[t % kHashRingLen];
            if (r.valid && r.tick == t) m.CompareHash(p, t, r.hash, h);
        } else {
            PendHash& ph = pl.pend[t % kPend];
            ph.valid = true;
            ph.tick = t;
            ph.hash = h;
        }
    }
    return LsInput::Accepted;
}

// ---- the tick ---------------------------------------------------------------------------------------

LsGateInfo Lockstep::Attempt() noexcept
{
    if (!m_) return LsGateInfo{};
    Impl& m = *m_;
    if (!m.inEpoch || m.failed) return LsGateInfo{};
    ++m.st.attempts;
    if (m.runPending) return m.lastRun;           // asked again before Complete(): the same answer
    if (!m.attempted) {
        if (!m.CloseFrames()) { m.failed = true; return LsGateInfo{}; }
        m.attempted = true;
    }
    const uint64_t now = m.Now();
    LsGateInfo g;
    g.tick = m.nextTick;
    g.ahead = m.Ahead();
    const uint8_t mask = m.MissingMask(true);
    if (mask) {
        if (!m.waiting) {
            m.waiting = true;
            m.waitSince = now;
            m.stallLevel = 0;
            ++m.st.waitedTicks;
        }
        ++m.st.blockedAttempts;
        g.gate = LsGate::Wait;
        g.waitMask = mask;
        g.waitMs = uint32_t(now - m.waitSince);
        const uint8_t level = g.waitMs >= m.cfg.stallTimeoutMs ? 2 : g.waitMs >= m.cfg.stallNoticeMs ? 1 : 0;
        while (m.stallLevel < level) {
            ++m.stallLevel;
            LsNotice n;
            n.kind = m.stallLevel == 1 ? LsNoticeKind::Stall : LsNoticeKind::StallTimeout;
            n.epoch = m.epoch;
            n.tick = m.nextTick;
            n.players = mask;
            n.ms = g.waitMs;
            m.Notice(n);
        }
        return g;
    }
    if (m.waiting) {
        const uint32_t w = uint32_t(now - m.waitSince);
        g.waitMs = w;
        m.st.totalWaitMs += w;
        if (w > m.st.maxWaitMs) m.st.maxWaitMs = w;
        if (m.stallLevel) {
            LsNotice n;
            n.kind = LsNoticeKind::StallEnd;
            n.epoch = m.epoch;
            n.tick = m.nextTick;
            n.ms = w;
            m.Notice(n);
        }
        m.waiting = false;
        m.stallLevel = 0;
    }
    g.gate = LsGate::Run;
    g.ready = m.Ready(true);
    m.BuildItems();
    if (m.failed) return LsGateInfo{};
    m.runPending = true;
    m.lastRun = g;
    return g;
}

const LsItem* Lockstep::Items(size_t& count) const noexcept
{
    if (!m_ || !m_->runPending) { count = 0; return nullptr; }
    count = m_->items.size();
    return m_->items.data();
}

LsResult Lockstep::Complete(uint64_t hash) noexcept
{
    if (!m_) return LsResult::BadState;
    Impl& m = *m_;
    if (!m.inEpoch || !m.runPending) return LsResult::BadState;
    const uint32_t T = m.nextTick;

    RingHash& r = m.ring[T % kHashRingLen];
    r.valid = true;
    r.tick = T;
    r.hash = hash;

    if (m.nSend == kMaxHashes) {                  // cannot happen with kMaxHashes > kMaxDelay + 1; keep the newest
        std::memmove(m.sendTick, m.sendTick + 1, sizeof(uint32_t) * (kMaxHashes - 1));
        std::memmove(m.sendHash, m.sendHash + 1, sizeof(uint64_t) * (kMaxHashes - 1));
        --m.nSend;
    }
    m.sendTick[m.nSend] = T;
    m.sendHash[m.nSend] = hash;
    ++m.nSend;

    for (int i = 0; i < m.nMembers; ++i) {
        const int p = m.order[i];
        if (p == m.local) continue;
        PendHash& ph = m.P[p].pend[T % kPend];
        if (ph.valid && ph.tick == T) {
            m.CompareHash(p, T, hash, ph.hash);
            ph.valid = false;
        }
    }

    if (T >= m.implicitFrames) {
        const Slot& hs = m.P[kHostPlayer].ring[T % kRing];
        int newDelay = -1;
        for (size_t i = 0; i + 1 < hs.ctl.size(); i += 2u + hs.ctl[i + 1])
            if (hs.ctl[i] == C_SET_DELAY) newDelay = hs.ctl[i + 2];
        if (newDelay >= 0 && uint8_t(newDelay) != m.delay) {
            LsNotice n;
            n.kind = LsNoticeKind::DelayChanged;
            n.epoch = m.epoch;
            n.tick = T;
            n.oldDelay = m.delay;
            n.newDelay = uint8_t(newDelay);
            m.Notice(n);
            m.delay = uint8_t(newDelay);
            ++m.st.delayChanges;
        }
        for (int i = 0; i < m.nMembers; ++i) {
            Slot& s = m.P[m.order[i]].ring[T % kRing];
            s.present = false;
        }
    }

    if (m.lastRun.ahead >= 2) ++m.st.catchUpTicks;
    m.items.clear();
    m.runPending = false;
    m.attempted = false;
    ++m.nextTick;
    ++m.st.ticks;
    return LsResult::Ok;
}

LsGateInfo Lockstep::Peek() const noexcept
{
    if (!m_) return LsGateInfo{};
    const Impl& m = *m_;
    LsGateInfo g;
    if (!m.inEpoch || m.failed) return g;
    g.tick = m.nextTick;
    g.ahead = m.Ahead();
    const uint8_t mask = m.MissingMask(m.attempted);     // before the first attempt the local frame is not closed yet
    if (mask) {
        g.gate = LsGate::Wait;
        g.waitMask = mask;
        g.waitMs = m.waiting ? uint32_t(m.Now() - m.waitSince) : 0;
        return g;
    }
    g.gate = LsGate::Run;
    g.ready = m.Ready(m.attempted);
    return g;
}

LsPace Lockstep::Hint() const noexcept
{
    if (!m_) return LsPace::Normal;
    const Impl& m = *m_;
    if (!m.inEpoch || m.failed || m.runPending) return LsPace::Normal;
    const uint8_t mask = m.MissingMask(m.attempted);
    if (mask) return m.attempted ? LsPace::RetrySoon : LsPace::Normal;
    return m.Ahead() >= 2 ? LsPace::CatchUp : LsPace::Normal;
}

// ---- to the transport -----------------------------------------------------------------------------------

bool Lockstep::NextOutgoing(const uint8_t*& data, size_t& len) noexcept
{
    data = nullptr;
    len = 0;
    if (!m_) return false;
    Impl& m = *m_;
    if (m.outRead + 2 > m.out.size()) {
        m.out.clear();
        m.outRead = 0;
        return false;
    }
    len = Get16(m.out.data() + m.outRead);
    data = m.out.data() + m.outRead + 2;
    m.outRead += 2 + len;
    return true;
}

LsWindow Lockstep::Window() const noexcept
{
    LsWindow w;
    if (!m_) return w;
    const Impl& m = *m_;
    if (!m.inEpoch) {
        w.parked = true;
        w.epoch = uint16_t((m.hadEpoch ? m.epoch : 0) + kParkOffset);
        w.first = 0;
        w.span = 0;
        return w;
    }
    w.parked = false;
    w.epoch = m.epoch;
    w.first = m.nextTick;
    const uint32_t last = m.P[m.local].have + kMaxDelay;
    w.span = uint16_t(last - m.nextTick);
    return w;
}

// ---- reports ------------------------------------------------------------------------------------------

bool Lockstep::PollNotice(LsNotice& n) noexcept
{
    if (!m_ || m_->noticeCount == 0) return false;
    Impl& m = *m_;
    n = m.notices[m.noticeHead];
    m.noticeHead = (m.noticeHead + 1) % kMaxNotices;
    --m.noticeCount;
    return true;
}

bool Lockstep::InEpoch() const noexcept { return m_ && m_->inEpoch; }
uint16_t Lockstep::Epoch() const noexcept { return m_ ? m_->epoch : 0; }
uint8_t Lockstep::Members() const noexcept { return m_ && m_->inEpoch ? m_->members : 0; }
uint8_t Lockstep::LocalPlayer() const noexcept { return m_ ? m_->local : 0; }
uint32_t Lockstep::NextTick() const noexcept { return m_ ? m_->nextTick : 0; }
uint32_t Lockstep::ClosedFrames() const noexcept { return m_ && m_->inEpoch ? m_->P[m_->local].have : 0; }
uint8_t Lockstep::Delay() const noexcept { return m_ ? m_->delay : 0; }

uint32_t Lockstep::ReceivedFrames(int player) const noexcept
{
    if (!m_ || !m_->inEpoch || player < 0 || player >= kMaxPlayers || !m_->P[player].member) return 0;
    return m_->P[player].have;
}

uint32_t Lockstep::SilenceMs(int player) const noexcept
{
    if (!m_ || !m_->inEpoch || player < 0 || player >= kMaxPlayers || !m_->P[player].member || player == m_->local) return 0;
    return uint32_t(m_->Now() - m_->P[player].lastRecvMs);
}

bool Lockstep::FirstDivergence(uint32_t& tick, uint8_t& player) const noexcept
{
    if (!m_ || !m_->diverged) return false;
    tick = m_->divTick;
    player = m_->divPlayer;
    return true;
}

bool Lockstep::PollMismatch(uint32_t& tick, uint8_t& player) noexcept
{
    if (!m_ || !m_->misCount) return false;
    tick = m_->misTick[m_->misHead];
    player = m_->misPlayer[m_->misHead];
    m_->misHead = (m_->misHead + 1) % Impl::kMisRing;
    --m_->misCount;
    return true;
}

bool Lockstep::LocalHash(uint32_t tick, uint64_t& hash) const noexcept
{
    if (!m_) return false;
    const RingHash& r = m_->ring[tick % kHashRingLen];
    if (!r.valid || r.tick != tick) return false;
    hash = r.hash;
    return true;
}

uint32_t Lockstep::ExportHashes(uint32_t fromTick, uint64_t* out, uint32_t max) const noexcept
{
    if (!m_ || !out) return 0;
    uint32_t n = 0;
    while (n < max && n < kHashRingLen) {
        const uint32_t t = fromTick + n;
        const RingHash& r = m_->ring[t % kHashRingLen];
        if (!r.valid || r.tick != t) break;
        out[n++] = r.hash;
    }
    return n;
}

bool Lockstep::CompareHashes(uint32_t firstTick, const uint64_t* hashes, uint32_t count, uint32_t& firstDiff,
                             uint32_t* compared) const noexcept
{
    uint32_t c = 0;
    bool found = false;
    if (m_ && hashes) {
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t t = firstTick + i;
            const RingHash& r = m_->ring[t % kHashRingLen];
            if (!r.valid || r.tick != t) continue;
            ++c;
            if (r.hash != hashes[i]) { firstDiff = t; found = true; break; }
        }
    }
    if (compared) *compared = c;
    return found;
}

void Lockstep::GetStats(LsStats& s) const noexcept
{
    if (m_) s = m_->st; else s = LsStats{};
}

uint8_t Lockstep::RotatedOrder(uint8_t members, uint32_t tick, uint8_t out[kMaxPlayers]) noexcept
{
    uint8_t list[kMaxPlayers];
    uint8_t n = 0;
    for (int p = 0; p < kMaxPlayers; ++p)
        if (members & (1u << p)) list[n++] = uint8_t(p);
    if (!n) return 0;
    const uint32_t first = tick % n;
    for (uint32_t k = 0; k < n; ++k) out[k] = list[(first + k) % n];
    return n;
}

const char* Lockstep::ResultText(LsResult r) noexcept
{
    switch (r) {
    case LsResult::Ok:         return "Ok";
    case LsResult::BadState:   return "BadState";
    case LsResult::InvalidArg: return "InvalidArg";
    case LsResult::Full:       return "Full";
    case LsResult::NotHost:    return "NotHost";
    case LsResult::NoMemory:   return "NoMemory";
    }
    return "?";
}

const char* Lockstep::ErrorText(LsError e) noexcept
{
    switch (e) {
    case LsError::None:        return "None";
    case LsError::Malformed:   return "Malformed";
    case LsError::FutureEpoch: return "FutureEpoch";
    case LsError::NotMember:   return "NotMember";
    case LsError::FromSelf:    return "FromSelf";
    case LsError::WrongSource: return "WrongSource";
    case LsError::Sequence:    return "Sequence";
    case LsError::TooFar:      return "TooFar";
    case LsError::ClosedAt:    return "ClosedAt";
    case LsError::HashOrder:   return "HashOrder";
    case LsError::CtlNotHost:  return "CtlNotHost";
    case LsError::CtlKind:     return "CtlKind";
    case LsError::CtlValue:    return "CtlValue";
    case LsError::NoMemory:    return "NoMemory";
    }
    return "?";
}

const char* Lockstep::GateText(LsGate g) noexcept
{
    switch (g) {
    case LsGate::NoEpoch: return "NoEpoch";
    case LsGate::Run:     return "Run";
    case LsGate::Wait:    return "Wait";
    }
    return "?";
}

const char* Lockstep::PaceText(LsPace p) noexcept
{
    switch (p) {
    case LsPace::Normal:    return "Normal";
    case LsPace::RetrySoon: return "RetrySoon";
    case LsPace::CatchUp:   return "CatchUp";
    }
    return "?";
}

const char* Lockstep::NoticeText(LsNoticeKind k) noexcept
{
    switch (k) {
    case LsNoticeKind::Stall:        return "Stall";
    case LsNoticeKind::StallTimeout: return "StallTimeout";
    case LsNoticeKind::StallEnd:     return "StallEnd";
    case LsNoticeKind::Divergence:   return "Divergence";
    case LsNoticeKind::DelayChanged: return "DelayChanged";
    }
    return "?";
}

} // namespace Coop

#endif // SHERWOODFIX_COOP
