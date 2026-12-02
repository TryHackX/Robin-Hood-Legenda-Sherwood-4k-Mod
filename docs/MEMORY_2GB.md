# Tryb HD w 2 GB przestrzeni adresowej (Game.exe bez LARGE_ADDRESS_AWARE) — 2026-12-02

## 1. Zgłoszenie

Kolega użytkownika (mod 1.3.8, bez co-op, czysty `Game.exe` z GOG) dostał po ~35 min komunikat gry „brak pamięci” i gra
się zamknęła. Jego log (`SherwoodFix.log` przysłany przez użytkownika):

- `MemoryOpt: LARGE_ADDRESS_AWARE=DISABLED | Virtual Address Space=2047 MB` — plik GOG bez flagi 4 GB
  (bajt Characteristics pod 0x116 = `0x0F`; u użytkownika `0x2F`, dlatego u nas tego nie było widać);
- pełny HD: magazyn postaci `hd\sprites\_common\sprites.dat` (2 części, 4 097 MB), klatki pośrednie, mapy 4K
  (`4x level picture 12544x9272` …);
- piąta zmiana poziomu: `hd\maps\dat2\8eef9fd5a7a5784a.hdmap ... could not be mapped (error 8)` (58 MB w jednym kawałku),
  1 min 49 s później `DDM: out of memory creating a 3916x22 surface` ×3 (VirtualAlloc 2,2 MB z marginesami) i
  `ExitProcess(3)`.

## 2. Pomiar (przed)

Lustro `coopmirror\M` (kopia gry, `Game.exe` = czysty plik GOG z `release\coop\test\Game.exe`, bajt 0x116 `0x0F`),
budowa OFF z samym pomiarem, HD tylko do odczytu przez `SHERWOODFIX_HDROOT`, 2560×1440, `tools\testcfg\user_copy.ini`
(`HDMaps4k` domyślnie 1 — jak w INI wydania). Pomiar w DLL: przejście `VirtualQuery` co 1 s (`MemoryOpt::Measure`),
z zewnątrz `tools\va_map.ps1` (`VirtualQueryEx`, nazwy plików widoków). Sesja: `coop_lab.ps1 -MemSoak` (fixture F2:
Nottingham nocą, obóz Sherwood, Nottingham, szybkie zapisy; w każdej rundzie kamera, zoom gry 2,0↔1,0, lupa 1–4×,
potem zmiana poziomu przez „Wczytaj”).

Co zajmuje 2 047 MB (początek misji → szczyt po trzech poziomach):

| Kto | MB | Uwagi |
|---|---|---|
| `robinhood.bks` (gra, widok całego pliku) | 565 | stałe, od startu |
| programy (DLL) | 222 | w tym sterownik NVIDIA `nvgpucomp32.dll` 85 i `nvwgf2um.dll` 58 |
| inne widoki (sterownik `*.nvph` 16, systemowe) | ~60 | stałe |
| **widoki obrazów HD poziomów (`ddm_hd.cpp`)** | 62 → **140** | do 3 naraz (`kMaxMapped`), każdy w jednym kawałku (Nottingham 4608×7040: 62 MB) |
| **pamięć prywatna** (gra + mod) | 647 → **907** | m.in. sterty (segmenty 15,8 MB: 7 → 11), pamięć podręczna klatek HD do 128 MB, bufory prezentera/menu ~120 MB, powierzchnie gry z marginesami, woda |
| mapy 4K (`ddm_present.cpp`) | ~0 + 8 | tekstura w pamięci karty, nie w przestrzeni adresowej (pomiar: brak przyrostu po „4x level picture … on the card”); paski czytnika 2×4 MB |

Przebieg (minuty od wejścia do misji): start misji 1 561 MB zajęte, największy wolny blok 136 MB; po drugim poziomie
1 767 MB; po trzecim **1 929 MB, największy wolny blok 26 MB** — czwarty duży poziom (62 MB w jednym kawałku) już by się
nie zmapował, jak u kolegi. Mechanizm: trzy trzymane widoki HD + rosnące sterty dzielą przestrzeń na kawałki; gdy widok
nie wchodzi, pamięci brakuje już na wszystko (gra ginie na 2,2 MB).

Pełny przebieg „przed” (`tools\out\coop\mem2gb\memsoak_20261202_001119_M.txt` + `.log`, 30 min, 37 rund, 37 zmian
poziomu): **szczyt 1 945 MB z 2 047, najmniejszy największy wolny blok 15 MB**. Proces przeżył tylko dlatego, że F2 ma
trzy różne poziomy, a trzy widoki HD mieszczą się w `kMaxMapped` — czwarty duży poziom (jak u kolegi) nie miałby gdzie
się zmapować.

## 3. Zmiany

- **Największa pozycja: plik postaci gry.** Gra otwiera `Data\RobinHood.bks` obiektem „plik zmapowany” (`0x005F5D60`,
  jedyny wołający: ładowarka banku `0x00504195`), który mapuje CAŁY plik — 565 MB z 2 047 w jednym kawałku. Gdy widok się
  nie uda, ładowarka sama przechodzi na czytanie pliku (`0x005041BB`: `[bank+0xE8] = 1`, obiekt pliku `0x005F5090`).
  Wyszło to przypadkiem w laboratorium: w przebiegu L największy wolny blok przed otwarciem banku miał tylko 560 MB
  (położenie DLL-i z ASLR — nasz `winmm.dll` ma `DYNAMICBASE`, każda budowa ląduje gdzie indziej), widok się nie
  zmieścił, a gra grała 30 min i 37 zmian poziomu tym drugim sposobem: 25 taktów/s, te same dźwięki (10 317 / 0
  nieudanych), postacie HD, bez błędów. Teraz bez flagi 4 GB mod odmawia tego jednego widoku (`MemoryOpt`: hak importu
  `MapViewOfFile` 0x0067720C, tylko dla wywołania 0x005F5EB4, po sprawdzeniu bajtów `FF 15 0C 72 67 00`) — gra od razu czyta
  plik, ~565 MB zostaje wolne. Ustawienie `[Performance] SpriteBankFromFile=1` (0 nigdy, 2 zawsze), opisane w INI
  wydania. Z flagą 4 GB nic się nie zmienia.
- `src\memory_opt.*` — pomiar przestrzeni (`Measure`, `Report`), szczyt, wątek obserwujący; linie w logu:
  `Memory (…)`: zajęte / prywatne (z tego zatwierdzone) / widoki plików / programy, wolne, największy wolny blok, szczyt
  i najmniejszy największy blok — co 5 min, przy każdej zmianie poziomu, przy nowym szczycie (+128 MB; z listą 14
  największych alokacji, w trybie testowym też sterty) i gdy największy wolny blok spada poniżej 160 MB. Rejestr
  „ulg” (`AddRelief` / `Relieve`): przy braku pamięci mod zwalnia swoje rzeczy, zanim gra dostanie odmowę.
  `NoteLowered` + linia startowa.
- `src\ddm\ddm_hd.cpp` — obrazy HD poziomów: bez flagi 4 GB zmapowany tylko obraz bieżącego poziomu, stare wychodzą
  PRZED mapowaniem nowego; **jedno miejsce zarezerwowane** na obraz bieżącego poziomu (wielkości największego pliku
  `.hdmap`, 62 MB) — nic innego go nie zajmie, więc obraz HD zawsze się zmapuje; gdy jednak nie: ulga (pamięć
  podręczna klatek, inne obrazy) i druga próba, potem oryginalne piksele (`TLO POZIOMU BEZ HD`). Z flagą 4 GB jak dotąd
  (3 obrazy, bez rezerwacji).
- `src\ddm\ddm_hd_sprites.cpp` — pamięć podręczna klatek HD (postacie + klatki pośrednie) bez flagi 64 MB zamiast 128,
  w **osobnej stercie**: ulga niszczy całą stertę (zwolnione bloki zwykłej sterty nie wracają do przestrzeni adresowej).
- `src\ddm\ddm.cpp` — powierzchnia gry, której nie da się utworzyć: ulga 1 (pamięci podręczne), próba, ulga 2 (także
  obraz HD bieżącego poziomu i zarezerwowane miejsce), próba — dopiero potem `DDERR_OUTOFMEMORY` dla gry.
- `src\ddm\ddm_present.cpp` — warstwa poziomu (obraz HD jako tekstura przy oddaleniu) wgrywana pasami po 4 MB zamiast
  całego obrazu naraz (sterownik nie potrzebuje kopii 62 MB w jednym kawałku); paski czytnika 4K zwalniane po wgraniu.
- Napis startowy: tylko bez flagi 4 GB i tylko gdy coś obniżono — tą samą linią co podpowiedź HD:
  `GRAFIKA HD: 2 GB PAMIECI - <co>` (10 s) i w logu `HD: start notice …`. Mapy 4K zostają włączone (pamięć karty, nie
  przestrzeń adresowa), więc przy normalnej grze napisu nie ma.
- Narzędzia: `tools\coop_lab.ps1 -MemSoak` (długa sesja z werdyktem i raportem w `tools\out\coop\mem2gb\`),
  `tools\va_map.ps1` (mapa przestrzeni z zewnątrz, tylko odczyt).

## 4. Wyniki (po)

Liczby z linii `Memory (…)` samego DLL-a (`va_map.ps1` w procesie bez flagi liczył do 2026-12-02 także zarezerwowane przez
WOW64 2 GB powyżej `0x7FFF0000` — poprawione).

| Przebieg (F2, 2560×1440, pełny HD, `HDMaps4k=1`) | Rundy / zmiany poziomu | Szczyt zajętej przestrzeni | Najmniejszy największy wolny blok | Wynik |
|---|---|---|---|---|
| przed, bez flagi (`memsoak_20261202_001119_M`) | 37 / 37 w 30 min | **1 945 z 2 047 MB** | **15 MB** | na krawędzi (czwarty duży poziom by padł) |
| po, bez flagi, budowa pośrednia; plik postaci akurat niezmapowany (`memsoak_20261202_002514_L`) | 37 / 37 w 30 min | 1 252 MB | 252 MB | bez błędów (FAIL w raporcie = zwykłe `ExitProcess(0)` przy wyjściu; wzorzec poprawiony) |
| **po, bez flagi, budowa końcowa** (`memsoak_20261202_010148_L`) | 15 / 15 w 12 min | **1 267 MB** | **547 MB** | **PASS**; 7/7 obrazów HD w zarezerwowanym miejscu, 0 ulg, 0 obniżeń, brak napisu |
| z flagą 4 GB (`memsoak_20261202_004535_M`) | 13 / 13 w 10 min | 1 976 z 4 095 MB | 2 045 MB | **PASS**; nic nie obniżone (3 widoki, 128 MB klatek, plik postaci zmapowany — jak dotąd) |

Wszystkie przebiegi: bez dźwięku (`audio_check`: „no audio session”), ukryte okna, instancje kończone po PID.

**A0.1 „bez zmian”** na budowie OFF (`tools\out\coop\mem2gb\a01_final2.txt`, budowa `F3A5A444…`; końcowa `08B113FA…`
różni się tylko usuniętą nieużywaną funkcją): `-Smoke` F1 PASS (A 528, B 553 taktów, 25,0/s), powtórka `m1` ↔ `A/busy`
`-Strict` **PASS** (1 603 takty; `lab\verdict_20261202_011659_m1_Abusy-Ba01offmem.txt`), w logach 0 linii `Coop:`,
0 `[ERROR]`; w pliku OFF 0 napisów `Coop:`. Wcześniej to samo na budowie `AD8C1C4B…` (`a01_final.txt`): PASS.
Lustra A i B na końcu: ON `F73A065F…` (`coop_A.ini` / `coop_B.ini`); M (`Game.exe` z flagą) i L (bez flagi): OFF
`08B113FA…` z `user_copy.ini`.

Pliki gracza (`winmm.dll` 1.3.8 `7C8AB69E…`, INI, log, `DATA\Savegame`, `Campaign.bck`, …): `userfiles_before.txt` =
`userfiles_after.txt` (23 pliki bez zmian); `hd\`: 3 786 plików, nazwy / rozmiary / czasy bez zmian (tylko odczyt przez
`SHERWOODFIX_HDROOT`).

## 5. Co zostaje w logu gracza

- start: `MemoryOpt: LARGE_ADDRESS_AWARE=…` i bez flagi linia `Memory: 2 GB of address space …` (co mod robi inaczej);
- `Memory (every 5 minutes|level change|a new high|the largest free block is small): used … of … MB (…), free … MB,
  largest free block … MB; peak used … MB, smallest largest free block … MB.`;
- przy zmianie poziomu: `Memory: level change - HD picture mapped (in the kept place); N HD picture view(s) mapped, … MB.`;
- przy nowym szczycie / małym bloku: 14 największych alokacji (`Memory:   … MB at … private|mapped|program <plik>`);
- każda ulga: `Memory: <powód> - the mod freed … MB of its caches (urgency …)` + stan po niej; obraz HD bez miejsca:
  `HD: … could not be mapped (error …: no free block of … MB …)`, `HD: the level's HD picture … mapped after the mod
  freed its caches` / `no room … original pixels`; obniżenie: `Memory: … lowered: …` i `HD: start notice "GRAFIKA HD: 2 GB
  PAMIECI - …"`; klatka HD bez miejsca: `HD sprites: no room in the address space for an HD frame (N times)`.

## 6. Tekst do README (dla graczy)

> **Flaga 4 GB (zalecane przy pełnym trybie HD).** Gra z GOG jest programem 32-bitowym i bez tzw. flagi
> LARGE_ADDRESS_AWARE ma do dyspozycji tylko 2 GB pamięci. Mod sam się do tego dostosowuje (plik postaci gry czyta z
> dysku zamiast trzymać go całego w pamięci, zostawia mniej obrazów HD, a w razie braku zwalnia swoje bufory, zanim gra
> zgłosi „brak pamięci”; ustawienie `SpriteBankFromFile` w `SherwoodFix.ini`), ale z flagą 4 GB gra ma dwa razy więcej
> miejsca. Mod sprawdza flagę przy starcie — w `SherwoodFix.log` jest linia
> `MemoryOpt: LARGE_ADDRESS_AWARE=ENABLED` albo `DISABLED`.
>
> Jak ją włączyć (raz, przy wyłączonej grze; najpierw zrób kopię `Game.exe`):
> 1. pobierz „4GB Patch” (NTCore, ntcore.com/4gb-patch), uruchom i wskaż `Game.exe` w folderze gry — program sam
>    zrobi kopię `Game.exe.Backup`; albo
> 2. jeśli masz Visual Studio: w „Developer Command Prompt” `editbin /LARGEADDRESSAWARE "<folder gry>\Game.exe"`; albo
> 3. w CFF Explorer: File Header → Characteristics → zaznacz „App can handle >2gb address space” → zapisz.
>
> Flaga zmienia jeden bit nagłówka (Characteristics: 0x0F → 0x2F); mod i gra przez sieć (co-op) przyjmują oba warianty.
> GOG Galaxy przy „Weryfikuj / Napraw” przywróci oryginalny plik — wtedy flagę trzeba nałożyć ponownie. Działa na
> 64-bitowym Windows (każdy Windows 11).

## 7. Co zostaje

- Ścieżki awaryjne (ulga przy nieudanej powierzchni gry, obraz HD bez miejsca, napis `GRAFIKA HD: 2 GB PAMIECI - …`) są
  w kodzie i w logu, ale w laboratorium nie zaszły (przy 547 MB największego wolnego bloku nie było po co) — nie
  wywoływałem ich sztucznie. Potwierdzi je / wykluczy log z prawdziwej gry kolegi (linie `Memory …`).
- F2 ma trzy różne poziomy; przebiegu z pięcioma dużymi poziomami (np. fixture `YT` — zapisy youtubera, przygotowany:
  `coop_lab.ps1 -MemSoak -Names L -Fixture YT -Entries 0,2,4,6,8,10 -HdRoot`) nie robiłem — zarezerwowane miejsce sprawia,
  że liczba różnych poziomów nie powinna mieć znaczenia.
- Tryb czytania pliku postaci z dysku: na HDD może wydłużyć wczytywanie poziomu (u nas SSD i pamięć podręczna systemu —
  bez różnicy). Gdyby gracz zgłosił przycięcia: `SpriteBankFromFile=0` albo flaga 4 GB.
- Nie ruszane: bufory prezentera i menu HD (~120 MB stałe), marginesy 128 wierszy wokół powierzchni gry (~1,3 MB na
  szerokiej powierzchni), rezerwacje sterownika NVIDIA (4 × 32 MB) i jego DLL-e (~145 MB).
- Bez łatki `Game.exe` i bez programu do flagi — tekst dla graczy w §6 do README przy wydaniu.
- Wydanie: główna sesja (budowa z `src`, `make_release.ps1`); nic nie commitowane.
