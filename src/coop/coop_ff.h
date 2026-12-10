#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include <cstddef>
#include <cstdint>
// 1.4.2: the friendly fire switch (the players' request, 2026-12-10: "some combat elements hit an area - we want to turn
// off harm between our own heroes"). ON = as the game does; OFF = an attack of a hero of the party does not harm another
// hero of the party (docs\coop\FRIENDLY_FIRE_RE.md: where the game applies the harm).
// The value is the SESSION's, the same on every machine at every tick (the simulation depends on it): the host's [Coop]
// FriendlyFire (default 1) at the epoch's start - SYNC_GO's flags bit 1 tells the clients - and then any player's request
// K_SESSION_REQUEST(kReqFriendlyFire) from the F10 page, done at the frame's tick everywhere. Alone (no epoch) the game's
// own rule applies.
namespace Coop::Ff {
    bool Install();
    bool SessionOn();                               // the session's value now (game thread)
    bool Active();                                  // harm between heroes is being filtered now (an epoch, value OFF)
    void Execute(bool on, uint32_t tick, int player);   // coop_cmd: a player's request at this tick (every machine)
    void EpochStart(bool on);                       // coop_session: the epoch's value (the host's own / its SYNC_GO)
    bool HostValue();                               // the host: the value it sends in SYNC_GO
    void Describe(char* out, size_t size);
}
#endif
