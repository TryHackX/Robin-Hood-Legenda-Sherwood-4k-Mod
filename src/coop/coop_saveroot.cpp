#include "coop_saveroot.h"

#if SHERWOODFIX_COOP
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <cstdio>
#include <cstring>

// See coop_saveroot.h. WP-13. Plain arrays only (docs\COOP_PLAN.md §9 item 10).
namespace Coop::SaveRoot {
namespace {
constexpr uintptr_t kAddrSaveString = 0x006A7298;          // "Data\Savegame" (Game.exe .rdata)
constexpr char kDefaultRoot[] = "Data\\Savegame_coop";
constexpr char kUserRoot[] = "Data\\Savegame";

// the six operands (tools\rh.py xrefs 0x006A7298, 2026-11-30): the byte before is the instruction (mov edi, imm32 /
// push imm32), the four bytes the old address
struct Site { uintptr_t operand; uint8_t opcode; };
const Site kSites[] = {
    { 0x0040A5E2, 0xBF }, { 0x0040A5F2, 0x68 },   // the profile manager's folder string 0x006C05E0
    { 0x0040A727, 0xBF }, { 0x0040A737, 0x68 },   // does the folder exist (0x005F6400)
    { 0x0040A77B, 0xBF }, { 0x0040A78B, 0x68 },   // create it (0x005F5D30)
};

char g_root[MAX_PATH] = {};        // the string the game gets (static: the operands point here for the process's life)
char g_full[MAX_PATH] = {};
char g_userFull[MAX_PATH] = {};
bool g_active = false;
bool g_refused = false;
int  g_copied = 0, g_kept = 0, g_copyFailed = 0;
char g_copyNote[160] = "-";

bool FullOf(const char* path, char* out, size_t size) {
    char tmp[MAX_PATH];
    const DWORD n = GetFullPathNameA(path, MAX_PATH, tmp, nullptr);
    if (n == 0 || n >= MAX_PATH) return false;
    size_t len = std::strlen(tmp);
    while (len > 3 && (tmp[len - 1] == '\\' || tmp[len - 1] == '/')) tmp[--len] = 0;
    std::snprintf(out, size, "%s", tmp);
    return true;
}

// a == b, or a lies inside b
bool SameOrInside(const char* a, const char* b) {
    const size_t nb = std::strlen(b);
    if (_strnicmp(a, b, nb) != 0) return false;
    return a[nb] == 0 || a[nb] == '\\' || a[nb] == '/';
}

// the configured folder, trimmed; refused when it is the player's save folder, inside it, or holds it
bool Choose(const char* wanted) {
    char want[MAX_PATH];
    std::snprintf(want, sizeof(want), "%s", wanted && wanted[0] ? wanted : kDefaultRoot);
    size_t len = std::strlen(want);
    while (len > 0 && (want[len - 1] == ' ' || want[len - 1] == '\\' || want[len - 1] == '/')) want[--len] = 0;
    const char* p = want;
    while (*p == ' ') ++p;
    if (!*p) p = kDefaultRoot;
    char full[MAX_PATH];
    if (!FullOf(p, full, sizeof(full)) || !FullOf(kUserRoot, g_userFull, sizeof(g_userFull))) return false;
    if (SameOrInside(full, g_userFull) || SameOrInside(g_userFull, full)) {
        g_refused = true;
        Logger::Error("Coop: saveroot - SaveRoot '%s' (%s) is the player's save folder %s, inside it or holds it - REFUSED, %s taken.",
                      p, full, g_userFull, kDefaultRoot);
        p = kDefaultRoot;
        if (!FullOf(p, full, sizeof(full)) || SameOrInside(full, g_userFull) || SameOrInside(g_userFull, full)) return false;
    }
    std::snprintf(g_root, sizeof(g_root), "%s", p);
    std::snprintf(g_full, sizeof(g_full), "%s", full);
    return true;
}

bool FileThere(const char* path) {
    const DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// one file of the player's folder into the co-op folder; `over`: replace what is there (the laboratory)
void CopyOne(const char* from, const char* to, bool over) {
    if (!over && FileThere(to)) { ++g_kept; return; }
    if (CopyFileA(from, to, over ? FALSE : TRUE)) ++g_copied;
    else {
        ++g_copyFailed;
        Logger::Warn("Coop: saveroot - %s -> %s not copied (error %lu).", from, to, GetLastError());
    }
}

// Profiles and the files of every Profile_* folder (one level, as the game keeps them)
void CopyProfiles(bool over) {
    char from[MAX_PATH], to[MAX_PATH];
    CreateDirectoryA(g_full, nullptr);
    std::snprintf(from, sizeof(from), "%s\\Profiles", g_userFull);
    std::snprintf(to, sizeof(to), "%s\\Profiles", g_full);
    if (FileThere(from)) CopyOne(from, to, over);
    char pattern[MAX_PATH];
    std::snprintf(pattern, sizeof(pattern), "%s\\Profile_*", g_userFull);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
        char dirFrom[MAX_PATH], dirTo[MAX_PATH], files[MAX_PATH];
        std::snprintf(dirFrom, sizeof(dirFrom), "%s\\%s", g_userFull, fd.cFileName);
        std::snprintf(dirTo, sizeof(dirTo), "%s\\%s", g_full, fd.cFileName);
        CreateDirectoryA(dirTo, nullptr);
        std::snprintf(files, sizeof(files), "%s\\*", dirFrom);
        WIN32_FIND_DATAA ff;
        HANDLE hf = FindFirstFileA(files, &ff);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            if (ff.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::snprintf(from, sizeof(from), "%s\\%s", dirFrom, ff.cFileName);
            std::snprintf(to, sizeof(to), "%s\\%s", dirTo, ff.cFileName);
            CopyOne(from, to, over);
        } while (FindNextFileA(hf, &ff));
        FindClose(hf);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
} // namespace

bool Install() {
    if (g_active) return true;
    if (!Choose(Config().saveRoot)) {
        Logger::Error("Coop: saveroot - no usable save folder (SaveRoot '%s') - the operands NOT patched: this co-op process would use "
                      "the player's Data\\Savegame, so the co-op save path stays off.", Config().saveRoot);
        return false;
    }
    // every site first, then all six written - or none
    for (const Site& s : kSites) {
        const auto* at = reinterpret_cast<const uint8_t*>(s.operand);
        uint32_t old = 0;
        std::memcpy(&old, at, 4);
        if (at[-1] != s.opcode || old != kAddrSaveString) {
            Logger::Error("Coop: saveroot - operand 0x%08X: %02X %08X, expected %02X %08X - NOT patched (none of the six).",
                          static_cast<unsigned>(s.operand), at[-1], old, s.opcode, static_cast<unsigned>(kAddrSaveString));
            return false;
        }
    }
    const uint32_t mine = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_root));
    int done = 0;
    for (const Site& s : kSites) {
        DWORD prot = 0;
        auto* at = reinterpret_cast<uint8_t*>(s.operand);
        if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &prot)) break;
        std::memcpy(at, &mine, 4);
        VirtualProtect(at, 4, prot, &prot);
        ++done;
    }
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(0x0040A5E0), 0x1B0);
    if (done != static_cast<int>(sizeof(kSites) / sizeof(kSites[0]))) {
        // (never seen) - the written ones back: a half-moved profile is worse than none
        const uint32_t back = static_cast<uint32_t>(kAddrSaveString);
        for (int i = 0; i < done; ++i) {
            DWORD prot = 0;
            auto* at = reinterpret_cast<uint8_t*>(kSites[i].operand);
            if (VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &prot)) { std::memcpy(at, &back, 4); VirtualProtect(at, 4, prot, &prot); }
        }
        Logger::Error("Coop: saveroot - only %d of 6 operands could be written - put back, the co-op save path stays off.", done);
        return false;
    }
    g_active = true;
    Logger::Warn("Coop: saveroot - the game's save folder is '%s' (%s): six operands of WinMain patched (0x0040A5E2 .. 0x0040A78B); "
                 "the player's %s is not used by this process.", g_root, g_full, g_userFull);
    return true;
}

void LateInit() {
    if (!g_active) return;
    const char* lab = TestHarness::LabName();
    const bool inLab = lab && lab[0];
    char profiles[MAX_PATH], userProfiles[MAX_PATH];
    std::snprintf(profiles, sizeof(profiles), "%s\\Profiles", g_full);
    std::snprintf(userProfiles, sizeof(userProfiles), "%s\\Profiles", g_userFull);
    if (inLab) {
        // the laboratory: the mirror's Data\Savegame (a fixture) is the run's state - refreshed every start; the
        // folder must lie inside the mirror (the directory guard already holds the working directory there)
        char exe[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        if (char* slash = std::strrchr(exe, '\\')) *slash = 0;
        if (!SameOrInside(g_full, exe)) {
            Logger::Error("Coop: saveroot - laboratory: %s is outside the mirror %s - no copy.", g_full, exe);
            std::snprintf(g_copyNote, sizeof(g_copyNote), "lab: outside the mirror, no copy");
            return;
        }
        if (FileThere(userProfiles)) CopyProfiles(true);
        std::snprintf(g_copyNote, sizeof(g_copyNote), "lab %s: refreshed from %s (%d copied, %d failed)", lab, kUserRoot, g_copied, g_copyFailed);
    } else if (!FileThere(profiles) && FileThere(userProfiles)) {
        CopyProfiles(false);
        std::snprintf(g_copyNote, sizeof(g_copyNote), "first use: the profiles copied from %s (%d copied, %d kept, %d failed)", kUserRoot,
                      g_copied, g_kept, g_copyFailed);
    } else {
        std::snprintf(g_copyNote, sizeof(g_copyNote), "%s", FileThere(profiles) ? "the folder's own profiles" : "no profiles (the game makes one)");
    }
    Logger::Info("Coop: saveroot - %s.", g_copyNote);
}

bool Active() { return g_active; }
const char* Root() { return g_root; }
const char* FullPath() { return g_full; }

void Describe(char* out, size_t size) {
    std::snprintf(out, size, "ok saveroot active=%d root=%s full=%s player=%s refused=%d copy=\"%s\"", g_active ? 1 : 0,
                  g_root[0] ? g_root : "-", g_full[0] ? g_full : "-", g_userFull[0] ? g_userFull : "-", g_refused ? 1 : 0, g_copyNote);
}

} // namespace Coop::SaveRoot
#endif
