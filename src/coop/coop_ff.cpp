#include "coop_ff.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_session.h"
#include "coop_lan.h"
#include "coop_proto_cmd.h"
#include "coop_tick.h"
#include "../lang.h"
#include "../logger.h"
#include "../pattern.h"
#include "../test_harness.h"

#include <windows.h>
#include <cstdio>
#include <cstring>

// See coop_ff.h. The session's value and its changes; the harm filter (the game's hooks) below.
namespace Coop::Ff {
namespace {
bool     g_installed = false;
bool     g_session = true;          // the session's value (the game's rule outside an epoch)
uint32_t g_lastTick = 0;
int      g_lastPlayer = -1;
struct Stats { uint32_t epochs, requests, calls, checked, blocked, sweepSkipped, netSkipped; };
Stats    g_n{};

// ---- the harm filter (docs\coop\FRIENDLY_FIRE_RE.md section 5) -------------------------------------------------------
// A: every harm with an attacker reaches its victim as a damage message, executed by 0x00472070 (thiscall(victim, msg,
//    kindOverride), ret 8): a hero's message to another hero is cancelled the way the game cancels one to an inactive victim
//    (0x0047311D: msg->vtbl[3](msg, 0, 1)) - no harm, no knock-out, no reaction; the attacker's swing / shot stays.
// B: the melee victim filter 0x00483070 (thiscall(attacker, candidate) -> al, ret 4; its 8 callers collect the victims of
//    sweeps, cones and area strikes): another hero is never a candidate.
// C: the net's capture loop (0x004B0E50) catches every actor under it - and nets it before any message (the counter
//    [victim+0x23C], 0x0047CA50): at 0x004B0FB3 (the ability-0x11 test of a candidate) a stub skips a hero under a hero's net.
constexpr uintptr_t kAddrDamage = 0x00472070;
constexpr uint8_t   kPrologDamage[] = { 0x6A, 0xFF, 0x68, 0xC5, 0x66, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
constexpr uintptr_t kAddrSweepPick = 0x00483070;
constexpr uint8_t   kPrologSweepPick[] = { 0x83, 0xEC, 0x18, 0x56, 0x8B, 0x74, 0x24, 0x20, 0x57, 0x8B, 0xF9, 0x8B, 0x46, 0x04, 0x83, 0xE0 };
constexpr uintptr_t kAddrNetTest = 0x004B0FB3;     // push 0x11; mov ecx, esi; call 0x0049D4F0; test al, al; jne 0x004B1081
constexpr uint8_t   kNetTestBytes[] = { 0x6A, 0x11, 0x8B, 0xCE, 0xE8, 0x34, 0xC5, 0xFE, 0xFF, 0x84, 0xC0, 0x0F, 0x85, 0xBD, 0x00, 0x00, 0x00 };
constexpr uint32_t  kVtDamage = 0x00679D30;        // RHSequenceElementDamage: kinds 0x26..0x2C (0x2C: a net - its thrower)
constexpr uint32_t  kVtKillOnGround = 0x00679D04;  // kind 0x4A
constexpr int       MSG_Kind = 0x10, MSG_Attacker = 0x64, NET_Thrower = 0x12C, MSG_SlotCancel = 3, EL_Type = 0x04;

using PFN_Damage = void(__fastcall*)(uint8_t* victim, void* edx, uint8_t* msg, int kindOverride);
using PFN_SweepPick = uint32_t(__fastcall*)(uint8_t* attacker, void* edx, uint8_t* cand);
using PFN_MsgCancel = void(__fastcall*)(uint8_t* msg, void* edx, int a, int b);
PFN_Damage    o_Damage = nullptr;
PFN_SweepPick o_SweepPick = nullptr;
bool          g_netPatched = false;

// harm between heroes is filtered now: the session's value OFF in an epoch (the same at every tick on every machine)
bool Filtering() { return !g_session && g_installed && Session::InEpoch(); }

// the game's own PC test (the element's type, low nibble 0xC); SEH: a pointer of the game's message
bool IsHero(const uint8_t* el) {
    if (!el) return false;
    __try {
        return (*reinterpret_cast<const uint32_t*>(el + EL_Type) & 0xF) == 0xC;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// the log keeps the first five of each kind of a kept hit, then every 50th (a player's log shows the filter at work)
bool Worth(uint32_t n) { return n <= 5 || n % 50 == 0; }

// the attacker of a damage message (nullptr: another element, or none)
uint8_t* Attacker(uint8_t* msg, int kindOverride, int& kindOut) {
    __try {
        const int kind = kindOverride ? kindOverride : *reinterpret_cast<const int*>(msg + MSG_Kind);
        kindOut = kind;
        const uint32_t vt = *reinterpret_cast<const uint32_t*>(msg);
        if (vt == kVtDamage && kind >= 0x26 && kind <= 0x2C) {
            uint8_t* atk = *reinterpret_cast<uint8_t**>(msg + MSG_Attacker);
            if (kind == 0x2C && atk) atk = *reinterpret_cast<uint8_t**>(atk + NET_Thrower);
            return atk;
        }
        if (vt == kVtKillOnGround && kind == 0x4A) return *reinterpret_cast<uint8_t**>(msg + MSG_Attacker);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

void __fastcall Hook_Damage(uint8_t* victim, void* edx, uint8_t* msg, int kindOverride) {
    static const bool countAll = TestHarness::Enabled();   // test mode: every damage message counted, not only while filtering
    ++g_n.calls;
    const bool filtering = Filtering();
    if ((filtering || countAll) && victim && msg) {
        int kind = 0;
        uint8_t* atk = Attacker(msg, kindOverride, kind);
        if (atk) {
            ++g_n.checked;
            if (filtering && atk != victim && IsHero(victim) && IsHero(atk)) {
                ++g_n.blocked;
                if (Worth(g_n.blocked))
                    Logger::Info("Coop: ff - friendly fire off: a hero's harm to another hero cancelled (message kind 0x%X; %u in this run).", kind, g_n.blocked);
                (*reinterpret_cast<PFN_MsgCancel* const*>(msg))[MSG_SlotCancel](msg, nullptr, 0, 1);
                return;
            }
        }
    }
    o_Damage(victim, edx, msg, kindOverride);
}

uint32_t __fastcall Hook_SweepPick(uint8_t* attacker, void* edx, uint8_t* cand) {
    if (Filtering() && attacker != cand && IsHero(attacker) && IsHero(cand)) {
        ++g_n.sweepSkipped;
        if (Worth(g_n.sweepSkipped)) Logger::Info("Coop: ff - friendly fire off: a hero's stroke passes another hero by (%u in this run).", g_n.sweepSkipped);
        return 0;
    }
    return o_SweepPick(attacker, edx, cand);
}
} // namespace

// patch C's question (the stub below, cdecl): skip this candidate - a hero under another hero's net
bool NetSkip(uint8_t* net, uint8_t* cand) {
    if (!Filtering() || !net || !IsHero(cand)) return false;
    uint8_t* thrower = nullptr;
    __try {
        thrower = *reinterpret_cast<uint8_t**>(net + NET_Thrower);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (thrower == cand || !IsHero(thrower)) return false;
    ++g_n.netSkipped;
    if (Worth(g_n.netSkipped)) Logger::Info("Coop: ff - friendly fire off: a hero's net leaves another hero free (%u in this run).", g_n.netSkipped);
    return true;
}
} // namespace Coop::Ff

extern "C" uint32_t __cdecl SherwoodFixFfNetSkip(uint8_t* net, uint8_t* cand) { return Coop::Ff::NetSkip(net, cand) ? 1u : 0u; }

// at 0x004B0FB3 (jmp here; ebx = the net, esi = the candidate, eax / ecx / edx free): the game's own ability-0x11 test first
// (such a hero aborts the capture: 0x004B1081), then the skip (0x004B0FE5, the loop's "next candidate") or the capture
// (0x004B0FC4) - the stack as at 0x004B0FB3 (0x0049D4F0 takes its argument: ret 4)
extern "C" __declspec(naked) void SherwoodFixFfNetStub() {
    __asm {
        push 0x11
        mov ecx, esi
        mov eax, 0x0049D4F0
        call eax
        test al, al
        jz no_abort
        push 0x004B1081
        ret
    no_abort:
        pushad
        push esi
        push ebx
        call SherwoodFixFfNetSkip
        add esp, 8
        test al, al
        popad
        jz capture
        push 0x004B0FE5
        ret
    capture:
        push 0x004B0FC4
        ret
    }
}

namespace Coop::Ff {
namespace {
// "co ff on|off" (the harness's thread): the request goes out from the game's thread (the pulse), as the F10 page sends it
volatile LONG g_testReq = 0;            // 1 = off, 2 = on
volatile LONG g_testQueued = 0, g_testRefused = 0;

void Pulse() {
    const LONG req = InterlockedExchange(&g_testReq, 0);
    if (req == 0) return;
    const bool on = req == 2;
    if (Cmd::QueueRequest(CmdProto::kReqFriendlyFire, on ? 1u : 0u)) InterlockedIncrement(&g_testQueued);
    else InterlockedIncrement(&g_testRefused);
    Logger::Info("Coop: ff - TEST: the request \"%s\" %s.", on ? "on" : "off", g_testRefused ? "refused at least once (no epoch, or one waits)" : "queued");
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (std::strcmp(verb, "ff") != 0) return false;
    if (args && (!std::strcmp(args, "on") || !std::strcmp(args, "off"))) {
        InterlockedExchange(&g_testReq, !std::strcmp(args, "on") ? 2 : 1);
        std::snprintf(out, size, "ok ff request \"%s\" handed to the game's thread (queued %ld, refused %ld so far)", args, g_testQueued, g_testRefused);
        return true;
    }
    Describe(out, size);
    return true;
}
} // namespace

bool SessionOn() { return g_session; }
bool Active() { return g_installed && !g_session && Session::InEpoch(); }

void Execute(bool on, uint32_t tick, int player) {
    ++g_n.requests;
    const bool changed = g_session != on;
    g_session = on;
    g_lastTick = tick;
    g_lastPlayer = player;
    // the host keeps the session's value for the next epochs (a SYNC); its INI changes only from its own F10 page
    if (Cmd::LocalPlayer() == 0) EditConfig().friendlyFire = on;
    Logger::Info("Coop: ff - the friendly fire %s by player %d at level tick %u%s.", on ? "ON" : "OFF", player, tick,
                 changed ? "" : " (it was so already)");
    Lan::Notice(on ? Lang::T("OGIEN PRZYJACIELSKI WLACZONY - BOHATEROWIE MOGA SIE RANIC", "FRIENDLY FIRE ON - HEROES CAN HARM EACH OTHER")
                   : Lang::T("OGIEN PRZYJACIELSKI WYLACZONY - BOHATEROWIE SIE NIE RANIA", "FRIENDLY FIRE OFF - HEROES DO NOT HARM EACH OTHER"),
                4000);
}

void EpochStart(bool on) {
    ++g_n.epochs;
    if (g_session != on) Logger::Info("Coop: ff - the epoch's friendly fire: %s.", on ? "ON" : "OFF");
    g_session = on;
}

bool HostValue() { return Config().friendlyFire; }

void Describe(char* out, size_t size) {
    std::snprintf(out, size, "ok ff session=%s active=%d host's ini=%d epochs=%u requests=%u last=p%d@%u hooks=damage:%d sweep:%d net:%d "
                  "calls=%u messages=%u blocked=%u sweepSkipped=%u netSkipped=%u", g_session ? "on" : "off", Active() ? 1 : 0, Config().friendlyFire ? 1 : 0,
                  g_n.epochs, g_n.requests, g_lastPlayer, g_lastTick, o_Damage ? 1 : 0, o_SweepPick ? 1 : 0, g_netPatched ? 1 : 0,
                  g_n.calls, g_n.checked, g_n.blocked, g_n.sweepSkipped, g_n.netSkipped);
}

bool Install() {
    if (g_installed) return true;
    g_session = Config().friendlyFire;
    // the harm filter: A and B by MinHook (the prologues checked), C by a jump over the 17 bytes checked first
    if (!HookGame(kAddrDamage, kPrologDamage, sizeof(kPrologDamage), reinterpret_cast<void*>(&Hook_Damage),
                  reinterpret_cast<void**>(&o_Damage), "the damage message's dispatcher (friendly fire)", "coop_ff")) o_Damage = nullptr;
    if (!HookGame(kAddrSweepPick, kPrologSweepPick, sizeof(kPrologSweepPick), reinterpret_cast<void*>(&Hook_SweepPick),
                  reinterpret_cast<void**>(&o_SweepPick), "the melee victim filter (friendly fire)", "coop_ff")) o_SweepPick = nullptr;
    if (std::memcmp(reinterpret_cast<const void*>(kAddrNetTest), kNetTestBytes, sizeof(kNetTestBytes)) == 0) {
        uint8_t jump[sizeof(kNetTestBytes)];
        std::memset(jump, 0x90, sizeof(jump));
        jump[0] = 0xE9;
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&SherwoodFixFfNetStub) - (kAddrNetTest + 5));
        std::memcpy(jump + 1, &rel, 4);
        g_netPatched = Memory::PatchBytes(kAddrNetTest, jump, sizeof(jump));
    }
    if (!g_netPatched) Logger::Warn("Coop: ff - the net's capture test @ 0x%08X NOT patched (other bytes there) - a hero's net still catches heroes.",
                                    static_cast<unsigned>(kAddrNetTest));
    g_installed = true;
    AddCommands("coop_ff", &Verbs);
    if (!Tick::AddPulse(Tick::kPulseModal + 10, "ff: the test's requests (co ff on|off)", &Pulse))
        Logger::Warn("Coop: ff - the pulse for \"co ff on|off\" NOT registered (the F10 page works without it).");
    Logger::Info("Coop: ff - installed: the friendly fire switch ([Coop] FriendlyFire=%d, the host's at a session's start; F10, co ff); the harm "
                 "filter: damage messages %s, melee victims %s, nets %s.", Config().friendlyFire ? 1 : 0, o_Damage ? "hooked" : "NOT hooked",
                 o_SweepPick ? "hooked" : "NOT hooked", g_netPatched ? "patched" : "NOT patched");
    if (!o_Damage) Logger::Error("Coop: ff - without the damage hook FRIENDLY FIRE OFF does not work: heroes still harm each other.");
    return true;
}

} // namespace Coop::Ff
#endif
