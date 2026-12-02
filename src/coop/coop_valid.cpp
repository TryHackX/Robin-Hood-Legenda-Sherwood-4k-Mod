#include "coop_valid.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "../logger.h"

#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

// See coop_valid.h. WP-21c (docs\COOP_PLAN.md §3.7 item 5, §4.7, §8.2): nothing from the network reaches the game
// before it passed the allow-list, and every command the game executes is built from checked scalars. Nothing here is
// made before DllMain: plain arrays and values (§9 item 10); the manifest's lists live only inside GetManifest().
namespace Coop::Valid {
namespace {
using namespace ValidProto;
using CmdProto::CmdEvent;

constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;     // RHEngine*
constexpr int E_Map = 0x4730, E_TeamBegin = 0x493C, E_TeamEnd = 0x4940, E_SelHead = 0x49FC, E_SelCount = 0x4A00;
constexpr int PC_Actions = 0x5FC;                     // [pc+0x5FC] -> +0x48 / +0x4C / +0x50: the hero's three actions
constexpr int kMaxKnown = 64;

SRWLOCK   g_lock = SRWLOCK_INIT;                      // the description (harness thread) <-> the game thread
uint32_t  g_known[kMaxKnown] = {};                    // ids of the heroes this level's party had (the command stages)
int       g_nKnown = 0;

struct Counters {
    uint32_t recvFrames, recvRefused, sendChecked, sendDropped, execChecked, execSkipped, execRefused, execClamped,
             stateDeferred, orderDrops, coreDrops, byReason[V_COUNT];
};
Counters  g_n;
char      g_last[220] = "-";                          // the last refusal (g_lock)

bool      g_exeDone = false;
ExeId     g_exe;
Manifest  g_man;

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }

void NoteLast(const char* where, uint8_t sender, const Info& info) {
    char text[sizeof(g_last)];
    std::snprintf(text, sizeof(text), "%s player %u: %s (%s) cat %u code %u param %u arg %u event %d", where, sender,
                  ReasonText(info.reason), info.why, info.cat, info.code, info.param, info.arg, info.event);
    AcquireSRWLockExclusive(&g_lock);
    std::memcpy(g_last, text, sizeof(g_last));
    ReleaseSRWLockExclusive(&g_lock);
    if (info.reason < V_COUNT) ++g_n.byReason[info.reason];
}

void FillInfo(Info& info, uint8_t reason, const CmdEvent* e, int index) {
    info.reason = reason;
    info.event = index;
    info.cat = e ? e->cat : 0;
    info.code = e ? e->code : 0;
    info.param = e ? e->param : 0;
    info.arg = e ? e->arg : 0;
}

bool Known(uint32_t id) {
    for (int i = 0; i < g_nKnown; ++i) if (g_known[i] == id) return true;
    return false;
}

// ---- the party, read in the tick (direct: E and its heroes are alive there) ---------------------------------------------
int TeamCount(uint8_t* E) {
    const auto* b = *reinterpret_cast<uint32_t* const*>(E + E_TeamBegin);
    const auto* e = *reinterpret_cast<uint32_t* const*>(E + E_TeamEnd);
    if (!b || e < b || e - b > 64) return 0;
    return static_cast<int>(e - b);
}
uint32_t TeamById(uint8_t* E, uint32_t id) {
    const int n = TeamCount(E);
    const auto* b = *reinterpret_cast<uint32_t* const*>(E + E_TeamBegin);
    for (int i = 0; i < n; ++i) {
        if (!b[i]) continue;
        uint32_t v;
        std::memcpy(&v, reinterpret_cast<const uint8_t*>(b[i]) + 0x0C, 4);
        if (v == id) return b[i];
    }
    return 0;
}
// 0x0049D590(pc, id) != -1: one of the three actions (with the game's alias 0xD -> 0xE)
bool HasActionIn(const uint32_t acts[3], uint32_t id) {
    for (int k = 0; k < 2; ++k) {
        for (int s = 0; s < 3; ++s) if (acts[s] == id) return true;
        if (id != 0xD) break;
        id = 0xE;
    }
    return false;
}
bool HasAction(uint32_t pc, uint32_t id) {
    const uint8_t* table = *reinterpret_cast<uint8_t* const*>(reinterpret_cast<const uint8_t*>(pc) + PC_Actions);
    if (!table) return false;
    uint32_t acts[3];
    std::memcpy(acts, table + 0x48, 12);
    return HasActionIn(acts, id);
}

// ---- the party, read at receipt (guarded: the network is polled from pulses - not in a load, see StateReadable) --------
bool StateReadable() {
    if (!Cmd::LevelActive()) return false;
    const Ctx c = Context();
    return (c == Ctx::Live || c == Ctx::Tick || c == Ctx::Command) && Engine() != nullptr;
}
// the hero with element id `id` in the party now (0 = not there or unreadable)
uint32_t TeamByIdMem(uint32_t id) {
    const uintptr_t E = reinterpret_cast<uintptr_t>(Engine());
    uint32_t be[2] = {};
    if (!E || !ReadMem(E + E_TeamBegin, be, 8) || !be[0] || be[1] < be[0] || be[1] - be[0] > 64 * 4) return 0;
    uint32_t heroes[64] = {};
    const uint32_t n = (be[1] - be[0]) / 4;
    if (!ReadMem(be[0], heroes, n * 4)) return 0;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t v = 0;
        if (heroes[i] && ReadMem(heroes[i] + 0x0C, &v, 4) && v == id) return heroes[i];
    }
    return 0;
}
// -1 unreadable, 0 no, 1 yes
int HasActionMem(uint32_t pc, uint32_t id) {
    uint32_t table = 0, acts[3] = {};
    if (!ReadMem(pc + PC_Actions, &table, 4) || !table || !ReadMem(table + 0x48, acts, 12)) return -1;
    return HasActionIn(acts, id) ? 1 : 0;
}

// The state part of a received command: the hero id must be a hero of this level's party (now, or one of the command
// stages saw him - he may have left meanwhile), the action one of his three. Returns V_OK, or the refusal; when the state
// cannot be read now the decision is the execution's (deferred).
uint8_t CheckStateAtReceipt(const CmdEvent& e, bool fromHost, char* why, size_t whySize) {
    if (e.cat != 2 || !e.arg) return V_OK;
    const Rule r = RuleOf(e.cat, e.code, fromHost);
    if (!StateReadable()) { ++g_n.stateDeferred; return V_OK; }
    const uint32_t pc = TeamByIdMem(e.arg);
    if (!pc) {
        if (Known(e.arg)) return V_OK;              // he left the party meanwhile: the execution skips it everywhere
        Why(why, whySize, "the id is not a hero of this level's party");
        return V_ARG;
    }
    const bool needAction = r.param == PR_ACTION_REQ || (r.param == PR_ACTION && e.param != 0);
    if (needAction) {
        const int has = HasActionMem(pc, e.param);
        if (has == 0) { Why(why, whySize, "not one of the hero's three actions"); return V_ACTION; }
        if (has < 0) ++g_n.stateDeferred;
    }
    return V_OK;
}

// ---- the manifest ---------------------------------------------------------------------------------------------------
struct FileEntry {
    std::string path;          // lower case, '\' separated, relative to the game folder
    uint64_t    size;
    uint32_t    crc;
    uint8_t     group;
    bool        content;
};

std::string Lower(const wchar_t* w) {
    char buf[MAX_PATH * 3];
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, sizeof(buf), nullptr, nullptr);
    std::string s = n > 0 ? std::string(buf) : std::string();
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool EndsWith(const std::string& s, const char* tail) {
    const size_t n = std::strlen(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

bool FileCrc(const std::wstring& path, uint32_t& crc, uint8_t* buf, size_t bufSize) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    uint32_t c = 0;
    DWORD got = 0;
    bool ok = true;
    while (true) {
        if (!ReadFile(h, buf, static_cast<DWORD>(bufSize), &got, nullptr)) { ok = false; break; }
        if (!got) break;
        c = NetProto::Crc32(c, buf, got);
    }
    CloseHandle(h);
    crc = c;
    return ok;
}

// which group, and whether the content counts (docs\COOP_PLAN.md §4.7; the exact list: WP-21c)
void Classify(const std::string& rel, bool inLang, size_t langLen, uint8_t& group, bool& content) {
    content = false;
    if (inLang) {
        // "<lang>\data\text\..." -> the texts (content); the rest of the language folder: size only
        const std::string tail = rel.size() > langLen + 1 ? rel.substr(langLen + 1) : std::string();
        if (tail.rfind("data\\text\\", 0) == 0) { group = 9; content = true; }
        else group = 10;
        return;
    }
    // "data\<dir>\..." or "data\<file>"
    const std::string tail = rel.size() > 5 ? rel.substr(5) : std::string();
    const size_t slash = tail.find('\\');
    const std::string first = slash == std::string::npos ? std::string() : tail.substr(0, slash);
    if (first == "levels") {
        group = 0;
        content = EndsWith(rel, ".rhm") || EndsWith(rel, ".scb") || EndsWith(rel, ".rhp");
    } else if (first == "characters") { group = 1; content = true; }
    else if (first == "animations") { group = 2; content = true; }
    else if (first == "configuration") { group = 3; content = true; }
    else if (first == "text") { group = 4; content = true; }
    else if (first == "interface") group = 5;
    else if (first == "sounds") group = 6;
    else if (first == "musics") group = 7;
    else {
        group = 8;
        content = rel == "data\\robinhood.dic";
    }
}

// every file under root\<sub> (recursively), with the exclusions of the manifest
void Collect(const std::wstring& root, const std::wstring& sub, bool inLang, size_t langLen, std::vector<FileEntry>& out) {
    std::vector<std::wstring> dirs;
    dirs.push_back(sub);
    while (!dirs.empty()) {
        const std::wstring dir = dirs.back();
        dirs.pop_back();
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((root + L"\\" + dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!std::wcscmp(fd.cFileName, L".") || !std::wcscmp(fd.cFileName, L"..")) continue;
            const std::wstring rel = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // DATA\Savegame*: the player's saves (and the co-op folder) are no data of the game
                if (!inLang && dir == L"DATA" && _wcsnicmp(fd.cFileName, L"savegame", 8) == 0) continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
                dirs.push_back(rel);
                continue;
            }
            FileEntry f;
            f.path = Lower(rel.c_str());
            if (EndsWith(f.path, ".log")) continue;              // DATA\Configuration\release.log: the game writes it
            f.size = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
            f.crc = 0;
            Classify(f.path, inLang, langLen, f.group, f.content);
            out.push_back(std::move(f));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

std::wstring GameDir() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    return path;
}

bool IsDir(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// The language folder as Game.exe finds it (0x004090DE: HKLM\Software\Spellbound Software\Robin Hood 1.0, value
// "Language"; when that folder is missing, the first of its list that exists)
void FindLanguage(const std::wstring& dir, Manifest& m) {
    wchar_t value[32] = {};
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Spellbound Software\\Robin Hood 1.0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD type = 0, size = sizeof(value) - sizeof(wchar_t);
        if (RegQueryValueExW(k, L"Language", nullptr, &type, reinterpret_cast<BYTE*>(value), &size) != ERROR_SUCCESS || type != REG_SZ) value[0] = 0;
        RegCloseKey(k);
    }
    static const wchar_t* const kList[] = { L"0000", L"1054", L"2052", L"1042", L"1028", L"1046", L"1045", L"1029", L"1041", L"1049",
                                            L"3082", L"2070", L"1040", L"1036", L"2047", L"1031" };
    const wchar_t* pick = nullptr;
    if (value[0] && IsDir(dir + L"\\" + value)) pick = value;
    for (const wchar_t* c : kList) {
        if (pick) break;
        if (IsDir(dir + L"\\" + c)) pick = c;
    }
    if (!pick) { m.lang = 0; std::snprintf(m.langDir, sizeof(m.langDir), "-"); return; }
    m.lang = static_cast<uint16_t>(_wtoi(pick));
    WideCharToMultiByte(CP_UTF8, 0, pick, -1, m.langDir, sizeof(m.langDir), nullptr, nullptr);
}

void ComputeManifest(Manifest& m) {
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    const std::wstring dir = GameDir();
    FindLanguage(dir, m);
    std::vector<FileEntry> files;
    files.reserve(4096);
    Collect(dir, L"DATA", false, 0, files);
    if (m.lang) {
        wchar_t w[16];
        MultiByteToWideChar(CP_UTF8, 0, m.langDir, -1, w, 16);
        Collect(dir, w, true, std::strlen(m.langDir), files);
    }
    std::sort(files.begin(), files.end(), [](const FileEntry& a, const FileEntry& b) { return a.path < b.path; });
    uint8_t* buf = new (std::nothrow) uint8_t[256 * 1024];
    bool ok = buf != nullptr;
    for (FileEntry& e : files) {
        if (!e.content || !buf) continue;
        std::wstring w(dir);
        w += L"\\";
        wchar_t wp[MAX_PATH * 2];
        MultiByteToWideChar(CP_UTF8, 0, e.path.c_str(), -1, wp, MAX_PATH * 2);
        w += wp;
        if (!FileCrc(w, e.crc, buf, 256 * 1024)) { ok = false; e.crc = 0xFFFFFFFFu; }
        ++m.contentFiles;
        m.contentBytes += e.size;
    }
    delete[] buf;
    for (int g = 0; g < kGroups; ++g) { m.group[g] = kFnv64Init; m.groupFiles[g] = 0; }
    for (const FileEntry& e : files) {
        uint64_t& h = m.group[e.group];
        h = Fnv64(h, e.path.c_str(), e.path.size() + 1);
        h = Fnv64(h, &e.size, 8);
        h = Fnv64(h, &e.crc, 4);
        ++m.groupFiles[e.group];
    }
    m.files = static_cast<uint32_t>(files.size());
    uint64_t all = kFnv64Init;
    all = Fnv64(all, &m.lang, 2);
    for (int g = 0; g < kGroups; ++g) all = Fnv64(all, &m.group[g], 8);
    m.all = all;
    m.ok = ok && m.files > 0;
    QueryPerformanceCounter(&t1);
    m.ms = static_cast<uint32_t>((t1.QuadPart - t0.QuadPart) * 1000 / f.QuadPart);
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    (void)args;
    if (std::strcmp(verb, "valid")) return false;
    Describe(out, size);
    return true;
}
} // namespace

// ---- public ---------------------------------------------------------------------------------------------------------
bool OnReceipt(const uint8_t* p, size_t n, uint8_t sender, Info& info) {
    ++g_n.recvFrames;
    std::memset(&info, 0, sizeof(info));
    info.event = -1;
    int bad = -1;
    CmdEvent badEv{};
    const uint8_t r = CheckInput(p, n, sender, &bad, &badEv, info.why, sizeof(info.why));
    if (r != V_OK) {
        FillInfo(info, r, bad >= 0 ? &badEv : nullptr, bad);
        ++g_n.recvRefused;
        NoteLast("receipt", sender, info);
        return false;
    }
    // the state's part, command by command (the structure is known good now)
    LockProto::InputView v;
    LockProto::ParseInput(p, n, v);
    size_t off = 0;
    const bool fromHost = sender == LockProto::kHostPlayer;
    for (unsigned i = 0; i < v.h.nEvents; ++i) {
        const uint8_t len = v.events[off];
        CmdEvent e;
        CmdProto::Decode(v.events + off + 1, len, e);
        const uint8_t s = CheckStateAtReceipt(e, fromHost, info.why, sizeof(info.why));
        if (s != V_OK) {
            FillInfo(info, s, &e, static_cast<int>(i));
            ++g_n.recvRefused;
            NoteLast("receipt", sender, info);
            return false;
        }
        off += 1u + len;
    }
    return true;
}

bool OnSend(const CmdEvent& e, uint8_t player, Info& info) {
    ++g_n.sendChecked;
    std::memset(&info, 0, sizeof(info));
    info.event = -1;
    const bool fromHost = player == LockProto::kHostPlayer;
    uint8_t r = CheckEvent(e, fromHost, info.why, sizeof(info.why));
    if (r == V_OK) r = CheckStateAtReceipt(e, fromHost, info.why, sizeof(info.why));
    if (r == V_OK) return true;
    FillInfo(info, r, &e, 0);
    ++g_n.sendDropped;
    NoteLast("send", player, info);
    return false;
}

Verdict OnExecute(uint8_t* E, const CmdEvent& e, uint8_t player, Exec& out, Info& info) {
    ++g_n.execChecked;
    std::memset(&out, 0, sizeof(out));
    std::memset(&info, 0, sizeof(info));
    info.event = -1;
    const bool fromHost = player == LockProto::kHostPlayer;
    // the bytes' rules once more (a replay, "co corrupt", a frame of an older build would meet them here first)
    uint8_t r = CheckEvent(e, fromHost, info.why, sizeof(info.why));
    if (r != V_OK) {
        FillInfo(info, r, &e, -1);
        ++g_n.execRefused;
        NoteLast("execution", player, info);
        return Verdict::Refuse;
    }
    const bool hud = CmdProto::IsHudKind(e.kind);
    const Rule rule = RuleOf(e.cat, e.code, fromHost);
    out.kind = e.kind;
    out.cat = e.cat;
    out.code = e.code;
    out.param = e.param;
    // a hero id -> the hero of THIS machine's party (a hero who left: Skip everywhere; an id never seen: Refuse)
    auto resolve = [&](uint32_t id, uint32_t& ptr) -> Verdict {
        ptr = TeamById(E, id);
        if (ptr) return Verdict::Ok;
        const bool known = Known(id);
        Why(info.why, sizeof(info.why), known ? "the hero is not in the party any more" : "the id was never a hero of this level's party");
        FillInfo(info, V_ARG, &e, -1);
        if (known) { ++g_n.execSkipped; return Verdict::Skip; }
        ++g_n.execRefused;
        NoteLast("execution", player, info);
        return Verdict::Refuse;
    };
    if (hud) {
        // WP-32b: the acting hero, and a drop's target hero (CheckHud: both ids present)
        Verdict vr = resolve(e.arg, out.argPtr);
        if (vr == Verdict::Ok && CmdProto::HudDropMode(e.code)) vr = resolve(e.param, out.targetPtr);
        if (vr != Verdict::Ok) return vr;
    } else if (e.cat == 2 && e.arg) {
        const Verdict vr = resolve(e.arg, out.argPtr);
        if (vr != Verdict::Ok) return vr;
        if (rule.param == PR_ACTION_REQ || (rule.param == PR_ACTION && e.param != 0)) {
            if (!HasAction(out.argPtr, e.param)) {
                Why(info.why, sizeof(info.why), "not one of the hero's three actions");
                FillInfo(info, V_ACTION, &e, -1);
                ++g_n.execRefused;
                NoteLast("execution", player, info);
                return Verdict::Refuse;
            }
        }
    }
    // the floats: bounded already; the world point and the camera into the level's map (the zones are indexed from the
    // world point without a check below 0 - 0x004E8FC0)
    out.pos[0] = e.pointer[0];
    out.pos[1] = e.pointer[1];
    std::memcpy(out.camera, e.camera, 8);
    out.zoom = e.zoom;
    std::memcpy(out.viewport, e.viewport, 8);
    std::memcpy(out.world, e.world, 8);
    out.hasWorld = (e.flags & CmdProto::F_HAS_WORLD) != 0;
    float map[2];
    std::memcpy(map, E + E_Map, 8);
    for (int a = 0; a < 2; ++a) {
        const float hi = (map[a] > 0.0f && map[a] < kWorldMax) ? map[a] + 4096.0f : kWorldMax;
        float w = out.world[a] < 0.0f ? 0.0f : (out.world[a] > hi ? hi : out.world[a]);
        float c = out.camera[a] < -4096.0f ? -4096.0f : (out.camera[a] > hi ? hi : out.camera[a]);
        if (w != out.world[a] || c != out.camera[a]) out.clamped = true;
        out.world[a] = w;
        out.camera[a] = c;
    }
    if (out.clamped) ++g_n.execClamped;
    return Verdict::Ok;
}

void NoteParty(uint8_t* E) {
    if (!E) return;
    const int n = TeamCount(E);
    const auto* b = *reinterpret_cast<uint32_t* const*>(E + E_TeamBegin);
    for (int i = 0; i < n; ++i) {
        if (!b[i]) continue;
        uint32_t id;
        std::memcpy(&id, reinterpret_cast<const uint8_t*>(b[i]) + 0x0C, 4);
        if (!Known(id) && g_nKnown < kMaxKnown) g_known[g_nKnown++] = id;
    }
}

void LevelReset() { g_nKnown = 0; }

void CountOrder() { ++g_n.orderDrops; }
void CountCore() { ++g_n.coreDrops; }

const Manifest& GetManifest() {
    if (!g_man.done) {
        g_man.done = true;
        ComputeManifest(g_man);
        Logger::Info("Coop: valid - the data manifest: language folder '%s' (%u), %u files (%u with their content, %llu bytes), digest %016llX, %u ms%s.",
                     g_man.langDir, g_man.lang, g_man.files, g_man.contentFiles, static_cast<unsigned long long>(g_man.contentBytes),
                     static_cast<unsigned long long>(g_man.all), g_man.ms, g_man.ok ? "" : " - NOT every file could be read");
        for (int g = 0; g < kGroups; ++g) {
            Logger::Info("Coop: valid -   group %-22s %5u files %016llX", GroupName(g), g_man.groupFiles[g], static_cast<unsigned long long>(g_man.group[g]));
        }
    }
    return g_man;
}

const ExeId& GetExeId() {
    if (!g_exeDone) {
        g_exeDone = true;
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (64ll << 20)) {
                const DWORD n = static_cast<DWORD>(size.QuadPart);
                uint8_t* buf = new (std::nothrow) uint8_t[n];
                DWORD got = 0;
                if (buf && ReadFile(h, buf, n, &got, nullptr) && got == n) ExeIdentity(buf, n, g_exe);
                delete[] buf;
            }
            CloseHandle(h);
        }
        Logger::Info("Coop: valid - Game.exe: %u bytes, PE stamp %08X, Characteristics %04X (LARGE_ADDRESS_AWARE %s), code and data CRC %08X over "
                     "%u sections (%u bytes)%s.", g_exe.size, g_exe.stamp, g_exe.characteristics, (g_exe.characteristics & 0x20) ? "on" : "off",
                     g_exe.codeCrc, g_exe.sections, g_exe.codeBytes, g_exe.ok ? "" : " - NOT READ");
    }
    return g_exe;
}

bool Install() {
    AddCommands("coop_valid", &Verbs);
    return true;
}

void Describe(char* out, size_t size) {
    char last[sizeof(g_last)];
    AcquireSRWLockShared(&g_lock);
    std::memcpy(last, g_last, sizeof(last));
    ReleaseSRWLockShared(&g_lock);
    char reasons[400];
    size_t pos = 0;
    reasons[0] = 0;
    for (int r = 1; r < V_COUNT && pos + 40 < sizeof(reasons); ++r) {
        if (g_n.byReason[r]) pos += static_cast<size_t>(std::snprintf(reasons + pos, sizeof(reasons) - pos, "%s%s=%u", pos ? "," : "",
                                                                       ReasonText(static_cast<uint8_t>(r)), g_n.byReason[r]));
    }
    std::snprintf(out, size,
                  "ok valid recvFrames=%u recvRefused=%u sendChecked=%u sendDropped=%u execChecked=%u execSkipped=%u execRefused=%u "
                  "execClamped=%u deferred=%u orderDrops=%u coreDrops=%u known=%d reasons=[%s] manifest=%s/%u/%016llX exe=%08X last='%s'",
                  g_n.recvFrames, g_n.recvRefused, g_n.sendChecked, g_n.sendDropped, g_n.execChecked, g_n.execSkipped, g_n.execRefused,
                  g_n.execClamped, g_n.stateDeferred, g_n.orderDrops, g_n.coreDrops, g_nKnown, reasons, g_man.done ? g_man.langDir : "-",
                  g_man.files, static_cast<unsigned long long>(g_man.all), g_exe.codeCrc, last);
}

} // namespace Coop::Valid
#endif
