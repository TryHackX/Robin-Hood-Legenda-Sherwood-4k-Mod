#include "coop_test.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_tick.h"
#include "coop_proto_lockstep.h"
#include "../logger.h"

#include <windows.h>
#include <share.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

// See coop_test.h. The session (record / replay) lives here; coop_cmd tells it what happens through its Observer.
// Threads: the "co" verbs run on the harness's reader thread, everything else on the game's thread; the session's
// files and arrays are guarded by one SRW lock (a plain value - nothing made before DllMain).
namespace Coop::Test {
namespace {
using namespace CmdProto;
using Cmd::Item;
using Cmd::ExecInfo;

constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;

SRWLOCK g_lock = SRWLOCK_INIT;
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

enum Mode : int { M_OFF = 0, M_ARM_REC, M_ARM_PLAY, M_REC, M_PLAY };
volatile int g_mode = M_OFF;
char     g_name[32] = {};
char     g_tag[32] = {};
bool     g_camRec = true;
char     g_dir[MAX_PATH] = {};               // <game dir>\tools\out\harness\ (the harness's folder)
uint32_t g_tick0 = 0;                        // the level tick of the session's tick 0
volatile uint32_t g_ticks = 0;               // session ticks run
FILE*    g_cmds = nullptr;                   // recording: the commands
FILE*    g_exec = nullptr;                   // the execution log
float    g_lastCam[3] = {};
bool     g_lastCamValid = false;
uint32_t g_written = 0;                      // X lines written

// replay
Item*    g_play = nullptr;
int      g_playCount = 0, g_playNext = 0;
struct View { uint32_t tick; float cam[2]; float zoom; };
View*    g_track = nullptr;
int      g_trackCount = 0, g_trackNext = 0;
char*    g_refText = nullptr;                // the recording's execution log, its X and R lines
const char** g_refX = nullptr;
const char** g_refR = nullptr;
int      g_refXCount = 0, g_refRCount = 0, g_cmpX = 0, g_cmpR = 0, g_misX = 0, g_misR = 0;
int      g_firstMisX = -1, g_firstMisR = -1;
uint32_t g_playSkipped = 0;

// requests of the verbs, applied on the game's thread
// WP-32: `at` >= 0 - the request waits for the loop pass after session tick at-1 (its command lands in the same frame on
// every instance that asked for the same tick: two players' commands in one tick, the lock's tie)
struct Request { int kind; float x, y; uint32_t a; bool right; float x1, y1; int32_t at = -1; };
enum : int { R_WCLICK = 1, R_HERO = 2, R_HCLICK = 3, R_ACT = 4, R_DRAG = 5, R_HUDBTN = 6, R_HUDDROP = 7, R_PARTY = 8,   // 6..8: WP-32b
              R_CAMPBTN = 9, R_CAMPSEND = 10 };                                                                         // WP-61
Request  g_req[16];
int      g_reqCount = 0;
// WP-31a: a drag (a frame of the selection, or a sword stroke while a hero fights) - one step per level tick, so every
// pointer position goes into a frame of its own (moves in one frame are merged): press, three moves, release
struct Drag { bool on; float from[2], to[2]; int step; uint32_t lastTick; };
Drag     g_drag{};
volatile bool g_camReq = false;
float    g_camReqXY[2] = {};
volatile bool g_wander = false;
uint32_t g_wanderSeed = 1;
uint32_t g_wanderPass = 0;
volatile uint32_t g_requestsDone = 0, g_requestsFailed = 0;
float    g_camTrace[2] = {};               // WP-31b: the local camera last written as a "K" line
bool     g_camTraceValid = false;

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }

bool ValidName(const char* s) {
    if (!s[0]) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) return false;
    }
    return std::strlen(s) <= 24;
}

FILE* OpenOut(const char* leaf, const char* mode) {
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%s%s", g_dir, leaf);
    return _fsopen(path, mode, _SH_DENYNO);
}

void Hex(const uint8_t* p, size_t n, char* out) {
    static const char kHex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < n; ++i) { out[2 * i] = kHex[p[i] >> 4]; out[2 * i + 1] = kHex[p[i] & 15]; }
    out[2 * n] = 0;
}
bool Unhex(const char* s, uint8_t* out, size_t n) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (size_t i = 0; i < n; ++i) {
        const int hi = nib(s[2 * i]), lo = nib(s[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>(hi * 16 + lo);
    }
    return true;
}

void FreeReplay() {
    delete[] g_play;   g_play = nullptr;   g_playCount = g_playNext = 0;
    delete[] g_track;  g_track = nullptr;  g_trackCount = g_trackNext = 0;
    delete[] g_refX;   g_refX = nullptr;
    delete[] g_refR;   g_refR = nullptr;
    delete[] g_refText; g_refText = nullptr;
    g_refXCount = g_refRCount = 0;
}

// the session's end - its files closed (the lock is held)
void EndSession(const char* why) {
    if (g_mode == M_REC || g_mode == M_PLAY) {
        const bool play = g_mode == M_PLAY;
        if (g_exec) {
            std::fprintf(g_exec, "# end ticks=%u why=%s x=%u", g_ticks, why, g_written);
            if (play) std::fprintf(g_exec, " compared=%d/%d misX=%d firstMisX=%d comparedR=%d misR=%d firstMisR=%d playSkipped=%u",
                                   g_cmpX, g_refXCount, g_misX, g_firstMisX, g_cmpR, g_misR, g_firstMisR, g_playSkipped);
            std::fputc('\n', g_exec);
        }
        if (g_cmds) std::fprintf(g_cmds, "# end ticks=%u why=%s\n", g_ticks, why);
        Logger::Warn("Coop: test - %s session '%s'%s%s ended after %u ticks (%s): %u commands executed%s.", play ? "replay" : "record",
                     g_name, play ? " tag " : "", play ? g_tag : "", g_ticks, why, g_written,
                     play ? (g_misX == 0 && g_cmpX > 0 ? ", the execution log equal to the recording's so far" : ", the execution log DIFFERS from the recording's") : "");
    }
    if (g_cmds) { std::fclose(g_cmds); g_cmds = nullptr; }
    if (g_exec) { std::fclose(g_exec); g_exec = nullptr; }
    if (g_mode == M_PLAY) {
        Cmd::SetFeed(nullptr);
        Cmd::SetLiveInputDropped(false);
    }
    g_mode = M_OFF;
    FreeReplay();
}

// ---- the replay's input -------------------------------------------------------------------------------------------
bool LoadRecording() {
    char leaf[96];
    std::snprintf(leaf, sizeof(leaf), "coop_%s_cmds.txt", g_name);
    FILE* f = OpenOut(leaf, "r");
    if (!f) { Logger::Warn("Coop: test - no recording %s%s.", g_dir, leaf); return false; }
    // two passes: count, then fill
    static char line[1024];
    int nc = 0, nv = 0;
    while (std::fgets(line, sizeof(line), f)) {
        if (line[0] == 'C' || line[0] == 'S') ++nc;
        else if (line[0] == 'V') ++nv;
    }
    g_play = new Item[nc > 0 ? nc : 1];
    g_track = new View[nv > 0 ? nv : 1];
    std::rewind(f);
    int bad = 0;
    while (std::fgets(line, sizeof(line), f)) {
        unsigned frame = 0, closed = 0, player = 0, seq = 0;
        if (line[0] == 'C') {
            char hex[128] = {};
            if (std::sscanf(line, "C %u %u %u %u %120s", &frame, &closed, &player, &seq, hex) != 5 || std::strlen(hex) != 2 * kCmdEventSize) { ++bad; continue; }
            uint8_t raw[kCmdEventSize];
            Item it{};
            if (!Unhex(hex, raw, kCmdEventSize)) { ++bad; continue; }
            const DecodeResult d = Decode(raw, kCmdEventSize, it.ev);      // the receiver's check, as from the network
            if (d != D_OK) { ++bad; Logger::Warn("Coop: test - recording line refused (%s): %.80s", DecodeText(d), line); continue; }
            it.frame = frame; it.closedAt = closed; it.player = static_cast<uint8_t>(player); it.seq = seq; it.ctl = 0;
            g_play[g_playCount++] = it;
        } else if (line[0] == 'S') {
            unsigned kind = 0;
            if (std::sscanf(line, "S %u %u %u %u %u", &frame, &closed, &player, &seq, &kind) != 5 || !LockProto::IsSessionKind(static_cast<uint8_t>(kind))) { ++bad; continue; }
            Item it{};
            it.frame = frame; it.closedAt = closed; it.player = static_cast<uint8_t>(player); it.seq = seq;
            it.ctl = static_cast<uint8_t>(kind);
            g_play[g_playCount++] = it;
        } else if (line[0] == 'V') {
            unsigned t = 0, cx = 0, cy = 0, z = 0;
            if (std::sscanf(line, "V %u %X %X %X", &t, &cx, &cy, &z) != 4) { ++bad; continue; }
            View& v = g_track[g_trackCount++];
            v.tick = t; v.cam[0] = BitsFloat(cx); v.cam[1] = BitsFloat(cy); v.zoom = BitsFloat(z);
        }
    }
    std::fclose(f);
    // the recording's execution log (to compare with as the replay goes)
    std::snprintf(leaf, sizeof(leaf), "coop_%s_rec_exec.txt", g_name);
    if (FILE* r = OpenOut(leaf, "rb")) {
        std::fseek(r, 0, SEEK_END);
        const long size = std::ftell(r);
        std::fseek(r, 0, SEEK_SET);
        if (size > 0 && size < 64L * 1024 * 1024) {
            g_refText = new char[static_cast<size_t>(size) + 1];
            const size_t got = std::fread(g_refText, 1, static_cast<size_t>(size), r);
            g_refText[got] = 0;
            int nx = 0, nr = 0;
            for (char* p = g_refText; *p; ) {
                char* e = std::strchr(p, '\n');
                if (p[0] == 'X') ++nx; else if (p[0] == 'R') ++nr;
                if (!e) break;
                p = e + 1;
            }
            g_refX = new const char*[nx > 0 ? nx : 1];
            g_refR = new const char*[nr > 0 ? nr : 1];
            for (char* p = g_refText; *p; ) {
                char* e = std::strchr(p, '\n');
                if (e) { *e = 0; if (e > p && e[-1] == '\r') e[-1] = 0; }
                if (p[0] == 'X') g_refX[g_refXCount++] = p; else if (p[0] == 'R') g_refR[g_refRCount++] = p;
                if (!e) break;
                p = e + 1;
            }
        }
        std::fclose(r);
    }
    Logger::Info("Coop: test - recording '%s': %d commands, %d camera points, %d lines refused; its execution log: %d X / %d R lines.",
                 g_name, g_playCount, g_trackCount, bad, g_refXCount, g_refRCount);
    return true;
}

int Feed(uint32_t tick, Item* out, int max) {
    Lock lock;
    if (g_mode != M_PLAY || !g_play) return 0;
    const uint32_t rel = tick - g_tick0;
    int n = 0;
    while (g_playNext < g_playCount && g_play[g_playNext].frame < rel) { ++g_playSkipped; ++g_playNext; }
    while (g_playNext < g_playCount && g_play[g_playNext].frame == rel && n < max) {
        out[n] = g_play[g_playNext++];
        out[n].frame = tick;
        out[n].closedAt = g_tick0 + out[n].closedAt;
        ++n;
    }
    return n;
}

// ---- the observer of coop_cmd ------------------------------------------------------------------------------------
void StartSession(bool play, uint32_t T, uint8_t* E) {
    char leaf[96];
    g_tick0 = T;
    g_ticks = 0;
    g_written = 0;
    g_lastCamValid = false;
    g_cmpX = g_cmpR = g_misX = g_misR = 0;
    g_firstMisX = g_firstMisR = -1;
    g_playSkipped = 0;
    Cmd::ResetQueue(play ? "a replay starts" : "a recording starts");
    if (play) {
        if (!LoadRecording()) { g_mode = M_OFF; FreeReplay(); return; }
        std::snprintf(leaf, sizeof(leaf), "coop_%s_%s_exec.txt", g_name, g_tag);
        g_exec = OpenOut(leaf, "w");
        g_playNext = g_trackNext = 0;
        Cmd::SetFeed(&Feed);
        Cmd::SetLiveInputDropped(true);
    } else {
        std::snprintf(leaf, sizeof(leaf), "coop_%s_cmds.txt", g_name);
        g_cmds = OpenOut(leaf, "w");
        std::snprintf(leaf, sizeof(leaf), "coop_%s_rec_exec.txt", g_name);
        g_exec = OpenOut(leaf, "w");
        Cmd::SetFeed(nullptr);
        Cmd::SetLiveInputDropped(false);
    }
    // the test's start condition - the same rand() state at tick 0 in the recording and every replay - is the session's
    // seed of WP-10b: coop_hash puts Det::SessionSeed() into the shared generator at stage 410 of this tick (co seed X).
    // coop_test no longer writes holdrand itself (WP-11a).
    uint32_t engineTick = 0;
    std::memcpy(&engineTick, E + 0x4A94, 4);
    float cam[2], zoom;
    std::memcpy(cam, E + 0x4738, 8);
    std::memcpy(&zoom, E + 0x475C, 4);
    const char* kind = play ? "play" : "rec";
    for (FILE* f : { g_cmds, g_exec }) {
        if (!f) continue;
        std::fprintf(f, "# coop_test %s '%s'%s%s: level tick %u = session tick 0, engine tick %u, D=%d, seed=%08X, camera %.3f,%.3f zoom %.4f%s\n",
                     kind, g_name, play ? " tag " : "", play ? g_tag : "", T, engineTick, Cmd::Delay(), Det::SessionSeed(), cam[0], cam[1], zoom,
                     play ? (g_camRec ? ", cam=rec" : ", cam=local") : "");
    }
    g_mode = play ? M_PLAY : M_REC;
    g_camTraceValid = false;
    Logger::Warn("Coop: test - %s session '%s'%s%s started at level tick %u (engine tick %u, D=%d)%s.", play ? "replay" : "record", g_name,
                 play ? " tag " : "", play ? g_tag : "", T, engineTick, Cmd::Delay(),
                 play ? (g_camRec ? " - the camera follows the recording" : " - the camera stays this instance's") : "");
}

void OnPhaseStart(uint32_t T, uint8_t* E) {
    Lock lock;
    if (g_mode == M_ARM_REC) StartSession(false, T, E);
    else if (g_mode == M_ARM_PLAY) StartSession(true, T, E);
    if (g_camReq) {
        g_camReq = false;
        if (!Cmd::SetCamera(g_camReqXY[0], g_camReqXY[1])) ++g_requestsFailed;
    }
    const uint32_t rel = T - g_tick0;
    if (g_mode == M_PLAY && g_camRec && !g_wander && g_track) {
        // the recorded player's camera at this tick (the session camera block is WP-11c's)
        while (g_trackNext + 1 < g_trackCount && g_track[g_trackNext + 1].tick <= rel) ++g_trackNext;
        if (g_trackNext < g_trackCount && g_track[g_trackNext].tick <= rel && std::memcmp(E + 0x4738, g_track[g_trackNext].cam, 8) != 0) {
            std::memcpy(E + 0x4738, g_track[g_trackNext].cam, 8);
            E[0x48D0] = 0;      // R26: a jump of the local camera - the world surface drawn anew
        }
    }
    if (g_mode == M_REC && g_cmds) {
        float v[3];
        std::memcpy(v, E + 0x4738, 8);
        std::memcpy(v + 2, E + 0x475C, 4);
        if (!g_lastCamValid || std::memcmp(v, g_lastCam, sizeof(v)) != 0) {
            std::memcpy(g_lastCam, v, sizeof(v));
            g_lastCamValid = true;
            std::fprintf(g_cmds, "V %u %08X %08X %08X  # camera %.3f,%.3f zoom %.4f\n", rel, FloatBits(v[0]), FloatBits(v[1]),
                         FloatBits(v[2]), v[0], v[1], v[2]);
        }
    }
}

void OnFrameClosed(const Item* items, int n, uint32_t frame) {
    Lock lock;
    if (g_mode != M_REC || !g_cmds) return;
    for (int k = 0; k < n; ++k) {
        const Item& it = items[k];
        const uint32_t f = frame - g_tick0, c = it.closedAt - g_tick0;
        if (it.ctl) {
            std::fprintf(g_cmds, "S %u %u %u %u %u  # session command 0x%02X\n", f, c, it.player, it.seq, it.ctl, it.ctl);
            continue;
        }
        uint8_t raw[kCmdEventSize];
        Encode(it.ev, raw);
        char hex[2 * kCmdEventSize + 1];
        Hex(raw, kCmdEventSize, hex);
        std::fprintf(g_cmds, "C %u %u %u %u %s  # c=%u code=%u p=%X a=%u ptr=%.1f,%.1f w=%.1f,%.1f\n", f, c, it.player, it.seq, hex, it.ev.cat,
                     it.ev.code, it.ev.param, it.ev.arg, it.ev.pointer[0], it.ev.pointer[1], it.ev.world[0], it.ev.world[1]);
    }
}

void WriteCompared(char kind, const char* line) {
    if (!g_exec) return;
    std::fprintf(g_exec, "%s\n", line);
    if (g_mode != M_PLAY) return;
    if (kind == 'X') {
        const bool same = g_cmpX < g_refXCount && std::strcmp(g_refX[g_cmpX], line) == 0;
        if (!same) { ++g_misX; if (g_firstMisX < 0) { g_firstMisX = g_cmpX; Logger::Warn("Coop: test - replay: execution line X %d differs | rec: %s | play: %s", g_cmpX, g_cmpX < g_refXCount ? g_refX[g_cmpX] : "(none)", line); } }
        ++g_cmpX;
    } else if (kind == 'R') {
        const bool same = g_cmpR < g_refRCount && std::strcmp(g_refR[g_cmpR], line) == 0;
        if (!same) { ++g_misR; if (g_firstMisR < 0) { g_firstMisR = g_cmpR; Logger::Warn("Coop: test - replay: result line R %d differs | rec: %s | play: %s", g_cmpR, g_cmpR < g_refRCount ? g_refR[g_cmpR] : "(none)", line); } }
        ++g_cmpR;
    }
}

void OnExecuted(const ExecInfo& x) {
    Lock lock;
    if ((g_mode != M_REC && g_mode != M_PLAY) || !g_exec) return;
    const uint32_t rel = x.tick - g_tick0;
    const CmdEvent& e = x.ev;
    char line[640];
    std::snprintf(line, sizeof(line), "X %u %u %u k=%u c=%u code=%u p=%X a=%u f=%X ptr=%.2f,%.2f cam=%.2f,%.2f z=%.4f vp=%.0fx%.0f w=%.2f,%.2f sel=%u/%08X h=%08X",
                  rel, x.player, x.seq, e.kind, e.cat, e.code, e.param, e.arg, e.flags, e.pointer[0], e.pointer[1], e.camera[0], e.camera[1],
                  e.zoom, e.viewport[0], e.viewport[1], e.world[0], e.world[1], e.nSel, e.selHash, EventHash(e));
    WriteCompared('X', line);
    int pos = std::snprintf(line, sizeof(line), "R %u %u done=%d", rel, x.seq, x.done ? 1 : 0);
    if (!x.done) pos += std::snprintf(line + pos, sizeof(line) - pos, " skip=%s", x.skip ? x.skip : "?");
    pos += std::snprintf(line + pos, sizeof(line) - pos, " s2w=%d sw=", x.s2w);
    for (int i = 0; i < x.nSwing && i < 8; ++i) pos += std::snprintf(line + pos, sizeof(line) - pos, "%s%u", i ? "," : "", x.swing[i]);
    if (x.nSwing == 0) pos += std::snprintf(line + pos, sizeof(line) - pos, "-");
    pos += std::snprintf(line + pos, sizeof(line) - pos, " ev=%d/%d/%08X rt=%d sel=", x.engineEvents, x.gameEvents, x.listenerHash, x.routed);
    for (int i = 0; i < x.nSel && i < 8; ++i) pos += std::snprintf(line + pos, sizeof(line) - pos, "%s%u", i ? "," : "", x.sel[i]);
    if (x.nSel == 0) pos += std::snprintf(line + pos, sizeof(line) - pos, "-");
    pos += std::snprintf(line + pos, sizeof(line) - pos, " mode=%u sw17=%u cam=%s", x.mode, x.sw17, x.camKept ? "kept" : "back");
    if (x.preview) std::snprintf(line + pos, sizeof(line) - pos, " pv=%u", x.preview - 1u);    // WP-31b: an armed action's click
    WriteCompared('R', line);
    ++g_written;
}

void OnTickDone(uint32_t T, uint8_t* E) {
    Lock lock;
    if (g_mode != M_REC && g_mode != M_PLAY) return;
    g_ticks = T - g_tick0 + 1;
    if (E && g_exec) {
        // WP-31b, the camera trace (A3.3): the LOCAL camera between the ticks (stage 600 put the local view back), a line
        // when it changed - a remote player's command must not move it, only this instance's own input or the session's targets
        float cam[2];
        std::memcpy(cam, E + 0x4738, 8);
        if (!g_camTraceValid || std::memcmp(cam, g_camTrace, 8) != 0) {
            std::fprintf(g_exec, "N %u K cam=%.2f,%.2f\n", T - g_tick0, cam[0], cam[1]);
            std::memcpy(g_camTrace, cam, 8);
            g_camTraceValid = true;
        }
    }
    if ((g_ticks % 25) == 0) {
        if (g_exec) std::fflush(g_exec);
        if (g_cmds) std::fflush(g_cmds);
    }
}

void OnLevelEnd() {
    Lock lock;
    if (g_mode == M_REC || g_mode == M_PLAY) EndSession("the level ended");
    else if (g_mode == M_ARM_REC || g_mode == M_ARM_PLAY) { /* stays armed for the next level */ }
}

void OnNote(uint32_t tick, const char* text) {
    Lock lock;
    if ((g_mode != M_REC && g_mode != M_PLAY) || !g_exec) return;
    std::fprintf(g_exec, "N %u %s\n", tick - g_tick0, text);
}

const Cmd::Observer kObserver = { &OnFrameClosed, &OnPhaseStart, &OnExecuted, &OnTickDone, &OnLevelEnd, &OnNote };

// ---- the loop pass (game thread, Live, between passes): the verbs' requests become input --------------------------
uint32_t NextRandom() {
    g_wanderSeed = g_wanderSeed * 1103515245u + 12345u;
    return (g_wanderSeed >> 8) & 0xFFFFFF;
}

bool AddRequest(const Request& r);

void OnPass(void*) {
    Request req[16];
    int n = 0;
    {
        Lock lock;
        n = g_reqCount;
        std::memcpy(req, g_req, sizeof(Request) * static_cast<size_t>(n));
        g_reqCount = 0;
    }
    uint8_t* E = Engine();
    for (int i = 0; i < n; ++i) {
        const Request& r = req[i];
        bool ok = false;
        if (r.at >= 0 && g_ticks < static_cast<uint32_t>(r.at)) {     // WP-32: not its session tick yet
            AddRequest(r);
            continue;
        }
        if (E && Cmd::LevelActive()) {
            if (r.kind == R_WCLICK) {
                // the pointer from ScreenToWorld reversed: (world - camera) * zoom (0x004DEE70), then held and released
                float cam[2], zoom;
                std::memcpy(cam, E + 0x4738, 8);
                std::memcpy(&zoom, E + 0x475C, 4);
                const float pos[2] = { (r.x - cam[0]) * zoom, (r.y - cam[1]) * zoom };
                const float world[2] = { r.x, r.y };
                ok = Cmd::InjectLive(1, 1, 0, 0, pos, world) &&
                     Cmd::InjectLive(1, 3, r.right ? 0x80u : 0x40u, 0, pos, world) &&
                     Cmd::InjectLive(1, 3, r.right ? 0x02u : 0x01u, 0, pos, world);
            } else if (r.kind == R_HERO) {
                // r.right = "add" (WP-31a): the add modifier held around the key (category 0 codes 13 / 16, +0x14 of the
                // player's translator) - the translator makes 14 a 16 (SelectPC with "add")
                if (r.right) ok = r.a != 0 && Cmd::InjectLive(0, 13, 0, 0, nullptr, nullptr) && Cmd::InjectLive(2, 14, 0, r.a, nullptr, nullptr) &&
                                  Cmd::InjectLive(0, 16, 0, 0, nullptr, nullptr);
                else ok = r.a != 0 && Cmd::InjectLive(2, 14, 0, r.a, nullptr, nullptr);
            } else if (r.kind == R_HCLICK) {
                // a click at hero r.a's position + (x, y) - as "co wclick" (WP-31a)
                float hp[2] = {}, cam[2], zoom;
                if (Cmd::HeroPosition(r.a, hp)) {
                    std::memcpy(cam, E + 0x4738, 8);
                    std::memcpy(&zoom, E + 0x475C, 4);
                    const float world[2] = { hp[0] + r.x, hp[1] + r.y };
                    const float pos[2] = { (world[0] - cam[0]) * zoom, (world[1] - cam[1]) * zoom };
                    ok = Cmd::InjectLive(1, 1, 0, 0, pos, world) && Cmd::InjectLive(1, 3, r.right ? 0x80u : 0x40u, 0, pos, world) &&
                         Cmd::InjectLive(1, 3, r.right ? 0x02u : 0x01u, 0, pos, world);
                }
            } else if (r.kind == R_ACT) {
                ok = Cmd::InjectLive(2, 21, r.a, 0, nullptr, nullptr);     // the action key of slot r.a (needs one hero selected)
            } else if (r.kind == R_HUDBTN) {
                ok = Cmd::TestHudButton(r.a, !r.right);                    // WP-32b: the panel button +0x5FC (right = no check)
            } else if (r.kind == R_HUDDROP) {
                ok = Cmd::TestHudDrop(r.a, static_cast<uint32_t>(r.x));    // WP-32b: the armed action dropped on hero r.a's portrait
            } else if (r.kind == R_CAMPBTN) {
                ok = Cmd::TestCampButton(r.a);                             // WP-61: a camp button through RHGame's HUD notifications
            } else if (r.kind == R_CAMPSEND) {
                ok = Cmd::TestCampSend(!r.right);                          // WP-61: the icon as the hook takes it (right = no check)
            } else if (r.kind == R_PARTY) {
                ok = Cmd::InjectLive(2, r.a, static_cast<uint32_t>(r.x), 0, nullptr, nullptr);   // WP-32b: a whole-party key
            } else if (r.kind == R_DRAG) {
                if (!g_drag.on) {
                    g_drag.on = true; g_drag.step = 0; g_drag.lastTick = Cmd::LevelTick() - 1;
                    g_drag.from[0] = r.x; g_drag.from[1] = r.y; g_drag.to[0] = r.x1; g_drag.to[1] = r.y1;
                    ok = true;
                }
            }
        }
        if (ok) ++g_requestsDone; else ++g_requestsFailed;
    }
    if (g_drag.on && E && Cmd::LevelActive() && Cmd::LevelTick() != g_drag.lastTick) {
        // one step per level tick: 0 press at `from`, 1..3 moves (held), 4 release at `to`
        g_drag.lastTick = Cmd::LevelTick();
        const float f = g_drag.step <= 0 ? 0.0f : (g_drag.step >= 4 ? 1.0f : static_cast<float>(g_drag.step) / 4.0f);
        const float world[2] = { g_drag.from[0] + (g_drag.to[0] - g_drag.from[0]) * f, g_drag.from[1] + (g_drag.to[1] - g_drag.from[1]) * f };
        float cam[2], zoom;
        std::memcpy(cam, E + 0x4738, 8);
        std::memcpy(&zoom, E + 0x475C, 4);
        const float pos[2] = { (world[0] - cam[0]) * zoom, (world[1] - cam[1]) * zoom };
        bool ok = Cmd::InjectLive(1, 1, 0, 0, pos, world);
        ok = ok && Cmd::InjectLive(1, 3, g_drag.step >= 4 ? 0x01u : 0x40u, 0, pos, world);
        if (!ok) ++g_requestsFailed;
        if (++g_drag.step > 4) g_drag.on = false;
    }
    if (g_wander && E && Cmd::LevelActive() && (++g_wanderPass % 3) == 0) {
        float cam[2], view[2], zoom;
        std::memcpy(cam, E + 0x4738, 8);
        std::memcpy(view, E + 0x4728, 8);
        std::memcpy(&zoom, E + 0x475C, 4);
        const float dx = static_cast<float>(static_cast<int>(NextRandom() % 49) - 24);
        const float dy = static_cast<float>(static_cast<int>(NextRandom() % 49) - 24);
        Cmd::SetCamera(cam[0] + dx, cam[1] + dy);
        const float pos[2] = { static_cast<float>(NextRandom() % static_cast<uint32_t>(view[0] > 1 ? view[0] : 1)),
                               static_cast<float>(NextRandom() % static_cast<uint32_t>(view[1] > 1 ? view[1] * 0.75f : 1)) };
        Cmd::InjectLive(1, 1, 0, 0, pos, nullptr);
    }
}

bool AddRequest(const Request& r) {
    Lock lock;
    if (g_reqCount >= 16) return false;
    g_req[g_reqCount++] = r;
    return true;
}

// WP-32: "... at S" in the arguments - the session tick the request waits for (-1: none)
int32_t AtTick(const char* args) {
    const char* p = std::strstr(args, " at ");
    if (!p) return -1;
    int s = -1;
    return (std::sscanf(p + 4, "%d", &s) == 1 && s >= 0) ? s : -1;
}

// the party, read from the harness's thread (guarded reads)
uint32_t ReadHero(int index) {
    uint32_t e = 0, b = 0, end = 0, h = 0;
    if (!ReadMem(kAddrEnginePtr, &e, 4) || !e || !ReadMem(e + 0x493C, &b, 4) || !ReadMem(e + 0x4940, &end, 4)) return 0;
    if (!b || end < b || index < 0 || static_cast<uint32_t>(index) >= (end - b) / 4) return 0;
    return ReadMem(b + 4 * static_cast<uint32_t>(index), &h, 4) ? h : 0;
}

// ---- the verbs (harness thread) ----------------------------------------------------------------------------------
bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "testhelp")) {
        std::snprintf(out, size, "ok co rec NAME | co play NAME [TAG] [cam=rec|local] | co stop | co session | co wclick X Y [R] | "
                                 "co cam X Y | co hero N [add] | co hclick N DX DY [R] | co act SLOT | co drag X0 Y0 X1 Y1 | "
                                 "co hdrag N DX0 DY0 DX1 DY1 | co wander on|off [SEED] | co tr | co tickblock replay|skip | co views | "
                                 "co acts | co preview on|off");
        return true;
    }
    if (!std::strcmp(verb, "rec") || !std::strcmp(verb, "play")) {
        char name[64] = {}, a2[64] = {}, a3[64] = {};
        std::sscanf(args, "%63s %63s %63s", name, a2, a3);
        const bool play = verb[0] == 'p';
        char tag[64] = {};
        bool camRec = true;
        for (const char* a : { a2, a3 }) {
            if (!a[0]) continue;
            if (!std::strcmp(a, "cam=rec")) camRec = true;
            else if (!std::strcmp(a, "cam=local")) camRec = false;
            else if (!tag[0]) std::snprintf(tag, sizeof(tag), "%s", a);
        }
        if (!tag[0]) std::snprintf(tag, sizeof(tag), "play");
        if (!ValidName(name) || (play && (!ValidName(tag) || !std::strcmp(tag, "rec")))) {
            std::snprintf(out, size, "err usage: co rec NAME | co play NAME [TAG] [cam=rec|local] (letters, digits, '-'; TAG not 'rec')");
            return true;
        }
        Lock lock;
        EndSession("a new session was armed");
        std::snprintf(g_name, sizeof(g_name), "%s", name);
        std::snprintf(g_tag, sizeof(g_tag), "%s", play ? tag : "rec");
        g_camRec = camRec;
        g_mode = play ? M_ARM_PLAY : M_ARM_REC;
        std::snprintf(out, size, "ok armed %s '%s'%s%s - starts at the next tick of a level (D=%d)", play ? "play" : "rec", name,
                      play ? " tag " : "", play ? tag : "", Cmd::Delay());
        return true;
    }
    if (!std::strcmp(verb, "stop")) {
        Lock lock;
        const uint32_t ticks = g_ticks, x = g_written;
        const int mis = g_misX, misR = g_misR, cmp = g_cmpX;
        const bool play = g_mode == M_PLAY;
        EndSession("co stop");
        if (play) std::snprintf(out, size, "ok stopped after %u ticks: %u commands executed, compared %d, misX=%d misR=%d", ticks, x, cmp, mis, misR);
        else std::snprintf(out, size, "ok stopped after %u ticks: %u commands executed", ticks, x);
        return true;
    }
    if (!std::strcmp(verb, "session")) {
        float cam[2] = {}, zoom = 0.0f;
        uint32_t e = 0;
        if (ReadMem(kAddrEnginePtr, &e, 4) && e) { ReadMem(e + 0x4738, cam, 8); ReadMem(e + 0x475C, &zoom, 4); }
        const char* modes[] = { "off", "armed-rec", "armed-play", "rec", "play" };
        char cmd[1100];
        Cmd::Describe(cmd, sizeof(cmd));
        const int m = g_mode;
        std::snprintf(out, size, "ok session=%s name=%s tag=%s tick=%u cam=%.3f,%.3f zoom=%.4f x=%u misX=%d/%d misR=%d play=%d/%d skipped=%u "
                                 "camRec=%d wander=%d req=%u/%u %s",
                      modes[m >= 0 && m <= 4 ? m : 0], g_name[0] ? g_name : "-", g_tag[0] ? g_tag : "-", g_ticks, cam[0], cam[1], zoom, g_written,
                      g_misX, g_cmpX, g_misR, g_playNext, g_playCount, g_playSkipped, g_camRec ? 1 : 0, g_wander ? 1 : 0, g_requestsDone,
                      g_requestsFailed, cmd);
        return true;
    }
    if (!std::strcmp(verb, "tr")) {
        Cmd::DescribeTranslators(out, size);
        return true;
    }
    if (!std::strcmp(verb, "tickblock")) {
        if (!std::strcmp(args, "replay")) Cmd::SetTickBlockReplay(true);
        else if (!std::strcmp(args, "skip")) Cmd::SetTickBlockReplay(false);
        else { std::snprintf(out, size, "err usage: co tickblock replay|skip"); return true; }
        std::snprintf(out, size, "ok the Tick block 0x004C7633 is %s for the players", Cmd::TickBlockReplay() ? "replayed" : "skipped");
        return true;
    }
    if (!std::strcmp(verb, "wclick")) {
        float x = 0, y = 0;
        char b[8] = {};
        const int n = std::sscanf(args, "%f %f %7s", &x, &y, b);
        if (n < 2 || !SaneFloat(x) || !SaneFloat(y)) { std::snprintf(out, size, "err usage: co wclick X Y [R]"); return true; }
        Request r{};
        r.kind = R_WCLICK; r.x = x; r.y = y; r.right = n > 2 && (b[0] == 'R' || b[0] == 'r');
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok %s click at the world point %.1f,%.1f at the end of this loop pass (executed D=%d ticks later)",
                      r.right ? "right" : "left", x, y, Cmd::Delay());
        return true;
    }
    if (!std::strcmp(verb, "cam")) {
        float x = 0, y = 0;
        if (std::sscanf(args, "%f %f", &x, &y) != 2 || !SaneFloat(x) || !SaneFloat(y)) { std::snprintf(out, size, "err usage: co cam X Y"); return true; }
        g_camReqXY[0] = x;
        g_camReqXY[1] = y;
        g_camReq = true;
        std::snprintf(out, size, "ok the camera to %.1f,%.1f (inside the map) at the next tick", x, y);
        return true;
    }
    if (!std::strcmp(verb, "hclick")) {
        int n = 0;
        float dx = 0, dy = 0;
        char b[8] = {};
        const int got = std::sscanf(args, "%d %f %f %7s", &n, &dx, &dy, b);
        if (got < 3 || n < 1 || n > 16 || !SaneFloat(dx) || !SaneFloat(dy)) { std::snprintf(out, size, "err usage: co hclick N DX DY [R]"); return true; }
        const uint32_t h = ReadHero(n - 1);
        if (!h) { std::snprintf(out, size, "err no hero %d in the party", n); return true; }
        Request r{};
        r.kind = R_HCLICK; r.a = h; r.x = dx; r.y = dy; r.right = got > 3 && (b[0] == 'R' || b[0] == 'r');
        r.at = AtTick(args);
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok %s click at hero %d id=%u + %.1f,%.1f at the end of %s %d", r.right ? "right" : "left", n, Cmd::ElementId(h), dx, dy,
                      r.at >= 0 ? "the loop pass of session tick" : "this loop pass", r.at);
        return true;
    }
    if (!std::strcmp(verb, "act")) {
        int slot = -1;
        if (std::sscanf(args, "%d", &slot) != 1 || slot < 0 || slot > 2) { std::snprintf(out, size, "err usage: co act SLOT (0..2)"); return true; }
        Request r{};
        r.kind = R_ACT; r.a = static_cast<uint32_t>(slot);
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok the action key of slot %d at the end of this loop pass", slot);
        return true;
    }
    if (!std::strcmp(verb, "paneldump")) {
        // NET2 (test): hero N's (1-based, the party's order) HUD panel [pc+0x4EC], 0xE40 bytes -> <test dir>\NAME.bin
        int n = 0;
        char name[32] = {};
        if (std::sscanf(args, "%d %24s", &n, name) != 2 || n < 1 || n > 8 || !ValidName(name)) {
            std::snprintf(out, size, "err usage: co paneldump N NAME");
            return true;
        }
        const uint32_t h = ReadHero(n - 1);
        uint32_t panel = 0;
        if (!h || !ReadMem(h + 0x4EC, &panel, 4) || !panel) { std::snprintf(out, size, "err no hero %d or no panel", n); return true; }
        static uint8_t buf[0xE40];
        if (!ReadMem(panel, buf, sizeof(buf))) { std::snprintf(out, size, "err the panel %08X unreadable", panel); return true; }
        char leaf[48];
        std::snprintf(leaf, sizeof(leaf), "%s.bin", name);
        FILE* f = OpenOut(leaf, "wb");
        if (!f) { std::snprintf(out, size, "err cannot write %s", leaf); return true; }
        std::fwrite(buf, 1, sizeof(buf), f);
        std::fclose(f);
        std::snprintf(out, size, "ok hero %d pc=%08X panel=%08X -> %s", n, h, panel, leaf);
        return true;
    }
    if (!std::strcmp(verb, "acts")) {
        // WP-31b: the party's actions - per hero: element id, the action ids of slots 0..2 ([[pc+0x5FC]+0x48+4s]), the HUD
        // panel's enabled buttons ([pc+0x4EC] +0x348 / +0x430 / +0x518, 0x005D9A20), the panel in RHGame's strip (+0xCA9),
        // the armed action [pc+0x500], the slot flags [pc+0x508..0x50D]; the cursor mode of each player's translator
        size_t pos = static_cast<size_t>(std::snprintf(out, size, "ok acts"));
        for (int i = 0; i < 8 && pos < size; ++i) {
            const uint32_t h = ReadHero(i);
            if (!h) break;
            uint32_t id = 0, panel = 0, tab = 0, act[3] = {}, armed = 0;
            uint8_t en[4] = {}, shown = 0, fl[6] = {};
            ReadMem(h + 0x0C, &id, 4);
            ReadMem(h + 0x4EC, &panel, 4);
            ReadMem(h + 0x5FC, &tab, 4);
            if (tab) ReadMem(tab + 0x48, act, 12);
            ReadMem(h + 0x500, &armed, 4);
            ReadMem(h + 0x508, fl, 6);
            if (panel) { ReadMem(panel + 0x348, &en[0], 1); ReadMem(panel + 0x430, &en[1], 1); ReadMem(panel + 0x518, &en[2], 1);
                         ReadMem(panel + 0xCA8, &en[3], 1); ReadMem(panel + 0xCA9, &shown, 1); }
            pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, " h%d=%u[a=%u,%u,%u en=%u%u%u/%u strip=%u arm=%u fl=%u%u%u%u%u%u]", i + 1, id, act[0], act[1],
                                                     act[2], en[0], en[1], en[2], en[3], shown, armed, fl[0], fl[1], fl[2], fl[3], fl[4], fl[5]));
        }
        for (int p = 0; p < Cmd::kMaxPlayers && pos < size; ++p) {
            uint16_t mode = 0;
            const uint8_t* o = Cmd::PlayerObject(p);
            if (o) ReadMem(reinterpret_cast<uintptr_t>(o) + 0xA2, &mode, 2);
            pos += static_cast<size_t>(std::snprintf(out + pos, size - pos, "%sp%d:%u", p ? "," : " mode=", p, mode));
        }
        if (pos < size) {
            uint16_t mode = 0;
            if (const uint8_t* o = Cmd::LiveObject()) ReadMem(reinterpret_cast<uintptr_t>(o) + 0xA2, &mode, 2);
            std::snprintf(out + pos, size - pos, ",live:%u preview=%s", mode, Cmd::ClickPreviewOn() ? "on" : "off");
        }
        return true;
    }
    if (!std::strcmp(verb, "preview")) {
        char a[8] = {};
        if (std::sscanf(args, "%7s", a) != 1 || (std::strcmp(a, "on") && std::strcmp(a, "off"))) { std::snprintf(out, size, "err usage: co preview on|off"); return true; }
        Cmd::SetClickPreview(a[1] == 'n');
        std::snprintf(out, size, "ok an armed action's click previewed in the command: %s", Cmd::ClickPreviewOn() ? "on" : "off");
        return true;
    }
    if (!std::strcmp(verb, "drag")) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (std::sscanf(args, "%f %f %f %f", &x0, &y0, &x1, &y1) != 4 || !SaneFloat(x0) || !SaneFloat(y0) || !SaneFloat(x1) || !SaneFloat(y1)) {
            std::snprintf(out, size, "err usage: co drag X0 Y0 X1 Y1 (world points)");
            return true;
        }
        if (g_drag.on) { std::snprintf(out, size, "err a drag runs"); return true; }
        Request r{};
        r.kind = R_DRAG; r.x = x0; r.y = y0; r.x1 = x1; r.y1 = y1;
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok a drag %.1f,%.1f -> %.1f,%.1f over the next 5 level ticks", x0, y0, x1, y1);
        return true;
    }
    if (!std::strcmp(verb, "hdrag")) {
        // a drag between two points given relative to hero N (the frame around his group, or a stroke through him)
        int n = 0;
        float dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
        if (std::sscanf(args, "%d %f %f %f %f", &n, &dx0, &dy0, &dx1, &dy1) != 5 || n < 1 || n > 16) {
            std::snprintf(out, size, "err usage: co hdrag N DX0 DY0 DX1 DY1");
            return true;
        }
        const uint32_t h = ReadHero(n - 1);
        float xy[2] = {};
        if (!h || !Cmd::HeroPosition(h, xy)) { std::snprintf(out, size, "err no hero %d in the party", n); return true; }
        if (g_drag.on) { std::snprintf(out, size, "err a drag runs"); return true; }
        Request r{};
        r.kind = R_DRAG; r.x = xy[0] + dx0; r.y = xy[1] + dy0; r.x1 = xy[0] + dx1; r.y1 = xy[1] + dy1;
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok a drag %.1f,%.1f -> %.1f,%.1f (hero %d) over the next 5 level ticks", r.x, r.y, r.x1, r.y1, n);
        return true;
    }
    // WP-32b: the HUD's commands - "co hudbtn N [nocheck] [at S]", "co huddrop N MODE [at S]", "co party CODE SLOT [at S]",
    // "co hudstate N T" (hero N's button state at level tick T), "co hud" (the counters)
    if (!std::strcmp(verb, "hud")) {
        Cmd::DescribeHud(out, size);
        return true;
    }
    // WP-61: the camp - "co campbtn 21E4|1C48|1D14|27D0 [at S]" (the button as the GUI sends it: the icon, the strip's arrows,
    // V), "co campsend [nocheck] [at S]" (the icon as the hook takes it), "co campstate T" (the team at level tick T), "co camp"
    if (!std::strcmp(verb, "camp")) {
        Cmd::DescribeCamp(out, size);
        return true;
    }
    if (!std::strcmp(verb, "campstate")) {
        int t = -1;
        if (std::sscanf(args, "%d", &t) != 1 || t < 0) { std::snprintf(out, size, "err usage: co campstate LEVELTICK"); return true; }
        if (!Cmd::TestCampState(t)) { std::snprintf(out, size, "err too many states waiting"); return true; }
        std::snprintf(out, size, "ok the camp's state at level tick %d (its command stage)", t);
        return true;
    }
    if (!std::strcmp(verb, "campbtn") || !std::strcmp(verb, "campsend")) {
        Request r{};
        r.at = AtTick(args);
        if (verb[4] == 'b') {
            unsigned off = 0;
            if (std::sscanf(args, "%x", &off) != 1 || (off != 0x21E4 && off != 0x1C48 && off != 0x1D14 && off != 0x27D0)) {
                std::snprintf(out, size, "err usage: co campbtn 21E4|1C48|1D14|27D0 [at S]");
                return true;
            }
            r.kind = R_CAMPBTN;
            r.a = off;
        } else {
            r.kind = R_CAMPSEND;
            r.right = std::strstr(args, "nocheck") != nullptr;
        }
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok %s %X%s at the end of %s %d", verb, r.a, r.right ? " nocheck" : "", r.at >= 0 ? "the loop pass of session tick" : "this loop pass", r.at);
        return true;
    }
    if (!std::strcmp(verb, "hudstate")) {
        int n = 0, t = -1;
        if (std::sscanf(args, "%d %d", &n, &t) != 2 || n < 1 || n > 16 || t < 0) { std::snprintf(out, size, "err usage: co hudstate N LEVELTICK"); return true; }
        if (!Cmd::TestHudState(n - 1, t)) { std::snprintf(out, size, "err too many states waiting"); return true; }
        std::snprintf(out, size, "ok hero %d into the button's state at level tick %d (its command stage)", n, t);
        return true;
    }
    if (!std::strcmp(verb, "hudbtn") || !std::strcmp(verb, "huddrop") || !std::strcmp(verb, "party")) {
        const bool btn = verb[3] == 'b', drop = verb[3] == 'd';
        int n = 0, m = 0;
        const int got = std::sscanf(args, "%d %d", &n, &m);
        Request r{};
        r.at = AtTick(args);
        if (btn || drop) {
            if (got < (drop ? 2 : 1) || n < 1 || n > 16) { std::snprintf(out, size, "err usage: co hudbtn N [nocheck] [at S] | co huddrop N MODE [at S]"); return true; }
            r.a = ReadHero(n - 1);
            if (!r.a) { std::snprintf(out, size, "err no hero %d in the party", n); return true; }
            r.kind = btn ? R_HUDBTN : R_HUDDROP;
            r.right = btn && std::strstr(args, "nocheck") != nullptr;
            r.x = static_cast<float>(m);
        } else {
            if (got != 2 || (n != 1 && n != 3 && n != 4 && n != 10) || m < 0 || m > 2) { std::snprintf(out, size, "err usage: co party CODE(1|3|4|10) SLOT(0..2) [at S]"); return true; }
            r.kind = R_PARTY;
            r.a = static_cast<uint32_t>(n);
            r.x = static_cast<float>(m);
        }
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok %s %d %d%s at the end of %s %d", verb, n, m, r.right ? " nocheck" : "", r.at >= 0 ? "the loop pass of session tick" : "this loop pass", r.at);
        return true;
    }
    if (!std::strcmp(verb, "hero")) {
        int n = 0;
        char addw[8] = {};
        const int got = std::sscanf(args, "%d %7s", &n, addw);
        if (got < 1 || n < 1 || n > 16) { std::snprintf(out, size, "err usage: co hero N [add] (1..)"); return true; }
        const uint32_t h = ReadHero(n - 1);
        if (!h) { std::snprintf(out, size, "err no hero %d in the party", n); return true; }
        float xy[2] = {};
        const bool pos = Cmd::HeroPosition(h, xy);
        Request r{};
        r.kind = R_HERO; r.a = h; r.right = got > 1 && !std::strcmp(addw, "add");
        r.at = AtTick(args);
        if (!AddRequest(r)) { std::snprintf(out, size, "err too many requests waiting"); return true; }
        std::snprintf(out, size, "ok hero %d id=%u pos=%s%.2f,%.2f (selected D=%d ticks after %s %d)", n, Cmd::ElementId(h), pos ? "" : "?",
                      xy[0], xy[1], Cmd::Delay(), r.at >= 0 ? "the loop pass of session tick" : "this loop pass", r.at);
        return true;
    }
    if (!std::strcmp(verb, "wander")) {
        char a[16] = {};
        unsigned seed = 0;
        const int n = std::sscanf(args, "%15s %u", a, &seed);
        if (n < 1 || (std::strcmp(a, "on") && std::strcmp(a, "off"))) { std::snprintf(out, size, "err usage: co wander on|off [SEED]"); return true; }
        if (n > 1) g_wanderSeed = seed ? seed : 1;
        g_wander = a[1] == 'n';
        std::snprintf(out, size, "ok wander %s (seed %u)", g_wander ? "on" : "off", g_wanderSeed);
        return true;
    }
    return false;
}
} // namespace

bool Install() {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::TestDir());     // WP-LAN-2: test outputs (tools\ only in test mode)
    Cmd::SetObserver(&kObserver);
    Tick::AddPass(500, "test: co wclick / co hero / co wander", &OnPass);
    return AddCommands("coop_test", &Verbs);
}

} // namespace Coop::Test
#endif
