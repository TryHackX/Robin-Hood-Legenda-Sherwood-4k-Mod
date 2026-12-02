#include "coop_tick.h"

#if SHERWOODFIX_COOP
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

// See coop_tick.h. WP-00: the pipeline, the pulse and the loop passes, with no module stage yet - with co-op on and
// no stage registered a tick attempt is exactly the game's tick (in the Tick context). Test mode adds one stage of
// its own at the gate (co stall MS: the tick held, the loop draws on) and a pacer test (co catchup N).
namespace Coop::Tick {
namespace {
    constexpr uintptr_t kAddrEngineTick = 0x004C6EF0;   // RHEngine::Tick
    constexpr uintptr_t kAddrPump       = 0x005E1380;   // PumpMessages
    constexpr uintptr_t kAddrGame       = 0x006C0B3C;   // RHGame* (written only by its constructor, 0x0050BAF2)
    constexpr int kGameState = 0x3550;                  // [pGame+0x3550]: RHGame::Run's state (the tick's result goes here)

    // read from Game.exe with tools\fninfo.py (2026-11-29): 004C6EF0 ret 0 (thiscall, no stack arguments),
    // 005E1380 ret 0 (cdecl, no arguments; esi comes from [0x006C11D0], ecx is not read)
    const uint8_t kTickProlog[] = { 0x6A, 0xFF, 0x68, 0x10, 0xC4, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
    const uint8_t kPumpProlog[] = { 0x83, 0xEC, 0x1C, 0x56, 0x8B, 0x35, 0xD0, 0x11, 0x6C, 0x00, 0x8B, 0x86, 0x00, 0x01, 0x00, 0x00 };

    using PFN_EngineTick = int(__fastcall*)(uint8_t* engine, void* edx);
    using PFN_Pump       = void(__cdecl*)();
    PFN_EngineTick o_EngineTick = nullptr;
    PFN_Pump       o_Pump = nullptr;
    bool g_installed = false;

    // the tables: filled on the game's thread by the modules' Install() (DllMain), read on it afterwards
    struct Stage { int priority; const char* name; BeforeFn before; AfterFn after; };
    struct Pulse { int priority; const char* name; PulseFn fn; };
    struct Pass  { int priority; const char* name; PassFn fn; };
    constexpr int kMaxStages = 48, kMaxPulses = 16, kMaxPasses = 16;   // stages: 24 -> 32 in WP-13 (WP-INT; 26 used), 48 in WP-41 (32 were full)
    Stage g_stages[kMaxStages];
    Pulse g_pulses[kMaxPulses];
    Pass  g_passes[kMaxPasses];
    int   g_stageCount = 0, g_pulseCount = 0, g_passCount = 0;

    // counters: the game's thread writes, "co stat" reads them from the harness's thread
    std::atomic<uint32_t> g_attempts{ 0 }, g_ran{ 0 }, g_held{ 0 }, g_pulseCalls{ 0 }, g_passCalls{ 0 };
    // the pulse by the caller of PumpMessages (return addresses of the five calls, tools\rh.py callers 5E1380): how
    // often each loop pumps - a pulse function must be cheap where a loop spins
    struct PumpCaller { uintptr_t ret; const char* name; };
    const PumpCaller kPumpCallers[] = {
        { 0x004012F6, "401130" }, { 0x0051013A, "run" }, { 0x00523526, "5233F6" }, { 0x0053C58B, "dialog" }, { 0x005E2AED, "5E28E0" },
    };
    std::atomic<uint32_t> g_pulseBy[std::size(kPumpCallers) + 1];     // the last one: another caller
    // the tick of the pass in progress and of the pass that ended last (latched by OnLoopPass)
    enum PassTick : int { kNoTick = 0, kTicked = 1, kHeld = 2 };
    int  g_passTick = kNoTick;
    bool g_passCatchUp = false;
    std::atomic<int>  g_lastPassTick{ kNoTick };
    std::atomic<bool> g_lastCatchUp{ false };
    bool g_inPulse = false;
    bool g_lateSkipNoted = false, g_noGameNoted = false;

    // test mode: "co stall MS" holds the tick until this GetTickCount64() value; "co catchup N" makes the pacer run
    // the next N passes with a tick without waiting
    std::atomic<uint64_t> g_stallUntil{ 0 };
    std::atomic<uint32_t> g_stallHeld{ 0 };
    std::atomic<int>      g_catchUpPasses{ 0 };

    template <class T> bool Insert(T* table, int& count, int max, const T& item, const char* what) {
        if (count >= max) {
            Logger::Error("Coop: no room for %s '%s' (%d of %d) - not registered.", what, item.name, count, max);
            return false;
        }
        int at = count;
        while (at > 0 && table[at - 1].priority > item.priority) {     // same priority: in the order of registration
            table[at] = table[at - 1];
            --at;
        }
        table[at] = item;
        ++count;
        Logger::Info("Coop: %s '%s' at priority %d.", what, item.name, item.priority);
        return true;
    }

    int __fastcall Hook_EngineTick(uint8_t* engine, void* edx) {
        Info info{};
        info.engine = engine;
        info.game = *reinterpret_cast<uint8_t* const volatile*>(kAddrGame);
        info.attempt = g_attempts.fetch_add(1, std::memory_order_relaxed) + 1;
        info.ran = g_ran.load(std::memory_order_relaxed);
        std::optional<ContextScope> tickContext;
        for (int i = 0; i < g_stageCount; ++i) {
            const Stage& s = g_stages[i];
            if (!s.before) continue;
            if (s.priority >= kTickEnter && !tickContext) tickContext.emplace(Ctx::Tick);
            if (s.before(info)) continue;
            if (s.priority > kGateLast) {
                if (!g_lateSkipNoted) {
                    g_lateSkipNoted = true;
                    Logger::Error("Coop: stage '%s' (priority %d) tried to hold the tick after the gate - not allowed, the tick runs.",
                                  s.name, s.priority);
                }
                continue;
            }
            if (!info.game) {
                if (!g_noGameNoted) {
                    g_noGameNoted = true;
                    Logger::Error("Coop: stage '%s' held the tick, but there is no RHGame - the tick runs.", s.name);
                }
                continue;
            }
            // held: RHGame::Run writes the result to [pGame+0x3550] - its own value keeps the game's state as it is;
            // the engine's tick counter stands, so the frame drawn now counts as a frame without a tick (timing.cpp)
            g_held.fetch_add(1, std::memory_order_relaxed);
            g_passTick = kHeld;
            g_passCatchUp = false;
            return *reinterpret_cast<const int*>(info.game + kGameState);
        }
        if (!tickContext) tickContext.emplace(Ctx::Tick);
        info.result = o_EngineTick(engine, edx);
        g_ran.fetch_add(1, std::memory_order_relaxed);
        for (int i = 0; i < g_stageCount; ++i) {
            if (g_stages[i].after) g_stages[i].after(info);
        }
        g_passTick = kTicked;
        g_passCatchUp = info.catchUp;
        return info.result;
    }

    void __cdecl Hook_Pump() {
        g_pulseCalls.fetch_add(1, std::memory_order_relaxed);
        const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
        size_t by = 0;
        while (by < std::size(kPumpCallers) && kPumpCallers[by].ret != ret) ++by;
        g_pulseBy[by].fetch_add(1, std::memory_order_relaxed);
        if (!g_inPulse && g_pulseCount > 0) {   // a pulse function that pumps messages itself does not come back in
            g_inPulse = true;
            for (int i = 0; i < g_pulseCount; ++i) g_pulses[i].fn();
            g_inPulse = false;
        }
        o_Pump();
    }

    // test mode: co stall MS
    bool StallBefore(Info&) {
        const uint64_t until = g_stallUntil.load(std::memory_order_relaxed);
        if (until == 0) return true;
        if (GetTickCount64() < until) {
            g_stallHeld.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        g_stallUntil.store(0, std::memory_order_relaxed);
        Logger::Info("Coop: test stall over - %u tick attempts were held.", g_stallHeld.load());
        return true;
    }

    const char* PaceName(Pace p) {
        return p == Pace::RetrySoon ? "RetrySoon" : (p == Pace::CatchUp ? "CatchUp" : "Normal");
    }
}

bool AddStage(int priority, const char* name, BeforeFn before, AfterFn after) {
    if (!before && !after) return false;
    return Insert(g_stages, g_stageCount, kMaxStages, Stage{ priority, name ? name : "?", before, after }, "tick stage");
}

bool AddPulse(int priority, const char* name, PulseFn fn) {
    if (!fn) return false;
    return Insert(g_pulses, g_pulseCount, kMaxPulses, Pulse{ priority, name ? name : "?", fn }, "pulse");
}

void RunNested(void (*fn)(void*), void* arg) {
    const bool was = g_inPulse;
    g_inPulse = false;
    fn(arg);
    g_inPulse = was;
}

bool AddPass(int priority, const char* name, PassFn fn) {
    if (!fn) return false;
    return Insert(g_passes, g_passCount, kMaxPasses, Pass{ priority, name ? name : "?", fn }, "loop pass");
}

bool Install() {
    if (g_installed) return true;
    const bool tick = HookGame(kAddrEngineTick, kTickProlog, sizeof(kTickProlog), reinterpret_cast<void*>(&Hook_EngineTick),
                               reinterpret_cast<void**>(&o_EngineTick), "RHEngine::Tick", "coop_tick");
    const bool pump = HookGame(kAddrPump, kPumpProlog, sizeof(kPumpProlog), reinterpret_cast<void*>(&Hook_Pump),
                               reinterpret_cast<void**>(&o_Pump), "PumpMessages", "coop_tick");
    if (!tick || !pump) {
        // both or none: without the tick hook nothing of co-op can run, without the pulse no network or session
        if (tick) UnhookGame(kAddrEngineTick, "RHEngine::Tick");
        if (pump) UnhookGame(kAddrPump, "PumpMessages");
        return false;
    }
    g_installed = true;
    if (TestHarness::Enabled()) AddStage(kGate, "test: co stall", &StallBefore, nullptr);
    return true;
}

void OnLoopPass(void* pGame) {
    if (!g_installed) return;
    g_passCalls.fetch_add(1, std::memory_order_relaxed);
    bool catchUp = g_passCatchUp;
    if (g_passTick == kTicked && g_catchUpPasses.load(std::memory_order_relaxed) > 0) {
        g_catchUpPasses.fetch_sub(1, std::memory_order_relaxed);
        catchUp = true;
    }
    g_lastPassTick.store(g_passTick, std::memory_order_relaxed);
    g_lastCatchUp.store(catchUp && g_passTick == kTicked, std::memory_order_relaxed);
    g_passTick = kNoTick;
    g_passCatchUp = false;
    for (int i = 0; i < g_passCount; ++i) g_passes[i].fn(pGame);
}

Pace Hint() {
    if (!g_installed) return Pace::Normal;
    if (g_lastPassTick.load(std::memory_order_relaxed) == kHeld) return Pace::RetrySoon;
    return g_lastCatchUp.load(std::memory_order_relaxed) ? Pace::CatchUp : Pace::Normal;
}

bool SkippedLastPass() {
    return g_installed && g_lastPassTick.load(std::memory_order_relaxed) == kHeld;
}

void Describe(char* out, size_t size) {
    const uint64_t until = g_stallUntil.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    char by[160];
    int pos = 0;
    for (size_t i = 0; i <= std::size(kPumpCallers) && pos < static_cast<int>(sizeof(by)) - 24; ++i) {
        pos += std::snprintf(by + pos, sizeof(by) - pos, "%s%s:%u", i ? "," : "", i < std::size(kPumpCallers) ? kPumpCallers[i].name : "other",
                             g_pulseBy[i].load(std::memory_order_relaxed));
    }
    std::snprintf(out, size, "pipeline=%s attempts=%u ran=%u held=%u pulses=%u passes=%u stages=%d pulseFns=%d passFns=%d hint=%s "
                  "stallLeft=%llu catchupLeft=%d pulseBy=%s",
                  g_installed ? "on" : "off", g_attempts.load(), g_ran.load(), g_held.load(), g_pulseCalls.load(), g_passCalls.load(),
                  g_stageCount, g_pulseCount, g_passCount, PaceName(Hint()),
                  static_cast<unsigned long long>(until > now ? until - now : 0), g_catchUpPasses.load(), by);
}

bool Command(const char* verb, const char* args, char* out, size_t size) {
    const bool stall = !std::strcmp(verb, "stall"), catchUp = !std::strcmp(verb, "catchup");
    if (!stall && !catchUp) return false;
    if (!g_installed) {
        std::snprintf(out, size, "err the tick pipeline is not installed (co-op off)");
        return true;
    }
    char* end = nullptr;
    const long v = std::strtol(args, &end, 10);
    if (end == args || v < 0 || v > 600000) {
        std::snprintf(out, size, stall ? "err usage: co stall MS (0..600000; 0 = end it)" : "err usage: co catchup PASSES (0..600000)");
        return true;
    }
    if (stall) {
        g_stallHeld.store(0, std::memory_order_relaxed);
        g_stallUntil.store(v ? GetTickCount64() + static_cast<uint64_t>(v) : 0, std::memory_order_relaxed);
        Logger::Info("Coop: test stall - the engine's tick held for %ld ms (co stall).", v);
        std::snprintf(out, size, "ok tick held for %ld ms from the next attempt (attempts=%u ran=%u held=%u)", v, g_attempts.load(),
                      g_ran.load(), g_held.load());
    } else {
        g_catchUpPasses.store(static_cast<int>(v), std::memory_order_relaxed);
        std::snprintf(out, size, "ok the next %ld passes with a tick get the pacer hint CatchUp (ran=%u)", v, g_ran.load());
    }
    return true;
}

} // namespace Coop::Tick
#endif
