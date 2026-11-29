# WP-10a — Rdzeń poleceń (2026-11-29/30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: przechwycenie na wejściu tłumacza, klasy zdarzeń, obiekty tłumacza gracza
i świata z cyklem życia, trasowanie zdarzeń logiki, wykonanie w takcie z opóźnieniem D w kontekście polecenia,
nagrywanie i powtórka przez moduł co-op, punkt `OnDialog`, format `CmdEvent`, polecenia testowe `co …` i poprawki
laboratorium. Kryterium: N1 przez moduł co-op z D = 3 (w tym gesty miecza), dziennik wykonania powtórki równy
nagraniu; A0.1. Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\lab\`
i `tools\out\coop\wp10a\` (niżej same nazwy plików). Nic nie zostało zatwierdzone (commit robi sesja główna).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_proto_cmd.h` (nowy) | format `CmdEvent` (54 B, little-endian; dodatek B), rodzaje `K_TRANSLATOR` i zarezerwowane `K_HUD_HERO_STATE` (WP-32), `K_HUD_PANEL_ACTION` (WP-32), `K_CAMP_ACTION` (WP-61), flagi (rodzaj argumentu, `F_HAS_WORLD`, `F_HAS_TARGET` planu B), `Encode` / `Decode` ze sprawdzeniem (rozmiar, rodzaj, kategoria, flagi, liczby skończone, zoom), `SelectionHash`, `EventHash`. Czysty C++ (bez Windows), struktura bez inicjatorów składowych |
| `src\coop\coop_cmd.h`, `coop_cmd.cpp` (nowe) | przechwycenie, klasy, obiekty tłumacza, trasowanie, kolejka lokalna z D, wykonanie, `SAVE_POINT`, punkt `OnDialog`, etapy taktu, punkty `OnScreenToWorld` / `OnSwingRecognised` albo własne haki, pomocnicze funkcje testów |
| `src\coop\coop_test.h`, `coop_test.cpp` (nowe) | polecenia `co rec`, `co play`, `co stop`, `co session`, `co wclick`, `co cam`, `co hero`, `co wander`, `co tr`, `co tickblock`, `co testhelp`; sesja nagrania / powtórki (pliki, porównanie w locie) |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_cmd.h"` i jedna linia `Cmd::Install();` po `Tick::Install()` |
| `src\CMakeLists.txt` | **poza listą WP-10a, konieczne**: `coop/coop_cmd.cpp`, `coop/coop_test.cpp` na liście źródeł budowy ON (§8.1: pierwszy pakiet toru G, który plik używa, dopisuje go do budowy) |
| `tools\coop_lab.ps1` | poprawka wyścigu `Enter-FromMenu`; `-Run -Coop 1` przez `co rec` / `co play` / `co session` / `co stop` (sonda wtedy się nie instaluje); `-Verdict -Coop 1` porównuje dzienniki wykonania; w scenariuszach przy `-Coop 1`: `camto` = `co cam`, `wclick` / `hclick` = `co wclick` (bez ruchu kamery), `hero N` = `co hero N`; nowe słowa `untilfight [S]`, `untilnofight [S]`; `-Camera local` = powtórka z własną kamerą; opis w nagłówku |
| `tools\coop_scn\n1_fight.scn` (nowy) | **poza listą WP-10a**: scenariusz N1 (F1: zaznaczenie, dwa przejścia, walka ze strażnikiem 93, sześć pociągnięć mieczem) |

Budowy (linia konfiguracji z §8.1): `tools\out\coop\build` (ON) i `tools\out\coop\build_off` (OFF), obie bez
ostrzeżeń (`build_on_5.log`, `build_off_1.log`). Kopie: `winmm_on_wp10a_final.dll` (938 496 B, SHA-256
`4E0660C71F39848E…`) i `winmm_off_wp10a.dll` (886 784 B, `DDCD8D0B9C358281…` — bajt w bajt ta sama co końcowa budowa
OFF WP-00).

## 2. Droga polecenia (jak działa)

**Przechwycenie** (hak `0x005460C0`). Wywołanie jest „z wejścia”, gdy kontekst to `Live`, na stosie nie ma innego
wywołania haka (licznik głębokości; pętla okna zaczyna go od zera), adres powrotu nie leży w ciele `HandleEvent`
(`0x005460C0..0x00546F50` — tłumacz woła sam siebie `mov ecx, esi; call 0x5460c0` [K]) i nie trwa wywołanie z ukrytymi
słuchaczami. Klasa wg kodu (§3.3):

| Klasa | Kat. 0 | Kat. 1 | Kat. 2 | Co się dzieje |
|---|---|---|---|---|
| SIMULATION | 13–18, 26, 27, 39 | 1, 2, 3 | 1, 3, 4, 5, 9, 10, 13, 14, 18, 21, 22, 35–39 | do otwartej ramki gracza lokalnego |
| LOCAL | 1–10, 19, 20, 23, 24, 35, 38, 40, 45 | — | 41, 42 | żywy tłumacz od razu, ze słuchaczami |
| SESSION (gospodarz) | 11, 12, 41, 42, 44 | — | — | 11 → `SAVE_POINT`; 12 → od razu lokalnie, kolejka porzucona; 41 / 42 / 44 → ramka gospodarza |
| BLOCK | 21, 36, 37; u klienta 11, 12, 41, 42, 44 | — | — | porzucone, wpis w logu |
| INTERNAL | 28–34, 46 | — | 2, 6–8, 11, 12, 15–17, 19, 20, 23, 25–33, 40 | na poziomie zerowym w `Live` przychodzą tylko z wczytania i z `PostInitialize` (te fazy nie mają jeszcze kontekstu — WP-13): jak w grze, a 28 / 29 / 46 dostają też obiekty tłumacza (ukryte) |
| UNKNOWN | reszta | — | reszta | porzucone, wpis w logu |

Polecenie (`CmdEvent`): kategoria, kod, parametr, argument jako **id elementu bohatera drużyny** (argument spoza drużyny
→ odrzut przy nadaniu), wskaźnik (kat. 1: własny `Vec2` zdarzenia, inaczej `[żywy+0x84]`), blok widoku (kamera
`E+0x4738`, zoom `E+0x475C`, viewport `E+0x4728`), pozycja świata z własnego wywołania `0x004DEE70` przez łańcuch haków
moda („lupa” w HD), `nSel` / `selHash` (kontrola). Filtry nadawcy: kat. 1 przy `E+0x6C == 0` (wskaźnik nad oknem) i
przy blokadzie `+0x23` nie idzie w ramce. Kat. 0 i 1 wykonuje od razu żywy tłumacz **z ukrytymi słuchaczami**
(`[tr+0xC] = [tr+8]`, PairScope na żywy): ślad gestu, modyfikatory, pozycja wskaźnika. **Kat. 2 nie** — kod tłumacza
dla 13 / 14 / 21 / 22 sam pisze symulację (`0x0049D680` → `[pc+0x500]`, `[pc+0x604]`, `[pc+0x48A]`) [K]; tryb kursora
żywego tłumacza wyrównuje się po wykonaniu (krok 5 §3.3: `+0x16`, `+0x20`, `+0x21`, `+0x26`, `+0xA2..+0xA9`, o ile nie
czeka nowsze polecenie gracza).

**Sklejanie** (§3.4): ruch wskaźnika po ruchu (z samymi „trzymanymi” między nimi) zastępuje poprzedni; „trzymany” lewy
(0x40) / prawy (0x80) [K: `0x00628240..0x006283A0` — kursor ustawia 0x40 przy KAŻDEJ aktualizacji z wciśniętym
przyciskiem, 0x01 klik, 0x08 dwuklik, 0x02 / 0x10 prawy, 0x80 prawy trzymany] powtórzony w tym samym ciągu jest
pomijany; przepełnienie (64) zdejmuje najstarszy ruch / „trzymany”. Kanoniczny ciąg ramki przy przeciąganiu:
`[ruch(ostatnia pozycja), trzymany]`.

**Kolejka lokalna** (do WP-21a): otwarta ramka zamykana na początku etapu poleceń taktu T jako ramka T+D (pierścień 32),
D = `[Coop] InputDelay` (1..15). W takcie T: polecenia sesji gospodarza (`SAVE_POINT`), potem gracze w kolejności
rotowanej (n = 1). **Wykonanie polecenia gracza p**: LOKALNE na bok (kamera, viewport, zoom, `E+0x6C`), blok widoku z
polecenia, `E+0x6C = 1`, `ScreenToWorld` odpowiada pozycją świata z polecenia, `ContextScope(Command, p)`, para
`[0x006C0C4C]` / `E+0x68` = tłumacz p, zdarzenie zbudowane od zera konstruktorami gry (`0x005490A0`, `0x005491A0`,
`0x005492A0`) → `o_Translator`; potem kamera: polecenie gracza zdalnego nigdy jej nie rusza, własne zostawia zmianę
(środkowanie), gdy żywa kamera stała tam, gdzie przy nadaniu; reszta wraca. Po fazie poleceń w parze staje **tłumacz
świata** na cały takt (od końca etapu 400 do części „po” etapu 990 — także przez części „po” 600–900 innych modułów).

**Trasowanie zdarzeń logiki** (w fazach `Command` / `Tick`; wywołania spoza ciała tłumacza): (R1) kat. 2 z argumentem =
bohater drużyny i kodem z listy §3.2 → tłumacz gracza, który go trzyma (w WP-10a: zaznaczony = gracz 0), inaczej świat;
(R2) kat. 0 28 / 29 / 46 / 39 → tłumacz fazy ze słuchaczami, potem każdy inny obiekt i żywy z ukrytymi (39: wszyscy
biorą wartość `+0x17` tłumacza fazy); (R3) kat. 2 13 / 18 / 22 / 32 / 33 z argumentem 0 → najpierw inne obiekty
(ukryte), potem tłumacz fazy ze słuchaczami. **Odstępstwo / uzupełnienie planu**: w kontekście `Command` „światem” z
reguł R2 / R3 jest tłumacz gracza p (jest tłumaczem fazy) — tak skutki słuchaczy (np. `0x004DE170` pisze w
`[E+0x68]`) trafiają w obiekt gracza, który wykonuje polecenie, jak w grze jednoosobowej; w takcie — tłumacz świata
jak w planie. Po każdym `Reset` (46 przez R2, ukryte 46, zapis `SAVE_POINT`) `+0x84 / +0x8C` obiektów wracają do
wartości sprzed niego (Reset wpisuje lokalne `[0x006C1300]`) [Z: przed poprawką zapis gospodarza zostawiał w tłumaczu
świata 876,374 — pozycję wskaźnika tej instancji].

**Obiekty tłumacza** (§3.3 warunki 1–5): po konstruktorze `RHGame` `new(0xAC)` gry, `memset 0`, `0x00545BD0`,
słuchacze skopiowani z żywego przez `0x00547080` (silnik, RHGame) — tłumacz świata i gracza 0. Na wejściu destruktora
`RHGame`: wektor słuchaczy wyczyszczony, `0x00545ED0(obj, 1)` z zachowaniem `[0x006C0C4C]`. Pierwszy etap poleceń
poziomu kopiuje do obiektów sześć bajtów, które żywy dostał z pliku (`+0x1A`, `+0x28`, `+0x2A`, `+0xA2`, `+0x17`,
`+0x23`). `Coop::LiveTranslator()` = żywy obiekt przez cały poziom (`SetLiveTranslator(live)` od utworzenia obiektów
do ich zwolnienia — nadzbiór reguły WP-00 §9, działa też, gdy harness czyta pauzę w środku polecenia).

**`OnDialog`** (`ClaimDialog`, właściciel coop_cmd): pętla okna otwarta w fazie (`Command`, `Tick`, `Load`, `PostInit`)
— kontekst fazy na bok (`ContextScope(Live)` w pamięci ramki okna), para na żywy, licznik głębokości od zera (klawisze
okna to wejście najwyższego poziomu), `ScreenToWorld` polecenia rozbrojony, wywołania zwrotne `AddDialogObserver` (dla
det / cam / view); przy wyjściu odwrotnie. W `Live` (menu pauzy, potwierdzenie z rysowania) tylko licznik głębokości.

## 3. Haki (wszystkie przez `Coop::HookGame`, prolog z `tools\fninfo.py` 2026-11-29, właściciel coop_cmd)

| Adres | Funkcja, ABI | Prolog (sprawdzane bajty) | Kiedy |
|---|---|---|---|
| `0x005460C0` | tłumacz `HandleEvent`, `thiscall(tr, Event*)`, `ret 4` | `6A FF 68 D8 7F 66 00 64 A1 00 00 00 00` | co-op włączony |
| `0x004DC2C0` | słuchacz silnika, `thiscall(E+0x60, Event*)`, `ret 4` | `64 A1 00 00 00 00 6A FF 68 63 E4 65 00` | jw. (obserwacja: liczniki, skrót w R) |
| `0x00512580` | słuchacz RHGame, `thiscall(pGame, Event*)`, `ret 4` | `64 A1 00 00 00 00 6A FF 68 78 27 66 00` | jw. (obserwacja) |
| `0x0050B640` | konstruktor `RHGame`, `thiscall(pGame, a, b, c)`, `ret 0xC` | `6A FF 68 AB 22 66 00 64 A1 00 00 00 00` | jw. (po nim obiekty) |
| `0x0050A020` | destruktor `RHGame`, `thiscall`, `ret` | `6A FF 68 3B 18 66 00 64 A1 00 00 00 00` | jw. (przed nim zwolnienie) |
| `0x004DEE70` | `ScreenToWorld`, `thiscall(E, Vec2*)`, `ret 4` | `D9 05 9C 74 67 00 D8 B1 5C 47 00 00` | tylko gdy pierwszy bajt ≠ `E9` (lustra 1280×720); w HD punkt `OnScreenToWorld` |
| `0x00547600` | rozpoznanie gestu, `thiscall(tr, Vec2*, Vec2*)`, `ret 8` | `6A FF 68 EA 80 66 00 64 A1 00 00 00 00` | jw.; w HD punkt `OnSwingRecognised` (tylko zapis wyniku) |

Log [Z] (`run_20261129_234519_A.log`): siedem linii `Coop: hook … (coop_cmd) installed`, `ScreenToWorld via own hook,
swing via own hook`, `the point OnDialog -> coop_cmd`, etapy `cmd: commands of T …` (400) i `cmd: live translator back
…` (990), przebieg `test: co wclick / co hero / co wander` (500). Razem 9 haków co-op. W HD (szerokość ≥ 2048) gałąź
punktów fasady [N] — w tej pracy nieuruchomiona (lustra 1280×720).

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (gra gracza nie działała ani razu); tylko lustra A / B z własnym katalogiem
roboczym; instancje kończone po PID; po pracy żaden `Game.exe` nie działa.

### 4.1 Kryterium: N1 przez moduł co-op z D = 3

| Przebieg | Wynik | Plik |
|---|---|---|
| nagranie `n1b` (A, `-Coop 1`, `n1_fight.scn`) | 3 033 takty, 151 poleceń (przejścia `co wclick`, walka ze strażnikiem 93 od taktu 651, sześć pociągnięć — 5 rozpoznanych gestów: 5, 3, 5, 2, 5), D = 3, Robin żywy do końca | `run_20261129_234519_n1b_rec.txt`; `n1b_cmds.txt`, `n1b_A_rec_exec.txt` |
| powtórka `p1` w B (budowa `750ACAA2…`) | **X 151 = 151, R 151 = 151 — równe** (także pięć wyników gestu) | `verdict_20261129_235009_n1b_Arec-Bp1_exec.txt`, `n1b_B_p1_exec.txt` |
| powtórka `p2` w A (budowa `6064545C…`) | **X 151 = 151 równe**; R równe do linii 129, od 130 (piąte pociągnięcie, takt 1085) inne: w powtórce walka skończyła się wcześniej (`sw=-`) | `verdict_20261130_001535_n1b_Arec-Ap2_exec.txt`, `n1b_A_p2_exec.txt` |
| powtórka `p3` w B (**końcowa budowa** `4E0660C7…`) | **X 151 = 151 równe**; R jak w `p2` (różnica od linii 130) | `verdict_20261130_002541_n1b_Arec-Bp3_exec.txt`, `n1b_B_p3_exec.txt` |
| pierwsze nagranie `n1` (ten sam scenariusz, dwa pociągnięcia) | 2 477 taktów (Robin zginął w walce ze strażnikiem 93 — porażka misji), 59 poleceń, gesty 5 i 3; powtórka w B: X 59 = 59, R 59 = 59 | `run_20261129_233756_n1_rec.txt`, `verdict_20261129_234321_n1_Arec-Bp1_exec.txt` |

**PASS**: powtórka wykonuje dokładnie nagrane polecenia w tych samych taktach (linie X: takt, gracz, numer, zdarzenie,
blok widoku, punkt świata, skrót 54 bajtów `CmdEvent` zdekodowanych z pliku jak z sieci). Wyniki (R: odpowiedzi
`ScreenToWorld`, gesty, zdarzenia słuchaczy, zaznaczenie po, tryb kursora) zależą od determinizmu świata — przed
zaporą RNG WP-10b raz równe w całości (`p1`), dwa razy do 129. polecenia.

### 4.2 A0.1

| Punkt | Wynik | Dowód |
|---|---|---|
| OFF | 886 784 B, SHA-256 `DDCD8D0B…` = końcowa OFF WP-00; w mapie 0 symboli przestrzeni `Coop` (`@Coop@@`), w pliku 0 napisów `Coop:` | `tools\out\coop\build_off\Release\winmm.map` |
| OFF: `-Smoke` F1 500 | **PASS** (A 530, B 554 takty, 25,0/s) | `smoke_20261130_000738.txt` |
| OFF: powtórka `m1` ↔ `A/busy` `-Strict` | **PASS** — 2 121 losowań i 2 228 rozkazów identyczne | `verdict_20261130_001021_m1_Abusy-Ba01off10a.txt` |
| ON `Enabled=0` | log: `this build has the co-op code … co-op OFF … no co-op hook`, 0 linii `Coop: hook`; w mapie 128 symboli `Coop::Cmd`, 78 `Coop::Test` | `smoke_20261130_001026_A.log` |
| ON: `-Smoke` | **PASS** (A 526, B 553); końcowa budowa: **PASS** (A 527, B 552) | `smoke_20261130_001026.txt`, `smoke_20261130_002042.txt` |
| ON: powtórka `m1` `-Strict` | **PASS** (2 118 losowań, 2 224 rozkazy); końcowa budowa: **PASS** | `verdict_20261130_001305_m1_Abusy-Ba01on10a.txt`, `verdict_20261130_002319_m1_Abusy-Ba01onfinal10a.txt` |

### 4.3 Próby z planu

1. **Drugi obiekt tłumacza w działającej grze** [Z]: przy każdym `RHGame` dwa obiekty (świat, gracz 0); dwóch słuchaczy
   skopiowanych; tablice śladu gestu `+0x50` (64·szer. B) i `+0x54` (2·szer. B) — z obrazka 0x46 zablokowanego przez
   nasz DirectDraw — **równe tablicom żywego** (szerokość 18) we wszystkich przebiegach. Obiekty pracowały przez całe
   nagrania (gesty rozpoznane na tłumaczu gracza: `swing recognised -> 5 (Command, player 0)`). Cykl życia: po porażce
   misji i wyjściu do menu `RHGame 03A92C60 ends: the translator objects released after 1824 ticks`, po ponownym
   wejściu nowe obiekty (`made=4 freed=2`, `anomalies=0`), bez błędów.
2. **Pominięty blok `Tick` `0x004C7633`** (gest trzymany do końca walki): warunek wykrywany po takcie dla gracza
   (zaznaczony walczył przed taktem, po nim nikt, `+0x1F` tłumacza gracza ≠ 0). [Z] `tb2` (`co tickblock skip`): takt
   sesji 1149 — `B tickblock player=0 skipped`, następne puszczenie przycisku: `sel=-`. `tb4` (`co tickblock replay`):
   takt 1621 — blok odtworzony dla gracza (`0x004DE170(E, 1, 1, 1)` z jego tłumaczem w `E+0x68`), w tłumaczu gracza
   `swallow=1` (`+0xAA`), bez błędów. **W obu walka skończyła się śmiercią Robina** (porażka misji —
   `trial_tickblock_tb4_mission_failed.png`), więc `sel=-` to odznaczenie martwego bohatera, nie skutek bloku. Z kodu
   [K]: bez bloku `E+0x88 = 0`, więc przy trzymanym przycisku po WYGRANEJ walce uchwyt przeciągania `0x004DDFB0` zaczyna
   ramkę zaznaczania (`E+0x72 = 1`, gdy nikt nie walczy), a puszczenie robi zaznaczenie ramką — bohater zapewne zostaje
   odznaczony; z blokiem `E+0x88 = 1` przeciąganie stoi, a `+0xAA = 1` połyka puszczenie. [N] przypadek wygranej walki
   z trzymanym przyciskiem — nie udało się go ustawić w tle (`trial_tickblock_skip_tb2_exec.txt`,
   `trial_tickblock_replay_tb4_exec.txt`). **Decyzja**: domyślnie pominięty (§12 domyślne 8), odtworzenie gotowe za
   przełącznikiem `co tickblock replay`; zalecenie: włączyć je domyślnie razem z F gracza w WP-31a (pisze `E+0x88..0x8A`,
   dziś wspólne).
3. **Kod 39** [Z]: klawisz `[kbd+0x16E]` = DIK `0x3A` (Caps Lock), `+0x17` = **wyświetlanie krwi** przy ciałach
   (`trial_code39_before.png`, `_after.png`, `_diff.png`). Naciśnięcie idzie w ramce (`X … c=0 code=39`), po wykonaniu
   świat, każdy gracz i żywy mają wartość przełączającego (`sw17=1` we wszystkich, `trial_code39_t39_exec.txt`).
   **Decyzja**: jeden przełącznik dla świata (§12 domyślne 12) — skrypty #106 / #107 widzą ostatnie przełączenie
   któregoś gracza, a #107 (kod 39 z logiki, R2) ustawia wszystkich. Skutek uboczny: naciśnięcie jednego gracza zmienia
   krew u wszystkich; przełącznik jest czysto wizualny, więc alternatywa (kod 39 jako LOKALNE, świat tylko ze skryptów i
   pliku) jest prosta, gdyby użytkownik wolał.
4. **Okno z danych poziomu otwarte w takcie** [Z] (przy okazji: po porażce misji gra zaczęła poziom od nowa): trzy strony
   tekstu wstępu otwarte w takcie 1 — `dialog … opened inside the tick phase … its loop runs in the live context`; w
   trakcie pętli `co stat`: `ctx=Live`, `tr=e68=live`; po zamknięciu takt poszedł dalej (148 taktów), między taktami
   `tr=e68=live`, `anomalies=0` (`trial_dialog_in_tick.png`).
5. **Klasa SESJA** [Z]: szybki zapis (F1, DIK 0x3B) → `SAVE_POINT` w ramce taktu T+D → `executed at tick 245 through the
   world's translator`, w lustrze powstał `QuickSave`; szybki odczyt (F5, 0x3F) → od razu, kolejka porzucona, poziom tyka
   dalej, `+0x84` tłumacza świata (0,0) po zapisie i odczycie.
6. `co wander on 7`: kamera 388 → 463 w 4 s, 36 ruchów wskaźnika wziętych jako polecenia; `co testhelp`, `co tr`,
   `co tickblock` działają. Cisza: „no audio session” w każdym `-Run` i w instancjach prób.

### 4.4 Pliki gracza i `hd\`
`user_files_before.txt` ↔ `user_files_after.txt`: 23 pliki **bez zmian**; także wobec wzorca WP-00
(`user_files_after_vs_wp00.txt`); `save_backup.ps1 -Check`: „saves unchanged”. `hd\` (`hd_before.txt` = `hd_after.txt`:
liczba, rozmiar, najnowszy plik i data każdego folderu). W katalogu głównym zmieniły się tylko daty folderów `src`,
`tools`, `docs`, `.git`. `tools\deploy.ps1` i `src\build` nieużywane (MinHook z `src\build\_deps` tylko czytany).

## 5. Co nie wyszło, ograniczenia, odstępstwa

1. **Wyniki powtórki zależą od świata**: linie R rozjeżdżają się w `p2` / `p3` od piątego pociągnięcia — przed WP-10b
   losowania kodu dźwięku i reszta §4.1 zmieniają przebieg walki. Na początku sesji `coop_test` ustawia `holdrand =
   0x5EED1234` (warunek testu jak w sondzie; ziarno sesji WP-10b to przejmie).
2. **F1 a walka**: Robin przegrywa łatwo — para strażników 106 / 107 pokonała go w próbie rozpoznawczej, samotny
   strażnik 93 przy dwóch pociągnięciach (pierwsze `n1`, porażka w takcie 2 477); N1 (`n1b`) bije go sześcioma
   pociągnięciami i dochodzi do 3 000 taktów.
3. **Blok `Tick`**: przypadek wygranej walki z przyciskiem trzymanym do końca nieustawiony (§4.3 pkt 2).
4. **„Trzymany” co klatkę**: przy wciśniętym przycisku gra wysyła 0x40 w każdym przebiegu; sklejane są tylko powtórzenia
   w obrębie ramki — jedno polecenie na takt (~25/s, ~1,35 KB/s na gracza przy trzymaniu). Pominąć je całkiem nie wolno
   bez sprawdzenia `0x004DDFB0` (przeciąganie) — WP-21 / WP-33.
5. **Ramka zamykana w etapie 400**, nie w `kCloseFrame` (100): próba taktu wstrzymana przez bramkę (`co stall`) niczego
   nie zamyka (odstępstwo od §3.4 tylko w kolejce lokalnej; lockstep WP-21a to zastąpi).
6. **`PostInitialize`** rozpoznawany po adresie powrotu `0x00510079` na stosie (polecenie SYMULACJA stamtąd idzie jak
   w grze); wczytanie — po klasie INTERNAL. Kontekst `Load` / `PostInit` daje WP-13.
7. `co stat` nie ma taktu sesji (dopisanie = WP-INT); `co session` podaje takt sesji, kamerę jako float, zoom i
   liczniki coop_cmd. Kamera jako float jest w `co stat` od WP-00.
8. Słuchacze silnika i RHGame tylko obserwowani (liczniki, skrót w liniach R); pomijania uchwytów wyglądu cudzego gracza
   nie ma (WP-31b).
9. Komentarz w `coop.h` przy `ClaimDialog` mówi „coop_modal (WP-40)”, a plan 2.2 dał punkt coop_cmd (tak zrobione) —
   do poprawki przez WP-INT.
10. Poza listą plików WP-10a: `src\CMakeLists.txt` (dwa pliki budowy ON) i `tools\coop_scn\n1_fight.scn` (§1).
11. Gałąź HD (punkty fasady zamiast własnych haków) i kanał `OnSwingRecognised` w HD — [N].

## 6. Dla WP-10b (i dalszych)

- **N1** = nagranie `n1b`: `coopmirror\A\tools\out\harness\coop_n1b_cmds.txt` (+ `coop_n1b_rec_exec.txt`; kopie w
  `tools\out\coop\wp10a\`). Powtórka: `coop_lab.ps1 -Run -Names B -Fixture F1 -Mode play -Session n1b -Tag x -RecFrom A
  -Ticks 3000 -Coop 1`, werdykt: `-Verdict -Coop 1 -Session n1b -Names A,B -Tags rec,x`. Kryterium A1.1 WP-10b: także
  **linie R równe** w trzech powtórkach (dziś rozjazd od linii 130 — tam jest pierwszy ślad niedeterminizmu).
- **Hasz**: `coop_test` nie pisze haszu taktu — `coop_hash` WP-10b powinien pisać `coop_<s>_<tag>_hash.txt` w formacie
  sondy, a `-Verdict -Coop 1` dołożyć `coop_compare.py` do porównania dzienników (dziś tylko dzienniki).
- **Kontekst taktu**: tłumacz świata stoi w parze od końca etapu 400 do części „po” etapu 990, więc etap 500
  (`kTickEnter`) i części „po” 600–900 już go widzą. Pętla okna w fazie ma kontekst `Live` (zapora RNG ma wtedy dać
  generator lokalny) — `Cmd::AddDialogObserver(fn(entering, faza))` do odkładania własnego stanu.
- **Ziarno**: `coop_test` pisze `holdrand` na takcie 0 sesji (`OnPhaseStart`) — do zastąpienia ziarnem sesji.
- **Kanoniczny `+0x84`**: pokryte drogi `Reset` (R2 46, ukryte 46, `SAVE_POINT`); każde nowe miejsce, które wykonuje
  zapis / `Reset` z obiektem w `E+0x68`, musi zachować `+0x84 / +0x8C`.
- **Liczniki** do diagnozy: `co session` (`captured`, `merged`, `routed`, `hidden`, `swings`, `s2w`, `inPhase`,
  `tickBlocks`, `anomalies`), `co tr` (pola trzech obiektów).
- **Decyzje do potwierdzenia**: blok `Tick` (pominięty / odtwarzany), kod 39 (jeden dla świata / lokalny) — §4.3.
- **Trasowanie** w WP-10a zakłada jednego gracza (posiadacz bohatera = zaznaczenie silnika); WP-31a podstawi widoki
  graczy (`HolderOf`), WP-32 tabelę blokad.
