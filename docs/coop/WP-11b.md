# WP-11b — Pola ulotne, widok fazy poleceń, lista rysowania (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: pola ulotne elementów, blok widoku fazy poleceń, cel pod kursorem liczony z
polecenia, lista rysowania budowana na początku fazy poleceń (`0x004D1D00`) i zdejmowanie nadpisań `MotionSmooth`
przed fazą poleceń (lista WP-11a §9). Kryteria: A1.2 (a)–(g) i (j) po trzy przebiegi bez rozjazdu, test celowany
każdej z trzech poprawek („bez poprawki — rozjazd, z nią — nie”), A0.1. Oznaczenia jak w planie: [K] z kodu, [Z]
zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp11b\` (niżej same nazwy plików), pliki sesji w
`coopmirror\<A|B>\tools\out\harness\`. Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik w skrócie** [Z]:
- **A1.2 (a)–(g), (j): po trzy przebiegi, zero rozjazdów** — (d) trzy z VSync wył. i trzy z wł. Każda powtórka równa
  nagraniu `n1v` / `n3c` (zrobionemu przed WP-11b, bez tych poprawek): każdy klucz haszu lekkiego w każdym wspólnym takcie,
  każde losowanie generatora wspólnego, linie X i R (w (j) dwie linie R różnią się tylko polem `cam=` — lokalna kamera
  nadawcy, jak w WP-11a) — `verify_a12.txt`. Poprawki nie zmieniają więc gry tam, gdzie nic się nie psuje.
- **Testy celowane** (budowa końcowa, `targeted_final.txt`): po parze „usterka u odbiorcy bez poprawki / z poprawką” —
  lista rysowania (klik w Robina przy kamerze odbiorcy w innym rogu mapy): bez poprawki rozjazd w takcie 136, z nią równo;
  flaga ruchu (oczekujący ruch bohatera z „rysowaniem”, które go zeruje): rozjazd w takcie 101 / równo; klatka przerwana
  (nadpisania `MotionSmooth` zostawione na fazę poleceń): rozjazd w takcie 2 / równo.
- **Stan naturalny** (liczniki we wszystkich przebiegach A1.2): lista z ostatniej klatki odbiorcy była inna niż zbudowana
  od nowa **tylko w takcie 0 po wczytaniu — była PUSTA** (N1: 0 → 114 elementów, N3: 0 → 207; gra po wczytaniu stoi w
  menu pauzy i nie rysuje poziomu — klik w pierwszym takcie nie trafiłby w nic); w każdym innym takcie ten sam ciąg
  (także z klatkami pośrednimi — głębię `[S+0x1C4]` pisze tylko symulacja). Nadpisań `MotionSmooth` przed fazą poleceń:
  0. Flag ruchu zmienionych przez rysowanie: 0 (w N1 / N3 nikt ich nie stawia — WP-11a). Znaczniki najechania przywrócone:
  ~2 100 wartości na przebieg w HD i przy kamerze nagrania, 36–64 przy błądzącym wskaźniku, 0 przy kamerze w rogu.
- [K] Rysowanie zeruje flagi ruchu tylko człowiekowi z `[el+0x12] = 0` i robi to w każdej klatce — samo „migawka po
  takcie, przywrócenie przed poleceniami” (lista WP-11a §9 pkt 3) zmieniłoby grę wobec jednoosobowej; zrobione:
  przywrócenie + skutek jednej klatki (§2.3).
- [K] Warunek zapisu `0x004C7C90` (przez niego idzie `SAVE_POINT` w fazie poleceń) czyta LOKALNE pola animacji zoomu —
  zostawione dla WP-11c / WP-13 (§7 pkt 2, §8).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_view.h`, `coop_view.cpp` (nowe) | etap 300 `kDrawList`: nadpisania `MotionSmooth` z powrotem (strażnik), lista rysowania od nowa (`0x004D1D00`, bajty funkcji sprawdzane przy instalacji) z porównaniem z listą ostatniej klatki odbiorcy; po pętli okna w środku fazy lista od nowa (obserwator `Cmd::AddDialogObserver`); etap 450 (linia fazy w pliku sesji), etap 690 „po” (próba `poke`); polecenia `co view …`, w trybie testowym `SHERWOODFIX_COOP_VIEW`; plik sesji `coop_<s>_<tag>_view.txt`; API `View::RebuildDrawList(why)` (dla WP-13) |
| `src\coop\coop_det.h`, `coop_det.cpp` | **pola ulotne**: migawka po takcie (etap 700, razem z flagami zoomu), przywrócenie przed fazą poleceń (etap 400 przed `coop_cmd`) i „skutek klatki” (niżej), to samo wokół pętli okna w środku fazy; liczniki w `co det` (`volatile=…`); API `Det::Volatile()`, `SetVolatileOn()`, `VolatileOn()`, `VolatileSnapshot(why)` (dla WP-13) |
| `src\motion_smooth.h`, `motion_smooth.cpp` | **WP-INT** (zgoda w zleceniu): `CoopPending()`, `CoopRestorePending()` — **tylko w budowie ON** (`#if SHERWOODFIX_COOP`), woła je wyłącznie `coop_view`, czyli tylko przy włączonym co-op; nic innego w module się nie zmieniło (budowa OFF: `.text` / `.data` bajt w bajt jak OFF WP-10b / 11a) |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_view.h"` i linia `View::Install();` po `Trap::Install()`, przed `Cmd::Install()` (moduł widzi `co rec / play / stop` przed `coop_test`, jak `coop_hash` i `coop_trap`) |
| `src\CMakeLists.txt` | `coop/coop_view.cpp` na liście źródeł budowy ON |
| `docs\coop\WP-11b.md` | ta notatka |

Pomocnicze (nieśledzone, `tools\out\coop\wp11b\`): `series.ps1` (kopia skryptu WP-11a: warianty A1.2 i testy celowane przez
`coop_lab.ps1 -Run -Coop 1`, zmienne instancji, INI lustra na czas kroku, obciążenie i priorytet; przed każdym startem
sprawdza, że nie działa żaden `Game.exe` spoza `coopmirror\`), `verify.py` (werdykt powtórki wobec nagrania albo innej
powtórki na ładowarkach `wp11a\divcmp.py`: każdy klucz haszu, losowania, linie X; linie R bez pola `cam=` — lokalna
kamera nadawcy, WP-11a §4 j; `--expect-diverge` dla przebiegów z usterką bez poprawki; liczniki z pliku `_view`), `a01.ps1`
(A0.1, kopia skryptu WP-11a z własnymi znacznikami), scenariusze `n1s_select.scn` (klik w Robina, gdy nic nie jest
zaznaczone) i `cam_corner_short.scn` (kamera powtórki w lewym górnym rogu, 300 taktów).

Budowy (linia z §8.1): ON `tools\out\coop\build` — końcowa `46B178C533071F59…` (1 005 568 B: wszystkie przebiegi A1.2,
testy celowane `targeted_final.txt`, A0.1) i wcześniejsza `43B069F024FFF74E…` (te same poprawki; plik `_view` gubił
linię końcową przy ponad 4 000 liniach — przebiegi próbne `series_trial.txt`, `series_targeted_*.txt`, `series_n1s.txt`,
werdykty `targeted.txt`); OFF `tools\out\coop\build_off` — `8C8E50D504EC717A…` (886 784 B): `.text`, `.data`, `.rsrc`,
`.reloc`, `.fptable` identyczne z OFF WP-10b (`wp10b\winmm_off_wp10b.dll`, `wp10b\pecmp.py`; to ta sama, co OFF
WP-11a), różnią się 2 bajty znacznika czasu w `.rdata` i nagłówek. Bez ostrzeżeń kompilatora i linkera
(`build_on_1.log`, `build_on_2.log`, `build_off_1.log`).

## 2. Jak to działa

### 2.1 Lista rysowania (coop_view, etap 300)
`0x004D1D00(E)` [K, WP-30a §4] sortuje listę główną `E+0x49D8` po głębi `[S+0x1C4]` i id, czyści `E+0x48F8` i wypełnia
ją z `E+0x49D8` i efektów `E+0x4998`. Głębię pisze wyłącznie symulacja (`0x005BD560` — `[S+0x1C4] = y` albo głębia
elementu, do którego efekt jest przypięty), nie `PI::Update`, więc pozycje pośrednie `MotionSmooth` jej nie ruszają [K].
Klik `0x004CCAD0` [K] przy `[E+0x4A00] = 0` (nic nie zaznaczone) idzie po liście od końca i zaznacza pierwszy element,
którego test trafienia `vtbl[0x18]` odpowie 1; przy jednym zaznaczonym szuka tak samo celu (`0x004CCCCE`) — z pustą albo
inną listą klik trafia inaczej. Etap 300 woła oryginał na początku każdej fazy poleceń (kontekst `Live`, przed
`coop_det` 400 i `coop_cmd` 400), po zdjęciu nadpisań `MotionSmooth`; przedtem kopiuje wskaźniki starej listy (bez
odczytu elementów — mogą być zwolnione) i po budowie porównuje: ten sam ciąg / te same elementy w innej kolejności / inne
elementy (linia w pliku sesji, licznik `stale`). Po pętli okna otwartej w środku fazy (obserwator `coop_cmd`, przy
wyjściu) lista jest budowana jeszcze raz: klatki okna zbudowały ją ze stanu w połowie fazy — teraz z tego samego stanu na
każdej maszynie, także tam, gdzie okno nie narysowało żadnej klatki.

### 2.2 MotionSmooth (strażnik, etap 300)
`MotionSmooth::Apply` nadpisuje pozycję świata i woła `PI::Update`, który przelicza punkt zaczepienia `S+0x1C / +0x20`
(czyta go test trafienia `0x005B9E30`, WP-11a §5.3); `Restore` wraca `P+0x0C..0x27`, prostokąty i flagi. Przed fazą
poleceń `View` woła `MotionSmooth::CoopRestorePending()` — gdy klatka nie oddała nadpisań, są oddane teraz (licznik
`guard`, linia w pliku sesji, wpis w logu). [K] `Hook_RenderFrame` (`timing.cpp`) oddaje je po każdej klatce, a przy
tle okna (`RenderFrame(0, 0)` z `0x0053B6D2` — okno otwarte w środku klatki) **przed** rysowaniem tła; takt woła tylko
`RHGame::Run` (`0x0050FEE6`), nigdy pętla okna — więc „klatka przerwana oknem” nie zostawia dziś nadpisań na fazę
poleceń. Strażnik pilnuje tego warunku na przyszłość (inne ścieżki rysowania, przerwana klatka); bez niego `Apply`
następnej klatki skasowałby zapamiętane prawdziwe pozycje (`g_saved.clear()`) i pozycje pośrednie stałyby się stanem gry.

### 2.3 Pola ulotne (coop_det, etapy 700 / 400)
Pola elementu, które pisze rysowanie gry między taktami [K + Z WP-11a]: flagi ruchu `+0x70` (ruch do `+0x74`) i
`+0x71` (droga do `+0x80`) — stawia je logika (np. `0x00496DCA`, `0x004985D2`), wykonuje i kasuje `0x00464230` z
`Live` elementu w takcie, a **rysowanie zeruje je człowiekowi, gdy `[el+0x12] = 0`** (ukryty / niepokazany): PC
`0x004917E9 / 0x004917EF` w metodzie rysującej `0x00491570`, NPC i żołnierz `0x00486AE9 / 0x00486AEC` w `0x00486A80`
(slot `+0x24` czterech tablic wirtualnych, brak innych wołających) — w **każdej** klatce, niezależnie od kamery; znaczniki
najechania `+0x92`, `+0xA0` (u32), `+0xA4` (u16) — pisze je najechanie `0x004DD410` z rysowania pod LOKALNYM
wskaźnikiem, czyta tylko rysowanie, `+0xA0 / +0xA4` są w pliku zapisu.
- **Po takcie** (etap 700 „po”, po flagach zoomu): migawka tych pól każdego elementu list `E+0x48D8`, `0x4918`, `0x49D8`,
  `0x49B8`, `0x4998` (adres, id, wartości; do 6 000 elementów).
- **Przed fazą poleceń** (etap 400, przed `coop_cmd`): migawka z powrotem do elementów, które są na listach pod tym samym
  adresem z tym samym id (inne — licznik `missing`); migawka ważna tylko dla tego samego silnika, następnego taktu i bez
  wczytania od niej (licznik wczytań `Det`); potem **skutek klatki**: elementom listy rysowania (właśnie zbudowanej) z
  metodą rysującą `0x00491570` albo `0x00486A80` i `[el+0x12] = 0` flagi ruchu = 0 — dokładnie to, co zrobiłaby jedna
  klatka gry.
- Dlaczego nie samo „migawka — przywrócenie”: gra jednoosobowa rysuje między dwoma taktami zawsze co najmniej jedną klatkę
  (`Run` woła takt `0x0050FEE6`, potem zawsze `RenderFrame` `0x0050FF05`) [K], więc ukryty człowiek nigdy nie niesie
  oczekującego ruchu do następnego taktu. Samo przywrócenie migawki zachowałoby taki ruch — inna gra niż jednoosobowa,
  choć ta sama na każdej maszynie. Z „skutkiem klatki” faza poleceń i takt widzą to, co po jednej klatce gry, bez względu
  na to, ile klatek maszyna naprawdę narysowała (żadnej, jedną, wiele, klatki okna).
- **Okno w środku fazy** (obserwator `coop_cmd`; polecenie albo takt): przy wejściu wartości fazy na bok (jeden poziom;
  okno w oknie — licznik), przy wyjściu z powrotem + skutek klatki (klatki okna to klatki gry) — po liście zbudowanej na
  nowo przez `View` (obserwatorzy przy wyjściu idą w odwrotnej kolejności rejestracji: `view`, `trap`, `det`).
- Pierwsza faza poleceń poziomu (i pierwsza po wczytaniu) nie ma migawki: wartości „jak zastane” + skutek klatki, wpis w
  logu raz na proces. Hasz lekki tych pól nie liczy (WP-10b), hasz pełny ma je w masce (§4.3).

### 2.4 Blok widoku polecenia i cel pod kursorem
Blok widoku polecenia — kamera `E+0x4738`, zoom `+0x475C`, viewport `+0x4728`, `E+0x6C = 1` i odpowiedź `ScreenToWorld`
punktem świata z polecenia — wstawia `coop_cmd` (WP-10a) na czas każdego polecenia; WP-11a §5.2 (okno C) nie znalazło w
fazie poleceń innych odczytów pól widoku kodem gry. Tu dochodzi widok **świata** dla fazy poleceń: lista rysowania z
prawdziwych pozycji (2.1), punkty zaczepienia bez nadpisań (2.2), znaczniki najechania i flagi ruchu kanoniczne (2.3).
Cel pod kursorem liczy więc gra przy wykonaniu: test trafienia z punktu świata z polecenia na liście zbudowanej na
początku fazy, z zaznaczeniem i tłumaczem gracza — nie z najechania ostatniej klatki odbiorcy (żadnego id w poleceniu,
§3.3, §4.4 wariant główny). **Nie zrobione** (odstępstwo, §7 pkt 2): pola animacji zoomu w bloku widoku — `0x004C7C90`
czyta je przy zapisie.

## 3. Etapy, punkty, polecenia (bez haków w grze)

Etapy: 300 `kDrawList` „przed” (`view`: usterki testowe, strażnik, lista), 400 „przed” (`det`, przed `coop_cmd`: …,
pola ulotne z powrotem + skutek klatki), 450 „przed” (`view`: linia fazy), 690 „po” (`view`: `poke`), 700 „po” (`det`:
flagi zoomu, migawka). Priorytety 450 i 690 są spoza `coop_tick.h` (jak 390 / 410 / 599 / 990 / 995 wcześniejszych
pakietów). Obserwatorzy okna: `det` (pola ulotne), `view` (lista). Przebieg pętli 610 (`view`: plik sesji). Wywoływane
funkcje gry: `0x004D1D00` (pierwsze 13 bajtów `64 A1 00 00 00 00 6A FF 68 28 D4 65 00` sprawdzane w `Install`; przy
różnicy log i lista nie jest budowana). Log [Z]: `Coop: view - installed: …`, `Coop: view - session '…' tag … from level
tick …`, `Coop: det - the volatile fields at level tick 0: no snapshot …`, na końcu sesji `Coop: view - session … ends …`
z licznikami (także `co det`: `volatile=on(snapshots… put-back 70:… frameZeroed… )`).

Polecenia (test): `co view` (stan), `co view fix|drawlist|guard|volatile on|off`, `co view fault
none|drawlist|flags|cutframe[,..]` (usterki tylko u odbiorcy, na początku każdej fazy poleceń, PRZED poprawkami:
lista pusta / flagi ruchu drużyny wyzerowane / nadpisania `MotionSmooth` przy alfa 0,5 zostawione), `co view poke T|off`
(po takcie sesji T bohater 1 dostaje oczekujący ruch: `+0x70 = 1`, `+0x74` = jego pozycja + 12 px w x — jak `0x00496DCA`),
`co viewhelp`; w trybie testowym `SHERWOODFIX_COOP_VIEW="fix=… drawlist=… guard=… volatile=… fault=… poke=T"` przy
starcie procesu.

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (`series.ps1`, `a01.ps1`: przed każdym przebiegiem żaden `Game.exe` spoza
`coopmirror\`) — gra gracza nie działała ani razu; tylko lustra A / B z własnym katalogiem roboczym; instancje kończone
po PID (`coop_lab.ps1`); dwie serie szły naraz (A: 1280×720, B: HD), (g) potem sama. Cisza: „no audio session” w każdym
przebiegu (`audio:` w plikach `run_*` w `tools\out\coop\lab\`). Werdykty: `verify.py` (opis w §1).

### 4.1 Testy celowane (budowa `46B178C5…`, `targeted_final.txt`; przebiegi próbne na `43B069F0…` z tym samym wynikiem — `targeted.txt`)

| Poprawka | Scenariusz | Bez poprawki | Z poprawką |
|---|---|---|---|
| lista rysowania | nowe nagranie `n1s` (B, `n1s_select.scn`, 369 taktów: w takcie 136 klik w ciało Robina, gdy nic nie jest zaznaczone — w nagraniu `R 136 3 … ev=5/5 rt=3 sel=157`, potem dwa przejścia); powtórki w B z kamerą w lewym górnym rogu (`-Camera local`, `cam_corner_short.scn`) i usterką `fault=drawlist` (lista odbiorcy pusta na początku każdej fazy poleceń — jak po wczytaniu albo bez klatki od zmiany świata) | `tds0` (`drawlist=off`): **rozjazd w takcie 136** — klik nie zaznacza nikogo (`ev=1/1 rt=0 sel=-`), hasz od 196 (przejście bez zaznaczonego), losowania od 320 | `tds1`: **równe** nagraniu (369 taktów, 490 losowań, X / R 10 = 10); 373 fazy z listą zbudowaną od nowa |
| flaga ruchu | N1 (`n1v`) z `poke=100` w każdym przebiegu: po takcie 100 Robin (id 157) ma `+0x70 = 1`, `+0x74` = 2759,19, 886,30, 415,00 (pozycja + 12 px) — odniesienie `tmf` (bez usterki; wobec nagrania różni się od taktu 101, czyli ruch został wykonany); u odbiorcy usterka `fault=flags` (flagi ruchu drużyny wyzerowane przed każdą fazą poleceń — jak rysowanie ukrytego człowieka) | `tmf0` (`volatile=off`): **rozjazd w takcie 101** wobec `tmf` (`all`, `humans`, `light`; losowania od 130) — oczekujący ruch przepadł | `tmf1`: **równe** `tmf` (445 taktów, 587 losowań, X / R 11); w takcie 101 przywrócona 1 flaga |
| strażnik `MotionSmooth` | N1 w B w HD z klatkami pośrednimi (`coop_hd.ini`, `-HdRoot`); usterka `fault=cutframe`: na początku każdej fazy poleceń `MotionSmooth::Apply(0.5)` bez `Restore` — to, co zostawiłaby klatka przerwana przed oddaniem pozycji | `tcf0` (`guard=off`): **rozjazd w takcie 2** wobec nagrania (pozycje pośrednie weszły do symulacji) | `tcf1`: **równe** nagraniu (550 taktów, 721 losowań); strażnik oddał 1 986 nadpisań w 550 fazach |
| (bez usterki) | `n1s` z kamerą w rogu, wszystkie poprawki wyłączone (`fix=off`) | `tdsn`: **równe** nagraniu — w stanie ustalonym lista z ostatniej klatki jest prawdziwa | — |

N1 (`n1v`) z pustą listą bez poprawki (`tdl0`, budowa próbna, kamera w rogu) był równy nagraniu przez wszystkie 3 035
taktów: klik N1 w strażnika 93 (takt 332, punkt 2871,717) nie trafia w nikogo także w nagraniu — idzie jako klik w ziemię,
a walka zaczyna się przy podejściu; stąd nagranie `n1s`. `tdl1` (z poprawką): równe.

### 4.2 A1.2 (budowa `46B178C5…`, `verify_a12.txt`)

| Wariant | Przebiegi | Warunki | Wynik (każdy z trzech) |
|---|---|---|---|
| (a) kamera gdzie indziej | `n1v/a1..a3` (A) | `-Camera local`, `wp11a\cam_corner_f1.scn` (kamera w lewym górnym rogu od taktu 5) | **PASS** — 3 035 wspólnych taktów, każdy klucz, 3 946 losowań, X / R 150 = 150 |
| (b) kamera i kursor losowo | `n1v/b1..b3` (A) | `wp11a\wander.scn` (`co wander on 4242`) | **PASS** (b1: 3 031 taktów — przebieg 3 000) |
| (c) 2560×1440 HD | `n1v/c1..c3` (B) | `wp11a\coop_hd_plain.ini`, `-HdRoot` | **PASS** |
| (d) klatki pośrednie, VSync wył. | `n1v/d11..d13` (B) | `coop_hd.ini` (`SmoothMotion`, `HDInBetween`), `-HdRoot` | **PASS** (3 030–3 031 wspólnych taktów) |
| (d) klatki pośrednie, VSync wł. | `n1v/d21..d23` (B) | `wp11a\coop_hd_vsync.ini` | **PASS** |
| (e) takt 5 ms | `n1v/e1..e3` (A) | `-TickMs 5` (~199 taktów/s) | **PASS** |
| (f) dźwięk wyłączony | `n1v/f1..f3` (A) | `SHERWOODFIX_COOP_SOUND=off` | **PASS** |
| (g) procesor zajęty, niski priorytet | `n1v/g1..g3` (B) | A gra misję obok (3 409–3 424 takty), `cpuburn.ps1` 16 wątków, B w klasie Idle | **PASS** — 3 035 taktów, 3 946 losowań, X / R 150 = 150 |
| (j) N3 na F2 | `n3c/j1..j3` (B) | 2560×1440 HD (`coop_hd_plain.ini`), `-Camera local`, `wp11a\cam_corner_f2.scn` | **PASS** — 2 039 taktów, 8 702 losowania, X 24 = 24, R 24 (2 linie różnią się tylko `cam=kept` ↔ `cam=back`) |

### 4.3 Liczniki w stanie naturalnym (pliki `coop_<s>_<tag>_view.txt`, linia `# end`)

| Co | Wynik |
|---|---|
| lista ostatniej klatki ≠ lista zbudowana od nowa | 1 faza na przebieg — takt 0 po wczytaniu „Kontynuuj”: lista pusta (N1 0 → 114, N3 0 → 207 elementów); poza nim ciąg wskaźników równy w każdej fazie, także w (d) z pozycjami pośrednimi i w (e) |
| nadpisania `MotionSmooth` zastane na początku fazy poleceń | 0 we wszystkich przebiegach (także d1, d2) |
| flagi ruchu: przywrócone / wyzerowane „skutkiem klatki” | 0 / 0 (poza testem `tmf1`: 1 / 0) |
| znaczniki najechania przywrócone (zmieniło je rysowanie) | (a) 0, (b) 36–64, (c) ~2 121, (d) ~2 111–2 135, (e) ~2 405, (f) ~2 111–2 119, (j) 0 na przebieg |
| faza poleceń bez migawki | 1 na przebieg (takt 0 poziomu) |
| tempo | 24,8–25,1 taktu/s (e: ~199) jak bez poprawek |

## 5. A0.1 (`a01_final.txt`)

| Punkt | Wynik | Dowód |
|---|---|---|
| OFF | 886 784 B, `8C8E50D5…`; `.text` / `.data` = OFF WP-10b (i WP-11a); w mapie 0 symboli `@Coop@@`, w pliku 0 napisów `Coop:`; `CoopRestorePending` tylko w mapie ON | `tools\out\coop\build_off\Release\winmm.map`, `wp10b\pecmp.py` |
| OFF: `-Smoke` F1 | **PASS** (A 513, B 553 takty, 25,0/s); w logach 0 linii `Coop:` | `smoke_20261130_045928.txt`, `_A.log`, `_B.log` |
| OFF: powtórka `m1` ↔ `A/busy` `-Strict` | **PASS** — 1 628 taktów, 2 116 losowań, 2 220 rozkazów, zrzuty w każdym takcie równe | `verdict_20261130_050159_m1_Abusy-Ba01off11b.txt` |
| ON `Enabled=0` (`46B178C5…`) | w logu jedna linia `Coop: this build has the co-op code … co-op OFF … no co-op hook`, 0 `Coop: hook`, 0 `Coop: view` | `smoke_20261130_050201_A.log`, `_B.log` |
| ON: `-Smoke` | **PASS** (A 527, B 552) | `smoke_20261130_050201.txt` |
| ON: powtórka `m1` `-Strict` | **PASS** — 1 628 taktów, 2 116 losowań, 2 220 rozkazów, zrzuty równe | `verdict_20261130_050432_m1_Abusy-Ba01on11b.txt` |

Lustra A i B mają po pracy budowę końcową `46B178C5…` z `coop_A.ini` / `coop_B.ini` (co-op wyłączony — włączany
`-Coop 1`).

## 6. Pliki gracza i `hd\`

`user_files_before.txt` ↔ `user_files_after.txt`: 23 pliki (`DATA\Savegame`, `DATA\Configuration`, `Campaign.bck`,
`SherwoodFix.ini` / `.log`, `winmm.dll`) **bez zmian**, także wobec wzorca WP-10b (`user_files_after_vs_wp10b.txt`);
`save_backup.ps1 -Check`: „saves unchanged”. `hd\`: `hd_before.txt` = `hd_after.txt` (tylko odczyt przez
`SHERWOODFIX_HDROOT` w c, d, j, `tcf*`). Katalog główny (`root_before.txt` ↔ `root_after.txt`): te same 67 pozycji, zmieniła
się tylko data folderu `src`. `tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i
`htest.ps1` nieużywane; do katalogu gry nic nie trafiło. Zrzuty elementów przebiegów tego pakietu (co 50 taktów i co takt
w `m1`, ~146 MB) skasowane — rozjazdów do badania nie było; zostały hasz, losowania, dzienniki, pliki `_view` i `_trap`
oraz nagranie `n1s` z jego zrzutem.

## 7. Co nie wyszło, ograniczenia, odstępstwa

1. **„Bez poprawki — rozjazd” tylko z usterką wstrzykniętą u odbiorcy** [Z]. W stanie ustalonym gra rysuje po każdym
   takcie jedną klatkę (`Run`: takt `0x0050FEE6`, zawsze `RenderFrame` `0x0050FF05`), lista z klatki jest ta sama co z
   prawdziwych pozycji, nadpisania `MotionSmooth` wracają w tej samej klatce, a skutek rysowania na flagach ruchu jest
   ten sam na każdej maszynie — bez usterki wszystkie przebiegi bez poprawek były równe (WP-11a; tu `tdsn`, `tdl0`).
   Usterki `co view fault` odtwarzają to, co zostawiłaby brakująca albo przerwana klatka. Naturalnie zaszedł jeden
   przypadek: pusta lista w takcie 0 po wczytaniu; klik w tym takcie rozjechałby się między maszyną po wczytaniu z menu a
   maszyną, która narysowała klatkę (np. klient po SYNC, WP-22) [N: nie wywołany].
2. **Blok widoku bez pól animacji zoomu** [K]. `0x004C7C90` (warunek zapisu i odczytu w `0x00512CB0` / `0x00512EB0` —
   tędy idzie `SAVE_POINT` w fazie poleceń — i startu zoomu `0x004DBDB0` / `0x004DBE40`) czyta LOKALNE `E+0x4768`
   (animacja zoomu trwa), `E+0x48C0 == 4` (stan odświeżania) i `E+0x4790 / 0x4791`: na maszynie, na której właśnie trwa
   animacja zoomu, zapis zostanie odrzucony, a sam zapis zmienia stan (§4.1 poz. 28). Wartości kanoniczne na czas fazy
   poleceń odrzuciłem: zapis przerywa zoom (`0x004C4745..0x004C4761`: flagi 0, `+0x48C0 = 5`, `+0x4768 = 0`), a powrót
   wartości lokalnych po fazie zostawiłby animację w stanie niespójnym. Do rozstrzygnięcia w WP-11c / WP-13 (§8).
3. **Prawdziwej klatki przerwanej oknem z nadpisaniami nie wywołałem** — [K] `timing.cpp` oddaje nadpisania przed tłem
   okna, a pętla okna nie woła taktu; licznik strażnika był 0 we wszystkich przebiegach. Usterka `cutframe` odtwarza
   skutek takiej klatki, nie samo okno.
4. **Ukryty człowiek z oczekującym ruchem między taktami** w F1 / F2 nie zachodzi (nikt nie stawia flag — WP-11a), więc
   test flagi ruchu stawia ją poleceniem testowym `poke` (jak `0x00496DCA`); „skutku klatki” (zerowanie dla
   `[el+0x12] = 0`) nie było okazji zmierzyć (licznik 0) [N].
5. **Pierwsza faza poleceń poziomu** bierze znaczniki najechania „jak zastane” (różne między maszynami: kursor) — czytają je
   tylko rysowanie i plik zapisu (`+0xA0 / +0xA4`, maska haszu pełnego), ale przenoszą się przez migawkę dalej, dopóki
   logika ich nie nadpisze → WP-13 (§8).
6. Okno w oknie: pola ulotne zewnętrznego okna zostają (jeden poziom, licznik `dialogs…/skipped`); okna w środku fazy w
   tych przebiegach nie było (liczniki 0) — ścieżka obserwatora sprawdzona tylko w kodzie [N].
7. Zlecenie mówi „rysowanie zeruje flagi w `0x00464230`” — `0x00464230` to wykonanie oczekującego ruchu w `Live` w takcie;
   rysowanie zeruje w `0x004917E9` / `0x00486AE9` (§2.3).
8. Odstępstwa od listy plików: `motion_smooth.*` (WP-INT ze zlecenia, tylko budowa ON), `coop.cpp` (linia WP-INT),
   `src\CMakeLists.txt` (plik budowy); poza tym żadne. Priorytety 450 i 690 spoza `coop_tick.h`.

## 8. Dla WP-11c (i dalszych)

- **Kolejność w potoku**: 300 `view` (strażnik, lista) → 350 `kSessionCam` (WP-11c) → 400 `det` (…, pola ulotne) →
  400 `cmd` (polecenia) → 450 `view` → 500 … → 690 `view` (`poke`) → 700 `det` (flagi zoomu, migawka). Lista nie zależy od
  kamery [K], więc blok kamery sesji w 350 może iść po niej; `0x004D1D00` nie czyta pól widoku.
- **Obserwatorzy pętli okna**: rejestracja `det` → `trap` → `view` (moduł instalowany później dochodzi na końcu); przy
  wyjściu z okna wołani od końca. Blok kamery sesji na czas pętli okna (§4.2) — tym samym mechanizmem; `view` po oknie
  buduje listę od nowa, `det` przywraca pola ulotne fazy.
- **`0x004C7C90` i animacja zoomu** (§7 pkt 2): blok kamery sesji (WP-11c) albo zapis (WP-13) musi rozstrzygnąć, co widzi
  warunek zapisu w fazie poleceń — np. lokalna animacja zoomu dokończona przed `SAVE_POINT` na każdej maszynie (to i tak
  robi zapis), albo kanoniczne „brak animacji” ustawione razem z kamerą sesji w każdej fazie symulacji.
- **WP-13**: po wczytaniu i po `PostInitialize`, przed pierwszą klatką: `View::RebuildDrawList("after the load")` i
  `Det::VolatileSnapshot("after the load")` — pierwsza faza poleceń dostanie listę i pola z pliku, nie z klatek (ani pustą
  listę z menu pauzy).
- **Narzędzia**: `co view …` / `SHERWOODFIX_COOP_VIEW` (usterki u odbiorcy, wyłączniki poprawek, `poke`), plik `_view`
  sesji, `verify.py`; nagranie `n1s` (B: `coop_n1s_cmds.txt`, `coop_n1s_rec_*`; klik zaznaczający w takcie 136 — dobry
  test każdej zmiany listy rysowania i testów trafienia, np. kamery sesji).
- **Nietknięte, WP-31a**: pola F pisane przez rysowanie i najechanie (`E+0xC4..0xCB` strefa, `E+0xD4` stożek, `E+0x471A`,
  `E+0x4718`, `E+0x6D..0x70`) — w fazie poleceń zmierzonych dróg czyta tylko `E+0x6C` (WP-11a §5.3).
