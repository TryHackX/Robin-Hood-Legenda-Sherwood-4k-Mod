#define _CRT_RAND_S             // rand_s (before every header: stdlib.h declares it only then)
#include "coop_ui.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_lan.h"
#include "coop_marks.h"
#include "coop_session.h"
#include "../config.h"
#include "../logger.h"
#include "../test_harness.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_ui.h. Plain arrays only (nothing made before DllMain).
namespace Coop::Ui {
namespace {
enum Row {
    rBack, rRole, rAddress, rPort, rPassword, rShowPass, rGenPass, rName, rMarkers, rMarkerName, rStoryClose,
    rState, rPlayers, rNet, rMessage,                   // read only
    rOpen, rJoin, rLeave,
    rCount
};

// this frame's state (Refresh, main thread); the harness's "settings state" reads the copies only
Session::LanState g_s{};
bool g_armed = false;                   // coop_lan's flow runs
char g_line[200] = {};                  // coop_lan's status line (without "CO-OP: ")
char g_lastMsg[160] = {};               // the last line seen, or the page's own last word
char g_summary[48] = {};                // the first page's row

int  g_chosen = -1;                     // the role written on the page (0 off, 1 host, 2 join); -1 = as the game started
bool g_showPass = false;

int   g_msgRow = -1;                    // a short word on a row after a change (as on the first page)
char  g_msg[64] = {};
DWORD g_msgUntil = 0;

int  g_edit = -1;                       // the text row being typed
char g_buf[64] = {};
int  g_len = 0;

constexpr int kStory[] = { 0, 10, 20, 30, 60 };     // StoryClose, seconds
constexpr int kStoryCount = static_cast<int>(sizeof(kStory) / sizeof(kStory[0]));

void Upper(char* s) {
    for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s = static_cast<char>(*s - 'a' + 'A');
}

void ShowMessage(int row, const char* text) {
    g_msgRow = row;
    std::snprintf(g_msg, sizeof(g_msg), "%s", text);
    g_msgUntil = GetTickCount() + 2500;
}

void WriteIni(const char* key, const char* value) {
    WritePrivateProfileStringA("Coop", key, value, SherwoodConfig::Get().iniPath.c_str());
}

int Running() { return !Enabled() ? 0 : (Config().host ? 1 : 2); }
int Chosen() { return g_chosen >= 0 ? g_chosen : Running(); }
const char* RoleName(int r) { return r == 1 ? "GOSPODARZ" : (r == 2 ? "DOLACZ" : "WYLACZONA"); }
bool NetRuns() { return g_s.role != 0; }
bool TextRow(int row) { return row == rAddress || row == rPort || row == rPassword || row == rName; }
int  MaxLen(int row) { return row == rPort ? 5 : (row == rName ? 15 : 63); }

void CurrentText(int row, char* out, size_t n) {
    const Settings& c = Config();
    switch (row) {
        case rAddress:  std::snprintf(out, n, "%s", c.address); break;
        case rPort:     std::snprintf(out, n, "%d", c.port); break;
        case rPassword: std::snprintf(out, n, "%s", c.password); break;
        case rName:     std::snprintf(out, n, "%s", c.name); break;
        default:        out[0] = 0; break;
    }
}

// a DirectInput scan code -> the character it types (small letters; the US layout of the letters), 0 = none
char CharOf(int dik) {
    static const char kTop[] = "1234567890";    // 0x02..0x0B
    static const char kQ[] = "qwertyuiop";      // 0x10..0x19
    static const char kA[] = "asdfghjkl";       // 0x1E..0x26
    static const char kZ[] = "zxcvbnm";         // 0x2C..0x32
    if (dik >= 0x02 && dik <= 0x0B) return kTop[dik - 0x02];
    if (dik >= 0x10 && dik <= 0x19) return kQ[dik - 0x10];
    if (dik >= 0x1E && dik <= 0x26) return kA[dik - 0x1E];
    if (dik >= 0x2C && dik <= 0x32) return kZ[dik - 0x2C];
    switch (dik) {
        case 0x0C: case 0x4A: return '-';       // minus, the keypad's
        case 0x34: case 0x53: return '.';       // full stop, the keypad's
        case 0x39: return ' ';
        case 0x47: return '7';
        case 0x48: return '8';
        case 0x49: return '9';
        case 0x4B: return '4';
        case 0x4C: return '5';
        case 0x4D: return '6';
        case 0x4F: return '1';
        case 0x50: return '2';
        case 0x51: return '3';
        case 0x52: return '0';
        default:   return 0;
    }
}

bool Allowed(int row, char c) {
    const bool digit = c >= '0' && c <= '9', letter = c >= 'a' && c <= 'z';
    switch (row) {
        case rPort:     return digit;
        case rAddress:
        case rPassword: return digit || letter || c == '.' || c == '-';
        case rName:     return digit || letter || c == '.' || c == '-' || c == ' ';
        default:        return false;
    }
}

// a password as the LAN package makes them (word-NNNN-word, small letters; tools\coop_lan\lan.ps1 New-Password)
bool NewPassword(char* out, size_t n) {
    static const char* const kWords[16] = { "las", "luk", "miecz", "szeryf", "zamek", "dab", "sowa", "lis", "wilk", "jelen",
                                            "rzeka", "most", "wieza", "kaptur", "sakwa", "grot" };
    unsigned a = 0, b = 0;
    if (rand_s(&a) != 0 || rand_s(&b) != 0) return false;
    std::snprintf(out, n, "%s-%u-%s", kWords[a % 16u], (b % 9000u) + 1000u, kWords[(a >> 8) % 16u]);
    return true;
}

void Stars(int count, char* out, size_t n) {
    size_t i = 0;
    for (; i + 1 < n && static_cast<int>(i) < (count > 24 ? 24 : count); ++i) out[i] = '*';
    out[i] = 0;
}

void BeginEdit(int row) {
    g_edit = row;
    CurrentText(row, g_buf, sizeof(g_buf));
    g_buf[MaxLen(row)] = 0;
    g_len = static_cast<int>(std::strlen(g_buf));
}

void Accept() {
    const int row = g_edit;
    Settings& c = EditConfig();
    char text[64];
    std::snprintf(text, sizeof(text), "%s", g_buf);
    for (int k = static_cast<int>(std::strlen(text)) - 1; k >= 0 && text[k] == ' '; --k) text[k] = 0;
    const char* key = "";
    switch (row) {
        case rAddress:
            std::snprintf(c.address, sizeof(c.address), "%s", text);
            key = "Address";
            break;
        case rPort: {
            const int p = std::atoi(text);
            if (p < 1 || p > 65535) { ShowMessage(row, "PORT OD 1 DO 65535"); return; }     // the text stays for a fix
            c.port = p;
            std::snprintf(text, sizeof(text), "%d", p);
            key = "Port";
            break;
        }
        case rPassword:
            if (std::strlen(text) < 8) { ShowMessage(row, "CO NAJMNIEJ 8 ZNAKOW"); return; }
            std::snprintf(c.password, sizeof(c.password), "%s", text);
            key = "Password";
            break;
        case rName:
            std::snprintf(c.name, sizeof(c.name), "%s", text);
            key = "Name";
            break;
        default:
            return;
    }
    WriteIni(key, text);
    const bool secret = row == rPassword || row == rName;
    Logger::Info("Coop: ui - [Coop] %s saved from the F10 page%s%s%s (the network's next start uses it).", key, secret ? "" : " = '",
                 secret ? "" : text, secret ? "" : "'");
    SecureZeroMemory(text, sizeof(text));
    SecureZeroMemory(g_buf, sizeof(g_buf));
    g_len = 0;
    g_edit = -1;
    ShowMessage(row, "ZAPISANE");
}

void StateText(char* out, size_t n) {
    const Session::LanState& s = g_s;
    if (!Enabled()) { std::snprintf(out, n, "WYLACZONA - ROLA I NOWY START GRY"); return; }
    if (s.elevated) { std::snprintf(out, n, "ZABLOKOWANA - GRA JAKO ADMINISTRATOR"); return; }
    if (s.role == 1) {
        if (s.inEpoch && s.members > 1) std::snprintf(out, n, "GOSPODARZ - GRA, %d GRACZY", s.members);
        else if (s.welcomed > 0) std::snprintf(out, n, "GOSPODARZ - GRACZ POLACZONY");
        else if (s.authed > 0) std::snprintf(out, n, "GOSPODARZ - GRACZ SIE LACZY");
        else std::snprintf(out, n, "GOSPODARZ - CZEKA NA GRACZA, PORT %d", Config().port);
    } else if (s.role == 2) {
        if (s.inEpoch && s.members > 1) std::snprintf(out, n, "KLIENT - GRA, %d GRACZY", s.members);
        else if (s.welcomed) std::snprintf(out, n, "KLIENT - POLACZONY");
        else if (s.lost) std::snprintf(out, n, "KLIENT - PROBA POWROTU");
        else std::snprintf(out, n, "KLIENT - LACZENIE");
    } else if (g_armed) {
        std::snprintf(out, n, "%s", Running() == 1 ? "GOSPODARZ - OTWORZY SIE W MISJI" : "KLIENT - DOLACZA Z MENU GLOWNEGO");
    } else {
        std::snprintf(out, n, "%s", s.ends > 0 ? "ZAKONCZONA" : "NIEAKTYWNA");
    }
}

void PlayersText(char* out, size_t n) {
    const Session::LanState& s = g_s;
    const int me = Session::LocalPlayer();
    char name[32];
    const uint8_t mask = static_cast<uint8_t>(s.peerMask | s.memberMask | s.lostMask);
    if (!mask) {
        Session::PlayerName(me, name, sizeof(name));
        std::snprintf(out, n, "TY: %s", name);
        return;
    }
    size_t pos = 0;
    out[0] = 0;
    for (int p = 0; p < 4; ++p) {
        if (!(mask & (1u << p)) || pos + 8 >= n) continue;
        Session::PlayerName(p, name, sizeof(name));
        const bool lost = (s.lostMask & (1u << p)) != 0;
        pos += static_cast<size_t>(std::snprintf(out + pos, n - pos, "%s%d:%s%s", pos ? "  " : "", p + 1, name,
                                                 p == me ? " (TY)" : (lost ? " (ROZL.)" : "")));
        if (pos >= n) pos = n - 1;
    }
}

void NetText(char* out, size_t n) {
    const Session::LanState& s = g_s;
    if (s.inEpoch && s.role != 0) std::snprintf(out, n, "%u MS, D=%d", s.rttMs, s.delay);
    else if (s.inEpoch) std::snprintf(out, n, "-, D=%d", s.delay);
    else if (s.role != 0) std::snprintf(out, n, "%u MS", s.rttMs);
    else std::snprintf(out, n, "-");
}
} // namespace

int Rows() { return rCount; }
bool Selectable(int row) { return row >= 0 && row < rCount && !(row >= rState && row <= rMessage); }
bool StatusRow(int row) { return row >= rState && row <= rMessage; }
bool WideRow(int row) { return row == rMessage; }

int Next(int row, int dir) {
    int r = row;
    for (int k = 0; k < rCount; ++k) {
        r = ((r + (dir < 0 ? -1 : 1)) % rCount + rCount) % rCount;
        if (Selectable(r)) return r;
    }
    return rBack;
}

const char* Label(int row) {
    switch (row) {
        case rBack:       return "< USTAWIENIA MODA (STRONA 1)";
        case rRole:       return "ROLA";
        case rAddress:    return "ADRES GOSPODARZA (DLA DOLACZ)";
        case rPort:       return "PORT";
        case rPassword:   return "HASLO SESJI";
        case rShowPass:   return "HASLO - POKAZ";
        case rGenPass:    return "HASLO - WYGENERUJ NOWE";
        case rName:       return "IMIE (WIDZI JE DRUGI GRACZ)";
        case rMarkers:    return "ZNACZNIKI NAD POSTACIAMI";
        case rMarkerName: return "IMIONA PRZY ZNACZNIKACH";
        case rStoryClose: return "OKNA MISJI ZAMYKAJA SIE SAME";
        case rState:      return "STAN SESJI";
        case rPlayers:    return "GRACZE";
        case rNet:        return "PING / OPOZNIENIE D";
        case rMessage:    return "KOMUNIKAT";
        case rOpen:       return "OTWORZ SESJE (GOSPODARZ)";
        case rJoin:       return "DOLACZ (DO GOSPODARZA)";
        case rLeave:      return "ROZLACZ";
        default:          return "";
    }
}

void Value(int row, char* out, int n) {
    const size_t size = static_cast<size_t>(n);
    const Settings& c = Config();
    out[0] = 0;
    if (row == g_edit) {
        if (row == rPassword && !g_showPass) {
            Stars(g_len, out, size);
            std::strncat(out, "_", size - std::strlen(out) - 1);
        } else {
            std::snprintf(out, size, "%s_", g_buf);
        }
        Upper(out);
        return;
    }
    switch (row) {
        case rBack:     std::snprintf(out, size, "ENTER"); break;
        case rRole:
            if (Chosen() != Running()) std::snprintf(out, size, "%s - PO RESTARCIE", RoleName(Chosen()));
            else std::snprintf(out, size, "%s", RoleName(Running()));
            break;
        case rAddress:
            if (c.address[0]) std::snprintf(out, size, "%s", c.address);
            else std::snprintf(out, size, "%s", TestHarness::Enabled() ? "127.0.0.1" : "BRAK - WPISZ");
            break;
        case rPort:     std::snprintf(out, size, "%d", c.port); break;
        case rPassword:
            if (!c.password[0]) std::snprintf(out, size, "BRAK");
            else if (g_showPass) std::snprintf(out, size, "%s", c.password);
            else Stars(static_cast<int>(std::strlen(c.password)), out, size);
            break;
        case rShowPass: std::snprintf(out, size, "%s", g_showPass ? "TAK" : "NIE"); break;
        case rGenPass:  std::snprintf(out, size, "ENTER"); break;
        case rName:
            if (c.name[0]) std::snprintf(out, size, "%s", c.name);
            else std::snprintf(out, size, "BRAK (GRACZ 1 / GRACZ 2)");
            break;
        case rMarkers:     std::snprintf(out, size, "%s", c.markers ? "TAK" : "NIE"); break;
        case rMarkerName:  std::snprintf(out, size, "%s", c.markerName ? "TAK" : "NIE"); break;
        case rStoryClose:
            if (c.storyClose <= 0) std::snprintf(out, size, "NIE - KAZDY ZAMYKA SWOJE");
            else std::snprintf(out, size, "PO %d S", c.storyClose);
            break;
        case rState:    StateText(out, size); break;
        case rPlayers:  PlayersText(out, size); break;
        case rNet:      NetText(out, size); break;
        case rMessage:  std::snprintf(out, size, "%s", g_line[0] ? g_line : (g_lastMsg[0] ? g_lastMsg : "-")); break;
        case rOpen:     std::snprintf(out, size, "%s", (g_armed && !NetRuns() && Running() == 1) ? "CZEKA NA MISJE" : "ENTER"); break;
        case rJoin:     std::snprintf(out, size, "%s", (g_armed && !NetRuns() && Running() == 2) ? "LACZE..." : "ENTER"); break;
        case rLeave:    std::snprintf(out, size, "ENTER"); break;
        default: break;
    }
    if (g_msgRow == row && GetTickCount() < g_msgUntil) std::snprintf(out, size, "%s", g_msg);
    Upper(out);
}

const char* Unavailable(int row) {
    switch (row) {
        case rRole:       return (NetRuns() || g_armed) ? "NAJPIERW ROZLACZ" : nullptr;
        case rAddress:
        case rPort:
        case rPassword:
        case rName:       return NetRuns() ? "NAJPIERW ROZLACZ" : nullptr;
        case rGenPass:
            if (Chosen() != 1) return "TYLKO GOSPODARZ";
            return NetRuns() ? "NAJPIERW ROZLACZ" : nullptr;
        case rStoryClose: return Chosen() == 2 ? "USTAWIA GOSPODARZ" : nullptr;
        case rOpen:
            if (!Enabled()) return "NAJPIERW ROLA I NOWY START GRY";
            if (Running() != 1) return "TYLKO GOSPODARZ";
            return NetRuns() ? "SESJA OTWARTA" : nullptr;
        case rJoin:
            if (!Enabled()) return "NAJPIERW ROLA I NOWY START GRY";
            if (Running() != 2) return "TYLKO PRZY ROLI DOLACZ";
            if (NetRuns()) return "POLACZONO";
            return (!Config().address[0] && !TestHarness::Enabled()) ? "NAJPIERW WPISZ ADRES" : nullptr;
        case rLeave:      return (NetRuns() || g_armed) ? nullptr : "BRAK SESJI";
        default:          return nullptr;
    }
}

int Step(int row, int dir) {
    if (!Selectable(row)) return 0;
    if (row == rBack) return 1;
    if (g_edit >= 0 || Unavailable(row)) return 0;
    Settings& c = EditConfig();
    char v[16];
    switch (row) {
        case rRole: {
            const int next = (Chosen() + (dir < 0 ? 2 : 1)) % 3;
            g_chosen = next;
            WriteIni("Enabled", next ? "1" : "0");
            if (next) WriteIni("Role", next == 1 ? "host" : "join");
            // at once only between host and join, with co-op on, outside a level and with no session (coop_cmd's commands)
            if (Enabled() && next != 0 && Running() != next && !NetRuns() && !g_armed && !Cmd::LevelActive()) {
                c.host = next == 1;
                Cmd::SetHost(c.host);
                Lan::SetRole(c.host);
            }
            Logger::Info("Coop: ui - role %s saved from the F10 page ([Coop] Enabled=%d%s)%s.", RoleName(next), next ? 1 : 0,
                         next ? (next == 1 ? ", Role=host" : ", Role=join") : "", Chosen() != Running() ? " - after a new start of the game" : " - now");
            return 0;
        }
        case rAddress:
        case rPort:
        case rPassword:
        case rName:
            if (dir > 0) BeginEdit(row);
            return 0;
        case rShowPass:
            g_showPass = !g_showPass;
            return 0;
        case rGenPass: {
            char pw[64];
            if (!NewPassword(pw, sizeof(pw))) { ShowMessage(row, "BLAD LOSOWANIA - WPISZ SAM"); return 0; }
            std::snprintf(c.password, sizeof(c.password), "%s", pw);
            WriteIni("Password", pw);
            SecureZeroMemory(pw, sizeof(pw));
            g_showPass = true;
            ShowMessage(row, "PODAJ JE DRUGIEMU GRACZOWI");
            Logger::Info("Coop: ui - a new session password generated on the F10 page and saved ([Coop] Password; not logged).");
            return 0;
        }
        case rMarkers:
            c.markers = !c.markers;
            WriteIni("Markers", c.markers ? "1" : "0");
            Marks::Set(c.markers, c.markerName);
            break;
        case rMarkerName:
            c.markerName = !c.markerName;
            WriteIni("MarkerName", c.markerName ? "1" : "0");
            Marks::Set(c.markers, c.markerName);
            break;
        case rStoryClose: {
            int i = 0;
            for (int k = 0; k < kStoryCount; ++k) if (kStory[k] == c.storyClose) i = k;
            i = ((i + (dir < 0 ? -1 : 1)) % kStoryCount + kStoryCount) % kStoryCount;
            c.storyClose = kStory[i];
            std::snprintf(v, sizeof(v), "%d", c.storyClose);
            WriteIni("StoryClose", v);
            break;
        }
        case rOpen:
            Lan::Request(Lan::kReqOpen);
            ShowMessage(row, Cmd::LevelActive() ? "OTWIERAM" : "OTWORZY SIE PO WCZYTANIU MISJI");
            break;
        case rJoin:
            Lan::Request(Lan::kReqJoin);
            ShowMessage(row, Cmd::LevelActive() ? "DOLACZYSZ Z MENU GLOWNEGO" : "LACZE");
            break;
        case rLeave:
            Lan::Request(Lan::kReqLeave);
            std::snprintf(g_lastMsg, sizeof(g_lastMsg), "ROZLACZONO (F10)");
            ShowMessage(row, "ROZLACZAM");
            break;
        default:
            return 0;
    }
    char value[64];
    Value(row, value, sizeof(value));
    Logger::Info("Coop: ui - %s -> %s (F10 page).", Label(row), value);
    return 0;
}

bool Editing() { return g_edit >= 0; }

void EditKey(int dik) {
    if (g_edit < 0) return;
    if (dik == 0x1C || dik == 0x9C) { Accept(); return; }      // Enter (also the keypad's): keep
    if (dik == 0x01) { EditCancel(); return; }                  // Esc: as it was
    if (dik == 0x0E) {                                          // Backspace
        if (g_len > 0) g_buf[--g_len] = 0;
        return;
    }
    if (dik == 0xD3) { g_len = 0; g_buf[0] = 0; return; }       // Delete: all
    char ch = CharOf(dik);
    if (!ch || !Allowed(g_edit, ch)) return;
    if (g_edit == rName && ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');   // the name as it is shown
    if (g_len < MaxLen(g_edit) && g_len + 1 < static_cast<int>(sizeof(g_buf))) {
        g_buf[g_len++] = ch;
        g_buf[g_len] = 0;
    }
}

void EditCancel() {
    if (g_edit < 0) return;
    g_edit = -1;
    SecureZeroMemory(g_buf, sizeof(g_buf));
    g_len = 0;
}

bool Hint(int row, char* out, int n) {
    const size_t size = static_cast<size_t>(n);
    if (g_edit >= 0) {
        std::snprintf(out, size, "PISZ   BACKSPACE: USUN   ENTER: ZAPISZ   ESC: ANULUJ");
        return false;
    }
    if (row == rBack) std::snprintf(out, size, "ENTER LUB KLIK: STRONA 1");
    else if (TextRow(row)) std::snprintf(out, size, "ENTER LUB KLIK: WPISZ");
    else if (row == rGenPass || row >= rOpen) std::snprintf(out, size, "ENTER LUB KLIK: WYKONAJ");
    else std::snprintf(out, size, "STRZALKI LUB KLIK: ZMIANA");
    return true;
}

void Summary(char* out, int n) { std::snprintf(out, static_cast<size_t>(n), "%s", g_summary); }

void Describe(int sel, char* out, int n) {
    const size_t size = static_cast<size_t>(n);
    int len = std::snprintf(out, size, "sel=%d edit=%d", sel, g_edit);
    for (int i = 0; i < rCount && len > 0 && len < n - 120; ++i) {
        char v[96];
        Value(i, v, sizeof(v));
        const char* why = Unavailable(i);
        len += std::snprintf(out + len, size - static_cast<size_t>(len), " | %s=%s%s%s%s", Label(i), v, why ? " (" : "", why ? why : "", why ? ")" : "");
    }
}

void Refresh() {
    if (!OnMainThread()) return;
    Session::GetLanState(g_s);
    g_armed = Lan::Armed();
    char line[200];
    Lan::StatusText(line, sizeof(line));
    const char* p = line;
    if (!std::strncmp(p, "CO-OP: ", 7)) p += 7;
    else if (!std::strncmp(p, "CO-OP ", 6)) p += 6;
    std::snprintf(g_line, sizeof(g_line), "%s", p);
    if (g_line[0]) std::snprintf(g_lastMsg, sizeof(g_lastMsg), "%s", g_line);
    if (!Enabled()) {
        std::snprintf(g_summary, sizeof(g_summary), "%s", Chosen() ? "WLACZY SIE PO RESTARCIE" : "WYLACZONA");
    } else {
        const char* what = NetRuns() ? ((g_s.inEpoch && g_s.members > 1) ? " - GRA" : " - SESJA") : (g_armed ? " - CZEKA" : "");
        std::snprintf(g_summary, sizeof(g_summary), "%s%s", RoleName(Running()), what);
    }
}
} // namespace Coop::Ui
#endif
