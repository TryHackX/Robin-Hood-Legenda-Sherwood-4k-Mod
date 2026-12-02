#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
// WP-50 (docs\coop\WP-50.md): the F10 panel's second page "KOOPERACJA" - only in a SHERWOODFIX_COOP build (the public
// build's panel has no such page). This module is the page's model: its rows, their values, the changes, the text being
// typed; settings_menu.cpp draws it with the panel's letters and feeds it the keys and clicks.
//   * settings, saved into [Coop] of SherwoodFix.ini at once: the role (WYLACZONA / GOSPODARZ / DOLACZ - Enabled, Role),
//     the host's address, the port, the password (shown or hidden; a new one generated at the host), the name, the markers
//     and their names, StoryClose (the host's). Applied without a new start of the game where the session allows it: the
//     markers at once, StoryClose at the host at once, the address / port / password / name at the next start of the
//     network; the role at once only between GOSPODARZ and DOLACZ in the main menu with co-op on and no session - else the
//     row says "PO RESTARCIE" (co-op's hooks are decided at the game's start);
//   * the session's state, read only: its state, the players (slot and name), the ping and D, the last message (the status
//     line of coop_lan);
//   * the actions "OTWORZ SESJE" (host), "DOLACZ" (client), "ROZLACZ" - coop_lan's flow of [Coop] AutoSession started from
//     the page (Lan::Request), so the LAN scripts and the page drive one and the same thing.
// Main thread (the panel's Poll and the presenter's drawing) only.
namespace Coop::Ui {
    int  Rows();
    bool Selectable(int row);                       // the read-only lines are skipped by the arrows
    int  Next(int row, int dir);                    // the next selectable row that way (wraps); row -1 = the first
    bool StatusRow(int row);                        // a read-only line (the hint colour)
    bool WideRow(int row);                          // a line without a label: its value over the whole row (the message)
    const char* Label(int row);
    void Value(int row, char* out, int n);          // upper case (the panel's letters)
    const char* Unavailable(int row);               // why the row cannot be changed now (nullptr: it can)
    // A change: dir +1 = Enter / right / click (a text row starts its editing, an action runs), -1 = left / right click.
    // Returns 1 when the page asks for the first page of the panel.
    int  Step(int row, int dir);
    bool Editing();
    void EditKey(int dik);                          // a key going down while a text is typed (DirectInput scan code):
                                                    // letters, digits, '.', '-', space; Backspace, Delete (all), Enter
                                                    // (keep), Esc (drop)
    void EditCancel();
    // the hint line of the row (or of the text typed); true = the panel appends its page / close keys
    bool Hint(int row, char* out, int n);
    void Summary(char* out, int n);                 // the value of the first page's row "KOOPERACJA"
    void Describe(int sel, char* out, int n);       // the test command "settings state" on this page
    void Refresh();                                 // the session's state for this frame (call before the rows)
}
#endif
