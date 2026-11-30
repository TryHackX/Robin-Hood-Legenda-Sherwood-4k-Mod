# WP-11a — Pomiar przecieków (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: pułapki sprzętowe (DR0–DR3 + procedura wektorowa, tylko tryb testowy) na
polach LOKALNYCH w czasie fazy poleceń i `o_EngineTick`, warianty A1.2 przypisane WP-11a — (a), (b), (c), (d), (f),
(g), (j) — ze zrzutami różnic, przyczyna `s5 cam` z sondy „przed i po haku” WP-10b, pytanie „czy slot `+0x18` czyta
stan z rysowania”, usunięcie zapisu `holdrand` z `coop_test`. Kryterium pakietu: lista pól i miejsc czytających
(wejście WP-11b). Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp11a\`
i `tools\out\coop\lab\` (niżej same nazwy plików), pliki sesji w `coopmirror\<A|B>\tools\out\harness\`, kopie plików
pułapek w `tools\out\coop\wp11a\traps\`. Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik w skrócie** [Z]: wszystkie warianty A1.2 tego pakietu dały **zero rozjazdów** (po jednym przebiegu; A1.2 wymaga
trzech — to kryterium WP-11b). W `o_EngineTick` kod gry czyta z pól lokalnych tylko to, co WP-10b już neutralizuje
(prostokąt dróg z kamery / viewportu / zoomu, flagi zoomu); żywego tłumacza nie czyta nic. Przecieki do domknięcia są w
**fazie poleceń** (lista rysowania z ostatniej klatki, pola F) i w **polach ulotnych** elementów (flagi ruchu
`+0x70 / +0x71`). Slot `+0x18` (test trafienia) czyta punkt zaczepienia i animację sprite'a — rysowanie gry ich nie
pisze; między taktami pisze je tylko `MotionSmooth` moda i przywraca po klatce (§5).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_trap.h`, `coop_trap.cpp` (nowe) | pułapki: rejestry DR0–DR3 wątku gry, procedura wektorowa (pierwsza w kolejce), autotest przy instalacji, grupy pól na zmianę co N taktów, okna C / E / A (+ L przy `always`), tablica miejsc, plik `coop_<s>_<tag>_trap.txt` na końcu sesji; polecenia `co trap help\|set\|off\|list\|stat\|dump\|clear`, `co sound off\|on\|state`; w trybie testowym zmienne `SHERWOODFIX_COOP_TRAP`, `_TRAPEVERY`, `_SOUND=off`, `_ATSTART` (polecenia `co` w takcie 0 sesji). Bez haków w grze |
| `src\coop\coop_test.cpp` | usunięty zapis `holdrand = 0x5EED1234` w `StartSession` (dawna linia 275) razem z `Holdrand()`, `kSeed`, `kCrtTlsSlot`; ziarno sesji daje wyłącznie `coop_hash` (etap 410, `Det::SessionSeed()`); linia nagłówka plików `seed=` pokazuje `Det::SessionSeed()` (`#include "coop_det.h"`) |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_trap.h"` i linia `Trap::Install();` **po** `Hash::Install()`, **przed** `Cmd::Install()` (moduł widzi `co rec / play / stop` przed `coop_test`, jak `coop_hash`) |
| `src\CMakeLists.txt` | `coop/coop_trap.cpp` na liście źródeł budowy ON |
| `docs\coop\WP-11a.md` | ta notatka |

Pomocnicze (nieśledzone, `tools\out\coop\wp11a\`): `series.ps1` (przebiegi wariantów przez `coop_lab.ps1 -Run -Coop 1`:
zmienne instancji, INI lustra na czas kroku przez `-Deploy -Ini` i z powrotem, `cpuburn.ps1` WP-10b, priorytet Idle
przez zadanie w tle; przed każdym startem sprawdza, że nie działa żaden `Game.exe` spoza `coopmirror\`), `divcmp.py`
(pierwszy rozjazd dwóch przebiegów: każdy klucz haszu, losowania, linie X / R, zrzuty z polami człowieka po
przesunięciach `kHumanFields`, wycinek zrzutów do pliku), `trapsites.py` (pliki pułapek → instrukcja kończąca się na
EIP pułapki z `tools\out\Game.exe.asm`, odczyt / zapis, funkcja, okna, konteksty, przebiegi), `a01.ps1` (A0.1, kopia
skryptu WP-10b z własnymi znacznikami), scenariusze `cam_corner_f1.scn`, `cam_corner_f2.scn`, `wander.scn`, INI
`coop_hd_plain.ini` (`coop_hd.ini` bez klatek między taktami), `coop_hd_vsync.ini` (`coop_hd.ini` z `VSync=1`).

Budowy (linia z §8.1): ON `tools\out\coop\build` — `910AC1B055E1033B…` (988 672 B; seria główna) i końcowa
`EAA7863BA9E3E8C3…` (989 696 B; doszły: baza `S`, tryb `always`, `SHERWOODFIX_COOP_ATSTART`; przebiegi `spr`, `n1g*`,
`fdraw`, A0.1); OFF `tools\out\coop\build_off` — `13A92640E48D352A…` (886 784 B), **ta sama co OFF WP-10b** (żadne
źródło budowy OFF się nie zmieniło, MSBuild nie linkował). Obie bez ostrzeżeń (`build_on_1.log`, `build_on_2.log`,
`build_off_1.log`).

## 2. Jak działają pułapki

- **Rejestry** [Z]: R/W = 11 (każdy odczyt i zapis), długość 1 / 2 / 4, adres wyrównany w dół do długości. Ustawiane z
  samego wątku gry: metoda A `SetThreadContext(GetCurrentThread(), CONTEXT_DEBUG_REGISTERS)`, zapasowa metoda B
  (wyjątek programowy, procedura wpisuje rejestry do kontekstu). Autotest w `Install` (pułapka na zmiennej modułu):
  **metoda A działa** (`dr7=000F0001 hits=1`) w każdym przebiegu — WoW64 przenosi rejestry bez zastrzeżeń.
- **Okna** (etapy potoku): 390 „przed” — rejestry ustawione, okno **C** (faza poleceń `coop_cmd` w kontekście Command
  i reszta etapów „przed”); 599 „przed” — okno **E** (`o_EngineTick`, kontekst Tick); 1 „po” — okno **A** (części
  „po”); 999 „po” — rejestry zerowane. Pętla okna otwartego w fazie (obserwator `Cmd::AddDialogObserver`) zawiesza
  pułapki na swój czas. Przy `always` rejestry zostają do następnego etapu 390 — okno **L** (rysowanie, menu,
  aktualizacja dźwięku) pokazuje, kto pisze pole MIĘDZY taktami.
- **Procedura wektorowa** (zarejestrowana pierwsza; nic nie loguje, nic nie alokuje, nie czyta pilnowanych pól): przy
  `EXCEPTION_SINGLE_STEP` z bitem B0–B3 w DR6 liczy miejsce (EIP po dostępie, pole): liczba, okna, konteksty,
  pierwszy / ostatni takt sesji, przy pierwszym trafieniu do sześciu adresów powrotu `Game.exe` ze stosu (heurystyka:
  wartość poprzedzona rozkazem `call`; bywa nieaktualna — np. `00513E6B` przy zapisach `MotionSmooth` w
  `sites_spr.txt` to stary adres powrotu); DR6
  zerowany przez kontekst. Miejsc kodu moda (`coop_cmd` wstawia blok widoku, `coop_test` kamerę nagrania, `coop_det`
  flagi zoomu, `coop_hash` czyta elementy) nie wypisuje `trapsites.py` — tylko liczy.
- **Grupy**: cztery pola naraz, więc domyślnie dziewięć grup (`co trap list`, `default`) na zmianę **co takt**:
  (1) `camx camy zoom vpw`, (2) `vph zoomt camtx zflags`, (3) `follow tracked refresh e6c`, (4) `l1c l14 l20 la0`
  (żywy tłumacz), (5) `l24 l84 l18 zone`, (6) `cone cam2x zoomp dlb`, (7) `h90 ha0 ha4 h70` (bohater 1), (8) `h480 h488
  trkoff zonep`, (9) `frame drag camrx dle`. Każde pole pilnowane w ~1/9 taktów każdego przebiegu — razem ~3 050
  taktów na pole (grupy 1 i 4 także w całym przebiegu `ref`: 4 568).
- **Koszt** [Z]: tempo 24,5–25,1 taktu/s jak bez pułapek (~4 trafienia kodu gry i ~8 kodu moda na takt; przy
  `always` na polach sprite'a 625 386 trafień w 3 000 taktów — dalej 24,9/s); `dropped=0`, `anomalies=0`, `single steps
  not ours=0`, `armFails=0` we wszystkich przebiegach. Pułapki nie zmieniają przebiegu: powtórki z nimi równe nagraniu
  (§4).
- **`co sound off`** [K + Z]: wyłącznik dźwięku samej gry — `0x005A79F0(snd, 0)` (`thiscall`, `ret 4`; to samo wołają
  destruktor `RHGame` i opcje `0x005A92E9`) na menedżerze `[0x006C1070]`: `[snd+0x20B]` (dźwięk wł.) 1 → 0, źródła
  zwolnione; `on` = `0x005A7900(snd, 0, [snd+0x213])` (start z `Run` `0x0050FC95`). Prologi sprawdzane przed
  wywołaniem. Bez `FSOUND_OUTPUT_NOSOUND` (zawiesza strumień głosu — `test_harness.cpp`).

## 3. Etapy, punkty, polecenia (bez haków w grze)

Etapy: 390 „przed” (`trap: debug registers set (window C), a test session starts`), 599 „przed”, 1 „po”, 999 „po”;
przebieg pętli 600 (pliki, koniec sesji); obserwator okna `coop_cmd`. Priorytety 390 / 599 / 1 / 999 są spoza
`coop_tick.h` (jak 410 `coop_hash` i 990 / 995 WP-10a / 10b). Polecenia `co trap …`, `co sound …`; moduł widzi `co rec`,
`co play`, `co stop` (nie odpowiada na nie). Log [Z]: `Coop: trap - installed (test mode): self-test method A
(SetThreadContext): set=1 dr7=000F0001 hits=1 … works`, `Coop: trap - session 'n1v' tag … from level tick 0: <grupy>`,
`Coop: trap - co stop: N sites, M hits … -> <plik>`.

## 4. Pomiary A1.2

Każdy start poprzedzony `Get-Process Game` (`series.ps1`, `a01.ps1`) — gra gracza nie działała ani razu; tylko lustra A /
B z własnym katalogiem roboczym; instancje kończone po PID (`coop_lab.ps1`); po pracy żaden `Game.exe` nie działa.
Cisza: „no audio session” w każdym przebiegu (`audio:` w plikach `run_*`). Nagranie N1 = `n1v` z WP-10b (A, 3 035
taktów, 150 poleceń, walka i gesty); odniesienie zrzutów co takt: powtórka `ref` (B, 1280×720, `cam=rec`) — **równa
nagraniu** (3 030 taktów, każdy klucz haszu, 3 935 losowań, X / R 150 = 150; `div_*`: `divcmp.py`). Seria:
`series_main.txt` (budowa `910AC1B0…`); porównania `divcmp.py B/ref ↔ B/<wariant>`, pliki `div_n1v_ref_<w>.txt`.

| Wariant | Przebieg | Warunki | Wynik |
|---|---|---|---|
| (a) kamera gdzie indziej | `n1v/a` (B) | `-Camera local`, `co cam 0 0` od taktu 104 (lewy górny róg; Robin przy 2747,471) | **PASS** — 3 030 taktów, hasz (każdy klucz), 3 935 losowań, X / R 150 |
| (b) kamera i kursor losowo | `n1v/b` (B) | `co wander on 4242` od taktu 104 do 2997 (kamera ±24 px i ruch wskaźnika co 3 przebiegi; wejście żywe nie idzie do ramek) | **PASS** — jw. |
| (c) 2560×1440 HD | `n1v/c` (B) | `coop_hd_plain.ini`, `-HdRoot` (HD `dat2`, zoom 2,0, `ScreenToWorld` przez punkt fasady `view_zoom`), bez klatek między taktami | **PASS** — jw. |
| (d) klatki pośrednie, VSync wył. | `n1v/d1` (B) | `coop_hd.ini`: `SmoothMotion=1`, `FramesPerTick=0`, `HDInBetween=1` (`hdBetween=106`), `MaxFPS=60` | **PASS** — jw. |
| (d) klatki pośrednie, VSync wł. | `n1v/d2` (B) | `coop_hd_vsync.ini` (`VSync=1`, ekran 144 Hz: `Present=144Hz`, ~5,7 klatki na takt) | **PASS** — jw. |
| (f) dźwięk wyłączony | `n1v/f` (B) | `SHERWOODFIX_COOP_SOUND=off`: w takcie 0 `[snd+0x20B]` 1 → 0 | **PASS** — 3 029 taktów, 3 930 losowań; różni się tylko lokalny klucz `sound` |
| (g) procesor zajęty, niski priorytet | `n1v/g` (B) | A gra misję obok (3 423 takty), `cpuburn.ps1` 16 wątków, B w klasie Idle (od 03:07:00) | **PASS** — 3 030 taktów; tempo 24,7/s |
| (j) N3 na F2 | nagranie `n3c` (A, `f2_spread.scn`, 2 039 taktów, 24 polecenia, 8 702 losowania); `n3c/ref` (B, 1280, `cam=rec`); `n3c/j` (B) | `j`: 2560×1440 HD (`coop_hd_plain.ini`), `-Camera local`, `co cam 2304 0` (prawy górny róg; bohaterowie przy 980,3310) | `ref` **PASS** (wszystko równe); `j` **PASS dla świata** — hasz w 2 039 taktach, 8 702 losowania, X 24 = 24; linie R różnią się tylko polem `cam=kept` ↔ `cam=back` w dwóch poleceniach (klawisz bohatera 4 dwa razy) — to lokalna kamera nadawcy (WP-10a: środkowanie zostaje, gdy żywa kamera stała tam, gdzie przy nadaniu), nie stan symulacji (`div_n3c_rec_j.txt`) |

**Przyczyna `s5 cam` sondy „przed i po haku” WP-10b** [Z]: (a) z hakiem szumu — równe. Nagranie `n1g` (A, `n1_fight`,
`SHERWOODFIX_COOP_ATSTART="noise game"` — oryginalny szum otoczenia od taktu 0) i powtórki z tym samym: `n1g/p` (B,
`cam=rec`) **równe** nagraniu (3 030 taktów, 3 976 losowań, X / R 148), `n1g/a` (B, kamera w lewym górnym rogu)
**równe** (3 034 takty, 3 982 losowania, X / R 148; klucz `noise` też równy) — `div_n1g_rec_p.txt`, `div_n1g_rec_a.txt`.
W N1 szum ze źródeł dźwięku nie zmienia więc niczego (żadne zarejestrowane źródło nie trafia do strażników F1) i nie
jest przyczyną `s5 cam`. Z kandydatów WP-30a §10 zostały: zapora RNG WP-10b (losowanie wariantu dźwięku w rysowaniu
zależy od odległości od środka widoku — `0x005B2FF0`, RE_NOTES; przed zaporą zużywało wspólny generator) i rzeczy
zamknięte w WP-10a (tłumacz świata w takcie — `[tr+0x1F]`; blok widoku polecenia — `WorldToScreen` w geście). Dziś
`s5 cam` się nie odtwarza; który z tych trzech był przyczyną w 2026-11-19 — [N] (zapory RNG nie da się wyłączyć bez
nowego przełącznika).

## 5. Lista pól i miejsc czytających (wejście WP-11b)

`sites_main.txt` (11 plików pułapek serii głównej: N1 `ref a b c d1 d2 f g`, N3 `rec ref j`), `sites_spr.txt` i
`sites_fdraw.txt` (przebiegi `always`). Adres = instrukcja kończąca się na EIP pułapki; funkcja = najbliższy cel
bezpośredniego `call` (znak `?` = heurystyka wyrównania `rh.py`).

### 5.1 Okno E — `o_EngineTick` (kontekst Tick), kod gry

| Pole | Miejsce | Instrukcja | Funkcja / skąd | Trafień | Stan |
|---|---|---|---|---|---|
| kamera `E+0x4738 / +0x473C` | `0x005FC394`, `0x005FC398` | `mov edx,[eax]` / `mov eax,[eax+4]` (kopia Vec2) | `0x005FC390` z `Tick` `0x004C748E` | 4 568 / takt pilnowania 1× | prostokąt dróg (WP-30a §2) — **zneutralizowane** WP-10b (`0x005532A0` dostaje własny prostokąt `+0x10 = 0`) |
| kamera, viewport `E+0x4728 / +0x472C` | `0x005FC1AD`, `0x005FC1B6` | `fadd [esi]`, `fadd [esi+4]` | `0x005FC190` z `Tick` `0x004C74FD` (kamera) i `0x004C74B4` (viewport) | jw. | jw. |
| zoom `E+0x475C` | `0x004C74C9` | `fdiv [esi+0x475C]` | `RHEngine::Tick` | jw. | jw. |
| flagi zoomu `E+0x4790 / +0x4791` | `0x004C724E`, `0x004C7263` | `mov al,[esi+0x4790]`, `cmp [esi+0x4791],1` | `RHEngine::Tick` (zamrożenie) | 2× na takt | **zneutralizowane** WP-10b (0 na czas taktu) |
| `E+0x471A` (zapis) | `0x004DD05B` | `mov byte [ebx+0x471A],0` | `0x004DCFD0` ← słuchacz silnika ← tłumacz (zdarzenie z logiki w takcie; ten sam zapis w fazie poleceń) | 10 (takt 2432 N1, 119 N3) | zapis symulacji w polu widoku — nie przeciek do symulacji; WP-31a (F) |
| bohater `+0x70 / +0x71` (flagi ruchu) | `0x00464242`, `0x00464288` | `mov al,[esi+0x71]`, `cmp [esi+0x70],bl` | `0x00464230` ← `0x00471B56` ← `0x0049370D` ← `Tick 0x004C75FD` | 2× na takt | **przeciek potencjalny**: zeruje je rysowanie (`0x004917E9`, `0x004917EF` w `0x004913F0`, okno L, §5.3); w N1 nikt ich nie ustawił — gałąź z flagą 1 niesprawdzona [N] → WP-11b pola ulotne |

Żadnego odczytu kodu gry w oknach E / A: **żywy tłumacz** (`L+0x14..0x27`, `+0x84`, `+0xA0..0xA3` — 4 566 taktów),
`E+0xD8`, `+0x4719`, `+0xD4`, `+0x4740`, `+0x4748`, `+0x4750`, `+0x4760`, `+0x4764`, `+0x476C`, `+0x48C0`, `E+0x6C`,
`E+0x70..0x77`, `E+0x88..0x8B`, `E+0xC4..0xCB`, lista rysowania `E+0x48FC / +0x4900`, bohater `+0x90..0x93`,
`+0x480..0x48F`. Okno A — żadnego trafienia kodu gry (tylko moduły co-op). Nieużyte w tych scenariuszach drogi [K]
(rozkazy kamery 6 / 7 / 13 / 14 i `0x004D90B0`, natywne #18–#21, #148, znaczniki typu 8 `0x005C7AC0`, środkowanie przy
końcu misji) — pułapki ich nie widziały, bo nie zaszły (F1 / F2 bez skryptowanej kamery) → WP-11c i A1.6 na N2.

### 5.2 Okno C — faza poleceń (kontekst Command), kod gry

| Pole | Miejsca | Stan |
|---|---|---|
| kamera, zoom, viewport | `ScreenToWorld 0x004DEE76 / 0x004DEE89 / 0x004DEE97` (286), `WorldToScreen 0x004DEF14 / 0x004DEF20 / 0x004DEF40` (10), `0x005FC394` (10) | blok widoku polecenia (`coop_cmd`) — zneutralizowane |
| `E+0x6C` (wskaźnik nad światem) | `0x004DCA4E`, `0x004DC977` (`[esi+0xC]`, `esi = E+0x60` — słuchacz silnika) | `coop_cmd` wpisuje 1 na czas polecenia — zneutralizowane |
| **lista rysowania** `E+0x48FC / +0x4900` | `0x004CCCCE` (798), `0x004CCB28`, `0x004CCB3B` w kliku `0x004CCAD0` | **przeciek** — lista z ostatniego rysowania (§4.1 poz. 11) → WP-11b `0x004D1D00` na początku fazy poleceń |
| ramka `E+0x72 / +0x73` | R `0x004DE065`, `0x004DE37F`; W `0x004DE07F`, `0x004DE55E`, `0x004DE561`, `0x004DD381`, `0x004DD385` (`0x004DDFB0`, `0x004DE290`, `0x004DCFD0`) | F — czytane przed zapisem w poleceniu; kto pisze między taktami: §5.3 → WP-31a |
| przeciąganie `E+0x88..0x8A` | R `0x004DDFCB`, `0x004DE2DD`; W `0x004DE2E3`, `0x004DE34C` | F (blok `Tick` `0x004C7633` pominięty, WP-10a) → WP-31a |
| strefa `E+0xC4..0xCB` | W `0x004DEC24`, `0x004DECCB`, `0x004DEC2B`, `0x004DECC4`, `0x004E92EF`; R `0x004DECD2`, `0x004DED27`, `0x004E94AE`, `0x004E97B0` (`0x004DEBF0`, `0x004E8FC0`, `0x004E9760`) | F — w widzianych drogach pisane przed odczytem w tym samym poleceniu → WP-31a |
| `E+0x471A` | W `0x004DD05B` | jw. §5.1 |
| punkt zaczepienia sprite'a `[el+0x50]+0x1C / +0x20` | R `0x005FC1AD / 0x005FC1B6` z testu trafienia `0x005B9E30` (slot `+0x18` `0x00470D00`) — 4 w C, 80 417 w L (najechanie w rysowaniu) | stan taktu — rysowanie gry go nie pisze; `MotionSmooth` moda pisze i przywraca w obrębie klatki (§5.3) |

### 5.3 Kto pisze między taktami (okno L, tryb `always`) [Z]

`spr` (B, `coop_hd.ini` = SmoothMotion i klatki pośrednie, 3 000 taktów, grupy `s10,s1c,s20,s184;h70,h90,ha0,ha4`,
równy nagraniu) — `sites_spr.txt`:
- **Czy slot `+0x18` czyta stan z rysowania? Rysowania gry — nie** [Z + K]. Test trafienia bohatera `0x00470D00`
  (vtable z uchwytem `0x0048ED90` pod `+0x9C`, wpis `+0x18` w `0x0067783C`) czyta `[tr+0x20]` (tłumacz fazy),
  `[el+0x12]`, `[el+0x500]` i woła `0x005B9E30(S = [el+0x50], …)`: punkt zaczepienia `S+0x1C / +0x20` (`lea edi,
  [esi+0x1C]`, `0x005FC190`) i animację `S+0x184 / +0x186` (`0x005BDD50 / 70 / 90`). Animację piszą tylko takty (okno
  E: `0x005B8198`, `0x005B7875`, `0x005B738C`, `0x005B89C4`, `0x005B789B`). `S+0x1C / +0x20` liczy
  `RHPositionInterface::Update 0x0055F290(P = S+4)` — podłoga z `(x, y − z)` pozycji `P+0x0C..0x14` minus przesunięcie
  `P+0x80`, bez kamery [K] — w takcie (`0x0055F3EF / 0x0055F3FC`, kopia `0x005FC396 / 0x005FC39B`); **jedyny pisarz
  między taktami (342× w oknie L, tylko gdy Robin szedł: takty 168–748) to `MotionSmooth` moda** (`motion_smooth.cpp`:
  `OverrideOne` wpisuje pozycję pośrednią i woła `0x0055F290`, `RestoreOne` przywraca `P+0x0C..0x27`, bbox `P+0xC0`,
  prostokąt `S+0x1A0` i flagi — miejsca moda z `winmm.map`, baza instancji `6F630000`). W fazie poleceń test trafienia
  widzi więc stan taktu, o ile przywrócenie przyszło przed następnym taktem (zawsze w tej samej klatce). Zostaje lista
  rysowania: buduje ją `0x004D1D00` w rysowaniu obiektów, gdy `MotionSmooth` trzyma pozycje pośrednie — kolejność
  głębi (który z nachodzących elementów wygrywa klik) może pochodzić z pozycji pośrednich → WP-11b (§9).
- Bohater `+0x70 / +0x71`: piszą tylko rysowanie (`0x004917E9 / 0x004917EF`, zera, 282×), czyta takt (§5.1);
  `+0x92`: tylko rysowanie (`0x00491547` W, `0x004915D9`, `0x00491439`, `0x00491D65` R) — [K] WP-30a potwierdzone;
  `+0xA0 / +0xA4`: zapis z logiki raz (`0x00485940`, okno E), czyta tylko rysowanie (`0x00491491 / 0x00491499`).
- `fdraw` (B, `co wander on 4242`, grupy `frame,drag,zone,zonep;follow,e6c,cone,tracked always`, 3 000 taktów, równy
  nagraniu: 3 946 losowań, X / R 150) — `sites_fdraw.txt`. Rysowanie między taktami pisze w każdej klatce:
  `E+0x4718 = 1` (`0x004CC11E`, kursor `0x004CC100`; zero `0x004CC52A`, `0x004CC41F`), `E+0x471A = 0` (`0x004CC922`,
  `0x004CC66D`, `0x004CC653`, `0x004CC613`), `E+0x6C = 1` (`0x004DEBE0`), `E+0x6D..0x6F = 0` (`0x004C9419..27`), `E+0x70
  = 0` (`0x004C941F`). Tylko czyta: ramkę `E+0x72 / +0x73` (`0x004C93F5`, `0x004E3C43`, `Run 0x0050FAB0`), strefę
  `E+0xC8` (`0x004D0DF8`, `0x004CC574`, `0x004CC6A0`), `E+0xD4` (`0x004D0CD4`), `E+0xD8` (krok kamery `0x004CE013`,
  `0x004CE05E`). Nie dotyka: `E+0x88..0x8B`, `E+0xC4..0xC7`, `E+0x4719`. Ramkę `E+0x72 / +0x73` piszą tylko polecenia
  i takt (`0x004DD381 / 0x004DD385` przez słuchacza silnika). Z pól pisanych przez rysowanie polecenia czytają tylko
  `E+0x6C` (nadpisuje je `coop_cmd`). Wniosek [Z, ten scenariusz]: drogi F z rysowania do polecenia przy błądzącym
  wskaźniku nie ma; najechanie z `[tr+0x15]` / `[tr+0x19]` / `[tr+0x1A]` (`E+0xD4`, `0x004D90B0`) i ramka zaznaczania
  przeciągnięciem nie zaszły [N].

## 6. A0.1 [Z] (`a01_final.txt`)

| Punkt | Wynik | Dowód |
|---|---|---|
| OFF | 886 784 B, `13A92640…` = OFF WP-10b bajt w bajt; w mapie 0 symboli `@Coop@@` | `tools\out\coop\build_off\Release\winmm.map` |
| OFF: `-Smoke` F1 | **PASS** (A 527, B 552 takty, 25,0/s); w logach 0 linii `Coop:` | `smoke_20261130_033253.txt`, `_A.log`, `_B.log` |
| OFF: powtórka `m1` ↔ `A/busy` `-Strict` | **PASS** — 1 631 taktów, 2 121 losowań, 2 228 rozkazów, zrzuty w każdym takcie równe | `verdict_20261130_033526_m1_Abusy-Ba01off11a.txt` |
| ON `Enabled=0` (`EAA7863B…`) | w logu jedna linia `Coop: this build has the co-op code … co-op OFF … no co-op hook`, 0 `Coop: hook`, 0 `Coop: trap` | `smoke_20261130_033527_A.log`, `_B.log` |
| ON: `-Smoke` | **PASS** (A 526, B 552) | `smoke_20261130_033527.txt` |
| ON: powtórka `m1` `-Strict` | **PASS** — 1 629 taktów, 2 118 losowań, 2 224 rozkazy, zrzuty równe | `verdict_20261130_033759_m1_Abusy-Ba01on11a.txt` |

Lustra A i B mają po pracy budowę końcową `EAA7863B…` z `coop_A.ini` / `coop_B.ini` (co-op wyłączony — włączany `-Coop 1`).

## 7. Pliki gracza i `hd\`

`user_files_before.txt` ↔ `user_files_after.txt`: 23 pliki **bez zmian**, także wobec wzorca WP-10b
(`user_files_after_vs_wp10b.txt`); `save_backup.ps1 -Check`: „saves unchanged”. `hd\`: `hd_before.txt` = `hd_after.txt`
(tylko odczyt przez `SHERWOODFIX_HDROOT` w `c`, `d1`, `d2`, `j`, `spr`). `tools\deploy.ps1`, `src\build` (poza MinHookiem
z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; do katalogu gry nic nie trafiło (zmienione tylko
pliki z §1 i `tools\out\…`, `coopmirror\…`). Zrzuty co takt wszystkich przebiegów skasowane (~1,4 GB; rozjazdów nie
było); zostały hasz, losowania, dzienniki, pliki pułapek.

## 8. Co nie wyszło, ograniczenia, odstępstwa

1. **Jeden przebieg na wariant**, nie trzy (A1.2) — limit zużycia tej nocy; to kryterium WP-11b. Wyniki były równe
   bit w bit (hasz, losowania, dziennik), więc rozjazd zależny od przypadku w tych scenariuszach jest mało
   prawdopodobny [N].
2. **Pokrycie pułapek**: każde pole ~1/9 taktów każdego przebiegu (~3 050 taktów łącznie). Miejsca czytające w każdym
   takcie są pełne; rzadkie drogi (rozkazy kamery, znaczniki typu 8, koniec misji, okna z danych poziomu) w F1 / F2 nie
   zaszły — A1.6 trzeba powtórzyć na N2 (WP-13) i na nagraniu z przerywnikiem.
3. **Stos przy pierwszym trafieniu** to heurystyka (wartości `call` ze stosu) — bywa nieaktualny adres powrotu
   (`00513E6B` w `sites_spr.txt`), a zapis przez funkcję gry wołaną z kodu moda (`MotionSmooth` → `0x0055F290`) wygląda
   jak miejsce `Game.exe`; funkcję miejsca daje listing, wołającego — mapa `winmm.map` i źródła.
4. Priorytety etapów 390, 599, 1, 999 spoza `coop_tick.h` (jak 410 / 990 / 995 wcześniejszych pakietów); kolejność
   instalacji `Trap::Install()` przed `Cmd::Install()` — inna niż komentarz `coop.cpp` („… trap (WP-11a) …” po cam),
   bo moduł musi widzieć `co rec / play / stop` przed `coop_test` (jak `coop_hash`). Do poprawki komentarza w WP-INT.
5. `co sound off` emuluje grę z wyłączonym dźwiękiem wyłącznikiem samej gry w takcie 0 sesji (poziom zbudowany z
   dźwiękiem); ścieżki „brak urządzenia od startu” (`[snd+0x20A] = 0`) nie sprawdzałem [N].
6. Odstępstwo od listy plików: żadne — `coop_trap.*`, `coop_test.cpp`, `coop.cpp` (WP-INT), `src\CMakeLists.txt`,
   ta notatka.

## 9. Dla WP-11b (i dalszych)

- **Do zrobienia w WP-11b** (z pomiaru): (1) lista rysowania `0x004D1D00(E)` na początku fazy poleceń (klik
  `0x004CCAD0` czyta `E+0x48FC / +0x4900`) — po przywróceniu prawdziwych pozycji, czyli poza oknem `OverrideOne` /
  `RestoreOne` `MotionSmooth`; (2) **punkty zaczepienia sprite'ów** `[el+0x50]+0x1C / +0x20` (test trafienia slotu
  `+0x18`, `0x005B9E30`): dziś stan taktu; warunek do utrzymania — `MotionSmooth` przywraca je przed każdą fazą
  poleceń (także gdy klatka przerwie się oknem; [N]); (3) **flagi ruchu
  `+0x70 / +0x71`** — zeruje rysowanie, czyta takt (`0x00464230`): migawka po takcie i przywrócenie przed fazą poleceń
  (gałąź z flagą 1 do sprawdzenia na scenariuszu, który ją ustawia — [N]); (4) pola F czytane w poleceniu (ramka
  `E+0x72 / +0x73`, przeciąganie `E+0x88..0x8A`, strefa `E+0xC4..0xCB`) — WP-31a, wyniki `fdraw` (§5.3).
- **Już zneutralizowane** (nie ruszać): prostokąt dróg (`Tick 0x004C7479..0x004C74FD` czyta kamerę, viewport, zoom —
  hak `0x005532A0`), flagi zoomu (`0x004C724E`, `0x004C7263`), blok widoku polecenia (`ScreenToWorld`,
  `WorldToScreen`, `E+0x6C`), tłumacz świata w takcie (żywego nie czyta nic).
- **Narzędzia**: `SHERWOODFIX_COOP_TRAP="<grupy>[ always]"` (+ `_TRAPEVERY`) przy `coop_lab.ps1 -Run -Coop 1` →
  `coop_<s>_<tag>_trap.txt`; `trapsites.py OUT pliki…`; `divcmp.py DIR_A TAG_A DIR_B TAG_B SESJA --out plik`;
  `SHERWOODFIX_COOP_ATSTART="noise game;…"` (polecenia w takcie 0 sesji), `SHERWOODFIX_COOP_SOUND=off`. Kryterium A1.6
  po WP-11b: przebiegi z `default` na N1 / N2 / N3 — w oknie E tylko miejsca z „już zneutralizowane”.
- **Nagrania**: N1 `n1v` (A, WP-10b), N3 `n3c` (A: `coop_n3c_cmds.txt`, `coop_n3c_rec_exec.txt`, hasz, losowania; F2,
  2 039 taktów), N1 z oryginalnym szumem `n1g` (A). Zrzuty co takt skasowane (nic się nie rozjechało); zostają hasz,
  losowania, dzienniki i pliki pułapek.
