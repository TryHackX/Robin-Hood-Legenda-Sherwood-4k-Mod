# WP-11c — Kamera sesji (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: blok kamery sesji (§4.2), rozkazy kamery kończone w takcie, cele do kamery
lokalnej, kamera lokalna po wczytaniu, blok odkładany na czas pętli okna (`OnDialog`). Kryteria: A1.2 (h) — zoom w tę i
z powrotem, animacja natywna (1280×720) i „lupa” (2560 HD) — po trzy przebiegi bez rozjazdu; A1.6 na N1 i N3 (po trzy
przebiegi); test celowany „bez kamery sesji rozjazd, z nią nie”; A0.1. Oznaczenia jak w planie: [K] z kodu, [Z]
zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp11c\` (niżej same nazwy plików), pliki sesji w
`coopmirror\<A|B>\tools\out\harness\`. Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik w skrócie** [Z]:
- **Nagranie ze skryptową kamerą — N4** (`n4c`, F1, 635 taktów): skrypt poziomu `IsTaken` obiektu 144 (pergamin)
  wydaje w takcie 100 rozkaz zoomu (typ 8), w takcie 101 trzy okna tekstu (rozkaz 16 — okna w środku taktu), potem
  ruch kamery (typ 6), w takcie 180 skok kamery (typ 7). Wyzwalacz: `0x004BA4E0` (to, co woła akcja bohatera „weź”)
  w takcie 100 z `SHERWOODFIX_COOP_SCAM=take=144@100` — §7 pkt 1.
- **A1.2 (h): 10 / 10 PASS** — `hn1..hn3` (1280×720, kółko co ~50–100 taktów, natywna animacja zoomu), `hl1..hl3` i
  `hlz1..hlz3` (2560×1440 HD, „lupa”; w `hlz` stan „lupy” po każdym ruchu kółka, budowa końcowa), `phd` (HD bez zoomu):
  każdy klucz haszu lekkiego w 632 wspólnych taktach, 792 losowania, X / R równe nagraniu — `verify_a12h.txt`,
  `verify_final.txt`.
- **Test celowany**: kamera sesji WYŁĄCZONA (`co scam off` — gra jak przed WP-11c: rozkazy czekają na krok kamery z
  rysowania) i dwa widoki lokalne (a: kamera jak w zestawie, zoom 1,0; b: w trakcie przerywnika kamera w prawym rogu i
  zoom w górę) — **rozjazd w takcie 130** (hasz), losowania od 208; WŁĄCZONA, te same dwa widoki — **oba równe
  nagraniu** — `verify_targeted.txt`.
- **A1.6: PASS** na N1 (`t11..t13`) i N3 (`t31..t33`): w oknie E (`o_EngineTick`) kod gry czyta z pól widoku tylko to,
  co zneutralizowane (prostokąt dróg, flagi zoomu, pola ulotne `+0x70/+0x71`; zapis `E+0x471A` z logiki — F, WP-31a);
  odczyty kamery / viewportu / zoomu widzą teraz wartości sesji. Na N4 (`t41..t43`, po jednej grupie pól kamery w
  każdym takcie) wszystkie drogi kamery w takcie czytają i piszą blok sesji — `sites_n1.txt`, `sites_n3.txt`,
  `sites_n4.txt`; powtórki z pułapkami równe nagraniom (`verify_a16.txt`).
- **Kamera lokalna po wczytaniu** (szybki zapis i odczyt w miejscu): kopia sesji z pliku, kamera lokalna z powrotem tam,
  gdzie była; zoom lokalny nie — §7 pkt 3.
- **`0x004C7C90` (warunek zapisu)**: nie należy do kamery sesji — zostaje dla WP-13 z uzasadnieniem (§8).
- **A0.1 PASS** na obu budowach (`a01_final.txt`).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_cam.h`, `coop_cam.cpp` (nowe) | blok kamery sesji: etapy 350 `kSessionCam` „przed” (blok lokalny na bok, sesyjny do `E`), 505 „przed” (kamera / viewport / zoom sesji na takt), 600 `kCamAfter` „po” (rozkazy kończone w takcie, kamera sesji bierze cele, widok lokalny z powrotem z celami); obserwator pętli okna; przebieg pętli 620 (widok żywy, wczytania, plik sesji); polecenia `co scam …`, w trybie testowym `SHERWOODFIX_COOP_SCAM`; plik sesji `coop_<s>_<tag>_cam.txt`; API dla WP-13 (`BeforeLoad`, `AfterLoad`, `PhaseEnter`, `PhaseLeave`) i WP-12 (`Session`) |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_cam.h"` i linia `Cam::Install();` po `View::Install()`, przed `Cmd::Install()` (moduł widzi `co rec / play / stop` przed `coop_test`) |
| `src\CMakeLists.txt` | `coop/coop_cam.cpp` na liście źródeł budowy ON |
| `docs\coop\WP-11c.md` | ta notatka |

Pomocnicze (nieśledzone, `tools\out\coop\wp11c\`): `series.ps1` (kopia skryptu WP-11b z krokami WP-11c), `verify.py`
(kopia WP-11b; linia niesie liczniki `coop_cam` z linii `# end` pliku `_cam`), `a01.ps1` (A0.1, znaczniki `11c`),
scenariusze `n4c_rec.scn` (nagranie N4), `n4c_play.scn` / `n4c_play_hd.scn`, `n4c_zoom.scn` / `n4c_zoom_hd.scn`
(A1.2 h), `tc_a.scn` / `tc_b.scn` (test celowany), `load_cam.scn` (kamera po wczytaniu), `explore_*.scn`,
`n4_take_f2*.scn` (rozpoznanie, §7 pkt 1).

Budowy (linia z §8.1): ON `tools\out\coop\build` — **końcowa `2A73260FECDE2CAA…`** (1 026 048 B; doszło API dla WP-12 /
WP-13 — wydzielenie wejścia / wyjścia fazy do funkcji, bez zmiany zachowania etapów; próby `pf`, `tcf`, `hlf`, `ldf` i
A0.1) i **`77C4070FC1A0E703…`** (ta sama logika etapów: nagranie N4, wszystkie przebiegi A1.2 h, A1.6, test celowany).
OFF `tools\out\coop\build_off` — `8C8E50D504EC717A…` (886 784 B), **nieprzebudowana** (żadne źródło budowy OFF się nie
zmieniło): `.text`, `.data`, `.rsrc`, `.reloc`, `.fptable` identyczne z OFF WP-10b (`wp10b\pecmp.py`). Bez ostrzeżeń
kompilatora i linkera (`build_on_*.log`, `build_off_1.log`; jedynie ostrzeżenie CMake o MinHooku, jak dotąd).

## 2. Jak to działa

### 2.1 Blok kamery sesji
Wartości wspólne, zmieniane wyłącznie przez symulację: `E+0xD8` (śledzony element), `+0x4719` (śledzenie),
`+0x45AC` (czekający rozkaz), cele `+0x4748` (po przycięciu, −1 = brak), `+0x4750` (surowy), `+0x4758`, `+0x4764`
(cel zoomu), `+0x45B0`, `+0x45B4`, a obok to, co piszą w takcie funkcja śledzenia i rozkazy: `+0x476C`, `+0x477C`,
`+0x48D0`. Do tego pozycja kamery sesji i **kanoniczny viewport 1280×720 przy zoomie 1,0** — widok świata obu
konfiguracji laboratorium (2560×1440 przy 2,0 pokazuje to samo). Poza blokiem (lokalne, rysowania): animacja zoomu
(`+0x4768`, `+0x4790/1` — te zeruje na takt `coop_det`, `+0x48C0`), przewijanie (`+0x4774`, `+0x48B8`), kopia kamery
`+0x4740`. **Od R26 (`docs\coop\R26.md`) `+0x48D0` jest poza blokiem** — czyta go tylko rysowanie; w bloku zero z
wycentrowania we własnym poleceniu gracza szło do kopii sesji, a jego obraz zostawał stary pod nową kamerą.
- **350 „przed”** (kontekst `Live`, potem faza poleceń): blok lokalny z `E` na bok (jego `+0x45AC` zawsze 0), blok sesji
  do `E`. Kamera / viewport / zoom zostają żywe — każde polecenie wstawia własne (`coop_cmd`, §3.3), więc reguła
  „środkowanie z polecenia zostaje u nadawcy” działa jak w WP-10a.
- **505 „przed”** (kontekst `Tick`): żywa trójka na bok, trójka sesji do `E` na `o_EngineTick`.
- **600 „po”** (kontekst `Tick`): (1) czekający rozkaz jest **kończony w takcie, w którym go wydano** — pole zerowane
  najpierw, potem `rozkaz->vtbl[3](0, 1)` (jak krok kamery `0x004CE7B1..0x004CE7CD`, `0x004CEBF0..0x004CEC02`); rozkaz,
  który zakończenie od razu wyda, też jest kończony (do 8; licznik `chained` — 0 w pomiarach); (2) zmiany od wejścia
  w fazę → cele dla widoku lokalnego; (3) kamera sesji bierze cele od razu: ruch — pozycja = cel, cele −1,
  `+0x45B0 = 1,0` (jak koniec ruchu `0x004CEBC6`; do R26 też `+0x48D0 = 0`); cel zoomu znika (zoom sesji stały — zoom nie
  zatrzymuje świata, §12 dom. 6); (4) reguła kroku kamery „śledzony NPC / żołnierz (`[el+4] & 0xF == 4`) leży
  (`vtbl[0x48]()` albo `[el+0x1CE]`) → śledzenie wyłączone” (`0x004CE013..0x004CE057`) raz na takt — to, co robi klatka
  między dwoma taktami w grze; (5) widok lokalny z powrotem do `E` i dostaje **tylko cele**, przeliczone funkcjami gry
  na lokalny viewport i zoom (kontekst `Live`): ruch — punkt surowy → `0x005758D0` → cel lokalny (krok kamery z
  rysowania tam dojedzie, z prędkością rozkazu); skok — środek widoku sesji → `0x005758D0` → kamera lokalna; cel zoomu
  (krok kamery lokalnej zoomuje, jego zdarzenia kat. 0 kod 5 / 6 są lokalne); śledzenie — `0x004D90B0(el)` na widoku
  lokalnym (środkuje, gdy element poza widokiem) albo wyłączenie. Co krok kamery lokalnej skończy albo wyzeruje, dotyczy
  już tylko kopii lokalnej.
- `0x005758D0` hakuje `widescreen_patch.cpp` (`Hook_ClampCameraAndZoom`, na początku `E9`) — moduł woła ją przez hak,
  jak gra; sprawdzenie bajtów przy instalacji przyjmuje prolog z pliku albo `E9`.

### 2.2 Okno w środku fazy
Obserwator `coop_cmd` (`AddDialogObserver`; kolejność: `det` → `trap` → `view` → `cam`, przy wyjściu odwrotnie): przy
wejściu wartości sesji (blok, w takcie też trójka) na bok, widok lokalny do `E` razem z celami ustawionymi dotąd w
fazie — tło okna pokazuje to, co skrypt chciał pokazać, a krok kamery w klatkach okna jedzie po kopii lokalnej i nie
skończy rozkazu sesji; po oknie widok lokalny zapamiętany, wartości sesji z powrotem; cele przekazane przy oknie nie
idą drugi raz. W N4: 3 okna w takcie 101 (`dialog in / out` w `coop_n4c_*_cam.txt`). Okno w fazie poleceń: widok
lokalny z trójką z etapu 350 [N: nie wystąpiło].

### 2.3 Poziom, wczytanie
Pierwsza faza poziomu: kopia sesji z silnika (= z pliku). **Wczytanie** widziane od ostatniej fazy (licznik wczytań
`coop_det`, ten sam poziom i ten sam `RHGame`; sprawdzane przy etapie 350 i na końcu przebiegu pętli): kopia sesji
od nowa z silnika (plik niesie blok i kamerę zapisującego — `+0xD8`, `+0x4719`, `+0x45AC`, cele, kamera, zoom są w
`Serialize` [K, `0x004C4738..0x004C5EF4`]), czekający rozkaz z pliku przechodzi do kopii sesji, **kamera lokalna wraca
tam, gdzie gracz ją miał** (z ostatniego przebiegu pętli przed wczytaniem albo z `BeforeLoad()`). Nowy poziom (nowy
`RHGame`) — widok z pliku zostaje lokalnym.

### 2.4 Wyzwalacz testowy (tylko laboratorium)
`co scam take ID [T]` / `SHERWOODFIX_COOP_SCAM="take=ID@T"`: w takcie sesji T, w etapie 505 (kontekst `Tick`, tłumacz
świata w `E+0x68`, wspólny `rand()`, trójka sesji w `E`) `0x004BA4E0(obiekt, bohater 1)` — to samo, co woła akcja
„weź” bohatera (`0x00497A40`): stan `+0x164 = 3`, dźwięk, skrypt `IsTaken` obiektu (`0x004BA760` → `0x00404860`),
stan 2. Każdy przebieg z tym samym T dostaje to samo; skrypt i rozkazy są prawdziwe, pominięte jest tylko dojście
bohatera. Obiekty: klasa vtable `0x00678898` (`co scam objs` → `coop_scam_objs.txt`; stan 0 ukryty / 1 dostępny /
2 wzięty / 3 próbowany — test trafienia i rysowanie tylko przy 1 i 3 [K, `0x004BA491`, `0x004BA580`]).

## 3. Etapy, punkty, polecenia (bez haków w grze)

Etapy: 350 `kSessionCam` „przed”, 505 „przed”, 600 `kCamAfter` „po” (priorytety 350 i 600 ze stałych `coop_tick.h`,
505 spoza nich — jak 390 / 410 / 450 wcześniejszych pakietów). Obserwator okna (`coop_cmd`). Przebieg pętli 620.
Wywoływane funkcje gry (bajty sprawdzane w `Install`): `0x004D90B0` (`6A FF 68 A0 DF 65 00 64 A1 00 00 00 00`),
`0x005758D0` (`6A FF 68 1F B3 66 00 …` albo `E9`), `0x004BA4E0` (wyzwalacz, `56 8B F1 8B 4E 50 C7 86 64 01 00 00 03 00 00
00`), `rozkaz->vtbl[3]` (vtable `0x00679D5C`, slot `0x00585320`), `element->vtbl[0x48]`, `0x004DB7F0` przez
`Cmd::SetCamera`. Log [Z]: `Coop: scam - installed: …`, `0x005758D0 hooked by another module (jmp) …`, `the session copy
taken from the engine (…)`, `after a load (…): the local camera put back …`, na końcu sesji liczniki.
Polecenia: `co scam` (stan: kopia sesji, `E` teraz, stan animacji zoomu, liczniki), `co scam on|off`, `co scam objs`,
`co scam take ID [T]`, `co scamhelp` (`co cam` należy do `coop_test` — stąd nazwa `scam`).

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (`series.ps1`, `a01.ps1`: przed każdym przebiegiem żaden `Game.exe` spoza
`coopmirror\`) — gra gracza nie działała ani razu; tylko lustra A / B z własnym katalogiem roboczym; instancje kończone
po PID; dwie serie szły naraz (A: 1280×720, B: 2560×1440 HD z `-HdRoot`). Cisza: „no audio session” w każdym przebiegu
(linie `audio:` w plikach `run_*` w `tools\out\coop\lab\`). Tempo 24,5–25,2 taktu/s.

### 4.1 N4 — nagranie ze skryptową kamerą (`series_rec.txt`, `coop_n4c_rec_cam.txt` w A)
| Takt | Zdarzenie (plik `_cam`) |
|---|---|
| 100 | `TEST take: object id 144 … IsTaken 1`; rozkaz typu 8 (zoom 1,0) **zakończony w takcie**; widok lokalny: cel zoomu 1,00 |
| 101 | 3 × `dialog in / out (tick phase)` (okna tekstu z sekwencji); rozkaz typu 6 zakończony w takcie: kamera sesji 384,0 → 0,0 (cel po przycięciu), widok lokalny: punkt 276,352 → cel lokalny 0,0 (szybkość 0, współczynnik 2,0) |
| 180 | skok (typ 7): kamera sesji 1664,111; widok lokalny: środek 2304,471 → 1664,111 (1280×720) / 384,0 (HD po zoomie `hl1`) |

Linie kamery sesji (`session:`, `order`) są równe w A (1280×720) i B (HD) — kopia sesji nie zależy od widoku lokalnego.
Zakończenie zoomu w takcie 100 od razu wykonało następne elementy sekwencji (zdarzenia kat. 0 28 / 29 przez tłumacza
świata — pułapka `E+0x471A`, okno A, `0x004DCB3E` w `sites_n4.txt`); okna w takcie 101 otworzył wykonawca w takcie.

### 4.2 A1.2 (h) (`verify_a12h.txt`; budowa `77C4070F…`)
| Przebieg | Warunki | Wynik |
|---|---|---|
| `hn1..hn3` (A) | 1280×720, `SmoothZoom=0`, natywna animacja; kółko (takty z pliku `run_*_n4c_hn1.txt`): +1 w 101 (razem z oknami; cel zoomu skryptu 1,0 cofnął go), −1 w 303 (0,5), −1 w 318 (0,5 — minimum), +1 w 355 (1,0), +1 w 457 (2,0), −1 w 559 (1,0) | **PASS** ×3 — 632 wspólne takty, każdy klucz, 792 losowania, X / R 1 = 1 |
| `hl1..hl3` (B) | 2560×1440 HD (`coop_hd_plain.ini`, `-HdRoot`), `SmoothZoom=1` — „lupa”, ten sam rozkład kółka | **PASS** ×3 |
| `hlz1..hlz3` (B, budowa końcowa) | jak `hl`, po każdym ruchu kółka stan „lupy” (`lupa`): cel 1,739 → 1,512 → 1,315 → 1,512 → 1,739 → 1,512, silnik 1,0, `lupa=1` | **PASS** ×3 (`verify_final.txt`) |
| `phd` (B) | HD bez zoomu (okna tekstu w HD: przycisk w klatce 1280,886) | **PASS** |
| `p1` (A), `pf`, `tcf` (A), `hlf` (B) | bez zoomu / test celowany b / HD z zoomem — `pf`, `tcf`, `hlf` na budowie końcowej | **PASS** (`verify_trial.txt`, `verify_final.txt`) |

### 4.3 Test celowany (`verify_targeted.txt`)
| Przebieg | Kamera sesji | Widok lokalny (`-Camera local`) | Wynik |
|---|---|---|---|
| `tc0a` ↔ `tc0b` | **wył.** (`SHERWOODFIX_COOP_SCAM=off`) | a: kamera jak w zestawie (384,0), zoom 1,0; b: w takcie 101 — w trakcie przerywnika, gdy rozkazy czekają (scenariusz laboratorium rusza dopiero ok. taktu 100, więc `at 40` / `at 60` wypadły w 101) — `co cam 1664 111` i kółko +1 | **ROZJAZD w takcie 130** (`all`, `humans`, `light`, `ctr`; `holdrand`, `logic` od 208; losowanie nr 174 w takcie 208) — rozkazy zoomu i ruchu kończy rysowanie po różnej liczbie klatek, sekwencja rusza w różnych taktach; w obu przebiegach `TEST take` w takcie 100 |
| `tc1a`, `tc1b` ↔ nagranie | **wł.** | te same a i b | **PASS** oba (632 takty, 792 losowania, X / R równe); `tcf` (b na budowie końcowej) — **PASS** |

Dla porządku (`verify_trial.txt`): `tc0a` wobec nagrania (zrobionego z kamerą sesji) rozchodzi się już w takcie 100
(`light`) — przy wyłączonej kamerze sesji przerywnik biegnie w tempie gry jednoosobowej (rozkazy czekają na klatki), z nią
„przeskakuje” (§12 dom. 5): kamera sesji zmienia tempo przerywników względem gry bez co-op, za to tak samo u każdego.

### 4.4 A1.6 (`sites_n1.txt`, `sites_n3.txt`, `sites_n4.txt`; `verify_a16.txt`)
| Nagranie | Przebiegi | Pułapki | Okno E (`o_EngineTick`), kod gry |
|---|---|---|---|
| N1 `n1v` (A) | `t11..t13` | `default` (9 grup na zmianę co takt) | `0x005FC190 / 0x005FC390 / 0x004C74C9` (prostokąt dróg: kamera, viewport, zoom — teraz wartości sesji, a prostokąt i tak nieważny, WP-10b), `0x004C724E / 0x004C7263` (flagi zoomu — 0 na takt, WP-10b), `0x00464242 / 0x00464288` (`+0x71 / +0x70` — pola ulotne, WP-11b), `0x004DD05B` zapis `E+0x471A = 0` (logika, F — WP-31a). **Nic poza zneutralizowanym** |
| N3 `n3c` (B) | `t31..t33` | `default` | te same miejsca bez `E+0x471A` — **nic poza zneutralizowanym** |
| N4 `n4c` (A) | `t41..t43` | po jednej grupie w każdym takcie: `camx,camy,zoom,vpw` / `vph,zoomt,camtx,camrx` / `follow,tracked,e48d0,camspd` | wykonawca rozkazów (`0x004CA6D0..0x004CA7F8`: cele, prędkość, zoom, skok), `0x005758D0` (przycięcie), `0x004D90B0` (koniec śledzenia) — **wszystko na bloku i trójce sesji**; do tego tło pierwszej klatki okna (§7 pkt 4) |

Powtórki z pułapkami równe nagraniom (N1 3 029–3 035 taktów, 3 930–3 946 losowań, X / R 150; N3 2 030–2 032, 8 667–8 676;
N4 632, 792). W oknie A (`ctx=L`) miejsca `0x005758D0` to wywołania samego modułu dla widoku lokalnego.

### 4.5 Kamera lokalna po wczytaniu (`load_cam.scn`; pliki `run_20261130_055844_ldon_play.txt`, `…_055923_ldoff_play.txt`, `…_062028_ldf_play.txt` w `tools\out\coop\lab\`)
F1 (szybki zapis F1 → `SAVE_POINT` w takcie 129 przez tłumacza świata, kamera 384,0), potem `co cam 1664 111` i kółko
(kamera 2102,298, zoom 2,0), szybki odczyt F5 (w miejscu, ten sam `RHGame`):
- **kamera sesji wł.** (`ldon`, `ldf` na budowie końcowej): `the session copy taken from the engine (a load seen at the
  phase start): camera 384.0,0.0` i `the local camera put back 384.0,0.0 -> 2102.0,298.0` — po wczytaniu kamera lokalna
  1664,298 (ten sam punkt, przycięty przy zoomie 1,0 z pliku), kopia sesji 384,0; kółko po wczytaniu działa (2,0);
- **wył.** (`ldoff`): kamera po wczytaniu 384,0 (z pliku).

## 5. A0.1 (`a01_final.txt`)

| Punkt | Wynik | Dowód |
|---|---|---|
| OFF | 886 784 B, `8C8E50D5…` (nieprzebudowana, = OFF WP-11b; `.text` / `.data` = OFF WP-10b); w mapie 0 symboli `@Coop@@`, w pliku 0 napisów `Coop:` | `tools\out\coop\build_off\Release\winmm.map`, `wp10b\pecmp.py` |
| OFF: `-Smoke` F1 | **PASS** (A 529, B 553 takty, 25,0/s); w logach 0 linii `Coop:` | `smoke_20261130_062119.txt`, `_A.log`, `_B.log` |
| OFF: powtórka `m1` ↔ `A/busy` `-Strict` | **PASS** — 1 628 taktów, zrzuty w każdym takcie równe | `verdict_20261130_062351_m1_Abusy-Ba01off11c.txt` |
| ON `Enabled=0` (`2A73260F…`) | w logu jedna linia `Coop: this build has the co-op code … co-op OFF … no co-op hook`, 0 `Coop: hook`, 0 `Coop: scam` | `smoke_20261130_062352_A.log`, `_B.log` |
| ON: `-Smoke` | **PASS** (A 528, B 552) | `smoke_20261130_062352.txt` |
| ON: powtórka `m1` `-Strict` | **PASS** — 1 629 taktów, zrzuty równe | `verdict_20261130_062623_m1_Abusy-Ba01on11c.txt` |

Lustra A i B mają po pracy budowę końcową `2A73260F…` z `coop_A.ini` / `coop_B.ini` (co-op wyłączony — włączany
`-Coop 1`).

## 6. Pliki gracza i `hd\`

`user_files_before.txt` ↔ `user_files_after.txt`: 23 pliki (`DATA\Savegame`, `DATA\Configuration`, `Campaign.bck`,
`SherwoodFix.ini` / `.log`, `winmm.dll`) **bez zmian**, przed pracą także równe wzorcowi WP-11b
(`tools\out\coop\wp11b\user_files_after.txt`). `hd\`: `hd_before.txt` = `hd_after.txt` (tylko odczyt przez
`SHERWOODFIX_HDROOT`). `tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i
`htest.ps1` nieużywane; do katalogu gry nic nie trafiło. Zrzuty elementów przebiegów tego pakietu skasowane (rozjazdów do
badania nie było poza celowanym); zostały hasz, losowania, dzienniki, pliki `_cam`, `_view`, `_trap`.

## 7. Co nie wyszło, ograniczenia, odstępstwa

1. **Wyzwalacz N4 jest testowy** [Z]. Rozpoznanie: w F1 (Lincoln, H01) dostępnych pergaminów (stan 1) jest sześć, ale
   stoją przy strażnikach (para 106 / 107 obok obiektu 150); w F2 (Nottingham, noc) jedyny dostępny (260, punkt 1550,2305)
   — Robin, wysłany tam w nagraniu próbnym, został pojmany („Misja zakończona porażką”, `n4t` / `n4k`, zrzut wątków
   `threaddump_dialog.txt`: okno z `Run 0x0050FE6C`). Dlatego `0x004BA4E0` jest wołane przez moduł w takcie (to samo
   wywołanie, co w akcji „weź”); skrypt poziomu, sekwencja, rozkazy i okna są prawdziwe. Obiekty F1 sprawdzone po kolei
   (`explore_takeall.scn`): 142 — nic, 143 i 150 — same okna (dwie strony), 144 — zoom, trzy okna, ruch, skok (N4), 145 —
   okno i skok.
2. **Start misji (N2) nie był ćwiczony** — `PostInitialize` jako faza i wczytanie `Restart` to WP-13; API `PhaseEnter /
   PhaseLeave` jest gotowe, ale nieuruchomione [N].
3. **Zoom lokalny po wczytaniu nie wraca** [Z]. Pierwsza wersja prosiła o niego celem zoomu (`+0x4764`) zaraz po
   wczytaniu: silnik został przy zoomie 1,0 z indeksem kroku `+0x4898` = 2, cel wisiał, kółko gracza przestało działać;
   bez tego (`ldoff`, `ldon`) indeks 1 i kółko działa. Wraca tylko kamera; zoom (i stan „lupy”) po wczytaniu — WP-22.
4. **Pierwsza klatka tła okna otwartego w fazie idzie PRZED `OnDialog`** [Z + K]: okno tekstu przy budowie swojego
   menedżera okien (stos `0x0053A0F5` → `0x0053AAE2` w `0x0053AAA0` → `0x0053B6D2` w `0x0053B6B0` `RenderFrame(0,0)` →
   `RHEngine::Update` z krokiem kamery) rysuje tło, zanim wejdzie w pętlę `0x0053C390` — w kontekście `Tick`, z
   wartościami sesji w `E` (pułapki N4:
   `0x004CE951` czyta `+0x4748`, `0x004CE79E / 0x004CE7D3` `+0x4764`, `0x004C8482..0x004C86B2` `+0x48D0`, `0x004CC11E`
   pisze `E+0x4718` — stos `…0053B6D2, 0053AAE2, 0053A0F5`, takt 101). Deterministyczne (ten sam stan i ta sama klatka u
   każdego), ale: ta klatka pokazuje tło z kamery sesji, krok kamery działa raz na bloku sesji (mógłby skończyć rozkaz, gdy
   cel zoomu równa się zoomowi sesji, albo wysłać zdarzenie zoomu przez tłumacza ŚWIATA, gdy skrypt ustawi cel zoomu
   natywną #21 i w tym samym takcie otworzy okno — w N4 nie zaszło: rozkazy 6 / 8 czekają, więc okno sekwencji przychodzi
   po ich końcu), a `rand()` rysowania idzie wtedy generatorem wspólnym. Do domknięcia potrzebny punkt fasady „tło okna w
   fazie” (WP-INT: `timing.cpp` `Hook_RenderFrame` albo `ui_scale.cpp` `Begin/EndBackdropRender`) z wywołaniem zwrotnym dla
   `cam` (i `view` / `det`).
5. **`widescreen_patch.cpp` w przycięciach kamery** [K]: sześć miejsc przycięcia (`0x4C808C`, `0x4C80B5`, `0x4CED05`,
   `0x4CED62`, `0x575A11`, `0x575A58`) czyta `g_cameraStrip` = `80 × UiScale::Factor()` przy `FullHeightView` (HD: 160,
   1280×720: 80; bez opcji 0), a haki `0x004C0340`, `0x005758D0`, `0x004DB7F0` (`EnforceSafeCameraBounds`) — tę samą
   wartość i opcję. Przy kanonicznym viewporcie sesji pas ma więc różną wysokość u graczy o różnej skali interfejsu / opcji:
   kopia sesji przy DOLNEJ krawędzi mapy może się różnić (pozycja kamery sesji, decyzja środkowania w `0x004D90B0` i jej
   zapis `E+0x72 / 0x73`). W N4 cele nie leżały przy dolnej krawędzi — linie kopii sesji A i B równe. Do WP-INT: w
   kontekstach symulacji (`Coop::Context() != Live`) pas kanoniczny (80) i łatki „pełnej wysokości” wspólne dla sesji
   (albo opcja w uzgodnieniu).
6. **Skok do widoku lokalnego przez środek widoku sesji** — punkt surowy skoku (typ 7, natywna #20) nie jest zapisywany;
   przy krawędzi mapy środek widoku sesji różni się od punktu skryptu (widok lokalny innej wielkości przyciąłby inaczej).
   Ruch (typ 6, #18 / #19) niesie punkt surowy `+0x4750` — bez tej straty.
7. **Natywna #148** (słuchacz dźwięku = kamera + zoom, `0x00575530`) w takcie czyta teraz kamerę sesji — dotyczy tylko
   dźwięku lokalnego [N].
8. **Rozkaz kamery wykonany w poleceniu** (rzadkie): blok sesji jest w `E`, trójka — z polecenia; skok przesuwa kamerę
   żywą i `coop_cmd` decyduje „zostaje / wraca” jak przy środkowaniu (odróżnienie — WP-31b) [N].
9. Odstępstwa od listy plików: `coop.cpp` (linia WP-INT), `src\CMakeLists.txt`; poza tym żadne. Priorytet 505 spoza
   `coop_tick.h`. Obserwatorów okna w `coop_cmd` jest teraz 4 z 4 miejsc (`g_dialogObs[4]`): `det`, `trap`, `view`, `cam` —
   następny (WP-40 `coop_modal`) wymaga powiększenia tablicy (WP-INT).

## 8. Dla WP-12 i WP-13 (i dalszych)

- **`0x004C7C90` (warunek zapisu / odczytu) — decyzja: WP-13**, nie kamera sesji. Czyta LOKALNY stan animacji zoomu
  (`+0x4768`, `+0x48C0 == 4`, `+0x4790 / 1`), którego blok sesji celowo nie obejmuje (to stan rysowania, a „kanoniczne
  brak animacji” na czas fazy zostawiłoby po fazie animację w stanie niespójnym — WP-11b §7 pkt 2). Rozstrzygnięcie
  należy do wykonania `SAVE_POINT`: u wszystkich zapis wprost (`0x00511340` / ciało zapisu), **bez** bramki
  `0x00512CB0` → `0x004C7C90`; bramkę pyta tylko gospodarz przy wyborze taktu, w którym wyda `SAVE_POINT` (odłożenie u
  niego tylko opóźnia polecenie). `Serialize` sam przerywa lokalną animację (`0x004C46C7..0x004C4773`) — skutek lokalny.
- **Co niesie zapis w sesji** [K + Z]: `SAVE_POINT` w fazie poleceń zapisuje blok **sesji** (`+0xD8`, `+0x4719`,
  `+0x45AC` = 0, cele −1) i **żywą** kamerę / zoom zapisującego (plik niesie kamerę gospodarza, §2.2). Po wczytaniu
  `Cam::AfterLoad` (albo wykrycie) bierze stamtąd kopię sesji. Uwaga: wczytanie przycina kamerę widokiem wczytującego
  (`0x004C5E8C`, `0x004C5F00` — lokalny viewport / zoom) — kopia sesji z pliku może się więc różnić u graczy o innym
  widoku przy krawędziach mapy; dla SYNC (WP-22) lepiej czytać kamerę z bajtów pliku przed tym przycięciem [N].
- **WP-13 — wczytanie i `PostInitialize`**: przed wczytaniem w miejscu `Cam::BeforeLoad()`, zaraz po nim (przed klatką)
  `Cam::AfterLoad(true, "…")`; nowy poziom albo stan 7 z nowym `RHGame` — `AfterLoad(false / true, …)` według tego, czy
  to ten sam poziom (wykrycie modułu nie zna stanu 7, bo `RHGame` się zmienia). Faza `PostInitialize`:
  `Cam::PhaseEnter(Ctx::PostInit)` na wejściu i `Cam::PhaseLeave(Ctx::PostInit)` na wyjściu — natywne #18–#21 w
  `Initialize` / `PostInitialize` (np. #20 w Emb01, Emb05, Emb06, S02, S03, S05) piszą wtedy kopię sesji, a rozkaz
  czekający kończy się w tej fazie. A1.2 (i) i A1.6 na N2 — tam pierwszy prawdziwy start misji z kamerą skryptu (#33 w
  `PostInitialize` Emb01 / Emb03–06 / EmbTut, S01, S03, S05).
- **WP-12 — hasz pełny**: między fazami `E` trzyma **lokalny** blok kamery i lokalną kamerę / viewport / zoom — maskować
  je w `E` (§4.3: `+0x4738..+0x4764`, `+0x476C..+0x477C`, `+0xD4`, `+0xD8`, `+0x4719`, `+0x48B8`, `+0x48D0`) albo liczyć
  z `Cam::Session(view)` (kopia sesji: śledzony, śledzenie, rozkaz, kamera, cele, kanoniczny widok). Znaczniki typu 8
  w `E+0x4668` zależą teraz tylko od `[E+0xD8] / [E+0x4719]` sesji — można je haszować. Między fazami kopia sesji ma
  zawsze cele −1 i rozkaz 0 (chyba że wczytanie przyniosło rozkaz).
- **Zakończenie rozkazu wykonuje dalszą sekwencję od razu** [Z]: w grze działo się to w rysowaniu (kontekst `Live`,
  tłumacz żywy), w sesji — w etapie 600 (kontekst `Tick`, tłumacz świata, generator wspólny). Bariera zapisu (WP-12)
  powinna traktować etap 600 jak takt.
- **Narzędzia**: `co scam …` / `SHERWOODFIX_COOP_SCAM` (`off` = gra jak przed WP-11c, `take=ID@T` = skryptowa kamera
  na żądanie), plik `_cam` sesji, `verify.py` (liczniki `cam`), nagranie **N4 `n4c`** (A: `coop_n4c_cmds.txt`,
  `coop_n4c_rec_*`; każdy przebieg z `SHERWOODFIX_COOP_SCAM=take=144@100` i kliknięciem okien: 1280×720 — 640,526, HD —
  1280,886) — dobry test każdej zmiany kamery, okien w takcie i sekwencji.
