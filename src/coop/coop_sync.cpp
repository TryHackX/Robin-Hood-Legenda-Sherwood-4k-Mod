#include "coop_sync.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_cmd.h"
#include "coop_det.h"
#include "coop_hash.h"
#include "coop_cam.h"
#include "coop_view.h"
#include "coop_lock.h"
#include "coop_saveroot.h"
#include "coop_modal.h"
#include "coop_session.h"
#include "../lang.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#pragma intrinsic(_ReturnAddress)

// See coop_sync.h. WP-13 (docs\COOP_PLAN.md §8.2). Nothing here is made before DllMain: plain arrays and values only
// (§9 item 10).
namespace Coop::Sync {
namespace {
// ---- Game.exe (GOG). Prologues read from the file with tools\fninfo.py, 2026-11-30 -----------------------------------
constexpr uintptr_t kAddrEnginePtr   = 0x006C0FA8;   // RHEngine*
constexpr uintptr_t kAddrGamePtr     = 0x006C0B3C;   // RHGame*
constexpr uintptr_t kAddrCampaignPtr = 0x006C07FC;   // the campaign: the level now = [[[campaign+0x178]]]
constexpr uintptr_t kAddrProfileMgr  = 0x006C0E48;   // the profile manager (static object): [mgr+0x28] = the profile
constexpr uintptr_t kAddrScriptsOn   = 0x006C0691;   // Run calls PostInitialize only with this (set at the start)
constexpr uintptr_t kAddrPathState   = 0x006C0D40;   // the path thread (byte): 1 idle, 2 ordered, 4 computing, 3 result waiting
// the id counter of class 0x00678B54: RHEngine::Serialize writes it into the file (0x004C4A41) and LATER, in the save
// branch, RHFastFindGrid::Serialize (0x004C4C4F -> 0x004F97A8 -> 0x00520AE0) makes an object of that class - +1 after
// every save. A SAVE_POINT puts it back (as the full hash does): the session after a save = the file = no save
constexpr uintptr_t kAddrGridIdCounter = 0x006C0BCC;

constexpr uintptr_t kAddrSaveLoad  = 0x00511340;     // RHGame::SaveLoad thiscall(pGame, level, save, bool), ret 0xC -> al
constexpr uintptr_t kRetMenuSave   = 0x005124B8;     // WP-40: its call in the Esc menu 0x00512310 (state 8, 0x005124B3)
constexpr uintptr_t kAddrContinue  = 0x0050F1A0;     // copy onto "Continue" + Profiles, thiscall(pGame, save), ret 4
constexpr uintptr_t kAddrPostInit  = 0x00404570;     // the level script's PostInitialize, thiscall(E+0x64), ret
constexpr uintptr_t kAddrMenuCtor  = 0x0052E1B0;     // the main menu's constructor, thiscall(menu, wm), ret 4
constexpr uintptr_t kAddrInit      = 0x004C3740;     // the level script's Initialize, thiscall(E), ret (only 0x0050F855)
constexpr uintptr_t kAddrScriptMsg = 0x00578D80;     // a message to the level script, cdecl(a, msg)
constexpr uintptr_t kRetMsgAfterLoad = 0x0050FD5D;   // Run: after `call 0x00578D80` (1001) that follows the load in the camp
constexpr uintptr_t kRetMsgCampIcon  = 0x00510CC2;   // WP-61: the HUD's icon +0x21E4 (0x00510CBD: 0x00578D80(0, 1000)) -> coop_cmd

const uint8_t kPrologSaveLoad[] = { 0x6A, 0xFF, 0x68, 0xA0, 0x26, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologContinue[] = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x90, 0x23, 0x66, 0x00 };
const uint8_t kPrologPostInit[] = { 0x6A, 0xFF, 0x68, 0xC8, 0x14, 0x65, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologMenuCtor[] = { 0x6A, 0xFF, 0x68, 0x36, 0x52, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };
const uint8_t kPrologInit[]     = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x78, 0xC1, 0x65, 0x00 };
const uint8_t kPrologMsg[]      = { 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68, 0x8B, 0xB5, 0x66, 0x00 };
// WP-22: the profiles' save (Profiles: every profile with its fields and slots), thiscall(mgr = 0x006C0E48), ret; callers
// 0x0050F2AA (the copy onto Continue), 0x005102C4, 0x00512E67 (the quick save), menus 0x0052ED44 ..., options 0x0053xxxx
constexpr uintptr_t kAddrProfSave = 0x0055E160;
const uint8_t kPrologProfSave[] = { 0x6A, 0xFF, 0x68, 0x90, 0x98, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00 };

// functions this module calls (checked at Install; the ones another module hooks may start with E9)
constexpr uintptr_t kFnGetProfile = 0x0055DBB0;      // thiscall(mgr) -> profile
constexpr uintptr_t kFnSlotPath   = 0x0056E5D0;      // thiscall(save, std::string* out) -> out, ret 4: the file's path
constexpr uintptr_t kFnSlotRead   = 0x0056ECC0;      // thiscall(save): the level id +4 from the file's header
constexpr uintptr_t kFnSlotMake   = 0x0056F730;      // thiscall(profile, const wstring* name, const string* key) -> save, ret 8
constexpr uintptr_t kFnStrAssign  = 0x004021C0;      // std::string::assign(const char*, n), ret 8
constexpr uintptr_t kFnStrTidy    = 0x00401EE0;      // std::string::_Tidy(bool), ret 4
constexpr uintptr_t kFnWGrow      = 0x004239E0;      // std::wstring::_Grow(n, bool) -> al, ret 8
constexpr uintptr_t kFnWEos       = 0x004239C0;      // std::wstring::_Eos(n), ret 4
constexpr uintptr_t kFnWTidy      = 0x004238C0;      // std::wstring::_Tidy(bool), ret 4
constexpr uintptr_t kFnMenuEnd    = 0x00544B30;      // thiscall(menu): its dialog ends (as its buttons do)
constexpr uintptr_t kFnSavePic    = 0x004DA2F0;      // RHEngine::MakeSavePicture thiscall(E) -> al (save_thumbs hooks it)
constexpr uintptr_t kFnEvent0     = 0x005490A0;      // category 0 event: thiscall(ev, code, param), ret 8
constexpr uintptr_t kFnTranslator = 0x005460C0;      // thiscall(tr, ev), ret 4 (coop_cmd hooks it)
constexpr uintptr_t kFnClip       = 0x005758D0;      // cdecl(Vec2* out, const Vec2* centre) -> out (widescreen_patch hooks it)

struct FnCheck { uintptr_t addr; uint8_t bytes[13]; size_t n; bool jmpOk; const char* name; };
const FnCheck kFns[] = {
    { kFnGetProfile, { 0x8B, 0x41, 0x28, 0xC3 }, 4, true, "profile getter 0x0055DBB0" },   // widescreen_patch hooks it
    { kFnSlotPath, { 0x6A, 0xFF, 0x68, 0xA0, 0xAB, 0x66, 0x00, 0x64, 0xA1 }, 9, false, "RHSaveGame path 0x0056E5D0" },
    { kFnSlotRead, { 0x6A, 0xFF, 0x68, 0xE0, 0xAB, 0x66, 0x00, 0x64, 0xA1 }, 9, false, "RHSaveGame header 0x0056ECC0" },
    { kFnSlotMake, { 0x6A, 0xFF, 0x68, 0x2B, 0xAC, 0x66, 0x00, 0x64, 0xA1 }, 9, false, "profile slot 0x0056F730" },
    { kFnStrAssign, { 0x53, 0x8B, 0x5C, 0x24, 0x0C, 0x55, 0x83, 0xFB, 0xFD, 0x8B, 0xE9 }, 11, false, "string assign 0x004021C0" },
    { kFnStrTidy, { 0x8A, 0x44, 0x24, 0x04, 0x56, 0x84, 0xC0, 0x8B, 0xF1 }, 9, false, "string tidy 0x00401EE0" },
    { kFnWGrow, { 0x53, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x10, 0x81, 0xFF, 0xFD, 0xFF, 0xFF, 0x7F }, 13, false, "wstring grow 0x004239E0" },
    { kFnWEos, { 0x8B, 0x44, 0x24, 0x04, 0x89, 0x41, 0x08, 0x8B, 0x49, 0x04 }, 10, false, "wstring eos 0x004239C0" },
    { kFnWTidy, { 0x8A, 0x44, 0x24, 0x04, 0x56, 0x84, 0xC0, 0x8B, 0xF1, 0x74, 0x25 }, 11, false, "wstring tidy 0x004238C0" },
    { kFnMenuEnd, { 0x51, 0x8B, 0x89, 0xB4, 0x00, 0x00, 0x00, 0xE8, 0x34, 0x7D, 0xFF, 0xFF, 0xC3 }, 13, false, "menu end 0x00544B30" },
    { kFnSavePic, { 0x6A, 0xFF, 0x68, 0x30, 0xE1, 0x65, 0x00, 0x64, 0xA1 }, 9, true, "save picture 0x004DA2F0" },
    { kFnEvent0, { 0x8B, 0x44, 0x24, 0x08, 0x56, 0x50, 0x8B, 0xF1, 0x6A, 0x00 }, 10, false, "event 0x005490A0" },
    { kFnTranslator, { 0x6A, 0xFF, 0x68, 0xD8, 0x7F, 0x66, 0x00, 0x64, 0xA1 }, 9, true, "translator 0x005460C0" },
    { kFnClip, { 0x6A, 0xFF, 0x68, 0x1F, 0xB3, 0x66, 0x00, 0x64, 0xA1 }, 9, true, "camera clip 0x005758D0" },
};

// RHGame, RHEngine, profile, RHSaveGame, menu fields
constexpr int G_State = 0x3550, G_Save = 0x3554, G_PostInitDone = 0x58;
constexpr int E_Translator = 0x68, E_Viewport = 0x4728, E_Camera = 0x4738, E_Zoom = 0x475C;
constexpr int E_ZoomAnim = 0x4768, E_ZoomSurfA = 0x4788, E_ZoomSurfB = 0x478C, E_ZoomFlagA = 0x4790, E_ZoomFlagB = 0x4791,
              E_Refresh = 0x48C0;
constexpr int P_Difficulty = 0x1C, P_Look51 = 0x51, P_Marks53 = 0x53, P_Resolution = 0x54, P_Slots = 0x0C, P_SlotsEnd = 0x10;
constexpr int S_Level = 0x04, S_KeyPtr = 0x0C, S_KeyLen = 0x10;
constexpr int M_Wm = 0xB4, M_Result = 0xA40, M_State = 0xA44, M_Save = 0xA48, WM_Top = 0x1948;
constexpr int TR_Pointer = 0x84, TR_PointerPrev = 0x8C;
constexpr float kCanonView[2] = { 1280.0f, 720.0f };   // the session's canonical view (coop_cam)

// VC6 std::string / std::wstring: {allocator, ptr, size, capacity}, a reference count in the byte before the buffer
struct VcStr  { uint32_t alloc; char* ptr; uint32_t len; uint32_t cap; };
struct VcWStr { uint32_t alloc; wchar_t* ptr; uint32_t len; uint32_t cap; };

using PFN_SaveLoad  = uint8_t(__fastcall*)(uint8_t* game, void* edx, uint32_t level, uint8_t* save, uint32_t isSave);
using PFN_Continue  = void(__fastcall*)(uint8_t* game, void* edx, uint8_t* save);
using PFN_PostInit  = void(__fastcall*)(uint8_t* script, void* edx);
using PFN_MenuCtor  = void*(__fastcall*)(uint8_t* menu, void* edx, void* wm);
using PFN_Init      = void(__fastcall*)(uint8_t* E, void* edx);
using PFN_Msg       = uint32_t(__cdecl*)(uint32_t a, uint32_t msg);
using PFN_ProfSave  = void(__fastcall*)(void* mgr, void* edx);
using PFN_GetProf   = uint8_t*(__fastcall*)(void* mgr, void* edx);
using PFN_SlotPath  = VcStr*(__fastcall*)(uint8_t* save, void* edx, VcStr* out);
using PFN_SlotRead  = void(__fastcall*)(uint8_t* save, void* edx);
using PFN_SlotMake  = uint8_t*(__fastcall*)(uint8_t* profile, void* edx, const VcWStr* name, const VcStr* key);
using PFN_StrAssign = void*(__fastcall*)(VcStr* s, void* edx, const char* text, uint32_t n);
using PFN_StrTidy   = void(__fastcall*)(VcStr* s, void* edx, uint32_t built);
using PFN_WGrow     = uint8_t(__fastcall*)(VcWStr* s, void* edx, uint32_t n, uint32_t trim);
using PFN_WEos      = void(__fastcall*)(VcWStr* s, void* edx, uint32_t n);
using PFN_WTidy     = void(__fastcall*)(VcWStr* s, void* edx, uint32_t built);
using PFN_MenuEnd   = void(__fastcall*)(uint8_t* menu, void* edx);
using PFN_SavePic   = uint8_t(__fastcall*)(uint8_t* E, void* edx);
using PFN_Event0    = void*(__fastcall*)(void* ev, void* edx, uint32_t code, uint32_t param);
using PFN_Tr        = uint32_t(__fastcall*)(uint8_t* tr, void* edx, uint8_t* ev);
using PFN_Clip      = float*(__cdecl*)(float* out, const float* centre);

template <class F> F GameFn(uintptr_t addr) { return reinterpret_cast<F>(addr); }

PFN_SaveLoad o_SaveLoad = nullptr;
PFN_Continue o_Continue = nullptr;
PFN_PostInit o_PostInit = nullptr;
PFN_MenuCtor o_MenuCtor = nullptr;
PFN_Init     o_Init = nullptr;
PFN_Msg      o_Msg = nullptr;
PFN_ProfSave o_ProfSave = nullptr;

template <class T> T& At(uint8_t* p, int off) { return *reinterpret_cast<T*>(p + off); }

// ---- state (game thread unless noted) ---------------------------------------------------------------------------------
bool      g_installed = false;
bool      g_fnOk = false;            // every function this module calls recognised
uint8_t*  g_menu = nullptr;          // the last main menu made (its dialog may be up)
uint32_t  g_menuVtbl = 0;            // its vtable right after the constructor (gone once it is destroyed)
uint32_t  g_menuDepth0 = 0xFFFFFFFFu; // the window manager's modal count when it was made (its loop runs at + 1)
uint32_t  g_menuDepthSeen = 0;       // the count the pulse saw last (co sync)
uint8_t*  g_lastPassGame = nullptr;  // the RHGame whose loop pass ended last: a load into it is "in place"
uint8_t*  g_myLoad = nullptr;        // the RHSaveGame a "co load" handed to the game (state 7 / the menu)
bool      g_myLoadHold = false;
bool      g_inMine = false;          // inside 0x00511340 for a file of this module (no copy onto Continue)
bool      g_spActive = false;        // inside a SAVE_POINT
int       g_loadDepth = 0;
bool      g_hold = false;            // co load ... hold: the tick held until co go
bool      g_h0Pending = false;
uint8_t*  g_h0Game = nullptr;
uint8_t*  g_postInitNoted = nullptr; // the RHGame whose held PostInitialize was logged
char      g_dir[MAX_PATH] = {};      // WP-LAN-2: the co-op work folder <game>\coop\ (the sync file) - Coop::WorkDir()

// requests from the harness's thread
volatile LONG g_loadReq = 0, g_goReq = 0, g_saveReq = 0;
char      g_loadKey[64] = {};
bool      g_loadReqHold = false;
char      g_saveKey[64] = {};
int       g_saveAt = -1;             // session tick (-1: the next tick)
bool      g_savePath = false;        // at a tick with a path result waiting
// WP-22
volatile LONG g_resyncReq = 0;       // host: SAVE "CoopSync" + its load in place at the end of the next pass
volatile LONG g_profSaveReq = 0;     // test: the profiles' save now (co profile save TAG [raw])
char      g_profSaveTag[32] = {};
bool      g_profSaveRaw = false;
bool      g_profRaw = false;         // inside a raw test save: the hook does not swap

// the profile's own values while the session's are in it
struct OwnProfile { bool valid; uint8_t* profile; uint32_t v1C; uint8_t v51, v53; };
OwnProfile g_own{};
ProfileFields g_inserted{};

LoadInfo  g_last{};
struct SaveInfo { uint32_t serial; char file[64]; uint32_t tick, sessionTick; uint8_t path; bool quick, ok; float ms; };
SaveInfo  g_lastSave{};

struct Counters {
    uint32_t loads, loadsInPlace, loadsMine, loadsNoLevel, menuLoads, levelLoads, saves, savePoints, savePointsQuick, foreignSaves,
             continueSkipped, postInits, inits, msgs1001, heldPostInit, heldHold, h0, h0Failed, menus, refused,
             resyncs, resyncFails, zoomBack, zoomKept, profSwaps, profSaves;
};
Counters  g_n{};
uint32_t  g_notes = 0;

void Note(uint32_t& counter, uint32_t first, const char* fmt, ...) {
    ++counter;
    if (counter > first) return;
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    Logger::Info("Coop: sync - %s%s", text, counter == first ? " (no more lines of this kind)" : "");
}

// one line into <work folder>\coop_sync.txt (game thread; WP-LAN-2: <game>\coop\, never tools\)
void FileLine(const char* fmt, ...) {
    if (!g_dir[0]) return;
    char path[MAX_PATH];
    std::snprintf(path, sizeof(path), "%scoop_sync.txt", g_dir);
    FILE* f = std::fopen(path, "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    std::fprintf(f, "%02u:%02u:%02u.%03u lt=%u ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, Cmd::LevelTick());
    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    va_end(args);
    std::fputc('\n', f);
    std::fclose(f);
}

uint8_t* Engine() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrEnginePtr); }
uint8_t* Game() { return *reinterpret_cast<uint8_t* const volatile*>(kAddrGamePtr); }
uint8_t* Profile() {
    if (!g_fnOk) return nullptr;
    return GameFn<PFN_GetProf>(kFnGetProfile)(reinterpret_cast<void*>(kAddrProfileMgr), nullptr);
}
uint32_t LevelNow() {
    uint32_t c = 0, a = 0, b = 0, id = 0;
    if (!ReadMem(kAddrCampaignPtr, &c, 4) || !c || !ReadMem(c + 0x178, &a, 4) || !a || !ReadMem(a, &b, 4) || !b || !ReadMem(b, &id, 4)) return 0xFFFFFFFFu;
    return id;
}

// ---- strings, slots, files ------------------------------------------------------------------------------------------
bool MakeStr(VcStr& s, const char* text) {
    std::memset(&s, 0, sizeof(s));
    GameFn<PFN_StrAssign>(kFnStrAssign)(&s, nullptr, text, static_cast<uint32_t>(std::strlen(text)));
    return s.ptr != nullptr;
}
void FreeStr(VcStr& s) { GameFn<PFN_StrTidy>(kFnStrTidy)(&s, nullptr, 1); }
bool MakeWStr(VcWStr& s, const char* ascii) {
    std::memset(&s, 0, sizeof(s));
    const uint32_t n = static_cast<uint32_t>(std::strlen(ascii));
    if (!GameFn<PFN_WGrow>(kFnWGrow)(&s, nullptr, n, 1) || !s.ptr) return false;
    for (uint32_t i = 0; i < n; ++i) s.ptr[i] = static_cast<wchar_t>(static_cast<uint8_t>(ascii[i]));
    GameFn<PFN_WEos>(kFnWEos)(&s, nullptr, n);
    return true;
}
void FreeWStr(VcWStr& s) { GameFn<PFN_WTidy>(kFnWTidy)(&s, nullptr, 1); }

void KeyOf(uint8_t* save, char* out, size_t size) {
    out[0] = 0;
    const char* p = nullptr;
    uint32_t n = 0;
    if (!save || !ReadMem(reinterpret_cast<uintptr_t>(save) + S_KeyPtr, &p, 4) || !ReadMem(reinterpret_cast<uintptr_t>(save) + S_KeyLen, &n, 4) ||
        !p || n == 0 || n >= size) {
        std::snprintf(out, size, "?");
        return;
    }
    if (!ReadMem(reinterpret_cast<uintptr_t>(p), out, n)) { std::snprintf(out, size, "?"); return; }
    out[n] = 0;
}

bool PathOf(uint8_t* save, char* out, size_t size) {
    out[0] = 0;
    VcStr s{};
    GameFn<PFN_SlotPath>(kFnSlotPath)(save, nullptr, &s);
    const bool ok = s.ptr && s.len > 0 && s.len < size;
    if (ok) { std::memcpy(out, s.ptr, s.len); out[s.len] = 0; }
    FreeStr(s);
    return ok;
}

uint8_t* FindSlot(uint8_t* profile, const char* key) {
    uint8_t** b = At<uint8_t**>(profile, P_Slots);
    uint8_t** e = At<uint8_t**>(profile, P_SlotsEnd);
    if (!b || e < b || e - b > 1024) return nullptr;
    const size_t n = std::strlen(key);
    for (; b < e; ++b) {
        uint8_t* s = *b;
        if (!s) continue;
        const char* p = At<const char*>(s, S_KeyPtr);
        if (p && At<uint32_t>(s, S_KeyLen) == n && _strnicmp(p, key, n) == 0) return s;
    }
    return nullptr;
}

// the folder of the profile's files (from any of its slots), with the backslash
bool ProfileFolder(uint8_t* profile, char* out, size_t size) {
    uint8_t** b = At<uint8_t**>(profile, P_Slots);
    uint8_t** e = At<uint8_t**>(profile, P_SlotsEnd);
    if (!b || e <= b || e - b > 1024) return false;
    char path[MAX_PATH];
    for (; b < e; ++b) {
        if (!*b || !PathOf(*b, path, sizeof(path))) continue;
        char* slash = std::strrchr(path, '\\');
        if (!slash) continue;
        slash[1] = 0;
        std::snprintf(out, size, "%s", path);
        return true;
    }
    return false;
}

bool FileThere(const char* path) {
    const DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// the profile's slot `key`; made (0x0056F730, the key as its shown name) when `create` or when its file is there
uint8_t* SlotFor(const char* key, bool create, char* err, size_t errSize) {
    uint8_t* profile = Profile();
    if (!profile) { std::snprintf(err, errSize, "no profile"); return nullptr; }
    if (uint8_t* s = FindSlot(profile, key)) return s;
    if (!create) {
        char folder[MAX_PATH], file[MAX_PATH];
        if (!ProfileFolder(profile, folder, sizeof(folder))) { std::snprintf(err, errSize, "no slot '%s' and no folder of the profile", key); return nullptr; }
        std::snprintf(file, sizeof(file), "%s%s", folder, key);
        if (!FileThere(file)) { std::snprintf(err, errSize, "no slot '%s' and no file %s", key, file); return nullptr; }
    }
    VcStr k{};
    VcWStr w{};
    uint8_t* s = nullptr;
    if (MakeStr(k, key) && MakeWStr(w, key)) s = GameFn<PFN_SlotMake>(kFnSlotMake)(profile, nullptr, &w, &k);
    FreeWStr(w);
    FreeStr(k);
    if (!s) std::snprintf(err, errSize, "the slot '%s' could not be made", key);
    else Logger::Info("Coop: sync - the profile's slot '%s' made (0x0056F730).", key);
    return s;
}

// CRC-32 (IEEE) of a file, its size, and whether it starts like a save ("GSHR", version 0x30); `level` from the header
uint32_t g_crcTable[256];
bool     g_crcReady = false;
bool FileCrc(const char* path, uint32_t& size, uint32_t& crc, bool& header, uint32_t& level) {
    size = crc = level = 0;
    header = false;
    if (!g_crcReady) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            g_crcTable[i] = c;
        }
        g_crcReady = true;
    }
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    static uint8_t buf[64 * 1024];
    uint32_t c = 0xFFFFFFFFu;
    DWORD got = 0;
    bool first = true;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) {
        if (first && got >= 12) {
            header = std::memcmp(buf, "GSHR", 4) == 0 && buf[4] == 0x30 && buf[5] == 0 && buf[6] == 0 && buf[7] == 0;
            std::memcpy(&level, buf + 8, 4);
        }
        first = false;
        for (DWORD i = 0; i < got; ++i) c = g_crcTable[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
        size += got;
    }
    CloseHandle(h);
    crc = c ^ 0xFFFFFFFFu;
    return true;
}

// ---- the phase pieces ----------------------------------------------------------------------------------------------------
// [0x006C0C4C] / E+0x68 hold `tr` for the scope (§3.2: always the pair), its pointer +0x84 / +0x8C kept (a Reset of
// the load or the save writes the local [0x006C1300] there - the object's own stays canonical)
struct PairSwap {
    uint8_t* E = nullptr;
    uint8_t* tr = nullptr;
    uint8_t* prevGlobal = nullptr;
    uint8_t* prevE68 = nullptr;
    uint8_t  ptr[16] = {};
    PairSwap(uint8_t* engine, uint8_t* t) : E(engine), tr(t) {
        if (!tr) return;
        uint8_t** slot = reinterpret_cast<uint8_t**>(Coop::kAddrTranslator);
        prevGlobal = *slot;
        prevE68 = E ? At<uint8_t*>(E, E_Translator) : nullptr;
        std::memcpy(ptr, tr + TR_Pointer, 8);
        std::memcpy(ptr + 8, tr + TR_PointerPrev, 8);
        *slot = tr;
        if (E) At<uint8_t*>(E, E_Translator) = tr;
    }
    ~PairSwap() {
        if (!tr) return;
        std::memcpy(tr + TR_Pointer, ptr, 8);
        std::memcpy(tr + TR_PointerPrev, ptr + 8, 8);
        *reinterpret_cast<uint8_t**>(Coop::kAddrTranslator) = prevGlobal;
        if (E) At<uint8_t*>(E, E_Translator) = prevE68;
    }
    PairSwap(const PairSwap&) = delete;
    PairSwap& operator=(const PairSwap&) = delete;
};

// the six bytes a load gives the translator in E+0x68 (docs\coop\WP-30a.md §1.5) - from the world's to the players'
// objects and the live one (§3.5 step 4)
void ShareSixBytes(uint8_t* from) {
    if (!from) return;
    for (uint8_t* o : { Cmd::LiveObject(), Cmd::PlayerObject(0), Cmd::PlayerObject(1), Cmd::PlayerObject(2), Cmd::PlayerObject(3) }) {
        if (!o || o == from) continue;
        o[0x1A] = from[0x1A];
        o[0x28] = from[0x28];
        std::memcpy(o + 0x2A, from + 0x2A, 2);
        std::memcpy(o + 0xA2, from + 0xA2, 2);
        o[0x17] = from[0x17];
        o[0x23] = from[0x23];
    }
}

// The file's view, read by the load into E+0x4738 .. E+0x475F (camera, its copy, the clipped target, the raw target,
// the target speed, the zoom) and caught as the archive reads it (coop_hash's raw block hook, Hash::SetRawWatch) -
// before the load turns the camera into the LOCAL one (0x004C5E30 .. 0x004C5F13: + the profile's resolution / 2,
// clipped by 0x005758D0 with the engine's viewport; widescreen_patch forces that resolution to the INI's and adds its
// own bounds). The session copy is computed from it with the canonical view, the same arithmetic on every machine.
constexpr int kViewFrom = E_Camera, kViewTo = 0x4760;
uint8_t* g_watchE = nullptr;
uint8_t  g_fileView[kViewTo - kViewFrom];
uint8_t  g_fileSeen[kViewTo - kViewFrom];
void OnRawBlock(const uint8_t* p, uint32_t n) {
    if (!g_watchE || !p || n == 0) return;
    const uint8_t* lo = g_watchE + kViewFrom;
    const uint8_t* hi = g_watchE + kViewTo;
    if (p >= hi || p + n <= lo) return;
    const uint8_t* a = p < lo ? lo : p;
    const uint8_t* b = (p + n) > hi ? hi : (p + n);
    std::memcpy(g_fileView + (a - lo), a, static_cast<size_t>(b - a));
    std::memset(g_fileSeen + (a - lo), 1, static_cast<size_t>(b - a));
}
bool Seen(int off, int n) {
    for (int i = 0; i < n; ++i) if (!g_fileSeen[off - kViewFrom + i]) return false;
    return true;
}
float FileFloat(int off) { float v; std::memcpy(&v, g_fileView + (off - kViewFrom), 4); return v; }

// the canonical clip of a camera (the top left corner): the session's view 1280 x 720 at zoom 1.0 inside the map,
// truncated like the game's 0x005758D0 (_ftol) - no interface strip (the session's view has none)
void CanonClip(uint8_t* E, const float in[2], float out[2]) {
    float map[2];
    std::memcpy(map, E + 0x4730, 8);
    for (int i = 0; i < 2; ++i) {
        double v = static_cast<double>(static_cast<int>(in[i]));          // _ftol: toward zero
        const double hi = static_cast<double>(map[i]) - static_cast<double>(kCanonView[i]);
        if (v > hi) v = hi;
        if (v < 0.0) v = 0.0;
        out[i] = static_cast<float>(v);
    }
}

// the zoom gate 0x004C7C90 (+0x4768, +0x48C0 != 4, +0x4790 / 1) and the animation's surfaces: "no animation" for a
// SAVE_POINT, the local values back after it
struct GateCanon {
    uint8_t* E = nullptr;
    uint8_t a4768 = 0, a48C0 = 0, f90 = 0, f91 = 0;
    uint32_t sA = 0, sB = 0;
    bool wasAnimating = false;
    explicit GateCanon(uint8_t* engine) : E(engine) {
        if (!E) return;
        a4768 = E[E_ZoomAnim]; a48C0 = E[E_Refresh]; f90 = E[E_ZoomFlagA]; f91 = E[E_ZoomFlagB];
        std::memcpy(&sA, E + E_ZoomSurfA, 4);
        std::memcpy(&sB, E + E_ZoomSurfB, 4);
        wasAnimating = a4768 || a48C0 == 4 || f90 || f91;
        const uint32_t zero = 0;
        E[E_ZoomAnim] = 0;
        if (a48C0 == 4) E[E_Refresh] = 5;
        E[E_ZoomFlagA] = 0;
        E[E_ZoomFlagB] = 0;
        std::memcpy(E + E_ZoomSurfA, &zero, 4);
        std::memcpy(E + E_ZoomSurfB, &zero, 4);
    }
    ~GateCanon() {
        if (!E) return;
        E[E_ZoomAnim] = a4768; E[E_Refresh] = a48C0; E[E_ZoomFlagA] = f90; E[E_ZoomFlagB] = f91;
        std::memcpy(E + E_ZoomSurfA, &sA, 4);
        std::memcpy(E + E_ZoomSurfB, &sB, 4);
    }
    GateCanon(const GateCanon&) = delete;
    GateCanon& operator=(const GateCanon&) = delete;
};

void TakeH0(uint8_t* E, uint8_t* game) {
    Hash::DeepInfo d{};
    if (TestHarness::Enabled()) {
        // test: SHERWOODFIX_COOP_H0CENSUS=1 - every block of H0 into <game>\tools\out\harness\coop_sync_h0census_<load>.txt
        char v[8] = {};
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_H0CENSUS", v, sizeof(v));
        if (n > 0 && n < sizeof(v) && v[0] == '1') {
            char leaf[64];
            std::snprintf(leaf, sizeof(leaf), "coop_sync_h0census_%u.txt", g_last.serial);
            Hash::CensusNext(leaf);
        }
    }
    // G0: without S+0x184 - in place and through a new RHGame the same H0 (core and camera; the total keeps the
    // contested state, which the drawing before H0 changes and coop_contest sets canonically before the phases)
    const bool avail = Hash::DeepAvailable();
    bool ok = avail && Hash::DeepLoad(E, game, d, "H0 (WP-13: after the load)") && d.ok;
    // WP-LAN-2 (test): SHERWOODFIX_COOP_H0FAIL=1 - this machine's H0 fails on purpose (the host must abort at once)
    bool forced = false;
    if (ok && TestHarness::Enabled()) {
        char v[8] = {};
        const DWORD n = GetEnvironmentVariableA("SHERWOODFIX_COOP_H0FAIL", v, sizeof(v));
        if (n > 0 && n < sizeof(v) && v[0] == '1') { ok = false; forced = true; }
    }
    g_last.h0Tried = true;
    if (ok) g_last.h0Why[0] = 0;
    else std::snprintf(g_last.h0Why, sizeof(g_last.h0Why), "%s", forced ? "TEST: H0FAIL" :
                       (!Coop::WorkDir()[0] ? Lang::T("BRAK FOLDERU ROBOCZEGO CO-OP", "NO CO-OP WORK FOLDER") :
                       (!avail ? Lang::T("HASZ PELNY NIEDOSTEPNY", "FULL HASH NOT AVAILABLE") : Lang::T("HASZ PELNY NIEUDANY", "FULL HASH FAILED"))));
    if (!ok) Logger::Warn("Coop: sync - H0 of load %u failed: %s (work folder '%s').", g_last.serial, g_last.h0Why, Coop::WorkDir());
    g_last.h0Valid = ok;
    g_last.h0Total = ok ? d.total : 0;
    g_last.h0Core = ok ? d.core : 0;
    g_last.h0Camera = ok ? d.camera : 0;
    g_last.h0Tick = Cmd::LevelTick();
    if (ok) ++g_n.h0; else ++g_n.h0Failed;
    Cam::SessionView sv{};
    Cam::Session(sv);
    Logger::Info("Coop: sync - H0 of load %u ('%s'): total %016llX core %016llX camera %016llX (session camera %.1f,%.1f) before level tick %u, "
                 "%.1f ms%s.", g_last.serial, g_last.file, static_cast<unsigned long long>(g_last.h0Total), static_cast<unsigned long long>(g_last.h0Core),
                 static_cast<unsigned long long>(g_last.h0Camera), sv.camera[0], sv.camera[1], g_last.h0Tick, d.ms, ok ? "" : " - NOT taken");
    FileLine("H0 load=%u file=%s total=%016llX core=%016llX camera=%016llX scam=%.1f,%.1f holdrand=%08X ms=%.1f ok=%d", g_last.serial, g_last.file,
             static_cast<unsigned long long>(g_last.h0Total), static_cast<unsigned long long>(g_last.h0Core),
             static_cast<unsigned long long>(g_last.h0Camera), sv.camera[0], sv.camera[1], Det::SharedState(), d.ms, ok ? 1 : 0);
}

// ---- the hooks -------------------------------------------------------------------------------------------------------
uint8_t DoLoad(uint8_t* game, void* edx, uint32_t level, uint8_t* save, uint32_t isSave) {
    uint8_t* E = Engine();
    char key[64], path[MAX_PATH];
    KeyOf(save, key, sizeof(key));
    if (!PathOf(save, path, sizeof(path))) path[0] = 0;
    uint32_t size = 0, crc = 0, fileLevel = 0;
    bool header = false;
    FileCrc(path, size, crc, header, fileLevel);
    const bool mine = save == g_myLoad;
    if (mine) g_myLoad = nullptr;
    if (!Cmd::LevelActive() || !E || !Cmd::WorldObject()) {
        ++g_n.loadsNoLevel;
        Note(g_notes, 20, "a load of '%s' without the co-op level objects - as the game does.", key);
        return o_SaveLoad(game, edx, level, save, isSave);
    }
    const bool inPlace = g_lastPassGame == game;
    uint8_t* world = Cmd::WorldObject();
    if (inPlace) Cam::BeforeLoad();
    // WP-22: the local zoom before the load (the file brings the saver's E+0x475C, not its index E+0x4898) - and whether
    // a zoom animation runs now (then the zoom is left as the load makes it)
    float zoomBefore = 0.0f;
    std::memcpy(&zoomBefore, E + E_Zoom, 4);
    const bool zoomAnim = E[E_ZoomAnim] || E[E_Refresh] == 3 || E[E_Refresh] == 4 || E[E_ZoomFlagA] || E[E_ZoomFlagB];
    const LARGE_INTEGER t0 = [] { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q; }();
    uint8_t r = 0;
    uint32_t seedBefore = 0;
    std::memset(g_fileSeen, 0, sizeof(g_fileSeen));
    {
        // WP-31a: the world's view (every player's selection linked: the load clears the list and frees its nodes), after
        // the load the player views anew - every selected hero nobody's, every F the file's; the live view back at the end
        View::Scope worldView(E, View::kWorld);
        ContextScope context(Ctx::Load);
        Det::PhaseEnter(Ctx::Load);
        seedBefore = Det::SharedState();
        Det::SetSessionSeed(crc);                 // the shared generator from the file (§3.5 step 4)
        {
            PairSwap pair(E, world);              // the world's translator, its pointer kept
            g_watchE = E;
            Hash::SetRawWatch(&OnRawBlock);       // the file's view, as the archive reads it
            ++g_loadDepth;
            g_inMine = mine;
            r = o_SaveLoad(game, edx, level, save, isSave);
            g_inMine = false;
            --g_loadDepth;
            Hash::SetRawWatch(nullptr);
            g_watchE = nullptr;
        }
        Det::PhaseLeave(Ctx::Load);
        View::PlayersReset(E, mine ? "co load / SYNC" : "a load of the game");
    }
    ShareSixBytes(world);
    // the session camera from the file's bytes (canonical view), the local one as the game's load made it
    float localCam[2], localTarget[2], sessionCam[2], sessionTarget[2];
    std::memcpy(localCam, E + E_Camera, 8);
    std::memcpy(localTarget, E + 0x4748, 8);
    std::memcpy(sessionCam, localCam, 8);
    std::memcpy(sessionTarget, localTarget, 8);
    const bool fromFile = r != 0 && Seen(E_Camera, 8);
    if (fromFile) {
        const float fileCam[2] = { FileFloat(E_Camera), FileFloat(E_Camera + 4) };
        CanonClip(E, fileCam, sessionCam);
        if (Seen(0x4748, 4) && Seen(0x4750, 8) && FileFloat(0x4748) != -1.0f) {
            // the target: the raw point is a centre (0x004C5EF4: 0x005758D0 takes away half the view)
            const float raw[2] = { FileFloat(0x4750) - kCanonView[0] * 0.5f, FileFloat(0x4750 + 4) - kCanonView[1] * 0.5f };
            CanonClip(E, raw, sessionTarget);
        }
        std::memcpy(E + E_Camera, sessionCam, 8);
        std::memcpy(E + 0x4748, sessionTarget, 8);
    } else {
        Note(g_notes, 10, "load of '%s': the file's camera was not seen (raw block watch %s) - the session copy from the engine (local view).",
             key, Hash::DeepAvailable() ? "on" : "NOT available");
    }
    // WP-22 (A2.4): in place the player's zoom comes back BEFORE his camera (Cam clips it with the zoom) - E+0x475C only (the index E+0x4898 is the
    // player's already; a request through the target E+0x4764 broke it - WP-11c §7 item 3). The session's view is its
    // own canonical block (coop_cam), so this is drawing only.
    float zoomAfter = 0.0f;
    std::memcpy(&zoomAfter, E + E_Zoom, 4);
    if (inPlace && r != 0 && zoomAfter != zoomBefore && zoomBefore > 0.0f) {
        if (!zoomAnim) {
            std::memcpy(E + E_Zoom, &zoomBefore, 4);
            ++g_n.zoomBack;
            Note(g_notes, 20, "load in place: the local zoom %.2f back (the file had %.2f).", zoomBefore, zoomAfter);
            zoomAfter = zoomBefore;
        } else {
            ++g_n.zoomKept;
            Note(g_notes, 20, "load in place during a zoom animation: the file's zoom %.2f kept (the player had %.2f).", zoomAfter, zoomBefore);
        }
    }
    const bool camOn = Cam::SessionOn();
    Cam::AfterLoad(inPlace, mine ? "co load (WP-13)" : "a load of the game (WP-13)");
    // the local view: in place Cam put the player's camera back; a new level (or the session camera off) keeps the
    // camera the game's load computed
    if (!inPlace || !camOn) std::memcpy(E + E_Camera, localCam, 8);
    else std::memcpy(localCam, E + E_Camera, 8);
    std::memcpy(E + 0x4748, localTarget, 8);
    View::RebuildDrawList("after the load (WP-13)");
    Det::VolatileSnapshot("after the load (WP-13)");
    LARGE_INTEGER t1, fq;
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&fq);
    const float ms = static_cast<float>(t1.QuadPart - t0.QuadPart) * 1000.0f / static_cast<float>(fq.QuadPart);
    ++g_n.loads;
    if (inPlace) ++g_n.loadsInPlace;
    if (mine) ++g_n.loadsMine;
    g_last = LoadInfo{};
    g_last.serial = g_n.loads;
    std::snprintf(g_last.file, sizeof(g_last.file), "%s", key);
    g_last.size = size;
    g_last.crc = crc;
    g_last.inPlace = inPlace;
    g_last.mine = mine;
    std::memcpy(g_last.sessionCam, sessionCam, 8);
    std::memcpy(g_last.localCam, localCam, 8);
    std::snprintf(g_last.path, sizeof(g_last.path), "%s", path);
    g_last.level = fileLevel;
    g_last.ok = r != 0;
    g_last.zoomBefore = zoomBefore;
    g_last.zoomAfter = zoomAfter;
    g_last.doneMs = static_cast<double>(t1.QuadPart) * 1000.0 / static_cast<double>(fq.QuadPart);
    g_h0Pending = r != 0;
    g_h0Game = game;
    Lock::NoteLoad(g_last.serial, mine && !_stricmp(key, kSyncSlot));   // WP-32: the SYNC save's table belongs to this load or none
    if (mine && g_myLoadHold) { g_hold = true; g_myLoadHold = false; }
    const uint8_t postInit = game[G_PostInitDone];
    Logger::Info("Coop: sync - load %u: '%s' (%s, %u bytes, CRC %08X, header %s, level %08X) %s%s -> %u: shared generator %08X -> CRC -> %08X "
                 "after the file's seed; session camera %.1f,%.1f, local %.1f,%.1f; PostInitialize %s; %.1f ms.", g_last.serial, key, path, size,
                 crc, header ? "GSHR 0x30" : "NOT a save's", fileLevel, inPlace ? "in place" : "into a new RHGame", mine ? " (co load)" : "", r,
                 seedBefore, Det::SharedState(), sessionCam[0], sessionCam[1], localCam[0], localCam[1], postInit ? "done in the file" : "to come",
                 ms);
    FileLine("load %u file=%s size=%u crc=%08X header=%d level=%08X how=%s mine=%d ok=%u holdrand=%08X scam=%.1f,%.1f local=%.1f,%.1f postinit=%s "
             "zoom=%.2f->%.2f ms=%.1f", g_last.serial, key, size, crc, header ? 1 : 0, fileLevel, inPlace ? "inplace" : "newgame", mine ? 1 : 0, r,
             Det::SharedState(), sessionCam[0], sessionCam[1], localCam[0], localCam[1], postInit ? "done" : "pending", zoomBefore, zoomAfter, ms);
    return r;
}

uint8_t DoSave(uint8_t* game, void* edx, uint32_t level, uint8_t* save, uint32_t isSave, uintptr_t from) {
    if (g_spActive) {
        // a SAVE_POINT: the context, the world's translator and the gate's fields are this module's already
        return o_SaveLoad(game, edx, level, save, isSave);
    }
    char key[64];
    KeyOf(save, key, sizeof(key));
    if (from == kRetMenuSave) {
        // WP-40: "Save" of the Esc menu (0x00512310, state 8) - in a session the host's becomes C_SAVE_NAMED, a client's is
        // refused (coop_modal); outside a session as the game does
        const int how = Modal::MenuSave(key);
        if (how == Modal::kMenuSaveQueued) { FileLine("save-menu-queued file=%s", key); return 1; }
        if (how == Modal::kMenuSaveRefused) { FileLine("save-menu-refused file=%s", key); return 0; }
    }
    ++g_n.foreignSaves;
    Note(g_notes, 40, "a save of the game outside SAVE_POINT: '%s' from %08X (%s context) - as the game does (in a session WP-41 / WP-60).", key,
         static_cast<unsigned>(from), Context() == Ctx::Live ? "live" : "a phase's");
    FileLine("save-foreign file=%s", key);
    View::Scope worldView(Engine(), View::kWorld);   // WP-31a: the session's selection (the union) and the world's F into the file
    return o_SaveLoad(game, edx, level, save, isSave);
}

uint8_t __fastcall Hook_SaveLoad(uint8_t* game, void* edx, uint32_t level, uint8_t* save, uint32_t isSave) {
    if (!OnMainThread() || !game || !save || !g_fnOk) return o_SaveLoad(game, edx, level, save, isSave);
    if ((isSave & 0xFF) != 0) return DoSave(game, edx, level, save, isSave, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    return DoLoad(game, edx, level, save, isSave);
}

void __fastcall Hook_Continue(uint8_t* game, void* edx, uint8_t* save) {
    if (g_inMine && OnMainThread()) {
        ++g_n.continueSkipped;
        char key[64];
        KeyOf(save, key, sizeof(key));
        Note(g_notes, 40, "'%s' is this module's file - not copied onto the profile's Continue (and Profiles not written).", key);
        FileLine("continue-kept file=%s", key);
        return;
    }
    o_Continue(game, edx, save);
}

void __fastcall Hook_PostInit(uint8_t* script, void* edx) {
    uint8_t* E = Engine();
    if (!OnMainThread() || !E || !Cmd::LevelActive() || !Cmd::WorldObject() || !g_fnOk) {
        o_PostInit(script, edx);
        return;
    }
    {
        // WP-41: the host's SYNC goes BEFORE PostInitialize, so every machine runs it and sees its windows - a load of this
        // RHGame (H0 still to come): its file is offered now; a level that began without a load: its SYNC's save and load in
        // place first ([pGame+0x58] back to 0 - Run calls PostInitialize again after that load)
        uint8_t* game = Game();
        const bool fresh = g_h0Pending && g_h0Game == game;
        if (game && !Session::PostInitFirst(fresh)) {
            game[G_PostInitDone] = 0;
            FileLine("postinit-deferred level-tick=%u", Cmd::LevelTick());
            return;
        }
    }
    ++g_n.postInits;
    const uint64_t shared0 = Det::Counters().shared[3];
    {
        View::Scope worldView(E, View::kWorld);   // WP-31a: the union and the world's F for the phase
        ContextScope context(Ctx::PostInit);
        Det::PhaseEnter(Ctx::PostInit);
        {
            PairSwap pair(E, Cmd::WorldObject());
            Cam::PhaseEnter(Ctx::PostInit);
            o_PostInit(script, edx);
            Cam::PhaseLeave(Ctx::PostInit);
        }
        Det::PhaseLeave(Ctx::PostInit);
    }
    View::RebuildDrawList("after PostInitialize (WP-13)");
    Det::VolatileSnapshot("after PostInitialize (WP-13)");
    const uint64_t draws = Det::Counters().shared[3] - shared0;
    Logger::Info("Coop: sync - PostInitialize of the level script ran as a phase (PostInit, the world's translator): %llu shared rand(), "
                 "holdrand %08X after it.", static_cast<unsigned long long>(draws), Det::SharedState());
    FileLine("postinit draws=%llu holdrand=%08X", static_cast<unsigned long long>(draws), Det::SharedState());
}

void* __fastcall Hook_MenuCtor(uint8_t* menu, void* edx, void* wm) {
    void* r = o_MenuCtor(menu, edx, wm);
    if (OnMainThread() && menu) {
        g_menu = menu;
        g_menuVtbl = At<uint32_t>(menu, 0);
        // the window manager's count of modal dialogs before the menu's own (0x0053BB80 -> 0x0053C650 adds it,
        // 0x0053C390 loops while the count is the one it started with)
        g_menuDepth0 = 0xFFFFFFFFu;
        uint8_t* w = static_cast<uint8_t*>(wm);
        if (w) ReadMem(reinterpret_cast<uintptr_t>(w) + WM_Top, &g_menuDepth0, 4);
        g_lastPassGame = nullptr;             // between levels
        ++g_n.menus;
    }
    return r;
}

// the level script's Initialize at the start of Run: in the phase "loading" when this Run loads a file (state 7) -
// seeded from that file like the load itself (in the camp it draws rand(), docs\coop\WP-30c.md §7)
void __fastcall Hook_Init(uint8_t* E, void* edx) {
    uint8_t* game = Game();
    // the start of a Run (its only caller, 0x0050F855): no pass of this RHGame yet - a load into it is not "in place"
    // (a new RHGame can sit where the last one was)
    if (OnMainThread()) g_lastPassGame = nullptr;
    if (!OnMainThread() || !g_fnOk || !game || !E || !Cmd::LevelActive() || !Cmd::WorldObject() || At<int32_t>(game, G_State) != 7 ||
        !At<uint8_t*>(game, G_Save)) {
        o_Init(E, edx);
        return;
    }
    uint8_t* save = At<uint8_t*>(game, G_Save);
    char key[64], path[MAX_PATH];
    KeyOf(save, key, sizeof(key));
    if (!PathOf(save, path, sizeof(path))) path[0] = 0;
    uint32_t size = 0, crc = 0, fileLevel = 0;
    bool header = false;
    FileCrc(path, size, crc, header, fileLevel);
    ++g_n.inits;
    const uint64_t shared0 = Det::Counters().shared[2];
    {
        View::Scope worldView(E, View::kWorld);   // WP-31a
        ContextScope context(Ctx::Load);
        Det::PhaseEnter(Ctx::Load);
        Det::SetSessionSeed(crc);
        {
            PairSwap pair(E, Cmd::WorldObject());
            o_Init(E, edx);
        }
        Det::PhaseLeave(Ctx::Load);
    }
    const uint64_t draws = Det::Counters().shared[2] - shared0;
    Logger::Info("Coop: sync - the level script's Initialize before the load of '%s' (CRC %08X) ran in the phase \"loading\": %llu shared "
                 "rand(), holdrand %08X after it.", key, crc, static_cast<unsigned long long>(draws), Det::SharedState());
    FileLine("initialize file=%s crc=%08X draws=%llu holdrand=%08X", key, crc, static_cast<unsigned long long>(draws), Det::SharedState());
}

// the message 1001 Run sends the camp's script right after a load (0x0050FD3C .. 0x0050FD58): in the phase "loading"
uint32_t __cdecl Hook_Msg(uint32_t a, uint32_t msg) {
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    // WP-61: the camp's icon "Wybierz druzyne" - CAMP_ACTION(SEND) of the local player (coop_cmd), never the script here alone
    if (ret == kRetMsgCampIcon && msg == 1000 && Cmd::CampIcon()) return 0;
    uint8_t* E = Engine();
    if (ret != kRetMsgAfterLoad || !OnMainThread() || !g_fnOk || !E || !Cmd::LevelActive() || !Cmd::WorldObject()) return o_Msg(a, msg);
    ++g_n.msgs1001;
    const uint64_t shared0 = Det::Counters().shared[2];
    uint32_t r;
    {
        View::Scope worldView(E, View::kWorld);   // WP-31a
        ContextScope context(Ctx::Load);
        Det::PhaseEnter(Ctx::Load);
        {
            PairSwap pair(E, Cmd::WorldObject());
            r = o_Msg(a, msg);
        }
        Det::PhaseLeave(Ctx::Load);
    }
    View::RebuildDrawList("after the message 1001 (WP-13)");
    Det::VolatileSnapshot("after the message 1001 (WP-13)");
    const uint64_t draws = Det::Counters().shared[2] - shared0;
    Logger::Info("Coop: sync - the camp's message %u after the load ran in the phase \"loading\": %llu shared rand(), holdrand %08X after it.", msg,
                 static_cast<unsigned long long>(draws), Det::SharedState());
    FileLine("message=%u draws=%llu holdrand=%08X", msg, static_cast<unsigned long long>(draws), Det::SharedState());
    return r;
}

// WP-22: the profiles' save while the session's fields are in the profile - the profile's OWN values go into the file
// (Profiles of the co-op folder never holds what a SYNC put in), the session's are back right after the write
void __fastcall Hook_ProfSave(void* mgr, void* edx) {
    uint8_t* prof = (OnMainThread() && g_own.valid && !g_profRaw) ? Profile() : nullptr;
    if (!prof || prof != g_own.profile) {
        o_ProfSave(mgr, edx);
        return;
    }
    const uint32_t s1C = At<uint32_t>(prof, P_Difficulty);
    const uint8_t s51 = prof[P_Look51], s53 = prof[P_Marks53];
    At<uint32_t>(prof, P_Difficulty) = g_own.v1C;
    prof[P_Look51] = g_own.v51;
    prof[P_Marks53] = g_own.v53;
    o_ProfSave(mgr, edx);
    At<uint32_t>(prof, P_Difficulty) = s1C;
    prof[P_Look51] = s51;
    prof[P_Marks53] = s53;
    ++g_n.profSwaps;
    Note(g_notes, 20, "the profiles' save from %08X while the session's fields are in: written with the profile's own 1C=%u 51=%u 53=%u, the "
         "session's 1C=%u 51=%u 53=%u back after it.", static_cast<unsigned>(reinterpret_cast<uintptr_t>(_ReturnAddress())), g_own.v1C, g_own.v51,
         g_own.v53, s1C, s51, s53);
    FileLine("profiles-save own=%u/%u/%u session=%u/%u/%u", g_own.v1C, g_own.v51, g_own.v53, s1C, s51, s53);
}

// ---- tick stages, the pass, the pulse ----------------------------------------------------------------------------------
// 250: the gate - co load ... hold, and PostInitialize still to come (§3.5 step 5); H0 when it opens after a load
bool StageGate(Tick::Info& t) {
    if (!t.game || !t.engine || !Cmd::LevelActive()) return true;
    if (InterlockedExchange(&g_goReq, 0) && g_hold) {
        g_hold = false;
        Logger::Info("Coop: sync - co go: the held tick runs (level tick %u).", Cmd::LevelTick());
        FileLine("go");
    }
    if (g_hold) { ++g_n.heldHold; return false; }
    if (*reinterpret_cast<const uint8_t*>(kAddrScriptsOn) && t.game[G_PostInitDone] == 0) {
        ++g_n.heldPostInit;
        if (g_postInitNoted != t.game) {
            g_postInitNoted = t.game;
            Logger::Info("Coop: sync - level tick %u held: the level script's PostInitialize is still to come (it runs after this pass's frame, "
                         "before tick 0 - §3.5 step 5).", Cmd::LevelTick());
        }
        return false;
    }
    if (g_h0Pending && g_h0Game == t.game) {
        g_h0Pending = false;
        TakeH0(t.engine, t.game);
    }
    return true;
}

// 400 (before coop_cmd's): a "co save" request whose tick came
bool StageSave(Tick::Info& t) {
    if (!g_saveReq || !t.game || !t.engine || !Cmd::LevelActive()) return true;
    uint32_t st = 0;
    const bool sess = Hash::Session(nullptr, 0, nullptr, 0, &st);
    if (g_saveAt >= 0 && sess && st < static_cast<uint32_t>(g_saveAt)) return true;
    const uint8_t path = *reinterpret_cast<const volatile uint8_t*>(kAddrPathState);
    if (g_savePath && path != 3) return true;
    char key[64];
    std::snprintf(key, sizeof(key), "%s", g_saveKey);
    InterlockedExchange(&g_saveReq, 0);
    g_lastSave.sessionTick = sess ? st : 0xFFFFFFFFu;
    g_lastSave.path = path;
    SavePoint(key, Cmd::LevelTick(), 0);
    return true;
}

// the end of every loop pass: the level that runs; a "co load" in a level becomes state 7
void OnPass(void* pGame) {
    uint8_t* game = static_cast<uint8_t*>(pGame);
    g_lastPassGame = game;
    g_menu = nullptr;                         // a level runs: the main menu is gone
    // WP-22: the host's SYNC from the state now - SAVE "CoopSync", then its load in place (below, in this pass)
    if (g_resyncReq && game && Cmd::LevelActive() && At<int32_t>(game, G_State) == 0) {
        InterlockedExchange(&g_resyncReq, 0);
        if (g_loadReq) {
            ++g_n.resyncFails;
            Logger::Warn("Coop: sync - the SYNC's save not made: a load ('%s') waits already - it is the SYNC's state.", g_loadKey);
        } else if (!SavePoint(kSyncSlot, Cmd::LevelTick(), 0)) {
            ++g_n.resyncFails;
            Logger::Error("Coop: sync - the SYNC's save '%s' failed at level tick %u - no SYNC.", kSyncSlot, Cmd::LevelTick());
            FileLine("resync-failed tick=%u", Cmd::LevelTick());
        } else {
            ++g_n.resyncs;
            std::snprintf(g_loadKey, sizeof(g_loadKey), "%s", kSyncSlot);
            g_loadReqHold = false;
            InterlockedExchange(&g_loadReq, 1);
            FileLine("resync-save tick=%u", Cmd::LevelTick());
        }
    }
    if (!g_loadReq || !game || !Cmd::LevelActive() || At<int32_t>(game, G_State) != 0) return;
    char err[160] = {};
    uint8_t* save = SlotFor(g_loadKey, false, err, sizeof(err));
    InterlockedExchange(&g_loadReq, 0);
    if (!save) {
        ++g_n.refused;
        Logger::Warn("Coop: sync - co load '%s' in the level: %s.", g_loadKey, err);
        FileLine("load-refused file=%s why=%s", g_loadKey, err);
        return;
    }
    GameFn<PFN_SlotRead>(kFnSlotRead)(save, nullptr);
    g_myLoad = save;
    g_myLoadHold = g_loadReqHold;
    At<uint8_t*>(game, G_Save) = save;
    At<int32_t>(game, G_State) = 7;          // Run loads it at the start of the next pass (in place, or a new RHGame)
    ++g_n.levelLoads;
    Logger::Info("Coop: sync - co load '%s': state 7 at the end of the pass (level tick %u, its level %08X, now %08X)%s.", g_loadKey,
                 Cmd::LevelTick(), At<uint32_t>(save, S_Level), LevelNow(), g_myLoadHold ? ", the tick held after it" : "");
    FileLine("load-request file=%s where=level level=%08X now=%08X hold=%d", g_loadKey, At<uint32_t>(save, S_Level), LevelNow(), g_myLoadHold ? 1 : 0);
}

// the pulse: a "co load" while the main menu is the dialog on top - its own "load" result, as its button sets it
// (0x0052ED80 .. 0x0052EDC9: [menu+0xA44] = 7, [menu+0xA48] = save, [menu+0xA40] = 3, 0x00544B30)
void ProfileSaveNow() {
    InterlockedExchange(&g_profSaveReq, 0);
    g_profRaw = g_profSaveRaw;
    GameFn<PFN_ProfSave>(kAddrProfSave)(reinterpret_cast<void*>(kAddrProfileMgr), nullptr);   // through the hook
    g_profRaw = false;
    ++g_n.profSaves;
    char from[MAX_PATH], to[MAX_PATH];
    std::snprintf(from, sizeof(from), "%s\\Profiles", SaveRoot::Active() ? SaveRoot::Root() : "Data\\Savegame");
    std::snprintf(to, sizeof(to), "%scoop_profiles_%s.bin", Coop::TestDir(), g_profSaveTag);
    const bool copied = CopyFileA(from, to, FALSE) != 0;
    Logger::Info("Coop: sync - TEST: the profiles saved now (co profile save %s%s) -> %s copied %s.", g_profSaveTag, g_profSaveRaw ? " raw" : "", from,
                 copied ? "ok" : "FAILED");
    FileLine("profiles-test tag=%s raw=%d copied=%d", g_profSaveTag, g_profSaveRaw ? 1 : 0, copied ? 1 : 0);
}

void Pulse() {
    if (g_profSaveReq && OnMainThread()) ProfileSaveNow();
    if (!g_loadReq) return;
    uint8_t* m = g_menu;
    if (!m || Cmd::LevelActive()) return;
    uint32_t vt = 0, result = 1, depth = 0;
    uint8_t* wm = nullptr;
    if (!ReadMem(reinterpret_cast<uintptr_t>(m), &vt, 4) || vt != g_menuVtbl || !ReadMem(reinterpret_cast<uintptr_t>(m) + M_Wm, &wm, 4) || !wm ||
        !ReadMem(reinterpret_cast<uintptr_t>(wm) + WM_Top, &depth, 4) || !ReadMem(reinterpret_cast<uintptr_t>(m) + M_Result, &result, 4)) {
        return;
    }
    g_menuDepthSeen = depth;
    // the menu's own loop is the innermost (not its load screen or options above it), nothing chosen yet
    if (depth != g_menuDepth0 + 1 || result != 0) return;
    char err[160] = {};
    uint8_t* save = SlotFor(g_loadKey, false, err, sizeof(err));
    InterlockedExchange(&g_loadReq, 0);
    if (!save) {
        ++g_n.refused;
        Logger::Warn("Coop: sync - co load '%s' from the main menu: %s.", g_loadKey, err);
        FileLine("load-refused file=%s why=%s", g_loadKey, err);
        return;
    }
    GameFn<PFN_SlotRead>(kFnSlotRead)(save, nullptr);
    if (At<uint32_t>(save, S_Level) == 0xFFFFFFFFu) {
        ++g_n.refused;
        Logger::Warn("Coop: sync - co load '%s' from the main menu: the file's header gave no level - refused.", g_loadKey);
        FileLine("load-refused file=%s why=no-level", g_loadKey);
        return;
    }
    g_myLoad = save;
    g_myLoadHold = g_loadReqHold;
    At<int32_t>(m, M_State) = 7;
    At<uint8_t*>(m, M_Save) = save;
    At<int32_t>(m, M_Result) = 3;
    g_menu = nullptr;
    ++g_n.menuLoads;
    Logger::Info("Coop: sync - co load '%s' from the main menu: its \"load\" result set (level %08X), the menu ends - no click.", g_loadKey,
                 At<uint32_t>(save, S_Level));
    FileLine("load-request file=%s where=menu level=%08X hold=%d", g_loadKey, At<uint32_t>(save, S_Level), g_myLoadHold ? 1 : 0);
    GameFn<PFN_MenuEnd>(kFnMenuEnd)(m, nullptr);
}

// WP-LAN-1: the main menu's object is alive (its vtable still the one its constructor left) and no level runs
bool MenuAlive() {
    uint8_t* m = g_menu;
    uint32_t vt = 0;
    return m && !Cmd::LevelActive() && ReadMem(reinterpret_cast<uintptr_t>(m), &vt, 4) && vt == g_menuVtbl;
}

// ---- profile fields --------------------------------------------------------------------------------------------------------
bool ParseFields(const char* s, ProfileFields& f) {
    f = ProfileFields{};
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s", s);
    char* save = nullptr;
    bool any = false;
    for (char* tok = strtok_s(buf, " ", &save); tok; tok = strtok_s(nullptr, " ", &save)) {
        unsigned v = 0;
        if (std::sscanf(tok, "1C=%u", &v) == 1 || std::sscanf(tok, "1c=%u", &v) == 1) { f.has1C = true; f.v1C = v; any = true; }
        else if (std::sscanf(tok, "51=%u", &v) == 1) { f.has51 = true; f.v51 = static_cast<uint8_t>(v); any = true; }
        else if (std::sscanf(tok, "53=%u", &v) == 1) { f.has53 = true; f.v53 = static_cast<uint8_t>(v); any = true; }
        else return false;
    }
    return any;
}

void WriteFields(uint8_t* prof, const ProfileFields& f) {
    if (f.has1C) At<uint32_t>(prof, P_Difficulty) = f.v1C;
    if (f.has51) prof[P_Look51] = f.v51;
    if (f.has53) prof[P_Marks53] = f.v53;
}

// ---- verbs (harness thread) ----------------------------------------------------------------------------------------------
bool ValidKey(const char* s) {
    if (!s[0] || std::strlen(s) > 32) return false;
    for (const char* p = s; *p; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')) return false;
    }
    return true;
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (!std::strcmp(verb, "synchelp")) {
        std::snprintf(out, size, "ok co save NAME [T | path [T]] | co load NAME [hold] | co go | co sync | co profile [insert 1C=N 53=N 51=N | "
                                 "restore | own 1C=N 53=N 51=N] | co saveroot ; file <game>\\coop\\coop_sync.txt");
        return true;
    }
    if (!std::strcmp(verb, "saveroot")) { SaveRoot::Describe(out, size); return true; }
    if (!std::strcmp(verb, "sync")) { Describe(out, size); return true; }
    if (!std::strcmp(verb, "go")) {
        InterlockedExchange(&g_goReq, 1);
        std::snprintf(out, size, "ok the held tick runs at the next attempt (hold=%d)", g_hold ? 1 : 0);
        return true;
    }
    if (!std::strcmp(verb, "save")) {
        char key[64] = {}, a2[32] = {}, a3[32] = {};
        const int n = std::sscanf(args, "%63s %31s %31s", key, a2, a3);
        if (n < 1 || !ValidKey(key)) { std::snprintf(out, size, "err usage: co save NAME [T | path [T]] (NAME: letters, digits, _ -)"); return true; }
        if (!Cmd::LevelActive()) { std::snprintf(out, size, "err no level runs"); return true; }
        bool path = false;
        int at = -1;
        if (n >= 2) {
            if (!std::strcmp(a2, "path")) { path = true; if (n >= 3) at = std::atoi(a3); }
            else at = std::atoi(a2);
        }
        std::snprintf(g_saveKey, sizeof(g_saveKey), "%s", key);
        g_saveAt = at;
        g_savePath = path;
        InterlockedExchange(&g_saveReq, 1);
        std::snprintf(out, size, "ok SAVE_POINT '%s' armed: %s%s", key, at >= 0 ? "at session tick " : "at the next tick", path ? " with a path result waiting" : "");
        if (at >= 0) {
            const size_t len = std::strlen(out);
            std::snprintf(out + len, size - len, " (%d)", at);
        }
        return true;
    }
    if (!std::strcmp(verb, "load")) {
        char key[64] = {}, a2[16] = {};
        const int n = std::sscanf(args, "%63s %15s", key, a2);
        if (n < 1 || !ValidKey(key)) { std::snprintf(out, size, "err usage: co load NAME [hold]"); return true; }
        if (g_loadReq) { std::snprintf(out, size, "err a load is already waiting ('%s')", g_loadKey); return true; }
        std::snprintf(g_loadKey, sizeof(g_loadKey), "%s", key);
        g_loadReqHold = n >= 2 && !std::strcmp(a2, "hold");
        InterlockedExchange(&g_loadReq, 1);
        std::snprintf(out, size, "ok load '%s' requested (%s)%s", key, Cmd::LevelActive() ? "in the level: at the end of the next loop pass" :
                      "the main menu's load result, when the menu is up", g_loadReqHold ? "; the tick held after it until co go" : "");
        return true;
    }
    if (!std::strcmp(verb, "profile")) {
        char sub[16] = {};
        int used = 0;
        std::sscanf(args, "%15s%n", sub, &used);
        uint8_t* prof = Profile();
        if (!prof) { std::snprintf(out, size, "err no profile"); return true; }
        if (!std::strcmp(sub, "save")) {
            // WP-22 (test): the profiles' save now, on the game thread (the pulse), its file copied for the comparison
            char tag[32] = {}, raw[8] = {};
            if (std::sscanf(args + used, "%31s %7s", tag, raw) < 1 || !ValidKey(tag)) {
                std::snprintf(out, size, "err usage: co profile save TAG [raw]");
                return true;
            }
            std::snprintf(g_profSaveTag, sizeof(g_profSaveTag), "%s", tag);
            g_profSaveRaw = !std::strcmp(raw, "raw");
            InterlockedExchange(&g_profSaveReq, 1);
            std::snprintf(out, size, "ok the profiles' save at the next pulse%s -> <test folder>\\coop_profiles_%s.bin; in memory 1C=%u 51=%u 53=%u "
                          "(session's values %s)", g_profSaveRaw ? " (raw: no swap)" : "", tag, At<uint32_t>(prof, P_Difficulty), prof[P_Look51],
                          prof[P_Marks53], g_own.valid ? "IN" : "not in");
            return true;
        }
        if (!std::strcmp(sub, "insert") || !std::strcmp(sub, "own")) {
            ProfileFields f{};
            if (!ParseFields(args + used, f)) { std::snprintf(out, size, "err usage: co profile %s 1C=N 53=N 51=N (one or more)", sub); return true; }
            if (sub[0] == 'i') {
                InsertProfile(f);
            } else {
                if (g_own.valid) { std::snprintf(out, size, "err the session's values are in - co profile restore first"); return true; }
                WriteFields(prof, f);
                Logger::Warn("Coop: sync - TEST: the profile's own values changed (co profile own): 1C=%u 51=%u 53=%u.", At<uint32_t>(prof, P_Difficulty),
                             prof[P_Look51], prof[P_Marks53]);
            }
        } else if (!std::strcmp(sub, "restore")) {
            RestoreProfile();
        } else if (sub[0]) {
            std::snprintf(out, size, "err usage: co profile [insert 1C=N 53=N 51=N | restore | own 1C=N 53=N 51=N]");
            return true;
        }
        std::snprintf(out, size, "ok profile %p: 1C=%u 51=%u 53=%u; the session's values %s (own 1C=%u 51=%u 53=%u)", static_cast<void*>(prof),
                      At<uint32_t>(prof, P_Difficulty), prof[P_Look51], prof[P_Marks53], g_own.valid ? "IN" : "not in", g_own.v1C, g_own.v51, g_own.v53);
        return true;
    }
    return false;
}
} // namespace

// ---- public ------------------------------------------------------------------------------------------------------------------
bool MenuSaveTest(const char* key, char* err, size_t errSize) {
    uint8_t* game = Game();
    if (!g_installed || !g_fnOk || !OnMainThread() || !game || !Cmd::LevelActive()) {
        std::snprintf(err, errSize, "no level, or the module's calls not recognised");
        return false;
    }
    uint8_t* save = SlotFor(key, true, err, errSize);
    if (!save) return false;
    return DoSave(game, nullptr, LevelNow(), save, 1, kRetMenuSave) != 0;
}

bool SavePoint(const char* name, uint32_t tick, int player) {
    uint8_t* E = Engine();
    uint8_t* game = Game();
    uint8_t* world = Cmd::WorldObject();
    if (!g_installed || !g_fnOk || !OnMainThread() || !E || !game || !world || !Cmd::LevelActive()) {
        Logger::Error("Coop: sync - SAVE_POINT at tick %u not possible (no level, or the module's calls not recognised).", tick);
        return false;
    }
    char err[160] = {};
    uint8_t* save = nullptr;
    if (name) {
        save = SlotFor(name, true, err, sizeof(err));
        if (!save) {
            Logger::Error("Coop: sync - SAVE_POINT '%s' at tick %u: %s.", name, tick, err);
            return false;
        }
    }
    LARGE_INTEGER t0, t1, fq;
    QueryPerformanceCounter(&t0);
    const uint32_t seedBefore = Det::SharedState();
    volatile uint32_t* idCounter = reinterpret_cast<volatile uint32_t*>(kAddrGridIdCounter);
    const uint32_t idBefore = *idCounter;
    bool ok = false, animating = false;
    {
        View::Scope worldView(E, View::kWorld);  // WP-31a: the union and the world's F into the file (also between the ticks)
        GateCanon gate(E);                    // no deferral by the local zoom animation, the same save everywhere
        animating = gate.wasAnimating;
        ContextScope context(Ctx::Command, player);
        PairSwap pair(E, world);              // D17: a known translator in E+0x68, its pointer kept
        g_spActive = true;
        if (name) {
            GameFn<PFN_SavePic>(kFnSavePic)(E, nullptr);     // the save's picture (save_thumbs: from the last frame)
            g_inMine = true;
            ok = o_SaveLoad(game, nullptr, LevelNow(), save, 1) != 0;
            g_inMine = false;
            // WP-32: the SYNC's file - the lock table of this state, back after the host loads it (coop_lock)
            if (ok && !_stricmp(name, kSyncSlot)) Lock::NoteSyncSave(E);
        } else {
            // the game's quick save (0x00512CB0: its two slots, the picture, the save, the profile) through the world's
            // translator - category 0 code 11, as the input would send it; the gate 0x004C7C90 inside sees "no animation"
            alignas(8) uint8_t ev[0x20] = {};
            GameFn<PFN_Event0>(kFnEvent0)(ev, nullptr, 11, 0);
            GameFn<PFN_Tr>(kFnTranslator)(world, nullptr, ev);
            ok = true;
        }
        g_spActive = false;
    }
    const uint32_t idAfter = *idCounter;
    *idCounter = idBefore;                    // the file holds idBefore - the session goes on with it too
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&fq);
    const float ms = static_cast<float>(t1.QuadPart - t0.QuadPart) * 1000.0f / static_cast<float>(fq.QuadPart);
    ++g_n.savePoints;
    if (!name) ++g_n.savePointsQuick;
    ++g_n.saves;
    g_lastSave.serial = g_n.savePoints;
    std::snprintf(g_lastSave.file, sizeof(g_lastSave.file), "%s", name ? name : "(quick save)");
    g_lastSave.tick = tick;
    g_lastSave.quick = name == nullptr;
    g_lastSave.ok = ok;
    g_lastSave.ms = ms;
    Logger::Info("Coop: sync - SAVE_POINT %u at level tick %u: %s by player %d, the world's translator, the zoom gate %s; %s; shared generator "
                 "%08X -> %08X; id counter [0x006C0BCC] %u -> %u, kept at %u; %.1f ms.", g_lastSave.serial, tick, name ? name : "the quick save", player,
                 animating ? "bypassed (a local zoom animation ran - it goes on)" : "not needed", ok ? "written" : "NOT written", seedBefore,
                 Det::SharedState(), idBefore, idAfter, idBefore, ms);
    FileLine("savepoint %u file=%s tick=%u stick=%d path=%u ok=%d holdrand=%08X idctr=%u->%u(kept) animating=%d ms=%.1f", g_lastSave.serial,
             g_lastSave.file, tick, static_cast<int>(g_lastSave.sessionTick), g_lastSave.path, ok ? 1 : 0, Det::SharedState(), idBefore, idAfter,
             animating ? 1 : 0, ms);
    g_lastSave.sessionTick = 0xFFFFFFFFu;
    g_lastSave.path = 0;
    return ok;
}

bool RequestLoad(const char* key, bool hold, char* err, size_t errSize) {
    if (!key || !ValidKey(key)) { std::snprintf(err, errSize, "not a slot name"); return false; }
    if (g_loadReq) { std::snprintf(err, errSize, "a load is already waiting"); return false; }
    std::snprintf(g_loadKey, sizeof(g_loadKey), "%s", key);
    g_loadReqHold = hold;
    InterlockedExchange(&g_loadReq, 1);
    return true;
}

void Go() { InterlockedExchange(&g_goReq, 1); }

bool SyncFilePath(char* out, size_t size, char* err, size_t errSize) {
    out[0] = 0;
    if (!g_installed || !g_fnOk) { std::snprintf(err, errSize, "the load / save phases are not installed"); return false; }
    if (!SaveRoot::Active()) { std::snprintf(err, errSize, "the save folder is not the co-op one - a file from the network is not written"); return false; }
    uint8_t* profile = Profile();
    char folder[MAX_PATH];
    if (!profile || !ProfileFolder(profile, folder, sizeof(folder))) { std::snprintf(err, errSize, "no profile folder"); return false; }
    // the folder must be the co-op root's (as the game gets it: "Data\Savegame_coop\Profile_NNN\")
    const char* root = SaveRoot::Root();
    const size_t n = std::strlen(root);
    if (!n || _strnicmp(folder, root, n) != 0 || (folder[n] != '\\' && folder[n] != '/')) {
        std::snprintf(err, errSize, "the profile's folder %s is not inside %s", folder, root);
        return false;
    }
    std::snprintf(out, size, "%s%s", folder, kSyncSlot);
    return true;
}

bool RequestResync(char* err, size_t errSize) {
    if (!g_installed || !g_fnOk) { std::snprintf(err, errSize, "the load / save phases are not installed"); return false; }
    if (!Cmd::LevelActive()) { std::snprintf(err, errSize, "no level runs"); return false; }
    InterlockedExchange(&g_resyncReq, 1);
    return true;
}

bool ResyncPending() { return g_resyncReq != 0; }

bool RequestSyncLoad(char* err, size_t errSize) {
    if (!g_installed || !g_fnOk) { std::snprintf(err, errSize, "the load / save phases are not installed"); return false; }
    if (g_loadReq) {
        if (!_stricmp(g_loadKey, kSyncSlot)) return true;          // the same slot waits already (its file is the new one)
        std::snprintf(err, errSize, "a load of '%s' waits", g_loadKey);
        return false;
    }
    std::snprintf(g_loadKey, sizeof(g_loadKey), "%s", kSyncSlot);
    g_loadReqHold = false;
    InterlockedExchange(&g_loadReq, 1);
    return true;
}

bool LastLoad(LoadInfo& out) {
    out = g_last;
    return g_last.serial != 0;
}

bool InsertProfile(const ProfileFields& f) {
    uint8_t* prof = Profile();
    if (!prof) return false;
    if (!g_own.valid || g_own.profile != prof) {
        g_own.valid = true;
        g_own.profile = prof;
        g_own.v1C = At<uint32_t>(prof, P_Difficulty);
        g_own.v51 = prof[P_Look51];
        g_own.v53 = prof[P_Marks53];
    }
    g_inserted = f;
    WriteFields(prof, f);
    Logger::Info("Coop: sync - the session's profile fields in (as SYNC_GO): 1C=%u 51=%u 53=%u (the profile's own: 1C=%u 51=%u 53=%u).",
                 At<uint32_t>(prof, P_Difficulty), prof[P_Look51], prof[P_Marks53], g_own.v1C, g_own.v51, g_own.v53);
    return true;
}

void RestoreProfile() {
    uint8_t* prof = Profile();
    if (g_own.valid && prof == g_own.profile) {
        At<uint32_t>(prof, P_Difficulty) = g_own.v1C;
        prof[P_Look51] = g_own.v51;
        prof[P_Marks53] = g_own.v53;
        Logger::Info("Coop: sync - the profile's own fields back: 1C=%u 51=%u 53=%u.", g_own.v1C, g_own.v51, g_own.v53);
    }
    g_own.valid = false;
}

void Describe(char* out, size_t size) {
    uint8_t* game = Game();
    int32_t state = -1;
    uint8_t postInit = 0xFF;
    if (game && Cmd::LevelActive()) { state = At<int32_t>(game, G_State); postInit = game[G_PostInitDone]; }
    std::snprintf(out, size,
                  "ok sync fn=%d level=%d state=%d postinit=%u hold=%d h0pending=%d loadReq=%d saveReq=%d | last load %u '%s' size=%u crc=%08X %s%s "
                  "h0=%d total=%016llX core=%016llX camera=%016llX before lt %u scam=%.1f,%.1f local=%.1f,%.1f | last savepoint %u '%s' tick=%u ok=%d "
                  "%.1f ms | n: loads=%u inplace=%u mine=%u menu=%u level=%u nolevel=%u savepoints=%u quick=%u foreign=%u continueKept=%u postinit=%u "
                  "init=%u msg1001=%u heldPostInit=%u heldHold=%u h0=%u/%u refused=%u menus=%u (menu %p depth %u/%u) | resyncs=%u/%u zoomBack=%u "
                  "zoomKept=%u profSwaps=%u profSaves=%u zoom=%.2f->%.2f | root=%s",
                  g_fnOk ? 1 : 0, Cmd::LevelActive() ? 1 : 0, state, postInit, g_hold ? 1 : 0, g_h0Pending ? 1 : 0, static_cast<int>(g_loadReq),
                  static_cast<int>(g_saveReq), g_last.serial, g_last.file[0] ? g_last.file : "-", g_last.size, g_last.crc,
                  g_last.inPlace ? "inplace" : "newgame", g_last.mine ? " mine" : "", g_last.h0Valid ? 1 : 0,
                  static_cast<unsigned long long>(g_last.h0Total), static_cast<unsigned long long>(g_last.h0Core),
                  static_cast<unsigned long long>(g_last.h0Camera), g_last.h0Tick, g_last.sessionCam[0], g_last.sessionCam[1], g_last.localCam[0],
                  g_last.localCam[1], g_lastSave.serial, g_lastSave.file[0] ? g_lastSave.file : "-", g_lastSave.tick, g_lastSave.ok ? 1 : 0,
                  g_lastSave.ms, g_n.loads, g_n.loadsInPlace, g_n.loadsMine, g_n.menuLoads, g_n.levelLoads, g_n.loadsNoLevel, g_n.savePoints,
                  g_n.savePointsQuick, g_n.foreignSaves, g_n.continueSkipped, g_n.postInits, g_n.inits, g_n.msgs1001, g_n.heldPostInit,
                  g_n.heldHold, g_n.h0, g_n.h0 + g_n.h0Failed, g_n.refused, g_n.menus, static_cast<void*>(g_menu), g_menuDepthSeen, g_menuDepth0,
                  g_n.resyncs, g_n.resyncs + g_n.resyncFails, g_n.zoomBack, g_n.zoomKept, g_n.profSwaps, g_n.profSaves, g_last.zoomBefore,
                  g_last.zoomAfter, SaveRoot::Active() ? SaveRoot::Root() : "(the game's)");
}

bool MainMenuUp() { return MenuAlive(); }

bool Install() {
    if (g_installed) return true;
    // every function this module calls: the bytes from the file (or E9 where another module hooks it)
    g_fnOk = true;
    for (const FnCheck& f : kFns) {
        const auto* at = reinterpret_cast<const uint8_t*>(f.addr);
        const bool same = std::memcmp(at, f.bytes, f.n) == 0;
        if (same || (f.jmpOk && at[0] == 0xE9)) continue;
        g_fnOk = false;
        Logger::Error("Coop: sync - %s does not start with the expected bytes - no load / save phases (the game as without them).", f.name);
    }
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\')) slash[1] = 0;
    std::snprintf(g_dir, sizeof(g_dir), "%s", Coop::WorkDir());     // WP-LAN-2: the work folder, never tools\ (exe: unused now)
    (void)exe;
    if (!g_fnOk) return false;
    int hooks = 0;
    hooks += HookGame(kAddrSaveLoad, kPrologSaveLoad, sizeof(kPrologSaveLoad), reinterpret_cast<void*>(&Hook_SaveLoad),
                      reinterpret_cast<void**>(&o_SaveLoad), "RHGame::SaveLoad", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrContinue, kPrologContinue, sizeof(kPrologContinue), reinterpret_cast<void*>(&Hook_Continue),
                      reinterpret_cast<void**>(&o_Continue), "copy onto Continue", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrPostInit, kPrologPostInit, sizeof(kPrologPostInit), reinterpret_cast<void*>(&Hook_PostInit),
                      reinterpret_cast<void**>(&o_PostInit), "PostInitialize", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrMenuCtor, kPrologMenuCtor, sizeof(kPrologMenuCtor), reinterpret_cast<void*>(&Hook_MenuCtor),
                      reinterpret_cast<void**>(&o_MenuCtor), "main menu constructor", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrInit, kPrologInit, sizeof(kPrologInit), reinterpret_cast<void*>(&Hook_Init), reinterpret_cast<void**>(&o_Init),
                      "level script Initialize", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrScriptMsg, kPrologMsg, sizeof(kPrologMsg), reinterpret_cast<void*>(&Hook_Msg), reinterpret_cast<void**>(&o_Msg),
                      "level script message", "coop_sync") ? 1 : 0;
    hooks += HookGame(kAddrProfSave, kPrologProfSave, sizeof(kPrologProfSave), reinterpret_cast<void*>(&Hook_ProfSave),
                      reinterpret_cast<void**>(&o_ProfSave), "the profiles' save", "coop_sync") ? 1 : 0;
    if (!o_SaveLoad) {
        // without the load's hook nothing else here makes sense - the others out again
        if (o_Continue) UnhookGame(kAddrContinue, "copy onto Continue");
        if (o_PostInit) UnhookGame(kAddrPostInit, "PostInitialize");
        if (o_MenuCtor) UnhookGame(kAddrMenuCtor, "main menu constructor");
        if (o_Init) UnhookGame(kAddrInit, "level script Initialize");
        if (o_Msg) UnhookGame(kAddrScriptMsg, "level script message");
        if (o_ProfSave) UnhookGame(kAddrProfSave, "the profiles' save");
        g_fnOk = false;
        Logger::Error("Coop: sync - the hook on 0x00511340 is not there - no load / save phases.");
        return false;
    }
    Tick::AddStage(250, "sync: the gate (co load ... hold, PostInitialize before tick 0), H0 after a load", &StageGate, nullptr);
    Tick::AddStage(Tick::kCommands, "sync: SAVE_POINT of co save (before coop_cmd's commands)", &StageSave, nullptr);
    Tick::AddPass(660, "sync: a co load in a level (state 7)", &OnPass);
    Tick::AddPulse(Tick::kPulseSync, "sync: a co load in the main menu", &Pulse);
    AddCommands("coop_sync", &Verbs);
    g_installed = true;
    Logger::Info("Coop: sync - installed: %d of 7 hooks; loads, Initialize before a load, the camp's 1001 and PostInitialize as phases, the "
                 "session camera from the file's bytes, SAVE_POINT without the zoom gate, Continue kept for this module's files, the profiles' "
                 "save with the own fields (WP-22); co synchelp.", hooks);
    return true;
}

} // namespace Coop::Sync
#endif
