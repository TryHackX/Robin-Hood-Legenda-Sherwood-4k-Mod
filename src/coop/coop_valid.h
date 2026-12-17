#pragma once
// coop_valid.h - the co-op validation of everything that comes from the network, and the handshake's data
// (work package WP-21c; docs\COOP_PLAN.md §3.7 item 5 and its table, §4.7; notes docs\coop\WP-21c.md).
//
// Two parts:
//   * Coop::ValidProto - pure C++ (no Windows headers, no allocation, no global state): the rules of one command
//     (CmdEvent, coop_proto_cmd.h) and of one INPUT frame (coop_proto_lockstep.h) as far as the bytes decide them,
//     the session's message numbers and the HELLO layout, Game.exe's identity over its code and data. The test
//     programs of tools\cooptest\net include this header (coop_attack: the hostile client of A2.5).
//   * Coop::Valid (only in a SHERWOODFIX_COOP build) - the DLL's side: the checks at receipt (coop_session, before the
//     lockstep core sees a frame), at the sender (a local command before it goes into a frame - a correct player never
//     sends what the others refuse) and at execution (coop_cmd, the command stage: the hero resolved in the party, the
//     hero's action, the floats bounded - the same on every machine), the data manifest (DATA\ and the language
//     folder, computed once per process) and "co valid".
//
// What a refusal means: at receipt or in a frame's execution a command that a correct player cannot make is a
// PROTOCOL ERROR - the host drops that client (BYE Kicked, detail = 0x40 + reason), a client leaves a host that sent
// one; a command that a correct player CAN make but that the state no longer allows (the hero left the party between
// the sending and the execution) is skipped on every machine the same way.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "coop_proto_cmd.h"
#include "coop_proto_lockstep.h"
#include "coop_proto_net.h"

namespace Coop::ValidProto {
using CmdProto::CmdEvent;

// ---- reasons (the BYE detail of a validation drop is kDropDetail + reason) -------------------------------------------
enum Reason : uint8_t {
    V_OK = 0,
    V_STRUCTURE,      // the INPUT frame's structure (lengths, counts)
    V_SIZE,           // an event of another size than CmdProto::kCmdEventSize
    V_KIND,           // a kind that does not exist, or a reserved one
    V_CATEGORY,       // a category other than 0 / 1 / 2
    V_FLAGS,          // unknown flag bits, F_HAS_TARGET (plan B), an argument kind that does not fit, no world point
    V_FLOAT,          // a float that is not finite or out of its bounds
    V_FORBIDDEN,      // a code that never travels: category 0 codes 11, 12, 41, 44 (save, load, mission start, map),
                      // 21 (the 400 ms tick), 36, 37 (the developer console)
    V_HOST_ONLY,      // category 0 code 42 (end of the mission) from a client
    V_INTERNAL,       // a code that only the game makes inside itself (loads, scripts, the translator's follow-ups)
    V_LOCAL,          // a code of the LOCAL class: the live translator only, never in a frame
    V_UNKNOWN,        // a code on no list
    V_PARAM,          // the parameter out of its range
    V_ARG,            // the argument: must be 0 / must be a hero / not a hero of this level's party
    V_ACTION,         // the parameter is not one of the hero's three actions
    V_CTL,            // a control record: not from the host, an unknown kind, a wrong size or value
    V_ORDER,          // a message out of the session's order (INPUT / SYNC_READY before WELCOME, a second HELLO ...)
    V_COUNT
};
inline constexpr uint8_t kDropDetail = 0x40;        // BYE detail of a validation drop: 0x40 + reason
inline constexpr uint8_t kCoreDetail = 0x80;        // ... of a frame the lockstep core rejected: 0x80 + LsError

inline const char* ReasonText(uint8_t r) {
    switch (r) {
        case V_OK:        return "ok";
        case V_STRUCTURE: return "frame structure";
        case V_SIZE:      return "event size";
        case V_KIND:      return "kind";
        case V_CATEGORY:  return "category";
        case V_FLAGS:     return "flags";
        case V_FLOAT:     return "float";
        case V_FORBIDDEN: return "forbidden code";
        case V_HOST_ONLY: return "host-only code";
        case V_INTERNAL:  return "internal code";
        case V_LOCAL:     return "local code";
        case V_UNKNOWN:   return "unknown code";
        case V_PARAM:     return "parameter";
        case V_ARG:       return "argument";
        case V_ACTION:    return "action";
        case V_CTL:       return "control record";
        case V_ORDER:     return "message order";
        default:          return "?";
    }
}

// ---- the allow-list (docs\COOP_PLAN.md §3.3 classes, §3.7 table; docs\coop\WP-30a.md §5; WP-21c §2) ---------------
// category 1 subtype 3: every flag the real mouse makes (Pointer::Update 0x00628210 - left 0x01 click / 0x08 double /
// 0x40 held, right 0x02 / 0x10 / 0x80, middle 0x04 / 0x20 / 0x100 pressed). The translator (0x00546894, 0x005469E0)
// and the engine's listener (0x004DC9B4, 0x004DC9E0) dispatch on & 0x49 and & 0x92 only; for any value both first map
// the pointer to the world (0x004DEE70, 0x004DEBF0) as a move (subtype 1) does - the middle bits add nothing else.
inline constexpr uint32_t kButtonFlags = 0x1FF;
enum ParamRule : uint8_t {
    PR_ZERO,          // 0
    PR_SLOT,          // a hero's action slot 0..2 (indexes [pc+slot*4+0x514] ... without a check in the game)
    PR_HUD,           // the HUD's panel index 0..2 (codes 5 / 9: RHGame 0x005130C0 / 0x00513110 -> 0x005D8F20 indexes its
                      // three panels and calls through them - WP-21c narrows the plan's "u16" to what 0x00514470 gives)
    PR_BIN,           // 0 / 1
    PR_WHEEL,         // category 1 subtype 2: 0..2
    PR_BUTTONS,       // category 1 subtype 3: flags, not 0, a subset of kButtonFlags (0x1FF since protocol 6)
    PR_ACTION,        // 0, or (with a hero) one of the hero's three actions (code 22)
    PR_ACTION_REQ,    // one of the hero's three actions (codes 35 / 36: the panel's buttons, 0x0048FB50 ...)
};
enum ArgRule : uint8_t {
    AR_NONE,          // categories 0 / 1: no argument (CmdProto::Decode checks it)
    AR_ZERO,          // category 2: argument 0
    AR_OPT_HERO,      // 0 or a hero of the party
    AR_HERO,          // a hero of the party
};
struct Rule {
    uint8_t refuse;   // V_OK = allowed (SIMULATION, or host-only at the host), else the reason of the refusal
    uint8_t param;    // ParamRule
    uint8_t arg;      // ArgRule
};

inline Rule RuleOf(uint8_t cat, uint32_t code, bool fromHost) {
    if (cat == 1) {
        switch (code) {
            case 1: return { V_OK, PR_ZERO, AR_NONE };        // move (0x00549120: parameter 0)
            case 2: return { V_OK, PR_WHEEL, AR_NONE };
            case 3: return { V_OK, PR_BUTTONS, AR_NONE };
            default: return { V_UNKNOWN, PR_ZERO, AR_NONE };
        }
    }
    if (cat == 0) {
        switch (code) {
            case 13: case 14: case 15: case 16: case 17: case 18: case 26: case 27: case 39:
                return { V_OK, PR_ZERO, AR_NONE };            // keys and HUD of the SIMULATION class (0x005490F0: 0)
            case 42:
                return { fromHost ? V_OK : V_HOST_ONLY, PR_ZERO, AR_NONE };   // the end of the mission, the host's frame
            case 11: case 12: case 41: case 44: case 21: case 36: case 37:
                return { V_FORBIDDEN, PR_ZERO, AR_NONE };
            case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 19: case 20: case 23:
            case 24: case 35: case 38: case 40: case 45:
                return { V_LOCAL, PR_ZERO, AR_NONE };
            case 22: case 25: case 28: case 29: case 30: case 31: case 32: case 33: case 34: case 43: case 46:
                return { V_INTERNAL, PR_ZERO, AR_NONE };
            default:
                return { V_UNKNOWN, PR_ZERO, AR_NONE };
        }
    }
    if (cat == 2) {
        switch (code) {
            case 1: case 3: case 10: return { V_OK, PR_SLOT, AR_OPT_HERO };
            case 4: case 38:         return { V_OK, PR_ZERO, AR_ZERO };
            case 5: case 9:          return { V_OK, PR_HUD, AR_ZERO };
            case 13: case 18:        return { V_OK, PR_ZERO, AR_OPT_HERO };
            case 14: case 39:        return { V_OK, PR_ZERO, AR_HERO };
            case 21:                 return { V_OK, PR_SLOT, AR_ZERO };
            case 22:                 return { V_OK, PR_ACTION, AR_OPT_HERO };
            case 35: case 36:        return { V_OK, PR_ACTION_REQ, AR_HERO };
            case 37:                 return { V_OK, PR_BIN, AR_ZERO };
            case 41: case 42:        return { V_LOCAL, PR_ZERO, AR_NONE };
            case 2: case 6: case 7: case 8: case 11: case 12: case 15: case 16: case 17: case 19: case 20: case 23: case 25:
            case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 33: case 40:
                return { V_INTERNAL, PR_ZERO, AR_NONE };
            default:
                return { V_UNKNOWN, PR_ZERO, AR_NONE };
        }
    }
    return { V_CATEGORY, PR_ZERO, AR_NONE };
}

// The bounds of the floats (pixels of the game's frame; world pixels; the engine's zoom). Wide enough for every screen
// and map a player can have (4K and more, the smooth zoom 1..4 of the HD view, a level that fills the screen below 1),
// narrow enough that nothing the game computes from them overflows. At execution the world point and the camera are
// clamped to the level's map as well (Valid::OnExecute).
inline constexpr float kPointerMin = -64.0f, kPointerMax = 16384.0f;
inline constexpr float kWorldMin = -16384.0f, kWorldMax = 65536.0f;
inline constexpr float kZoomMin = 0.05f, kZoomMax = 16.0f;
inline constexpr float kViewportMin = 16.0f, kViewportMax = 16384.0f;

inline bool InRange(float v, float lo, float hi) { return CmdProto::SaneFloat(v) && v >= lo && v <= hi; }

inline void Why(char* why, size_t size, const char* text) {
    if (!why || !size) return;
    size_t n = std::strlen(text);
    if (n >= size) n = size - 1;
    std::memcpy(why, text, n);
    why[n] = 0;
}

// What the bytes of ONE command decide (after CmdProto::Decode said D_OK): the code's class, the parameter's range, the
// argument's kind, the flags, the floats. The hero behind an id and his actions need the game's state (Valid::*).
// the floats of a command (CmdProto::Decode checked finite and +-1e6)
inline uint8_t CheckFloats(const CmdEvent& e, char* why, size_t whySize);

// WP-32b: the HUD's kinds - category 0, the acting hero (an element id) in `arg`, the world point (the sender's view, as for
// the translator's events), no other flag; K_HUD_HERO_STATE: code 0, param the button +0x5FC; K_HUD_PANEL_ACTION: code 6 /
// 7 / 16 (a drop: param = the target hero's id), kHudFinishSlot (param = the slot, u16), kHudFinishInterrupt (param 0)
inline uint8_t CheckHud(const CmdEvent& e, char* why, size_t whySize) {
    if (e.cat != 0) { Why(why, whySize, "a HUD command of a category other than 0"); return V_CATEGORY; }
    if (e.flags != (CmdProto::F_ARG_ELEMENT | CmdProto::F_HAS_WORLD)) { Why(why, whySize, "a HUD command's flags (a hero and the world point only)"); return V_FLAGS; }
    if (!e.arg) { Why(why, whySize, "a HUD command without its hero"); return V_ARG; }
    if (e.kind == CmdProto::K_HUD_HERO_STATE) {
        if (e.code != 0 || e.param != CmdProto::kHudHeroStateButton) { Why(why, whySize, "HUD_HERO_STATE: code 0 and the button +0x5FC only"); return V_PARAM; }
    } else if (CmdProto::HudDropMode(e.code)) {
        if (!e.param) { Why(why, whySize, "HUD_PANEL_ACTION: a drop without its target hero"); return V_ARG; }
    } else if (e.code == CmdProto::kHudFinishSlot) {
        if (e.param > 0xFFFF) { Why(why, whySize, "HUD_PANEL_ACTION: the slot is out of its range"); return V_PARAM; }
    } else if (e.code == CmdProto::kHudFinishInterrupt) {
        if (e.param != 0) { Why(why, whySize, "HUD_PANEL_ACTION: the completion without a slot takes parameter 0"); return V_PARAM; }
    } else { Why(why, whySize, "HUD_PANEL_ACTION: a code other than 6 / 7 / 16 / 0x80 / 0x81"); return V_PARAM; }
    return CheckFloats(e, why, whySize);
}

// WP-61: the camp's kind - category 0, no argument, the world point (the sender's view), no other flag; code kCampSend with
// parameter 0 (the only id today)
inline uint8_t CheckCamp(const CmdEvent& e, char* why, size_t whySize) {
    if (e.cat != 0) { Why(why, whySize, "a camp command of a category other than 0"); return V_CATEGORY; }
    if (e.flags != CmdProto::F_HAS_WORLD) { Why(why, whySize, "a camp command's flags (the world point only, no argument)"); return V_FLAGS; }
    if (e.arg != 0) { Why(why, whySize, "a camp command takes no argument"); return V_ARG; }
    if (e.code != CmdProto::kCampSend || e.param != 0) { Why(why, whySize, "CAMP_ACTION: SEND (code 1, parameter 0) only"); return V_PARAM; }
    return CheckFloats(e, why, whySize);
}

// 1.4.2: a session request - category 0, no argument, the world point (the sender's view), no other flag; the quick save
// and the menu save with parameter 0, the friendly fire with 0 / 1
inline uint8_t CheckRequest(const CmdEvent& e, char* why, size_t whySize) {
    if (e.cat != 0) { Why(why, whySize, "a session request of a category other than 0"); return V_CATEGORY; }
    if (e.flags != CmdProto::F_HAS_WORLD) { Why(why, whySize, "a session request's flags (the world point only, no argument)"); return V_FLAGS; }
    if (e.arg != 0) { Why(why, whySize, "a session request takes no argument"); return V_ARG; }
    if (e.code == CmdProto::kReqQuickSave || e.code == CmdProto::kReqMenuSave) {
        if (e.param != 0) { Why(why, whySize, "SESSION_REQUEST: a save takes parameter 0"); return V_PARAM; }
    } else if (e.code == CmdProto::kReqFriendlyFire) {
        if (e.param > 1) { Why(why, whySize, "SESSION_REQUEST: the friendly fire takes 0 or 1"); return V_PARAM; }
    } else { Why(why, whySize, "SESSION_REQUEST: a code other than 1 / 2 / 3"); return V_PARAM; }
    return CheckFloats(e, why, whySize);
}

inline uint8_t CheckEvent(const CmdEvent& e, bool fromHost, char* why, size_t whySize) {
    if (CmdProto::IsHudKind(e.kind)) return CheckHud(e, why, whySize);
    if (e.kind == CmdProto::K_CAMP_ACTION) return CheckCamp(e, why, whySize);
    if (e.kind == CmdProto::K_SESSION_REQUEST) return CheckRequest(e, why, whySize);
    if (e.kind != CmdProto::K_TRANSLATOR) { Why(why, whySize, "a kind this build does not know"); return V_KIND; }
    if (e.cat > 2) { Why(why, whySize, "category above 2"); return V_CATEGORY; }
    const Rule r = RuleOf(e.cat, e.code, fromHost);
    if (r.refuse != V_OK) {
        switch (r.refuse) {
            case V_FORBIDDEN: Why(why, whySize, "a code that never travels (save, load, mission start, map, 400 ms tick, console)"); break;
            case V_HOST_ONLY: Why(why, whySize, "the end of the mission (category 0 code 42) from a client"); break;
            case V_INTERNAL:  Why(why, whySize, "a code only the game makes inside itself"); break;
            case V_LOCAL:     Why(why, whySize, "a LOCAL code (never in a frame)"); break;
            case V_UNKNOWN:   Why(why, whySize, "a code on no list"); break;
            default:          Why(why, whySize, "category"); break;
        }
        return r.refuse;
    }
    // flags: the world point always (the sender's ScreenToWorld; without it the receiver would compute one from the
    // command's camera), never the plan-B target
    if (e.flags & ~CmdProto::F_KNOWN) { Why(why, whySize, "unknown flag bits"); return V_FLAGS; }
    if (e.flags & CmdProto::F_HAS_TARGET) { Why(why, whySize, "F_HAS_TARGET (plan B of 4.4 is not in this build)"); return V_FLAGS; }
    if ((e.flags & CmdProto::F_STILL) && !(e.cat == 1 && e.code == 3)) { Why(why, whySize, "F_STILL outside a button event"); return V_FLAGS; }
    if (!(e.flags & CmdProto::F_HAS_WORLD)) { Why(why, whySize, "no world point (F_HAS_WORLD)"); return V_FLAGS; }
    const uint8_t argKind = e.flags & CmdProto::F_ARG_MASK;
    // parameter
    bool pOk = true;
    switch (r.param) {
        case PR_ZERO:       pOk = e.param == 0; break;
        case PR_SLOT:       pOk = e.param <= 2; break;
        case PR_HUD:        pOk = e.param <= 2; break;
        case PR_BIN:        pOk = e.param <= 1; break;
        case PR_WHEEL:      pOk = e.param <= 2; break;
        case PR_BUTTONS:    pOk = e.param != 0 && (e.param & ~kButtonFlags) == 0; break;      // WP-LAN-2: 0xDB + middle
        case PR_ACTION:     pOk = e.param <= 0xFFFF && (e.param == 0 || e.arg != 0); break;  // an action needs its hero
        case PR_ACTION_REQ: pOk = e.param <= 0xFFFF; break;
        default:            pOk = false; break;
    }
    if (!pOk) { Why(why, whySize, "the parameter is out of its range"); return V_PARAM; }
    // argument
    switch (r.arg) {
        case AR_NONE:
            if (argKind != CmdProto::F_ARG_NONE || e.arg != 0) { Why(why, whySize, "an argument where none belongs"); return V_FLAGS; }
            break;
        case AR_ZERO:
            if (argKind != CmdProto::F_ARG_NONE || e.arg != 0) { Why(why, whySize, "the argument must be 0"); return V_ARG; }
            break;
        case AR_OPT_HERO:
            if (argKind != CmdProto::F_ARG_NONE && argKind != CmdProto::F_ARG_ELEMENT) { Why(why, whySize, "the argument is not a hero"); return V_FLAGS; }
            if ((argKind == CmdProto::F_ARG_ELEMENT) != (e.arg != 0)) { Why(why, whySize, "the argument's kind and value disagree"); return V_FLAGS; }
            break;
        case AR_HERO:
            if (argKind != CmdProto::F_ARG_ELEMENT || e.arg == 0) { Why(why, whySize, "a hero of the party is required"); return V_ARG; }
            break;
    }
    return CheckFloats(e, why, whySize);
}

inline uint8_t CheckFloats(const CmdEvent& e, char* why, size_t whySize) {
    if (!InRange(e.pointer[0], kPointerMin, kPointerMax) || !InRange(e.pointer[1], kPointerMin, kPointerMax)) {
        Why(why, whySize, "the pointer is outside any game frame"); return V_FLOAT;
    }
    if (!InRange(e.camera[0], kWorldMin, kWorldMax) || !InRange(e.camera[1], kWorldMin, kWorldMax) ||
        !InRange(e.world[0], kWorldMin, kWorldMax) || !InRange(e.world[1], kWorldMin, kWorldMax)) {
        Why(why, whySize, "the camera or the world point is outside any map"); return V_FLOAT;
    }
    if (!InRange(e.zoom, kZoomMin, kZoomMax)) { Why(why, whySize, "the zoom is outside 0.05..16"); return V_FLOAT; }
    if (!InRange(e.viewport[0], kViewportMin, kViewportMax) || !InRange(e.viewport[1], kViewportMin, kViewportMax)) {
        Why(why, whySize, "the viewport is outside 16..16384"); return V_FLOAT;
    }
    return V_OK;
}

// CmdProto::Decode + CheckEvent
inline uint8_t CheckEventBytes(const uint8_t* p, size_t n, bool fromHost, CmdEvent& e, char* why, size_t whySize) {
    std::memset(&e, 0, sizeof(e));
    const CmdProto::DecodeResult d = CmdProto::Decode(p, n, e);
    switch (d) {
        case CmdProto::D_OK:       break;
        case CmdProto::D_SIZE:     Why(why, whySize, "an event of another size"); return V_SIZE;
        case CmdProto::D_KIND:     Why(why, whySize, "a kind that does not exist"); return V_KIND;
        case CmdProto::D_RESERVED: Why(why, whySize, "a reserved kind (not executed by this build)"); return V_KIND;
        case CmdProto::D_CATEGORY: Why(why, whySize, "category above 2 (a HUD command: other than 0)"); return V_CATEGORY;
        case CmdProto::D_FLAGS:    Why(why, whySize, "flags / the argument's kind"); return V_FLAGS;
        case CmdProto::D_FLOAT:    Why(why, whySize, "a float that is not finite or out of +-1e6 / the zoom out of 0.01..100"); return V_FLOAT;
    }
    return CheckEvent(e, fromHost, why, whySize);
}

// a control record of an INPUT frame (coop_proto_lockstep.h): only the host's, only the kinds this build makes
inline uint8_t CheckCtl(uint8_t kind, const uint8_t* data, size_t len, bool fromHost, char* why, size_t whySize) {
    if (!fromHost) { Why(why, whySize, "a control record from a client"); return V_CTL; }
    if (kind == LockProto::C_SET_DELAY) {
        if (len != 1 || data[0] > LockProto::kMaxDelay) { Why(why, whySize, "SET_DELAY of a wrong size or value"); return V_CTL; }
        return V_OK;
    }
    if (kind == LockProto::C_SAVE_POINT || kind == LockProto::C_SAVE_NAMED) {
        if (len != 0) { Why(why, whySize, "SAVE_POINT with a payload"); return V_CTL; }
        return V_OK;
    }
    // WP-41: CONFIRM_CLOSE; the two test kinds pass here and are executed only by a process in test mode (coop_flow)
    if (kind == LockProto::C_CONFIRM_CLOSE || kind == LockProto::C_TEST_WIN || kind == LockProto::C_TEST_TAKE) {
        if (len != 0) { Why(why, whySize, "CONFIRM_CLOSE / TEST with a payload"); return V_CTL; }
        return V_OK;
    }
    Why(why, whySize, "a control kind this build does not make (DROP_PLAYER, DESELECT_ALL, TEST_CHEAT, unknown)");
    return V_CTL;
}

// A whole INPUT payload of player `sender` (the host stamped the number): its structure, its control records, every
// command - what the bytes decide. badEvent = the index of the refused command (-1: the structure or a control record).
inline uint8_t CheckInput(const uint8_t* p, size_t n, uint8_t sender, int* badEvent, CmdEvent* badEv, char* why, size_t whySize) {
    if (badEvent) *badEvent = -1;
    LockProto::InputView v;
    const LockProto::InputErr pe = LockProto::ParseInput(p, n, v);
    if (pe != LockProto::InputErr::None) { Why(why, whySize, LockProto::InputErrText(pe)); return V_STRUCTURE; }
    const bool fromHost = sender == LockProto::kHostPlayer;
    size_t off = 0;
    for (unsigned i = 0; i < v.h.nCtl; ++i) {
        const uint8_t kind = v.ctl[off], len = v.ctl[off + 1];
        const uint8_t r = CheckCtl(kind, v.ctl + off + 2, len, fromHost, why, whySize);
        if (r != V_OK) return r;
        off += 2u + len;
    }
    off = 0;
    for (unsigned i = 0; i < v.h.nEvents; ++i) {
        const uint8_t len = v.events[off];
        CmdEvent e;
        const uint8_t r = CheckEventBytes(v.events + off + 1, len, fromHost, e, why, whySize);
        if (r != V_OK) {
            if (badEvent) *badEvent = static_cast<int>(i);
            if (badEv) *badEv = e;
            return r;
        }
        off += 1u + len;
    }
    return V_OK;
}

// ---- the session's messages (coop_session; docs\COOP_PLAN.md appendix B, application types 0x30..0x4F) --------------
enum : uint8_t {
    T_HELLO      = 0x30,   // client -> host: who I am (protocol 2: kHelloLen bytes; protocol 1 had 112 - refused with its reason)
    T_WELCOME    = 0x31,   // host -> client: accepted
    T_REJECT     = 0x32,   // host -> client: refused - u8 reason, u8 0, the reason in Polish (ASCII)
    T_SYNC_READY = 0x33,
    T_SYNC_GO    = 0x34,
    T_SYNC_ABORT = 0x35,
    T_PARK       = 0x36,
    T_SYNC_BEGIN = 0x37,   // WP-22: host -> client: a SYNC begins - the file (FILE_* kind kFileSave) follows
    T_STATUS     = 0x38,   // WP-41: either way: what the sender does now (kStatusLen; ST_*) - the other's status line
};
// WP-41: protocol 7 - STATUS (8 B): +0 u8 kind (ST_*) | +1 u8 0 | +2 u16 the host's [Coop] StoryClose in seconds (0 = off;
// a client sends 0) | +4 u32 0. Sent when the kind changes and to a client right after WELCOME. Session commands
// CONFIRM_CLOSE (0x45) and the test kinds 0x46 / 0x47 (no payload).
inline constexpr size_t kStatusLen = 8;
enum : uint8_t { ST_NONE = 0, ST_READING = 1, ST_CHOOSING = 2, ST_GOING_ON = 3, ST_LAST = ST_GOING_ON };
// WP-22: protocol 3 - the SYNC with the host's save file (docs\COOP_PLAN.md §3.5, appendix B). HELLO / WELCOME as in 2.
// WP-INT-1: protocol 4 - HELLO's layout as in 2 / 3, but the HUD band (+116) is no hard condition and out of the identity
// digest: the simulation's camera limits use the canonical band on every machine (widescreen_patch SetCoopSimBand)
// WP-32: protocol 5 - SYNC_GO carries the lock table (+48, 16 bytes): the owners of the selection by party index (a nibble
// each, index 0 in the low nibble of byte 0: 0..3 a player, 0xF none) in bytes 0..7, the owners a cutscene noted (its code 28)
// in bytes 8..15 the same way; HELLO / WELCOME as in 4
// WP-LAN-2: protocol 6 - no silent SYNC stall: SYNC_READY status RS_H0 (the client loaded the file but could not take
// H0; RS_LOAD also when the game's load said no), SYNC_ABORT reason 4 (the host could not take H0 of its own load: no
// SYNC from it, sync id 0), both bytes checked (an unknown value = V_CTL); category 1 subtype 3 flags may hold the
// MIDDLE button (0x04 click, 0x20 double click, 0x100 pressed - Pointer::Update 0x00628210), subset of 0x1FF.
// HELLO / WELCOME / SYNC_GO as in 5
// WP-32b: protocol 8 - the INPUT frames carry the HUD's kinds K_HUD_HERO_STATE / K_HUD_PANEL_ACTION (coop_proto_cmd.h,
// CheckHud) - a build of protocol 7 would refuse them as reserved kinds (a protocol error of the sender)
// WP-61: protocol 9 - the INPUT frames carry the camp's kind K_CAMP_ACTION (SEND, CheckCamp); a build of protocol 8 would
// refuse it as a reserved kind
// 1.4.2: protocol 10 - the INPUT frames carry the session requests K_SESSION_REQUEST (any player's quick save / menu save /
// friendly fire, CheckRequest); SYNC_GO's flags bit 1 = the friendly fire is OFF (a build of protocol 9 would refuse both)
// 1.4.3: protocol 11 - the game's x87 sin / cos / tan / atan / acos / pow in software (coop_fpu): a 1.4.2 partner computes
// other last bits on another processor
// 1.4.4: protocol 12 - an arrow's flight flag among the volatile fields (coop_det, docs\coop\NET2.md): a 1.4.3 partner stops a
// landed arrow in its drawing, a tick apart from this build
inline constexpr uint16_t kSessionProto = 12;   // WP-41: STATUS, CONFIRM_CLOSE; WP-32b: the HUD's commands; WP-61: CAMP_ACTION
// the file of a SYNC: FILE_* kind 1, host -> client, a save of the game ("GSHR", version 0x30), at most 8 MB; tag0 = the
// SYNC's id, tag1 = the level id of the header (+8)
inline constexpr uint8_t  kFileSave = 0x01;
inline constexpr uint32_t kFileSaveMin = 64;
inline constexpr uint32_t kFileSaveMax = 8u * 1024u * 1024u;
inline constexpr uint8_t  kSaveMagic[8] = { 'G', 'S', 'H', 'R', 0x30, 0, 0, 0 };
// SYNC_BEGIN (32 B): +0 u32 sync id | +4 u8 reason (SR_*) | +5 u8 flags (bit 0: the profile fields below) | +6 u16 the
//   host's last epoch | +8 u32 level id | +12 u32 file size | +16 u32 file CRC-32 | +20 u32 profile +0x1C | +24 u8 profile
//   +0x53 | +25 u8 0 | +26 u16 0 | +28 u32 0
// SYNC_READY (72 B): +0 u32 sync id | +4 u32 file size | +8 u32 file CRC | +12 u64 H0 core | +20 u64 H0 camera | +28 u64 H0
//   total (log) | +36 u32 level tick of H0 | +40 u16 last epoch | +42 u8 status (RS_*) | +43 u8 0 | +44 file[28]
// SYNC_GO (64 B): +0 u16 epoch | +2 u8 members | +3 u8 D0 | +4 u16 N | +6 u16 flags (bit 0: profile fields) | +8 u32 seed
//   (the shared generator at the epoch's start; 0 = none) | +12 u64 the host's H0 core | +20 u64 its camera | +28 u32 its file
//   CRC | +32 u32 its size | +36 u32 sync id | +40 u32 profile +0x1C | +44 u8 +0x53 | +45 u8 0 | +46 u16 0 | +48 u8 the lock
//   table [16] (WP-32, protocol 5: see kSessionProto)
// SYNC_ABORT (28 B): +0 u8 reason (1 = H0 differs, 2 = the client failed, 3 = timeout, 4 = the host has no H0 of its
//   load - protocol 6) | +1 u8 1 = a new SYNC follows
//   | +2 u16 0 | +4 u32 the host's file CRC | +8 u64 its core | +16 u64 its camera | +24 u32 sync id
// PARK (4 B): +0 u16 the epoch begun without you | +2 u16 0
inline constexpr size_t kSyncBeginLen = 32, kSyncReadyLen = 72, kSyncGoLen = 64, kSyncAbortLen = 28, kParkLen = 4;
enum : uint8_t { SR_START = 1, SR_JOIN = 2, SR_RESYNC = 3, SR_RETURN = 4, SR_RETRY = 5, SR_DIVERGENCE = 6 };
enum : uint8_t { RS_OK = 0, RS_FILE = 1, RS_STORE = 2, RS_LOAD = 3, RS_H0 = 4, RS_LAST = RS_H0 };       // RS_H0: protocol 6
enum : uint8_t { SA_H0 = 1, SA_CLIENT = 2, SA_TIMEOUT = 3, SA_HOST_H0 = 4, SA_LAST = SA_HOST_H0 };      // SYNC_ABORT +0
inline const char* SyncReasonText(uint8_t r) {
    switch (r) {
        case SR_START: return "the host's load";
        case SR_JOIN: return "a player joined";
        case SR_RESYNC: return "a resync on request";
        case SR_RETURN: return "a player returned";
        case SR_RETRY: return "the retry after SYNC_ABORT";
        case SR_DIVERGENCE: return "a divergence";
        default: return "?";
    }
}
// a level id of a save's header: two capital letters ("HE", "SA", ...), the upper half zero
inline bool LevelIdOk(uint32_t id) {
    const uint8_t a = uint8_t(id), b = uint8_t(id >> 8);
    return (id >> 16) == 0 && a >= 'A' && a <= 'Z' && b >= 'A' && b <= 'Z';
}
inline constexpr size_t kHelloV1Len = 112;            // WP-21b's HELLO (still let through by the transport: refused with its reason)
                                                      // (protocol 2's HELLO has kHelloLen bytes too - refused by its version)
inline constexpr size_t kHelloLen = 256;
inline constexpr size_t kWelcomeV1Len = 40;
inline constexpr size_t kWelcomeLen = 48;             // + the host's identity digest
inline constexpr int    kGroups = 11;                 // the data manifest's groups (GroupName)

// HELLO (protocol 2), little-endian:
//   +0 u16 version | +2 u16 last epoch | +4 u32 CRC-32 of winmm.dll | +8 u32 its size | +12 u32 Game.exe's size (log)
//   +16 u32 its PE time stamp (log) | +20 u32 CRC of its code and data (ExeIdentity; the hard condition) | +24 u16 x87 word
//   +26 u8 InputDelay (not binding) | +27 u8 flags (bit 0: test mode) | +28 name[32] | +60 CPU[48]
//   +108 u16 Game.exe's PE Characteristics (log; 0x0020 = LARGE_ADDRESS_AWARE) | +110 u16 language (the folder's number)
//   +112 u8 Renderer | +113 u8 FullHeightView | +114 u8 UIScale (INI) | +115 u8 the interface's factor in force
//   +116 u16 the local HUD band of the camera (FullHeightView ? 80 x factor : 80; log only since protocol 4 - the
//            simulation's camera limits use the canonical 80 on every machine)
//   +118 u16 internal width | +120 u16 height | +122 u8 HDView | +123 u8 SmoothZoom | +124 u32 profile +0x1C (log)
//   +128 u8 profile +0x51 | +129 u8 +0x53 | +130 u16 0 | +132 u32 files in the manifest | +136 u64 the manifest's digest
//   +144 u8 groups (kGroups) | +145 u8 0 | +146 u16 0 | +148 kGroups x u64 the groups' digests | +236 u32 tick ms (log)
//   +240 u64 the identity digest (IdentityDigest of the hard fields) | +248 u64 0
enum : size_t {
    H_VERSION = 0, H_EPOCH = 2, H_BUILD_CRC = 4, H_BUILD_SIZE = 8, H_EXE_SIZE = 12, H_EXE_STAMP = 16, H_EXE_CODE = 20, H_X87 = 24,
    H_DELAY = 26, H_FLAGS = 27, H_NAME = 28, H_CPU = 60, H_EXE_CHAR = 108, H_LANG = 110, H_RENDERER = 112, H_FULLH = 113,
    H_UISCALE = 114, H_UIFACTOR = 115, H_BAND = 116, H_WIDTH = 118, H_HEIGHT = 120, H_HDVIEW = 122, H_SMOOTHZOOM = 123,
    H_PROF1C = 124, H_PROF51 = 128, H_PROF53 = 129, H_FILES = 132, H_MANIFEST = 136, H_NGROUPS = 144, H_GROUPS = 148,
    H_TICKMS = 236, H_DIGEST = 240,
};
static_assert(H_GROUPS + kGroups * 8 <= H_TICKMS, "HELLO groups overlap");
// WELCOME (protocol 2): +0 u16 version | +2 u8 the client's player number | +3 u8 D0 | +4 u16 N | +6 u16 0 | +8 name[32]
//   | +40 u64 the host's identity digest (the client compares it with its own - a host that skipped a check is left)
enum : size_t { W_VERSION = 0, W_PLAYER = 2, W_D0 = 3, W_DEEP = 4, W_NAME = 8, W_DIGEST = 40 };

// REJECT reasons
enum : uint8_t { RJ_VERSION = 1, RJ_BUILD = 2, RJ_EXE = 3, RJ_STATE = 4, RJ_LANG = 5, RJ_DATA = 6, RJ_SETTINGS = 7 };

// the manifest's groups: DATA\<dir> by the first folder, the language folder split into its texts and the rest
inline const char* GroupName(int g) {
    static const char* const kNames[kGroups] = {
        "DATA\\Levels", "DATA\\Characters", "DATA\\Animations", "DATA\\Configuration", "DATA\\Text", "DATA\\Interface",
        "DATA\\Sounds", "DATA\\Musics", "DATA (other files)", "<lang>\\Data\\Text", "<lang> (other files)" };
    return (g >= 0 && g < kGroups) ? kNames[g] : "?";
}

inline uint64_t Fnv64(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
inline constexpr uint64_t kFnv64Init = 14695981039346656037ull;

// The hard part of a HELLO in one number (the host puts its own into WELCOME): protocol, build, Game.exe's code and data,
// language, the data manifest, Renderer = 1 (protocol 4: no HUD band - it is canonical in the simulation).
inline uint64_t IdentityDigest(const uint8_t* hello) {
    uint64_t h = kFnv64Init;
    h = Fnv64(h, hello + H_VERSION, 2);
    h = Fnv64(h, hello + H_BUILD_CRC, 8);
    h = Fnv64(h, hello + H_EXE_CODE, 4);
    h = Fnv64(h, hello + H_LANG, 2);
    h = Fnv64(h, hello + H_RENDERER, 1);
    h = Fnv64(h, hello + H_FILES, 12);
    return h;
}

// ---- Game.exe's identity (the coordinator, 2026-11-30): the code and data, not the whole file ------------------------
// Two of the user's PCs have Game.exe files differing in ONE byte - file offset 0x116, the PE header's Characteristics
// (0x012F here, 0x010F on the laptop: the LARGE_ADDRESS_AWARE bit of a "4GB patch") - and replay the same simulation.
// So the handshake compares a CRC-32 over the sections with code or initialised data (not .rsrc / .reloc: resources and
// relocations are no logic): each one's name, virtual address, virtual size, raw size, flags and raw bytes, plus the
// entry point, the image base and the image size. Left out: the DOS stub, Characteristics, CheckSum, the time stamp, the
// linker versions, DllCharacteristics, the stack / heap sizes - fields a patch tool may touch without touching the code.
struct ExeId {
    bool     ok;
    uint32_t codeCrc;          // the hard condition
    uint32_t size, stamp;      // the file's size, the PE time stamp (logged)
    uint16_t characteristics;  // FileHeader.Characteristics (logged)
    uint16_t sections;         // sections in the CRC
    uint32_t codeBytes;        // raw bytes in the CRC
};
inline uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
inline uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

inline bool ExeIdentity(const uint8_t* f, size_t n, ExeId& id) {
    std::memset(&id, 0, sizeof(id));
    id.size = static_cast<uint32_t>(n);
    if (n < 0x40 || f[0] != 'M' || f[1] != 'Z') return false;
    const uint32_t nt = Rd32(f + 0x3C);
    if (nt > n || n - nt < 24 || std::memcmp(f + nt, "PE\0\0", 4) != 0) return false;
    const uint16_t nSec = Rd16(f + nt + 6), optSize = Rd16(f + nt + 20);
    id.stamp = Rd32(f + nt + 8);
    id.characteristics = Rd16(f + nt + 22);
    const size_t opt = nt + 24;
    if (n - opt < optSize || optSize < 0x60 || Rd16(f + opt) != 0x10B) return false;    // PE32 only
    uint32_t crc = 0;
    // the entry point, the image base, the image size
    crc = NetProto::Crc32(crc, f + opt + 16, 4);
    crc = NetProto::Crc32(crc, f + opt + 28, 4);
    crc = NetProto::Crc32(crc, f + opt + 56, 4);
    const size_t secTab = opt + optSize;
    if (nSec == 0 || nSec > 96 || secTab > n || n - secTab < size_t(nSec) * 40) return false;
    for (unsigned i = 0; i < nSec; ++i) {
        const uint8_t* s = f + secTab + size_t(i) * 40;
        const uint32_t ch = Rd32(s + 36);
        if (!(ch & (0x00000020u | 0x00000040u))) continue;                          // code / initialised data
        if (!std::memcmp(s, ".rsrc\0\0\0", 8) || !std::memcmp(s, ".reloc\0\0", 8)) continue;
        const uint32_t rawSize = Rd32(s + 16), rawPtr = Rd32(s + 20);
        if (rawPtr > n || rawSize > n - rawPtr) return false;
        crc = NetProto::Crc32(crc, s, 8);           // name
        crc = NetProto::Crc32(crc, s + 8, 4);       // virtual size
        crc = NetProto::Crc32(crc, s + 12, 4);      // virtual address
        crc = NetProto::Crc32(crc, s + 16, 4);      // raw size
        crc = NetProto::Crc32(crc, s + 36, 4);      // flags
        crc = NetProto::Crc32(crc, f + rawPtr, rawSize);
        ++id.sections;
        id.codeBytes += rawSize;
    }
    if (!id.sections) return false;
    id.codeCrc = crc;
    id.ok = true;
    return true;
}

} // namespace Coop::ValidProto

#if SHERWOODFIX_COOP
#include "coop.h"

namespace Coop::Valid {
    using ValidProto::Reason;

    struct Info {
        uint8_t  reason;            // ValidProto::Reason
        int      event;             // the refused command's index in its frame (-1 = none / the frame / a control record)
        uint8_t  cat;
        uint16_t code;
        uint32_t param, arg;
        char     why[112];
    };

    // At receipt (coop_session, game thread, BEFORE the lockstep core): a whole INPUT payload of player `sender` (stamped by
    // the host). Everything the bytes decide, and - where the level's state can be read now (a level runs, no load) - the
    // hero ids (a hero of this level's party, now or before) and the heroes' actions. false = a protocol error.
    bool OnReceipt(const uint8_t* p, size_t n, uint8_t sender, Info& info);

    // At the sender (coop_session, the frame being closed): the same rules for a local command - a correct player never
    // sends what the others refuse. false = not sent (logged by the caller).
    bool OnSend(const CmdProto::CmdEvent& e, uint8_t player, Info& info);

    // At execution (coop_cmd, the command stage of the tick - the same state on every machine): the command rebuilt from
    // checked scalars. Skip = not executed (the hero left the party meanwhile); Refuse = not executed AND a protocol
    // error of its sender (an id that was never a hero of this level, an action the hero does not have).
    enum class Verdict : uint8_t { Ok, Skip, Refuse };
    struct Exec {
        uint8_t  kind;              // CmdProto::K_* (WP-32b: the HUD's kinds too)
        uint32_t cat, code, param;
        uint32_t argPtr;            // the hero (pointer of THIS machine) or 0
        uint32_t targetPtr;         // WP-32b: K_HUD_PANEL_ACTION's drop - the target hero (pointer of THIS machine)
        float    pos[2];            // category 1: the event's position
        float    camera[2], zoom, viewport[2], world[2];
        bool     hasWorld;
        bool     clamped;           // the world point or the camera was moved into the map
    };
    Verdict OnExecute(uint8_t* E, const CmdProto::CmdEvent& e, uint8_t player, Exec& out, Info& info);

    // The command stage (coop_cmd, before the commands of the tick): the party's ids join the level's set; a new RHGame
    // (coop_cmd, when the translator objects are made / released) starts the set anew.
    void NoteParty(uint8_t* E);
    void LevelReset();

    // counters of coop_session's own drops (the order of the session's messages; the core's rejections)
    void CountOrder();
    void CountCore();

    // ---- the handshake's data (coop_session HELLO) --------------------------------------------------------------------
    struct Manifest {
        bool     done, ok;
        uint16_t lang;              // the language folder's number (1045); 0 = none found
        char     langDir[16];
        uint32_t files, contentFiles;
        uint64_t contentBytes;
        uint64_t all;
        uint64_t group[ValidProto::kGroups];
        uint32_t groupFiles[ValidProto::kGroups];
        uint32_t ms;
    };
    // DATA\ (without Savegame* and *.log) and the language folder: per group the sorted list of (path, size) and, for the
    // files of the logic (DATA\Levels *.rhm / *.scb / *.rhp, Characters, Animations, Configuration, Text, robinhood.dic,
    // <lang>\Data\Text), the CRC-32 of the content. Computed once per process (the first co host / co join), then cached.
    const Manifest& GetManifest();
    // Game.exe's identity over its code and data (ValidProto::ExeIdentity of the file on disk) - once per process
    const ValidProto::ExeId& GetExeId();

    bool Install();                 // from Session::Install(): "co valid"
    void Describe(char* out, size_t size);
}
#endif
