# WP-30a — rozpoznanie statyczne: wejście, tłumacz, zaznaczenie, kamera, drogi

Stan: 2026-11-29. Tylko listing `tools\out\Game.exe.asm` i plik `Game.exe` (bajty, tabele skoków, vtable); nic nie
budowane, nic nie uruchamiane, żaden plik źródeł ani `COOP_PLAN.md` nie zmieniony. Odpowiedzi na Q1–Q5 i Q11–Q16 z
`docs\COOP_PLAN.md` §8.3.

Legenda: **[K]** sprawdzone w listingu (adres przy każdym twierdzeniu), **[N]** nie da się rozstrzygnąć statycznie —
przy każdym jest to, co rozstrzyga. Offsety `E+…` są liczone od początku `RHEngine` (kod bierze go z `[0x006C0A88]`
albo z `[0x006C0FA8]`), `tr+…` od obiektu tłumacza. **Uwaga na pułapkę:** słuchacz silnika `0x004DC2C0` ma
`this = E+0x60`, więc `[esi+X]` w jego kodzie to `E+0x60+X` (stąd błąd `+0x49E0` w planie, §9 pkt 1).

Narzędzia robocze (nieśledzone, `tools\out\coop_30a\`): `L.py` (indeks listingu, funkcje, wołający), `vtmap.py`
(vtable i wywołania wirtualne), `efields.py` (baza dostępów do pól `E`), `evsites.py` + `ev_table.txt` (wszystkie
miejsca tworzenia zdarzeń), `ctx.py` / `logic.py` (zbiory „osiągalne z `Tick` / ze słuchaczy / z rysowania”),
`scripttab.py` + `scripttab.txt` (265 funkcji natywnych skryptów), `sw.py` (tabele skoków), wycinki `f_*.asm`.
Zastrzeżenie do zbiorów osiągalności: wywołania wirtualne są rozwiązywane po numerze slotu w całej rodzinie klas
elementów (`0x006776A0..0x00678B30`) — to nadmiar, nie niedomiar; flagę „T” przy funkcji wirtualnej trzeba czytać
jako „może”, a nie „na pewno”. Linearny listing jest rozjechany na pierwszych 1–3 instrukcjach funkcji stojących
tuż za tabelą skoków (np. `0x00475B00`, `0x0047A870`).

---

## 0. Najważniejsze wnioski

1. **Drugi obiekt tłumacza da się utworzyć i podstawiać** (Q14) — konstruktor niczego nie rejestruje i nie rusza
   globali — ale pod sześcioma warunkami, których plan nie zna: destruktor zeruje `[0x006C0C4C]`; tłumacz żyje tyle
   co `RHGame` (kasuje go destruktor `RHGame`); słuchaczy trzeba dopisać samemu i samemu zdjąć; destruktor silnika
   zdejmuje słuchacza z obiektu z `E+0x68`; tłumacz ma własny `Serialize` (6 bajtów w pliku zapisu + `Reset` przy
   zapisie i odczycie); pola niezainicjowane przez konstruktor.
2. **„Tłumacz świata” dla zdarzeń logiki nie wystarcza.** Logika wysyła zdarzenia o konkretnym bohaterze (kody 22,
   23, 26, 27, 30, 32, 33, 18, 3, 20), a tłumacz przy kodzie 22 dla zaznaczonego bohatera i licznika zaznaczonych
   > 1 sam wysyła „odznacz wszystkich” + „zaznacz jego” (`0x0054636B..0x005463DA`). Przy zaznaczeniu = suma w takcie
   jedno takie zdarzenie zabiera bohaterów wszystkim graczom. Potrzebne **trasowanie po właścicielu**.
3. **Słuchacz RHGame bierze udział w symulacji**: jego uchwyty kodów kat. 2 nr 1 i 3/4 wysyłają kod 8, który
   obsługuje silnik (`0x00490910` dla całej drużyny). Pomijanie RHGame dla zdalnych graczy = rozjazd.
4. **Symulacja biegnie też poza `Tick`**: w fazie poleceń (uchwyt kodu 1 woła krok menedżera sekwencji
   `0x0058BA60`; każde `0x0058A940` wykonuje rozkazy silnika od razu, łącznie z oknami) i **w `Run` po rysowaniu**:
   funkcja skryptu poziomu `PostInitialize` (`0x0050FF43..0x00510074`), raz po każdym wczytaniu pliku z
   `[pGame+0x58] == 0` (czyli po każdym `Restart`).
5. **Kamera**: `Tick` czyta pola zmieniane przez krok kamery z rysowania (`[E+0x4719]`, `[E+0xD8]` w `0x005C7AC0`);
   rozkazy 6/7/13 i funkcje natywne skryptów #18–#21 czytają viewport i zoom i piszą kamerę, cel kamery i cel
   zoomu; `0x005758D0` potrafi z taktu ustawić zoom na 1.0. Kody zoomu 5/6 wysyła też sam krok kamery.
6. **Lista rysowania nie zależy od kamery**, ale powstaje wyłącznie w rysowaniu (`0x004D1D00`) i nie jest
   czyszczona przy usuwaniu elementu. Stan „najechania” (`[el+0x92]`) czytają tylko funkcje rysujące — kliknięcia
   go nie używają, więc `idPodKursorem` w poleceniu jest zbędne.
7. **Zbiór F nie jest czytany przez logikę taktu** poza jednym blokiem `Tick` (`0x004C7633..0x004C7645`), który czyta
   `[tr+0x1F]` i pisze `E+0x88..0x8A` oraz cztery pola tłumacza.

Lista zmian w planie: §9 tej notatki. Zostaje [N]: §10.

---

## 1. Q14 — obiekt tłumacza i zdarzenia z logiki

### 1.1 Funkcje klasy (plik źródłowy gry: `P:\Robin Hood\RHMessenger.cpp`, napis `0x006B118C`) [K]

| Adres | Co | Sygnatura / prolog |
|---|---|---|
| `0x00545BD0` | konstruktor | `thiscall(this)` → `eax = this`, `ret`; `6A FF 68 63 7E 66 00 64 A1`; jedno wywołanie `0x0054608E` |
| `0x00545ED0` | destruktor kasujący (jedyny slot vtable `0x00679B30`) | `thiscall(this, u8 flagi)`, `ret 4`; flaga 1 → `operator delete 0x0064158F` |
| `0x00545EF0` | destruktor | `thiscall`, `ret`; **`0x00545F22: mov [0x6C0C4C], 0`** bezwarunkowo |
| `0x00546050` | getter | tworzy przy `[0x6C0C4C] == 0`: `new(0xAC)` `0x006428B5` + konstruktor; 213 wywołań |
| `0x005460C0` | `HandleEvent` | `thiscall(tr, Event*)`, `ret 4`; 308 wywołań bezpośrednich, żadnego przez wskaźnik (funkcji nie ma w żadnej tabeli danych) |
| `0x00547080` | **dodaj słuchacza** | `thiscall(tr, słuchacz)`, `ret 4`; `8B 41 0C 83 EC 08 56 8D 71 04`; wstawia na koniec wektora |
| `0x00547230` | **usuń słuchacza** | `thiscall(tr, słuchacz)`, `ret 4`; `8B 51 08 8B 41 0C 56 3B D0` |
| `0x00547280` | koniec przebiegu pętli | `thiscall`, `ret`; z `Run` `0x00510128`: `+0x84 == +0x8C` → `[+0x9C]++`, inaczej `+0x8C = +0x84`, `[+0x9C] = 0`; zawsze `[+0x24] = 0` |
| `0x005472D0` | **`Serialize`** | `thiscall(tr, archiwum)`, `ret 4`; z `RHEngine::Serialize` `0x004C4C2F` przez `[E+0x68]` |
| `0x00547460` | serializacja blokady wskaźnika | `thiscall(tr, archiwum)`, `ret 4`; `0x004C4C85` przez `[E+0x68]`, tylko wersja pliku ≥ 0x2A |
| `0x00547560` | `Reset` | `thiscall`, `ret`; z kat. 0 kod 46 (`0x00546B9A`) i z `Serialize` (`0x005473FA`, `0x0054744B`) |
| `0x00547600` | rozpoznanie gestu | Q16 (§8) |

Plan (§2.13, Q14) wskazywał „funkcję przy `0x00546039`” jako rejestrację słuchaczy — to końcówka destruktora
(zwolnienie bufora wektora `[tr+8]`, zerowanie `+8/+0xC/+0x10`). Rejestracja to `0x00547080`.

### 1.2 Konstruktor `0x00545BD0` [K]
- Wektor słuchaczy: `+4` bajt alokatora (śmieć ze stosu), `+8` początek, `+0xC` koniec, `+0x10` koniec pojemności = 0.
- Zeruje bajty `+0x14..+0x1B`, `+0x1C`, `+0x1D`, `+0x1F`, `+0x20`, `+0x21`, `+0x22`, `+0x23`, `+0x24`, `+0x28`,
  słowa `+0xA2`, `+0xA4`, `+0xA8`, bajt `+0xAA`, `+0x84..+0x9F`.
- `+0x2C` `std::list<float>` (węzeł-głowa z `0x0059F720`, `+0x30` głowa, `+0x34` licznik, `+0x3C = 1`), `+0x5C` lista
  śladu gestu (`0x00610680`), `+0x84`, `+0x8C`, `+0x94` `Vec2` (`0x005FC030`).
- **Sięga do grafiki**: obraz nr 0x46 z menedżera `[0x006C1840]` (`0x00600920`), blokada powierzchni przez
  `[0x006C11D0]` (`0x005E5A00` / `0x005E5EA0`), z szerokości `[tr+0x58]` dwie tablice: `+0x54` (`2·szer.` bajtów) i
  `+0x50` (`64·szer.`, gradient śladu w 565 albo 555 według `[[0x6C11D0]+0x10C]`). Wołać tylko z wątku gry, poza
  rysowaniem klatki.
- **Nie inicjuje**: `+0x1E`, `+0x25`, **`+0x26` (u16)**, `+0x29`, **`+0x2A` (u16, trafia do pliku zapisu)**,
  `+0x38..+0x3B`, `+0x3D..+0x4F`, `+0x5A`, **`+0xA0`**, `+0xA1`, **`+0xA6` (u16)**, `+0xAB`. W oryginale to śmieci ze
  sterty; obiekty graczy trzeba wyzerować przed konstruktorem (`memset` 0xAC), inaczej `+0x26` / `+0xA6` różnią się
  między maszynami.
- Nie pisze `[0x006C0C4C]`, nie dotyka `E`, nie rejestruje słuchaczy.

### 1.3 Kto trzyma wskaźnik [K]
| Miejsce | Zapis | Uwagi |
|---|---|---|
| `[0x006C0C4C]` | getter `0x00546093`; destruktor `0x00545F22` (= 0) | czytany wyłącznie przez getter (4 odwołania do adresu w całym pliku) |
| `[E+0x68]` | konstruktor silnika `0x004BF356` | ~100 miejsc odczytu w kodzie silnika (m.in. `Tick` `0x004C7446`, `0x004C7633`; `Serialize` `0x004C4C2B`, `0x004C4C81`; słuchacz jako `[esi+8]`) |
| ramka `Run` `[esp+0x14]` | `0x0050F75E` | `Run` wysyła nią całe wejście i **czyta wprost** `+0x23` (`0x0050F9EA`), `+0x1F` (`0x0050FA88`), `+0x22` (`0x00510086`), `+0x1B` (`0x005100DB`, `0x0050FEB8`), `+0x18` (`0x005100EF`), woła `0x00547280` — zawsze żywy obiekt |
| obiekt gamepada `[obj+8]` (klasa `0x00679090`, konstruktor `0x00518930`) | `0x00518962` | powstaje tylko przy opcji wiersza poleceń `-GAMEPAD` (`[0x006C069A]`, `0x0040A078`, `0x0050F7B3`); wysyła nim kod 13 i woła `0x004D90B0` wprost (`0x005192EB`…) |
| lokalne w funkcjach | `0x0050BACC` (konstr. `RHGame`), `0x0051415E`, `0x005D7EBE`, `0x004A0049`, `0x004CA63F` | giną z ramką |
| kod moda | `test_harness.cpp:700` (`[0x6C0C4C]+0x1B` — pauza), `:1041`; `view_zoom.cpp:146` (`*(E+0x68)` → kat. 0 kod 9) | przy podstawianiu muszą brać żywy obiekt (§9 pkt 14) |

Klawiatura (`0x00517AF0`), kółko (`0x00517900`), mysz i HUD (`0x005107A0`, `0x00513FF0`, `0x005D7EA0`, `0x005D9F00`)
biorą wskaźnik getterem przy każdym wywołaniu.

### 1.4 Czas życia i słuchacze [K]
- Tłumacz powstaje przy pierwszym wywołaniu gettera w konstruktorze `RHGame` (`0x0050BACC`), a **kasuje go
  destruktor `RHGame`** `0x0050A020`: `0x0050A156: getter` → `0x0050A165: tr->vtbl[0](1)`. Nowy poziom = nowy
  `RHGame` (`WinMain` `0x0040B3A1`) = nowy tłumacz pod innym adresem.
- Rejestracja: konstruktor silnika `0x004BF348..0x004BF35E`: `tr = getter(); [E+0x68] = tr; tr->Add(E+0x60)`;
  konstruktor `RHGame` `0x0050DE64`: `tr->Add(pGame)` (silnik powstaje wcześniej, `0x0050BF96`) — kolejność w
  wektorze: **silnik, potem RHGame**; taka jest kolejność rozsyłania (`0x00546C3D..0x00546C5D`).
- Wyrejestrowanie: destruktor silnika `0x004BF802..0x004BF806` woła `Remove` na **`[E+0x68]`** (nie na getterze);
  destruktor `RHGame` `0x0050A084..0x0050A08C` — na getterze.
- Pętla rozsyłania czyta `[tr+0xC]` po każdym słuchaczu, więc „ukrycie słuchaczy” = chwilowe `[tr+0xC] = [tr+8]`.

### 1.5 `Serialize` tłumacza — stan tłumacza jest w pliku zapisu [K]
- `0x005472D0` zapisuje / czyta: `+0x1A` (1 B), `+0x28` (1 B), `+0x2A` (2 B), **`+0xA2` (2 B, tryb kursora =
  uzbrojona akcja)**, `+0x17` (1 B, od wersji 0x11). Potem **w obu kierunkach** woła `Reset 0x00547560`
  (`0x005473FA` odczyt, `0x0054744B` zapis).
- `Reset`: `+0x14 = +0x15 = +0x16 = +0x19 = +0x1B = +0x1F = +0x24 = 0`, `+0x1C = +0x1D`, `+0x1D = 0`, czyści ślad
  `+0x5C` i listę `+0x2C`, `+0x3C = 1`, **`+0x84 = +0x8C = [0x006C1300]`** (prawdziwa pozycja wskaźnika Windows —
  wartość lokalna), `+0x94 = +0x98 = +0x9C = 0`, `+0xA0 = 0`, `+0xAA = 0`.
- `0x00547460`: zapis — bajt `+0x23`; odczyt — gdy bajt z pliku ≠ `[tr+0x23]`, wysyła **przez `HandleEvent`** kat. 0
  kod 28 (bajt ≠ 0) albo 29 (`0x005474C8..0x005474E4`).
- `RHGame::Serialize 0x00511780` przy odczycie wysyła kat. 0 kod 46 (`0x005117B8..0x005117CF`) i czyta m.in.
  `[pGame+0x57]`, `+0x54`, `+0x55`, **`+0x58`** (§6.3), `+0x355A`, `+0x355B`, `+0x3558`.
- Skutki: (1) zapis gry u gospodarza resetuje stan przejściowy tłumacza, który akurat siedzi w `E+0x68`; (2) hasz
  pełny (przejście `Serialize`) obejmuje 6 bajtów tłumacza z `E+0x68`; (3) wczytanie rozsyła zdarzenia 28/29/46 do
  słuchaczy — kontekst „wczytywanie” musi mieć komplet słuchaczy; (4) `+0xA2` z pliku to tryb kursora tego gracza,
  którego tłumacz był w `E+0x68` w chwili zapisu.
- **Zapis nie jest obojętny dla stanu gry** także poza tłumaczem: gałąź zapisu `RHEngine::Serialize` woła
  `0x0058A430(E+0x43F8)` (`0x004C469A..0x004C46A0`; usuwanie zakończonych sekwencji z listy menedżera — to samo, co
  `Tick` robi co 256 taktów, `0x004C7464..0x004C7474`), a trwającą animację zoomu przerywa
  (`0x004C46C7..0x004C4773`). Gałąź odczytu czyści w tym miejscu listę zaznaczonych (`0x004C46A7..0x004C46C3`).

### 1.6 Pola tłumacza i kto je czyta poza klasą [K]
| Pole | Znaczenie (zapis w `HandleEvent`) | Czytelnicy poza tłumaczem |
|---|---|---|
| `+0x14` | modyfikator „dodaj do zaznaczenia” (kat. 0 kody 13 / 16) | przewijanie `0x004DB942`…, kursor `0x004CC100` (×10), klik `0x004CCC5B`…, ramka `0x004CDD09`, strefa `0x004DEC92`, rysowanie `0x004D0D5D`, szybki odczyt `0x00512F47`, `0x005136CC` |
| `+0x15` | modyfikator (kat. 0 kody 14 / 17); blokuje nagrywanie śladu | przewijanie, najechanie `0x004DD467`, słuchacz `0x004DCA0C`, `0x004DE1E0`, `0x004DE5E0` |
| `+0x16` | tryb chwilowy (kat. 0 15 / 18; kat. 2 30 / 31) | klik `0x004DE32F`, `0x005136A3` |
| `+0x17` | przełącznik (kat. 0 kod 39), w pliku zapisu | rysowanie postaci i obiektów (`0x00486C38`, `0x00491825`, `0x004A6178`, `0x004AAE18`, `0x004B2C6C`, `0x004B728C`, `0x004D105A`, `0x005C42DB`…), **funkcje natywne skryptów #106 `0x00578820` (odczyt) i #107 `0x00578830` (ustawienie przez kod 39)** |
| `+0x18` | takt 400 ms (kat. 0 kod 21) | `Run` |
| `+0x19` | modyfikator (kat. 0 26 / 27) | przewijanie, najechanie, słuchacz `0x004DCA13` |
| `+0x1A` | tylko z pliku zapisu (nikt nie ustawia) | `0x004DD4DA`, `0x004DE05A`, `0x004DE238`, `0x004DE685` |
| `+0x1B` | pauza — gra jej nie ustawia, robi to mod | `Run`, `0x005105F0` |
| `+0x1C` / `+0x1D` | licznik klatek (kat. 0 kod 19; polecenie konsoli `0x0045E670`) | `0x00511BB3` |
| `+0x1F` | lewy przycisk trzymany / ślad nagrywany | **`Tick` `0x004C7636`**, `Run` `0x0050FA88`, kursor `0x004CC12C`, rysowanie `0x004D0D5D`, `0x004D15B9`, `0x004E04FA` |
| `+0x20` / `+0x21` | „tryb specjalny uzbrojony” (kat. 2 kody 5, 9 ustawiają, 6 kasuje) / kopia z chwili kliknięcia | metody elementów slot `+0x18` (test trafienia: `0x00470D42`, `0x0048AF82`, `0x00493991`, `0x004A4AF9`), slot `+0x1C` (`0x004B29F4`), slot `+0x20` (akcja: `0x00490F3F`, `0x004A4CCE`, `0x004B1B3E`, `0x004B26C2`…), funkcje akcji silnika, uchwyt kodu 22 `0x004DD003`, `0x004DD393`, HUD `0x005D9F37` |
| `+0x22` | przełącznik (kat. 0 kod 23) — zrzuty klatek przy flagach deweloperskich | `Run` `0x00510086`, `0x0051009F` |
| `+0x23` | blokada wskaźnika (kat. 0 28 / 29), w pliku zapisu | `HandleEvent` (porzuca kat. 1 podtyp 1 i 3), `Run` `0x0050F9EA`, klawiatura `0x00517DC6`, kółko `0x00517924` |
| `+0x24` | wskaźnik nad oknem (kat. 0 kod 24), kasowany co przebieg | rysowanie `0x004C8779`, `0x004D16F6` |
| `+0x26` | parametr ostatniego kat. 2 kodu 5 / 9 **albo kat. 0 kodu 9** | akcje (`0x004CCDF0`, `0x004CD6DD`, `0x004DF2CE`…`0x004E16F8`), slot `+0x20` (`0x004910D0`, `0x00491334`, `0x004A051D`, `0x004A50AE`, `0x004B1CF3`, `0x004B28AC`, `0x004BB3C2`), `0x004D21D1`, `0x004D78A7`, HUD `0x005DA15A` |
| `+0x28`, `+0x2A` | tryb (kat. 0 30 / 31; `[0x006C12C1]`) i licznik 0..6 (kat. 1 podtyp 2), w pliku zapisu | tłumacz; `Run` `0x0050FAD2` |
| `+0x2C`, `+0x5C` | jasności i punkty śladu gestu | rysowanie śladu `0x00548800`, `0x00547600` |
| `+0x84` / `+0x8C` / `+0x94` | pozycja wskaźnika / poprzednia / z chwili kliknięcia | `ScreenToWorld 0x004DEE70`, klik |
| `+0x9C` | licznik przebiegów bez ruchu | `0x004C9DBE`, `0x004D9762` (rysowanie) |
| `+0xA2` | tryb kursora = uzbrojona akcja (kat. 2 kody 22, 25, 23, 18), w pliku zapisu | klik `0x004DE363`, dwuklik, przeciąganie, najechanie `0x004DD453`, HUD, **funkcja natywna #258 `0x0057BFD1`** |
| `+0xA4`, `+0xA6`, `+0xA8`, `+0xAA` | tryb z chwili kliknięcia; zapamiętany przy kat. 0 kodzie 15; przy kat. 2 kodzie 5; „połknij następne puszczenie przycisku” | pisane też spoza klasy: klik `0x004CCC3F`…, `0x004DE170` (`0x004DE184`, `0x004DE1BA`…), `0x004DE326`, `0x004DEB7D` |

Sloty `+0x18`, `+0x1C`, `+0x20` elementów (test trafienia, kursor, akcja) są wołane wyłącznie z kodu wejścia i
najechania: `0x004C7D80`, `0x004C7E10`, `0x004C7EB0`, `0x004CC100`, `0x004CCAD0`, `0x004CD600`, `0x004DF070`,
`0x004E1A40` — w zakresach `0x0040B000..0x004BE000` i `0x00570000..0x005A0000` wywołania tych slotów dotyczą innych
klas (`[el+0x130]`, `[el+0x49C]`, elementy sekwencji) [K]. Odczyty `+0x20` / `+0x26` w metodach elementów są więc w
kontekście polecenia albo rysowania, nie taktu.

**W takcie tłumacz czytają na pewno** [K]: `Tick` `0x004C7636` (`+0x1F`), funkcje natywne #106 / #107 (`+0x17`),
#258 (`+0xA2`), oraz wszystko, co wykonują uchwyty słuchaczy dla zdarzeń wysłanych z logiki (§1.7). Reszta — pułapki
sprzętowe A1.6 [N].

### 1.7 Zdarzenia wysyłane z logiki [K]
Miejsca tworzenia: `tools\out\coop_30a\ev_table.txt` (384 miejsca, pogrupowane kodami). Skrót:

| Zdarzenie | Nadawcy w logice | Tłumacz: przed i po rozesłaniu | Słuchacz silnika | Dotyczy |
|---|---|---|---|---|
| kat. 2 **18** (pc / 0) | `Tick` `0x004C7926..0x004C7945` (zaznaczony martwy: `vtbl[0xCC]() ≤ 0` albo `[pc+0x1CE]`), `0x0047452C`, `0x0049BABC`, natywna #112 | porzuca, gdy pc nie jest zaznaczony; `+0x16 = 0`; `+0xA2 = 0`, gdy arg = 0 albo zaznaczony jest jeden; po: kat. 0 33, kat. 2 7, `+0xA8 = 0` | `0x004DC190` — usuwa z listy | bohater / wszyscy |
| kat. 2 **22** (pc, id) | `0x004744F8`, `0x00475CC4`, `0x0047C9FD` (arg = postać spoza drużyny), `0x00497F70`, `0x0049AA13`, `0x0049AB68` (id 0xA, 0x12, 0xF), `0x0049D853`, `0x0049DB74`; `SelectPC` `0x004DC10B`, `0x004DC14E`; słuchacz kat. 0 kod 28 | `0x0054622F`: czyta listę `E+0x49F8` i `[pc+slot+0x508/0x50B]`; pc niezaznaczony → `0x0049D680(pc, id)` wprost; zaznaczony: przy id ≠ 0 i liczniku > 1 **wysyła 18(0) i 13(pc)**; `+0xA2 = id`, `+0x16 = 0` | `0x004DCFD0`: czyta `[tr+0x20]`, `[tr+0x21]`; pisze `E+0x471A`, `+0x471C`, `+0x4720`, `E+0x72..0x74`, przez `0x004DE170` `E+0x88..0x8A` i `tr+0xA4/+0x21/+0x94/+0xAA`; `[pc+0x500]` | bohater |
| kat. 2 **23** (pc, id) | `0x00475D7A`, `0x00497FFC`, `0x00499124`, `0x0049AAC2`, `0x0049ABF9` | porzuca, gdy `+0xA2 ≠ id`; inaczej `+0xA2 = 0` | `0x004DCE20` (`E+0x471A = 0`, sekwencja) | bohater |
| kat. 2 **26 / 27** (pc, slot) | `0x0049D909`, `0x0049DA69` / `0x0049D7F8`, `0x0049D9AE`, `0x0049DB24`; wykonawca rozkazów typ 79 | 26: gdy `+0xA2 == [klasa+slot·4+0x48]`, pc zaznaczony i slot zablokowany → wysyła 25(0,0) | 26 → `E+0x471A = 0`; RHGame: panel | bohater |
| kat. 2 **30** (pc) | `0x0049D723` | `+0x16 = 1`, gdy `+0xA2 ≠ 0` | — (RHGame: panel) | bohater |
| kat. 2 **32 / 33** | `0x00465307`, `0x0049706D`… (6×) / `0x004971A4`… (3×) | — | `0x0049D6C0` / `0x0049D780` (arg = 0 → wszyscy zaznaczeni) | bohater / zaznaczeni |
| kat. 2 **3** (pc, 0..2) | `0x00493CF1`…, `0x0049FACC`… | — | `0x00490C80` | bohater |
| kat. 2 **20** (pc) | `0x00493C60` | — | `[E+0x4A40] = pc`, gdy `pc->vtbl[0xF8]()` → następny `Tick` kończy misję (`0x004C72FD`) | bohater |
| kat. 2 **40** (pc) | `Tick` `0x004C743F..0x004C744E` (gdy `0x0049FBC0(pc)`) | — | `0x004E2390` (skrypt / sekwencja) | bohater |
| kat. 2 **11 / 12** (pc) | wykonawca typ 80 (`0x004CA599`), wczytanie `0x004C6D56` | 12: przy jednym zaznaczonym = pc → 22(0,0) | 12 → 18(pc); RHGame: panel postaci | bohater |
| kat. 2 **13** (0) / **18** (0) | natywna #112 `0x00578710` (`Select`: tylko „wszyscy” albo „nikt”); budowa poziomu `0x004C18EB` (13, pc) | jak dla wejścia gracza | `SelectPC` / `0x004DC190` | wszyscy |
| kat. 2 **6** | metody slot `+0x20` (w poleceniu), słuchacz kodów 1 / 3 / 4, kat. 0 kod 12 | porzuca przy `+0x20 == 0`; `+0x20 = 0`; po: 22(0, `+0xA8`) | — | gracz |
| kat. 0 **28 / 29** | wykonawca typy 4 / 5 (`0x004CA45F`, `0x004CA4A1`), wczytanie `0x00547460` | `+0x23 = 1 / 0` | **28**: `E+0x471A = 0`, kopia listy zaznaczonych do `E+0x4A1C` (`0x004DCB38..0x004DCB72`), 22(pierwszy, 0), 18(0); **29**: dla każdego z `E+0x4A1C` wysyła 15(pc) (`0x004DCC02..0x004DCC63`) | wszyscy |
| kat. 0 **46** | wykonawca typy 12 / 16 (po oknie), natywne #202 / #239, wczytanie RHGame, tłumacz po kat. 0 37 / 40 | `Reset` (§1.5) | `E+0x72..0x74`, `+0x88`, `+0x89 = 0` (`0x004DCB1F`) | wszyscy |
| kat. 0 **33 / 34** | `0x00466C34`, `0x004971E0`…; `0x0046535F`… (6×), `0x0046B30E`, `0x0049BE41` | 34 → wysyła 33 | — (RHGame: HUD) | — |
| kat. 0 **27**, **36**, **39** | `0x004D93CD`; natywna #23 `0x00576170`; natywna #107 | 27: `+0x19 = 0`; 39: przełącza `+0x17` i wpisuje wynik do `[ev+8]` | — | gracz / wszyscy |
| kat. 0 **5 / 6** (param 1 albo 0) | **krok kamery z rysowania** `0x004CE831`, `0x004CE88D`, `0x004CE8DE`, `0x004CE928` | — | zoom `0x004DBE40` / `0x004DBDB0` | lokalne |
| kat. 0 **9 / 10**, **7 / 8** | rysowanie `0x004C84F4`, `0x004C8530`, `0x004C918B`, `0x004C9202`; `0x004C9029`, `0x004C90E8`; mod `view_zoom.cpp:146` | **9: `+0x26 = param`** | — (RHGame: przyciski zoomu) | lokalne |

Dodatkowo `Tick` `0x004C7633..0x004C7645`: gdy przed krokiem sekwencji zaznaczony walczył, po kroku nikt nie walczy
(`0x004E1890`) i `[tr+0x1F] != 0`, woła `0x004DE170(E, 1, 1, 1)` — `E+0x88 = E+0x89 = E+0x8A = 1`, `tr+0xAA = 1`,
`tr+0xA4 = tr+0xA2`, `tr+0x21 = tr+0x20`, `tr+0x94 = tr+0x84`. To jedyny w `Tick` zapis do zbioru F i do tłumacza
zależny od stanu wejścia gracza.

### 1.8 Wniosek i warunki
**Tak — osobne obiekty tłumacza są wykonalne** [K co do kodu; uruchomienie [N] → WP-10a]. Warunki:
1. Tworzyć po konstruktorze `RHGame` (hak na końcu `0x0050B640` albo pierwszy przebieg `Run`), pamięć z `0x006428B5`,
   wyzerowana, potem `0x00545BD0`; słuchaczy skopiować z żywego (albo `0x00547080` w kolejności silnik, RHGame).
2. Nigdy nie zostawiać podstawionego wskaźnika poza fazami co-op: destruktor `RHGame` skasowałby obiekt z
   `[0x6C0C4C]`, destruktor silnika zdjąłby słuchacza z obiektu z `E+0x68`. Przed destruktorem `RHGame` (hak
   `0x0050A020`) zwolnić własne obiekty: wyczyścić im wektor słuchaczy i wołać `0x00545ED0(obj, 1)` z zachowaniem
   i przywróceniem `[0x6C0C4C]` (destruktor go zeruje).
3. Podstawiać zawsze parę `[0x6C0C4C]` i `[E+0x68]` (kod używa obu w tej samej funkcji: `Tick` `0x004C7446` i
   `0x004C793E`). Ramki `Run` się nie podstawia — i dobrze: `Run` ma czytać żywy obiekt.
4. Zapis gry i hasz pełny wykonywać ze znanym obiektem w `E+0x68` (§1.5); `Reset` z zapisu trafia w ten obiekt.
5. `Reset` wpisuje `[0x6C1300]` do `+0x84` — po każdym kodzie 46 i po wczytaniu pozycję wskaźnika obiektów graczy
   ustawić kanonicznie (np. ostatnia z polecenia).
6. Zdarzenia logiki: reguła z §1.9.

### 1.9 Proponowana reguła trasowania zdarzeń, które nie przyszły z sieci
Zdarzenie wysłane do `0x005460C0` z wnętrza fazy poleceń albo taktu (nie „z drutu”):
- **ma argument = bohater drużyny** (kat. 2 kody 3, 11–16, 18–20, 22, 23, 26, 27, 30, 32, 33, 40 z `arg ≠ 0`):
  wykonać w widoku gracza trzymającego tego bohatera (jego tłumacz, zaznaczenie, F), a gdy nikt go nie trzyma — w
  widoku świata. Tabela blokad jest stanem wspólnym, więc wybór jest ten sam wszędzie.
- **kat. 0 kody 28, 29, 46** (i 39 ze skryptu): wykonać raz w widoku świata ze słuchaczami, a potem to samo
  zdarzenie podać tłumaczowi każdego gracza i żywemu **z ukrytymi słuchaczami** (ich `+0x23`, `Reset`, `+0x17`
  mają iść razem; `Run` czyta `+0x23` z żywego).
- **kat. 2 z `arg = 0` z logiki** (13, 18, 22, 32, 33): najpierw tłumacz każdego gracza z ukrytymi słuchaczami
  (jego warunki „czy coś zaznaczone” mają widzieć jeszcze stare zaznaczenie gracza), potem świat ze słuchaczami
  (zaznaczenie = suma).
- Blok `Tick` `0x004C7633` (§1.7): albo świadomie pominięty (świat ma `+0x1F = 0` — po walce puszczenie przycisku
  trzymanego od gestu zadziała jak zwykłe kliknięcie; to zmiana zachowania, nie rozjazd), albo odtworzony po takcie
  dla każdego gracza z jego `+0x1F`. Decyzja sesji głównej.

---

## 2. Q12 — odczyty widoku w `Tick` i jego funkcjach

Przeszukane: wszystkie instrukcje z przesunięciem `0x4728..0x4767` (359 miejsc w 49 funkcjach; dwa trafienia to
tabele skoków: `0x00474877`, `0x004792FB`), `0x4768..0x4797`, `0x4898`, `0x48C0`, `0xD0..0xD8`.

Układ bloku: `+0x4728` viewport (w, h), **`+0x4730` rozmiar mapy** (stała poziomu, pisana w `0x004C2EFB`; to nie
widok), `+0x4738` kamera, `+0x4740` kopia kamery, `+0x4748` cel kamery po przycięciu (−1 = brak), `+0x4750` cel
surowy, `+0x4758` prędkość z rozkazu (u16), `+0x475C` zoom, `+0x4760` poprzedni zoom, `+0x4764` cel zoomu (−1 = brak),
`+0x4768` animacja zoomu trwa, `+0x476C` przesunięcie śledzonego na ekranie, `+0x4774` prędkość przewijania,
`+0x477C` licznik kroków śledzenia, `+0x4788/+0x478C` powierzchnie animacji, `+0x4790/+0x4791` zoom w toku,
`+0x4792/+0x4793` „zoomuj dalej”, `+0x4898` indeks kroku zoomu, `+0x48B8` krok przewijania, `+0x48C0` stan
odświeżania, `+0x48D0`.

**Czytane albo pisane w kontekście taktu** [K]:
| Miejsce | Pola | Co robi |
|---|---|---|
| `Tick` `0x004C7479`, `0x004C74A4`, `0x004C74C9` | R `+0x4738`, `+0x4728`, `+0x475C` | prostokąt dla dróg → `0x004D23D0` → `0x005532A0` (znane) |
| `Tick` `0x004C724E`, `0x004C7263` | R `+0x4790`, `+0x4791` | zamrożenie (znane) |
| `Tick` `0x004C7270` | R `[E+0xD0]` | **nie jest widokiem**: bajt z pliku zapisu (`0x004C4A84`), poza konstruktorem (`0x004BED6D`) i wczytaniem nikt go nie pisze — stan symulacji |
| `Tick` `0x004C730A`, `0x004C73B0` → `0x004C8120` → `0x004C7F60` → `0x004DB7F0` | R `+0x475C`, `+0x4728`, `+0x472C`; W `+0x4738`, `+0x473C`, `E+0x72`, `E+0x73` | wyśrodkowanie kamery na bohaterze przy końcu misji (`[E+0x4A40]`, lista `E+0x495C`); potem `Tick` zwraca 1 |
| `0x005C7AC0` (z `Tick` `0x004C7650`, obiekt `E+0x4668`) | R `[E+0x4719]` (`0x005C7D7E`), `[E+0xD8]` (`0x005C7D86`) | znacznik typu 8 znika, gdy kamera przestała śledzić jego element; **typy 5 i 6 wołają `rand()`** (`0x005C7C40`, `0x005C7C7A`, `0x005C7CA1`) |
| wykonawca rozkazów `0x004CA410`, typ 6 (`0x004CA5FB`) | W `+0x45AC`, `+0x4750`, `+0x4748`, `+0x4758`, `+0x45B0`, `+0x45B4`; przez `0x005758D0` R `+0x4728`, `+0x472C`, `+0x475C`, `+0x4730/4` | ruch kamery do punktu; przy `[E+0xD1] == 1` od razu W `+0x4738` |
| `0x004CA410`, typ 7 (`0x004CA740`) | W `+0x4738`, `+0x48D0`; `0x005758D0` | skok kamery |
| `0x004CA410`, typ 8 (`0x004CA7D2`) | W `+0x4764`, `+0x45AC` | zoom do wartości |
| `0x004CA410`, typy 6, 7, 13, 14 → `0x004D90B0` | R `+0x4738`, `+0x4728`, `+0x475C`; W `+0xD8`, `+0x4719`, `+0x476C`, `+0x477C`; gdy element poza prostokątem widoku (`0x00608400`) → `0x004C8120` | śledzenie elementu (§3) |
| `0x005758D0` (z wykonawcy i z natywnych) | R viewport, zoom, rozmiar mapy; **W `+0x475C = 1.0`** (`0x005759C9`), gdy mapa mniejsza od widoku w obu osiach | przycięcie celu kamery |
| natywne skryptów #18 `0x00571270`, #19 `0x00571330`, #20 `0x005713F0` | W `+0x4750`, `+0x4748`, `+0x45B0` / `+0x4738`, `+0x48D0` | ruch / skok kamery ze skryptu (bez rozkazu) |
| natywna #21 `0x00571200` | W `+0x4764` | cel zoomu ze skryptu (tylko 0.5, 1.0 albo 2.0 — stałe `0x006775D8`, `0x0067749C`, `0x006774F4`) |
| natywna #148 `0x00575530` | R `+0x475C`, adres `E+0x4738` → `0x005A8700` | pozycja słuchacza dźwięku = kamera + zoom |

**Nie w takcie** [K]: `+0x4898`, `+0x48C0` — tylko rysowanie (`0x004C8380`, `0x004CFCE0`), funkcje zoomu
(`0x004DBDB0`, `0x004DBE40`), `0x004DB8C0`, warunek zapisu `0x004C7C90`, `Serialize`. `ScreenToWorld 0x004DEE70`,
`WorldToScreen 0x004DEEB0`, strefa `0x004DEBF0`, najechanie `0x004DD410`: wołane ze słuchaczy, z rysowania i **z
wczytywania** (`0x004C5F3D`, `0x004C6008`, strefa `0x004C5F49`, `0x004C6014`, przycięcie kamery `0x004C5E8C`,
`0x004C5F00`). Getter `0x004D2340` ma gałęzie „zoom w toku” (id 0xB / 0xC), ale wszystkie 14 wywołań podaje 0xF.
Obiekt widoku `[0x006C0814]` (kopia kamery i zoomu dla rysowania): 17 odwołań, wszystkie w funkcjach rysujących
(slot `+0x24`, `0x004D4300`, `0x004D5E90`, `0x0057D260`, `0x0058EA70`, `0x005C7560`) i `0x00417580`.
`Serialize` przy trwającej animacji zoomu sam ją przerywa (`0x004C46C7..0x004C4773`).

[N]: odczyty przez wskaźniki przekazane dalej (słuchacz dźwięku `0x005A8700`), metody wirtualne, do których
statycznie nie da się dojść od `Tick` — pułapki A1.6. Lista pól do pułapek: `+0x4738`, `+0x473C`, `+0x4728`,
`+0x472C`, `+0x475C`, `+0x4719`, `+0xD8`, `+0x4764`, `+0x4748`, `tr+0x1F`, `tr+0x17`, `tr+0xA2`, `tr+0x20`, `tr+0x26`.

---

## 3. Q13 — krok kamery `0x004CDFC0` i rozkazy kamery

`0x004CDFC0`: `thiscall(E)`, `ret`, prolog `55 8B EC 83 E4 F8 6A FF 68 AC CE 65 00`; jedno wywołanie `0x004C83F7`
(początek `RHEngine::Update 0x004C8380`) [K].

**Co robi** [K]:
1. Śledzenie (`[E+0xD8] != 0` i `[E+0x4719] == 1`): gdy śledzony jest postacią gracza (`[el+4] & 0xF == 4`) i
   `vtbl[0x48]()` albo `[el+0x1CE]` → **`[E+0xD8] = 0`, `[E+0x4719] = 0`** (`0x004CE051..0x004CE057`). Inaczej liczy
   prędkość przewijania z pozycji i prędkości elementu, `E+0x476C`, zoomu i `el->vtbl[0x2C]()`, w `E+0x4774`,
   `[E+0x477C] = 15`; kolejne wywołania: `[E+0x477C]--`, `E+0x48B8 = E+0x4774`, `0x004CEC60` (przesunięcie kamery
   z przycięciem), `0x004DB8C0`.
2. Bez śledzenia: `[E+0x4764] == [E+0x475C]` → `+0x4764 = −1` i **`[E+0x45AC]->vtbl[0xC](0, 1)`, `[E+0x45AC] = 0`**
   (`0x004CE7B1..0x004CE7CD`). Cel zoomu różny od zoomu i `[E+0x4768] == 0` → wysyła przez `[E+0x68]` kat. 0 kod 5
   albo 6 z parametrem 1 (`0x004CE826..0x004CE842`, `0x004CE882..0x004CE89E`), a gdy zoom niemożliwy
   (`0x004C7CD0` / `0x004C7CF0`) — cel = bieżący zoom.
3. `[E+0x4793]` / `[E+0x4792]` → kolejne kat. 0 kod 6 / 5 (`0x004CE8DE`, `0x004CE928`; drugi przez getter).
4. Cel kamery `E+0x4748 ≠ −1`: krok w stronę celu (prędkość `[E+0x4758]` albo tabela `E+0x4818[[E+0x45B4]]` →
   `[E+0x45B0]`), `0x004CEC60`; gdy kamera nie ruszyła albo cel = kamera → cel = −1, `[E+0x45B0] = 1.0`,
   `[E+0x48D0] = 0` i **zakończenie rozkazu** `[E+0x45AC]` (`0x004CEB3F..0x004CEC02`).

**Typy rozkazów w `0x004CA410`** (`thiscall(E, element sekwencji)`, `ret 4`; typ = `[se+0x10]`; tabela
`0x004CAA74` / `0x004CAA30`) [K]:
| Typ | Adres | Działanie |
|---|---|---|
| 4 / 5 | `0x004CA45F` / `0x004CA4A1` | kat. 0 kod 28 / 29 (blokada wskaźnika, §1.7); koniec od razu |
| **6** | `0x004CA5FB` | ruch kamery: kończy poprzedni `[E+0x45AC]`, **`[E+0x45AC] = se`**, `0x004D90B0(0)`; przy `[E+0xD1] == 1` kamera od razu i koniec (`0x004CA61D..0x004CA69B`); inaczej cel `+0x4750`, `+0x4748`, prędkość `+0x4758`, `[E+0x45B0] = 2.0` — **czeka na krok kamery** |
| **7** | `0x004CA740` | skok kamery; koniec od razu |
| **8** | `0x004CA7D2` | zoom: `[E+0x4764] = wartość`, **`[E+0x45AC] = se`** — czeka na krok kamery |
| 9 | `0x004CA5D2` | `[0x6C0C50]->0x0054B150(…)` |
| 11 | `0x004CA8F2` | dopisanie do listy czekających `E+0x4C38` (obsługa na końcu `Tick`) |
| 12 / 16 | `0x004CA809` / `0x004CA898` | **okno** `0x0052B100(se)` / `0x0053A1A0(se)` (nie przy `[E+0xD1]`), koniec, kat. 0 kod 46 |
| **13** | `0x004CA966` | śledź element `[se+0x64]`: `0x004D90B0(el)`; koniec od razu |
| **14** | `0x004CA9A6` | przestań śledzić; koniec od razu |
| 15 | `0x004CA9D9` | wywołanie skryptu `0x00404380` |
| 17 / 18 | `0x004CA944` | `0x00576C30` |
| 79 / 80 | `0x004CA4D8` / `0x004CA577` | kat. 2 kod 26 / 27; `[pc+0x4E8] = b` + kat. 2 kod 11 / 12 |
| 175 | `0x004CA863` | `0x004BA4E0` |

`[E+0xD1]`: poza konstruktorem (`0x004BF047`) nikt go nie pisze; czytają `Run` `0x005100E5`, `0x005106C1`,
`Update` `0x004C83FC` i wykonawca. `[E+0xD0]`: §2.

`0x004D90B0` (`thiscall(E, el)`, `ret 4`): `el == 0` → `[E+0x4719] = 0`; inaczej liczy prostokąt widoku (kamera,
viewport − (0, 80), zoom), pomija martwych, `[E+0xD8] = el`, **gdy element jest poza prostokątem → `0x004C8120`**
(wyśrodkowanie), `E+0x476C` = (pozycja − kamera) · zoom, `[E+0x4719] = 1`. Wołana z wykonawcy (4×), z najechania
przy `[tr+0x1A]` (`0x004DD508`), z obiektu gamepada. `[E+0xD8]`, `[E+0xD4]`, `[E+0x4719]` są w pliku zapisu
(`0x004C567E`, `0x004C568D`, `0x004C4BBC`).

**Odpowiedź: tak, takt czyta pola zmieniane przez tę funkcję z rysowania** [K]: `[E+0x4719]` i `[E+0xD8]`
(`0x005C7AC0`, znacznik typu 8 w serializowanym obiekcie `E+0x4668`), `[E+0x45AC]` (wykonawca kończy poprzedni
rozkaz, jeśli rysowanie jeszcze go nie skończyło), `+0x4738` i `+0x475C` (prostokąty), `+0x4764` i `+0x4748` (pisane
z obu stron). Kończenie rozkazu po takcie (§4.2 planu) usuwa zależność od `[E+0x45AC]`; zostają `[E+0x4719]` /
`[E+0xD8]` i cele — §9 pkt 7.

---

## 4. Q2 — lista rysowania i testy trafienia

- **Budowa** [K]: `0x004D1D00` (`thiscall(E)`, `ret`; `64 A1 00 00 00 00 6A FF 68 28 D4 65 00`), jedno wywołanie
  `0x004D113B` w rysowaniu obiektów `0x004D0A10`. Sortuje wektor `E+0x49D8` (`[E+0x49DC]..[E+0x49E0]`) funkcją
  `0x004E6690` z porównaniem `0x004D1800` → `0x00462A30`, czyści wektor `E+0x48F8` (`+0x48FC` początek, `+0x4900`
  koniec) i wypełnia go elementami z `E+0x49D8` i z wektora `E+0x4998` (kolejność względna przez `0x004AA980`).
  Wektory źródłowe wypełnia dodanie i usunięcie elementu (`0x004D8460`, `0x004D88E0`) — to **wszystkie** elementy
  rysowalne, bez odsiewania kamerą; `0x004D1D00` nie czyta żadnego pola widoku.
- **Zależy więc nie od kamery, tylko od chwili ostatniego rysowania**: od pozycji elementów w tamtej klatce (z
  pozycjami pośrednimi `SmoothMotion`) i od tego, czy od tamtej pory był takt. `0x004D88E0` nie usuwa wskaźnika z
  `E+0x48F8` — po takcie bez rysowania lista może zawierać element już zwolniony.
- **Czytelnicy** [K]: `0x004C7D80`, `0x004CC100` (kursor), `0x004CCAD0` (klik), `0x004CD600`, `0x004DF070`,
  `0x004D0A10`.
- **„Element w punkcie”** [K], wszystkie `thiscall(E, Vec2* świat, int tryb, Element** wynik)`, `ret 0xC`, wynik
  `al`: **`0x004C7D80`** — lista rysowania od końca, `el->vtbl[0x18](pos, pierwszyZaznaczony, tryb)`; **zwraca 0 bez
  szukania, gdy nic nie jest zaznaczone**; `0x004C7E10` — wektor drużyny `E+0x493C`; `0x004C7EB0` — wektor
  `E+0x495C`. Wynik zależy od: kolejności listy, pierwszego zaznaczonego, `[tr+0x20]` (wewnątrz slotu `+0x18`),
  stanu elementów.
- **Element pod kursorem z ostatniego rysowania**: nie ma takiego pola. Najechanie `0x004DD410`
  (`thiscall(E, Vec2* świat)`, `ret 4`; z rysowania `0x004D0A7B` i z kat. 0 kodów 13 / 16) stawia elementowi
  `[el+0x92] = 1`, `[el+0xA0] = 0`, `[el+0xA4] = rodzaj` (9 miejsc) i wybiera kursor. **`[el+0x92]` czytają
  wyłącznie funkcje rysujące** (`0x00486C75`, `0x00486D62` w slocie `+0x24`; `0x00491439` w `0x004913F0` wołanej z
  `0x004D12CC`; `0x004915D9`; `0x004A8593`, `0x004A8703`), które go też kasują (`0x00486DF9`, `0x00491547`,
  `0x004A87BF`); piszą go także logika (`0x00476891`), metody slotu `+0x1C` (kursor) i skrypt (`0x0057923C`).
  Funkcje kliknięć liczą trafienie od nowa.
- Najechanie z rysowania ma skutki poza znacznikami: przy `[tr+0x15]` / `[tr+0x19]` woła `0x004D9330(E, el, 0)`
  (`[E+0xD4] = el` — czyj stożek widzenia pokazać; przy fladze `[0x006C068D]` wysyła sekwencję), przy `[tr+0x1A]`
  — `0x004D90B0`; zeruje `E+0x471A` (4 miejsca), a `0x004CC100` pisze `E+0xC4`, `E+0xC8`.

Zalecenie: na początku fazy poleceń, po przywróceniu prawdziwych pozycji, wołać `0x004D1D00(E)` — lista jest wtedy
ta sama na każdej maszynie i nie zawiera zwolnionych elementów. Plan B z §4.4 planu (rozstrzyganie celu u nadawcy)
ma gotowe funkcje `0x004C7D80` / `0x004C7E10` / `0x004C7EB0`.

---

## 5. Q4 — kody zdarzeń

Obiekt zdarzenia [K]: `+0` vtable (`0x00679B64` kat. 0, `0x00679B68` kat. 1, `0x00679B6C` kat. 2), `+4` kategoria,
`+8` parametr, `+0xC` kod / podtyp, `+0x10` `Vec2` (kat. 1) albo argument (kat. 2). Konstruktory: `0x005490F0(kod)`,
**`0x005490A0(kod, param)`** (kat. 0 z parametrem; planu nie było), `0x00549120(podtyp, Vec2*)`,
`0x005491A0(podtyp, Vec2*, flagi)`, `0x00549250(kod, arg)`, `0x005492A0(kod, arg, param)`. Tłumacz bywa, że pisze
do zdarzenia (`[ev+8]` przy kat. 2 kodzie 23 i kat. 0 kodzie 39).

Tabele tłumacza [K] — **cztery**, plan wymienia trzy: kat. 2 przed rozesłaniem `0x00546F88` / `0x00546F50` (kody
5..31), **kat. 0 przed rozesłaniem `0x00546FF8` / `0x00546FA4` (kody 9..46)**, kat. 2 po `0x00547034` / `0x00547020`
(6..18), kat. 0 po `0x00547058` / `0x00547044` (15..40). Słuchacz silnika: kat. 2 `0x004DCD84` / `0x004DCD2C`
(1..40), kat. 0 `0x004DCDE8` / `0x004DCDAC` (1..46). RHGame: kat. 2 `0x00512B34` / `0x00512AD8` (1..42), kat. 0
`0x00512BB0` / `0x00512B60` (7..46).

Slot akcji bohatera ma zakres **0..2** (`0x0049D590`, `0x0049D5C0`: tablica `[[pc+0x5FC]+0x48 + 4·slot]`; pola
`[pc+0x508+slot]`, `[pc+0x50B+slot]`, `[pc+0x514+4·slot]`, `[pc+0x52C+4·slot]`). Identyfikator akcji = jedna z trzech
wartości tej tablicy (z aliasem 0xD → 0xE).

### 5.1 Kategoria 1 (wskaźnik)
| Podtyp | Źródło | Tłumacz | Silnik | Klasa |
|---|---|---|---|---|
| 1 ruch | `Run` `0x0050FB6A` (raz na obieg, gdy mysz się ruszyła) | przy `+0x23` porzuca; gdy `+0x1F`, `+0x15 == 0`, `+0xA2 == 0` i `0x004E1890` → punkt do śladu (limit 350); `+0x8C = +0x84`, `+0x84 = pozycja` | gdy `[E+0x6C]`: `ScreenToWorld` + strefa | SYMULACJA (ślad, `+0x84`) |
| 2 | `Run` `0x0050FB08`, tylko gdy `[0x006C12C1] == 1` (ustawia kat. 0 kod 30) | param 2 → nic; 1 → `+0x2A++` (do 6); inne → `+0x2A--`; nigdy nie rozsyła | — | SYMULACJA; param ∈ {0, 1, 2} |
| 3 przyciski | `Run` `0x0050FBF6` (gdy okno nie przejęło), gamepad | przy `+0x23` porzuca; flagi `& 0x49`: 0x01 puszczenie (`+0xA4`, `+0x21`, `+0x94` albo zjada `+0xAA`), 0x08 dwuklik (przywraca `+0xA2`, `+0x20`, `+0x84` z pierwszego kliknięcia), 0x40 trzymany (start śladu); `& 0x92`: 0x02 / 0x10 → `+0xA4 = 0` | gdy `[E+0x6C]`: 0x01 → `0x004DE290`, 0x08 → `0x004DE5E0`, 0x40 → `0x004DDFB0`; 0x02 / 0x10 → przy `+0x15` / `+0x19` `0x004D9330`, inaczej `0x004DE840`; 0x80 → `0x004DE1E0` | SYMULACJA; flagi ⊆ 0xDB, pozycja skończona |

### 5.2 Kategoria 0
| Kod | Źródło | Tłumacz | Silnik / RHGame | Klasa |
|---|---|---|---|---|
| 1–4 | klawisze (trzymane), kółko `0x00517900`, gamepad | — | przewijanie `0x004DB920`, `0x004DBC90`, `0x004DBB70`, `0x004DBA50` (piszą `E+0x6D..0x70`, `E+0x471A`) | LOKALNE |
| 5, 6 | klawisze, kółko, HUD `0x00510A28`, **krok kamery** | — | zoom | LOKALNE |
| 7, 8 | rysowanie `0x004C9029`, `0x004C90E8` | — | RHGame `[pGame+0x5F]`, `[+0x60]` → `0x00513E60` w `Run` | LOKALNE |
| 9, 10 | rysowanie, mod | 9: `+0x26 = param` | RHGame `0x005139E0`, `0x00513A20` (przyciski zoomu) | LOKALNE (psuje `+0x26` żywego tłumacza — bez znaczenia, gdy klik idzie przez tłumacz gracza) |
| 11, 12 | klawisze, `Run` `0x005101A7`, `0x00510156` | 12: najpierw kat. 2 kod 6 (0, param 1) | RHGame `0x00512CB0` zapis, `0x00512EB0` odczyt (pytanie `0x00545670`) | gospodarz: sesja; klient: BLOKADA |
| 13 / 16 | klawisz `+0x16C` wciśnięty / puszczony | `+0x14 = 1 / 0` | odświeżenie strefy i najechania | SYMULACJA (stan tłumacza gracza) |
| 14 / 17 | klawisz `+0x17E` | `+0x15 = 1 / 0` | — | SYMULACJA |
| 15 / 18 | klawisz `+0x176` | 15: `+0x16 = 1`, `+0xA6 = +0xA2`; po: 22(0,0). 18: porzuca przy `+0x16 == 0`; po: 22(0, `+0xA6`) | 15: zaznaczonym `[pc+0x504] = [pc+0x500]` | SYMULACJA |
| 19 | klawisz `+0x190` | przełącza `+0x1C` | — | LOKALNE (licznik klatek) |
| 20, 22, 25, 32, 43 | 20: klawisz `+0x194`; reszta bez nadawcy | — | nikt nie obsługuje | LOKALNE / odrzucić z sieci |
| 21 | klawisz `+0x18E` | przełącza `+0x18` | — | BLOKADA |
| 23 | klawisz `+0x188` | przełącza `+0x22` | `Run`: zrzuty klatek przy flagach deweloperskich | LOKALNE |
| 24 | `0x005107DD` (wskaźnik nad oknem), mapa `0x0054C24E` | `+0x24 = 1` | `0x004DC260`: **`[E+0x6C] = 0`**, kat. 2 kod 42 | LOKALNE; `E+0x6C` z chwili nadania jest filtrem nadawcy (§9 pkt 1) |
| 26 / 27 | `0x00510963` / `0x00510E59`, `0x004D93CD` | `+0x19 = 1 / 0` | — | SYMULACJA |
| 28 / 29 | tylko logika i wczytanie | `+0x23` | §1.7; RHGame `0x00512A03`, `0x00513DF0` | z sieci odrzucić; trasowanie §1.9 |
| 30 / 31 | brak nadawcy w kodzie | `+0x28`, `+0x2A = 0`, `[0x006C12C1]` | — | odrzucić |
| 33, 34 | logika, tłumacz | 34 → 33 | RHGame `0x00513B00`, `0x00513D00` (HUD) | wewnętrzne |
| 35 | klawisz `+0x18A` | — | RHGame `0x00513670` (zrzut ekranu do pliku) | LOKALNE |
| 36, 37 | klawisz `+0x18C`, natywna #23; `0x00513964` | po 37: kat. 0 kod 46 | RHGame `0x005138B0`, `0x005139B0` | LOKALNE [N szczegóły → WP-30b Q8] |
| 38 | klawisz `+0x186` | — | RHGame `0x00513090` → menu pauzy `0x00512310` | LOKALNE (okno, §7) |
| 39 | klawisz `+0x16E`, natywna #107 | przełącza `+0x17`, `[ev+8] = wynik` | — | SYMULACJA w tłumaczu gracza (rysowanie czyta żywy); skrypty (#106 / #107) widzą wersję świata — do decyzji |
| 40 | klawiatura `0x00517CE4`, `0x00517D20`, `0x00517D5F` (trzy warunki na stałych klawiszach) | po: kat. 0 kod 46 | RHGame `0x00513070`: `CloseWindow(okno)` (minimalizacja), `[0x006A6D27] = 0` | LOKALNE — **ale kod 46 po nim resetuje tłumacz** |
| 41, 42, 44 | okno potwierdzenia `0x005368D0`: po odpowiedzi „tak” wysyła kat. 0 z kodem z `[okno+0xBC]` (`0x0053699E`) | — | 41: RHGame `0x00512A35` (start misji, stan 4); 42: silnik `0x004E3260` (ta sama funkcja, którą `Tick` woła w gałęziach końca misji, `0x004C708E`, `0x004C7201`, `0x004C72EB`…); 44: RHGame `0x0050E880` (ekrany końca misji) | gospodarz; który kod niesie które pytanie — [N] → WP-30c Q19, Q22 |
| 45 (param) | HUD `0x005DD3E5` (`0x005DD370`) | — | silnik `0x004E3100`: tylko przy rodzaju misji 8, znaczniki `[pc+0x92] = 1` bohaterom ze zdolnością 0x19 / 0x1A | LOKALNE (wygląd) |
| 46 | logika, wczytanie, tłumacz | `Reset` | §1.7; RHGame `0x00513A60` | z sieci odrzucić; trasowanie §1.9 |

### 5.3 Kategoria 2
| Kod | Źródło z wejścia | Tłumacz | Silnik | RHGame | Podmiot, zakresy |
|---|---|---|---|---|---|
| 1 | klawisz `+0x17A` (0), HUD (pc, slot) | — | `E+0x471A = 0`, 6(0,1), `[E+0x71]`; `0x004904C0(pc, slot)` dla pc albo całej drużyny — **woła krok sekwencji `0x0058BA60`** (`0x0049083B`) | `0x00513210`: panel; gdy nikt nie ma slotu → **wysyła 8(0, slot)** | bohater / drużyna; slot 0..2 (indeks bez kontroli: `0x004DC550`, `0x004D230D`) |
| 2 | `0x004907B8`, `0x004908D1` | — | — | `0x00513490` (panel) | bohater |
| 3 / 4 | HUD (pc, slot), `0x00510D92`…; klawisz `+0x17C` (4) | — | 6(0,1); `0x00490C80(pc, slot)`; 4 = sloty 0..2 | `0x00513390`: panel, **wysyła 8** | bohater / drużyna; slot 0..2 |
| 5 / 9 | HUD `0x005108DB`, `0x00510925`, `0x00514036`, `0x00514078` (0, param) | `+0x20 = 1`, `+0x26 = param`; 5 także `+0xA8 = +0xA2` | — | `0x005130C0`, `0x00513110` | gracz; param u16 |
| 6 | (wewnętrzny) | §1.7 | — | `0x00513150` | gracz |
| 7 | tłumacz po 13–18 | — | — | `0x005131D0` | — |
| 8 | RHGame (wyżej) | — | `0x004DBED0`: `0x00490910(pc, param)` dla całej drużyny | `0x00513360` | drużyna |
| 10 | HUD (pc, slot) | — | znacznik `0x005C77F0(E+0x4668, pc, param, 1)`; indeks `[pc+param·4+0x538]` bez kontroli | — | bohater / drużyna |
| 12 | `0x004D9038` | sprawdza, czy arg jest jedynym zaznaczonym → 22(0,0) | → 18(arg) | panel | bohater |
| 13 / 14 | klawisze 1–5 (14, pc), „wszyscy” (13, 0), portret (14), klik w bohatera, gamepad | `0x004C7F50(pc)`, inaczej porzuca; `+0x16 = 0`, `+0xA4 = +0xA6 = 0`; przy `+0x14` zamienia na 15 / 16; zaznaczony już → 19(pc), `[pc+0x604] = 0`, `[pc+0x48A] = 1`; **arg 0 → 15 dla każdego z drużyny**; po: kat. 0 33, 7, `+0xA8 = 0` | 18(0), `SelectPC(pc, 0, kod == 14)` | `0x00513520`, `0x00513620` (HUD; w obozie panel drużyny) | bohater (id z wektora drużyny) / 0 |
| 15 / 16 | tłumacz, ramka `0x004CDD91`, klik z modyfikatorem | `0x004C7F50`; `+0x16 = 0`; po jak wyżej | `SelectPC(pc, 1, kod == 16)` | jak wyżej | bohater |
| 18 | klawisz `+0x166` (0), portret (pc), ramka, klik | §1.7 | `0x004DC190` | `0x005134C0` | bohater / 0 |
| 19 | tłumacz | — | `0x004C8120` (kamera na bohatera) | — | LOKALNE co do skutku |
| 21 | klawisze `+0x170`, `+0x172`, `+0x174` (param 0, 1, 2) | wymaga dokładnie jednego zaznaczonego; `[[pc+0x5FC]+param·4+0x48]` **bez kontroli zakresu** (`0x005461D0`); `0x005D9A20(panel, param)` → 22(pc, id); sam nie jest rozsyłany | — | — | gracz; **param 0..2** |
| 22 / 25 | HUD (pc, id), `0x005DA000` (0,0), gamepad, tłumacz | §1.7; brak slotu → `0x0049D590` daje −1 i tłumacz czyta `[pc+0xFFFF+0x508]` (`0x00546294`, `0x00546318`) | `0x004DCFD0` | `0x0048A970` (pusta) | bohater / zaznaczeni; **id = 0 albo jedna z trzech akcji bohatera** |
| 23 | logika | §1.7 | `0x004DCE20` | — | bohater |
| 26 / 27 | logika | §1.7; 26 indeksuje `[pc+param+0x508]` bez kontroli | 26: `E+0x471A = 0` | `0x00513D70`, `0x00513DA0` | bohater; slot 0..2 |
| 30 / 31 | logika (`0x0049D723`) | `+0x16` przy `+0xA2 ≠ 0` | — | `0x00513D10`, `0x00513D30` | bohater |
| 35 / 36 | HUD (pc, n) | — | nowa sekwencja `0x005866A0(1, 0x67, pc)` z parametrami → `0x0058A940` | — | bohater |
| 37 | HUD `0x005109A5` (0,1), `0x005109EA` (0,0), gamepad | — | `0x004D21B0(E, param ≠ 0, [tr+0x20])` | `[pGame+0x61]` / `[+0x62]` | zaznaczeni |
| 38 | klawisz `+0x192` | — | `ScreenToWorld` + `0x004CDAB0` (czyta `E+0xC4`, `E+0xC8`) | — | zaznaczeni |
| 39 | portret `0x005D839F` (pc) | — | dźwięk `0x005A88E0`, `[pc+0x5EC] = 100` | — | bohater |
| 40 | tylko `Tick` | — | `0x004E2390` | — | odrzucić z sieci |
| 41 / 42 | `0x004E3C7C` (rysowanie / najechanie), `0x004DC287` | — | — | `0x00512BE0` / `0x00512C90` (panel przy postaci) | LOKALNE |
| 11, 20, 28, 29, 32, 33 | tylko logika / skrypt | — | §1.7 | 11 / 12: panel | odrzucić z sieci |

Argument-wskaźnik: we wszystkich znalezionych konstruktorach kat. 2 argument to 0, bohater drużyny (`E+0x493C`) albo
— w `0x0047C9FD` (kod 22) i `0x004E3C7C` (41 / 42) — inna postać świata. Nazywać go id elementu `[el+0xC]`; z sieci
przyjmować tylko 0 albo bohatera z wektora drużyny.

### 5.4 Co wejście wysyła z poziomu zerowego (kandydaci na polecenia) [K]
Źródła: `Run` (`0x0050FB08`, `0x0050FB6A`, `0x0050FBF6`, `0x00510156`, `0x005101A7`), klawiatura `0x00517AF0`, kółko
`0x00517900`, mysz i HUD `0x005107A0`, `0x00513FF0`, portrety `0x005D7EA0`, panel `0x005D9F00`, mapa `0x0054C1E0`,
przyciski paneli z gotowymi zdarzeniami (budowane w `0x0048F280`, `0x0048FA30`), okno potwierdzenia `0x005368D0`.
- **SYMULACJA** (idą w ramce): kat. 1 podtypy 1, 2, 3; kat. 0 kody 13–18, 26, 27, 39; kat. 2 kody 1, 3, 4 (slot),
  5, 9 (param), 10, 13 (0), 14 (pc), 18 (pc / 0), 21 (slot), 22 (pc, id) / (0, 0), 35, 36, 37, 38, 39.
- **LOKALNE** (żywy tłumacz, nic w ramce): kat. 0 kody 1–10, 19, 20, 23, 24, 35–38, 40, 45; kat. 2 kody 41, 42;
  kod 19 kat. 2 (kamera na bohatera) powstaje jako następstwo zaznaczenia i jego skutek jest lokalny.
- **Sesja / tylko gospodarz**: kat. 0 kody 11, 12, 41, 42, 44. **BLOKADA**: kat. 0 kod 21.
- Z rysowania przychodzą na poziomie zerowym także: kat. 0 5 / 6 (krok kamery), 7–10 (`Update`), 27
  (`0x004D93CD` z najechania), kat. 2 41 / 42 — klasyfikować po kodzie, nie po źródle.

---

## 6. Q1, Q3, Q5

### 6.1 Q1 — zbiór F [K]
Pola `E`, które piszą słuchacz silnika i funkcje akcji (z obu skanów: śledzenie rejestru `this` i przesunięcia):
| Pole | Zapis | Odczyt | Uwagi |
|---|---|---|---|
| `+0x6C` wejście włączone | `0x004DC260` (= 0, kat. 0 kod 24), `0x004DEBE0` (= 1, **z rysowania** `0x004D15B4`), wczytanie | słuchacz (kat. 1, kat. 0 13 / 16), rysowanie | |
| `+0x6D..+0x70` | funkcje przewijania; `Update` czyta i kasuje | rysowanie | LOKALNE |
| `+0x71` | słuchacz kodu 1 (`0x004DC50B`, `0x004DC570`) | RHGame `0x00513327` (dźwięk) | |
| `+0x72`, `+0x73`, `+0x74`; `+0x78`, `+0x80` (`Vec2` ramki) | `0x004CDCC0`, `0x004CDE00`, `0x004DDFB0`, `0x004DE290`, `0x004DE5E0`, `0x004DE840`, `0x004DE1E0`, `0x004DCFD0`, kat. 0 kod 46, `0x004C7F60`, **rysowanie `0x004D0400`**, wczytanie | `Run` `0x0050FA7A`, kursor, rysowanie, `0x004E3C20` | |
| `+0x88`, `+0x89`, `+0x8A` | `0x004DE290`, `0x004DE840`, `0x004DE5E0`, **`0x004DE170` (także z `Tick`)**, `0x004E2390` (`+0x88`, kod 40), kat. 0 kod 46 | klik, przeciąganie, rysowanie | |
| `+0x8C` | `0x004CCAD0` (14×), `0x004E1A40` | akcje, kursor, najechanie, rysowanie | |
| `+0x90` | `0x004DE290`, `0x004DE5E0`, `0x004E04C0` | `0x004E04C0` | |
| `+0xC4`, `+0xC8`, `+0xCC` strefa | `0x004DEBF0` (słuchacz, **rysowanie**, **wczytanie**), `0x004CC100`, `0x004E3720` | akcje, `0x004CDAB0`, rysowanie | |
| `+0xD4` czyj stożek pokazać | `0x004D9330` (`0x004D940B`) | rysowanie `0x004D0A10`, `0x004D4300` | w pliku zapisu |
| `+0xD8`, `+0x4719` | `0x004D90B0`, krok kamery | krok kamery, `Tick` (`0x005C7AC0`), gamepad | §3 |
| `+0x4718` | wczytanie `0x004C5E23` | rysowanie `0x004D0E22` | |
| `+0x471A`, `+0x471B`, `+0x471C`, `+0x4720`, `+0x4724` uzbrojona akcja | `0x004DCFD0`, `0x004DCE20`, słuchacz (kody 1, 3, 4, 25 / 26, kat. 0 28), przewijanie, **rysowanie i najechanie** (`0x004C86F4`, `0x004CF6B6`, `0x004CFD96`, `0x004DD596`…) | akcje `0x004DF7B0`…`0x004DFE70`, rysowanie | w pliku zapisu |
| `+0x4A04..+0x4A18` pamięć kursora listy zaznaczonych | każdy, kto listę przegląda (także rysowanie i HUD) | — | pamięć podręczna, bez znaczenia dla wyniku |

**`+0x49E0` nie należy do F** — patrz §9 pkt 1. Logika taktu z tych pól czyta tylko to, co opisuje §1.7 (blok
`0x004C7633`) i §3 (`+0x4719`, `+0xD8`). Dowód negatywny dla wywołań wirtualnych: [N] → pułapki / test dwóch
instancji (WP-31a).

### 6.2 Q3 — lista zaznaczonych `E+0x49F8` [K]
- **Zmiany struktury** (wstawienie, usunięcie, licznik `+0x4A00`): tylko `SelectPC 0x004DBF20`, `0x004DC190` i
  wczytanie (`0x004C46AD..0x004C46C3`). Wszystko inne idzie zdarzeniami 13–16 / 18 przez tłumacza.
- `SelectPC` (`thiscall(E, pc, bool dodaj, bool potwierdź)`, `ret 0xC`): filtr `0x004C7F50`; bez „dodaj” czyści
  listę; **bohater z `vtbl[0x168]() != 0` trafia na początek listy, pozostali na koniec**; przy „potwierdź”
  `pc->vtbl[0x104](0xB, 0, 0xFF)`; potem przy liczniku > 1: `0x004DCE20` dla każdego i 22(0,0), przy = 1:
  22(pc, `[pc+0x500]`).
- Filtr `0x004C7F50` to 12 bajtów (`8B 4C 24 04 E8 27 BB FC FF C2 04 00`) → `0x00493A80(pc)`: wolno zaznaczyć, gdy
  (`[pc+0x12]` albo flaga strefy `0x2000`) i nie (`vtbl[0xF8]()` i `[pGame+0x57]`) i nie `0x004860B0(pc)` i
  `[pc+0x4E8] == 1`. Wołający `0x004C7F50`: `0x004DBFA5`, `0x004DC022`, `0x00546540`, `0x005466F5`; **RHGame
  `0x00513520` woła `0x00493A80` wprost** (3×).
- **Kopia na czas przerywnika**: kat. 0 kod 28 zapisuje listę do `E+0x4A1C` (jest w pliku zapisu, `0x004C4C61`) i
  odznacza wszystkich; kod 29 zaznacza zapisanych z powrotem kodem 15 — przez tłumacza i filtr.
- **Logika czytająca „zaznaczony”**: `Tick` (martwy → 18), `0x004E1890` („czy zaznaczony walczy”; z `Tick`,
  tłumacza, `Run`, słuchacza), `0x00472070` (`find` → 18 / 22), `0x0047DC00`, `0x0047E1E0`, `0x0047EC10`,
  `0x0049B590`, `0x0049B9C0` (→ 18), `0x0049FE20`; natywne skryptów #248 `0x0057B4F0`, #250 `0x0057B5F0`,
  #258 `0x0057BED0` (zapytania), **#112 `0x00578710` — jedyna, która zaznacza: „wszyscy” (13, 0) albo „nikt”
  (18, 0)**. Budowa poziomu zaznacza jedną postać (13, `0x004C18EB`).

### 6.3 Q5 — tłumacz poza słuchaczami [K]
Tak, woła wprost: `0x004C7F50` (`0x00546540`, `0x005466F5`), `0x004E1890` (`0x00546A5F`), metody bohatera
`0x0049D590`, `0x0049D5C0`, **`0x0049D680` (ustawia `[pc+0x500]` i panel — zapis symulacji, `0x005462DB`,
`0x0054635D`)**, `0x005D9A20` (panel HUD); czyta `E+0x493C`, `E+0x4A00`, przegląda listę `E+0x49F8` (pisząc jej
pamięć kursora `E+0x4A04..0x4A18`), pisze `[pc+0x604]`, `[pc+0x48A]` (`0x00546649`), `[0x006C12C1]`, czyta
`[0x006C1300]`. Silnik bierze zawsze z `[0x006C0A88]`.

W drugą stronę — **symulacja poza `Tick`**:
- uchwyty słuchaczy wykonują rozkazy od razu: `0x0058A940` → `0x0058A3D0` → `0x00582530` → … → `0x00585B70` →
  wykonawca `0x004CA410`; uchwyt kodu 1 woła `0x0058BA60` (`0x0049083B`) — ten sam krok, który woła `Tick`;
- **`Run` `0x0050FF43..0x00510074`**: przy `[0x006C0691]` i `[pGame+0x58] == 0` ustawia `[pGame+0x58] = 1` i — gdy
  skrypt poziomu ma funkcję `PostInitialize` (`0x00639340`) — woła ją (`0x00404570(E+0x64)`, jedyne wywołanie
  `0x00510074`). Dzieje się to **po `RenderFrame`**, raz; `[pGame+0x58]` jest w pliku zapisu (`0x00511887`), więc
  po wczytaniu `Restart` (zapisany na starcie `Run`, przed pierwszym wykonaniem) funkcja biegnie ponownie.

---

## 7. Q11, Q15, Q16

### 7.1 Q11 — wątek drogi [K]
- `0x005547C0` (liczenie): zamknięcie po wywołaniach bezpośrednich to 140 funkcji; czytają zadanie `[0x006C0DA8]`,
  własne statyki `0x006C0C70..0x006C0DC8` (wynik w liście `0x006C0C78`), `[0x006C0AA8]` (`0x00556990`) i funkcje
  geometrii; **żadnego odwołania do `[0x6C0A88]` / `[0x6C0FA8]`, żadnego `rand`**, wywołań wirtualnych tylko w
  bibliotece (`0x00625380`…). Przez zadanie sięga do elementu `[req+0x1C]`. [N] czym jest `[0x006C0AA8]`.
- **Dopisywanie zleceń**: tylko `0x00552E00` (`thiscall`, `ret 4`), jedno wywołanie `0x0046809D` w `0x00467A50`
  (slot `+0x78` klasy bazowej elementu — wykonanie rozkazu). Zmiana czekającego zlecenia w miejscu: `0x00553760`,
  `0x00553850`, `0x005539A0` (z `0x0046BB80`, `0x0046BAB0`, `0x0046B9E0` — „przerwij akcję”, wołane z kliknięć i z
  logiki). Usunięcie: `0x00553100` (z `0x00588B20`). Skoro rozkazy wykonują się także w fazie poleceń (§6.3),
  zlecenia powstają też tam.
- `0x0055373A` to drugie miejsce zlecania wewnątrz `0x005532A0` (stan = 2, zadanie = głowa kolejki).
- **Wątek jest zatrzymywany i uruchamiany także w takcie**: `0x004D28E0` (`0x004D2938` stop, `0x00556230` zmiana
  danych nawigacji, `0x004D2962` start) — z aktualizacji elementu (`0x004AA2F0` slot `+0x28` → `0x00550070` →
  `0x0054FE50`), czyli przy zmianie mapy przejść. Start `0x005546E0` przy niepustej kolejce zleca zadanie poza
  `0x005532A0` (`0x005546F3..0x00554702`).

### 7.2 Q15 — uchwyty otwierające okno [K]
`0x0053BB80` (jedyny wołający: `DoModal 0x00544B80`) sam woła pętlę `0x0053C390` (`0x0053BBA9`) — jest blokujący.
`0x00545670` wołają: `0x00512FD5` (szybki odczyt) i ekrany menu (`0x0052ECEA`, `0x0053138D`, `0x0053150C`,
`0x0053F2DA`).
- RHGame: kat. 0 kod 12 → `0x00512EB0` → pytanie `0x00545670`; kod 38 → `0x00513090` → menu pauzy `0x00512310`;
  kod 44 → `0x0050E880` → `0x00544B80`; kod 11 → zapis.
- Silnik — **każdy uchwyt, który wysyła sekwencję** (`0x0058A940`) albo woła krok sekwencji, bo rozkazy typu 12
  (`0x0052B100`) i 16 (`0x0053A1A0` → `0x0053A0B0` → `0x0053A4C0` → `0x00544B80`) wykonują się od razu: kody kat. 2
  1 (`0x004904C0`), 13–16 (`SelectPC` → `0x004DCE20`), 22 (`0x004DEFA0`), 23, 35 / 36, 37 (`0x0046BAB0`), 38
  (`0x004CDAB0`), 40 (`0x004E2390`); kat. 1: klik, dwuklik, przeciąganie, prawy przycisk (`0x004DE290`,
  `0x004DE5E0`, `0x004DDFB0`, `0x004DE840`, `0x004D9330`) i gest (`0x004E1A40`). Które sekwencje faktycznie
  zawierają rozkaz okna, zależy od danych poziomu — [N], pomiar A3.2.
- Tłumacz sam okien nie otwiera.

### 7.3 Q16 — `0x00547600` [K]
`thiscall(tr, Vec2* pozycjaWalczącegoNaEkranie, Vec2* kierunek)`, `ret 8`, wynik 0..10. Czysta funkcja: czyta ślad
`tr+0x5C` (`0x00610CB0`, test przecięcia `0x006107E0`, pomocnicze `0x00547F00`, `0x00548050..0x005483B0`), niczego
nie pisze. Jedno wywołanie `0x004E1AED` w `ApplySwordGesture 0x004E1A40` (z `0x004DE2D0`), dla każdego zaznaczonego
z bronią (`[pc+0x268]`): pierwszy argument = **`WorldToScreen 0x004DEEB0`** pozycji bohatera (kamera, zoom, viewport
— z bloku widoku polecenia), drugi = `0x004135B0(pc)`.
Da się ją wołać przy nadaniu, ale wynik zależałby od pozycji bohatera sprzed D taktów — plan B zmienia zachowanie.
W wariancie głównym (wykonanie na tłumaczu gracza) wynik jest ten sam wszędzie pod dwoma warunkami: blok widoku z
polecenia i **wyłączone przeliczenie moda**: `Hook_SwingRecognise` (`ui_scale.cpp:864`) na czas wywołania mapuje
punkty śladu `ViewZoom::ScreenToFrame` według lokalnego stanu „lupy”. Łatka moda w `0x00546A68` (pomijanie
powtórzonych punktów) działa na każdym obiekcie tłumacza.

---

## 8. Dodatkowe fakty przydatne wykonawcom [K]
- `Run` w wewnętrznej pętli wejścia (`0x0050F9B1..0x0050FC34`): przy `[tr+0x23]` zeruje stan myszy; klawiatura
  `0x00517AF0(kbd, stan, 0xF)`; kółko `0x00517900`; menedżer okien `0x006192A0`; `0x005107A0(pGame, trafienie)`
  (mysz → zdarzenia HUD); potem kat. 1. Po takcie `0x00513E60` → `0x00513FF0` wysyła kat. 2 kody 5 / 9 ze stanu
  przycisków HUD.
- Klawisze → zdarzenia (`0x00517AF0`; pola kodów klawiszy `kbd+0x14C..+0x194`): wypis
  `tools\out\coop_30a\keys_events.txt`; skrót w tabelach §5. Większość zdarzeń idzie przy puszczeniu klawisza;
  modyfikatory (kat. 0 kody 13 / 14 / 15) przy wciśnięciu, przewijanie (1–4) przy trzymaniu.
- Funkcje natywne skryptów: tabela `[0x006C1944]`, 265 pozycji (`0x004075C0`), wywołanie `0x00635226`; maszyna
  skryptów `0x00639300` jest wołana z `Tick` (`0x00404180`), z aktualizacji elementów, z wykonawcy rozkazów, ze
  słuchacza (kod 40) i z `Run` (`PostInitialize`).
- Klasy elementów: vtable `0x00677710` (baza), `0x00677824`, `0x006779D0`, `0x00677BF8`, `0x00677DFC` (bohater),
  `0x00677FF4`, obiekty `0x00678184..0x00678AA0`. Sloty: `+0x18` test trafienia, `+0x1C` kursor / znacznik,
  `+0x20` akcja po kliknięciu, `+0x24` rysowanie, `+0x28` krok w takcie (`Tick` `0x004C75FA`), `+0x50` / `+0x54`
  krok sekwencji (`0x00585570`, `0x00585B70`), `+0x78` wykonanie rozkazu.
- Obiekt `E+0x4668` (znaczniki akcji; konstruktor `0x005C2240`, `Serialize 0x005C3A60`, krok `0x005C7AC0`, opis
  akcji `0x005C2EC0`): znaczniki powstają w funkcjach kliknięć i przy kat. 2 kodzie 10, są w pliku zapisu.

---

## 9. Sprzeczności z planem i proponowane zmiany

1. **§2.6, §3.2 (zbiór F), §2.7** — „20 → `[E+0x49E0] = arg`” i `+0x49E0` w F. Błąd przesunięcia: zapis
   `0x004DC92F` jest w słuchaczu (`this = E+0x60`), więc to **`[E+0x4A40]`** — stan symulacji („bohater zginął”):
   `Tick` `0x004C72FD` na tej podstawie kończy misję. `E+0x49E0` to koniec wektora `E+0x49D8`. *Zmiana:* usunąć
   `+0x49E0` z F; dopisać `+0x71`, `+0x78..+0x87`, `+0xD4`, `+0x471B`; zaznaczyć, że `+0x6C`, `+0x72..0x74`,
   `+0xC4..0xCC`, `+0x471A` pisze także rysowanie, a `+0xC4..0xCC` — wczytanie (z pozycji wskaźnika po `Reset`).
   `+0x6C` z chwili nadania traktować jako filtr u nadawcy (kat. 1 przechwycone przy `E+0x6C == 0` nie wysyłać).
2. **§2.13, §3.3, Q14** — „rejestracja słuchaczy przy `0x00546039`” nie istnieje. *Zmiana:* wpisać `0x00547080` /
   `0x00547230`, cykl życia z §1.4 i warunki z §1.8; do tabeli haków §3.8 dodać punkt na końcu konstruktora
   `RHGame` `0x0050B640` i na wejściu destruktora `0x0050A020` (tworzenie i zwalnianie obiektów graczy).
3. **§2.2, §3.5, §4.3** — plan nie wie, że tłumacz i RHGame serializują stan wejścia. *Zmiana:* dopisać §1.5;
   w SYNC: wczytywanie z tłumaczem świata i kompletem słuchaczy; po wczytaniu tłumacze graczy dostają 6 bajtów z
   pliku albo wartości kanoniczne (decyzja), `+0x84` kanonicznie; zapis u gospodarza wykonywać w ustalonym
   kontekście; w haszu pełnym 6 bajtów tłumacza albo zamaskować, albo liczyć zawsze z tłumaczem świata.
4. **§3.2 (tabela kontekstów: „słuchacz RHGame w misji tylko gdy p lokalny”), R16** — błędne. Uchwyty RHGame
   kodów kat. 2 nr 1 (`0x00513210`) i 3 / 4 (`0x00513390`) wysyłają kod 8 → `0x004DBED0` → `0x00490910` dla całej
   drużyny. *Zmiana:* RHGame wykonywać dla poleceń każdego gracza; lokalnie pomijać najwyżej uchwyty czysto
   wyglądowe zaznaczenia (13–16, 18: `0x00513520`, `0x00513620`, `0x005134C0`) — do sprawdzenia w WP-31b, czy
   panele `0x005D9090` mają być wspólne.
5. **§3.2 („zdarzenia logiki przechodzą przez tłumacz świata”), §5.3, D9** — niewystarczające (§1.7: kod 22 przy
   sumie zaznaczeń odznacza wszystkich; kody 23 / 26 / 30 mają działać na tryb kursora właściciela). *Zmiana:*
   reguła trasowania z §1.9; dopisać do WP-31a.
6. **§5.3 („bohater dodany przez logikę jest niczyj”)** — po każdym przerywniku (rozkazy typu 4 / 5 → kat. 0
   28 / 29) gra odznacza wszystkich i zaznacza ich z powrotem z kopii `E+0x4A1C`. Bez dodatkowej reguły wszyscy
   gracze tracą bohaterów po każdym przerywniku. *Zmiana:* przy kodzie 28 zapamiętać tabelę blokad, przy 29
   zdarzenia 15(pc) trasować do poprzedniego właściciela.
7. **§4.1 poz. 6, §4.2, §5.4** — kamera sesji to więcej niż `[E+0x45AC]`: takt czyta `[E+0x4719]` / `[E+0xD8]`
   (`0x005C7AC0`), `0x004D90B0` i `0x005758D0` w takcie czytają viewport, zoom i kamerę i piszą kamerę, cele i (w
   skrajnym przypadku) zoom; skrypty piszą cele wprost (#18–#21). *Zmiana:* wprowadzić **blok kamery sesji**
   {`+0xD8`, `+0x4719`, `+0x45AC`, `+0x4748`, `+0x4750`, `+0x4758`, `+0x4764`, `+0x45B0`, `+0x45B4`} — w fazie
   poleceń i w takcie wartości wspólne (zmieniane tylko przez symulację), po takcie przepisywane do lokalnego
   widoku jako cele; lokalny krok kamery nie dotyka wersji sesyjnej. Pytanie Q13 planu „czy hak `0x004CDFC0` jest
   potrzebny” — przy takim bloku nie jest. W haszu pełnym maskować `+0x4738..+0x4764`, `+0x476C..+0x477C`,
   `+0xD4`, `+0xD8`, `+0x4719`, `+0x48B8`, `+0x48D0` i znaczniki typu 8 w `E+0x4668` albo liczyć je z wersji
   sesyjnej.
8. **§3.2, §3.3, §3.5 („symulacja zmienia się tylko w fazie poleceń, w `Tick` i przy wczytywaniu”)** — brakuje
   `PostInitialize` w `Run` po rysowaniu (§6.3). *Zmiana:* hak na `0x00404570` (albo miejsce wywołania
   `0x00510074`): kontekst jak „wczytywanie” (tłumacz świata, wspólny RNG), wykonanie przed taktem 0 u wszystkich,
   H0 liczony po nim (albo drugi hasz kontrolny). Dopisać do WP-13 / WP-22 i do zapory RNG (§4.1 poz. 1, 4).
9. **§2.11, §4.1 poz. 8, §3.8** — wątek drogi restartuje się także w takcie (`0x004D28E0`). *Zmiana:* czekanie na
   wątek po każdym `0x005546E0` (hak tej funkcji — `56 8B F1 8B 46 18 85 C0 75 09`, `ret`), nie tylko po wczytaniu;
   do tabeli haków `coop_det.cpp`.
10. **§4.1 poz. 9, 11, §4.4, dodatek B (`idPodKursorem`)** — najechanie nie wpływa na kliknięcia (§4), za to lista
    rysowania zależy od chwili ostatniego rysowania. *Zmiana:* usunąć `idPodKursorem` z `CmdEvent` i „najechanie
    według id z polecenia” z §3.3; dodać wywołanie `0x004D1D00(E)` na początku fazy poleceń (WP-11b); pola
    `[el+0x92]`, `[el+0xA0]`, `[el+0xA4]` zostają polami ulotnymi.
11. **§3.3 („klasy zdarzeń”; tabele tłumacza)** — brakuje tabeli kat. 0 przed rozesłaniem `0x00546FF8` /
    `0x00546FA4` i konstruktora `0x005490A0`. *Zmiana:* tabela klas z §5; „kod spoza tabeli = SYMULACJA” zostawić
    tylko dla nadania — przy odbiorze z sieci kod spoza listy dozwolonych odrzucać (§3.7 pkt 5).
12. **§3.7 pkt 5 (walidacja)** — lista dozwolonych z sieci = to, co wejście wysyła z poziomu zerowego (§5.4);
    zakresy: slot 0..2 (kody kat. 2 nr 1, 3, 10, 21); kod 22 — id = 0 albo `0x0049D590(pc, id) != −1` dla każdego
    bohatera, którego dotyczy (inaczej odczyt `[pc+0xFFFF+0x508]`); kat. 1 podtyp 2 param ∈ {0, 1, 2}; flagi kat. 1
    ⊆ 0xDB; argument kat. 2 = 0 albo bohater z wektora drużyny. Wszystko inne (w tym kat. 0 28–34, 45, 46 i kat. 2
    6–8, 11, 12, 15–17, 19, 20, 23, 25–33, 40–42) powstaje wyłącznie wewnątrz gry i z sieci jest błędem protokołu.
13. **§3.8 (hak `0x004C7F50`), WP-32** — funkcja ma 12 bajtów i względne `call` w środku; RHGame omija ją, wołając
    `0x00493A80` wprost. *Zmiana:* zaznaczyć w tabeli haków; rozważyć hak `0x00493A80` z rozróżnieniem wołającego.
14. **§2.10 („mod tylko woła `0x005460C0`”), §9 pkt 7** — mod czyta `[0x006C0C4C]` (`test_harness.cpp:700`, pauza
    `+0x1B`) i `*(E+0x68)` (`view_zoom.cpp:146`, kat. 0 kod 9 → `tr+0x26`). *Zmiana:* w WP-00 fasada
    `Coop::LiveTranslator()`; `RefreshHud` tylko w kontekście żywym; hak `Hook_SwingRecognise` i mapowanie „lupy”
    wyłączone w kontekście polecenia (§7.3), a pozycje wskaźnika w `CmdEvent` w pikselach klatki gry (po
    `ScreenToFrame`), nie ekranu.
15. **§3.3 („ruch wskaźnika … ślad gestu”), §1.7** — blok `Tick` `0x004C7633` (`[tr+0x1F]` → `0x004DE170`) wymaga
    decyzji (§1.9, ostatni punkt).
16. **§3.4 („kat. 0 kod 21 zablokowany”)** — dopisać kod 23 (zrzuty klatek) jako lokalny / zablokowany i kod 40:
    po nim tłumacz wysyła kod 46 (`0x00546F03`) — minimalizacja okna resetuje stan wejścia gracza, więc 40 musi iść
    przez tłumacz gracza u wszystkich albo nie resetować nikogo.
17. **§6.1, §5.1** — co-op powinien odmawiać przy `-GAMEPAD` (obiekt z własną kopią wskaźnika tłumacza i wywołaniami
    silnika poza zdarzeniami) albo uznać go za nieobsługiwany.
18. **§5.5 (tabela: „Zapisz, szybki zapis — działa; zapis nie zmienia generatora”), §3.5 pkt 1c** — zapis u samego
    gospodarza zmienia stan: `0x0058A430` usuwa zakończone sekwencje (u klientów zostają do taktu podzielnego
    przez 256), `Reset` tłumacza z `E+0x68`, przerwanie animacji zoomu (§1.5). Na symulację wpływu nie widać
    (usuwane są sekwencje zakończone — [N] co do kolejności po wskaźnikach, R10), ale **hasz pełny liczony w sesji
    po zapisie gospodarza może się różnić** aż do następnego czyszczenia (lista sekwencji jest serializowana; [N]
    czy z zakończonymi — pomiar w WP-12). *Zmiana:* zapis jako polecenie sesji
    wykonywane w tym samym takcie u wszystkich (każdy woła `0x0058A430`; plik pisze tylko gospodarz) albo hasz
    pełny zawsze poprzedzać wywołaniem `0x0058A430` na każdej maszynie.
19. **§5.7 („jak gra wykrywa koniec i skąd otwiera pytanie”)** — częściowa odpowiedź dla WP-30c: pytania z
    potwierdzeniem idą przez okno `0x005368D0`, które po „tak” wysyła kat. 0 z kodem z `[okno+0xBC]`
    (`0x0053699E`); kod 42 → silnik `0x004E3260`, kod 41 → `0x00512A35`, kod 44 → `0x0050E880`. Przez wykluczenie:
    wśród 96 wywołań konstruktorów kat. 0 żadne nie podaje stałej 41, 42 ani 44, a kod z rejestru mają tylko to
    okno i wczytanie (`0x005474D4`).

---

## 10. Zostaje [N]
- Odczyty pól widoku i tłumacza w takcie przez metody wirtualne — statyczny zbiór osiągalności jest nadmiarowy;
  rozstrzygają pułapki sprzętowe A1.6 (lista pól w §2).
- Czy pominięcie bloku `Tick` `0x004C7633` jest w grze zauważalne — próba w WP-10a (gest trzymany do końca walki).
- Utworzenie drugiego tłumacza w działającej grze (blokada powierzchni pod naszym DirectDraw) — WP-10a.
- Które sekwencje wysyłane z uchwytów zawierają rozkaz okna (typy 12, 16) — dane poziomów; A3.2.
- Semantyka uchwytów RHGame kat. 0 36, 37, 44 i silnika `0x004E3260`, `0x004E3100`, `0x004E2390` — WP-30b Q8.
- Co logika robi z kopią kamery w menedżerze dźwięku (`0x005A8700`, natywna #148) — WP-30b Q10.
- `[0x006C0AA8]` w liczeniu drogi; kolejność łączenia wektora `E+0x4998` (`0x004AA980`) przy równych głębiach.
- Czy implementacje slotu `+0x18` czytają stan zależny od klatki (klatka animacji przy `SmoothMotion`) — WP-11a.
- Przyczyna rozjazdu `s5 cam` z sondy: z kodu wynikają kandydaci (zapis F z rysowania: strefa `E+0xC4..0xCC`,
  ramka `E+0x72..0x74`, `E+0x471A`; `WorldToScreen` w geście; `[tr+0x1F]` w `Tick`), wskazanie — pomiar WP-11a.
