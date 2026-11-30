# WP-21a — Bramka taktu i ramki w jednej instancji (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: rdzeń lockstepu (`coop_lockstep`, WP-20) w DLL zamiast kolejki lokalnej
WP-10a — ramka zamykana w `kCloseFrame` 100, bramka 200, epoka startująca na bramce wczytania (etap 250), wykonanie
elementów rdzenia w kontekście polecenia, `Complete(hasz)` po każdym takcie (hasz lekki, co N taktów z `core`),
tempo z `Hint()`, zgłoszenia w logu, nadrabianie z taktami bez klatki, `InputDelay` przycięte do 15. Oznaczenia jak w
planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp21a\` (niżej same nazwy plików), pliki
sesji w `coopmirror\<A|B>\tools\out\harness\`, raporty przebiegów `tools\out\coop\lab\run_20261130_15*`. Nic nie
zostało zatwierdzone (commit robi sesja główna).

**Wynik: wszystkie kryteria PASS** (§4): N1 przez lockstep z D = 3 i wirtualnym partnerem — hasz lekki, losowania, X / R
i hasz pełny `core` (także `total`) równe nagraniu i wzorcowi G0; nagranie zrobione przez lockstep i jego powtórka równe;
postoje (partnera i własne) ze zgłoszeniami `Stall` / `StallTimeout` / `StallEnd`; nadrabianie z podpowiedzi `CatchUp`
i wymuszone — **3 530 taktów bez narysowanej klatki** w N1 i N3, `core` równe w każdym; zmiana D w uzgodnionych
taktach 400 / 600 / 1 300 / 1 500 u obu rdzeni; wstrzyknięta różnica wykryta dokładnie w takcie 2 950 (jedyna z 2 962
porównań z przebiegiem wzorcowym); A0.1 na obu budowach.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_session.h`, `coop_session.cpp` (nowe) | sesja WP-21a: epoka na bramce wczytania, etapy 100 / 200 / 260 / 900, przebieg 680 (nadrabianie bez klatek), puls 200, wirtualny partner (test), okno ramek z kontrolą transportu, plik `_ls.txt`, polecenia `co ls …` |
| `src\coop\coop_cmd.h`, `coop_cmd.cpp` | kolejka lokalna (pierścień ramek, `CloseOpen`, wykonanie z pierścienia albo z `g_feed`) **usunięta**; zostaje otwarta ramka (sklejanie) — `FrameInput()` oddaje ją sesji przy zamknięciu (w powtórce: nagrane polecenia tej ramki), `NoteFrameClosed()` → obserwator (`co rec`), `RunFrame` wykonuje `Session::TickItems()` w kolejności rdzenia; `NewerWaiting` pyta sesję o ramki zamknięte; `Delay()` = D sesji; `ResetQueue` czyści tylko otwartą ramkę; nazwy etapów, sprawdzenie wyniku `AddStage` |
| `src\coop\coop.cpp` (WP-INT) | `#include "coop_session.h"`, linia `Session::Install()` po `Cmd::Install()`; `[Coop] InputDelay` przycięte do **1..15** (było 1..16) |
| `src\coop\coop.h` (WP-INT) | komentarz pola `inputDelay` (1..15) |
| `src\coop\coop_tick.h` (WP-INT, z wiersza WP-21a w §8.2) | nazwy priorytetów spoza nagłówka (`kLoadGate` 250, `kEpochStart` 260 — nowy, `kTraps` 390, `kContested` 395, `kTestSession` 410, `kPhaseLine` 450, `kSessionView` 505, `kTrapsTick` 599, `kTrapsAfter` 1, `kPoke` 690, `kDeepLine` 860, `kLiveBack` 990, `kX87Back` 995, `kTrapsOff` 999) i lista przebiegów; moduły zostały przy swoich liczbach (zmienia się tylko `coop_cmd`: `Tick::kLiveBack`) |
| `src\CMakeLists.txt` | `coop/coop_lockstep.cpp`, `coop/coop_session.cpp` na liście budowy ON; komentarz |
| `src\coop\coop_lockstep.*`, `coop_proto_lockstep.h` | **bez zmian** |

Budowy (linia z §8.1, `build.ps1`): bez ostrzeżeń kompilatora i linkera (`build_on.log`, `build_off.log`).

| Budowa | Katalog | SHA-256 | Rozmiar |
|---|---|---|---|
| ON | `tools\out\coop\build` | `1FF50D8512A3CADA3DE8B8BC914EEEB48E8A66C88D54AF49B2AE1B439CFA1060` (każdy przebieg §4; pierwsza próba `l1s` na `C87A462C…` — różnica: nagłówek pliku `_ls.txt`) | 1 158 144 B |
| OFF | `tools\out\coop\build_off` | `BC1F6191899232E2B9F17677D75DC1B87DF514E79484AE59760DCC0E4E1C46C3` | 886 784 B |

OFF różni się od budów OFF WP-00 / WP-10a / WP-10b **tylko 6 bajtami znacznika czasu linkera** (offsety 288–290 i
791 804–791 806, porównanie bajt po bajcie) — kod ten sam; w mapie 0 symboli `@Coop@@`, w pliku 0 napisów `Coop:`. W
mapie ON 0 inicjatorów dynamicznych (`??__E`) modułów co-op (są tylko sondy `CoopProbe`, jak dotąd).

## 2. Jak to działa

**Epoka** [K, Z]. Etap 260 (`kEpochStart`, zaraz po bramce `coop_sync` 250, ≤ 299 — wolno wstrzymać): gdy żadna epoka
nie trwa, poziom ma obiekty tłumacza (`Cmd::LevelActive()`), a bramka 250 przepuściła próbę (po wczytaniu:
`PostInitialize` za nami, `co load … hold` zwolnione, H0 zrobione), sesja woła `Lockstep::BeginEpoch(epoka+1, gracze,
0, D0)` i od razu pierwszą próbę taktu 0. Takt 0 epoki = następny takt poziomu (`g_base = Cmd::LevelTick()`); w logu
plik, CRC, droga i H0 (`core`, kamera) z `Sync::LastLoad()`. Wejście sprzed epoki przepada (`Cmd::ResetQueue`, §3.5).
Koniec epoki (`EndEpoch`, okno zaparkowane) — przy następnym etapie 100: wczytanie (`LastLoad().serial` się zmienił; w
WP-22 to będzie SYNC), koniec poziomu, inny `RHGame`, `Failed()` rdzenia (wtedy nowa epoka przy najbliższym otwarciu
bramki — „resync” jednej instancji). Bez epoki etapy 100 / 200 przepuszczają próbę: decyduje bramka 250, a za nią 260 —
inaczej bramka sesji zablokowałaby otwarcie bramki wczytania.

**Takt** [K]:
- **100 `kCloseFrame`** — ramki od partnera (przewód), potem `Attempt()`. Pierwsza próba taktu T zamyka ramkę T + D:
  gdy `T + D ≥ ClosedFrames()` (D nie spadło), lokalne wejście tej ramki idzie do rdzenia — `Cmd::FrameInput(ramka)`
  oddaje otwartą ramkę `coop_cmd` (żywe wejście ze sklejaniem) albo w powtórce nagrane polecenia tej ramki (`g_feed`
  pytany o numer ramki **przy zamknięciu**, nie przy wykonaniu); polecenia sesji gospodarza `AddSessionCommand`, potem
  zdarzenia `AddEvent` (54 B `CmdEvent`, `CmdProto::Encode`), na końcu ewentualny `RequestDelay`. Numery poleceń (seq)
  i takt zamknięcia trzyma tablica ramek lokalnych sesji (rdzeń niesie tylko bajty). Po `Attempt()`: okno ramek
  (`SetOurWindow` = `Net::SetFrameWindow(ls.Window())`) **przed** wysłaniem tego, co zamknięto, `NextOutgoing` →
  przewód; obserwator `frameClosed` dostaje polecenia ramki (linie `C` nagrania jak dotąd). Kolejne próby tego samego
  taktu tylko pytają bramkę.
- **200 `kGate`** — `Run` → takt idzie; `Wait` / `NoEpoch` → wstrzymany (potok zwraca `[pGame+0x3550]`, pętla rysuje
  dalej, tempo `RetrySoon`). Test `co stall` (też 200, zarejestrowany wcześniej) wstrzymuje takt **po** zamknięciu
  ramki — jak w §3.4: ramka idzie do innych, nawet gdy takt stoi.
- **400 (`coop_cmd`)** — `Session::TickItems(T)`: `Items()` rdzenia (polecenia sesji, potem gracze rotowani od
  `(T mod n)`), zdarzenia dekodowane jak z sieci (`CmdProto::Decode`), wykonanie jak w WP-10a (`ContextScope(Command,
  p)`, tłumacz gracza p); gracz bez obiektu tłumacza (zdalny — WP-31a) pominięty z powodem w logu.
- **900 `kFlowAfter` (po takcie)** — `Complete(h)`: `h` = hasz lekki taktu (`Hash::Light()` po sprawdzeniu
  `LightTick() == T`); co N taktów epoki (`co ls deep N`, `SHERWOODFIX_COOP_LSDEEP`, domyślnie 25) `h = lekki ^ (core ·
  0x9E3779B97F4A7C15)` z `Hash::DeepOfAttempt` — **`core`, nigdy `total`** (G0 §6 pkt 1; dlaczego — §4.3). Potem okno,
  wysyłka, zgłoszenia (`PollNotice` → log; `Stall`, `StallTimeout`, `Divergence` jako `[WARN]`, `StallEnd`,
  `DelayChanged` jako `[INFO]`), `Tick::Info::catchUp = (Hint() == CatchUp)` → `Coop::PacerHint()` (`RetrySoon` daje
  sam potok przy wstrzymaniu) — `Hint()` 1:1 z `Pace`.

**Nadrabianie bez klatek** [K, Z]. Przebieg pętli 680 (`AddPass`, po `sync` 660 — `co load` ustawia stan wcześniej): na
końcu przebiegu `RHGame::Run`, **po** jego klatce, dopóki `Hint() == CatchUp` (inny gracz ≥ 2 takty z przodu) i
`Peek() == Run`, sesja woła `RHEngine::Tick` 0x004C6EF0 przez jego hak — cały potok, jak wywołanie `Run` 0x0050FEE6 —
i wpisuje wynik do `[pGame+0x3550]`, jak `Run` 0x0050FEEB. Warunki `Run` sprawdzone tak samo (pauza `[tr+0x1B]`, okno
komunikatu `[[pGame+0x29A8]+0xC8]`, stan 0), najwyżej 15 taktów na przebieg, stop przy wyniku ≠ 0. Między tymi taktami
i przed taktem następnego przebiegu **żadna klatka nie jest rysowana** — to „takty bez klatki” z §3.4 / R23. Test:
`co ls burst K [PRZEBIEGI]` wymusza K takich taktów na przebieg. Plik `_ls.txt` oznacza każdy takt: `nf=1` (bez klatki
od poprzedniego taktu), `b=1` (takt z pętli nadrabiania), `cu=1` (podpowiedź `CatchUp` po nim).

**Wirtualny partner** (tylko tryb testowy; „gra przeciw sobie”) [K, Z]. Drugi obiekt `Lockstep` w tym samym procesie,
gracz 1, ta sama epoka, maska {0, 1}, D0; ramki w obie strony przez przewód w pamięci (kolejka `INPUT` z opóźnieniem
`co ls peer lag`) z **kontrolą okna ramek transportu** (`NetProto::CheckFrameWindow` z `coop_proto_net.h`, jak `Poll` w
`coop_net`: `Stale` po cichu, reszta = „zerwane łącze”, liczone). Odbiór: gospodarz `OnInput(…, slot 1)`, partner
`OnInput(…, 0)`. Tryby: **echo** — hasz partnera = hasz tej instancji (`LocalHash`), więc partner idzie tuż za nią i
nigdy nie wyprzedza; **ref NAME TAG** — hasze z pliku `_ls.txt` przebiegu wzorcowego: partner idzie na własnym zegarze
(`TickMs`), nie nadrabia straconego czasu (harmonogram od nowa, gdy > 3 takty w plecy), przy swoim `CatchUp` bez
czekania — może wyprzedzić tę instancję o D taktów, a każdy takt tego przebiegu jest porównany z wzorcem w samym
lockstepie. `co ls peer freeze MS` — partner stoi; `co ls inject T` — jego hasz taktu T odwrócony (bit 0).

## 3. Haki, etapy, przebiegi

Haków w grze — **brak** (sesja woła tylko `RHEngine::Tick` 0x004C6EF0 przez hak `coop_tick` w pętli nadrabiania).

| Co | Priorytet | Część | Uwagi |
|---|---|---|---|
| zamknięcie ramki, `Attempt`, wysyłka | 100 `kCloseFrame` | przed | bez epoki: przepuszcza |
| bramka lockstepu | 200 `kGate` | przed | po teście `co stall` (ten sam priorytet, wcześniej) |
| start epoki | 260 `kEpochStart` (nowy) | przed | zaraz po bramce wczytania 250 |
| `Complete`, zgłoszenia, `catchUp` | 900 `kFlowAfter` | po | po haszu 800, barierze 850, linii haszu pełnego 860 |
| nadrabianie bez klatek, opis `co ls` | przebieg 680 | — | po `sync` 660 |
| przewód, partner, zgłoszenia | puls 200 `kPulseSession` | — | dławiony do 1 ms (QPC), nic bez epoki |

Miejsca: etapy **30 z 32** (26 + 4), przebiegi 9 z 16, pulsy 3 z 16. Polecenia: `co ls`, `co ls peer echo|off|ref NAME
TAG|freeze MS|lag MS`, `co ls delay D [at T]`, `co ls inject T`, `co ls burst K [PRZEBIEGI]`, `co ls deep N`, `co lshelp`.
Zmienne testowe: `SHERWOODFIX_COOP_PEER=echo|ref:NAME:TAG`, `SHERWOODFIX_COOP_LSDEEP=N`, `SHERWOODFIX_COOP_LSLAG=MS`.
Plik sesji testowej `coop_<s>_<tag>_ls.txt`: linia na takt (`<takt epoki> <hasz lockstepu> light= core= lt= st= D= w= a=
nf= b= cu=`), zgłoszenia `N`, zdarzenia `E`. Log: `Coop: session - …`.

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (skrypty `series.ps1`, `a01.ps1`: żaden `Game.exe` spoza `coopmirror\`) — gra
gracza nie działała ani razu; tylko lustra A / B z własnym katalogiem roboczym, instancje kończone po PID
(`coop_lab.ps1`), na końcu żaden `Game.exe`. Cisza: „no audio session” w każdym raporcie przebiegu (`audio_check.ps1`),
nic nie wyciszane. Lustra: 1280 × 720, bez HD, takt 40 ms. Przebiegi naraz po dwa (A i B), `series.ps1` (klucze w
skrypcie): w każdym hasz pełny co takt do `_deep.txt` (`SHERWOODFIX_COOP_DEEPEVERY=1`) i `core` w haszu lockstepu co
takt (`SHERWOODFIX_COOP_LSDEEP=1`, jedno liczenie na takt). Werdykty: `verify.ps1` → `verify_n1.txt`, `verify_ls1.txt`,
`verify_n3.txt` (`tools\out\coop\wp12\verify.py`: hasz lekki każdego taktu — każdy klucz —, każde losowanie generatora
wspólnego, linie X / R; hasz pełny `core` i `total` takt po takcie wobec przebiegu wzorcowego; `lscheck.py`: plik
`_ls.txt` — takty bez klatki, nadrabianie, D, zgłoszenia, zdarzenia).

### 4.1 Kryteria

| Kryterium | Przebieg (lustro, wariant) | Wynik | Dowód |
|---|---|---|---|
| **Gra przeciw sobie z D = 3, powtórka = nagranie** | `l1a` (A): N1 = `n1v` (nagranie WP-10b, jeszcze z kolejką lokalną) przez lockstep, epoka {0, 1} z partnerem *echo* | **PASS** — hasz lekki 3 033 takty (każdy klucz), 3 943 losowania, X / R 150 / 150 równe nagraniu; hasz pełny **`core` i `total`** = `g1a` (G0) w 3 032 taktach. Lockstep: 2 966 ramek w każdą stronę, 2 966 haszy porównanych z partnerem, 0 różnic, 0 odrzuconych, 0 naruszeń okna, 0 czekań | `verify_n1.txt`, `coop_n1v_l1a_ls.txt` (A), `run_20261130_152853_n1v_l1a.txt` |
| (to samo — nagranie zrobione **przez** lockstep) | `rec` (B): nowe nagranie `ls1` (F1, `n1_fight.scn` → `r0_fight.scn`, żywe wejście: otwarta ramka → `AddEvent` → ramki), partner echo; `l2a` (B): jego powtórka | **PASS** — nagranie 3 512 taktów, 152 polecenia (każde wykonane w takcie zamknięcia + 3), 5 gestów (5, 3, 5, 2, 3); powtórka: hasz lekki 3 054, losowania 4 316, X / R 152 / 152, `core` i `total` = nagranie w 3 053 taktach. Raport nagrania mówi „NOT DONE”: ostatnie `untilnofight 90` scenariusza nie doczekało końca walki — strażnik przeżył (5. i 6. cięcie wyszło inaczej niż w `n1v`); nagranie jest pełne i użyte | `verify_ls1.txt`, `run_20261130_152857_ls1_rec.txt`, `run_20261130_153147_ls1_l2a.txt`, `coop_ls1_cmds.txt` (B) |
| **Postoje i nadrabianie, takty bez klatki** | `l1b` (A): N1, echo, `co ls burst 4 / 4 / 3` (takty bez klatki), partner zamrożony 2,5 s i 6,5 s | **PASS** — **2 099 z 3 036 taktów bez klatki** przed nimi; hasz lekki, losowania, X / R = nagranie; **`core` = `g1a` w 3 036 taktach**; `total` różny dokładnie w tych 2 099 taktach (§4.3). Zgłoszenia: `Stall` 1 014 (1 001 ms) → `StallEnd` (2 362 ms); `Stall` 1 926 → `StallTimeout` (5 006 ms) → `StallEnd` (6 368 ms); 218 wstrzymanych prób | `verify_n1.txt`, `coop_n1v_l1b_ls.txt` |
| (nadrabianie z podpowiedzi `CatchUp`) | `l1c` (A): N1, partner *ref* (hasze z `l1a`); `co stall 3000` przy D = 10 (takt 454) i D = 15 (takt 1 365) | **PASS** — po każdym postoju partner był D taktów z przodu: `CatchUp` 454..472 i 1 365..1 384, takty z pętli nadrabiania bez klatki 455..469 (15 — limit przebiegu), 471..473, 1 366..1 380 (15), 1 382..1 385 i 2..3 na starcie (39 razem, `catchUpTicks` rdzenia 42); `core` = `g1a`, `total` różny tylko w tych 39 taktach | `verify_n1.txt`, `coop_n1v_l1c_ls.txt` |
| N3 bez klatek | `l3a` (B): N3 = `n3c` (F2, trzech bohaterów), echo, `co ls burst 3` | **PASS** — 1 392 z 2 049 taktów bez klatki; hasz lekki 2 039, losowania 8 702, X / R 24 / 24 = nagranie; `core` = `g3a` (G0) w 2 045 taktach; `total` różny w 1 353 z 1 392 taktów bez klatki i nigdzie indziej | `verify_n3.txt`, `coop_n3c_l3a_ls.txt` (B) |
| **Zmiana D w uzgodnionym takcie** | `l1c`: `co ls delay 10 at 400`, `3 at 600`, `15 at 1300`, `3 at 1500` (odcinki N1 bez poleceń: ramki przeskakiwane przy wzroście D są puste) | **PASS** — `DelayChanged` u **obu** rdzeni (ta instancja i partner) dokładnie w taktach 400 (3 → 10), 600 (10 → 3), 1 300 (3 → 15), 1 500 (15 → 3); kolumna D pliku `_ls.txt` zmienia się w tych taktach; 19 ramek-wypełniaczy (7 + 12); X / R i hasze = nagranie (każde polecenie w swoim takcie) | `coop_n1v_l1c_ls.txt` (linie `N`, `E set-delay`), `verify_n1.txt` |
| **Wstrzyknięta różnica haszu** | `l1c`: `co ls inject 2950` (hasz partnera taktu 2 950 z odwróconym bitem 0) | **PASS** — `DIVERGENCE` dokładnie w takcie **2 950** u obu rdzeni (`FirstDivergence` = 2 950); w całym przebiegu 2 962 hasze (lekki + `core` każdego taktu) porównane z przebiegiem wzorcowym `l1a` w samym lockstepie — **1 różnica, ta wstrzyknięta** | `coop_n1v_l1c_ls.txt`, raport `run_20261130_153411_n1v_l1c.txt` (`co ls`) |
| postój partnera przy partnerze *ref* | `l1c`: `co ls peer freeze 2000` (takt ~1 707) | `Stall` 1 710 (1 002 ms) → `StallEnd` (1 803 ms), 45 wstrzymanych prób | `coop_n1v_l1c_ls.txt` |
| **A0.1** | `a01.ps1` (procedura §6.1, znaczniki `a01offwp21a` / `a01onwp21a`) | **PASS na obu budowach** — OFF `BC1F6191…`: w logach 0 linii `Coop:`, `-Smoke` PASS (A 528, B 551 taktów), powtórka `m1` ↔ `A/busy` `-Strict` PASS (`all`, `humans`, `holdrand`, `logic` identyczne w 1 631 taktach, 2 228 rozkazów). ON `1FF50D85…` z `Enabled=0`: jedna linia „co-op OFF … no co-op hook”, 0 linii `Coop: hook` i `session`, `-Smoke` PASS (528 / 552), `m1` `-Strict` PASS. Lustra A i B mają na końcu ON z `coop_A.ini` / `coop_B.ini` | `a01_final.txt`, `smoke_20261130_153729.txt`, `smoke_20261130_154001.txt`, `verdict_20261130_154000_m1_Abusy-Ba01offwp21a.txt`, `verdict_20261130_154231_m1_Abusy-Ba01onwp21a.txt` |

Próby wstępne (A, krótkie): `l1s` — 340 taktów, partner echo, `core` co 25 taktów, X 11 / 11, hasz taktu 0 = nagranie i
`g1a`; `l1t` — 350 taktów, `burst 4`, 152 takty bez klatki, `core` = `g1a`, `total` różny dokładnie w nich
(`run_20261130_152555_n1v_l1s.txt`, `run_20261130_152742_n1v_l1t.txt`).

**Pliki gracza i `hd\`**: `user_files_before.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt` (23 pliki) =
`user_files_after.txt` (**bez zmian**, także `user_files_after_vs_wp10b.txt`); `hd\` tylko do odczytu, nieużywany
(`hd_before.txt` = `hd_after.txt` = `tools\out\coop\g0\hd_after.txt`, 0 różnic). `tools\deploy.ps1`, `src\build` (poza
MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie commitowane; sieć — żadna.
Zrzuty elementów przebiegów (nigdzie niecytowane, 101 MB, w tym dwa zrzuty sondy A0.1 po 44 MB) skasowane po jawnej
liście (`deleted_dumps.txt`); zostały hasze, losowania, dzienniki X / R, `_deep.txt`, `_ls.txt`. Pomocnicze
(nieśledzone, `tools\out\coop\wp21a\`): `build.ps1`, `series.ps1`, `verify.ps1`, `lscheck.py`, `a01.ps1`, scenariusze
`l1b.scn`, `l1c.scn`, `l3a.scn`, `ls_end.scn`, `r0_fight.scn` (= `tools\coop_scn\n1_fight.scn` + `co ls` na końcu).

### 4.2 Liczby
- Tempo na starcie 24,8–25,2 taktu/s we wszystkich przebiegach; hasz pełny co takt 13–28 ms średnio (max 50 ms; F2 ma
  dwa razy więcej bloków). Przebiegi z `burst` szły 2–3 × szybciej (`l1b` 86 s na 3 006 taktów sesji).
- Ramki: przy D = 3 i bez poleceń ramka ma 28 B (nagłówek + jeden hasz); w `l1a` 2 864 z 2 966 ramek pustych. Partner
  echo próbuje takt, którego hasza jeszcze nie ma (`waitHash`), ~4–5 razy na takt — tanio (rdzeń 0,48 µs na takt, WP-20).
- Start epoki: `l1a` — „epoch 1 begins at level tick 0 (the load gate opened): players 0 and 1 …; last load 1
  'Continue' (a new RHGame, 219 096 bytes, CRC FD013BB4), H0 taken core 81CD46CD90798131 …; frame window 1/0+18”.
  Okno ramek na starcie 0..18 (D + 15), potem [T, T + D + 15] przed pierwszą próbą taktu T i [T, T + D + 16] po niej
  (`co ls`: `win=1/2966+18` przy `next=2966 closed=2969`) — jak WP-20 §2.6; żadna ramka partnera poza oknem.
- F1 po „Kontynuuj”: takt 0 epoki idzie, potem gra staje w menu pauzy na ~3 s (procedura `Enter-FromMenu`) — partner
  *ref* na własnym zegarze doszedł do taktu 4 i czekał (`Stall` / `StallEnd` partnera w takcie 4, 3 134 ms), a ta
  instancja po wznowieniu nadrobiła takty 2..3 bez klatki. W dwóch instancjach to samo zrobi pauza jednego gracza.

### 4.3 Takty bez klatki: `core` równe, `total` nie
Hasz pełny `total` zawiera stan sporny, który pisze rysowanie (`S+0x18A`, `+0x193`, `+0x19A..0x19D`, `+0x1A0..0x1B0`,
`RHTitbits`); `coop_contest` (etap 395) ustawia kanonicznie tylko to, co czyta symulacja. Po takcie, przed którym nie
narysowano klatki, te pola mają wartości ze starszej klatki — `total` różni się od przebiegu z klatkami **dokładnie** w
takich taktach (`l1b`: 2 099 = 2 099, `l1c`: 39 = 39, `l1t`: 152 = 152; `l3a`: 1 353 z 1 392 — w pozostałych 39 klatka i
tak by nic nie zmieniła), a `core` (symulacja) jest równe w każdym takcie każdego przebiegu, tak jak hasz lekki, losowania
i wyniki poleceń. R23 i §3.4 („pola ulotne, stan sporny i kolejność `RHTitbits` trzymają się bez klatek”) — **zmierzone
[Z]** na N1 i N3; znaczniki rodzajów 5 / 6 w tych nagraniach nadal nie wystąpiły [N]. Porównanie między maszynami **musi**
iść na `core` (jest; `total` nadaje się tylko do diagnozy) — przy nadrabianiu dwie maszyny mają różne `total` w tym samym
takcie.

## 5. Co nie wyszło, ograniczenia, odstępstwa
1. Nagranie `ls1`: scenariusz `n1_fight` nie doczekał końca walki (strażnik przeżył) — laboratorium oznaczyło przebieg
   „NOT DONE” (−1 taktów w raporcie), choć nagranie ma 3 512 taktów i 152 polecenia; powtórka `l2a` równa. Wynik walki
   zależy od tego, jak harness narysuje cięcia (WP-10a: jedno z dwóch nagrań skończyło się śmiercią Robina).
2. Ramka zamyka się w etapie 100 także wtedy, gdy takt potem wstrzyma inny etap (`co stall`) — zgodnie z §3.4; w
   jednej instancji bez partnera bramka sama nigdy nie czeka (gracz jest jeden).
3. Bez epoki etapy 100 / 200 przepuszczają próbę, a epoka zaczyna się w nowym etapie 260 — inaczej bramka sesji
   wstrzymywałaby próbę przed bramką wczytania 250 (zakleszczenie). Odstępstwo od „start epoki na bramce 250” tylko co do
   numeru etapu: 260 biegnie zaraz po 250, w tej samej próbie.
4. Powtórka podaje nagrane polecenia przy zamknięciu ramki (numer ramki), więc zmiana D w powtórce wymaga odcinka bez
   poleceń w ramkach przeskakiwanych przy wzroście D (tak `l1c`); nagranie i powtórka z tym samym harmonogramem D — bez
   ograniczeń.
5. Przycięcie `InputDelay` do 15 sprawdzone tylko w kodzie [K] (lustra mają domyślne 3); `D0` w logu każdego przebiegu.
6. Zdalne polecenia (gracz ≠ 0) są dekodowane, ale nie wykonywane — brak obiektów tłumacza innych graczy (WP-31a).
7. Poza listą plików pakietu: `coop_tick.h` (nazwy priorytetów — z wiersza WP-21a §8.2, WP-INT). `coop_lockstep.*`
   bez zmian.

## 6. Dla WP-21b (i dalszych)

1. **Transport**: przewód w pamięci zastępuje się `Net` w czterech miejscach `coop_session.cpp` — `SetOurWindow()` →
   `net.SetFrameWindow(ls.Window())` (już wołane we wszystkich punktach WP-20 §6 pkt 1: po `Attempt` przed wysłaniem, po
   `Complete`, po `BeginEpoch` / `EndEpoch`, zaparkowane w `Install`), `SendOurs()` → `net.Send(gospodarz ? kNetAll
   (albo członkowie) : 0, T_INPUT, …)`, `DeliverToUs()` → pętla `Poll` z `OnInput(…, ev.slot)` (`Rejected` → zerwanie /
   resync), puls 200 (dziś przewód i partner) → `Poll` w pulsie 100 z dławieniem. Kontrolę okna robi wtedy `coop_net`
   (ta sama funkcja `CheckFrameWindow`, której używa przewód — w przebiegach 0 „zerwań” i 0 odrzuceń, §4). `Net` jako
   wskaźnik tworzony z sesją (§9 pkt 10), jak `Lockstep` tutaj.
2. **Start epoki**: dziś etap 260 zaczyna epokę sam, gdy bramka wczytania przepuści próbę. Przy dwóch instancjach
   gospodarz musi trzymać takt 0 (`co load … hold` / przytrzymanie `coop_sync`) do kompletu `SYNC_READY` (H0 `core` +
   kamera z `Sync::LastLoad()`), potem `BeginEpoch` + `SYNC_GO` + `Sync::Go()`; klient — `BeginEpoch` przy odbiorze
   `SYNC_GO`, przed następnym `Poll`. `BeginEpochNow` trzeba więc uzależnić od stanu sesji (dziś: „brak epoki → zacznij”);
   maska graczy, D0 i N haszu pełnego (pkt 4) z `SYNC_GO`.
3. **Koniec epoki** przy wczytaniu (zmiana `LastLoad().serial`), końcu poziomu, innym `RHGame`, `Failed()` — w dwóch
   instancjach to SYNC (WP-22), nie cicha nowa epoka.
4. **Hasz w `INPUT`**: lekki każdego taktu; co N taktów (domyślnie 25, `co ls deep N`) z `core` haszu pełnego — **N
   musi być wszędzie to samo** (wynik `0x0058A430`, jedyny skutek haszu pełnego, ma być w tych samych taktach); `total`
   się nie nadaje — po takcie bez klatki różni się, choć `core` jest równe (§4.3). Koszt haszu pełnego 16–20 ms.
5. **Polecenia zdalnych graczy**: `Session::TickItems` dekoduje je i podaje w kolejności rdzenia, ale `coop_cmd` ma obiekt
   tłumacza tylko gracza 0 — zdalne są pomijane z wpisem w logu (WP-31a). Ich `seq` w liniach X to licznik na gracza
   (numerów nadawcy w ramce nie ma).
6. **Nadrabianie**: pętla 680 wykonuje takty bez klatek, gdy `Hint() == CatchUp`; w przebiegach równość `core`, losowań,
   X / R i haszu lekkiego trzyma się bez klatek (§4.3, R23). Gdyby przy prawdziwym łączu okazało się inaczej — plan B
   R23 („klatka co takt”) to jedna zmiana w `CatchUp()` (najwyżej 1 takt na przebieg + `catchUp` dla tempa).
7. **Powtórki przez lockstep**: nagrane polecenia idą do ramki przy jej **zamknięciu** (numer ramki), więc powtórka
   musi mieć ten sam harmonogram D co nagranie — albo zmieniać D tylko tam, gdzie ramki przeskakiwane przy wzroście D są
   puste (tak zrobione w `l1c`). Nagranie przez lockstep (`ls1`) ma format jak dotąd (linie `C` / `S` z ramką i taktem
   zamknięcia). Sesja testowa włączona w środku epoki: polecenia z ramek zamkniętych przed jej startem wykonają się w
   pierwszych D taktach, a w nagraniu ich nie ma — uzbrajać `co rec` / `co play` w menu (jak `coop_lab.ps1`).
8. **Zgłoszenia** są tylko logowane (`Coop: session - …`, linie `N` w `_ls.txt`); decyzje (resync, zrzuty, „graj
   dalej”) — WP-42 / WP-43. `Divergence` przychodzi raz na gracza i epokę; pierwszy różny takt — `FirstDivergence()`.
9. **Wirtualny partner** zostaje narzędziem: `SHERWOODFIX_COOP_PEER=echo` (gra przeciw sobie), `ref:NAME:TAG` (porównanie
   z przebiegiem wzorcowym w lockstepie, partner z przodu), `co ls peer freeze|lag`, `co ls inject`, `co ls burst`.
   W dwóch instancjach wyłączyć (bez zmiennej jest wyłączony; poza trybem testowym nie istnieje).
10. `Cmd::ResetQueue` czyści już tylko otwartą ramkę; ramki zamknięte poszły do innych i się wykonają (szybki odczyt
    kończy epokę wczytaniem — ramki giną z nią).
