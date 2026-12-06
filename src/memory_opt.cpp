#include "memory_opt.h"
#include "config.h"
#include "lang.h"
#include "logger.h"
#include "pattern.h"
#include <MinHook.h>
#include <windows.h>
#include <emmintrin.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace {
    uint32_t g_totalMB = 0;             // the process's address space (VerifyLargeAddressAware)
    using Memcpy_t = void* (__cdecl*)(void* dst, const void* src, size_t count);
    Memcpy_t g_OrigCrtMemcpy = nullptr;

    constexpr uintptr_t kAddrFogClearLoop     = 0x0058FF83;
    constexpr uintptr_t kAddrFogClearEpilogue = 0x0058FF90;

    // Verify IMAGE_FILE_LARGE_ADDRESS_AWARE (4 GB virtual address space on 64-bit Windows 11)
    void VerifyLargeAddressAware() {
        HMODULE hExe = GetModuleHandleA(nullptr);
        bool laaHeaderSet = false;
        if (hExe) {
            auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(hExe);
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS>(
                    reinterpret_cast<uint8_t*>(hExe) + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE) {
                    laaHeaderSet = (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
                }
            }
        }

        MEMORYSTATUSEX memStatus{};
        memStatus.dwLength = sizeof(memStatus);
        GlobalMemoryStatusEx(&memStatus);
        const uint32_t totalVirtualMB = static_cast<uint32_t>(memStatus.ullTotalVirtual / (1024ULL * 1024ULL));

        // Only reported. Until 2026-11-22 a missing flag made every start copy Game.exe to Game.exe.bak and try to
        // write the flag into the running exe - which Windows refuses (audit): the GOG exe stays as it is, the mod
        // keeps its large pictures out of the 2 GB address space (strips, textures on the graphics card).
        Logger::Info("MemoryOpt: LARGE_ADDRESS_AWARE=%s | Virtual Address Space=%u MB.",
                     laaHeaderSet ? "ENABLED" : "DISABLED", totalVirtualMB);
        g_totalMB = totalVirtualMB;
    }

    // ---- the sprite bank (2026-12-02, docs\MEMORY_2GB.md). The game opens Data\RobinHood.bks through a mapped-file
    // object (0x005F5D60, called only by the bank's loader 0x00504195) that maps the WHOLE file: 565 MB of a 2 GB address
    // space in one block. When that view fails, the loader itself switches to reading the file (0x005041BB: flag
    // [bank+0xE8] = 1, file object 0x005F5090) - a lab run whose free blocks were all smaller than 565 MB played 30 minutes
    // and 37 level changes that way (same tick rate, same sounds, HD sprites). With 2 GB the view is refused at this one
    // call, so the bank never takes a quarter of the address space.
    constexpr uintptr_t kIatMapViewOfFile = 0x0067720C;
    constexpr uintptr_t kBankMapCall      = 0x005F5EB4;     // FF 15 0C 72 67 00  call [MapViewOfFile]
    using MapViewOfFile_t = LPVOID(WINAPI*)(HANDLE, DWORD, DWORD, DWORD, SIZE_T);
    MapViewOfFile_t g_origMapView = nullptr;

    LPVOID WINAPI Hook_MapViewOfFile(HANDLE mapping, DWORD access, DWORD offHigh, DWORD offLow, SIZE_T bytes) {
        if (reinterpret_cast<uintptr_t>(_ReturnAddress()) == kBankMapCall + 6) {
            Logger::Info("Memory: the sprite bank Data\\RobinHood.bks is read from its file, not mapped whole (SpriteBankFromFile) - "
                         "about 565 MB of address space stay free.");
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return nullptr;
        }
        return g_origMapView(mapping, access, offHigh, offLow, bytes);
    }

    void InstallBankFromFile() {
        static const uint8_t kCall[6] = { 0xFF, 0x15, 0x0C, 0x72, 0x67, 0x00 };
        if (std::memcmp(reinterpret_cast<const void*>(kBankMapCall), kCall, sizeof(kCall)) != 0) {
            Logger::Warn("Memory: the sprite bank's MapViewOfFile call is not at 0x%08X - the bank stays mapped.", static_cast<unsigned>(kBankMapCall));
            return;
        }
        g_origMapView = *reinterpret_cast<MapViewOfFile_t*>(kIatMapViewOfFile);
        const auto hook = &Hook_MapViewOfFile;
        if (!g_origMapView || !Memory::PatchBytes(kIatMapViewOfFile, &hook, sizeof(hook))) {
            Logger::Warn("Memory: the import of MapViewOfFile could not be replaced - the sprite bank stays mapped.");
        }
    }

    // ---- the address space watch (2026-12-02, docs\MEMORY_2GB.md)
    std::atomic<uint32_t> g_peakUsedMB{0};
    std::atomic<uint32_t> g_lowLargestMB{0xFFFFFFFFu};
    std::mutex g_reliefLock;
    MemoryOpt::ReliefFn g_relief[16]{};
    int g_reliefCount = 0;
    char g_lowered[160]{};              // the items in Polish
    char g_loweredEn[160]{};            // the same in English (1.4.1: shown in the mod's language of the moment)
    unsigned g_loweredCount = 0;

    using GetMappedFileNameA_t = DWORD(WINAPI*)(HANDLE, LPVOID, LPSTR, DWORD);

    struct Allocation { uintptr_t base; uint32_t size, commit; DWORD type; };

    // the allocations of the address space, one per reservation (its regions follow each other)
    int ListAllocations(Allocation* out, int cap, MemoryOpt::Space& s) {
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        auto addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
        const auto end = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
        uint64_t priv = 0, privCommit = 0, mapped = 0, image = 0, freeB = 0, largest = 0;
        int n = 0;
        MEMORY_BASIC_INFORMATION mbi{};
        while (addr < end && VirtualQuery(reinterpret_cast<void*>(addr), &mbi, sizeof(mbi)) == sizeof(mbi)) {
            const uint64_t size = mbi.RegionSize;
            if (mbi.State == MEM_FREE) {
                freeB += size;
                if (size > largest) largest = size;
            } else {
                if (mbi.Type == MEM_PRIVATE) {
                    priv += size;
                    if (mbi.State == MEM_COMMIT) privCommit += size;
                } else if (mbi.Type == MEM_MAPPED) {
                    mapped += size;
                } else {
                    image += size;
                }
                const auto base = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
                if (out && n > 0 && out[n - 1].base == base) {
                    out[n - 1].size += static_cast<uint32_t>(size);
                    if (mbi.State == MEM_COMMIT) out[n - 1].commit += static_cast<uint32_t>(size);
                } else if (out && n < cap) {
                    out[n++] = Allocation{ base, static_cast<uint32_t>(size), mbi.State == MEM_COMMIT ? static_cast<uint32_t>(size) : 0u, mbi.Type };
                }
            }
            const uintptr_t next = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
            if (next <= addr) break;
            addr = next;
        }
        constexpr uint64_t MB = 1024 * 1024;
        s.totalMB = g_totalMB;
        s.privateMB = static_cast<uint32_t>(priv / MB);
        s.privateCommitMB = static_cast<uint32_t>(privCommit / MB);
        s.mappedMB = static_cast<uint32_t>(mapped / MB);
        s.imageMB = static_cast<uint32_t>(image / MB);
        s.usedMB = static_cast<uint32_t>((priv + mapped + image) / MB);
        s.freeMB = static_cast<uint32_t>(freeB / MB);
        s.largestFreeMB = static_cast<uint32_t>(largest / MB);
        return n;
    }

    void NoteSpace(const MemoryOpt::Space& s) {
        uint32_t p = g_peakUsedMB.load();
        while (s.usedMB > p && !g_peakUsedMB.compare_exchange_weak(p, s.usedMB)) {}
        uint32_t l = g_lowLargestMB.load();
        while (s.largestFreeMB < l && !g_lowLargestMB.compare_exchange_weak(l, s.largestFreeMB)) {}
    }

    // Every second: the peak. A line every 5 minutes; with the largest allocations when the use reaches a new high
    // 128 MB above the last one told (the first after the start: 1 GB), and when the largest free block falls below
    // 160 MB (again at every further 32 MB). The level changes and every fallback add their own lines.
    DWORD WINAPI WatchThread(void*) {
        uint32_t detailAt = 1024 - 128;
        uint32_t warnedLargest = 0xFFFFFFFFu;
        DWORD lastLine = 0;
        for (;;) {
            const MemoryOpt::Space s = MemoryOpt::Measure();
            const DWORD now = GetTickCount();
            const bool grew = s.usedMB >= detailAt + 128;
            const bool low = s.largestFreeMB < 160 && s.largestFreeMB + 32 <= warnedLargest;
            if (grew || low || lastLine == 0 || now - lastLine >= 300000) {
                MemoryOpt::Report(grew ? "a new high" : (low ? "the largest free block is small" : "every 5 minutes"), grew || low);
                lastLine = now;
                if (grew) detailAt = s.usedMB;
                if (low) warnedLargest = s.largestFreeMB;
            }
            Sleep(1000);
        }
    }

    // SSE2-accelerated Fog of War rectangle clear (fills rows with 0xFFFFFFFF)
    extern "C" void __stdcall ClearFogRows_SSE2(
        uint8_t* dst, uint32_t dwordCountPerRow, int32_t rowDeltaBytes, uint32_t rowCount)
    {
        if (!dst || dwordCountPerRow == 0 || rowCount == 0) {
            return;
        }

        const __m128i allOnes = _mm_set1_epi32(-1);
        const uint32_t rowBytes = dwordCountPerRow * 4;
        const int32_t fullStride = static_cast<int32_t>(rowBytes) + rowDeltaBytes;

        for (uint32_t r = 0; r < rowCount; ++r) {
            uint8_t* p = dst;
            uint32_t remBytes = rowBytes;

            // 64-byte unrolled SSE2 stores (16 dwords per iteration)
            while (remBytes >= 64) {
                _mm_storeu_si128(reinterpret_cast<__m128i*>(p + 0),  allOnes);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(p + 16), allOnes);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(p + 32), allOnes);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(p + 48), allOnes);
                p += 64;
                remBytes -= 64;
            }
            while (remBytes >= 16) {
                _mm_storeu_si128(reinterpret_cast<__m128i*>(p), allOnes);
                p += 16;
                remBytes -= 16;
            }
            while (remBytes >= 4) {
                *reinterpret_cast<uint32_t*>(p) = 0xFFFFFFFFu;
                p += 4;
                remBytes -= 4;
            }

            dst += fullStride;
        }
    }

    __declspec(naked) void FogClearSSE2Detour() {
        __asm {
            // At 0x0058FF83:
            // edi = dstPtr, esi = dwordCountPerRow, ebx = rowDeltaBytes, edx = rowCount
            push edx
            push ebx
            push esi
            push edi
            call ClearFogRows_SSE2
            mov eax, kAddrFogClearEpilogue
            jmp eax
        }
    }
}

namespace MemoryOpt {

void* __cdecl FastMemcpy_SSE2(void* dst, const void* src, size_t count) {
    if (count < 128 || !dst || !src) {
        return g_OrigCrtMemcpy ? g_OrigCrtMemcpy(dst, src, count) : std::memcpy(dst, src, count);
    }

    auto* d = static_cast<uint8_t*>(dst);
    const auto* s = static_cast<const uint8_t*>(src);

    // Check for overlapping regions (in case game calls memcpy on overlapping buffers)
    const uintptr_t dAddr = reinterpret_cast<uintptr_t>(d);
    const uintptr_t sAddr = reinterpret_cast<uintptr_t>(s);
    if ((dAddr > sAddr && dAddr - sAddr < count) ||
        (sAddr > dAddr && sAddr - dAddr < count)) {
        return g_OrigCrtMemcpy ? g_OrigCrtMemcpy(dst, src, count) : std::memmove(dst, src, count);
    }

    size_t rem = count;

    // For very large surface transfers (>= 256 KB, e.g. full HD/1440p/4K frame copies),
    // align destination to 16 bytes and use non-temporal streaming stores to avoid cache pollution.
    if (rem >= 262144) {
        while ((reinterpret_cast<uintptr_t>(d) & 15) != 0 && rem > 0) {
            *d++ = *s++;
            --rem;
        }
        while (rem >= 64) {
            __m128i v0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 0));
            __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 16));
            __m128i v2 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 32));
            __m128i v3 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 48));
            _mm_stream_si128(reinterpret_cast<__m128i*>(d + 0),  v0);
            _mm_stream_si128(reinterpret_cast<__m128i*>(d + 16), v1);
            _mm_stream_si128(reinterpret_cast<__m128i*>(d + 32), v2);
            _mm_stream_si128(reinterpret_cast<__m128i*>(d + 48), v3);
            s += 64;
            d += 64;
            rem -= 64;
        }
        _mm_sfence();
    } else {
        // Standard 64-byte unrolled L1/L2 cached SSE2 copy
        while (rem >= 64) {
            __m128i v0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 0));
            __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 16));
            __m128i v2 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 32));
            __m128i v3 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(s + 48));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + 0),  v0);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + 16), v1);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + 32), v2);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + 48), v3);
            s += 64;
            d += 64;
            rem -= 64;
        }
    }

    while (rem >= 16) {
        _mm_storeu_si128(reinterpret_cast<__m128i*>(d),
                         _mm_loadu_si128(reinterpret_cast<const __m128i*>(s)));
        s += 16;
        d += 16;
        rem -= 16;
    }
    while (rem >= 4) {
        *reinterpret_cast<uint32_t*>(d) = *reinterpret_cast<const uint32_t*>(s);
        s += 4;
        d += 4;
        rem -= 4;
    }
    while (rem > 0) {
        *d++ = *s++;
        --rem;
    }

    return dst;
}

Space Measure() {
    Space s;
    ListAllocations(nullptr, 0, s);
    NoteSpace(s);
    return s;
}

bool LargeAddressAware() { return g_totalMB > 2100; }

uint32_t PeakUsedMB() { return g_peakUsedMB.load(); }

void Report(const char* why, bool detail) {
    static Allocation s_list[4096];                 // (no allocation while memory may be short)
    static std::mutex s_lock;
    std::lock_guard<std::mutex> lk(s_lock);
    Space s;
    const int n = ListAllocations(detail ? s_list : nullptr, 4096, s);
    NoteSpace(s);
    Logger::Info("Memory (%s): used %u of %u MB (private %u, of it committed %u; mapped files %u; programs %u), free %u MB, "
                 "largest free block %u MB; peak used %u MB, smallest largest free block %u MB.",
                 why, s.usedMB, s.totalMB, s.privateMB, s.privateCommitMB, s.mappedMB, s.imageMB, s.freeMB, s.largestFreeMB,
                 g_peakUsedMB.load(), g_lowLargestMB.load());
    if (!detail || n <= 0) return;
    static GetMappedFileNameA_t s_name = reinterpret_cast<GetMappedFileNameA_t>(
        GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32GetMappedFileNameA"));
    // the 14 largest allocations, and how many of at least 1 MB there are
    bool used[4096]{};
    uint64_t big = 0;
    int bigCount = 0;
    for (int i = 0; i < n; ++i) {
        if (s_list[i].size >= (1u << 20)) { big += s_list[i].size; ++bigCount; }
    }
    char line[512];
    int len = std::snprintf(line, sizeof(line), "Memory:   %d allocations of 1 MB or more (%u MB); the largest:", bigCount,
                            static_cast<unsigned>(big >> 20));
    Logger::Info("%s", line);
    for (int k = 0; k < 14; ++k) {
        int best = -1;
        for (int i = 0; i < n; ++i) {
            if (!used[i] && s_list[i].size >= (4u << 20) && (best < 0 || s_list[i].size > s_list[best].size)) best = i;
        }
        if (best < 0) break;
        used[best] = true;
        const Allocation& a = s_list[best];
        char file[MAX_PATH] = "";
        if (a.type != MEM_PRIVATE && s_name) {
            char full[MAX_PATH] = "";
            if (s_name(GetCurrentProcess(), reinterpret_cast<void*>(a.base), full, MAX_PATH)) {
                const char* slash = std::strrchr(full, '\\');
                std::snprintf(file, sizeof(file), " %s", slash ? slash + 1 : full);
            }
        }
        len = std::snprintf(line, sizeof(line), "Memory:   %4u MB at %08X %s%s (committed %u MB)", a.size >> 20,
                            static_cast<unsigned>(a.base), a.type == MEM_PRIVATE ? "private" : (a.type == MEM_MAPPED ? "mapped" : "program"),
                            file, a.commit >> 20);
        (void)len;
        Logger::Info("%s", line);
    }
    // the heaps (the game's, the process heap with the mod's and the DLLs' small blocks, the HD frames' own ...) - only in
    // the background test mode: a heap made without serialisation by other code is not this thread's to look into
    static const bool s_test = GetEnvironmentVariableA("SHERWOODFIX_TEST", nullptr, 0) > 0;
    if (!s_test) return;
    struct HeapSummaryInfo { DWORD cb; SIZE_T allocated, committed, reserved, maxReserve; };
    using HeapSummary_t = BOOL(WINAPI*)(HANDLE, DWORD, HeapSummaryInfo*);
    static HeapSummary_t s_summary = reinterpret_cast<HeapSummary_t>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "HeapSummary"));
    HANDLE heaps[64];
    const DWORD nh = GetProcessHeaps(64, heaps);
    for (DWORD i = 0; s_summary && i < nh && i < 64; ++i) {
        HeapSummaryInfo hs{ sizeof(HeapSummaryInfo) };
        if (!s_summary(heaps[i], 0, &hs) || hs.reserved < (8u << 20)) continue;
        Logger::Info("Memory:   heap %08X%s: reserved %u MB, committed %u MB, in use %u MB", static_cast<unsigned>(reinterpret_cast<uintptr_t>(heaps[i])),
                     heaps[i] == GetProcessHeap() ? " (the process heap)" : "", static_cast<unsigned>(hs.reserved >> 20),
                     static_cast<unsigned>(hs.committed >> 20), static_cast<unsigned>(hs.allocated >> 20));
    }
}

void AddRelief(ReliefFn fn) {
    std::lock_guard<std::mutex> lk(g_reliefLock);
    if (g_reliefCount < static_cast<int>(sizeof(g_relief) / sizeof(g_relief[0]))) g_relief[g_reliefCount++] = fn;
}

size_t Relieve(int urgency, const char* why) {
    ReliefFn list[16]{};
    int n = 0;
    {
        std::lock_guard<std::mutex> lk(g_reliefLock);
        n = g_reliefCount;
        for (int i = 0; i < n; ++i) list[i] = g_relief[i];
    }
    size_t freed = 0;
    for (int i = 0; i < n; ++i) freed += list[i](urgency);
    Logger::Warn("Memory: %s - the mod freed %u MB of its caches (urgency %d).", why, static_cast<unsigned>(freed >> 20), urgency);
    Report("after freeing", true);
    return freed;
}

void NoteLowered(const char* pl, const char* en) {
    if (!pl || !*pl) return;
    if (!en || !*en) en = pl;
    const size_t len = std::strlen(g_lowered);
    if (std::strstr(g_lowered, pl)) return;
    std::snprintf(g_lowered + len, sizeof(g_lowered) - len, "%s%s", len ? ", " : "", pl);
    const size_t lenEn = std::strlen(g_loweredEn);
    std::snprintf(g_loweredEn + lenEn, sizeof(g_loweredEn) - lenEn, "%s%s", lenEn ? ", " : "", en);
    ++g_loweredCount;
    Logger::Info("Memory: %s of address space - lowered: %s.", LargeAddressAware() ? "4 GB" : "2 GB (Game.exe without LARGE_ADDRESS_AWARE)",
                 Lang::T(pl, en));
}

const char* Lowered() { return Lang::T(g_lowered, g_loweredEn); }

unsigned LoweredCount() { return g_loweredCount; }

void Initialize() {
    VerifyLargeAddressAware();
    const int bankFromFile = SherwoodConfig::Get().spriteBankFromFile;
    if (bankFromFile == 2 || (bankFromFile == 1 && !LargeAddressAware())) InstallBankFromFile();
    if (!LargeAddressAware()) {
        Logger::Info("Memory: 2 GB of address space (Game.exe without LARGE_ADDRESS_AWARE) - the sprite bank %s (SpriteBankFromFile=%d), "
                     "the HD mode keeps only the level in use's HD picture mapped, in one place kept for it, and a 64 MB cache of HD "
                     "frames; when memory runs short the mod frees its caches before the game is told (docs\\MEMORY_2GB.md).",
                     bankFromFile ? "is read from its file" : "stays mapped whole", bankFromFile);
    }
    if (HANDLE t = CreateThread(nullptr, 64 * 1024, WatchThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) CloseHandle(t);

    const auto& cfg = SherwoodConfig::Get();
    HMODULE hGame = GetModuleHandleA(nullptr);

    if (cfg.useSSE2Blit) {
        // Hook internal MSVC6 CRT memcpy at 0x00642580
        uintptr_t addrMemcpy = Memory::FindPattern(
            hGame, "55 8B EC 57 56 8B 75 0C 8B 4D 10 8B 7D 08 8B C1 8B D1 03 C6 3B FE 76 08");
        if (!addrMemcpy) {
            addrMemcpy = 0x00642580;
        }
        if (MH_CreateHook(reinterpret_cast<LPVOID>(addrMemcpy),
                          reinterpret_cast<LPVOID>(&FastMemcpy_SSE2),
                          reinterpret_cast<LPVOID*>(&g_OrigCrtMemcpy)) == MH_OK) {
            MH_EnableHook(reinterpret_cast<LPVOID>(addrMemcpy));
            Logger::Info("MemoryOpt: Hooked internal CRT memcpy at 0x%08X with SIMD SSE2 routine.",
                         static_cast<uint32_t>(addrMemcpy));
        }
    }

    if (cfg.optimizeFogOfWar) {
        // Patch RHSight::ClearFogRect inner loop (0x0058FF83) to use SSE2 128-bit vector stores
        // 0x0058FF83: 33 C0 F7 D0 8B CE F3 AB 03 FB 4A 75 F7
        if (*reinterpret_cast<uint8_t*>(kAddrFogClearLoop) == 0x33 &&
            *reinterpret_cast<uint8_t*>(kAddrFogClearLoop + 1) == 0xC0 &&
            *reinterpret_cast<uint8_t*>(kAddrFogClearLoop + 6) == 0xF3 &&
            *reinterpret_cast<uint8_t*>(kAddrFogClearLoop + 7) == 0xAB) {
            uint8_t patch[13];
            patch[0] = 0xE9; // JMP rel32
            int32_t rel = static_cast<int32_t>(
                reinterpret_cast<uintptr_t>(&FogClearSSE2Detour) - (kAddrFogClearLoop + 5));
            std::memcpy(&patch[1], &rel, 4);
            std::memset(&patch[5], 0x90, 8); // NOP padding up to 0x0058FF90
            Memory::PatchBytes(kAddrFogClearLoop, patch, sizeof(patch));
            Logger::Info("MemoryOpt: Patched RHSight::ClearFogRect at 0x%08X with SSE2 Fog clear.",
                         static_cast<uint32_t>(kAddrFogClearLoop));
        }
    }
}

void Shutdown() {
    // Hooks cleaned up globally by MH_Uninitialize
}

} // namespace MemoryOpt
