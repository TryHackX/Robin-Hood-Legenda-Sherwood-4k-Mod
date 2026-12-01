# WP-LAN-2 — poprawki po pierwszej próbie dwóch ludzi (PC + laptop, 2026-12-01)

Pakiet naprawczy po pierwszym ludzkim teście paczki `release\coop\SherwoodCoopLAN.zip` (WP-LAN-1). Oznaczenia jak w
planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Logi próby: `tools\out\coop\lan_test1\` (HOST, KLIENT). Wyniki:
`tools\out\coop\wplan2\`, raporty laboratorium `tools\out\coop\lab\pair_20261201_17*`. Nic nie zatwierdzone.

## 1. Przyczyny [Z z logów próby + K]

| Objaw | Przyczyna |
|---|---|
| Klient przeszedł WELCOME i wczytał SYNC 1 (obóz HQ), ale nie wysłał `SYNC_READY`; PC trzymał takt 0 przez 90 s, potem `PARK` i gra sam; to samo przy SYNC 2 (start misji z obozu przez V) | Archiwum haszu pełnego (`coop_deep_archive.bin`) i `coop_sync.txt` szły do `<gra>\tools\out\harness\` — folderu, który jest tylko u dewelopera i w laboratorium (tworzy go harness trybu testowego). Na laptopie `fopen` gry padł (log klienta, linia 413: „the game's fopen(...) failed - no full hash”), H0 = „NOT taken”, a `ClientReady` milcząco czekał na H0, którego nigdy nie będzie. Na PC folder istniał (folder projektu), więc gospodarz działał. Laboratorium tego nie złapało, bo każde lustro dostaje `tools\` od harnessu. |
| Długa „zwiecha” PC | Brak komunikatu porażki w protokole: gospodarz mógł się dowiedzieć tylko z limitu 90 s. Tak samo porażka H0 samego gospodarza: `HostTryStart` trzymał takt 0 bez końca (gałąź „no H0 of a load yet”). |
| 4 kliknięcia PC bez żadnego skutku: `category 1 code 3 param 256` i `param 4` „NOT SENT … parameter out of its range” (log hosta 782, 786, 931, 934) | To **środkowy przycisk myszy** (wciśnięcie kółka). `Pointer::Update` `0x00628210` buduje słowo przycisków `[ptr+0xA4]`: lewy 0x01 klik / 0x08 dwuklik / 0x40 trzymany, prawy 0x02 / 0x10 / 0x80, **środkowy 0x04 klik / 0x20 dwuklik / 0x100 wciśnięcie** (`or byte [esi+0xA5],1`). Lista dozwolonych WP-21c przyjmowała tylko podzbiór 0xDB, więc zdarzenie z bitem środkowym (także w połączeniu z lewym / prawym, np. 0x140) było odrzucane w całości u nadawcy, a w lockstepie niewysłane = niewykonane nawet lokalnie. |

## 2. Poprawki [K]

1. **Folder roboczy co-op** — `Coop::WorkDir()` (`src\coop\coop.cpp`, `coop.h`): `<gra>\coop\` tworzony na żądanie
   (`CreateDirectory` + próbny plik `FILE_FLAG_DELETE_ON_CLOSE`), gdy się nie da — `%TEMP%\SherwoodCoop\`; „brak” tylko,
   gdy oba zawiodą (log `[ERROR]`, H0 wtedy z powodem „BRAK FOLDERU ROBOCZEGO CO-OP”). Linia w logu przy starcie:
   „Coop: the work folder … is …”. Tam idą pliki prawdziwej sesji: archiwum haszu pełnego (`coop_hash.cpp`) i
   `coop_sync.txt` (`coop_sync.cpp`). `Coop::TestDir()` = `tools\out\harness\` tylko w trybie testowym (harness sam go
   tworzy), poza nim = `WorkDir()`; z niego biorą ścieżki wyłącznie wyjścia testowe: `coop_hash` (sesje testowe,
   zrzuty, spisy), `coop_cam`, `coop_view`, `coop_test`, `coop_trap`, `coop_det` (spisy `rand`), kopia profili
   `co profile save`; `coop_session` (`_ls.txt`, `coop_hello_*.bin` — tylko sesje testowe / tryb testowy),
   `coop_barrier`, `coop_contest` przez `Hash::OutDir()` (= `TestDir()`). Audyt `grep tools\\out\\harness` w `src\coop`:
   zero stałych ścieżek. Poza modułem co-op zostają (narzędzia dewelopera, nie sesja): `src\coop_probe.cpp` (sonda
   badawcza), `ddm_hd.cpp` / `ddm_hd_menu.cpp` (zrzuty HD), `test_harness.cpp`.
2. **Bez cichego zawieszenia SYNC** (`coop_session.cpp`, `coop_sync.cpp/.h`, `coop_valid.h`, `coop_lan.cpp`):
   - `Sync::LoadInfo` ma `h0Tried` i `h0Why` (H0 spróbowane i nieudane ≠ jeszcze nie spróbowane);
   - klient: `ClientReady` wysyła `SYNC_READY` ze statusem **`RS_H0` (4)**, gdy plik SYNC wczytany, a H0 się nie udało,
     i `RS_LOAD`, gdy gra odmówiła wczytania — także z pulsu sieci (odmowa nie zostawia poziomu, więc etap 260 nie
     przyjdzie);
   - gospodarz: porażka klienta własnej maszyny (`RS_STORE` / `RS_LOAD` / `RS_H0`) = `SYNC_ABORT` **od razu, bez
     ponowienia z tym samym plikiem** (inny H0 i uszkodzony plik nadal mają jedno ponowienie), epoka bez niego, `PARK`;
   - własna porażka H0 gospodarza (`HostAloneNoH0`): każdy przyjęty klient dostaje od razu **`SYNC_ABORT` z powodem 4**
     (sync id 0) i `PARK`, gospodarz gra sam (nigdy zamrożony takt 0); po końcu takiej epoki bez nowego wczytania — resync;
   - napis stanu na **obu** ekranach: „CO-OP: SYNC NIEUDANY - powód” (`LanState::syncFail`), np. PC: „GRACZ 1: BRAK HASZU
     H0 PO WCZYTANIU - GRASZ SAM; WCZYTAJ ZAPIS, BY SPROBOWAC PONOWNIE”, laptop: „BRAK HASZU H0 PO WCZYTANIU (…) -
     GOSPODARZ GRA SAM; PONOWI PRZY SWOIM WCZYTANIU”; znika przy następnym SYNC i przy epoce z drugim graczem; limit 90 s
     zostaje tylko dla braku odpowiedzi (też z napisem);
   - **ponowienie**: każde kolejne wczytanie gospodarza (albo `co resync`) oferuje SYNC zaparkowanemu klientowi.
   - **protokół 6** (`kSessionProto`, `coop_valid.h`): status `SYNC_READY` ≤ `RS_H0`, inaczej `V_CTL` i rozłączenie;
     powód `SYNC_ABORT` 1..4 i ponowienie 0/1, inaczej klient wychodzi („a SYNC_ABORT out of its bounds”).
3. **Środkowy przycisk myszy** — klasa SYMULACJA, lista dozwolonych rozszerzona: `PR_BUTTONS` = podzbiór
   `kButtonFlags = 0x1FF` (wszystko, co daje prawdziwa mysz). Sprawdzone procedury [K]: tłumacz `0x005460C0` (kod 3:
   `and 0x49` w `0x00546894`, `and 0x92` w `0x005469E0`) i słuchacz silnika (`0x004DC9B4`, `0x004DC9E0`) rozdzielają
   tylko po tych maskach; dla każdej wartości oba najpierw mapują wskaźnik na świat (`0x004DEE70`, `0x004DEBF0`) — to
   samo robi dozwolony już ruch (podtyp 1). Bity środkowe nie dają żadnej nowej ścieżki, więc nie da się nimi nic
   nadużyć; zdarzenie idzie w ramce i wykonuje się u wszystkich w tym samym takcie (gra bez moda też nic z nim nie
   robi poza tym mapowaniem). Inne flagi kategorii 1: ruch (podtyp 1) param 0, podtyp 2 param 0..2 — bez zmian.
4. **Laboratorium i paczka**: `coop_lab.ps1` — `coop_sync.txt` z `<lustro>\coop\` (`Get-CoopWorkDir`); w `-Auto` po
   dołączeniu klienta „Kontynuuj” na PC jeszcze raz, dopóki napis prosi o zamknięcie menu pauzy (w obozie F3 menu
   pauzy otwiera się dopiero po starcie sieci — liczenie manifestu danych ~2 s na wątku gry — i pierwszy klik
   przepadał). `coop_lan\lan.ps1` — `coop_sync.txt` do WYNIK z `coop\`, folder `coop\` (gdy go nie było) usuwany po
   próbie; komunikaty Zapory: sieć publiczna nie przeszkadza, zaznaczyć „Sieci publiczne”. `coop_lan.ps1` — czysta
   kopia gospodarza bez `tools\` i `coop\`, raport do `wplan2`. `CZYTAJ.txt`, `docs\coop\TEST_LAN_PL.md` — Zapora
   (profil publiczny zostaje), obóz i V, napis „SYNC NIEUDANY”.

## 3. Dowody [Z]

Każdy start poprzedzony `Get-Process Game` (gry użytkownika nie było); tylko lustra z własnymi katalogami roboczymi;
sieć 127.0.0.1; cisza — `audio_check.ps1` „no audio session” (pary obóz i V, powtórka porażki H0 klienta, próba na
sucho); instancje kończone po PID (`quit`, potem PID).
Budowy (`tools\out\coop\wplan2\build.ps1`, linia §8.1, 0 ostrzeżeń): ON `tools\out\coop\build` **`D2782FD148952BE0…`**
(1 367 552 B), OFF `tools\out\coop\build_off` `C8DAE153E0C02781…` (886 784 B).

**Maszyna gracza w laboratorium**: `tools\` i `coop\` luster A i B odsunięte (`wplan2\notools.ps1 -Aside` →
`wplan2\aside\`), po testach wróciły (`-Restore`; to, co zrobiły przebiegi: `wplan2\run_A|B_tools|coop_20261201_173924\`).
`tools\` w lustrze tworzy już tylko harness trybu testowego (jego `cmd.txt` / `ack.txt` i wyjścia testowe); plików
prawdziwej sesji pod `tools\` — **0** we wszystkich przebiegach (`wplan2\check_camp.txt`, `check_v.txt`,
`check_final_fail_runs.txt`); archiwum i `coop_sync.txt` w `<lustro>\coop\`.

| Test | Przebieg | Wynik |
|---|---|---|
| Start w obozie (jak „Kontynuuj” użytkownika) | `coop_lab.ps1 -Pair -Auto -Names A,B -Fixture F3 -LoadSlot Continue -HostRec -Session l2camp -Ticks 600` | **PASS** — SYNC 1 przez obóz HQ w 1,5 s od oferty, H0 obu `core 92F0077316FE01B4`, epoka 1 z graczami 0,1; 734 hasze porównane, 0 różnic; cisza obu (`lab\pair_20261201_173026_l2camp_play.txt`). Pierwsza próba (`…172735…`) stanęła na menu pauzy gospodarza otwartym po kliknięciu skryptu — poprawka skryptu, nie DLL (napis mówił „ZAMKNIJ MENU PAUZY”). |
| Start misji z obozu przez V | ta sama para F3 (`-Session l2v -Keep`), na PC: V (1253,124) → „Tak” (609,409) → odprawa V (640,529) | **PASS** — koniec epoki 1 („the level ended”, 630 haszy, 0 różnic), resync gospodarza → SYNC 2 (misja EZ, 118 086 B) w 1,0 s, H0 obu `core 87CC052AFADC2AF9`, epoka 2 z graczami 0,1; potem gra 2 144 takty, **0 różnic** (`lab\pair_20261201_173203_l2v_play.txt`, zrzuty `wplan2\v1.png`–`v3.png`). W epoce 2 gospodarz wysłał trzy zdarzenia środkowego przycisku (`co corrupt ev 1 3 256 0`, `… 4 0`, `… 321 0` = 0x141): klient przyjął wszystkie (`recvRefused=0`, `execRefused=0`), hasze dalej równe. |
| H0 klienta pada celowo | F2, `-ClientEnv SHERWOODFIX_COOP_H0FAIL=1` (tylko tryb testowy) | **PASS** — klient 17:35:26.660 `SYNC_READY` status 4, gospodarz 10 ms później `SYNC_ABORT` bez ponowienia, epoka sama + `PARK` 2,3 s po ofercie (zamiast 90 s); napisy: PC „SYNC NIEUDANY - GRACZ 1: BRAK HASZU H0 PO WCZYTANIU - GRASZ SAM; …”, laptop „SYNC NIEUDANY - BRAK HASZU H0 PO WCZYTANIU (TEST: H0FAIL) - GOSPODARZ GRA SAM; …”. Ponowienie: `co resync` na PC → SYNC 2 do zaparkowanego klienta, znowu odrzucony od razu (124 ms od oferty). Powtórzone z zachowaniem logów (`wplan2\h0fail.ps1 -Who client`): epoka sama 2,3 s po ofercie, ponowienie 129 ms, cisza obu (`wplan2\h0fail_client.txt`, `h0fail_client_A.log`, `h0fail_client_B.log`). |
| H0 gospodarza pada celowo | F2, `-HostEnv SHERWOODFIX_COOP_H0FAIL=1` | **PASS** — PC gra sam od razu (bez trzymania taktu 0); dołączenie klienta → resync → H0 znowu nieudane → `SYNC_ABORT` powód 4 i `PARK` do klienta w tej samej chwili; napisy: PC „GOSPODARZ: BRAK HASZU H0 (TEST: H0FAIL) - GRASZ SAM; WCZYTAJ ZAPIS PONOWNIE”, laptop „GOSPODARZ NIE MA HASZU H0 - GOSPODARZ GRA SAM; …” (`check_final_fail_runs.txt`). |
| Próba na sucho paczki | `tools\coop_lan.ps1 -Proba -ProbaTakty 1200` na czystych kopiach bez `tools\` (`coopmirror\lanhost`, klient „kopia” z B) | **PASS** — oba skrypty kod 0, epoka z oboma, zero różnic haszy; pliki i wpisy folderu gospodarza przed = po (folder `coop\` usunięty), folder B przed = po, kopia klienta usunięta; WYNIK obu ma teraz `coop_sync.txt` (w próbie 1.12 klient go nie miał) z `H0 … ok=1`, `core AD4300345E5428D7` u obu; log klienta: „the work folder … is <PAKIET>\_robocze\gra\coop\”; bez nazw, ścieżek i hasła; cisza obu (`wplan2\proba_20261201_174106.txt`). |

Paczka: `release\coop\SherwoodCoopLAN.zip` — **720 368 B**, 8 plików, SHA-256 `8DE152694249D2EB…`, `winmm.dll`
`D2782FD148952BE0…`.

## 4. A0.1

**PASS na obu budowach** (`tools\out\coop\wplan2\a01_final.txt`, skrypt `wplan2\a01.ps1` = WP-LAN-1, znaczniki
`a01offlan2` / `a01onlan2`). OFF `C8DAE153…`: `-Smoke` PASS (A 532, B 553 takty, `lab\smoke_20261201_174257.txt`),
powtórka `m1` ↔ `A/busy` `-Strict` PASS — wszystkie hasze i zrzuty elementów identyczne w 1 631 wspólnych taktach
(`lab\verdict_20261201_174536_m1_Abusy-Ba01offlan2.txt`). ON `D2782FD1…` z `Enabled=0`: `-Smoke` PASS (529 / 553,
`lab\smoke_20261201_174537.txt`), `m1` `-Strict` PASS (`lab\verdict_20261201_174815_m1_Abusy-Ba01onlan2.txt`); w logu
przebiegu (`lab\run_20261201_174638_B.log`) jedna linia `Coop:` („co-op OFF … no co-op hook”), 0 `Coop: lan`, 0 linii
folderu roboczego, 0 `[ERROR]`, w lustrach nie powstał `coop\` — `WorkDir()` woła tylko `Coop::Install()` z włączonym
co-op. Zrzuty elementów z powtórek (2 × 44 MB) skasowane po jawnej liście (`wplan2\deleted_dumps.txt`). Lustra A i B
mają na końcu ON `D2782FD1…` z `coop_A.ini` / `coop_B.ini` i swoje dawne `tools\`.

## 5. Pliki gracza

`wplan2\user_files_before.txt` = `user_files_after.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt` (23 pliki:
`winmm.dll`, INI, log, `DATA\Savegame`, `Campaign.bck` …, 0 różnic); `hd\`: 3 786 plików, 23 980 867 667 B, najnowszy
2026-11-23 23:54:16 = stan z WP-LAN-1 (`wplan2\hd_after.txt`, `wplan1\hd_after.txt`); w katalogu gry nie ma `coop\` ani
`Data\Savegame_coop`. `tools\deploy.ps1`, `src\build` (poza MinHookiem czytanym przez CMake) i `htest.ps1` nieużywane;
do folderu gry nic nie skopiowano; nic nie zatwierdzone, nic nie pobrane; na końcu żaden `Game.exe`.

## 6. Co inaczej w drugiej próbie (dla użytkownika)

1. Paczkę wypakować od nowa na obu komputerach (nowy `winmm.dll`, protokół 6 — stara paczka z nową się nie połączy).
2. Sieci na PC nie trzeba przełączać na „Prywatna”; w oknie Zapory zaznaczyć „Sieci publiczne” (reguła z pierwszej
   próby najpewniej już jest).
3. „Kontynuuj” w obozie jest w porządku: synchronizacja przejdzie, a misję zaczyna PC (V → „Tak” → odprawa); laptop
   wczytuje ją sam w ok. 1 s.
4. Gdy coś pójdzie źle, zamiast 90 s ciszy oba ekrany pokażą „CO-OP: SYNC NIEUDANY - powód” — zdjęcie napisu i ponowne
   wczytanie zapisu na PC.
5. Środkowy przycisk myszy (kółko) działa; WYNIK klienta ma teraz także `coop_sync.txt`.

## 7. Znane ograniczenia, nowe

1. Bez prawdziwego testu poza trybem testowym: laboratorium zawsze ma harness, który tworzy `tools\out\harness`. Dowód
   niezależności to brak plików sesji pod `tools\`, linia „work folder” i H0 z `coop\` także w kopii klienta paczki.
2. Napis stanu przy 1280 × 720 w obozie nachodzi na pasek drużyny u góry (kosmetyka, `v1.png`); przy 2560 × 1440 — [N].
3. Napis „ZAMKNIJ MENU PAUZY (KONTYNUUJ)” pojawia się też przy odprawie misji (każde okno gry trzyma takt).
4. Start sieci gospodarza liczy manifest danych na wątku gry (~2,2 s przy 1. starcie sesji) — krótka przycinka.
5. `coop_lab.ps1 -Keep` przy `-Pair` kończy raport wyjątkiem `ReadLines` (plik `_ls.txt` otwarty przez działającą grę);
   dowody tych przebiegów z logów luster.
