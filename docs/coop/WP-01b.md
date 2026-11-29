# WP-01b — Laboratorium 2 (2026-11-29)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: zestawy F2 i F3, werdykt z dwóch katalogów, wzajemny wpływ instancji,
pierwszeństwo gracza, pomiar tempa, scenariusze niezależne od rozdzielczości. Kryterium: A0.3. Oznaczenia jak w
planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Budowa DLL bez zmian (ta z WP-01a, `tools\out\coop\build`,
885 248 B) — nic nie przebudowywałem, źródeł DLL nie ruszałem. Wyniki: `tools\out\coop\lab\` (niżej same nazwy).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `tools\coop_lab.ps1` | nowe: `-Run`, `-Verdict` (`-Strict`), `-Mutual`, `-PriorityTest`, `-Tempo`, `-UserFiles`, `-AddCampaign`; `-MakeFixture -CampaignFrom`; zestaw z `Campaign.bck` przywracany przez `-ResetSaves`; scenariusze `tools\coop_scn\*.scn`; sprawdzenie ciszy (`audio_check.ps1`) na końcu każdego `-Run` |
| `tools\coop_compare.py` | `--dir`, `--dir-a`, `--dir-b`, `--name-b`, `--verdict` (ostatnia linia `PASS` / `FAIL tick N` / `SHORT K`, kod 0/1/2), `--min-ticks`, `--keys`, `--brief`, `--cosmetic-ok` |
| `tools\coop_scn\f1_walk.scn` | F1: Robin klawiszem, kamera do niego, cztery krótkie przejścia po wieży, kamera strzałkami, klawisz bohatera 2× |
| `tools\coop_scn\f2_spread.scn` | F2: trzech bohaterów wysłanych w trzy strony w ciągu sekundy, potem czwarty, potem wszyscy razem (początek N3 z A1.2 j) |
| `tools\coop_scn\where_heroes.scn` | narzędzie: zaznacza bohaterów 1..5 i wypisuje ich pozycje w świecie (do pisania scenariuszy) |
| `coopmirror\fixtures\F2`, `F3` (+ `Campaign.bck` w F1 i F3) | zestawy, opis w `fixture.txt` każdego |

Skróty poleceń (szczegóły w nagłówku skryptu):
```
coop_lab.ps1 -Run -Names A -Fixture F2 -Scenario f2_spread -Mode rec -Session n3 -DumpEvery 1 -Ticks 1600
coop_lab.ps1 -Run -Names B -Fixture F2 -Mode play -Session n3 -Tag playB -RecFrom A -DumpEvery 1 -Ticks 1600
coop_lab.ps1 -Verdict -Session n3 -Names A,B -Tags rec,playB -MinTicks 1500        # dwa katalogi
coop_lab.ps1 -Mutual -Names A,B -Fixture F1 -Scenario f1_walk -Session m1 -Ticks 1600
coop_lab.ps1 -PriorityTest -Names A,B ;  coop_lab.ps1 -Tempo -Names A,B -Seconds 20
coop_lab.ps1 -UserFiles -Out tools\out\coop\wp01b\x.txt -Against tools\out\coop\wp01b\user_hashes_before.txt
```
`-Run`: zapisy z zestawu → start → w menu głównym `coop isolate 64`, `coop dumpevery N`, `coop rec|play` → „Graj!” →
„Kontynuuj” → tempo z 3 s → scenariusz → czekanie na N taktów sesji → `coop stop` → cisza, log → stop po PID. Takt 0
sesji = pierwszy takt silnika po „Kontynuuj”. `-Busy B`: instancje, które w tym czasie tylko grają misję (kamera
strzałkami co ~10 s). `-RecFrom A`: powtórka nagrania z innego lustra (kopiuje `coop_<s>_events.txt` i `_rec_hash.txt`).
Plik `coop_<s>_<tag>_run.txt` obok haszy niesie tempo i znacznik `slow=` — z niego `-Verdict` odróżnia „odłożony” od FAIL.

## 2. Zestawy

| Zestaw | Zawartość | Skąd | Sprawdzone [Z] |
|---|---|---|---|
| F1 (WP-01a) | Lincoln, Robin sam na prawej wieży zamku | `backups\savegame_before_test_2026-11-19_001950` | + `Campaign.bck` 9600CBDD… (2717 B) — gra zapisuje go po KAŻDYM wczytaniu F1 taki sam (A i B, wszystkie przebiegi) |
| **F2** | Nottingham nocą, misja „Robin powrócił do Nottingham / Marion”, **czterech bohaterów** (Robin, Stuteley, Sly Poborca, Merlin Garbarz) razem przy świecie ~980,3310, nikt nie zaalarmowany; `Continue` ~440 taktów po zamknięciu odprawy, `Restart` = start misji | zrobiony w lustrze A z kopii zapisów gracza `backups\savegame_before_test_2026-11-24_000754`: obóz → „Wyślij wybranych bohaterów” → odprawa → Esc → „Wyjdź” (bez `win` i innych poleceń zmieniających grę) | mapa 2304×3520, takt ~462, bohaterowie 982,3307 / 1012,3345 / 900,3390 / 995,3386 (`run_20261129_203635__play.txt`); `Campaign.bck` 27222D07… (5403 B) w zestawie, każde wczytanie zapisuje ten sam |
| **F3** | obóz Sherwood jako „Kontynuuj” profilu 1 (po dwóch misjach wygranych `win`, 2026-11-17) | `backups\savegame_camp_test_2026-11-17` (bez wariantów `after_mission3`, `after_yt2`, `latest`) | mapa 1920×1088, takt 1594, pięciu bohaterów (`run_20261129_210128__play.txt`); + `Campaign.bck` = plik F1 |

Fakty z zestawów:
- **F3: `Campaign.bck` zapisany po wczytaniu obozu jest za każdym razem inny** [Z], także z tego samego pliku wejściowego:
  99F4BB35… (3459 B) w A i B uruchomionych razem (`run_20261129_212714__play.txt`), 109B9A93… (3467 B) minutę później
  (`run_20261129_212816__play.txt`); wcześniej C9588F5E…, 61DD12C0…. Część zależna od czasu [N która]. Misja (F1, F2)
  zapisuje zawsze ten sam plik. Do WP-30c / WP-60 (obóz w lockstepie).
- F3: klawisze bohaterów 1..5 nie zmieniają zaznaczenia (zostaje ten sam bohater przy 1629,8,334,3), „wszyscy” zaznacza
  5 [Z]. Obóz otwiera się z menu pauzy jak misja.
- F2: bohaterowie stoją ~200 px nad dolną krawędzią mapy — cel poniżej nich leży pod paskiem interfejsu (pierwsza wersja
  `f2_spread` się na tym zatrzymała, `run_20261129_212201_n3_rec.txt`). Klawisz 5 przy czterech bohaterach zostawia 4.
- `Campaign.bck` w zestawie: gra czyta go przy wczytaniu „Kontynuuj” i zaraz zapisuje nowy, więc bez kopii w zestawie
  plik lustra przed startem zależał od poprzedniego przebiegu w tym lustrze. `-ResetSaves` kładzie teraz kopię zestawu.

## 3. Werdykt (`-Verdict`)

`coop_compare.py --verdict` na `coopmirror\<n>\tools\out\harness\coop_<s>_<tag>_hash.txt` dwóch instancji (jedna nazwa =
jeden katalog). Pola werdyktu w każdym takcie: `all`, `humans` (hasze stanu), `holdrand` (stan generatora), `logic`
(liczba `rand()` logiki), `n` (elementy), `ctr` (liczniki tworzenia); `render`, `sound`, `soundcode`, `ev` tylko wypisane
(zależą od rysowania i dźwięku — `sound` różni się od taktu 2–41 nawet między dwiema powtórkami, generator dźwięku jest
izolowany). Takty muszą iść od 0 bez dziur. Wynik: `PASS` | `FAIL tick N` | `FAIL only K of N ticks` | `DEFERRED …`.

**Zanik podświetlenia.** Pierwsza powtórka w drugim lustrze dała `FAIL tick 598` (`verdict_20261129_204718_w1_Arec-BplayB.txt`):
14 taktów (598–604, 611–617), w których różnią się tylko `all` i `humans`; generator, liczby losowań, rozkazy i zrzuty
elementów bez pól zaniku — równe. To pola `+0x480/+0x488/+0x48A/+0x48C` (zanik zaznaczenia, krokowany przy każdym
narysowaniu postaci — `docs\COOP_PROBE.md` §2): oba odcinki zaczynają się przy wciśnięciu klawisza bohatera, gdy kamera
była odsunięta, a drugie wciśnięcie przenosi kamerę do niego — postać pojawia się na ekranie w nagraniu i w powtórce w
innym takcie [Z co do taktów, mechanizm kamery N]. Hasz sondy te pola liczy, a sondy nie wolno zmieniać, więc:
`--cosmetic-ok` (domyślne w `-Verdict`, `-Strict` wyłącza) uznaje takt za równy tylko wtedy, gdy różnią się wyłącznie
`all`/`humans` i **oba przebiegi mają zrzut elementów tego taktu**, a zrzuty różnią się tylko polami zaniku. Bez zrzutu
— `FAIL tick N` z dopiskiem „record and replay with coop dumpevery 1”. Werdykt wtedy brzmi
`PASS (K ticks differ only in the drawn-frame fade)`. Zrzut co takt: ~44 MB na przebieg 1 600 taktów (tempo bez zmian).

| Próba | Wynik | Plik |
|---|---|---|
| F1, nagranie A ↔ powtórka B (dwa katalogi) | PASS (14 taktów zaniku), 1 631 taktów | `verdict_20261129_205948_m1_Arec-BplayB.txt` |
| to samo `-Strict` | `FAIL tick 650` | `verdict_20261129_210016_m1_Arec-BplayB.txt` |
| F1, powtórka w A obok B ↔ powtórka w B | **PASS bez tolerancji** (bit w bit, także zrzuty) | `verdict_20261129_205958_m1_Abusy-BplayB.txt` |
| F2, nagranie A ↔ powtórka B (cztery postacie, 6 787 losowań) | PASS (40 taktów zaniku: 122–141, 443–462) | `verdict_20261129_212613_n3_Arec-BplayB.txt` |
| powtórka 300 taktów z progiem 30/s (pokaz „odłożonego”) | `DEFERRED (337 of 1500 ticks; the tempo was below the threshold …)`, kod 3 | `verdict_20261129_210052_m1_Arec-Bslowdemo.txt` |

## 4. A0.3

**Wzajemny wpływ** — `coop_lab.ps1 -Mutual -Names A,B -Fixture F1 -Scenario f1_walk -Session m1 -Ticks 1600`
(`mutual_20261129_205446_m1.txt`, 295 s): nagranie w A samej (`run_20261129_204951_m1_rec.txt`), powtórka w A samej
(`…205117_m1_solo.txt`), powtórka w A, gdy B gra misję F1 (`…205240_m1_busy.txt`; B zagrała w tym czasie 2 066 taktów).

| Porównanie | Wynik (1 631 wspólnych taktów) |
|---|---|
| nagranie ↔ powtórka sama (kontrola) | PASS (14 taktów zaniku 650–656, 664–670) |
| **nagranie ↔ powtórka obok B** | **PASS** (te same 14 taktów zaniku) |
| powtórka sama ↔ powtórka obok B | **PASS bez tolerancji**: hasze, 2 121 losowań, 2 228 rozkazów, 1 631 zrzutów — identyczne |

→ druga instancja nie wpływa na symulację pierwszej [Z]. Tempo na starcie 24,8 / 24,8 taktu/s, „no audio session” obu.

**Pierwszeństwo gracza** — `-PriorityTest -Names A,B` (`priority_20261129_205523.txt`): obie instancje w misji F1
(24,7 / 25,1 taktu/s), potem atrapa `tools\out\coop\wp01a\dummy\Game.exe` (okno poza ekranem, widoczne 0,10 s po
starcie). **A skończyła się po 2,05 s, B po 0,16 s, kod wyjścia 5 w obu**, w logach `LAB A|B: another Game.exe (PID …)
shows a window … - the player has priority` (`priority_20261129_205523_A.log`, `_B.log`). Próg 5 s — PASS.

## 5. Tempo

`-Tempo -Names A,B -Seconds 20` (`tempo_20261129_205617.txt`): A sama 25,0; razem A 25,0 i B 25,0; B sama 25,0 taktu/s
(ostatnia linia `Perf(5s)` każdej instancji jest w pliku). Każdy `-Run` tej pracy: 24,7–25,2 taktu/s na starcie.
Próg `-MinTickRate` 15/s (nominał 25). Logika progu:
- `-Tempo`: najniższe tempo poniżej progu → `SLOW … verdicts on this machine now would be DEFERRED`, kod 3 (pokaz z
  progiem 30: `tempo_20261129_210053.txt`);
- `-Run` mierzy tempo wszystkich instancji przez 3 s po wejściu do misji i zapisuje `slow=` do `_run.txt`;
- `-Verdict`: za mało taktów + `slow=1` w którymś przebiegu → `DEFERRED`, bez `slow` → `FAIL only K of N ticks`;
  różnica hasza to zawsze FAIL, niezależnie od tempa.

## 6. Pliki gracza
`tools\out\coop\wp01b\user_hashes_before.txt` (20:16, przed pierwszym przebiegiem WP-01b) ↔ `user_files_after.txt`:
23 pliki (`DATA\Savegame`, `DATA\Configuration`, `Campaign.bck`, `SherwoodFix.ini`, `.log`, `winmm.dll`) **bez zmian**;
`save_backup.ps1 -Check`: „saves unchanged”. `hd\` (`hd_before.txt` ↔ `hd_after.txt`): bez zmian. Katalog główny
(`user_root_listing_before/after.txt`): nic nie przybyło, zmieniły się tylko daty folderów `.git`, `docs`, `src`,
`tools` (praca pakietów). Każdy start poprzedzony `Get-Process Game`; Game.exe gracza nie działał ani razu.

## 7. Co nie wyszło, ograniczenia

1. Hasz sondy różni się w taktach zaniku podświetlenia (§3) — obejście `--cosmetic-ok` wymaga zrzutu co takt.
2. „Klik w świat” jest w skrypcie, nie w DLL: kamera strzałkami (zmierzone ~0,6 px/ms w lewo, ~0,3 w dół, poprawiane po
   każdym kroku), potem `moveto` w punkt `(świat − kamera) × zoom` z `stat`. Ruch kamery trafia do nagrania jako
   zdarzenia (kat. 0 kod 3); `camto` trwa do kilkunastu sekund (pierwszy przebieg: 400 taktów, przy brzegu mapy).
   Punkt pod paskiem interfejsu albo w prawym górnym rogu jest odrzucany z komunikatem.
3. Pierwsza wersja `f1_walk` stanęła na `camto` (Robin przy prawym brzegu mapy, kamera nie może dalej,
   `run_20261129_204300_w1_rec.txt`) — poprawione: kamera liczona w granicach mapy, przy brzegu luźniejszy obszar.
4. W śladzie tworzenia rozkazów nagranie i powtórka różnią się adresami wywołań od drugiego (takt 507 na F1:
   `0x0048D34B…` ↔ `0x00644FA9 0x00643867…`, obszar CRT; na F2 takt 357) — rodzaje, kolejność i liczniki równe, hasz
   nie zależy [N przyczyna: odczyt stosu w sondzie albo inna droga wywołania przy wstrzyknięciu].
5. Scenariusze bez walki: klik w strażnika kończy się walką, a porażka misji zatrzymuje takty (`-Run` kończy się wtedy
   „no tick for 30 s”). Gesty miecza (`wstroke`, `hstroke`) są w języku scenariuszy, nieużyte w przebiegach [N].
6. `NOPRESENT` przy zablokowanym ekranie dalej niezmierzone (ekran nie był zablokowany).
7. Zrzuty co takt zajmują miejsce: `coopmirror\A\tools\out\harness` 237 MB, `B` 145 MB po tej pracy (wolne G: 115 GB).

## 8. Dla WP-00 i WP-10a

- **`co wclick X Y [R]`** (klik w punkt świata bez ruchu kamery i bez kursora Windows — prosto do tłumacza/słuchacza z
  przeliczeniem przez `ScreenToWorld` odwrotnie) i **`co cam X Y`** (kamera wprost, w takcie) — wtedy `wclick`,
  `hclick`, `camto` w `coop_lab.ps1` (`Invoke-WorldClick`, `Move-CameraTo`) można przepiąć na nie jedną linią; dziś
  scenariusz zależy od tempa przewijania i od tego, czy punkt da się pokazać.
- **`co wander on|off`**, **`co hero N`** (zaznaczenie bohatera N i jego pozycja w odpowiedzi; dziś skrypt czyta
  `mem` z `[[[E+0x49FC]]+8]+0x50 → +0x24` i klawisze z `[0x006C0B54]+0x15A`), **`co stat`** z taktem sesji, kamerą
  (float) i zoomem w jednej linii.
- **Hasz lekki (WP-10b) bez pól `+0x480/+0x488/+0x48A/+0x48C`** — inaczej każdy werdykt nagranie ↔ powtórka potrzebuje
  zrzutu co takt. `coop_compare.py --cosmetic-ok` zostaje dla plików sondy.
- `-Start` / `Start-Instance` nie przekazuje jeszcze `SHERWOODFIX_COOP…` (tabela `$vars` w `coop_lab.ps1`) i `-Run`
  zbroi sondę poleceniem `coop …` — po rozdzielniku `co …` z WP-00 dopisać tam jego polecenia.
- Wzorzec do A0.1 na budowach WP-00: nagranie `m1` (`coopmirror\A\tools\out\harness\coop_m1_*`, zrzut co takt) —
  powtórka na nowej budowie: `-Run -Names B -Fixture F1 -Mode play -Session m1 -Tag a01 -RecFrom A -DumpEvery 1
  -Ticks 1600`, potem `-Verdict -Session m1 -Names A,B -Tags busy,a01` (powinno wyjść PASS bez tolerancji).
- Zestawy mają teraz `Campaign.bck`; F3 zapisuje go za każdym razem inaczej (§2) — hasz pełny obozu nie może brać
  tego pliku wprost.
