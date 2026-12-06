# LAN5 — test LAN 5: jeden rozjazd rdzenia (punkt SI z alarmu) i „warstwy” ramki zaznaczania (2026-12-06)

Ryzyka planu: R25 (rozjazdy w długiej misji — tu artefakt haszu) i R26 (środowisko gracza ≠ laboratorium — ramka na 144 Hz).

Test LAN użytkownika z 2026-12-06 19:04 (PC gospodarz 144 Hz, laptop klient 120 Hz; misja HB z `Continue`; logi
`tools\out\coop\lan_test5\WYNIK_LAN_HOST_20261206_1904`, `…\wynik_KLIENT_20261206_1904`, zdjęcie użytkownika). Zgłoszenie:
„jest lepiej, chyba się już nie dzieje [R26]; raz było przycięcie i pisało, że rozjazd i synchronizuje; zaznaczanie kursorem
wygląda, jakby lagowało — kilka warstw nachodziło jedna na drugą”. Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone.
Wyniki laboratorium: `tools\out\coop\r27\`.

**Wyniki.** (1) R26 potwierdzony na laptopie: 0 wierszy `WorldGuard: hit` u obu przez całą sesję. (2) Jedyny rozjazd (takt
3625, sam rdzeń haszu pełnego, SYNC w takcie 3681) to **artefakt haszu**: punkt zapamiętany przez SI strażnika po alarmie
ma u obu maszyn liczby ~1e-30 — bity wskaźnika na stercie i bajty stosu; wycięty z haszu. (3) „Warstwy” ramki zaznaczania:
w co-op róg ramki z gry był ~110–270 px za kursorem (stan ramki to F gracza, zmieniany jego poleceniami D taktów później),
a klatki między taktami rysowały go pod kursorem — na 144 Hz dwie, trzy ramki naraz. Teraz każda klatka rysuje róg pod
kursorem, póki przycisk jest wciśnięty.

## 1. Sesja [Z]
- Epoka 1: takty 0–3681, rozjazd rdzenia w takcie 3625 (lekkie hasze równe), jeden SYNC (zapis gospodarza w miejscu,
  ~1 s „przycięcia” — to, co widział użytkownik). Epoka 2: takty 3681–9784 (6 103 takty), **0 różnic**; koniec poziomu.
- Wiersz „epoch N ends” liczył od początku sesji (w epoce 2 „9784 ticks … 3 differ”, choć różnic nie było, i zakres
  poziomu za końcem epoki) — poprawione: liczby tej epoki (`coop_session.cpp` `g_epochBase`), najdłuższe czekanie sesji.
- Postoje: u gospodarza 7,9 s i 4,6 s czekania na klatkę laptopa (takty 4747 i 5146), u laptopa 4,0 s na PC (5228) —
  bez rozłączenia, gra ruszyła sama. Laptop: 18 wierszy `Spike`, dwa razy „main thread silent” 3 s przy starcie i
  wczytaniu (kompilacja shaderów, `D3DCOMPILER_47`), dwa nieudane połączenia, zanim gospodarz zaczął czekać — znane.

## 2. Rozjazd w takcie 3625 [Z / K]
`tools\coop_lan_divdiff.ps1` na zrzutach `coop_div_e1_t3625_p0/p1`: w pierścieniu różni się tylko takt 3625 (rdzeń,
część 672 = `el90`, 1 752 B), w spisie bloków z taktu 3676 — **2 z 240 422**: zapisy archiwum z adresami powrotu
`0x004159DA` i `0x00415A11`, `?@el90+12AC` / `+12B0` (klient), 4 B każdy: A `0E0F2848` / `0D21E8D0`, B `0AB934A8` /
`03A35370`. Bajty obok (`+12A8` = `+0xF0`, `+12B4` = `+0xFC`, `+12B5` = `+0xFD` = 1) równe.

Serializator SI (`RHartificialintelligence.cpp`, wiersze 4023–4036, `edi` = obiekt SI = `el+0x11B8`): `+0xF0` (1 B), **Vec2
`+0xF4` / `+0xF8`** (4 + 4), `+0xFC`, `+0xFD` (1 B). Vec2 to **punkt zapamiętany przez SI**, `+0xFD` = „punkt ważny”:
- pisze go tylko `0x00413240(Vec2 przez wartość, a3, a4)` (`0x0041327A`: `this+0xF4 = punkt`, potem `0x004132D0(a3, 1, a4)`
  ustawia `+0xFD = 1`) — i bezpośrednio `0x0040D33E..0x0040D34E` (niżej);
- czyta go `0x00417ED0(&punkt, 0)` (gdy `+0xFD`; odległości kandydatów od punktu porównane ze stałą `0x00677488`) i
  `0x00411494` (kopia punktu do `0x00412E90`).

Wołający `0x00413240` (11): dziesięciu bierze punkt z `0x0040CBF0` (struktura `+0xD0`) albo `0x0040CC20` (pozycja
elementu przez `0x004165E0` — każda ścieżka wypełnia wynik w całości). Jedenasty to obsługa wiadomości SI `0x0040D150`:
kopiuje 7 dwordów wiadomości (`rep movsd`), rozdział po rodzaju `[wiad+0x20]` (`0x0040D3D8` → `0x0040D3C0`); **rodzaj
0x16 → `0x0040D32D`: punkt = `wiad+0x00` / `+0x04`**, potem `0x00413240(punkt, 8, 2)`.

Jedyny nadawca rodzaju 0x16 (sprawdzone wszystkie 18 miejsc z natychmiastowym `0x16` w pliku: reszta to numery stanów
obsługi wyjątków albo inne struktury, `0x0056BD7D` = rodzaj na `+0`, `0x00518133` = zdarzenie tłumacza) to **przekazanie
alarmu `0x004235A0`** (wołane z dyspozytora SI `0x0042E8AE` i `0x0042FE2C`): wiadomość na stosie `S+0x44` ma `+0x00` =
`[ebp+4]` — **WSKAŹNIK elementu nadawcy**, `+0x1C` = 3, `+0x20` = 0x16, a `+0x04..+0x1B` nie są pisane (bajty stosu);
rozsyłana do elementów typu 4 w zasięgu (`0x00423768`, `call [eax+0x24]`). Odbiorca bierze więc bity wskaźnika i bajty
stosu za współrzędne: przy adresach sterty poniżej ~0x38000000 to liczby < 1e-5 — dla obu maszyn ten sam punkt (0, 0) w
rogu mapy, inne bity. Spis z taktu 3676 (51 taktów później) nie ma innych różnic.

**Ryzyko [N]:** wskaźnik od ~0x38000000 w górę albo bajty stosu z prawdziwą liczbą dałyby punkt, który maszyny traktują
inaczej; wtedy różnica wyjdzie w pozycjach (lekki hasz) i SYNC naprawi ją jak każdą inną. Poprawka u nadawcy (wyzerować
`+0x04..+0x1B`) nie wystarcza — `+0x00` musi zostać wskaźnikiem (inni odbiorcy rodzaju 0x16 mogą go czytać jako nadawcę).

**Poprawka [K]:** `src\coop\coop_hash.cpp` `kSiteCuts`: `{ 0x004159DA, 0, 4 }`, `{ 0x00415A11, 0, 4 }` (cały punkt `+0xF4` /
`+0xF8` SI — także wtedy, gdy jest prawdziwy: jego skutki i tak widać w pozycjach). Protokół bez zmian (9).

## 3. Ramka zaznaczania [Z / K]
Zdjęcie użytkownika (PC): trzy prostokąty o wspólnym górnym prawym rogu i różnych dolnych lewych — ślady rogu z kilku
klatek. `RHEngine::DrawSelection 0x004D0400` (z `Update` `0x004C9407`, gdy `E+0x72` / `+0x73`) rysuje 4 linie od `E+0x78`
do `E+0x80`. W co-op cały stan ramki (`+0x71..+0x74`, `+0x78..+0x87`) jest F gracza (`coop_view.cpp` `kF`) — zmieniają go
tylko jego polecenia, D = 3 takty później; między taktami w silniku leży żywa kopia F gracza lokalnego (`View::kLive`),
odnawiana po każdym takcie. Hak `UiScale::Hook_DrawSelection` (2026-11-16) kładł róg pod kursor tylko w klatkach między
taktami: klatka taktu rysowała róg spóźniony, następne — pod kursorem.

**Poprawka [K]:** `src\ui_scale.cpp` — w każdej klatce, póki przycisk jest wciśnięty (`[[0x006C0C4C]+0x1F]`: tłumacz gry,
w co-op między taktami żywy, który zdarzenia lokalne widzi od razu — `coop_cmd` `TakeSimulation` → `CallHidden`), róg =
kursor (przez `ViewZoom::ScreenToFrame`); po puszczeniu róg zostaje w miejscu puszczenia, aż gra zamknie ramkę (w co-op D
taktów później, gdy wykona się polecenie puszczenia). Wartość gry wraca po rysowaniu (symulacja jej nie widzi). Dotyczy
obu budów — w grze jednoosobowej klatka taktu rysowała dotąd róg z chwili obsługi wejścia (różnica kilkunastu pikseli
przy szybkim ruchu). Log: „Selection frame N: drawn under the cursor (the button held) - the game's corner X px …” dla
pierwszych 10 przeciągnięć.

## 4. Weryfikacja [Z]
Jedno polecenie w tle (`tools\out\coop\r27\run.ps1` → `summary_20261206_194012_d1.txt`, `sp_20261206_194116.txt`), przed
startem `Get-Process Game` (pusto), tylko lustra A / B, pliki gracza bez zmian (23 pliki = stan sprzed).

| Przebieg | Co | Wynik |
|---|---|---|
| **d1** para, F2, 2560 × 1440 HD, lupa, hasz pełny co takt | `tools\coop_scn\lan5_drag.pscn` (nowe `down` / `up` w scenariuszach `coop_lab.ps1`): przeciągnięcie u klienta, u gospodarza, u klienta przy lupie 1,5, u obu naraz | wiersze „Selection frame” u obu: przycisk widziany, róg gry **112 / 267 px** (A) i **144 / 155 / 270 px** (B) za kursorem — ramka rysowana pod kursorem; zrzut klatki klienta w połowie przeciągnięcia: **jedna ramka, róg pod kursorem**; werdykt **PASS** (`-Strict`): lekki hasz równy w 735 taktach, rdzeń w 734, `rand()` 3 093 = 3 093, logika równa; „epoch 1 ends … 740 hashes compared, 0 differ” (liczby epoki) |
| **SP** budowa ON, `[Coop]` wyłączony | lustro A, F2: `-Smoke`, dwa przeciągnięcia | smoke PASS (25,1 taktu/s); „co-op OFF … no co-op hook”; „Selection frame 1/2: drawn under the cursor … 0 / 13 px”; 0 wyjątków, 0 `WorldGuard: hit` |

Nie sprawdzone w laboratorium [N]: punkt SI z alarmu (stan HB z takim strażnikiem nie jest odtworzony — poprawka to samo
wycięcie z haszu, jak R25); ramka przeciągana prawym przyciskiem (`+0x73`), jeśli gra taką ma — bez wciśniętego `+0x1F`
rysowany jest róg gry, jak przed zmianą w klatkach taktu.

## 5. Pliki
`src\coop\coop_hash.cpp` (`kSiteCuts` LAN5), `src\ui_scale.cpp` (`Hook_DrawSelection`), `src\coop\coop_session.cpp` (wiersz
końca epoki), `tools\coop_lab.ps1` (`down` / `up` w `.pscn`), `tools\coop_scn\lan5_drag.pscn` (nowy), `docs\COOP_PLAN.md`
(wiersz), ten plik.
