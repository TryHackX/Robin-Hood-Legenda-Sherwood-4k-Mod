#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// WP-LAN-1 (docs\coop\WP-LAN-1.md): the co-op session WITHOUT the harness, driven by [Coop] of SherwoodFix.ini - a thin,
// safe slice of the F10 page (WP-50) for the first test of two people on a home network.
//   * [Coop] AutoSession=1 (the default outside test mode; test mode: the INI's AutoSession=1 or SHERWOODFIX_COOP_AUTO=1):
//     - Role=host: the network starts (as "co host": Port, Bind / BindAddress, Password; test mode: 127.0.0.1 only) when a
//       level of the host runs - in the pulse once the level is there (Live context), at the latest in tick stage 255, before
//       the session's stage 260 could begin an epoch of the host alone. The first epoch then WAITS at the load's tick 0 for
//       the first client (Session::SetHoldForPlayer); his WELCOME brings the SYNC of that load (WP-22), both begin together.
//       A level that began without a load (a mission started, not loaded) gets its load from the SYNC's own save (coop_session).
//     - Role=join: in the game's main menu (Sync::MainMenuUp) the network starts as "co join" ([Coop] Address, Port,
//       Password); a failed attempt is tried again after 3 s, except a refusal that would not change by itself (a wrong
//       password - three of them ban the address for 10 minutes at the host -, another version, another game or data:
//       REJECT) - the status line says why, the client stops trying. After the end of a session the client joins again
//       from the main menu.
//   * the status line: one line of the panel's letters (SettingsMenu::DrawLabel), top centre of the presented picture,
//     LOCAL (the presenter's texture after the frame - never the game's surfaces): "CO-OP: CZEKAM NA GRACZA", "LACZENIE",
//     "SYNCHRONIZACJA", "GRA - D=3, PING 2 MS", "CZEKAM NA DRUGIEGO GRACZA", "ROZLACZONO" ... Owner of the facade's point
//     DrawOverlay (until WP-50's page takes it over).
// Tick stage 255 kLanStart (before), pulse 450 kPulseLan. Verb: "co lan" (the state and the line). Log: "Coop: lan - ...".
namespace Coop::Lan {
    bool Install();     // from Coop::Install(), after Session::Install
    // WP-40 (coop_modal): a short notice in place of the status line for `ms` (the Esc menu's refusals); game thread
    void Notice(const char* text, unsigned ms);
    // WP-40: the client left the session through the Esc menu - no more joining from the main menu (the line says why)
    void StopJoining(const char* why);

    // WP-50 (coop_ui - the F10 page "KOOPERACJA", docs\coop\WP-50.md). The stage and the pulse are registered always, so the
    // page can start the flow above in a run without AutoSession. Game thread unless said otherwise.
    enum Req { kReqNone = 0, kReqOpen = 1, kReqJoin = 2, kReqLeave = 3 };
    // Done in the next pulse (Live context): kReqOpen / kReqJoin - the AutoSession flow from now on in this run (the host opens at
    // its level - at once when one runs; a client joins from the main menu, again after a failed attempt); kReqLeave - the
    // network ends (BYE), the host's hold for a player is let go, no automatic start or joining any more in this run.
    void Request(int req);
    bool Armed();                                   // the flow runs (AutoSession=1, or started on the page)
    void SetRole(bool host);                        // the page's role switch (no network session, outside a level)
    void StatusText(char* out, size_t size);        // the status line now ("" = none); any thread
}
#endif
