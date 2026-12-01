# WP-40b — po Alt+Tab martwa mysz i klawisze (poprawka WP-40, 2026-12-01)

Zgłoszenie z pierwszej próby LAN po WP-40: u gospodarza (zwykła, widoczna gra, paczka `SherwoodCoopLAN.zip`) po Alt+Tab
i powrocie „blokuje się kursor i klawisze”. Log tej gry (`SherwoodFix.log`, 22:24–22:29): same pary „game window
deactivated - co-op: … runs on in the background” / „game window activated”, gracz był jeszcze w **menu głównym** (bez
poziomu i bez sesji), ostatni stos strażnika w pętli okna `0x0053BBAE` → `0x0053C58B` → `PeekMessage` w `0x005E13D8`
(pętla menu kręciła się — nie wisiała). Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Nic nie zatwierdzone.

## 1. Przyczyna [K]
Aktywacja w procedurze okna gry (`0x004094F0`, gałąź `WM_ACTIVATEAPP(TRUE)` od `0x004095F0`):
```
004095F0  mov al,[0x6A6D27] / test al,al / je 0x409610       ; flaga 0 -> zwykła aktywacja
004095FF  push hwnd / call IsIconic / test eax,eax
0040960A  je 0x40969B                                         ; flaga 1 i okno nie zminimalizowane -> NIC (return 0)
00409610  flaga=1, ShowWindow(SW_RESTORE), pętla IsIconic, 0x005E3F70 (tryb),
00409660  SBInput::Acquire([flaga]) = przejęcie klawiatury i myszy, 0x005185B0,
0040967E  dźwięk 0x005A7B40(1), pętla ShowCursor(0) aż licznik < 0
```
WP-40 przy dezaktywacji w co-op wołał oryginał (puszcza DirectInput, `ShowCursor(1)`, pauza dźwięku) i od razu wpisywał
`[0x006A6D27] = 1`. Mod zwraca dla okna gry `IsIconic = FALSE`, więc przy powrocie gra widziała „już aktywna, nie
zminimalizowana” i **pomijała całą aktywację**: DirectInput zostawał puszczony (mysz i klawisze martwe), dźwięk
wstrzymany, licznik kursora nie wracał. `InputFix` ponawia tylko przejęcie, które się nie udało — tu przejęcia nie było
wcale. Do tego WP-40 robił to przy każdym włączonym co-op, także w menu głównym (przypadek użytkownika). Zgodne z logami:
u użytkownika po „activated” nie ma żadnej linii przejęcia; w laboratorium WP-40 (`pair_20261201_190947_B.log`) po
`co focus on` też nie (laboratorium tego nie łapało — `WP-40.md` §6 miało to jako [N]).

## 2. Poprawka (tylko budowa co-op; gra jednoosobowa bez zmian)
1. **Kiedy „gra w tle”** (`coop_modal.cpp`, `BackgroundRun`): tylko gdy sesja gra poziom — trwa epoka albo sieć jest
   otwarta (rola gospodarz/klient) i poziom działa (SYNC między epokami). Menu główne i każde menu bez sesji: Alt+Tab
   jest grą, dokładnie jak bez co-op.
2. **Powrót** (`window_manager.cpp`): dezaktywacja w sesji zapamiętuje, że flaga jest trzymana (`g_coopHeldActive`). Przy
   `WM_ACTIVATEAPP(TRUE)` po takiej dezaktywacji mod wpisuje z powrotem wartość gry (0 — tę zapisała jej dezaktywacja)
   i woła oryginał: **cała aktywacja gry biegnie jak w grze jednoosobowej** (przejęcie z `0x00409660`, dźwięk, kursor,
   `SW_RESTORE`). Wybrane zamiast „flaga 0 w tle + blokada tylko oczekiwania”: tamto wymaga łatania `RHGame::Run`
   (`0x0050F92B` / `0x0050F946`) i siedmiu innych odczytów flagi w pętlach menu; tu kod aktywacji jest w całości grą.
   Linia logu: `game window activated - co-op: the game's own activation ran (active flag …, SBInput::Acquire(1) N call(s),
   last from 0x… -> wynik, foreground …)`.
3. **`SetCursorPos`** (`coop_modal`, bez zmian, sprawdzone): jedyny wołający importu `0x006772A8` to `Run` (`0x0050F98E`,
   co obieg); połykane tylko, gdy okno gry nie jest na wierzchu. W menu głównym gra go nie woła, a pierwszy obieg po
   powrocie centruje znowu — wskaźnik nie może utknąć. Bez sesji `Run` w tle i tak stoi (jak w grze), więc nic nie woła.
4. **Laboratorium**: `co focus off` wysyła `WM_ACTIVATEAPP(FALSE)` ze znacznikiem `lParam = 0x57503431` (nieparzysty —
   nigdy identyfikator wątku); tryb testowy przepuszcza wtedy dezaktywację gry także poza sesją (sprawdzenie menu
   głównego; bez znacznika tryb testowy nadal ją połyka). `InputFix` w budowie co-op liczy wywołania
   `SBInput::Acquire(1)` (liczba, udane, adres powrotu, wynik) — tylko do logu i odpowiedzi `co focus`.

Pliki: `src\coop\coop_modal.cpp/.h`, `src\window_manager.cpp` (pod `#if SHERWOODFIX_COOP`), `src\input_fix.cpp/.h` (liczniki
pod `#if SHERWOODFIX_COOP`), `tools\coop_scn\f2_focus.pscn` (nowy), `tools\coop_lan\CZYTAJ.txt` (punkt o Alt+Tab).

## 3. Dowody [Z] — lustra A/B, ukryte, 127.0.0.1, przed każdym startem `Get-Process Game` (gry użytkownika nie było)
**Menu główne, bez sesji** (`tools\out\coop\lab\w40b_menu1_A.log`): `co focus off` → „game window deactivated.” (zwykła
ścieżka gry, flaga 0) → strażnik trybu testowego wysyła aktywację → „activated” + „DirectInput acquire failed on
activation (foreground=0)”; licznik `Acquire(1)` 2 → 3, ostatnie z `0x00409665` (= powrót z `call` w `0x00409660`),
`active=1`. Brak linii „co-op: … runs on” — menu główne jest grą. Wstrzykiwany `moveto` w laboratoryjnym menu głównym
(640×480 w ukrytym oknie 1280×720) nie rusza kursora gry **także przed jakąkolwiek zmianą fokusu** (świeże B,
`w40b_menu2_B.log`) — ograniczenie laboratorium, nie skutek poprawki.

**Sesja, `f2_focus`** (`pair_20261201_224721_w40c_play.txt`, `…_A.log`, `…_B.log`; F2, 25 taktów/s, pełny hasz co takt):
- klient poza fokusem od taktu 151 do 267 (4,5 s), gospodarz od 403 do 560 (6,3 s); w tym czasie obaj wydają polecenia
  (`co hclick` wykonane u nieaktywnego), takty idą u obu;
- powrót u obu: „the game's own activation ran (active flag 1, SBInput::Acquire(1) 1 call(s), last from 0x00409665 -> 0,
  foreground 0)” — wynik 0, bo ukryte okno nie może przejąć DirectInput (tak samo przy każdym starcie laboratorium);
- po powrocie wstrzyknięty Esc otwiera menu pauzy (klient: 26 taktów pod menu, gospodarz: 31), klik w „Kontynuuj”
  (876,374) je zamyka;
- hasze: epoka 1 — **1 052 porównane, 0 różnic** u obu; czekanie bramki: A 1 takt (39 ms), B 0.

**Regresja WP-40, `f2_esc`** (`pair_20261201_224859_w40r_play.txt`, logi `…_A.log` / `…_B.log`): menu Esc klienta 15 209 ms
/ 379 taktów (WP-40: 15 247 / 380); fokus klienta 610 → 813 jak wyżej (aktywacja gry z `0x00409665`); zapis gospodarza
→ `SAVE_NAMED` w takcie 900 u obu („Wp40Host” / „CoopGospodarz”), zapis klienta odmówiony; wczytanie gospodarza przy
otwartym menu → menu zamknięte stanem 7 po 1 355 ms → SYNC 2 → epoka 2. **Hasze: epoka 1 — 1 148 / 1 147 porównane,
0 różnic; epoka 2 — 1 644 / 1 644, 0 różnic** (gospodarz / klient).

**Cisza**: `tools\audio_check.ps1` w trakcie `f2_esc` — „no audio session” dla A i B.

## 4. A0.1 i paczka
**A0.1 PASS na obu budowach** (`tools\out\coop\wp40b\a01.ps1` = skrypt WP-40 ze znacznikami `a01off40b` / `a01on40b`,
wynik `tools\out\coop\wp40b\a01_final.txt`). OFF `75E3F35F…`: `-Smoke` PASS (A 527, B 553 taktów,
`smoke_20261201_225049.txt`), powtórka `m1` ↔ `A/busy` `-Strict` PASS (`verdict_20261201_225326_m1_Abusy-Ba01off40b.txt`),
w logu przebiegu (`run_20261201_225150_B.log`) 0 linii `Coop:`. ON `D164B7C1…` z `Enabled=0`: `-Smoke` PASS (530 / 553,
`smoke_20261201_225327.txt`), `m1` `-Strict` PASS (`verdict_20261201_225604_m1_Abusy-Ba01on40b.txt`), w logu
(`run_20261201_225428_B.log`) jedna linia „co-op OFF … no co-op hook”, 0 `[ERROR]`. Lustra A i B mają na końcu ON
`D164B7C1…` z `coop_A.ini` / `coop_B.ini`.

Paczka `release\coop\SherwoodCoopLAN.zip` (732 084 B, SHA-256 `7920AF1FBEC71236…`, winmm.dll `D164B7C1…`, `CZYTAJ.txt` z
punktem o Alt+Tab): próba na sucho `coop_lan.ps1 -Proba` **PASS** (`tools\out\coop\wplan2\proba_20261201_225631.txt`: epoka
z oboma graczami, 0 różnic haszy, „no audio session” u gospodarza i klienta, pliki gospodarza przed = po, gra klienta
tylko czytana, wyniki bez nazw, ścieżek i hasła).

## 5. Do sprawdzenia ręcznie (prawdziwego Alt+Tab w ukrytym oknie zrobić się nie da)
1. **Menu główne** (bez sesji): Alt+Tab do innego okna i z powrotem — mysz i klawisze działają od razu, dźwięk menu
   wraca. W logu „game window deactivated.” / „activated.” (bez „co-op”).
2. **W sesji, w misji** (u każdego z graczy po kolei): Alt+Tab na kilka sekund — u drugiego gracza świat idzie dalej, a
   kursor Windows w innym oknie nie jest przyciągany do środka gry. Po powrocie od razu działa mysz (kursor gry, kliknięcia),
   klawisze (Esc, strzałki) i dźwięk. W logu: `activated - co-op: the game's own activation ran (… -> 1, foreground 1)`
   — **wynik 1** (w laboratorium 0, bo okno ukryte). Gdyby był 0, zaraz po nim powinno być „DirectInput re-acquired
   after N retries”.
3. Alt+Tab w menu Esc w trakcie sesji i powrót — menu dalej obsługuje mysz i klawisze.
4. Gdyby mimo to wejście było martwe: zanotować, gdzie (menu / misja / menu Esc), i przysłać `SherwoodFix.log`.

## 6. Pliki gracza
`tools\out\coop\wp40b\user_files_before.txt` / `user_files_after.txt` (tylko odczyt, `coop_lab.ps1 -UserFiles`):
23 pliki **bez zmian** (migawka „przed” zrobiona po pierwszych przebiegach — te i tak nie piszą do folderu gracza). `tools\deploy.ps1`, `src\build` (poza MinHookiem czytanym przez CMake) i `htest.ps1`
nieużywane; nic nie commitowane ani pobierane; instancje kończone po PID.
