# WP-01a — Laboratorium 1 (2026-11-29)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: katalog budowy, siedem zmian testowych w DLL (§6.1), lustra z `1045\`,
start z katalogiem roboczym, stop po PID, `-Smoke`, zestaw F1. Kryterium: A0.2. Oznaczenia jak w planie:
[K] z kodu, [Z] zmierzone, [N] niesprawdzone.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `tools\coop_lab.ps1` (nowy) | `-MakeFixture`, `-Setup`, `-ResetSaves`, `-Deploy`, `-Start`, `-Stop`, `-Status`, `-Smoke`, `-BadCwdTest` |
| `tools\hctl.ps1` | parametr `-Root <folder z Game.exe>` (domyślnie katalog projektu); reszta bez zmian |
| `tools\testcfg\coop_A.ini`, `coop_B.ini` | 1280×720, HD wyłączone w całości, `VSync=0`, `FramesPerTick=1`, `Smooth*=0`, okno 1280×720 |
| `tools\testcfg\coop_hd.ini` | konfiguracja gracza (2560×1440, HD) z `VSync=0` — do przebiegów z `-HdRoot` |
| `src\test_harness.cpp` | strażnik katalogu (1), zdarzenia bez nazwy (3), strażnik „gracz ma pierwszeństwo” (5), `LabName()`, nowe pola `stat` |
| `src\window_manager.cpp` | tytuł okna z dopiskiem — hak IAT `SetWindowTextA` (2) |
| `src\diag.cpp` | dziennik pełnych ścieżek w haku `CreateFileA` (7), licznik otwarć poza lustrem |
| `src\ddm\ddm_hd.cpp` | `SHERWOODFIX_HDROOT` (4): `hd\maps`, kolektory wyłączone; `DDM::HD::HdBaseFolder()` |
| `src\ddm\ddm_present.cpp` | `SHERWOODFIX_NOPRESENT` (6); `hd\maps4k` przez `HdBaseFolder()` |
| `coopmirror\A`, `coopmirror\B`, `coopmirror\fixtures\F1` | lustra (po 1 009 MB, 2 602 pliki) i zestaw F1 — nieśledzone |

Budowa: `tools\out\coop\build` (linia konfiguracji z §8.1; opcji `SHERWOODFIX_COOP` jeszcze nie ma w `CMakeLists.txt` —
CMake ostrzega, że zmienna jest nieużyta). Oddany `winmm.dll`: 885 248 bajtów, SHA-256 `40A38CEFDD07E124…`
(dzienniki budowy `tools\out\coop\wp01a\build_1..3.log`, zero ostrzeżeń kompilatora).

### Siedem zmian w DLL — gdzie i kiedy działają
Wszystko za `TestHarness::Enabled()` (`SHERWOODFIX_TEST=1`); pozycje 1, 5, 7 dodatkowo za `SHERWOODFIX_LAB=<nazwa>`
(`TestHarness::LabName()`, nazwa: litery, cyfry, `_`, `-`, do 19 znaków). Gra uruchomiona zwyczajnie nie wchodzi w żadną
z tych ścieżek [K].

1. **Strażnik katalogu** — `TestHarness::Init()` (w `DllMain`, przed pierwszym otwarciem pliku przez grę): katalog
   bieżący porównywany z katalogiem `Game.exe` po tożsamości katalogu (numer woluminu + numer pliku), w razie braku
   danych — po zapisie ścieżki. Różnica → wpis `LAB <n>: the working directory "…" is NOT the folder of Game.exe "…"`
   i `TerminateProcess`, **kod wyjścia 4**.
2. **Tytuł okna** — hak IAT `0x0067723C` (`SetWindowTextA`, jedyne wywołanie `0x005E3F58`): tytuł + ` [lab <n>]`, bez
   `SHERWOODFIX_LAB` + ` [test]` (decyzja: we wszystkich trybach testowych — żaden skrypt nie szuka okna po tytule,
   sprawdzone `grep` po `tools\`). Dodatkowo `Hook_CreateWindowExA` nie przepuści tytułu gry przy tworzeniu okna.
   Gdy haka nie da się założyć w instancji laboratorium → **kod 7**.
3. **Zdarzenia bez nazwy** — hak IAT `0x006771F8` (`CreateEventA`) zakładany w `TestHarness::Init()`; każde wywołanie
   idzie z `lpName = NULL`. W każdym trybie testowym. W instancji laboratorium brak haka → **kod 6**.
   `stat` pyta Windows (`NtQueryObject`: typ + nazwa obiektu), a nie powtarza tego, o co prosił hak.
4. **`SHERWOODFIX_HDROOT`** — wartość: folder `hd` projektu albo folder, który go zawiera. `ddm_hd.cpp` czyta stamtąd
   `hd\maps`, `ddm_present.cpp` — `hd\maps4k`; `WorkFolder()` zwraca wtedy `""`, więc wszystkie kolektory (`hd\work`)
   są wyłączone. **Niepełne — patrz §4.**
5. **Gracz ma pierwszeństwo** — sprawdzenie w `Init()` i wątek co 2 s: lista procesów `Game.exe` (Toolhelp) +
   `EnumWindows` / `IsWindowVisible`; nie wymaga dostępu do cudzego procesu (działa wobec gry z uprawnieniami
   administratora [K]). Widoczne okno innego `Game.exe` → wpis `LAB <n>: another Game.exe (PID …) shows a window`
   i `TerminateProcess`, **kod 5**.
6. **`SHERWOODFIX_NOPRESENT=1`** — pomija `IDXGISwapChain::Present`, w zamian `ID3D11DeviceContext::Flush()`
   (bez niego — pomiar w §3). Zrzuty `-Shot` / `-ShotOut` działają dalej.
7. **Dziennik pełnych ścieżek** — dla każdego `CreateFileA` gry: ścieżka z `GetFinalPathNameByHandleA` (dla
   nieudanych otwarć `GetFullPathNameA`) porównana z katalogiem `Game.exe`. Linie `LAB path [bks|Savegame|
   Campaign.bck|language] read|write "<jak podała gra>" -> <pełna ścieżka>` — pierwszy odczyt i pierwszy zapis każdego
   pliku; każde otwarcie poza katalogiem → `[WARN] LAB path OUTSIDE the folder of Game.exe …`.

Nowe pola na końcu odpowiedzi `stat` (wcześniejsze pola bez zmian):
`tick=<licznik [E+0x4A94]> lab=<nazwa|-> fileOpens=<n> fileOutside=<n> events=<wywołań> eventsUnnamed=<n> eventsNamed=<n>
eventsClosed=<n> eventNames=<nazwy, o które prosiła gra, przez |>`.

### `tools\coop_lab.ps1`
- Lustro = jawne listy w skrypcie: 11 plików z katalogu głównego (`Game.exe`, `binkw32.dll`, `Fmod.dll`, `ddraw.dll`,
  `dxcfg.ini`, `SDL.dll`, `msvc?90.dll`, manifest, `Campaign.bck`), 8 folderów `DATA\` (`Animations`, `Characters`,
  `Configuration`, `Interface`, `Levels`, `Musics`, `Sounds`, `Text`), 3 pliki `DATA\` (`robinhood.bks`, `.dic`,
  `SaveGame.exe`), `1045\Data`. `DATA\Savegame` z zestawu. Nie trafiają: `winmm.dll`, INI i log gracza, `hd\`,
  `backups\`, `src\`, `tools\`, `docs\`.
- Kopiowanie: `robocopy` z `/E /XJ` albo z listą nazw plików — nigdy `/MIR`, `/PURGE`, `/MOV`. Przed każdym zapisem
  i kasowaniem: ścieżka musi leżeć w `coopmirror\`, żaden element od `coopmirror\` w dół nie może być dowiązaniem
  (`Assert-Inside`, `Assert-NoLinks`). Kasowanie tylko plików, pojedynczo, z wyliczonej listy (`Remove-Listed`):
  zapisy lustra przy `-ResetSaves` / `-Setup` / `-Smoke`, pliki kanału poleceń i `lab.pid` przy starcie / stopie.
- Wolne miejsce: rozmiar jednego lustra × liczba nowych + 2 GB; inaczej odmowa.
- `-Deploy`: DLL tylko z `tools\out\coop\` (domyślnie `build\Release\winmm.dll`, inna budowa: `-Dll`), INI
  `tools\testcfg\coop_<nazwa>.ini` (inny: `-Ini`) → `coopmirror\<nazwa>\SherwoodFix.ini`. Instancja czyta i zapisuje
  tę kopię — po zmianie pliku w `tools\testcfg` trzeba wgrać ponownie.
- `-Start`: przed każdą instancją `Get-ForeignGame` — **odmowa, gdy działa jakikolwiek `Game.exe` spoza `coopmirror\`**
  (widoczny = gra gracza; ukryty = cudzy test). Ścieżkę procesu daje `QueryFullProcessImageName` (działa też dla
  procesu z uprawnieniami administratora), okna — `EnumWindows`. Zmienne ustawiane na czas `Start-Process` i
  przywracane w `finally`. PID w `coopmirror\<nazwa>\lab.pid`; poprzedni log → `SherwoodFix.prev.log`.
- `-Stop`: procesy, których plik to `coopmirror\<nazwa>\Game.exe`: najpierw `quit` kanałem, po 8 s `Stop-Process -Id`.
- `-Smoke`: zapisy z zestawu → start → ominięcie pokazu slajdów i filmu (Esc tylko przy `internal=640x480`) → „Graj!”
  (środek + 234, −27) → czekanie na `engine=1 map=…` → „Kontynuuj” (środek + 236, +14) → N taktów z ruchem kamery
  strzałkami co 10 s → kontrole (`stat`, `FindWindowA`, `audio_check.ps1`, log) → stop. Werdykt `PASS` / `FAIL` /
  `DEFERRED` (za mało taktów przy tempie poniżej `-MinTickRate`, domyślnie 15/s, i żadnego innego błędu).
  Wynik: `tools\out\coop\lab\smoke_<data>.txt` + kopie logów instancji.

### Zestaw F1
`coopmirror\fixtures\F1\Savegame` = `backups\savegame_before_test_2026-11-19_001950` (kopia zapisów zrobiona
2026-11-19 00:19:50, tuż przed pierwszą sesją sondy — `tools\out\harness\coop_explore1_*` z 00:25; ten sam `Continue`
ma kopia z 2026-11-18 23:04). Skróty: `coopmirror\fixtures\F1\fixture.txt` (`Continue` 219 096 B `7BBF34A0…`).
[Z] po wczytaniu: `map=2944x2176`, licznik taktów 11 654, jeden bohater (Robin), cel „Robin musi przedostać się do
zamku, by odnaleźć Godwina”, menu pauzy — zrzut `coopmirror\A\tools\out\lab_loaded.png`.

## 2. A0.2 — wynik

Przebieg na oddanej budowie: `tools\out\coop\lab\smoke_20261129_200911.txt` (+ `_A.log`, `_B.log`).

| Punkt | Wynik | Dowód |
|---|---|---|
| dwie ukryte instancje, F1, po 2 000 taktów | PASS: A 2 026, B 2 025 taktów w 81 s, obie 25,0 taktu/s | `smoke_20261129_200911.txt`; wcześniej na budowie 2: `smoke_20261129_195917.txt` |
| cudzy katalog roboczy → koniec z wpisem | PASS: kod wyjścia 4, wpis `[ERROR] LAB A: the working directory … is NOT the folder of Game.exe`, w obcym katalogu 0 plików | `tools\out\coop\wp01a\badcwd_A.log` (`coop_lab.ps1 -BadCwdTest`; obcy katalog = pusty `coopmirror\_wrong_cwd`, nie folder gracza) |
| pełne ścieżki `.bks`, `Savegame`, `Campaign.bck`, `1045\` w lustrze | PASS: 19 linii `LAB path` na instancję, wszystkie pod `coopmirror\<n>\`; `fileOutside=0` z 611 / 606 otwarć | linie `A\|`, `B\|` w pliku wyniku |
| skróty plików gracza przed i po | PASS: 15 plików `DATA\Savegame`, `Campaign.bck`, `SherwoodFix.ini`, `SherwoodFix.log`, `winmm.dll` — identyczne; `DATA\Configuration` też; `save_backup.ps1 -Check`: `saves unchanged` | `tools\out\coop\wp01a\user_hashes_before.txt` / `_after.txt`, `user_config_hashes_*.txt`, `user_root_listing_*.txt` |
| `stat`: trzy zdarzenia bez nazwy | PASS: `events=3 eventsUnnamed=3 eventsNamed=0 eventNames=Wake up\|Mouse Event\|Keyboard Event` w obu | plik wyniku, linie `A stat`, `B stat` |
| `FindWindow` z tytułem gry = 0 | PASS: `FindWindowA("SBDRAW", "Robin Hood - Legend Of Sherwood") = 0` przy dwóch działających; okna mają `[lab A]`, `[lab B]`, ukryte | plik wyniku |
| obie „no audio session” | PASS (`audio_check.ps1 -ProcessId`, 3 s) | plik wyniku, linie `A audio`, `B audio` |
| brak `File open FAILED` | PASS: 0 trafień w 17 zapisanych logach instancji; także 0 × `EXCEPTION`, 0 × `LAB path OUTSIDE`; jedyna linia `[ERROR]` to zamierzony wpis strażnika katalogu | `tools\out\coop\lab\*.log`, `tools\out\coop\wp01a\*.log` |

Poza A0.2, sprawdzone przy okazji:
- **Pierwszeństwo gracza** [Z]: atrapa `Game.exe` z oknem poza ekranem → instancja A skończyła się sama po **1 s**
  (`tools\out\coop\wp01a\single_A_and_player_priority.log`, ostatnia linia). Atrapa: `tools\out\coop\wp01a\dummy\
  Game.exe` (źródło obok, `DummyGame.cs`; argument = sekundy życia) — gotowa do A0.3.
- **Rejestr** [Z]: `HKLM\…\Spellbound Software\Robin Hood 1.0\Path` bez zmian (folder gracza); klucz w `VirtualStore`
  nie powstał.
- **Katalog główny gry** [Z]: nic nie przybyło poza `coopmirror\` (`user_root_listing_before/after.txt`).

## 3. Pomiary dodatkowe

| Co | Wynik | Plik |
|---|---|---|
| `NOPRESENT`, konfiguracja luster, 2 instancje | 25,0 taktu/s od początku, `Work` 1,6 ms | `tools\out\coop\lab\smoke_20261129_200658.txt` |
| `NOPRESENT` **bez** `Flush`, konfiguracja gracza (`coop_hd.ini`, `-HdRoot`) | zbiór roboczy 2 874 MB, okresy 1–3 taktów/s (`Flip` 240–760 ms na takt) | `tools\out\coop\wp01a\hd_nopresent_without_flush_A.log` |
| `NOPRESENT` z `Flush`, konfiguracja gracza | pierwsze ~15 s ok. 10 taktów/s (`Work` 45 ms), potem 25,0; zbiór roboczy 657 MB | `…\hd_nopresent_flush_A.log`, `smoke_20261129_200437.txt` |
| z `Present`, konfiguracja gracza | 25,0 taktu/s od początku, 289 MB | `…\hd_present_A.log`, `smoke_20261129_200551.txt` |
| `HDROOT` | `HD: 4 background variant(s) in hd\maps: aomr, dat2, sgi, ultrasharp; showing: dat2`, `upscaled background hd\maps\dat2\7d8592c1fe401703.hdmap in use`; stan `hd\work` i dat `hd\*` przed i po równy | logi jw.; `…\hd_before_hdroot_run.txt` / `hd_after_hdroot_run.txt`; zrzut `coopmirror\A\tools\out\lab_hd_state.png` |
| `-Setup` dwóch luster | 6 s, 2,0 GB | — |

## 4. Co nie wyszło, ograniczenia, decyzje

1. **`HDROOT` obejmuje tylko tła** (`hd\maps`, `hd\maps4k`). Postacie, czcionki, menu, części menu i minimapy
   czytają spod katalogu `Game.exe` przez własne `GameDir()` w `ddm_hd_sprites.cpp:375`, `ddm_hd_font.cpp:34`,
   `ddm_hd_menu.cpp:329`, `ddm_hd_patch.cpp:93` — pliki spoza listy WP-01a, nie ruszone. W logu lustra:
   `HD sprites: no store 'dat2'`. Do WP-INT: w tych czterech plikach `GameDir() + "hd\\…"` → `DDM::HD::HdBaseFolder()
   + "hd\\…"` (zapis do `tools\out\harness` zostaje przy `GameDir()`). Bez tego przebiegi „konfiguracja gracza” (A1.2 c)
   mają tła HD i postacie 2× z oryginału.
2. **Nagłówki nie są na liście WP-01a**, więc `TestHarness::LabName()`, `Diag::LabFileStats()` i
   `DDM::HD::HdBaseFolder()` są zadeklarowane w plikach `.cpp`, które ich używają (z komentarzem). Do WP-INT:
   przenieść do `test_harness.h`, `diag.h`, `ddm\ddm_hd.h`.
3. **Próba A0.1 („nagranie sondy na DLL 1.3.8 i powtórka na budowie”) nie została zrobiona.** DLL 1.3.8 nie ma zmian
   2 i 5 — uruchomiony w lustrze dałby okno z tytułem gry i brak strażnika, czyli dokładnie to, czego pakiet miał
   nie dopuścić. Opcji `SHERWOODFIX_COOP` jeszcze nie ma, więc „dwie budowy” to dziś jedna. Zrobione z A0.1: `-Smoke`
   bez błędów (2 000 taktów). Propozycja: wzorcem do powtórek w WP-00 niech będzie budowa WP-01a (nagranie sondy w
   lustrze), a porównanie z 1.3.8 w katalogu gry zrobi sesja główna.
4. **`NOPRESENT` przy zablokowanym ekranie** — [N]: ekran nie był zablokowany, więc sam zysk (4 kl./s → 25) nie jest
   zmierzony; zmierzone tylko, że przełącznik nie psuje tempa w konfiguracji luster. W konfiguracji gracza kosztuje
   wolny start (tabela §3).
5. **Pierwszy `-Smoke` dał FAIL instancji A z winy skryptu** (`smoke_20261129_195545.txt`): chwila przed pokazem
   slajdów ma już `internal=1280x720`, skrypt wziął ją za menu i kliknął w pokaz. Poprawione (menu = wyjście z 640×480
   po tym, jak się w nim było). Ten sam wyścig jest w `tools\htest.ps1:80–94` (nie mój plik).
6. **Drugi klik „Kontynuuj”** w konfiguracji gracza trafiał w świat (pierwsze takty po wczytaniu trwały ponad 0,8 s
   okna sprawdzenia) — teraz jeden klik i do 15 s czekania na pierwszy takt.
7. **`Flush` zamiast samego pominięcia `Present`** — odstępstwo od litery §3.4 („pomija samo Present”), wymuszone
   pomiarem z §3.
8. Mapowanie pliku `"bank"` (`0x005F5E30`, §2.4) dalej ma wspólną nazwę — poza zakresem siedmiu zmian, nie ruszane;
   dwie instancje z tym samym `.bks` działały razem bez błędów [Z], samo współdzielenie [N].
9. Znacznik `Local\SherwoodFixTestInstance` zostaje wspólny dla wszystkich trybów testowych (celowo: `gamectl.ps1
   -Start` odmawia wtedy startu testu w katalogu gracza). Kanał poleceń i log są liczone od katalogu `Game.exe`, więc
   każde lustro ma własne (`coopmirror\<n>\tools\out\harness\`, `coopmirror\<n>\SherwoodFix.log`) — nazw nie trzeba
   było zmieniać.

## 5. Nowe adresy i fakty

| Adres / fakt | Co | Skąd |
|---|---|---|
| `0x005F7C30` | katalog bazowy gry = `GetCurrentDirectoryA` (IAT `0x006771A0`), zapamiętany w napisie `0x006C13F0` (flaga `0x006C140C`) | [K] `rh.py func` |
| `0x006BA018` „\Data\Configuration\release.log”, użycia `0x005F7E36`, `0x005F7F44` | gra pisze ten plik przy starcie względem katalogu bieżącego — w lustrze trafia do lustra | [K]; [Z] skrót pliku gracza bez zmian |
| `0x0061E516`, `0x005F0A8C`, `0x005F0A9B` | adresy powrotu trzech `CreateEventA`: „Wake up” (pierwsze — przy starcie gry, jeszcze przed oknem), „Mouse Event”, „Keyboard Event” (start wątku wejścia, przed pokazem slajdów) | [Z] log lustra |
| `0x0061E4F0` | konstruktor zdarzenia z nazwą; jedno wywołanie `0x005521D6` (funkcja ~`0x00552150`) | [K] `rh.py xrefs` |
| `0x004091D8` | jedyne `RegQueryValueExA` (wartość `Language`); klucz `0x006A6DB4` „Software\Spellbound Software\Robin Hood 1.0” | [K] |
| brak importu `OpenEventA`, `ResetEvent`, `PulseEvent` | zdarzenia są używane tylko przez uchwyt — nazwa nie jest potrzebna | [K] `rh.py imports` |
| `Game.exe` importuje: ADVAPI32, AVIFIL32, DDRAW, DINPUT, GDI32, KERNEL32, USER32, WINMM, binkw32, fmod, ole32 | lista plików lustra | [K] |
| start misji z „Continue” | gra czyta i od razu zapisuje `Campaign.bck`, zapisuje `Restart` i `Restart_t` — zapisy lustra różnią się od zestawu po pierwszym wczytaniu | [Z] linie `LAB path … write` |
| 1280×720 | „Graj!” (874, 333), „Kontynuuj” w menu pauzy (876, 374) — ten sam wzór co w 2560×1440: środek + (234, −27) / (236, +14) | [Z] zrzuty `coopmirror\A\tools\out\lab_menu.png`, `lab_loaded.png` |
| okno gry | klasa `SBDRAW`; drugie okno procesu: `IME` „Default IME” (ukryte) | [Z] |

## 6. Dla następnych pakietów

- **WP-01b**: kolejność do A0.3 — najpierw `-Start`, potem atrapa (`-Start` odmawia, gdy atrapa już działa). Sonda
  jest aktywna w instancjach laboratorium (`COOP PROBE (test mode only): … hooked` w logu); jej pliki powstają w
  `coopmirror\<n>\tools\out\harness\`. Sterowanie: `tools\hctl.ps1 -Root coopmirror\A -Cmd "coop stat"`. `-Smoke -Keep`
  zostawia instancje w misji F1. `-Start` nie przekazuje jeszcze zmiennych `SHERWOODFIX_COOP…` (dojdą z WP-00).
  `-Smoke` zawsze przywraca zapisy z zestawu (`-NoReset` wyłącza). W PowerShell 5.1 `[pscustomobject]` nie ma
  `.Count` — wyniki funkcji skryptu brać w `@( )`.
- **WP-00**: `stat` ma `tick=`; kody wyjścia 4–7 są zajęte przez laboratorium; trzy deklaracje do przeniesienia
  do nagłówków (§4 pkt 2).
- **Sesja główna**: `coopmirror\` zajmuje 2,0 GB na dysku G: (wolne po pracy ~115 GB). Tytuł ukrytego okna testu
  w katalogu gracza to teraz „… [test]”.
