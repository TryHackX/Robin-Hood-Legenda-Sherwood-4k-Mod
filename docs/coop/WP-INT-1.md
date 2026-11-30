# WP-INT-1 — integracja przed M3 (2026-11-30)

Pakiet WP-INT z `docs\COOP_PLAN.md` 2.4 (§8.2, „przed M3”) w torze gry: rozjazd na starcie misji SA, bajty niezainicjowane w HE,
pas HUD kanoniczny, reszta listy WP-INT. Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki:
`tools\out\coop\wpint\` (niżej same nazwy plików). Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik.** (1) **Przyczyna rozjazdu SA znaleziona i usunięta**: pole u16 `+0x90` elementu sekwencji (rozkaz elementu,
`[el+0x130]`, vtable `0x00679D88`) — 9 z 10 konstruktorów go nie ustawia, a sprawdzenie szyku dowódcy grupy (`0x004165E0`) je
czyta; śmieci sterty decydowały, czy żołnierz dostaje wiadomość `0x2D`. Akceptacja **PASS 3 / 3** (SYNC startu misji, ≥ 1 866
taktów bez różnicy). (2) HE: trzy miejsca wycięte z rdzenia — **PASS** (rdzeń i spis równe, §2, §5). (3) Pas HUD kanoniczny
w kontekstach symulacji, uzgodnienie bez twardego warunku pasa (**protokół sesji 4**) — pas 160 ↔ 80 równo **PASS**; przebieg
kontrolny nie rozjeżdża się, bo start SA nie dochodzi do dolnej krawędzi [N] (§3, §5). (4) Reszta listy: punkt fasady tła okna,
bez `FromPostInitialize`, komentarze, `co stat`, `coop_attack` **55 / 55** (§4). Regresja (A2.1, resync, zmiana poziomu, atak)
**PASS**, **A0.1 PASS** na obu budowach, pliki gracza bez zmian (§5, §6).

## 1. Rozjazd na starcie misji SA (zadanie 1)

### 1.1 Pomiar [Z]
- **Powtarzalność.** Para `-Pair -HostRec -LoadSlot SAStart -CloseDialog` (nowa opcja laboratorium: okno skryptu zamykane u
  każdej instancji osobno — klik, Enter, klik, jak sonda G0 i `syncrun` WP-22) z `SHERWOODFIX_COOP_KEEPSEED=1` (nowe: sesja
  testowa nie przestawia generatora, gra idzie z ziarnem epoki jak bez sesji). Rozjazd odtworzony co do bitu: takt 516,
  hasze lekkie `B3DDD605…` / `FF88EE2D…` — te same dwie wartości co w WP-22, tylko zamienione stronami. Bez `KEEPSEED` (ziarno
  `5EED1234`) gra idzie inaczej i rozjazdu nie było (`sas1`).
- **Rdzeń co takt** (`SHERWOODFIX_COOP_DEEPEVERY=1`): pierwszy różny takt **503** (poziom 504), hasz lekki dopiero od 516.
- **Dwie gałęzie, losowane w procesie.** Każdy proces kończy w jednej z dwóch gałęzi: **X** (rdzeń 506 `72A98163…`) albo **Y**
  (`B368AA5B…`); gałąź nie zależy od roli (gospodarz / klient) ani od ustawień przebiegu: 11 × X, 25 × Y w 36 procesach
  (`branches.txt`; 18 par: `sas2`–`sas6`, `dd1`–`dd4`, `st1`–`st3`, `mp1`–`mp3`, `fw1`–`fw3`) — w 7 z 18 par strony się rozjechały.
- **Co się różni w 503** (`census_sa503_sas4_AX_BY.txt`, spis haszu pełnego obu stron, gałąź X ↔ Y): lista zdarzeń SI żołnierza
  el152 — w Y w takcie poziomu 504 wiadomość `0x2D` odebrana (`(0, 0x2D)`) i odłożona (`(1, 3)`, `0x00410978` → kolejka
  `+0x178`, „zajęty”), w X tego zdarzenia nie ma (przychodzi w 512). Pułapka zapisu (`trapai`) na rozmiarze kolejki: zapis
  `0x00424328` z odbiorcy `0x00424BC0` → `0x00410620`.
- **Nadawca**: SI dowódcy grupy (el151) `0x0041A530`, wołane z kroku NPC `0x0048A980` co 8 taktów (`[E+0x4A94] & 7`): zapytanie
  wzroku `0x00551530` daje miejsca w szyku, potem dla każdego członka `0x004165E0` (pozycja członka) i `max(|dx|, |dy|) > 3.0`
  (`0x005FC700`, stała `[0x00677480]`) → wiadomość `0x2D`. Dziennik kroków (nowe: `SHERWOODFIX_COOP_CONTEST="steplog=T1-T2
  stepwatch=ID"`, plik `coop_<s>_<tag>_step.txt`): kolejność kroków NPC, wyniki wzroku i miejsca w szyku **równe** w X i Y; różna
  jest **pozycja członka el152** w 504: X (1382, 480) = koniec odcinka jego rozkazu, Y (1393, 502) = początek
  (`step_mp2_A.txt` / `_B.txt`, `step_fw3_B.txt` / `_A.txt`).
- **Dlaczego**: `0x004165E0` wybiera koniec albo początek odcinka po `cmp word [seq+0x90], 0`, gdzie `seq = [el+0x130]` —
  bieżący element sekwencji (rozkaz ruchu). Ten obiekt powstaje między taktami 498 i 499 (`fo=` zmienia się, vtable
  `0x00679D88`, `step_vt1_*.txt`), a jego `+0x90` w tym samym takcie: **0** w procesach Y, **36348 / 64656 / 39388** w procesach X
  (`step_fw3_B.txt`: `499 P el152 f90=36348`) — to, co sterta zostawiła w tym bloku.

### 1.2 Przyczyna [K + Z]
Element sekwencji `0x00679D88` ma **dziesięć konstruktorów** (`0x00588270`, `…310`, `…3A0`, `…460`, `…530`, `…5E0`, `…6B0`,
`…770`, `…830`, `…8D0`). `+0x90` (u16) ustawia tylko `0x00588770` (z argumentu), `+0x74` (u16) tylko `0x005885E0`; kopia
`0x005898C3` je przepisuje. Po pozostałych konstruktorach oba pola to śmieci sterty — a `+0x90` czyta logika (szyk grupy, wyżej).
W grze jednoosobowej to niewidoczne (los decyduje o jednej wiadomości), w co-op każda maszyna ma inną stertę (inne rysowanie,
okno, dźwięk), więc decyzja wypada różnie. **Hasz pełny to ukrywał**: WP-12 wyciął `+0x90` i `+0x74` (miejsca `0x005899B8`,
`0x00589A23`) jako „wskaźniki i śmieci” — różniły się między procesami i nie sprawdzono, czy ktoś je czyta.

Co to **nie** jest [Z]: okno skryptu (podejrzenie WP-22) — samo nie zmienia niczego w symulacji; zmienia tylko historię sterty.
Zrzuty `.data` `Game.exe` (nowe: `SHERWOODFIX_COOP_DATADUMP=T,..`) w 3 procesach X i 5 Y: **0 bajtów** różnych tylko między
gałęziami (`datasig.py`); zrzuty surowe el151–el153 (`branchsig.py`): też 0 (poza wskaźnikami); wątek dróg w tych taktach
bezczynny (stan 1). Zapisy `SAStart2` po oknie (3 przebiegi, `series_*_s2nd.txt`) nie rozstrzygają: po wczytaniu gra idzie z innym
ziarnem.

### 1.3 Poprawka [K]
`coop_det` (tylko budowa ON, przy włączonym co-op): haki `Coop::HookGame` na wszystkich 10 konstruktorach (prolog `6A FF 68 xx xx 66
00 64 A1 00 00 00 00` sprawdzany, `ret` 0 / 0xC / 0x14 / 0x1C / 0x20 / 0x24 wg `tools\fninfo.py`) — przed oryginałem `+0x74 = 0`,
`+0x90 = 0` (wartość świeżej pamięci; dwa konstruktory, które je ustawiają, robią to dalej). Licznik w `co det` (`seqZeroed=`),
linia w logu „+0x74 / +0x90 0 before their constructors (WP-INT-1)”. `coop_hash`: wycięcia `0x005899B8` i `0x00589A23` **usunięte**
— rdzeń znowu widzi oba pola.

### 1.4 Akceptacja
| Próba | Wynik | Dowód |
|---|---|---|
| **3 × SYNC startu misji** (`syncrun.ps1 -First SAStart -CloseFirst -Steps wait:1500`, bez sesji testowej, ziarno gry; okno skryptu zamykane u każdego osobno, gospodarz czeka na klienta ~3,3 s w takcie 20 jak w WP-22) | **PASS 3 / 3** — epoka 1 bez resyncu u obu, 0 różnych haszy (lekki co takt, `core` co 25), `coreOnly=0`: 1 866 / 1 867 / 1 868 taktów (gospodarz), 1 868 / 1 870 / 1 871 (klient); „no audio session” u obu | `accept_sastart_20261130_220257.txt`, `syncrun_20261130_220258_sastart1.txt`, `…_220455_sastart2.txt`, `syncrun_*_sastart3.txt` |
| Rdzeń co takt, dwie pary `-Pair` (`fx1`, `fx2`, `DEEPEVERY=1`, `KEEPSEED`) | **PASS** — 843 i 844 takty, `core` równy w każdym; `f90=0` u obu | `series_20261130_220013_fx.txt`, `step_fx2_*.txt` |

## 2. Bajty niezainicjowane w HE (zadanie 2)
Wycięte w `coop_hash` (`kSiteCuts`) dokładnie bajty ze spisu WP-22 (`census_he_diff.txt`):
- `{ 0x0056DF86, 14, 16 }` — u16 `+0x0E` 16-bajtowego bloku {Vec2, wskaźnik, ..} zapisywanego w `0x0056DF81` (`+0x08` było już
  wycięte); ten sam układ co blok `0x0048B939`, którego `+0x0E` WP-12b wyciął jako śmieci bez czytelnika;
- `{ 0x00521864, 0, 1 }`, `{ 0x00521AB5, 0, 1 }` — bajt `[obj+0x38]` obiektów klasy `0x00678B54` (i podobiektów). [K] Jedynym
  czytelnikiem jest getter `0x005222E0`, który **przed odczytem zawsze go przelicza** z taktu silnika i `[obj+0x14]` (100 / 0 /
  procent) — to pamięć podręczna, śmieci w niej nie docierają do logiki.

Akceptacja: §5 (wiersz „HE”). **Zmiana `core`**: miejsca `0x0056DF86` i `0x00521864` są też w SA i innych poziomach (128 i 254
bloki w spisie SA), a wycięcia §1.3 zniknęły — więc `core` każdego poziomu jest inny niż w budowach do WP-22. Odniesienia
laboratorium z rdzeniem starej maski: pliki `coop_*_deep.txt` i `_ls.txt` z G0 / WP-21 / WP-22 w `coopmirror\A|B\tools\out\harness`
(m.in. `g1a`, `g2a`, `g3a`, `g4a/b`, `l1a`, `h21`, `h22`) — porównywać tylko z budowami sprzed WP-INT-1. Nowe odniesienie N1 z nową
maską: §5 wiersz A2.1 (`coop_n1v_i21_*` w A, `coop_n1v-ci_rec_*` w B). Zestaw partnera (WP-14) ma własny DLL i własne wzorce — bez
zmian.

## 3. Pas HUD kanoniczny (zadanie 3)
- **`widescreen_patch.cpp`** (tylko `#if SHERWOODFIX_COOP`): `SetCoopSimBand(bool sim)` — w kontekście symulacji sześć
  przycięć kamery (`fsub [g_cameraStrip]`: `0x4C808C`, `0x4C80B5`, `0x4CED05`, `0x4CED62`, `0x575A11`, `0x575A58`) i
  `EnforceSafeCameraBounds` (haki `0x004C0340`, `0x005758D0`, `0x004DB7F0`) biorą **80** (stała gry `0x00677598`); wartość lokalna
  (`80 × UIScale` przy `FullHeightView`, 0 bez niej) wraca po fazie. `OnGameTick` w fazie jej nie nadpisuje; `CameraStrip()`
  (rysowanie, `view_zoom`) daje zawsze lokalną. Budowa OFF: kod bez zmian (§6).
- **`coop.cpp`**: `ContextScope` przy każdej zmianie kontekstu woła `SetCoopSimBand(ctx != Live)`; test:
  `SHERWOODFIX_COOP_LOCALBAND=1` = pas lokalny jak przed WP-INT-1 (przebieg kontrolny).
- **Uzgodnienie**: twardy warunek pasu w `HELLO` usunięty (`coop_session.cpp`), pas wypadł z `IdentityDigest`
  (`coop_valid.h`), pola `+113..+116` zostają w `HELLO` do logu; **`kSessionProto` = 4** (semantyka uzgodnienia inna; układ `HELLO`
  jak w 2 / 3). `coop_attack`: przypadek `helloBand` oczekuje teraz `WELCOME`; `coop_lab.ps1 -Handshake`: przypadek `band` też.
- Dowód: §5 (wiersze „pas 160 ↔ 80”, „kontrola”, „uzgodnienie”).

## 4. Reszta listy WP-INT
| Punkt | Stan |
|---|---|
| Punkt fasady „tło okna w fazie” (§4.1 poz. 39, R22) | **zrobione**: `Coop::OnBackdrop(bool)` (`coop.h` część 1; OFF — pusta funkcja), wołane w `timing.cpp` wokół `RenderFrame(0, 0)` tła okna (powrót `0x0053B6D2`); `coop.cpp` kieruje je do właściciela `OnDialog` (`coop_cmd`) ze znacznikiem `kBackdropDialog` — tło okna otwartego w fazie rysuje się w `Live`, obserwatorzy (`det`, `trap`, `view`, `cam`, `barrier`, `contest`) odkładają swoją część fazy jak przy pętli okna; w logu „a dialog's backdrop drawn inside the tick phase … in the live context (WP-INT-1)”, w dzienniku wykonania `D backdrop-in / -out` |
| Martwe `FromPostInitialize` | **usunięte** z `coop_cmd.cpp` (i `kRetPostInitialize`); licznik `postInit=` w `co session` zostaje (0) |
| Komentarze nieaktualne | `coop.cpp` (kolejność instalacji — jak w kodzie), `coop_session.h` (`Shutdown` przy wyjściu gry — jest od WP-21c), `coop_valid.h` / `coop_session.cpp` (pas HUD); `coop.h` przy `ClaimDialog` był już poprawiony |
| `co stat` | **dopisane**: `level=` (takt poziomu z `coop_cmd`), `epoch=`, `etick=` (następny takt epoki; `-0` poza epoką) — `Session::EpochTick` |
| `coop_attack` dla protokołu 3 | **przebudowany** (`tools\out\coop\ut_net`, z `coop_valid.h` protokołu 4), dostosowany do SYNC-u przy dołączeniu (WP-22) i uruchomiony: **55 / 55** — §5 |
| Zrobione wcześniej (sprawdzone) | `kMaxStages` 32 (WP-13), priorytety w `coop_tick.h` (WP-21a), `InputDelay` 1..15 (WP-21a), tablica obserwatorów okna 16 (G0), `coop_test` nie pisze `holdrand` (WP-11a), `Shutdown` w `Hook_ExitProcess` (WP-21c) |
| Poza zakresem (M3 / M4) | `HdBaseFolder` w czterech plikach HD i nagłówki z WP-01a §4 (pliki HD, nie dotyczą symulacji — do pakietu HD / WP-50); zamykanie okien `0x0053BBE0` przy SYNC (WP-41); `PARK` z trzema graczami, powrót z żetonem (WP-43); tabela blokad w `SYNC_GO` (WP-32); punkt w `watchdog.cpp` dla tła bez fokusu (WP-40) |

## 5. Pomiary zadań 2–4 i regresja
Budowa ON `tools\out\coop\build` — końcowa `64D55792FFDBD69D` (1 324 544 B, 0 ostrzeżeń); wszystko niżej na niej. Każdy start
poprzedzony `Get-Process Game` (`Get-ForeignGame` w skryptach) — gra gracza nie działała ani razu; tylko lustra A / B z własnym
katalogiem roboczym; sieć wyłącznie `127.0.0.1:28100` („listening: 127.0.0.1:28100” w każdym raporcie); cisza: „no audio session”
u obu w każdym przebiegu; instancje kończone `quit` / po PID, na końcu żaden `Game.exe`. Zbiorczo: `checks_20261130_220914.txt`,
`checks_20261130_222618.txt`.

| Próba | Wynik | Dowód |
|---|---|---|
| **HE** (zadanie 2): `syncrun -First YHE -Steps wait:500,census:he` | **PASS** — epoka 833 / 836 taktów, `core` wmieszany 34 razy u każdego, 0 różnic, `coreOnly=0` (w WP-22: różny w każdym takcie z `core`); spis haszu pełnego obu w takcie poziomu 776: **348 573 bloki, 0 różnych** | `syncrun_20261130_220915_he.txt`, `census_he_int_diff.txt` |
| **Pas 160 ↔ 80** (zadanie 3): B z `coop_B_band160.ini` (2560 × 1440, `UIScale=2` w mocy 2, `FullHeightView=1`), A 1280 × 720 / 80; start SA przez SYNC | **PASS** — `HELLO` B „HUD band 160, 2560x1440” przyjęty (protokół 4), 725 / 728 taktów, 0 różnic, `core` 29 / 30 razy równy | `syncrun_20261130_221025_band.txt` (+ `_A.log`: linia HELLO) |
| Kontrola: to samo z `SHERWOODFIX_COOP_LOCALBAND=1` u obu | 0 różnic — **start SA nie dochodzi do dolnej krawędzi** (kamera sesji kończy przelot w 545, 2186, przycięcie pasem nie działa przy żadnym pasie), więc ta próba nie pokazuje rozjazdu bez poprawki [N: scenariusz z kamerą sesji przy dolnej krawędzi nie znaleziony] | `syncrun_20261130_221139_bandctl.txt` |
| **Uzgodnienie** (`-Handshake -Cases base,band,code`) | **PASS** — `base` WELCOME, `band` (2560 × 1440, `UIScale=2`) **WELCOME**, `code` REJECT 3 z powodem u obu; pliki lustra B przywrócone (SHA-256 równe) | `tools\out\coop\lab\handshake_20261130_221255.txt` |
| **A2.1** (`-Pair -Session n1v -Tag i21 -LoadSlot Continue`, gospodarz powtarza N1, `DEEPEVERY=1`, `-Verdict -Strict`) | **PASS** — x = 150 poleceń, `misX=0 misR=0`; `all`, `humans`, `holdrand`, `logic`, `n`, `ctr`, `light` równe w 2 358 taktach, `core` w 2 357; menu pauzy klienta kliknięte (nowe w `-Pair`) | `tools\out\coop\lab\pair_20261130_221413_n1v_i21.txt`, `verdict_20261130_221620_n1v_Ai21-Bn1v-ci-rec.txt` |
| **Resync w miejscu** (`syncrun -First SP1 -Steps resync`) | **PASS** — SYNC 205 ms (gospodarz) / 122 ms (klient), widoki bez zmian, 250 taktów potem 0 różnic | `syncrun_20261130_221621_resync.txt` |
| **SYNC na inny poziom** (`-Steps load:YHC`) | **PASS** — nowy `RHGame` u obu, 1 155 / 1 150 ms, 250 taktów potem 0 różnic | `syncrun_20261130_221718_level.txt` |
| **Atak A2.5** (`-Pair -Attack all`, `coop_attack` protokołu 4) | pierwsze uruchomienie **FAIL** (`attack_20261130_221816.txt`): od WP-22 dołączenie w trakcie epoki to SYNC, którego narzędzie nie obsługiwało (tabela długości z protokołu 2, brak `SYNC_BEGIN` i pliku) — ramki nie płynęły, miejsce zostawało zajęte. Narzędzie poprawione (§7: odmowa SYNC-u `RS_FILE` dwa razy → `PARK` z numerem epoki; numer epoki niesiony między przypadkami); potem **PASS 55 / 55** (w tym `helloBand` → WELCOME) | `tools\out\coop\lab\attack_20261130_222620.txt`, `pair_20261130_222620_atk_x.txt` |

## 6. A0.1 i pliki gracza
**A0.1 PASS na obu budowach** (`a01.ps1` = skrypt WP-22 ze znacznikami `a01offint` / `a01onint`, wynik `a01_final.txt`).
OFF `tools\out\coop\build_off` `6E5C9E21C33EB790` (886 784 B; przelinkowana po zmianie `timing.cpp` — §8 pkt 5): `-Smoke` PASS
(A 527, B 555 taktów, `smoke_20261130_222826.txt`), powtórka `m1` ↔ `A/busy` `-Strict` PASS — `all`, `humans`, `holdrand`, `logic`,
`n`, `ctr` równe w 1 631 taktach, 2 121 losowań i 2 228 rozkazów równych (`verdict_20261130_223108_m1_Abusy-Ba01offint.txt`); w logu
przebiegu (`run_20261130_222928_B.log`) 0 linii `Coop:`. ON `64D55792FFDBD69D` z `Enabled=0`: `-Smoke` PASS (528 / 552,
`smoke_20261130_223110.txt`), `m1` `-Strict` PASS (`verdict_20261130_223353_m1_Abusy-Ba01onint.txt`), w logu
(`run_20261130_223214_B.log`) jedna linia „co-op OFF … no co-op hook”, 0 `[ERROR]`. Lustra A i B mają na końcu ON `64D55792…` z
`coop_A.ini` / `coop_B.ini` (INI pasa 160 tylko na czas dwóch prób, potem z powrotem).

Pliki gracza: `user_files_before.txt` = `user_files_after.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt` (23 pliki,
**bez zmian**); w katalogu gry nie ma `Data\Savegame_coop`; `hd\` nieużywany. `tools\deploy.ps1`, `src\build` (poza MinHookiem z
`src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie commitowane, nic nie pobierane; na końcu żaden `Game.exe`.
Zrzuty diagnostyczne sesji SA (elementy co takt, spisy, zrzuty surowe i `.data`, 88 plików, 2,1 GB) i dwa spisy HE (2 × 19 MB)
skasowane po jawnej liście (`deleted_dumps.txt`); zostały ich wyciągi (`census_*`, `step_*`, `branches.txt`).

## 7. Pliki
| Plik | Zmiana |
|---|---|
| `src\coop\coop_det.cpp` | haki 10 konstruktorów elementu sekwencji (`+0x74` / `+0x90` = 0), `seqZeroed=` w `co det` |
| `src\coop\coop_hash.cpp` | wycięcia HE (3), bez wycięć `+0x90` / `+0x74` sekwencji; test: `SHERWOODFIX_COOP_KEEPSEED=1`, `SHERWOODFIX_COOP_DATADUMP=T,..` |
| `src\coop\coop_contest.cpp` | test: `steplog=T1-T2`, `stepwatch=ID` (haki `0x0048A980`, `0x00551530`, `0x004165E0` tylko w trybie testowym z tą opcją) |
| `src\coop\coop.cpp`, `coop.h` | `ContextScope` → `SetCoopSimBand`; `OnBackdrop`, `kBackdropDialog`; `co stat`; komentarz kolejności; test `SHERWOODFIX_COOP_LOCALBAND` |
| `src\coop\coop_cmd.cpp` | tło okna jako „dialog” w `OnDialogPoint`; bez `FromPostInitialize` |
| `src\coop\coop_session.cpp`, `.h` | bez warunku pasa w `HELLO`; `EpochTick`; komentarze |
| `src\coop\coop_valid.h` | `kSessionProto` 4, `IdentityDigest` bez pasa |
| `src\widescreen_patch.cpp`, `.h` | `SetCoopSimBand` (tylko budowa ON) |
| **`src\timing.cpp`** (spoza listy zlecenia, plik wspólny) | dwie linie `Coop::OnBackdrop(true/false)` wokół renderu tła okna — punkt fasady z listy WP-INT (§4.1 poz. 39: „`timing.cpp` `Hook_RenderFrame`”); przy OFF funkcja pusta inline |
| `tools\coop_lab.ps1` | `-CloseDialog`; klik menu pauzy u klienta przy `-LoadSlot Continue` (SYNC pliku F1); `-Handshake band` = WELCOME |
| `tools\cooptest\net\coop_attack.cpp` | `helloBand` → WELCOME; długości `SYNC_GO` / `SYNC_ABORT` / `PARK` protokołu 3–4, `SYNC_BEGIN` i reguła pliku `kFileSave`; po WELCOME odmowa SYNC-u dołączenia (`SYNC_READY` `RS_FILE`) i numer epoki z `PARK` (albo +1, gdy go nie było) |
| **`tools\testcfg\coop_B_band160.ini`** (nowy) | INI klienta z pasem 160 (2560 × 1440, `UIScale=2`, `FullHeightView=1`) do próby zadania 3 |

Pomocnicze (`tools\out\coop\wpint\`, nieśledzone): `series.ps1`, `accept_sastart.ps1`, `checks.ps1`, `syncrun.ps1` (kopia WP-22),
`a01.ps1`, `build.ps1`, `branch.py`, `branchsig.py`, `datasig.py`, `rawcmp.py`, `rawfirst.py`.

## 8. Co nie wyszło, ograniczenia
1. **Pierwsze hipotezy były błędne** [Z]: okno skryptu (WP-22), wątek dróg, kolejność kroków NPC, wynik zapytania wzroku, śmieci
   w polach el152 `+0x70C` / `+0x714` (pułapka: żaden odczyt w grze) — wszystkie wykluczone pomiarem; trop dał dopiero dziennik
   pozycji członka szyku w takcie 504. Koszt: ~25 par instancji.
2. **Inne wycięcia „śmieci” w haszu mogą kryć ten sam rodzaj błędu** [N]: `0x0048B93E` (+0x0E i wskaźnik), `0x0040F4F7`
   (u16 `+0x10` rekordu SI), `0x0055B08E` (u16 `+0x02` zlecenia drogi), `0x0041500D` (dopełnienie rekordu SI), sekwencje
   `+0x3C` / `+0x8C` / `+0x94`, `0x0048B8E8`. WP-12 / WP-12b sprawdzały dla części brak czytelnika pułapką w N1 — w innych
   poziomach i ścieżkach nie. Do WP-42: pułapka odczytu na każde wycięte pole w N1–N4 i SA.
3. **Śmieci stosu kopiowane do danych gry** [K]: `0x004165E0` składa pozycję {x, y, wskaźnik strefy, u16 + **u16 ze stosu**}
   (`mov word [esp+0x20], cx` — górna połowa dwusłowa nieustawiona), konstruktor wiadomości SI `0x0041A930` zostawia `+0x10..+0x1B`
   i `+0x24..+0x2B`; WP-12b znalazł to samo w `+0x10` rekordu SI. Dziś bez znanego czytelnika — ten sam rodzaj ryzyka co §1.
4. **Tło okna w `Live`** zmienia przebieg względem nagrań sprzed WP-INT-1: pierwsza klatka tła nie robi już kroku kamery na bloku
   sesji i jej `rand()` idzie z generatora lokalnego — powtórka starego nagrania z oknem w fazie (N4) może mieć inną liczbę
   losowań wspólnych [N, N4 nie powtarzane]. Na każdej maszynie tak samo — lockstep nie traci.
5. OFF: skrót DLL inny niż `73DE9898…` (przelinkowanie po zmianie `timing.cpp`: znacznik czasu PE); kod OFF bez zmian z
   konstrukcji (`OnBackdrop` pusta inline, reszta za `#if SHERWOODFIX_COOP`) — A0.1 §6.

## 9. Dla WP-31a
1. **Protokół sesji 4**: gracze mogą mieć różne `UIScale` / `FullHeightView` / rozdzielczość — symulacja i kamera sesji
   przycinają pasem 80; `HELLO` niesie pasy lokalne tylko do logu. Inna wersja DLL i tak jest odrzucana (CRC budowy).
2. **`core` zmieniony** (maska HE + bez wycięć `+0x74` / `+0x90` sekwencji): stare pliki `_deep.txt` / `_ls.txt` (G0, WP-21,
   WP-22) nie są odniesieniem dla nowych budów; nowe N1: `coop_n1v_i21_*` / `coop_n1v-ci_rec_*`.
3. **Zanim pole różne między procesami trafi do wycięć w haszu**: sprawdzić czytelników (pułapka odczytu, `trapai`) — §1.2 pokazał,
   że wycięte „śmieci” bywały wejściem SI.
4. Narzędzia: `-CloseDialog` (okno skryptu na starcie misji), `SHERWOODFIX_COOP_KEEPSEED=1` (sesja testowa w epoce bez
   przestawiania generatora), `SHERWOODFIX_COOP_DATADUMP=T,..`, `SHERWOODFIX_COOP_CONTEST="steplog=T1-T2 stepwatch=ID"`,
   `SHERWOODFIX_COOP_LOCALBAND=1`, `tools\out\coop\wpint\series.ps1` (seria par z pierwszym różnym taktem rdzenia).
5. `co stat` ma `level=`, `epoch=`, `etick=`; `co det` ma `seqZeroed=`.
6. Polecenia graczy ≠ 0 dalej pomijane (brak tłumacza gracza 1) — bez zmian; okno modalne w fazie zamyka każdy u siebie
   (WP-41), ale samo okno nie rozjeżdża już startu SA.
