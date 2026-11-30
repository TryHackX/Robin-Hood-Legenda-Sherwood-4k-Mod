# WP-10b — Warstwa determinizmu (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: zapora RNG w czterech fazach, ziarno sesji, `time` w zapisie, słowo x87
`0x027F` na wejściu faz (z pomiarem słowa w działającej grze), wątek drogi zsynchronizowany z taktem i nieważny
prostokąt widoku, flagi zoomu w takcie, deterministyczny szum otoczenia NPC (`0x0048A830`), hasz lekki bez pól zaniku,
zrzuty. Kryteria: A1.1, A0.1. Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki:
`tools\out\coop\lab\` i `tools\out\coop\wp10b\` (niżej same nazwy plików), pliki sesji w
`coopmirror\<A|B>\tools\out\harness\`. Nic nie zostało zatwierdzone (commit robi sesja główna).

**Nowe źródło rozjazdu, poza listą §4.1** (znalezione przez A1.1 przy `SHERWOODFIX_TICKMS=5`, §5 pkt 1): **koniec
kwestii mówionej oddaje logice moduł dźwięku, w czasie rzeczywistym** — strażnik po „Hm?” wraca do spokoju (stan AI
`0x79`) dopiero, gdy aktualizacja dźwięku (`0x005A9420`, przebieg pętli, kontekst `Live`) uzna według `timeGetTime`,
że kwestia się skończyła, i zawoła `właściciel->vtbl[0x9C]`. Poprawka w tym pakiecie (hak `0x005A8B70`, §2):
logika biegnie tak, jak gra biegnie przy wyłączonym dźwięku — kwestia kończy się dla logiki od razu, gracz słyszy ją
w całości. Do decyzji użytkownika jak §12 domyślne 14 (§6).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_det.h`, `coop_det.cpp` (nowe) | zapora RNG (generator wspólny = `holdrand` CRT wątku gry, generator lokalny modułu), `srand`, `time` ziarna zapisu, słowo x87, czekanie na wątek drogi, prostokąt widoku, flagi zoomu, szum otoczenia NPC, kwestie mówione, spis wywołań `rand()` (rodzaj × miejsce); polecenia `co det`, `co seed`, `co noise det\|game`, `co voice det\|game`, `co randdump`, `co dethelp`; API: `SetSessionSeed`, `SessionSeed`, `SharedState`, `PhaseEnter` / `PhaseLeave` (dla WP-13), `Counters`, `SharedTotal`, `SetRandSink`, `WriteCensus`, `Describe` |
| `src\coop\coop_hash.h`, `coop_hash.cpp` (nowe) | hasz lekki po każdym takcie (`Light()`, `LightTick()`, `Valid()` — dla WP-21a), zrzuty elementów (co 50 taktów sesji, `co dump`, `co dumpevery N`), zrzut surowy wybranych elementów co takt (`co rawdump ID,…`), pliki sesji testowej obok plików `coop_test`, polecenia `co hash`, `co dump`, `co dumpevery`, `co randlog`, `co rawdump`, `co hashhelp`; w trybie testowym zmienne `SHERWOODFIX_COOP_DUMPEVERY`, `SHERWOODFIX_COOP_RAWDUMP` (działają od taktu 0 sesji) |
| `src\coop\coop.cpp` | WP-INT za zgodą zlecenia: `#include "coop_det.h"`, `#include "coop_hash.h"` i dwie linie `Det::Install(); Hash::Install();` **przed** `Cmd::Install()` (etap 400 i polecenia `co` modułów WP-10b idą przed `coop_cmd` / `coop_test`) |
| `src\CMakeLists.txt` | `coop/coop_det.cpp`, `coop/coop_hash.cpp` na liście źródeł budowy ON |
| `docs\coop\WP-10b.md` | ta notatka |

Pomocnicze (nieśledzone, `tools\out\coop\wp10b\`): `series.ps1` (seria przebiegów A1.1; przed każdym startem sprawdza,
że nie działa żaden `Game.exe` spoza `coopmirror\`), `verify.ps1` (werdykty serii z plików), `hashcmp.py` (dwa pliki
haszu na każdym kluczu + pliki `rand`), `rawcmp.py` (dwa zrzuty surowe bajt po bajcie), `cpuburn.ps1` (16 wątków,
kończy się sam), `zoom_replay.scn` (powtórka z kółkiem myszy co 200 taktów), `rawdump.scn`, `soundret.py` (wywołania
kodu dźwięku, których wynik logika czyta), `reach.py`, `pecmp.py`, `hd_listing.ps1`.

Budowy (linia konfiguracji z §8.1): `tools\out\coop\build` (ON) i `tools\out\coop\build_off` (OFF), bez ostrzeżeń
(`build_on_10.log`, `build_off_1.log`). Kopie: `winmm_on_wp10b_final.dll` (967 168 B, SHA-256 `3BA42BA9C6B90AB1…` —
budowa wszystkich prób końcowych, mapa `winmm_on_wp10b_final.map`; obecna w katalogu budowy `11D2D037…` różni się od
niej tylko znacznikiem czasu, §4.3) i `winmm_off_wp10b.dll` (886 784 B, `13A92640E48D352A…`; `.text` i `.data`
identyczne z budową OFF WP-10a, różnią się 2 bajty znacznika czasu w `.rdata` i nagłówek — `pecmp.py`).

## 2. Jak to działa

**Zapora RNG** [K + Z]. Hak `rand` `0x00642A7D`: na wątku gry w kontekście `Command` / `Tick` / `Load` / `PostInit`
i spoza kodu dźwięku (`0x005A6000..0x005B5800`, adres powrotu) → oryginał, czyli `holdrand` CRT wątku gry (to jest
generator wspólny — zapis, odczyt, `srand` i hasz widzą go jak dotąd). Wszystko inne na wątku gry (rysowanie,
aktualizacja dźwięku, menu, pętla okna — `OnDialog` daje jej kontekst `Live`, kod dźwięku wołany z logiki) → generator
lokalny modułu (wzór CRT, stan z QPC przy starcie; niczego nie musi powtarzać). Inne wątki → oryginał (ich własny stan
CRT). `srand` `0x00642A70` zawsze ustawia stan wspólny — wołają go tylko start gry (`0x0040A2A1`) i statyczny
`Serialize` AI (`0x00414B4C`: zapis i odczyt) [K]; każde wywołanie jest w logu.

**Ziarno zapisu** [K]. `time` w `0x00414AB8` (gałąź zapisu `0x004148B0`) zwraca bieżący stan wspólny zamiast zegara:
`srand` zaraz po nim nic nie zmienia, a plik niesie dokładnie ten stan, więc wczytanie przywraca generator z chwili
zapisu (§4.1 poz. 3). Hak siedzi na wejściu `time` `0x00642A9F` z filtrem adresu powrotu `0x00414ABD`; drugie
wywołanie (`0x0040A29B`, start gry) dostaje zegar. **Odstępstwo od tabeli §3.8**: tam „wywołanie `0x00414AB8`” —
`Coop::HookGame` zakłada haki na prologach, łatki miejsca wywołania fasada nie ma; skutek jest ten sam.

**Ziarno sesji**. `Det::SetSessionSeed(seed)` = stan wspólny (na wątku gry). Dziś woła je `coop_hash` w takcie 0
sesji testowej (etap 410 — po `coop_test`, który w etapie 400 sam wpisuje `0x5EED1234`, §5 pkt 4; `co seed X` zmienia
wartość, domyślna jest ta sama). Później: `SYNC_GO` (WP-22).

**Słowo x87** [Z]. `fnstcw` / `fldcw 0x027F`: w etapie 400 (przed `coop_cmd` — faza poleceń zaraz po nim), w etapie
500 (wejście taktu), po pętli okna otwartej w fazie (obserwator `Cmd::AddDialogObserver`) i w `PhaseEnter()` (dla
wczytywania i `PostInitialize` z WP-13). Zastane słowo jest mierzone w każdym z tych miejsc, w DllMain i co 64 / 256
wywołań `rand()` w fazie / poza fazą; inne niż `0x027F` wraca na koniec próby taktu (etap 995).

**Wątek drogi** [K + Z]. Stan `[0x006C0D40]`: 1 bezczynny, 2 zlecone, 4 liczy, 3 gotowe; przejście 2 → 4 → 3 robi
sam wątek (`0x005545C0`), bez wątku gry [K]. Wątek gry czeka (do 5 s, potem wpis `[ERROR]` i bez czekania, dopóki
wątek nie będzie znowu wolny), aż stan nie będzie 2 / 4: przed `0x005532A0` i po nim (oba miejsca zlecania, także
`0x0055373A`, są w tej funkcji), po każdym `0x005546E0` (start wątku: poziom, wczytanie `0x0055AED5`, zmiana mapy
przejść w takcie `0x004D2962`) i na wejściu fazy poleceń. Wynik zlecenia jest gotowy, zanim gra pójdzie dalej — trafia
do logiki w tym samym takcie niezależnie od procesora. `0x005532A0` dostaje własny prostokąt z `+0x10 = 0`
(`0x00608400` zwraca wtedy „nie”): każde czekające zlecenie ma klasę 3, kolejność nie zależy od kamery (§4.1 poz. 7).

**Flagi zoomu** [K + Z]. Etap 500: `[E+0x4790]`, `[E+0x4791]` odłożone i 0 na czas `o_EngineTick` (świat nie staje
przy animacji zoomu); etap 700: z powrotem, chyba że takt sam je ustawił (zostają, wpis w logu). Pętla okna otwartego
w takcie dostaje na swój czas flagi lokalne (jej rysowanie kroczy animację), po niej flagi z rysowania są lokalnymi.

**Słuch strażników — wariant „stała”** [K] (§4.1 poz. 33, §12 domyślne 14). `0x0048A830(npc)`: szum = max(szum
poprzedni wygaszony krokami taktu — `[npc+0x4FC]` → `[[0x006C08A4]]` = `E+0x4A94`; −10, a powyżej 300
−50·⌊szum/300⌋ — i wyniki `0x005B3C40` po źródłach z `[[0x006C1070]+0x200]` (początek `+8`, koniec `+0xC`), liczonych
tylko przy `[źródło+0x4C] != 0`; głośność `[+0x16]` minus odległość, przy `[+0x10]` stała) → `[npc+0x4FA]`. Wektor
źródeł wypełnia rysowanie (`0x004D16B0` → `0x005A8880` → `0x005B4E60`, tylko przy włączonym dźwięku) i wczytanie
(`0x004AE470` po indeksie), wyłącza je aktualizacja dźwięku. Hak na czas wywołania ustawia koniec wektora na jego
początek: **żadne źródło się nie liczy, szum tylko wygasa kodem gry** — w każdym kontekście (rysowanie też pyta:
`0x004D4C81`, okrąg słyszenia); wynik w danym takcie nie zależy od tego, kto pyta pierwszy, bo wygaszanie idzie po
jednym takcie. Dlaczego stała, a nie „źródła z danych poziomu”: wektor źródeł nie jest danymi poziomu — trafiają do
niego dźwięki narysowanych obiektów (kamera, opcja dźwięku); własne źródła poziomu (elementy z `+0x244` źródło,
`+0x248` wł., `0x004AE470`) wymagałyby dalszego rozpoznania [N]. Skutek: przy głośnych miejscach (woda, tłum) strażnik
słyszy lepiej niż w grze jednoosobowej z dźwiękiem. `co noise game` = oryginał (A1.4, WP-12).

**Kwestie mówione — wariant „jak bez dźwięku”** [K + Z]. `0x005A8B70` (`thiscall(snd, a1..a5, właściciel)`,
`ret 0x18`; wołają AI `0x00419374` i bohaterowie `0x0049C137`) kolejkuje kwestię typu 5 z właścicielem. Aktualizacja
dźwięku (`0x005A9420`) w każdym przebiegu pętli liczy `timeGetTime` (`0x005A972D`) minus początek i przy długości z
banku (`0x005A93E0` → `[opis+0x18]`) woła `właściciel->vtbl[0x9C](id)` (`0x005A97A5`) — u żołnierza `0x0048ED90`:
stan AI `[baza+0x258]` (baza wirtualna `+0xA44`, więc element `+0xC9C`; ten sam, który sprawdza `0x0040DBE0`) z
powrotem `0x79` [K]. To zmiana SYMULACJI z
kontekstu `Live` w chwili czasu rzeczywistego [Z: §4.2]. Gra przy wyłączonym dźwięku woła ten sam uchwyt od razu, w
środku `0x005A8B70` (`0x005A8CE9`, z argumentem `a3`) [K]. Hak w procesie co-op: oryginał bez właściciela (kwestia
gra dla ucha, nikt nie oddzwoni później), potem uchwyt właściciela od razu, jak gałąź „bez dźwięku” — logika jak w
grze z wyłączonym dźwiękiem, ta sama na każdej maszynie, przy każdej długości taktu i każdej opcji dźwięku. Skutek
uboczny (dźwięk): `0x005A8D10` (AI ucina własną kwestię przy zmianie stanu) nie znajduje kwestii bez właściciela —
kwestia gra do końca. `co voice game` = oryginał.

**Hasz lekki** [Z] (etap 800, po każdym takcie przy włączonym co-op): elementy list `E+0x48D8`, `0x4918`, `0x49D8`,
`0x49B8`, `0x4998` (każdy raz), pola zwykłe `Serialize` elementu i człowieka jak w sondzie **bez** zaniku `+0x480`,
`+0x488`, `+0x48A`, `+0x48C`, bez najechania `+0xA0` / `+0xA4` (§4.1 poz. 9) i bez flag ruchu `+0x70` / `+0x71` z
oczekującymi pozycjami (zeruje je rysowanie, §4.1 poz. 13), pozycja, kierunek, animacja; suma `Mix(FNV)` po
elementach (`all`, `humans` — niezależna od kolejności adresów); `light` = FNV-1a 64 z `all`, `holdrand`, liczników
tworzenia `[0x006C081C]` / `[0x006C0C6C]`, wyniku `Tick` i liczby elementów. Tabela blokad dojdzie z WP-32. Stanu AI
żołnierzy (baza wirtualna `+0xA44..`) hasz lekki nie widzi — §6.

**Sesje testowe** (`coop_hash`): moduł jest pytany o polecenia `co` przed `coop_test`, więc widzi `co rec NAME`,
`co play NAME [TAG]`, `co stop` (nie odpowiada na nie) i od tego samego taktu 0 pisze obok plików `coop_test`:
`coop_<s>_<tag>_hash.txt` (format sondy: `tick all humans holdrand n= h= bad= light= logic= local= sound= live= res=
ctr= noise= cw= pathwait=`; `tools\coop_compare.py` i `coop_lab.ps1 -Verdict` bez `-Coop` czytają go wprost; klucze
`local`, `sound`, `live`, `cw`, `pathwait` wolno się różnić), `_rand.txt` (każde wywołanie generatora wspólnego: takt,
faza `c/t/l/p`, miejsce, wartość; `co randlog all` dopisuje lokalne wielkimi literami), `_dump.txt` (elementy co 50
taktów i na żądanie, pełne pola człowieka — także zanik — i `noise=` NPC), `_raw.txt` (tylko `co rawdump`: 4 KB
wybranych elementów co takt) i na końcu `_census.txt` (spis `rand()` od startu procesu). Koniec: `co stop` albo inny
poziom. Linie logu `Coop: hash - at the start / at the end:` niosą stan `co det`.

## 3. Haki i etapy (wszystko przez `Coop::HookGame`, prologi z `tools\fninfo.py` 2026-11-30, właściciel coop_det)

| Adres | Funkcja, ABI | Prolog (sprawdzane bajty) | Co |
|---|---|---|---|
| `0x00642A7D` | `rand`, `cdecl()` → `int` | `E8 B1 2E 00 00 8B 48 14 69 C9 FD 43 03 00` | zapora RNG |
| `0x00642A70` | `srand`, `cdecl(unsigned)` | `E8 BE 2E 00 00 8B 4C 24 04 89 48 14 C3` | zawsze stan wspólny, log |
| `0x00642A9F` | `time`, `cdecl(time_t*)` | `55 8B EC 81 EC CC 00 00 00` | tylko powrót `0x00414ABD` (= wywołanie `0x00414AB8`) |
| `0x005532A0` | krok menedżera dróg, `thiscall(mgr, a, b, prostokąt)`, `ret 0xC` → `al` | `83 EC 18 A1 40 0D 6C 00 53 25 FF 00 00 00` | czekanie przed i po, prostokąt nieważny |
| `0x005546E0` | start wątku drogi, `thiscall(this)`, `ret` → `al` | `56 8B F1 8B 46 18 85 C0 75 09 C6 05 40 0D 6C 00` | czekanie po |
| `0x0048A830` | szum otoczenia NPC, `thiscall(npc)`, `ret` → `ax` | `83 EC 10 56 8B F1 8D 4C 24 08 E8 51 96 18 00` | źródła ukryte na czas wywołania |
| `0x005A8B70` | kwestia z właścicielem, `thiscall(snd, a1..a5, właściciel)`, `ret 0x18` | `64 A1 00 00 00 00 6A FF 68 D8 E1 66 00 50 64 89` | **poza tabelą §3.8** (nowe źródło): kwestia bez właściciela, uchwyt `[vtbl+0x9C](a3)` od razu |

Etapy potoku: 400 `det` (przed `coop_cmd`: słowo x87, wątek drogi), 400 `hash` (takt próby), 410 `hash` (start sesji
testowej, po `coop_cmd` — priorytet spoza `coop_tick.h`, jak 990 `coop_cmd`), 500 `det` (słowo, flagi zoomu, wątek
drogi), 700 `det` (flagi zoomu z powrotem), 800 `hash` (hasz, linie, zrzuty), 995 `det` (słowo żywe z powrotem, gdy
było inne). Obserwator okna: `det` (flagi zoomu, słowo). Log [Z]: siedem linii `Coop: hook … (coop_det) installed`,
`Coop: det - installed: …`, `Coop: hash - installed: …`; razem 16 haków co-op w konfiguracji luster (2 coop_tick,
7 coop_det, 7 coop_cmd).

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (`series.ps1` i `a01.ps1` sprawdzają przed każdym przebiegiem, że nie
działa żaden `Game.exe` spoza `coopmirror\`) — gra gracza nie działała ani razu; tylko lustra A / B z własnym katalogiem
roboczym; instancje kończone po PID (`coop_lab.ps1`); po pracy żaden `Game.exe` nie działa. Cisza: „no audio session”
w każdym przebiegu (`audio_check.ps1` w `-Run`, linie `audio:` w plikach `run_*`).

### 4.1 A1.1 — budowa końcowa `3BA42BA9…` [Z]

N1 na nowo przez moduł co-op z warstwą determinizmu: nagranie `n1v` w A (`n1_fight.scn`: zaznaczenie, dwa przejścia,
walka ze strażnikiem 93 od taktu ~652, sześć pociągnięć — rozpoznane gesty 5, 3, 5, 2; 3 035 taktów, 150 poleceń, D =
3), potem powtórki. Seria: `series_final_v.txt`; werdykty: `verify_n1v.txt` (wszystkie pliki `verdict_20261130_0227*`).

| Powtórka | Warunki | X / R (dziennik wykonania) | hasz lekki (każdy klucz), losowania |
|---|---|---|---|
| `p1` (B) | 40 ms | 150 = 150 / 150 = 150 — **równe** | `all humans holdrand light logic n ctr res noise h bad` równe w 3 035 taktach; 3 946 wywołań generatora wspólnego (takt, faza, miejsce, wartość) równe; `coop_compare.py -Strict` **PASS** (zrzuty 61 × równe) |
| `p2` (A) | 40 ms | **równe** | **równe**, 3 946 losowań równe |
| `p3` (B) | 40 ms | **równe** | **równe**, 3 946 losowań równe |
| `t5` (B) | `SHERWOODFIX_TICKMS=5` (199 taktów/s) | **równe** | **równe**, 3 946 losowań równe |
| `busy` (A) | 40 ms, B gra w tym czasie misję (3 422 takty) | **równe** | **równe** |
| `load` (B) | 5 ms + A gra misję (5 ms, 6 503 takty) + `cpuburn.ps1` 16 wątków | **równe** | **równe** |
| `zoom` (B) | 40 ms, kółko myszy co 200 taktów (14 zmian, natywna animacja zoomu: 112 taktów z flagami 1 → 0 na czas taktu) | **równe** | **równe** |

N1 z WP-10a (`n1b`, nagrane bez warstwy): trzy powtórki na budowie końcowej `w1v` (B), `w2v` (A), `w3v` (B) — między
sobą X 151 = 151, R 151 = 151 **równe**, hasz lekki i 4 344 losowania równe w 3 053 taktach. Wobec samego nagrania
WP-10a: X równe, R od linii 57 inne (wynik gestu w takcie 827: 3 ↔ 2) — tamto nagranie szło bez zapory, więc świat był
inny; to nie jest kryterium.

Klucze, które wolno się różnić (lokalne): `local`, `live` (generator lokalny: rysowanie, dźwięk, menu) — różne od
taktu ~60; `sound` (kod dźwięku w fazie), `cw`, `pathwait` — tu równe.

### 4.2 Pomiary warstwy [Z]

| Co | Wynik | Skąd |
|---|---|---|
| słowo x87 w działającej grze (`Renderer=1`) | `0x027F` w DllMain, na każdym wejściu fazy (`cw[1]` / `cw[2]` = liczba taktów), w próbkach `rand()` poza fazą (`cw[5]`) i w fazie (`cw[6]`); `forced=0` — ani razu inne | linie `Coop: hash - at the end` w `run_20261130_0203*_A.log`, `…_0213*_B.log`, `…_0216*_B.log` |
| wątek drogi | 3 035 kroków (raz na takt), 2 starty (poziom, wczytanie), czekanie potrzebne 10 razy — zawsze po `0x005532A0`, średnio ~100 µs, najwyżej 149 µs, 0 przekroczeń; tak samo przy 5 ms i przy obciążeniu; prostokąt gry ważny w każdym kroku (`rectValid` = kroki) | jw. |
| szum otoczenia | 136 583 wywołań w takcie, 0 z rysowania; ukrytych źródeł do 14 | jw. |
| kwestie mówione | 36 kwestii z właścicielem zakończonych od razu (w takcie), 0 w `Live` | jw. |
| generator | wspólny: 2 losowania w poleceniach, 3 944 w takcie; lokalny: 50 kodu dźwięku w fazie (`0x005A8275`), 130 w rysowaniu (`0x005AE413`), 219 poza fazą (dźwięk `0x005AE84C`, `0x005A7271`, `0x005A95BA` … i 76 przy budowie poziomu); inne wątki 0; `srand` 3 (start, zapis `Restart` bez zmiany stanu, wczytanie z pliku) | `coop_n1v_rec_census.txt` (A), log |
| wczytanie | 0 losowań spoza kodu dźwięku między `srand` wczytania a pierwszym taktem (`liveAfterLoad=0`) | log: `the first tick after a load: 0 rand()` |
| tempo | 24,8–25,1 taktu/s przy 40 ms, 171–201 przy 5 ms | `run_*` |

**Pierwsza seria (budowa `22F6…`, przed hakiem kwestii)** — `series_final.txt`, nagranie `n1f`: p1, p2, p3, `busy`,
`zoom` równe nagraniu w całości; `t5` i `load` (5 ms) równe między sobą, ale rozjechane z nagraniem od taktu 739 —
§5 pkt 1. Seria próbna `n1w` (budowa `5F09…`): rec = p1 = p2 = p3 (`verdict_20261130_0114*`, `_0117*`).

### 4.3 A0.1 [Z] (`a01_final.txt`)

| Punkt | Wynik | Dowód |
|---|---|---|
| OFF | 886 784 B, `13A92640…`; `.text` / `.data` = budowa OFF WP-10a (`pecmp.py`); w mapie 0 symboli `@Coop@@`, w pliku 0 napisów `Coop:` | `tools\out\coop\build_off\Release\winmm.map` |
| OFF: `-Smoke` F1 500 | **PASS** (A 527, B 554 takty, 25,0/s); w logach 0 linii `Coop:` | `smoke_20261130_022722.txt`, `_A.log`, `_B.log` |
| OFF: powtórka `m1` ↔ `A/busy` `-Strict` | **PASS** — 1 629 taktów, 2 118 losowań i 2 224 rozkazy identyczne, zrzuty w każdym takcie równe | `verdict_20261130_022953_m1_Abusy-Ba01off10b.txt` |
| ON `Enabled=0` (`3BA42BA9…`) | w logu jedna linia `Coop: this build has the co-op code … co-op OFF … no co-op hook`, 0 linii `Coop: hook`, 0 linii `det` / `hash` | `smoke_20261130_022954_A.log`, `_B.log` |
| ON: `-Smoke` | **PASS** (A 527, B 552) | `smoke_20261130_022954.txt` |
| ON: powtórka `m1` `-Strict` | **PASS** — 1 628 taktów, 2 116 losowań, 2 220 rozkazów, zrzuty równe | `verdict_20261130_023225_m1_Abusy-Ba01on10b.txt` |

Po próbach zmienił się już tylko komentarz w `coop_hash.cpp`: przebudowa daje `11D2D037…` z `.text` i `.data`
identycznymi z badaną `3BA42BA9…` (`pecmp.py`; różni się znacznik czasu). Lustra A i B mają `3BA42BA9…` z `coop_A.ini` /
`coop_B.ini` (co-op wyłączony — włączany `-Coop 1`).

### 4.4 Pliki gracza i `hd\`

`user_files_before.txt` ↔ `user_files_after.txt`: 23 pliki **bez zmian**, także wobec wzorca WP-10a
(`user_files_after_vs_wp10a.txt`); `save_backup.ps1 -Check`: „saves unchanged”. `hd\`: `hd_before.txt` = `hd_after.txt`.
Katalog główny (`root_before.txt` ↔ `root_after.txt`): te same 67 pozycji, zmieniły się tylko daty folderów `src` i
`tools`. `tools\deploy.ps1`, `src\build` i `htest.ps1` nieużywane (MinHook z `src\build\_deps` tylko czytany przez CMake);
do katalogu gry nic nie trafiło.

## 5. Co nie wyszło, ograniczenia, odstępstwa

1. **Pierwsza seria (budowa `22F6…`, bez haka kwestii) — takt 5 ms nie przeszedł** [Z]: nagranie `n1f` = p1 = p2 = p3
   = `busy` = `zoom` w całości, ale `t5` i `load` (oba 5 ms) rozeszły się z nagraniem w takcie 739 (`rand` o tej samej
   wartości z innego miejsca: `0x0040DC25` ↔ `0x0041A47F`) i stanęły w takcie 2321 (porażka misji — inna walka);
   między sobą `t5` = `load` (tempo, nie przypadek). Szukanie: hasz lekki był równy do 738, więc rozjazd siedział poza
   nim; okresowe losowanie `0x0040DC25` (co 256 taktów: 227, 483, 739 …) brakowało w 5 ms w taktach 739 i 995;
   `0x0040DBE0` (z kroku NPC `0x0048AB95`, `this = element+0x6E8`) losuje tylko przy stanie AI `0x79`; zrzut surowy
   strażnika 106 co takt (`co rawdump`, `SHERWOODFIX_COOP_RAWDUMP=106,107`, `rawcmp.py`:
   `coop_n1f_r40_raw.txt` ↔ `coop_n1f_r5_raw.txt` w `coopmirror\B\tools\out\harness\`) pokazał stan `+0xC9C`: 40 ms
   `0x79 → 3 (475) → 0x79 (497)`, 5 ms `0x79 → 3 (475) → 0x79 (602)` — 22 takty ↔ 127 taktów, czyli mniej więcej ten
   sam czas rzeczywisty; dalej `0x005A97A5` → `0x0048ED90` (§2). Po haku: `v40` = `v5` przez 1629 taktów z walką
   (`hashcmp.py`, 2248 losowań), potem pełna seria `n1v` (§4.1). Wyniki pierwszej serii zostają w
   `series_final.txt` i `coopmirror\*\tools\out\harness\coop_n1f_*`.
2. **Klucz `noise` w pierwszej wersji haszu zależał od adresów** (XOR po elementach w kolejności adresów) — w pliku
   różnił się między każdymi dwoma przebiegami, choć pola szumu w zrzutach były równe; poprawione na sumę jak `all`
   (budowa `22F6…` i dalsze).
3. **`co det` z wątku harnessu pokazywał `state=00000000`** — `TlsGetValue` czytał TLS złego wątku; wskaźnik `holdrand`
   wątku gry zapamiętany przy pierwszym odczycie na nim (budowa `5F09…` i dalsze).
4. **`coop_test.cpp:275` dalej sam wpisuje `holdrand = 0x5EED1234`** w `StartSession` (etap 400) — plik WP-10a, poza
   moją listą; `coop_hash` w etapie 410 ustawia po nim `Det::SessionSeed()` (domyślnie ta sama wartość), więc wygrywa
   ziarno sesji. Proponuję w WP-INT zamienić tę linię na nic (albo na `Det::SetSessionSeed`).
5. **Drugie nagranie `n1w` się nie domknęło** (scenariusz: `untilnofight 90` bez końca walki) — kreski scenariusza są
   rysowane myszą harnessu w czasie rzeczywistym, więc każde nagranie ma trochę inną walkę; nagranie było poprawne,
   skrypt zgłosił błąd kroku. Kolejne nagrania (`n1w`, `n1f`, `n1v`) domknęły się.
6. **`time` zahaczone na wejściu funkcji z filtrem adresu powrotu**, nie w miejscu wywołania (§2) — odstępstwo od
   tabeli §3.8.
7. **Nowy hak spoza tabeli §3.8**: `0x005A8B70` (kwestie mówione) — konieczny dla A1.1 przy takcie 5 ms; plan §4.1
   poz. 20 zakładał, że logika na dźwięk nie czeka (WP-30b §5.2 sprawdzało wyniki funkcji dźwięku, nie wywołania
   zwrotne z aktualizacji). Wpis do §2.9 / §4.1 i decyzja użytkownika — §6.
8. **Wczytywanie i `PostInitialize` nie są jeszcze fazami** (WP-13): biegną w `Live`, więc ich losowania idą
   generatorem lokalnym. Zmierzone w F1 [Z]: 0 losowań spoza kodu dźwięku między `srand` wczytania (`0x00414B4C`, ziarno
   z pliku) a pierwszym taktem; 76 losowań przy budowie poziomu (`0x004A7AED`, `0x004B9FE7`, `0x0041A47F`, `0x00419C92`,
   `0x0040E03B`, `0x0041A443`, `0x0041A46A`) przypada **przed** tym `srand` — ich wynik nadpisuje wczytanie (w grze to
   i tak stan z zegara). Wczytanie `Restart` (N2) i `PostInitialize` [N] → WP-13 (`Det::PhaseEnter / PhaseLeave` są
   gotowe).
9. Koszt haszu lekkiego co takt [N] (148 elementów; nie mierzony osobno — przebiegi trzymały 24,8–25,1 taktu/s i
   ~170–200 taktów/s przy 5 ms).
10. `Restart` / `Campaign.bck` zapisywane przez grę przy starcie `Run` przechodzą przez hak `time` (ziarno = stan
   wspólny, `srand` bez zmiany stanu) — zapis nie przestawia już generatora (A1.5).

## 6. Dla WP-11a (i dalszych)

- **Pliki**: przebieg `-Run -Coop 1` daje od taktu 0 `coop_<s>_<tag>_hash.txt`, `_rand.txt`, `_dump.txt`,
  `_census.txt` (+ `_raw.txt` przy `co rawdump`). Porównanie: `coop_lab.ps1 -Verdict -Session s -Names A,B -Tags x,y
  -Strict` (format sondy, `coop_compare.py`: `all humans holdrand logic n ctr`, zrzuty, losowania) i
  `tools\out\coop\wp10b\hashcmp.py DIR_A TAG_A DIR_B TAG_B SESJA` (każdy klucz, w tym `light`, `res`, `noise`).
  Zrzuty co takt od taktu 0: w środowisku powłoki `SHERWOODFIX_COOP_DUMPEVERY=1` przed `coop_lab.ps1` (zmienna
  przechodzi do instancji; `-DumpEvery` dotyczy tylko sondy); surowe `SHERWOODFIX_COOP_RAWDUMP=ID,ID` +
  `rawcmp.py`. Proponuję w `coop_lab.ps1` (`-Run -Coop 1`): `co dumpevery $DumpEvery` przy uzbrajaniu.
- **Hasz lekki nie widzi stanu AI** żołnierzy (baza wirtualna od `+0xA44`, stan `+0xC9C`, odliczanie w `0x0040DBE0`)
  ani obiektów z listy AI `[0x006C06D4]` — rozjazd AI wychodzi w nim dopiero przez ruch albo `rand` (tu po 242
  taktach). Pliku `rand` (miejsce i wartość każdego losowania) używać jako drugiego, czulszego wskaźnika; hasz pełny
  (WP-12) obejmie AI przez `Serialize`.
- **Przecieki dźwięk → logika**: (1) szum otoczenia — hak; (2) koniec kwestii z właścicielem — hak; (3) opcja
  dźwięku sama w sobie: `0x005A8880` (rejestracja źródeł), `0x005A8070`, `0x005A8220` sprawdzają `[snd+0x20B]` — wynik
  nie wraca do logiki (§4.2, `soundret.py`); wywołań zwrotnych z modułu dźwięku poza `vtbl[0x9C]` nie znalazłem
  (`0x005A9420` wychodzi poza moduł tylko do pomocników list i okna rozmowy `0x0052C5A0`) [K]. A1.2 (f) „dźwięk
  wyłączony” powinien teraz przejść; do sprawdzenia [N].
- **`co noise game`, `co voice game`** przywracają oryginał w tej samej budowie — do pomiaru „przed i po haku” (s5
  cam z sondy, A1.4).
- **Kamera**: w N1 `cam=rec` powtarza kamerę nagrania; prostokąt dróg jest już niezależny od kamery, ale
  `0x004D90B0` / `0x005758D0` i krok kamery z rysowania (§4.1 poz. 6) są nietknięte (WP-11c). Powtórka z `zoom`
  (kółko co 200 taktów) była równa nagraniu (§4.1).
- **Wątek drogi**: w N1 czekanie było potrzebne w ~10 taktach na 3 000 (zawsze po `0x005532A0`, ≤ 0,15 ms); prostokąt
  gry był ważny w każdym kroku (`rectValid` = liczba kroków) — kolejność dróg bez haka zależała od kamery zawsze.
- **x87**: z `Renderer=1` (D3D11 moda) słowo było `0x027F` w każdym pomiarze — DllMain, każde wejście fazy, próbki
  `rand()` w fazie i poza nią; `forced=0`. `Renderer=0` (wrapper GOG, D3D9) [N].
- **API**: `Det::SetSessionSeed` (WP-22), `Det::PhaseEnter / PhaseLeave(Ctx)` (WP-13: na wejściu i wyjściu wczytania
  i `PostInitialize`), `Hash::Light() / LightTick() / Valid()` (WP-21a `Complete`), `Hash::DumpNext(why)` (WP-42),
  `Det::Counters()`, `Det::SetRandSink()`.
- **Decyzja do potwierdzenia przez użytkownika** (jak §12 domyślne 14): w co-op kwestia mówiona z właścicielem kończy
  się dla logiki od razu (jak w grze z wyłączonym dźwiękiem) — strażnik po „Hm?” wraca do swoich zajęć od razu, nie
  po wybrzmieniu kwestii; słychać ją jak zwykle. Alternatywa: koniec kwestii po stałej liczbie taktów z długości w
  banku dźwięku (`0x005A93E0`), liczony w symulacji — więcej pracy, zachowanie bliższe grze z dźwiękiem.
