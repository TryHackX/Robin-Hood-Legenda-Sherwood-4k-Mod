#include "coop_marks.h"

#if SHERWOODFIX_COOP
#include "coop_cmd.h"
#include "coop_session.h"
#include "coop_view.h"
#include "../logger.h"
#include "../settings_menu.h"
#include "../ui_scale.h"
#include "../view_zoom.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// See coop_marks.h. Nothing here is made before DllMain (plain arrays and values only).
namespace Coop::Marks {
namespace {
// ---- Game.exe (GOG) ------------------------------------------------------------------------------------------------
constexpr uintptr_t kAddrGame      = 0x006C0B3C;    // RHGame*
constexpr uintptr_t kAddrEnginePtr = 0x006C0FA8;    // RHEngine*
constexpr int G_Strip = 0x196C;                     // the HUD strip's panel list: +4 .. +8 the shown panels (WP-30c)
constexpr int P_Rect = 0x70, P_Hero = 0xE1C;        // a panel (a window of the mission's manager): l, t, r, b; its hero
constexpr int P_Look = 0xCA6;                       // 1 = the "selected" look (0x005D6690; 0x005D67E0 writes 0) - expanded
// The window's rectangle keeps the height it was made with; the look only lays out its children: drawn, an expanded panel
// is 131 window pixels high, a collapsed one 96 (both end at the rectangle's bottom) - measured at 1280x720 (WP-32 section 3)
constexpr float kTallExpanded = 131.0f, kTallCollapsed = 96.0f;
constexpr int E_TeamBegin = 0x493C, E_TeamEnd = 0x4940;
constexpr int E_RenderCam = 0x4740, E_Zoom = 0x475C, E_RenderZoom = 0x4760, E_CamState = 0x48C0;   // as view_zoom
constexpr float kHeadAbove = 70.0f;                 // level pixels from a hero's point (his feet) to above his head
constexpr unsigned kHintMs = 2000, kBlinkMs = 200;
constexpr int kMaxTeam = 16;

// the player slots' colours (RGB565): 0 (the host) amber, 1 sky blue, 2 pink, 3 lime - apart from each other and from
// the forest's greens and browns
constexpr uint16_t kSlot[4] = { 0xFE45, 0x455F, 0xFA99, 0x7FEB };
constexpr uint16_t kWhite = 0xFFFF, kVeil = 0x0841;

bool     g_installed = false;
bool     g_on = true;                   // [Coop] Markers (co marks on|off)
bool     g_names = false;               // [Coop] MarkerName (co marks names on|off) - WP-LAN-3: default 0
// the hint: written by the game thread (coop_lock), read by the presenter - the same thread
uintptr_t g_hintHero = 0;
int       g_hintHolder = -1;
uint64_t  g_hintAt = 0;
unsigned  g_hints = 0;
unsigned  g_frames = 0;
SRWLOCK   g_textLock = SRWLOCK_INIT;    // g_last: the presenter writes, the harness's thread reads ("co marks")
char      g_last[900] = {};

uint32_t To8888(uint16_t c) {
    uint32_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}
// c's channels times num / den, or half way to white
uint16_t Shade(uint16_t c, int num, int den) {
    const int r = ((c >> 11) & 0x1F) * num / den, g = ((c >> 5) & 0x3F) * num / den, b = (c & 0x1F) * num / den;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}
uint16_t Light(uint16_t c) {
    const int r = (((c >> 11) & 0x1F) + 31) / 2, g = (((c >> 5) & 0x3F) + 63) / 2, b = ((c & 0x1F) + 31) / 2;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

// the presenter's texture - write only (write-combined memory)
struct Surf {
    uint8_t* p;
    long pitch;
    bool wide;
    int w, h;
    void Put(int x, int y, uint16_t c) const {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        uint8_t* row = p + static_cast<size_t>(y) * pitch;
        if (wide) reinterpret_cast<uint32_t*>(row)[x] = To8888(c);
        else reinterpret_cast<uint16_t*>(row)[x] = c;
    }
    void Fill(int l, int t, int r, int b, uint16_t c) const {
        l = (std::max)(l, 0); t = (std::max)(t, 0); r = (std::min)(r, w); b = (std::min)(b, h);
        for (int y = t; y < b; ++y) for (int x = l; x < r; ++x) Put(x, y, c);
    }
    void Frame(int l, int t, int r, int b, int th, uint16_t c) const {
        Fill(l, t, r, t + th, c);
        Fill(l, b - th, r, b, c);
        Fill(l, t + th, l + th, b - th, c);
        Fill(r - th, t + th, r, b - th, c);
    }
    // half the pixels dark (a chequer): the picture under it dimmed without reading the texture
    void Veil(int l, int t, int r, int b) const {
        l = (std::max)(l, 0); t = (std::max)(t, 0); r = (std::min)(r, w); b = (std::min)(b, h);
        for (int y = t; y < b; ++y) for (int x = l + ((l + y) & 1); x < r; x += 2) Put(x, y, kVeil);
    }
    // the plumbob: four facets (light upper left, the colour upper right and lower left, dark lower right) and an edge
    void Diamond(int cx, int cy, int hw, int hh, uint16_t base, uint16_t edge) const {
        const uint16_t light = Light(base), dark = Shade(base, 3, 5);
        for (int dy = -hh; dy <= hh; ++dy) {
            const int half = hw * (hh - std::abs(dy)) / hh;
            for (int dx = -half; dx <= half; ++dx) {
                const bool border = dx == -half || dx == half || dy == -hh || dy == hh;
                uint16_t c = border ? edge : (dy < 0 ? (dx < 0 ? light : base) : (dx < 0 ? base : dark));
                Put(cx + dx, cy + dy, c);
            }
        }
    }
};

bool Read(uintptr_t a, void* out, size_t n) { return a && ReadMem(a, out, n); }

// a plate with the panel's letters: its left edge at x (DrawLabel centres it), its middle at row cy
void Plate(const Surf& s, int x, int cy, const char* text, int scale, uint16_t colour) {
    const int bw = static_cast<int>(std::strlen(text)) * 6 * scale + 3 * scale, bh = 11 * scale;
    SettingsMenu::DrawLabel(s.p, static_cast<LONG>(s.pitch), s.wide, s.w, s.h, x + bw / 2, cy - bh / 2, text, scale, colour);
}

void Append(char* buf, size_t size, size_t& pos, const char* fmt, ...) {
    if (pos + 1 >= size) return;
    va_list a;
    va_start(a, fmt);
    const int n = std::vsnprintf(buf + pos, size - pos, fmt, a);
    va_end(a);
    if (n > 0) pos = (std::min)(size - 1, pos + static_cast<size_t>(n));
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (std::strcmp(verb, "marks") != 0) return false;
    char a[16] = {}, b[16] = {};
    const int got = std::sscanf(args, "%15s %15s", a, b);
    if (got >= 1 && !std::strcmp(a, "on")) g_on = true;
    else if (got >= 1 && !std::strcmp(a, "off")) g_on = false;
    else if (got >= 2 && !std::strcmp(a, "names")) g_names = !std::strcmp(b, "on");
    else if (got >= 1) { std::snprintf(out, size, "err usage: co marks [on|off|names on|off]"); return true; }
    char last[sizeof(g_last)];
    AcquireSRWLockShared(&g_textLock);
    std::memcpy(last, g_last, sizeof(last));
    ReleaseSRWLockShared(&g_textLock);
    std::snprintf(out, size, "ok marks on=%d names=%d local=%d frames=%u hints=%u %s", g_on ? 1 : 0, g_names ? 1 : 0, Cmd::LocalPlayer(), g_frames,
                  g_hints, last[0] ? last : "(nothing drawn yet)");
    return true;
}
} // namespace

void NoteRefused(uintptr_t hero, int holder) {
    if (!g_installed || !hero || holder < 0 || holder > 3) return;
    g_hintHero = hero;
    g_hintHolder = holder;
    g_hintAt = GetTickCount64();
    if (++g_hints <= 20) Logger::Info("Coop: marks - hint: hero %08X refused here, player %d holds him (shown 2 s).", static_cast<unsigned>(hero), holder);
}

void Draw(uint8_t* dst, long pitch, bool dst8888, int w, int h) {
    if (!g_installed || !g_on || !dst || w < 320 || h < 200) return;
    if (!Cmd::LevelActive() || !Session::InEpoch() || UiScale::DialogShown()) return;
    uint32_t e = 0;
    if (!Read(kAddrEnginePtr, &e, 4) || !e) return;
    uint8_t* E = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(e));
    const Surf s{ dst, pitch, dst8888, w, h };
    const int sc = h >= 1000 ? 2 : 1;                    // the letters' and the shapes' scale (as coop_lan's line)
    const int local = Cmd::LocalPlayer();
    const uint64_t now = GetTickCount64();
    const bool hint = g_hintHero && now - g_hintAt < kHintMs;
    const bool blinkOn = hint && ((now - g_hintAt) / kBlinkMs) % 2 == 0;
    char text[sizeof(g_last)];
    size_t pos = 0;
    text[0] = 0;
    ++g_frames;

    // ---- the world: a diamond above every held hero ----------------------------------------------------------------
    float cam[2] = {}, zr = 0.0f, z = 0.0f;
    uint8_t camState = 0;
    Read(e + E_RenderCam, cam, 8);
    Read(e + E_RenderZoom, &zr, 4);
    Read(e + E_Zoom, &z, 4);
    Read(e + E_CamState, &camState, 1);
    if (!(zr > 0.01f)) zr = z;
    float cropX = 0.0f, cropY = 0.0f, mag = 1.0f, sx, sy, sw, sh;
    if (ViewZoom::Magnifying() && ViewZoom::SeenWorld(sx, sy, sw, sh) && sw > 1.0f) {
        cropX = sx; cropY = sy; mag = static_cast<float>(w) / sw;
    }
    const int bottom = h - 80 * UiScale::Factor();        // the HUD strip's top (the hedge): no diamond over it
    uint32_t tb = 0, te = 0;
    Append(text, sizeof(text), pos, "zoom=%.2f mag=%.2f heroes=", zr, mag);
    int drawnHeroes = 0;
    if (zr > 0.01f && camState != 3 && camState != 4 && Read(e + E_TeamBegin, &tb, 4) && Read(e + E_TeamEnd, &te, 4) && tb && te > tb) {
        const int n = (std::min)(kMaxTeam, static_cast<int>((te - tb) / 4));
        for (int i = 0; i < n; ++i) {
            uint32_t hero = 0, id = 0;
            float xy[2];
            if (!Read(tb + 4u * i, &hero, 4) || !hero) continue;
            const int holder = View::HolderOf(E, hero);
            if (holder < 0 || holder > 3 || !Cmd::HeroPosition(hero, xy)) continue;
            Read(hero + 0x0C, &id, 4);
            const float fx = (xy[0] - cam[0]) * zr, fy = (xy[1] - cam[1]) * zr - kHeadAbove * zr;
            const int ox = static_cast<int>(std::lround((fx - cropX) * mag)), oy = static_cast<int>(std::lround((fy - cropY) * mag));
            const bool own = holder == local;
            const int hw = (own ? 6 : 7) * sc, hh = (own ? 9 : 11) * sc;
            Append(text, sizeof(text), pos, "%u:%d@%d,%d ", id, holder, ox, oy);
            if (ox < -hw || ox > w + hw || oy - hh < 0 || oy + hh > bottom) continue;
            s.Diamond(ox, oy, hw, hh, kSlot[holder], own ? kWhite : Shade(kSlot[holder], 1, 4));
            ++drawnHeroes;
            // WP-LAN-3 (the user's wish after LAN test 3): the name only for 2 s after a click on his hero (MarkerName=1: all
            // the time) - the name alone, centred ABOVE the diamond
            const bool hinted = hint && g_hintHero == hero;
            if (hinted || (!own && g_names)) {
                char name[20];
                Session::PlayerName(holder, name, sizeof(name));
                const int bw = static_cast<int>(std::strlen(name)) * 6 * sc + 3 * sc;
                Plate(s, ox - bw / 2, oy - hh - 9 * sc, name, sc, kSlot[holder]);
            }
        }
    }

    // ---- the HUD strip: the holder's frame on every panel, another player's panel dimmed with his name -------------
    uint32_t game = 0, list = 0, pb = 0, pe = 0;
    Append(text, sizeof(text), pos, "drawn=%d panels=", drawnHeroes);
    if (Read(kAddrGame, &game, 4) && game && Read(game + G_Strip, &list, 4) && list && Read(list + 4, &pb, 4) && Read(list + 8, &pe, 4) &&
        pb && pe > pb) {
        const int n = (std::min)(kMaxTeam, static_cast<int>((pe - pb) / 4));
        const int f = UiScale::Factor();
        for (int i = 0; i < n; ++i) {
            uint32_t panel = 0, hero = 0, id = 0;
            float rc[4];
            if (!Read(pb + 4u * i, &panel, 4) || !panel || !Read(panel + P_Hero, &hero, 4) || !hero || !Read(panel + P_Rect, rc, 16)) continue;
            if (!(rc[2] > rc[0] && rc[3] > rc[1])) continue;
            uint8_t look = 0;
            Read(panel + P_Look, &look, 1);
            rc[1] = rc[3] - (look ? kTallExpanded : kTallCollapsed);
            if (f > 1) {
                float ax, ay, k;
                if (!UiScale::WindowAnchor(reinterpret_cast<const void*>(static_cast<uintptr_t>(panel)), ax, ay, k)) {
                    Append(text, sizeof(text), pos, "%08X:noanchor ", panel);
                    continue;
                }
                rc[0] = ax + (rc[0] - ax) * k; rc[2] = ax + (rc[2] - ax) * k;
                rc[1] = ay + (rc[1] - ay) * k; rc[3] = ay + (rc[3] - ay) * k;
            }
            const int l = static_cast<int>(rc[0]), t = static_cast<int>(rc[1]), r = static_cast<int>(rc[2]), b = static_cast<int>(rc[3]);
            const int holder = View::HolderOf(E, hero);
            Read(hero + 0x0C, &id, 4);
            Append(text, sizeof(text), pos, "%u:%d[%d,%d,%d,%d] ", id, holder, l, t, r, b);
            const bool hinted = hint && g_hintHero == hero && g_hintHolder >= 0;
            // WP-LAN-3: no frame, no name - a diamond on the portrait in the holder's colour. Another player's panel stays
            // dimmed: the game shows the union of all selections as "selected" (WP-31b §9 item 1), so without the dimming
            // his expanded panel would look like one this player can command
            const int cx = (l + r) / 2, dy = t + 10 * sc, dhw = 6 * sc, dhh = 9 * sc;
            if (holder < 0 || holder > 3) {
                if (!hinted) continue;
            } else {
                const uint16_t c = kSlot[holder];
                if (holder != local) s.Veil(l, t, r, b);
                if (!(hinted && !blinkOn)) s.Diamond(cx, dy, dhw, dhh, c, holder == local ? kWhite : Shade(c, 1, 4));
            }
            if (hinted) {
                // the refused click: the holder's diamond blinks bigger, his name alone centred above it
                const uint16_t c = kSlot[g_hintHolder];
                if (blinkOn) s.Diamond(cx, dy, dhw + 2 * sc, dhh + 3 * sc, c, kWhite);
                char name[20];
                Session::PlayerName(g_hintHolder, name, sizeof(name));
                const int bw = static_cast<int>(std::strlen(name)) * 6 * sc + 3 * sc;
                Plate(s, (std::max)(0, cx - bw / 2), dy - dhh - 12 * sc, name, sc, c);
            }
        }
    }
    if (hint) Append(text, sizeof(text), pos, "hint=%08X:%d ", static_cast<unsigned>(g_hintHero), g_hintHolder);
    AcquireSRWLockExclusive(&g_textLock);
    std::memcpy(g_last, text, sizeof(g_last));
    ReleaseSRWLockExclusive(&g_textLock);
}

void Set(bool on, bool names) {
    g_on = on;
    g_names = names;
}

bool Install() {
    if (g_installed) return true;
    const Settings& c = Config();
    g_on = c.markers;
    g_names = c.markerName;
    AddCommands("coop_marks", &Verbs);
    g_installed = true;
    Logger::Info("Coop: marks - %s: diamonds above held heroes (slot colours amber / sky blue / pink / lime), %s; on the HUD strip a diamond on "
                 "each held portrait (no frame), another player's panels dimmed; local drawing only ([Coop] Markers=%d, MarkerName=%d).",
                 g_on ? "on" : "OFF", g_names ? "other players' names above theirs all the time" : "a name above only after a click on his hero",
                 g_on ? 1 : 0, g_names ? 1 : 0);
    return true;
}
} // namespace Coop::Marks
#endif
