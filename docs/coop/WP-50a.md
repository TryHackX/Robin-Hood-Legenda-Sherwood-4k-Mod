# WP-50a — Znaczniki właściciela w co-op (2026-12-01)

Życzenie użytkownika po pierwszym udanym teście na dwóch komputerach: nad postacią widać, kto ją trzyma (romb „jak w
Simsach”, kolory graczy, imię), a pasek postaci na dole oznacza trzymających i nie pokazuje cudzych zaznaczeń jako swoich.
Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp50a\` i `tools\out\coop\lab\` (niżej
same nazwy plików). Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik.** Znaczniki rysuje tylko prezenter (nakładka `Coop::DrawOverlay`) — z gry są wyłącznie czytane: pozycje bohaterów,
kamera, panele paska, tabela blokad. Hasz lekki i `core` haszu pełnego równe u obu maszyn w każdym takcie przy włączonych
znacznikach: **1280 × 720 PASS** (789 / 788 taktów), **2560 × 1440, UIScale 2, lupa 3× PASS** (667 / 666), lockstep
`mismatches=0`. Klik w portret wolnej postaci ją zaznacza klikającemu, w portret cudzej — odmowa z podpowiedzią
„TRZYMA: imię” (u klikającego, 1 raz na klik). **A0.1 PASS** na obu budowach (§6). Pakiet `release\coop\SherwoodCoopLAN.zip` z nową budową, pytaniem
o imię i opcjami znaczników.

## 1. Jak to wygląda

- **Kolory graczy** (numer gracza, nie maszyna): 0 (gospodarz) **bursztynowy** `#FFC828`, 1 **błękitny** `#46AAFF`, 2 różowy,
  3 limonkowy — odróżniają się od siebie i od zieleni / brązów lasu.
- **Nad postacią w świecie** — romb (cztery ścianki: jasna lewa-górna, kolor, ciemna prawa-dolna, ciemna krawędź), 70 pikseli
  poziomu nad stopami, w stałym rozmiarze na ekranie (15 × 23 px przy 720 wierszach, 2× przy ≥ 1000):
  - postać **drugiego gracza**: pełny romb + jego imię na ciemnej tabliczce obok, w jego kolorze (`[Coop] MarkerName=1`);
  - postać **własna**: romb trochę mniejszy, z **białą** krawędzią, bez imienia (wariant „moje” — własne imię nic nie mówi,
    biała obwódka odróżnia od cudzych w tym samym kolorze u 3–4 graczy);
  - postać wolna — nic.
- **Pasek postaci (HUD)** — każdy panel trzymanej postaci ma ramkę w kolorze trzymającego i mały romb na górnej krawędzi.
  Panel **drugiego gracza** jest dodatkowo **przyciemniony** (co drugi piksel ciemny) i podpisany jego imieniem — jasne
  i „zaznaczone” zostają tylko własne. Panel wolnej postaci — bez zmian.
- **Podpowiedź odmowy** — gdy gracz próbuje wziąć postać drugiego (klik w portret, klik w twarz rozwiniętego panelu,
  klawisz; klik w świecie — §9 pkt 4): przez 2 s panel miga ramką w kolorze trzymającego, nad nim „TRZYMA: imię”, ten sam napis
  przy rombie w świecie. Tylko u tego, kto próbował.

Zrzuty (`tools\out\coop\wp50a\shots\`, PNG z `shotout` — obraz po prezenterze):

| Plik | Co pokazuje |
|---|---|
| `wp50a_host_a.png`, `wp50a_client_a.png` | 1280 × 720: gospodarz („Gracz 1”) trzyma Robina i Stuteleya, klient („Gracz 2”) Merlina; każdy widzi swoje panele jasne, cudze przyciemnione z imieniem |
| `wp50a_host_hint.png` | gospodarz kliknął twarz panelu Merlina (klienta): „TRZYMA: GRACZ 2”, migająca ramka |
| `wp50a_host_b.png`, `wp50a_client_b.png` | klient kliknął portret wolnego Sly'a — Sly jest jego, Merlin wolny (panel zwinięty, bez ramki) |
| `wp50a_client_hint.png` | klient kliknął twarz panelu Robina (gospodarza): „TRZYMA: GRACZ 1” nad panelem i przy rombie |
| `wp50a_hd_host_a.png`, `wp50a_hd_client_a.png` | 2560 × 1440, UIScale 2, imiona „PC” / „Laptop” |
| `wp50a_hd_host_zoom.png`, `wp50a_hd_client_zoom.png` | to samo z lupą (zoom 3 = silnik 2,0 × 1,5): romby nad powiększonymi postaciami |
| `wp50a_hd_client_hint.png` | HD + lupa: klawisz klienta na Robina — odmowa, „TRZYMA: PC” |

## 2. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_marks.h`, `.cpp` (nowe) | rysowanie znaczników (świat, pasek, podpowiedź), `NoteRefused`, polecenie `co marks [on\|off\|names on\|off]` (stan + co narysowała ostatnia klatka: bohaterowie z pozycją, panele z prostokątem, podpowiedź) |
| `src\coop\coop_lan.cpp` | punkt fasady `DrawOverlay` zajmowany **zawsze** (także bez `AutoSession` — laboratorium); `Overlay` woła najpierw `Marks::Draw`, potem linię stanu; `Marks::Install()` |
| `src\coop\coop_lock.cpp` | w filtrze `0x00493A80`: adres powrotu → `Marks::NoteRefused` (żywa kontrola portretu `0x005D8295`; w poleceniu gracza lokalnego tylko wybór przez `0x004C7F50` → `0x004C7F59`) |
| `src\coop\coop_session.h`, `.cpp` | `PlayerName(p)` (swoje z INI, gospodarza z `WELCOME`, klienta z `HELLO`; ASCII 32–126, ≤ 15 znaków, inaczej „Gracz p+1”); domyślne imię w `HELLO` / `WELCOME` = „Gracz N” (było „gospodarz” / „gracz”) |
| `src\coop\coop.h`, `coop.cpp` | `[Coop] Markers`, `MarkerName` (domyślnie 1, tylko lokalnie); w trybie testowym `SHERWOODFIX_COOP_NAME`, `_MARKERS`, `_MARKERNAME` |
| `src\ui_scale.h`, `.cpp` (**poza listą zlecenia**, całość w `#if SHERWOODFIX_COOP`) | `UiScale::WindowAnchor(win, ax, ay, f)` — kotwica i skala, z którą narysowano obrazki okna w ostatniej klatce (zapis w `Transform`, tablica 2 × 48 jak `g_pieces`); bez tego panel paska przy UIScale 2 nie ma znanego miejsca (portrety mają własne rozmieszczenie `PerWindowClass`) |
| `src\CMakeLists.txt` | `coop/coop_marks.cpp` (gałąź `SHERWOODFIX_COOP`) |
| `tools\coop_lab.ps1` | w `.pscn` także `T host\|client lupa Z` |
| `tools\coop_scn\f2_marks.pscn`, `f2_marks_hd.pscn` (nowe) | scenariusze §5 |
| `tools\coop_lan\lan.ps1`, `CZYTAJ.txt`; `tools\coop_lan.ps1` (próba na sucho: `-Imie PC` / `-Imie Laptop`, linia „Imie w grze” w raporcie) | pytanie o imię (Enter = imię z `[Coop]` własnego INI albo „Gracz 1” / „Gracz 2”), parametry `-Imie`, `-Znaczniki 0\|1`, `-ImieZnacznika 0\|1`; w `[Coop]` INI sesji `Name`, `Markers`, `MarkerName` z komentarzami (wartości z własnego INI gracza zostają); opis w CZYTAJ |

Budowy (`tools\out\coop\wp50a\build.ps1`, linia z §8.1 planu, 0 ostrzeżeń): ON `tools\out\coop\build` — **`356848EE2988AED5`**
(1 375 744 B; wszystkie pomiary); OFF `tools\out\coop\build_off` — **`2BA88B9723E14265`** (886 784 B; źródła OFF bez zmian
w kodzie — dopisek w `ui_scale` jest w `#if SHERWOODFIX_COOP`; inny skrót tylko przez ponowne linkowanie, znacznik czasu PE).

## 3. Ustawienia (`[Coop]`, tylko ten komputer)

| Klucz | Domyślnie | Znaczenie |
|---|---|---|
| `Name` | puste | imię widoczne u drugiego gracza; ASCII (czcionka nakładki nie ma polskich liter), ≤ 15 znaków; puste = „Gracz 1” u gospodarza, „Gracz N+1” u klienta N. Nigdy z Windows. W trybie testowym bez `Name` — nazwa lustra (`SHERWOODFIX_LAB`) |
| `Markers` | 1 | 0 = żadnych znaczników (ani romby, ani pasek, ani podpowiedź) |
| `MarkerName` | 1 | 0 = sam romb przy postaciach drugiego gracza (bez imienia; podpowiedź dalej z imieniem) |

`Markers` / `MarkerName` czyta tylko ta maszyna — nie idą przez sieć, nie wchodzą do haszu ani do uzgodnienia `HELLO`.
Strona F10 — WP-50.

## 4. Jak to działa [K]

- **Kiedy**: tylko w trwającej epoce (`Session::InEpoch`), w poziomie, bez okna gry (`UiScale::DialogShown`); `Markers=0` — nic.
- **Kto trzyma**: `View::HolderOf(E, bohater)` (tabela blokad WP-32, sam odczyt), numer lokalny `Cmd::LocalPlayer()`.
- **Świat → ekran**: punkt bohatera `[[bohater+0x50]+0x24]` (podczas klatki z `SmoothMotion` to już pozycja
  interpolowana — `MotionSmooth::Apply` działa wokół `RenderFrame`, prezentacja jest w środku) → klatka przez kamerę
  rysowania `E+0x4740` i zoom `E+0x4760` (jak `view_zoom`), 70 px poziomu wyżej × zoom → wyjście przez lupę:
  `ViewZoom::Magnifying` + `SeenWorld` (powiększenie m = szerokość / widziana szerokość, przesunięcie = jej róg). Romb jest
  pikselami „interfejsu” (różni się od kopii świata), więc shader pokazuje go w miejscu wyjścia. Bez rombów w czasie animacji
  zoomu silnika (`E+0x48C0` = 3 / 4) i poniżej górnej krawędzi pasa HUD (80 × UIScale).
- **Panele paska**: lista `[[pGame+0x196C]+4 .. +8]`, bohater `[panel+0xE1C]`, prostokąt okna `[panel+0x70]`. Prostokąt ma
  wysokość z chwili utworzenia — wygląd „zaznaczony” (`0x005D6690`, `[panel+0xCA6]=1`) rozkłada tylko dzieci: rysowany panel
  rozwinięty ma 131 px okna, zwinięty 96 (dół wspólny) [Z: 1280 × 720, oba stany w zrzutach]. Przy UIScale 2 — kotwica okna
  z `UiScale::WindowAnchor` (a + (p − a) · f) [Z: ramki równo z panelami w zrzutach HD].
- **Własne „zaznaczone” tylko u siebie**: stan paneli (`+0xCA9`, wygląd `+0xCA6`, dzieci) jest wspólny i czyta go symulacja
  (WP-31b §9 pkt 1, WP-32 §9 pkt 1) — przełączanie wyglądu na czas rysowania woła `AddChild` / `SetRect` (sterta, listy GUI)
  co klatkę, więc **nie**: cudze panele są tylko przykryte (przyciemnienie co drugi piksel, ramka, imię). Rozwinięty
  wygląd cudzego panelu zostaje pod spodem.
- **Klik w portret**: wolna postać — gra sama (żywa kontrola `0x005D8290` przepuszcza, 14(pc) idzie jako polecenie
  klikającego, wykonane w jego widoku) [Z]. Cudza — jak dotąd odmowa: panel zwinięty — żywa kontrola mówi „nie” (kamera na
  postać), twarz rozwiniętego — 14(pc) bez kontroli, odmowa przy wykonaniu. Podpowiedź: filtr zna adres powrotu —
  `0x005D8295` (kontrola portretu, kontekst żywy) albo `0x004C7F59` (wybór przez `0x004C7F50`: `SelectPC`, klik tłumacza)
  w poleceniu gracza lokalnego. Wywołania z wyglądu RHGame (`0x0051354A` …) i pętli paska (`0x0055ECD9`) pytają o całą sumę —
  w pierwszej wersji dawały 5 fałszywych podpowiedzi u gospodarza przy jego „hero 2 add” (takt 104); po filtrze 1 na klik [Z].

## 5. Pomiary (budowa ON `356848EE…`)

Każdy start poprzedzony `Get-Process Game` (i strażnikiem `coop_lab.ps1`) — gry gracza nie było; tylko lustra A (gospodarz) /
B (klient), każde z własnym katalogiem roboczym; sieć tylko `127.0.0.1:28100` (`CHECK listen127: PASS`); hasz pełny co takt
(`SHERWOODFIX_COOP_DEEPEVERY=1`) u obu; cisza „no audio session” w każdym raporcie; instancje kończone po PID.
Skrypt: `tools\out\coop\wp50a\run.ps1` (wynik `run_final2.txt`).

| Przebieg | Co | Wynik | Dowód |
|---|---|---|---|
| **m1** `f2_marks`, 1280 × 720, 643 takty | gospodarz 271 + 272, klient 273; gospodarz klika twarz panelu 273; klient klika portret wolnego 274; klient klika twarz panelu 271 | **PASS** — `co marks` u obu te same pozycje i właściciele; panele `271:0[97,586,209,717] … 274:-1[583,621,695,717]`; po kliku klienta `274:1`, `273:-1` (klik w wolny portret zaznacza); podpowiedzi: gospodarz `hints=1` (273, gracz 1), klient `hints=1` (271, gracz 0); light 789 / `core` 788 taktów równe, `mismatches=0` | `pair_20261201_183513_m1_play.txt`, `verdict_20261201_183615_m1_Arec-Bm1-c-rec.txt` |
| **m2** `f2_marks_hd`, 2560 × 1440, UIScale 2, `SmoothZoom` + `lupa 3` | to samo bez klików (miejsca paneli inne), `co cam` u obu (kamera lokalna), klawisz klienta na 271 | **PASS** — zoom 2,00, `mag=1.50` po lupie, romby `drawn=3` u obu; panele przez kotwice (`271:0[225,1172,449,1434]` …); klient `hints=1`; light 667 / `core` 666 taktów równe, `mismatches=0` | `pair_20261201_183617_m2_play.txt`, `verdict_20261201_183716_m2_Arec-Bm2-c-rec.txt` |

Przebiegi wcześniejsze tej samej sesji (budowy `6C131E71…` — panele z wysokością okna, 5 fałszywych podpowiedzi;
`356848EE…` z krótszym odstępem zrzutu): `run_k1.txt`, `run_final1.txt` (oba PASS hasze).

## 6. A0.1

**A0.1 PASS na obu budowach** (`a01.ps1` = skrypt WP-32 ze znacznikami `a01off50a` / `a01on50a`, wynik `a01_final.txt`).
OFF `2BA88B97…`: `-Smoke` PASS (A 529, B 553 takty, `smoke_20261201_183745.txt`), powtórka `m1` ↔ `A/busy` `-Strict` PASS —
`all`, `humans`, `holdrand`, `logic`, `n`, `ctr` i zrzuty elementów równe w 1 631 taktach, 2 121 losowań
(`verdict_20261201_184021_m1_Abusy-Ba01off50a.txt`); w logu przebiegu (`run_20261201_183846_B.log`) 0 linii `Coop:`. ON
`356848EE…` z `Enabled=0`: `-Smoke` PASS (529 / 554, `smoke_20261201_184022.txt`), `m1` `-Strict` PASS
(`verdict_20261201_184258_m1_Abusy-Ba01on50a.txt`), w logu (`run_20261201_184123_B.log`) jedna linia „co-op OFF … no co-op
hook”, 0 `[ERROR]` — `coop_marks` instaluje się tylko z `Coop::Install()` (co-op włączony). Lustra A i B mają na końcu ON
`356848EE…` z `coop_A.ini` / `coop_B.ini`.

## 7. Pliki gracza
`user_files_before.txt` = `user_files_after.txt` (w `tools\out\coop\wp50a\`) = wzorzec `tools\out\coop\wp10b\user_files_after.txt`
(23 pliki: `winmm.dll`, INI, log, `DATA\Savegame`, `Campaign.bck` … — **bez zmian**); `hd\` nieużywany (bez `-HdRoot`).
`tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie
commitowane, nic nie pobierane; na końcu żaden `Game.exe`.

## 8. Pakiet LAN
`tools\coop_lan.ps1` → `release\coop\SherwoodCoopLAN.zip` (726 366 B, SHA-256 `7A71CBD8C99BA51D…`, `winmm.dll`
`356848EE…`, `CZYTAJ.txt` z opisem imienia i znaczników). Protokół sesji bez zmian (5) — ale obie strony i tak muszą mieć
tę samą budowę (`HELLO` porównuje CRC `winmm.dll`): **laptop musi dostać nowy ZIP**.
**Próba na sucho** (`tools\coop_lan.ps1 -Proba -ProbaTakty 600`; w próbie skrypty dostają `-Imie PC` / `-Imie Laptop`):
**PASS** — „Imie w grze: PC; znaczniki: tak; imie przy rombie: tak” (i „Laptop”), gospodarz widzi `peer1=welcomed:Laptop`,
klient `host='PC'`, epoka z oboma graczami bez różnic haszy, pliki hosta i gra klienta przed = po, wyniki bez nazw, ścieżek
i hasła, cisza obu (`tools\out\coop\wplan2\proba_20261201_184318.txt`, `_host.txt`, `_client.txt`). INI sesji ma w `[Coop]`
linie komentarza i `Name=`, `Markers=1`, `MarkerName=1`; wartości z `[Coop]` własnego INI gracza są przenoszone, parametry
`-Imie`, `-Znaczniki 0|1`, `-ImieZnacznika 0|1` je nadpisują. Imię nie trafia do `raport.txt` (lista linii INI w raporcie
bez `Name`).

## 9. Ograniczenia, do sprawdzenia w teście LAN
1. **Cudzy panel zostaje rozwinięty pod przyciemnieniem** (stan wspólny, §4). Jego przyciski nic nie zrobią (porzucenie
   WP-32), poza dzieckiem `+0x5FC` (WP-32 §9 pkt 3 — lokalna zmiana symulacji): dalej nie klikać w cudze panele.
2. **Wysokości paneli 131 / 96** zmierzone na F2 w 1280 × 720 i potwierdzone zrzutami HD; w obozie Sherwood (inne panele
   Wesołych Kompanów) [N] — sprawdzić, czy ramka pasuje.
3. **Romb 70 px nad stopami** — dobre dla ludzi na F2; postać na koniu / wysoka [N]. Z `SmoothMotion=1` romb idzie za
   pozycją interpolowaną [K], w teście bez klatek pośrednich [N] — sprawdzić, czy nie „skacze” przy marszu.
4. Klik w świecie na cudzą postać [N]: odmowa przychodzi w teście kursora (`0x00493876`, WP-32 §5), a ten podpowiedzi nie
   daje — podpowiedź będzie tylko wtedy, gdy tłumacz pyta też przez `0x004C7F50` (`0x00546540` / `0x005466F5`). W scenariuszach
   sprawdzone: portrety (oba rodzaje) i klawisz.
5. Imię klienta u gospodarza z `HELLO`, gospodarza u klienta z `WELCOME`; przy 3–4 graczach klient nie zna imion innych
   klientów — „Gracz N” [K].
6. Na teście: czy kolory (bursztyn / błękit) są czytelne na monitorze laptopa; czy przyciemnienie cudzych paneli jest
   czytelne jako „nie moje”; czy `Name` z pytania skryptu dociera do drugiego (log: `HELLO from player 1 '…'`).
