#pragma once
// coop_proto_cmd.h - the co-op wire protocol, command part (work package WP-10a): the format of ONE command
// (CmdEvent) as it travels in an INPUT frame (coop_proto_lockstep.h: "nEvents x { u8 len, len bytes }") and as the
// recording of the test module keeps it. docs\COOP_PLAN.md appendix B, section 3.3; notes: docs\coop\WP-10a.md.
//
// Owner: coop_cmd.*. Pure C++: no Windows headers, no allocation, no global state - the test programs of
// tools\cooptest\ may include it. Byte order: little-endian everywhere.
//
// A command is what one player did at the entry of the game's input translator (0x005460C0), plus the context the
// command needs to come out the same on every machine. It is NOT a copy of game memory: the receiver builds the
// game's event from zero (the event's constructors, the vtable by category) from the scalars below.
//
// ---- CmdEvent, kCmdEventSize = 54 bytes ------------------------------------------------------------------------
//
//   +0  u8  kind         K_TRANSLATOR (an event of the translator) or one of the reserved kinds below
//   +1  u8  cat          the event's category: 0 (code + parameter), 1 (pointer), 2 (code + argument + parameter)
//   +2  u8  flags        F_ARG_* (what `arg` is) | F_HAS_WORLD | F_HAS_TARGET (plan B, docs\COOP_PLAN.md 4.4) |
//                        F_STILL (WP-31b: a button event taken while the sender's pointer rested)
//   +3  u16 code         category 0 / 2: the event's code; category 1: the subtype (1 move, 2 wheel mode, 3 buttons)
//   +5  u32 param        the event's parameter (category 1 subtype 3: the button flags, subtype 2: 0..2)
//   +9  u32 arg          category 2: 0, or the element id ([el+0xC]) of a hero of the party (F_ARG_ELEMENT);
//                        the receiver resolves it to the hero of ITS party vector - a pointer never travels
//   +13 f32 pointer[2]   the pointer in pixels of the game's frame (category 1: the event's own position,
//                        otherwise the translator's pointer at the time the command was taken)
//   +21 f32 camera[2]    the sender's view when it took the command: camera (RHEngine+0x4738),
//   +29 f32 zoom         zoom (+0x475C)
//   +33 f32 viewport[2]  and viewport (+0x4728) - put in force while the command runs (ScreenToWorld, the swing's
//                        WorldToScreen)
//   +41 f32 world[2]     the world point under the pointer, from the sender's own ScreenToWorld through the mod's
//                        chain of hooks (with its smooth zoom) - the command's ScreenToWorld returns it (F_HAS_WORLD)
//   +49 u8  nSel         the sender's number of selected heroes (a check, not an input)
//   +50 u32 selHash      FNV-1a of the selected heroes' element ids in list order (a check, not an input)
//
// The element under the pointer is NOT sent: clicks find their target again from the draw list, the selection
// and the translator's state (docs\COOP_PLAN.md 3.3). Floats must be finite; the receiver also bounds them.
//
// The HUD's kinds (executed since WP-32b - docs\coop\WP-32b.md; category 0, F_ARG_ELEMENT, the acting hero in `arg`):
//   K_HUD_HERO_STATE   the panel's button +0x5FC, which calls the logic around the translator: 0x004A05A0(pc) and the
//                      panel's 0x005D7530 - code 0, param = kHudHeroStateButton, arg = the hero (element id)
//   K_HUD_PANEL_ACTION an action of cursor mode 6 / 7 / 16 dropped on a portrait (0x005D9F00 -> 0x004E17C0): code = the
//                      mode, arg = the acting hero (the player's first selected), param = the target hero's element id;
//                      its completion on the release (0x005D7EA0): code kHudFinishSlot -> 0x004A1900(actor, slot = param),
//                      code kHudFinishInterrupt -> 0x0046BB80(actor), param 0
// The camp's kind (executed since WP-61 - docs\coop\WP-61.md; category 0, no argument, the world point as for the others):
//   K_CAMP_ACTION      an action of the camp's interface: code = the action's id - today only kCampSend (the green icon
//                      "Wybierz druzyne" +0x21E4: 0x00578D80(0, 1000), the camp script's SendToDeploymentZone for every
//                      selected hero), param 0, arg 0; executed in the issuing player's view (his selection = his heroes)
// The session requests' kind (1.4.2, protocol 10; category 0, no argument, the world point as for the others):
//   K_SESSION_REQUEST  something any player may ask of the whole session, done at the frame's tick on every machine:
//                      code kReqQuickSave (the quick save - before 1.4.2 only the host's key made one), kReqMenuSave (the
//                      Esc menu's save: the asker's slot on its machine, a slot of the co-op folder on the others),
//                      kReqFriendlyFire (param 0 / 1: harm between the party's heroes off / on), param 0 otherwise
// A receiver that does not know a kind yet refuses the command (Decode returns D_RESERVED).

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Coop::CmdProto {

inline constexpr size_t kCmdEventSize = 54;

enum : uint8_t {
    K_TRANSLATOR       = 0x01,
    K_HUD_HERO_STATE   = 0x02,   // WP-32b
    K_HUD_PANEL_ACTION = 0x03,   // WP-32b
    K_CAMP_ACTION      = 0x04,   // WP-61
    K_SESSION_REQUEST  = 0x05,   // 1.4.2
};

// WP-32b: the HUD kinds' values
inline constexpr uint32_t kHudHeroStateButton = 0x5FC;   // K_HUD_HERO_STATE param: the panel's child +0x5FC
inline constexpr uint16_t kHudFinishInterrupt = 0x80;    // K_HUD_PANEL_ACTION code: the completion 0x0046BB80(actor)
inline constexpr uint16_t kHudFinishSlot      = 0x81;    // K_HUD_PANEL_ACTION code: the completion 0x004A1900(actor, slot)
inline bool HudDropMode(uint32_t code) { return code == 6 || code == 7 || code == 16; }
inline bool IsHudKind(uint8_t kind) { return kind == K_HUD_HERO_STATE || kind == K_HUD_PANEL_ACTION; }
// WP-61: K_CAMP_ACTION's ids (code)
inline constexpr uint16_t kCampSend = 1;                 // the icon +0x21E4: the player's selected heroes to the camp's exit zone
// 1.4.2: K_SESSION_REQUEST's ids (code)
inline constexpr uint16_t kReqQuickSave = 1;
inline constexpr uint16_t kReqMenuSave = 2;
inline constexpr uint16_t kReqFriendlyFire = 3;          // param: 0 = off, 1 = on

enum : uint8_t {
    F_ARG_MASK    = 0x03,
    F_ARG_NONE    = 0x00,   // no argument (categories 0 and 1; category 2 with argument 0)
    F_ARG_NUMBER  = 0x01,   // a plain number (none of the translator's events uses it; for the reserved kinds)
    F_ARG_ELEMENT = 0x02,   // an element id: a hero of the party
    F_ARG_ITEM    = 0x03,   // an item (reserved)
    F_HAS_WORLD   = 0x04,   // world[] is the sender's ScreenToWorld of the pointer
    F_HAS_TARGET  = 0x08,   // plan B of docs\COOP_PLAN.md 4.4 (the target found by the sender) - reserved
    F_STILL       = 0x10,   // WP-31b, category 1 subtype 3 only: the sender's pointer had rested (its live translator's
                            // +0x9C > 1) when it took the button event - the armed action's preview 0x004D9700 needs it
    F_KNOWN       = F_ARG_MASK | F_HAS_WORLD | F_HAS_TARGET | F_STILL,
};

// a plain struct (no member initializers: arrays of it may live at file scope - docs\COOP_PLAN.md section 9 item 10);
// make one with `CmdEvent e{}` and set kind / zoom
struct CmdEvent {
    uint8_t  kind;
    uint8_t  cat;
    uint8_t  flags;
    uint16_t code;
    uint32_t param;
    uint32_t arg;
    float    pointer[2];
    float    camera[2];
    float    zoom;
    float    viewport[2];
    float    world[2];
    uint8_t  nSel;
    uint32_t selHash;
};

// FNV-1a of the encoded bytes: one number that tells two commands apart (the execution logs print it)
inline uint32_t EventHash(const CmdEvent& e);

enum DecodeResult : int {
    D_OK = 0,
    D_SIZE,          // not kCmdEventSize bytes
    D_KIND,          // a kind that does not exist
    D_RESERVED,      // a reserved kind this build does not execute yet
    D_CATEGORY,      // a category other than 0 / 1 / 2
    D_FLAGS,         // unknown flag bits, or an argument kind that does not fit the category
    D_FLOAT,         // a float that is not finite or out of bounds
};

// ---- little-endian helpers ---------------------------------------------------------------------------------------
inline void PutU16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void PutU32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24); }
inline uint32_t GetU16(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8); }
inline uint32_t GetU32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
inline uint32_t FloatBits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
inline float BitsFloat(uint32_t u) { float f; std::memcpy(&f, &u, 4); return f; }
inline void PutF32(uint8_t* p, float f) { PutU32(p, FloatBits(f)); }
inline float GetF32(const uint8_t* p) { return BitsFloat(GetU32(p)); }

// finite and within +-1e6 (maps are a few thousand pixels; the frame a few thousand): bits, no <cmath>
inline bool SaneFloat(float f) {
    const uint32_t u = FloatBits(f);
    if ((u & 0x7F800000u) == 0x7F800000u) return false;     // inf / nan
    return f > -1.0e6f && f < 1.0e6f;
}

inline void Encode(const CmdEvent& e, uint8_t out[kCmdEventSize]) {
    out[0] = e.kind;
    out[1] = e.cat;
    out[2] = e.flags;
    PutU16(out + 3, e.code);
    PutU32(out + 5, e.param);
    PutU32(out + 9, e.arg);
    PutF32(out + 13, e.pointer[0]); PutF32(out + 17, e.pointer[1]);
    PutF32(out + 21, e.camera[0]);  PutF32(out + 25, e.camera[1]);
    PutF32(out + 29, e.zoom);
    PutF32(out + 33, e.viewport[0]); PutF32(out + 37, e.viewport[1]);
    PutF32(out + 41, e.world[0]);   PutF32(out + 45, e.world[1]);
    out[49] = e.nSel;
    PutU32(out + 50, e.selHash);
}

// The receiver's check of the format (the game-level checks - which codes, ranges, the hero in the party - are the
// translator's classes in coop_cmd.cpp and coop_valid.* of WP-21c). Nothing is read before the size is known.
inline DecodeResult Decode(const uint8_t* in, size_t len, CmdEvent& e) {
    if (len != kCmdEventSize) return D_SIZE;
    e.kind = in[0];
    if (e.kind < K_TRANSLATOR || e.kind > K_SESSION_REQUEST) return D_KIND;
    e.cat = in[1];
    e.flags = in[2];
    e.code = uint16_t(GetU16(in + 3));
    e.param = GetU32(in + 5);
    e.arg = GetU32(in + 9);
    e.pointer[0] = GetF32(in + 13); e.pointer[1] = GetF32(in + 17);
    e.camera[0] = GetF32(in + 21);  e.camera[1] = GetF32(in + 25);
    e.zoom = GetF32(in + 29);
    e.viewport[0] = GetF32(in + 33); e.viewport[1] = GetF32(in + 37);
    e.world[0] = GetF32(in + 41);   e.world[1] = GetF32(in + 45);
    e.nSel = in[49];
    e.selHash = GetU32(in + 50);
    if (e.kind != K_TRANSLATOR && !IsHudKind(e.kind) && e.kind != K_CAMP_ACTION && e.kind != K_SESSION_REQUEST) return D_RESERVED;
    if (e.cat > 2) return D_CATEGORY;
    if (e.flags & ~F_KNOWN) return D_FLAGS;
    const uint8_t argKind = e.flags & F_ARG_MASK;
    if (IsHudKind(e.kind)) {
        // WP-32b: category 0, the acting hero always an element id (the ranges: coop_valid.h CheckHud)
        if (e.cat != 0) return D_CATEGORY;
        if (argKind != F_ARG_ELEMENT || e.arg == 0) return D_FLAGS;
    } else if (e.kind == K_CAMP_ACTION || e.kind == K_SESSION_REQUEST) {
        // WP-61 / 1.4.2: category 0, no argument (the ids and ranges: coop_valid.h CheckCamp / CheckRequest)
        if (e.cat != 0) return D_CATEGORY;
        if (argKind != F_ARG_NONE || e.arg != 0) return D_FLAGS;
    } else {
        if (e.cat != 2 && (argKind != F_ARG_NONE || e.arg != 0)) return D_FLAGS;
        if (e.cat == 2 && argKind != F_ARG_NONE && argKind != F_ARG_ELEMENT) return D_FLAGS;
        if (e.cat == 2 && (argKind == F_ARG_NONE) != (e.arg == 0)) return D_FLAGS;
    }
    const float* f[] = { &e.pointer[0], &e.pointer[1], &e.camera[0], &e.camera[1], &e.zoom, &e.viewport[0],
                         &e.viewport[1], &e.world[0], &e.world[1] };
    for (const float* v : f) if (!SaneFloat(*v)) return D_FLOAT;
    if (!(e.zoom > 0.01f && e.zoom < 100.0f)) return D_FLOAT;
    return D_OK;
}

inline const char* DecodeText(DecodeResult r) {
    switch (r) {
        case D_OK:       return "ok";
        case D_SIZE:     return "size";
        case D_KIND:     return "kind";
        case D_RESERVED: return "reserved kind (not executed by this build)";
        case D_CATEGORY: return "category";
        case D_FLAGS:    return "flags";
        case D_FLOAT:    return "float";
    }
    return "?";
}

// FNV-1a over the selected heroes' element ids (u32 each, in list order) - CmdEvent::selHash
inline uint32_t SelectionHash(const uint32_t* ids, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        for (int b = 0; b < 4; ++b) { h ^= (ids[i] >> (8 * b)) & 0xFFu; h *= 16777619u; }
    }
    return h;
}

inline uint32_t EventHash(const CmdEvent& e) {
    uint8_t b[kCmdEventSize];
    Encode(e, b);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < kCmdEventSize; ++i) { h ^= b[i]; h *= 16777619u; }
    return h;
}

} // namespace Coop::CmdProto
