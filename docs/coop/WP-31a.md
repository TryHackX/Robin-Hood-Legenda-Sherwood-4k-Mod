# WP-31a — Widoki graczy: zaznaczenie, F i tłumacz na gracza w dwóch instancjach (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` 2.4 §8.2 (początek M3): obiekt tłumacza dla każdego gracza na każdej maszynie, widok
gracza (jego węzły zaznaczenia w `E+0x49F8` i jego pola F), wykonanie każdego polecenia w kontekście gracza, który je wydał,
trasowanie zdarzeń logiki według właściciela bohatera (w tym 18(0) z `0x004DC331`), blok `Tick` `0x004C7633` odtwarzany
domyślnie, scenariusz dwóch grających na F2. Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki:
`tools\out\coop\lab\` i `tools\out\coop\wp31a\` (niżej same nazwy plików). Nic nie zostało zatwierdzone (commit robi sesja
główna).

**Wynik.** Dwaj gracze grają naraz (zaznaczają klawiszem i z dodawaniem, chodzą, zastępują zaznaczenie, klikają prawym,
rysują ramkę zaznaczania — często w tych samych taktach, każdy ze swoją kamerą): **2 615 taktów, hasz lekki równy w każdym
takcie i `core` haszu pełnego w każdym takcie u obu** (PASS), **zaznaczenie każdego gracza zostaje jego** (dziennik widoków:
zastąpienie zaznaczenia przez gospodarza nie odznacza bohaterów klienta i odwrotnie — PASS), **powtórka = nagranie** (oba
procesy odtwarzają swoje nagrania: X 114 / 114, R 0 różnic, hasze równe nagraniu — PASS), **A2.1 PASS** (N1 u gospodarza:
klient równy w każdym takcie; powtórka równa pierwotnemu nagraniu N1 we wszystkich kluczach i haszu lekkim), **A0.1 PASS** na
obu budowach (§6). Akcje bohaterów uzbrajane klawiszem przez zdalnego gracza wywracają rysowanie — poza zakresem, §7 pkt 1.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_view.h`, `.cpp` | **widoki graczy** (sekcja „player views”): właściciele zaznaczenia (gracze 0..3 i „niczyj”), przepinanie węzłów listy `E+0x49F8` bez alokacji, F na gracza i świata, widoki `0..3`, `kWorld` (suma + F świata), `kLive` (gracz lokalny + kopia robocza jego F), `kNobody` (bohaterowie niczyi + F świata); `Enter`, `Scope`, `HolderOf`, `PlayersBegin` / `End` / `Reset`, `FrameEffect`, `ViewsChanged`; F fazy odkładane na czas pętli okna (obserwator okna, który już był); polecenie `co views` |
| `src\coop\coop_cmd.h`, `.cpp` | obiekty tłumacza dla **czterech** graczy (było: tylko gracz 0 — polecenia gracza ≠ 0 pomijane); wykonanie polecenia w widoku gracza (`View::Scope`); trasowanie R1 / R3 według widoków (§2.3); etap 400: widok świata przed poleceniami, warunek bloku `Tick` na gracza w jego widoku; etap 990: blok `Tick` odtwarzany **domyślnie** dla gracza w jego widoku, efekt ramki z rysowania (§2.4), widok lokalny między taktami; linie `V` (widoki) i `F` (ramka) w dzienniku wykonania; `co session`: `kept0=`, `viewRoutes=`; `co tr` pokazuje też `p1` |
| `src\coop\coop_sync.cpp` | widok świata (`View::Scope(kWorld)`) wokół wczytania (+ `PlayersReset` po nim), `PostInitialize`, `Initialize` skryptu, wiadomości 1001, `SAVE_POINT` i zapisów gry spoza `SAVE_POINT` |
| `src\coop\coop_hash.cpp` | widok świata wokół haszu pełnego (`DeepImpl`: H0, takt, bariera, `co deephash`, spisy) |
| `src\coop\coop_test.h`, `.cpp` | `co hero N add` (klawisz z wciśniętym modyfikatorem dodawania: kat. 0 13 / 16 wokół 14), `co hclick N DX DY [R]`, `co act SLOT` (kat. 2 kod 21), `co drag X0 Y0 X1 Y1` / `co hdrag N …` (wciśnięcie, trzy ruchy, puszczenie — krok na takt poziomu: ramka zaznaczania albo pociągnięcie mieczem) |
| `tools\coop_lab.ps1` | `-Pair … -PairScenario name` (plik `tools\coop_scn\<name>.pscn`: „T host\|client co …”), `-Pair … -ClientPlay` (klient odtwarza swoje nagranie) |
| `tools\coop_scn\f2_two.pscn` (nowy) | scenariusz dwóch grających na F2 (§3) |

Budowy (`tools\out\coop\wp31a\build.ps1`, linia z §8.1, 0 ostrzeżeń): ON `tools\out\coop\build` — końcowa **`1935D7548EECB8BE`**
(1 336 832 B; wszystkie pomiary końcowe §4–§6); OFF `tools\out\coop\build_off` — **`6E5C9E21C33EB790`** (886 784 B), bajt w bajt
ta z WP-INT-1 (żadne źródło budowy OFF się nie zmieniło). Po końcowej budowie zmieniły się tylko dwa komentarze w `coop_cmd.h`.
Pomocnicze (nieśledzone, `tools\out\coop\wp31a\`): `build.ps1`, `a01.ps1`, `userfiles.ps1` (kopie z WP-INT-1).

## 2. Jak to działa

### 2.1 Zaznaczenie na gracza [K + Z]
Lista `E+0x49F8` to `std::list` gry z nakładką kursora: `+4` węzeł-głowa `{next, prev, bohater}`, `+8` licznik, `+0xC` węzeł
kursora, `+0x10` „brudny” (dostęp po indeksie liczy kursor od głowy: `0x004C785D`), `+0x14` indeks kursora, `+0x18..+0x20`
ostatnie wyszukanie (`0x004DC190`). Węzły to 12 bajtów z `operator new 0x006428B5` (`0x00424410`), zwalniane `0x0064158F`
(`0x0046EB30`, `0x0044E8B0`). Widok **przepina** węzły pod głowę (nic nie alokuje): widok gracza p — jego węzły w jego
kolejności, widok świata — wszystkich właścicieli kolejno: gracze 0..3, potem „niczyi”; po przepięciu `+0x10 = 1`, kursor od
głowy, `+0x1C = -1`. Przy wyjściu z widoku lista jest czytana z powrotem: w widoku gracza jego zaznaczenie = to, co jest w
silniku (bohater wolny, którego wziął — węzeł „niczyj” zwolniony; bohater innego gracza — zostaje tamtego, nowy węzeł
zwolniony, wpis w logu „the lock filter: WP-32”); w widoku świata każdy właściciel zatrzymuje swoich, którzy zostali (po
bohaterze, nie po węźle), dopisani przez logikę są niczyi. Właścicieli trzyma `coop_view` (tablice wskaźników; stan wspólny
każdej maszyny, ten sam wszędzie, bo wynika z wykonanych poleceń i trasowania).

**Po wczytaniu** (każde: SYNC, `co load`, gry) wszyscy zaznaczeni w pliku są **niczyi** (§12 do potwierdzenia pkt 4: wolni
dla każdego), F każdego = F pliku w postaci kanonicznej (niżej). Na wejściu wczytania widok świata (wszystkie węzły podpięte —
wczytanie czyści listę i zwalnia je samo), na końcu poziomu (`~RHGame`) też — silnik zwalnia wszystkie.

### 2.2 F na gracza [K + Z]
Zbiór F z §3.2 bez `E+0x6C` (ustawia `coop_cmd` na czas polecenia, między taktami LOKALNE), bez `+0x6D..+0x70` (przewijanie)
i bez pól bloku kamery sesji (`+0xD8`, `+0x4719`): `+0x71..+0x74`, ramka `+0x78..+0x87`, przeciąganie `+0x88..+0x93`, strefa
`+0xC4..+0xCF`, stożek `+0xD4`, `+0x4718`, uzbrojona akcja `+0x471A..+0x4727`, akcja na dwa kliknięcia `+0x4D85`,
`+0x4D88..+0x4D97` — 80 bajtów na gracza i dla świata. Kanoniczne po wczytaniu: zera w `+0x71..+0x74`, `+0x78..+0x93`,
`+0xC4..+0xCF` (strefa spod lokalnego wskaźnika), `+0x4718`, `+0x471A` (pisze je rysowanie co klatkę), reszta z pliku.
**Konteksty**: polecenie gracza p — jego F; takt, wczytywanie, `PostInitialize`, zapis, hasz pełny — F świata; między taktami
— kopia robocza F gracza lokalnego (rysowanie i żywe wejście ją zmieniają, nigdy nie jest brana z powrotem). Pętla okna
otwartego w fazie odkłada F fazy i przywraca je po sobie (rysuje klatki).

### 2.3 Trasowanie w widokach (§3.2; doprecyzowanie planu) [Z]
- **R1** (kat. 2 z bohaterem drużyny): bohater trzymany przez gracza q — w widoku q (tłumacz q, zaznaczenie q, F q), także z
  taktu; **nikt go nie trzyma**: w widoku gracza (polecenie p albo zdarzenie już przetrasowane do p) **zostaje w widoku p** —
  działa jego uchwyt (16(pc) jego ramki, 15(pc) z „wszyscy”: wolny bohater, którego zaznacza, staje się jego); w fazach świata
  — **widok niczyich** (tłumacz świata, F świata, podpięci tylko niczyi). Dosłowna reguła planu („nikt nie trzyma → świat”)
  dawała dwa błędy [Z]: ramka gracza 0 w N1 (takt 1085) zaznaczała wolnego Robina w widoku świata — Robin zostawał niczyj
  (`pair_20261130_232349_n1v_i31.txt`: `N 1085 V p0=- none=157`); a 22(pc, id) bohatera niczyjego wykonane na sumie zaznaczeń
  odznaczyłoby wszystkich graczy (tłumacz przy liczniku > 1 wysyła 18(0) i 13(pc)).
- **R3** (kat. 2 13 / 18 / 22 / 32 / 33 z argumentem 0): w widoku gracza (i niczyich) **zostaje w tym widoku** — 18(0) z
  `0x004DC331` przy zaznaczeniu z zastąpieniem, 22(0, 0) z `SelectPC`, 18(0) ramki; bez kopii do innych tłumaczy. W widoku
  świata jak dotąd: tłumacz każdego gracza z ukrytymi słuchaczami (w jego widoku — jego warunki widzą jego zaznaczenie), potem
  świat ze słuchaczami na sumie. Licznik `kept0=` (`co session`), linie logu „kept in that view”.
- **R2** (kat. 0 28 / 29 / 46 / 39) bez zmian.

### 2.4 Rysowanie a F: ramka zaznaczania (§9 pkt 18) [K + Z]
`0x004D0400` (rysowanie, wołane, gdy `E+0x72` albo `+0x73`: `0x004C93F5..0x004C9407`) zmienia F: gdy zaznaczony bohater
walczy (`0x004E1890`) — `+0x72 = +0x73 = 0`; inaczej, gdy `+0x74 == 0` i `|+0x78 − +0x80|² > [0x006775C4]`
(`0x005FC110`, `0x005FC6D0(v, 1,0)` = x² + y²) — `+0x74 = 1`, a dopiero wtedy puszczenie przycisku (`0x004DE290`) zaznacza
ramką. Z F na gracza rysowanie trafiało tylko w kopię roboczą — w N1 (takt 1085: puszczenie po pociągnięciu, gdy walka się
skończyła) ramka przestała działać (`pair_20261130_231834_n1v_i31.txt`: R 1085 `ev=1/1` zamiast `8/8`). Teraz po każdym takcie
ten skutek jednej klatki liczy `View::FrameEffect` dla F każdego gracza z ramką, w jego widoku (iloczyny floatów w double —
jak x87 przy słowie `0x027F`); linia `N T F frame players=…`. Inne pola F pisane przez rysowanie (`+0x4718 = 1`,
`+0x471A = 0`, najechanie: `+0x471A`, `+0xC4..`, `+0xD4`) według WP-11a czyta tylko rysowanie — nie liczone (patrz §7 pkt 1).

### 2.5 Tłumacze, blok `Tick`
Obiekty tłumacza powstają dla graczy 0..3 przy każdym `RHGame` (zawsze cztery, niezależnie od składu sesji; ten sam cykl
życia co w WP-10a: `made=5` na poziom — świat i czterej gracze). Blok `Tick` `0x004C7633`: warunek na gracza w jego widoku (jego
zaznaczony walczył w etapie poleceń, po takcie żaden z jego zaznaczonych nie walczy, `+0x1F` jego tłumacza ≠ 0) i
odtworzenie `0x004DE170(E, 1, 1, 1)` z jego tłumaczem i jego F — **domyślnie włączone** (`co tickblock skip` = wyłączone). W
żadnym przebiegu tego pakietu warunek nie zaszedł (`tickBlocks=0`; w N1 przycisk nie był trzymany do końca walki).

### 2.6 Haki, etapy, polecenia
Haków w grze — **brak nowych**; etapów, przebiegów i pulsów — brak nowych (zmienione części etapów 400 i 990 `coop_cmd`).
Polecenia: `co views` (właściciele zaznaczenia jako id elementów: `p0..p3`, `none`; liczniki `enters`, `relinks`, `taken`,
`conflicts`, `lost`, `badList`, `dialogF`), `co hero N add`, `co hclick`, `co act`, `co drag`, `co hdrag`; laboratorium
`-PairScenario`, `-ClientPlay`.

## 3. Scenariusz `tools\coop_scn\f2_two.pscn`
F2 (Nottingham nocą, czterech bohaterów razem): gospodarz bierze 1 (Robin, id 271) i 2 (Stuteley, 272), klient 3 (Sly, 273)
i 4 (Merlin, 274) — klawiszem i z dodawaniem; obaj idą w przeciwne strony (te same takty); gospodarz zastępuje zaznaczenie
samym 2, potem klient samym 4; obaj klikają prawym; obaj dodają drugiego i wracają; obaj rysują ramkę wokół swojej grupy w tych
samych taktach (każdy swoją kamerą: gospodarz 491,2669, klient 484,2880); dalej zastąpienia, dodania i przejścia do taktu 2 500.
Pociągnięć mieczem nie ma (na F2 nie ma walki — gesty przechodzą przez widok gracza w N1, A2.1); akcji uzbrajanej klawiszem
nie ma — §7 pkt 1.

## 4. Pomiary (budowa końcowa ON `1935D754…`)

Każdy start poprzedzony `Get-Process Game` (i strażnikiem `coop_lab.ps1`) — gra gracza nie działała ani razu; tylko lustra A
(gospodarz) / B (klient) z własnym katalogiem roboczym, 1280 × 720, takt 40 ms, D = 3; sieć wyłącznie `127.0.0.1:28100`
(`CHECK listen127: PASS` w każdym raporcie); hasz pełny co takt (`SHERWOODFIX_COOP_DEEPEVERY=1` u obu); instancje kończone po PID;
cisza: „no audio session” u obu w każdym przebiegu.

| Kryterium | Przebieg | Wynik | Dowód |
|---|---|---|---|
| **Dwóch grających, ≥ 2 000 taktów, hasz lekki i `core` równe** | nagranie `t2`: A `co rec t2`, B `co rec t2-c`, `-PairScenario f2_two`, 2 600 taktów | **PASS** — 114 poleceń obu graczy wykonanych u obu (`skipped=0`), lockstep: 2 615 / 2 618 haszy porównanych, 105 `core`, **0 różnic**; werdykt `-Strict`: `all`, `humans`, `holdrand`, `logic`, `n`, `ctr`, **light w 2 745 taktach**, **`core` w 2 744** (co takt), `rand()` równe | `pair_20261130_233053_t2_play.txt`, `verdict_20261130_233318_t2_Arec-Bt2-c-rec.txt` |
| **Zaznaczenie każdego gracza zostaje jego** | dziennik widoków (`N T V …`, po każdej zmianie) u A i B; `co views` w raportach | **PASS** — `N 293 V p0=272 p1=273,274` (gospodarz zastąpił swoje samym 272 — 18(0) w jego widoku — klient zachował 273, 274); `N 327 V p0=272 p1=274` (klient zastąpił swoje — gospodarz zachował 272); to samo w 1317/1319 i 2468/2470; ramki obu w tych samych taktach (`N 971 F frame players=3`, `N 974 V p0=271,272 p1=273,274`, i 1919 / 1922); 22 zdarzenia z argumentem 0 zatrzymane w widoku nadawcy (`kept0=22`), 28 przetrasowań do innego widoku, `conflicts=0`; linie `V` identyczne u A i B | `views_t2.txt` (wyciąg), `coop_t2_rec_exec.txt` (A), `coop_t2-c_rec_exec.txt` (B) w `tools\out\coop\wp31a\` |
| **Powtórka = nagranie** | `r1`: A `co play t2 r1`, B `co play t2-c r1` (`-ClientPlay`), 2 600 taktów | **PASS** — u obu `misX=0/114 misR=0`, linie `V` / `F` równe nagraniu; werdykty `-Strict`: powtórka A ↔ B light 2 750 / `core` 2 749; nagranie ↔ powtórka u A 2 745 / 2 744, u B 2 751 / 2 750 | `pair_20261130_233326_t2_r1.txt`, `verdict_20261130_233550_t2_Ar1-Bt2-c-r1.txt`, `verdict_20261130_233552_t2_Arec-Ar1.txt`, `verdict_20261130_233554_t2-c_Brec-Br1.txt` |
| **A2.1** (regresja) | `-Pair -Session n1v -Tag i31 -SessionB n1v-c31 -LoadSlot Continue`, gospodarz powtarza N1, 2 200 taktów | **PASS** — 0 różnic w lockstepie, werdykt `-Strict` A ↔ B: light i `core` w 2 351 taktach; **powtórka ↔ pierwotne nagranie N1** (`n1v` rec): `all`, `humans`, `holdrand`, `logic`, `n`, `ctr`, light równe w 2 351 taktach, 3 008 losowań; X 150 / 150; R różne w 2 liniach — tylko `rt=` (3 → 1) przy dwóch ramkach (takty 1085, 1167): wolnego bohatera zaznacza teraz tłumacz gracza, nie świata (§2.3); zaznaczenie po (`sel=157`) i zdarzenia słuchaczy (`ev=8/8/2136F5A5`) równe; 4 gesty rozpoznane na tłumaczu gracza; `core` równy też przebiegowi WP-INT-1 (`i21`) w 2 351 taktach | `pair_20261130_232813_n1v_i31.txt`, `verdict_20261130_233032_n1v_Ai31-Bn1v-c31-rec.txt`, `verdict_20261130_233045_n1v_Arec-Ai31.txt`, `verdict_20261130_234155_n1v_Ai21-Ai31.txt` |

Przebiegi pośrednie (wcześniejsze budowy, zastąpione): `pair_20261130_230730_t2_play.txt` (akcje — awaria, §7 pkt 1),
`pair_20261130_231242_t2_play.txt` / `231545_t2_r1` i ich werdykty (PASS, budowa `A67A3FB7…` bez §2.3–§2.4),
`pair_20261130_231834_n1v_i31.txt` (ramka N1, §2.4), `pair_20261130_232349_n1v_i31.txt` (R1 do świata, §2.3).

## 5. A0.1
**A0.1 PASS na obu budowach** (`a01.ps1` = skrypt WP-INT-1 ze znacznikami `a01off31a` / `a01on31a`, wynik `a01_final.txt`). OFF
`6E5C9E21…`: `-Smoke` PASS (A 528, B 553 takty, `smoke_20261130_233636.txt`), powtórka `m1` ↔ `A/busy` `-Strict` PASS — `all`,
`humans`, `holdrand`, `logic`, `n`, `ctr` i zrzuty elementów równe w 1 631 taktach, 2 121 losowań i 2 228 rozkazów
(`verdict_20261130_233914_m1_Abusy-Ba01off31a.txt`); w logu przebiegu (`run_20261130_233737_B.log`) 0 linii `Coop:`, w mapie OFF
0 symboli `@Coop@@`. ON `1935D754…` z `Enabled=0`: `-Smoke` PASS (528 / 552, `smoke_20261130_233916.txt`), `m1` `-Strict` PASS
(`verdict_20261130_234200_m1_Abusy-Ba01on31a.txt`), w logu (`run_20261130_234017_B.log`) jedna linia „co-op OFF … no co-op hook”,
0 `[ERROR]`. Lustra A i B mają na końcu ON `1935D754…` z `coop_A.ini` / `coop_B.ini`. Zrzuty elementów co takt z powtórek A0.1
(2 × 44 MB, niecytowane) skasowane po jawnej liście (`deleted_dumps.txt`).

## 6. Pliki gracza
`user_files_before.txt` = `user_files_after.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt` (23 pliki: `winmm.dll`,
INI, log, `DATA\Savegame`, `Campaign.bck` … — **bez zmian**); w katalogu gry nie ma `Data\Savegame_coop`; `hd\` nieużywany.
`tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie
commitowane, nic nie pobierane; na końcu żaden `Game.exe` (instancje kończone po PID przez laboratorium).

## 7. Co nie wyszło, ograniczenia
1. **Akcja uzbrajana klawiszem przez zdalnego gracza wywraca rysowanie** [Z]: pierwszy przebieg scenariusza
   (`pair_20261130_230730_t2_play.txt`) — `co act 0` u obu w takcie 573 / 574, awaria u gospodarza w takcie 581
   (`ACCESS_VIOLATION` odczyt `0x4` w `0x004D9844`: funkcja podglądu akcji `0x004D9700(E, …, 0)` z kursora `0x004CC731`, trzeci
   argument 0, typ podglądu z obiektu) i u klienta w 584 (`0x0045007C`, `this` = 0 — rysowanie HUD). Przyczyna [K, częściowo
   N]: stan uzbrojonej akcji to pola F `+0x471A..+0x4720` **i** obiekt `[E+0x4724]` — element (`0x004B4020`, vtable
   `0x00678758`, baza RHElement `0x004B1EB0`/`0x00462010`, 0x15C B, pod-obiekt klasy `0x00678B54` = liczniki id elementów i
   siatki) robiony **raz** przez konstruktor silnika (`0x004BF168`) i zapisywany (`0x004C4CB3`); jego stan (typ `+0xB0`
   ustawiany `0x004B2390`, lista celów `+0x138..+0x140`) jest wspólny, a pola F — na gracza; do tego kod 21 woła z tłumacza panel
   HUD `0x005D9A20` (lokalny HUD zmieniany cudzym poleceniem). Wybór na WP-31b / WP-32: obiekt na gracza (koszt: id elementów),
   zamiana stanu obiektu przy widoku albo plan B (cel liczony u nadawcy). Uwaga dla nich: klik z uzbrojoną akcją czyta
   `+0x471C / +0x4720` i obiekt, które w M2 liczyło rysowanie spod lokalnego wskaźnika — kanał LOKALNE → SYMULACJA [N].
2. **Reguła R1 planu wymagała doprecyzowania** (§2.3) — bez tego wolny bohater zaznaczony własną ramką gracza zostawał niczyj,
   a 22(pc) bohatera niczyjego na sumie odznaczyłby wszystkich.
3. **Rysowanie zmienia F, które czyta następne polecenie** (§2.4): ramka (`+0x72..+0x74`) — zrobione. WP-11a widział „tylko
   odczyt” ramki w swoich scenariuszach; `0x004D0400` pisze ją jednak przy walce i przy wielkości ramki. Inne miejsca
   rysowania, które piszą F (najechanie `0x004DD410..0x004DDF00`: `+0x471A`, `+0xC4..`, `+0xD4`), w N1 / F2 nie zmieniły
   wyniku polecenia [N dla akcji].
4. **Po wczytaniu nikt nie trzyma bohaterów** (§2.1): po każdym SYNC-u (także resync w środku gry) gracze zaznaczają swoich od
   nowa — tabela blokad w `SYNC_GO` (WP-32) ma ich przywrócić. Wczytanie gry z menu u gospodarza (bez SYNC-u) — tak samo.
5. Obiekty tłumacza zawsze dla czterech graczy (nie według składu epoki) — proste i ten sam stan wszędzie; ukryte kopie
   zdarzeń R2 / R3 idą też do tłumaczy graczy nieobecnych (bez skutku dla symulacji).
6. Scenariusz uruchamia polecenia przez `co …` co ~0,5 s (sprawdzanie taktu przez laboratorium): pierwsze kroki (takty 30–70)
   poszły razem w takcie ~120 — kolejność zachowana, to nie wpływa na wynik (nagranie i powtórka mają te same ramki).
7. Gestów (pociągnięć) w scenariuszu dwóch graczy nie ma — na F2 bez walki; przez widok gracza przechodzą w N1 (A2.1:
   4 rozpoznane, wyniki równe nagraniu).

## 8. Dla WP-31b i WP-32
1. **API**: `View::Scope(E, widok)` (0..3, `kWorld`, `kLive`, `kNobody`), `View::HolderOf(E, bohater)`, `View::Held(p, …)`,
   `View::Current()`; każde nowe miejsce, które zapisuje grę, liczy hasz pełny albo uruchamia logikę poza etapami 400–990 —
   w `Scope(kWorld)` (wzór: `coop_sync`, `coop_hash`). Węzłów listy nie alokować i nie zwalniać poza `coop_view`.
2. **WP-32 (blokady)**: filtr `0x00493A80` / `0x004C7F50` wpiąć tak, żeby w widoku gracza p odrzucał bohatera trzymanego
   przez innego (`HolderOf`); dziś zamiast filtra jest sprzątanie po fakcie (`conflicts=`, wpis „the lock filter: WP-32”).
   Tabela blokad = właściciele z `coop_view` — do `SYNC_GO` (16 zarezerwowanych bajtów; nowa wersja protokołu, 4 → 5) i
   `PlayersReset` z niej zamiast „wszyscy niczyi”. Przerywnik (28 / 29): kod 28 w takcie odznacza sumę — po takcie gracze
   tracą bohaterów; 15(pc) z kodu 29 idzie dziś do widoku niczyich — trzeba je trasować do poprzedniego właściciela.
   Akcje „cała drużyna” (kody 1, 3, 4, 10 z argumentem 0) dalej chodzą po całej drużynie.
3. **WP-31b**: akcje uzbrajane (§7 pkt 1) i HUD przy cudzym poleceniu (kod 21 → panel `0x005D9A20`; 13–16 / 18 w RHGame);
   kamera lokalna przy cudzych poleceniach — dziś polecenie zdalne nie rusza kamery (jak w WP-10a), rozkaz kamery w poleceniu
   [N]; okno w środku polecenia — F fazy jest odkładane (`dialogF=`), w dwóch instancjach [N].
4. Między taktami silnik ma zaznaczenie **gracza lokalnego** — HUD i rysowanie pokazują jego bohaterów; bohaterów innego
   gracza jako zaznaczonych nie widać (znacznik z nazwą — po G2, §5.3).
5. Hasz: zaznaczenie w haszu pełnym to suma (zapis, H0 i hasz po takcie zawsze w widoku świata), F maskowane jak dotąd —
   gra jednego gracza ma ten sam hasz co przed pakietem: N1 tej budowy ↔ N1 WP-INT-1 (`i21`) — light i **`core` równe w 2 351
   taktach** (`verdict_20261130_234155_n1v_Ai21-Ai31.txt`); odniesienia WP-INT-1 zostają ważne.
6. Narzędzia: `-PairScenario` + `-ClientPlay` = nagranie dwóch graczy i jego powtórka; linie `V` w dziennikach wykonania (i
   `co views`) pokazują właścicieli; `tools\coop_scn\f2_two.pscn` jako wzór scenariusza (A3.1 potrzebuje dłuższego, z
   blokadami).
