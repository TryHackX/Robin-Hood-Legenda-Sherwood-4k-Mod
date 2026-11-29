# Co-op (lockstep) — plan wykonania, wersja 2

Stan: 2026-11-29, wersja 2 — po niezależnym audycie (`docs\COOP_PLAN_AUDIT.md`) i odpowiedziach użytkownika z tego
samego dnia. Poza tym plikiem nic nie zostało zmienione (mod 1.3.8, nic nie budowane ani uruchamiane). Podstawa:
`docs\COOP_PROBE.md`, `docs\RE_NOTES.md` sekcja „Co-op…”, źródła `src\`, listing `tools\out\Game.exe.asm`. Wycinki
listingu: `tools\out\coop_plan\` (nieśledzone).

Legenda: **[Z]** zmierzone (sonda albo pomiar audytu), **[K]** z kodu — listing `Game.exe` albo źródła moda, sprawdzone
statycznie (twierdzenia audytu, na których opiera się ta wersja, sprawdziłem w listingu ponownie), **[N]** niesprawdzone
— przy każdym jest pakiet, który to mierzy. Prolog przed założeniem haka zawsze czyta się z pliku (`tools\fninfo.py`).

Gdzie co jest: architektura, transport, bezpieczeństwo §3 · determinizm §4 · przebieg sesji, blokady, obóz §5 · testy
§6 · kamienie i bramki §7 · pakiety, pliki, haki, fale §8 · zasady §9 · ryzyka §10 · szacunek §11 · decyzje §12 ·
odpowiedź na audyt §13 · adresy, protokół, ustawienia — dodatki A–C.

**Co się zmieniło względem wersji 1:** (1) zaznaczenie jest blokadą wyłączną zamiast stałego przydziału bohaterów;
(2) obóz jest wspólny i wchodzi do pierwszej pełnej wersji; (3) połączenie wprost na publiczny adres gospodarza,
więc zabezpieczenia nasłuchu są obowiązkowe; (4) do 4 graczy (gwiazda przez gospodarza), testy we dwóch;
(5) kamera i zoom jednak wchodzą do symulacji — doszedł „widok taktu” i pakiet kamery sesji; (6) polecenie jest
przechwytywane na wejściu tłumacza, a każdy gracz ma własny obiekt tłumacza; (7) izolacja laboratorium poprawiona
(katalog roboczy, trzy nazwane zdarzenia, folder języka, bez dowiązań do `hd\`); (8) kod co-op za opcją budowy;
(9) minutowy program tabeli x87 jako pierwsza, tania kontrola procesorów; (10) pakiety podzielone, tabela własności
haków, format wykonania z modelem i wysiłkiem.

---

## 0. Streszczenie

| # | Decyzja | Dlaczego |
|---|---|---|
| D1 | **Lockstep**: każdy komputer liczy całą symulację, po sieci idą zdarzenia graczy. Gospodarz jest autorytetem sesji: ziarno, start i koniec misji, zapisy, tempo; przy rozjeździe wygrywa jego stan. | Symulacja jest powtarzalna [Z]; replikacja stanu byłaby kilka razy większa. |
| D2 | **Co-op to tryb procesu i opcja budowy.** `[Coop] Enabled=1` przed startem gry; kod co-op wchodzi do DLL tylko z opcją CMake `SHERWOODFIX_COOP=ON` (domyślnie OFF — publiczne wydania moda bez kodu sieciowego co najmniej do G2). | Katalog zapisów gra ustala raz w `WinMain` [K]; „gra jednoosobowa bez zmian” ma wynikać z budowy, nie tylko z flagi. |
| D3 | **Transport: Winsock TCP + `TCP_NODELAY`, wprost na publiczny adres gospodarza** (port domyślnie 28100; przekierowanie na routerze, jeśli komputer stoi za routerem; reguła Zapory Windows). Do 4 graczy w gwieździe: klienci łączą się tylko z gospodarzem, który przekazuje ramki. VPN zostaje alternatywą, ENet planem B. | Użytkownik: „Mam publiczny adres IP”; zero nowych zależności. |
| D4 | **Nasłuch dostępny z internetu = zabezpieczenia obowiązkowe**: hasło sesji sprawdzane wyzwaniem–odpowiedzią, zanim cokolwiek innego zostanie sparsowane; nasłuch tylko na czas otwierania sesji; limity prób; ścisła walidacja każdego komunikatu; proces co-op bez uprawnień administratora. | Gra GOG startuje jako administrator [K]; błąd w parserze = zdalne wykonanie kodu. |
| D5 | **Opóźnienie wejścia D = 3 takty (120 ms)**, ustawia gospodarz; jedna ramka wejścia na takt od każdego gracza, z haszem poprzedniego taktu. | 25 taktów/s; hasz co takt bez dodatkowych pakietów. |
| D6 | **Bramka taktu w haku `RHEngine::Tick`**: bez kompletu ramek takt jest pomijany, pętla rysuje dalej i próbuje przy następnym odświeżeniu; nadrabianie = przebiegi bez czekania. | Pętla robi jeden takt na przebieg i sama nie nadrabia [K]. |
| D7 | **Jedna operacja SYNC**: epoka zaczyna się zawsze od wczytania tego samego pliku zapisu gospodarza na każdej maszynie (gospodarz też), porównania haszu pełnego i startu. Start misji, wczytanie, powtórka, dołączenie, resync, powrót po rozłączeniu. | Gra ma wczytanie bez menu: stan 7 + `[pGame+0x3554]` [K]. |
| D8 | **Cztery rodzaje stanu**: SYMULACJA, WIDOK GRACZA, WIDOK TAKTU (kanoniczne wartości pól, które `Tick` czyta z „widoku”), LOKALNE. Każdy hak wie, w którym kontekście działa: żywe wejście, polecenie gracza p, takt, wczytywanie. | Audyt B1 i M2: `Tick` czyta flagi zoomu i prostokąt widoku, logika wysyła zdarzenia przez tłumacza [K]. |
| D9 | **Polecenie = zdarzenie na wejściu tłumacza** (`0x005460C0`), wykonywane w takcie przez oryginalny tłumacz. **Każdy gracz ma własny obiekt tłumacza**, takt i wczytywanie mają tłumacz „świata”, a żywy tłumacz zostaje lokalny (natychmiastowa reakcja interfejsu, ślad gestu). | Tłumacz przed rozesłaniem i po nim czyta i zmienia swój stan i wysyła zdarzenia następcze [K]; odroczenie samego słuchacza silnika rozrywa tę całość. |
| D10 | **Zaznaczenie = blokada wyłączna.** Każdy może zaznaczyć bohatera, którego nie ma w zaznaczeniu innego gracza; odznaczenie zwalnia. Blokada jest stanem wspólnym: zaznaczenia wykonują się w takcie u wszystkich, remis rozstrzyga rotująca kolejność graczy, rozłączenie zwalnia bohaterów. Bez przydziału, bez ekranu przydziału. | Odpowiedź użytkownika z 2026-11-29 (§1). |
| D11 | **Kamera własna, ale poza symulacją dopiero po poprawkach**: animacja zoomu nie zamraża świata, rozkazy kamery ze skryptów kończą się w takcie (przerywniki „przeskakują”), kolejność wyszukiwania dróg nie zależy od widoku. | Audyt B1 [K]. |
| D12 | **Wyszukiwanie drogi zsynchronizowane z taktem** (czekanie na wątek w haku `0x005532A0`). | Wynik odbierany raz na takt; o takcie decyduje szybkość procesora [K]. |
| D13 | **Obóz jest wspólny** (pierwsza pełna wersja, po działającym co-op w misji): każdy zaznacza bohaterów jak w grze, drużyna to suma zaznaczeń, misję startuje gospodarz; misję kończy gospodarz, gdy bohaterowie są w punktach wyjścia. Do tego czasu obóz u gospodarza, klienci widzą planszę. | Odpowiedź użytkownika; mechanika obozu opiera się na zaznaczeniu [K, §2.14]. |
| D14 | **Zapisy**: w fazie testów obaj gracze na osobnym katalogu (`Data\Savegame_coop`, kopia profilu); SYNC nie nadpisuje punktu „Kontynuuj”. | Każde wczytanie kopiuje plik na „Continue” profilu [K]. |
| D15 | **Laboratorium na jednym PC**: lustra folderu gry uruchamiane z własnym katalogiem roboczym; instancja testowa ma inny tytuł okna, nienazwane zdarzenia, strażnika katalogu i strażnika „gracz ma pierwszeństwo”. Jeden tor gry. | Ścieżki gry są względne wobec katalogu bieżącego; gra sama pilnuje jednego egzemplarza; trzy nazwane zdarzenia [K]. |
| D16 | **Procesory sprawdzamy wcześnie i tanio**: minutowy program bez gry liczy tabelę instrukcji x87 na obu komputerach; potem powtórka nagrania u partnera. | W logice są `fsin`/`fcos`/`fptan`/`fpatan` [K]; wynik może zależeć od producenta procesora. |

Bramki: **G1a** tabela x87 z obu komputerów (fala 0–1), **G0** determinizm na jednym PC (po M1), **G1** powtórka
nagrania u partnera, **G2** pierwsza sesja przez internet (misja), **G3** pełna pętla obóz → misja → obóz.

Fala 0 (równolegle): WP-01a laboratorium cz. 1 (tor gry), WP-30a rozpoznanie wejścia, kamery i dróg, WP-03 program
tabeli x87; gdy WP-03 skończy, w jego miejsce WP-02 transport. Fala 1: WP-01b, WP-02, WP-30b (§8.4).

Największe ryzyka: kamera i widok w takcie i przy wykonaniu cudzego polecenia; x87 między procesorami; tłumacz na
gracza; drogi z interfejsu prosto do symulacji (zwłaszcza w obozie); nasłuch z internetu (§10).

---

## 1. Cel i zakres

**Słowa użytkownika (2026-11-29):** „to miała być gra na jednej planszy: gospodarz i co-op player lub playerzy
wybierają postacie; jak ktoś zaznaczy postać, to inni jej ruszyć nie mogą, chyba że odznaczy, to wtedy tak. Z obozu
każdy może sobie wybrać postać, tak jak w grze, i skierować ją do punktu wyjścia. Potem host startuje grę. A w grze
tak samo można wybrać dowolną postać, zaznaczyć ją i nikt inny w tym momencie jej nie tknie, chyba że odznaczymy.
I tak samo kończymy: postacie do punktów ekstrakcji i host może zakończyć.”

Wcześniej (2026-11-18/19): własna kamera i własne zaznaczenie każdego gracza, gospodarz prowadzi świat, gra przez
internet, wzór — Noita Entangled Worlds.

**Co z tego wynika:**
- Wszyscy grają na tej samej mapie i tych samych bohaterach. Nie ma przydziału: bohater należy do tego, kto go ma
  zaznaczonego, tak długo, jak go ma zaznaczonego.
- Gospodarz: otwiera sesję, startuje misję z obozu, kończy misję, zapisuje i wczytuje. Reszta jest symetryczna.
- Liczba graczy: gospodarz + 1–3 („host i co-op player lub playerzy”). Projekt na 4, testy we dwóch.

**Kolejność dochodzenia do tego:** najpierw co-op w misji (bramka G2: gospodarz zaczyna z zapisu albo ze startu
misji, obóz przejściowo tylko u niego), potem wspólny obóz, start i koniec misji przez gospodarza, kampania (G3).
Pełna wersja = po G3.

**Poza zakresem:** więcej niż 4 graczy, serwer pośredniczący, obcy ludzie w sesji (jest tylko hasło), różne wersje
językowe albo wydania gry u graczy, szyfrowanie ruchu.

---

## 2. Fakty sprawdzone (2026-11-29)

Po zakończeniu audytu planu do przeniesienia do `docs\RE_NOTES.md`.

### 2.1 Pętla `RHGame::Run` i takt [K]
- `RHGame::Run` = `0x0050F710`, `thiscall(pGame)` → `int`, prolog `6A FF 68 E5 24 66 00 64 A1`; jedyne wywołanie
  `0x0040B3E4` w `WinMain`. Tłumacz pobrany raz (`0x0050F759: call 0x00546050`) i trzymany w ramce `Run`.
- Jeden przebieg: zdarzenia wejścia (`0x0050F9B1..0x0050FC34`) → menu pauzy, gdy `[pGame+0x5B]` (`0x00512310`) →
  przełącznik stanu `[pGame+0x3550]` 1..8 (tabela `0x00510484`) → takt (`0x0050FEB4..0x0050FEEB`) → `0x00513E60`,
  `0x0050F010` (przyciski HUD; w obozie także przycisk wysłania drużyny, §2.14) → `RenderFrame(1,1)` `0x0050FF05` →
  dźwięk `0x005A9420` → ogranicznik `0x00510114` → `0x00547280`, `ShowCursor(0)`, `PumpMessages 0x005E1380`.
- **Jeden takt na przebieg, brak nadrabiania.** Oryginał czeka do 40 ms od początku przebiegu; 400 ms, gdy
  `[tr+0x18] != 0` (`0x005100FC`). `[tr+0x18]` przełącza kat. 0 kod 21 (`0x00546B69..0x00546B71`), wysyłany z obsługi
  klawiszy `0x00517B33` (klawisz z pola `+0x18E`, poza ekranem opcji). Mod zastępuje gałąź 40 ms (`PaceGameLoopTick`):
  harmonogram idealny, też bez nadrabiania.
- Takt pomijany, gdy: `[tr+0x1B]`, `[[pGame+0x29A8]+0xC8]` (okno komunikatu tworzone z `Tick`,
  `0x004C6FE1..0x004C700D` → `0x0050EA80`; niemodalne, wstrzymuje takt do zamknięcia), stan 4 albo 7. Wynik `Tick` →
  `[pGame+0x3550]` (`0x0050FEEB`).
- Stany: **5** → `0x0050FD91`: `0x0050F2D0(pGame, 0)` wczytanie `Restart`; **6** → `0x00510225`: zapis „Continue”,
  `Run` zwraca 6; **7** → `0x0050FCBE`: wczytanie `[pGame+0x3554]` — ten sam poziom: `0x00511340(poziom, zapis, 0)`
  w miejscu; inny: `Run` zwraca 7; **8** → `0x0050FD65`: zapis; 1/2/3 → koniec misji.
- `WinMain` po `Run` (tabela `0x0040BB08`): 2, 3 → dalszy ciąg kampanii; 6 → menu główne; **7 → `0x0040B56B`: nowy
  `RHGame` dla poziomu zapisu, potem `[pGame+0x3550] = 7`, `[pGame+0x3554] = zapis`** (`0x0040B3C3`).
- Na starcie każdego `Run`: zapis `Campaign.bck` (`0x0050F896` → `0x00457560`) i `Restart` (`0x0050F89F`, tylko poza
  obozem, `[pGame+0x5A] == 0`).

### 2.2 Zapis i odczyt bez menu [K]
- **`0x00511340` — `thiscall(pGame, idPoziomu, RHSaveGame*, bool zapis)`, `ret 0xC`, wynik `al`**, prolog
  `6A FF 68 A0 26 66 00 64 A1`. Siedem wywołań: `0x0050F39D` (Restart), `0x0050F4E1` (Sherwood), `0x0050FD37`
  (wczytanie), `0x0050FD81` (zapis), `0x005102BA` (Continue przy wyjściu), `0x005124B3` (zapis z menu pauzy — wewnątrz
  `0x00512310`), `0x00512E5D` (szybki zapis). Przy zapisie czyta `Campaign.bck` (`0x00511474` → `0x004576F0`).
- Po zapisie i odczycie: `0x0050F1A0(pGame, zapis)` — plik inny niż „Continue” / „Restart” jest kopiowany na
  „Continue” profilu i zapisywany jest `Profiles`; napis „gra zapisana / wczytana” (`0x005116B4..0x005116E3`).
- `[pGame+0x5B] = 0x0056E790(zapis)` („czy plik to Continue”) → menu pauzy po wczytaniu.
- Warunek szybkiego zapisu `0x004C7C90(E)`: `[E+0x4768]==0 && [E+0x48C0]!=4 && [E+0x4790]==0 && [E+0x4791]==0`.
- **`RHSaveGame`**: 0x48 B, konstruktor `0x0056E2A0` `thiscall(this, właściciel, const std::string&, const
  std::wstring&)`, `ret 0xC`; `+4` id poziomu (wypełnia `0x0056ECC0` z nagłówka), `+8` nazwa pliku. Napisy to
  `std::string` / `std::wstring` VC6 z licznikiem odwołań przed buforem — konstruktor dzieli bufor (`0x0056E2EC`,
  `0x0056E3B1..0x0056E3DD`), więc argumenty buduje się funkcjami gry (`0x004021C0`) i jej alokatorem (`0x006428B5`).
  Nagłówek pliku: `GSHR`, wersja `0x30`, id poziomu (`0x0056EA70`; przy innej wersji przepuszcza zły nagłówek).
- Szybki odczyt `0x00512EB0` ustawia stan 7 i `[pGame+0x3554]` (`0x0051301B`).
- **Menu główne**: wynik `[menu+0xA40]` (`0x0052EC40`), wybrany zapis `[menu+0xA48]` (`0x0052EC50`); wynik 3 =
  wczytanie (tabela `0x0040BAF8`). **Menu pauzy** `0x00512310`: wynik `{stan, parametr}` z `[okno+0x740]`.
- **Pętla okna modalnego `0x0053C390`** (hak moda `Hook_DialogLoop`; pokazanie okna `0x0053BB80`, `Hook_ShowDialog`):
  trwa, dopóki `[mgr+0x1948]` ma wartość z wejścia; zamknięcie `0x0053BBE0`; sama zamyka okno przy stanie 5/6/7 po
  klawiszu skrótu (`0x0053C4B4`).
- **Ziarno w zapisie**: `0x00414AB8: call time` → `[0x006C0784]` → plik → `srand`; odczyt: `srand(z pliku)`.
  `0x005F52B0` = serializacja surowego bloku; `[archiwum+4] != 0` znaczy odczyt.
- **W pliku zapisu są** [K, audyt]: kamera `E+0x4738`, zoom `+0x475C` i pola `+0x4748`, `+0x4758`, `+0x4760`,
  `+0x4764`, `+0x4780`, flaga podążania `+0x4719`, licznik taktów `+0x4A94`, zaznaczenie, liczniki tworzenia
  `[0x006C081C]`, `[0x006C0C6C]`, uzbrojona akcja `E+0x471A..0x4724`, kolejka menedżera dróg.
- Rozmiary plików zapisu: 65–705 KB.
- [N] wstrzyknięcie wyniku menu głównego; równoważność wczytania w miejscu i przez nowy `RHGame`; samowystarczalność
  zapisu przy innym profilu → WP-13.

### 2.3 Katalog zapisów [K]
Napis „Data\Savegame” `0x006A7298`, sześć odwołań w `WinMain` (operandy `0x0040A5E2`, `0x0040A5F2`, `0x0040A727`,
`0x0040A737`, `0x0040A77B`, `0x0040A78B`); długość liczona `repne scasb`. Zamiana operandów na adres własnego napisu
przed startem `WinMain` przenosi cały profil.

### 2.4 `RobinHood.bks` [K]
`0x005F5D60` otwiera plik z trybem udostępniania 0 (`push 0` pod `0x005F5DCA`), potem `CreateFileMappingA` o nazwie
„bank” (`0x005F5E30`); jedyne wywołanie `0x00504195`. Drugi proces dostaje uchwyt do mapowania pierwszego — lustra
muszą mieć ten sam `.bks` co gra gracza.

### 2.5 Izolacja procesów i plików [K]
- **Ścieżki gry są względne wobec bieżącego katalogu procesu**, nie katalogu `Game.exe`: `Data\Savegame`,
  `Data\RobinHood.bks`, `Campaign.bck` (`0x006ABD74`), folder języka (`1045\` — wybierany przez sprawdzenie, który
  katalog z tabeli `0x006A6DAC…` istnieje, `0x004092F4..0x004093A1`). Gra nie ustawia katalogu bieżącego na starcie.
  Od katalogu EXE liczy tylko kod moda (log, INI, kanał poleceń, `hd\`). `tools\gamectl.ps1:107` dlatego podaje
  `-WorkingDirectory`. Instancja z lustra uruchomiona z katalogiem roboczym projektu pracowałaby na zapisach, `.bks`
  i `Campaign.bck` gracza. (Wersja 1 planu twierdziła inaczej — błąd, audyt B2.)
- **Gra pilnuje jednego egzemplarza**: `FindWindowA("SBDRAW", "Robin Hood - Legend Of Sherwood")` w `0x0040A2B3`
  (IAT `0x006772A4`); gdy okno istnieje (także ukryte) — `PostMessageA(WM_ACTIVATEAPP)` i wyjście. Okno powstaje
  z innym tytułem, właściwy ustawia jedyne `SetWindowTextA` (`0x005E3F58`, IAT `0x0067723C`).
- **Trzy nazwane, samokasujące zdarzenia** (`CreateEventA`, IAT `0x006771F8`, dwa odwołania): „Wake up” wątku drogi
  (`0x0061E510`), „Mouse Event” i „Keyboard Event” wątku wejścia (`0x005F0A8A` → `[0x006C1330]`, `0x005F0A99` →
  `[0x006C1334]`). Wspólne dla wszystkich `Game.exe` w sesji Windows: procesy budzą sobie nawzajem wątki drogi
  i zjadają sygnały klawiatury i myszy. Dotyczy luster i — już dziś — ukrytej instancji testowej obok gry gracza.
- `Watchdog::EndLeftoverInstances()` (`src\watchdog.cpp:383`, z `Hook_EntryPoint`): inny `Game.exe` z tej samej
  ścieżki bez okna i starszy niż 15 s jest kończony; z inną ścieżką — pomijany; gdy `OpenProcess` się nie uda (cudzy
  proces z uprawnieniami administratora), nowa kopia sama się wyłącza (`watchdog.cpp:409–420`).
- Skrypty `htest.ps1`, `coop_run.ps1`, `save_test.ps1`, `swing_test.ps1` zabijają każdy `Game.exe` bez okna po nazwie;
  `deploy.ps1` odmawia, gdy działa jakikolwiek.

### 2.6 Słuchacze tłumacza [K]
**Słuchacz silnika `0x004DC2C0`** (`this = E+0x60`; `[E+0x6C]` = wejście włączone):
- kat. 0 (tabele `0x004DCDE8` / `0x004DCDAC`): 1–4 przewijanie (`0x004DB920`, `0x004DBC90`, `0x004DBB70`,
  `0x004DBA50`), 5 / 6 zoom (`0x004DBE40` / `0x004DBDB0`), 13 i 16 → `0x004DCC6A` (strefa i najechanie), 15 →
  `0x004DCCC6`, 24 → `0x004DC260`, 28 → `0x004DCB38`, 29 → `0x004DCC02`, 42 → `0x004DCD07`, 45 → `0x004DCCF9`,
  46 → `0x004DCB1F`; reszta ignorowana.
- kat. 1 podtyp 1 (ruch): tylko `ScreenToWorld 0x004DEE70` → strefa `0x004DEBF0` (→ `[E+0xC8]`). Podtyp 3: to samo,
  potem klik `0x004DE290` / dwuklik `0x004DE5E0` / przeciąganie `0x004DDFB0`, prawy przycisk `0x004D9330` albo
  `0x004DE840`, prawy trzymany `0x004E1890` → `0x004DE1E0`.
- kat. 2 (tabele `0x004DCD84` / `0x004DCD2C`): 1, 3, 4, 8, 10, 12, 13–16 (`SelectPC`), 17/19, 18, 20, 22, 23, 25/26,
  32, 33, 35/36, 37, 38, 39, 40. Uchwyt kodu 22 (`0x004DCFD0`): czyta `[tr+0x20]`; dla postaci spoza listy
  zaznaczonych wpisuje `param & 0xFFFF` jako bieżący przedmiot `[pc+0x500]` (`0x0049D680`) bez kontroli zakresu
  (`0x004DD012..0x004DD03E`); w drugiej gałęzi przestawia `E+0x471A..0x4724` (uzbrojona akcja).
- Najechanie (`+0x92 = 1`, `+0xA0 = 0`, NPC `+0x6E5 = 1`): dziesięć miejsc zapisu w `0x004DD410..0x004DDF00`,
  wołane z rysowania obiektów (`0x004D0A7B`) i z kat. 0 kody 13/16. Strefę liczy też rysowanie.
- Pola wejścia silnika zerowane przez samą grę po wczytaniu (`0x004C5DE0..0x004C5E29`): `E+0x6C`, `+0x72..+0x74`,
  `+0x88`, `+0x89`, `+0x8A`, `+0x8C`, `+0x90`, `+0xC4`, `+0xC8`, `+0xCC`, `+0x4718`, `+0x471A`; `[E+0xD2] = 1`.
  To punkt wyjścia do zbioru F (§3.2).

**Słuchacz RHGame `0x00512580`** (prolog `64 A1 00 00 00 00 6A FF 68 78 27 66 00`):
- kat. 0 (tabele `0x00512BB0` / `0x00512B60`): 7, 8 → flagi przycisków HUD; 9, 10; **11 → szybki zapis `0x00512CB0`;
  12 → szybki odczyt `0x00512EB0`**; 28; 29, 33–38, 46 ([N] co robią, WP-30b); 40 → minimalizacja; **41 →
  `0x00512A35`: start misji z obozu / zmiana poziomu (stan 4)**; 44.
- kat. 2 (tabele `0x00512B34` / `0x00512AD8`): 1–9; 11, 12; **13/15 → `0x00513520`, 14/16 → `0x00513620`** (panele
  HUD; w obozie — §2.14); 18; 26, 27, 30, 31; 37 → flagi `[pGame+0x61]`, `[+0x62]`; 41, 42.

### 2.7 Zaznaczenie [K]
- `SelectPC 0x004DBF20` nie zapisuje w postaci flagi „zaznaczona” — wstawia ją do listy `E+0x49F8`, przy `flagAck`
  woła `pc->vtbl[0x104](0xB, 0, 0xFF)`, potem przez tłumacza wysyła kat. 2 kod 22. `pc == 0` = zaznacz wszystkich
  z wektora drużyny `E+0x493C..0x4940`. Wołana tylko z gałęzi kodów 13–16 słuchacza (`0x004DC379`, `0x004DC390`).
- Przed wstawieniem zawsze `0x004C7F50(E, pc)` → `0x00493A80(pc)`; wołający: `SelectPC` (2×) i tłumacz
  (`0x00546540`, `0x005466F5`). Zaznaczanie ramką `0x004CDCC0` wysyła przez tłumacza kody 18 i 16.
- Lista `E+0x49F8..0x4A00`: ~250 odwołań (wejście silnika, logika postaci, skrypty `0x0045E904..0x0045F02E`, HUD,
  tłumacz). Ma flagę zmiany `+0x10` i pamięć kursora (`+0xC`, `+0x14`) — po przepięciu węzłów trzeba je ustawić.

### 2.8 Liczby zmiennoprzecinkowe [K]
- `Game.exe`: linker 6.0 (VC6), CRT statyczny, arytmetyka na x87; SSE w logice brak; CRT nie przełącza funkcji na SSE2.
- Instrukcje przestępne w kodzie gry: `fptan` `0x0047B95E`, `0x004A17B2`; `fcos` `0x004864E1`; `fcos`/`fsin`
  `0x004878EE`, `0x004878F6`, `0x0048791A`, `0x00487922`; `fyl2x` `0x0050647C`, `0x00506486`; `fsin`/`fcos`
  `0x005FC9B0`, `0x005FC9B6`, `0x005FCA24`, `0x005FCA2A`; `fpatan` `0x005FCB6E`. W CRT: `fyl2x`, `fpatan`, `fptan`,
  `fcos`, `f2xm1`, `fscale`, `fprem` (`0x0064309F..0x0064D658`). `fsqrt` ×67 (wynik określony przez IEEE).
- Nasz DLL nie rusza słowa sterującego x87; przy `Renderer=0` obraz idzie przez wrapper GOG (Direct3D 9): [N].
- Odpowiedź na pytanie użytkownika „procesor chyba nie ma znaczenia?”: zwykle nie ma, ale wyniki tych kilku
  instrukcji nie są określone normą co do ostatniego bitu i procesory różnych producentów mogą je zaokrąglać
  inaczej. Jedna różnica to inna gałąź logiki i rozjazd. Stąd tania kontrola przed dużą pracą (D16, §6.4).

### 2.9 Dźwięk a logika [K / N]
`FSOUND_IsPlaying` wołają funkcje menedżera dźwięku; `0x005A88E0` (wołana z logiki przez `0x00450B60`) o to pyta —
co robi z wynikiem: [N] → WP-30b, pomiar WP-12. `0x005A8220` zwraca „słyszalny / nie”; w sprawdzonym miejscu
(`0x0047347C`) wynik jest pomijany.

### 2.10 Inne
- `Game.exe` użytkownika różni się od pliku GOG bajtem `0x116` (flaga LAA) — porównanie plików musi go pomijać.
- Adresy już hakowane przez mod: `0x004DEE70`, `0x004DBE40`, `0x004DBDB0`, `0x004C7F60` (`view_zoom.cpp`),
  `0x00547600`, `0x0053C390`, `0x0053BB80` (`ui_scale.cpp`), `0x005105D0`, łatki `0x00510114`, `0x005100DB`
  (`timing.cpp`). Mod tylko **woła** `0x005460C0` (`view_zoom.cpp:60`). Wolne (poza sondą w trybie testowym):
  patrz tabela haków §3.8.

### 2.11 Wątek wyszukiwania drogi [K]
- Procedura `0x005545C0` (start `0x005546E0`, stop `0x00554750`); stan `byte [0x006C0D40]`: 0 koniec, 1 bezczynny,
  2 zlecone, 4 liczy (`0x005547C0`; bez `rand()`), 3 gotowe; zadanie `[0x006C0DA8]`; zdarzenie `0x006C0D48`.
- Wątek gry: `Tick` → `0x004C755D` → `0x004D23D0` → **`0x005532A0`** (`thiscall(menedżer [E+0x45B8], a, b,
  prostokąt)`, `ret 0xC`, prolog `83 EC 18 A1 40 0D 6C 00 53 25 FF 00 00 00`), raz na takt: stan 3 → odbiór wyniku
  i zlecenie następnego; stan 1 → zlecenie; stan 2 lub 4 → nic. Drugie miejsce zlecania `0x0055373A`.
- **Kolejność zleceń zależy od widoku**: `Tick` (`0x004C7479..0x004C74E7`) składa prostokąt z kamery `E+0x4738`,
  viewportu `E+0x4728` i zoomu `E+0x475C`; w `0x005532A0` każde czekające zlecenie dostaje klasę `[req+0x2D]` = 2,
  gdy jego punkt leży w prostokącie (`0x00608400`; prostokąt z `+0x10 = 0` → zawsze „nie”), inaczej 3; kolejka jest
  sortowana po klasie i zlecana jest głowa (`0x00553354..0x005534AF`).
- **Serializacja menedżera dróg `0x0055AA60`**: gałąź odczytu (`[archiwum+4] != 0`) zatrzymuje wątek (`0x0055AABF`),
  czyta kolejkę i uruchamia go od nowa (`0x0055AED5`) — start z niepustą kolejką zleca zadanie poza `0x005532A0`.
  Gałąź zapisu (`0x0055AF02…`) tylko pisze (kolejka, flaga `[0x006C0DA4]`).
- Skutek dla lockstepu: wynik trafia do logiki w pierwszym takcie, w którym wątek zdążył — zależy od szybkości
  i obciążenia procesora; kolejność — od kamery. Identyczne przebiegi sondy [Z] to jeden szybki PC i jedna kamera.

### 2.12 Kamera i zoom w symulacji [K, audyt B1 — sprawdzone ponownie]
- **Animacja zoomu zamraża logikę.** `Tick` `0x004C7248..0x004C7277`: licznik `[E+0x4A94]` rośnie, po czym przy
  `[E+0x4790]==1` albo `[E+0x4791]==1` (albo `[E+0xD0]==1`) skok do wyjścia `0x004C7C59` — reszta taktu się nie
  wykonuje. Flagi ustawiają funkcje zoomu (`0x004DBEA8`, `0x004DBE17`), kasuje rysowanie (`0x004C91DD`,
  `0x004C925A`). „Lupa” moda omija tę animację tylko przy `Width >= 2048`, HD i `SmoothZoom=1`.
- **Kamerę skryptową krokuje rysowanie i to ono kończy rozkaz.** `0x004CDFC0` ma jedno wywołanie — `0x004C83F7`,
  początek `RHEngine::Update`. Gdy kamera albo zoom dotrą do celu, woła `rozkaz->vtbl[3](0, 1)` na `[E+0x45AC]`
  (`0x004CE7B1..0x004CE7CD`, `0x004CEBF0..0x004CEC02`). Rozkaz trafia do `[E+0x45AC]` w wykonawcy rozkazów silnika
  `0x004CA410` (`0x004CA612`, `0x004CA7FE`), w takcie. Tylko przy `[E+0xD1]==1` wykonawca ustawia kamerę i kończy
  rozkaz od razu (`0x004CA61D..0x004CA69B`). Sekwencja skryptu rusza więc po tylu **klatkach**, ile trwał dojazd.
- **Kolejność dróg** — §2.11.
- Scenariusz sondy (jeden bohater, środek misji, bez zoomu i przelotu kamery) żadnej z tych dróg nie ćwiczył.

### 2.13 Logika wysyła zdarzenia przez tłumacza [K, audyt M2 — próbki sprawdzone]
- Z `Tick` i z kodu postaci: kat. 2 kod 18 (`0x004C7926..0x004C7945`, `0x0047452C..0x00474541`), 40
  (`0x004C743F..0x004C744E`), 22 (`0x004744F8..0x0047450D`), 6 (`0x0049111D..0x00491132`); z wykonawcy rozkazów:
  kat. 0 kody 28/29 i 46, kat. 2 kody 26/27 i 11/12. Przy budowie poziomu gra sama zaznacza postać (kod 13 z
  `0x004C18EB`).
- Tłumacz przed rozesłaniem i po nim czyta i zmienia swój stan: kod 6 zależy od `[tr+0x20]`
  (`0x00546171..0x00546180`), 12 i 21 pytają „czy zaznaczona jest dokładnie jedna postać” (`0x0054619C`), 28/29
  ustawiają blokadę wskaźnika `[tr+0x23]`, 46 zeruje `+0x14..+0x1F`, po kodach 13–18 idą zdarzenia następcze
  (`0x00546C94..0x00546DE5`).
- **Tłumacz to obiekt ze sterty**: getter `0x00546050` tworzy go przy pierwszym użyciu (`new 0xAC` + konstruktor
  `0x00545BD0`) i trzyma w `[0x006C0C4C]`; 213 wywołań gettera; kopia wskaźnika w `E+0x68` i w ramce `Run`.
  Konstruktor inicjuje tylko własne pola (listy `+0x2C`, `+0x5C`). [N] rejestracja słuchaczy, inne kopie wskaźnika.
- Ślad gestu buduje gałąź ruchu tłumacza (`0x00546A3D..0x00546AC8`): pozycja wskaźnika `[tr+0x84]`, lista `tr+0x5C`.

### 2.14 Obóz [K częściowo]
- Poziom obozu: `[pGame+0x5A] == 1`; `Restart` nie jest pisany, zapis „Sherwood” robi `0x0050F3D0` (wołana z
  `0x00510AC2`).
- W obozie uchwyty RHGame kodów 13–16 (`0x00513520`, `0x00513620`) dodają panel zaznaczonej postaci do HUD:
  `0x00493660(pc, 1)` → `0x0050EFB0(pGame, panel [pc+0x4EC])` → `0x0055E710`; potem `0x005D6690`, `0x005146F0`.
- `0x0050F010` (każdy przebieg): n = liczba paneli (`0x0055E880([pGame+0x196C])`); przycisk `pGame+0x21E4` jest
  czynny, gdy wybrano misję (`[kampania+0x17C]`), n > 0, n ≤ `[misja+0x72]` (albo `[pGame+0x57]`) i `0x00514970`
  zwraca 0. `0x00514970` chodzi po liście zaznaczonych `E+0x49F8`.
- Start: kat. 0 kod 41 → `0x00512A35` → `0x004560D0(kampania)`, `0x00456A70(kampania)`, stan 4 (albo przy
  `[pGame+0x57]`: kod 18 przez tłumacza, `0x005145B0`, `0x00514730`).
- Wniosek: drużyna w obozie wynika z **zaznaczenia** i paneli HUD, a start misji to zdarzenie przez tłumacza — pasuje
  do modelu blokad. Z notatek projektu: zielona ikona „Wybierz drużynę” dodaje zaznaczonych, „Wyślij wybranych
  bohaterów” (2510,250) pojawia się, gdy Robin ma ✓, potem pytanie „Chcesz rozpocząć wybraną misję?”. Gdzie
  dokładnie żyje lista drużyny, co robi ikona, czy bohaterowie idą do wyjścia, jak kończy się misja w punktach
  wyjścia: [N] → WP-30c.

---

## 3. Architektura

### 3.1 Model
Lockstep z opóźnieniem wejścia. Polecenie gracza to **zdarzenie na wejściu tłumacza** z kontekstem. Nie wysyłamy
rozkazów `RHOrder` ani stanu.

### 3.2 Rodzaje stanu i konteksty
| Rodzaj | Co | Reguła |
|---|---|---|
| **SYMULACJA** | elementy, AI, sekwencje, skrypty, stan `rand()`, liczniki, kolejka dróg, lista zaznaczonych jako suma, **tabela blokad** | zmienia się tylko w fazie poleceń, w `Tick` i przy wczytywaniu; identyczna wszędzie; w haszu |
| **WIDOK GRACZA p** | tłumacz gracza p (osobny obiekt), jego zaznaczenie (= jego blokady), jego kopia pól F silnika | jedna kopia na gracza na każdej maszynie, zmieniana wyłącznie wykonaniem zdarzeń gracza p — identyczna wszędzie |
| **WIDOK TAKTU** | wartości, które `Tick` i wczytywanie czytają z „widoku”: tłumacz świata, pola F neutralne, zaznaczenie = suma, flagi zoomu `[E+0x4790/1]` = 0, prostokąt widoku dla dróg nieważny, słowo x87 kanoniczne; dalsze pola według listy z pułapek (WP-11a) | wstawiane na wejściu `o_EngineTick` i wczytywania, zdejmowane po nich |
| **LOKALNE** | kamera, zoom, viewport, żywy tłumacz (oryginalny obiekt gry), kursor, najechanie i strefa z rysowania, HUD, dźwięk, klatki pośrednie | wolno im się różnić; przed fazą poleceń odkładane, po takcie przywracane |

**Zbiór F** (pola silnika będące stanem wejścia jednego gracza): `E+0x6C`, `+0x72..+0x74`, `+0x88`, `+0x89`, `+0x8A`,
`+0x8C`, `+0x90`, `+0xC4..+0xCC`, `+0x4718`, `+0x471A..+0x4724`, `+0x49E0` — lista startowa z kodu gry (§2.6);
potwierdzenie i braki: WP-30a Q1, test dwóch instancji (WP-31a).

**Konteksty** (każdy hak co-op pyta `Coop::Context()`):
| Kontekst | Tłumacz w `[0x006C0C4C]` i `E+0x68` | Zaznaczenie | Pola F | Filtr blokad | Słuchacz RHGame |
|---|---|---|---|---|---|
| żywe wejście i rysowanie | żywy (lokalny) | gracza lokalnego | kopia robocza (zmiany z rysowania przepadają) | dla gracza lokalnego | tak |
| polecenie gracza p | tłumacz gracza p | gracza p | F(p) | dla gracza p | w misji tylko gdy p lokalny; w obozie zawsze (§5.8) |
| takt | tłumacz świata | suma | neutralne | wyłączony | tak |
| wczytywanie | tłumacz świata | jak w pliku | neutralne | wyłączony | tak |

Zdarzenia, które logika wysyła w takcie (§2.13), przechodzą przez tłumacz świata — jego stan jest neutralny i ten
sam wszędzie. Skutki takiego zdarzenia dla tłumacza konkretnego gracza (np. wyzerowanie trybu po akcji jego
bohatera) w wersji 1 przepadają; lista przypadków, które trzeba przenosić do tłumacza trzymającego bohatera: WP-30a Q14.

### 3.3 Droga polecenia

```
przebieg pętli na maszynie gracza L (żywy tłumacz = obiekt, który Run trzyma w ramce)
  wejście -> hak tłumacza 0x005460C0, wywołanie najwyższego poziomu z wejścia
      klasa LOKALNE  (kat. 0 kody 1-6 kamera; zdarzenia tylko dla interfejsu RHGame)  -> o_Translator(żywy) od razu
      klasa BLOKADA  (kat. 0 kod 21; u klienta szybki zapis / odczyt)                 -> porzuć
      klasa SYMULACJA (reszta, w tym ruch wskaźnika - najwyżej jeden na ramkę)        ->
            1. zapisz do bufora ramki: skalary zdarzenia, pozycja wskaźnika, blok widoku,
               pozycja świata (własne wywołanie ScreenToWorld), id elementu pod kursorem
            2. o_Translator(żywy) z ukrytą listą słuchaczy: tłumacz prowadzi tylko swój lokalny stan
               (ślad gestu, tryb kursora) - nic nie trafia do silnika ani RHGame
  hak RHEngine::Tick 0x004C6EF0 - próba taktu T  (potok w coop_tick.cpp)
      1. zamknij ramkę F = T + D: wyślij INPUT(F, zdarzenia, hasz taktu T-1)             (raz na takt)
      2. brak ramek T od któregoś gracza -> takt pominięty: zwróć [pGame+0x3550]
      3. faza poleceń: gracze w kolejności rotowanej (pierwszy = T mod n), zdarzenia w kolejności nadania:
             kontekst "polecenie gracza p" -> o_Translator(tłumacz p, zdarzenie zbudowane od zera) -> zapisz widok p
      4. kontekst "takt": WIDOK TAKTU, pola ulotne kanoniczne, wspólny rand() odblokowany
      5. o_EngineTick   (w środku hak 0x005532A0: czekanie na wątek drogi, prostokąt nieważny)
      6. po takcie: dokończ rozkazy kamery, uzgodnij blokady z listą zaznaczonych, migawka pól ulotnych,
         hasz taktu T, kontekst "żywe wejście"
```

**Wykonanie zdarzenia gracza p** (na każdej maszynie, także u nadawcy):
1. odłóż LOKALNE: kamera z polami pomocniczymi, kopia robocza F, wskaźniki tłumacza;
2. wstaw: tłumacz gracza p do `[0x006C0C4C]` i `E+0x68`, zaznaczenie(p), F(p), blok widoku z polecenia (kamera,
   zoom, viewport), najechanie według id z polecenia; uzbrój nadpisanie `ScreenToWorld` pozycją świata z polecenia;
3. `o_Translator(tłumacz p, zdarzenie)` — tłumacz robi swoje przed rozesłaniem, rozsyła do słuchaczy według tabeli
   kontekstów, wysyła zdarzenia następcze; ślad gestu i rozpoznanie `0x00547600` biegną na tłumaczu gracza p, więc
   wynik jest ten sam wszędzie (nic nie trzeba liczyć przy nadaniu);
4. zapisz zaznaczenie(p) i F(p); zdejmij najechanie; przywróć LOKALNE. Polecenie zdalnego gracza nigdy nie zmienia
   lokalnej kamery. Dla własnych poleceń gracza lokalnego: jeśli uchwyt przesunął kamerę względem wartości
   wstawionej, a żywa kamera jest tam, gdzie była przy nadaniu — zmiana zostaje (centrowanie na postaci).
5. Po wykonaniu własnego polecenia tryb kursora i pola trybu żywego tłumacza są wyrównywane z tłumaczem gracza
   lokalnego, o ile w drodze nie ma nowszych jego zdarzeń.

**Okno otwarte w środku polecenia** (seria s2 sondy [Z]): `Coop::OnDialog(entering)` w fazie poleceń przywraca stan
lokalny przed pętlą okna i wstawia widok p po niej. Wynik okna z wyborem otwartego poleceniem gracza p pochodzi od
gracza p (`MODAL_RESULT` z numerem polecenia); do czasu obsługi wprost — resync (§5.5).

**Kontekst liczony przy nadaniu bez wykonania:** pozycja świata — wywołanie `0x004DEE70` przez łańcuch haków moda
(z „lupą”); element pod kursorem — stan najechania z ostatniego rysowania (skąd go czytać: WP-30a Q2).

**Klasy zdarzeń**: tabela (kategoria, kod) → LOKALNE / SYMULACJA / BLOKADA, uzupełniana z WP-30a Q4 (tabele tłumacza
`0x00546F50`/`0x00546F88`, `0x00547020`/`0x00547034`, `0x00547044`/`0x00547058` i obu słuchaczy). Kod spoza tabeli =
SYMULACJA. Zdarzenie z argumentem-wskaźnikiem, którego nie umiemy nazwać, jest odrzucane przy nadaniu z wpisem w logu.

**Co w tej drodze jest jeszcze [N]:** utworzenie drugiego i kolejnych obiektów tłumacza konstruktorem gry
i podstawianie wskaźnika; chwilowe ukrycie listy słuchaczy żywego tłumacza (`[tr+8]..[tr+0xC]`); inne miejsca
trzymające wskaźnik tłumacza. Rozstrzyga WP-30a Q14 (statycznie) i WP-10a (w jednej instancji, zanim powstanie sieć).

**Plan B, gdyby osobne obiekty tłumacza się nie udały** (WP-30a Q14): przechwytywanie u słuchacza silnika jak w
sondzie, bajty tłumacza `+0x14..+0x2B`, `+0x84..+0xAB` w poleceniu, wynik gestu liczony przy nadaniu (Q16) — ze znanymi
ograniczeniami (zdarzenia następcze tłumacza liczone ze stanu sprzed wykonania).

### 3.4 Bramka taktu i tempo
- Ramka gracza dla taktu `T + D` jest zamykana przy pierwszej próbie taktu `T`. Ramki `0..D−1` są puste. Takt `T`
  rusza, gdy są ramki `T` od wszystkich graczy.
- Limit ramki: licznik zdarzeń `u16`, najwyżej 64 zdarzenia; ruch wskaźnika — jeden na ramkę (ostatnia pozycja),
  powtórzenia „przycisk trzymany” sklejane; przepełnienie → odrzut najstarszych powtórzeń u nadawcy i wpis w logu.
  Okno numerów ramek: ramka dalej niż `T + D + 16` albo starsza niż `T` jest błędem protokołu.
- Takt pominięty: hak zwraca bieżące `[pGame+0x3550]`; licznik `[E+0x4A94]` stoi, więc `Hook_RenderFrame` traktuje
  ramkę jak klatkę bez taktu (bez drżenia kursora, liczników HUD, licznika komunikatu).
- Pacer pyta `Coop::PacerHint()`: `Normal`; `RetrySoon` (takt pominięty — najwyżej jedno odświeżenie czekania);
  `CatchUp` (mam ramki innych o ponad takt do przodu — bez czekania i klatek pośrednich).
- Tempo wyznacza najwolniejsza maszyna; wstrzymanie pętli u jednego gracza zatrzymuje resztę po najwyżej D taktach.
- Kat. 0 kod 21 (takt 400 ms) jest w co-op zablokowany.
- Tryb przyspieszony do testów: `SHERWOODFIX_TICKMS=N` (tylko `SHERWOODFIX_TEST=1`); werdykty dopiero z
  synchronizacją wątku drogi (WP-10b). Przełącznik `SHERWOODFIX_NOPRESENT` pomija samo `Present` (rysowanie
  zostaje), bo zablokowany ekran dławi prezentację ukrytego okna do ~4 kl./s. Natywnego `[E+0xD1]` nie używamy
  (zmienia zachowanie rozkazów).

### 3.5 Epoka i SYNC
Epoka = odcinek od wspólnego wczytania; takty od zera. Reguła: **każda maszyna zaczyna epokę ze stanu „po wczytaniu
pliku P”** — nigdy z żywego stanu.
1. Źródło P u gospodarza: (a) plik, który gospodarz właśnie sam wczytał (hak `0x00511340`, odczyt) — wtedy jego
   własne wczytanie jest „tym” wczytaniem; (b) świeży `Restart` po starcie misji — gospodarz dostaje stan 7 z tym
   plikiem; (c) zapis na żądanie (`0x00511340(poziom, CoopSync, 1)`, gdy `0x004C7C90` pozwala) przy resync,
   dołączeniu i wejściu do obozu — gospodarz wczytuje go w miejscu.
2. `SYNC_BEGIN(epoka, id poziomu, rozmiar, CRC)` + plik w kawałkach. Bramka zamknięta u wszystkich.
3. Odbiorca sprawdza nagłówek (`GSHR`, wersja `0x30`, znany id poziomu, rozmiar ≤ 8 MB), zapisuje plik jako
   `CoopSync` w swoim katalogu profilu, buduje `RHSaveGame` funkcjami gry i wczytuje: w misji stan 7, z menu głównego
   wynik menu 3; otwarte okna zamyka `0x0053BBE0`.
4. Na wejściu do wczytania: `holdrand` z CRC pliku, kontekst „wczytywanie” (wspólny RNG odblokowany, tłumacz świata).
   Po wczytaniu: czekanie na wątek drogi (start z niepustą kolejką, §2.11).
5. Hasz **pełny** H0 → `SYNC_READY`. Gospodarz porównuje; różnica = błąd wczytania (zrzuty, jedno ponowienie, potem
   przerwanie z komunikatem).
6. `SYNC_GO(epoka, ziarno, D, tabela blokad)`: `holdrand = ziarno`, generator dźwięku od nowa, pola ulotne
   kanoniczne, blokady: przy resync z tabeli gospodarza, przy starcie poziomu puste (zaznaczenie z pliku staje się
   „niczyje”, §5.3). **Kamera, zoom i stan „lupy” lokalne**: przy wczytaniu w miejscu przywrócone sprzed wczytania,
   przy nowym poziomie ustawione lokalnie (`ViewZoom::PrepareLevel`) — plik niesie kamerę gospodarza (§2.2).
7. SYNC nie zmienia profilu: hak `0x0050F1A0` pomija kopię na „Continue” dla pliku `CoopSync`, napis „gra wczytana”
   jest zastąpiony napisem nakładki.

### 3.6 Transport
| Wariant | Ocena |
|---|---|
| **Winsock TCP + `TCP_NODELAY`** — zero obcego kodu, niezawodny uporządkowany strumień, przesył pliku bez dodatków; wada: utrata pakietu wstrzymuje strumień na ~0,1–0,3 s | **wybrany** |
| własny UDP — nadmiarowość ramek, ale własna niezawodność i przesył pliku do sprawdzania na prawdziwym łączu | nie teraz |
| ENet 1.3.x — niezawodność na UDP, mały, statyczny `/MT`; wymaga pobrania kodu i poprawki `timeGetTime` (nasz DLL to `winmm.dll`) | **plan B** |
| GameNetworkingSockets — protobuf + OpenSSL, przekaźniki tylko ze Steamem | odrzucony |

- **Połączenie**: klient → `adres publiczny gospodarza : port` (TCP, domyślnie 28100). U gospodarza: reguła Zapory
  Windows dla `Game.exe` (pytanie systemu przy pierwszym nasłuchu albo jedno polecenie `netsh` z instrukcji) i —
  jeśli publiczny adres ma router — przekierowanie tego portu na komputer. Klient niczego nie otwiera. IPv6 działa
  samo (`getaddrinfo`). VPN dla graczy (Radmin VPN, ZeroTier, Tailscale) zostaje wyjściem awaryjnym.
- **Topologia do 4 graczy**: gwiazda. Gospodarz przyjmuje do trzech połączeń, numeruje graczy i przekazuje ramki
  `INPUT` każdego klienta pozostałym; numer gracza w ramce nadaje gospodarz (od klienta liczy się połączenie, nie
  pole). Hasze idą tylko do gospodarza. D musi pokryć drogę klient → gospodarz → klient.
- Osobny wątek sieci; wątek gry tylko wymienia kolejki. `ws2_32.dll` i `bcrypt.dll` przez `/DELAYLOAD`.
- **Kiedy plan B (ENet)**: histogram czekania na ramki w G2 pokazuje przycięcia powyżej 200 ms częściej niż raz na
  minutę przy sprawnym łączu. Wtedy pytanie o zgodę na pobranie: ENet 1.3.18, `https://github.com/lsalzman/enet`
  (MIT, ~6 tys. linii C) do `src\third_party\enet\`.

### 3.7 Bezpieczeństwo nasłuchu (obowiązkowe przy połączeniu wprost)
**Co znaczy proces z uprawnieniami administratora:** GOG ustawia dla `Game.exe` „uruchom jako administrator”.
Nasłuch w takim procesie oznacza, że każdy błąd pamięci osiągalny z sieci daje napastnikowi pełne prawa na
komputerze, a kod gry z 2002 r. nie sprawdza zakresów (§2.6, kod 22). Dlatego:
1. **Co-op działa bez uprawnień administratora.** Paczka ma skrót startowy ustawiający `__COMPAT_LAYER=RunAsInvoker`
   (tak od początku działają nasze testy). Proces z podniesionymi uprawnieniami nie otwiera nasłuchu i nie dołącza —
   pokazuje komunikat, jak uruchomić grę właściwie. [N] zapis do folderu gry bez uprawnień u partnera (wirtualizacja
   UAC, gdy gra stoi w `Program Files`) — sprawdza zestaw testowy (WP-14).
2. **Hasło sesji obowiązkowe** poza pętlą zwrotną (min. 8 znaków, `[Coop] Password`). Sprawdzane wyzwaniem–
   odpowiedzią: po `accept` gospodarz wysyła 16 losowych bajtów; pierwszy komunikat klienta ma stały rozmiar: magia,
   wersja, 16 bajtów klienta, HMAC-SHA-256(hasło, oba ciągi) liczony przez `BCrypt` Windows. **Przed poprawnym HMAC
   nic innego nie jest parsowane**; gospodarz odpowiada swoim HMAC (klient też wie, że rozmawia z właściwą stroną).
   Hasło nie idzie siecią ani do logu.
3. **Nasłuch tylko na czas otwierania sesji**: zaczyna się na wyraźne polecenie gospodarza (panel „OTWÓRZ SESJĘ”,
   w testach `co host`), nigdy przy starcie gry; kończy się, gdy komplet graczy dołączył albo gospodarz zamknął
   sesję. Po rozłączeniu gracza nasłuch wraca na 120 s tylko dla jego miejsca (hasło + żeton powrotu z `WELCOME`).
   `[Coop] Bind` wskazuje adres nasłuchu; w laboratorium i programach testowych zawsze `127.0.0.1`.
4. **Limity prób**: najwyżej 4 nieuwierzytelnione połączenia naraz, 5 s na uwierzytelnienie; 3 błędne próby z jednego
   adresu → adres ignorowany przez 10 minut; 10 błędnych łącznie → nasłuch zamknięty, gospodarz widzi komunikat.
5. **Walidacja po uwierzytelnieniu** — odbiorca niczego nie kopiuje do gry: buduje zdarzenie od zera (vtable według
   kategorii `0x00679B64/68/6C`), z drutu bierze pola skalarne po tabeli dozwolonych (kategoria, kod) z zakresami
   parametru; id rozwiązuje do istniejącego elementu właściwego typu; liczby skończone i w granicach mapy; kolejność
   komunikatów według stanu sesji; limity długości i liczby (ramka ≤ 64 zdarzenia, plik ≤ 8 MB w kawałkach ≤ 32 KB).
   Ta sama walidacja działa u nadawcy, więc poprawny klient nigdy nie wyśle czegoś, co odbiorca odrzuci; odrzut =
   zerwanie połączenia (rozjazdu nie maskujemy).
6. **Czego nie ma**: szyfrowania i ochrony integralności strumienia. Ktoś na drodze pakietów widzi polecenia i plik
   zapisu; hasła nie pozna. Do README: grać z zaufaną osobą.

### 3.8 Moduły, haki, fasada
Katalog `src\coop\`, przestrzeń nazw `Coop`, wszystko pod `#if SHERWOODFIX_COOP`. Sonda `src\coop_probe.*` zostaje
narzędziem testowym; jedyna zmiana: nie instaluje się, gdy `Coop::Enabled()`.

| Plik | Zawartość |
|---|---|
| `coop.h`, `coop.cpp` | fasada (przy OFF puste funkcje `inline`), kolejność instalacji, `[Coop]`, kontekst |
| `coop_tick.*` | **potok taktu** (hak `Tick`) i puls wątku gry (hak `PumpMessages`); moduły rejestrują etapy z priorytetem zapisanym w `coop_tick.h`, pliku nie zmieniają |
| `coop_proto_net.h` / `coop_proto_lockstep.h` / `coop_proto_cmd.h` | ramkowanie i uwierzytelnienie / ramki wejścia, hasze, polecenia sesji / format `CmdEvent` |
| `coop_net.*` | TCP, wątek, uwierzytelnienie, limity, kolejki, ping, przesył pliku, wiele połączeń |
| `coop_lockstep.*` | ramki, opóźnienie, warunek taktu, kolejność rotowana, nadrabianie, okno ramek — bez wiedzy o grze |
| `coop_det.*` | zapora `rand()` (polecenia, takt, wczytywanie), ziarno, `time` w zapisie, słowo x87, wątek drogi, flagi zoomu, pola ulotne |
| `coop_hash.*`, `coop_barrier.*`, `coop_trap.*` | hasz lekki i pełny, zrzuty; bariera zapisu; pułapki sprzętowe (test) |
| `coop_cmd.*`, `coop_valid.*` | przechwycenie na wejściu tłumacza, klasy zdarzeń, obiekty tłumacza, wykonanie; walidacja i tabela dozwolonych |
| `coop_view.*`, `coop_cam.*` | widoki graczy (węzły zaznaczenia, F, blok widoku, najechanie); kamera sesji |
| `coop_lock.*` | tabela blokad, filtr zaznaczania, reguły poleceń o bohaterze |
| `coop_sync.*`, `coop_saveroot.*` | plik zapisu: `RHSaveGame`, wczytanie bez menu, przesył; katalog zapisów |
| `coop_session.*` | stany sesji, uzgodnienie, epoki, przekazywanie ramek, rozjazd, rozłączenia |
| `coop_flow.*`, `coop_camp.*` | przebieg u gospodarza i klienta w misji; obóz |
| `coop_modal.*` | praca w tle bez fokusu, okna modalne, statusy |
| `coop_ui.*` | nakładka, strona panelu |
| `coop_test.*` | polecenia testowe `co …` |

**Własność haków** (jeden adres — jeden hak — jeden plik; inni dostają wywołanie zwrotne):
| Adres | Co | Plik | Zakłada | Korzystają przez wywołania zwrotne |
|---|---|---|---|---|
| `0x004C6EF0` | `RHEngine::Tick` | `coop_tick.cpp` | WP-00 | lockstep, det, cmd, view, cam, lock, hash, barrier, flow |
| `0x005E1380` | `PumpMessages` (puls) | `coop_tick.cpp` | WP-00 | sync, session, modal, ui |
| `0x005460C0` | tłumacz | `coop_cmd.cpp` | WP-10a | test (nagrywanie), barrier |
| `0x004DC2C0`, `0x00512580` | słuchacze silnika i RHGame | `coop_cmd.cpp` | WP-10a | barrier, camp |
| `0x004DEE70`, `0x00547600` | `ScreenToWorld`, rozpoznanie gestu — punkty w `view_zoom.cpp` / `ui_scale.cpp` (fasada); bez trybu HD własny hak | `coop_cmd.cpp` | WP-00 (punkty), WP-10a | — |
| `0x00642A7D`, `0x00642A70`, wywołanie `0x00414AB8` | `rand`, `srand`, `time` w zapisie | `coop_det.cpp` | WP-10b | hash |
| `0x005532A0` | odbiór i zlecenie drogi | `coop_det.cpp` | WP-10b | — |
| `0x004CDFC0` | krok kamery skryptowej (tylko jeśli potrzebny, §4.2) | `coop_cam.cpp` | WP-11c | — |
| `0x00511340`, `0x0050F1A0` | zapis / odczyt gry; kopia na „Continue” | `coop_sync.cpp` | WP-13 | det (faza wczytywania), flow |
| 6 operandów „Data\Savegame” | katalog zapisów | `coop_saveroot.cpp` | WP-13 | — |
| konstruktor menu głównego `0x0052E1B0` | wskaźnik menu do wyniku 3 | `coop_sync.cpp` | WP-13 | — |
| `0x004C7F50` | „czy da się zaznaczyć” | `coop_lock.cpp` | WP-32 | — |
| `0x0050F710`, `0x00512310`, `0x00512CB0`, `0x00512EB0` | `Run`, menu pauzy, szybki zapis / odczyt | `coop_flow.cpp` | WP-41a/b | camp |
| IAT `SetCursorPos`, `ClipCursor`, `ShowCursor` | wskaźnik Windows bez fokusu | `coop_modal.cpp` | WP-40 | — |
| `WM_ACTIVATEAPP`, okna (`Hook_ShowDialog`, `Hook_DialogLoop`) | punkty w `window_manager.cpp`, `ui_scale.cpp` (fasada) | `coop_modal.cpp` | WP-00 (punkty), WP-40 | cmd |
| IAT `CreateEventA` `0x006771F8`, `SetWindowTextA` `0x0067723C` | laboratorium (tryb testowy, poza opcją co-op) | `test_harness.cpp`, `window_manager.cpp` | WP-01a | — |

Fasada (WP-00; potem tylko WP-INT):
```cpp
namespace Coop {
    bool Enabled();                    // budowa z SHERWOODFIX_COOP i [Coop] Enabled=1; ustalone raz przy starcie DLL
    void EarlyInit();                  // DllMain, przed WinMain: katalog zapisów
    void Install();                    // DllMain po InputFix: haki
    void LateInit();                   // punkt wejścia EXE: bez nasłuchu - sieć rusza na polecenie
    enum class Ctx { Live, Command, Tick, Load };
    Ctx  Context();  int ContextPlayer();
    enum class Pace { Normal, RetrySoon, CatchUp };
    Pace PacerHint();  bool TickSkippedThisPass();               // timing.cpp
    void OnLoopPass(void* pGame);                                // timing.cpp, także pętla wstrzymana
    bool KeepRunningInBackground();                              // window_manager.cpp
    void OnScreenToWorld(float* out);                            // view_zoom.cpp
    uint32_t OnSwingRecognised(uint32_t result);                 // ui_scale.cpp (tylko plan B z §3.3)
    void OnDialog(void* dlg, bool entering);                     // ui_scale.cpp
    void DrawOverlay(uint8_t* dst, long pitch, bool dst8888, int w, int h);
    void Command(const char* args, char* out, size_t outSize);   // test_harness.cpp: "co ..."
}
```

---

## 4. Determinizm

### 4.1 Źródła rozjazdu i co z nimi robimy
| # | Źródło | Stan wiedzy | Rozwiązanie | Pakiet |
|---|---|---|---|---|
| 1 | Dźwięk zużywa wspólny `rand()`, także z rysowania | [Z] s6 | **Zapora RNG**: wspólny generator działa tylko w trzech fazach na wątku gry — polecenia, takt, wczytywanie; kod dźwięku `0x005A6000..0x005B5800` i wszystko poza fazami dostaje generator lokalny | 10b |
| 2 | Ziarno startowe z zegara | [K] | ziarno od gospodarza w `SYNC_GO` | 10b, 22 |
| 3 | `srand(time)` przy zapisie | [K] | `time` w `0x00414AB8` zwraca bieżący `holdrand` | 10b |
| 4 | Losowania w trakcie wczytywania (m.in. z `0x0047EF70`) | [K, audyt] | faza „wczytywanie” wspólna, `holdrand` z CRC pliku na wejściu | 13 |
| 5 | **Animacja zoomu zamraża logikę** | [K] §2.12 | WIDOK TAKTU: `[E+0x4790]`, `[E+0x4791]` = 0 na czas `o_EngineTick`, potem przywrócone — w co-op świat nie staje przy zoomie | 10b |
| 6 | **Rozkazy kamery kończy rysowanie** | [K] §2.12 | po takcie rozkaz z `[E+0x45AC]` jest kończony (`vtbl[3](0,1)`) i pole zerowane — rysowanie już nic nie kończy; kamera lokalna dojeżdża sama (§4.2) | 11c |
| 7 | **Kolejność dróg według prostokąta widoku** | [K] §2.11 | hak `0x005532A0` podaje prostokąt z `+0x10 = 0`: wszystkie zlecenia klasy 3, kolejność zgłoszeń | 10b |
| 8 | Wątek drogi: wynik zależy od szybkości procesora; start wątku po wczytaniu zleca zadanie poza hakiem | [K] §2.11 | hak `0x005532A0`: czekaj przed oryginałem (stan ≠ 2, 4) i po nim; to samo czekanie na wejściu potoku taktu i po wczytaniu (limit 5 s + log) | 10b |
| 9 | Najechanie liczone w rysowaniu zapisuje pola elementu | [K]; związek z rozjazdem cam [N] | pola ulotne: migawka po takcie, przywrócenie przed fazą poleceń; przy poleceniu najechanie według id z polecenia | 11b |
| 10 | Strefa `[E+0xC8]` i reszta zbioru F zmieniane w rysowaniu | [K] | F na gracza; kopia robocza między taktami | 31a |
| 11 | Testy trafienia po liście rysowania `E+0x48FC` | [N] | pomiar; plan B §4.4 | 30a, 11b |
| 12 | Zanik podświetlenia `+0x480..+0x48C` | [Z] | poza haszem | 10b |
| 13 | Flagi ruchu `+0x70/+0x71` zerowane w rysowaniu; rysowanie sortuje listę `E+0x49D8` według głębi | [K] | w haszu / w zrzutach różnic (kolejność `E+0x49D8`, `[S+0x1C4]`); `Tick` chodzi po `E+0x48D8` sortowanej po id | 11a |
| 14 | Logika czyta listę zaznaczonych | [K] | w takcie lista = suma w kolejności: numer gracza, potem kolejność zaznaczania; na końcu „niczyje” | 31a |
| 15 | Logika wysyła zdarzenia przez tłumacza | [K] §2.13 | tłumacz świata i pola F neutralne w takcie | 10a, 31a |
| 16 | Pozostałe odczyty kamery, viewportu, zoomu, tłumacza w takcie | [N] | **pułapki sprzętowe** (§4.3): lista odczytów pusta poza zneutralizowanymi | 30a, 11a |
| 17 | Słowo sterujące x87 | [N] | wartość kanoniczna = zmierzona w czystej grze z `Renderer=1` (oczekiwana `0x027F`); wymuszana na wejściu faz; uzgodnienie wymaga `Renderer=1` | 10b |
| 18 | Instrukcje przestępne x87 na różnych procesorach | [N] | G1a (tabela), G1 (powtórka); plan B §4.6 | 03, 14, 15 |
| 19 | Kolejność według wskaźników, niezainicjowana pamięć | [N]; s4 [Z] | długie testy z różnymi kamerami; G1 | 11a, 33 |
| 20 | Logika czekająca na dźwięk | [N] | pomiar: scena z mową w czasie rzeczywistym, przyspieszona, bez dźwięku | 30b, 12 |
| 21 | Ustawienia moda i gry | §4.5 | uzgodnienie + testy niezależności | 11a, 21c |
| 22 | Różne pliki gry, inny język | — | uzgodnienie (§4.7) | 21c |
| 23 | Okna z wyborem | [N] | wynik od właściwego gracza; do tego czasu resync | 40, 42 |
| 24 | Interfejs woła symulację z pominięciem zdarzeń (ekwipunek, panele, obóz) | [N] | **bariera zapisu** na haszu pełnym; każde naruszenie = nowy rodzaj polecenia albo blokada | 12, 30b, 30c |
| 25 | Polecenia testowe harnessu zmieniają grę lokalnie | [K] | w testach co-op tylko przez `co …` | §9 |
| 26 | Zegar w logice | [Z] zero odczytów | tryb przyspieszony to potwierdza | — |

### 4.2 Kamera sesji (WP-11c)
Wersja pierwsza — przyjęta: **rozkaz kamery kończy się w takcie, w którym został wydany.** Etap „po takcie” potoku
kończy czekający rozkaz i zeruje `[E+0x45AC]`; cel kamery i zoomu zostaje ustawiony, więc lokalna kamera dojeżdża
wizualnie krokami `0x004CDFC0` z rysowania, ale nic od tego nie zależy. Skutek dla gracza: przerywniki nie czekają
na przelot kamery („przeskakują”). Hak `0x004CDFC0` potrzebny tylko wtedy, gdy pomiar pokaże, że funkcja z rysowania
zmienia pola czytane przez takt (`[E+0xD8]`, `[E+0x4719]` — WP-30a Q13). Wersja pełna (krok kamery sesji raz na
takt na kanonicznym viewporcie) — tylko jeśli tempo przerywników okaże się ważne.

### 4.3 Hasz, pułapki, bariera, resync
- **Hasz lekki** (co takt, po `Tick`): jak w sondzie — pola `Serialize` elementów i ludzi bez wskaźników i zaniku,
  pozycja, kierunek, animacja, `holdrand`, liczniki tworzenia, wynik `Tick`, plus tabela blokad. 64 bity.
- **Hasz pełny**: przejście `RHEngine::Serialize` w trybie zapisu z hakiem na `0x005F52B0`, który liczy zamiast pisać
  i pomija bloki ze wskaźnikami oraz pola LOKALNE zapisywane do pliku (kamera, zoom, §2.2). Używany jako H0 przy
  każdym SYNC, w barierze i na końcu długich testów; okresowo w sesji, jeśli koszt pozwoli ([N], WP-12).
- **Pułapki sprzętowe** (tylko test): rejestry DR0–DR3 wątku gry i procedura wektorowa łapią odczyty wskazanych pól
  w czasie `o_EngineTick` i zapisują adresy czytające. Cztery pola po najwyżej 4 bajty naraz, więc lista
  (`E+0x4728`, `+0x4738`, `+0x475C`, `+0x4790/1`, `+0x48C0`, bajty żywego tłumacza, `[E+0xD8]`…) idzie w kilku
  powtórkach tego samego nagrania. Kryterium A1.6.
- **Bariera zapisu**: hasz na końcu taktu T i przed fazą poleceń T+1 muszą być równe; w teście hasz także po każdym
  zdarzeniu wejścia, żeby wskazać winne.
- **Rozjazd**: każda ramka niesie hasz ostatniego taktu; gospodarz trzyma pierścień 512 haszy. Różnica → pierścień
  klienta (pierwszy różny takt), zrzut elementów u obu we wspólnym przyszłym takcie, SYNC ze świeżego zapisu.
  Limit 3 resync na minutę, potem pauza z komunikatem.
- Formaty plików haszu i zrzutów — te z sondy; `tools\coop_compare.py` porównuje dwie instancje jak nagranie z powtórką.

### 4.4 Plan B dla celu pod kursorem
Jeśli wykonanie z blokiem widoku nadawcy nie daje tych samych trafień na maszynie z inną kamerą (pozycja 11):
nadawca woła sam test trafienia (funkcja „element w punkcie” z WP-30a Q2) i wysyła id; przy wykonaniu funkcja zwraca
ten element. Tylko dla rodzajów zdarzeń, dla których pomiar pokazał różnicę.

### 4.5 Ustawienia i funkcje moda a symulacja (ze źródeł)
| Ustawienie / moduł | Czego dotyka | Postępowanie |
|---|---|---|
| `Renderer` | 0 = wrapper GOG (Direct3D 9): możliwa zmiana precyzji x87 | uzgodnienie wymaga `Renderer=1`; słowo x87 wymuszane |
| `Width`/`Height`, `HDView`, `FullHeightView` (`widescreen_patch.cpp`) | viewport, zoom startowy, przycinanie stożków | LOKALNE; A1.2 c, j |
| `SmoothZoom`, `ZoomStep`, `ZoomMax` (`view_zoom.cpp`) | hak `ScreenToWorld`, zoom silnika; bez „lupy” natywna animacja zoomu (poz. 5) | LOKALNE; A1.2 h w obu konfiguracjach |
| `UIScale`, `MapPosition`, `MapDragCamera`, `MapScale`, `MenuZoom` (`ui_scale.cpp`) | mapowanie wskaźnika, ślad gestu (`0x00546A68`) | pozycje wskaźnika w poleceniu są w pikselach nadawcy; ślad powstaje w tłumaczu gracza na każdej maszynie tak samo |
| `VSync`, `FramesPerTick`, `SmoothCameraScroll`, `SmoothCursor` (`timing.cpp`) | liczba `RenderFrame` na takt | [Z] nie zmienia logiki (s5 nx) — poza kamerą skryptową (poz. 6) |
| `SmoothMotion` (`motion_smooth.cpp`) | pozycje pośrednie na czas rysowania | przywrócone przed fazą poleceń; sortowanie `E+0x49D8` w zrzutach |
| `EdgeScrollSpeed` | prędkość kamery | LOKALNE |
| `HearingRangePercent`, `BufferMs`, dźwięk wyłączony w opcjach | które dźwięki grają | zapora RNG; poz. 20 |
| `HD*`, `SmoothSprites`, `MinimapHD` (`ddm\*`) | rysowanie | [Z] klatki pośrednie: zero `rand()` |
| `OptimizeFogOfWar`, `UseSSE2Blit`, `ThreadOptimization` | kopiowanie pamięci, pomiar procesora (wynik tylko w konsoli i opcjach [K]) | bez wpływu |
| `QuickSaveKey`, `MouseReportRateHz`, `MouseSensitivity` (`input_fix.cpp`) | wejście lokalne | bez wpływu |
| `save_thumbs.cpp` | rysuje świat przy zapisie | tylko u zapisującego; pola ulotne |
| `test_harness.cpp` | `win`, `ambiance`, `pause`, zoom silnika | poz. 25 |

### 4.6 Jeśli tabele x87 się różnią (plan B dla poz. 18)
1. Tabele równe → sprawa zamknięta dla tej pary komputerów (G1 i tak potwierdza powtórką).
2. Tabele różne → nie znaczy jeszcze rozjazdu: różnica w ostatnim bicie wyniku 80-bitowego rzadko przeżywa
   zaokrąglenie do `float`, w którym gra trzyma pozycje. G1 z długimi nagraniami (3 × 10 000 taktów) mierzy, czy
   i jak często; rzadkie różnice naprawia resync.
3. Rozjazdy częste → WP-15: własne funkcje programowe zamiast ~12 instrukcji w kodzie gry i funkcji CRT (napisane
   w projekcie, zwykła arytmetyka IEEE — ten sam wynik wszędzie), zakładane tylko w procesie co-op. Planowany od
   razu po wyniku tabel, żeby nie czekać do G1.

### 4.7 Uzgodnienie
Po uwierzytelnieniu (§3.7) `HELLO`: wersja protokołu, identyfikator budowy DLL, `Game.exe` (rozmiar, znacznik czasu
PE, hasz pliku bez bajtu `0x116`, wynik `GameExeSupported`), **identyfikator języka** i zestawienie danych:
posortowana lista (ścieżka, rozmiar) plików `DATA\` bez `Savegame*` oraz `<język>\Data\**`, plus hasz treści plików
logiki (`Levels\**\*.rhm`, `*.scb`, `*.rhp`, `Characters\*.rhs`, `Animations\**\*.rhs`, `Configuration\*`,
`robinhood.dic`, `<język>\Data\Text\**`); `.bks`, mapy, dźwięki, filmy — rozmiar. Dokładna lista: WP-21c. Do tego
słowo x87, model procesora, obraz INI (do logów). Twarde warunki: protokół, budowa DLL, `Game.exe`, zestawienie,
język, `Renderer=1`. `WELCOME` (numer gracza, D, żeton powrotu) albo `REJECT` z powodem po polsku.

---

## 5. Przebieg sesji

### 5.1 Włączenie, otwarcie sesji, dołączenie
- `SherwoodFix.ini`, sekcja `[Coop]` (dodatek C); w testach zmienne środowiska. Gra w trybie co-op startuje ze skrótu
  z paczki (bez uprawnień administratora).
- **Gospodarz**: uruchamia grę, wchodzi do gry jak zwykle, w panelu F10 wybiera „KOOPERACJA → OTWÓRZ SESJĘ” —
  dopiero wtedy mod nasłuchuje. Podaje partnerowi adres, port i hasło.
- **Klient**: adres i hasło w INI albo w panelu ([WKLEJ ADRES] ze schowka); „DOŁĄCZ”. Po uzgodnieniu czeka w menu
  głównym z napisem; niczego nie klika — SYNC wczytuje stan sam.
- Przed stroną panelu (testy do M4): `co host`, `co join`.

### 5.2 Start misji i każde wczytanie u gospodarza
Gospodarz po prostu gra. Hak `0x00511340`:
- odczyt zakończony powodzeniem („Graj!”, „Wczytaj”, szybki odczyt, „Powtórz misję”) → SYNC z tym plikiem;
- zapis `Restart` na starcie `Run`, gdy nie czeka inne wczytanie → gospodarz dostaje stan 7 z tym plikiem → SYNC.
Po `SYNC_GO` odprawa otwiera się u wszystkich w tym samym takcie (logika) i każdy zamyka swoją.

### 5.3 Blokady zaznaczenia
- **Tabela blokad** = zaznaczenia graczy: bohater jest trzymany przez gracza p, gdy jest w zaznaczeniu(p). Stan
  wspólny (w haszu, w `SYNC_GO`).
- **Zaznaczenie** (portret, klawisze 1–5, klik, ramka, „zaznacz wszystkich”) to polecenie wykonywane w takcie. Hak
  `0x004C7F50` w kontekście polecenia gracza p zwraca fałsz dla bohatera trzymanego przez innego gracza — ramka
  i „wszyscy” po prostu go pomijają. Bohater wolny albo „niczyj” przechodzi do p.
- **Odznaczenie** (kod 18, klik w pusty teren według reguł gry, zaznaczenie kogoś innego bez dodawania) zwalnia.
- **Remis**: dwaj gracze zaznaczają tego samego bohatera w tym samym takcie → wygrywa ten, czyje polecenia w tym
  takcie idą pierwsze; kolejność graczy rotuje co takt (pierwszy = `T mod n`), więc nikt nie ma stałej przewagi,
  a wynik jest ten sam na wszystkich maszynach.
- **Polecenia o bohaterze, którego gracz już nie trzyma**: kliknięcia działają na zaznaczenie(p) z chwili wykonania,
  więc nie dotyczą utraconego bohatera. Zdarzenia z bohaterem jako podmiotem (kody 20, 22, 23, 32/33 i inne z
  tabeli WP-30a Q4) są porzucane, gdy bohater nie jest w zaznaczeniu(p) — tak samo wszędzie, z licznikiem w logu.
- **Zmiany listy przez logikę** (kod 18 z walki i `Tick`, skrypty): po takcie lista jest czytana; bohater, który z
  niej zniknął, jest zwalniany; bohater dodany przez logikę jest „niczyj” — zostaje na liście w takcie (skrypty go
  widzą), a przejąć może go każdy.
- **Rozłączenie**: polecenie sesji `DROP_PLAYER(p)` zwalnia wszystkich jego bohaterów.
- **Cel akcji**: bohater trzymany przez kogoś może być celem cudzej akcji (leczenie, podanie przedmiotu) — blokada
  dotyczy zaznaczania i rozkazów (założenie do potwierdzenia, §12).
- Na ekranie: własne zaznaczenie jak w grze; bohater trzymany przez innego gracza ma znacznik z jego nazwą
  (po G2); żywy tłumacz stosuje ten sam filtr, więc klawisz zajętego bohatera od razu nic nie robi.

### 5.4 Kamera
Każdy ma swoją. Zoom nie zatrzymuje świata; kamera skryptowa nie wstrzymuje skryptów (§4.2), ale jej cel jest
ustawiany u wszystkich — lokalna kamera tam pojedzie. Ruch kamery wywołany poleceniem zdalnego gracza jest cofany
(§3.3). Po resync kamera zostaje tam, gdzie była (§3.5). Gdyby logika wodziła kamerą za zaznaczonymi (suma) — do
obserwacji w M3.

### 5.5 Okna modalne, menu Esc
- Okno zatrzymuje pętlę u jednego gracza; reszta staje po najwyżej D taktach, rysuje dalej, widzi „czeka: <gracz>”.
- Okna otwierane przez logikę (odprawa, rozmowa, komunikat `[pGame+0x29A8]`) otwierają się u wszystkich w tym samym
  takcie; każdy zamyka swoje.
- Okna z wyborem: otwarte poleceniem gracza p — decyduje gracz p; otwarte przez logikę albo dotyczące przebiegu
  misji („opuścić poziom?”, start misji) — decyduje gospodarz. Siatka bezpieczeństwa od pierwszej wersji: inny wybór
  = rozjazd = resync. Obsługa wprost (`MODAL_RESULT`) dla okien z listy WP-30a Q15 / WP-30b Q7.
- Panel F10 nie zatrzymuje gry.

| Akcja | Gospodarz | Klient |
|---|---|---|
| Zapisz, szybki zapis | działa; zapis nie zmienia generatora | zablokowane w haku `0x00511340` (zapis nie z modułu co-op) — także zapis z menu pauzy, który wykonuje się wewnątrz `0x00512310` |
| Wczytaj, szybki odczyt, Powtórz misję | działa → SYNC | zablokowane (hak `0x00512EB0`, wynik menu pauzy) |
| Start misji z obozu, zakończenie misji | działa | zablokowane („czeka na gospodarza”) |
| Wyjdź | kończy sesję (`BYE`) | opuszcza sesję; jego bohaterowie wolni |
| Opcje, klawisze | lokalne | lokalne |

### 5.6 Utrata fokusu
`GameWndProcHook` przy `WM_ACTIVATEAPP(FALSE)` woła oryginał (zwalnia DirectInput, pauzuje dźwięk), po czym przywraca
flagę aktywności `[0x006A6D27] = 1`. Dopóki okno nie jest na wierzchu: `SetCursorPos` / `ClipCursor` / `ShowCursor`
gry są połykane (pętla misji centruje wskaźnik co przebieg, `0x0050F98E`), a ponawianie `Acquire` jest wstrzymane.
Gracz bez fokusu wysyła puste ramki. Kryterium A4.4: klawisze wpisywane w innym oknie nie trafiają do gry.

### 5.7 Koniec misji
- **Kończy gospodarz.** Gdy bohaterowie są w punktach wyjścia, gra pyta o opuszczenie poziomu; w co-op pytanie
  widzi i zatwierdza tylko gospodarz, a jego odpowiedź jest poleceniem wykonywanym u wszystkich. Jak gra wykrywa
  „wszyscy w punktach wyjścia” i skąd otwiera pytanie: [N] → WP-30c Q22; do czasu obsługi wprost działa siatka
  (resync) i blokada pytania u klientów.
- `Tick` zwraca 1/2/3 w tym samym takcie u wszystkich. Gospodarz idzie dalej jak w grze jednoosobowej. U klienta
  hak zwraca 0, bramka zamknięta, nakładka „misja zakończona — czekam na gospodarza”; następny SYNC przynosi zapis
  innego poziomu → `Run` zwraca 7 → `WinMain` przeładowuje poziom (droga gry [K]).
- Porażka: gospodarz wybiera powtórkę albo wczytanie (SYNC), albo wyjście.

### 5.8 Obóz
**Do M6 (przejściowo):** obóz tylko u gospodarza; klienci widzą ostatnią klatkę z nakładką „gospodarz w obozie”.

**Pełna wersja — obóz wspólny:**
- Wejście gospodarza do obozu = SYNC z zapisu obozu (zapis na żądanie albo wczytany „Continue”/„Sherwood”); obóz
  jest zwykłym poziomem w lockstepie z tymi samymi blokadami.
- **Wybór bohaterów**: każdy zaznacza bohaterów jak w grze. Drużyna to to, co gra liczy z zaznaczenia i paneli HUD
  (§2.14) — w co-op **suma zaznaczeń wszystkich graczy**: w obozie słuchacz RHGame wykonuje zdarzenia zaznaczenia
  każdego gracza na każdej maszynie (panele = cała drużyna, wszyscy ją widzą), a sprawdzenia „czy drużyna jest
  poprawna” (`0x00514970`, limit `[misja+0x72]`) i start biegną na sumie.
- **„Skierować do punktu wyjścia”** odwzorowujemy na mechanikę gry: zielona ikona „Wybierz drużynę” (dodaje
  zaznaczonych) i przycisk „Wyślij wybranych bohaterów”. Ikona u każdego gracza dodaje jego zaznaczonych; przycisk
  wysłania i pytanie „Chcesz rozpocząć wybraną misję?” — tylko gospodarz. Czy bohaterowie fizycznie idą do wyjścia
  i co dokładnie robi ikona: WP-30c Q17, Q20.
- **Wybór misji** na mapie kampanii — gospodarz.
- **Akcje interfejsu obozu**: te, które są zdarzeniami przez tłumacza (zaznaczenie, kat. 0 kod 41), są poleceniami
  bez dodatkowej pracy. Te, które wołają postacie albo kampanię bezpośrednio z okien (bariera je wykryje; lista z
  WP-30c Q17–Q21), dostają własny rodzaj polecenia `CAMP_ACTION(id akcji, argumenty)` wykonywany tym samym uchwytem
  na każdej maszynie, z regułą „kto może” (każdy / gospodarz).
- **Start**: polecenie gospodarza (kod 41 → stan 4) wykonuje się u wszystkich; zmiana poziomu kończy epokę. Klienci
  nie przechodzą sami — czekają na SYNC z `Restart` nowej misji (jedna droga, jak przy końcu misji).
- Postęp kampanii jest w pliku zapisu (kampania serializowana w `0x00511340`) — klient dostaje go z każdym SYNC.
  [N] czy czegoś brakuje (trudność, profil) → WP-13.

### 5.9 Rozjazd, rozłączenie
- Rozjazd: §4.3. Nakładka „synchronizacja…”.
- Brak danych od gracza przez 5 s: bramka zamknięta, nakładka. Klient ponawia połączenie co 2 s (hasło + żeton);
  po powrocie uzgodnienie i SYNC. Gospodarz może wybrać „graj dalej” — `DROP_PLAYER`, bohaterowie wolni.
- Utrata gospodarza: klient czeka albo wychodzi do menu; ostatni stan zostaje w jego katalogu co-op.

---

## 6. Testy

### 6.1 Laboratorium: instancje na jednym PC
- **Lustra** `coopmirror\A`, `B` (dalsze `C`, `D` do próby czterech graczy) w katalogu projektu, nieśledzone, ~1,0 GB
  każde: pliki gry z katalogu głównego, `DATA\` bez `Savegame`, **`1045\`** (teksty, mowa, przerywniki — 244 MB),
  `DATA\Savegame` z zestawu, `winmm.dll` z budowy toru G, własny INI. Bez `hd\`, `backups\`, `src\`, `tools\`.
- **`tools\coop_lab.ps1 -Setup`** kopiuje `DATA\` i `1045\` osobnymi wywołaniami z jawną listą — **bez `/MIR` ani
  `/PURGE` na korzeniu lustra i bez żadnych dowiązań** (pomiar audytu [Z]: `robocopy /MIR` przy dowiązaniu skasował
  pliki celu). Sprawdza wolne miejsce.
- **Start**: `Start-Process -WorkingDirectory <lustro>` — obowiązkowo (§2.5). Zmienne: `__COMPAT_LAYER=RunAsInvoker…`,
  `SHERWOODFIX_TEST=1`, `SHERWOODFIX_LAB=<nazwa>`, `SHERWOODFIX_INI`, `SHERWOODFIX_COOP…`. Koniec po PID.
- **Zmiany w DLL tylko dla testów** (tryb testowy, poza opcją co-op; WP-01a):
  1. **strażnik katalogu**: przy `SHERWOODFIX_LAB` katalog bieżący musi być katalogiem EXE — inaczej wpis w logu
     i `TerminateProcess`;
  2. **tytuł okna** z dopiskiem (nowy hak IAT `SetWindowTextA`) — bez tego `FindWindowA` gry kończy drugą instancję
     i nie pozwala graczowi uruchomić własnej gry;
  3. **zdarzenia bez nazwy**: hak IAT `CreateEventA` podmienia nazwę na `NULL` w każdym wywołaniu, instalowany w
     `DllMain` (wątek wejścia startuje później) — we wszystkich trybach testowych, bo dotyczy też dzisiejszych testów
     obok gry gracza;
  4. **`SHERWOODFIX_HDROOT`**: folder `hd\` projektu tylko do odczytu, kolektory `hd\work` wyłączone;
  5. **strażnik „gracz ma pierwszeństwo”**: wątek instancji laboratorium co 2 s szuka widocznego okna innego
     `Game.exe` i kończy własny proces (skrypt-nadzorca nie przeżyłby limitu czasu narzędzia);
  6. **`SHERWOODFIX_NOPRESENT`** (§3.4);
  7. **dziennik pełnych ścieżek**: przy `SHERWOODFIX_LAB` hak `CreateFileA` w `diag.cpp` zapisuje do logu pełną
     ścieżkę pierwszego otwarcia `.bks`, plików `Savegame`, `Campaign.bck` i folderu języka (dowód do A0.2).
- `tools\hctl.ps1` dostaje `-Root` (domyślnie katalog projektu).
- **Zestawy stanu** (`coopmirror\fixtures\`): F1 punkt „Kontynuuj” w Lincoln z 2026-11-19 (jeden bohater), F2 misja
  z co najmniej trzema bohaterami, F3 obóz (`backups\savegame_camp_test_2026-11-17`). F2 powstaje w WP-01b — jest
  potrzebny już w M1.
- **Scenariusze niezależne od rozdzielczości**: polecenia `co wclick X Y` (klik w punkt świata), klawisze bohaterów,
  `co wander`; współrzędne ekranu z `coop_run.ps1` (2560×1440) nie pasują do INI luster.
- INI luster: 1280×720, bez HD, `VSync=0`, bez klatek pośrednich; osobne przebiegi w konfiguracji gracza (2560×1440,
  HD przez `SHERWOODFIX_HDROOT`) i mieszanej są częścią kryteriów.
- Dźwięk i wskaźnik: `tools\audio_check.ps1 -ProcessId` → „no audio session”; `desktopBlocked=` w `stat`.
- **Tempo**: skrypt mierzy takty/s na starcie; poniżej progu wynik to „odłożony”, nie FAIL.
- **Werdykt**: `coop_lab.ps1 -Verdict` → `tools\coop_compare.py` na plikach haszu instancji: `PASS` / `FAIL takt N`.
- Sieć w laboratorium: tylko `127.0.0.1` (bez pytania Zapory na ekranie gracza).

### 6.2 Testy bez gry
`tools\cooptest\net\`, `tools\cooptest\lockstep\`, `tools\cooptest\x87\` — programy konsolowe x86 z własnym CMake
(ścieżka `cmake` jak w `tools\deploy.ps1`), budowane w `tools\out\coop\ut_<pakiet>`. Nasłuch tylko na `127.0.0.1`.
Sieć: opóźnienie, drganie, zerwania, błędne hasło, limity prób, za długie i błędne komunikaty, cztery połączenia.
Lockstep: sztuczna symulacja, 2–4 graczy, kolejność rotowana, okno ramek.

### 6.3 Polecenia testowe `co …`
`co stat` · `co rec` / `co play` · `co wclick X Y` · `co cam X Y` / `co wander on|off` · `co zoom` · `co stall MS`
(postój między taktami) · `co save` / `co load` · `co host` / `co join` · `co sync` · `co lag MS DRGANIE` ·
`co freeze MS` · `co corrupt` · `co barrier on|off` · `co deephash` · `co trap POLE…` · `co dump` · `co cheat win`.

### 6.4 Komputer partnera: tabela x87 (G1a) i powtórka (G1)
- **G1a — od razu**: `x87table.exe` (jeden plik, bez gry, minuta): ustawia słowo sterujące jak gra, liczy `fsin`,
  `fcos`, `fptan`, `fpatan`, `fyl2x`, `f2xm1`, `fscale`, `fprem` dla miliona stałych argumentów z zakresów używanych
  w grze i wartości brzegowych, zapisuje skróty wyników 80-bitowych oraz po zaokrągleniu do `double` i `float`,
  model procesora. Użytkownik i partner uruchamiają, partner odsyła plik tekstowy. Różnica → §4.6.
- **G1 — po G0**: zestaw `SherwoodCoopKit` (ZIP): testowy `winmm.dll`, INI 1280×720, katalog zapisów F1 przez
  `SaveRoot`, nagrania N1–N3, skrypt jednym kliknięciem (bez UAC, tryb ukryty, wczytanie bez menu, powtórki w trybie
  przyspieszonym, zebranie haszy, logu, modelu procesora, zestawienia plików, informacji, gdzie system zapisał pliki;
  przywrócenie `winmm.dll`). Wynik: `coop_compare.py` nagranie użytkownika ↔ powtórka partnera.

### 6.5 Sesje przez internet (G2, G3)
Użytkownik: (1) reguła zapory i ewentualne przekierowanie portu według instrukcji; sprawdzenie portu z zewnątrz
razem z partnerem („DOŁĄCZ” pokazuje, na czym stanęło); (2) obaj rozpakowują paczkę testową i startują ze skrótu;
(3) gospodarz otwiera sesję, podaje adres i hasło; (4) ~30 minut według listy (zaznaczanie tych samych bohaterów
naraz, przejmowanie po odznaczeniu, walka, przedmioty, okna, zapis, wczytanie, Alt+Tab, wyjście i powrót partnera;
w G3 także obóz, start i zakończenie misji); (5) obaj uruchamiają `coop_collect`.
Zbierane: `SherwoodFix.log`, `coop\session_<data>_<rola>\` (pierścień haszy, statystyki sieci z histogramem czekania,
dziennik poleceń, zrzuty przy rozjeździe, odrzucone próby połączeń), INI bez hasła, model procesora.
Instrukcja: `docs\COOP_TEST_PL.md`.

---

## 7. Kamienie milowe, kryteria, bramki

Progi oznaczone (*) są wstępne — do korekty po pierwszym pomiarze, zmiana odnotowana w tym pliku.

**M0 — laboratorium, rusztowanie, rozpoznanie**
- A0.1 Dwie budowy: bez opcji (`SHERWOODFIX_COOP=OFF`) i z opcją przy `Enabled=0`. W obu: brak haków co-op w logu,
  `coop_lab.ps1 -Smoke` (F1, 500 taktów) bez błędów. Dowód „bez zmian”: nagranie sondy na DLL 1.3.8 i powtórka na
  każdej z dwóch budów — hasz i ciąg losowań równe przez ≥ 1 500 taktów. Pełne `hsoak.ps1` w katalogu gry robi sesja
  główna przed wgraniem czegokolwiek graczowi.
- A0.2 Dwie ukryte instancje z luster grają F1 po 2 000 taktów. Sprawdzone: instancja uruchomiona z cudzym
  katalogiem roboczym kończy się z wpisem w logu; pełne ścieżki otwartych plików (`.bks`, `Savegame`, `Campaign.bck`,
  `1045\`) leżą w lustrze; skróty `DATA\Savegame`, `Campaign.bck`, `SherwoodFix.ini`, `SherwoodFix.log` gracza przed
  i po — równe; `stat` pokazuje trzy zdarzenia bez nazwy; `FindWindow` z tytułem gry zwraca 0; obie „no audio
  session”; brak `File open FAILED`.
- A0.3 Wzajemny wpływ: nagranie sondy na lustrze A w pojedynkę i powtórka przy działającej misji na B — zgodne przez
  ≥ 1 500 taktów. Pierwszeństwo gracza: atrapa okna (poza ekranem) kończy instancje w ≤ 5 s.
- A0.4 Transport bez gry: 100 000 komunikatów z opóźnieniem 80 ± 30 ms w kolejności; plik 1 MB; zerwanie i powrót
  z żetonem; błędne hasło odrzucone przed parsowaniem; limity prób; komunikaty błędne i za długie zrywają
  połączenie bez awarii; cztery połączenia.
- **G1a** tabela x87 z komputera użytkownika i partnera porównana; przy różnicy WP-15 trafia do planu fal.

**M1 — determinizm na jednym PC**
- A1.1 Nagranie N1 (F1 przez moduł co-op: zaznaczenie, marsz, walka, **dwa gesty miecza**; 3 000 taktów): trzy
  powtórki z identycznym haszem lekkim i ciągiem losowań; także przy takcie 5 ms i zajętym procesorze.
- A1.2 Powtórki w wariantach, po trzy przebiegi, zero rozjazdów: (a) kamera gdzie indziej; (b) kamera i kursor
  losowo; (c) 1280×720 kontra 2560×1440 HD; (d) klatki pośrednie i VSync wł./wył.; (e) takt 5 ms; (f) dźwięk
  wyłączony; (g) procesor zajęty, niski priorytet; **(h) zoom w tę i z powrotem co ~200 taktów — animacja natywna
  (1280×720) i „lupa” (2560, HD); (i) nagranie N2 od samego startu misji (wczytanie `Restart`, odprawa, przelot
  kamery) z losowymi postojami 0,5–5 s między taktami; (j) nagranie N3 na F2: trzech bohaterów wysłanych naraz
  w różne strony, kamera powtórki w innym rogu mapy i w innej rozdzielczości.**
- A1.3 Bariera zapisu: 3 000 taktów z użyciem interfejsu (portrety, ekwipunek, mapa, menu Esc, F10) — zero naruszeń
  albo każde opisane i obsłużone.
- A1.4 Scena z kwestią mówioną: zgodna w czasie rzeczywistym, przyspieszona i bez dźwięku.
- A1.5 Zapis w środku powtórki — także gdy wynik drogi czeka na odbiór — nie zmienia dalszych haszy; dwa przebiegi po
  wczytaniu tego samego pliku (z misji, z menu głównego bez kliknięcia, pod innym profilem) zgodne przez 2 000
  taktów; 10 wczytań z rzędu; zapisy gracza i jego „Kontynuuj” bez zmian.
- A1.6 Pułapki sprzętowe: lista odczytów pól LOKALNYCH w czasie `o_EngineTick` pusta poza miejscami
  zneutralizowanymi (w N1, N2, N3).
- **Bramka G0:** A1.1–A1.6. Jeśli A1.2 nie przejdzie po dwóch rundach poprawek — stop i decyzja użytkownika.

**G1 — komputer partnera** (po G0; w kalendarzu równolegle z M2): powtórki N1–N3 równe nagraniom użytkownika. Różne →
analiza i §4.6; dwa nieudane podejścia → stop i decyzja.

**M2 — lockstep na localhost**
- A2.1 Dwie instancje, wspólny start z F1 (równe H0), polecenia tylko u gospodarza, 2 000 taktów — hasze równe.
- A2.2 Opóźnienie 80 ± 30 ms: 5 000 taktów, zero rozjazdów; ≤ 1 % taktów spóźnionych ponad 40 ms (*); wstrzymanie
  instancji na 5 s — druga staje po ≤ D taktach i rusza.
- A2.3 Zamrożenie na 3 s: dogania w ≤ 3 s (*).
- A2.4 20 kolejnych SYNC bez błędu; w miejscu < 5 s (*), z przeładowaniem poziomu < 30 s (*); po resync kamera
  każdej instancji tam, gdzie była, zrzut `-ShotOut` bez pasów; profil gospodarza („Continue”, `Profiles`) bez zmian.
- A2.5 Walidacja: zestaw błędnych ramek z programu testowego przeciw instancji — każda zrywa połączenie, instancja
  gra dalej; inny język albo zmieniony plik danych — `REJECT` z powodem.

**M3 — dwóch grających, blokady**
- A3.1 Dwie ukryte instancje, F2, polecenia ze skryptu na obu, różne kamery i rozdzielczości: **10 000 taktów,
  identyczny hasz w każdym takcie**, hasz pełny równy na końcu. Blokady: 200 prób zaznaczenia bohatera trzymanego
  przez drugiego gracza (portret, klawisz, ramka, klik) — zero udanych; po odznaczeniu przejęcie udaje się w
  następnym takcie; 100 jednoczesnych zaznaczeń tego samego wolnego bohatera — zwycięzca ten sam na obu maszynach,
  na przemian obaj gracze; łuk, sakiewka i zmiana przedmiotu u obu naraz. Ślad kamery każdej instancji zgodny z jej
  skryptem.
- A3.2 Losowe wejście na obu („małpa”), 3 × 10 000 taktów przyspieszonych: zero rozjazdów albo każdy naprawiony;
  w tym polecenie otwierające okno.
- A3.3 A3.1 przez 2 000 taktów na F1 z klientem-widzem.
- A3.4 Cztery instancje (lustra C, D), F2, 2 000 taktów — hasze równe (projekt na 4 graczy sprawdzony choć raz).

**M4 — przebieg sesji w misji**
- A4.1 Gospodarz startuje misję (z F3 przez obóz u siebie albo ze startu kampanii): obie instancje w misji, H0
  równe, odprawa zamknięta na obu, 1 000 taktów.
- A4.2 Wczytanie, szybki odczyt, powtórka misji u gospodarza — po 5 razy; SYNC i równe hasze; próby klienta
  (zapis, wczytanie, powtórka) zablokowane.
- A4.3 Celowy rozjazd ×5: wykryty w ≤ 50 taktach, resync, 2 000 taktów równo, blokady zachowane.
- A4.4 Menu Esc u klienta 10 s; okno z logiki zamykane w różnym czasie; instancja **widoczna** traci fokus
  (prawdziwy Alt+Tab — użytkownik albo `coop_lab.ps1 -Focus`, gdy komputer bezczynny ≥ 120 s): druga gra dalej,
  wskaźnik Windows wolny, tekst pisany w innym oknie nie trafia do gry, po powrocie wejście działa.
- A4.5 Koniec misji (`co cheat win`): ten sam takt; klient czeka; następny start → SYNC.
- A4.6 Zabicie procesu klienta: komunikat w ≤ 6 s, jego bohaterowie wolni; powrót z żetonem, SYNC, 1 000 taktów.
- A4.7 Zabezpieczenia: nasłuchu nie ma, dopóki gospodarz nie otworzy sesji, i znika po komplecie; proces z
  uprawnieniami administratora odmawia; błędne hasła wyczerpują limit i zamykają nasłuch; „wrogi klient” z programu
  testowego nie wywołuje awarii ani zmiany stanu gry.
- **Bramka G2:** sesja przez internet (§6.5), misja. Zaliczona: 30 minut bez awarii, ≤ 1 resync na 10 minut, każdy
  rozjazd ze zrzutem. Niezaliczona → rundy poprawek.

**M5 — poprawki po G2.**

**M6 — obóz wspólny i kampania**
- A6.1 Obóz (F3) w dwóch instancjach: obaj zaznaczają bohaterów (blokady jak w misji), panele drużyny równe na obu,
  bariera bez naruszeń albo każde zamienione na `CAMP_ACTION`; 5 000 taktów równo.
- A6.2 Start misji: tylko polecenie gospodarza działa; drużyna = suma zaznaczeń; misja rusza u obu z równym H0.
- A6.3 Koniec misji w punktach wyjścia: pytanie tylko u gospodarza, ten sam takt końca; powrót do obozu u obu.
- A6.4 Trzy misje z rzędu z obozem; zapis u gospodarza i powrót do sesji po ponownym uruchomieniu gry obu graczy.
- **Bramka G3:** sesja przez internet z pełną pętlą obóz → misja → obóz.

**M7 — wydanie** (decyzja użytkownika, §12).

Kolejność: M0 (+G1a) → M1 → G0 → (G1 w tle) → M2 → M3 → M4 → G2 → M5 → M6 → G3 → M7. M3 nie zaczyna się przed
wynikiem G1.

---

## 8. Pakiety pracy

### 8.1 Tory i zasoby wspólne
| Zasób | Reguła |
|---|---|
| **Tor gry (G)** — budowa DLL, wgranie do luster, uruchamianie gry | **jeden pakiet naraz.** Budowa w `tools\out\coop\build` (`cmake -S src -B tools\out\coop\build -A Win32 -DSHERWOODFIX_COOP=ON -DFETCHCONTENT_SOURCE_DIR_MINHOOK=<projekt>\src\build\_deps\minhook-src`; `cmake` — ścieżka z `tools\deploy.ps1`), wgranie tylko do luster, start tylko przez `coop_lab.ps1`. |
| Katalog gry użytkownika, `src\build`, `tools\deploy.ps1`, `winmm.dll` gracza, `hd\` | tylko sesja główna. Pakiety nie dotykają; `hd\` wyłącznie do odczytu przez `SHERWOODFIX_HDROOT`. |
| **Tor kodu (K)** — bez gry | **do dwóch naraz** obok toru G (razem najwyżej 3 subagentów). Własne pliki, katalog budowy `tools\out\coop\ut_<pakiet>`, tylko programy z `tools\cooptest\`; rozpoznanie — tylko listing i własna notatka. |
| Pliki toru K a budowa DLL | plik z trwającego pakietu toru K nie jest na liście źródeł DLL ani włączany przez pliki z tej listy; dopisuje go pierwszy pakiet toru G, który go używa (WP-21a: `coop_lockstep`, WP-21b: `coop_net`). Nagłówki protokołu są rozdzielone według właściciela (§3.8). |
| Pliki wspólne: `src\CMakeLists.txt`, `dllmain.cpp`, `config.*`, `timing.cpp`, `test_harness.cpp`, `window_manager.cpp`, `diag.cpp`, `view_zoom.cpp`, `ui_scale.cpp`, `ddm\ddm_hd.cpp`, `ddm\ddm_present.cpp`, `settings_menu.cpp`, `coop.h`, `coop.cpp`, `coop_tick.*` | WP-01a (zmiany testowe), WP-00, potem wyłącznie WP-INT na zlecenie sesji głównej. |
| Haki | tabela własności §3.8; pakiet zakłada tylko swoje. |
| Skrypty zabijające `Game.exe` po nazwie; `htest.ps1` | nie używać, gdy działa laboratorium; `htest.ps1` w pracach co-op wcale. |
| Repozytorium | **subagenci nigdy nie commitują.** Sesja główna przegląda i commituje po przekazaniu (bez `Co-Authored-By`, wiadomość z pliku bez BOM). |

Każdy pakiet oddaje: kod w swoich plikach; notatkę `docs\coop\<pakiet>.md` (co zrobione, co zmierzone z nazwami
plików wyników, co nie wyszło, nowe adresy); w raporcie wynik kryteriów. Pakiety toru G dodatkowo: próbę A0.1
(obie budowy) i potwierdzenie, że pliki gracza są bez zmian.

Model: wszystkie pakiety **Fable**. Wysiłek **max** — rozpoznanie, determinizm, rdzeń lockstepu, kamera, zaznaczenie
i blokady, haki w grze; **xhigh** — skrypty, narzędzia, transport z testami w pętli zwrotnej, dokumenty.

### 8.2 Lista pakietów
| Pakiet | Tor gry | Wysiłek | Zależy od | Pliki (własność) | Haki (własność) | Oddaje / kryterium |
|---|---|---|---|---|---|---|
| **WP-01a** Laboratorium 1: katalog budowy, siedem zmian testowych w DLL (§6.1), lustra z `1045\`, start z katalogiem roboczym, stop po PID, `-Smoke`, F1 | tak | xhigh | — | `tools\coop_lab.ps1`, `tools\hctl.ps1`, `tools\testcfg\coop_*.ini`, `src\test_harness.cpp`, `src\window_manager.cpp`, `src\diag.cpp`, `src\ddm\ddm_hd.cpp`, `src\ddm\ddm_present.cpp` | IAT `CreateEventA`, IAT `SetWindowTextA` | A0.2; lustra A i B, F1 |
| **WP-01b** Laboratorium 2: F2 i F3, werdykt dwóch katalogów, wzajemny wpływ, pierwszeństwo gracza, pomiar tempa | tak | xhigh | 01a | `tools\coop_lab.ps1`, `tools\coop_compare.py`, `tools\coop_scn\*` | — | A0.3; zestawy F2, F3 |
| **WP-02** Transport TCP: uwierzytelnienie, limity prób, kawałki pliku, wiele połączeń, żeton powrotu — z testami | nie | xhigh | — | `src\coop\coop_net.*`, `src\coop\coop_proto_net.h`, `tools\cooptest\net\*` | — | A0.4 |
| **WP-03** Program tabeli x87 + krótka instrukcja dla partnera | nie | xhigh | — | `tools\cooptest\x87\*` | — | `x87table.exe`, wynik z PC użytkownika → G1a |
| **WP-30a** Rozpoznanie: wejście, tłumacz, zaznaczenie, kamera, drogi (Q1–Q5, Q11–Q16) | nie | max | — | `docs\coop\WP-30a.md` | — | odpowiedzi z adresami |
| **WP-30b** Rozpoznanie: interfejs, okna, zapis, dźwięk (Q6–Q10) | nie | max | — | `docs\coop\WP-30b.md` | — | odpowiedzi z adresami |
| **WP-30c** Rozpoznanie: obóz, start i koniec misji (Q17–Q24) | nie | max | — | `docs\coop\WP-30c.md` | — | odpowiedzi z adresami |
| **WP-00** Rusztowanie: opcja CMake, fasada z kontekstami, `coop_tick` (potok, puls), zaślepki, `[Coop]`, punkty zaczepienia, `PacerHint`, `SHERWOODFIX_TICKMS`, rozdzielnik `co …`, linia w sondzie | tak | max | 01a | pliki wspólne (§8.1), `src\coop\coop.*`, `coop_tick.*`, zaślepki, `src\coop_probe.cpp` (1 linia) | `0x004C6EF0`, `0x005E1380`; punkty fasady | A0.1 |
| **WP-10a** Rdzeń poleceń: przechwycenie na wejściu tłumacza, klasy zdarzeń, tłumacz gracza / świata / żywy, wykonanie w takcie z D, nagrywanie i powtórka | tak | max | 00, 30a | `coop_cmd.*`, `coop_proto_cmd.h`, `coop_test.*` | `0x005460C0`, `0x004DC2C0`, `0x00512580`, `0x004DEE70`*, `0x00547600`* | N1 przechodzi przez moduł co-op z D = 3 (w tym dwa gesty); dziennik wykonania powtórki równy nagraniu |
| **WP-10b** Warstwa determinizmu: zapora RNG, ziarno, `time`, słowo x87, wątek drogi i prostokąt, flagi zoomu, hasz lekki, zrzuty | tak | max | 10a | `coop_det.*`, `coop_hash.*` | `0x00642A7D`, `0x00642A70`, `0x00414AB8`, `0x005532A0` | A1.1 |
| **WP-11a** Pomiar przecieków: pułapki sprzętowe, warianty A1.2, zrzuty różnic | tak | max | 10b, 01b | `coop_trap.*`, `coop_test.*`, `docs\coop\WP-11a.md` | DR0–DR3 + procedura wektorowa (test) | lista pól i miejsc czytających |
| **WP-11b** Pola ulotne, blok widoku, najechanie z polecenia | tak | max | 11a | `coop_det.*`, `coop_view.*` | — | A1.2 a–g, j |
| **WP-11c** Kamera sesji: rozkazy kamery kończone w takcie; kamera lokalna po wczytaniu | tak | max | 11b | `coop_cam.*` | `0x004CDFC0` (jeśli potrzebny) | A1.2 h, i; A1.6 |
| **WP-12** Bariera zapisu, hasz pełny, scena z mową | tak | max | 11c, 30b | `coop_barrier.*`, `coop_hash.*`, `tools\coop_compare.py` | hak `0x005F52B0` (na czas haszu) | A1.3, A1.4 |
| **WP-13** Wczytanie bez menu, katalog zapisów, blokada kopii na „Continue” | tak | max | 10b, 30b | `coop_sync.*`, `coop_saveroot.*` | `0x00511340`, `0x0050F1A0`, 6 operandów, `0x0052E1B0` | A1.5 |
| **WP-14** Zestaw dla partnera (G1) | skrypty: nie; nagrania: tak, krótko | xhigh | 11c, 13 | `tools\coop_kit.ps1`, `tools\coop_kit\*` | — | próba zestawu na czystym lustrze; ZIP |
| **WP-15** (warunkowy) Zamienniki funkcji przestępnych | tak | max | G1a / G1 | `src\coop\coop_fmath.*` | ~12 miejsc w kodzie gry + funkcje CRT | ponowne G1 |
| **WP-20** Rdzeń lockstep bez gry: 2–4 graczy, kolejność rotowana, okno ramek, wymiana haszy | nie | max | 02 | `coop_lockstep.*`, `coop_proto_lockstep.h`, `tools\cooptest\lockstep\*` | — | testy: kolejność, bramka, nadrabianie, zmiana D, różnica haszy |
| **WP-21a** Bramka taktu i ramki w jednej instancji (lockstep zamiast kolejki z 10a) | tak | max | 12, 13, 20 | `coop_lockstep.*`, `coop_cmd.*`, `coop_session.*` | — (etapy potoku) | gra z D = 3 przeciw sobie; powtórka równa nagraniu |
| **WP-21b** Dwie instancje: uzgodnienie, przekazywanie ramek, polecenia gospodarza u klienta | tak | max | 21a, 02 | `coop_session.*`, `coop_net.*`, `coop_cmd.*` | — | A2.1 (wspólny start ręcznie przez `co load`) |
| **WP-21c** Walidacja poleceń, zestawienie danych z językiem, narzędzia `co lag`, `co freeze` | tak | max | 21b | `coop_valid.*`, `coop_session.*`, `tools\cooptest\net\*` (błędne ramki) | — | A2.2, A2.3, A2.5 |
| **WP-22** SYNC: przesył pliku, epoki, READY / GO, kamera lokalna po wczytaniu | tak | max | 21c | `coop_sync.*`, `coop_session.*` | — | A2.4 |
| **WP-31a** Widoki graczy: węzły zaznaczenia, F, tłumacz na gracza w dwóch instancjach, konteksty | tak | max | 22, G1, 30a (Q14) | `coop_view.*`, `coop_cmd.*` | — | dwóch grających, 2 000 taktów równo |
| **WP-31b** Kamera lokalna przy cudzych poleceniach, RHGame dla zdalnych, okno w środku polecenia, cel pod kursorem | tak | max | 31a | `coop_view.*`, `coop_cmd.*`, `coop_modal.*` (część poleceń) | — | A3.3; ślad kamery |
| **WP-32** Blokady zaznaczenia | tak | max | 31a | `coop_lock.*` | `0x004C7F50` | część A3.1 o blokadach |
| **WP-33a** Długie testy dwóch graczy: scenariusze, poprawki | tak | max | 31b, 32 | `tools\coop_scn\*`, `tools\coop_lab.ps1`, pliki poprawek wskazane w raporcie | — | A3.1 |
| **WP-33b** „Małpa”, cztery instancje, poprawki | tak | max | 33a | jak wyżej | — | A3.2, A3.4 |
| **WP-40** Tło bez fokusu, okna modalne, statusy, `coop_lab.ps1 -Focus` | tak | max | 22 | `coop_modal.*`, `tools\coop_lab.ps1` | IAT `SetCursorPos`, `ClipCursor`, `ShowCursor` | A4.4 |
| **WP-41a** Przebieg gospodarza: wykrycie wczytania, start misji, obóz przejściowy | tak | max | 22, 33a | `coop_flow.*` | `0x0050F710` | A4.1, A4.2 |
| **WP-41b** Przebieg klienta: koniec misji, blokady akcji, czekanie | tak | max | 41a | `coop_flow.*` | `0x00512310`, `0x00512CB0`, `0x00512EB0` | A4.5 |
| **WP-42** Rozjazd: pierścień, zrzuty, resync z tabelą blokad | tak | max | 22, 32 | `coop_session.*`, `coop_hash.*` | — | A4.3 |
| **WP-43** Rozłączenia, powroty, zwolnienie blokad | tak | max | 42 | `coop_session.*`, `coop_net.*` | — | A4.6 |
| **WP-44** Zabezpieczenia w sesji: nasłuch na żądanie, odmowa przy uprawnieniach administratora, „wrogi klient” | tak, krótko | max | 43 | `coop_session.*`, `tools\cooptest\net\*` | — | A4.7 |
| **WP-50** Nakładka i strona panelu: otwarcie sesji, dołączenie, stan, znaczniki | tak | xhigh | 41b | `coop_ui.*`; przez WP-INT `settings_menu.cpp`, `ddm_present.cpp` | — | §5.1 z panelu, zrzuty `-ShotOut` |
| **WP-51** Paczka testowa (skrót bez uprawnień), instrukcja (zapora, router, hasło), zbieranie logów | nie | xhigh | 44 | `tools\coop_collect.ps1`, `tools\make_coop_test.ps1`, `docs\COOP_TEST_PL.md` | — | paczka rozpakowana na lustrze działa od zera |
| **WP-70…** Rundy poprawek po G2 / G3 | tak | max | G2 | według zgłoszenia | — | powtórzenie scenariusza z logu |
| **WP-60** Obóz w lockstepie: SYNC w obozie, RHGame dla wszystkich graczy, drużyna z sumy | tak | max | G2, 30c | `coop_camp.*`, `coop_flow.*` | — | A6.1 |
| **WP-61** Akcje interfejsu obozu jako polecenia; start tylko gospodarz | tak | max | 60 | `coop_camp.*`, `coop_proto_cmd.h` | haki uchwytów wskazanych w WP-30c | A6.2 |
| **WP-62** Koniec misji w punktach wyjścia przez gospodarza; przejścia misja ↔ obóz u wszystkich | tak | max | 61 | `coop_flow.*`, `coop_camp.*` | według WP-30c Q22 | A6.3 |
| **WP-63** Kampania: trzy misje, zapis i powrót | tak | xhigh | 62 | `tools\coop_scn\*`, poprawki | — | A6.4 |
| **WP-INT** Integracja na zlecenie (zmiana pliku wspólnego) | tak | max | — | pliki wspólne | — | budowa + A0.1 |

(*) własny hak tylko wtedy, gdy adresu nie zajął `view_zoom.cpp` / `ui_scale.cpp`; inaczej punkt fasady.

### 8.3 Pytania dla pakietów rozpoznania (statycznie, każda odpowiedź z adresem i [K])
**WP-30a**
- **Q1** Pola `[E+…]` zapisywane przez słuchacza `0x004DC2C0` i funkcje akcji (`0x004CCAD0…0x004E1630`,
  `0x004DDFB0`, `0x004DE5E0`, `0x004DE290`, `0x004DE1E0`, `0x004D9330`, `0x004DE840`) i czytane przez `Tick` —
  zbiór F; punkt wyjścia: lista z `0x004C5DE0..0x004C5E29`.
- **Q2** Co buduje listę `E+0x48FC..0x4900`, czy zależy od kamery, kto ją czyta w funkcjach akcji; funkcja „element
  w punkcie”; skąd odczytać element pod kursorem z ostatniego rysowania.
- **Q3** Miejsca zmieniające listę `E+0x49F8` poza `SelectPC` i `0x004DC190` (skrypty, logika); co logika robi z
  informacją „zaznaczona”; które skrypty same zaznaczają.
- **Q4** Każdy kod kat. 0, 1, 2 w tłumaczu (tabele przed i po rozesłaniu) i w obu słuchaczach: co robi, klasa
  LOKALNE / SYMULACJA / BLOKADA, czy ma bohatera jako podmiot, jak nazwać argument-wskaźnik (kod 22, 20), zakresy
  parametrów do walidacji.
- **Q5** Czy tłumacz (`0x00545BD0..0x00547FFF`) woła silnik lub postacie inaczej niż przez słuchaczy.
- **Q11** Wątek drogi: jakie dane świata czyta `0x005547C0`; kto dopisuje zlecenia do kolejki (tylko `Tick`?);
  `0x0055373A`.
- **Q12** Wszystkie miejsca w `Tick` i jego funkcjach czytające `E+0x4728..0x4764`, `+0x4790/1`, `+0x48C0`,
  `+0x4898`, `[E+0xD0]`.
- **Q13** Krok kamery `0x004CDFC0`: pola, typy rozkazów w `0x004CA410` ustawiające `[E+0x45AC]`, `[E+0xD8]` /
  `[E+0x4719]`, gałąź `[E+0xD1]`; czy takt czyta pola, które ta funkcja zmienia z rysowania.
- **Q14** Zdarzenia wysyłane przez logikę do tłumacza (lista z §2.13): które bajty tłumacza i pola `E` czytają
  i zapisują, czego dotyczą (jeden bohater / wszyscy). **Obiekt tłumacza**: reszta konstruktora `0x00545BD0`,
  rejestracja słuchaczy (funkcja przy `0x00546039`), destruktor, wszystkie miejsca trzymające wskaźnik poza
  `[0x006C0C4C]`, `E+0x68` i ramką `Run` — czy drugi obiekt da się bezpiecznie utworzyć i podstawiać.
- **Q15** Uchwyty słuchaczy i tłumacza otwierające okno (`0x0053BB80`, `0x00545670`).
- **Q16** Argumenty `0x00547600` i czy da się ją wołać przy nadaniu (tylko dla planu B z §3.3).

**WP-30b**
- **Q6** Okna HUD (portrety `0x005D7EA0`, panele `0x005D9180`, ekwipunek): wywołania metod postaci i silnika z
  pominięciem tłumacza.
- **Q7** Klasy okien otwieranych z `Tick` i z obsługi zdarzeń (odprawa, rozmowa, koniec misji, pytanie
  `0x00545670`, komunikat `[pGame+0x29A8]`): vtable, gdzie leży wynik, czy wraca do logiki.
- **Q8** Uchwyty RHGame kat. 0 kody 9, 10, 28, 29, 33–38, 44, 46; `[tr+0x1B]`.
- **Q9** Bloki `RHEngine::Serialize 0x004C4570`: które wołania `0x005F52B0` zapisują surowe wskaźniki albo pola
  LOKALNE (do maski haszu pełnego).
- **Q10** Co z profilu (nie z zapisu) wpływa na symulację; logika pytająca o dźwięk (`0x005A88E0` przez
  `0x00450B60`).

**WP-30c**
- **Q17** Gdzie żyje drużyna misji w obozie (panele `[pGame+0x196C]`, flaga `[panel+0xCA9]`, kampania
  `[0x006C07FC]`), kto ją zapisuje; co woła ikona „Wybierz drużynę”.
- **Q18** Wybór misji na mapie kampanii: gdzie zapisany (`[kampania+0x17C]`), który uchwyt, zdarzenie czy wywołanie.
- **Q19** Start: przycisk `pGame+0x21E4` → pytanie → kat. 0 kod 41 → `0x00512A35`; co znaczy `[pGame+0x57]`; co
  sprawdza `0x00514970`; skąd `0x004560D0` / `0x00456A70` biorą skład drużyny.
- **Q20** Czy wybrani bohaterowie idą do wyjścia obozu (rozkazy, strefy) — czemu odpowiada „skierować do punktu
  wyjścia”.
- **Q21** Zajęcia w obozie (trening, wytwarzanie): zdarzenia czy wywołania bezpośrednie.
- **Q22** Koniec misji: strefy wyjścia, warunek pytania „opuścić poziom?”, kto je otwiera, uchwyt odpowiedzi.
- **Q23** Zapis w obozie (`0x0050F3D0`, kiedy), czy wczytanie w miejscu (stan 7) działa w obozie, `0x004C7C90`.
- **Q24** Co w obozie zależy od czasu rzeczywistego albo od profilu.

### 8.4 Fale (najwyżej 3 subagentów naraz: 1 w torze gry + 2 bez gry)
| Fala | Tor gry | Bez gry | Rozłączność plików |
|---|---|---|---|
| **0** | WP-01a | WP-30a; WP-03, a po nim w tym samym miejscu WP-02 | skrypty laboratorium + pięć plików `src` z listy WP-01a / notatka / `tools\cooptest\x87` / `coop_net.*`, `coop_proto_net.h`, `tools\cooptest\net` |
| **1** | WP-01b | WP-02 (jeśli trwa), WP-30b | `coop_lab.ps1`, `coop_compare.py`, `coop_scn` / jak wyżej / notatka |
| **2** | WP-00 | WP-20, WP-30c | pliki wspólne, `coop.*`, `coop_tick.*`, zaślepki / `coop_lockstep.*`, `coop_proto_lockstep.h`, `tools\cooptest\lockstep` (poza źródłami DLL) / notatka |
| **3** | WP-10a → WP-10b | WP-14 (skrypty), WP-51 (szkic instrukcji) | `coop_cmd`, `coop_proto_cmd.h`, `coop_test`, `coop_det`, `coop_hash` / `tools\coop_kit*` / `docs\COOP_TEST_PL.md`, `coop_collect` |
| **4** | WP-11a → WP-11b → WP-11c → WP-12 → WP-13 → nagrania do WP-14 | — | szeregowo |
| — | **G0**; zestaw do partnera, **G1** w tle | | |
| **5** | WP-21a → WP-21b → WP-21c → WP-22 | — | szeregowo |
| **6** | (po G1) WP-31a → WP-31b → WP-32 → WP-33a → WP-33b | — | szeregowo |
| **7** | WP-40 → WP-41a → WP-41b → WP-42 → WP-43 → WP-44 → WP-50 | WP-51 | szeregowo / paczka i instrukcja |
| — | **G2** | | |
| **8** | WP-70…; WP-60 → WP-61 → WP-62 → WP-63 | — | szeregowo |
| — | **G3**, wydanie | | |

Od fali 3 praca jest w większości szeregowa — prawie wszystko wymaga gry, a tor gry jest jeden.

---

## 9. Zasady dla wykonawców

1. **Nie wgrywaj i nie testuj, gdy działa `Game.exe` użytkownika z widocznym oknem** (`Get-Process Game`, log gracza
   `Input(5s)`). `coop_lab.ps1` odmawia startu; strażnik w DLL kończy instancje, gdy gracz uruchomi grę.
2. **Tylko lustra, tylko z własnym katalogiem roboczym** (`-WorkingDirectory <lustro>`) i `SHERWOODFIX_LAB`. Katalogu
   gry gracza, jego `winmm.dll`, INI, logu, zapisów, `Campaign.bck` i `hd\` pakiety nie dotykają.
3. **Żadnych dowiązań katalogów i żadnego `robocopy /MIR` / `/PURGE`** na korzeniu lustra; kasowanie tylko wewnątrz
   `coopmirror\` po jawnej liście.
4. **Cisza**: `tools\audio_check.ps1 -ProcessId` → „no audio session”; nigdy `SetMute`.
5. **Pliki gracza**: na końcu pakietu toru G skróty `DATA\Savegame`, `Campaign.bck`, `SherwoodFix.ini` równe tym
   sprzed pracy (`tools\save_backup.ps1 -Check` + skróty). Użycie katalogu gracza tylko za zgodą sesji głównej:
   kopia przed testem, nowa kopia, jeśli gracz grał od ostatniej, nigdy przywracania na nowsze zapisy.
6. **INI**: `htest.ps1` bez `-Ini` pisze do INI gracza — w co-op nieużywany; lustra mają własne INI; test z
   ustawieniami gracza na kopii `tools\testcfg\user_copy.ini`.
7. **Co-op wyłączony = gra bez zmian**: kod pod `#if SHERWOODFIX_COOP` i `Coop::Enabled()`; każdy pakiet toru G
   kończy próbą A0.1 na obu budowach.
8. **Sonda zostaje narzędziem testowym**, bez zmian poza linią z WP-00.
9. **Haki**: prolog i `ret N` z pliku (`tools\fninfo.py`), porównanie bajtów, przy niezgodności log i brak haka.
   Jeden adres — jeden hak — właściciel z tabeli §3.8. Haki w innych DLL tylko w `LateInit`.
10. **Kod**: C++20, x86, `/MT`, bez nowych zależności; Winsock i `BCrypt` tylko w `coop_net.*`; pamięć gry, która może
    zniknąć, przez `__try` albo `ReadProcessMemory`; z sieci do gry nie trafia nic nieprzepuszczone przez walidację.
11. **Sieć w testach**: nasłuch tylko na `127.0.0.1` (programy z `tools\cooptest\` i laboratorium).
12. **Skrypty**: funkcji PowerShell nie nazywać `H`; przywracanie w `finally`; teksty ze ścieżkami Windows przez
    Write / Edit; `cmake` — ścieżka z `tools\deploy.ps1`.
13. **Tempo**: lustra `VSync=0`, przy zablokowanym ekranie `SHERWOODFIX_NOPRESENT`; wynik poniżej progu taktów/s to
    „odłożony”.
14. **Polecenia harnessu zmieniające grę** (`win`, `ambiance`, `pause`, zoom) w testach co-op tylko przez `co …`.
15. **Nie commitować, nie wydawać, nie pobierać z sieci.** Paczka i program dla partnera wychodzą przez sesję główną.
16. **Najpierw pomiar, potem hipoteza**; niesprawdzone oznaczać [N]. Raport krótko, po polsku, ze ścieżkami
    bezwzględnymi.

---

## 10. Ryzyka i niewiadome (od największego)

| # | Ryzyko | Jak i kiedy mierzone | Plan B |
|---|---|---|---|
| R1 | Widok w symulacji: dalsze odczyty kamery, zoomu, viewportu w takcie; cudze zdarzenie wykonane przy innej kamerze (lista rysowania, najechanie) | pułapki A1.6, warianty A1.2 (M1); A3.1 (M3) | neutralizacja miejsca po miejscu; cel rozstrzygany u nadawcy (§4.4); stop na G0 |
| R2 | Różne wyniki x87 | G1a (fala 0–1), G1 | §4.6: pomiar częstości, resync, WP-15 |
| R3 | Czas rzeczywisty w logice (wątek drogi, dźwięk) | A1.1 / A1.2 e, g; A1.4 | synchronizacja; czas w taktach zamiast stanu FMOD |
| R4 | Tłumacz na gracza: drugi obiekt, podstawianie wskaźnika, ukryci słuchacze — nieznane skutki uboczne | WP-30a Q14, WP-10a (jedna instancja), WP-31a | plan B z §3.3 (przechwytywanie u słuchacza silnika) |
| R5 | Interfejs zmienia symulację z pominięciem zdarzeń — w misji (ekwipunek), a zwłaszcza w obozie | bariera A1.3, A3.2, A6.1; WP-30b, 30c | każdy przypadek jako polecenie; rzadkie — blokada + resync |
| R6 | Nasłuch z internetu: błąd w parserze albo w kodzie gry osiągalny z sieci | A0.4, A2.5, A4.7 („wrogi klient”) | §3.7; w razie wątpliwości VPN zamiast otwartego portu |
| R7 | Okna modalne z wyborem; koniec misji; przerywniki | WP-30a/b (listy), A4.4, A4.5, G2 | resync jako siatka |
| R8 | Wczytanie bez menu zawodzi (menu główne, otwarte okna, obóz) | A1.5; Q23 | klient dołącza z misji; awaryjnie jedno kliknięcie „Wczytaj” |
| R9 | Obóz wspólny: mechanika drużyny i wyjścia nieznana, okna obozu wołają grę bezpośrednio | WP-30c przed M6; A6.1 | zakres obozu etapami: najpierw wybór drużyny i start, zajęcia później |
| R10 | Zależność od wskaźników / sterty; niezainicjowana pamięć | A1.2, A3.2, G1 | poprawka punktowa; częstszy resync |
| R11 | Blokady a skrypty: suma zaznaczeń, bohaterowie „niczyi”, samouczek | Q3; M3, M6 | reguły dla wskazanych skryptów |
| R12 | Praca w tle bez fokusu (historycznie kruche miejsce) | A4.4 | utrata fokusu = wspólna pauza |
| R13 | TCP: przycięcia przy utracie pakietów; gwiazda podwaja drogę klient–klient | histogram w G2 | ENet (zgoda), większe D |
| R14 | Bez uprawnień administratora gra u partnera nie zapisze plików tam, gdzie się spodziewamy | zestaw G1 | instrukcja instalacji poza `Program Files`; `SaveRoot` w profilu użytkownika |
| R15 | Resync za długi; zapis chwilowo niemożliwy (`0x004C7C90`) | A2.4 | zapis przy najbliższej okazji; pauza z napisem |
| R16 | Uchwyty RHGame potrzebne symulacji w misji, a pomijane dla zdalnych | bariera, A3.1 | wykonywać wszędzie, odkładać pola HUD |
| R17 | Profil klienta wpływa na symulację | A1.5 | dane profilu w SYNC |
| R18 | Instancje na jednym PC wpływają na siebie w nieznany jeszcze sposób | A0.3 | osobna sesja Windows albo drugi komputer |
| R19 | Jeden tor gry = wąskie gardło kalendarza | — | drugi tor decyzją sesji głównej (własne lustra, katalog budowy, port, drzewo robocze) |

Jeśli lockstep padnie na G0 albo G1: zostaje wspólne sterowanie jedną grą przez strumień (Parsec,
`docs\COOP_PROBE.md`) — bez własnych kamer i blokad.

---

## 11. Szacunek zużycia

Miara: świeże sesje subagentów i procent tygodniowego limitu. Sonda z 2026-11-19 (ponad tysiąc kroków) kosztowała
~2–3 %; pakiet z wysiłkiem max liczę ~2,5–3,5 %, z xhigh ~1,5–2,5 %. Audyt ocenił wersję 1 jako zaniżoną — przyjmuję
jego liczby i doliczam obóz.

| Odcinek | Pakiety | Sesje | Limit tygodniowy |
|---|---|---|---|
| M0 | 01a, 01b, 02, 03, 30a, 30b, 30c, 00 | 7,5 | ~16–22 % |
| M1 + zestaw | 10a, 10b, 11a, 11b, 11c, 12, 13, 14 | 8 | ~21–28 % |
| M2 | 20, 21a, 21b, 21c, 22 | 5 | ~13–17 % |
| M3 | 31a, 31b, 32, 33a, 33b | 5 | ~13–17 % |
| M4 + paczka | 40, 41a, 41b, 42, 43, 44, 50, 51 | 8 | ~18–25 % |
| **Do G2 razem** | | **~33** | **~80–110 %** |
| M5 poprawki po G2 | 70… (3–5) | 3–5 | ~8–16 % |
| M6 obóz i kampania + poprawki po G3 | 60, 61, 62, 63, 70… | 6–8 | ~16–26 % |
| Sesja główna: zlecanie, przegląd, commity, integracje | | — | ~20–30 % |
| Zapas na R1–R5 (w tym WP-15) | | 4–7 | ~10–22 % |

Razem do pełnej wersji (po G3): **około 135–205 % tygodniowego limitu**, czyli 4–6 tygodni kalendarza przy jednym
torze gry i testach z partnerem co kilka dni. Punkty wyjścia: G1a (prawie darmo), G0 (po ~40–50 %), G1.

---

## 12. Decyzje użytkownika

**Odpowiedzi z 2026-11-29 (wpisane w plan):**
| Sprawa | Odpowiedź | Skutek w planie |
|---|---|---|
| Połączenie | „Mam publiczny adres IP.” | D3, §3.6: TCP wprost na adres gospodarza; D4, §3.7: zabezpieczenia obowiązkowe |
| Partner | ma wersję GOG; procesor nieznany („procesor chyba nie ma znaczenia?”) | §2.8 wyjaśnienie; D16: program tabeli x87 od razu, plan B §4.6 |
| Zestaw testowy dla partnera | „Jasne” | WP-03 (program x87) i WP-14 |
| Liczba graczy | „host i co-op player lub playerzy” | projekt na 4 (gwiazda), testy we dwóch, jedna próba 4 instancji |
| Kto czym gra | zaznaczenie = blokada; obóz wspólny; start i koniec misji — gospodarz | D10, D13, §5.3, §5.7, §5.8; przydział bohaterów usunięty |

**Przyjęte domyślnie (zalecenia audytu; można zmienić):**
1. Kod co-op tylko za opcją budowy, poza publicznymi wydaniami co najmniej do G2.
2. Co-op działa bez uprawnień administratora (start ze skrótu z paczki).
3. Program tabeli x87 na obu komputerach w fali 0.
4. W testach także gospodarz gra na osobnym katalogu zapisów (kopia profilu).
5. Przerywniki: kamera skryptowa nie wstrzymuje skryptu („przeskakuje”).
6. Zoom nie zatrzymuje świata.
7. Hasło sesji obowiązkowe poza testami na jednym PC.

**Do potwierdzenia przez użytkownika (plan idzie z założeniem):**
1. **Cel akcji**: czy bohatera trzymanego przez jednego gracza drugi może leczyć albo coś mu podać. *Założenie: tak;
   blokada dotyczy zaznaczania i rozkazów.*
2. **„Skierować do punktu wyjścia” w obozie**: w grze widzimy zieloną ikonę „Wybierz drużynę” i przycisk „Wyślij
   wybranych bohaterów”. *Założenie: ikonę klika każdy dla swoich zaznaczonych, wysłanie i wybór misji — gospodarz.*
   Jeśli chodziło o coś innego (fizyczne dojście do miejsca na mapie obozu), potrzebny opis, jak to robisz w grze.
3. **Remis przy jednoczesnym zaznaczeniu**: pierwszeństwo na przemian. *Założenie: tak.*
4. **Bohater zaznaczony przez samą grę** (np. Robin na starcie misji) jest wolny dla każdego. *Założenie: tak.*
5. **Okna z wyborem**: decyduje ten, kto je wywołał; sprawy misji — gospodarz. *Założenie: tak.*
6. Po testach: czy gospodarz ma grać co-op na swoim zwykłym profilu; czy co-op idzie do publicznego wydania (po G2 / G3).

**Do zrobienia przez użytkownika, gdy przyjdzie pora:** uruchomić `x87table.exe` i przekazać go partnerowi (fala 0);
wysłać zestaw G1; przed G2 — reguła zapory, przekierowanie portu, hasło sesji.

---

## 13. Odpowiedź na audyt (`docs\COOP_PLAN_AUDIT.md`)

Twierdzenia audytu, na których opierają się zmiany, sprawdziłem w listingu: B1 a–c (`0x004C7248..0x004C7277`,
`0x004C83F7`, `0x004CE7B1..0x004CE7CD`, `0x004CA5FB..0x004CA69B`, `0x004C7479..`, `0x00553354..0x00553391`,
`0x00608400`), M1 (`0x005F0A48..0x005F0A9B`), M2 (`0x004C7926..0x004C7945`, `0x004C743F..0x004C744E`,
`0x00546171..`), M5 (`0x004C473F..0x004C4790`), M6 (`0x004DCFFA..0x004DD03E`, `0x0049D680`), m4, m16.

| Id | Decyzja | Gdzie w planie |
|---|---|---|
| **B1** | **Przyjęte.** Założenie „kamera poza symulacją” było fałszywe. Doszedł WIDOK TAKTU, neutralny prostokąt dróg, kończenie rozkazów kamery w takcie, pułapki sprzętowe. Korekta do pkt 4: rejestry DR dają 4 pola naraz — lista idzie w kilku powtórkach. | D8, D11, §2.12, §3.2, §4.1 poz. 5–7, 16, §4.2, §4.3, WP-10b, 11a, 11c, A1.2 h–j, A1.6 |
| **B2** | **Przyjęte.** Błąd w §2.5 wersji 1 poprawiony; start z katalogiem roboczym lustra, strażnik katalogu w DLL, `1045\` w lustrze, skróty plików gracza przed i po. | §2.5, §6.1, WP-01a, A0.2, §9 pkt 2 |
| **M1** | **Przyjęte.** Trzy nazwane zdarzenia; hak podmienia nazwę w każdym wywołaniu, instalowany w `DllMain`. | §2.5, §6.1 pkt 3, WP-01a, A0.2 |
| **M2** | **Przyjęte.** Konteksty haków, tłumacz świata i neutralne F w takcie i przy wczytywaniu, filtr wyłączony poza poleceniami; reguła przenoszenia skutków na tłumacz gracza do ustalenia z Q14. | D8, D9, §2.13, §3.2, §4.1 poz. 15, Q14, WP-31a, A3.1 |
| **M3** | **Przyjęte, rozwiązane inaczej.** Nic nie trzeba liczyć „na zapas”: rozpoznanie gestu biegnie przy wykonaniu na tłumaczu gracza ze śladu odtworzonego z jego zdarzeń ruchu. Przy nadaniu liczone są tylko pozycja świata i element pod kursorem (bez wykonania). Wariant audytu (wynik `0x00547600` przy nadaniu) zostaje planem B. | D9, §3.3, Q16, A1.1 (dwa gesty) |
| **M4** | **Przyjęte.** | §3.3 „okno w środku polecenia”, §5.5, Q15, WP-31b, A3.2 |
| **M5** | **Przyjęte.** | §2.2, §3.5 krok 6, WP-11c, WP-22, A2.4 |
| **M6** | **Przyjęte i rozszerzone** odpowiedzią użytkownika (publiczny adres). | D4, §3.7, WP-02, 21c, 44, A0.4, A2.5, A4.7 |
| **M7** | **Przyjęte.** Bez dowiązań, `SHERWOODFIX_HDROOT`, kopiowanie bez `/MIR`. | §6.1, §9 pkt 3, WP-01a |
| **M8** | **Przyjęte.** | A0.1, A1.2 h–j, F2 w WP-01b |
| **M9** | **Przyjęte.** Trzy nagłówki protokołu, tabela haków, `coop_tick.cpp`, podział 01 → a/b, 10 → a/b, 21 → a/b/c, 33 → a/b; rdzeń `coop_cmd` powstaje w WP-10a. | §3.8, §8.1–8.4 |
| **M10** | **Przyjęte.** Opcja CMake `SHERWOODFIX_COOP`, domyślnie OFF. | D2, §3.8, A0.1, §12 |
| **M11** | **Przyjęte.** | §4.7, §6.1, WP-21c, A2.5 |
| **m1** | **Częściowo.** Przyjęte: licznik `u16`, limit 64, sklejanie, reguła przepełnienia. **Odrzucone: „ruchu nie wysyłać”** — gałąź ruchu tłumacza `0x00546A3D..0x00546AC8` buduje ślad gestu i pozycję `[tr+0x84]`; skoro rozpoznanie biegnie przy wykonaniu (M3), tłumacz gracza potrzebuje ruchów na każdej maszynie. Idzie najwyżej jeden ruch na ramkę (~1 KB/s). | §3.3, §3.4 |
| **m2** | **Przyjęte** w wariancie „odroczyć całe rozesłanie”: przechwycenie na wejściu tłumacza, wykonanie przez `o_Translator`. | D9, §3.3 |
| **m3** | **Częściowo odrzucone.** Zatrzymanie i start wątku drogi są w gałęzi **odczytu**, nie zapisu: `0x0055AAB2..0x0055AAB7` (`mov al,[esi+4]` / `test al,al` / `je 0x0055AF02`), a `[archiwum+4] != 0` to odczyt (`0x00414AAF..0x00414AB4`, `0x005114BC`); gałąź zapisu `0x0055AF02…` tylko pisze. Zapis u samego gospodarza nie rusza więc wątku. Przyjęte: czekanie na wątek po wczytaniu i na wejściu taktu, próba zapisu przy wyniku czekającym na odbiór. | §2.11, §3.5 krok 4, §4.1 poz. 8, A1.5 |
| **m4** | **Przyjęte.** Kod 21 zablokowany; okno komunikatu na liście okien. | §2.1, §3.4, §5.5, Q7 |
| **m5** | **Przyjęte.** Hak `0x0050F1A0` pomija kopię na „Continue”, napis zastąpiony nakładką, w testach gospodarz na osobnym katalogu — miniatura niepotrzebna. | D14, §3.5 krok 7, WP-13, A2.4 |
| **m6** | **Przyjęte.** | §2.2, WP-13 |
| **m7** | **Przyjęte.** Blokada w haku `0x00511340`. | §5.5 tabela |
| **m8** | **Przyjęte.** H0 haszem pełnym; zapora RNG ma trzy fazy. | §3.5, §4.1 poz. 1, 4 |
| **m9** | **Przyjęte.** Nowy hak IAT `SetWindowTextA`, strażnik w DLL, atrapa poza ekranem. | §6.1, WP-01a, A0.3 |
| **m10** | **Przyjęte.** | §3.4, §3.6, §3.7, dodatek B |
| **m11** | **Przyjęte.** | §3.4, §6.1, §9 pkt 13 |
| **m12** | **Przyjęte inaczej:** `coop_lab.ps1 -Focus` po PID zamiast zmian w `gamectl.ps1` (wspólne narzędzie zostaje nietknięte). | WP-40, A4.4 |
| **m13** | **Przyjęte.** Scenariusze w punktach świata. | §6.1, §6.3 |
| **m14** | **Przyjęte.** | §5.6, A4.4 |
| **m15** | **Przyjęte.** | §4.1 poz. 13, WP-11a |
| **m16** | **Przyjęte.** | §3.2 zbiór F, §6.2, §9 pkt 11–12 |
| §7 audytu | Szacunek przyjęty (i powiększony o obóz); decyzje 1–7 wpisane jako domyślne. | §11, §12 |

---

## Dodatek A — adresy użyte w planie

| Adres | Co |
|---|---|
| `0x0050F710`, `0x0050FEE6`, `0x00510114`, `0x005100DB` | `RHGame::Run`; jedyne wywołanie `Tick`; ogranicznik; sprawdzenie pauzy |
| `0x004C6EF0`, `0x004C7248..0x004C7277`, `0x004C7C59` | `RHEngine::Tick`; flagi zamrożenia; wyjście bez logiki |
| `[pGame+0x3550]`, `[pGame+0x3554]`, `[pGame+0x5A]`, `[pGame+0x5B]`, `[pGame+0x29A8]` | stan gry; zapis do wczytania; obóz; menu pauzy; okno komunikatu |
| `0x00511340`, `0x0050F1A0`, `0x0050F2D0`, `0x0050F3D0`, `0x00512CB0`, `0x00512EB0`, `0x00512310`, `0x004C7C90` | zapis / odczyt; kopia na „Continue”; `Restart`; „Sherwood”; szybki zapis / odczyt; menu pauzy; warunek zapisu |
| `0x0056E2A0`, `0x0056ECC0`, `0x0056E5D0`, `0x0056EA70`, `0x004021C0` | `RHSaveGame`: konstruktor, odświeżenie, ścieżka, nagłówek; przypisanie napisu |
| `[menu+0xA40]`, `[menu+0xA48]`, `0x0052E1B0` | menu główne: wynik, zapis, konstruktor |
| `0x0053C390`, `0x0053BB80`, `0x0053BBE0`, `0x00545670` | pętla okna, pokazanie, zamknięcie, pytanie |
| `0x00414AB8`, `0x005F52B0`, `0x004C4570` | `time` w zapisie; surowy blok; `RHEngine::Serialize` |
| `0x006A7298` + 6 operandów; `0x006ABD74`; `0x004092F4..0x004093A1` | katalog zapisów; `Campaign.bck`; wybór folderu języka |
| `0x005F5D60`, `0x005F5DCA`, `0x005F5E30` | `.bks`: otwarcie, udostępnianie 0, mapowanie „bank” |
| `0x0040A2B3` (IAT `0x006772A4`), `0x005E3F58` (IAT `0x0067723C`) | `FindWindowA`; `SetWindowTextA` |
| IAT `0x006771F8`: `0x0061E510`, `0x005F0A8A`, `0x005F0A99` | `CreateEventA`: „Wake up”, „Mouse Event”, „Keyboard Event” |
| `0x005460C0`, `0x00546050`, `0x00545BD0`, `[0x006C0C4C]`, `E+0x68` | tłumacz: obsługa zdarzenia, getter, konstruktor, wskaźniki |
| `0x004DC2C0`, `0x00512580`, `0x004CA410` | słuchacz silnika, słuchacz RHGame, wykonawca rozkazów silnika |
| `0x004DBF20`, `0x004C7F50`, `0x00493A80`, `0x004DC190`, `0x004CDCC0`, `E+0x49F8..0x4A00`, `E+0x493C` | zaznaczenie |
| `0x004DEE70`, `0x004DEBF0`, `0x004DD410`, `0x00547600`, `0x00546A3D..0x00546AC8` | `ScreenToWorld`, strefa, najechanie, rozpoznanie gestu, ślad |
| `0x004CDFC0` (`0x004C83F7`), `[E+0x45AC]`, `[E+0xD1]`, `[E+0xD8]`, `[E+0x4719]`, `[E+0x4764]`, `[E+0x4790]`, `[E+0x4791]` | kamera skryptowa i zoom |
| `0x005545C0`, `0x005546E0`, `0x00554750`, `0x005547C0`, `0x005532A0`, `0x004D23D0`, `0x004C755D`, `0x0055AA60`, `[0x006C0D40]`, `0x00608400` | wątek drogi |
| `0x00642A7D`, `0x00642A70`, `0x00642A9F`, `0x005A6000..0x005B5800` | `rand`, `srand`, `time`; kod dźwięku |
| `0x006A6D27`, `0x005E1380`, `0x0050F98E` | flaga aktywności; `PumpMessages`; centrowanie wskaźnika |
| `0x00513520`, `0x00513620`, `0x00493660`, `0x0050EFB0`, `0x0050F010`, `0x00514970`, `0x00512A35`, `0x004560D0`, `0x00456A70` | obóz: panele, przycisk wysłania, sprawdzenie drużyny, start |
| `0x006C0B3C`, `0x006C0FA8`, `0x006C07FC`, `0x006C0E48` | `RHGame*`, `RHEngine*`, kampania, menedżer profili |

## Dodatek B — protokół (wersja 1)

Ramka TCP: `u16 długość` (≤ 32 768), `u8 typ`, treść. Little-endian. Przed uwierzytelnieniem tylko komunikaty o
stałym rozmiarze.

| Typ | Kierunek | Treść |
|---|---|---|
| `CHALLENGE` | G→K | 16 losowych bajtów |
| `AUTH` | K→G | magia, wersja, 16 bajtów klienta, HMAC-SHA-256; opcjonalnie żeton powrotu |
| `AUTH_OK` / zamknięcie | G→K | HMAC gospodarza |
| `HELLO` / `WELCOME` / `REJECT` | K→G / G→K | uzgodnienie (§4.7) |
| `PING` / `PONG`, `STATUS` | oba | RTT; stan gracza (okno, menu, bez fokusu, wczytuje, obóz) |
| `INPUT` | oba (gospodarz przekazuje dalej z numerem gracza) | epoka `u16`, ramka `u32`, gracz `u8`, liczba zdarzeń `u16` (≤ 64), takt haszu `u32`, hasz `u64`, zdarzenia |
| `SYNC_BEGIN` / `SYNC_DATA` (≤ 32 KB) / `SYNC_END` | G→K | epoka, id poziomu, rozmiar, CRC, plik |
| `SYNC_READY` / `SYNC_GO` | K→G / G→K | H0 pełny / ziarno, D, tabela blokad |
| `HASH_RING` / `DUMP_AT` | oba / G→K | diagnostyka rozjazdu |
| `MODAL_RESULT` | od gracza, który wywołał okno, albo od gospodarza | numer okna albo polecenia, wynik |
| `BYE` | oba | powód |

Polecenia sesji (tylko gospodarz, wewnątrz `INPUT`, wykonywane w takcie): `SET_DELAY`, `DROP_PLAYER`,
`DESELECT_ALL`, `TEST_CHEAT`. Polecenie obozu: `CAMP_ACTION(id, argumenty)` (WP-61).

`CmdEvent`: `u8 kat`, `u8 flagi` (rodzaj argumentu: liczba / element / przedmiot; jest pozycja świata; jest cel),
`u16 kod`, `u32 parametr`, `u32 argument`, `f32 wskaźnik[2]`, `f32 kamera[2]`, `f32 zoom`, `f32 viewport[2]`,
`f32 świat[2]`, `i32 idPodKursorem`, `u8 nZazn`, `u32 haszZazn` (kontrola zgodności). ~56 bajtów.

## Dodatek C — ustawienia

`SherwoodFix.ini`, sekcja `[Coop]` (czytana tylko przez budowę z `SHERWOODFIX_COOP`):

| Klucz | Domyślnie | Znaczenie |
|---|---|---|
| `Enabled` | 0 | 1 = proces w trybie co-op |
| `Role` | `host` | `host` albo `join` |
| `Address` | — | adres gospodarza (dla `join`) |
| `Port` | 28100 | port TCP |
| `Bind` | wszystkie adresy | adres nasłuchu gospodarza |
| `Password` | — | hasło sesji; obowiązkowe poza `127.0.0.1` |
| `MaxPlayers` | 2 | 2–4; nasłuch znika po komplecie |
| `Name` | nazwa profilu | nazwa gracza w napisach |
| `InputDelay` | 3 | D w taktach (ustawia gospodarz) |
| `AutoResync` | 1 | resync bez pytania |
| `SaveRoot` | `Data\Savegame_coop` | katalog zapisów procesu co-op (w fazie testów u obu) |
| `BackgroundRun` | 1 | gra nie staje bez fokusu |
| `AllowElevated` | 0 | 1 = zgoda na sieć w procesie z uprawnieniami administratora (tylko diagnostyka) |

Tylko test (`SHERWOODFIX_TEST=1`): `SHERWOODFIX_LAB`, `SHERWOODFIX_HDROOT`, `SHERWOODFIX_NOPRESENT`,
`SHERWOODFIX_TICKMS`, `SHERWOODFIX_COOP`, `SHERWOODFIX_COOP_ADDR`, `SHERWOODFIX_COOP_PORT`, `SHERWOODFIX_SAVEROOT`.

---

## Stan wykonania

| Data | Pakiet | Wynik |
|---|---|---|
| 2026-11-29 | plan, wersja 1 | napisany; audyt: 2 BLOCKER, 11 MAJOR, 16 MINOR |
| 2026-11-29 | plan, wersja 2 | audyt i odpowiedzi użytkownika wprowadzone (§13); czeka na start fali 0 |
