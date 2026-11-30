# WP-12b — Stan sporny: neutralizacja (2026-11-30)

Pakiet toru gry: kanały RYSOWANIE → SYMULACJA z WP-12 (§4 pkt 1, 2, 7) — sprite'y, `RHTitbits`, licznik programu
skryptu SI — tak, żeby symulacja widziała te same wartości na każdej maszynie bez względu na liczbę klatek, kamerę i
rozdzielczość, a hasz pełny (`core` i `total`) był równy między procesami w każdym takcie N1 / N3 / N4 przy 40 ms, 5 ms, w
HD i z klatkami pośrednimi. Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki:
`tools\out\coop\wp12b\` (niżej same nazwy plików), pliki sesji w `coopmirror\<A|B>\tools\out\harness\`. Nic nie zostało
zatwierdzone (commit robi sesja główna).

**Wynik w skrócie** [Z]:
- **Kanał 1 — sprite'y**: z pól, które pisze rysowanie, symulacja czyta dwa: `S+0x193` (test trafienia co do piksela — klik w
  fazie poleceń) i prostokąt `S+0x1A0..0x1B0` (ramka zaznaczania w fazie poleceń). Przed każdą fazą poleceń (i po pętli okna w
  fazie) `S+0x193 = 1` (test trafienia rysuje bieżącą klatkę zamiast czytać ostatnio narysowany obraz) i prostokąt każdego PC /
  NPC liczony grą (`0x005B9CE0`, jak klatka). Reszta (`S+0x18A` — zatrzask zdarzeń klatki, `+0x192`, `+0x19A..0x19D`) czytana
  tylko przez rysowanie → LOKALNE, poza haszem. Test celowany: usterka „nienarysowana powierzchnia” — bez poprawki klik w Robina
  w `n1s` nie trafia (R 136, potem rozjazd), z nią jak w nagraniu; kamera w rogu — bez poprawki `total` różny w 3 037 / 3 037
  taktach, z nią równy.
- **Kanał 2 — `RHTitbits`**: kolejność listy (takt losuje `rand()` dla rodzajów 5 / 6 po kolei) — przed fazą sortowanie gry jak
  przez klatkę; pola animacji rodzajów 1, 2, 9, 13, 14 (pisze rysowanie, czyta tylko rysowanie) → LOKALNE. W N1–N4 rodzajów 5 / 6
  nie ma, a rysowanie zawsze zdążyło posortować (`reordered 0`) — bez poprawki też równo [rozjazdu nie wywołano].
- **Kanał 3 — licznik programu SI**: pułapka zapisu — licznik posuwa **tylko takt** (okno E; między taktami 0 zapisów), dziennik
  interpretera przy 40 i 5 ms — ten sam ciąg. Różnica z WP-12 to **artefakt haszu**: gra zapisuje licznik jako różnicę adresów
  dwóch bloków sterty, a układ sterty zależy od rysowania (5 ms, HD). Hasz bierze postać kanoniczną. Do tego pięć innych
  artefaktów (wskaźniki, bajty niezainicjowane) — to one dawały „przejściowe” różnice rdzenia WP-12 przy 40 ms.
- **Akceptacja (hasz pełny `core` i `total` w każdym takcie ↔ przebieg wzorcowy w lustrze A)**: **N1 PASS** (B 40 ms, 5 ms, HD,
  HD z klatkami pośrednimi), **N4 PASS** (to samo, HD z „lupą”), **N3 PASS przy 40 ms (B) i 5 ms; w HD FAIL formalnie** — strumień
  (wszystko poza kamerą sesji) równy w każdym z 2 026 taktów, różni się tylko kamera sesji wzięta po wczytaniu (przycięta do
  lokalnego widoku: 1280 → 342, 2800; HD → 0, 2080) — sprawa WP-13 (WP-11c §8). Każda powtórka serii równa nagraniu (hasz lekki
  w każdym takcie, każde losowanie, X / R).
- **Odrzucone**: migawka po takcie / przywrócenie przed poleceniami (wzór WP-11b) — zmieniało grę (ramka zaznaczania N1 w takcie
  1085: nikt zamiast Robina) i zepsułoby zatrzask zdarzeń klatki oraz animację znaczników.
- **A0.1 PASS** na obu budowach (OFF bez zmian, `8C8E50D5…`); pliki gracza i `hd\` bez zmian.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_contest.h`, `coop_contest.cpp` (nowe) | etap 395 (jedyny wolny — potok ma 24 miejsca, zajętych było 23): przed fazą poleceń i po pętli okna w fazie `S+0x193 = 1` dla każdego sprite'a, prostokąt `0x005B9CE0` dla każdego PC i NPC, `RHTitbits` posortowane jak przez klatkę (`0x005C72A0`, liczniki klatki zachowane); test: spis zmian między taktami (`census`), pułapki zapisu na polach elementów / sprite'ów / licznikach SI (`trapai`), dziennik interpretera SI (`ailog`, hak `0x00410010` tylko w teście), usterka `fault=surface`, przełączniki poprawek, warianty odrzucone (`sprrestore`, `recrestore`); polecenia `co contest …` |
| `src\coop\coop_hash.cpp` | hasz pełny: postać kanoniczna licznika programu SI (§2.3), pięć nowych cięć (wskaźniki i śmieci, §2.4), pola tylko-rysowania sprite'ów (`S+0x18A`, `+0x192`, `+0x19A..0x19D`) i pola animacji rekordów `RHTitbits` rodzajów 1, 2, 9, 13, 14 poza haszem (LOKALNE), `S+0x1A0..0x1B0` w stanie spornym (teraz kanoniczny); spis bloków: bajty cięte jako `__`, do 256 B bloku, `?@el<id>+<przesunięcie>` (element, którego część jest pisana), `pc= base= left= wp=` przy liczniku SI; test: `SHERWOODFIX_COOP_AIPC=raw`, `SHERWOODFIX_COOP_HASHLOCAL=off` |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_contest.h"` i linia `Contest::Install();` po `Barrier::Install()`, przed `Cmd::Install()` |
| `src\CMakeLists.txt` | `coop/coop_contest.cpp` na liście źródeł budowy ON |
| `docs\coop\WP-12b.md` | ta notatka |

Pliki `coop_det.*`, `coop_view.*` i pliki spoza `src\coop\` — bez zmian. Pomocnicze (nieśledzone, `tools\out\coop\wp12b\`):
`run1.ps1` (jeden przebieg w lustrze przez `coop_lab.ps1 -Run -Coop 1`: środowisko, INI lustra na czas przebiegu, odmowa
przy obcym `Game.exe`), `series.ps1` (seria: dwa przebiegi naraz, klucze N1 / N3 / N4 × 40 ms A / 40 ms B / 5 ms / HD / HD z
klatkami pośrednimi + testy celowane), `verify_series.ps1` (werdykty przez `wp12\verify.py`), `deepcmp.py` (dwa pliki haszu
pełnego takt po takcie), `cendiff2.py` (dwa spisy bloków tego samego taktu — tylko to, co hasz widzi), `a01.ps1` (A0.1).

## 2. Kanały: przyczyna, poprawka, test celowany

Zasada podziału (po pomiarach, §2.5): każde pole, które rysowanie pisze między taktami, jest albo **czytane przez
symulację** — wtedy w fazach symulacji dostaje wartość kanoniczną, tę samą na każdej maszynie i taką, jaką dałaby jedna
klatka gry — albo **czytane tylko przez rysowanie** — wtedy zostaje rysowaniu (nic się nie zmienia na ekranie) i wypada z
haszu pełnego jako LOKALNE. „Migawka po takcie, przywrócenie przed poleceniami” (wzór WP-11b) okazała się tu **zła**: §2.1 c.

### 2.1 Sprite'y (`S = [el+0x50]`)
**a) `S+0x193` i test trafienia co do piksela** [K + Z]. Rysowanie `0x005BBA00` (z rysowania NPC `0x00486CD9` i PC
`0x0049184E`) rysuje bieżącą klatkę do **własnej powierzchni elementu** `[el+0x54]` (SBDrawManager `[S+0x1D8]`: blokada
`0x005E5A00`, zwolnienie `0x005E5EA0`), z nałożeniem przesłon poziomu (drzewa) — wtedy `S+0x193 = 1` (`0x005BBC8A`), bez
nich `0`. Test trafienia `0x005B9E30` (slot `+0x18` elementu: klik w fazie poleceń, najechanie w rysowaniu) przy
`S+0x193 == 1` najpierw rysuje do tej powierzchni czystą bieżącą klatkę (`S+0x184` / `S+0x186`, `0x00504CD0`), przy `0`
bierze piksel z tego, co narysowała **ostatnia klatka** — dla elementu nierysowanego od zmiany klatki animacji (poza widokiem,
mniej klatek niż taktów) to starszy obraz. `S+0x193` czyta tylko `0x005B9FAC` (test trafienia), piszą go tylko konstruktor,
odczyt zapisu i rysowanie — które ustawia go zawsze, zanim go użyje. **Poprawka**: przed fazą poleceń (etap 395) i po pętli
okna w fazie `S+0x193 = 1` dla każdego sprite'a — test trafienia odpowiada wyłącznie ze stanu symulacji. W haszu `S+0x193`
zostaje w stanie spornym (po takcie wszędzie 1).

**b) Prostokąt `S+0x1A0..0x1B0` i ramka zaznaczania** [K + Z]. Prostokąt świata sprite'a (punkt zaczepienia `S+0x1C` +
przesunięcie i rozmiar bieżącej klatki) liczy tylko `0x005B9CE0` [K: wywołania z rysowania PC `0x004918A3` i NPC `0x00486B21`,
gałęzie elementu ukrytego `[el+0x12] = 0`; skąd dla widocznych — [N]]. [Z] Po każdej klatce prostokąty PC / NPC są
prostokątami stanu po ostatnim takcie: przebiegi bez poprawki (`rect=0`, kamera jak w nagraniu `yrn` i w rogu `yr0`) mają hasz
pełny równy przebiegowi z poprawką od taktu 1; różny jest **takt 0** — pierwsza faza po wczytaniu, przed którą gra nie narysowała
poziomu (menu pauzy, WP-11b): prostokąty z pliku. Ramka zaznaczania w fazie poleceń (`0x004CDCC0`, puszczenie przycisku po
przeciągnięciu) zaznacza każdego bohatera `E+0x493C`, którego `S+0x1A0` (`0x004622D0`) przecina ramkę. [Z] N1 ma takie puszczenie
w takcie 1085 (R 129): z prostokątami z migawki po takcie (§2.1 c, `rs1`) dało `ev=4/4 rt=1 sel=-` zamiast nagranego
`ev=8/8 rt=3 sel=157`; pułapka na prostokącie Robina: zapisy w oknie C tylko w taktach 1085 i 1167 (`0x005FC396`, `0x0060831C` —
przecięcie normalizuje prostokąt w miejscu). Wynik ramki zależy więc od tego, czy po ostatniej zmianie stanu była klatka (takt 0
po wczytaniu, kilka taktów bez klatki przy nadrabianiu, okna). **Poprawka**: przed fazą poleceń i po pętli okna w fazie
`0x005B9CE0` dla każdego PC i NPC (elementy z metodą rysującą `0x00491570` / `0x00486A80`) — to, co policzyłaby jedna klatka, ten
sam prostokąt na każdej maszynie. W haszu `S+0x1A0..0x1B0` zostaje w stanie spornym (`total`), teraz kanoniczny.

**c) Pola tylko-rysowania → LOKALNE** [K + Z]. `S+0x18A` — zatrzask zdarzenia klatki (`0x005BB5F0`: zdarzenie bieżącej klatki
animacji, np. krok, odpala rysowanie raz, gdy różne od zapamiętanego; czytają tylko funkcje rysujące `0x00486B6E`,
`0x004918FC` …); `S+0x192` (narysowany; czytelnika brak); `S+0x19A..0x19D` (rozmiar narysowanej klatki, `0x005BBACF`;
czyta `0x005BA130` rysowania). Poza haszem pełnym (`kSpriteMask`). **Migawka / przywrócenie odrzucone**: (1) przywracany
`S+0x18A` co takt kasowałby zatrzask — zdarzenie klatki (dźwięk kroku) odpalałoby się co takt zamiast raz na klatkę
animacji [K]; (2) seria `z` (migawka po takcie + przywrócenie `S+0x18A`, `+0x192..0x193`, `+0x19A..0x19D`, `+0x1A0..0x1B0` i pól
`+0x06..+0x0B` rekordów `RHTitbits`) — powtórki równe sobie, ale **różne od nagrania**: N1 R 129 (takt 1085), hasz lekki od
2477 (`verify_z.txt`); rozbite przebiegi: samo przywrócenie sprite'ów (`rs1`) — tak samo różne, samo `RHTitbits` (`rr1`) —
równe; samo przywrócenie rozmiaru `S+0x19A..0x19D` przy poprawce b (`gds`) — równe nagraniu (rozmiaru symulacja nie czyta).

**Testy celowane** (§4.2): usterka `fault=surface` (pierwszy bohater z powierzchnią „nienarysowaną”: kolor przezroczysty,
`S+0x193 = 0`) w powtórce `n1s` (klik w Robina w takcie 136): bez poprawki a klik nie trafia, z nią — jak w nagraniu; kamera
powtórki w lewym górnym rogu (`cam_corner_f1.scn`) — bez poprawki a (`sprite=0`) `total` różny w każdym takcie (`S+0x193` idzie
za tym, co narysowane), z nią równy; poprawka b — prostokąty z migawki (`rs1`) zmieniają ramkę zaznaczania w takcie 1085, bez
poprawki (`rect=0`) `total` różny w takcie 0 (prostokąty z pliku, zanim gra narysowała klatkę), z nią równy w każdym takcie.

### 2.2 `RHTitbits` (`E+0x4668`, znaczniki akcji)
[K + Z] Rysowanie (`0x004D0C49 → 0x005C72A0`) co klatkę liczy klucz głębi rekordu (`+0x24`; z `[S+0x1C4]` elementu ± stała —
stan symulacji) i **sortuje listę** (`0x005C8980` = `std::list::sort`, scalanie — stabilne), a rysowanie znaczników
(`0x005C3FC0`, tablice skoków `0x005C7168`, `0x005C724C`) pisze w rekordach (rekord = węzeł + 8) `+0x06` (animacja), `+0x08`
(klatka), `+0x0A` (krok): rodzaje 1, 2, 13 (`0x005C675F`) i 14 (`0x005C67C1`) animuje co klatkę przez własny sprite znaczników
**tylko w widoku** (`0x005BA130`), rodzajowi 9 (`0x005C4FFF`) wybiera animację, którą potem `RHTitbits::Update 0x005C7AC0` (takt)
tylko obraca (`0x005C7EFA`). Update idzie po liście **po indeksie** i dla rodzajów 5 / 6 losuje `rand()` (`0x005C7C40`,
`0x005C7CA1`) — **kolejność decyduje, który rekord dostaje którą liczbę** (pola `+0x08` tych rodzajów to licznik życia → usunięcie).
Pól animacji rodzajów 1, 2, 9, 13, 14 nic innego nie czyta; `+0x08` rodzajów 4–7, 11 (liczniki życia) pisze tylko takt.
**Poprawki**: (1) przed fazą poleceń i po pętli okna w fazie `0x005C72A0` gry — kolejność, jaką daje jedna klatka (liczniki
klatki `+0x00`, `+0xA4`, `+0xA8` przywracane, klucze `+0x24` są i tak maską); sortowanie posortowanej listy niczego nie zmienia
(stabilne, klucze z symulacji), więc kolejność nie zależy od tego, czy między taktami była klatka. (2) w haszu pola `+0x06`,
`+0x08`, `+0x0A` rodzajów 1, 2, 9, 13, 14 — LOKALNE (`kTitLocalKinds`). Przywracanie tych pól odrzucone: animacja rodzaju 9
stanęłaby (takt obraca ją tylko przy `+0x06` ustawionym przez rysowanie).

**Test celowany** (§4.2): takt 5 ms (klatek mniej niż taktów) bez sortowania (`titbits=0`).

### 2.3 Licznik programu skryptu SI — artefakt haszu, nie symulacji
[Z] **Pułapka zapisu** na `[ai+0x78]` NPC 92 (`trapai=92`, 5 ms, 555 taktów, `always`): zapisy wyłącznie w oknie E (takt:
interpreter `0x00410057` / `0x00410066`, `0x004101F0` / `0x00410200`, `0x0041143B`, `0x0041030C` / `0x0041031C` / `0x00410329`),
w oknie L (między taktami) — 0; odczyty w oknie A to hasz. **Dziennik interpretera** (`ailog=60`, hak `0x00410010`): ruchy
licznika w 60 taktach N1 przy 40 i 5 ms — ten sam ciąg (takt, element, przed → po), różnica tylko w wartości „po” jednego skoku
(el90, takt 28: `F->AF1F` / `F->AC1F`) — a ta „wartość” to już różnica adresów (niżej). Licznik nie posuwa się więc poza taktem i
nie zależy od klatek.
[K] Licznik wskazuje w skrypt punktu trasy: `[ai+0x34]` = `RHPath`, punkty `[path+4] .. [path+8]`, skrypt punktu
`[wp+0x74]` (blok z `malloc`, rozmiar u16 `[wp+0x70]`: `0x00551D56..0x00551D71`), w nim bloki `[u16 len][polecenia]`; wybór
bloku `0x0041139D..0x00411438`: licznik = blok + 2, `[ai+0x7C]` = `len` (bajty do wykonania; interpreter działa tylko przy
`[ai+0x7C] > 0`, `0x0041004B`). `0x00415403` zapisuje `(u16)(licznik − [bieżący punkt+0x74])` — gdy SI idzie już do następnego
punktu (albo licznik został w bloku innego bufora), to **różnica adresów dwóch bloków sterty**, a układ sterty zależy od tego, co
alokuje rysowanie (5 ms: inna liczba klatek; HD: inne bufory). Przykłady [Z]: el116 w takcie 10 — `pc=00002A9F` (surowe
przesunięcie, nie wskaźnik), baza bloku inna w A i B; el81 w HD co ~265 taktów — licznik 0x13D bajtów przed bieżącym blokiem w
jednym procesie, za nim w drugim; el123 — licznik na zwolnionej pamięci przy „6 bajtach do wykonania”.
**Poprawka (w haszu)**: zamiast tych 2 bajtów postać kanoniczna (4 B): brak poleceń (`[ai+0x7C] ≤ 0`) → `FFFF`; licznik < 0x10000
(surowe przesunięcie) → `FFFE` + wartość; wskaźnik w skrypcie któregoś punktu trasy SI (dokładnie, z rozmiarem) → (numer punktu,
przesunięcie); poza nimi → `FFFD` („gdzie indziej”). **Test celowany**: `SHERWOODFIX_COOP_AIPC=raw` (zapis jak w grze).

### 2.4 Inne artefakty haszu (wskaźniki, pamięć niezainicjowana) [Z, spisy A ↔ B]
| Miejsce | Co | Dowód |
|---|---|---|
| `0x0048B8E8` +0x68..0x6B | blok NPC `+0x654` (0x90 B) zawiera **wskaźnik** `+0x6BC` (jego cel zapisuje osobno `0x004C3A10`, `0x0048B929`) | 5 ms ↔ 40 ms: rdzeń różny od taktu 0 tylko przez te bajty (8 NPC, `0x0B43…` ↔ `0x0A52…`) |
| `0x0048B93E` +14..15 | u16 `+0x4EA` bloku `+0x4DC`: pisze tylko konstruktor `0x0048F892`, czytelnika brak | `0x0BB2` ↔ `0x0AC2` (połowa adresu) |
| `0x0040F4F7` (2 B) | u16 `+0x10` rekordu SI (`RHartificialintelligence.cpp`): takt kopiuje rekord z 0x2C-bajtowej struktury na stosie (`0x0044D834 rep movsd`), w której `+0x10` nie jest ustawiane — **bajty stosu po klatkach** | pułapka zapisu (`trapai=92+1780:2`, takty 300–649): tylko ta kopia i hasz; WP-12 widziało to samo w `censusab_520.txt` |
| `0x0055B08E` (2 B) | u16 `+0x02` zlecenia drogi (`RHPathFinder`, `+0x00` rodzaj) | brak dostępu w kodzie dróg; różne przy wszystkim innym równym |
| `0x00586B44` +0..3 | blok 12 B sekwencji `0x00586B3F` to **trzy** wskaźniki (WP-12 ciął +4..12) | `0x167ADB00` ↔ `0x158DD400` |

To one, nie stan SI, dawały „przejściowe różnice rdzenia” WP-12 przy 40 ms (te same przedziały taktów 98–99 … 2428–2459 w
parach procesów) — po cięciach każda para N1 jest równa w każdym takcie (§4).

### 2.5 Spis zmian między taktami (co jeszcze pisze rysowanie) [Z]
`census=1` (każdy bajt sprite'ów, rekordów i nagłówka `RHTitbits`, elementów: po takcie ↔ przed następną fazą poleceń; N1
40 ms bez poprawek: 730 przerw, `coop_n1v_e40_contest.txt`; 5 ms: `coop_n1v_e5_contest.txt`; z poprawkami:
`coop_n1v_h40_contest.txt`): sprite'y — `+0x18A`, `+0x193`, `+0x19A`, `+0x19C`, prostokąt `+0x1A0..0x1AF`, bufory podglądu
`+0x1B4..0x1C0` (poza strumieniem); rekordy `RHTitbits` — `+0x06`, `+0x08`, `+0x0A`, klucz `+0x24`; nagłówek — kursor listy
`+0x2C..0x37` (poza strumieniem, hasz go przywraca), `+0x00`, `+0xA4`, `+0xA8` (liczniki klatki — czyta tylko rysowanie, poza
strumieniem); elementy — `+0x092` (najechanie, WP-11b), zanik `+0x480..` (WP-10b), `+0x18`, `+0x38`, `+0x40..0x4F` (elementy 68,
90, 111, 122 — pułapki zapisu i odczytu `trapai=111+40:2,111+48:4,68+48:4,90+18:1`: tylko okno L, `0x0045AC01..1F` i
`0x004D16DE..2C` z pętli listy rysowania; w spisie bloków ich nie ma — poza strumieniem), u Robina `+0x218..0x223`,
`+0x26C..0x26E`, `+0x274` (rzadko; w spisie bloków ich nie ma). Poza §2.1–§2.2 nic z tego nie jest czytane przez symulację w N1 / N3 / N4.

## 3. Haki, etapy, polecenia

| Co | Gdzie | Uwagi |
|---|---|---|
| etap 395 „przed” / „po” | `coop_contest` | „przed”: po `coop_view` 300, `coop_cam` 350, `coop_trap` 390, przed `coop_det` / `coop_hash` / `coop_cmd` 400 (kontekst `Live`); „po”: tylko migawki testowe. Priorytet spoza stałych `coop_tick.h` (jak 390 / 410 / 450 / 690) |
| obserwator pętli okna | `coop_contest` (`Cmd::AddDialogObserver`) | po wyjściu z okna otwartego w fazie: `S+0x193`, prostokąty i kolejność `RHTitbits` jeszcze raz (klatki okna to klatki gry) |
| przebieg pętli 650 | `coop_contest` | `co contest ai` |
| wywołania gry | `coop_contest` | `0x005C72A0` (prolog `55 8B E9 56 8B 85 A4 00 00 00 85 C0`), `0x005B9CE0` (`6A FF 68 60 F2 66 00 64 A1 00 00 00 00 50`), test: `0x005E5A00` / `0x005E5EA0` (blokada powierzchni); prologi z pliku sprawdzane w `Install` — przy różnicy wpis w logu i brak tej części |
| hak `0x00410010` (interpreter SI, `thiscall(ai, u8)`, `ret 4`, prolog `53 8A 5C 24 08 55 56 57 8B F1`) | `coop_contest` | **tylko tryb testowy i `ailog=N`** (`Coop::HookGame`); poza nim nie ma haka |
| polecenia | `co contest [stat] \| fix sprite\|rect\|titbits\|all on\|off \| census on\|off \| ai ID[,..] \| trapai X[,..]`, `co contesthelp` | `trapai`: `ID` (licznik SI), `ID+HEX[:LEN]` (pole elementu), `IDs+HEX[:LEN]` (pole sprite'a) → `co trap set A+… always` |
| zmienne testowe | `SHERWOODFIX_COOP_CONTEST="sprite= rect= titbits= census= trapai=X,X@T ailog=N fault=surface sprrestore=1 recrestore=1"`, `SHERWOODFIX_COOP_AIPC=raw`, `SHERWOODFIX_COOP_HASHLOCAL=off` | tylko tryb testowy |

Log [Z]: `Coop: contest - installed: sprite fix on, titbits fix on, census off.`, `Coop: contest - level tick 0: no snapshot …`
(tylko przy wariantach testowych z migawką), `Coop: contest - session '…' tag … ends: ok contest sprite=on rect=on titbits=on
… phases=… rects=… 0x193 forced … titbits sorts … reordered …`.

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (`run1.ps1`, `series.ps1`, `a01.ps1`: żaden `Game.exe` spoza `coopmirror\`) — gra
gracza nie działała ani razu; tylko lustra A / B z własnym katalogiem roboczym, VSync 0; instancje kończone po PID przez
`coop_lab.ps1`; po pracy żaden `Game.exe`. Cisza: „no audio session” w każdym przebiegu (pliki `run_*` w `tools\out\coop\lab\`).
Dwa przebiegi naraz (A i B), więc koszt haszu pełnego w seriach ~21 ms (N1), ~45 ms (N3) — sam przebieg ~11 ms.

### 4.1 Seria końcowa (budowa ON `702134D40279E5D7`, `series_final.txt`, werdykty `verify_y.txt`)
Wzorzec haszu pełnego: `y1a` / `y3a` / `y4a` (lustro A, 1280, 40 ms). Kolumna „nagranie”: hasz lekki w każdym wspólnym takcie,
losowania, linie X / R wobec nagrań `n1v` / `n3c` / `n4c` (zrobionych przed WP-12b, bez tych poprawek).

| Sesja | Wariant | Nagranie | Hasz pełny ↔ wzorzec |
|---|---|---|---|
| N1 `n1v` | `y1b` B 40 ms | PASS (3 035 taktów, 3 946 losowań, X / R 150) | `total` i `core` równe w 3 037 / 3 037 |
| | `y1t` 5 ms | PASS | równe 3 037 |
| | `y1h` 2560 HD (`coop_hd_plain.ini`, `-HdRoot`) | PASS | równe 3 037 |
| | `y1i` HD z klatkami pośrednimi (`coop_hd.ini`: `SmoothMotion`, `HDInBetween`) | PASS | równe 3 037 |
| N3 `n3c` | `y3b` B 40 ms | PASS (8 702 losowania, X / R 24) | równe 2 026 / 2 026 |
| | `y3t` 5 ms | PASS | równe 2 026 |
| | `y3h` HD + kamera w prawym górnym rogu | PASS (R: 2 linie różne tylko `cam=`) | **różne** w 2 026: `stream` równy w 2 026, `cam` różny w 2 026 (kamera sesji z wczytania) |
| | `y3i` HD z klatkami pośrednimi | PASS | jw. (`stream` równy, `cam` różny) |
| N4 `n4c` | `y4b` B 40 ms | PASS (792 losowania, X / R 1) | równe 642 / 642 |
| | `y4t` 5 ms | PASS | równe 642 |
| | `y4h` HD + „lupa” (`n4c_zoom_hd.scn`) | PASS | równe 642 |
| | `y4i` HD z klatkami pośrednimi + „lupa” | PASS | równe 642 |

Liczniki (`Coop: contest - session … ends`): N1 ~46 prostokątów na fazę, `0x193 forced` ~39 000 na 3 038 faz (rysowanie wraca
do 0), sortowania co fazę, `reordered 0` we wszystkich przebiegach (także 5 ms — co najmniej jedna klatka między taktami).

### 4.2 Testy celowane (`targeted_final.txt`)
| Kanał | Bez poprawki | Z poprawką |
|---|---|---|
| `S+0x193` — usterka `fault=surface` (przed każdą fazą powierzchnia pierwszego bohatera wypełniona kolorem przezroczystym, `S+0x193 = 0` — jak u odbiorcy, który go nie narysował) w powtórce `n1s` (B, WP-11b: klik w Robina w takcie 136, nic nie zaznaczone) | `fs0` (`sprite=0`): klik nie trafia — R 136 `ev=1/1 rt=0 sel=-` zamiast `ev=5/5 rt=3 sel=157`; hasz lekki od 196, losowania od 320 | `fs1`: = nagranie (366 taktów, 486 losowań, X / R 10) |
| `S+0x193` — kamera powtórki w lewym górnym rogu (`cam_corner_f1.scn`) | `yc0` (`sprite=0`) ↔ `y1a`: `total` różny w 3 037 / 3 037, `core` równy | `yc1` ↔ `y1a`: równe |
| prostokąt `S+0x1A0` | `rs1` (prostokąt i rozmiar z migawki po takcie): R 1085 `ev=4/4 rt=1 sel=-` zamiast `ev=8/8 rt=3 sel=157`; `yrn` / `yr0` (`rect=0`, kamera jak w nagraniu / w rogu) ↔ `y1a`: `total` różny w takcie 0 (prostokąty z pliku) | `y1a`: = nagranie; `rr1` (tylko znaczniki z migawki), `gds` (tylko rozmiar `S+0x19A..0x19D` z migawki): = nagranie |
| `RHTitbits` — kolejność | `yt0` (`titbits=0`, 5 ms) ↔ `y1a`: równe — w N1 brak rodzajów 5 / 6, `reordered 0` [rozjazdu nie wywołano] | — |
| pola LOKALNE poza haszem | `ycl` (`SHERWOODFIX_COOP_HASHLOCAL=off`, kamera w rogu) ↔ `y1a`: `total` i `core` różne w 3 037 | `yc1`: równe |
| licznik SI | zapis jak w grze (`SHERWOODFIX_COOP_AIPC=raw`): `yra` (40 ms, A) ↔ `ytr` (5 ms): `core` różny od taktu 10 w 3 006 taktach; `yra` ↔ `yhr` (HD, B): od 10 w 3 024 | postać kanoniczna: `y1a` ↔ `y1t` / `y1h`: równe |

Każdy przebieg celowany poza `fs0` (i `rs1`, `z*`) jest równy nagraniu (hasz lekki, losowania, X / R) — przełączniki zmieniają
tylko to, co liczy hasz pełny. (Linie `tr` / `hr` ↔ `y1a` w pliku porównują zapis surowy z kanonicznym — bez znaczenia.)

### 4.3 Diagnoza (pliki sesji w lustrach, `census_findings.txt`, `runs.txt`)
Pary spisów tego samego taktu A (40 ms) ↔ B (5 ms / HD) po kolejnych krokach (`cendiff2.py`): `c40`/`c5` (takt 12) i `e40`/`e5` —
wskaźnik `+0x6BC` od taktu 0; `f40`/`f5` (300) — liczniki SI el92, el116 i `+0x4EA`; `i40`/`i5` (10) — licznik SI el116
(`pc=00002A9F`, surowe przesunięcie); `l40`/`l5` (100) — el110: licznik poza skryptami trasy; `m40`/`m5` (500) — rekord SI `+0x10`;
`n40`/`n5` (98) — zlecenie drogi `+0x02`; `p40`/`p5` (646) — blok sekwencji `+0`; `q40`/`qhd` (5) — równe; `r40`/`rhd` (173) —
el81 HD: licznik przed bieżącym blokiem (A) / „w nim” (B). Pułapki: `g5` (`trapai=92,116`: el92 tylko okno E; el116 — inny obiekt
SI), `t1` (pola elementów 68 / 90 / 111: tylko okno L), `t3` (`92+1780`: rekord SI `+0x10` — tylko kopia `0x0044D834`), `trp`
(prostokąt Robina: okno C w taktach 1085, 1167). Dziennik interpretera: `coop_n1v_i40_ai.txt` / `coop_n1v_i5_ai.txt`. Spis zmian
między taktami: `coop_n1v_e40_contest.txt`, `coop_n1v_e5_contest.txt`, `coop_n1v_h40_contest.txt`. Seria z migawką (odrzucona):
`series_main.txt`, `verify_z.txt` (budowa `33B94D22…`). Spisy bloków (~5 MB każdy) i zrzuty elementów po weryfikacji skasowane
(`deleted_dumps.txt`, 121 plików, ~380 MB).

## 5. Zachowanie wobec gry jednoosobowej

| Poprawka | Czy gracz może coś zauważyć |
|---|---|
| `S+0x193 = 1` w fazach | **Nie** na ekranie: rysowanie ustawia `S+0x193`, zanim go użyje, i rysuje powierzchnię od nowa. Klik (test trafienia) ocenia kształt **bieżącej** klatki animacji zamiast ostatnio narysowanego obrazu — różnica tylko dla elementu nierysowanego od zmiany klatki (poza widokiem, mniej klatek niż taktów) albo przy pikselu na krawędzi między dwiema klatkami; w grze jednoosobowej przy ≥ 1 klatce na takt i elemencie w widoku obraz = bieżąca klatka. Koszt: jedno narysowanie klatki do powierzchni na test trafienia (jak w grze przy przesłonach) |
| prostokąt `0x005B9CE0` dla PC / NPC w fazach | **Nie** w zwykłej grze: to ten sam prostokąt, który liczy klatka po takcie (pomiar: od taktu 1 hasz równy przebiegowi bez poprawki). Inaczej tylko w pierwszej fazie po wczytaniu (prostokąt bieżący zamiast zapisanego w pliku — ramka zaznaczania w takcie 0 łapie bohatera tam, gdzie stoi) i w taktach bez klatki (nadrabianie). Z `SmoothMotion` [N]: gdyby klatka liczyła prostokąt z pozycji pośredniej, tu jest prawdziwa (różnica ułamka kroku). Nic na ekranie |
| sortowanie `RHTitbits` przed fazą | **Nie**: gra jednoosobowa rysuje po każdym takcie co najmniej jedną klatkę (`Run`: takt `0x0050FEE6`, potem `RenderFrame` `0x0050FF05`), więc lista jest zawsze tak posortowana; klatka po takcie sortuje ją jeszcze raz (bez zmiany), liczniki klatki (mruganie, faza) są przywracane |
| hasz: kanoniczny licznik SI, cięcia, pola LOKALNE | **Nie** — tylko to, co liczy hasz pełny; symulacja bez zmian |
| hak interpretera SI, usterka `fault=surface`, spis | tylko tryb testowy ze zmienną środowiskową — poza nim nie istnieją |

Wszystkie powtórki serii końcowej (N1 / N3 / N4, każdy wariant) są równe nagraniom zrobionym bez tych poprawek: hasz lekki
w każdym takcie, każde losowanie, linie X i R (§4.1).

## 6. A0.1, pliki gracza, `hd\`

**A0.1: PASS** na obu budowach (`a01_final.txt`, procedura §6.1, znaczniki `a01off12b` / `a01on12b`):
- OFF `tools\out\coop\build_off` — `8C8E50D504EC717A` (886 784 B), **bez zmian** względem WP-11b / WP-12 (żadne źródło budowy OFF
  się nie zmieniło; przebudowa nic nie linkowała, `build_off_1.log`): `-Smoke` PASS (A 514, B 552 takty), powtórka `m1` ↔ `A/busy`
  `-Strict` PASS — 1 631 taktów, każdy klucz i zrzuty elementów równe (`verdict_20261130_110539_m1_Abusy-Ba01off12b.txt`).
- ON `tools\out\coop\build` — `702134D40279E5D7` (1 083 904 B) z `Enabled=0`: w logu jedna linia `Coop: this build has the co-op
  code … co-op OFF … no co-op hook`, `-Smoke` PASS (A 526, B 554), `m1` `-Strict` PASS
  (`verdict_20261130_110822_m1_Abusy-Ba01on12b.txt`). Bez ostrzeżeń kompilatora i linkera. Po A0.1 zmieniły się tylko komentarze
  (`coop_contest.*`, `coop_hash.cpp`): przebudowa `F78ADBF11F8CA2ED` różni się od `702134D4…` wyłącznie znacznikiem czasu
  (`.text`, `.data`, `.reloc`, `.rsrc` identyczne — `wp10b\pecmp.py`); lustra A i B mają `F78ADBF1…`.

Pliki gracza: `user_files_before.txt` = `user_files_after.txt` = wzorzec WP-10b (23 pliki bez zmian); `hd\`: `hd_before.txt` =
`hd_after.txt`. `tools\deploy.ps1`, `src\build`, `htest.ps1` nieużywane; do katalogu gry nic nie trafiło.

## 7. Co nie wyszło, ograniczenia, odstępstwa

1. **N3 w HD nie przechodzi formalnie** [Z]: jedyną różnicą haszu pełnego jest kamera sesji z wczytania (wyżej, §8) — poza
   plikami tego pakietu (`coop_cam`, WP-11c) i z góry przypisana WP-13.
2. **Wzór „migawka po takcie / przywrócenie przed poleceniami” odrzucony** [Z + K] — seria `z` (`verify_z.txt`): powtórki równe
   sobie we wszystkich wariantach, ale N1 różne od nagrania od taktu 1085 (ramka zaznaczania na prostokątach z pliku). Rozbicie
   (`rs1`, `rr1`, `gds`) wskazało prostokąt. Do tego [K] zatrzask `S+0x18A` i animacja znaczników rodzaju 9.
3. **Kanał 2 bez rozjazdu w nagraniach** [Z]: N1 ma 45 rekordów rodzaju 9, po jednym 1 i 14; rodzajów 5 / 6 (losujących) brak;
   przy 40 i 5 ms przed każdym taktem była klatka (`reordered 0`). Poprawka kolejności wynika z kodu [K] (`0x005C7C40`,
   `0x005C7CA1` w pętli po indeksie) — jej skutek [N] (wywołałaby go scena ze znacznikami rodzajów 5 / 6 i takty bez klatki —
   nadrabianie w lockstepie, WP-21a).
4. **Pułapki wielogrupowe nie zadziałały w całości**: `run1.ps1 -Env` dzieli zmienne po `;`, więc `SHERWOODFIX_COOP_TRAP` z
   grupami rozdzielonymi `;` dostał tylko pierwszą grupę (prostokąt i rozmiar Robina). Nie zmierzone pułapką: `S+0x193`,
   `S+0x18A`, `S+0x192`, pola Robina `+0x218..+0x274` — dla `S+0x193`, `+0x18A`, `+0x192` czytelnicy z listingu [K] (jedyny odczyt
   `S+0x193`: `0x005B9FAC`; `S+0x18A`: `0x005BB622`; `S+0x192`: brak), pola Robina poza strumieniem.
5. **Skąd rysowanie liczy prostokąt widocznych PC / NPC** — [N] (wywołania bezpośrednie są tylko w gałęziach ukrytego elementu);
   pomiar mówi, że po klatce prostokąty są bieżące (§2.1 b), i poprawka robi dokładnie to.
6. **Licznik SI „gdzie indziej”** (wskaźnik poza skryptami trasy przy niezerowym `[ai+0x7C]`, np. el123 na zwolnionej pamięci):
   hasz traci wtedy informację, dokąd wskazuje — gdyby SI to wykonało, rozjazd wyjdzie kolejnymi polami SI. Tłumaczenie wskaźnik →
   id (wszystkie bufory skryptów) — WP-42 [N].
7. Nowy hak w grze tylko w teście: `0x00410010` (`ailog`), właściciel `coop_contest` — do tabeli §3.8 jako narzędzie testowe.
   Etap 395 zajął ostatnie miejsce potoku (24 / 24): następny moduł z etapem musi powiększyć `kMaxStages` w `coop_tick.cpp`
   (WP-INT) albo dzielić etap.
8. Odstępstwa od listy plików: żadne — `coop_contest.*` (nowy), `coop_hash.cpp`, `coop.cpp` (linia WP-INT), `src\CMakeLists.txt`.
   `coop_det.*`, `coop_view.*`, `motion_smooth.*` i reszta bez zmian.

## 8. Dla WP-13 (i dalszych)

- **Kamera sesji z wczytania w HD** (N3, F2): jedyna różnica haszu pełnego, jaka została (§4.1) — `Cam::Session()` bierze
  kamerę z silnika po wczytaniu, a ta jest już przycięta do lokalnego widoku: 1280 → (342, 2800), HD 2560 → (0, 2080); strumień
  równy w każdym takcie. WP-11c §8 / WP-12 §8 to przewidziały: kamera sesji z bajtów pliku przed przycięciem. Podpowiedź: hak
  `0x005F52B0` (`coop_hash`) widzi każdy blok czytany przez archiwum gry — blok obejmujący `E+0x4738` przy wczytaniu niesie
  kamerę z pliku.
- **Po wczytaniu nic do wołania dla WP-12b**: `S+0x193`, prostokąty PC / NPC i kolejność `RHTitbits` są liczone od nowa przed
  każdą fazą poleceń ze stanu symulacji (bez migawki). Pierwsza faza po wczytaniu dostaje je tak samo. Gdy WP-13 doda fazę
  „wczytywanie” / `PostInitialize` jako fazę symulacji, która coś zaznacza albo klika — te trzy poprawki tam też (dziś: tylko
  etap 395 i obserwator okna).
- **Hasz pełny**: postać kanoniczna licznika SI i nowe cięcia (§2.3, §2.4) — porównywać `core` i `total` (oba równe w każdym
  wariancie). Wskaźniki są wycięte, nie tłumaczone na id (WP-42 [N]). Spis bloków (`SHERWOODFIX_COOP_DEEPCENSUS=T`) pokazuje
  bajty cięte jako `__`, element pisanej części (`?@el<id>+<przesunięcie>`) i licznik SI (`pc= base= left= wp=`) — dwa spisy
  różnicuje `cendiff2.py` (tylko to, co hasz widzi).
- **Ramka zaznaczania i test trafienia w fazie poleceń** są teraz deterministyczne (prostokąty, `S+0x193`); WP-31a (ramka
  zaznaczania jako F gracza `E+0x78..0x87`) i WP-32 (blokady) mogą na tym polegać. Najechanie w rysowaniu (`Live`) — bez zmian.
- Zostają LOKALNE (poza haszem, poza symulacją): `S+0x18A`, `+0x192`, `+0x19A..0x19D`, animacje znaczników rodzajów 1, 2, 9,
  13, 14 — każda maszyna rysuje je po swojemu; gdyby kiedyś logika zaczęła je czytać, bariera (WP-12) pokaże zmianę rdzenia.
- Narzędzia: `co contest trapai …` (pułapki zapisu na polach elementów / sprite'ów / licznikach SI po id), `ailog=N` (ruchy
  licznika SI), `census=1` (co rysowanie zmieniło między taktami), `fault=surface` (powierzchnia „nienarysowana”).
