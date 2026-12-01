# WP-31b — Akcje uzbrajane przez każdego gracza, kamera lokalna, RHGame, okno w poleceniu, cel spod kursora (2026-12-01)

Pakiet toru gry z `docs\COOP_PLAN.md` 2.4 §8.2 (M3). Najpierw awaria z WP-31a (akcja uzbrojona klawiszem przez zdalnego gracza
wywracała rysowanie u obu), potem reszta zakresu WP-31b. Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki:
`tools\out\coop\lab\` i `tools\out\coop\wp31b\` (niżej same nazwy plików). Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik.** Obaj gracze uzbrajają akcje klawiszem w tych samych taktach i używają ich (rzut kamieniem Stuteleya na punkt, akcja
Merlina na dwa kliknięcia na bohatera — także na bohatera gospodarza —, łuk Robina w człowieka przy chacie, pociągnięcia, anulowanie
prawym, ponowne uzbrojenia): **bez awarii, 2 609 taktów, hasz lekki i `core` haszu pełnego równe w każdym takcie** (PASS),
**powtórka = nagranie** u obu (X 68 / 68, R 0 różnic, hasze równe), **f2_two** (regresja WP-31a) PASS, **A2.1** PASS (powtórka N1
równa pierwotnemu nagraniu jak w WP-31a), **A3.3** PASS (F1, klient-widz w 1600 × 900 z własną kamerą: hasze równe w 2 344
taktach, ślad kamery klienta = tylko jego skrypt), **A0.1** PASS na obu budowach. Pasek paneli HUD dalej pokazuje panele bohaterów
drugiego gracza (§7 pkt 1) — świadomie nie ruszony (pomijanie uchwytów RHGame rozjechałoby symulację, §4.2).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_view.cpp` | blob F gracza + **typ obiektu uzbrojonej akcji** `[[E+0x4724]+0xB0]` (80 → 84 B): każdy gracz, świat i widok żywy mają swój typ, przełączany z widokiem; `co views` pokazuje `act=p0:<+0x471A>/<typ>/<+0x4D85>,…` |
| `src\coop\coop_cmd.cpp`, `.h` | `ClickPreview` (podgląd akcji przed kliknięciem w poleceniu); `FramePreviews` („klatka” podglądu każdego gracza z uzbrojoną akcją na początku fazy poleceń); haki `0x004DD410` (najechanie) i `0x004C9DA0` (celowanie trybu akcji) — ich wywołanie z rysowania w trybie akcji pominięte; wyrównanie żywego tłumacza przy zmianie gracza lokalnego; rozpoznanie ruchu kamery w poleceniu (środkowanie kodem 19 / inny); liczniki w `co session` (`previews= framePreviews= liveHoversSkipped= camCentred= camOther= localChanges=`); `Cmd::GameObject()`, `SetClickPreview()` |
| `src\coop\coop_det.cpp`, `.h` | **hak `operator new` `0x006428B5`: każdy nowy blok gry wyzerowany** (`co det` … `newZeroed=`); w migawce pól ulotnych (700 → 400) **„celowanie” bohaterów (PC)**: `S+0xD8..0xDB`, `S+0x184..0x189`, `+0x13C`, `+0x148` (`aim:` w `co det`) |
| `src\coop\coop_proto_cmd.h`, `coop_valid.h` | flaga polecenia **`F_STILL` (0x10)**: zdarzenie przycisku (kat. 1 podtyp 3) wzięte, gdy wskaźnik nadawcy stał (`+0x9C` żywego tłumacza > 1); walidacja: tylko przy kat. 1 kodzie 3 |
| `src\coop\coop_test.cpp` | `co acts` (akcje drużyny: id slotów, przyciski panelu, `[panel+0xCA9]`, `[pc+0x500]`, tryby kursora tłumaczy), `co preview on|off`; w dzienniku wykonania `pv=` w liniach R (podgląd w poleceniu: werdykt) i **linie `N T K cam=x,y`** (ślad kamery lokalnej po takcie, gdy się zmieniła) |
| `src\coop\coop_trap.cpp` | pole pułapki `O+off` = obiekt uzbrojonej akcji `[E+0x4724]` (narzędzie tego pakietu) |
| `tools\coop_lab.ps1` | w `.pscn` także `T host|client shot NAZWA` (klatka do `<lustro>\tools\out\harness\NAZWA.bmp`) |
| `tools\coop_scn\f2_act.pscn` (nowy) | scenariusz dwóch graczy z akcjami (§5); `f2_act_probe.pscn`, `f2_bow.pscn` — próby celowane |
| `tools\testcfg\coop_B_1600.ini` (nowy, **poza listą plików pakietu**) | klient B w 1600 × 900 (A3.3); po próbie lustro B ma z powrotem `coop_B.ini` |

Budowy (`tools\out\coop\wp31b\build.ps1`, linia z §8.1, 0 ostrzeżeń): ON `tools\out\coop\build` — końcowa **`094D2FECE2DA8469`**
(1 342 976 B; wszystkie pomiary §6–§8 poza próbami celowanymi §3); OFF `tools\out\coop\build_off` — **`6E5C9E21C33EB790`** (886 784 B),
bajt w bajt ta z WP-31a / WP-INT-1 (żadne źródło budowy OFF się nie zmieniło). Pomocnicze (nieśledzone, `tools\out\coop\wp31b\`):
`build.ps1`, `a01.ps1`, `userfiles.ps1` (kopie z WP-31a), `cendiff31b.py` (spis haszu pełnego A ↔ B).

## 2. Awaria z WP-31a: przyczyna i naprawa [K + Z]

1. **Gospodarz, `0x004D9844`** (odczyt `[0+4]`): podgląd akcji `0x004D9700(E, punkt, wyj, cel)` przełącza się na **typie obiektu
   `[[E+0x4724]+0xB0]`** (tablica `0x004DA2BC`; typ 5 = cel-element, czyta `[cel+4]`). Typ pisze uchwyt kodu 22 `0x004DCFD0` według
   id uzbrajanej akcji (`0x004DD2E3..0x004DD356`: id 1 → 5, 4 → 7, 5 → 6, 11 → 4, 15 → 2, 17 → 9, 19 → 0xB; id 6 / 7 → akcja na dwa
   kliknięcia `+0x4D85`), a kursor `0x004CC100` typ 1. Obiekt jest jeden (konstruktor silnika `0x004BF168`), a tryb kursora (`+0xA2`
   tłumacza) i F — na gracza: klient uzbroił łuk (id 1 → typ 5), gospodarz rzut (id 17); najechanie gospodarza w jego trybie 17
   wołało podgląd z celem 0 przy typie 5 klienta. **Naprawa:** typ obiektu jest częścią F gracza (`coop_view`, +4 B bloba) —
   przełączany razem z widokiem; widok żywy ma typ gracza lokalnego. Reszta obiektu (lista celów `+0x138`, łuk) to wynik podglądu,
   liczony od nowa przy każdym wywołaniu (`0x004D9785..0x004D97D7`); pułapki [Z]: w takcie obiekt czyta tylko uchwyt 22 i hasz
   (`O+B0`, `O+13C`, `O+140`, `O+10C`, `O+110` — `coop_a1-c_t1_trap.txt`, `coop_a2-c_t3_trap.txt` w lustrze B).
2. **Klient, `0x0045007C`** (`this` = 0 w `0x00493B40`, `[pc+0x258]`): to skutek końca sesji, nie samej akcji — klient po utracie
   gospodarza grał dalej jako **gracz 0** własnej epoki; widok żywy przeszedł na zaznaczenie gracza 0 (Stuteley), a żywy tłumacz
   miał dalej tryb 1 (łuk) gracza 1 — gałąź trybu 1 najechania woła `vtbl[0x16C]` pierwszego zaznaczonego, a Stuteley nie ma łuku.
   **Naprawa:** gdy zmienia się numer gracza lokalnego, żywy tłumacz wyrównuje się z obiektem tłumacza nowego gracza (`AlignLive`,
   linia logu i `N T L` w dzienniku).
3. `0x005D9A20(panel, slot)` (kod 21 w tłumaczu) to **czysty odczyt** przycisku panelu bohatera (`+0x348` / `+0x430` / `+0x518`,
   slot 2 przy `+0xCA8 == 0`) — bez skutku w HUD. Przyciski liczy symulacja (`0x005D9BC0` → `0x005D9EB0`: stan bohatera i sakiewka
   `[0x6C07FC]`, wprost albo przez zdarzenia 26 / 27 i RHGame), więc bramka kodu 21 jest ta sama na każdej maszynie [K + Z: `co acts`
   równe u A i B].

## 3. Kanały LOKALNE → SYMULACJA, które otworzyły akcje (§9 pkt 18) [Z]

Po naprawie awarii akcje rozjeżdżały symulację. Znalezione po kolei (hasz lekki, `core`, spis bajtów `SHERWOODFIX_COOP_DEEPCENSUS`,
pułapki DR0–DR3):

| # | Co | Dowód | Rozwiązanie |
|---|---|---|---|
| 1 | Werdykt podglądu `E+0x471A` czytają funkcje akcji trybów 4, 5, 11, 17, 19 (`0x004DF950`, `0x004DFB50`, `0x004DF7B0`, `0x004DFE70`, `0x004DFCF0`; z puszczenia `0x004DE290`, 5 i 11 też z wciśnięcia `0x004DDFB0`); liczy go rysowanie spod lokalnego wskaźnika i tylko gdy wskaźnik stał 2 przebiegi (`[[E+0x68]+0x9C] > 1`, licznik `0x00547280` w `Run`). Z F na gracza (WP-31a) akcja nigdy by nie zadziałała | [K] | **`ClickPreview`**: przed zdarzeniem przycisku gracza p w takim trybie — w jego widoku `+0x471A = 0`, najechanie `0x004DD410` w punkcie świata polecenia, `+0x9C` jego tłumacza z **`F_STILL`** nadawcy. Wynik `pv=` w liniach R (`f2_act`: 13 podglądów, 9 ważnych — rzuty `pv=1`) |
| 2 | **Celowanie z rysowania**: podgląd obraca i ustawia pierwszego zaznaczonego (`S+0xD8`, `S+0x184..0x189`, `+0x13C`, `+0x148`, w haszu pełnym `S+0xDA`) — tylko na maszynie jego gracza | `pr1` (stara budowa): rozjazd lekki w takcie 116 po uzbrojeniu (`272 face=1|0 anim=1/4/2|0/4/2`); `pr4` / `pr5`: `spr272+DA` | pola w migawce `coop_det` (700 → 400) dla PC |
| 3 | **Śmieci sterty w nowych obiektach**: strzała / kamień (`el+0x74` przez `0x005DF510`, sprite `+0xF8`, `+0xFC`, `+0x11C`, `+0x190`, `+0x1CC`), węzły toru strzału (`0x004B777F`), obiekt toru `0x00521210` (`+0x24`, `+0x28`, `+0x2C`, `+0x34`) — wskaźnik u jednego, `0x16` u drugiego; `core` różny przy równym lekkim | spisy `pr6` (takt 330) i `pr5 r1` (takt 286) | **`operator new` `0x006428B5` zeruje każdy blok** (`coop_det`); WP-INT-1 robił to punktowo dla sekwencji — teraz ogólnie. N1 i F2 bez akcji: `core` równy WP-31a (A2.1, f2_two) |
| 4 | **Najechanie i celowanie z rysowania w trybie akcji**: `0x004DD410` i zaraz po nim `0x004C9DA0` (`0x004D0A7B` / `0x004D0A82`, tylko tryby 1..19) działają na bohatera gracza lokalnego — z łukiem w człowieka poza zasięgiem bohater właściciela dostawał nowy ruch 30 taktów po kliknięciu (`+0x114` / `+0x140` — numery, które zużyły klatki) | `a1` / `a2` (rozjazd 604 / 605 → SYNC), `b1` (sam łuk: klik 160, rozjazd 190, `id=271 raw:6/9`, `+0x114 0x47A3|0x47A7`); pułapki: zapis w takcie (`0x004643A0`, `0x00464927`), żadnego zapisu poza nim | **wywołanie z rysowania pominięte w trybie akcji** (haki `0x004DD410`, `0x004C9DA0`; tryb 0 bez zmian) i **`FramePreviews`**: na początku każdej fazy poleceń dla każdego gracza z trybem ≠ 0, w jego widoku: najechanie + `0x004C9DA0` w punkcie jego ostatniego zdarzenia wskaźnika (punkt świata i blok widoku z polecenia), `+0x9C` = takty od jego ostatniego ruchu; kursor myszy (`0x005F14C0`, `[0x6C11E2]`, `[0x6C11EC]`) wraca do lokalnego; kamera nieruszana. `b2` (sam łuk): 600 taktów, `core` równy co takt |

Skutek dla gracza: podgląd akcji (łuk celownika, kursor, obrót bohatera) odświeża się raz na takt z opóźnieniem D taktów (wskaźnik z
poleceń), a nie co klatkę. Łuk w człowieka przy chacie (`f2_bow`, `f2_act`) nie strzela u żadnego z graczy — czy w grze
jednoosobowej strzeliłby [N] (cel cywilny / poza zasięgiem).

## 4. Pozostały zakres WP-31b

1. **Kamera lokalna przy cudzych poleceniach** [Z]: polecenie zdalne nie rusza kamery (jak w WP-10a); `coop_cmd` rozróżnia teraz
   środkowanie samego polecenia (kat. 2 kod 19 u słuchacza silnika → `0x004C8120`) od innego ruchu (rozkaz sekwencji, podążanie
   najechania `0x004D90B0`): linie `N T C player= seq= centring|other cam= kept|back`, liczniki `camCentred= camOther=`. Zachowanie
   bez zmian (oba lokalne: u nadawcy zostaje, gdzie indziej nie); skok z rozkazu wykonanego w poleceniu nie trafia do kamery sesji —
   w żadnym przebiegu nie wystąpił (`camOther=0`) [N]. Ślad kamery lokalnej: linie `K` (A3.3, §6).
2. **Słuchacz RHGame dla poleceń zdalnych** [K]: **zostaje u każdego, dla każdego gracza.** Uchwyty wyglądu zaznaczenia (13–16, 18:
   `0x00513520`, `0x00513620`, `0x005134C0`) dodają / zdejmują panel bohatera z paska `[pGame+0x196C]` (`0x0055E710` / `0x0055EB30`)
   i piszą **`[panel+0xCA9]`**, a to czyta symulacja: logika bohatera wybiera nim drogę aktualizacji panelu (`0x0049D7E8`, `0x0049D8F8`
   …: zdarzenie 26 / 27 przez tłumacza — uchwyt silnika 26 robi `E+0x471A = 0` — albo `0x005D9BC0` wprost) i skrypt (natywna przy
   `0x0057B980`). Pominięcie u nie-właściciela rozjechałoby symulację — poprawka planu (§10 R16, §3.2 tabela kontekstów).
3. **Okno w środku polecenia**: w `f2_act` żadne polecenie nie otworzyło okna (`dialogs` A 3 / B 1 — okna żywe, `inPhase=0`);
   mechanizm `OnDialog` (WP-10a) bez zmian, w dwóch instancjach [N] — A3.2.
4. **Cel pod kursorem z polecenia**: wariant główny §4.4 wystarcza — klik w akcji liczy cel ze swojego punktu świata (`ClickPreview`
   + lista rysowania z etapu 300); planu B (id celu w poleceniu) nie trzeba było.

## 5. Scenariusz `tools\coop_scn\f2_act.pscn`
F2, gospodarz (gracz 0) Stuteley: slot 0 = id 17 (rzut na punkt, tryb 17, typ 9); klient (gracz 1) Merlin: slot 1 = id 6 (akcja
na dwa kliknięcia, tryb 6) na Sly'a, potem Robin i jego łuk (slot 0, id 1, tryb 1, typ 5) w człowieka przy chacie (świat 1002, 3020);
uzbrojenie klawiszem w tych samych taktach (100, 540, 1100, 1500), kliknięcia akcji w tych samych taktach (200, 580, 1540 — w 1540
Merlin na **bohatera gospodarza**), pociągnięcia obu (900: na F2 nie ma walki, więc ramka — gest miecza tylko w walce, A2.1 / N1),
anulowanie prawym (1140), marsze, `co acts` / `co views`, klatki obu (`shot`, PNG `wp31b_f2act_host2.png`, `wp31b_f2act_client2.png`
w `tools\out\coop\wp31b\`).

## 6. Pomiary (budowa końcowa ON `094D2FEC…`)

Każdy start poprzedzony `Get-Process Game` (i strażnikiem `coop_lab.ps1`) — gry gracza nie było; tylko lustra A (gospodarz) / B
(klient) z własnym katalogiem roboczym, takt 40 ms, D = 3; sieć wyłącznie `127.0.0.1:28100` (`CHECK listen127: PASS`); hasz pełny
co takt (`SHERWOODFIX_COOP_DEEPEVERY=1`) u obu; instancje kończone po PID; cisza „no audio session” w każdym raporcie.

| Kryterium | Przebieg | Wynik | Dowód |
|---|---|---|---|
| **Akcje obu graczy, bez awarii, ≥ 2 000 taktów, lekki i `core` równe** | nagranie `a3` / `a3-c`, `-PairScenario f2_act`, 2 600 taktów | **PASS** — 68 poleceń obu wykonanych u obu, 0 różnic w lockstepie; `-Strict`: light w 2 752 taktach, `core` w 2 751 (co takt); typy akcji na gracza równe u A i B (`act=p0:1/9/0,p1:0/0/0`, tryby `p0:17,p1:6`, żywy A 17 / B 6) | `pair_20261201_005704_a3_play.txt`, `verdict_20261201_005936_a3_Arec-Ba3-c-rec.txt` |
| **Powtórka = nagranie** | `r1`: obaj odtwarzają swoje nagrania (`-ClientPlay`) | **PASS** — A ↔ B light 2 741 / `core` 2 740; nagranie ↔ powtórka u A 2 741 / 2 740, u B 2 746 / 2 745; X 68 / 68, R 0 różnic u obu | `pair_20261201_005937_a3_r1.txt`, `verdict_20261201_010207_a3_Ar1-Ba3-c-r1.txt`, `verdict_20261201_010209_a3_Arec-Ar1.txt`, `verdict_20261201_010211_a3-c_Brec-Br1.txt` |
| **Regresja f2_two** (WP-31a) | `t3` / `t3-c`, 2 600 taktów | **PASS** — light 2 748 / `core` 2 747; linie właścicieli `V` równe u A i B (17), ten sam przebieg co WP-31a poza jedną chwilą stanu pośredniego (inne takty wstrzyknięcia) | `pair_20261201_010236_t3_play.txt`, `verdict_20261201_010500_t3_Arec-Bt3-c-rec.txt` |
| **A2.1** (regresja) | gospodarz powtarza N1 (`i31b`), klient nagrywa, 2 200 taktów | **PASS** — A ↔ B light 2 341 / `core` 2 340; powtórka ↔ pierwotne nagranie N1: light równy w 2 341 taktach, X 150 / 150, R różne w 2 liniach (`rt=` przy dwóch ramkach, jak w WP-31a); `core` = przebieg WP-31a (`i31`) w 2 340 taktach (zerowanie `operator new` i nowe haki nie zmieniły gry bez akcji) | `pair_20261201_010521_n1v_i31b.txt`, `verdict_20261201_010727_n1v_Ai31b-Bn1v-c31b-rec.txt`, `verdict_20261201_010729_n1v_Arec-Ai31b.txt`, `verdict_20261201_010736_n1v_Ai31-Ai31b.txt` |
| **A3.3** (F1, klient-widz, inna rozdzielczość i kamera) | gospodarz powtarza N1 (`a33`, kamera z nagrania), klient **1600 × 900** (`coop_B_1600.ini`) tylko patrzy i sam przesuwa kamerę (`co cam` w taktach 406, 1010, 1603), 2 200 taktów | **PASS** — light i `core` równe w 2 344 taktach; 150 poleceń gospodarza wykonanych u klienta; **ślad kamery klienta** (`N T K`): 0 (384,0) → 407 (700,300) → 1012 (150,600) → 1606 (900,900) — wyłącznie jego skrypt; gospodarz 9 zmian (kamera nagrania); żadne polecenie nie ruszyło kamery (`C` brak) | `pair_20261201_010753_n1v_a33.txt`, `verdict_20261201_010957_n1v_Aa33-Ba33-c-rec.txt`, `coop_a33-c_rec_exec.txt` (B), `coop_n1v_a33_exec.txt` (A) |
| łuk sam (próba celowana §3 pkt 4) | `b2` / `b2-c`, `f2_bow`, 600 taktów | PASS (0 różnic, `core` co takt) | `pair_20261201_005521_b2_play.txt` |

Przebiegi pośrednie (wcześniejsze budowy, zastąpione): `pair_20261201_000902_pr1_play.txt` (pierwsza budowa: bez awarii, rozjazd po
uzbrojeniu → §3 pkt 2), `…001040_pr2`, `…001357_pr3`, `…001519_pr4`, `…001712_pr5`, `…001817` / `…0020xx_pr6`, `…002551_pr7`
(pułapki), `…002804_pr5_r1`, `…003221_pr8` (600 taktów PASS z rzutem), `…003510_a1_play` / `…003800_a1_d1` / `…004006_a1_t1`,
`…004350_a2_play` / `…004651_a2_d1` / `…004849_a2_t2` / `…005007_a2_t3`, `…005139_b1_play`, `…005310_b1_t1` (§3 pkt 3–4). Zrzuty
elementów i spisy tych przebiegów (482 MB) skasowane po jawnej liście (`deleted_dumps.txt`).

## 7. A0.1
**A0.1 PASS na obu budowach** (`a01.ps1` = skrypt WP-31a ze znacznikami `a01off31b` / `a01on31b`, wynik `a01_final.txt`). OFF
`6E5C9E21…` (bajt w bajt WP-31a): `-Smoke` PASS (A 531, B 547 taktów, `smoke_20261201_011015.txt`), powtórka `m1` ↔ `A/busy`
`-Strict` PASS — zrzuty elementów równe w 1 631 taktach (`verdict_20261201_011252_m1_Abusy-Ba01off31b.txt`); w logu przebiegu
(`run_20261201_011118_B.log`) 0 linii `Coop:`. ON `094D2FEC…` z `Enabled=0`: `-Smoke` PASS (528 / 554, `smoke_20261201_011253.txt`),
`m1` `-Strict` PASS (`verdict_20261201_011525_m1_Abusy-Ba01on31b.txt`), w logu (`run_20261201_011351_B.log`) jedna linia „co-op OFF …
no co-op hook”, 0 `[ERROR]` — nowe haki (`0x004DD410`, `0x004C9DA0`, `0x006428B5`) zakłada tylko `Coop::Install()`. Lustra A i B
mają na końcu ON `094D2FEC…` z `coop_A.ini` / `coop_B.ini`. Zrzuty co takt z powtórek A0.1 (2 pliki, 85 MB) skasowane po liście
(`deleted_dumps.txt`).

## 8. Pliki gracza
`user_files_before.txt` = `user_files_after.txt` (w `tools\out\coop\wp31b\`) = wzorzec `tools\out\coop\wp10b\user_files_after.txt`
(23 pliki: `winmm.dll`, INI, log, `DATA\Savegame`, `Campaign.bck` … — **bez zmian**); w katalogu gry nie ma `Data\Savegame_coop`;
`hd\` nieużywany. `tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1`
nieużywane; nic nie commitowane, nic nie pobierane; na końcu żaden `Game.exe` (instancje kończone po PID przez laboratorium).

## 9. Co nie wyszło, ograniczenia
1. **Pasek paneli HUD pokazuje panele bohaterów drugiego gracza** (obaj widzą cztery portrety, `strip=1` u wszystkich w `co acts`;
   zrzuty §5). Panel zdalnego gracza zmienia się więc u lokalnego (np. wciśnięty przycisk akcji z `0x0049D680`). Uchwytów RHGame
   pominąć nie wolno (§4 pkt 2); zostaje filtr samego wyświetlania w kontekście żywym (rysowanie i wejście HUD) — wektory paska
   `+0x04` / `+0x14` / `+0x24`, panel → bohater `[panel+0xE1C]`, indeks → bohater `0x0050F160`; układ (pozycje paneli) [N].
2. Podgląd akcji (kursor, łuk, obrót) ma w co-op opóźnienie D taktów i odświeża się raz na takt (§3 pkt 4) — świadomy koszt.
3. Gest miecza w scenariuszu dwóch graczy: na F2 nie ma walki (pociągnięcia działają jako ramka); gesty przez widok gracza — A2.1 / N1
   (gospodarz). Gest **klienta** w walce [N] → WP-33a (potrzebny poziom z walką dla obu).
4. Akcje sprawdzone: 17 (rzut), 6 (na dwa kliknięcia), 1 (łuk — bez celu w zasięgu). Pozostałe id (2, 4, 11, 13, 18, 20 …) [N] —
   ten sam mechanizm (typ w F, `ClickPreview`, `FramePreviews`); kolejne kanały wyjdą w haszu pełnym (A3.2).
5. Skok kamery z rozkazu wykonanego w poleceniu: rozpoznany (`camOther`), ale nie przenoszony do kamery sesji [N].

## 10. Dla WP-32 i testu LAN
1. **Protokół**: nowa flaga `F_STILL` (0x10) w `CmdEvent` — obie strony muszą mieć tę budowę (uzgodnienie i tak porównuje CRC
   `winmm.dll`). Zestaw dla laptopa trzeba złożyć z tej budowy.
2. Uzbrojona akcja = tryb kursora `+0xA2` tłumacza gracza (= id akcji) + F gracza z typem obiektu `[E+0x4724]` (`co views act=`,
   `co acts mode=`). Kliknięcie w trybach 4 / 5 / 11 / 17 / 19 dostaje podgląd w poleceniu (`pv=`). Każdy gracz z trybem ≠ 0 ma co
   takt „klatkę” podglądu ze swojego ostatniego zdarzenia wskaźnika; ruch myszy w trybie akcji idzie więc w ramkach jak dotąd.
3. Po zmianie numeru gracza lokalnego (odejście z sesji) żywy tłumacz idzie za nowym graczem; bohaterowie starego numeru zostają
   jego (blokady — WP-32, `SYNC_GO`).
4. `operator new` gry zeruje bloki we wszystkich budowach ON z włączonym co-op (nie przy `Enabled=0`) — jeśli LAN pokaże różnicę
   `core` w świeżych obiektach, to już nie śmieci sterty, tylko surowy wskaźnik albo kanał z rysowania (spis: `DEEPCENSUS` +
   `cendiff31b.py`; pułapki `O+off`, `H<n>+off`).
5. Dla WP-32: polecenia HUD (`HUD_PANEL_ACTION` dla trybów 6 / 7 / 16 upuszczonych na portret) — akcja 6 działa już kliknięciem w
   świat na dowolnego bohatera (także cudzego); filtr blokad nie może zabrać celu akcji (§5.3).
