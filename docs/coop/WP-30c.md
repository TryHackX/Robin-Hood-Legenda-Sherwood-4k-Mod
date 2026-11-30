# WP-30c — rozpoznanie statyczne: obóz, start i koniec misji, skrypty poziomów

Stan: 2026-11-30. Tylko listing `tools\out\Game.exe.asm`, plik `Game.exe` i pliki danych do odczytu (`DATA\Levels\*.scb`,
`1045\Data\Text\Level.res`); nic nie budowane, nic nie uruchamiane, żaden plik źródeł ani `COOP_PLAN.md` nie zmieniony.
Odpowiedzi na Q17–Q24 i Q26 z `docs\COOP_PLAN.md` §8.3 (wersja 2.2). Buduje na `docs\coop\WP-30a.md` i
`docs\coop\WP-30b.md` — tamtych ustaleń tu nie powtarzam.

Legenda: **[K]** sprawdzone w listingu albo w pliku danych (adres przy twierdzeniu), **[N]** nie da się rozstrzygnąć
statycznie — przy każdym jest to, co rozstrzyga, **[Z]** zmierzone wcześniej (cytat). `E+…` od `RHEngine`, `pGame+…` od
`RHGame` (`[0x006C0B3C]`), `kampania+…` od `[0x006C07FC]`, `pc+…` od postaci, `#n` = funkcja natywna skryptu n
(tabela `tools\out\coop_30a\scripttab.txt`).

Narzędzia robocze (nieśledzone, `tools\out\coop_30c\`):
- `scb.py` — parser i deasembler skompilowanych skryptów `*.scb` (format z ładowania `0x0063B2D0` / `0x0063A940` i
  maszyny `0x00639370`; opis w nagłówku pliku): `funcs`, `dis`, `natives`, `imm`. Wszystkie 39 plików `*.scb`
  parsują się do końca bez reszty bajtów;
- `q26.py` → `q26.txt` (natywne z Q26 we wszystkich skryptach), `native_names.txt` (nazwy natywnych z ich komunikatów
  błędów), `camp_script.txt` (deasemblacja funkcji obozu i przykładu z H02), `restext.py` (teksty interfejsu z
  `Level.res`, blok TEXT `0xF443B`, ten sam, który czyta `GetText 0x005E23D0` → `0x006009E0`), `f_*.asm` (wycinki).

Maszyna skryptów w skrócie [K]: rozkaz 12 B w pamięci (`+0` kod, `+4` symbol / argument A, `+6` symbol, `+8` argument B;
w pliku 1 + 8 B); kody: 5 wywołanie funkcji, 11 argument natywnej, **12 wywołanie natywnej `[0x006C1944][A]`**
(`0x00635210`), 13 wynik natywnej, 14 skok, 15 / 16 skok gdy ≠ 0 / = 0, 17 kopia, 19 stała, 25–31 arytmetyka i logika,
36–41 porównania (`le`, `lt`, `ge`, `gt`, `ne`, `eq`), 32–35 i 42–47 to samo na float. Symbole: `0x4000` globalna
modułu, `0x8000` lokalna, `0xC000` tymczasowa (przesunięcie w bajtach).

---

## 0. Najważniejsze wnioski

1. **„Skierować do punktu wyjścia” to dokładnie mechanika gry** (Q20): w obozie jest **strefa wyjścia** (lokacja 227,
   skrypt `Zone_de_deployement_8000002d`). Drużyna misji = bohaterowie, którzy **weszli do tej strefy**; dopisuje ich
   i wypisuje skrypt strefy w `Tick` (`EnterZone` → #165, `ExitZone` → #166) na listę `kampania+0x1B0`
   (`[kampania+0x1B4..0x1B8]`). Zielona ikona „Wybierz drużynę” (`pGame+0x21E4`, podpowiedź 0x12B) tylko **wysyła
   zaznaczonych do strefy** (skrypt poziomu, wiadomość 1000 → `SendToDeploymentZone`); bohater doprowadzony tam
   zwykłym kliknięciem też trafia do drużyny.
2. **Drużyna nie wynika z zaznaczenia ani z paneli HUD** — plan §2.14 („wniosek”) i §5.8 („suma zaznaczeń”) się mylą.
   W co-op nie trzeba żadnej „sumy”: każdy gracz prowadzi swoich bohaterów do strefy, skrypt liczy wszystkich.
3. **Ikona „Wybierz drużynę” (`+0x21E4`) jest dla każdego gracza**, nie tylko gospodarza: `0x00578D80(0, 1000)` wykonuje
   skrypt od razu (`0x0058A940` → … → `0x004CA410`, gałąź `0x004CAA03` → `ProcessMessage`), a skrypt chodzi po
   **zaznaczeniu** (#249 / #250 = `E+0x49F8`) i losuje punkty (`rand()`, #161). `CAMP_ACTION(SEND)` w kontekście
   polecenia gracza p rusza tylko jego bohaterów. Przycisk startu to **V = `pGame+0x27D0`** (zapis „Sherwood” + pytanie
   0xFD → kod 41) — on jest gospodarza.
4. **Kod 41 i 44 nie mogą iść w ramce do klientów** (Q19, Q18): 41 ustawia w słuchaczu RHGame stan 4 (klient sam
   zbudowałby misję i zapisał własny `Restart`), 41 przy `[pGame+0x57]` i 44 otwierają modalną mapę kampanii
   (`0x0050E880`) — u każdego, kto je wykona. Wykonywać tylko u gospodarza, od razu (jak kod 12), i kończyć epokę
   SYNC-iem; w ramce zostaje tylko 42.
5. **`[pGame+0x57]` = tryb „wymiana Wesołych Kompanów na tarcze”** (Q19): zamiast misji kości (`rand()%200` na
   kompana) w samym obozie, potem mapa. Ustawia go okno wyboru misji na mapie (`0x005358D0` / `0x00535910`).
6. **Panele HUD obozu są stanem wspólnym** (Q17): flagę `[panel+0xCA9]` zapisuje plik zapisu (`Serialize` bohatera
   `0x00493DA0`), a metody bohatera wybierają według niej zdarzenie (kat. 2 kody 26 / 27 / 30 — 26 zeruje `E+0x471A`)
   albo wywołanie panelu wprost. Lista musi być taka sama u wszystkich (jest, bo słuchacz RHGame wykonuje zaznaczenia
   każdego gracza wszędzie); lokalny jest tylko przewijacz `+0x1C48` / `+0x1D14`.
7. **Koniec misji** (Q22): warunek liczy skrypt poziomu (`CheckVictoryCondition` z `Tick`, `0x004C71E6`) — 1 →
   `0x004E3220` → okno z pytaniem w następnym takcie, 2 → koniec od razu bez pytania. „Wszyscy w punktach wyjścia” jest
   w skrypcie każdego poziomu inaczej (licznik stref wyjścia vs #245, albo #246 „wszyscy żywi w strefie”, albo cele).
8. **Wczytanie w obozie** (Q23) idzie zwykłą drogą stanu 7, ale `Run` po udanym odczycie w obozie wysyła skryptowi
   wiadomość **1001** (`0x0050FD51..0x0050FD58`, `InitializeProductionZones`), a `Initialize` skryptu biegnie **przed**
   odczytem (`0x0050F855`). „Sherwood” zapisuje tylko przycisk V (`0x00510AC2`); w obozie nie ma `Restart`.
9. **`Campaign.bck` jest migawką kampanii z wejścia na poziom**, pisaną na starcie `Run` (`0x0050F896`) **przed**
   wczytaniem stanu 7, czyli po budowie poziomu z `rand()` o ziarnie z chwili startu procesu (Q24). W pliku zapisu to
   pierwszy blok kampanii; odczyt nadpisuje go od razu drugim — po wczytaniu to nie jest stan symulacji.
10. **Skrypty** (Q26): #23 (konsola) — 0 wywołań, #184 (odczyt `[el+0x8E]`) — 0, #238 (trudność) — 0; #188 — 36
    (zapis `[el+0x8E]`, głównie `Initialize`). Okno tekstu na starcie poziomu otwiera 36 z 39 skryptów.

Zmiany planu: §10. Zostaje [N]: §11.

---

## 1. Q20 — czy bohaterowie idą do wyjścia obozu [K]

**Tak.** Droga od ikony do drużyny:
1. HUD: przycisk `pGame+0x21E4` (podpowiedź tekst 0x12B „Wybierz drużynę”, `0x0050D189`) → `0x00578D80(0, 0x3E8)`
   (`0x00510CAC..0x00510CBD`, bez żadnego warunku). Natywna #109 `0x00578D80`: sekwencja typu 0xF
   (`0x005866A0(…, 0xF, cel)`, parametry 3 = wiadomość, 4 = 0, 5 = 0) → `0x0058A940` — **wykonywana od razu**:
   wykonawca `0x004CA410`, gałąź `0x004CA9D9..0x004CAA03` → `0x00404380(E+0x64, …)` = `ProcessMessage` skryptu
   poziomu (gdy skrypty włączone, `[0x006C0691]`).
2. Skrypt obozu `SHERWOOD.SCB`, moduł `StartUp`, `ProcessMessage` (ip 4399): wiadomość 1000 (ip 4420..4437) →
   `n = #249()` (`0x0057B5E0` = `[E+0x4A00]`, liczba zaznaczonych), dla i < n: `pc = #250(i)` (`0x0057B5F0`, i-ty
   z `E+0x49F8`) → `SendToDeploymentZone(pc)`.
3. `SendToDeploymentZone` (ip 51..127): `#97(pc, lokacja 227)` (`0x00571DE0`, „czy postać w strefie”) → jeśli już
   jest, nic; inaczej dwa razy `#161(100)` (`0x00578680` = **`rand() % n`**) × 0,01 → punkt w czworoboku lokacji
   207–210 (`#213`, interpolacja) → `#30` (początek zapisu sekwencji) / `#45(pc, punkt, 1)` (`0x005740B0`,
   „RecordMove”) / `#31` — rozkaz marszu.
4. Wejście do strefy (zdarzenie strefy z kroku postaci w `Tick`: `0x0046C8F0` / `0x0046EA20` → `0x0057FCC0` →
   `0x004089F0`) → `Zone_de_deployement_8000002d::EnterZone(pc)` (ip 34..99):
   - nie postać gracza (`#79` „IsActorPC”) → nic;
   - `#173() == 0` (`0x005795B0` = `[pGame+0x57]`, zwykła misja) i `#163() ≥ #174()` (liczba w drużynie ≥ limit:
     `0x005791D0`, `0x00579300` = `[[kampania+0x17C]]+0x72`, 5 bez wybranej misji) → `SendAway`;
   - `#172() == 0` (`0x00579410`, brak wybranej misji) → `SendAway`;
   - inaczej **`#165(pc)`** (`0x00579210`): `0x00455400(kampania, [pc+0x5F8])` — dopisanie do drużyny, `0x00514670`
     (odświeżenie przycisku V), `[pc+0x92] = 1`, `[pc+0xA0] = 0`, `[pc+0xA4] = 2` (ikona ✓ nad głową); przy pierwszej
     drużynie spełniającej wymagania misji (`#170` → `0x00453CD0`) `bMissionTeamValid = 1` i `#27(1)`, `#27(2)`,
     `#27(3)`.
5. `ExitZone(pc)` (ip 100..116): postać gracza → **`#166(pc)`** (`0x00579280`): `0x004555F0` (wypisanie) i
   `0x00514670`. `SendAway(pc)` (ip 0..26): kwestia (`#62(pc, 14, rand()%3)`) i marsz do lokacji 10.
6. `Hourglass` (z `Tick` `0x004C71AF`) woła `CheckDeploymentZone` (ip 3953): gdy w strefie stoi więcej postaci niż ma
   drużyna, każdą spoza drużyny odsyła do lokacji 10. `Initialize` obozu woła `LetPCsLeaveDeployementZone`
   (ip 3304): wszyscy bohaterowie ze strefy wychodzą (losowy punkt między lokacjami 10 i 11).

Wniosek dla co-op: strefa i lista drużyny zmieniają się w takcie — deterministycznie, wspólnie, bez polecenia
specjalnego. Każdy gracz prowadzi do strefy bohaterów, których trzyma (ikoną albo kliknięciem); drużyna to wszyscy w
strefie. Ikona musi być poleceniem `CAMP_ACTION(SEND)` dozwolonym **każdemu**, wykonywanym w kontekście polecenia
gracza p (zaznaczenie(p) w `E+0x49F8`, wspólny generator), bo skrypt czyta zaznaczenie i losuje. To odpowiada słowom
użytkownika i zamyka „do potwierdzenia” pkt 2 z §12.

## 2. Q17 — gdzie żyje drużyna, panele, przewijanie [K]

- **Drużyna**: wektor wskaźników rekordów bohaterów `kampania+0x1B0` (początek `+0x1B4`, koniec `+0x1B8`), klucz
  `[pc+0x5F8]`. Piszą: `#165` / `#166` (tylko skrypt strefy obozu — §9), czyści `0x004559F0` (budowa poziomu obozu
  `0x00454974` przy `[kampania+0x148] == [kampania+0x178]`; destruktor `RHGame` `0x0050A05C`, gdy nie obóz;
  wymiana na tarcze `0x00514630`; `0x0045565B`, `0x0045581B`). Czytają: `#163` / `#164`, `0x00514970` → `0x00455A40`,
  `0x00453CD0` (wymagania misji `[misja+0x78]`, `+0x88`), `0x005DCFD0` (panel misji), budowa misji (§3). W pliku zapisu
  (serializacja kampanii `0x00452F20`, `0x004533D8`).
- **Panele** `[pGame+0x196C]` (lista: `+4..+8` pokazane, `+0x14` do dodania, `+0x24` do usunięcia, `+0x34` indeks
  przewijania, `+0x38` „przelicz”): w obozie uchwyty RHGame kat. 2 kodów 13 / 15 (`0x00513520`) i 14 / 16
  (`0x00513620`) dodają panel zaznaczanego (`0x00493660(pc, 1)` → `0x0050EFB0` → `0x0055E710`, `[panel+0xCA9] = 1`),
  kod 18 usuwa (`0x005134C0`: `0x004936A0` → `0x0050EFD0` → `0x0055EB30`, `[panel+0xCA9] = 0`; z argumentem 0
  `0x0050EFF0` → `0x0055EBC0` — **wszystkie**). Przy każdym obiegu `0x0050F010` → `0x0055EDA0`. W misji ta sama lista
  to cała drużyna, a 13–18 zmieniają tylko wygląd (`0x005D6690` / `0x005D67E0`).
- **`[panel+0xCA9]` nie jest tylko wyglądem**: `Serialize` bohatera zapisuje go i po odczycie odtwarza panel
  (`0x00494264..0x00494271`, `0x004941A1..0x004941C2`); metody bohatera `0x0049D6C0`, `0x0049D780`, `0x0049D890`,
  `0x0049D960`, `0x0049DA00` przy fladze wysyłają przez tłumacza kat. 2 kody 30 / 27 / 26 (26 → silnik `E+0x471A = 0`),
  bez niej wołają panel wprost (`0x005D9B70`, `0x005D9950`, `0x005D9A60`). Czyta też `0x004936E0` (z `0x00514140`,
  `0x0045F500`). **Lista paneli jest więc wspólna** i musi wynikać z poleceń na każdej maszynie — tak, jak plan każe
  słuchaczowi RHGame wykonywać zaznaczenia wszystkich graczy. Nie wolno jej „poprawiać” lokalnie (np. chować cudzych
  paneli przez usunięcie z listy); ukrywanie — najwyżej w rysowaniu.
- Uwaga: zaznaczenie z zastąpieniem (kat. 2 13 / 14) w uchwycie silnika najpierw wysyła przez tłumacza **18(0)**
  (`0x004DC331..0x004DC350`), a uchwyt RHGame obozu na 18(0) usuwa **wszystkie** panele — w co-op zaznaczenie jednego
  gracza zdejmie panele pozostałych (deterministycznie, ale lista ≠ suma zaznaczeń). Zob. §10 pkt 10.
- **Przyciski `+0x1C48` / `+0x1D14`** → `0x0055ED40` / `0x0055ED70`: tylko `[lista+0x34] = (±1) mod n` i
  `[lista+0x38] = 1` — przewijanie paska, gdy paneli > 5 (`0x0050F010`). **LOKALNE**, bez polecenia.
- **Ikona „Wybierz drużynę”** — §1. Czynna (`0x0050F010`, `0x0050F0C5..0x0050F106`), gdy wybrano misję, n paneli > 0,
  n ≤ `[misja+0x72]` (albo `[pGame+0x57]`) i `0x00514970() == 0`, czyli **nie wszyscy zaznaczeni są już w drużynie**
  (`0x00514970` zwraca 1, gdy każdy zaznaczony jest na liście `+0x1B4`, także przy pustym zaznaczeniu). W co-op stan
  ikony liczy się z żywego zaznaczenia (gracz lokalny), ale n — z paneli wszystkich; lepiej n = zaznaczenie lokalne.

## 3. Q19 — start z obozu [K]

- **Przycisk V = `pGame+0x27D0`**: widoczny, gdy drużyna spełnia wymagania misji — `0x00514670` (bez `+0x57`):
  `0x005DCFD0([pGame+0x29AC], kampania+0x1B0)` → `0x0050ECA0(pGame, wynik)` (`[pGame+0x3558]`, przycisk). Woła go
  #165 / #166 (w takcie, u wszystkich), kod 41, zamknięcie mapy (`0x0050EA45`), `0x00514140` (po odczycie). Zgadza się
  z notatką z testu [Z]: V jest, gdy Robin ma ✓ (ikona ✓ = `[pc+0xA4] = 2` z #165).
- Naciśnięcie V w obozie (`0x00510A8E..0x00510AF2`): przy `[pGame+0x57]` tekst 0xF1 (pytanie o wymianę Wesołych
  Kompanów na tarcze), inaczej **najpierw zapis „Sherwood” `0x0050F3D0`**, potem tekst 0xFD „Chcesz rozpocząć wybraną
  misję?”; kod 41 (0x29), `0x0050EA80(pGame, tekst, 41, 1)`. Okno tworzy HUD — **tylko u tego, kto kliknął**.
- **Kod 41** `0x00512A35`: `0x00514670`; bez `+0x57`: `0x004560D0(kampania, 0)` — zatwierdza wybraną misję
  (`[kampania+0x17C]`): usuwa ją z listy dostępnych `+0x158..+0x15C`, pozostałym zwiększa licznik `[m+4]`
  (`0x00456E40` dla przeterminowanych); `0x00456A70` — rekordy `[kampania+0x78..0x7C]` po 0x34 B (`0x005804E0`,
  `0x005803C0`); **`[pGame+0x3550] = 4`** w samym słuchaczu. **Żadna z nich nie bierze składu drużyny.**
- **Skład bierze budowa misji**: nowy `RHGame` → `0x004C0510` → `0x004C2720` (`0x004C1473`) → `0x00450C10`
  (`0x004C2761`; zeruje `[rekord+0x44]` całej listy `+0x118`) → `0x00453E60` (gałąź misji `0x0045455F..0x00454962`,
  gałąź obozu — rodzaj 8 — od `0x00454287`) → `0x004552F0` dla członków `[kampania+0x1B4]` (`[rek+0x44] = 1`, nowa
  postać `0x0048F280`); przy budowie obozu na końcu czyszczenie listy (`0x00454974`).
- **`[pGame+0x57]`** = misja „za tarcze” zamiast zwykłej: ustawia `0x0050ED10(pGame, 1)` z `0x005358D0` (okno wyboru
  misji, §4). Wtedy: filtr zaznaczania nie przepuszcza postaci z `vtbl[0xF8]()` (WP-30a — tylko kompani), limit drużyny
  nie obowiązuje (`0x0050F0DF`, #174 nie jest sprawdzane w `EnterZone`), a kod 41 robi **w obozie**: kat. 2 18(0)
  przez tłumacza, `0x005145B0` (dla każdego z drużyny `rand()%200 < [rek+0x14]` → `0x00455B80` albo `0x00455B20`,
  `E->0x004D8FD0(rek)`, czyszczenie drużyny, statystyka `0x00450B60(3, …)`), `0x00514730` (tarcze, panel) i **mapę
  kampanii `0x0050E880`** (modalna) — bez zmiany poziomu.

## 4. Q18 — wybór misji na mapie kampanii [K]

- Mapa `0x0050E880` (`[pGame+0x54] = [pGame+0x55] = 1`, okno `0x00525DE0` w pętli `DoModal`, dopóki `[pGame+0x56]`;
  po zamknięciu: `[kampania+0x100] == 0` → stan 6, `0x0050EB80(1)`, przyciski `+0x22B0` / `+0x21E4`, `0x0050ED40`,
  `0x00514670`, `[pGame+0x54] = 0`). Otwierają: kod 44 (`0x00512A92`), kod 41 przy `+0x57` (`0x00512A94`), HUD
  `+0x22B0` (`0x00510CD4`, podpowiedź 0x129 „Wybierz misję”), `Run` przy `[pGame+0x54]` z pliku (`0x0050FC5B..0x0050FC64`).
- Klik w misję: `0x00525A20` → `0x00528560` → okno `0x005343E0` (wejście `0x00534300` / `0x00534320`, vtable z
  `0x006796C8`): przycisk `+0x240` → **`0x005358D0`**: `0x0050ED10(pGame, 1)`, `[kampania+0x17C] = [okno+0x92C]`;
  przycisk `+0x440` → **`0x00535910`**: `[kampania+0x17C] = [okno+0x92C]`, `0x0050ED10(pGame, 0)`.
  `0x0050ED10` = `[pGame+0x57]`, `0x0050ECA0`, `0x0050EB80`, `0x00514C50`, `0x0050ED40` (panel misji `[pGame+0x29AC]`
  / `+0x29B0`). Po oknie `0x00528560` pisze dalej kampanię: `0x005286B0`, `0x00527C00`, **`0x004562A0`** (listy
  misji `kampania+0x154..+0x16C`).
- **Wywołania wprost** w pętli modalnej gospodarza, żadne zdarzenie. Zapis: `+0x17C` i listy misji są w serializacji
  kampanii (`0x00453463`, `0x004530C7`), `+0x57` / `+0x54` / `+0x55` w `RHGame::Serialize` (WP-30b).
- Dla co-op: mapa tylko u gospodarza, a po jej zamknięciu — **SYNC z zapisu obozu na żądanie** (stan kampanii po mapie
  to więcej niż `+0x17C`; skrypt strefy od razu z niego korzysta: #172, #174, #170). Polecenie
  `CAMP_ACTION(SET_MISSION)` zamiast SYNC — tylko, jeśli pełny zbiór zapisów mapy okaże się mały [N].

## 5. Q21 — zajęcia w obozie [K]

Nie ma do nich przycisków HUD (poza pięcioma przyciskami z §2–§4 HUD obozu woła tylko tłumacza — WP-30b §4). Zajęcia
robi skrypt obozu w takcie: `Hourglass` (z `Tick`) → `MakeRandom*Actions` / `MakeRandomArrowTraining` /
`MakeRandomSwordTraining` (losowa postać w strefie produkcji `ChooseRandomPCInScriptZone`, `rand()` 24 razy w
`SHERWOOD.SCB`, sekwencje `CustomRecordWork` / `CustomRecordReturnToDuty`; #248 pomija zaznaczonych — w takcie
zaznaczenie = suma, §3.2 planu); tarcze strzeleckie (`TargetA..C::ActivatedByArrow`), obiekty `Info_*::IsTaken`
(okno tekstu #202), raport `Production_Rapport_800001a2::IsTaken` (okno „Debrief” #239). Gracz kieruje do nich
bohaterów zwykłymi poleceniami (marsz, strzał, użycie) — zdarzenia przez tłumacza. `ProcessMessage(1001)` =
`InitializeProductionZones` (#6, #199, #200, bez `rand()`).

## 6. Q22 — koniec misji [K]

- **Kto liczy warunek**: skrypt poziomu. `Tick` co N taktów albo przy `[E+0x4A56]` (`0x004C71C8..0x004C71E6`) woła
  `CheckVictoryCondition` (`0x00404280`): **1** → przy `[E+0x4A50] == 0` `0x004E3220(E, pytać)`, pytać = rodzaj misji
  `[[kampania+0x178]]+0x34` ∉ {3, 6} (`0x004C7213..0x004C7243`); **2** → minimapa i **`0x004E3260` od razu**
  (`0x004C71F1..0x004C7201`) — koniec bez pytania. Natywna #178 (`0x005795C0` → `0x004E3220`) robi to samo ze skryptu —
  38 wywołań w poziomach Str* i Tac* (`Hourglass`, `ProcessMessage`, `IsTaken`).
- **„Wszyscy w punktach wyjścia”** — w każdym poziomie inaczej (`scb.py dis <plik> StartUp CheckVictoryCondition`):
  H02 — strefy `Zone_de_sortie_*` w `EnterZone` / `ExitZone` dodają / odejmują 1 w zmiennej globalnej 3 (#1 / #2), a
  warunek to globalna 2 == 1 i globalna 3 == **#245** (`0x0057B370`: liczba żywych bohaterów drużyny); S05 — także #245;
  H03, H04, S04 — **#246** (`0x0057B3D0`: każdy żywy bohater w strefie, `0x00571DE0`); H07, H10 — strefy wyjścia
  wysyłają wiadomości do skryptu (#109), warunek na zmiennych skryptu; Emb* — przedmioty i cele (#235
  „IsBonusItemPickedUp” i inne); S02, S03 — funkcja skryptu `IsPCSafe`. Gdzie warunek dotyczy bohaterów, liczy się
  **cała drużyna** — w co-op każdy gracz musi doprowadzić swoich; nic do przechwycenia.
- **Kto otwiera pytanie**: `Tick` (`0x004C6FBE..0x004C700D`): przy `[E+0x4A51]` i `0x004E3CD0(E) == 0` (żaden bohater
  drużyny nie ma `[pc+0x5E8] != 0`; liczone na wejściu `Tick` `0x004C6F25`, tym samym wynikiem `0x0050EC40` /
  `0x0050EBE0` włącza przyciski HUD) — `[E+0x4A51] = 0`, `0x0050EA80(pGame, 0xEB, 42, 1)`. Pytanie (`0x005368D0`)
  otwiera rysowanie (WP-30b §1.3). Dla rodzajów 3 / 6 pytania nie ma: `0x004E3220(E, 0)` pokazuje tylko przycisk
  `+0x27D0` (`0x0050ECA0(1)`), którym gracz sam kończy (0xEB / 42). Przerwanie misji: `+0x28BC` (0xEE / 42).
- **Uchwyt odpowiedzi**: „tak” → kat. 0 kod 42 przez tłumacza (`0x0053699E`) → słuchacz silnika `0x004DCD0A` →
  `0x004E3260` (wynik `0x00456540(kampania, [E+0x4A50], 0)`, nagroda, `[E+0x4A52] = 1` albo `[E+0x4A54] = 1`) → następny
  `Tick` zwraca 2 / 3. „Nie” → `0x00536380(okno, 0)`.
- Dla co-op: okno z `Tick` powstaje u wszystkich (plan §5.5 — bez zmian). Okna z przycisków HUD (`+0x27D0`, `+0x28BC`
  w misji, kody 41 / 44 w obozie) powstają **tylko u gospodarza** — przy „nie” nie trzeba `CONFIRM_CLOSE`.

## 7. Q23 — zapis w obozie, wczytanie w miejscu, `0x004C7C90` [K]

- **„Sherwood” `0x0050F3D0`**: jedyne wywołanie `0x00510AC2` (V w obozie przy `[pGame+0x57] == 0`, przed pytaniem
  0xFD); tylko przy `[pGame+0x5A] == 1`; slot profilu `0x0056F730(profil, L"Sherwood", 0x6C0EE8)`, miniatura
  `0x004DA2F0`, `0x00511340(pGame, [[[kampania+0x178]]], zapis, 1)`. `Restart` w obozie nie powstaje (`0x0050F2D0`
  wychodzi przy `[pGame+0x5A]`), więc wejście gospodarza do obozu po misji potrzebuje zapisu na żądanie do SYNC. Przy
  wyjściu do menu obóz zapisuje „Continue” jak misja (`0x005102BA`).
- **Wczytanie w miejscu (stan 7) w obozie działa tą samą drogą** co w misji: `WinMain` `0x0040B36B..0x0040B3D3`
  (`0x00457330(kampania, zapis)` — pierwszy blok kampanii z pliku, nowy `RHGame`, `[pGame+0x3550] = 7`,
  `[pGame+0x3554]`), `Run` → odczyt `0x0050FD37`. Różnice obozu: przed odczytem `Run` woła `Initialize` skryptu
  (`0x0050F855` → `0x004C3740` → `0x00404080`, przy `[0x006C0691]`; w obozie `LetPCsLeaveDeployementZone`,
  `rand()`) i zapisuje `Campaign.bck` (`0x0050F896`); **po udanym odczycie w obozie `0x00578D80(0, 1001)`**
  (`0x0050FD3C..0x0050FD58`) → `InitializeProductionZones`; przy `[pGame+0x54]` z pliku `Run` otwiera mapę
  (`0x0050FC64`). Odczyt w `0x00511340` czyta kampanię dwa razy (`0x00511486`, `0x00511496` — §8) i woła `0x00514140`
  (odświeżenie HUD obozu, `0x004936E0`). Szybki odczyt `0x00512EB0` i zapis `0x00512CB0` nie sprawdzają obozu.
- **`0x004C7C90`** = `[E+0x4768]==0 && [E+0x48C0]!=4 && [E+0x4790]==0 && [E+0x4791]==0` — animacja zoomu i
  przewijanie, czyli pola LOKALNE (WP-30b §3.1); nie zależy od obozu. Woła go szybki zapis (`0x00512CE0`, przy „nie”
  odkłada `[pGame+0x64] = 1`) i szybki odczyt (`0x00512F0C`). Wolno go pytać tylko u gospodarza przy wyborze taktu
  zapisu; `SAVE_POINT` nie może iść przez `0x00512CB0` u wszystkich (każda maszyna odłożyłaby inaczej).
- Dla co-op: SYNC w obozie = zwykły SYNC plus dwie rzeczy w fazie „wczytywanie” — wiadomość 1001 po odczycie i
  `Initialize` przed nim. Czy skutki `Initialize` (rozkazy wyjścia ze strefy) przeżywają odczyt — [N] §11.

## 8. Q24 — czas rzeczywisty i profil w obozie; `Campaign.bck` [K / N]

- **`Campaign.bck`** pisze tylko `0x00457560` (wersja 0x30 + `0x00452F20`), wołany raz — na starcie `Run`
  (`0x0050F896`), **przed** odczytem stanu 7 (`0x0050FD37`). Zapis gry wkleja ten plik do archiwum (`0x004576F0` z
  `0x00511474`) jako pierwszy blok kampanii, a potem pisze kampanię bieżącą (`0x00511496`). Odczyt: pierwszy blok
  (`0x00511486`) i zaraz drugi (`0x00511496`) do tego samego obiektu — **po wczytaniu w pamięci jest kampania bieżąca**.
  Pierwszy blok czyta jeszcze `0x00457330` (`WinMain`, przed budową poziomu).
- **Dlaczego w obozie za każdym razem inny** [Z, WP-01b]: w chwili zapisu `Campaign.bck` generator nie ma jeszcze ziarna
  z pliku (odczyt dopiero później), tylko z `srand(time)` przy starcie procesu (`0x0040A29B`) — a przed zapisem biegnie
  budowa poziomu z `rand()`: tasowanie miejsc startowych w `0x00453E60` (100 zamian, `0x0045437D..0x004543B2`) i
  numer miejsca wpisany do rekordu bohatera tylko w obozie (`0x00455332`: `[rek+0x3C]` przy rodzaju misji 8), oraz
  `Initialize` skryptu z `rand()`. To pasuje do pomiaru (A i B uruchomione razem — ten sam plik, minutę później — inny);
  w misji `[rek+0x3C] = 0xFFFF`, co tłumaczy, czemu tam plik się nie zmienia. Które dokładnie bajty (i skąd różnica
  8 B rozmiaru) — [N] §11.
- **Czy to stan symulacji**: nie po wczytaniu — drugi blok nadpisuje pierwszy, świat i generator przychodzą z pliku.
  Przy SYNC wszyscy czytają plik gospodarza, więc i pierwszy blok jest ten sam. Hasz pełny obozu bez pierwszego bloku
  (zgodnie z planem).
- **Czas rzeczywisty w kampanii**: statystyka 6 = czas gry w sekundach (`0x0050E800` → `0x00450B60(kampania, 6, s)`) —
  przy każdym zapisie (`0x00511455`), menu pauzy, końcu `Run`; czytają ją tylko `0x0050E7D0`, `0x0054D550` (ekran
  statystyk) i `0x0055D370` (profil) — poza symulacją. `GetTickCount` w kodzie mapy kampanii (`0x0052771C`,
  `0x00528ADE`) — okno, poza symulacją. W skrypcie obozu żadnej natywnej z czasem.
- **Profil w obozie**: nic ponad §2.17 planu (natywna #238 — trudność — 0 wywołań w skryptach, §9).

## 9. Q26 — przegląd skryptów poziomów [K]

39 plików `DATA\Levels\*.scb` (`q26.py` → `q26.txt`):
| Natywna | Wywołań | Gdzie |
|---|---|---|
| #23 konsola `0x00576170` | **0** | — |
| #184 odczyt `[el+0x8E]` `0x00579830` | **0** | — |
| #188 zapis `[el+0x8E]` `0x00579880` | 36 | głównie `Initialize` (H02 ×9, H12 ×5, S04 ×5, S05 ×4, Emb07, H03, H09, S01, Str01, Tac21), też `EnterZone` (H02, S04), `ProcessMessage` (H02, H03), `LockDoor` (H07), `InitializeTextStuff` (Str03) |
| #238 trudność `0x0057B150` | **0** | — |
| #109 wiadomość `0x00578D80` | 198 | strefy, akcje, `ProcessMessage`, `Hourglass` — w symulacji |
| #112 zaznacz wszystkich / nikogo | 4 | H07 `ProcessMessage` ×3, obóz `StartRobinsSpeech` |
| #165 / #166 drużyna + / − | 1 / 1 | tylko `SHERWOOD.SCB`, strefa wyjścia |
| #249 / #250 zaznaczenie | 1 / 13 | #249 tylko obóz (wiadomość 1000); #250 na starcie poziomu (`PostInitialize` 9 poziomów, `Initialize` 2), H05 i obóz `ProcessMessage` |
| #178 cele wykonane | 38 | Str*, Tac* |
| #17 rozmowa / #41 `RecordPlayDialog` (rozkaz 12) | 1 / 24 | H05 `IsTaken` / strefy, `ProcessMessage`, `CheckHQStatus` — **żadne w `Initialize` / `PostInitialize`** |
| #202 tekst / #203 `RecordDisplayPopupText` (rozkaz 16) | 242 / 85 | na starcie: #202 w 28 plikach, #203 w 9 (obóz w obu) |
| #239 „Debrief” | 1 | obóz `Production_Rapport_800001a2::IsTaken` |
| #161 `rand()%n` | 72 | 23 pliki; obóz 24 |

- **Okna na starcie poziomu** (`Initialize` / `PostInitialize` / `InitializeTextStuff`): 36 z 39 skryptów otwiera okno
  tekstu — #202 wprost (Emb01–04, Emb06, EmbTut, H02, H05, H09, H12, S02–S05, `SHERWOOD`, Str01–03, Tac01–06,
  Tac17–19, Tac21) albo #203 w sekwencji (Emb05, Emb07–09, H01, H04, H10, S01, `SHERWOOD`); bez okna na starcie: H03,
  H07, `SherwoodOutro`. Rozmów na starcie nie ma. Dla N2 / A3.2: każdy start misji w co-op zaczyna się od okna u
  wszystkich (plan §5.5 to obejmuje).
- **Wiadomość 1000** w obozie — §1; 1001 — §5 i §7; 0 i 2 obsługuje ten sam `ProcessMessage` (akcja przy ognisku,
  kwestie po wymianie na tarcze).
- Uboczne: #262 (`0x0057BFF0`, czyta rozdzielczość `[profil+0x54/+0x58]`) woła H04 `ProcessMessage` (ip 1603) —
  co robi z rozdzielczością, [N] §11.

## 10. Sprzeczności z planem i proponowane zmiany

1. **§2.14 „Wniosek”** („drużyna w obozie wynika z zaznaczenia i paneli HUD”) — błędne. *Zmiana:* drużyna =
   `kampania+0x1B0`, dopisywana / wypisywana przez skrypt strefy wyjścia (lokacja 227) w takcie (#165 / #166, §1–§2);
   `pGame+0x21E4` to „Wybierz drużynę” (wysyła zaznaczonych do strefy), V = `pGame+0x27D0`; `0x00514970` = „wszyscy
   zaznaczeni już w drużynie”; `[pGame+0x57]` = wymiana na tarcze.
2. **§5.8 „Wybór bohaterów”** (suma zaznaczeń, sprawdzenia „na sumie”) — niepotrzebne. *Zmiana:* każdy zaznacza swoich
   i prowadzi ich do strefy wyjścia (ikoną albo kliknięciem); drużyna to wszyscy w strefie, liczy ją skrypt w takcie,
   bez kodu co-op. Limit `[misja+0x72]` pilnuje `EnterZone` (`SendAway`).
3. **§5.8 „Skierować do punktu wyjścia”, §2.16 (wiersz obozu), §5.8 „Akcje interfejsu obozu”** — ikona `+0x21E4` jest
   opisana jako „wyślij” gospodarza. *Zmiana:* `+0x21E4` → `CAMP_ACTION(SEND)` **dla każdego gracza**, wykonywane w
   kontekście polecenia gracza p (skrypt czyta zaznaczenie(p), losuje wspólnym generatorem); `+0x27D0` (V) → gospodarz:
   `SAVE_POINT` „Sherwood”, potem pytanie, „tak” = kod 41; `+0x22B0`, `+0x28BC` (obóz) → gospodarz, mapa, potem SYNC;
   `+0x1C48` / `+0x1D14` → LOKALNE (przewijanie). Stan ikony u klienta liczyć z jego zaznaczenia.
4. **§3.3 klasa SESJA, §3.7, dodatek B** („41, 42, 44 → do ramki gospodarza jako zdarzenia”) i **§5.8 „Start”** („kod 41
   → stan 4 wykonuje się u wszystkich … klienci nie przechodzą sami”) — sprzeczne ze sobą i z kodem: 41 ustawia stan 4
   w słuchaczu, 41 przy `+0x57` i 44 otwierają mapę u każdego, kto je wykona. *Zmiana:* 41 i 44 (oraz `+0x22B0`) u
   gospodarza wykonywane od razu lokalnie, nigdy w ramce (z sieci — błąd protokołu), i kończą epokę: 41 bez `+0x57` →
   SYNC z `Restart` nowej misji (jak dziś w §5.2); 41 przy `+0x57`, 44, `+0x22B0` → po zamknięciu mapy zapis obozu na
   żądanie i SYNC. W ramce zostaje tylko 42.
5. **§5.5 „nie” gospodarza = `CONFIRM_CLOSE`** — dotyczy tylko okna z `Tick` (kod 42). Okna z przycisków HUD
   (41 / 44 w obozie, 42 z `+0x27D0` / `+0x28BC` w misji) istnieją tylko u gospodarza — „nie” zamyka je lokalnie.
6. **§5.7** — [N] „co skrypty sprawdzają” zamknięte (§6): warunek liczy `CheckVictoryCondition` / #178, wynik 2 kończy
   misję bez pytania, dla rodzajów 3 / 6 pytania nie ma (tylko przycisk V gospodarza), pytanie czeka, dopóki któryś
   bohater ma `[pc+0x5E8] != 0`. WP-62 nie potrzebuje haków na strefy.
7. **§2.17, §3.5 krok 7, §12 pkt 13** — `[profil+0x51]` jako pole symulacji: żaden skrypt nie woła #184, więc
   (przy pełnej liście czytających z WP-30b §5.1) `[el+0x8E]` czyta tylko rysowanie. *Zmiana:* `+0x51` → LOKALNE
   (usunąć z `SYNC_GO` albo zostawić jako nieszkodliwe); `+0x1C`, `+0x53` bez zmian. Q26 o #23 / #238: 0 wywołań.
8. **§5.8 `Campaign.bck`, WP-60** — §8: migawka z wejścia na poziom, inna z powodu `rand()` przed odczytem; po
   wczytaniu nie jest stanem. WP-60 nie musi tego mierzyć w lockstepie — wystarczy, że hasz pomija pierwszy blok.
9. **§5.2, WP-13 (faza „wczytywanie”)** — w obozie `Run` po odczycie wysyła wiadomość 1001 (`0x0050FD51`), a
   `Initialize` skryptu biegnie przed odczytem (`0x0050F855`). Obie muszą być w fazie wczytywania (tłumacz świata,
   wspólny generator — `Initialize` obozu losuje).
10. **§3.2 (trasowanie zdarzeń logiki, „kat. 2 z argumentem 0 (13, 18, …)”) i §5.3** — poza pytaniami, ale trafia w
    obóz: uchwyt silnika kodów 13 / 14 wysyła 18(0) przez tłumacza w trakcie polecenia gracza p
    (`0x004DC331..0x004DC350`). Według obecnej reguły 18(0) poszłoby do wszystkich tłumaczy i do świata z sumą
    zaznaczeń — zaznaczenie z zastąpieniem odznaczyłoby bohaterów innych graczy. *Zmiana:* 18(0) wysłane z uchwytu
    zdarzenia gracza p zostaje w widoku p (WP-31a / WP-32). W obozie i tak usuwa wszystkie panele (§2) — WP-60 może po
    fazie poleceń odbudować listę paneli z tabeli blokad (ta sama operacja na każdej maszynie).
11. **§12 „do potwierdzenia” pkt 2** — rozstrzygnięte (§1): w grze bohater dosłownie idzie do strefy wyjścia obozu;
    tak to działa w co-op bez zmian.

## 11. Zostaje [N]

- Czy rozkazy z `Initialize` obozu (`LetPCsLeaveDeployementZone`, przed odczytem) przeżywają odczyt stanu 7 (czy
  odczyt menedżera sekwencji zastępuje listę) — wczytać zapis obozu z bohaterami w strefie (np. „Sherwood” z testu) i
  sprawdzić, czy wychodzą; ważne dla SYNC w obozie po mapie.
- Dokładne bajty różnicy `Campaign.bck` (i +8 B rozmiaru) — porównać dwa pliki z F3 z mapą pól `0x00452F20`
  (`tools\out\coop_30c\f_452f20.asm`).
- Pełny zbiór zapisów mapy kampanii (`0x00528560`, `0x005286B0`, `0x00527C00`, `0x004562A0`, `0x005287D0`,
  `0x00528730`) — potrzebny tylko, gdyby zamiast SYNC miało być `CAMP_ACTION(SET_MISSION)`: pułapki na `kampania` w
  czasie mapy albo porównanie serializacji kampanii przed / po.
- Znaczenie `[pc+0x5E8]` (warunek pytania o koniec misji; „uwięziony / niesiony” — przypuszczenie) i `[kampania+0x148]`
  (warunek czyszczenia drużyny przy budowie obozu) — pułapka zapisu w laboratorium.
- Przycisk V: podpowiedź 0x12A „Wyślij wybranych bohaterów na misję” nie jest przypisana w kodzie `RHGame` (pchają ją
  `0x00451A03`, `0x00537094`, `0x005B6500`); powiązanie V = `+0x27D0` wynika z logiki widoczności i testu [Z].
- #262 w H04 (`ProcessMessage`, rozdzielczość z profilu) — czy wpływa na symulację; A3.2 na H04.
- Dlaczego szybki odczyt (F5) „nie działa w obozie” [Z, RE_NOTES] — kod obozu nie blokuje; nieistotne dla co-op
  (SYNC idzie przez `0x00511340`).
