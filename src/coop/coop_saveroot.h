#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// The co-op process's own save folder (docs\COOP_PLAN.md D14, §2.3; WP-13; notes docs\coop\WP-13.md).
//
// The game takes its save folder from one string, "Data\Savegame" at 0x006A7298, used by six operands in WinMain
// (0x0040A5E2 mov edi / 0x0040A5F2 push - the profile manager's folder string 0x006C05E0; 0x0040A727 / 0x0040A737 -
// does the folder exist; 0x0040A77B / 0x0040A78B - create it). Install() points the six at this module's string
// before WinMain runs, so a co-op process reads and writes its profiles, Continue, Restart, quick saves and the
// session's files only there ([Coop] SaveRoot, default Data\Savegame_coop; in test mode SHERWOODFIX_SAVEROOT). The
// player's Data\Savegame is never used by such a process - a SaveRoot that resolves to it, into it or to a folder
// that holds it is refused (the default is taken instead).
//
// The folder gets a COPY of the profiles (Profiles + every Profile_*\ file of Data\Savegame) when it has no Profiles
// yet - the player's saves are only read. In the laboratory (SHERWOODFIX_LAB) it is refreshed from the mirror's
// Data\Savegame at every start, so a fixture put back by coop_lab.ps1 -ResetSaves is what the run sees (files of
// the co-op folder that Data\Savegame does not have stay).
//
// Not a hook: six data operands of Game.exe's code, checked byte by byte (the instruction and the old address) and
// written all or none. "co saveroot" shows the state.
namespace Coop::SaveRoot {
    bool Install();             // Coop::Install (DllMain, before WinMain): the operands
    void LateInit();            // Coop::LateInit (Game.exe's entry point, before WinMain): the profile copy
    bool Active();              // the operands point at the co-op folder
    const char* Root();         // the folder as the game gets it (e.g. "Data\Savegame_coop")
    const char* FullPath();     // the same, full
    void Describe(char* out, size_t size);
}
#endif
