#pragma once
#include <cstddef>
#include <cstdint>

namespace MemoryOpt {
    void Initialize();
    void Shutdown();

    // Exposed SIMD helpers
    void* __cdecl FastMemcpy_SSE2(void* dst, const void* src, size_t count);

    // ---- the process's address space (2026-12-02, docs\MEMORY_2GB.md): a player's GOG Game.exe without the
    // LARGE_ADDRESS_AWARE flag has 2 GB; with the full HD mode the game ran out of it after 35 minutes.
    struct Space {
        uint32_t totalMB = 0;           // what the process can address (2047 without the flag, 4095 with it)
        uint32_t usedMB = 0;            // reserved or committed: private + mapped + image
        uint32_t privateMB = 0, privateCommitMB = 0, mappedMB = 0, imageMB = 0;
        uint32_t freeMB = 0, largestFreeMB = 0;
    };
    Space Measure();                    // a walk over VirtualQuery (~1 ms; any thread)
    bool LargeAddressAware();           // more than 2 GB of address space (the flag in Game.exe's header)
    uint32_t PeakUsedMB();
    void Report(const char* why, bool detail);   // one line in the log (+ the largest allocations)

    // What the mod can rebuild later is freed when memory runs short: each part registers a function that frees what
    // it may on the calling thread (the game's main thread) and returns the bytes freed. `urgency` 1: caches,
    // 2: everything optional (the HD pictures of other levels, the 4x picture).
    using ReliefFn = size_t (*)(int urgency);
    void AddRelief(ReliefFn fn);
    size_t Relieve(int urgency, const char* why);   // main thread

    // Lowered because the address space is 2 GB (main thread; logged, and shown by the HD mode's start notice line:
    // "GRAFIKA HD: 2 GB PAMIECI - <what>" / "HD GRAPHICS: 2 GB OF MEMORY - <what>"); `pl` / `en`: the item in Polish and
    // in English (lang.h), in the notice font's letters (A-Z, digits, spaces)
    void NoteLowered(const char* pl, const char* en);
    const char* Lowered();              // in the mod's language at the call; "" = nothing lowered
    unsigned LoweredCount();            // changes with every new item
}
