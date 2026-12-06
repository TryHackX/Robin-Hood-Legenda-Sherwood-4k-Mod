#include "world_guard.h"
#include "coop/coop.h"
#include "logger.h"
#include "pattern.h"
#include "test_harness.h"

#include <windows.h>
#include <cstdio>
#include <cstring>

// See world_guard.h. Game.exe (GOG), bytes read from the file with tools\rh.py (2026-12-06):
//   0x004C8663  33 C0 / 8A 86 C0 48 00 00 / 48 / 83 F8 04 / 0F 87 6B 0C 00 00 / FF 24 85 A8 94 4C 00
//               xor eax,eax; mov al,[esi+0x48C0]; dec eax; cmp eax,4; ja 0x004C92E0; jmp [eax*4+0x004C94A8]
//   0x004C94A8  the table: 0x004C929B (1 rest), 0x004C86D6 (2 scroll), 0x004C8776 (3), 0x004C9129 (4), 0x004C867C (5)
//   0x004C929B  8B 96 CC 48 00 00 / 8B 8E DC 00 00 00    rest: mov edx,[esi+0x48CC] (world surface); mov ecx,[esi+0xDC]
//   0x004C867C  8B 8E CC 48 00 00 / 51 / 8B CE / E8      full redraw: the surface redrawn (0x004C9B30) and blitted
// At the dispatch esi = E, ebp = 0, eax = state - 1; both cases use only esi, ebp and Update's frame, and both end at
// 0x004C92E7 (the rest of the frame is the same code).
namespace WorldGuard {
namespace {
    constexpr uintptr_t kDispatch = 0x004C8663;
    constexpr uintptr_t kTable    = 0x004C94A8;
    constexpr uint32_t  kCases[5] = { 0x004C929B, 0x004C86D6, 0x004C8776, 0x004C9129, 0x004C867C };
    const uint8_t kDispatchBytes[] = { 0x33, 0xC0, 0x8A, 0x86, 0xC0, 0x48, 0x00, 0x00, 0x48, 0x83, 0xF8, 0x04, 0x0F, 0x87,
                                       0x6B, 0x0C, 0x00, 0x00, 0xFF, 0x24, 0x85, 0xA8, 0x94, 0x4C, 0x00 };
    const uint8_t kRestBytes[]   = { 0x8B, 0x96, 0xCC, 0x48, 0x00, 0x00, 0x8B, 0x8E, 0xDC, 0x00, 0x00, 0x00 };
    const uint8_t kRedrawBytes[] = { 0x8B, 0x8E, 0xCC, 0x48, 0x00, 0x00, 0x51, 0x8B, 0xCE, 0xE8 };
    constexpr int E_Camera = 0x4738, E_RenderCam = 0x4740, E_Zoom = 0x475C, E_RenderZoom = 0x4760, E_State = 0x48C0,
                  E_Ticks = 0x4A94;
    constexpr uint32_t kLoggedHits = 40;            // a line for each of the first hits, then every 1000th

    uint32_t g_restCase = 0x004C929B;               // where the stub goes on (read by the stub: memory operands)
    uint32_t g_redrawCase = 0x004C867C;
    bool     g_fix = true;                          // false: SHERWOODFIX_WORLDGUARD=log (test mode)
    bool     g_installed = false;
    volatile uint32_t g_hits = 0;
    uintptr_t g_selfBase = 0, g_selfEnd = 0;

    // the last SetCameraPosition (game thread)
    const void* g_camRet = nullptr;
    int         g_camCtx = 0;
    uint32_t    g_camTick = 0;
    float       g_camPos[2] = {};
    uint32_t    g_camCalls = 0;

    const char* CtxName(int c) {
        switch (static_cast<Coop::Ctx>(c)) {
            case Coop::Ctx::Live:     return "Live";
            case Coop::Ctx::Command:  return "Command";
            case Coop::Ctx::Tick:     return "Tick";
            case Coop::Ctx::Load:     return "Load";
            case Coop::Ctx::PostInit: return "PostInit";
        }
        return "?";
    }

    void CallerName(const void* ret, char* out, size_t size) {
        const uintptr_t a = reinterpret_cast<uintptr_t>(ret);
        if (!a) { std::snprintf(out, size, "(none yet)"); return; }
        const char* what = nullptr;
        switch (a) {
            case 0x004C80D3: what = "CenterCameraOn 0x004C7F60 (a centring: the engine's code 19 / 0x004C8120, a follow)"; break;
            case 0x004C8710: what = "Update's scroll"; break;
            case 0x004C8EC1: what = "Update's zoom animation"; break;
            default: break;
        }
        if (what) std::snprintf(out, size, "%08X %s", static_cast<unsigned>(a), what);
        else if (a >= g_selfBase && a < g_selfEnd) std::snprintf(out, size, "winmm.dll+0x%X (the mod)", static_cast<unsigned>(a - g_selfBase));
        else std::snprintf(out, size, "%08X", static_cast<unsigned>(a));
    }

    // the rest state's dispatch: 1 = draw the full redraw instead (the state set to 5 as the engine would have it)
    int __stdcall CheckRest(uint8_t* e) {
        float cam[2], rcam[2], zoom, rzoom;
        std::memcpy(cam, e + E_Camera, 8);
        std::memcpy(rcam, e + E_RenderCam, 8);
        std::memcpy(&zoom, e + E_Zoom, 4);
        std::memcpy(&rzoom, e + E_RenderZoom, 4);
        if (cam[0] == rcam[0] && cam[1] == rcam[1] && zoom == rzoom) return 0;
        const uint32_t n = g_hits + 1;
        g_hits = n;
        if (n <= kLoggedHits || n % 1000 == 0) {
            uint32_t ticks = 0;
            std::memcpy(&ticks, e + E_Ticks, 4);
            char caller[160];
            CallerName(g_camRet, caller, sizeof(caller));
            Logger::Warn("WorldGuard: hit %u - the rest state would show the world surface of the last render's camera %.1f,%.1f (zoom %.2f) under "
                         "figures at the camera %.1f,%.1f (zoom %.2f), engine tick %u: %s. The last SetCameraPosition: from %s, context %s, engine "
                         "tick %u, to %.1f,%.1f (%u calls so far)%s.", n, rcam[0], rcam[1], rzoom, cam[0], cam[1], zoom, ticks,
                         g_fix ? "the full redraw drawn instead" : "LEFT as the game draws it (SHERWOODFIX_WORLDGUARD=log)", caller,
                         CtxName(g_camCtx), g_camTick, g_camPos[0], g_camPos[1], g_camCalls,
                         n == kLoggedHits ? " - from now on every 1000th hit only" : "");
        }
        if (!g_fix) return 0;
        e[E_State] = 5;
        return 1;
    }

    __declspec(naked) void RestStub() {
        __asm {
            pushad
            pushfd
            push esi
            call CheckRest
            test eax, eax
            jnz redraw
            popfd
            popad
            jmp dword ptr [g_restCase]
        redraw:
            popfd
            popad
            jmp dword ptr [g_redrawCase]
        }
    }
}

void NoteSetCamera(const void* returnAddress, const uint8_t* engine) {
    if (!g_installed || !engine) return;
    g_camRet = returnAddress;
    g_camCtx = static_cast<int>(Coop::Context());
    std::memcpy(&g_camTick, engine + E_Ticks, 4);
    std::memcpy(g_camPos, engine + E_Camera, 8);
    ++g_camCalls;
}

uint32_t Hits() { return g_hits; }

void Install() {
    if (g_installed) return;
    char mode[16] = {};
    if (TestHarness::Enabled()) {
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_WORLDGUARD", mode, sizeof(mode));
        if (n == 0 || n >= sizeof(mode)) mode[0] = 0;
    }
    if (!std::strcmp(mode, "off")) {
        Logger::Info("WorldGuard: not installed (SHERWOODFIX_WORLDGUARD=off).");
        return;
    }
    g_fix = std::strcmp(mode, "log") != 0;
    uint32_t table[5];
    std::memcpy(table, reinterpret_cast<const void*>(kTable), sizeof(table));
    const bool ok = std::memcmp(reinterpret_cast<const void*>(kDispatch), kDispatchBytes, sizeof(kDispatchBytes)) == 0 &&
                    std::memcmp(table, kCases, sizeof(kCases)) == 0 &&
                    std::memcmp(reinterpret_cast<const void*>(kCases[0]), kRestBytes, sizeof(kRestBytes)) == 0 &&
                    std::memcmp(reinterpret_cast<const void*>(kCases[4]), kRedrawBytes, sizeof(kRedrawBytes)) == 0;
    if (!ok) {
        Logger::Warn("WorldGuard: RHEngine::Update's state dispatch does not match this build - the stale world guard is NOT installed.");
        return;
    }
    HMODULE self = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&Install), &self) && self) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(self) + dos->e_lfanew);
        g_selfBase = reinterpret_cast<uintptr_t>(self);
        g_selfEnd = g_selfBase + nt->OptionalHeader.SizeOfImage;
    }
    g_installed = true;     // (before the table: the stub may run from the next frame on)
    if (!Memory::Write<uint32_t>(kTable, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&RestStub)))) {
        g_installed = false;
        Logger::Warn("WorldGuard: the jump table 0x%08X could not be written - the stale world guard is NOT installed.", static_cast<unsigned>(kTable));
        return;
    }
    Logger::Info("WorldGuard: installed - Update's rest state (1) checks the camera and the zoom against the last render's; a stale world surface "
                 "%s (docs\\coop\\R26.md).", g_fix ? "is redrawn in full" : "is only logged (SHERWOODFIX_WORLDGUARD=log)");
}

} // namespace WorldGuard
