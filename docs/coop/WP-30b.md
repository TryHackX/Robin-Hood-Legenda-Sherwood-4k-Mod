# WP-30b — rozpoznanie statyczne: interfejs, okna, zapis, dźwięk

Stan: 2026-11-29. Tylko listing `tools\out\Game.exe.asm` i plik `Game.exe` (bajty, tabele skoków, vtable); nic nie
budowane, nic nie uruchamiane, żaden plik źródeł ani `COOP_PLAN.md` nie zmieniony. Odpowiedzi na Q6–Q10 i Q25 z
`docs\COOP_PLAN.md` §8.3 (wersja 2.1). Buduje na `docs\coop\WP-30a.md` — tamtych ustaleń tu nie powtarzam.

Legenda: **[K]** sprawdzone w listingu (adres przy twierdzeniu), **[N]** nie da się rozstrzygnąć statycznie — przy
każdym jest to, co rozstrzyga. `E+…` od początku `RHEngine`, `pGame+…` od `RHGame` (`[0x006C0B3C]`), `tr+…` od obiektu
tłumacza, `pc+…` od postaci.

Narzędzia robocze (nieśledzone, `tools\out\coop_30b\`; korzystają z `tools\out\coop_30a\L.py`, `ctx.py`, `vtmap.py`):
`W.py` (drzewo wołających, wołający `DoModal`), `sw.py` (tabele skoków bajt + dword), `dscan.py` (dostępy do zakresu
przesunięć z kontekstem T/S/C/R), `prof.py` → `profile_reads.txt` (każde wywołanie gettera profilu `0x0055DBB0` i czytane
pola), `sndret.py` → `sound_ret_used.txt` (logika używająca wyniku funkcji dźwięku), `hudcalls.py` →
`hud_logic_calls.txt` (wywołania z kodu interfejsu do logiki), `f_4c4570.asm` i `ser_4c4570.txt` (`RHEngine::Serialize`),
`e4768_48c0.txt` (blok widoku), `notes_q7q8.txt` (notatki robocze). Flagi kontekstu jak w WP-30a (nadmiar przez
wywołania wirtualne: „T” przy metodzie elementu znaczy „może”).

---

## 0. Najważniejsze wnioski

1. **Okno modalne otwarte przez logikę ma w środku fazy symulacji własną pętlę gry** (Q7): klawiatura → zdarzenia
   do tłumacza (`0x0053C450` → `0x00517AF0`), `RenderFrame(0,0)` z krokiem kamery `0x004CDFC0` i rysowaniem (tło
   `0x0053B6B0`), `rand()` w samym oknie rozmowy (`0x0052B801`) i w drżeniu kursora (`0x005F1AC3`). Wynik do logiki
   **nie wraca** — rozkaz kończy się po zamknięciu, potem kat. 0 kod 46. Plan każe `Coop::OnDialog` przełączać stan
   tylko w fazie poleceń; trzeba w **każdej** fazie symulacji (takt, polecenie, wczytywanie, `PostInitialize`), razem z
   generatorem losowym i blokiem kamery sesji.
2. **„Okno komunikatu `[pGame+0x29A8]`” i „okno potwierdzenia `0x005368D0`” to jeden obiekt** (vtable `0x006796D4`).
   `Tick` go tworzy, `Run` wstrzymuje takt tylko na czas animacji, a pytanie tak / nie otwiera **rysowanie** (kontekst
   żywy) — u każdego gracza. „Tak” = kat. 0 kod 41 / 42 / 44 przez tłumacza; „nie” nie zostawia śladu w logice.
3. **Kody kat. 0 11 i 12 nie mogą płynąć w `INPUT` jako zdarzenia do wykonania u klientów** (Q8): `0x00512EB0` czyta
   szybki zapis z profilu maszyny, która go wykonuje (slot wybiera `[tr+0x14]`) i bywa, że pyta oknem; `0x00512CB0`
   pisze pliki. U gospodarza zamieniać na `SAVE_POINT` / SYNC, z sieci odrzucać.
4. **Kod 36 to konsola deweloperska** („Enter Code:”), której polecenia zmieniają symulację wprost — BLOKADA, nie
   LOKALNE.
5. **Słuch strażników zależy od stanu dźwięku** (Q10): szum otoczenia `0x0048A830` (krok NPC w takcie) liczony jest ze
   **źródeł dźwięku, które rejestruje i włącza rysowanie** (`0x004D16B0`), tylko przy włączonym dźwięku, a wyłącza
   aktualizacja FMOD w czasie rzeczywistym. To przeciek LOKALNE → SYMULACJA, którego plan nie zna.
6. **Profil, nie zapis, steruje symulacją**: trudność `[profil+0x1C]` (kilkanaście miejsc + funkcja natywna #238) i
   `[profil+0x53]` (czy w ogóle powstają znaczniki typów 5–7 — a typy 5 i 6 losują w `Tick`). Zapis gry tego nie niesie.
7. **Maska haszu pełnego** (Q9): blok `E+0x4780..0x48BF` (0x140 B naraz, z surowymi wskaźnikami), minimapa, menedżer
   dźwięku, `RHGame +0x3558 / +0x3559`, pola najechania elementu `+0xA0 / +0xA4`; zbiór F rośnie o `E+0x4D85`,
   `E+0x4D88..0x4D97` (akcja na dwa kliknięcia). Gałąź zapisu ma jeszcze jeden skutek uboczny: liczy strefę pod
   **lokalnym** wskaźnikiem (`E+0xC4..0xCC`). Lista sekwencji jest zapisywana bez filtra „zakończona” [K].
8. **HUD omija tłumacza** (Q6): przycisk na portrecie (`0x004A05A0`), akcja upuszczona na panel postaci
   (`0x004E17C0` → `0x004E0FB0` / `0x004DF550`, potem `0x004A1900` / `0x0046BB80`), w obozie wiadomość skryptu
   (`0x00578D80(0, 1000)`), mapa kampanii i zapis „Sherwood” wprost z przycisków. Każde to osobne polecenie co-op.
9. Q25: `[0x006C0AA8]` to stała `Vec2(64, 64)`; scalanie list rysowania nie zależy od adresów.

Zmiany planu: §7. Zostaje [N]: §8.

---

## 1. Q7 — okna otwierane z taktu i z obsługi zdarzeń

### 1.1 Mechanizm [K]
- **`DoModal 0x00544B80`** — `thiscall(okno, modal, a2)`, `ret 8` → `0x0053BB80([okno+0xB4], okno, modal, a2)`: dodanie
  okna (`0x0053C650`), przy `a2 == 1` `0x0053B1F0`, przy `modal` pętla **`0x0053C390`**. 28 miejsc wołania (lista:
  `W.py modal`). Każde okno modalne buduje własny menedżer okien `0x0053AAA0` (0x1990 B, ostatni argument `pGame+0x68`),
  kasowany `0x0053AF80`.
- **Pętla `0x0053C390`** (trwa, dopóki `[mgr+0x1948]` się nie zmieni): klawiatura **`0x00517AF0([mgr+4], …)`** — ta sama
  funkcja, która w `Run` zamienia klawisze na zdarzenia tłumacza (getter), więc skróty działają w trakcie okna; po niej
  `[pGame+0x3550]` ∈ {5, 6, 7} zamyka okno (`0x0053C4B4..0x0053C4C5`); wejście okien `0x006192A0` → `0x0053BF40`;
  zegary okien `0x0053C5B0` (`[0x0067718C]`, czas rzeczywisty); co klatkę `vtbl[0x54]` okien (`0x0053C050`) i rysowanie
  `0x006189E0`; `PumpMessages 0x005E1380` (`0x0053C586`). Tło okien rysuje `RenderFrame(0,0)` (`0x0053B6B0`, opis w
  `src\timing.cpp:269`), czyli `RHEngine::Update 0x004C8380` z krokiem kamery `0x004CDFC0` i rysowaniem obiektów.
- **`rand()` w kodzie interfejsu** (`L.py callers 0x642A7D`): okno rozmowy `0x0052B801` (`0x0052B760`, z obsługi okna
  `0x0052A640` = slot `+0x50` vtable `0x00679320`), drżenie kursora `0x005F1AC3..0x005F1BBD` (`0x005F1A90`, wołane z
  `RenderFrame 0x005105D0` i z tła okna `0x0053B6B0`, gdy `[0x006C1229] == 1`), start misji w obozie `0x005145F3`
  (`0x005145B0`, polecenie — tu w porządku).

### 1.2 Okna, które może otworzyć symulacja albo przebieg misji
| Okno | Kto otwiera (kontekst) | Klasa | Gdzie wynik | Czy wraca do logiki |
|---|---|---|---|---|
| **Rozmowa** | rozkaz typu 12 (`0x004CA809` → `0x0052B100(se)`, id = `0x00587160(se, 0x12)`) — wykonawca w takcie (krok sekwencji), w poleceniu (`0x0058A940`) albo w `PostInitialize`; natywna #17 `0x005714A0` → `0x0052B070` | konstruktor `0x0052A6E0`, vtable `0x00679320`, otwarcie `0x0052B260` (okno na stosie, `DoModal(1,1)`) | brak | nie: `se->vtbl[0xC](0,1)` zaraz po zamknięciu (`0x0052B18F`), potem kat. 0 kod 46 z wykonawcy [K] |
| **Tekst** („PT”) | rozkaz typu 16 (`0x004CA898` → `0x0053A1A0(se)`, id `0x00587160(se, 0x14)` → `0x0053A0B0`); natywna **#202** `0x00579F30` | `0x00539730`, vtable `0x00679834`, otwarcie `0x0053A4C0` | brak | nie; po oknie kat. 0 kod 46 (`0x00579F59`) [K] |
| **„Debrief”** | natywna **#239** `0x0057B160` → `0x0053A000` | `0x00539530`, vtable `0x00679834`, `0x0053A380` | brak | nie; potem kat. 0 kod 46 (`0x0057B262`) [K] |
| **Komunikat `[pGame+0x29A8]`** = okno potwierdzenia | `Tick 0x004C6FF5` (tekst 0xEB, kod 42) oraz HUD (`0x00510AF2`, `0x00510B7D`, `0x00510BF4`) | konstruktor `0x00535A30` (0x478 B), vtable `0x006796D4` | pytanie `0x00545220` na stosie, `[dlg+0x444]` (`0x00545AD0`) | **tak, zdarzeniem**: „tak” → kat. 0 kod `[okno+0xBC]` przez getter (`0x0053699E`); §1.3 |
| **Pytanie** | szybki odczyt `0x00512EB0` (RHGame kat. 0 kod 12; tylko gdy szybki zapis jest z innego poziomu) i ekrany menu | `0x00545220` → vtable `0x00679AD8`; `0x00545670` (cdecl) | `[dlg+0x444] == 1` → `al` | tak: `[pGame+0x3550] = 7`, `[pGame+0x3554] = zapis` (`0x0051301B`) |
| **Menu pauzy** | RHGame kat. 0 kod 38 (`0x00513090`), `Run` przy `[pGame+0x5B]` | `0x0052D4E0` (vtable `0x006794C0`; to też tekst celów misji) | `0x0052DCE0` → `{stan, parametr}` | tak: stan `Run`; zapis wewnątrz (`0x005124B3`); po menu `0x004C02D0` stosuje opcje profilu do elementów (§5.1) |
| **Mapa kampanii** | RHGame kat. 0 kod 44 i kod 41 przy `[pGame+0x57]` (`0x00512A92`), HUD `0x00510CD4`, `Run 0x0050FC64` | `0x00525DE0`, vtable `0x00679218`, przyciski `0x00525A20` | okno, `[pGame+0x54..0x56]`, `0x0053CD20` | tak, wprost (§2.3) — WP-30c Q18 |
| **Podsumowanie misji** | `Run` w stanach 2 i 1 / 3 (`0x0050FDEB`, `0x0050FE67` → `0x00529AB0`), poza taktem | `0x00529070` / `0x00528E00`, vtable `0x006792C8` | globalne **`[0x006C0BE8]`** `{stan, zapis}` i `[0x006C0BF2]` (`0x0052A120`, `0x0052A340`) | tak: stan 7 → wczytanie (`0x0050FE97`) |

Okna wyłącznie deweloperskie: polecenie konsoli `0x00460140` („DG / DB / PT / SB”) ustawia `[E+0x4BE5..0x4BE8]`, a
`Tick` (`0x004C7104..0x004C7155`) otwiera wtedy wszystkie rozmowy, podsumowania, teksty i cele (`0x0052B1B0`,
`0x00529D60`, `0x0053A2D0`, `0x0052DC20`). W co-op niedostępne, bo konsola jest blokowana (§2).

### 1.3 Komunikat `[pGame+0x29A8]` — to samo okno co „potwierdzenie” [K]
- `0x0050EA80(pGame, tekst, kod, flaga)`, `ret 0xC`: tworzy okno raz (`0x0050EAB5..0x0050EB09`, dodaje do menedżera
  `pGame+0x68`), wpisuje tekst (`0x00536360`), **kod zdarzenia `[okno+0xBC]`** (`0x005364F0`), `[okno+0xC0] = flaga`
  (który przycisk HUD: 1 → `pGame+0x27D0` i `0x0050ECA0`, 0 → `pGame+0x28BC` i `0x0050EB80`), po czym
  `0x00536380(okno, 1)`: **`[okno+0xC8] = 1` (animacja), `[okno+0xC9] = 1` (otwieranie)**, przycisk HUD wyłączony.
- Co klatkę slot `+0x14` (`0x00536500`, z `0x006189E0` ← `RenderFrame 0x00510613`) skaluje okno; gdy otwieranie się
  skończy — `[okno+0xC8] = 0` i **`0x005368D0`**: modalne pytanie (`0x00545220`, tekst `[okno+0x2BC]`). „Tak”
  (`0x00536967`): `vtbl[0x48](0)`, przycisk HUD z powrotem, **zdarzenie kat. 0 z kodem `[okno+0xBC]` przez getter**.
  „Nie”: `0x00536380(okno, 0)` — animacja zamykania (`[okno+0xC8] = 1` do końca, `0x005367C1..0x005367F7`).
- **`Run` pomija takt tylko przy `[[pGame+0x29A8]+0xC8]`** (`0x0050FEBF..0x0050FED1`), czyli w czasie animacji (liczonej
  w klatkach); samo pytanie to pętla modalna wewnątrz `RenderFrame`.
- Kto otwiera: `Tick` przy `[E+0x4A51]` i `0x004E3CD0(E) == 0` (tekst 0xEB, kod 42, flaga 1; `0x004C6FBE..0x004C700D`);
  `[E+0x4A50]` / `[E+0x4A51]` ustawia `0x004E3220(E, pytać)` (z `Tick 0x004C7243`, gdy skrypt zgłosi wykonanie celów,
  pytać = rodzaj misji ∉ {3, 6}; także konsola, obóz `0x00514730`, natywna `0x005795C0`). HUD (`0x005107A0`): przycisk
  `pGame+0x27D0` — w misji (0xEB, 42), w obozie (0xF1 albo 0xFD, 41; przy 0xFD **najpierw zapis „Sherwood”
  `0x0050F3D0` pod `0x00510AC2`**); przycisk `pGame+0x28BC` — w misji (0xEE, 42), w obozie (0xFF, 44).

### 1.4 „Odprawa” [K / N]
Stałej odprawy na starcie misji w kodzie nie ma [K]: `WinMain` między `0x0050B640` a `Run` nie otwiera okna
(`0x0040B3A1..0x0040B3E4`), a `Run` przed pętlą otwiera tylko podsumowanie końca kampanii (`0x0050F510`, gdy
`[kampania+0x100] == 0`, po czym kończy). „Cele misji” (`RHShortBriefings`, `E+0x42F4`, w pliku zapisu `0x005A3030`)
pokazuje menu pauzy, a to otwiera się samo tylko po wczytaniu „Continue” (`[pGame+0x5B]` = `0x0056E790(zapis)`,
`0x005114E2`; `Run 0x0050FC39`). Teksty i rozmowy na starcie misji przychodzą z danych poziomu: rozkazy 12 / 16 i
natywne #17 / #202 / #239 — w takcie albo w `PostInitialize` [K co do dróg; [N] co który poziom robi — A3.2 / N2].

### 1.5 Wnioski dla co-op
- **Okna rozmowy, tekstu i „Debrief”**: „każdy zamyka swoje” jest poprawne — wyniku nie ma, rozkaz kończy się przy
  zamknięciu, a takt (albo polecenie) stoi u danego gracza, dopóki okno jest otwarte; reszta czeka najwyżej D taktów.
- **Warunek**: na czas pętli okna kontekst musi być żywy. Inaczej (okno z taktu): klawisze trafiają do haka
  `0x005460C0` jako wejście najwyższego poziomu w kontekście „takt”; tło `RenderFrame(0,0)` rysuje kanoniczną kamerą,
  a `0x004CDFC0` kroczy **blok kamery sesji** i może skończyć rozkaz z `[E+0x45AC]` po tylu klatkach, ile trwała
  rozmowa — różnie na każdej maszynie; `rand()` z `0x0052B801` i `0x005F1AC3` zużywa wspólny generator; rysowanie
  włącza źródła dźwięku (§5.2). `Coop::OnDialog(entering)` ma więc w każdej fazie symulacji odłożyć jej stan (tłumacz
  świata / gracza w `[0x006C0C4C]` i `E+0x68`, zaznaczenie, F, blok kamery sesji, wspólny generator) i wstawić stan
  żywy, a przy wyjściu z pętli — odwrotnie.
- **Komunikat / potwierdzenie**: okno powstaje z taktu u wszystkich naraz, pytanie otworzy rysowanie u każdego. U
  klienta pytanie nie może się otworzyć (hak `0x005368D0` albo slot `0x00536500`), bo czekałoby w pętli modalnej, a
  „tak” gospodarza zakończy misję w takcie. Odpowiedź „nie” gospodarza trzeba wysłać jako polecenie sesji, które u
  wszystkich zamknie okno (`0x00536380(okno, 0)`); „tak” idzie już dziś jako kat. 0 kod 42 / 41 / 44.
- **Pytanie, menu pauzy, mapa kampanii, podsumowanie**: otwierane z wejścia albo z `Run` — lokalne; ich wyniki
  (stan 5 / 6 / 7 / 8, wybór misji) to decyzje gospodarza (§5.5 planu) albo drogi obozu (WP-30c).

---

## 2. Q8 — uchwyty RHGame kat. 0 i uchwyty silnika

### 2.1 Tabela RHGame kat. 0 (`0x00512BB0` / `0x00512B60`, kody 7..46) [K]
| Kod | Uchwyt | Co robi | Symulacja? | Okno? |
|---|---|---|---|---|
| 7 / 8 | `0x005129D5` / `0x005129EC` | `[pGame+0x5F] = 1` / `[pGame+0x60] = 1` | nie (HUD) | nie |
| 9 / 10 | `0x005139E0` / `0x00513A20` | stan przycisków zoomu HUD z parametru (`pGame+0x1AB0`, `+0x1B7C`) | nie | nie |
| 11 | `0x00512CB0` | szybki zapis: przy `!0x004C7C90(E)` odkłada (`[pGame+0x64] = 1`), inaczej rotuje dwa sloty profilu (`0x0056F730`) i zapisuje (`0x00512E5D` → `0x00511340`) | skutki zapisu (D17) | nie |
| 12 | `0x00512EB0` | szybki odczyt: slot wg **`[tr+0x14]`** (`0x00512F42..0x00512F6B`), ten sam poziom → od razu stan 7, inny → pytanie `0x00545670` | stan 7 | pytanie |
| 28 | `0x00512A03` (w miejscu) | kursor wyłączony (`0x005F4900([pGame+0xC], 0)`), `[pGame+0x19CD] = 0` (pasek HUD nieaktywny), poza obozem `[pGame+0x3481] = 0` | nie (HUD) | nie |
| 29 | `0x00513DF0` | kursor z powrotem, wskaźnik przeliczony, `[pGame+0x19CD] = 1`, `[pGame+0x3481] = 1` | nie | nie |
| 33 | `0x00513B00` | przyciski HUD (`pGame+0x1EAC`, `+0x1F7C`) wg `0x004DED90(E, 0)` — rodzaj zaznaczonych; funkcja tylko czyta (pisze pamięć kursora listy) | nie | nie |
| 34 | `0x00513D00` | `[pGame+0x61] = [pGame+0x62] = 0` | nie | nie |
| 35 | `0x00513670` | zrzut ekranu; `0x004DA390` na chwilę stawia zoom 1,0 i woła `Update 0x004C8380` | nie (jak rysowanie) | nie |
| **36** | `0x005138B0` | **konsola**: monit „Enter Code:”, pętla klawiszy `0x005F1000`, polecenia `0x0045BC80`, potem kat. 0 kod 37 (`0x0051395E`) | **tak — polecenia konsoli** (§2.2) | pętla klawiszy |
| 37 | `0x005139B0` | kursor i `[pGame+0x5D]` z powrotem | nie | nie |
| 38 | `0x00513090` | obrazek zapisu, pauza dźwięku, `[pGame+0x5E] = 1`, menu pauzy `0x00512310` | wynik menu | tak |
| 39 | `0x005128E2` → `0x0048A970` | pusta funkcja (`ret 4`) | nie | nie |
| 40 | `0x00513070` | `CloseWindow`, `[0x006A6D27] = 0` | nie | nie |
| 41 | `0x00512A35` | `0x00514670`; bez `[pGame+0x57]`: `0x004560D0`, `0x00456A70` (kampania), stan 4; z `[pGame+0x57]`: kat. 2 kod 18(0) przez tłumacza, `0x005145B0` (z `rand()`), `0x00514730`, mapa kampanii | tak | przy `[pGame+0x57]` |
| 44 | `0x00512A92` → `0x0050E880` | mapa kampanii w pętli (§2.3) | tak (kampania, WP-30c) | tak |
| 46 | `0x00513A60` | czyści bufory wejścia `pGame+0x1860..0x1969`, menedżer okien `0x00619CC0`, przelicza wskaźnik | nie | nie |
| 13–27, 30–32, 42, 43, 45 | `0x00512A99` | ignorowane | — | — |

### 2.2 Konsola (kat. 0 36 / 37) [K]
Polecenia konsoli działają na symulacji bez tłumacza: np. `0x0045D5C0` → `[E+0x4A53] = 1` (`0x0045D5DB`, następny
`Tick` kończy misję), `0x0045CDA0` / `0x0045D580` → `0x004E3220` (cele wykonane), `0x00460140` → okna z §1.2. Kod 36
wysyła klawisz `+0x18C` i **funkcja natywna #23 `0x00576170`**. Odblokowanie: `0x0045C1A0` porównuje MD5 wpisanego
kodu z `"8f986776f01f52c1225231ae93ab634f"` (`0x0045C1FF`) i zeruje `[konsola+0x5B6]` („Praised be His Name.”).
[N] czy w wydaniu GOG da się wejść do konsoli bez kodu i czy któryś skrypt woła #23 — przegląd skryptów poziomów.

### 2.3 Kod 44 / mapa kampanii `0x0050E880` [K]
`[pGame+0x54] = [pGame+0x55] = 1`, okno `0x00525DE0` w pętli, dopóki `[pGame+0x56]` i `[pGame+0x3550] == 0`;
`[pGame+0x3578]` = okno; przy `[kampania+0x100] == 0` stan 6; `0x0053CD20(mgr)` → `[pGame+0x55]`; przyciski HUD
`pGame+0x22B0`, `+0x21E4`; `0x0050ED40`, `0x00514670`. Przyciski okna (`0x00525A20`) otwierają kolejne okna
(`0x00528560`, `0x005287D0`, `0x00528730`…) i piszą kampanię — szczegóły WP-30c Q18.

### 2.4 Uchwyty silnika [K]
- **`0x004E3260`** (kat. 0 kod 42 `0x004DCD0A`; `Tick` `0x004C708E` — `[E+0x4A53]`, `0x004C7201` — wynik 2 skryptu
  `0x00404280`, `0x004C72EB` — żaden bohater z `[pc+0x4E8]` nie ma `[pc+0x5E8] == 0`, `0x004C731F` — `[E+0x4A40]`,
  `0x004C73B7` — NPC rodzaju 4 z `vtbl[0x48]` przy `[el+0x490] == 0`):
  wynik do kampanii `0x00456540(kampania, [E+0x4A50], 0)`; liczy przeciwników rodzaju 0x14 (`[E+0x4A6C]++`);
  bohaterom z `0x0049F510` woła `0x004A05A0`; przy sukcesie statystyki kampanii `0x00450B60(…, 4 / 5 / 2, n)`,
  nagroda liczona z **trudności z profilu** (`0x004E3400` → `[profil+0x1C]`) → `0x004524B0(kampania, 0xFFFF)` × n,
  `[E+0x4A74] = n`, `0x00514730`, **`[E+0x4A52] = 1`** (następny `Tick` → 2); porażka: `[E+0x4A54] = 1` (→ 3). Okna
  nie otwiera; `Tick` przed zwrotem chowa minimapę (`[0x006C0C50]->0x0054B150(0, 1)`) i woła skrypt `0x00404480`.
  Okna końca misji otwiera `Run` (§1.2, podsumowanie).
- **`0x004E3100`** (kat. 0 kod 45): tylko gdy rodzaj misji `[[kampania+0x178]]+0x3C == 8`; bohaterom ze zdolnością
  0x19 / 0x1A (albo z parametru) stawia `[pc+0x92] = 1`, `[pc+0xA0] = 0`, `[pc+0xA4] = 2` (`0x004E3196..0x004E31A7`).
  Tylko wygląd — LOKALNE. Uwaga: `+0xA0` i `+0xA4` są w pliku zapisu (§3.4).
- **`0x004E2390`** (kat. 2 kod 40, wysyła go tylko `Tick`): **posiłki** — punkt wejścia losowany `rand()`
  (`0x004E242A`, potem `0x004E25E0`, `0x004E2606`) z `E+0x4220`, nowy bohater z danych kampanii (`0x00452130`,
  `0x0048F280`), dodany do świata (`0x004D8460`), sekwencja z rozkazami (`0x0058A3D0`). SYMULACJA; okna nie otwiera.
  Dla blokad: w trakcie misji może dojść nowy bohater drużyny — „niczyj” (§5.3 planu).

---

## 3. Q9 — `RHEngine::Serialize 0x004C4570` (`ret 4`, do `0x004C6040`)

### 3.1 Wywołania `0x005F52B0` i pola zapisywane wprost [K]
Klasy: **S** symulacja, **L** lokalne (widok, kamera, HUD), **F** wejście gracza, **B** blok kamery sesji (§4.2 planu),
**W** surowy wskaźnik.
| Miejsce | Pole | Rozmiar | Klasa |
|---|---|---|---|
| `0x004C45AD` | `E+0x4D98` (od wersji 0xD) | 4 | S (flagi, `or [..], 1` w `0x004672D8`) |
| `0x004C45FC` | `E+0x4D85` (od 0xC) | 1 | **F** (akcja na dwa kliknięcia, §3.3) |
| `0x004C4657` | `E+0x4D84` | 1 | S (rozkazy 17 / 18 `0x00576C30`; czyta animacja `0x005B78xx`) |
| `0x004C4780` (`0x005FC2A0`) | `E+0x4738` kamera | 8 | L |
| `0x004C4790` | `E+0x475C` zoom | 4 | L |
| `0x004C47D3` (`0x005FC2A0`) | `E+0x4748` cel kamery | 8 | B |
| `0x004C47E3` | `E+0x4758` | 2 | B |
| `0x004C482A`, `0x004C4871` | `E+0x45B0`, `E+0x45B4` | 4, 2 | B |
| `0x004C48B8` | `E+0x4764` cel zoomu | 4 | B |
| `0x004C48FF` | `E+0x4760` (= zoom, `0x004C476D`) | 4 | L |
| **`0x004C4949`** | **`E+0x4780..0x48BF`** | **0x140** | **L + W**: przewijanie `+0x4780..0x4784`, wskaźniki powierzchni animacji zoomu `+0x4788`, `+0x478C`, flagi `+0x4790..0x4793` (dwie pierwsze zerowane przed zapisem, `+0x4792/3` po nim), tabela prędkości `+0x4818`, `+0x4898`, obiekty `+0x4868..0x4880`, `+0x489C`, `+0x48A8`, `+0x48B8`, `+0x48BC` — wyłącznie rysowanie, zoom, przewijanie i konstruktor (`e4768_48c0.txt`) |
| `0x004C49BE` | `E+0x4A94` licznik taktów | 4 | S |
| `0x004C4A03` | `[0x006C081C]` licznik elementów | 4 | S |
| `0x004C4A48` | `[0x006C0BCC]` licznik obiektów klasy `0x00678B54` (`0x00520AE0`) | 4 | S |
| `0x004C4A8F` | `E+0xD0` | 1 | S |
| `0x004C4AD6`, `0x004C4B1D` | `E+0x4A50`, `E+0x4A51` | 1, 1 | S |
| `0x004C4B80` | `E+0x4750` cel kamery surowy | 8 | B |
| `0x004C4BC7` | `E+0x4719` śledzenie | 1 | B |
| `0x004C4D67..0x004C4E21` | elementy listy `E+0x45BC` (`+0x28`, `+0x2C`, `+0x34`, `+0x30`, `+0x2D`, `+4`, `+0x24`, `+0`, `+2`, `+0x38`, dwa `Vec2`, odnośniki do elementów i sekwencji) | — | S (lista używana przez `0x004D23D0` w takcie) |
| `0x004C4EA8` + `0x004C3A10` | zaznaczenie `E+0x49F8`: liczba + id | — | S (suma w takcie) |
| `0x004C552F` + `0x004C3A10` | `E+0x4A1C`: liczba + id | — | S |
| `0x004C575B`, `0x004C57AB` | `E+0x4C58`: liczba + dwordy | — | S (zmienne skryptu, natywna #0 `0x00577090`) — nie wskaźniki |
| `0x004C57DB` + `0x0058B7C0` | `E+0x4C34`: liczba + odnośniki do sekwencji | — | S (lista czekających, rozkaz typu 11) |
| `0x004C5BB0` / `0x004C5BFB` + `0x0058B7C0` | `[E+0x45AC]`: flaga + odnośnik do elementu sekwencji | 1 + id | B |

Wskaźniki do elementów i sekwencji gra zapisuje jako id (`0x004C3E70`, `0x004C3AF0`, `0x004C3A10`, `0x0058AF00`,
`0x0058B7C0`) — to nie są surowe wskaźniki. Tak idą `E+0x471C`, `E+0x4720` (F), `E+0xD8` (B), `E+0xD4` (F),
`E+0x4A40` (S), `E+0x4D94` (F). Jedyne surowe wskaźniki w strumieniu silnika to `+0x4788` / `+0x478C` w bloku 0x140 B
(zerowane tylko, gdy trwa animacja zoomu, `0x004C46DD..0x004C4732`).

### 3.2 Podserializatory wołane z `0x004C4570` [K]
| Wywołanie | Obiekt | Klasa |
|---|---|---|
| `0x005E0C90(arch, E+0xB4)` | napis (nazwa poziomu) | S |
| `0x005A3030(E+0x42F4)` | `RHShortBriefings` (cele misji, ustawiane skryptami) | S |
| `0x005A9C50([E+0x45E0])` | **menedżer dźwięku** (muzyka, źródła dźwięku z flagą „aktywne” `+0x4C`, `0x005B5000` → `0x005B3880`) | **L** (§5.2) |
| `0x005472D0`, `0x00547460` (`[E+0x68]`) | tłumacz: 6 bajtów | tłumacz świata (plan) |
| **`0x00511780(pGame)`** | `RHGame::Serialize`: `+0x57`, `+0x54`, `+0x55`, `+0x58`, `+0x355A`, `+0x355B` (S, z `Tick`), **`+0x3558`, `+0x3559`** | **L**: przyciski HUD, które włącza i wyłącza animacja okna komunikatu (§1.3) w chwili zależnej od klatek |
| `0x004C6040(E)` | listy elementów (z ich `Serialize`) | S, z maską pól elementów (§3.4) |
| `0x004F9490(E+0x11C)` | `RHFastFindGrid` (strefy) | S |
| `0x0051D020(E+0x45E4)` | `RHHikingGuide` (drogi) | S |
| `[E+0x4724]->vtbl[0x40]` | obiekt uzbrojonej akcji | F |
| `0x00549650([0x006C0C50])` | **`RHMinimap`** (`+0x120`, `+0x121`, `+0x124` — widoczność i przejście, `+0xDC`, `+0xE0`, `+0xE1`…) | **L** |
| `0x0058A9C0(E+0x43F8)` | `RHSequenceManager` — **bez filtra „zakończona”** (w funkcji nie ma wywołania testu `0x005823F0`, którego używa `0x0058A430`) | S; przed haszem `0x0058A430` u wszystkich |
| `0x0051C380(E+0x4624)` | `RHGroundMark` — znaczniki kliknięć: dodaje je `0x004CAC00` (polecenie, `0x0051BFB0`), animuje rysowanie (`0x004D10F9` → `0x0051C0D0`) | L? [N] czy usuwanie zależy od klatek → maskować do pomiaru |
| `0x005C3A60(E+0x4668)` | `RHTitbits` (znaczniki akcji, licznik `+0xAC`) | S; typ 8 z bloku kamery sesji |
| `0x006348F0(E)` | maszyna skryptów | S |
| `0x004148B0` | statyka AI (ziarno, `time`) | S (hak `time`) |
| `0x0055AA60([E+0x45B8])` | menedżer dróg | S |
| `0x0054E250(E+0x4A5C)` | `RHMissionStat` — piszą `0x004C1D20`, `0x004C1DF0`, `0x004C2830`, `0x004E3260`, `0x004A7240`, `0x004A7460`; czasu rzeczywistego tu nie ma (ten jest w `[pGame+0x3560]`, poza strumieniem) | S |
| `0x005DF510(E+0x4D88)` + `0x004C3E70(E+0x4D94)` (od wersji 6) | stan akcji na dwa kliknięcia | **F** |

### 3.3 Nowe pola zbioru F: `E+0x4D85`, `E+0x4D88..0x4D97` [K]
Pisze je uchwyt kat. 2 kodu 22 (`0x004DD35F..0x004DD378`: `[E+0x4D85] = 1`, reszta = 0) i funkcja akcji trybów 6 / 7
`0x004E0FB0` (`0x004E1014..0x004E125D`); czytają najechanie (`0x004DDCA9`) i portrety HUD (`0x005D7EA0`). To stan
wejścia jednego gracza (pierwszy punkt i cel akcji na dwa kliknięcia), zapisywany do pliku.

### 3.4 Pola elementów w strumieniu, które pisze rysowanie [K]
`Serialize` bazowy elementu `0x00462330` zapisuje m.in. `+0xA0` (4 B, `0x0046241A`), `+0xA4` (2 B, `0x00462451`),
`+0x70`, `+0x71` (`0x00462524`, `0x004624F0`), `+0x8C`, `+0x88`, `+0x8A`, `+0x94..0x9D`; **`+0x92` nie**. `+0xA0` / `+0xA4`
to znaczniki najechania z rysowania (WP-30a §4) — do maski (albo kanoniczne w fazach symulacji), tak jak zanik
podświetlenia i `+0x70/+0x71`, które plan już zna.

### 3.5 Skutki uboczne `Serialize` w trybie zapisu (do cofnięcia po haszu) [K]
Plan zna: `0x0058A430` (`0x004C46A0`), przerwanie zoomu (`0x004C46C7..0x004C4773`), `Reset` tłumacza. Dochodzą:
- **`ScreenToWorld` + strefa pod kursorem w obu kierunkach** (`0x004C5FF9..0x004C6014`): `E+0xC4..0xCC` z lokalnej
  pozycji wskaźnika (`[tr+0x84]` żywego / podstawionego tłumacza) — także przy samym zapisie;
- `[E+0x48D0] = 0` (`0x004C5D26`), wyczyszczona lista `E+0x4AB0` (`0x004C5D2D..0x004C5DC7`; czyta ją tylko
  rysowanie `0x004DAF70`), `[0x006C0A86] = 0` (`0x004C4592`);
- `E+0x4740 = E+0x4738`, `E+0x4760 = E+0x475C`, `[E+0x48C0] = 5`, `[E+0x4790..0x4793] = 0` (widok — lokalne).

### 3.6 Propozycja maski haszu pełnego (zamiast listy z §4.3 planu)
1. pomijać: `E+0x4738`, `+0x475C`, `+0x4760`, **cały blok `+0x4780..0x48BF`**; `RHMinimap`; menedżer dźwięku;
   `RHGame +0x3558`, `+0x3559`; `RHGroundMark` (do pomiaru); w elementach `+0xA0`, `+0xA4`, `+0x70`, `+0x71`, zanik
   `+0x480..0x48C`;
2. z bloku kamery sesji: `+0x4748`, `+0x4750`, `+0x4758`, `+0x4764`, `+0x45B0`, `+0x45B4`, `+0x4719`, `+0xD8`, `[E+0x45AC]`;
3. z wartości kanonicznych F (albo pomijać): `+0xD4`, `+0x471C`, `+0x4720`, obiekt `[E+0x4724]`, `+0x4D85`,
   `+0x4D88..0x4D97`;
4. liczyć z tłumaczem świata w `E+0x68` i po `0x0058A430` (jak w planie).

---

## 4. Q6 — HUD wołający postacie i silnik z pominięciem tłumacza

Zebrane `hudcalls.py` (wszystkie bezpośrednie wywołania z kodu interfejsu `0x005D0000..0x005E0000`,
`0x0050E000..0x00515000` bez słuchacza, `0x0051D000..0x00546000` do logiki), potem ręcznie odsiane pomocnicze
(napisy, kontenery, gettery). Zostają [K]:

| Skąd (wejście) | Wywołanie wprost | Co zmienia | Polecenie co-op |
|---|---|---|---|
| portret, przycisk `panel+0x5FC` (`0x005D8340..0x005D835A`; obsługa wejścia portretu `0x005D7EA0` = slot `+0xC` vtable `0x0067A348`) | **`0x004A05A0(pc)`** | `[[pc+0x600]+0x16] = 0`, `pc->vtbl[0xDC](0,0,1)`, `vtbl[0x104](0x13,0,0xFF)`, `vtbl[0xD4](0x32,0,0)`, `0x00464630(pc)` — zmiana stanu bohatera (ta sama, którą `0x004E3260` robi na końcu misji bohaterom z `0x0049F510`) | `HUD_HERO_STATE(pc)` |
| panel postaci: akcja trybu kursora 6 / 7 / 16 (`[tr+0xA2]`) upuszczona na portret (`0x005D80A0`, `0x005D80C3`, `0x005D80D7` → `0x005D9F00`) | **`0x004E17C0`** → `0x004E0FB0` (tryby 6 / 7) albo `0x004DF550` (16), z `[tr+0x20]` i pierwszym zaznaczonym; wcześniej `[panel+0xCAC/0xCB0/0xCB2]` | wykonanie akcji (te same funkcje, które woła klik w świat) i stan F `E+0x4D85..0x4D97` | `HUD_PANEL_ACTION(tryb, bohater-cel)` |
| portret, dokończenie tej akcji (`0x005D7FAD..0x005D7FE7`) | **`0x004A1900(pc, slot)`** albo **`0x0046BB80(pc)`** (przerwanie akcji — zmienia czekające zlecenia dróg, WP-30a Q11) | stan bohatera | w tym samym poleceniu |
| portret, przycisk `panel+0x6C8` | `0x004C8120(E, [pc+0x5E8])` | kamera (lokalna) + `E+0x72/0x73` (F) | lokalne |
| HUD `Run` (`0x005107A0`), puszczenie przycisku `pGame+0x2118` | `0x004D9330(E, 0, 1)` (po kat. 0 kod 27) | `[E+0xD4] = 0` (F, w pliku zapisu) | lokalne / F |
| HUD, przycisk `pGame+0x21E4` (obóz: „wyślij”) | **`0x00578D80(0, 1000)`** — wiadomość do skryptu (natywna #109) | skrypt poziomu (symulacja) | `CAMP_ACTION` (WP-30c Q17–Q20) |
| HUD, przycisk `pGame+0x22B0` | `0x0050E880` (mapa kampanii) | kampania | gospodarz |
| HUD, przycisk `pGame+0x27D0` w obozie, `[pGame+0x57] == 0` | **`0x0050F3D0`** (zapis „Sherwood”) przed pytaniem | plik + skutki zapisu (D17) | gospodarz, `SAVE_POINT` |
| HUD, przyciski `pGame+0x27D0`, `+0x28BC` | `0x0050EA80` (§1.3) | okno, potem zdarzenie 41 / 42 / 44 | gospodarz |
| HUD, przyciski `pGame+0x1C48`, `+0x1D14` | `0x0055ED40` / `0x0055ED70([pGame+0x196C])` | lista paneli obozu | [N] lokalne czy wspólne — WP-30c |
| `Tick 0x004C6F8A` (nie wejście) | `0x005D9160([pc+0x4EC])` | mruganie panelu (HUD) z taktu | lokalne, bez znaczenia |

Reszta HUD (portret → zaznaczenie kat. 2 14 / 18, przycisk głosu kat. 2 39 `0x005D839D`, przyciski akcji kat. 2 1 / 3 /
4 / 5 / 9 / 10 / 22 / 35–38, przycisk `pGame+0x1DE0` → kat. 2 13) idzie przez tłumacza — jest już poleceniem. Co
klatkę: `0x005D9180` (z `0x0055EE00`) liczy tylko mruganie ikon panelu — lokalne [K]. Gamepad (`-GAMEPAD`) — poza
co-op (plan §5.1).

---

## 5. Q10 — profil, dźwięk, kopia kamery

### 5.1 Profil, który wpływa na symulację [K] (`profile_reads.txt`: 118 wywołań gettera)
Zapis gry tych pól nie niesie: w `0x00511340`, `0x00511780` i serializacji kampanii getter profilu nie pada, a jedyny
w `0x004C4570` (`0x004C5E30`, gałąź odczytu) czyta rozdzielczość `+0x54` do przycięcia kamery. Pola:
- **`+0x1C` trudność** — AI i postacie w takcie: `0x00438710`, `0x00438620` (przez `0x00424D50` z AI),
  `0x00475BD0`, `0x004859B0`, `0x004936F0` (krok bohatera), `0x0049D5E0`, `0x004A0A30`, `0x004BA400`, `0x004BA550`,
  `0x004D9700`, `0x0055BC90` (kampania), nagroda w `0x004E3260` (`0x004E3400`), **natywna #238 `0x0057B150`** (skrypt
  dostaje trudność), konstruktor `RHGame` (`0x0050E1BC..0x0050E1E2`).
- **`+0x53`** — `0x005C2EC0` (dodanie znacznika `RHTitbits`): przy `[profil+0x53] == 0` znaczniki typów 5, 6, 7
  **w ogóle nie powstają** (`0x005C2EF9..0x005C2F0C`); inaczej dostają id z licznika `[+0xAC]`, a typy 5 i 6 wołają
  `rand()` w `Tick` (`0x005C7AC0`, WP-30a). Różne ustawienie = inna lista, inny licznik, inne losowania.
- **`+0x51`** → `[el+0x8E]` wszystkich elementów przy budowie poziomu (`0x004C165D`, `0x004C16A3`) i po menu pauzy
  (`0x004C02D0`); czyta rysowanie (slot `+0x24`) i **natywna #184 `0x00579830`**, pisze natywna #188 `0x00579880`. Pola
  nie ma w pliku zapisu (`0x00462330`). [N] czy jakiś skrypt czyta #184.
- lokalne: `+0x54 / +0x58` rozdzielczość (viewport; przez `0x004C0040` → `0x005758D0` może zmienić zoom — lokalnie),
  `+0x52` (funkcje rysowania stożków `0x0058C6F0` na `[E+0x43F4]`), `+0x50` (`0x004A9990` wkleja obiekt do obrazu
  poziomu, `0x004AA930` z rysowania), `+0x4C` (kolejka głosu bohatera `0x0049BFD0`, `[pc+0x564]`, `[pc+0x56C]` — tych
  pól nie ma w `Serialize` bohatera `0x00493DA0`), `+0x20` (tekst okna „Debrief”), `+0x00`, `+0x2C`, `+0x34`, `+0x6C`
  (dźwięk, menu, klawisze).

### 5.2 Logika pytająca o dźwięk [K]
- `0x005A88E0` (z `0x00450B60` i innych) **odtwarza dżingiel** (strumień z `Data\Sounds\`, wywołanie zwrotne końca
  `0x005A77D0` → `[snd+0x27E]`, które czyta tylko aktualizacja dźwięku `0x005A94C0`). `FSOUND_IsPlaying`
  (`0x005E39D6`) woła tylko po to, by zatrzymać poprzedni strumień (`0x005A90D0`). `0x00450B60` wyniku nie używa —
  ta droga niczego do logiki nie oddaje.
- **Ale słuch NPC zależy od dźwięku.** Krok NPC (slot `+0x28` `0x0048A980`, w takcie) woła `0x0048A830(npc)`
  (`thiscall`, `ret`, prolog `83 EC 10 56 8B F1`): szum otoczenia w miejscu NPC = maksimum `0x005B3C40(źródło, poz)`
  po źródłach z wektora menedżera `[[0x006C1070]+0x200]` (`0x0048A8E7..0x0048A94A`) → `[npc+0x4FA]`; słyszenie
  `0x0048CEC0`: głośność − szum (`0x0048CFEF..0x0048CFF9`). `0x005B3C40` liczy tylko źródła z `[źródło+0x4C] != 0`
  (`0x005B3CE0`). Wektor i flagę zmieniają:
  - **rysowanie**: obiekty zwracają z metody rysującej żądania dźwięku, `0x004D16B0` (z `0x004D0CA4`, `0x004D1257`)
    rejestruje źródło `0x005A8880` → `0x005B4E60` **tylko przy włączonym dźwięku** (`[snd+0x20B]`, `0x005A8880`) i
    włącza je `0x005A87F0` (`[+0x4C] = 1`);
  - **aktualizacja dźwięku** w czasie rzeczywistym: `0x005A9420` → `0x005A7220` wyłącza źródło (`[+0x4C] = 0`,
    `0x005A7239`) albo losuje następne odtworzenie (`rand()` `0x005A726C` — generator dźwięku);
  - natywna #149 `0x00575560`, wczytanie (`0x004AE470`, `0x005B3880`).

  Szum, a więc i to, czy strażnik usłyszy, zależy od kamery (które obiekty narysowano), od klatek, od opcji dźwięku i
  od stanu FMOD. [N] jak często zmienia to decyzję AI — pomiar A1.4 (scena ze źródłami, dźwięk wł. / wył., kamera
  daleko / blisko). Lekarstwo w co-op: hak `0x0048A830` liczący szum deterministycznie (np. ze wszystkich źródeł
  poziomu bez patrzenia na `[+0x4C]`, albo stała).
- Pozostałe wyniki dźwięku używane w logice (`sound_ret_used.txt`): `0x005B4E00` (źródło o numerze — dane poziomu),
  `0x005B3C40` (wyżej), `0x005B4FA0` (wczytanie `0x004AE470`); okno rozmowy pyta `0x005A9BF0` / `0x005A9B30` (czy mowa
  trwa) — tylko w pętli okna. `0x005A8220` z `0x0047347C` — wynik pominięty (plan §2.9).

### 5.3 Kopia kamery i zoomu w menedżerze dźwięku [K]
`0x005A8700` (jedyne wywołanie: natywna #148 `0x00575552`) → `0x005A8650` pisze słuchacza `[snd+0x138]` (`Vec2`),
`[snd+0x140]` (zoom), `[snd+0x27C]`, `[snd+0x27D]`, potem sprawdza słyszalność aktywnych źródeł (`0x005A71F0`,
`0x005A7110`). Spoza modułu dźwięku tych pól nikt nie czyta, a wyniki funkcji dźwięku, których logika używa, ich nie
dotyczą (§5.2). Logika kopii kamery z menedżera dźwięku nie czyta.

---

## 6. Q25 — wątek drogi i lista rysowania [K]

- **`[0x006C0AA8]` to stała `Vec2(64.0, 64.0)`** — rozmiar komórki siatki stref: inicjator statyczny `0x004E7440`
  (wpis tablicy CRT `0x006A629C`) → `0x004E7450` (`push 0x42800000` ×2, `0x005FC3C0`), destruktor `0x004E7480`
  rejestrowany `atexit` (`0x004E7470`). Poza nimi tylko
  odczyty: `0x004E8EA6`, `0x004ED534`, `0x004ED8BF`, `0x004EF119`, `0x004EFAC3`, `0x00557492` (liczenie drogi
  `0x00556990`); `0x006C0AAC` nie ma ani jednego odwołania. Na każdej maszynie ta sama.
- **`0x004D1D00`**: sortuje `E+0x49D8` (`0x004E6690`, porównanie `0x004D1800` → `0x00462A30`): głębia
  `[[el+0x50]+0x1C4]`, przy równej głębi **id `[el+0xC]`** (`0x00462A4C..0x00462A5F`) — porządek ścisły, bez adresów.
  Potem dla każdego A z `E+0x4998` (kolejność wektora = kolejność dodania `0x004D8460`, usuwanie `0x004D88E0`) dopisuje
  te B z posortowanej listy, dla których `0x004AA980(A, B)` (geometria: pozycja B `[[B+0x50]+0x24]` wobec łamanej
  `A+0xD4` albo `[A+0x50]+0x28`), potem A; na końcu reszta B (`0x004D1E14..0x004D1ECE`). Adresów ani `rand()` nie ma.
- Głębię `[S+0x1C4]` pisze `0x005BD560` — z kroków elementów i sekwencji (slot `+0x28`, `+0x54`), czyli w symulacji.
  Testy trafienia z listy zbudowanej na początku fazy poleceń są więc deterministyczne, o ile pozycje są prawdziwe
  (plan już to zakłada); zastrzeżenie: wartości NaN — [N], niespodziewane.

---

## 7. Sprzeczności z planem i proponowane zmiany

1. **§3.3 „Okno otwarte w środku polecenia”, §5.5, §3.8 (`coop_modal`, `Hook_DialogLoop` / `Hook_ShowDialog`), §4.1
   poz. 1 i 23** — plan przełącza stan lokalny tylko w fazie poleceń. Okna z logiki (rozkazy 12 / 16, natywne #17 /
   #202 / #239) otwierają się głównie **w takcie**, a także przy wczytywaniu i w `PostInitialize`; pętla okna rysuje,
   kroczy kamerą, czyta klawiaturę przez tłumacza i losuje (§1.1, §1.5). *Zmiana:* `OnDialog(entering)` w każdym
   kontekście symulacji odkłada cały kontekst (tłumacz, zaznaczenie, F, blok kamery sesji, wspólny generator → lokalny)
   i wstawia żywy; przy wyjściu z pętli przywraca. Zapora RNG: „faza” jest zawieszona na czas pętli okna.
2. **§2.1, §2.6, §5.5, §5.7, dodatek A** — „okno komunikatu `[pGame+0x29A8]`” i „okno potwierdzenia `0x005368D0`” to
   jeden obiekt; takt stoi tylko w animacji; pytanie otwiera rysowanie u każdego gracza. *Zmiana:* opis z §1.3; u
   klientów pytanie zablokowane (okno z napisem „czeka na gospodarza”), „nie” gospodarza jako polecenie sesji
   zamykające okno u wszystkich; przyciski HUD `pGame+0x27D0` / `+0x28BC` u klienta zablokowane już w HUD (WP-41b).
3. **§3.3 (klasy), §3.7 (tabela dozwolonych), dodatek B** — kat. 0 kody 11 i 12 jako zdarzenia od gospodarza
   wykonywane u wszystkich: u klienta 12 wczyta **jego** szybki zapis albo pokaże pytanie, 11 zapisze pliki. *Zmiana:*
   11 i 12 przechwytywać u gospodarza w haku tłumacza i zamieniać na `SAVE_POINT` / własne wczytanie → SYNC; w sieci
   tylko 41, 42, 44; 11 / 12 z drutu = błąd protokołu.
4. **§3.3 (klasa LOKALNE: kat. 0 36–38), WP-30a §5.2** — 36 / 37 to konsola z poleceniami zmieniającymi symulację.
   *Zmiana:* kat. 0 36, 37 → BLOKADA w co-op (oszustwa tylko przez `co cheat`); 35 i 38 zostają lokalne.
5. **§2.6 (RHGame kat. 0 „[N] co robią”)** — uzupełnić z §2.1 (28 / 29 kursor i pasek HUD, 33 / 34 HUD, 39 pusty, 46
   bufory wejścia). Silnik: kod 45 tylko wygląd (rodzaj misji 8); kat. 2 kod 40 = posiłki z `rand()` i nowym
   bohaterem → §5.3 planu: bohater dodany w misji jest „niczyj”.
6. **§4.1 (nowa pozycja), §2.9, §4.1 poz. 20, R3** — słuch NPC zależy od źródeł dźwięku włączanych przez rysowanie i
   wyłączanych przez FMOD (§5.2). *Zmiana:* nowa pozycja „szum otoczenia `0x0048A830`” z rozwiązaniem: hak
   deterministyczny w procesie co-op (WP-10b), pomiar w WP-12 / A1.4; odpowiedź na §2.9: `0x005A88E0` niczego nie
   oddaje.
7. **§4.7 (HELLO), §3.5 krok 7 (`SYNC_GO`), R17** — profil wpływa na symulację (trudność, `+0x53`, a przez #184 może
   `+0x51`), a zapis tego nie niesie. *Zmiana:* `SYNC_GO` niesie `[profil+0x1C]`, `+0x51`, `+0x53` gospodarza, klient
   wstawia je do swojego profilu w pamięci na czas sesji (albo twardy warunek w HELLO).
8. **§4.3 (maska haszu pełnego), §3.2 (zbiór F)** — maska z §3.6 zamiast obecnej listy (`+0x476C..0x4780` to za mało:
   strumień ma blok `+0x4780..0x48BF` w jednym kawałku, minimapę, dźwięk, `RHGame +0x3558 / +0x3559`, pola
   najechania elementów); F += `E+0x4D85`, `E+0x4D88..0x4D97`; skutki uboczne gałęzi zapisu += strefa pod lokalnym
   wskaźnikiem `E+0xC4..0xCC`, `E+0x48D0`, lista `E+0x4AB0`. Q9 [N] o liście sekwencji zamknięte: zapisywana bez filtra.
9. **§4.1 poz. 24, R5, §5.8** — lista dróg z HUD z §4: nowe rodzaje poleceń `HUD_HERO_STATE`, `HUD_PANEL_ACTION`
   (w misji, WP-31b / WP-32), obozowe — w `CAMP_ACTION` (WP-30c, WP-61); zapis „Sherwood” z HUD jako `SAVE_POINT`
   gospodarza.
10. **§5.2, A4.1, A1.2 i („odprawa”)** — stałej odprawy nie ma (§1.4). *Zmiana:* „okna otwierane przez logikę na
    starcie misji (rozmowa, tekst — z danych poziomu)” zamiast „odprawa”; samoczynne menu pauzy jest tylko po
    wczytaniu „Continue” i przy SYNC z plikiem `CoopSync` nie wystąpi.

---

## 8. Zostaje [N]
- Które poziomy otwierają okna na starcie i w poleceniach (dane) — A3.2, nagranie N2.
- Jak często szum otoczenia zmienia decyzję AI i jak szybko źródła się przełączają — A1.4 (dźwięk wł. / wył., kamera).
- Czy skrypty poziomów wołają natywne #23 (konsola), #184 / #188 (`[el+0x8E]`), #238 (trudność) — przegląd skryptów.
- Czy usuwanie `RHGroundMark` zależy od klatek — bariera zapisu WP-12.
- Czy do konsoli da się wejść w wydaniu GOG bez kodu.
- Panele obozu `0x0055ED40` / `0x0055ED70` — lokalne czy wspólne (WP-30c).
