// coop_attack.cpp - the hostile client of criterion A2.5 (work package WP-21c; docs\COOP_PLAN.md §3.7 item 5, §7 M2;
// notes docs\coop\WP-21c.md). x86, static runtime, loopback only.
//
// Against a running host instance of the laboratory (tools\coop_lab.ps1 -Pair ... -Attack): for every case a NEW
// connection to 127.0.0.1:PORT with the session password, then one malformed or hostile message - a command the
// allow-list does not know, a parameter out of its range, the id of an element that does not exist, a code that never
// travels, a message out of the session's order, a HELLO that differs from the host - and the verdict: the host must
// drop the connection with the expected reason (BYE Kicked, detail 0x40 + coop_valid reason / 0x80 + the lockstep
// core's error) or refuse the HELLO with the expected REJECT reason. Meanwhile the host and its real client play on (the
// laboratory compares their hashes).
//
// To be welcomed the program presents the host's own identity: the HELLO the DLL writes in test mode
// (coopmirror\<host>\tools\out\harness\coop_hello_<host>.bin). It joins as a third player (the host runs with
// SHERWOODFIX_COOP_MAXPLAYERS=3), so it is no member of the running epoch: its frames carry the epoch (--epoch) and a
// frame number taken from the real client's frames the host's transport relays to it.
//
//   coop_attack.exe --port P --password PW --hello FILE --epoch E [--hero ID] [--only a,b] [--out FILE]
//   coop_attack.exe --exeid FILE [FILE ...]          Game.exe's identity (coop_valid.h ExeIdentity) of each file
//   coop_attack.exe --exetest FILE                   the identity of FILE, of FILE with the LARGE_ADDRESS_AWARE bit
//                                                    flipped (must be equal) and with one code byte changed (must differ)
#include <windows.h>

#include "coop_net.h"
#include "coop_valid.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace Coop;
namespace VP = Coop::ValidProto;
namespace CP = Coop::CmdProto;
namespace LP = Coop::LockProto;

static FILE* g_out = nullptr;
static void Out(const char* fmt, ...) {
    char text[1024];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(text, sizeof(text), fmt, a);
    va_end(a);
    std::fputs(text, stdout);
    std::fflush(stdout);
    if (g_out) { std::fputs(text, g_out); std::fflush(g_out); }
}

static bool ReadAll(const char* path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? static_cast<size_t>(n) : 0);
    const bool ok = n > 0 && std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

// ---- Game.exe's identity ------------------------------------------------------------------------------------------------
static void PrintId(const char* name, const VP::ExeId& id) {
    Out("%-40s ok=%d size=%u stamp=%08X characteristics=%04X (LAA %s) code+data CRC=%08X sections=%u bytes=%u\n", name, id.ok ? 1 : 0, id.size,
        id.stamp, id.characteristics, (id.characteristics & 0x20) ? "on" : "off", id.codeCrc, id.sections, id.codeBytes);
}

static int ExeTest(const char* path) {
    std::vector<uint8_t> f;
    if (!ReadAll(path, f)) { Out("cannot read %s\n", path); return 2; }
    VP::ExeId a{}, b{}, c{};
    VP::ExeIdentity(f.data(), f.size(), a);
    PrintId("original", a);
    // LARGE_ADDRESS_AWARE: FileHeader.Characteristics = e_lfanew + 4 + 18 (file offset 0x116 in the GOG Game.exe)
    std::vector<uint8_t> laa = f;
    const uint32_t nt = VP::Rd32(laa.data() + 0x3C);
    laa[nt + 22] ^= 0x20;
    VP::ExeIdentity(laa.data(), laa.size(), b);
    Out("  (byte 0x%X: %02X -> %02X)\n", nt + 22, f[nt + 22], laa[nt + 22]);
    PrintId("LARGE_ADDRESS_AWARE flipped", b);
    // one byte of the code: the first section's raw data, 0x9C5D6 bytes in (the GOG file: VA 0x0049D5D6, a nop between
    // two routines) - any byte of .text would do for the CRC
    std::vector<uint8_t> code = f;
    const uint16_t optSize = VP::Rd16(code.data() + nt + 20);
    const uint8_t* s0 = code.data() + nt + 24 + optSize;
    const uint32_t raw = VP::Rd32(s0 + 20), rawSize = VP::Rd32(s0 + 16);
    const uint32_t at = raw + (rawSize > 0x9C5D6 ? 0x9C5D6u : rawSize / 2);
    code[at] ^= 0x5C;
    VP::ExeIdentity(code.data(), code.size(), c);
    Out("  (byte 0x%X: %02X -> %02X)\n", at, f[at], code[at]);
    PrintId("one code byte changed", c);
    const bool laaOk = a.ok && b.ok && a.codeCrc == b.codeCrc;
    const bool codeOk = a.ok && c.ok && a.codeCrc != c.codeCrc;
    Out("EXETEST laa-only: %s (equal identity - the handshake accepts it)\n", laaOk ? "PASS" : "FAIL");
    Out("EXETEST code-byte: %s (another identity - the handshake refuses it)\n", codeOk ? "PASS" : "FAIL");
    return laaOk && codeOk ? 0 : 1;
}

// ---- the attack ---------------------------------------------------------------------------------------------------------
static const NetTypeRule kRules[] = {
    { LP::T_INPUT, static_cast<uint8_t>(kNetFromClient | kNetFromHost | kNetWindowed | kNetStamp | kNetRelay),
      static_cast<uint16_t>(LP::kInputMinLen), static_cast<uint16_t>(LP::kInputMaxLen), static_cast<uint8_t>(LP::kInputStampOffset) },
    { VP::T_HELLO,      kNetFromClient, static_cast<uint16_t>(VP::kHelloV1Len), static_cast<uint16_t>(VP::kHelloLen), 0 },
    { VP::T_WELCOME,    kNetFromHost,   static_cast<uint16_t>(VP::kWelcomeV1Len), static_cast<uint16_t>(VP::kWelcomeLen), 0 },
    { VP::T_REJECT,     kNetFromHost,   3, 202, 0 },
    // WP-INT-1: the lengths of protocol 3 / 4 (coop_session kRules) and SYNC_BEGIN - the host's SYNC of a joining player
    { VP::T_SYNC_READY, kNetFromClient, static_cast<uint16_t>(VP::kSyncReadyLen), static_cast<uint16_t>(VP::kSyncReadyLen), 0 },
    { VP::T_SYNC_GO,    kNetFromHost,   static_cast<uint16_t>(VP::kSyncGoLen),    static_cast<uint16_t>(VP::kSyncGoLen),    0 },
    { VP::T_SYNC_ABORT, kNetFromHost,   static_cast<uint16_t>(VP::kSyncAbortLen), static_cast<uint16_t>(VP::kSyncAbortLen), 0 },
    { VP::T_PARK,       kNetFromHost,   static_cast<uint16_t>(VP::kParkLen),      static_cast<uint16_t>(VP::kParkLen),      0 },
    { VP::T_SYNC_BEGIN, kNetFromHost,   static_cast<uint16_t>(VP::kSyncBeginLen), static_cast<uint16_t>(VP::kSyncBeginLen), 0 },
    // WP-43/44 (protocol 7, WP-41): the host's STATUS right after WELCOME - without the rule this side's transport ended the link
    { VP::T_STATUS,     static_cast<uint8_t>(kNetFromClient | kNetFromHost), static_cast<uint16_t>(VP::kStatusLen), static_cast<uint16_t>(VP::kStatusLen), 0 },
};

enum CaseKind { CK_EVENT, CK_EVBYTES, CK_CTL, CK_ORDER_INPUT, CK_ORDER_READY, CK_ORDER_HELLO2, CK_RAW, CK_HELLO };
struct Case {
    const char* name;
    CaseKind    kind;
    CP::CmdEvent ev;
    uint8_t     ctlKind, ctlLen;
    size_t      evLen;            // CK_EVBYTES: the event's length on the wire
    int         helloField;       // CK_HELLO: what is changed (see BuildHello)
    uint8_t     expect;           // the BYE detail (Kicked) / the REJECT reason / 0 for a transport protocol error
    const char* what;
};

static CP::CmdEvent BaseEvent() {
    CP::CmdEvent e{};
    e.kind = CP::K_TRANSLATOR;
    e.cat = 0;
    e.code = 13;
    e.flags = CP::F_HAS_WORLD;
    e.pointer[0] = 640.0f; e.pointer[1] = 360.0f;
    e.camera[0] = 100.0f; e.camera[1] = 100.0f;
    e.zoom = 1.0f;
    e.viewport[0] = 1280.0f; e.viewport[1] = 720.0f;
    e.world[0] = 740.0f; e.world[1] = 460.0f;
    return e;
}
static CP::CmdEvent Ev(uint8_t cat, uint16_t code, uint32_t param = 0, uint32_t arg = 0) {
    CP::CmdEvent e = BaseEvent();
    e.cat = cat;
    e.code = code;
    e.param = param;
    e.arg = arg;
    if (cat == 2 && arg) e.flags |= CP::F_ARG_ELEMENT;
    return e;
}

static std::vector<Case> MakeCases(uint32_t hero) {
    const uint8_t K = VP::kDropDetail;
    std::vector<Case> c;
    auto ev = [&](const char* n, CP::CmdEvent e, uint8_t reason, const char* what) { c.push_back({ n, CK_EVENT, e, 0, 0, 0, 0, uint8_t(K + reason), what }); };
    ev("console36",   Ev(0, 36), VP::V_FORBIDDEN, "category 0 code 36: the developer console");
    ev("console37",   Ev(0, 37), VP::V_FORBIDDEN, "category 0 code 37: the console's line");
    ev("save11",      Ev(0, 11), VP::V_FORBIDDEN, "category 0 code 11: the quick save");
    ev("load12",      Ev(0, 12), VP::V_FORBIDDEN, "category 0 code 12: the quick load");
    ev("mission41",   Ev(0, 41), VP::V_FORBIDDEN, "category 0 code 41: the mission's start");
    ev("map44",       Ev(0, 44), VP::V_FORBIDDEN, "category 0 code 44: the campaign map");
    ev("tick21",      Ev(0, 21), VP::V_FORBIDDEN, "category 0 code 21: the 400 ms tick");
    ev("end42",       Ev(0, 42), VP::V_HOST_ONLY, "category 0 code 42 from a client: the end of the mission");
    ev("internal28",  Ev(0, 28), VP::V_INTERNAL, "category 0 code 28: only from a load");
    ev("internal46",  Ev(0, 46), VP::V_INTERNAL, "category 0 code 46: the translator's Reset");
    ev("local5",      Ev(0, 5), VP::V_LOCAL, "category 0 code 5: the zoom (a LOCAL code)");
    ev("unknown99",   Ev(0, 99), VP::V_UNKNOWN, "category 0 code 99: on no list");
    ev("internal2_23", Ev(2, 23), VP::V_INTERNAL, "category 2 code 23: only from the logic");
    ev("unknown2_77", Ev(2, 77), VP::V_UNKNOWN, "category 2 code 77: on no list");
    ev("subtype9",    Ev(1, 9), VP::V_UNKNOWN, "category 1 subtype 9");
    ev("category3",   Ev(3, 1), VP::V_CATEGORY, "category 3");
    // WP-32b: HUD_HERO_STATE is a real kind now (protocol 8) - a base event's flags are wrong for it, so CheckHud refuses
    { CP::CmdEvent e = BaseEvent(); e.kind = CP::K_HUD_HERO_STATE; ev("kindHud", e, VP::V_FLAGS, "kind HUD_HERO_STATE with a base event's fields (CheckHud, WP-32b)"); }
    { CP::CmdEvent e = BaseEvent(); e.kind = 9; ev("kind9", e, VP::V_KIND, "kind 9"); }
    ev("slot7",       Ev(2, 1, 7), VP::V_PARAM, "category 2 code 1: action slot 7 (0..2)");
    ev("hud65535",    Ev(2, 9, 0xFFFF), VP::V_PARAM, "category 2 code 9: HUD panel 65535 (0..2; 0x005D8F20 calls through it)");
    ev("skill3",      Ev(2, 21, 3), VP::V_PARAM, "category 2 code 21: slot 3 (0..2)");
    ev("bin2",        Ev(2, 37, 2), VP::V_PARAM, "category 2 code 37: 2 (0 / 1)");
    // WP-43/44: 0x24 is valid since protocol 6 (WP-LAN-2: kButtonFlags 0x1FF, the middle button) - the case is a flag above it
    { CP::CmdEvent e = Ev(1, 3, 0x224); ev("buttons224", e, VP::V_PARAM, "category 1 subtype 3: button flags 0x224 (outside 0x1FF)"); }
    ev("wheel3",      Ev(1, 2, 3), VP::V_PARAM, "category 1 subtype 2: 3 (0..2)");
    ev("keyParam",    Ev(0, 13, 5), VP::V_PARAM, "category 0 code 13 with parameter 5 (0)");
    ev("noSuchHero",  Ev(2, 14, 0, 0xDEADBEEFu), VP::V_ARG, "category 2 code 14: element 0xDEADBEEF (no such hero)");
    ev("heroMissing", Ev(2, 14, 0, 0), VP::V_ARG, "category 2 code 14 without its hero");
    if (hero) {
        ev("argForZero", Ev(2, 4, 0, hero), VP::V_ARG, "category 2 code 4 with a hero (argument 0 only)");
        ev("badAction", Ev(2, 35, 0x7777, hero), VP::V_ACTION, "category 2 code 35: action 0x7777 the hero does not have");
    }
    ev("actionNoHero", Ev(2, 22, 5, 0), VP::V_PARAM, "category 2 code 22: action 5 without a hero");
    { CP::CmdEvent e = BaseEvent(); e.pointer[0] = std::numeric_limits<float>::quiet_NaN(); ev("nan", e, VP::V_FLOAT, "a NaN pointer"); }
    { CP::CmdEvent e = BaseEvent(); e.zoom = 1000.0f; ev("zoom1000", e, VP::V_FLOAT, "zoom 1000"); }
    { CP::CmdEvent e = BaseEvent(); e.zoom = 50.0f; ev("zoom50", e, VP::V_FLOAT, "zoom 50 (0.05..16)"); }
    { CP::CmdEvent e = BaseEvent(); e.world[0] = -50000.0f; ev("worldFar", e, VP::V_FLOAT, "the world point at x = -50000"); }
    { CP::CmdEvent e = BaseEvent(); e.pointer[0] = 99999.0f; ev("pointerFar", e, VP::V_FLOAT, "the pointer at x = 99999"); }
    { CP::CmdEvent e = BaseEvent(); e.viewport[0] = 0.0f; ev("viewport0", e, VP::V_FLOAT, "viewport 0 wide"); }
    { CP::CmdEvent e = BaseEvent(); e.flags |= CP::F_HAS_TARGET; ev("target", e, VP::V_FLAGS, "F_HAS_TARGET (plan B)"); }
    { CP::CmdEvent e = Ev(2, 14, 0, 1); e.flags = CP::F_HAS_WORLD | CP::F_ARG_ITEM; ev("argItem", e, VP::V_FLAGS, "an argument of the kind 'item'"); }
    { CP::CmdEvent e = BaseEvent(); e.flags = 0; ev("noWorld", e, VP::V_FLAGS, "no world point"); }
    c.push_back({ "size53", CK_EVBYTES, BaseEvent(), 0, 0, 53, 0, uint8_t(K + VP::V_SIZE), "an event of 53 bytes" });
    c.push_back({ "ctlClient", CK_CTL, BaseEvent(), LP::C_SAVE_POINT, 0, 0, 0, uint8_t(K + VP::V_CTL), "a SAVE_POINT record from a client" });
    c.push_back({ "ctlCheat", CK_CTL, BaseEvent(), LP::C_TEST_CHEAT, 0, 0, 0, uint8_t(K + VP::V_CTL), "a TEST_CHEAT record" });
    c.push_back({ "validNonMember", CK_EVENT, BaseEvent(), 0, 0, 0, 0, uint8_t(VP::kCoreDetail + 3),
                  "a VALID command from a player outside the epoch (the core: NotMember)" });
    c.push_back({ "inputBeforeHello", CK_ORDER_INPUT, BaseEvent(), 0, 0, 0, 0, uint8_t(K + VP::V_ORDER), "INPUT before HELLO / WELCOME" });
    c.push_back({ "readyBeforeHello", CK_ORDER_READY, BaseEvent(), 0, 0, 0, 0, uint8_t(K + VP::V_ORDER), "SYNC_READY before HELLO / WELCOME" });
    c.push_back({ "secondHello", CK_ORDER_HELLO2, BaseEvent(), 0, 0, 0, 0, uint8_t(K + VP::V_ORDER), "a second HELLO after WELCOME" });
    c.push_back({ "helloV1", CK_HELLO, BaseEvent(), 0, 0, 0, 1, VP::RJ_VERSION, "a HELLO of protocol 1 (112 bytes)" });
    c.push_back({ "helloExe", CK_HELLO, BaseEvent(), 0, 0, 0, 2, VP::RJ_EXE, "a HELLO with another Game.exe code CRC" });
    c.push_back({ "helloLang", CK_HELLO, BaseEvent(), 0, 0, 0, 3, VP::RJ_LANG, "a HELLO with language 1031" });
    c.push_back({ "helloData", CK_HELLO, BaseEvent(), 0, 0, 0, 4, VP::RJ_DATA, "a HELLO with another DATA\\Levels digest" });
    c.push_back({ "helloRenderer", CK_HELLO, BaseEvent(), 0, 0, 0, 5, VP::RJ_SETTINGS, "a HELLO with Renderer=0" });
    // WP-INT-1 (protocol 4): the HUD band is canonical in the simulation - another local band is welcome
    c.push_back({ "helloBand", CK_HELLO, BaseEvent(), 0, 0, 0, 6, 0, "a HELLO with the HUD band 160 (FullHeightView, UIScale 2): WELCOME" });
    c.push_back({ "helloBuild", CK_HELLO, BaseEvent(), 0, 0, 0, 7, VP::RJ_BUILD, "a HELLO with another winmm.dll" });
    c.push_back({ "helloLaa", CK_HELLO, BaseEvent(), 0, 0, 0, 8, 0, "a HELLO whose Game.exe differs only in LARGE_ADDRESS_AWARE: WELCOME" });
    // last: a protocol error of the transport is no final end for a client - its place waits 120 s for the return (WP-02),
    // so the next join would find the session full
    c.push_back({ "raw", CK_RAW, BaseEvent(), 0, 0, 0, 0, 0, "16 bytes without framing (the transport's protocol error)" });
    return c;
}

// the template with one field changed; the identity digest follows the change (as a real client of that kind sends it)
static std::vector<uint8_t> BuildHello(const std::vector<uint8_t>& tpl, int field) {
    std::vector<uint8_t> h = tpl;
    std::memset(h.data() + VP::H_NAME, 0, 32);
    std::memcpy(h.data() + VP::H_NAME, "attacker", 8);
    switch (field) {
        case 1: h.resize(VP::kHelloV1Len); LP::Put16(h.data(), 1); return h;
        case 2: LP::Put32(h.data() + VP::H_EXE_CODE, LP::Get32(h.data() + VP::H_EXE_CODE) ^ 0x00010000u); break;
        case 3: LP::Put16(h.data() + VP::H_LANG, 1031); break;
        case 4: h[VP::H_GROUPS] ^= 0x01; h[VP::H_MANIFEST] ^= 0x01; break;
        case 5: h[VP::H_RENDERER] = 0; break;
        case 6: LP::Put16(h.data() + VP::H_BAND, 160); h[VP::H_UIFACTOR] = 2; h[VP::H_UISCALE] = 2; break;
        case 7: LP::Put32(h.data() + VP::H_BUILD_CRC, LP::Get32(h.data() + VP::H_BUILD_CRC) ^ 1u); break;
        case 8: LP::Put16(h.data() + VP::H_EXE_CHAR, LP::Get16(h.data() + VP::H_EXE_CHAR) ^ 0x20u); break;   // not in the identity
        default: break;
    }
    LP::Put64(h.data() + VP::H_DIGEST, VP::IdentityDigest(h.data()));
    return h;
}

struct Opt {
    uint16_t port = 28100;
    std::string password, hello, only;
    uint16_t epoch = 0;
    uint32_t hero = 0;
};

static uint64_t NowMs() { return GetTickCount64(); }

// polls until pred says stop or the time runs out; returns the event that stopped it (kind None = time out)
template <class F> static NetEvent PollUntil(Net& n, uint32_t ms, F pred) {
    const uint64_t end = NowMs() + ms;
    NetEvent ev;
    while (NowMs() < end) {
        if (n.Poll(ev)) {
            if (pred(ev)) return ev;
            continue;
        }
        Sleep(2);
    }
    return NetEvent{};
}

static bool InList(const std::string& list, const char* name) {
    if (list.empty()) return true;
    const std::string s = "," + list + ",";
    return s.find(std::string(",") + name + ",") != std::string::npos;
}

static int Attack(const Opt& o) {
    std::vector<uint8_t> tpl;
    if (!ReadAll(o.hello.c_str(), tpl) || tpl.size() != VP::kHelloLen) {
        Out("cannot read the HELLO template %s (%u bytes; want %u)\n", o.hello.c_str(), static_cast<unsigned>(tpl.size()), static_cast<unsigned>(VP::kHelloLen));
        return 2;
    }
    Out("coop_attack: 127.0.0.1:%u, epoch %u, hero %u, HELLO template %s (digest %016llX)\n", o.port, o.epoch, o.hero, o.hello.c_str(),
        static_cast<unsigned long long>(LP::Get64(tpl.data() + VP::H_DIGEST)));
    Net net;
    if (net.SetTypeRules(kRules, sizeof(kRules) / sizeof(kRules[0])) != NetResult::Ok) { Out("SetTypeRules failed\n"); return 2; }
    {   // WP-INT-1: the SYNC's file (WP-22) may come after WELCOME - accepted by the transport, never loaded here
        NetFileRule fr;
        fr.kind = VP::kFileSave;
        fr.flags = kNetFileFromHost;
        fr.minSize = VP::kFileSaveMin;
        fr.maxSize = VP::kFileSaveMax;
        if (net.SetFileRules(&fr, 1) != NetResult::Ok) { Out("SetFileRules failed\n"); return 2; }
    }
    const std::vector<Case> cases = MakeCases(o.hero);
    int pass = 0, fail = 0, run = 0;
    uint16_t epochNow = o.epoch;      // WP-INT-1: the host's running epoch (each join's SYNC begins a new one: from PARK)
    for (const Case& cs : cases) {
        if (!InList(o.only, cs.name)) continue;
        ++run;
        NetConfig cfg;
        cfg.password = o.password.c_str();
        cfg.port = o.port;
        cfg.loopbackOnly = true;
        cfg.address = "127.0.0.1";
        cfg.autoReconnect = false;
        net.SetFrameWindow(epochNow, 0, 0xFFFF);         // the relayed frames of the running epoch pass this side's transport
                                                          // (WP-INT-1: the epoch of the last PARK - every join makes a new one)
        const uint64_t t0 = NowMs();
        if (net.Join(cfg) != NetResult::Ok) { Out("CASE %-16s FAIL: Join refused\n", cs.name); ++fail; continue; }
        uint8_t me = 0;
        NetEvent j = PollUntil(net, 8000, [](const NetEvent& e) { return e.kind == NetEventKind::Joined || e.kind == NetEventKind::JoinFailed || e.kind == NetEventKind::Left; });
        if (j.kind != NetEventKind::Joined) {
            Out("CASE %-16s FAIL: not joined (%s %s)\n", cs.name, j.kind == NetEventKind::None ? "time out" : "refused", Net::ReasonText(NetReason(uint8_t(j.a))));
            ++fail; net.Shutdown(100); Sleep(300); continue;
        }
        me = j.slot;
        std::string note;
        bool welcomed = false, rejected = false;
        uint8_t rejectReason = 0;
        char rejectText[220] = "";
        auto sendHello = [&](int field) {
            const std::vector<uint8_t> h = BuildHello(tpl, field);
            net.Send(0, VP::T_HELLO, h.data(), h.size());
        };
        auto waitWelcome = [&]() {
            NetEvent w = PollUntil(net, 8000, [](const NetEvent& e) {
                return (e.kind == NetEventKind::Message && (e.type == VP::T_WELCOME || e.type == VP::T_REJECT)) || e.kind == NetEventKind::Left ||
                       e.kind == NetEventKind::LinkLost; });
            if (w.kind == NetEventKind::Message && w.type == VP::T_WELCOME) welcomed = true;
            if (w.kind == NetEventKind::Message && w.type == VP::T_REJECT && w.data.size() >= 3) {
                rejected = true;
                rejectReason = w.data[0];
                const size_t n = w.data.size() - 2 < sizeof(rejectText) - 1 ? w.data.size() - 2 : sizeof(rejectText) - 1;
                std::memcpy(rejectText, w.data.data() + 2, n);
                rejectText[n] = 0;
            }
            return w;
        };
        // a frame number from the real client's relayed frames (the host's transport accepts the window around it)
        uint32_t frame = 0;
        bool haveFrame = false;
        auto waitFrame = [&]() {
            NetEvent f = PollUntil(net, 6000, [&](const NetEvent& e) {
                return (e.kind == NetEventKind::Message && e.type == LP::T_INPUT && e.data.size() >= LP::kInputHeader && e.data[6] != me) ||
                       e.kind == NetEventKind::Left || e.kind == NetEventKind::LinkLost; });
            if (f.kind == NetEventKind::Message) { frame = LP::Get32(f.data.data() + 2); haveFrame = true; }
        };
        // WP-INT-1: since WP-22 a player welcomed during an epoch gets the host's SYNC (SYNC_BEGIN + the file): refused here
        // (SYNC_READY with RS_FILE, twice: the host retries once) - the host then begins the new epoch without this player
        // (PARK with its number); the relayed frames of that epoch give the frame number
        bool parked = false;
        auto refuseSync = [&]() {
            int refused = 0;
            NetEvent x = PollUntil(net, 15000, [&](const NetEvent& e) {
                if (e.kind == NetEventKind::Message && e.type == VP::T_SYNC_BEGIN && e.data.size() >= VP::kSyncBeginLen) {
                    uint8_t r[VP::kSyncReadyLen] = {};
                    std::memcpy(r, e.data.data(), 4);                       // the SYNC's id
                    r[42] = VP::RS_FILE;                                    // status: the file was not taken
                    net.Send(0, VP::T_SYNC_READY, r, sizeof(r));
                    ++refused;
                    return false;
                }
                return (e.kind == NetEventKind::Message && e.type == VP::T_PARK && e.data.size() >= VP::kParkLen) ||
                       e.kind == NetEventKind::Left || e.kind == NetEventKind::LinkLost; });
            if (x.kind == NetEventKind::Message && x.type == VP::T_PARK) {
                parked = true;
                epochNow = static_cast<uint16_t>(LP::Get16(x.data.data()));
                net.SetFrameWindow(epochNow, 0, 0xFFFF);
            }
            note = "the join's SYNC refused " + std::to_string(refused) + "x, epoch " + std::to_string(epochNow) + "; ";
        };
        auto sendInput = [&](const Case& k) {
            std::vector<uint8_t> p(LP::kInputHeader);
            LP::InputHeader h;
            h.epoch = epochNow;
            h.frame = frame + 1;
            h.player = me;
            h.closedAt = frame + 1 >= 3 ? frame + 1 - 3 : 0;
            if (k.kind == CK_CTL) {
                h.nCtl = 1;
                p.push_back(k.ctlKind);
                p.push_back(k.ctlLen);
                for (int i = 0; i < k.ctlLen; ++i) p.push_back(0);
            }
            h.nEvents = 1;
            uint8_t ev[CP::kCmdEventSize];
            CP::Encode(k.ev, ev);
            const size_t len = k.kind == CK_EVBYTES ? k.evLen : CP::kCmdEventSize;
            p.push_back(static_cast<uint8_t>(len));
            for (size_t i = 0; i < len; ++i) p.push_back(i < sizeof(ev) ? ev[i] : 0);
            LP::PutInputHeader(p.data(), h);
            // the same rules on this side: what the host must find
            int bad = -1;
            char why[120] = "";
            const uint8_t r = VP::CheckInput(p.data(), p.size(), me, &bad, nullptr, why, sizeof(why));
            note += std::string("static check here: ") + VP::ReasonText(r) + (r ? std::string(" (") + why + ")" : std::string());
            net.Send(0, LP::T_INPUT, p.data(), p.size());
        };
        switch (cs.kind) {
            case CK_EVENT: case CK_EVBYTES: case CK_CTL:
                sendHello(0);
                waitWelcome();
                if (!welcomed) { note = "not welcomed"; break; }
                refuseSync();
                waitFrame();
                if (!haveFrame) { note = "no relayed frame"; break; }
                sendInput(cs);
                break;
            case CK_ORDER_INPUT:
                waitFrame();
                if (!haveFrame) { note = "no relayed frame"; break; }
                sendInput(cs);
                break;
            case CK_ORDER_READY: {
                uint8_t r[72] = {};
                net.Send(0, VP::T_SYNC_READY, r, sizeof(r));
                break;
            }
            case CK_ORDER_HELLO2:
                sendHello(0);
                waitWelcome();
                if (!welcomed) { note = "not welcomed"; break; }
                sendHello(0);
                break;
            case CK_RAW: {
                static const uint8_t junk[16] = { 0xFF, 0x7F, 0x01, 0xEE, 0x13, 0x37, 0, 0, 0xDE, 0xAD, 0xBE, 0xEF, 0x42, 0x42, 0x42, 0x42 };
                sendHello(0);
                waitWelcome();
                net.DebugSendRaw(0, junk, sizeof(junk));
                break;
            }
            case CK_HELLO:
                sendHello(cs.helloField);
                waitWelcome();
                break;
        }
        // the end of the connection
        NetEvent e = PollUntil(net, 8000, [&](const NetEvent& x) {
            if (x.kind == NetEventKind::Message && x.type == VP::T_REJECT && x.data.size() >= 3 && !rejected) {
                rejected = true;
                rejectReason = x.data[0];
            }
            return x.kind == NetEventKind::Left || x.kind == NetEventKind::LinkLost; });
        const uint64_t ms = NowMs() - t0;
        bool ok = false;
        char got[160];
        if (e.kind == NetEventKind::None) std::snprintf(got, sizeof(got), "%s", (cs.kind == CK_HELLO && cs.expect == 0 && welcomed) ? "welcomed, link kept" : "the link was NOT dropped");
        else std::snprintf(got, sizeof(got), "%s %s detail 0x%02X", e.kind == NetEventKind::Left ? "Left" : "LinkLost", Net::ReasonText(NetReason(uint8_t(e.a))), e.b);
        if (cs.kind == CK_HELLO && cs.expect == 0) ok = welcomed && !rejected;
        else if (cs.kind == CK_HELLO) ok = rejected && rejectReason == cs.expect && e.kind != NetEventKind::None;
        else if (cs.kind == CK_RAW) ok = e.kind != NetEventKind::None && NetReason(uint8_t(e.a)) == NetReason::Protocol;
        else ok = e.kind != NetEventKind::None && NetReason(uint8_t(e.a)) == NetReason::Kicked && e.b == cs.expect;
        if (ok) ++pass; else ++fail;
        Out("CASE %-16s %s - %s: %s; expected %s 0x%02X; %u ms%s%s%s%s\n", cs.name, ok ? "PASS" : "FAIL", cs.what, got,
            cs.kind == CK_HELLO ? (cs.expect ? "REJECT" : "WELCOME") : (cs.kind == CK_RAW ? "transport Protocol" : "Kicked"), cs.expect,
            static_cast<unsigned>(ms), note.empty() ? "" : "; ", note.c_str(), rejected ? "; REJECT: " : "", rejected ? rejectText : "");
        net.Shutdown(100);
        // WP-INT-1: a WELCOME during an epoch made the host begin a new one (the join's SYNC) - known from PARK, else +1
        if (welcomed && !parked) ++epochNow;
        Sleep(250);       // the host frees the place and opens its listener again
    }
    Out("ATTACK %s - %d of %d cases as expected\n", fail == 0 && run > 0 ? "PASS" : "FAIL", pass, run);
    return fail == 0 && run > 0 ? 0 : 1;
}

int main(int argc, char** argv) {
    Opt o;
    std::string out;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--exeid") {
            for (++i; i < argc; ++i) {
                std::vector<uint8_t> f;
                VP::ExeId id{};
                if (ReadAll(argv[i], f)) VP::ExeIdentity(f.data(), f.size(), id);
                PrintId(argv[i], id);
            }
            return 0;
        }
        if (a == "--exetest") return ExeTest(next());
        if (a == "--port") o.port = static_cast<uint16_t>(std::atoi(next()));
        else if (a == "--password") o.password = next();
        else if (a == "--hello") o.hello = next();
        else if (a == "--epoch") o.epoch = static_cast<uint16_t>(std::atoi(next()));
        else if (a == "--hero") o.hero = static_cast<uint32_t>(std::strtoul(next(), nullptr, 0));
        else if (a == "--only") o.only = next();
        else if (a == "--out") out = next();
        else { std::printf("unknown argument %s\n", a.c_str()); return 2; }
    }
    if (!out.empty()) g_out = std::fopen(out.c_str(), "w");
    const int r = Attack(o);
    if (g_out) std::fclose(g_out);
    return r;
}
