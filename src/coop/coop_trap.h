#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// Hardware read traps - TEST MODE ONLY (docs\COOP_PLAN.md §4.3 "Pułapki sprzętowe", §4.1 item 16, A1.6; WP-11a; notes
// docs\coop\WP-11a.md).
//
// What reads the LOCAL fields (camera, viewport, zoom, the zoom flags, the camera's follow state, the live translator's
// bytes, the zone under the pointer, the hover marks ...) while the simulation runs? The debug registers DR0-DR3 of the
// game's thread watch up to four aligned fields of at most 4 bytes (R/W = 11: every read and every write) from the
// command stage to the end of the tick attempt:
//   window C  stage 390 .. stage 599 "before" - the command phase (coop_cmd, context Command) and the other "before"
//             parts (context Live until 500, Tick from 500);
//   window E  o_EngineTick itself (context Tick) - the stage 599 "before" up to the first "after" part (priority 1);
//   window A  the "after" parts (context Tick) up to the stage 999 "after", where the registers are cleared.
// A dialog loop opened inside a phase (its own game loop, drawing) suspends the traps for its time (Cmd's dialog
// observer). A vectored exception handler (registered first) takes each EXCEPTION_SINGLE_STEP whose DR6 names one of
// our registers and counts the site: (the EIP after the access - a data breakpoint traps after the instruction -,
// the field), the windows and contexts it was seen in, the first / last session tick, the count, and at the first hit
// up to six return addresses of Game.exe found on the stack. Nothing is logged in the handler, nothing allocated;
// the handler never reads a watched field. The instruction itself (read or write, the function) is found offline
// from tools\out\Game.exe.asm (tools\out\coop\wp11a\trapsites.py).
//
// Four fields at a time, so the fields come in GROUPS that take turns every N ticks of the session (one recording,
// every field watched in some of its ticks). The registers are set on the game's thread itself: SetThreadContext of
// the current thread (method A) or, if that does not work, a software exception whose context gets the registers
// (method B) - which one works is decided by a self-test at Install (a trap on a variable of this module).
//
// Fields (co trap list): E+off engine ([0x006C0FA8]), L+off the LIVE translator (Cmd::LiveObject - the local one; in
// the tick the WORLD's object stands in [0x006C0C4C] / E+0x68), W+off the world's translator object, P+off player 0's
// translator object, H[n]+off hero n of the party (E+0x493C, 1 = the first), S[n]+off hero n's sprite object
// ([hero+0x50]: position, animation), A+addr an absolute address; ":LEN" 1, 2, 4 (aligned down to LEN). Named fields:
// camx, camy, zoom, vpw ... (co trap list). "always" after the spec: the registers stay set between the ticks too
// (window L - drawing, menus, the sound update; no dialog suspension) - to see who WRITES a field outside the tick.
//
// Test sessions: the module sees "co rec NAME" / "co play NAME [TAG]" / "co stop" of coop_test (asked before it,
// answers nothing) and writes at the session's end <game>\tools\out\harness\coop_<s>_<tag>_trap.txt (one line per
// site). In test mode SHERWOODFIX_COOP_TRAP=<spec> (and SHERWOODFIX_COOP_TRAPEVERY=N) arm the traps from the session's
// tick 0 without a verb.
//
// A1.2 (f) helper: "co sound off|on|state" - the game's own sound switch (0x005A79F0 stop / 0x005A7900 start on the
// sound manager [0x006C1070], the calls RHGame's destructor and the options make; [snd+0x20B] = sound on) on the game's
// thread at the next tick; SHERWOODFIX_COOP_SOUND=off does it at the session's tick 0. SHERWOODFIX_COOP_ATSTART=
// "verb args;..." runs those "co" commands at the session's tick 0 on the game's thread (e.g. "noise game" of coop_det:
// the original ambient noise from the first tick - the measurement "before / after the hook" of WP-10b).
//
// Verbs: co trap help | set SPEC [every N] | off | list | stat | dump [NAME] | clear ; co sound off|on|state.
// SPEC = default | G[;G..] (at most 16 groups), G = F[,F..] (at most 4 fields).
// Tick stages: 390 "before" (arm, window C; a session armed by the verbs starts; the sound switch), 599 "before"
// (window E), 1 "after" (window A), 999 "after" (the registers cleared). Loop pass 600: files, level end.
namespace Coop::Trap {
    bool Install();     // from Coop::Install() (the WP-INT line in coop.cpp) - test mode only; BEFORE Cmd::Install
}
#endif
