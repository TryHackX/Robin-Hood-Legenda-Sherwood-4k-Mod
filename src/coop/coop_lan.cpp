#include "coop_lan.h"

#if SHERWOODFIX_COOP
#include "coop_tick.h"
#include "coop_cmd.h"
#include "coop_sync.h"
#include "coop_session.h"
#include "coop_net.h"
#include "coop_marks.h"
#include "coop_flow.h"
#include "coop_valid.h"
#include "../lang.h"
#include "../logger.h"
#include "../settings_menu.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

// See coop_lan.h. Nothing here is made before DllMain (plain arrays only).
namespace Coop::Lan {
namespace {
constexpr unsigned kRetryMs = 3000;         // a client's next attempt after a failed one
constexpr unsigned kWaitShownMs = 600;      // the gate's wait shown in the line from this long on

bool     g_installed = false;
bool     g_auto = false;                    // [Coop] AutoSession
bool     g_host = true;
bool     g_hostTried = false;               // host: the network started (or refused) once - a new session = a new start of the game
uint64_t g_nextTry = 0;                     // client: GetTickCount64 of the next attempt
unsigned g_tries = 0;                       // client: attempts made
unsigned g_seenEnds = 0;                    // the network's ends already classified
bool     g_stopped = false;                 // client: no more attempts (a refusal that would not change by itself)
char     g_stopWhy[160] = {};
char     g_notice[120] = {};                // WP-40: a short notice (game thread), shown until g_noticeUntil (GetTickCount64)
uint64_t g_noticeUntil = 0;
uint64_t g_lastBuild = 0;

SRWLOCK  g_textLock = SRWLOCK_INIT;         // g_text: the game thread writes, the harness's thread reads ("co lan")
char     g_text[200] = {};                  // the status line ("" = none)
uint16_t g_colour = 0;
int      g_lastKey = -1;                    // the line's kind last logged

constexpr uint16_t kYellow = 0xFEEC, kGreen = 0x9FF3, kRed = 0xFB2C, kWhite = 0xDEFA;

// a REJECT's / an end's text without the protocol's prefixes, kept printable for the panel's letters (ASCII)
void Clean(const char* in, char* out, size_t size) {
    size_t n = 0;
    for (const char* p = in; *p && n + 1 < size; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        out[n++] = (c >= 32 && c < 127) ? static_cast<char>(c) : ' ';
    }
    out[n] = 0;
}

// client: does this end of the network stop the attempts? (a first join that failed, or the session left)
bool Final(const Session::LanState& s) {
    if (s.endKind == 3) return true;                            // REJECT, another protocol / game / data, refused here
    if (s.endKind != 1) return false;                           // a session that ended: join again from the menu
    switch (static_cast<NetReason>(s.endReason)) {
        case NetReason::AuthFailed:                             // a wrong password (or the host bans this address)
        case NetReason::HostAuthFailed:
        case NetReason::Version:
        case NetReason::Format:
        case NetReason::NotCoop:
        case NetReason::NotLoopback:
        case NetReason::PasswordRequired:
            return true;
        default:
            return false;                                       // not listening yet, a timeout, full, closed ...
    }
}

void StartHost(const char* where) {
    if (g_hostTried) return;
    g_hostTried = true;
    if (Session::StartNet(true)) {
        Session::SetHoldForPlayer(true);
        Logger::Info("Coop: lan - the host's session opened (%s): the network listens, the first epoch waits for a player.", where);
    } else {
        Logger::Warn("Coop: lan - the host's session did not open (%s) - see the session's line above; a new start of the game tries again.", where);
    }
}

// stage 255 (before): the host's network at the latest here - stage 260 would begin an epoch of the host alone otherwise
bool StageStart(Tick::Info&) {
    if (g_auto && g_host && !g_hostTried && Cmd::LevelActive()) {
        Session::LanState s;
        Session::GetLanState(s);
        if (s.role == 0) StartHost("tick stage 255");
    }
    return true;
}

void SetText(int key, uint16_t colour, const char* fmt, ...) {
    char buf[sizeof(g_text)];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    AcquireSRWLockExclusive(&g_textLock);
    std::memcpy(g_text, buf, sizeof(g_text));
    g_colour = colour;
    ReleaseSRWLockExclusive(&g_textLock);
    if (key != g_lastKey) {
        g_lastKey = key;
        Logger::Info("Coop: lan - status: %s", buf);
    }
}

// WP-41: player p's name for the line (upper case - the panel's letters), "" when p < 0
void NameOf(int p, char* out, size_t size) {
    out[0] = 0;
    if (p < 0) return;
    Session::PlayerName(p, out, size);
    for (char* q = out; *q; ++q) if (*q >= 'a' && *q <= 'z') *q = static_cast<char>(*q - 'a' + 'A');
}
int FirstBit(uint8_t mask) {
    for (int p = 0; p < 8; ++p) if (mask & (1u << p)) return p;
    return -1;
}

void BuildText(const Session::LanState& s) {
    const Settings& c = Config();
    if (g_noticeUntil && GetTickCount64() < g_noticeUntil) {        // WP-40: a short notice of coop_modal (the Esc menu)
        SetText(40, kYellow, "CO-OP: %s", g_notice);
        return;
    }
    g_noticeUntil = 0;
    if (s.elevated) {
        // WP-44: never a session from a process with administrator rights (the host never; a client without AllowElevated=1).
        // 1.4.0: the public archive's launcher URUCHOM_COOP.CMD (the LAN test package's scripts start the game without
        // the rights anyway); kept about as long as the old line - the status line is one row of the panel's letters
        SetText(42, kRed, "%s", Lang::T("CO-OP WYLACZONE - GRA JAKO ADMINISTRATOR: URUCHOM PRZEZ URUCHOM_COOP.CMD ALBO ODZNACZ 'URUCHOM JAKO "
                                        "ADMINISTRATOR' (WLASCIWOSCI GAME.EXE)",
                                        "CO-OP OFF - GAME RUNS AS ADMINISTRATOR: START IT WITH URUCHOM_COOP.CMD OR UNTICK 'RUN AS "
                                        "ADMINISTRATOR' (GAME.EXE PROPERTIES)"));
        return;
    }
    char gone[24];                                                  // WP-43: who left / was lost (upper case: the panel's letters)
    std::snprintf(gone, sizeof(gone), "%s", s.goneName);
    for (char* q = gone; *q; ++q) if (*q >= 'a' && *q <= 'z') *q = static_cast<char>(*q - 'a' + 'A');
    if (g_host && s.role == 1 && s.graceLeftMs) {
        SetText(43, kYellow, Lang::T("CO-OP: %s ROZLACZONY - GRA RUSZY BEZ NIEGO ZA %u S", "CO-OP: %s DISCONNECTED - THE GAME GOES ON WITHOUT THEM IN %u S"),
                gone, (s.graceLeftMs + 999u) / 1000u);
        return;
    }
    const int me = Session::LocalPlayer();
    const bool reading = me >= 0 && me < 4 && s.status[me] == ValidProto::ST_READING;    // WP-41: this player reads a window of the level
    char who[24];
    if (s.inEpoch && s.members > 1) {
        if (s.waitMs >= kWaitShownMs) {
            // WP-41: who the gate waits for, and what he does (STATUS)
            const int p = FirstBit(s.waitMask);
            const unsigned sec = (s.waitMs + 500u) / 1000u;
            const uint8_t st = (p >= 0 && p < 4) ? s.status[p] : 0;
            NameOf(p, who, sizeof(who));
            if (st == ValidProto::ST_CHOOSING) SetText(3, kYellow, Lang::T("CO-OP: GOSPODARZ WYBIERA... (%u S)", "CO-OP: HOST IS CHOOSING... (%u S)"), sec);
            else if (st == ValidProto::ST_GOING_ON) SetText(4, kYellow, Lang::T("CO-OP: GOSPODARZ PRZECHODZI DALEJ - CZEKAJ (%u S)",
                                                                                "CO-OP: HOST IS MOVING ON - WAIT (%u S)"), sec);
            else if (st == ValidProto::ST_READING) SetText(5, kYellow, Lang::T("CO-OP: CZEKAM NA: %s - CZYTA OKNO (%u S)",
                                                                               "CO-OP: WAITING FOR: %s - READING (%u S)"), who, sec);
            else if (who[0]) SetText(1, kYellow, Lang::T("CO-OP: CZEKAM NA: %s (%u S)", "CO-OP: WAITING FOR: %s (%u S)"), who, sec);
            else SetText(1, kYellow, Lang::T("CO-OP: CZEKAM NA DRUGIEGO GRACZA (%u S)", "CO-OP: WAITING FOR THE OTHER PLAYER (%u S)"), sec);
            return;
        }
        if (!g_host && Flow::ClientWaitsForHost()) {
            SetText(6, kYellow, "%s", Lang::T("CO-OP: GOSPODARZ WYBIERA - ODPOWIADA ZA OBU", "CO-OP: HOST IS CHOOSING - ANSWERS FOR YOU BOTH"));
            return;
        }
        if (!g_host && s.status[0] == ValidProto::ST_CHOOSING) { SetText(7, kYellow, "%s", Lang::T("CO-OP: GOSPODARZ WYBIERA...", "CO-OP: HOST IS CHOOSING...")); return; }
        if (reading) {
            SetText(8, kWhite, "%s", Lang::T("CO-OP: PRZECZYTAJ I ZAMKNIJ OKNO - DRUGI GRACZ CZEKA", "CO-OP: READ AND CLOSE THE WINDOW - THE OTHER PLAYER WAITS"));
            return;
        }
        SetText(2, kGreen, Lang::T("CO-OP: GRA - D=%d, PING %u MS", "CO-OP: PLAYING - D=%d, PING %u MS"), s.delay, s.rttMs);
        return;
    }
    if (g_host) {
        if (s.role == 1) {
            const int p = FirstBit(s.syncWaitMask);
            NameOf(p, who, sizeof(who));
            const bool goneShown = s.goneAgoMs < 15000u;
            if (s.lost > 0) SetText(10, kYellow, Lang::T("CO-OP: %s ROZLACZONY - GRASZ DALEJ, MIEJSCE CZEKA NA POWROT (%u S)",
                                                         "CO-OP: %s DISCONNECTED - YOU PLAY ON, THEIR PLACE IS KEPT (%u S)"),
                                    gone[0] ? gone : Lang::T("GRACZ", "PLAYER"), (s.returnLeftMs + 999u) / 1000u);
            else if (s.syncing && reading) SetText(31, kWhite, "%s", Lang::T("CO-OP: PRZECZYTAJ I ZAMKNIJ OKNO - GRA RUSZY, GDY ZAMKNIE KAZDY",
                                                                             "CO-OP: READ AND CLOSE THE WINDOW - THE GAME GOES ON WHEN EVERYONE HAS CLOSED IT"));
            else if (s.syncing && s.syncOwnReady && p >= 0 && p < 4 && s.status[p] == ValidProto::ST_READING)
                SetText(32, kYellow, Lang::T("CO-OP: CZEKAM NA: %s - CZYTA OKNO", "CO-OP: WAITING FOR: %s - READING"), who);
            else if (s.syncing && s.syncOwnReady && p >= 0) SetText(33, kYellow, Lang::T("CO-OP: CZEKAM NA: %s - WCZYTUJE", "CO-OP: WAITING FOR: %s - LOADING"), who);
            else if (s.syncing) SetText(11, kYellow, "%s", Lang::T("CO-OP: SYNCHRONIZACJA...", "CO-OP: SYNCING..."));
            else if (s.syncFail[0]) SetText(19, kRed, Lang::T("CO-OP: SYNC NIEUDANY - %s", "CO-OP: SYNC FAILED - %s"), s.syncFail);      // WP-LAN-2: why, never a silent stall
            else if (s.authed > 0) SetText(12, kYellow, "%s", Lang::T("CO-OP: GRACZ SIE LACZY...", "CO-OP: PLAYER CONNECTING..."));
            else if (s.welcomed > 0 && Cmd::LevelActive()) SetText(18, kYellow, "%s", Lang::T("CO-OP: GRACZ POLACZONY - ZAMKNIJ MENU PAUZY (KONTYNUUJ)",
                                                                                              "CO-OP: PLAYER CONNECTED - CLOSE THE PAUSE MENU (CONTINUE)"));
            else if (s.welcomed > 0) SetText(13, kYellow, "%s", Lang::T("CO-OP: GRACZ POLACZONY - WCZYTAJ ZAPIS MISJI", "CO-OP: PLAYER CONNECTED - LOAD A MISSION SAVE"));
            else if (s.inEpoch && goneShown && s.goneKind == 1) SetText(44, kYellow, Lang::T("CO-OP: %s WYSZEDL Z GRY - GRASZ DALEJ SAM",
                                                                                             "CO-OP: %s LEFT THE GAME - YOU PLAY ON ALONE"), gone);
            else if (s.inEpoch && goneShown && s.goneKind == 4) SetText(45, kYellow, Lang::T("CO-OP: %s NIE WROCIL - MIEJSCE WOLNE, GRASZ SAM",
                                                                                             "CO-OP: %s DID NOT RETURN - PLACE FREE, YOU PLAY ALONE"), gone);
            else if (s.inEpoch) SetText(14, kWhite, Lang::T("CO-OP: GRASZ SAM - PORT %d", "CO-OP: YOU PLAY ALONE - PORT %d"), c.port);
            else SetText(15, kYellow, Lang::T("CO-OP: CZEKAM NA GRACZA - PORT %d", "CO-OP: WAITING FOR PLAYER - PORT %d"), c.port);
            return;
        }
        if (s.ends > 0) {
            char why[120];
            Clean(s.endText, why, sizeof(why));
            SetText(16, kRed, Lang::T("CO-OP: SESJA ZAKONCZONA - %s", "CO-OP: SESSION ENDED - %s"), why);
            return;
        }
        SetText(17, kWhite, "%s", Lang::T("CO-OP GOSPODARZ: WCZYTAJ ZAPIS MISJI - SESJA OTWORZY SIE SAMA",
                                          "CO-OP HOST: LOAD A MISSION SAVE - THE SESSION OPENS BY ITSELF"));
        return;
    }
    // client
    if (g_stopped) {
        SetText(20, kRed, "CO-OP: %s", g_stopWhy);
        return;
    }
    if (s.role == 2) {
        NameOf(0, who, sizeof(who));
        bool inPhase = false;
        const bool dialogs = Cmd::OpenDialogs(&inPhase) > 0 && !inPhase;     // a dialog of the player's own (the pause menu)
        if (s.lost) SetText(21, kYellow, Lang::T("CO-OP: POLACZENIE Z GOSPODARZEM UTRACONE - PROBUJE WROCIC (%u S)",
                                                 "CO-OP: CONNECTION TO THE HOST LOST - TRYING TO RETURN (%u S)"),
                            s.hostLostMs < 15000u ? (15000u - s.hostLostMs + 999u) / 1000u : 0u);
        else if (s.syncing && s.syncWaitMask && s.status[0] == ValidProto::ST_READING)
            SetText(34, kYellow, Lang::T("CO-OP: CZEKAM NA: %s - CZYTA OKNO", "CO-OP: WAITING FOR: %s - READING"), who);
        else if (s.syncing && s.syncWaitMask) SetText(35, kYellow, Lang::T("CO-OP: CZEKAM NA: %s", "CO-OP: WAITING FOR: %s"), who);
        else if (s.syncing && reading) SetText(36, kWhite, "%s", Lang::T("CO-OP: PRZECZYTAJ I ZAMKNIJ OKNO - GRA RUSZY, GDY ZAMKNIE KAZDY",
                                                                         "CO-OP: READ AND CLOSE THE WINDOW - THE GAME GOES ON WHEN EVERYONE HAS CLOSED IT"));
        else if (s.syncing && Cmd::LevelActive() && dialogs) SetText(29, kYellow, "%s", Lang::T("CO-OP: SYNCHRONIZACJA - W MENU PAUZY KLIKNIJ KONTYNUUJ",
                                                                                                "CO-OP: SYNCING - CLICK CONTINUE IN THE PAUSE MENU"));
        else if (s.syncing) SetText(22, kYellow, "%s", Lang::T("CO-OP: SYNCHRONIZACJA - WCZYTUJE STAN GOSPODARZA", "CO-OP: SYNCING - LOADING THE STATE OF THE HOST"));
        else if (s.syncFail[0]) SetText(30, kRed, Lang::T("CO-OP: SYNC NIEUDANY - %s", "CO-OP: SYNC FAILED - %s"), s.syncFail);      // WP-LAN-2: why, never a silent stall
        else if (Flow::ClientMissionEnded() && s.status[0] == ValidProto::ST_CHOOSING)
            SetText(37, kYellow, "%s", Lang::T("CO-OP: MISJA ZAKONCZONA - GOSPODARZ WYBIERA...", "CO-OP: MISSION OVER - HOST IS CHOOSING..."));
        else if (Flow::ClientMissionEnded()) SetText(38, kYellow, Lang::T("CO-OP: MISJA ZAKONCZONA - CZEKAM NA: %s", "CO-OP: MISSION OVER - WAITING FOR: %s"), who);
        else if (s.inEpoch) SetText(23, kWhite, "%s", Lang::T("CO-OP: GRA - GOSPODARZ SAM", "CO-OP: PLAYING - HOST ALONE"));
        else if (s.welcomed && s.status[0] == ValidProto::ST_CHOOSING) SetText(39, kYellow, "%s", Lang::T("CO-OP: GOSPODARZ WYBIERA...", "CO-OP: HOST IS CHOOSING..."));
        else if (s.welcomed && s.status[0] == ValidProto::ST_GOING_ON)
            SetText(41, kYellow, "%s", Lang::T("CO-OP: GOSPODARZ PRZECHODZI DALEJ - CZEKAJ", "CO-OP: HOST IS MOVING ON - WAIT"));
        else if (s.welcomed) SetText(24, kYellow, "%s", Lang::T("CO-OP: POLACZONO - CZEKAM NA GOSPODARZA", "CO-OP: CONNECTED - WAITING FOR THE HOST"));
        else SetText(25, kYellow, Lang::T("CO-OP: LACZENIE Z %s:%d (PROBA %u)", "CO-OP: CONNECTING TO %s:%d (TRY %u)"),
                     c.address[0] ? c.address : "127.0.0.1", c.port, g_tries);
        return;
    }
    if (Sync::MainMenuUp()) {
        const bool notYet = s.endKind == 1 && static_cast<NetReason>(s.endReason) == NetReason::ConnectFailed;
        SetText(26, kYellow, Lang::T("CO-OP: LACZENIE Z %s:%d (PROBA %u)%s", "CO-OP: CONNECTING TO %s:%d (TRY %u)%s"),
                c.address[0] ? c.address : "127.0.0.1", c.port, g_tries,
                notYet ? Lang::T(" - GOSPODARZ JESZCZE NIE CZEKA", " - THE HOST IS NOT WAITING YET") : "");
        return;
    }
    if (s.ends > 0 && s.hostEnded)                                  // WP-43: the host's BYE / its link did not come back
        SetText(46, kRed, Lang::T("CO-OP: GOSPODARZ ZAKONCZYL SESJE%s - GRASZ SAM; WYJDZ DO MENU GLOWNEGO, BY DOLACZYC PONOWNIE",
                                  "CO-OP: HOST ENDED THE SESSION%s - YOU PLAY ALONE; GO TO THE MAIN MENU TO JOIN AGAIN"),
                s.hostEnded == 2 ? Lang::T(" (BRAK POLACZENIA)", " (NO CONNECTION)") : "");
    else if (s.ends > 0) SetText(27, kRed, "%s", Lang::T("CO-OP: ROZLACZONO - WYJDZ DO MENU GLOWNEGO, BY POLACZYC PONOWNIE",
                                                         "CO-OP: DISCONNECTED - GO TO THE MAIN MENU TO CONNECT AGAIN"));
    else SetText(28, kWhite, "%s", Lang::T("CO-OP: POLACZE SIE Z MENU GLOWNEGO", "CO-OP: WILL CONNECT FROM THE MAIN MENU"));
}

// WP-50: the F10 page's request (Request), in the pulse - the Live context, the game's thread
int g_request = kReqNone;

void DoRequest() {
    const int req = g_request;
    g_request = kReqNone;
    Session::LanState s;
    Session::GetLanState(s);
    if (req == kReqLeave) {
        if (s.role != 0) Session::Shutdown("the player ended the session on the F10 page");
        Session::SetHoldForPlayer(false);
        g_auto = false;
        g_stopped = false;
        AcquireSRWLockExclusive(&g_textLock);
        g_text[0] = 0;
        ReleaseSRWLockExclusive(&g_textLock);
        g_lastKey = -1;
        Logger::Info("Coop: lan - the F10 page ended the session (%s); no automatic start or joining any more in this run.",
                     s.role == 1 ? "host: BYE to the players" : (s.role == 2 ? "client: BYE to the host" : "no network ran"));
        return;
    }
    if (req != kReqOpen && req != kReqJoin) return;
    if (s.role != 0) {
        Logger::Info("Coop: lan - the F10 page asked for a session while the network runs (role %d) - nothing to do.", s.role);
        return;
    }
    g_auto = true;
    g_host = req == kReqOpen;
    g_hostTried = false;                            // a new session from the page (the one-shot of AutoSession is per start)
    g_stopped = false;
    g_stopWhy[0] = 0;
    g_tries = 0;
    g_nextTry = 0;
    g_seenEnds = s.ends;                            // earlier ends do not stop the new attempts
    g_noticeUntil = 0;
    g_lastBuild = 0;
    g_lastKey = -1;
    Logger::Info("Coop: lan - the F10 page starts the session as the %s: %s.", g_host ? "HOST" : "CLIENT",
                 g_host ? "it opens at a level of this game (at once when one runs), the first epoch waits for the player"
                        : "joins from the main menu, again every 3 s after a failed attempt");
}

// pulse 450: the host's start, the client's attempts, the status line (every 100 ms)
void Pulse() {
    if (g_request != kReqNone && Context() == Ctx::Live) DoRequest();
    if (!g_auto) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastBuild < 100) return;
    g_lastBuild = now;
    Session::LanState s;
    Session::GetLanState(s);
    if (s.ends != g_seenEnds) {
        g_seenEnds = s.ends;
        if (!g_host) {
            if (Final(s)) {
                g_stopped = true;
                char why[120];
                Clean(s.endText, why, sizeof(why));
                if (s.endKind == 1 && static_cast<NetReason>(s.endReason) == NetReason::AuthFailed) {
                    std::snprintf(g_stopWhy, sizeof(g_stopWhy), "%s", Lang::T("ZLE HASLO ALBO GOSPODARZ ODRZUCA POLACZENIA - SPRAWDZ HASLO I URUCHOM PONOWNIE",
                                                                              "WRONG PASSWORD OR THE HOST REFUSES CONNECTIONS - CHECK THE PASSWORD AND START AGAIN"));
                } else {
                    std::snprintf(g_stopWhy, sizeof(g_stopWhy), Lang::T("ODRZUCONO - %s", "REFUSED - %s"), why);
                }
                Logger::Warn("Coop: lan - the client stops its attempts: %s (the network's end: %s).", g_stopWhy, s.endText);
            }
            g_nextTry = now + kRetryMs;
        }
    }
    if (g_host) {
        if (!g_hostTried && s.role == 0 && Cmd::LevelActive() && Context() == Ctx::Live) StartHost("the level is there");
    } else if (!g_stopped && s.role == 0 && now >= g_nextTry && Sync::MainMenuUp()) {
        ++g_tries;
        g_nextTry = now + kRetryMs;
        if (!Session::StartNet(false)) Logger::Warn("Coop: lan - attempt %u to join did not start (see the session's line above).", g_tries);
        else if (g_tries == 1 || (g_tries % 20) == 0) Logger::Info("Coop: lan - joining the host from the main menu (attempt %u).", g_tries);
        Session::GetLanState(s);
    }
    BuildText(s);
}

// the facade's DrawOverlay (presenter, main thread): the line into the presented picture - write only
void Overlay(uint8_t* dst, long pitch, bool dst8888, int w, int h) {
    Marks::Draw(dst, pitch, dst8888, w, h);         // WP-50a: who holds which hero (first: the status line stays on top)
    if (!g_auto || !dst || w < 320 || h < 200) return;
    char text[sizeof(g_text)];
    uint16_t colour;
    AcquireSRWLockShared(&g_textLock);
    std::memcpy(text, g_text, sizeof(text));
    colour = g_colour;
    ReleaseSRWLockShared(&g_textLock);
    if (!text[0]) return;
    const int scale = h >= 1000 ? 2 : 1;
    // below the FPS line of [Debug] ShowFPSOverlay (top centre, render_ddraw's overlay) - both stay readable
    SettingsMenu::DrawLabel(dst, static_cast<LONG>(pitch), dst8888, w, h, w / 2, 28 * scale, text, scale, colour);
}

bool Verbs(const char* verb, const char*, char* out, size_t size) {
    if (std::strcmp(verb, "lan") != 0) return false;
    char text[sizeof(g_text)];
    AcquireSRWLockShared(&g_textLock);
    std::memcpy(text, g_text, sizeof(text));
    ReleaseSRWLockShared(&g_textLock);
    std::snprintf(out, size, "ok lan auto=%d role=%s hostTried=%d tries=%u stopped=%d ends=%u line='%s'", g_auto ? 1 : 0, g_host ? "host" : "join",
                  g_hostTried ? 1 : 0, g_tries, g_stopped ? 1 : 0, g_seenEnds, text);
    return true;
}
} // namespace

void Notice(const char* text, unsigned ms) {
    if (!OnMainThread() || !text) return;
    std::snprintf(g_notice, sizeof(g_notice), "%s", text);
    g_noticeUntil = GetTickCount64() + ms;
    g_lastBuild = 0;                                // the line at the next pulse
    Logger::Info("Coop: lan - notice: %s", text);
}

void StopJoining(const char* why) {
    if (!OnMainThread() || g_host) return;
    g_stopped = true;
    std::snprintf(g_stopWhy, sizeof(g_stopWhy), "%s", why ? why : "");
    g_lastBuild = 0;
    Logger::Info("Coop: lan - the client stops joining: %s", g_stopWhy);
}

void Request(int req) {
    if (!OnMainThread() || !g_installed) return;
    g_request = req;
}
bool Armed() { return g_auto; }
void SetRole(bool host) {
    if (OnMainThread() && !g_auto) g_host = host;
}
void StatusText(char* out, size_t size) {
    if (!out || !size) return;
    AcquireSRWLockShared(&g_textLock);
    std::snprintf(out, size, "%s", g_auto ? g_text : "");
    ReleaseSRWLockShared(&g_textLock);
}

bool Install() {
    if (g_installed) return true;
    const Settings& c = Config();
    g_auto = c.autoSession;
    g_host = c.host;
    AddCommands("coop_lan", &Verbs);
    g_installed = true;
    // WP-50a: the facade's overlay is this module's also without AutoSession - the markers (coop_marks) draw through it
    const bool overlay = ClaimOverlay(&Overlay, "coop_lan");
    Marks::Install();
    // WP-50: the stage and the pulse always - the F10 page starts the same flow later (Request); both do nothing until then
    bool ok = Tick::AddStage(Tick::kLanStart, "lan: the host's network before the first epoch ([Coop] AutoSession / F10 page)", &StageStart, nullptr);
    ok = Tick::AddPulse(Tick::kPulseLan, "lan: the host opens, the client joins and retries; the status line; the F10 page's requests", &Pulse) && ok;
    ok = overlay && ok;
    if (!g_auto) {
        Logger::Info("Coop: lan - AutoSession off: the session starts on the F10 page (KOOPERACJA) or on \"co host\" / \"co join\"; "
                     "no status line until then%s.", ok ? "" : " - NOT every stage / pulse / point could be registered (see above)");
        return true;
    }
    Logger::Info("Coop: lan - AutoSession on as the %s: %s%s.", g_host ? "HOST" : "CLIENT",
                 g_host ? "the session opens when a level runs here, the first epoch waits for the player"
                        : "joins from the main menu, again every 3 s after a failed attempt",
                 ok ? "" : " - NOT every stage / pulse / point could be registered (see above)");
    return true;
}
} // namespace Coop::Lan
#endif
