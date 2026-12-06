# Co-op (lockstep) — plan wykonania, wersja 2.5

Stan: 2026-12-02, wersja 2.5 — wersja 2.4 uzupełniona o wyniki M2, M3 i większości M4 oraz trzech ludzkich testów w sieci
domowej: `docs\coop\WP-14.md` (zestaw dla partnera; G1 na laptopie użytkownika — PASS), `WP-21a.md`, `WP-21b.md`,
`WP-21c.md`, `WP-22.md` (M2), `WP-INT-1.md` (integracja przed M3), `WP-31a.md`, `WP-31b.md`, `WP-32.md` (M3),
`WP-LAN-1.md`, `WP-LAN-2.md`, `WP-LAN-3.md` (testy LAN użytkownika i poprawki po nich), `WP-50a.md` (znaczniki),
`WP-40.md`, `WP-40b.md` (menu Esc, praca w tle), `WP-41.md` (okna dla obu, start i koniec misji), `WP-43-44.md`
(rozłączenia, powroty, bezpieczeństwo), `WP-50.md` (strona F10), instrukcje `docs\coop\TEST_LAN_PL.md` i
`docs\coop\INTERNET_PL.md`; obok co-op — `docs\MEMORY_2GB.md` (tryb HD moda publicznego w 2 GB przestrzeni adresowej).
Wersja 2.4 (2026-11-30) — wersja 2.3 uzupełniona o wyniki M1 i bramki G0: `docs\coop\WP-11a.md` (pomiar
przecieków), `docs\coop\WP-11b.md` (pola ulotne, lista rysowania), `docs\coop\WP-11c.md` (kamera sesji),
`docs\coop\WP-12.md` (bariera zapisu, hasz pełny), `docs\coop\WP-12b.md` (stan sporny), `docs\coop\WP-13.md`
(wczytanie bez menu, katalog zapisów, `SAVE_POINT`) i `docs\coop\G0.md` (G0 = GO na jednej budowie). Historia
wcześniejszych wersji: wersja 2 (po niezależnym audycie `docs\COOP_PLAN_AUDIT.md` i odpowiedziach
użytkownika) uzupełniona o wyniki fali 0: `docs\coop\WP-01a.md` (laboratorium, A0.2 zaliczone), `docs\coop\WP-03.md`
(tabela x87) i `docs\coop\WP-30a.md` (rozpoznanie wejścia, tłumacza, zaznaczenia, kamery i dróg) — to wersja 2.1 —
o wyniki fal 1 i 2: `docs\coop\WP-02.md` (transport, A0.4), `docs\coop\WP-01b.md` (laboratorium cz. 2,
A0.3), `docs\coop\WP-30b.md` (rozpoznanie okien, kodów RHGame, zapisu, HUD i dźwięku), `docs\coop\WP-00.md`
(rusztowanie, A0.1) i `docs\coop\WP-20.md` (rdzeń lockstepu) — to wersja 2.2 — i o wyniki fali 3:
`docs\coop\WP-10a.md` (rdzeń poleceń), `docs\coop\WP-10b.md` (warstwa determinizmu, A1.1) i `docs\coop\WP-30c.md`
(rozpoznanie obozu, startu i końca misji, skryptów poziomów) — to wersja 2.3. W notatkach adresy i dowody do
wszystkiego, co kolejne wersje zmieniają. Podstawa: `docs\COOP_PROBE.md`, `docs\RE_NOTES.md` sekcja „Co-op…”, źródła `src\`, listing
`tools\out\Game.exe.asm`. Wycinki listingu: `tools\out\coop_plan\`, `tools\out\coop_30a\`, `tools\out\coop_30b\`
(nieśledzone).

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

**Co się zmieniło względem wersji 2 (po fali 0):** (1) zdarzenia, które wysyła logika, są trasowane: o bohaterze —
do widoku gracza, który go trzyma, kody 28 / 29 / 46 — do wszystkich tłumaczy; sam „tłumacz świata” nie wystarcza;
(2) słuchacz RHGame wykonuje się dla poleceń każdego gracza; (3) symulacja biegnie także w fazie poleceń i w
`PostInitialize` wołanej z `Run` — doszedł piąty kontekst, hak `0x00404570` i H0 liczony po nim; (4) zamiast haka
`0x004CDFC0` — blok kamery sesji; (5) czekanie na wątek drogi po każdym jego starcie (`0x005546E0`); (6) lista
rysowania budowana przed fazą poleceń (`0x004D1D00`), `idPodKursorem` usunięte; (7) lista dozwolonych kodów z
zakresami do walidacji; (8) zapis gry jest poleceniem sesji; (9) cykl życia obiektów tłumacza i żywy wskaźnik dla
moda; (10) x87: słowo `0x027F` z kodu, poprawiona lista instrukcji, wynik z PC użytkownika; (11) laboratorium:
uzupełnienia z WP-01a przypisane do WP-00, wzorcem A0.1 jest budowa WP-01a; (12) zbiór F poprawiony (`+0x49E0`
było błędem przesunięcia); (13) wszystkie pakiety na Opus 5.5 (§8.1); zakresy pakietów w §8.2 poprawione, A1.2 i
(N2 od startu misji) przechodzi z WP-11c do WP-13, który ma fazy wczytywania i `PostInitialize`.

**Co się zmieniło względem wersji 2.1 (po falach 1 i 2):** (1) okno otwarte przez logikę ma własną pętlę gry w
środku fazy symulacji — `Coop::OnDialog` przełącza na czas pętli kontekst na żywy w **każdej** fazie (takt,
polecenie, wczytywanie, `PostInitialize`), nie tylko w fazie poleceń; właściciel punktu — `coop_cmd` (WP-10a);
(2) okno komunikatu `[pGame+0x29A8]` i okno potwierdzenia `0x005368D0` to jeden obiekt: pytanie otwiera się tylko u
gospodarza, „nie” gospodarza jest poleceniem sesji `CONFIRM_CLOSE`; (3) kat. 0 kody 11 / 12 nigdy nie wykonują się
u klientów (u gospodarza → `SAVE_POINT` / własne wczytanie i SYNC), z sieci = błąd protokołu; (4) kody 36 / 37
(konsola deweloperska) — BLOKADA; (5) tabela RHGame kat. 0 uzupełniona, bohater z posiłków jest „niczyj”;
(6) nowe źródło rozjazdu: słuch strażników zależy od dźwięku — hak `0x0048A830` (WP-10b); (7) pola profilu gospodarza
wpływające na symulację idą w `SYNC_GO`; (8) maska haszu pełnego z WP-30b, zbiór F += `E+0x4D85`,
`E+0x4D88..0x4D97`; (9) drogi HUD z pominięciem tłumacza → rodzaje poleceń `HUD_HERO_STATE`, `HUD_PANEL_ACTION`
(WP-32), obozowe → `CAMP_ACTION`; (10) „odprawa” → „okna otwierane przez dane poziomu”; (11) protokół transportu
zamrożony (PBKDF2 z solą sesji, odmowa i żeton powrotu w `AUTH_OK`, typy 0x01–0x0A / ≥ 0x20), limit łączny prób liczy
tylko złe hasła; (12) `INPUT` według WP-20 (`closedAt`, lista haszy, rekordy sterujące), okno ramek
`[T, zamknięte + 15]` ustawiane przed każdym wysłaniem u każdego, poza epoką zaparkowane; skład graczy zmienia się
tylko przez SYNC, `DROP_PLAYER` nie usuwa gracza w środku epoki; polecenia sesji gospodarza wykonują się na początku
taktu, przed graczami; D dobierane z RTT (dwa odcinki przy 3–4 graczach);
(13) fasada i potok taktu jak w WP-00 (`TickMs()`, API dla modułów, priorytety etapów, puls do ~730 000 wywołań/s);
(14) laboratorium: F2, F3, werdykt z tolerancją zaniku, `-Tempo`; hasz lekki bez pól zaniku; brakujące polecenia
testowe i poprawka wyścigu `Enter-FromMenu` — w WP-10a; (15) WP-30c przechodzi do fali 3.

**Co się zmieniło względem wersji 2.2 (po fali 3):** (1) rdzeń poleceń działa w jednej instancji (WP-10a): drugi
obiekt tłumacza, gesty rozpoznane na tłumaczu gracza, N1 przez moduł co-op z D = 3; w kontekście polecenia „światem”
reguł trasowania jest tłumacz gracza p; szybki zapis = `SAVE_POINT` [Z]; (2) kod 39 = Caps Lock, wyświetlanie krwi
(wygląd, jeden przełącznik dla świata); blok `Tick` `0x004C7633` pominięty, odtwarzanie gotowe — domyślnie od WP-31a;
(3) warstwa determinizmu (WP-10b): A1.1 zaliczone także przy takcie 5 ms i obciążeniu; słowo `0x027F` zmierzone,
`time` hakowane na wejściu z filtrem adresu powrotu, szum otoczenia w wariancie „stała”; (4) **nowe źródło rozjazdu**:
koniec kwestii mówionej z właścicielem wraca do logiki z aktualizacji dźwięku w czasie rzeczywistym — hak
`0x005A8B70` (logika jak bez dźwięku), §4.1 poz. 20 poprawiona, §12 domyślne 18; (5) obóz (WP-30c): drużyna =
bohaterowie w **strefie wyjścia** (lokacja 227, skrypt obozu), ikona „Wybierz drużynę” `pGame+0x21E4` =
`CAMP_ACTION(SEND)` każdego gracza, start przyciskiem V `pGame+0x27D0` — gospodarz; „skierować do punktu wyjścia”
rozstrzygnięte; (6) kody 41 i 44 nigdy w ramce — gospodarz wykonuje je od razu i kończy epokę SYNC-iem, w ramce
zostaje tylko 42; `CONFIRM_CLOSE` tylko dla okna z `Tick`; (7) koniec misji liczy skrypt poziomu
(`CheckVictoryCondition`) — WP-62 bez haków na strefy; (8) `[profil+0x51]` nie steruje symulacją; (9) faza
wczytywania w obozie obejmuje `Initialize` skryptu i wiadomość 1001 (WP-13); (10) 18(0) wysłane z uchwytu
polecenia gracza p (zaznaczenie z zastąpieniem) zostaje w jego widoku (WP-31a), panele obozu — WP-60;
(11) szacunek przeliczony z rzeczywistego zużycia (§11).

**Co się zmieniło względem wersji 2.3 (po M1 i G0):** (1) **M1 zamknięty, G0 = GO** — A1.1–A1.6 na jednej budowie
(43 przebiegi, zero rozjazdów symulacji), hasz pełny równy między dwoma procesami na N1–N4 i w obozie (§7);
(2) nowe źródło rozjazdu: **stan sporny** — rysowanie pisze, polecenie czyta: sprite `S+0x193` (test trafienia co do
piksela), prostokąt `S+0x1A0..0x1B0` (ramka zaznaczania), kolejność `RHTitbits`; liczone kanonicznie przed każdą
fazą poleceń (etap 395, `coop_contest`, WP-12b) — wzór „migawka po takcie” był tu zły (§2.18, §4.1 poz. 36);
(3) pola ulotne `+0x70 / +0x71`: migawka + **skutek jednej klatki**; `0x00464230` to wykonanie ruchu w takcie, nie
rysowanie (poprawka do §4.1 poz. 13); lista rysowania od nowa w etapie 300, strażnik `MotionSmooth` (WP-11b);
(4) kamera sesji zbudowana (WP-11c): kanoniczny widok 1280 × 720 przy zoomie 1, rozkazy kamery kończone w takcie, cele
do widoku lokalnego; po wczytaniu kamera sesji z bajtów pliku (WP-13); otwarte: pas `FullHeightView` zależny od
`UIScale` i pierwsza klatka tła okna przed `OnDialog` (§10 R21, R22); (5) hasz pełny: hak `0x005F52B0` **stały**,
`total` i `core`, maska rozszerzona o wskaźniki i śmieci w strumieniu, kanoniczny licznik programu SI (§4.3);
**SYNC porównuje core + kamerę H0, total tylko do diagnozy**, H0 maskuje `S+0x184` (G0); (6) wczytanie bez menu,
`PostInitialize` jako faza z bramką (etap 250), `Initialize` skryptu przed odczytem w **każdym** nowym `RHGame` (nie
tylko w obozie) i wiadomość 1001 — haki `0x004C3740`, `0x00578D80` doszły do §3.8; `SAVE_POINT` woła zapis wprost
(bez bramki `0x004C7C90`, licznik `[0x006C0BCC]` zachowany); katalog `Data\Savegame_coop`; `kMaxStages` 32 (WP-13);
(7) słuch strażników w tej wersji gry nie zależy od dźwięku — każde źródło ma zasięg 0 (G0 §3; §4.1 poz. 33
nieczynna, hak zostaje — §12 do potwierdzenia pkt 7); (8) `[profil+0x51]` poza haszem pełnym — wypada z `SYNC_GO`;
(9) **nowa niewiadoma: awaria przy `co load` innego poziomu z wnętrza poziomu** (HE → SA, 1 z 7) → A2.6, WP-22 (§10
R20); (10) pakiety M2 (WP-21a/b/c, WP-22) poprawione według notatek M1 (§8.2), tablica obserwatorów okna ma 16 miejsc
(G0); (11) szacunek: 44 % limitu tygodniowego po M1, pakiet Opus ~1–3 % (§11).

**Co się zmieniło względem wersji 2.4 (po M2, M3, większości M4 i trzech testach LAN):** (1) **M2 zamknięty** — rdzeń
lockstepu w DLL (`coop_session`, etapy 100 / 200 / 260 / 900, przebieg 680), dwie instancje przez TCP, walidacja wszystkiego
z sieci (`coop_valid`), pełne uzgodnienie z zestawieniem `DATA\` i folderu języka, D z RTT, SYNC plikiem gospodarza we
wszystkich drogach (start, wczytanie, inny poziom, dołączenie, resync, powrót); A2.1–A2.6 ✔ (A2.6: 75 zmian poziomu bez
awarii, przyczyna awarii G0 nieustalona — R20 otwarte z oszacowaniem ≤ 1 na 75); (2) **nowe źródła rozjazdu znalezione i
zamknięte**: pole `+0x90` / `+0x74` elementu sekwencji (9 z 10 konstruktorów go nie ustawia, czyta je szyk grupy) — haki na 10
konstruktorów (WP-INT-1); śmieci sterty w nowych obiektach — `operator new` gry zeruje każdy blok (WP-31b); kanały LOKALNE →
SYMULACJA z akcji uzbrajanych (podgląd z rysowania → `ClickPreview`, `FramePreviews`, typ obiektu `[E+0x4724]` w F gracza)
(§4.1 poz. 41–45); **wycięte „śmieci” w haszu mogą kryć czytelnika** — przed wycięciem pułapka odczytu (§9 pkt 19);
(3) pas HUD kanoniczny (80) w kontekstach symulacji — `FullHeightView` / `UIScale` / rozdzielczość mogą się różnić
(protokół sesji 4); (4) **M3 zamknięty poza WP-33a / WP-33b** — widoki graczy (tłumacz, zaznaczenie i F na gracza), R1
doprecyzowana (§3.2), słuchacz RHGame zostaje u każdego dla każdego (R16 — pomijać nie wolno), blokady z hakiem
`0x00493A80`, tabela blokad w haszu lockstepu i w `SYNC_GO` (protokół 5); (5) **M4 prawie zamknięty**: menu Esc **nie
pauzuje** — świat tyka pod menu (decyzja użytkownika), gra w tle po Alt+Tab, okna skryptu czytają obaj, start misji SYNC-iem
przed `PostInitialize`, koniec misji „tak” gospodarza u obu w tym samym takcie, `STATUS` (protokół 7), rozłączenia (gospodarz
gra dalej po 0 / 3 s, klient po 15 s), powrót na swoje miejsce z biletem, gospodarz nigdy „jako administrator”, strona
„KOOPERACJA” w F10; zostaje WP-42 (reszta) i G2; (6) rozjazd: każdy różny takt (nie tylko pierwszy) — lekki = SYNC, sam
rdzeń = jeden SYNC na poziom; pierścień 256 taktów i spis bloków u obu przy pierwszej różnicy (WP-LAN-3); rozjazd w misji
HB (takt 2625, test LAN 3) — przyczyna nieznana (§10 R25); (7) potok: `kMaxStages` **48**, nowe etapy 255 / 260 / 650 / 900 /
905, pulsy 100 / 200 / 300 / 400 / 420 / 450 (§3.8 — tabela haków i etapów według kodu); (8) testy LAN z użytkownikiem
(PC + laptop): paczka `release\coop\SherwoodCoopLAN.zip`, folder roboczy `<gra>\coop\`, profil sieci publiczny z „Sieci
publiczne” w Zaporze; (9) decyzje użytkownika z 2026-12-01/02 (§12 pkt 24–31); (10) szacunek: ~74 % limitu tygodniowego,
tydzień od 2026-12-06 (§11); (11) **mod publiczny**: tryb HD w 2 GB przestrzeni adresowej (`b9679ff`) — wydanie 1.3.9 czeka
na zgodę użytkownika.

---

## 0. Streszczenie

| # | Decyzja | Dlaczego |
|---|---|---|
| D1 | **Lockstep**: każdy komputer liczy całą symulację, po sieci idą zdarzenia graczy. Gospodarz jest autorytetem sesji: ziarno, start i koniec misji, zapisy, tempo; przy rozjeździe wygrywa jego stan. | Symulacja jest powtarzalna [Z]; replikacja stanu byłaby kilka razy większa. |
| D2 | **Co-op to tryb procesu i opcja budowy.** `[Coop] Enabled=1` przed startem gry; kod co-op wchodzi do DLL tylko z opcją CMake `SHERWOODFIX_COOP=ON` (domyślnie OFF — publiczne wydania moda bez kodu sieciowego co najmniej do G2). | Katalog zapisów gra ustala raz w `WinMain` [K]; „gra jednoosobowa bez zmian” ma wynikać z budowy, nie tylko z flagi. |
| D3 | **Transport: Winsock TCP + `TCP_NODELAY`, wprost na publiczny adres gospodarza** (port domyślnie 28100; przekierowanie na routerze, jeśli komputer stoi za routerem; reguła Zapory Windows). Do 4 graczy w gwieździe: klienci łączą się tylko z gospodarzem, który przekazuje ramki. VPN zostaje alternatywą, ENet planem B. | Użytkownik: „Mam publiczny adres IP”; zero nowych zależności. |
| D4 | **Nasłuch dostępny z internetu = zabezpieczenia obowiązkowe**: hasło sesji sprawdzane wyzwaniem–odpowiedzią (HMAC kluczem PBKDF2 z solą sesji), zanim cokolwiek innego zostanie sparsowane; nasłuch tylko na czas otwierania sesji; limity prób; ścisła walidacja każdego komunikatu; proces co-op bez uprawnień administratora. | Gra GOG startuje jako administrator [K]; błąd w parserze = zdalne wykonanie kodu. |
| D5 | **Opóźnienie wejścia D ustawia gospodarz: na start 3 takty (120 ms), przez internet dobrane z pomiaru RTT** i zmieniane `SET_DELAY` w trakcie epoki (§3.4); jedna ramka wejścia na takt od każdego gracza, z haszami taktów wykonanych od poprzedniej ramki. | 25 taktów/s; hasz co takt bez dodatkowych pakietów. D = 3 wystarcza na LAN i dla 2 graczy; przy 3–4 graczach ramki klientów idą dwa odcinki i przy 80 ± 30 ms na odcinek D = 3 każe czekać w 47–59 % taktów, D = 6 — w < 1 % [Z, WP-20]. |
| D6 | **Bramka taktu w haku `RHEngine::Tick`**: bez kompletu ramek takt jest pomijany, pętla rysuje dalej i próbuje przy następnym odświeżeniu; nadrabianie = przebiegi bez czekania. | Pętla robi jeden takt na przebieg i sama nie nadrabia [K]. |
| D7 | **Jedna operacja SYNC**: epoka zaczyna się zawsze od wczytania tego samego pliku zapisu gospodarza na każdej maszynie (gospodarz też), wykonania `PostInitialize` (gdy plik jej wymaga — każdy `Restart`), porównania H0 (hasz pełny: `core` + kamera sesji) i startu. Start misji, wczytanie, powtórka, dołączenie, resync, powrót po rozłączeniu. | Gra ma wczytanie bez menu: stan 7 + `[pGame+0x3554]` [K]; `PostInitialize` gra woła z `Run` po rysowaniu [K, WP-30a]. |
| D8 | **Cztery rodzaje stanu**: SYMULACJA, WIDOK GRACZA, WIDOK TAKTU (kanoniczne wartości pól, które symulacja czyta z „widoku”, w tym blok kamery sesji), LOKALNE. Każdy hak wie, w którym kontekście działa: żywe wejście, polecenie gracza p, takt, wczytywanie, `PostInitialize`. Symulacja zmienia się w czterech ostatnich — nie tylko w `Tick`. | Audyt B1 i M2: `Tick` czyta flagi zoomu i prostokąt widoku, logika wysyła zdarzenia przez tłumacza; WP-30a: uchwyty poleceń wykonują rozkazy i krok sekwencji od razu, a `Run` po rysowaniu woła funkcję skryptu `PostInitialize` [K]. |
| D9 | **Polecenie = zdarzenie na wejściu tłumacza** (`0x005460C0`), wykonywane w takcie przez oryginalny tłumacz i **obu słuchaczy (silnik i RHGame) na każdej maszynie**. **Każdy gracz ma własny obiekt tłumacza**, takt i wczytywanie mają tłumacz „świata”, a żywy tłumacz zostaje lokalny (natychmiastowa reakcja interfejsu, ślad gestu). **Zdarzenia wysyłane przez logikę są trasowane**: o bohaterze — do widoku gracza, który go trzyma; kody 28 / 29 / 46 — do wszystkich tłumaczy. | Tłumacz przed rozesłaniem i po nim czyta i zmienia swój stan i wysyła zdarzenia następcze [K]; odroczenie samego słuchacza silnika rozrywa tę całość. Kod 22 przy więcej niż jednym zaznaczonym sam odznacza resztę, a uchwyty RHGame kodów 1 i 3 / 4 wysyłają kod 8 do silnika [K, WP-30a]. |
| D10 | **Zaznaczenie = blokada wyłączna.** Każdy może zaznaczyć bohatera, którego nie ma w zaznaczeniu innego gracza; odznaczenie zwalnia. Blokada jest stanem wspólnym: zaznaczenia wykonują się w takcie u wszystkich, remis rozstrzyga rotująca kolejność graczy, rozłączenie zwalnia bohaterów. Przerywnik, w którym gra sama odznacza wszystkich i zaznacza ich z powrotem, nie zmienia właścicieli. Bez przydziału, bez ekranu przydziału. | Odpowiedź użytkownika z 2026-11-29 (§1); kopia zaznaczenia na czas przerywnika `E+0x4A1C` [K, WP-30a]. |
| D11 | **Kamera własna, ale poza symulacją dopiero po poprawkach**: animacja zoomu nie zamraża świata; pola kamery, które symulacja czyta i pisze (śledzony element, czekający rozkaz, cele kamery i zoomu), tworzą **blok kamery sesji** — wspólny w fazach symulacji, a rozkazy kamery kończą się w takcie (przerywniki „przeskakują”); kolejność wyszukiwania dróg nie zależy od widoku. | Audyt B1; WP-30a Q12 / Q13 [K]; zbudowane w WP-11c (kanoniczny widok 1280 × 720, zoom 1), A1.2 (h) i A1.6 ✔ [Z]. |
| D12 | **Wyszukiwanie drogi zsynchronizowane z taktem** (czekanie na wątek w haku `0x005532A0` i po każdym starcie wątku — hak `0x005546E0`). | Wynik odbierany raz na takt; o takcie decyduje szybkość procesora; wątek jest zatrzymywany i uruchamiany także w takcie, przy zmianie mapy przejść [K]. |
| D13 | **Obóz jest wspólny** (pierwsza pełna wersja, po działającym co-op w misji): każdy zaznacza swoich bohaterów jak w grze i prowadzi ich do strefy wyjścia obozu (ikoną „Wybierz drużynę” albo kliknięciem); drużyna to bohaterowie w strefie — liczy ją skrypt obozu w takcie; misję startuje gospodarz; misję kończy gospodarz, gdy bohaterowie są w punktach wyjścia. Do tego czasu obóz u gospodarza, klienci widzą planszę. | Odpowiedź użytkownika („skierować ją do punktu wyjścia”); tak działa gra: strefa wyjścia (lokacja 227) dopisuje bohaterów do drużyny [K, WP-30c §1, §2.14]. |
| D14 | **Zapisy**: w fazie testów obaj gracze na osobnym katalogu (`Data\Savegame_coop`, kopia profilu); SYNC nie nadpisuje punktu „Kontynuuj”. | Każde wczytanie kopiuje plik na „Continue” profilu [K]. |
| D15 | **Laboratorium na jednym PC**: lustra folderu gry uruchamiane z własnym katalogiem roboczym; instancja testowa ma inny tytuł okna, nienazwane zdarzenia i mapowanie „bank” (WP-00), strażnika katalogu i strażnika „gracz ma pierwszeństwo”. Jeden tor gry. | Ścieżki gry są względne wobec katalogu bieżącego; gra sama pilnuje jednego egzemplarza; trzy nazwane zdarzenia [K]. |
| D16 | **Procesory sprawdzamy wcześnie i tanio**: program bez gry (`x87table.exe`, gotowy — WP-03) liczy tabelę instrukcji x87 na obu komputerach; potem powtórka nagrania u partnera. Słowo sterujące x87 (`0x027F`) jest wymuszane na wejściu każdej fazy symulacji. | W grze są `fsin` / `fcos` / `fptan` / `fpatan` / `fyl2x` / `f2xm1` / `fscale` [K]; wynik może zależeć od producenta procesora, a `fsqrt` i `pow` — od precyzji w słowie sterującym [Z]. |
| D17 | **Zapis gry jest poleceniem sesji**: gospodarz zapisuje w wyznaczonym takcie, a każda maszyna wykonuje w nim te same skutki uboczne zapisu, ze znanym tłumaczem w `E+0x68`. | Zapis woła `0x0058A430` (usuwa zakończone sekwencje), resetuje stan tłumacza z `E+0x68` i przerywa animację zoomu [K, WP-30a]. |

Bramki: **G1a** tabela x87 z obu komputerów (plik z PC użytkownika jest; laptop użytkownika EQUAL; czeka na plik
partnera), **G0** determinizm na jednym PC (po M1) — **✔ GO** (`docs\coop\G0.md`), **G1** powtórka nagrania u partnera —
**✔ PASS na laptopie użytkownika** (i5-1235U), partner czeka, **G2** pierwsza sesja przez internet (misja) — następna,
z kolegą (`docs\coop\INTERNET_PL.md`), **G3** pełna pętla obóz → misja → obóz.

Fale 0–2 zakończone: WP-01a (laboratorium cz. 1, A0.2), WP-03 (program tabeli x87), WP-30a (rozpoznanie wejścia,
kamery i dróg), WP-02 (transport, A0.4), WP-01b (laboratorium cz. 2, A0.3), WP-30b (rozpoznanie okien, zapisu, HUD
i dźwięku), WP-00 (rusztowanie, A0.1 na obu budowach), WP-20 (rdzeń lockstepu). **M0 zamknięty poza G1a** (czeka na
plik x87 partnera). Fala 3 zakończona: WP-10a (rdzeń poleceń), WP-10b (warstwa determinizmu, A1.1), WP-30c (obóz,
start i koniec misji, skrypty). **Fala 4 (M1) zakończona**: WP-11a (pomiar przecieków), WP-11b (pola ulotne, lista
rysowania), WP-11c (kamera sesji), WP-12 (bariera, hasz pełny), WP-12b (stan sporny), WP-13 (wczytanie bez menu,
`SAVE_POINT`, katalog zapisów), **G0 ✔**. Potem (2026-11-30 … 12-02): WP-14 (zestaw dla partnera; **G1 na laptopie
użytkownika ✔**), **M2 ✔** (WP-21a, WP-21b, WP-21c, WP-22), WP-INT-1, **M3 ✔ poza WP-33a / WP-33b** (WP-31a, WP-31b, WP-32),
testy LAN użytkownika z poprawkami (WP-LAN-1, WP-LAN-2, WP-LAN-3), **M4 ✔ poza resztą WP-42** (WP-50a, WP-40, WP-40b, WP-41,
WP-43 / WP-44, WP-50). Dalej: test LAN użytkownika z najnowszą paczką, **G2** z kolegą przez internet, WP-61, WP-33a,
reszta (§8.4, „Stan wykonania”). G1 partnera i G1a — w tle (zestaw i program gotowe).

Największe ryzyka: rozjazd w długiej misji dwóch graczy (HB, takt 2625 — przyczyna nieznana, dziś leczony SYNC-iem; R25);
x87 między procesorami partnera (G1a / G1 — na laptopie użytkownika równe); kanały LOKALNE → SYMULACJA jeszcze nieznalezione
(cztery wyszły dopiero przy akcjach w dwóch instancjach) i wycięte „śmieci” w haszu z czytelnikiem; prawdziwe łącze przez
internet (NAT, Zapora, przycięcia TCP — G2); drogi HUD z pominięciem tłumacza i akcje „cała drużyna” (WP-32 §9); awaria
wczytania innego poziomu z wnętrza poziomu (≤ 1 na 75, R20) (§10).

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

## 2. Fakty sprawdzone (2026-11-29, uzupełnione 2026-11-30 po M1)

Po zakończeniu audytu planu do przeniesienia do `docs\RE_NOTES.md`. Pełne tabele i dowody:
`docs\coop\WP-30a.md` (wejście, tłumacz, zaznaczenie, kamera, drogi), `docs\coop\WP-30b.md` (okna, kody RHGame,
`Serialize`, HUD, profil, dźwięk), `docs\coop\WP-03.md` (x87), `docs\coop\WP-01a.md` i `docs\coop\WP-01b.md`
(laboratorium), `docs\coop\WP-00.md` (fasada, potok taktu, puls), `docs\coop\WP-02.md` (transport),
`docs\coop\WP-20.md` (rdzeń lockstepu); po M1: `docs\coop\WP-11a.md` (pułapki, kto czyta i pisze pola widoku),
`WP-11b.md` (pola ulotne, lista rysowania), `WP-11c.md` (kamera sesji), `WP-12.md` (hasz pełny, bariera, A1.4),
`WP-12b.md` (stan sporny), `WP-13.md` (wczytanie, `PostInitialize`, zapis), `G0.md` (bramka, słuch, H0). **Uwaga do offsetów:** słuchacz silnika `0x004DC2C0` ma `this = E+0x60`, więc
`[esi+X]` w jego kodzie to `E+0x60+X`; wszystkie `E+…` w tym pliku są liczone od początku `RHEngine`.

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
  `0x004C6FE1..0x004C700D` → `0x0050EA80`; wstrzymuje takt **tylko na czas animacji** otwierania i zamykania, liczonej
  w klatkach — samo pytanie tak / nie to pętla modalna wewnątrz rysowania, §2.15 [K, WP-30b §1.3]), stan 4 albo 7.
  Wynik `Tick` → `[pGame+0x3550]` (`0x0050FEEB`).
- Stany: **5** → `0x0050FD91`: `0x0050F2D0(pGame, 0)` wczytanie `Restart`; **6** → `0x00510225`: zapis „Continue”,
  `Run` zwraca 6; **7** → `0x0050FCBE`: wczytanie `[pGame+0x3554]` — ten sam poziom: `0x00511340(poziom, zapis, 0)`
  w miejscu; inny: `Run` zwraca 7; **8** → `0x0050FD65`: zapis; 1/2/3 → koniec misji.
- `WinMain` po `Run` (tabela `0x0040BB08`): 2, 3 → dalszy ciąg kampanii; 6 → menu główne; **7 → `0x0040B56B`: nowy
  `RHGame` dla poziomu zapisu, potem `[pGame+0x3550] = 7`, `[pGame+0x3554] = zapis`** (`0x0040B3C3`).
- Na starcie każdego `Run`: zapis `Campaign.bck` (`0x0050F896` → `0x00457560`) i `Restart` (`0x0050F89F`, tylko poza
  obozem, `[pGame+0x5A] == 0`).
- **`PostInitialize` poza taktem** [K, WP-30a §6.3]: po `RenderFrame`, przy `[0x006C0691]` i `[pGame+0x58] == 0`,
  `Run` ustawia `[pGame+0x58] = 1` i woła funkcję skryptu poziomu `PostInitialize` (`0x0050FF43..0x00510074` →
  `0x00404570(E+0x64)`, jedyne wywołanie). `[pGame+0x58]` jest w pliku zapisu (`0x00511887`), a `Restart` powstaje
  przed pierwszym wykonaniem — po każdym wczytaniu `Restart` funkcja biegnie ponownie, raz, po rysowaniu. W grze bez
  co-op takt 0 po wczytaniu `Restart` biegnie więc **przed** nią; w co-op bramka (etap 250) puszcza takt 0 dopiero po
  niej [Z, WP-13 §2.4].
- **`Initialize` skryptu poziomu przed odczytem** (`0x0050F855` → `0x004C3740`, `thiscall(E)`) woła `Run` na starcie
  **każdego nowego `RHGame` w stanie 7** — w misji tak samo jak w obozie; losuje (F2 166, F1 65, obóz F3 26 losowań)
  [Z, WP-13 §2.2]. Na starcie każdego `Run` (także w stanie 7) gra zapisuje świeży `Restart` przed odczytem — `co load
  Restart` przez nowy `RHGame` wczytuje więc nowy plik, nie ten sprzed startu [Z, WP-13 §2.6].
- `Run` wysyła całe wejście wskaźnikiem tłumacza z własnej ramki i z niego czyta `+0x23` (`0x0050F9EA`), `+0x1F`
  (`0x0050FA88`), `+0x22`, `+0x1B`, `+0x18`; na końcu obiegu ponawia odłożony szybki odczyt / zapis
  (`[pGame+0x63]`, `[pGame+0x64]` → kat. 0 kod 12 / 11, `0x0051013A..0x005101D2`).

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
  klawiszu skrótu (`0x0053C4B4`). W środku czyta klawiaturę przez tłumacz, rysuje i losuje — §2.15.
- **Ziarno w zapisie**: `0x00414AB8: call time` → `[0x006C0784]` → plik → `srand`; odczyt: `srand(z pliku)`.
  `0x005F52B0` = serializacja surowego bloku; `[archiwum+4] != 0` znaczy odczyt.
- **W pliku zapisu są** [K, audyt]: kamera `E+0x4738`, zoom `+0x475C` i pola `+0x4748`, `+0x4758`, `+0x4760`,
  `+0x4764`, `+0x4780`, flaga podążania `+0x4719`, licznik taktów `+0x4A94`, zaznaczenie, liczniki tworzenia
  `[0x006C081C]`, `[0x006C0C6C]`, uzbrojona akcja `E+0x471A..0x4724`, kolejka menedżera dróg. Także [K, WP-30a]:
  śledzony element `E+0xD8` i „czyj stożek pokazać” `E+0xD4`, bajt `E+0xD0`, kopia zaznaczenia na czas przerywnika
  `E+0x4A1C`, znaczniki akcji `E+0x4668`, `[pGame+0x58]` oraz **sześć bajtów tłumacza** z obiektu w `E+0x68`
  (`0x005472D0`: `+0x1A`, `+0x28`, `+0x2A`, `+0xA2` — tryb kursora, `+0x17`; `0x00547460`: `+0x23`). Także [K, WP-30b
  §3]: **blok `E+0x4780..0x48BF` jednym kawałkiem 0x140 B** (przewijanie, flagi, prędkości i surowe wskaźniki
  powierzchni animacji zoomu `+0x4788` / `+0x478C` — jedyne surowe wskaźniki w strumieniu silnika), `RHMinimap`,
  menedżer dźwięku, `RHGame +0x3558 / +0x3559` (przyciski HUD przełączane animacją okna komunikatu), w elementach
  znaczniki najechania `+0xA0` / `+0xA4`, stan akcji na dwa kliknięcia `E+0x4D85`, `E+0x4D88..0x4D97`, lista
  sekwencji **bez filtra „zakończona”**. Pełna tabela pól i podserializatorów z klasami: WP-30b §3.1–§3.2.
- **Zapis i odczyt zmieniają stan wejścia i gry** [K, WP-30a §1.5]: `Serialize` tłumacza w obu kierunkach woła
  `Reset` `0x00547560` (m.in. pozycja wskaźnika `+0x84` = `[0x006C1300]`, czyli wartość lokalna); odczyt rozsyła
  przez tłumacza kat. 0 kody 28 / 29 (`0x005474C8`) i 46 (`0x005117B8`) i liczy strefę pod kursorem ze
  `ScreenToWorld` (`0x004C5F3D`, `0x004C6008`). Gałąź zapisu woła `0x0058A430(E+0x43F8)` (usuwanie zakończonych
  sekwencji; `Tick` robi to co 256 taktów, `0x004C7464`) i przerywa trwającą animację zoomu
  (`0x004C46C7..0x004C4773`). Do tego [K, WP-30b §3.5]: liczy `ScreenToWorld` i strefę pod **lokalnym** wskaźnikiem
  w obu kierunkach (`E+0xC4..0xCC` z `[tr+0x84]`, `0x004C5FF9..0x004C6014`), zeruje `[E+0x48D0]` i `[0x006C0A86]`,
  czyści listę `E+0x4AB0` (czyta ją tylko rysowanie), pisze pola widoku (`E+0x4740`, `E+0x4760`, `[E+0x48C0] = 5`,
  `[E+0x4790..0x4793] = 0`).
- Rozmiary plików zapisu: 65–705 KB.
- **Zapis nie niesie profilu**, a profil steruje symulacją (§2.17).
- **Rozstrzygnięte w WP-13** [Z]: wynik menu głównego da się wstrzyknąć (to, co robi jego przycisk „Wczytaj”
  `0x0052ED80..0x0052EDC9`: `[menu+0xA44] = 7`, `[menu+0xA48]` = slot, `[menu+0xA40] = 3`, `0x00544B30`; `[wm+0x1948]`
  to licznik okien modalnych, nie wskaźnik); wczytanie w miejscu i przez nowy `RHGame` dają tę samą symulację od
  taktu 0 (hasz lekki, losowania, `core`; H0 różniło się tylko `S+0x184` kilku sprite'ów — maska, §4.3); ten sam plik
  pod innym profilem jest zgodny po wstawieniu pól z §2.17 (bez nich rozjazd od taktu 1186).
- **Każdy zapis podbija licznik `[0x006C0BCC]`** (id klasy `0x00678B54`): `RHEngine::Serialize` zapisuje go do pliku
  (`0x004C4A41`), a dopiero potem gałąź zapisu `RHFastFindGrid` (`0x004C4C4F`) tworzy obiekt tej klasy [Z, WP-12 §4
  pkt 5, WP-13 §2.5]. Dalsze skutki gałęzi zapisu (do cofania po haszu pełnym): `[0x006C0784]`, kursor znaczników
  `E+0x4694..0x469F`, lista `0x006C0FE8` — §4.3.
- **Odczyt przycina kamerę widokiem lokalnym** (`0x004C5E30..0x004C5F13`: środek z rozdzielczości profilu i zoomu,
  potem `0x005758D0` z granicami `widescreen_patch`); getter profilu `0x0055DBB0` hakuje `widescreen_patch`
  (`Hook_GetGraphicConfig`) i przy każdym wywołaniu wpisuje rozdzielczość z INI do `+0x54 / +0x58` — przy krawędzi mapy
  kamera po wczytaniu zależy od konfiguracji gracza (N3: 1280 → 342,2800; HD → 0,2080) [K + Z, WP-13 §2.3].

### 2.3 Katalog zapisów [K]
Napis „Data\Savegame” `0x006A7298`, sześć odwołań w `WinMain` (operandy `0x0040A5E2`, `0x0040A5F2`, `0x0040A727`,
`0x0040A737`, `0x0040A77B`, `0x0040A78B`); długość liczona `repne scasb`. Zamiana operandów na adres własnego napisu
przed startem `WinMain` przenosi cały profil.

### 2.4 `RobinHood.bks` [K]
`0x005F5D60` otwiera plik z trybem udostępniania 0 (`push 0` pod `0x005F5DCA`), potem `CreateFileMappingA` o nazwie
„bank” (`0x005F5E30`); jedyne wywołanie `0x00504195`. Drugi proces dostaje uchwyt do mapowania pierwszego — lustra
muszą mieć ten sam `.bks` co gra gracza. Dwie instancje z kopiami pliku działały razem bez błędów [Z, WP-01a], ale
z nazwą mapowanie byłoby wspólne: pierwsza uruchomiona instancja narzucałaby swój plik pozostałym (także grze gracza
uruchomionej przy żywych lustrach). Dlatego w każdym trybie testowym mapowanie jest bez nazwy — hak IAT
`CreateFileMappingA` (`0x00677210`, jedyne wywołanie `0x005F5E3D`, WP-00 ✔, §6.1 pkt 8); gra sprawdza tylko `-1`
(`0x005F5E43`) i używa mapowania wyłącznie przez uchwyt (`MapViewOfFile` `0x005F5EB4`; `OpenFileMappingA` nie jest
importowane) [K]; `stat` pokazuje `mappings= mappingsUnnamed= mappingNames=` [Z, WP-00].

### 2.5 Izolacja procesów i plików [K]
- Katalog bazowy gra bierze raz z `GetCurrentDirectoryA` (`0x005F7C30`, napis `0x006C13F0`) i przy starcie pisze
  względem niego `\Data\Configuration\release.log` (`0x006BA018`) [K, WP-01a].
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
  46 → `0x004DCB1F`; reszta ignorowana. [K, WP-30b §2.4]: kod 42 → **`0x004E3260`** (koniec misji: wynik do
  kampanii, statystyki, nagroda liczona z **trudności z profilu**, `[E+0x4A52] = 1` albo przy porażce `[E+0x4A54] = 1`;
  okna nie otwiera — okna końca misji otwiera `Run`); kod 45 → `0x004E3100` — tylko wygląd (rodzaj misji 8,
  `[pc+0x92]`, `+0xA0`, `+0xA4`), LOKALNE. Kat. 2 kod 40 (wysyła go tylko `Tick`) → `0x004E2390`: **posiłki** — punkt
  wejścia losowany `rand()`, nowy bohater z danych kampanii dodany do świata, sekwencja z rozkazami; SYMULACJA.
- **Przerywnik** [K, WP-30a]: kat. 0 kod 28 (blokada wskaźnika) kopiuje listę zaznaczonych do `E+0x4A1C`, wysyła
  22(pierwszy, 0) i 18(0); kod 29 zaznacza zapisanych z powrotem kodem 15 (`0x004DCB38..0x004DCC63`). Kod 46 zeruje
  `E+0x72..+0x74`, `+0x88`, `+0x89`. Kod 24 (wskaźnik nad oknem) zeruje `[E+0x6C]`; z powrotem ustawia go rysowanie
  (`0x004DEBE0` z `0x004D15B4`).
- kat. 1 podtyp 1 (ruch): tylko `ScreenToWorld 0x004DEE70` → strefa `0x004DEBF0` (→ `[E+0xC8]`). Podtyp 3: to samo,
  potem klik `0x004DE290` / dwuklik `0x004DE5E0` / przeciąganie `0x004DDFB0`, prawy przycisk `0x004D9330` albo
  `0x004DE840`, prawy trzymany `0x004E1890` → `0x004DE1E0`.
- kat. 2 (tabele `0x004DCD84` / `0x004DCD2C`): 1, 3, 4, 8, 10, 12, 13–16 (`SelectPC`), 17/19, 18, 20, 22, 23, 25/26,
  32, 33, 35/36, 37, 38, 39, 40. Uchwyt kodu 22 (`0x004DCFD0`): czyta `[tr+0x20]`; dla postaci spoza listy
  zaznaczonych wpisuje `param & 0xFFFF` jako bieżący przedmiot `[pc+0x500]` (`0x0049D680`) bez kontroli zakresu
  (`0x004DD012..0x004DD03E`); w drugiej gałęzi przestawia `E+0x471A..0x4724` (uzbrojona akcja).
  **Kod 20 zapisuje `[E+0x4A40]`** (`0x004DC92F`; w wersji 2 błędnie `E+0x49E0`) — „bohater zginął”: następny
  `Tick` kończy misję (`0x004C72FD`). To stan symulacji, nie wejścia. Kody 1, 3, 4, 10 z argumentem 0 chodzą po
  **całej drużynie** (`E+0x493C`), nie po zaznaczeniu; indeks slotu (0..2) nie jest sprawdzany (`0x004DC550`).
  Uchwyt kodu 1 (`0x004904C0`) woła krok menedżera sekwencji `0x0058BA60` (`0x0049083B`) — ten sam, co `Tick`.
- Najechanie (`+0x92 = 1`, `+0xA0 = 0`, NPC `+0x6E5 = 1`): dziesięć miejsc zapisu w `0x004DD410..0x004DDF00`,
  wołane z rysowania obiektów (`0x004D0A7B`) i z kat. 0 kody 13/16. Strefę liczy też rysowanie.
  **`[el+0x92]` czytają wyłącznie funkcje rysujące** (i same go kasują) — kliknięcia stanu najechania nie używają,
  liczą trafienie od nowa [K, WP-30a §4]. Najechanie z rysowania pisze też `E+0x471A`, `E+0xC4`, `E+0xC8`, a przy
  trzymanym modyfikatorze `E+0xD4` (`0x004D9330`).
- Pola wejścia silnika zerowane przez samą grę po wczytaniu (`0x004C5DE0..0x004C5E29`): `E+0x6C`, `+0x72..+0x74`,
  `+0x88`, `+0x89`, `+0x8A`, `+0x8C`, `+0x90`, `+0xC4`, `+0xC8`, `+0xCC`, `+0x4718`, `+0x471A`; `[E+0xD2] = 1`.
  To punkt wyjścia do zbioru F; pełny zbiór według WP-30a §6.1 — w §3.2.

**Słuchacz RHGame `0x00512580`** (prolog `64 A1 00 00 00 00 6A FF 68 78 27 66 00`):
- kat. 0 (tabele `0x00512BB0` / `0x00512B60`, kody 7..46; pełna tabela: WP-30b §2.1) [K]: 7, 8 → flagi przycisków
  HUD; 9, 10 → stan przycisków zoomu HUD; **11 → szybki zapis `0x00512CB0`** (przy `!0x004C7C90(E)` odkłada
  `[pGame+0x64] = 1`, inaczej rotuje dwa sloty profilu i zapisuje — pliki); **12 → szybki odczyt `0x00512EB0`** (slot
  według `[tr+0x14]` maszyny, która go wykonuje; ten sam poziom → stan 7, inny → pytanie `0x00545670`); 28 / 29 →
  kursor i pasek HUD wył. / wł.; 33, 34 → przyciski i flagi HUD; 35 → zrzut ekranu (`0x00513670`); **36 → konsola
  deweloperska** (`0x005138B0`: monit „Enter Code:”, pętla klawiszy, polecenia `0x0045BC80`, które zmieniają
  symulację wprost — np. `[E+0x4A53] = 1`, cele wykonane `0x004E3220`, okna; potem kod 37); 37 → kursor z powrotem;
  38 → menu pauzy (`0x00513090` → `0x00512310`); 39 → pusta funkcja; 40 → minimalizacja (`CloseWindow`; tłumacz
  wysyła po nim kod 46); **41 → `0x00512A35`: start misji z obozu / zmiana poziomu (stan 4)**; 44 → `0x0050E880`
  (mapa kampanii); 46 → czyści bufory wejścia HUD; 13–27, 30–32, 42, 43, 45 ignorowane. Kody 41, 42 i 44 wysyła okno
  potwierdzenia `0x005368D0` (= okno komunikatu `[pGame+0x29A8]`, §2.15) po odpowiedzi „tak” (kod z `[okno+0xBC]`,
  `0x0053699E`).
- kat. 2 (tabele `0x00512B34` / `0x00512AD8`): 1–9; 11, 12; **13/15 → `0x00513520`, 14/16 → `0x00513620`** (panele
  HUD; w obozie — §2.14); 18; 26, 27, 30, 31; 37 → flagi `[pGame+0x61]`, `[+0x62]`; 41, 42.
  **Uchwyty kodów 1 (`0x00513210`) i 3 / 4 (`0x00513390`) wysyłają kat. 2 kod 8**, gdy nikt z drużyny nie ma
  wskazanego slotu; kod 8 obsługuje silnik (`0x004DBED0` → `0x00490910` dla całej drużyny). RHGame jest więc
  ogniwem łańcucha symulacji [K, WP-30a].
- Pełna tabela kodów (tłumacz, silnik, RHGame, klasa, zakresy parametrów): `docs\coop\WP-30a.md` §5.

### 2.7 Zaznaczenie [K]
- `SelectPC 0x004DBF20` nie zapisuje w postaci flagi „zaznaczona” — wstawia ją do listy `E+0x49F8`, przy `flagAck`
  woła `pc->vtbl[0x104](0xB, 0, 0xFF)`, potem przez tłumacza wysyła kat. 2 kod 22. `pc == 0` = zaznacz wszystkich
  z wektora drużyny `E+0x493C..0x4940`. Wołana tylko z gałęzi kodów 13–16 słuchacza (`0x004DC379`, `0x004DC390`).
- Przed wstawieniem zawsze `0x004C7F50(E, pc)` → `0x00493A80(pc)`; wołający: `SelectPC` (2×) i tłumacz
  (`0x00546540`, `0x005466F5`). Zaznaczanie ramką `0x004CDCC0` wysyła przez tłumacza kody 18 i 16.
- Lista `E+0x49F8..0x4A00`: ~250 odwołań (wejście silnika, logika postaci, skrypty `0x0045E904..0x0045F02E`, HUD,
  tłumacz). Ma flagę zmiany `+0x10` i pamięć kursora (`+0xC`, `+0x14`) — po przepięciu węzłów trzeba je ustawić.
- `SelectPC` wstawia bohatera z `vtbl[0x168]() != 0` na początek listy, pozostałych na koniec; przy liczniku > 1
  woła `0x004DCE20` dla każdego i wysyła 22(0,0), przy = 1 wysyła 22(pc, `[pc+0x500]`) [K, WP-30a §6.2].
- `0x004C7F50` ma 12 bajtów (`8B 4C 24 04 E8 27 BB FC FF C2 04 00`) i tylko woła `0x00493A80(pc)`; RHGame
  (`0x00513520`) woła `0x00493A80` wprost, trzy razy.
- Strukturę listy zmieniają tylko `SelectPC`, `0x004DC190` i wczytanie; skrypt zaznacza wyłącznie funkcją natywną
  #112 `0x00578710` („wszyscy” = 13(0) albo „nikt” = 18(0)). Logika czytająca „zaznaczony”: `Tick` (martwy → 18),
  `0x004E1890`, `0x00472070`, `0x0047DC00`, `0x0047E1E0`, `0x0047EC10`, `0x0049B590`, `0x0049B9C0`, `0x0049FE20`.

### 2.8 Liczby zmiennoprzecinkowe [K, WP-03]
- `Game.exe`: linker 6.0 (VC6), CRT statyczny, arytmetyka na x87; SSE w logice brak; CRT nie przełącza funkcji na SSE2.
- **Słowo sterujące: `0x027F`** (precyzja 53 bity, zaokrąglanie do najbliższej, wyjątki zamaskowane). Jedyne
  `_controlfp` w pliku to `_controlfp(_PC_53, _MCW_PC)` przy starcie CRT (`0x006428D2` → `0x00645B48` →
  `0x0064BA06`); reszta bitów z Windows. Kod gry `0x00401000..0x0063FFFF` słowa nie ładuje ani razu. CRT zmienia
  je tylko na chwilę i przywraca: `_ftol` `0x00642B7C` (obcinanie; 845 wywołań), `floor` `0x006433AB` (153),
  `ceil` `0x00644043` (1). W działającej grze z `Renderer=1` (D3D11 moda): `0x027F` w `DllMain`, na każdym wejściu
  fazy i w próbkach `rand()` w fazie i poza nią, ani razu inne [Z, WP-10b §4.2]; `Renderer=0` (wrapper GOG) [N].
- **Instrukcje przestępne naprawdę wykonywane**: `fsin` / `fcos` `0x005FC9B0`, `0x005FC9B6` i `0x005FCA24`,
  `0x005FCA2A` (obrót wektora, funkcje `0x005FC9A0` i `0x005FC9E0`); `fcos` / `fsin` `0x004878EE`, `0x004878F6`,
  `0x0048791A`, `0x00487922` (cztery fazy float); `fcos` `0x004864E1` (stała 0,5); `fptan` `0x0047B95E` (stała 0,3)
  i `0x004A17B2`; `fpatan` `0x005FCB6E` (kąt między wektorami, funkcja `0x005FCA90`) i `0x00643326` (CRT `_CIacos`,
  jedno wywołanie `0x004A682D`); `fyl2x` `0x0050647C`, `0x00506486` (logarytm liczby całkowitej); `fyl2x`, `f2xm1`,
  `fscale` `0x0064309F`, `0x006479EA`, `0x006479F0` (CRT `_CIpow`, 7 wywołań, w tym 2 z kodu dźwięku). `fsqrt` ×67.
  Funkcje matematyczne CRT wołane z gry to wyłącznie `_ftol`, `floor`, `ceil`, `_CIpow`, `_CIacos`.
- **Czego gra nie wykonuje** (poprawki do wersji 2): `fprem` — wszystkie leżą w rodzinie `_adj_fprem`
  (`0x0064D1B4..0x0064D642`), do której nic nie prowadzi, tak samo `fpatan` `0x0064D655` i `fptan` `0x0064D658`;
  `fcos` `0x00647203` nie istnieje (bajty operandu `call`); rodzina `_trandisp` `0x006475A0..0x00647740` jest
  martwa; `fscale` `0x00647B22`, `0x00647B4B` to tylko wyjścia `pow` / `acos` przy przepełnieniu i niedomiarze.
- **`fsqrt` i `pow` zależą od precyzji w słowie sterującym** [Z]: `_CIpow` i `_CIacos` przy słowie innym niż
  `0x027F` zachowują cudzą precyzję (`0x006479F5`). Pozostałe instrukcje dają na i9-9900K te same 80 bitów przy
  `0x027F`, `0x007F` i `0x037F`. Wymuszanie `0x027F` (§4.1 poz. 17) jest więc potrzebne.
- Nasz DLL nie rusza słowa sterującego x87 (w `src\` brak `_controlfp`, `fldcw`, `fninit`; Direct3D 11 w
  `ddm_present.cpp` go nie zmienia); przy `Renderer=0` obraz idzie przez wrapper GOG (Direct3D 9): [N].
- **Wynik z PC użytkownika** [Z]: `tools\cooptest\x87\results\i9-9900K.txt` — wszystkie rdzenie zgodne, przebiegi
  powtarzalne bajt w bajt. 31 z 512 sprawdzonych próbek `fsin` / `fcos` / `fptan` ma błąd z redukcji argumentu
  66-bitowym π Intela — tam inny producent najprędzej da inny wynik. Procesory hybrydowe (rdzenie P i E) program
  liczy osobno dla każdego rodzaju rdzenia; nieprzetestowane z braku sprzętu — możliwe zastrzeżenie (§4.6 pkt 4).
- Odpowiedź na pytanie użytkownika „procesor chyba nie ma znaczenia?”: zwykle nie ma, ale wyniki tych kilku
  instrukcji nie są określone normą co do ostatniego bitu i procesory różnych producentów mogą je zaokrąglać
  inaczej. Jedna różnica to inna gałąź logiki i rozjazd. Stąd tania kontrola przed dużą pracą (D16, §6.4).

### 2.9 Dźwięk a logika [K, WP-30b §5.2–§5.3; K + Z, WP-10b §2, §6]
- `0x005A88E0` (wołana z logiki przez `0x00450B60`) odtwarza dżingiel; `FSOUND_IsPlaying` pyta tylko po to, by
  zatrzymać poprzedni strumień; `0x00450B60` wyniku nie używa — **ta droga niczego do logiki nie oddaje**.
  `0x005A8220` zwraca „słyszalny / nie”; w sprawdzonym miejscu (`0x0047347C`) wynik jest pomijany. Okno rozmowy pyta,
  czy mowa trwa (`0x005A9BF0` / `0x005A9B30`) — tylko w pętli okna.
- Kopia kamery i zoomu w menedżerze dźwięku (natywna #148 → `0x005A8700` → `0x005A8650`, słuchacz `[snd+0x138]`,
  `[snd+0x140]`): spoza modułu dźwięku nikt jej nie czyta.
- **Słuch strażników zależy od stanu dźwięku.** Krok NPC w takcie (slot `+0x28` `0x0048A980`) woła **`0x0048A830(npc)`**
  (`thiscall`, `ret`): szum otoczenia = maksimum `0x005B3C40(źródło, pozycja)` po źródłach z wektora
  `[[0x006C1070]+0x200]` → `[npc+0x4FA]`; słyszenie `0x0048CEC0` = głośność − szum. Liczą się tylko źródła z
  `[źródło+0x4C] != 0`, a wektor i flagę zmieniają: **rysowanie** (`0x004D16B0` rejestruje źródło z żądań dźwięku
  narysowanych obiektów — tylko przy włączonym dźwięku, `[snd+0x20B]` — i włącza je `0x005A87F0`), **aktualizacja
  dźwięku w czasie rzeczywistym** (`0x005A9420` → `0x005A7220` wyłącza źródło albo losuje następne odtworzenie
  generatorem dźwięku), natywna #149 i wczytanie. Szum — a więc to, czy strażnik usłyszy — zależy od kamery, klatek,
  opcji dźwięku i stanu FMOD — tak wynika z kodu (§4.1 poz. 33). **W danych tej gry ten kanał jest nieczynny**
  [Z + K, G0 §3]: każde źródło ma zasięg `[src+0x16]` = 0 (pisze go tylko konstruktor `0x005B38C1`, serializator go nie
  czyta), a `0x005B3C20` zwraca zasięg − odległość — sonda na 10 poziomach: 0 wartości > 0 w 733 658 obliczeniach.
  W co-op (WP-10b ✔, wariant „stała”): hak `0x0048A830` na czas wywołania ukrywa wektor źródeł — żadne źródło się nie
  liczy, szum tylko wygasa kodem gry (`[npc+0x4FC]`, kroki taktu `E+0x4A94`); `co noise game` = oryginał. Przy zasięgu
  źródeł 0 (wyżej) oba warianty dają ten sam szum — gracz nie zauważy różnicy, a hak zostaje jako zabezpieczenie (§12
  do potwierdzenia pkt 7). Własne źródła poziomu (`+0x244`, `+0x248`, `0x004AE470`) [N].
- **Koniec kwestii mówionej z właścicielem wraca do logiki w czasie rzeczywistym** [K + Z, WP-10b §2, §5 pkt 1].
  `0x005A8B70` (`thiscall(snd, a1..a5, właściciel)`, `ret 0x18`; wołają AI `0x00419374` i bohaterowie `0x0049C137`)
  kolejkuje kwestię typu 5. Aktualizacja dźwięku `0x005A9420` (przebieg pętli, kontekst `Live`) liczy `timeGetTime`
  od początku kwestii i po długości z banku (`0x005A93E0` → `[opis+0x18]`) woła `właściciel->vtbl[0x9C](id)`
  (`0x005A97A5`) — u żołnierza `0x0048ED90`: stan AI `[baza+0x258]` (baza wirtualna `+0xA44`, czyli element
  `+0xC9C`) z powrotem `0x79`. Przykład: strażnik po „Hm?” wraca do spokoju dopiero po wybrzmieniu kwestii — przy
  takcie 40 ms po 22 taktach, przy 5 ms po 127 (ten sam czas rzeczywisty) — rozjazd w takcie 739 serii z 5 ms [Z].
  To zmiana SYMULACJI z kontekstu `Live` w chwili czasu rzeczywistego. Przy wyłączonym dźwięku gra woła ten sam
  uchwyt od razu, w środku `0x005A8B70` (`0x005A8CE9`, argument `a3`) [K]. **W co-op hak `0x005A8B70`** (WP-10b ✔):
  oryginał bez właściciela (kwestia gra dla ucha w całości, nikt nie oddzwoni później), potem uchwyt właściciela od
  razu — logika jak w grze z wyłączonym dźwiękiem, ta sama na każdej maszynie, przy każdym takcie i każdej opcji
  dźwięku. Skutek uboczny: `0x005A8D10` (AI ucina własną kwestię przy zmianie stanu) jej nie znajduje — kwestia gra do
  końca. `co voice game` = oryginał (§4.1 poz. 20, §12 domyślne 18).
- Innych wywołań zwrotnych z modułu dźwięku do logiki poza `vtbl[0x9C]` nie ma (`0x005A9420` wychodzi poza moduł
  tylko do pomocników list i okna rozmowy `0x0052C5A0`); opcja dźwięku `[snd+0x20B]` (`0x005A8880`, `0x005A8070`,
  `0x005A8220`) do logiki nie wraca [K, WP-10b §6]. A1.2 (f) „dźwięk wyłączony” przeszło [Z, WP-11a, WP-11b, G0];
  w testach dźwięk gry wyłącza `co sound off` (`0x005A79F0(snd, 0)`; włącza `0x005A7900`). A1.4 kwestii: bez haka
  powrót SI różni się o 104–141 taktów między taktem 40 i 5 ms, z hakiem o 0 [Z, WP-12 §5.4, G0].

### 2.10 Inne
- `Game.exe` użytkownika różni się od pliku GOG bajtem `0x116` (flaga LAA) — porównanie plików musi go pomijać.
- Adresy już hakowane przez mod: `0x004DEE70`, `0x004DBE40`, `0x004DBDB0`, `0x004C7F60` (`view_zoom.cpp`),
  `0x00547600`, `0x0053C390`, `0x0053BB80`, łatka `0x00546A68` (`ui_scale.cpp`), `0x005105D0`, łatki `0x00510114`,
  `0x005100DB` (`timing.cpp`); od WP-00 `0x004C6EF0` i `0x005E1380` (`coop_tick.cpp`, tylko przy włączonym co-op) i
  IAT `0x00677210` (`test_harness.cpp`, tryb testowy). **`Hook_ScreenToWorld` (`0x004DEE70`) i `Hook_SwingRecognise`
  (`0x00547600`) są zakładane tylko w trybie HD (szerokość ≥ 2048)** — w konfiguracji luster (1280×720) tych adresów
  nikt nie hakuje; `Hook_DialogLoop` (`0x0053C390`) — w każdej konfiguracji [K, WP-00 §4]. Mod **woła** `0x005460C0`
  (`view_zoom.cpp:60`). Sonda przy włączonym co-op się nie instaluje (WP-00), więc jej adresy są wtedy wolne; reszta
  — tabela haków §3.8.
- **Mod sięgał do tłumacza wskaźnikami, które co-op podstawia** [K, WP-30a]: `test_harness.cpp:700` — pauza
  `[[0x006C0C4C]+0x1B]` (gra tej flagi sama nie ustawia); `view_zoom.cpp:146` (`RefreshHud`) — kat. 0 kod 9 przez
  `*(E+0x68)`, co wpisuje `tr+0x26`; `Hook_SwingRecognise` (`ui_scale.cpp:864`) mapuje punkty śladu gestu według
  lokalnego stanu „lupy”. **Od WP-00** biorą żywy tłumacz z `Coop::LiveTranslator()` i działają tylko w kontekście
  `Live`; przeliczenia „lupy” pytają `Coop::ModInputMappingActive()` (§3.8).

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
- **Wątek jest zatrzymywany i uruchamiany także w takcie** [K, WP-30a Q11]: `0x004D28E0` (stop `0x004D2938`, zmiana
  danych nawigacji `0x00556230`, start `0x004D2962`) — z kroku elementu przy zmianie mapy przejść. Start
  `0x005546E0` przy niepustej kolejce od razu zleca zadanie (`0x005546F3..0x00554702`), poza `0x005532A0`.
- Zlecenia dopisuje tylko `0x00552E00` (jedno wywołanie `0x0046809D`, wykonanie rozkazu elementu — także w fazie
  poleceń, §2.13); czekające zlecenie zmieniają w miejscu `0x00553760`, `0x00553850`, `0x005539A0`, usuwa
  `0x00553100`. Liczenie `0x005547C0` (140 funkcji) czyta zadanie, własne statyki `0x006C0C70..0x006C0DC8` i
  `[0x006C0AA8]` — stała `Vec2(64, 64)` (rozmiar komórki siatki stref, inicjator statyczny `0x004E7440`; na każdej
  maszynie ta sama [K, WP-30b §6]); nie sięga do silnika ani do `rand()`.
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
- **Rozkazy kamery** (typ = `[se+0x10]`, wykonawca `0x004CA410`) [K, WP-30a Q13]: 6 ruch do punktu (czeka w
  `[E+0x45AC]`), 7 skok, 8 zoom do wartości (czeka w `[E+0x45AC]`; kończy go krok kamery, gdy zoom = cel), 13 śledź
  element, 14 przestań; 4 / 5 blokada wskaźnika (kat. 0 kody 28 / 29); 12 / 16 okno. Skrypty ustawiają cele też
  wprost: funkcje natywne #18 `0x00571270`, #19 `0x00571330` (ruch), #20 `0x005713F0` (skok), #21 `0x00571200`
  (cel zoomu `+0x4764`: 0,5, 1,0 albo 2,0).
- **Symulacja czyta i pisze pola kamery**: `0x004D90B0` (śledzenie; z rozkazów 6, 7, 13, 14) liczy prostokąt widoku
  z kamery, viewportu i zoomu i — gdy element jest poza nim — środkuje kamerę (`0x004C8120`), pisze `[E+0xD8]`,
  `[E+0x4719]`, `E+0x476C`; `0x005758D0` (przycięcie celu; rozkazy 6 / 7 i natywne #18–#20) czyta viewport i zoom
  i w skrajnym przypadku wpisuje zoom 1,0 (`0x005759C9`); `0x005C7AC0` (z `Tick` `0x004C7650`) czyta `[E+0x4719]`
  i `[E+0xD8]` — a te krok kamery z rysowania zeruje, gdy śledzony bohater zginął (`0x004CE051`). `Tick` środkuje
  kamerę na bohaterze przy końcu misji (`0x004C730A`, `0x004C73B0`).
- **Krok kamery sam wysyła zdarzenia zoomu**: kat. 0 kody 5 / 6 przez tłumacza (`0x004CE831`, `0x004CE88D`,
  `0x004CE8DE`, `0x004CE928`), gdy cel zoomu różni się od zoomu.
- Nie są widokiem: `[E+0xD0]` (bajt z pliku zapisu, nikt go nie ustawia), `E+0x4730` (rozmiar mapy). `[E+0xD1]`
  ustawia tylko konstruktor. `+0x4898`, `+0x48C0` czytają i piszą tylko rysowanie i funkcje zoomu.
- Scenariusz sondy (jeden bohater, środek misji, bez zoomu i przelotu kamery) żadnej z tych dróg nie ćwiczył. Ćwiczy je
  **N4** (WP-11c): F1, skrypt `IsTaken` pergaminu 144 (wyzwalacz testowy `0x004BA4E0` w takcie 100) — rozkaz zoomu
  (typ 8), trzy okna tekstu w takcie 101, ruch (typ 6), skok (typ 7) w takcie 180. **Zakończenie rozkazu kamery od razu
  wykonuje dalsze elementy sekwencji** (np. kody 28 / 29 przez tłumacza) — w grze w rysowaniu (`Live`, żywy tłumacz), w
  co-op w etapie 600 (kontekst `Tick`, tłumacz świata, wspólny generator) [Z, WP-11c §4.1, §8].

### 2.13 Tłumacz: obiekt, zdarzenia z logiki, symulacja poza `Tick` [K, WP-30a §1, §6.3]
- Z `Tick` i z kodu postaci: kat. 2 kod 18 (`0x004C7926..0x004C7945`, `0x0047452C..0x00474541`), 40
  (`0x004C743F..0x004C744E`), 22 (`0x004744F8..0x0047450D`, `0x00497F70`…), 23, 26 / 27, 30, 32 / 33, 3, 20; z
  wykonawcy rozkazów: kat. 0 kody 28 / 29 i 46, kat. 2 kody 26 / 27 i 11 / 12; ze skryptów: 13(0) i 18(0) (#112),
  kat. 0 kody 36, 39, 46. Przy budowie poziomu gra sama zaznacza postać (kod 13 z `0x004C18EB`). Kod 6 wysyłają
  metody akcji wołane z kliknięć (`0x0049111D`…), czyli w poleceniu. Wszystkie miejsca:
  `tools\out\coop_30a\ev_table.txt`, tabela w WP-30a §1.7.
- Tłumacz przed rozesłaniem i po nim czyta i zmienia swój stan: kod 6 zależy od `[tr+0x20]`
  (`0x00546171..0x00546180`), 12 i 21 pytają „czy zaznaczona jest dokładnie jedna postać” (`0x0054619C`), 28 / 29
  ustawiają blokadę wskaźnika `[tr+0x23]`, 46 woła `Reset` `0x00547560`, po kodach 13–18 idą zdarzenia następcze
  (`0x00546C94..0x00546DE5`). **Kod 22 dla zaznaczonego bohatera przy liczniku zaznaczonych > 1 sam wysyła 18(0)
  i 13(pc)** (`0x0054636B..0x005463DA`); kody 23 / 26 / 30 działają na tryb kursora `[tr+0xA2]`.
- Tłumacz woła silnik i postacie także wprost: `0x004C7F50`, `0x004E1890`, `0x0049D590`, `0x0049D5C0`,
  **`0x0049D680`** (ustawia `[pc+0x500]`), `0x005D9A20`; czyta `E+0x493C`, `E+0x4A00`, listę `E+0x49F8`.
- **Obiekt**: getter `0x00546050` tworzy go przy pierwszym użyciu (`new 0xAC` z `0x006428B5` + konstruktor
  `0x00545BD0`) i trzyma w `[0x006C0C4C]`; 213 wywołań gettera, 308 bezpośrednich wywołań `0x005460C0` (żadnego
  przez wskaźnik). Konstruktor niczego nie rejestruje i nie pisze globali, ale blokuje powierzchnię obrazu 0x46
  (`0x005E5A00`) i **nie inicjuje** `+0x26`, `+0x2A`, `+0xA0`, `+0xA6` (ani kilku bajtów wyrównania).
  **Destruktor `0x00545EF0` zeruje `[0x006C0C4C]`** (`0x00545F22`).
- **Słuchacze**: dodaje `0x00547080`, usuwa `0x00547230` (obie `thiscall(tr, słuchacz)`, `ret 4`); wektor
  `[tr+8]..[tr+0xC]`, kolejność: silnik (`E+0x60`, z konstruktora silnika `0x004BF35E`), potem RHGame
  (`0x0050DE64`). Destruktor silnika zdejmuje słuchacza z obiektu z **`[E+0x68]`** (`0x004BF802`), destruktor
  RHGame — z gettera (`0x0050A08C`). („Funkcja przy `0x00546039`” z wersji 2 to końcówka destruktora tłumacza.)
- **Czas życia = `RHGame`**: destruktor `RHGame` `0x0050A020` kasuje tłumacz (`0x0050A156..0x0050A165`); nowy
  poziom = nowy obiekt pod innym adresem.
- **Kto trzyma wskaźnik**: `[0x006C0C4C]`, `[E+0x68]` (około 100 odczytów w silniku), ramka `Run`, obiekt gamepada
  (`[obj+8]`, konstruktor `0x00518930` — tylko przy opcji `-GAMEPAD`), kod moda (§2.10).
- **W takcie tłumacz czytają**: `Tick` `0x004C7633..0x004C7645` (`[tr+0x1F]`; gdy zaznaczony przestał walczyć przy
  trzymanym przycisku, `0x004DE170` pisze `E+0x88..0x8A`, `tr+0xAA`, `+0xA4`, `+0x21`, `+0x94`), funkcje natywne
  #106 / #107 (`+0x17`), #258 (`+0xA2`). Metody elementów czytające `+0x20` / `+0x26` (sloty `+0x18`, `+0x1C`,
  `+0x20`) są wołane tylko z kodu wejścia i najechania.
- **Symulacja poza `Tick`**: uchwyty słuchaczy wykonują rozkazy silnika od razu (`0x0058A940` → … → `0x004CA410`,
  łącznie z oknami — rozkazy 12 / 16), uchwyt kodu 1 woła krok sekwencji `0x0058BA60`; do tego `PostInitialize`
  w `Run` (§2.1). Okno otwarte w którejkolwiek z tych faz ma w jej środku własną pętlę gry (§2.15).
- Ślad gestu buduje gałąź ruchu tłumacza (`0x00546A3D..0x00546AC8`): pozycja wskaźnika `[tr+0x84]`, lista `tr+0x5C`.
  Rozpoznanie `0x00547600(tr, pozycja bohatera na ekranie, kierunek)` jest czystą funkcją śladu; pierwszy argument
  liczy `WorldToScreen` `0x004DEEB0` (kamera, zoom, viewport).

### 2.14 Obóz [K, WP-30a, WP-30b §4, WP-30c]
- Poziom obozu: `[pGame+0x5A] == 1`; `Restart` nie jest pisany, zapis „Sherwood” robi tylko `0x0050F3D0` (jedyne
  wywołanie `0x00510AC2` — przycisk V przy `[pGame+0x57] == 0`). Przy wyjściu do menu obóz zapisuje „Continue” jak
  misja (`0x005102BA`).
- **Drużyna misji** = wektor rekordów bohaterów `kampania+0x1B0` (`+0x1B4..+0x1B8`, klucz `[pc+0x5F8]`; w pliku zapisu).
  Dopisuje i wypisuje go **tylko skrypt strefy wyjścia obozu** — lokacja 227, `Zone_de_deployement_8000002d` w
  `SHERWOOD.SCB` — w takcie: `EnterZone(pc)` → #165 `0x00579210` (dopisanie, odświeżenie V `0x00514670`, `[pc+0xA4] =
  2` — ✓ nad głową; bez wybranej misji albo przy pełnej drużynie `#163 ≥ #174` → `SendAway`, marsz do lokacji 10),
  `ExitZone(pc)` → #166 `0x00579280`. `CheckDeploymentZone` (z `Hourglass`) odsyła nadmiarowych, `Initialize` obozu
  wyprowadza wszystkich ze strefy (`LetPCsLeaveDeployementZone`, `rand()`). **Drużyna nie wynika z zaznaczenia ani z
  paneli HUD** — to bohaterowie, którzy weszli do strefy (zdarzenie strefy z kroku postaci w `Tick`) [K, WP-30c §1–§2].
- **Zielona ikona „Wybierz drużynę” `pGame+0x21E4`** (podpowiedź 0x12B; `0x00510CAC..0x00510CBD`, bez warunku) →
  `0x00578D80(0, 1000)` (natywna #109) → skrypt **od razu** (`0x0058A940` → `0x004CA410` → `ProcessMessage`): dla
  każdego zaznaczonego (#249 / #250 = `E+0x49F8`) `SendToDeploymentZone` — rozkaz marszu do losowego punktu strefy
  (`#161` = `rand() % n`). Bohater doprowadzony do strefy zwykłym kliknięciem też trafia do drużyny. Ikona czynna
  (`0x0050F010`, każdy przebieg), gdy wybrano misję (`[kampania+0x17C]`), n paneli > 0, n ≤ `[misja+0x72]` (albo
  `[pGame+0x57]`) i `0x00514970() == 0` — nie wszyscy zaznaczeni są już w drużynie.
- **Panele** `[pGame+0x196C]`: uchwyty RHGame kat. 2 kodów 13 / 15 (`0x00513520`) i 14 / 16 (`0x00513620`) dodają
  panel zaznaczanego (`0x00493660(pc, 1)` → `0x0050EFB0` → `0x0055E710`, `[panel+0xCA9] = 1`), kod 18 usuwa
  (`0x005134C0`; z argumentem 0 → `0x0050EFF0` — **wszystkie**). Flagę `[panel+0xCA9]` zapisuje `Serialize` bohatera
  (`0x00493DA0`), a metody bohatera wybierają według niej zdarzenie (kat. 2 kody 26 / 27 / 30) albo wywołanie panelu
  wprost — **lista paneli jest stanem wspólnym**: musi wynikać z poleceń na każdej maszynie, nie wolno jej poprawiać
  lokalnie (ukrywać najwyżej w rysowaniu). W misji ta sama lista to cała drużyna, a 13–18 zmieniają tylko wygląd.
  Przyciski `+0x1C48` / `+0x1D14` (`0x0055ED40` / `0x0055ED70`) tylko przewijają pasek (`[lista+0x34]`) — **LOKALNE**.
- **Start — przycisk V `pGame+0x27D0`** (widoczny, gdy drużyna spełnia wymagania misji: `0x00514670` →
  `0x005DCFD0`): przy `[pGame+0x57] == 0` najpierw zapis „Sherwood”, potem pytanie 0xFD „Chcesz rozpocząć wybraną
  misję?”; przy `[pGame+0x57]` pytanie 0xF1; „tak” = kat. 0 kod 41. Okno tworzy HUD **tylko u tego, kto kliknął**.
  **Kod 41** `0x00512A35`: `0x004560D0` (zatwierdza misję `[kampania+0x17C]`, listy misji), `0x00456A70`,
  **`[pGame+0x3550] = 4` w samym słuchaczu**; skład drużyny bierze dopiero budowa misji (`0x00453E60` → `0x004552F0`
  dla członków `+0x1B4`). `[pGame+0x57]` = misja „wymiana Wesołych Kompanów na tarcze”: kod 41 robi wtedy **w obozie**
  kat. 2 18(0) przez tłumacza, `0x005145B0` (`rand()%200` na kompana), `0x00514730` i otwiera modalną mapę kampanii —
  bez zmiany poziomu [K, WP-30c §3].
- **Mapa kampanii** `0x0050E880` (kod 44 — przycisk `+0x28BC`, kod 41 przy `+0x57`, przycisk `+0x22B0`, `Run` przy
  `[pGame+0x54]` z pliku): wybór misji to wywołania wprost w pętli modalnej (`0x005358D0` / `0x00535910` →
  `[kampania+0x17C]`, `[pGame+0x57]`; listy misji `0x004562A0`, `0x005286B0`, `0x00527C00`) — żadne zdarzenie
  [K, WP-30c §4].
- **Zajęcia w obozie** robi skrypt w takcie (`Hourglass` → `MakeRandom*`, `rand()`); gracz kieruje do nich bohaterów
  zwykłymi poleceniami. Poza pięcioma przyciskami (`+0x21E4`, `+0x22B0`, `+0x27D0`, `+0x28BC`, `+0x1C48` / `+0x1D14`)
  HUD obozu woła tylko tłumacza [K, WP-30c §5].
- **Wczytanie w obozie** idzie zwykłą drogą stanu 7, ale `Run` woła `Initialize` skryptu **przed** odczytem (jak w
  każdym nowym `RHGame`, §2.1; `0x0050F855`; w obozie `LetPCsLeaveDeployementZone`, `rand()`) i po udanym odczycie
  wysyła **wiadomość 1001**
  (`0x0050FD3C..0x0050FD58` → `InitializeProductionZones`, bez `rand()`); przy `[pGame+0x54]` z pliku otwiera mapę.
  `0x004C7C90` (warunek szybkiego zapisu) czyta tylko pola LOKALNE (zoom, przewijanie) [K, WP-30c §7].
- **`Campaign.bck`** = migawka kampanii z wejścia na poziom, pisana na starcie `Run` (`0x0050F896`) **przed** odczytem
  stanu 7, czyli po budowie poziomu z `rand()` o ziarnie z chwili startu procesu (tasowanie miejsc startowych
  `0x00453E60`, numer miejsca `[rek+0x3C]` tylko w obozie, `Initialize`) — stąd za każdym razem inny [Z, WP-01b §2].
  W pliku zapisu to pierwszy blok kampanii; odczyt nadpisuje go od razu drugim — **po wczytaniu nie jest stanem
  symulacji** [K, WP-30c §8]. W F3 klawisze bohaterów 1..5 nie zmieniają zaznaczenia, „wszyscy” zaznacza pięciu [Z].

### 2.15 Okna otwierane przez logikę [K, WP-30b §1]
- **Mechanizm**: `DoModal 0x00544B80` (28 miejsc wołania) → `0x0053BB80`; każde okno modalne buduje własny menedżer
  okien `0x0053AAA0`. Pętla `0x0053C390` w każdym obiegu: klawiatura **`0x00517AF0`** — ta sama funkcja, która w `Run`
  zamienia klawisze na zdarzenia tłumacza (skróty działają w trakcie okna); zegary okien w czasie rzeczywistym;
  `PumpMessages` (`0x0053C586`); tło **`RenderFrame(0,0)`** (`0x0053B6B0`) = `RHEngine::Update 0x004C8380` z krokiem
  kamery `0x004CDFC0` i rysowaniem obiektów (które włącza źródła dźwięku, §2.9); `rand()` w samym oknie rozmowy
  (`0x0052B801`) i w drżeniu kursora (`0x005F1AC3..0x005F1BBD`).
- **Rozmowa** (rozkaz typu 12, natywna #17), **tekst** (rozkaz 16, natywna #202), **„Debrief”** (natywna #239):
  otwierane przez wykonawcę rozkazów w takcie (krok sekwencji), w poleceniu (`0x0058A940`) albo w `PostInitialize`.
  **Wyniku nie mają** — rozkaz kończy się przy zamknięciu, potem kat. 0 kod 46. Takt (albo polecenie) stoi u danego
  gracza, dopóki okno jest otwarte.
- **Okno komunikatu `[pGame+0x29A8]` i „okno potwierdzenia” `0x005368D0` to jeden obiekt** (konstruktor `0x00535A30`,
  vtable `0x006796D4`). `0x0050EA80(pGame, tekst, kod, flaga)` tworzy je raz, wpisuje kod zdarzenia `[okno+0xBC]` i
  rusza animację otwierania (`[okno+0xC8] = 1`). `Run` pomija takt tylko w czasie animacji (§2.1). Po animacji
  **rysowanie** (`RenderFrame 0x00510613` → slot `+0x14` `0x00536500`) woła `0x005368D0`: modalne pytanie `0x00545220`
  — **u każdego gracza**. „Tak” → zdarzenie kat. 0 z kodem `[okno+0xBC]` (41 / 42 / 44) przez getter tłumacza
  (`0x0053699E`); „nie” → `0x00536380(okno, 0)` (animacja zamykania), bez śladu w logice. Otwierają: `Tick`, gdy skrypt
  zgłosi wykonanie celów (`[E+0x4A51]`, `0x004E3220`; tekst 0xEB, kod 42; `0x004C6FBE..0x004C700D`), i HUD —
  przyciski `pGame+0x27D0` (misja 0xEB / 42, obóz 0xF1 albo 0xFD / 41) i `pGame+0x28BC` (misja 0xEE / 42, obóz 0xFF / 44).
  Okno z przycisku HUD powstaje **tylko u tego, kto kliknął** [K, WP-30c §3, §6].
- **Pytanie** `0x00545670` (szybki odczyt zapisu z innego poziomu, ekrany menu), **menu pauzy** (kat. 0 kod 38 i
  `[pGame+0x5B]`), **mapa kampanii** (kod 44, kod 41 przy `[pGame+0x57]`, HUD), **podsumowanie misji** (`Run` w stanach
  1–3): otwierane z wejścia albo z `Run`, nie z symulacji; ich wyniki (stany 5 / 6 / 7 / 8, wybór misji) to decyzje
  gospodarza (mapa kampanii — wywołania wprost w jej pętli, w co-op tylko u gospodarza i potem SYNC, §5.8).
- **Stałej odprawy w kodzie nie ma**: między `0x0050B640` a `Run` nie otwiera się żadne okno, a menu pauzy (z celami
  misji, `RHShortBriefings`) otwiera się samo tylko po wczytaniu „Continue” (`[pGame+0x5B] = 0x0056E790(zapis)`).
  Teksty i rozmowy na starcie misji pochodzą z **danych poziomu** (rozkazy 12 / 16, natywne #17 / #202 / #239, w takcie
  albo w `PostInitialize`); który poziom co otwiera — [N] → A3.2 / N2.
- Okna wyłącznie deweloperskie (polecenie konsoli „DG / DB / PT / SB”, `[E+0x4BE5..0x4BE8]`) — w co-op niedostępne, bo
  konsola (kat. 0 kod 36) jest zablokowana (§3.3).

### 2.16 HUD z pominięciem tłumacza [K, WP-30b §4]
Większość HUD (zaznaczenie z portretu, przyciski akcji, głos, przedmioty — kat. 2 kody 1, 3, 4, 5, 9, 10, 13, 14, 18,
22, 35–39) idzie przez tłumacza i jest już poleceniem. Wprost wołają logikę:
| Skąd | Wywołanie | Co zmienia | W co-op |
|---|---|---|---|
| portret, przycisk `panel+0x5FC` (`0x005D8340..0x005D835A`; wejście portretu `0x005D7EA0`) | `0x004A05A0(pc)` | stan bohatera (ta sama zmiana, którą `0x004E3260` robi na końcu misji) | polecenie `HUD_HERO_STATE(pc)` |
| akcja trybu kursora 6 / 7 / 16 upuszczona na portret (`0x005D80A0..0x005D80D7` → `0x005D9F00`) | `0x004E17C0` → `0x004E0FB0` (6 / 7) albo `0x004DF550` (16) | wykonanie akcji (te same funkcje co klik w świat) i F `E+0x4D85..0x4D97` | polecenie `HUD_PANEL_ACTION(tryb, bohater-cel)` |
| portret, dokończenie tej akcji (`0x005D7FAD..0x005D7FE7`) | `0x004A1900(pc, slot)` albo `0x0046BB80(pc)` (przerwanie — zmienia czekające zlecenia dróg) | stan bohatera | w tym samym poleceniu |
| portret, przycisk `panel+0x6C8`; HUD `pGame+0x2118` | `0x004C8120` (kamera), `0x004D9330(E, 0, 1)` (`[E+0xD4] = 0`) | widok / F | lokalne |
| obóz: `pGame+0x21E4` „Wybierz drużynę” | `0x00578D80(0, 1000)` → skrypt (§2.14) | rozkazy marszu zaznaczonych do strefy wyjścia, `rand()` | `CAMP_ACTION(SEND)` — **każdy gracz**, wykonane w kontekście polecenia p (zaznaczenie(p), wspólny generator) |
| obóz: `+0x27D0` (V) | zapis „Sherwood” `0x0050F3D0`, pytanie → kod 41 | zapis, kampania, stan 4 | gospodarz: `SAVE_POINT`, pytanie u niego, kod 41 od razu lokalnie (nie w ramce) → SYNC |
| obóz: `+0x22B0`, `+0x28BC` (kod 44) | mapa kampanii `0x0050E880` | kampania (wybór misji) | gospodarz; po zamknięciu mapy zapis obozu na żądanie i SYNC |
| obóz: `+0x1C48` / `+0x1D14` | `0x0055ED40` / `0x0055ED70` | przewijanie paska paneli | **lokalne** (bez polecenia) |

Same funkcje (`0x004A05A0`, `0x004E0FB0`) woła też logika (np. `0x004E3260` w takcie), więc przechwycenie musi być w
kodzie HUD (miejsca wołania albo obsługa wejścia portretu), nie na tych funkcjach. Gamepad — poza co-op (§5.1).

### 2.17 Profil a symulacja [K, WP-30b §5.1]
Getter profilu `0x0055DBB0` (118 wywołań); zapis gry pól profilu nie niesie. Na symulację wpływają:
- **`[profil+0x1C]` trudność** — AI i postacie w takcie (`0x00438710`, `0x00475BD0`, `0x004859B0`, `0x004936F0`,
  `0x0049D5E0`, `0x004A0A30`, `0x004BA400`, `0x004BA550`, `0x004D9700`…), kampania, nagroda w `0x004E3260`, natywna
  #238 `0x0057B150` (skrypt dostaje trudność — żaden z 39 skryptów jej nie woła, WP-30c §9), konstruktor `RHGame`;
- **`[profil+0x53]`** — przy 0 znaczniki `RHTitbits` typów 5, 6, 7 w ogóle nie powstają (`0x005C2EC0`), a typy 5 i 6
  losują w `Tick`: inna lista, licznik `[+0xAC]` i losowania;
- `[profil+0x51]` (w wersji 2.2 uznane za pole symulacji) → `[el+0x8E]` wszystkich elementów przy budowie poziomu i po menu pauzy (`0x004C02D0`); czyta
  rysowanie i natywna #184 `0x00579830`, pisze #188. **Żaden skrypt nie woła #184** (36 wywołań #188, głównie
  `Initialize`) — `[el+0x8E]` czyta więc tylko rysowanie i **`+0x51` nie steruje symulacją** [K, WP-30c §9].
Lokalne: rozdzielczość `+0x54 / +0x58`, `+0x52`, `+0x50`, `+0x4C` (kolejka głosu), `+0x20`, `+0x00`, `+0x2C`, `+0x34`,
`+0x6C` i — po WP-30c — `+0x51`. W co-op pola `+0x1C`, `+0x53` gospodarza niesie `SYNC_GO` (§3.5 krok 7); `+0x51`
jest opcją każdego gracza: **`[el+0x8E]` nie wchodzi do haszu pełnego** (`RHElement::Serialize 0x00462330` pisze `+0x8C`
i `+0x94`, nie `+0x8E`; przełączenie `+0x51` 1 → 0 → 1 nie zmienia haszu) [K + Z, WP-12 §5.3] — wypada z `SYNC_GO` i z
blokady menu u klienta (§12 domyślne 13). Bez wstawienia `+0x1C` / `+0x53` ten sam plik pod innym profilem rozjeżdża
się od taktu 1186 [Z, WP-13 §4.3]; wstawia je `Sync::InsertProfile`, przywraca `RestoreProfile`.

### 2.18 Rysowanie a stan czytany przez symulację [K + Z, WP-11a, WP-11b, WP-12, WP-12b]
Gra jednoosobowa rysuje po każdym takcie co najmniej jedną klatkę (`Run`: takt `0x0050FEE6`, potem zawsze
`RenderFrame` `0x0050FF05`), więc wszystko, co rysowanie pisze, a symulacja czyta, jest u niej „stanem po jednej
klatce”. W co-op liczba klatek między taktami jest różna (żadna — po wczytaniu, przy nadrabianiu; wiele — klatki
pośrednie, okna), więc każde takie pole jest kanałem LOKALNE → SYMULACJA. Pomiar (pułapki DR0–DR3 w oknach C — faza
poleceń, E — `o_EngineTick`, L — między taktami; spisy bajtów haszu pełnego A ↔ B) dał:
- **W `o_EngineTick` kod gry czyta z pól widoku tylko to, co już neutralne**: prostokąt dróg z kamery / viewportu /
  zoomu (`0x005FC390`, `0x005FC190`, `0x004C74C9`), flagi zoomu (`0x004C724E`, `0x004C7263`), flagi ruchu (niżej);
  żywego tłumacza nie czyta nic; `E+0x471A = 0` pisze logika (`0x004DD05B`, F) [Z, WP-11a §5.1; A1.6 N1–N4, G0].
- **Lista rysowania** `E+0x48FC / +0x4900` (klik `0x004CCAD0`) — z ostatniej klatki; w stanie ustalonym ta sama co z
  prawdziwych pozycji, ale **pusta w takcie 0 po wczytaniu** (gra stoi w menu pauzy) [Z, WP-11b §4.3]. Głębię
  `[S+0x1C4]` pisze tylko symulacja (`0x005BD560`).
- **Flagi ruchu `+0x70 / +0x71`** (oczekujący ruch / droga): stawia logika (`0x00496DCA`, `0x004985D2`), wykonuje i
  kasuje w takcie `0x00464230` (z `Live` elementu — to nie rysowanie), a **rysowanie zeruje je człowiekowi z
  `[el+0x12] = 0`** w każdej klatce: PC `0x004917E9 / 0x004917EF` w `0x00491570`, NPC i żołnierz `0x00486AE9 /
  0x00486AEC` w `0x00486A80` [K, WP-11b §2.3].
- **Punkt zaczepienia sprite'a** `S+0x1C / +0x20` (`S = [el+0x50]`; liczy `RHPositionInterface::Update 0x0055F290`
  bez kamery) czyta test trafienia slotu `+0x18` (`0x00470D00` → `0x005B9E30`, razem z `[tr+0x20]`, `[el+0x12]`,
  `[el+0x500]`, animacją `S+0x184 / +0x186`); rysowanie gry go nie pisze, **pisze go `MotionSmooth` moda** (pozycje
  pośrednie) i przywraca w tej samej klatce [Z, WP-11a §5.3].
- **Stan sporny — sprite'y**: rysowanie `0x005BBA00` (NPC `0x00486CD9`, PC `0x0049184E`) rysuje bieżącą klatkę do
  powierzchni elementu i ustawia `S+0x193` (1 — z przesłonami poziomu, 0 — bez); test trafienia co do piksela
  `0x005B9E30` przy `S+0x193 == 0` bierze piksel z **ostatnio narysowanego** obrazu (`0x005B9FAC`). Prostokąt
  `S+0x1A0..0x1B0` liczy `0x005B9CE0`; czyta go ramka zaznaczania w fazie poleceń (`0x004CDCC0` → `0x004622D0`) —
  N1 takt 1085. Tylko rysowanie czyta: `S+0x18A` (zatrzask zdarzenia klatki, `0x005BB5F0`), `S+0x192`,
  `S+0x19A..0x19D` [K + Z, WP-12 §4, WP-12b §2.1].
- **Stan sporny — `RHTitbits`** (`E+0x4668`): rysowanie co klatkę sortuje listę (`0x005C72A0` → `0x005C8980`, stabilnie,
  klucz `+0x24` z głębi symulacji), a `RHTitbits::Update 0x005C7AC0` w takcie idzie po niej po indeksie i dla rodzajów
  5 / 6 losuje `rand()` (`0x005C7C40`, `0x005C7CA1`) — kolejność decyduje, który rekord dostaje którą liczbę. Pola
  animacji rodzajów 1, 2, 9, 13, 14 (`+0x06`, `+0x08`, `+0x0A`) czyta tylko rysowanie [K + Z, WP-12b §2.2].
- **Tylko rysowanie (LOKALNE)**: najechanie `+0x92`, `+0xA0`, `+0xA4` (`+0xA0 / +0xA4` są w pliku zapisu), zanik
  `+0x480..0x48F`, `[pc+0x604]` (zanik zaznaczenia), `RHTitbits +0x24`, rozmiar listy `RHGroundMark` (usuwa tylko
  rysowanie, `0x0051C1EC`, `0x0051C28D`); pola F z rysowania: `E+0x4718 = 1`, `E+0x471A = 0`, `E+0x6C = 1`,
  `E+0x6D..0x70 = 0` w każdej klatce — polecenia czytają z nich tylko `E+0x6C` [Z, WP-11a §5.3, WP-12 §4–§5].
- **Licznik programu skryptu SI** posuwa tylko takt (pułapka zapisu: 0 zapisów między taktami), ale gra zapisuje go
  (`0x00415403`) jako różnicę adresów dwóch bloków sterty — układ sterty zależy od rysowania; to artefakt haszu, nie
  symulacji [Z + K, WP-12b §2.3]. Tak samo surowe wskaźniki i bajty niezainicjowane w strumieniu `Serialize` (§4.3).
- **Pierwsza klatka tła okna otwartego w fazie** idzie przed `OnDialog`: okno przy budowie menedżera okien
  (`0x0053A0F5` → `0x0053AAE2` → `RenderFrame(0,0)` `0x0053B6D2`) rysuje tło z krokiem kamery w kontekście fazy, z
  wartościami sesji w `E` i `rand()` rysowania z generatora wspólnego [Z + K, WP-11c §7 pkt 4] — dziś deterministyczne
  (N4 równe w 1280 i HD), otwarte (§10 R22).
- **Przycięcia kamery `widescreen_patch.cpp`**: sześć miejsc (`0x4C808C`, `0x4C80B5`, `0x4CED05`, `0x4CED62`,
  `0x575A11`, `0x575A58`) i haki `0x004C0340`, `0x005758D0`, `0x004DB7F0` czytają pas `80 × UiScale::Factor()` przy
  `FullHeightView` — także w takcie, na kanonicznym widoku sesji; przy dolnej krawędzi mapy wynik zależy od lokalnej
  skali interfejsu [K, WP-11c §7 pkt 5] — otwarte (§10 R21).

---

## 3. Architektura

### 3.1 Model
Lockstep z opóźnieniem wejścia. Polecenie gracza to **zdarzenie na wejściu tłumacza** z kontekstem. Nie wysyłamy
rozkazów `RHOrder` ani stanu.

### 3.2 Rodzaje stanu i konteksty
| Rodzaj | Co | Reguła |
|---|---|---|
| **SYMULACJA** | elementy, AI, sekwencje, skrypty, stan `rand()`, liczniki, kolejka dróg, lista zaznaczonych jako suma, **tabela blokad**, znaczniki akcji `E+0x4668`, „bohater zginął” `E+0x4A40`, **blok kamery sesji** (§4.2) | zmienia się w fazie poleceń, w `Tick`, przy wczytywaniu i w `PostInitialize`; identyczna wszędzie; w haszu |
| **WIDOK GRACZA p** | tłumacz gracza p (osobny obiekt), jego zaznaczenie (= jego blokady), jego kopia pól F silnika | jedna kopia na gracza na każdej maszynie, zmieniana wykonaniem zdarzeń gracza p i zdarzeń logiki trasowanych do niego (niżej) — identyczna wszędzie |
| **WIDOK TAKTU** | wartości, które symulacja czyta z „widoku”: tłumacz świata, pola F neutralne, zaznaczenie = suma, flagi zoomu `[E+0x4790/1]` = 0, prostokąt widoku dla dróg nieważny, kanoniczne kamera, viewport 1280 × 720 i zoom 1,0 (czytają je `0x004D90B0` i `0x005758D0`; WP-11c), słowo x87 `0x027F`, szum otoczenia NPC liczony deterministycznie (§4.1 poz. 33). **Przed fazą poleceń** (także po pętli okna w fazie): lista rysowania od nowa, nadpisania `MotionSmooth` oddane, pola ulotne z migawki + skutek jednej klatki (WP-11b), stan sporny kanoniczny — `S+0x193 = 1`, prostokąty PC / NPC z `0x005B9CE0`, `RHTitbits` posortowane jak przez klatkę (WP-12b); lista pól z pułapek WP-11a wyczerpana (A1.6 ✔) | wstawiane na wejściu `o_EngineTick`, wczytywania i `PostInitialize`, zdejmowane po nich — i na czas pętli okna otwartego w fazie (§3.3) |
| **LOKALNE** | kamera, zoom, viewport, lokalne cele kamery, animacja zoomu (`+0x4768`, `+0x48C0`), żywy tłumacz (oryginalny obiekt gry), kursor, najechanie i strefa z rysowania, HUD, dźwięk, klatki pośrednie; pola czytane tylko przez rysowanie (§2.18: `S+0x18A`, `+0x192`, `+0x19A..0x19D`, animacje znaczników 1, 2, 9, 13, 14, `[pc+0x604]`, `RHGroundMark`) — poza haszem pełnym | wolno im się różnić; przed fazą poleceń odkładane, po takcie przywracane |

**Zbiór F** (pola silnika będące stanem wejścia jednego gracza) [K, WP-30a §6.1]: `E+0x6C`, `+0x71`, `+0x72..+0x74`,
`+0x78..+0x87` (ramka zaznaczania), `+0x88`, `+0x89`, `+0x8A`, `+0x8C`, `+0x90`, `+0xC4..+0xCC`, `+0xD4` (czyj
stożek widzenia pokazać), `+0x4718`, `+0x471A..+0x4724`, **`+0x4D85`, `+0x4D88..+0x4D97`** (akcja na dwa
kliknięcia: pierwszy punkt i cel; pisze kat. 2 kod 22 i funkcja akcji trybów 6 / 7 `0x004E0FB0`, czytają najechanie i
portrety HUD; są w pliku zapisu — WP-30b §3.3). (`+0x49E0` z wersji 2 było błędem przesunięcia — to `E+0x4A40`, stan
symulacji.) Część z nich pisze także rysowanie (`+0x6C`, `+0x72..+0x74`, `+0xC4..+0xCC`, `+0xD4`,
`+0x471A`) i wczytanie (`+0xC4..+0xCC` z pozycji wskaźnika). `E+0x6C` z chwili nadania jest filtrem u nadawcy:
zdarzenie wskaźnika przechwycone przy `E+0x6C == 0` nie jest wysyłane, a przy wykonaniu `E+0x6C = 1`. Logika taktu
czyta F tylko w bloku `Tick` `0x004C7633` (§2.13); dowód negatywny dla wywołań wirtualnych — pułapki: w `o_EngineTick`
żadnego odczytu F, jedynie zapis `E+0x471A = 0` z logiki (`0x004DD05B`) [Z, WP-11a, WP-11c, G0 A1.6 na N1–N4]; zostaje
test dwóch instancji (WP-31a). W fazie poleceń zmierzone drogi czytają F zapisane wcześniej w tym samym poleceniu, a z
pól pisanych przez rysowanie tylko `E+0x6C` (nadpisuje je `coop_cmd`) [Z, WP-11a §5.2–§5.3].

**Konteksty** (każdy hak co-op pyta `Coop::Context()`):
| Kontekst | Tłumacz w `[0x006C0C4C]` i `E+0x68` | Zaznaczenie | Pola F | Filtr blokad | Słuchacz RHGame |
|---|---|---|---|---|---|
| żywe wejście i rysowanie | żywy (lokalny) | gracza lokalnego | kopia robocza (zmiany z rysowania przepadają) | dla gracza lokalnego | tak |
| polecenie gracza p | tłumacz gracza p | gracza p | F(p) | dla gracza p | **tak, na każdej maszynie** (uchwyty kodów 1 i 3 / 4 wysyłają kod 8 do silnika); **żadnego uchwytu pomijać nie wolno** — także wyglądu zaznaczenia (13–16, 18): piszą `[panel+0xCA9]`, które czyta logika bohatera i skrypt [K, WP-31b §4 pkt 2]; w obozie lista paneli i tak wspólna (§2.14) |
| takt | tłumacz świata | suma | neutralne | wyłączony | tak |
| wczytywanie, `PostInitialize` | tłumacz świata | jak w pliku | neutralne | wyłączony | tak |
| pętla okna otwartego w którejkolwiek fazie symulacji (§3.3) | żywy — kontekst `Live` na czas pętli | gracza lokalnego | kopia robocza | dla gracza lokalnego | tak (wejście z pętli to zwykłe żywe wejście, klasyfikowane w haku `0x005460C0`) |

Podstawiana jest zawsze para `[0x006C0C4C]` i `[E+0x68]`; ramka `Run` trzyma żywy tłumacz i tak ma zostać. Poza
fazami co-op w obu miejscach stoi żywy obiekt (destruktory `RHGame` i silnika działają na tym, co tam znajdą).

**Zdarzenia wysyłane przez logikę** (w fazie poleceń, w takcie, przy wczytywaniu i w `PostInitialize`; §2.13) są
trasowane w haku `0x005460C0` — sam tłumacz świata nie wystarcza [K, WP-30a §1.7–§1.9]:
- zdarzenie kat. 2 z argumentem = bohater drużyny (kody 3, 11–16, 18–20, 22, 23, 26, 27, 30, 32, 33, 40) wykonuje
  się w widoku gracza, który trzyma tego bohatera (jego tłumacz, zaznaczenie, F). **Doprecyzowane i zbudowane
  (WP-31a §2.3, WP-32 §2.4)**: gdy nikt go nie trzyma — w widoku gracza, z którego polecenia (albo przetrasowanego do niego
  zdarzenia) przyszło (wolny bohater zaznaczony jego ramką staje się jego), a w fazach świata — w **widoku niczyich**
  (tłumacz świata, F świata, podpięci tylko niczyi); dosłowne „w widoku świata” zostawiało bohatera niczyim, a 22(pc)
  niczyjego na sumie odznaczało wszystkich. Wybór (kat. 2 kody 13–16) o bohaterze trzymanym przez innego gracza **zostaje w
  widoku nadawcy** (tam odmawia filtr), pozostałe kody z bohaterem idą do trzymającego. Tabela blokad jest stanem wspólnym,
  więc wybór jest ten sam na każdej maszynie;
- kat. 0 kody 28, 29, 46 (i 39 ze skryptu): raz w widoku świata ze słuchaczami, potem to samo zdarzenie dostaje
  tłumacz każdego gracza i żywy **z ukrytymi słuchaczami** — blokada wskaźnika `+0x23` i `Reset` mają iść razem,
  a `Run` czyta `+0x23` z żywego;
- kat. 2 z argumentem 0 (13, 18, 22, 32, 33) wysłane przez logikę w takcie, przy wczytywaniu i w `PostInitialize`:
  najpierw tłumacz każdego gracza z ukrytymi słuchaczami (jego warunki widzą jeszcze stare zaznaczenie), potem świat
  ze słuchaczami (zaznaczenie = suma);
- **w kontekście polecenia gracza p „światem” dwóch reguł wyżej (kody 28 / 29 / 46 / 39, argument 0) jest tłumacz
  gracza p** (tłumacz fazy) — skutki
  słuchaczy (np. `0x004DE170` pisze w `[E+0x68]`) trafiają w obiekt gracza, który wykonuje polecenie, jak w grze
  jednoosobowej [Z, WP-10a §2]. **Zdarzenie z argumentem 0 wysłane z uchwytu zdarzenia gracza p zostaje w widoku p**
  i nie idzie do innych tłumaczy: uchwyt silnika kat. 2 kodów 13 / 14 (zaznaczenie z zastąpieniem) wysyła przez
  tłumacza 18(0) (`0x004DC331..0x004DC350`) — rozesłane do wszystkich odznaczyłoby bohaterów innych graczy
  [K, WP-30c §2, §10 pkt 10]. Zbudowane w WP-31a (`HolderOf`, licznik `kept0=`; R3 dla kodów 13 / 18 / 22 / 32 / 33 z
  argumentem 0 — w widoku gracza i niczyich zostaje w tym widoku, w widoku świata jak wyżej). Uchwyt RHGame obozu na 18(0) i
  tak zdejmuje **wszystkie** panele wspólnej listy — to WP-60 (§5.8);
- po każdym `Reset` (kod 46, wczytanie, zapis `SAVE_POINT`) pozycja wskaźnika `+0x84` / `+0x8C` tłumaczy graczy i
  świata wraca do wartości sprzed niego — `Reset` wpisuje tam lokalną `[0x006C1300]` [Z, WP-10a: bez tego zapis
  zostawiał w tłumaczu świata pozycję wskaźnika gospodarza]. Każde nowe miejsce, które wykonuje zapis albo `Reset` z
  obiektem w `E+0x68`, musi to zachować.

Blok `Tick` `0x004C7633` (reakcja na koniec walki przy trzymanym przycisku) widzi w takcie `+0x1F = 0` tłumacza
świata i się nie wykonuje — to zmiana zachowania, nie rozjazd. [Z, WP-10a §4.3 pkt 2]: warunek jest wykrywany po
takcie dla gracza (zaznaczony walczył przed taktem, po nim nikt, `+0x1F` tłumacza gracza ≠ 0), a odtworzenie
(`0x004DE170(E, 1, 1, 1)` z tłumaczem gracza w `E+0x68`) działa za przełącznikiem `co tickblock replay`. Z kodu [K]:
bez bloku `E+0x88 = 0`, więc przy trzymanym przycisku po **wygranej** walce uchwyt przeciągania `0x004DDFB0` zaczyna
ramkę zaznaczania i puszczenie zapewne odznacza bohatera; z blokiem przeciąganie stoi, a `+0xAA = 1` połyka puszczenie.
Przypadek wygranej walki z trzymanym przyciskiem [N] (w tle nie dał się ustawić). Do WP-31a pominięty, **od WP-31a
odtwarzany domyślnie razem z F gracza** (pisze `E+0x88..0x8A`, dziś wspólne) — §12 domyślne 8.

Kat. 0 kod 39 to **Caps Lock** (`[kbd+0x16E]` = DIK `0x3A`), a `+0x17` = **wyświetlanie krwi** przy ciałach — przełącznik
czysto wizualny [Z, WP-10a §4.3 pkt 3]. Klawisz przełącza `+0x17` w tłumaczu gracza (rysowanie czyta żywy), natywne
#106 / #107 czytają w takcie `+0x17` tłumacza świata [K, WP-30a §5.2]. Zrobione (WP-10a): kod 39 idzie w ramce, po
wykonaniu świat, każdy gracz i żywy mają wartość przełączającego (R2) — jeden przełącznik dla świata, więc naciśnięcie
jednego gracza zmienia krew u wszystkich. Alternatywa: kod 39 jako LOKALNE (świat tylko ze skryptów i pliku) — §12
domyślne 12.

### 3.3 Droga polecenia

```
przebieg pętli na maszynie gracza L (żywy tłumacz = obiekt, który Run trzyma w ramce)
  wejście -> hak tłumacza 0x005460C0, wywołanie najwyższego poziomu z wejścia
      klasa LOKALNE  (kat. 0 kody 1-10, 19, 20, 23, 24, 35, 38, 40, 45; kat. 2 kody 41, 42) -> o_Translator(żywy) od razu
      klasa BLOKADA  (kat. 0 kody 21, 36, 37; u klienta kody 11, 12, 41, 42, 44)          -> porzuć
      klasa SESJA    (u gospodarza kat. 0: 11 -> polecenie sesji SAVE_POINT; 12, 41, 44 -> wykonane od razu
                      lokalnie, nigdy w ramce, kończą epokę -> SYNC; 42 -> do ramki gospodarza jako zdarzenie,
                      dozwolone tylko od niego)
      klasa SYMULACJA (reszta, w tym ruch wskaźnika - najwyżej jeden na ramkę)        ->
            1. zapisz do bufora ramki: skalary zdarzenia, pozycja wskaźnika (piksele klatki gry), blok widoku,
               pozycja świata (własne wywołanie ScreenToWorld)
            2. o_Translator(żywy) z ukrytą listą słuchaczy: tłumacz prowadzi tylko swój lokalny stan
               (ślad gestu, tryb kursora) - nic nie trafia do silnika ani RHGame
  hak RHEngine::Tick 0x004C6EF0 - próba taktu T  (potok w coop_tick.cpp)
      1. zamknij ramkę F = T + D: ustaw okno ramek, wyślij INPUT(F, closedAt = T, zdarzenia, rekordy sterujące
         gospodarza, hasze taktów wykonanych od poprzedniej ramki)                         (raz na takt)
      2. brak ramek T od któregoś gracza -> takt pominięty: zwróć [pGame+0x3550]
      3. faza poleceń (to też symulacja): nadpisania MotionSmooth oddane i lista rysowania od nowa (0x004D1D00, 300),
         blok kamery sesji (350), stan sporny kanoniczny (395), pola ulotne + skutek klatki (400 det);
         najpierw polecenia sesji gospodarza z jego ramki T (w kolejności dodania), potem gracze w kolejności
         rotowanej (pierwszy = (T mod n)-ty gracz epoki), zdarzenia gracza w kolejności nadania:
             kontekst "polecenie gracza p" -> o_Translator(tłumacz p, zdarzenie zbudowane od zera) -> zapisz widok p
      4. kontekst "takt": WIDOK TAKTU, pola ulotne kanoniczne, wspólny rand() odblokowany
      5. o_EngineTick   (w środku haki 0x005532A0 i 0x005546E0: czekanie na wątek drogi, prostokąt nieważny)
      6. po takcie: dokończ rozkazy kamery i cele z bloku kamery sesji do widoku lokalnego (600), uzgodnij blokady
         z listą zaznaczonych (650), migawka pól ulotnych (700),
         hasz taktu T (800), bariera (850, test), kontekst "żywe wejście"
```

**Wykonanie zdarzenia gracza p** (na każdej maszynie, także u nadawcy):
1. odłóż LOKALNE: kamera z polami pomocniczymi, kopia robocza F, wskaźniki tłumacza;
2. wstaw: tłumacz gracza p do `[0x006C0C4C]` i `E+0x68`, zaznaczenie(p), F(p) z `E+0x6C = 1`, blok widoku z
   polecenia (kamera, zoom, viewport); uzbrój nadpisanie `ScreenToWorld` pozycją świata z polecenia; przeliczenia
   moda zależne od lokalnej „lupy” (`Hook_ScreenToWorld`, `Hook_SwingRecognise`) w tym kontekście nie działają;
3. `o_Translator(tłumacz p, zdarzenie)` — tłumacz robi swoje przed rozesłaniem, rozsyła do obu słuchaczy, wysyła
   zdarzenia następcze. Uchwyty mogą od razu wykonać rozkazy i krok sekwencji (§2.13); zdarzenia, które przy tym
   wyśle logika, idą według reguły trasowania z §3.2. Ślad gestu i rozpoznanie `0x00547600` biegną na tłumaczu
   gracza p z blokiem widoku z polecenia (`WorldToScreen` bohatera), więc wynik jest ten sam wszędzie (nic nie
   trzeba liczyć przy nadaniu);
4. zapisz zaznaczenie(p) i F(p); przywróć LOKALNE. Polecenie zdalnego gracza nigdy nie zmienia
   lokalnej kamery. Dla własnych poleceń gracza lokalnego: jeśli uchwyt przesunął kamerę względem wartości
   wstawionej, a żywa kamera jest tam, gdzie była przy nadaniu — zmiana zostaje (centrowanie na postaci).
5. Po wykonaniu własnego polecenia tryb kursora i pola trybu żywego tłumacza są wyrównywane z tłumaczem gracza
   lokalnego, o ile w drodze nie ma nowszych jego zdarzeń.

**Zbudowane w WP-10a** [Z, `docs\coop\WP-10a.md` §2–§5] — droga wyżej działa w jednej instancji; różnice i
ograniczenia dla dalszych pakietów:
- kat. 0 i 1 wykonuje przy nadaniu żywy tłumacz z ukrytymi słuchaczami, **kat. 2 nie** — kod tłumacza dla 13 / 14 /
  21 / 22 sam pisze symulację (`0x0049D680` → `[pc+0x500]`, `[pc+0x604]`, `[pc+0x48A]`); tryb kursora żywego
  tłumacza wyrównuje się po wykonaniu (krok 5). Filtry nadawcy: kat. 1 przy `E+0x6C == 0` i przy blokadzie `+0x23` nie
  idzie w ramce;
- **kolejka lokalna** zamiast lockstepu: ramka zamykana na początku etapu 400 (nie w `kCloseFrame` 100 — próba taktu
  wstrzymana bramką niczego nie zamyka), pierścień 32, D = `[Coop] InputDelay` (1..15) — WP-21a to zastępuje;
- „trzymany” lewy / prawy (0x40 / 0x80) gra wysyła w **każdym** przebiegu z wciśniętym przyciskiem; sklejane są tylko
  powtórzenia w ramce — przy trzymaniu jedno polecenie na takt (~1,35 KB/s na gracza). Pominąć ich całkiem nie wolno
  bez sprawdzenia uchwytu przeciągania `0x004DDFB0` (WP-21c / WP-33a);
- tłumacz świata stoi w parze od końca etapu 400 do części „po” etapu 990 (widzą go etap 500 i części „po” 600–900);
- `PostInitialize` rozpoznawany po adresie powrotu `0x00510079`, wczytanie — po klasie INTERNAL; od WP-13 są konteksty
  `Load` / `PostInit` (haki `coop_sync`), a rozpoznanie `FromPostInitialize` w `coop_cmd` jest martwe — do usunięcia
  (WP-INT);
- słuchacze silnika i RHGame tylko obserwowani (liczniki, skrót w dzienniku); pomijania uchwytów wyglądu cudzego
  gracza nie ma (WP-31b);
- gałąź HD (punkty fasady `OnScreenToWorld` / `OnSwingRecognised` zamiast własnych haków) nieuruchomiona [N];
- komentarz w `coop.h` przy `ClaimDialog` mówi „coop_modal (WP-40)” — właścicielem jest `coop_cmd` (poprawka WP-INT).

**Okno otwarte w fazie symulacji** (seria s2 sondy [Z]; mechanizm [K, WP-30b §1]): okna z logiki (rozmowa, tekst,
„Debrief”) otwierają się głównie **w takcie**, a także w poleceniu, przy wczytywaniu i w `PostInitialize`; ich pętla
czyta klawiaturę przez tłumacz, rysuje tło z krokiem kamery `0x004CDFC0` i losuje (§2.15). Gdyby kontekst fazy
zostawał w środku: klawisze trafiałyby do haka `0x005460C0` jako wejście najwyższego poziomu w kontekście „takt”, tło
rysowałoby kanoniczną kamerą, krok kamery kroczyłby **blokiem kamery sesji** i mógłby skończyć rozkaz z `[E+0x45AC]`
po tylu klatkach, ile trwała rozmowa — różnie na każdej maszynie — a `rand()` okna zużywałby wspólny generator.
Dlatego `Coop::OnDialog(dlg, entering)` (punkt w `Hook_DialogLoop`, właściciel `coop_cmd`, WP-10a) **w każdej fazie
symulacji** przy wejściu do pętli odkłada jej kontekst (tłumacz świata albo gracza w `[0x006C0C4C]` / `E+0x68`,
zaznaczenie, F, blok kamery sesji, wspólny generator) i wstawia żywy (kontekst `Live`), a przy wyjściu — odwrotnie.
Zapora RNG wybiera generator według `Coop::Context()`, więc pętla okna losuje lokalnie; blok kamery sesji (WP-11c) i
F (WP-31a) dokładają swoją część przez wywołanie zwrotne `coop_cmd`. Wyniku te okna nie mają, więc „każdy zamyka
swoje” jest poprawne: takt stoi u danego gracza, reszta czeka najwyżej D taktów. Wynik do logiki oddaje tylko okno
potwierdzenia (kod 41 / 42 / 44, §5.5); `MODAL_RESULT` zostaje w protokole jako rezerwa na przypadki z A3.2.
**Obserwatorzy pętli okna** (`Cmd::AddDialogObserver`, zbudowane w M1): `det` (pola ulotne fazy na bok i z powrotem +
skutek klatki), `trap` (test), `view` (lista rysowania od nowa po oknie), `cam` (blok sesji na bok, widok lokalny z
celami ustawionymi dotąd w fazie), `barrier` (liczy okna), `contest` (stan sporny od nowa po oknie) — przy wejściu w
kolejności rejestracji, przy wyjściu odwrotnie. Tablica ma **16 miejsc** (G0; przy 4 obserwatorzy `barrier` i
`contest` nie byli rejestrowani — `AddDialogObserver` zwracał po cichu `false`). Pierwsza klatka tła okna idzie przed
`OnDialog` (§2.18) — §10 R22. W N4 okna w takcie, w N2 okno odprawy w `PostInitialize` — pętle w `Live` [Z].

**Kontekst liczony przy nadaniu bez wykonania:** pozycja świata — wywołanie `0x004DEE70` przez łańcuch haków moda
(z „lupą”); pozycja wskaźnika — w pikselach klatki gry (po `ViewZoom::ScreenToFrame`), nie ekranu. **Elementu pod
kursorem nie wysyłamy**: kliknięcia nie czytają stanu najechania, tylko liczą trafienie od nowa z listy rysowania,
zaznaczenia i `[tr+0x20]` (WP-30a Q2). Dlatego lista rysowania jest budowana na początku fazy poleceń
(`0x004D1D00(E)`, `thiscall` bez argumentów) — z prawdziwych pozycji, tak samo na każdej maszynie; w oryginale
powstaje tylko w rysowaniu i po takcie bez klatki może zawierać element już usunięty. Zbudowane w WP-11b (etap 300,
`coop_view`; test celowany: bez niej klik w takcie 136 `n1s` przy pustej liście u odbiorcy rozjeżdża się). Test
trafienia co do piksela i ramka zaznaczania czytają stan sporny sprite'ów (§2.18) — liczony kanonicznie w etapie 395
(WP-12b). Cel pod kursorem liczy więc gra przy wykonaniu wyłącznie ze stanu symulacji.

**Klasy zdarzeń** [K, WP-30a §5; tabele tłumacza: kat. 2 przed rozesłaniem `0x00546F88` / `0x00546F50`, **kat. 0
przed `0x00546FF8` / `0x00546FA4`**, kat. 2 po `0x00547034` / `0x00547020`, kat. 0 po `0x00547058` / `0x00547044`]:
- **SYMULACJA** (idą w ramce): kat. 1 podtypy 1, 2, 3; kat. 0 kody 13–18, 26, 27, 39; kat. 2 kody 1, 3, 4, 5, 9,
  10, 13, 14, 18, 21, 22, 35–39;
- **LOKALNE** (żywy tłumacz, nic w ramce): kat. 0 kody 1–10, 19, 20, 23, 24, 35, 38, 40, 45; kat. 2 kody 41, 42.
  Kod 40 (minimalizacja) pociąga w tłumaczu kod 46 — reset dotyczy wtedy tylko żywego tłumacza;
- **sesja, tylko gospodarz**: kat. 0 kod 42 (koniec misji; w ramce gospodarza jako zdarzenie; od klienta — błąd
  protokołu) oraz 11, 12, 41, 44, które **nie płyną nigdy**: u klienta 12 wczytałby **jego** szybki zapis (slot według
  `[tr+0x14]`) albo pokazał pytanie, a 11 zapisałby pliki [K, WP-30b §2.1] — dlatego u gospodarza hak tłumacza zamienia
  11 na `SAVE_POINT` [Z, WP-10a: szybki zapis F1 → `SAVE_POINT` w takcie T+D, zapis tłumaczem świata], a 12 wykonuje
  od razu lokalnie (wczytanie kończy epokę → SYNC, §3.5 pkt 1a); **41 ustawia w słuchaczu RHGame stan 4** (klient sam
  zbudowałby misję i zapisał własny `Restart`), a **41 przy `[pGame+0x57]` i 44 otwierają modalną mapę kampanii** u
  każdego, kto je wykona [K, WP-30c §3, §4] — gospodarz wykonuje je od razu lokalnie i kończy epokę SYNC-iem (41 →
  `Restart` nowej misji, §5.2; mapa → zapis obozu na żądanie, §5.8); u klienta wszystkie cztery to BLOKADA; z sieci —
  błąd protokołu. WP-10a wkłada dziś 41 / 44 do ramki gospodarza — zmiana klasy w WP-41a;
- **BLOKADA**: kat. 0 kod 21; **kody 36 i 37** — konsola deweloperska, której polecenia zmieniają symulację wprost
  (oszustwa w testach tylko przez `co cheat`);
- wszystko inne (kat. 0 28–34, 46; kat. 2 6–8, 11, 12, 15–17, 19, 20, 23, 25–33, 40) powstaje wyłącznie wewnątrz
  gry: z poziomu zerowego wejścia nie przychodzi, a odebrane z sieci jest błędem protokołu (§3.7).

Klasyfikuje się po kodzie, nie po źródle: z rysowania przychodzą na poziomie zerowym kat. 0 kody 5 / 6 (krok
kamery), 7–10 (`Update`, mod), 27 (najechanie) i kat. 2 kody 41 / 42. Kod z poziomu zerowego, którego nie ma na
żadnej liście, jest odrzucany przy nadaniu z wpisem w logu; tak samo zdarzenie kat. 2 z argumentem innym niż 0 albo
bohater drużyny.

**Polecenia spoza tłumacza** (drogi HUD z §2.16, obóz z §2.14): przechwycone w kodzie HUD w kontekście żywym, idą w
ramce jako własne rodzaje poleceń i wykonują się w fazie poleceń tym samym wywołaniem gry na każdej maszynie —
`HUD_HERO_STATE(pc)` i `HUD_PANEL_ACTION(tryb, bohater-cel)` w misji (WP-32, z regułą blokad: działa bohater
trzymany przez p), `CAMP_ACTION(id, argumenty)` w obozie (WP-61; dziś jedno id — `SEND` z ikony `+0x21E4`, dozwolone
każdemu, wykonywane w kontekście polecenia p, bo skrypt czyta zaznaczenie i losuje, §5.8). Format rodzaju jest w
`coop_proto_cmd.h` od WP-10a ✔ (dodatek B), żeby nie zmieniał się później.

**Obiekty tłumacza — warunki** [K, WP-30a §1.8; uruchomienie [Z, WP-10a §4.3 pkt 1]: przy każdym `RHGame` dwa
obiekty (świat, gracz 0), tablice śladu gestu `+0x50` / `+0x54` równe żywemu, gesty rozpoznane na tłumaczu gracza,
zwolnienie po porażce misji i nowe obiekty po ponownym wejściu bez błędów; kopiowane sześć bajtów z pliku w pierwszym
etapie poleceń poziomu]:
1. tworzyć po konstruktorze `RHGame` (`0x0050B640`): pamięć z `0x006428B5`, **wyzerowana**, potem `0x00545BD0`;
   słuchaczy skopiować z żywego (kolejność: silnik, RHGame). Konstruktor blokuje powierzchnię obrazu — tylko z
   wątku gry, poza rysowaniem klatki;
2. zwalniać na wejściu destruktora `RHGame` (`0x0050A020`): wyczyścić własnym obiektom wektor słuchaczy i wołać
   `0x00545ED0(obj, 1)` z zachowaniem i przywróceniem `[0x006C0C4C]` (destruktor go zeruje). Nowy poziom = nowe
   obiekty;
3. poza fazami co-op w `[0x006C0C4C]` i `E+0x68` stoi zawsze żywy obiekt;
4. zapis gry i hasz pełny — ze znanym obiektem w `E+0x68` (§3.5, §4.3);
5. ukrycie słuchaczy = `[tr+0xC] = [tr+8]` na czas wywołania (pętla rozsyłania czyta koniec po każdym słuchaczu).

**Plan B, gdyby osobne obiekty tłumacza zawiodły w działającej grze** (w jednej instancji działają — WP-10a; zostaje
na wypadek kłopotów w dwóch instancjach, WP-31a):
przechwytywanie u słuchacza silnika jak w sondzie, bajty tłumacza `+0x14..+0x2B`, `+0x84..+0xAB` w poleceniu, wynik
gestu liczony przy nadaniu — `0x00547600` jest czystą funkcją śladu, ale wynik zależałby od pozycji bohatera sprzed
D taktów (WP-30a Q16); ze znanymi ograniczeniami (zdarzenia następcze tłumacza liczone ze stanu sprzed wykonania).

### 3.4 Bramka taktu i tempo
- Ramka gracza dla taktu `T + D` jest zamykana przy pierwszej próbie taktu `T` (kolejne próby niczego nie zamykają).
  Ramki `0..D0−1` epoki są puste u wszystkich i **nie są wysyłane** — pierwsza wysłana ramka ma numer D0, takty
  `0..D0−1` ruszają od razu. Takt `T` rusza, gdy są ramki `T` od wszystkich graczy epoki [K, WP-20 §2.1].
- Limit ramki: najwyżej 64 zdarzenia (każde z bajtem długości, ≤ 128 B), 32 hasze, 8 rekordów sterujących gospodarza;
  ruch wskaźnika — jeden na ramkę (ostatnia pozycja), powtórzenia „przycisk trzymany” sklejane w `coop_cmd`;
  przepełnienie → odrzut najstarszych powtórzeń u nadawcy i wpis w logu.
- **Okno numerów ramek** (`Net::SetFrameWindow(Lockstep::Window())`, sprawdza transport — WP-02, WP-20 §2.6): w epoce
  **`[następny takt T, ramki zamknięte + 15]`** (15 = największe D); w stanie ustalonym górna granica to `T + D + 16`.
  To dokładnie najdalsza ramka, jaką może wysłać poprawny gracz przy dowolnym D ≤ 15, więc warunek „span ≥ 2·D +
  zapas” z WP-02 wynika z rachunku. Poza oknem albo przy nowszej epoce — zerwanie łącza; starsza epoka — po cichu
  odrzucona; ramka poniżej okna przy `Poll` (duplikat, spóźnienie) — zerwanie. Okno ustawia **każda maszyna, także
  każdy klient** (`INPUT` przekazany przez gospodarza jest sprawdzany u odbiorcy przy `Poll`; bez okna klient zrywa
  łącze, `WindowClosed`), **przed każdym wysłaniem** tego, co zamknęła próba taktu, po `Complete`, po
  `BeginEpoch` / `EndEpoch`. **Poza epoką okno jest zaparkowane** (epoka „ostatnia + 0x7FFF”, zakres 0..0 — każda
  realna epoka jest dla transportu starsza, więc `INPUT` znika po cichu): przed `Join`, przy `LinkLost`, w czasie
  SYNC i dla gracza wyłączonego z epoki (PARK).
- Takt pominięty: hak zwraca bieżące `[pGame+0x3550]`; licznik `[E+0x4A94]` stoi, więc `Hook_RenderFrame` traktuje
  ramkę jak klatkę bez taktu (bez drżenia kursora, liczników HUD, licznika komunikatu).
- **Bramka wczytania** (etap 250, `coop_sync`, WP-13 ✔): po wczytaniu takt czeka, dopóki `PostInitialize` jest przed
  nami (`[0x006C0691] && [pGame+0x58] == 0`), a przy `co load … hold` — do `co go` / `Sync::Go()`; w sesji trzyma takt
  0 do `SYNC_GO` (WP-21a / WP-22). Takt bez klatki (nadrabianie, `CatchUp`) nie psuje pól ulotnych ani stanu spornego —
  oba są liczone przed każdą fazą poleceń jak po jednej klatce (§2.18) [K; przy prawdziwym nadrabianiu — N, WP-21a].
- Pacer pyta `Coop::PacerHint()` (= `Lockstep::Hint()` 1:1): `Normal`; `RetrySoon` (takt pominięty — najwyżej jedno
  odświeżenie czekania); `CatchUp` (następny takt gotowy, a inny gracz jest ≥ 2 takty z przodu według `closedAt` jego
  najnowszej ramki — bez czekania i klatek pośrednich).
- Tempo wyznacza najwolniejsza maszyna; wstrzymanie pętli u jednego gracza zatrzymuje resztę po najwyżej D taktach
  [Z, WP-20 L3: ≤ D + 1].
- **Dobór D**: `[Coop] InputDelay` (domyślnie 3) to D na start epoki. D = 3 wystarcza na LAN i dla 2 graczy (ramka
  idzie jeden odcinek: przy 80 ± 30 ms czekało 0,6 % taktów). Przy 3–4 graczach ramki klientów idą **dwa odcinki**
  (klient → gospodarz → klient): przy 80 ± 30 ms na odcinek D = 3 daje 47–59 % taktów czekających i 17–18 taktów/s,
  D = 6 — < 1 % i 23,7/s [Z, WP-20 L2]. Gospodarz dobiera więc D z pomiaru: **D = ⌈(najgorsze RTT klientów +
  2 · drganie) / 40 ms⌉ + 1** (RTT z `Net::GetPeerStats`, drganie z jego zmienności) i zmienia je w trakcie epoki
  rekordem `SET_DELAY` (zmiana działa w tym samym takcie u wszystkich, bez zastoju; D 0..15). **Zbudowane w WP-21c**
  (`AutoDelay`, gospodarz raz na sekundę w epoce): ostatnie 8 próbek RTT na klienta, RTT = mediana, drganie = średnie
  odchylenie od mediany bez największej próbki, D = ⌈(RTT + 2 · drganie) / takt⌉ + 1 w granicach D0..15; podniesienie od
  razu, obniżenie po 10 s niższej wartości; ręczne `co ls delay` wyłącza regułę (`co ls autodelay on|off`), stan w `co net`
  (`autoD=`). A2.2 ✔ przy 80 ± 30 ms; [N] reguła na prawdziwym łączu — G2.
- **Zbudowane (WP-21a / WP-21b)**: etapy 100 (zamknięcie ramki), 200 (bramka), 260 (start epoki po bramce wczytania 250;
  z siecią trzyma takt 0 do `SYNC_GO`), 900 (`Complete`, zgłoszenia, podpowiedź tempa), przebieg 680 (nadrabianie —
  3 530 taktów bez klatki z `core` równym, R23 bez planu B), puls 100 (`Net::Poll` co 1 ms) i 200; hasz w `INPUT` — lekki
  każdego taktu, co N = 25 taktów (wszędzie to samo N) z `core`; `InputDelay` przycięte do 1..15. Wirtualny partner
  (`SHERWOODFIX_COOP_PEER=echo|ref:…`, `co ls …`) zostaje narzędziem testowym.
- Kat. 0 kod 21 (takt 400 ms) jest w co-op zablokowany; kod 23 (zrzuty klatek przy flagach deweloperskich) i kod 40
  (minimalizacja okna) są lokalne.
- Tryb przyspieszony do testów: `SHERWOODFIX_TICKMS=N` (1..1000 ms; tylko `SHERWOODFIX_TEST=1` i włączony co-op;
  `Coop::TickMs()`, przy ≠ 40 klatki pośrednie wyłączone; 10 ms → 89–100 taktów/s [Z, WP-00]); werdykty dopiero z
  synchronizacją wątku drogi (WP-10b). Przełącznik `SHERWOODFIX_NOPRESENT` pomija `Present` i w zamian woła
  `ID3D11DeviceContext::Flush()` (rysowanie zostaje; bez `Flush` zbiór roboczy rósł do 2,9 GB, a tempo spadało do
  1–3 taktów/s [Z, WP-01a]) — bo zablokowany ekran dławi prezentację ukrytego okna do ~4 kl./s ([N] sam zysk przy
  zablokowanym ekranie; w konfiguracji gracza pierwsze ~15 s idzie wolniej). Natywnego `[E+0xD1]` nie używamy
  (zmienia zachowanie rozkazów).

### 3.5 Epoka i SYNC
Epoka = odcinek od wspólnego wczytania; takty od zera, **stały zbiór graczy** (maska, gospodarz zawsze w środku) i
stałe D0 na start (`Lockstep::BeginEpoch` — gospodarz przed wysłaniem `SYNC_GO`, klient przy jego odbiorze, przed
następnym `Poll`; D0 = D z końca poprzedniej epoki). Reguła: **każda maszyna zaczyna epokę ze stanu „po wczytaniu
pliku P”** — nigdy z żywego stanu. **Skład graczy zmienia się tylko przez SYNC** [K, WP-20 §2.6]: dołączenie, powrót
i odejście to nowa epoka ze stanu gospodarza (usuwanie gracza w środku epoki ścigałoby się z przekazywaniem ramek w
wątku sieci gospodarza — klient mógłby już wykonać ramkę, której gospodarz nie uwzględnił). **Zanim wyjdzie pierwsza
ramka nowej epoki, każdy połączony gracz dostaje SYNC (członek) albo PARK (wyłączony z epoki)** — inaczej przez relay
dostałby ramki „z przyszłości” i `coop_net` zerwałby jego łącze. Wejście lokalne poza epoką (w czasie SYNC) przepada.
1. Źródło P u gospodarza: (a) plik, który gospodarz właśnie sam wczytał (hak `0x00511340`, odczyt) — wtedy jego
   własne wczytanie jest „tym” wczytaniem; (b) świeży `Restart` po starcie misji — gospodarz dostaje stan 7 z tym
   plikiem; (c) zapis na żądanie (`0x00511340(poziom, CoopSync, 1)`, gdy `0x004C7C90` pozwala) przy resync,
   dołączeniu, wejściu do obozu (obóz nie pisze `Restart`) i po zamknięciu mapy kampanii w obozie (§5.8) — gospodarz
   wczytuje go w miejscu. Każdy zapis gospodarza w trwającej epoce jest
   poleceniem sesji `SAVE_POINT` (§5.5), wykonywanym z tłumaczem świata w `E+0x68` — WP-13 ✔: `Sync::SavePoint` woła
   zapis wprost, **bez bramki `0x004C7C90`** (jej pola animacji zoomu i wskaźniki powierzchni `+0x4788` / `+0x478C`
   dostają na czas zapisu „brak animacji”), licznik `[0x006C0BCC]` przywracany; bramkę pyta tylko gospodarz, wybierając
   takt polecenia. Zapisy gry poza `SAVE_POINT` (`Restart` na starcie `Run`, menu pauzy, „Sherwood”, „Continue” przy
   wyjściu) idą dziś jak w grze, z żywym tłumaczem — w sesji WP-41a / WP-60.
2. `SYNC_BEGIN(epoka, id poziomu, rozmiar, CRC)` + plik przesyłem transportu (`Net::SendFile`: `FILE_*`, rodzaj z
   magią `GSHR`, ≤ 8 MB, kawałki ≤ 32 752 B, CRC-32; epoka i id poziomu w `tag0` / `tag1`; odbiorca dostaje plik w
   pamięci i sam zapisuje go pod własną nazwą — `SaveBuffer`, WP-02). Bramka zamknięta u wszystkich, okno ramek
   zaparkowane.
3. Odbiorca sprawdza nagłówek (`GSHR`, wersja `0x30`, znany id poziomu, rozmiar ≤ 8 MB), zapisuje plik jako
   `CoopSync` w swoim katalogu zapisów co-op (`Data\Savegame_coop`, nie `Restart` — `Run` nadpisuje `Restart` na
   starcie, §2.1), buduje `RHSaveGame` funkcjami gry i wczytuje: w misji stan 7, z menu głównego wynik menu 3; otwarte
   okna zamyka `0x0053BBE0`. **Zbudowane w WP-13** (`Sync::RequestLoad(slot, hold)`, polecenie `co load NAME [hold]`):
   w poziomie — na końcu przebiegu pętli `[pGame+0x3554]` = slot, `[pGame+0x3550] = 7`; w menu głównym — wynik menu
   wstrzyknięty z pulsu 300 (§2.2). Wczytanie **innego poziomu z wnętrza poziomu** raz się wysypało (HE → SA, 1 z 7;
   §10 R20) — A2.6 ✔ w WP-22: 75 zmian poziomu (19 × HE → SA) bez awarii, przyczyna nieustalona; droga przez menu główne
   nic by nie dała (też `~RHGame` z tą samą rozbiórką), więc jej nie ma.
4. Na wejściu do wczytania: `holdrand` z CRC pliku, kontekst „wczytywanie” (wspólny RNG odblokowany, tłumacz świata
   z kompletem słuchaczy — wczytanie rozsyła kody 28 / 29 / 46, §2.2; wejście i wyjście przez
   `Det::PhaseEnter / PhaseLeave` z WP-10b). Przy **nowym `RHGame`** (stan 7 z `WinMain` — każdy poziom, nie tylko
   obóz) faza obejmuje także `Initialize` skryptu przed odczytem (`0x0050F855` → hak `0x004C3740`, losuje), a w obozie
   wiadomość 1001 po nim (`0x0050FD58` → hak `0x00578D80` z filtrem powrotu `0x0050FD5D`, 0 losowań) [Z, WP-13 §2.2,
   §4.5]; czy rozkazy z `Initialize` przeżywają odczyt — [N] → WP-60 (ziarno z pliku, więc są te same wszędzie). Po
   wczytaniu: czekanie na wątek drogi (hak `0x005546E0`, §2.11); tłumacze graczy i żywy dostają te same sześć bajtów z
   pliku co tłumacz świata (`+0x1A`, `+0x28`, `+0x2A`, `+0xA2`, `+0x17`, `+0x23`; WP-13 ✔), a ich `+0x84` i pola F —
   wartości kanoniczne; kamera sesji z bajtów pliku (§4.2), `View::RebuildDrawList`, `Det::VolatileSnapshot`.
5. **`PostInitialize`**: gdy plik ma `[pGame+0x58] == 0` (każdy `Restart`), gra po pierwszym rysowaniu woła
   funkcję skryptu poziomu (§2.1). Hak `0x00404570` wykonuje ją w kontekście `PostInit` (tłumacz świata, wspólny RNG,
   słowo x87, `Cam::PhaseEnter / PhaseLeave`) — zawsze przed taktem 0 (bramka, etap 250, WP-13 ✔). Okno, które skrypt
   otworzy w `PostInitialize` (rozmowa, tekst — z danych poziomu; odprawa F2), ma pętlę w kontekście żywym (§3.3).
   Rozkazy kamery skryptu w `PostInitialize` (przelot, #33 w Emb01 / Emb03–06 / EmbTut, S01, S03, S05) [N] — brak
   zestawu z takim startem (WP-22).
6. Hasz **pełny** H0 — liczony po kroku 5, a gdy `PostInitialize` nie ma się wykonać, od razu po wczytaniu, przed taktem
   0 — `Hash::DeepLoad()`: hasz pełny z wyciętym `S+0x184` sprite'ów (bieżąca klatka animacji; takt 0 ustawia ją od
   nowa, zanim ktokolwiek ją przeczyta — bez maski H0 „w miejscu” i „z nowym `RHGame`” różniły się) [Z, G0 §4].
   → `SYNC_READY`. **Gospodarz porównuje `core` i kamerę sesji H0; `total` tylko do diagnozy** (zawiera stan sporny,
   który zmieniają klatki narysowane przed H0). Różnica = błąd wczytania (zrzuty, jedno ponowienie, potem przerwanie z
   komunikatem). [Z, G0]: gospodarz w miejscu ↔ klient z menu ↔ inny profil z polami wstawionymi ↔ 10 wczytań z
   rzędu — `core` i kamera H0 identyczne.
7. `SYNC_GO(epoka, maska graczy, ziarno, D0, tabela blokad, pola profilu)`: `holdrand = ziarno`, generator dźwięku
   od nowa, pola ulotne kanoniczne, blokady: przy resync z tabeli gospodarza (bez bohaterów gracza, który odszedł),
   przy starcie poziomu puste (zaznaczenie z pliku staje się „niczyje”, §5.3). **Pola profilu gospodarza, które
   sterują symulacją** — trudność `[profil+0x1C]`, `+0x53` (§2.17; `+0x51` steruje tylko wyglądem i po WP-12 wypada z
   `SYNC_GO`) — klient wstawia do swojego profilu w pamięci przed wczytaniem SYNC (`Sync::InsertProfile`, WP-13 ✔) na
   czas sesji, przy końcu sesji wartości wracają (`RestoreProfile`). Gdy gra w trakcie sesji zapisze `Profiles`
   (`0x0055E160`: szybki zapis gry, kopia na „Continue”), wstawione wartości trafią do `Profiles` folderu co-op (nigdy
   gracza) — przywracanie wokół `0x0055E160` w WP-22. Zmiana tych opcji w menu u klienta jest w sesji zablokowana, u
   gospodarza w trakcie epoki wymusza SYNC (WP-41a / WP-41b). Alternatywa — twardy warunek w `HELLO` (§12, domyślne 13).
   **Kamera, zoom i stan „lupy” lokalne**: przy wczytaniu w miejscu kamera lokalna wraca tam, gdzie gracz ją miał
   (`Cam::BeforeLoad / AfterLoad`, WP-11c ✔), **zoom i stan „lupy” jeszcze nie wracają** (prośba o zoom zaraz po
   wczytaniu psuła indeks kroku `+0x4898` — WP-11c §7 pkt 3) — WP-22; przy nowym poziomie ustawione lokalnie
   (`ViewZoom::PrepareLevel`) — plik niesie kamerę gospodarza (§2.2), kamera sesji idzie z bajtów pliku (§4.2).
8. SYNC nie zmienia profilu: hak `0x0050F1A0` pomija kopię na „Continue” dla plików modułu (`co load`, `co save`,
   `CoopSync`; WP-13 ✔), napis „gra wczytana” jest zastąpiony napisem nakładki (WP-50).

**SYNC — stan po M2–M4 (zbudowane; WP-22, WP-LAN-1/2/3, WP-41, WP-43)** [K + Z]. Kroki 1–8 działają tak, z tymi ustaleniami:
- **Gospodarz**: epoka zaczyna się zawsze od wczytania, z którego żadna epoka jeszcze nie ruszyła. Etap 260 przy
  przytrzymanym takcie 0: bez klientów z `WELCOME` — epoka sam (w sesji z `AutoSession` / F10 pierwsza epoka **czeka na
  gracza**, `SetHoldForPlayer`); inaczej `SYNC_BEGIN(id, powód, poziom, rozmiar, CRC, pola profilu +0x1C / +0x53)` + plik
  ostatniego wczytania do każdego klienta z `WELCOME`. Klient z równym H0 → członek; inny H0 albo uszkodzony plik →
  `SYNC_ABORT` i jedno ponowienie (nowe id), potem bez niego; porażka po stronie klienta (`RS_STORE` / `RS_LOAD` / `RS_H0`) —
  `SYNC_ABORT` od razu, bez ponowienia; brak odpowiedzi 90 s (liczone od gotowości gospodarza, nie płynie przy `STATUS`
  „czyta okno”) albo utrata łącza → bez niego, `PARK`. Własna porażka H0 gospodarza — każdy klient dostaje `SYNC_ABORT`
  powodu 4 i `PARK`, gospodarz gra sam (nigdy zamrożony takt 0). Potem `BeginEpoch` (maska, D0 = D z końca poprzedniej),
  `SYNC_GO` (ziarno = wspólny `holdrand` gospodarza, pola profilu, tabela blokad, id).
- **Wyzwalacze**: własne wczytanie gospodarza (gra, `co load`, w miejscu i z nowym `RHGame`); `WELCOME` gracza (nowy albo
  powracający) w trakcie poziomu; rozjazd (§4.3); poziom bez wczytania (misja wybrana w obozie, następny poziom po końcu
  misji) i wyjście / utrata gracza (WP-43) — `AskResync`; `co resync`. **Resync** = `SavePoint("CoopSync")` na końcu
  przebiegu pętli (tłumacz świata, bez bramki zoomu) i wczytanie w miejscu — stan gospodarza to też „po wczytaniu P”.
- **Klient**: `SYNC_BEGIN` kończy jego epokę; plik sprawdzany (rodzaj, id, rozmiar, CRC, magia `GSHR` 0x30, poziom =
  nagłówek), zapis jako `CoopSync` **wyłącznie w `[Coop] SaveRoot`**, pola profilu wstawione przed wczytaniem, wczytanie
  stanem 7 albo z menu głównego bez kliknięcia; po bramce 250 `SYNC_READY` z H0 raz na SYNC (status `RS_H0` / `RS_LOAD`
  przy porażce — także z pulsu sieci); `SYNC_GO` sprawdzony (id, wczytanie, H0, maska, D0).
- **Start misji (WP-41)**: SYNC **przed `PostInitialize`** — przy wczytaniu z `PostInitialize` plik idzie do klientów od
  razu, zanim gospodarz uruchomi skrypt; przy poziomie bez wczytania `PostInitialize` czeka (hak cofa `[pGame+0x58]` na 0),
  sesja robi `CoopSync` z `+0x58 = 0` i wczytanie w miejscu. Klient sam wykonuje `PostInitialize` — obaj widzą tekst
  startu; H0 u każdego po zamknięciu własnych okien, **takt 0 rusza, gdy zamknęli wszyscy**.
- **Kamera i zoom (WP-22)**: wczytanie w miejscu — zoom gracza (`E+0x475C`) wraca przed kamerą, indeks `E+0x4898` jego;
  przy animacji zoomu w chwili wczytania zostaje zoom z pliku; nowy poziom — kamera i zoom z pliku. „Lupa” HD po
  wczytaniu w miejscu [N] (laboratorium jej nie ma). `Profiles` z wstawionymi polami: hak `0x0055E160` zapisuje własne pola
  i wstawione przywraca po zapisie.
- **Folder roboczy (WP-LAN-2)**: archiwum haszu pełnego i `coop_sync.txt` idą do `Coop::WorkDir()` = `<gra>\coop\`
  (awaryjnie `%TEMP%\SherwoodCoop\`), nigdy do `tools\` (który ma tylko laboratorium — na laptopie brak folderu dawał „H0
  NOT taken” i 90 s ciszy). `Coop::TestDir()` = `tools\out\harness\` tylko w trybie testowym.
- Napis „CO-OP: SYNC NIEUDANY - powód” na obu ekranach; liczby [Z]: SYNC w miejscu 0,2–0,43 s, z przeładowaniem poziomu
  0,7–1,9 s, ≥ 20 z rzędu bez błędu (A2.4).
- Otwarte [N]: `PARK` z trzema graczami; klient w oknie / menu w chwili SYNC-u (menu Esc zamyka moduł — WP-40; inne okna
  bez próby); przelot kamery skryptu w `PostInitialize` (brak zestawu Emb01 / S01 / S03 / S05).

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
- **Topologia do 4 graczy**: gwiazda. Gospodarz przyjmuje do trzech połączeń (miejsca 1..3), numeruje graczy i
  przekazuje ramki `INPUT` każdego klienta pozostałym; numer gracza w ramce nadaje gospodarz (od klienta liczy się
  połączenie, nie pole) — w transporcie: flagi typu `kNetStamp` (gospodarz wpisuje numer pod `stampOffset`) i
  `kNetRelay` (gospodarz sam przekazuje dalej) [K, WP-02]. Hasze idą w `INPUT`, więc porównuje je każda maszyna — klient także
  hasze innych klientów (WP-20). D musi pokryć drogę klient → gospodarz → klient (§3.4, dobór D).
- **`Coop::Net`** (`coop_net.h`, WP-02 ✔) — jedyne pliki z Winsockiem i BCrypt. Jeden obiekt = jeden wątek sieci,
  który ma wszystkie gniazda; wątek gry rozmawia z nim tylko przez kolejki pod jednym muteksem: `Host` / `Join`
  (wracają od razu), `Poll` (zdarzenia: komunikat, plik, gracz dołączył / utracony / wrócił, nasłuch, `Fatal`),
  `Send` (gospodarz: miejsce albo `kNetAll`; zwraca `QueueFull` zamiast czekać — 8192 komunikaty / 4 MB na gracza;
  odbiorca, który nie czyta, zrywa nadawcę `Overflow`), `SendFile`, `SetFrameWindow`, `SetTypeRules` /
  `SetFileRules` (typy aplikacji ≥ 0x20: kierunek, długości, flagi), `SetAccepting`, `DropPeer`, `ResetAttemptLimits`,
  `GetStats` / `GetPeerStats` (RTT), `Shutdown(flushMs)` (to, co w kolejce, wychodzi przed `BYE`); dla testów
  `SetSimLag`, `DebugKillLink`, `DebugStall`, `DebugSendRaw`. `Send()` trafia tylko w połączenie, którego dołączenie
  wątek gry już odebrał. [Z] najdłuższe wywołanie przy 100 000 komunikatów: `Send` 0,28 ms, `Poll` 0,08 ms; PBKDF2
  129–138 ms — w wątku sieci, raz na sesję u gospodarza. `ws2_32.dll` i `bcrypt.dll` przez `/DELAYLOAD`; Winsock
  rusza dopiero w `Host()` / `Join()`.
- **`Net` nigdy nie jest obiektem statycznym w DLL**: destruktor przy `DLL_PROCESS_DETACH` czekałby na wątek pod
  blokadą ładowarki. Wskaźnik tworzony na `co host` / `co join` (potem z panelu), `Shutdown()` przy wyjściu z gry —
  nie z `DllMain` (WP-21b). To samo dla obiektu `Lockstep` (wskaźnik tworzony z sesją, tylko wątek gry).
- **Puls**: `PING` co 1 s, 5 s ciszy → `Timeout` (wykrywa półotwarte łącza). **Powrót**: żeton 16 B na miejsce z
  `AUTH_OK`; miejsce czeka 120 s, klient ponawia po ≤ 250 ms, potem co 2 s; nowe połączenie z dobrym żetonem zastępuje
  półotwarte stare (`BYE(Replaced)`). Transport niczego nie odtwarza — ciągłość stanu to SYNC. Ostateczne dla
  klienta: `Leaving`, `Kicked`, `Replaced`; błąd protokołu i przepełnienie — nie (klient wraca, sesja robi resync).
  **Powrót po restarcie procesu klienta (WP-43 ✔)**: klient po każdym `Joined` / `LinkRestored` zapisuje bilet
  `<SaveRoot>\coop_return.bin` (48 B: miejsce, żeton, skrót adresu i port gospodarza, czas, CRC-32); nowy proces z biletem
  < 30 min do tego samego adresu prosi w pierwszym `AUTH` o to miejsce (`NetConfig::returnSlot / returnToken`); bilet
  nieznany gospodarzowi (`BadToken`) — od razu jako nowy gracz; bilet kasowany przy `BYE` z działającym łączem, końcu sesji
  u gospodarza i wyrzuceniu. Protokół bez zmian (transport 1).
- **Opcja (niezrobiona)**: `Net::SetRelayMask(maska)` — przekazywanie tylko do miejsc ze składu epoki; usunęłaby
  potrzebę PARK dla dołączających i wyłączonych oraz zbędny ruch (WP-20 §7; dziś wszystko działa z parkowaniem okna).
  Dziś wątek sieci gospodarza przekazuje `INPUT` klienta dalej **przed** walidacją w wątku gry — klient waliduje więc
  także ramki innych klientów i odrzuca je u siebie bez zrywania z gospodarzem (WP-21c §5 pkt 2).
- **`DropPeer` wyprzedza wiadomości z tej samej partii** (wątek sieci wykonuje polecenia przed kolejką wysyłki): kto
  wysyła coś tuż przed zerwaniem (np. `REJECT`), zrywa odroczenie — gospodarz po `REJECT` tylko oznacza miejsce, klient
  sam odchodzi (`BYE(Leaving)`), kto nie odejdzie, jest zrywany po 1,5 s (WP-21c §3).
- **Wyjście z gry**: `Hook_ExitProcess` (`watchdog.cpp`, budowa ON) woła `Coop::Session::Shutdown("the game ends")` —
  `BYE(Leaving)` zamiast zerwanego łącza (WP-21c ✔).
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
   UAC, gdy gra stoi w `Program Files`) — sprawdza zestaw testowy (WP-14). **Zbudowane w WP-44 (decyzja)**: gospodarz
   „jako administrator” **zawsze odmawia** (bez wyjątku — `AllowElevated` go nie dotyczy, transport dostaje
   `allowElevated = false`): nasłuch osiągalny dla każdego, kto dosięgnie portu, w procesie z prawami administratora oddaje
   cały komputer. Klient odmawia domyślnie, łączy się tylko przy `[Coop] AllowElevated=1` (świadoma zgoda; klient wczytuje
   pliki zapisu od gospodarza kodem gry bez sprawdzania zakresów). Od menu głównego czerwony napis „CO-OP WYLACZONE - GRA
   JAKO ADMINISTRATOR: URUCHOM PRZEZ URUCHOM_HOST.CMD (URUCHOM_KLIENT.CMD) … ALBO ODZNACZ 'URUCHOM JAKO ADMINISTRATOR'” i
   linia logu; klient przestaje próbować. Proces z `-GAMEPAD` odmawia sesji [K, N]. [N] prawdziwe UAC — tylko flaga
   testowa `SHERWOODFIX_COOP_FAKEELEVATED`.
2. **Hasło sesji obowiązkowe** poza pętlą zwrotną (min. 8 znaków, `[Coop] Password`; inaczej `PasswordRequired` u
   gospodarza i klienta). Sprawdzane wyzwaniem–odpowiedzią [K, WP-02 §3]: po `accept` gospodarz wysyła `CHALLENGE`
   (43 B: magia, wersja, flagi, **sól sesji** 16 B, nonce 16 B); klient odpowiada blokiem `AUTH` o stałym rozmiarze
   (75 B) z HMAC-SHA-256 liczonym przez `BCrypt` Windows **kluczem `K = PBKDF2-HMAC-SHA-256(hasło, sól sesji,
   100 000 iteracji)`** — podsłuchane uzgodnienie nie pozwala tanio zgadywać hasła offline. **HMAC jest sprawdzany na
   surowych bajtach, w stałym czasie, zanim jakiekolwiek pole zostanie przeczytane**; zły HMAC = zamknięcie bez
   odpowiedzi. Gospodarz odpowiada `AUTH_OK` z własnym HMAC (klient sprawdza — `HostAuthFailed`); **odmowa po poprawnym
   HMAC** (wersja, format, `Full`, `Closed`, zły żeton) idzie w polu wyniku tego samego, podpisanego `AUTH_OK`. Hasło
   nie idzie siecią ani do logu; gospodarz zeruje je po wyprowadzeniu klucza. Klient po złym haśle, banie adresu albo
   przy gospodarzu odrzucającym połączenia widzi to samo (`AuthFailed`) — komunikat dla gracza: „złe hasło albo
   gospodarz odrzuca połączenia”.
3. **Nasłuch tylko na czas otwierania sesji**: zaczyna się na wyraźne polecenie gospodarza (panel „OTWÓRZ SESJĘ”,
   w testach `co host`), nigdy przy starcie gry; zamyka się sam, gdy komplet graczy dołączył
   (`ListenerClosed(SessionFull)`), albo gdy gospodarz zamknął sesję (`SetAccepting(false)`). Po utracie gracza
   nasłuch wraca na 120 s tylko dla jego miejsca (hasło + **żeton powrotu wydany w `AUTH_OK`** — powrót rozstrzyga
   transport przed czymkolwiek więcej; nowy gracz dostaje wtedy `Full`). `[Coop] Bind` wskazuje adres nasłuchu
   (liczbowy; puste / `*` = wszystkie, IPv4 + IPv6); w laboratorium i programach testowych zawsze `127.0.0.1`
   (`loopbackOnly`). **Zmierzone w WP-44** [Z]: nasłuchu nie ma w menu głównym przed poziomem, po komplecie graczy, po
   powrocie gracza i u gospodarza „jako administrator”; jest tylko po utracie gracza (dla jego miejsca). Nasłuch otwiera się
   na poziomie z sesją (`AutoSession` albo przycisk F10 „OTWORZ SESJE”) albo na `co host`. Powrót działa też po restarcie
   procesu klienta (bilet, §3.6).
4. **Limity prób**: najwyżej 4 nieuwierzytelnione połączenia naraz (piąte zamykane od razu), 5 s na blok `AUTH`;
   3 nieudane próby z jednego adresu (IPv4 / prefiks /64 IPv6) → adres ignorowany przez 10 minut; **10 złych haseł
   łącznie** (złe HMAC) → nasłuch zamknięty (`ListenerClosed(BadAttempts)`), gospodarz widzi komunikat,
   `ResetAttemptLimits()` go wznawia. Przekroczony czas i zamknięcie przed pełnym blokiem liczą się tylko wobec adresu
   — inaczej każdy skaner portów z internetu zamykałby sesję.
5. **Walidacja po uwierzytelnieniu**. Transport (WP-02): każdy typ z tabeli reguł (długość min/max, kierunek); nieznany
   typ, zły rozmiar, typ uzgodnienia, zły kierunek = `BYE(Protocol, kod)`; okno numerów ramek (§3.4); pliki — rodzaj,
   kierunek, rozmiar ≤ 8 MB, kolejność przesunięć, magia, CRC, a nazwy z sieci nie ma wcale. Rdzeń lockstepu (WP-20):
   ramka `INPUT` sprawdzana w całości, zanim zmieni cokolwiek (struktura, epoka, gracz w epoce, połączenie zgodne z
   bajtem gracza, ramka = następna tego gracza, `closedAt`, hasze rosnąco, rekordy sterujące tylko od gospodarza i znanych
   rodzajów); `Rejected` → zerwanie. Treść zdarzeń gry — `coop_valid.*` (WP-21c): odbiorca niczego nie kopiuje do gry: buduje zdarzenie od zera (vtable według
   kategorii `0x00679B64/68/6C`; konstruktory `0x005490F0`, `0x005490A0`, `0x00549120`, `0x005491A0`, `0x00549250`,
   `0x005492A0`), z drutu bierze pola skalarne po tabeli dozwolonych (kategoria, kod) z zakresami parametru (tabela
   pod punktem 6); id rozwiązuje do bohatera z wektora drużyny; liczby skończone i w granicach mapy; kolejność
   komunikatów według stanu sesji; limity długości i liczby (ramka ≤ 64 zdarzenia, plik ≤ 8 MB w kawałkach ≤ 32 752 B).
   Ta sama walidacja działa u nadawcy, więc poprawny klient nigdy nie wyśle czegoś, co odbiorca odrzuci; odrzut =
   zerwanie połączenia (rozjazdu nie maskujemy).
6. **Czego nie ma**: szyfrowania i ochrony integralności strumienia. Ktoś na drodze pakietów widzi polecenia i plik
   zapisu; hasła nie pozna. Do README: grać z zaufaną osobą.

Pkt 1–5 w transporcie są zrobione i zmierzone w pętli zwrotnej (A0.4, WP-02 §4, §6; ponownie z T4h w WP-44). Pkt 5 w
sesji — WP-21c ✔: każda odebrana ramka przez `Valid::OnReceipt` przed rdzeniem, każde polecenie lokalne przez
`Valid::OnSend`, wykonanie przez `Valid::OnExecute` (skalary sprawdzone, bohater z wektora drużyny tej maszyny, punkt świata
i kamera przycięte do mapy); kolejność komunikatów (jeden `HELLO` na połączenie, `INPUT` / `SYNC_*` dopiero po `WELCOME`);
A2.5 **55 / 55** (wrogi klient `tools\cooptest\net\coop_attack.cpp`, protokół 7 w WP-44), wrogi członek epoki zrywany, a
gospodarz **gra dalej sam** (WP-43). [N] (WP-02 §9, WP-44 §6): prawdziwe łącze przez internet, NAT / CGNAT, IPv6 poza
pętlą zwrotną, okno Zapory Windows przy nasłuchu na wszystkich adresach, `Bind` z adresem karty, zawieszone rozwiązywanie
nazwy przy `Shutdown()`, brak pamięci w wątku sieci → G2 (`docs\coop\INTERNET_PL.md`: przekierowanie TCP 28100, bez DMZ /
UPnP, sprawdzenie CGNAT — wtedy VPN, hasło przekazane prywatnie, reguła wyłączana po grze). Odmowa przy wykonaniu
(`Refuse` w `OnExecute`) — zbudowana, w testach nie wystąpiła; fałszywy alarm dla id bohatera, który właśnie dołączył
(posiłki), gdy odbiorca jest ≤ D taktów za nadawcą — teoretyczny [N].

**Lista dozwolonych zdarzeń i zakresy** (do punktu 5) [K, WP-30a §5]. Gra tych zakresów nie sprawdza: slot
indeksuje `[pc+slot·4+0x514]` i `[[pc+0x5FC]+slot·4+0x48]` (`0x004DC550`, `0x005461D0`), a nieznany identyfikator
akcji daje odczyt `[pc+0xFFFF+0x508]` (`0x00546294`). Każde zdarzenie spoza tabeli to błąd protokołu.

| Zdarzenie | Parametr | Argument |
|---|---|---|
| kat. 1 podtyp 1 (ruch) | — ; pozycja skończona, w granicach klatki | — |
| kat. 1 podtyp 2 | 0, 1 albo 2 | — |
| kat. 1 podtyp 3 (przyciski) | flagi ⊆ `0x1FF` (`kButtonFlags`, od protokołu 6 — także środkowy przycisk 0x04 / 0x20 / 0x100; tłumacz i słuchacz rozdzielają tylko po maskach 0x49 / 0x92, WP-LAN-2); pozycja jak wyżej | — |
| kat. 0 kody 13–18, 26, 27, 39 | 0 | — |
| kat. 2 kody 1, 3, 10 | slot 0..2 | 0 albo bohater drużyny |
| kat. 2 kody 4, 38 | 0 | 0 |
| kat. 2 kody 5, 9 | u16 — parametr przycisku HUD (zawężenie w WP-21c) | 0 |
| kat. 2 kody 13, 18 | 0 | 0 albo bohater drużyny |
| kat. 2 kody 14, 39 | 0 | bohater drużyny |
| kat. 2 kod 21 | slot 0..2 | 0 |
| kat. 2 kod 22 | 0 albo identyfikator jednej z trzech akcji bohatera (`0x0049D590(pc, id) != −1` dla każdego, kogo dotyczy) | 0 albo bohater drużyny |
| kat. 2 kody 35, 36 | wartość z przycisku panelu (zakres w WP-21c) | bohater drużyny |
| kat. 2 kod 37 | 0 albo 1 | 0 |
| polecenie sesji, tylko od gospodarza: kat. 0 kod 42 | 0 | — |
| rekordy sterujące tylko od gospodarza: `SAVE_POINT` 0x42, `C_SAVE_NAMED` 0x44 (zapis z menu Esc, WP-40), `CONFIRM_CLOSE` 0x45 (WP-41); `C_TEST_WIN` 0x46 / `C_TEST_TAKE` 0x47 wykonuje tylko proces w trybie testowym | bez ładunku | — |
| kat. 0 kody 11, 12, 41, 44 | — | nigdy w ramce: z sieci = błąd protokołu (u gospodarza 11 → `SAVE_POINT`, 12 / 41 / 44 wykonywane od razu lokalnie i kończą epokę SYNC-iem, §3.3) |
| `HUD_HERO_STATE`, `HUD_PANEL_ACTION` | zakresy w WP-32 | bohater drużyny trzymany przez nadawcę; cel — bohater drużyny |
| `CAMP_ACTION` | id: `SEND` (każdy gracz, bez argumentu — działa na zaznaczenie(p)); dalsze id i zakresy w WP-61 | — |

### 3.8 Moduły, haki, fasada
Katalog `src\coop\`, przestrzeń nazw `Coop`, wszystko pod `#if SHERWOODFIX_COOP`. Sonda `src\coop_probe.*` zostaje
narzędziem testowym; jedyna zmiana (WP-00 ✔): nie instaluje się, gdy `Coop::Enabled()`. Przy włączonym co-op jej haki
(`0x005460C0`, `0x004DC2C0`, `rand` / `srand`, `0x004C6EF0`) są więc wolne, a nagrywanie i powtórka idą przez
`coop_test` (`co rec` / `co play`); `coop_lab.ps1 -Run -Coop 1` zbroi `co rec` / `co play` / `co session` /
`co stop` (WP-10a ✔), bez `-Coop` — sondę jak dotąd.

| Plik | Zawartość |
|---|---|
| `coop.h`, `coop.cpp` ✔ | fasada (przy OFF puste funkcje `inline`), kolejność instalacji, `[Coop]`, kontekst, rozdzielnik `co`, `HookGame` |
| `coop_tick.*` ✔ | **potok taktu** (hak `Tick`) i puls wątku gry (hak `PumpMessages`); moduły rejestrują etapy z priorytetem zapisanym w `coop_tick.h`, pliku nie zmieniają |
| `coop_proto_net.h` ✔ / `coop_proto_lockstep.h` ✔ / `coop_proto_cmd.h` ✔ | ramkowanie i uwierzytelnienie (zamrożony po WP-02) / `INPUT`, `HASH_RING`, rekordy sterujące (WP-20) / format `CmdEvent` z rodzajem polecenia (WP-10a; rodzaje `K_TRANSLATOR`, zarezerwowane `K_HUD_HERO_STATE`, `K_HUD_PANEL_ACTION`, `K_CAMP_ACTION`) |
| `coop_net.*` ✔ | TCP, wątek, uwierzytelnienie, limity, kolejki, ping, przesył pliku, wiele połączeń, okno ramek |
| `coop_lockstep.*` ✔ | ramki, opóźnienie i jego zmiana, warunek taktu, kolejność (polecenia sesji, potem gracze rotowani), nadrabianie, okno ramek z parkowaniem, hasze i pierwszy różny takt — bez wiedzy o grze |
| `coop_det.*` ✔ (WP-10b; pola ulotne — WP-11b ✔; sonda szumu — G0) | zapora `rand()` (polecenia, takt, wczytywanie, `PostInitialize`; generator według `Context()`), ziarno sesji, `time` w zapisie, słowo x87, wątek drogi, flagi zoomu, pola ulotne, szum otoczenia NPC (`0x0048A830`), kwestie mówione (`0x005A8B70`); API `SetSessionSeed`, `PhaseEnter` / `PhaseLeave`, `Counters`, `SetRandSink` |
| `coop_hash.*` ✔ (hasz lekki WP-10b, pełny WP-12 / WP-12b, `DeepLoad` G0), `coop_barrier.*` ✔ (WP-12), `coop_trap.*` ✔ (WP-11a) | hasz lekki (`Light()`, `LightTick()`, `LightNow()`, `Valid()`) i pełny (`Deep()` / `DeepOfAttempt()` / `DeepLoad()`: `total`, `core`, kamera; `DiffParts()`, `CensusNext()`, `SetRawWatch` dla `coop_sync`), zrzuty, pliki sesji testowej (`_hash`, `_rand`, `_dump`, `_raw`, `_census`, `_deep`); bariera zapisu (`_barrier`, próba kontrolna HUD); pułapki sprzętowe DR0–DR3 (test; `_trap`) |
| `coop_contest.*` ✔ (WP-12b) | stan sporny przed fazą poleceń i po pętli okna w fazie: `S+0x193 = 1`, prostokąty PC / NPC `0x005B9CE0`, sortowanie `RHTitbits` `0x005C72A0`; test: spis zmian między taktami, pułapki zapisu po id (`trapai`), dziennik interpretera SI (`ailog`) |
| `coop_cmd.*` ✔ (WP-10a; widoki WP-31a, akcje WP-31b, 41 / 44 poza ramką WP-21c, `CONFIRM_CLOSE` / `C_SAVE_NAMED` WP-40 / WP-41), `coop_valid.*` ✔ (WP-21c) | przechwycenie na wejściu tłumacza, klasy zdarzeń, obiekty tłumacza (świat + czterej gracze na każdy `RHGame`) i ich cykl życia, trasowanie zdarzeń logiki, wykonanie, `ClickPreview` / `FramePreviews` (akcje uzbrajane), `AlignLive` (żywy tłumacz za numerem gracza lokalnego), punkt `OnDialog` (kontekst żywy na czas pętli okna, `AddDialogObserver`), punkt tła okna `OnBackdrop` (WP-INT-1); polecenia HUD — **niezrobione** (WP-32 §9 pkt 3); walidacja (`OnReceipt` / `OnSend` / `OnExecute`), tabela dozwolonych, `HELLO` / `WELCOME` / `REJECT`, tożsamość `Game.exe` po kodzie i danych (bez bitu LAA), zestawienie danych |
| `coop_view.*` ✔ (WP-11b: lista rysowania, strażnik `MotionSmooth`; widoki graczy — WP-31a; typ obiektu `[E+0x4724]` w F — WP-31b), `coop_cam.*` ✔ (WP-11c) | widoki graczy (`View::Scope(E, widok)`: 0..3, `kWorld`, `kLive`, `kNobody`; `HolderOf`, `Held`, `Reconcile`, `Reassign`), lista rysowania przed poleceniami, `View::RebuildDrawList`; blok kamery sesji (`Cam::Session`, `BeforeLoad` / `AfterLoad`, `PhaseEnter` / `PhaseLeave`) |
| `coop_lock.*` ✔ (WP-32) | tabela blokad (= właściciele widoków), filtr zaznaczania (hak `0x00493A80`), porzucanie poleceń o nietrzymanym bohaterze, przerywniki 28 / 29, tabela w `SYNC_GO`, skrót tabeli w haszu lockstepu, zwolnienie bohaterów graczy spoza epoki (`EpochBegins`); akcje „cała drużyna” — **niezrobione** (WP-32 §9 pkt 4) |
| `coop_sync.*` ✔, `coop_saveroot.*` ✔ (WP-13; przesył i SYNC — WP-22; przed `PostInitialize` — WP-41) | plik zapisu: `RHSaveGame`, wczytanie bez menu (`RequestLoad`, `RequestSyncLoad`, `LastLoad`, `Go`), fazy `Load` / `PostInit`, bramka 250, H0 (`h0Tried`, `h0Why`), kamera sesji z bajtów pliku, `SAVE_POINT`, pola profilu (`InsertProfile` / `RestoreProfile`, hak `0x0055E160`), `MainMenuUp`; katalog zapisów `Data\Savegame_coop` |
| `coop_session.*` ✔ (WP-21a … WP-43) | lockstep w DLL, epoki i skład graczy (SYNC / PARK), uzgodnienie, `STATUS`, dobór D z RTT, rozjazd (każdy różny takt, pierścień 256, zrzuty — WP-LAN-3), rozłączenia i powroty (`GoOnWithout`, bilet), `LanState` dla napisów i F10, `ModalPass` (takt pod menu Esc), `PostInitFirst`, `Elevated()` |
| `coop_lan.*` ✔ (WP-LAN-1; prośby ze strony F10 — WP-50) | przepływ sesji bez harnessu: `[Coop] AutoSession` albo przyciski F10 — gospodarz otwiera sieć na swoim poziomie (etap 255), klient dołącza z menu głównego co 3 s; jedna linia stanu u góry ekranu (właściciel punktu `DrawOverlay`), `Notice`, `StopJoining` |
| `coop_marks.*` ✔ (WP-50a; nowy wygląd WP-LAN-3) | znaczniki właściciela rysowane w nakładce: romb nad postacią (kolor gracza; własna — mniejsza z białą krawędzią), imię tylko 2 s po kliknięciu cudzej postaci (wyśrodkowane nad rombem), romb na portrecie paska bez ramki, przyciemnienie cudzych paneli; tylko odczyt z gry |
| `coop_flow.*` ✔ (WP-41), `coop_camp.*` (WP-60 / WP-61 — nie ma) | okna tylko gospodarza (pytanie `0x005368D0`, okno komunikatu `0x0050EA80`, mapa `0x0050E880`), `CONFIRM_CLOSE`, `STATUS`, `[Coop] StoryClose`, koniec misji u klienta (etap 905); obóz |
| `coop_modal.*` ✔ (WP-40, WP-40b) | gra w tle bez fokusu (`KeepRunningInBackground`, tylko w sesji z poziomem), `SetCursorPos` bez fokusu, menu Esc z taktami pod nim (hak `0x00512310`, puls 400), zapis z menu Esc gospodarza (`C_SAVE_NAMED`); kontekst w pętli okna przełącza `coop_cmd` |
| `coop_ui.*` ✔ (WP-50) | strona „KOOPERACJA” panelu F10 (model; rysuje `settings_menu.cpp`) |
| `coop_test.*` ✔ (WP-10a) | polecenia testowe `co …`, sesja nagrania / powtórki |

**Własność haków — stan w kodzie po WP-50 (2026-12-02)** (jeden adres — jeden hak — jeden plik; inni dostają wywołanie
zwrotne). Wszystkie przez `Coop::HookGame` / `PatchGameImport`, zakłada je tylko `Coop::Install()` przy włączonym co-op
(kolejność: tick, det, hash, trap, view, cam, barrier, contest, saveroot, sync, cmd (z lock), session, lan (z marks),
modal, flow); log „Coop: installed - N hooks.”
| Adres | Co | Plik | Zakłada | Korzystają przez wywołania zwrotne |
|---|---|---|---|---|
| `0x004C6EF0` | `RHEngine::Tick` (sonda też go hakuje, ale przy włączonym co-op się nie instaluje) | `coop_tick.cpp` | WP-00 ✔ | session, det, cmd, view, cam, contest, sync, trap, lock, hash, barrier, lan, flow |
| `0x005E1380` | `PumpMessages` (puls) | `coop_tick.cpp` | WP-00 ✔ | session (net 100, 200), sync 300, modal 400, flow 420, lan 450 |
| `0x006428B5` (`operator new`, `cdecl(size)`) | każdy nowy blok gry wyzerowany (śmieci sterty w nowych obiektach — strzała, kamień, tor strzału) | `coop_det.cpp` | WP-31b ✔ | — |
| 10 konstruktorów elementu sekwencji (vtable `0x00679D88`): `0x00588270`, `0x00588310`, `0x005883A0`, `0x00588460`, `0x00588530`, `0x005885E0`, `0x005886B0`, `0x00588770`, `0x00588830`, `0x005888D0` (prolog `6A FF 68 xx xx 66 00 64 A1 00 00 00 00`) | `+0x74` i `+0x90` = 0 przed oryginałem (czyta je szyk grupy `0x004165E0`) | `coop_det.cpp` | WP-INT-1 ✔ | — |
| `0x004DD410` (najechanie), `0x004C9DA0` (celowanie akcji z rysowania) | wywołanie z rysowania pominięte w trybie akcji 1..19 (tryb 0 bez zmian); `FramePreviews` woła je w fazie poleceń dla każdego gracza z trybem ≠ 0 | `coop_cmd.cpp` | WP-31b ✔ | — |
| `0x00493A80` (`thiscall(pc)` → 0 / 1, prolog `56 8B F1 8A 46 12 84 C0 75 14`) | „czy da się zaznaczyć” — filtr blokad według widoku (gracz / lokalny / nikt / suma bez filtra); cel akcji go omija; podpowiedź „TRZYMA” po adresie powrotu `0x005D8295` / `0x004C7F59` | `coop_lock.cpp` | WP-32 ✔ | marks (podpowiedź) |
| `0x0055E160` | zapis `Profiles`: przy wstawionych polach gospodarza zapisuje własne, wstawione wracają po zapisie | `coop_sync.cpp` | WP-22 ✔ | — |
| `0x00512310` (`thiscall(pGame)`, `ret`; prolog `6A FF 64 A1 00 00 00 00 68 61 27 66 00 50`) | menu Esc RHGame: głębokość menu, w epoce takty pod menu (puls 400), zapis gospodarza → `C_SAVE_NAMED`, odmowy klienta; stan poziomu po menu przywracany (`0x0053BBE0` tylko wołany) | `coop_modal.cpp` | WP-40 ✔ (plan dawał `coop_flow`) | sync (`MenuSave`, powrót `0x005124B8`) |
| IAT `SetCursorPos` `0x006772A8` | połykane, gdy okno gry nie jest na wierzchu (jedyny wołający: `Run` `0x0050F98E`). `ClipCursor` — Game.exe go nie importuje; `ShowCursor` — bez haka (gra sama równoważy licznik) | `coop_modal.cpp` | WP-40 ✔ | — |
| `0x005368D0` (pytanie okna komunikatu, prolog `64 A1 00 00 00 00 6A FF 68 D1 61 66 00 50`, `ret`) | u klienta pytanie się nie otwiera (okno czeka, „GOSPODARZ WYBIERA”); u gospodarza `STATUS` „wybiera”, „nie” → `CONFIRM_CLOSE` | `coop_flow.cpp` | WP-41 ✔ | — |
| `0x0050EA80` (okno komunikatu `[pGame+0x29A8]` z przycisków HUD, `ret 0xC`; powroty `0x00510AF7` / `0x00510B82` / `0x00510BF9`) | V w obozie (41), mapa przez pytanie (44), koniec / przerwanie misji (42): u klienta odmowa z napisem, u gospodarza jak w grze | `coop_flow.cpp` | WP-41 ✔ | — |
| `0x0050E880` (mapa kampanii, `ret`) | u klienta odmowa; u gospodarza „wybiera”, a gdy poziom trwa dalej — SYNC | `coop_flow.cpp` | WP-41 ✔ | — |
| `0x005460C0` | tłumacz: przechwycenie wejścia, wykonanie, trasowanie zdarzeń logiki (§3.2), klasy BLOKADA / SESJA (kody 11, 12, 36, 37, 41, 44) | `coop_cmd.cpp` | WP-10a ✔ (41 / 44 poza ramką — WP-21c ✔; „tak / nie” przez licznik klasy SESJA — WP-41 ✔) | test (nagrywanie), barrier, view, lock, valid, flow |
| koniec konstruktora `RHGame` `0x0050B640`, wejście destruktora `0x0050A020` | tworzenie i zwalnianie obiektów tłumacza (§3.3) | `coop_cmd.cpp` | WP-10a ✔ | view, flow |
| `0x004DC2C0`, `0x00512580` | słuchacze silnika i RHGame (w WP-10a tylko obserwowane) | `coop_cmd.cpp` | WP-10a ✔ | barrier, camp |
| `0x004DEE70`, `0x00547600` | `ScreenToWorld`, rozpoznanie gestu. **W trybie HD** (szerokość ≥ 2048) hakują je `view_zoom.cpp` / `ui_scale.cpp`, a `coop_cmd` bierze punkty fasady (`ClaimScreenToWorld`, `ClaimSwingRecognised`); **w konfiguracji luster (1280×720) nikt ich nie hakuje** — `coop_cmd` zakłada własne haki przez `Coop::HookGame` (sprawdzenie `0xE9` na początku, jak sonda). Poza `Live` przeliczenia „lupy” wyłączone | `coop_cmd.cpp` | WP-00 ✔ (punkty), WP-10a ✔ (własne haki; gałąź HD [N]) | — |
| `0x0053C390` (`Hook_DialogLoop`, punkt `OnDialog`, w każdej konfiguracji) | kontekst żywy na czas pętli okna w każdej fazie symulacji (§3.3) | `coop_cmd.cpp` (`ClaimDialog`; tło okna w fazie — punkt `Coop::OnBackdrop` wołany z `timing.cpp` wokół `RenderFrame(0, 0)`, powrót `0x0053B6D2`, WP-INT-1 ✔) | WP-00 ✔ (punkt), WP-10a ✔ | wywołania zwrotne `AddDialogObserver` (16 miejsc, G0): det ✔, trap ✔, view ✔, cam ✔, barrier ✔, contest ✔; modal (`OpenDialogs(inPhase, top)` — WP-40 ✔), flow (`TopDialogInPhase`, „czyta okno” — WP-41 ✔) |
| `0x00642A7D`, `0x00642A70`, `0x00642A9F` | `rand`, `srand`, `time` — wejście funkcji z filtrem adresu powrotu `0x00414ABD` (= wywołanie `0x00414AB8` w zapisie; fasada nie łata miejsc wołania), drugie wywołanie (`0x0040A29B`, start gry) dostaje zegar | `coop_det.cpp` | WP-10b ✔ | hash |
| `0x005532A0`, `0x005546E0` | odbiór i zlecenie drogi; start wątku drogi (czekanie po nim) | `coop_det.cpp` | WP-10b ✔ | sync |
| `0x0048A830` (`thiscall`, `ret`) | szum otoczenia NPC liczony deterministycznie — wariant „stała” (§2.9, §4.1 poz. 33) | `coop_det.cpp` | WP-10b ✔ | — |
| `0x005A8B70` (`thiscall(snd, a1..a5, właściciel)`, `ret 0x18`) | kwestia mówiona z właścicielem: oryginał bez właściciela, potem uchwyt `właściciel->vtbl[0x9C](a3)` od razu, jak gra bez dźwięku (§2.9, §4.1 poz. 20) | `coop_det.cpp` | WP-10b ✔ | — |
| — (bez haka; pola bloku kamery sesji, §4.2) | kamera sesji: podstawianie bloku w potoku taktu (etapy 350 / 505 / 600); haka `0x004CDFC0` nie ma; woła `0x004D90B0`, `0x005758D0` (hak `widescreen_patch` — przez niego, jak gra), `rozkaz->vtbl[3]`, w teście `0x004BA4E0` | `coop_cam.cpp` | WP-11c ✔ | cmd, view, hash (`Cam::Session`), sync |
| `0x005F52B0` (`thiscall(archiwum, p, n)`, `ret 8`) | surowy blok `Serialize`: dla archiwum haszu — hasz zamiast zapisu; dla archiwów gry — oryginał, potem obserwator (`SetRawWatch`) | `coop_hash.cpp` | WP-12 ✔ — **hak stały** (przełączanie co hasz zatrzymywałoby wątki), nie „na czas haszu” | sync (bajty kamery z pliku) |
| `0x00511340`, `0x0050F1A0` | zapis / odczyt gry (faza `Load`); kopia na „Continue” (pomijana dla plików modułu) | `coop_sync.cpp` | WP-13 ✔ | det (faza wczytywania), cam, view, cmd (trasowanie, sześć bajtów), flow |
| `0x00404570` | `PostInitialize` wołana z `Run` (`0x00510074`): kontekst `PostInit`, przed taktem 0 (bramka 250); w sesji z klientem najpierw `Session::PostInitFirst` (plik do klientów przed skryptem albo odroczenie z `[pGame+0x58] = 0` i SYNC) | `coop_sync.cpp` | WP-13 ✔, WP-41 ✔ | det, cam, hash, session |
| `0x004C3740` (`thiscall(E)`, `ret`, jedyne wywołanie `0x0050F855`) | `Initialize` skryptu poziomu przed odczytem — faza `Load` (`holdrand` z CRC pliku); działa tylko przy `[pGame+0x3550] == 7` | `coop_sync.cpp` | WP-13 ✔ (dopisany w wersji 2.4) | det |
| `0x00578D80` (`cdecl(a, msg)`; wołający `0x00405CDA`, `0x0050F8BB`, `0x0050FD58`, `0x00510CBD`) | wiadomość do skryptu (#109); co-op bierze tylko powrót `0x0050FD5D` — wiadomość 1001 po odczycie w obozie, w fazie `Load` | `coop_sync.cpp` | WP-13 ✔ (dopisany w wersji 2.4) | camp — ikona `+0x21E4` (`0x00578D80(0, 1000)`) przez miejsce wołania `0x00510CAC..0x00510CBD` (WP-61), nie drugim hakiem na tym adresie |
| 6 operandów „Data\Savegame” (`0x0040A5E2`, `0x0040A5F2`, `0x0040A727`, `0x0040A737`, `0x0040A77B`, `0x0040A78B`) | katalog zapisów — wszystkie albo żaden | `coop_saveroot.cpp` | WP-13 ✔ | — |
| konstruktor menu głównego `0x0052E1B0` | menu i licznik okien modalnych `[wm+0x1948]` → wynik 3 z pulsu 300 | `coop_sync.cpp` | WP-13 ✔ | — |
| `0x00410010` (interpreter SI, `thiscall(ai, u8)`, `ret 4`); `0x0048A980` (krok NPC), `0x00551530` (zapytanie wzroku), `0x004165E0` (pozycja członka szyku) | dziennik ruchów licznika programu SI (`ailog=N`) i dziennik kroków NPC (`steplog=T1-T2 stepwatch=ID`, WP-INT-1) — **tylko tryb testowy**; poza nim haków nie ma | `coop_contest.cpp` | WP-12b ✔, WP-INT-1 ✔ (narzędzia testowe) | — |
| rejestry DR0–DR3 wątku gry + procedura wektorowa | pułapki sprzętowe — tylko tryb testowy, bez haka w grze | `coop_trap.cpp` | WP-11a ✔ | contest (`trapai`) |
| **niezrobione**: miejsca wołania w HUD (`0x005D8340..0x005D835A`, `0x005D80A0..0x005D80D7`, `0x005D7FAD..0x005D7FE7`) albo obsługa wejścia portretu `0x005D7EA0` — nie same `0x004A05A0` / `0x004E0FB0`, które woła też logika; RHGame `0x00513210` (akcje „cała drużyna”) | drogi HUD z §2.16 → `HUD_HERO_STATE`, `HUD_PANEL_ACTION`; akcje „cała drużyna” rozwinięte na bohaterów gracza (WP-32 §9 pkt 3–4) | `coop_cmd.cpp`, `coop_lock.cpp` | WP-32b (reszta WP-32, §8.2) | lock, barrier |
| **niezrobione**: miejsce wołania ikony obozu `0x00510CAC..0x00510CBD` (`0x00578D80(0, 1000)`) | `CAMP_ACTION(SEND)` każdego gracza | `coop_camp.cpp` | WP-61 | — |
| **niepotrzebne**: `0x0050F710`, `0x00512CB0`, `0x00512EB0`, slot `0x00536500` | szybki zapis / odczyt łapie klasa w haku tłumacza; menu pauzy ma `coop_modal`; pytanie — hak `0x005368D0` | — | — | — |
| Punkty fasady i pliki moda poza `src\coop\` (tylko `#if SHERWOODFIX_COOP`): `window_manager.cpp` — `WM_ACTIVATEAPP(FALSE)` w sesji z poziomem: oryginał + `[0x006A6D27] = 1` i zapamiętanie, `WM_ACTIVATEAPP(TRUE)` po takiej dezaktywacji: wartość gry z powrotem i oryginał (cała aktywacja gry — `SBInput::Acquire`, dźwięk, kursor, WP-40b); punkt `KeepRunningInBackground` | gra w tle bez fokusu | `coop_modal.cpp` (punkt) | WP-40 ✔, WP-40b ✔ | — |
| `widescreen_patch.cpp` `SetCoopSimBand(sim)` (wołane z `ContextScope`): w kontekstach `≠ Live` sześć przycięć kamery (`0x4C808C`, `0x4C80B5`, `0x4CED05`, `0x4CED62`, `0x575A11`, `0x575A58`) i `EnforceSafeCameraBounds` (haki `widescreen_patch` `0x004C0340`, `0x005758D0`, `0x004DB7F0`) biorą pas **80** | pas HUD kanoniczny w symulacji (§4.1 poz. 38) | `coop.cpp` | WP-INT-1 ✔ | — |
| `watchdog.cpp` `Hook_ExitProcess` → `Session::Shutdown("the game ends")`; `input_fix.cpp` — liczniki `SBInput::Acquire(1)` do logu i `co focus`; `settings_menu.cpp` — strona „KOOPERACJA” (`DrawCoopPage`, wiersz w menu, pierścień klawiszy); punkt `DrawOverlay` (prezenter) | wyjście z gry, diagnostyka fokusu, F10, napis stanu i znaczniki | `coop_session`, `coop_modal`, `coop_ui`, `coop_lan` (właściciel `DrawOverlay`) | WP-21c ✔, WP-40b ✔, WP-50 ✔, WP-LAN-1 ✔ | marks |
| IAT `CreateEventA` `0x006771F8`, `SetWindowTextA` `0x0067723C` | laboratorium (tryb testowy, poza opcją co-op) | `test_harness.cpp`, `window_manager.cpp` | WP-01a ✔ | — |
| IAT `CreateFileMappingA` `0x00677210` | laboratorium: mapowanie „bank” bez nazwy (tryb testowy, §6.1 pkt 8) | `test_harness.cpp` | WP-00 ✔ | — |

Fasada (WP-00 ✔, `src\coop\coop.h`; zmiany tylko przez WP-INT). Względem wersji 2.1 doszły `TickMs()` i cała
część 2 — API dla modułów co-op:
```cpp
namespace Coop {
    enum class Ctx { Live, Command, Tick, Load, PostInit };
    enum class Pace { Normal, RetrySoon, CatchUp };
    // część 1 - dla reszty moda (przy OFF: funkcje inline ze stałymi i pustymi ciałami)
    bool Enabled();  void EarlyInit();  void Install();  void LateInit();   // DllMain / DllMain po InputFix / punkt wejścia EXE
    Ctx  Context();  int ContextPlayer();
    void* LiveTranslator();            // obiekt z SetLiveTranslator, inaczej [0x006C0C4C]: pauza, RefreshHud
    bool ModInputMappingActive();      // Context() == Live: w żadnej fazie symulacji "lupa" nie zmienia wyniku
    Pace PacerHint();  bool TickSkippedThisPass();  unsigned TickMs();  void OnLoopPass(void* pGame);   // timing.cpp
    bool KeepRunningInBackground();    void OnScreenToWorld(float* out);
    uint32_t OnSwingRecognised(uint32_t result);   void OnDialog(void* dlg, bool entering);
    void DrawOverlay(uint8_t* dst, long pitch, bool dst8888, int w, int h);
    void Command(const char* args, char* out, size_t outSize);   // test_harness.cpp: "co ..."
    // część 2 - dla modułów co-op (tylko budowa ON)
    struct Settings { ... };  const Settings& Config();  bool OnMainThread();
    class ContextScope { ContextScope(Ctx, int player = -1); ... };   // faza, przywracana na końcu zakresu
    void SetLiveTranslator(void* live);                              // na czas podstawienia pary [0x006C0C4C] / E+0x68
    bool HookGame(addr, prolog, n, detour, original, name, owner);   // bajty prologu; przy różnicy log i brak haka
    bool PatchGameImport(slot, replacement, original, name, owner);  void UnhookGame(addr, name);  int HooksInstalled();
    bool ClaimScreenToWorld(fn, owner);  bool ClaimSwingRecognised(fn, owner);  bool ClaimDialog(fn, owner);
    bool ClaimBackgroundRun(fn, owner);  bool ClaimOverlay(fn, owner);   // jeden właściciel punktu
    bool AddCommands(owner, CommandFn);  bool ReadMem(addr, out, n);
}
namespace Coop::Tick {   // src\coop\coop_tick.h
    bool AddStage(int priority, const char* name, BeforeFn before, AfterFn after);
    bool AddPulse(int priority, const char* name, PulseFn fn);
    bool AddPass(int priority, const char* name, PassFn fn);
}
```

**Jak moduł się podpina** (WP-00 §9): jego `Install()` jest wołany z `Coop::Install()` po `Tick::Install()` — jedna
linia w `coop.cpp`, czyli zmiana pliku wspólnego (WP-INT albo zgoda sesji głównej w zleceniu pakietu); stamtąd
`Tick::AddStage(...)`, `Claim…(...)`, `AddCommands(owner, fn)`. Haki w grze **tylko** przez `Coop::HookGame` /
`PatchGameImport` z prologiem z `tools\fninfo.py`. Wykonanie zdarzeń gracza p: `Coop::ContextScope scope(Ctx::Command,
p)`; podstawienie tłumacza: `SetLiveTranslator(live)` przed wpisaniem obiektu gracza do `[0x006C0C4C]` / `E+0x68`,
`SetLiveTranslator(nullptr)` po przywróceniu żywego. Właściciele punktów fasady (po WP-50): `OnScreenToWorld`,
`OnSwingRecognised`, `OnDialog` (+ `OnBackdrop`) — `coop_cmd`; `KeepRunningInBackground` — `coop_modal`; `DrawOverlay` —
`coop_lan` (napis stanu i znaczniki `coop_marks`). Doszły w części 1 fasady: `OnBackdrop(bool)` (WP-INT-1), w części 2:
`WorkDir()`, `TestDir()` (WP-LAN-2), `EditConfig()` (WP-50), `Tick::RunNested` (WP-40).

**Potok taktu** (`coop_tick.h`, WP-00 §3; priorytety stałe, moduły ich nie zmieniają) — **stan w kodzie po WP-50**.
Miejsc na etapy `kMaxStages` = **48** (WP-41: 32 były pełne — „no room for tick stage”; zarejestrowanych 33 + test
`co stall`), pulsów 16, przebiegów 16. Wszystkie priorytety są stałymi w `coop_tick.h` (WP-21a, WP-INT):
| Priorytet | Etap | Pakiet |
|---|---|---|
| 100 `kCloseFrame` | zamknięcie ramki T+D (`Lockstep::Attempt`), okno ramek, wysłanie `INPUT` | WP-21a ✔ (`session`) |
| 200 `kGate` (do 299 `kGateLast`) | bramka lockstepu (ramki T od każdego gracza epoki); test `co stall` (tylko tryb testowy) | WP-21a ✔; WP-00 ✔ (test) |
| 250 `kLoadGate` | bramka wczytania: takt 0 dopiero po `PostInitialize`, `co load … hold` do `co go`; H0 przy pierwszym przejściu | WP-13 ✔ (`sync`) |
| 255 `kLanStart` | sieć gospodarza przed pierwszą epoką (`AutoSession` / przycisk F10) | WP-LAN-1 ✔ (`lan`) |
| 260 `kEpochStart` | start epoki po bramce wczytania; z siecią takt 0 trzymany do `SYNC_GO` (oferta SYNC, czekanie na gracza) | WP-21a ✔, WP-22 ✔ (`session`) |
| 299 „przed” | bariera: hasz przed następną fazą i porównanie z końcem taktu (test) | WP-12 ✔ (`barrier`) |
| 300 `kDrawList` | nadpisania `MotionSmooth` oddane (strażnik), lista rysowania od nowa (`0x004D1D00`) | WP-11b ✔ (`view`) |
| 350 `kSessionCam` | blok lokalny na bok, blok kamery sesji do `E` | WP-11c ✔ (`cam`) |
| 390 `kTraps` | pułapki: rejestry ustawione, okno C (test) | WP-11a ✔ (`trap`) |
| 395 `kContested` | stan sporny: `S+0x193 = 1`, prostokąty PC / NPC, sortowanie `RHTitbits` | WP-12b ✔ (`contest`) |
| 400 `kCommands` | faza poleceń, w kolejności instalacji: `det` (słowo x87, wątek drogi bezczynny), `hash` (takt próby), `sync` (`SAVE_POINT` z `co save`), `cmd` (polecenia T z lockstepu — polecenia sesji, potem gracze rotowani; kontekst `Command`; `FramePreviews`; filtr blokad w haku `0x00493A80`) | WP-10a ✔, WP-10b ✔, WP-11b ✔, WP-13 ✔, WP-21a ✔, WP-31a/b ✔, WP-32 ✔ |
| 410 `kTestSession` | start sesji testowej `coop_hash` (ziarno sesji) | WP-10b ✔ |
| 450 `kPhaseLine` | linia fazy w pliku sesji (test) | WP-11b ✔ (`view`) |
| 500 `kTickEnter` | WIDOK TAKTU, wspólny `rand()`, słowo x87, flagi zoomu 0, wątek drogi — od tego priorytetu (także części „przed” 500–599) kontekst `Tick` | WP-10b ✔ (`det`) |
| 505 `kSessionView` | trójka kamera / viewport / zoom sesji do `E` | WP-11c ✔ (`cam`) |
| 599 `kTrapsTick` | pułapki: okno E (test) | WP-11a ✔ |
| — | `o_EngineTick` (kontekst `Tick`) | — |
| 1 `kTrapsAfter` „po” | pułapki: okno A (test) | WP-11a ✔ |
| 600 `kCamAfter` | rozkazy kamery kończone w takcie, kamera sesji bierze cele, widok lokalny z powrotem z celami | WP-11c ✔ |
| 650 `kLocksAfter` | „przed”: test `co lock cut`; „po”: `View::Reconcile` (tabela blokad z listą silnika) i skrót tabeli do haszu lockstepu | WP-32 ✔ (`lock`) |
| 690 `kPoke` | `poke` (test) | WP-11b ✔ |
| 700 `kTickLeave` | `det`: flagi zoomu z powrotem, migawka pól ulotnych | WP-10b ✔, WP-11b ✔ |
| 800 `kHash` | hasz taktu (`hash`: hasz lekki, linie, zrzuty) | WP-10b ✔ |
| 850 `kBarrier` | bariera: hasz końca taktu (lekki, w trybie `deep` pełny) | WP-12 ✔ |
| 860 `kDeepLine` | linia haszu pełnego w pliku sesji (test, `co deepevery`) | WP-12 ✔ |
| 900 `kFlowAfter` | `Complete(hasz)` (lekki ⊕ skrót tabeli blokad; co 25 taktów `core`), zgłoszenia, podpowiedź tempa, pierścień rozjazdu | WP-21a ✔, WP-32 ✔, WP-LAN-3 ✔ (`session`) |
| 905 | koniec misji u klienta: wynik 2 / 3 → 0 (poziom zostaje), koniec epoki w następnym pulsie | WP-41 ✔ (`flow`) |
| 990 `kLiveBack` / 995 / 999 `kTrapsOff` | żywy tłumacz z powrotem w parze (`coop_cmd`); słowo x87 żywe z powrotem (`det`); rejestry pułapek zerowane (`trap`) | WP-10a ✔, WP-10b ✔, WP-11a ✔ |

Przebiegi pętli (`AddPass`, 9 z 16): 500 `test` (`co wclick` / `co hero` / `co wander`), 600 `trap`, 610 `view`, 620 `cam`,
630 `hash` (`co deephash`), 640 `barrier`, 650 `contest`, 660 `sync` (`co load` w poziomie), 680 `session` (nadrabianie
bez klatek, WP-21a). **Pulsy** (6 z 16): 100 `kPulseNet` (`Net::Poll` co 1 ms, `co host` / `co join`), 200
`kPulseSession` (wirtualny partner, zgłoszenia), 300 `kPulseSync` (`co load` z menu głównego, przesył pliku), 400
`kPulseModal` (takty pod menu Esc, WP-40), 420 `flow` (`STATUS`, `StoryClose`, koniec epoki klienta, WP-41), 450
`kPulseLan` (otwarcie / dołączanie, linia stanu, prośby ze strony F10); 500 `kPulseUi` — zarezerwowany (strona F10
odświeża się w klatce panelu). `Tick::RunNested` (WP-40) — funkcja pulsu z ponownym wejściem pulsu (takt pod menu Esc
dostaje puls jak pod `Run`).

Etap ma część „przed” (`false` = wstrzymaj takt) i „po” (tylko gdy silnik wykonał takt). **Wstrzymać takt wolno tylko
etapom ≤ 299** — dalej wpis `[ERROR]` w logu i takt idzie. Wstrzymany takt zwraca `[pGame+0x3550]`. Puls: każde
`PumpMessages` wątku gry, priorytety jak w akapicie „Pulsy” wyżej (100 sieć … 450 linia stanu i F10). **Puls woła się
do ~730 000 razy/s** (pętla slajdów przed filmem, `0x005E2AE8`; menu ~3 500/s; misja 25/s) [Z, WP-00 §7.2] — każda
funkcja pulsu sama się dławi (np. zegar QPC, najwyżej co 1 ms); `Net::Poll` (0,08 ms) bez dławienia zjadłby pętlę.
Przebieg: `OnLoopPass` z tempa zatrzaskuje stan przebiegu → `PacerHint()`.

Kod moda nie czyta tłumacza wprost z `[0x006C0C4C]` ani z `E+0x68` (§2.10): pauza (`+0x1B`) i `RefreshHud` (kat. 0
kod 9) biorą wskaźnik z `Coop::LiveTranslator()` i działają tylko w kontekście `Live`; `Hook_ScreenToWorld`
i `Hook_SwingRecognise` pytają `Coop::ModInputMappingActive()`. Kody wyjścia procesu 4–7 są zajęte przez strażników
laboratorium (§6.1; kod 6 obejmuje od WP-00 także mapowanie „bank”) — moduły co-op używają innych. W `coop.cpp`,
`coop_tick.cpp`, `coop_net.cpp` i `coop_lockstep.cpp` nie ma obiektów z konstruktorem ani destruktorem na poziomie
pliku [K] — ta reguła obowiązuje wszystkie moduły (§9 pkt 10).

---

## 4. Determinizm

### 4.1 Źródła rozjazdu i co z nimi robimy
| # | Źródło | Stan wiedzy | Rozwiązanie | Pakiet |
|---|---|---|---|---|
| 1 | Dźwięk zużywa wspólny `rand()`, także z rysowania; `rand()` w kodzie okien (rozmowa `0x0052B801`, drżenie kursora `0x005F1AC3`) | [Z] s6; [K, WP-30b §1.1] | **Zapora RNG**: wspólny generator działa tylko w czterech fazach na wątku gry — polecenia, takt, wczytywanie, `PostInitialize`; kod dźwięku `0x005A6000..0x005B5800` i wszystko poza fazami dostaje generator lokalny; **na czas pętli okna otwartego w fazie** kontekst jest `Live`, więc też lokalny (§3.3). [Z, WP-10b]: w N1 3 946 losowań wspólnych równych w każdej powtórce; lokalnie — kod dźwięku w fazie, rysowanie, menu | 10b ✔, 10a ✔ |
| 2 | Ziarno startowe z zegara | [K] | ziarno od gospodarza w `SYNC_GO` (`Det::SetSessionSeed`, dziś woła je sesja testowa) | 10b ✔, 22 |
| 3 | `srand(time)` przy zapisie | [K] | `time` w `0x00414AB8` zwraca bieżący `holdrand` (hak `0x00642A9F`, filtr powrotu `0x00414ABD`): wczytanie przywraca generator z chwili zapisu | 10b ✔ |
| 4 | Losowania w trakcie wczytywania (m.in. z `0x0047EF70`); w obozie `Initialize` skryptu przed odczytem | [K, audyt; K, WP-30c §7]; [Z, WP-10b] F1: 0 losowań między `srand` wczytania a pierwszym taktem, 76 przy budowie poziomu przed tym `srand` | faza „wczytywanie” wspólna, `holdrand` z CRC pliku na wejściu (`Det::PhaseEnter`), także dla `Initialize` przed odczytem w każdym nowym `RHGame` (hak `0x004C3740`) [Z, WP-13: F2 166, F1 65, obóz 26 wspólnych losowań, równe w A i B] | 13 ✔ |
| 5 | **Animacja zoomu zamraża logikę** | [K] §2.12 | WIDOK TAKTU: `[E+0x4790]`, `[E+0x4791]` = 0 na czas `o_EngineTick`, potem przywrócone — w co-op świat nie staje przy zoomie [Z: powtórka z kółkiem co 200 taktów równa] | 10b ✔ |
| 6 | **Rozkazy kamery kończy rysowanie; symulacja czyta i pisze pola kamery** (`[E+0x4719]`, `[E+0xD8]`, cele kamery i zoomu; prostokąt widoku w `0x004D90B0`, przycięcie celu w `0x005758D0`) | [K] §2.12 | **blok kamery sesji** (§4.2): wspólne wartości w fazach symulacji, rozkaz z `[E+0x45AC]` kończony po takcie (`vtbl[3](0,1)`) i pole zerowane — rysowanie już nic nie kończy; lokalna kamera dostaje tylko cele i dojeżdża sama. [Z, WP-11c]: N4 bez kamery sesji przy dwóch widokach lokalnych — rozjazd w takcie 130, z nią równe; A1.2 (h) ×10 | 11c ✔ |
| 7 | **Kolejność dróg według prostokąta widoku** | [K] §2.11; [Z, WP-10b] prostokąt gry ważny w każdym kroku N1 | hak `0x005532A0` podaje prostokąt z `+0x10 = 0`: wszystkie zlecenia klasy 3, kolejność zgłoszeń | 10b ✔ |
| 8 | Wątek drogi: wynik zależy od szybkości procesora; start wątku — po wczytaniu **i w takcie** (`0x004D28E0`) — zleca zadanie poza hakiem | [K] §2.11; [Z, WP-10b] czekanie potrzebne ~10 razy na 3 000 taktów, ≤ 0,15 ms | hak `0x005532A0`: czekaj przed oryginałem (stan ≠ 2, 4) i po nim; hak `0x005546E0`: czekaj po każdym starcie wątku; to samo czekanie na wejściu fazy poleceń (limit 5 s + log) | 10b ✔ |
| 9 | Najechanie liczone w rysowaniu zapisuje pola elementu (`[el+0x92]`, `+0xA0`, `+0xA4`) | [K]: czytają je tylko funkcje rysujące, kliknięcia nie; `+0xA0` / `+0xA4` są w pliku zapisu (`0x00462330`), `+0x92` nie [K, WP-30b §3.4]; związek z rozjazdem cam [N] | pola ulotne: migawka po takcie (700), przywrócenie przed fazą poleceń (400), poza haszem lekkim i w masce haszu pełnego; najechania w poleceniu nie ma; pierwsza faza poziomu bierze je „jak zastane” — po wczytaniu migawka `Det::VolatileSnapshot` (WP-13) | 11b ✔, 12 ✔ |
| 10 | Strefa `[E+0xC8]` i reszta zbioru F zmieniane w rysowaniu i przy wczytaniu | [K] §3.2 | F na gracza; kopia robocza między taktami; po wczytaniu wartości kanoniczne | 31a |
| 11 | Testy trafienia po liście rysowania `E+0x48FC` | [K]: lista nie zależy od kamery, ale powstaje tylko w rysowaniu (`0x004D1D00`) — z pozycji pośrednich, czasem sprzed ostatniego taktu; usunięty element w niej zostaje. Slot `+0x18` czyta stan taktu, nie rysowania gry [Z, WP-11a]. Scalanie `E+0x4998` z `E+0x49D8` nie zależy od adresów: przy równej głębi porządek po id `[el+0xC]`, głębię pisze symulacja [K, WP-30b §6]; [N] wartości NaN | `0x004D1D00(E)` na początku fazy poleceń (etap 300), po oddaniu nadpisań `MotionSmooth`, i po pętli okna w fazie; plan B §4.4. [Z, WP-11a / WP-11b]: slot `+0x18` czyta punkt zaczepienia i animację sprite'a — rysowanie gry ich nie pisze (§2.18); lista z ostatniej klatki różniła się od zbudowanej od nowa tylko w takcie 0 po wczytaniu (pusta) | 11a ✔, 11b ✔ |
| 12 | Zanik podświetlenia `+0x480..+0x48C` (krokowany przy każdym narysowaniu postaci) | [Z]; WP-01b: nagranie ↔ powtórka w drugim lustrze różnią się w 14–40 taktach (klawisz bohatera przy odsuniętej kamerze — postać pojawia się na ekranie w innym takcie) | **hasz lekki bez `+0x480 / +0x488 / +0x48A / +0x48C`**, maska haszu pełnego; dla plików sondy `coop_compare.py --cosmetic-ok` (zrzut co takt) | 10b ✔, 12 |
| 13 | Flagi ruchu `+0x70/+0x71` (oczekujący ruch / droga) — stawia je logika, wykonuje i kasuje w takcie `0x00464230` (**wykonanie ruchu, nie rysowanie** — poprawka wersji 2.4), a **rysowanie zeruje je człowiekowi z `[el+0x12] = 0`** w każdej klatce (`0x004917E9`, `0x00486AE9`); rysowanie sortuje listę `E+0x49D8` według głębi | [K + Z, WP-11a §5.1, WP-11b §2.3]; głębię `[S+0x1C4]` pisze tylko symulacja; w N1 / N3 nikt flag nie stawia | migawka po takcie (700) i przywrócenie przed fazą poleceń (400) **+ skutek jednej klatki** (elementom listy rysowania z metodą `0x00491570` / `0x00486A80` i `[el+0x12] = 0` flagi = 0) — samo przywrócenie zmieniłoby grę wobec jednoosobowej; test celowany: bez poprawki rozjazd w takcie 101, z nią równo; `Tick` chodzi po `E+0x48D8` sortowanej po id | 11a ✔, 11b ✔ |
| 14 | Logika czyta listę zaznaczonych | [K] | w takcie lista = suma w kolejności: numer gracza, potem kolejność zaznaczania; na końcu „niczyje” | 31a |
| 15 | Logika wysyła zdarzenia przez tłumacza — także o konkretnym bohaterze i także w fazie poleceń (np. 18(0) z uchwytu zaznaczenia z zastąpieniem, `0x004DC331`) | [K] §2.13; [K, WP-30c §2] | trasowanie w haku `0x005460C0` (§3.2): właściciel bohatera / wszyscy / świat; w poleceniu gracza p „światem” jest tłumacz p, a zdarzenie z argumentem 0 z uchwytu jego zdarzenia zostaje w widoku p; pola F neutralne w takcie | 10a ✔, 31a |
| 16 | Pozostałe odczyty kamery, viewportu, zoomu, tłumacza w takcie | [K] znane miejsca: §2.12, §2.13; [N] przez metody wirtualne | **pułapki sprzętowe** (§4.3): lista odczytów pusta poza zneutralizowanymi — **A1.6 ✔** (WP-11c na N1 / N3 / N4, G0 także na N2: 0 nowych miejsc w oknie E) | 11a ✔, 11c ✔ |
| 17 | Słowo sterujące x87 | [K] `0x027F` z kodu (§2.8); [Z] `fsqrt` i `pow` zależą od precyzji; [Z, WP-10b] w działającej grze z `Renderer=1` zawsze `0x027F` (`forced=0`); `Renderer=0` [N] | `0x027F` wymuszane na wejściu każdej fazy symulacji (polecenia, takt, wczytywanie, `PostInitialize`, po pętli okna w fazie); uzgodnienie wymaga `Renderer=1` | 10b ✔ |
| 18 | Instrukcje przestępne x87 na różnych procesorach; na procesorze hybrydowym także między rdzeniami P i E | [Z] PC użytkownika (i9-9900K) policzony; partner [N] | G1a (tabela — czeka na plik partnera), G1 (powtórka); plan B §4.6; przy różnicy między rodzajami rdzeni — wątek gry przypięty do jednego rodzaju | 03, 14, 15 |
| 19 | Kolejność według wskaźników, niezainicjowana pamięć | [N]; s4 [Z]; [Z, WP-12 §4 pkt 4, WP-12b §2.4]: w strumieniu `Serialize` są surowe wskaźniki (`+0x4788` / `+0x478C`, struktura `0x0048B939`, człowiek `+0x1D8`, elementy sekwencji, `+0x6BC` bloku NPC `0x0048B8E8`, trzy wskaźniki `0x00586B44`) i bajty niezainicjowane (u16 `+0x4EA` `0x0048B93E`, rekord SI `+0x10` `0x0040F4F7` — bajty stosu, zlecenie drogi `+0x02` `0x0055B08E`) — symulacji nie zmieniały (hasz lekki, losowania równe) | wycięte z haszu pełnego; tłumaczenie wskaźnik → id przy resync [N] — WP-42; długie testy z różnymi kamerami; G1 | 11a ✔, 12b ✔, 33, 42 |
| 20 | **Logika czeka na dźwięk: koniec kwestii mówionej z właścicielem** (np. „Hm?” strażnika) zgłasza logice aktualizacja dźwięku w czasie rzeczywistym — `0x005A97A5` → `właściciel->vtbl[0x9C]`, u żołnierza `0x0048ED90`: stan AI `+0xC9C` z powrotem `0x79` (§2.9). **Wpis z wersji 2.2 („logika na dźwięk nie czeka”) był błędny** — WP-30b sprawdzało wyniki funkcji dźwięku, nie wywołania zwrotne z aktualizacji | [K + Z, WP-10b §2, §5 pkt 1]: rozjazd w takcie 739 przy takcie 5 ms; dżingiel `0x005A88E0`, kopia kamery w menedżerze dźwięku, opcja `[snd+0x20B]` do logiki nie wracają, innych wywołań zwrotnych nie ma [K]; słuch NPC — poz. 33 | **hak `0x005A8B70`**: w co-op kwestia kończy się dla logiki od razu, jak w grze z wyłączonym dźwiękiem (`0x005A8CE9`); gracz słyszy ją w całości; `co voice game` = oryginał. A1.1 przy 5 ms i obciążeniu ✔; A1.2 (f) ✔ i A1.4 ✔ (WP-12, G0: bez haka powrót SI różni się o 104–141 taktów między 40 i 5 ms, z hakiem o 0). Alternatywa (§12 domyślne 18): koniec kwestii w symulacji po liczbie taktów z długości w banku dźwięku (`0x005A93E0`) | 10b ✔, 11a ✔, 12 ✔ |
| 21 | Ustawienia moda i gry | §4.5; [Z] A1.2 (c), (d), (h) — rozdzielczość, HD, klatki pośrednie, VSync, „lupa” — bez rozjazdu (WP-11a–11c, G0) | uzgodnienie + testy niezależności; wyjątek: pas `FullHeightView` × `UIScale` (poz. 38) | 11a ✔, 21c |
| 22 | Różne pliki gry, inny język | — | uzgodnienie (§4.7) | 21c |
| 23 | Okna: pętla okna otwartego w fazie symulacji (klawisze przez tłumacz, rysowanie z krokiem kamery, `rand()`); okna z wyborem | [K, WP-30b §1]: rozmowa, tekst, „Debrief” bez wyniku; okno komunikatu = potwierdzenia: „tak” → kat. 0 kod 41 / 42 / 44, „nie” bez śladu, pytanie otwiera rysowanie u każdego; okno z przycisku HUD — tylko u klikającego [K, WP-30c]; pytanie, menu pauzy, mapa kampanii, podsumowanie — z wejścia albo `Run`; [Z, WP-10a] okno z danych poziomu otwarte w takcie: pętla w `Live`, takt idzie dalej po zamknięciu | `OnDialog` w każdej fazie: kontekst żywy na czas pętli (§3.3); pytanie okna z `Tick` tylko u gospodarza, „nie” = `CONFIRM_CLOSE` (§5.5); okna z HUD i mapa — tylko gospodarz; siatka: resync | 10a ✔, 41b, 40, 42 |
| 24 | Interfejs woła symulację z pominięciem zdarzeń (portrety, panele, obóz) | [K, WP-30b §4]: drogi z §2.16 i §2.14; obóz [K, WP-30c §2–§5]: pięć przycisków (ikona → skrypt, V, mapa ×2, przewijanie — lokalne), reszta HUD idzie przez tłumacza | `HUD_HERO_STATE`, `HUD_PANEL_ACTION` (misja), `CAMP_ACTION(SEND)` (obóz, każdy gracz), V / mapa — gospodarz poza ramką + SYNC, zapis „Sherwood” = `SAVE_POINT` gospodarza; **bariera zapisu** na haszu pełnym łapie resztę — każde naruszenie = nowy rodzaj polecenia albo blokada. [Z, WP-12, G0]: A1.3 — 3 042 sprawdzenia z interfejsem, jedyne naruszenie = próba kontrolna przycisku portretu `panel+0x5FC` | 12 ✔, 32, 41a, 61 |
| 25 | Polecenia testowe harnessu zmieniają grę lokalnie | [K] | w testach co-op tylko przez `co …` | §9 |
| 26 | Zegar w logice | [Z] zero odczytów | tryb przyspieszony to potwierdza | — |
| 27 | Symulacja poza `Tick`: uchwyty poleceń wykonują rozkazy i krok sekwencji; `PostInitialize` z `Run` po rysowaniu | [K] §2.1, §2.13 | faza poleceń jest fazą symulacji (zapora RNG, słowo x87, blok kamery sesji); hak `0x00404570` — kontekst `PostInit`, przed taktem 0 (bramka 250), H0 po nim [Z, WP-13: N2 z odprawą w `PostInitialize`, A1.2 (i) ✔] | 10a ✔, 10b ✔, 13 ✔ |
| 28 | Zapis gry zmienia stan: usuwa zakończone sekwencje (`0x0058A430`), resetuje tłumacz z `E+0x68`, przerywa zoom; liczy strefę pod lokalnym wskaźnikiem `E+0xC4..0xCC`, zeruje `[E+0x48D0]`, czyści `E+0x4AB0` | [K] §2.2; lista sekwencji jest zapisywana **bez filtra „zakończona”** [K, WP-30b §3.2] | zapis jako polecenie sesji `SAVE_POINT` w tym samym takcie u wszystkich (wolno go wykonać po `o_EngineTick`, byle tak samo wszędzie) — WP-13 ✔: zapis wprost, bez bramki `0x004C7C90` (czyta LOKALNY stan animacji zoomu), licznik `[0x006C0BCC]` przywracany; A1.5 (a) ✔ — `SAVE_POINT` przy czekającym wyniku drogi, hasz pełny równy wzorcowi w każdym takcie; przed haszem pełnym zawsze `0x0058A430`; skutki gałęzi zapisu po haszu cofane (§4.3) | 12 ✔, 13 ✔, 41a |
| 29 | Słuchacz RHGame wysyła zdarzenia do silnika (kod 8 z uchwytów kodów 1 i 3 / 4) | [K] §2.6 | RHGame wykonywany dla poleceń każdego gracza na każdej maszynie | 10a, 31b |
| 30 | Blok `Tick` `0x004C7633` czyta `[tr+0x1F]` i pisze F oraz tłumacz | [K] §2.13; [Z, WP-10a] wykrycie i odtworzenie dla gracza działają (`co tickblock replay`); przypadek wygranej walki [N] | w takcie nieaktywny (tłumacz świata); do WP-31a pominięty, od WP-31a odtwarzany dla gracza razem z jego F (§3.2) | 10a ✔, 31a |
| 31 | Mod przelicza wskaźnik i ślad gestu lokalnym stanem „lupy” i pisze tłumacz przez `[0x6C0C4C]` / `E+0x68` | [K] §2.10 | w kontekście polecenia przeliczenia wyłączone, pozycje w pikselach klatki; mod bierze żywy tłumacz z fasady (gałąź HD [N]) | 00 ✔, 10a ✔ |
| 32 | Akcje „cała drużyna” (kat. 2 kody 1, 3, 4, 10 z argumentem 0) chodzą po wektorze drużyny, nie po zaznaczeniu | [K] §2.6 | przy wykonaniu rozwijane na bohaterów trzymanych przez gracza, który je wydał | 32 |
| 33 | **Słuch strażników zależy od dźwięku**: szum otoczenia `0x0048A830` (krok NPC w takcie) liczony ze źródeł dźwięku, które rejestruje i włącza rysowanie (tylko przy włączonym dźwięku), a wyłącza aktualizacja FMOD w czasie rzeczywistym | [K, WP-30b §5.2] §2.9. **W danych tej gry nieczynna** [Z + K, G0 §3]: każde źródło ma zasięg 0, szum ze źródeł zawsze 0 (733 658 obliczeń na 10 poziomach); `s5 cam` sondy to nie ten kanał (WP-11a: N1 z oryginalnym szumem i kamerą w rogu równe nagraniu; przyczyna 2026-11-19 — najpewniej zapora RNG albo tłumacz świata / blok widoku, [N]) | hak `0x0048A830` — wariant „stała” (WP-10b ✔), równoważny oryginałowi; zostaje jako zabezpieczenie (§12 do potwierdzenia pkt 7); `co noise game` = oryginał; A1.4 ✔ | 10b ✔, 11a ✔, 12 ✔, G0 ✔ |
| 34 | **Profil wpływa na symulację**: trudność `[profil+0x1C]`, `+0x53` (znaczniki 5–7 i ich losowania) — zapis tego nie niesie; `+0x51` nie (żaden skrypt nie woła #184) | [K, WP-30b §5.1; K, WP-30c §9] §2.17 | `SYNC_GO` niesie pola gospodarza `+0x1C`, `+0x53`, klient wstawia je do profilu w pamięci na czas sesji (`Sync::InsertProfile`, WP-13 ✔; bez nich rozjazd od taktu 1186); `+0x51` poza haszem pełnym (WP-12) — wypada; zmiana opcji w sesji — blokada u klienta, SYNC u gospodarza | 13 ✔, 22, 41a, 41b |
| 36 | **Stan sporny: rysowanie pisze, polecenie czyta** — sprite `S+0x193` (test trafienia co do piksela `0x005B9E30` bierze ostatnio narysowany obraz), prostokąt `S+0x1A0..0x1B0` (ramka zaznaczania), kolejność `RHTitbits` (losowania rodzajów 5 / 6 po indeksie) | [K + Z, WP-12 §4, WP-12b §2] §2.18; wcześniej nieznany — A1.2 go nie złapało, widział go dopiero hasz pełny | przed każdą fazą poleceń i po pętli okna w fazie (etap 395, `coop_contest`): `S+0x193 = 1`, prostokąty PC / NPC z `0x005B9CE0`, `0x005C72A0` jak przez klatkę; pola czytane tylko przez rysowanie — LOKALNE, poza haszem. Migawka po takcie odrzucona (zmieniała ramkę zaznaczania N1 w takcie 1085). Test celowany: bez poprawki klik `n1s` w takcie 136 nie trafia; hasz pełny równy między procesami przy 40 / 5 ms, w HD i z klatkami pośrednimi. Kolejność `RHTitbits` bez rozjazdu w nagraniach (brak rodzajów 5 / 6) [N] | 12 ✔, 12b ✔ |
| 37 | `MotionSmooth` moda nadpisuje pozycje i punkt zaczepienia sprite'a (`0x0055F290`) na czas klatki | [Z, WP-11a §5.3] | strażnik (etap 300): nadpisania nieoddane przez klatkę są oddawane przed fazą poleceń (`MotionSmooth::CoopRestorePending`, WP-INT tylko w budowie ON); test celowany „klatka przerwana”: bez strażnika rozjazd w takcie 2 | 11b ✔ |
| 38 | Kamera sesji zależna od lokalnej konfiguracji: odczyt pliku przycina kamerę widokiem lokalnym (§2.2); przycięcia `widescreen_patch` w takcie czytają pas `FullHeightView` × `UIScale` (§2.18) | [K + Z, WP-11c §7 pkt 5, WP-12b §7, WP-13 §2.3] | kamera sesji z bajtów pliku, kanonicznie 1280 × 720, zoom 1, bez pasa (WP-13 ✔; N3 w HD równe). **Zrobione (WP-INT-1)**: pas kanoniczny (80) w kontekstach `≠ Live` (`SetCoopSimBand` w `widescreen_patch.cpp`, §3.8); warunek pasa w `HELLO` usunięty (protokół 4); pas 160 ↔ 80 równo [Z]; przebieg kontrolny z pasem lokalnym (`SHERWOODFIX_COOP_LOCALBAND=1`) nie dochodzi do dolnej krawędzi [N] | 11c ✔, 13 ✔, INT-1 ✔ |
| 39 | Pierwsza klatka tła okna otwartego w fazie rysowana przed `OnDialog` — krok kamery na bloku sesji, `rand()` rysowania z generatora wspólnego, ewentualne zdarzenie zoomu przez tłumacz świata | [Z + K, WP-11c §7 pkt 4] §2.18; dziś deterministyczne (N4 w 1280 i HD równe) | **Zrobione (WP-INT-1)**: punkt fasady `Coop::OnBackdrop` w `timing.cpp` wokół `RenderFrame(0, 0)` tła okna — tło rysuje się w `Live`, obserwatorzy (`det`, `trap`, `view`, `cam`, `barrier`, `contest`) odkładają fazę jak przy pętli okna. Skutek: powtórka nagrania sprzed WP-INT-1 z oknem w fazie może mieć inną liczbę losowań wspólnych [N, N4 nie powtarzane] — na każdej maszynie tak samo | INT-1 ✔ |
| 40 | H0 zależy od drogi wczytania: `S+0x184` (bieżąca klatka animacji sprite'a) różna „w miejscu” i „z nowym `RHGame`” | [Z, WP-13 §4.3] | `Hash::DeepLoad` maskuje `S+0x184` tylko w H0 (takt 0 ustawia ją od nowa przed odczytem); SYNC porównuje `core` + kamerę (G0 ✔) | 13 ✔, G0 ✔ |
| 41 | **Element sekwencji (vtable `0x00679D88`) ze śmieciami sterty w `+0x90` / `+0x74`**: 9 z 10 konstruktorów nie ustawia `+0x90` (tylko `0x00588770`), `+0x74` ustawia tylko `0x005885E0`; `0x004165E0` (pozycja członka szyku dowódcy grupy) wybiera koniec albo początek odcinka po `cmp word [seq+0x90], 0` → wiadomość SI `0x2D` albo nie — każda maszyna ma inną stertę (rozjazd startu SA w takcie 516, WP-22). Hasz to ukrywał: WP-12 wyciął oba pola jako „śmieci” | [Z + K, WP-INT-1 §1] | haki na 10 konstruktorach: `+0x74 = +0x90 = 0` przed oryginałem (`coop_det`, `co det` `seqZeroed=`); wycięcia `0x005899B8`, `0x00589A23` z haszu usunięte. 3 / 3 SYNC startu SA bez różnicy (≥ 1 866 taktów) | INT-1 ✔ |
| 42 | **Śmieci sterty w nowych obiektach** (strzała / kamień `el+0x74`, sprite `+0xF8 / +0xFC / +0x11C / +0x190 / +0x1CC`, węzły toru strzału `0x004B777F`, obiekt toru `0x00521210`) — `core` różny przy równym lekkim | [Z, WP-31b §3 poz. 3] | `operator new` gry `0x006428B5` zeruje każdy blok (`coop_det`, tylko co-op włączony; N1 / F2 bez akcji — `core` jak przed) | 31b ✔ |
| 43 | **Akcje uzbrajane — rysowanie liczy wejście symulacji**: werdykt podglądu `E+0x471A` (czytają funkcje akcji trybów 4, 5, 11, 17, 19), celowanie z rysowania obraca pierwszego zaznaczonego (`S+0xD8`, `S+0x184..0x189`, `+0x13C`, `+0x148`), najechanie `0x004DD410` + `0x004C9DA0` w trybie akcji dawały bohaterowi nowy ruch; typ obiektu `[[E+0x4724]+0xB0]` wspólny przy trybie kursora na gracza (awaria `0x004D9844`) | [Z + K, WP-31a §7, WP-31b §2–§3] | typ obiektu w F gracza (`coop_view`); `ClickPreview` (najechanie w punkcie świata polecenia, `F_STILL` nadawcy); pola celowania w migawce `coop_det` (700 → 400); wywołanie z rysowania pominięte w trybie akcji + `FramePreviews` w fazie poleceń. Koszt: podgląd akcji odświeża się raz na takt z opóźnieniem D. Sprawdzone akcje 17, 6, 1; pozostałe id [N] | 31a ✔, 31b ✔ |
| 44 | **Bajty niezainicjowane w HE**: `0x0056DF86` (u16 `+0x0E` bloku 16 B), `0x00521864` / `0x00521AB5` (`[obj+0x38]` klasy `0x00678B54` — pamięć podręczna, getter `0x005222E0` zawsze ją przelicza) — `core` różny, lekki równy | [Z + K, WP-22 §5 pkt 1, WP-INT-1 §2] | wycięte w `coop_hash` (`kSiteCuts`) po sprawdzeniu czytelnika — `core` każdego poziomu inny niż w budowach do WP-22 (stare `_deep.txt` / `_ls.txt` nie są odniesieniem) | INT-1 ✔ |
| 45 | **Inne wycięcia „śmieci” mogą kryć czytelnika** (jak poz. 41): `0x0048B93E`, `0x0040F4F7` (u16 `+0x10` rekordu SI), `0x0055B08E` (u16 `+0x02` zlecenia drogi), `0x0041500D`, sekwencje `+0x3C / +0x8C / +0x94`, `0x0048B8E8`; śmieci stosu kopiowane do danych gry (`0x004165E0` — górne u16, konstruktor wiadomości SI `0x0041A930` `+0x10..+0x1B`, `+0x24..+0x2B`) | [N, WP-INT-1 §8 pkt 2–3] | pułapka odczytu na każde wycięte pole w N1–N4 i SA (§9 pkt 19) | 42 |
| 35 | Konsola deweloperska (kat. 0 kody 36 / 37): polecenia zmieniają symulację wprost, natywna #23 | [K, WP-30b §2.2]; żaden skrypt nie woła #23 [K, WP-30c §9] | kody 36, 37 — BLOKADA; oszustwa tylko przez `co cheat` | 10a ✔ |

### 4.2 Kamera sesji (WP-11c ✔)
WP-30a Q13 rozstrzygnęło pytanie z wersji 2: krok kamery z rysowania **zmienia** pola, które takt czyta
(`[E+0xD8]`, `[E+0x4719]` → `0x005C7AC0`; `[E+0x45AC]` → wykonawca rozkazów), a symulacja sama czyta kamerę,
viewport i zoom (`0x004D90B0`, `0x005758D0`) i pisze cele. Sam hak `0x004CDFC0` niczego by tu nie załatwił —
zamiast niego sesja ma **własną, wirtualną kamerę**:

- **Blok kamery sesji** (wartości wspólne, zmienia je wyłącznie symulacja): `E+0xD8` (śledzony element), `+0x4719`
  (flaga śledzenia), `+0x45AC` (czekający rozkaz), cele `+0x4748`, `+0x4750`, `+0x4758`, `+0x4764`, `+0x45B0`,
  `+0x45B4`, a obok to, co w takcie piszą śledzenie i rozkazy: `+0x476C`, `+0x477C`, `+0x48D0`; do tego pozycja
  kamery sesji oraz stały viewport i zoom sesji — **kanonicznie 1280 × 720 przy zoomie 1,0** (widok świata obu
  konfiguracji laboratorium), te same na każdej maszynie. Poza blokiem (lokalne): animacja zoomu (`+0x4768`,
  `+0x4790/1`, `+0x48C0`), przewijanie (`+0x4774`, `+0x48B8`), kopia kamery `+0x4740`.
- **Na wejściu taktu, wczytywania i `PostInitialize`** blok i kanoniczna trójka kamera / viewport / zoom są
  wstawiane do `E`; `0x004D90B0` (prostokąt widoku, środkowanie) i `0x005758D0` (przycięcie celu, w skrajnym
  przypadku zoom 1,0) liczą wtedy wszędzie to samo. **W poleceniu gracza p** stoi blok widoku z polecenia (§3.3)
  i blok sesyjny bez trójki.
- **Na wyjściu z fazy** różnica względem wejścia to rozkazy kamery wydane przez symulację. Rozkaz z `[E+0x45AC]`
  jest kończony (`vtbl[3](0, 1)`) i pole zerowane — **rozkaz kamery kończy się w takcie, w którym został wydany**
  (przerywniki nie czekają na przelot kamery, „przeskakują”); kamera sesji przyjmuje cel od razu. Do widoku
  lokalnego trafiają tylko **cele** przeliczone na lokalny viewport i zoom: punkt świata do pokazania (ruch albo
  skok), cel zoomu, element do śledzenia albo koniec śledzenia. Lokalna kamera dojeżdża krokami `0x004CDFC0` z
  rysowania; cokolwiek ta funkcja skończy albo wyzeruje, dotyczy już tylko kopii lokalnej.
- Zmiana kamery będąca skutkiem samego polecenia (kat. 2 kody 17 / 19 — środkowanie na bohaterze) zostaje u
  nadawcy, jak w §3.3; odróżnienie jej od skoku wydanego przez rozkaz wykonany w tym samym poleceniu: [N] → WP-31b.
- Zdarzenia zoomu, które krok kamery wysyła sam (kat. 0 kody 5 / 6), są lokalne jak każdy zoom.
- Znacznik typu 8 w `E+0x4668` widzi w takcie sesyjne `[E+0x4719]` / `[E+0xD8]` — jego los jest ten sam wszędzie.
- **Pętla okna w środku fazy** (§3.3) rysuje tło z krokiem kamery `0x004CDFC0`: na jej czas blok kamery sesji jest
  odkładany i wstawiana jest kamera lokalna (wywołanie zwrotne `OnDialog` z `coop_cmd`), inaczej krok kamery
  skończyłby rozkaz z `[E+0x45AC]` po tylu klatkach, ile trwało okno [K, WP-30b §1.5].
- **Jak zbudowane** [Z, WP-11c §2]: etap 350 (blok lokalny na bok, sesyjny do `E`; trójka zostaje żywa — każde
  polecenie wstawia własną), 505 (trójka sesji na `o_EngineTick`), 600 `kCamAfter` (rozkaz kończony: pole zerowane,
  potem `vtbl[3](0, 1)`, łańcuch do 8; kamera sesji bierze cele od razu; reguła kroku kamery „śledzony NPC leży →
  śledzenie wyłączone” raz na takt; widok lokalny dostaje cele przeliczone `0x005758D0` / `0x004D90B0` na lokalny
  viewport i zoom). Skok (typ 7, #20) przechodzi do widoku lokalnego przez środek widoku sesji — przy krawędzi mapy
  traci punkt surowy (ruch niesie `+0x4750`, bez straty).
- **Wczytanie** [Z, WP-11c §2.3, WP-13 §2.3]: kamera sesji z **bajtów pliku** (`E+0x4738..0x475F` łapane hakiem
  `0x005F52B0` przez `Hash::SetRawWatch`), obcięta kanonicznie jak w grze do 1280 × 720 przy zoomie 1, bez pasa
  interfejsu — ta sama na każdej maszynie (N3 w HD równe). Kamera lokalna w miejscu wraca tam, gdzie gracz ją miał;
  **zoom i „lupa” po wczytaniu jeszcze nie wracają** (WP-22).
- **Skutek dla gracza** [Z, WP-11c §4.3]: przerywnik ze skryptową kamerą biegnie w co-op inaczej niż w grze
  jednoosobowej (rozkazy kamery kończą się w takcie wydania), ale tak samo u każdego (§12 domyślne 5).
- **Otwarte**: pas `FullHeightView` × `UIScale` w przycięciach w takcie (§4.1 poz. 38, §10 R21); pierwsza klatka tła
  okna przed `OnDialog` (poz. 39, R22); natywna #148 (słuchacz dźwięku) czyta w takcie kamerę sesji — dotyczy tylko
  dźwięku lokalnego [N]; rozkaz kamery wykonany w poleceniu (skok przesuwa kamerę żywą, `coop_cmd` decyduje
  „zostaje / wraca”) — WP-31b [N]; przelot kamery w `PostInitialize` na starcie misji [N] — WP-22.
- Wersja pełna (krok kamery sesji raz na takt, przerywniki czekają na przelot) — tylko jeśli tempo przerywników
  okaże się ważne.

### 4.3 Hasz, pułapki, bariera, resync
- **Hasz lekki** (co takt, po `Tick`): pola `Serialize` elementów i ludzi bez wskaźników, pozycja, kierunek,
  animacja, `holdrand`, liczniki tworzenia, wynik `Tick`, plus tabela blokad. 64 bity. **W odróżnieniu od haszu
  sondy — bez pól zaniku `+0x480 / +0x488 / +0x48A / +0x48C`** (hasz sondy je liczy, więc każdy werdykt nagranie ↔
  powtórka w drugim lustrze potrzebuje zrzutu co takt — WP-01b §3) i bez pól ulotnych z poz. 9. Zrobiony w WP-10b
  (etap 800; tabela blokad dojdzie z WP-32). **Nie widzi stanu AI żołnierzy** (baza wirtualna `+0xA44..`, stan
  `+0xC9C`) ani obiektów z listy AI `[0x006C06D4]` [Z, WP-10b §6]: rozjazd AI wychodzi w nim dopiero przez ruch albo
  `rand` (w serii 5 ms po 242 taktach). Drugim, czulszym wskaźnikiem jest plik losowań sesji (`_rand.txt`: takt,
  faza, miejsce, wartość); hasz pełny (WP-12 ✔) obejmuje AI przez `Serialize`.
- **Hasz pełny** (WP-12 ✔, WP-12b ✔): przejście `RHEngine::Serialize 0x004C4570` w trybie zapisu własnym archiwum
  (0x60 B jak obiekt gry, `FILE*` CRT gry na pusty plik w lustrze) z **hakiem stałym** na `0x005F52B0`, który dla tego
  archiwum liczy zamiast pisać, a każde inne przepuszcza; podserializator rozpoznawany po adresie powrotu względem ESP
  wejścia. Kontekst `Live` na czas wywołania (0 losowań wspólnego generatora). Koszt [Z]: N1 ~105 tys. bloków, ~10 ms,
  N3 ~225 tys., ~21 ms — co takt tylko w teście; w sesji H0, resync, co N taktów. **Trzy wartości**: `total` (wszystko
  poza maską), **`core`** (bez stanu spornego: sprite'y `S+0x193`, `S+0x1A0..0x1B0`, segment `RHTitbits` — rekordy
  sumowane bez kolejności) i kamera sesji (`Cam::Session()`). Po WP-12b `total` i `core` są równe między dwoma
  procesami w każdym takcie N1–N4 przy 40 ms, 5 ms, w HD i z klatkami pośrednimi [Z, G0]; wyjątek: przy natywnej
  animacji zoomu (1280) `total` różni się przez 6 taktów po każdym kroku kółka (G0 §6 pkt 1). **Między maszynami
  porównuje się `core` (+ kamerę) — H0 przy SYNC, resync, długie testy; `total` tylko do diagnozy** (G0).
  **H0** = `Hash::DeepLoad()` — ten sam hasz z wyciętym `S+0x184` sprite'ów (§3.5 krok 6).
  **Maska** [K, WP-30b §3.6; rozszerzona i zmierzona w WP-12 §2.1, WP-12b §2.3–§2.4]:
  1. pomijane: kamera `E+0x4738`, zoom `+0x475C`, `+0x4760`, **cały blok `+0x4780..0x48BF`** (0x140 B jednym
     wywołaniem, z surowymi wskaźnikami `+0x4788` / `+0x478C`), `RHMinimap` (`0x00549650`), menedżer dźwięku
     (`0x005A9C50`), `RHGame +0x3558 / +0x3559`, `RHGroundMark` (`0x0051C380` — usuwanie zależy od klatek, zmierzone
     w WP-12), w elementach `+0xA0`, `+0xA4`, `+0x70`, `+0x71` i zanik `+0x480..+0x48C`;
  2. z bloku kamery sesji (§4.2): `+0x4748`, `+0x4750`, `+0x4758`, `+0x4764`, `+0x45B0`, `+0x45B4`, `+0x4719`, `+0xD8`,
     `[E+0x45AC]` — z niego liczone są też znaczniki typu 8 w `E+0x4668`;
  3. z wartości kanonicznych F (albo pomijane): `+0xD4`, `+0x471C`, `+0x4720`, obiekt `[E+0x4724]`, `+0x4D85`,
     `+0x4D88..0x4D97`;
  4. zawsze z tłumaczem świata w `E+0x68` (sześć bajtów tłumacza wchodzi do strumienia; hasz używa kopii obiektu
     świata z pustymi listami, bo `Reset` na końcu jego `Serialize` je czyści) i po wywołaniu `0x0058A430` na każdej
     maszynie (lista sekwencji jest zapisywana bez filtra „zakończona”; [Z] pierwszy hasz w poziomie usuwa ~70–80
     zakończonych sekwencji, powtórki z haszem w każdym takcie są równe nagraniom bez niego);
  5. doszło w M1: pola F i L `E` po wskaźniku (`+0x6C..+0x74`, `+0x88..+0x93`, `+0xC4..+0xCF`, `+0x471A..+0x4727`,
     `+0x4738..+0x477F`, `+0x48C0..+0x48D3`), odnośniki zapisywane jako id (`E+0x471C`, `+0x4720`, `+0xD8`, `+0xD4`,
     `+0x4D94`, `+0x45AC`), całe podserializatory obiektu uzbrojonej akcji i akcji na dwa kliknięcia (`0x005DF510`),
     `[pc+0x604]`, `RHTitbits +0x24`, `RHGroundMark` (usuwa tylko rysowanie — LOKALNE, WP-12 §5.6), w elementach
     `+0xA0..+0xA5`; **pola czytane tylko przez rysowanie** — sprite `S+0x18A`, `+0x192`, `+0x19A..0x19D`, animacje
     znaczników rodzajów 1, 2, 9, 13, 14 (WP-12b); **surowe wskaźniki i bajty niezainicjowane** z §4.1 poz. 19;
     **licznik programu skryptu SI** (`0x00415403`) w postaci kanonicznej: brak poleceń → `FFFF`, surowe przesunięcie
     → `FFFE` + wartość, wskaźnik w skrypcie punktu trasy → (numer punktu, przesunięcie), inaczej `FFFD` (WP-12b §2.3).
     Wskaźniki są wycięte, nie tłumaczone na id — przy resync [N], WP-42.

  Skutki uboczne gałęzi zapisu są po haszu cofane: `Reset` tłumacza (na kopii), przerwanie zoomu (flagi zoomu 0 na czas
  wywołania — gałąź się nie wykonuje), `ScreenToWorld` i strefa pod wskaźnikiem `E+0xC4..0xCF`, `[E+0x48D0]`, listy
  `E+0x4AB0` i `0x006C0FE8` (zamieniane na puste wartowniki), `[0x006C0A86]`, `[0x006C0784]`, **`[0x006C0BCC]`**
  (§2.2), kursor znaczników `E+0x4694..0x469F`, pola widoku `E+0x4740..0x4747`, `E+0x4760`, `E+0x4768`, `[E+0x48C0]`,
  `[E+0x4790..0x4793]`, `E+0x45AC`; po każdym haszu kontrola `E`, `RHGame` i `.data` gry. `Campaign.bck` do haszu nie
  wchodzi (w obozie jest po każdym wczytaniu inny, §2.14). Spis bloków (`SHERWOODFIX_COOP_DEEPCENSUS=T`, `cendiff2.py`)
  wskazuje różniące się bajty.
- **Pułapki sprzętowe** (tylko test; WP-11a ✔, `coop_trap`): rejestry DR0–DR3 wątku gry (metoda `SetThreadContext`
  działa w WoW64) i procedura wektorowa, okna C (faza poleceń), E (`o_EngineTick`), A (części „po”), L (między taktami,
  tryb `always`). Cztery pola naraz, dziewięć grup na zmianę co takt (`co trap list`); koszt pomijalny (24,5–25,1
  taktu/s). Wynik — §2.18; **A1.6 ✔** na N1–N4 (G0).
- **Bariera zapisu** (WP-12 ✔, `coop_barrier`): hasz na końcu taktu T (etap 850, z częściami „po” — także 600
  `coop_cam`, który kończy rozkazy i wykonuje dalszą sekwencję) i przed fazą poleceń T+1 (etap 299) muszą być równe —
  naruszenie = inny hasz lekki albo inny `core`; zmiana samego stanu spornego jest liczona osobno. Nie porównuje po
  wczytaniu ani w pierwszej fazie poziomu. Tryb `light` ~0,3 ms na takt, `deep` — dwa hasze pełne; `passes` wskazuje
  przebieg pętli, który zmienił stan; części (`DiffParts`) — element, sprite, podserializator. Próba kontrolna:
  `co barrier hud press N` (kod przycisku portretu `panel+0x5FC`).
- **Rozjazd**: każda ramka niesie hasze wszystkich taktów wykonanych od poprzedniej ramki (zwykle jeden; przy spadku D
  kilka), każda maszyna porównuje je z własnymi (pierścień 512 taktów) i zna **pierwszy różny takt** z samych ramek
  (`Lockstep::FirstDivergence()`, zgłoszenie `Divergence`) [Z, WP-20 L6]; `HASH_RING` zostaje do diagnostyki. Dalej:
  zrzut elementów u obu we wspólnym przyszłym takcie, hasz pełny (`core`, części `DiffParts`) do wskazania winnego,
  SYNC ze świeżego zapisu. Limit 3 resync na minutę, potem pauza z komunikatem.
- **Leczenie rozjazdu — zbudowane (WP-22, WP-LAN-3; część WP-42)** [K + Z]:
  - `Lockstep::PollMismatch` daje **każdy** różny takt (pierścień 64), nie tylko pierwszy (`Divergence` przychodzi raz na
    gracza i epokę — w teście LAN 3 87 późniejszych różnic przeszło bez reakcji). Sesja dzieli je na lekkie i z rdzeniem.
  - Gospodarz: **różny takt lekki = SYNC** w dowolnej chwili epoki; **sam rdzeń** (`core` różny, lekki 24 następnych
    taktów równy) = **jeden SYNC na poziom** — prawdziwą różnicę, której hasz lekki jeszcze nie widzi (np. SI), to leczy, a
    śmieci w bajtach (jak w HE) wracają po nim i drugiego SYNC-u na tym poziomie już nie dostają (licznik `coreOnly=`).
    Limit 5 SYNC-ów rozjazdu na 120 s (WP-22) zostaje.
  - **Zapis danych u obu**: pierścień 256 taktów (polecenia wykonane w takcie — gracz, S/E, kod, długość, bajty —, hasz
    lekki, hasz lockstepu, rdzeń). Przy pierwszym różnym takcie epoki każda maszyna pisze
    `<gra>\coop\coop_div_e<epoka>_t<takt>_p<gracz>_ring.txt` (pierścień + części ostatniego haszu pełnego: element /
    podserializator / pole z FNV), a w takcie `((pierwszy + 40) / N + 1) · N` — tym samym u obu — **spis bloków**
    (`…_census.txt`, ~6 MB, tylko 3 pierwsze na uruchomienie). SYNC gospodarza czeka do tego taktu + D + 2 (2–3 s).
    Paczka LAN wkłada `coop_div_*` do `WYNIK_LAN_*.zip`; porównanie: `tools\coop_lan_divdiff.ps1 -A <ring hosta> -B <ring
    klienta>` (różne takty, części, bloki spisu bez `MASKED` i adnotacji wskaźników).
  - Napisy: gospodarz „CO-OP: ROZJAZD STANU - SYNCHRONIZUJE GRE”, klient „ROZJAZD STANU - ZAPISUJE DANE DIAGNOSTYCZNE”, przy
    `SYNC_BEGIN` z powodu rozjazdu „ROZJAZD STANU - GOSPODARZ SYNCHRONIZUJE GRE”; koniec epoki w logu „epoch N's differing
    ticks: X light, Y core”. Test: `co corrupt core` / `co corrupt seed` [Z: `syncrun_20261201_234007_div.txt` PASS].
  - Kontrola `.data` po haszu pełnym liczy osobno kolejki wątku wejścia `0x6C1220..0x6C1274`, `0x6C1300/04` (pisze je inny
    wątek w trakcie haszu) i `_Nilrefs` / `_Nil` drzewa STL `0x6C1030/34` (zmiana przy usunięciu zakończonych sekwencji
    `0x0058A430` — zamierzona, **przywracać nie wolno**); ostrzega tylko o reszcie.
  - Zostaje w WP-42: tłumaczenie wskaźnik → id w strumieniu [N], pułapki odczytu na wycięte pola (§9 pkt 19), wykrycie
    rozjazdu w ≤ 50 taktach i A4.3 z blokadami po resyncu; rozjazd HB z testu LAN 3 — §10 R25.
- Formaty plików haszu i zrzutów — te z sondy; `tools\coop_compare.py` porównuje dwie instancje jak nagranie z
  powtórką (werdykt — §6.1).

### 4.4 Plan B dla celu pod kursorem
Wariant główny: trafienie liczy się przy wykonaniu — z listy rysowania zbudowanej na początku fazy poleceń
(`0x004D1D00`), zaznaczenia gracza i jego tłumacza; żadnego id w poleceniu. Jeśli mimo to trafienia różnią się
między maszynami (pozycja 11): nadawca woła sam test trafienia i wysyła id, a przy wykonaniu funkcja zwraca ten
element. Funkcje „element w punkcie”, wszystkie `thiscall(E, Vec2* świat, int tryb, Element** wynik)`, `ret 0xC`:
`0x004C7D80` (lista rysowania od końca; zwraca 0, gdy nic nie jest zaznaczone), `0x004C7E10` (drużyna `E+0x493C`),
`0x004C7EB0` (wektor `E+0x495C`). Tylko dla rodzajów zdarzeń, dla których pomiar pokazał różnicę.

### 4.5 Ustawienia i funkcje moda a symulacja (ze źródeł)
| Ustawienie / moduł | Czego dotyka | Postępowanie |
|---|---|---|
| `Renderer` | 0 = wrapper GOG (Direct3D 9): możliwa zmiana precyzji x87 | uzgodnienie wymaga `Renderer=1`; słowo x87 wymuszane |
| `Width`/`Height`, `HDView`, `FullHeightView` (`widescreen_patch.cpp`) | viewport, zoom startowy, przycinanie stożków; rozdzielczość z INI wpisywana do profilu przy każdym `0x0055DBB0`; pas `80 × UIScale` w przycięciach kamery — także w takcie (§2.18) | LOKALNE; A1.2 c, j ✔; pas w kontekstach symulacji — §4.1 poz. 38 |
| `SmoothZoom`, `ZoomStep`, `ZoomMax` (`view_zoom.cpp`) | hak `ScreenToWorld`, zoom silnika; bez „lupy” natywna animacja zoomu (poz. 5); `RefreshHud` wysyła kat. 0 kod 9 przez `*(E+0x68)` (pisze `tr+0x26`) | LOKALNE; `RefreshHud` tylko do żywego tłumacza; A1.2 h w obu konfiguracjach |
| `UIScale`, `MapPosition`, `MapDragCamera`, `MapScale`, `MenuZoom` (`ui_scale.cpp`) | mapowanie wskaźnika, ślad gestu (łatka `0x00546A68` działa na każdym obiekcie tłumacza), `Hook_SwingRecognise` (mapuje ślad lokalną „lupą”) | pozycje wskaźnika w poleceniu są w pikselach klatki gry nadawcy; ślad powstaje w tłumaczu gracza na każdej maszynie tak samo; w kontekście polecenia przeliczenia moda są wyłączone |
| `VSync`, `FramesPerTick`, `SmoothCameraScroll`, `SmoothCursor` (`timing.cpp`) | liczba `RenderFrame` na takt | [Z] nie zmienia logiki (s5 nx) — poza kamerą skryptową (poz. 6) |
| `SmoothMotion` (`motion_smooth.cpp`) | pozycje pośrednie i punkt zaczepienia sprite'a na czas rysowania | oddawane w tej samej klatce; strażnik przed fazą poleceń (§4.1 poz. 37, WP-11b ✔); A1.2 (d) ✔ |
| `EdgeScrollSpeed` | prędkość kamery | LOKALNE |
| `HearingRangePercent`, `BufferMs`, dźwięk wyłączony w opcjach | które dźwięki grają — a przez źródła dźwięku także szum otoczenia, który słyszą strażnicy | zapora RNG; hak szumu otoczenia (poz. 33) |
| opcje gry w profilu: trudność `+0x1C`, `+0x53` (§2.17); `+0x51` — tylko wygląd | symulacja; `+0x51` nie | `+0x1C`, `+0x53` — wartości gospodarza z `SYNC_GO` (poz. 34); `+0x51` lokalne |
| `HD*`, `SmoothSprites`, `MinimapHD` (`ddm\*`) | rysowanie | [Z] klatki pośrednie: zero `rand()` |
| `OptimizeFogOfWar`, `UseSSE2Blit`, `ThreadOptimization` | kopiowanie pamięci, pomiar procesora (wynik tylko w konsoli i opcjach [K]) | bez wpływu |
| `QuickSaveKey`, `MouseReportRateHz`, `MouseSensitivity` (`input_fix.cpp`) | wejście lokalne | bez wpływu |
| `save_thumbs.cpp` | rysuje świat przy zapisie | tylko u zapisującego; pola ulotne |
| `test_harness.cpp` | `win`, `ambiance`, `pause` (flaga `+0x1B` przez `[0x6C0C4C]`), zoom silnika | poz. 25; pauza przez żywy tłumacz |

### 4.6 Jeśli tabele x87 się różnią (plan B dla poz. 18)
Porównanie: `x87table.exe compare tools\cooptest\x87\results\i9-9900K.txt <plik partnera>` (WP-03 §6) — werdykt
osobno dla wyniku 80-bitowego, `double` i `float`, z listą klas argumentów.
1. `VERDICT: EQUAL` → sprawa zamknięta dla tej pary komputerów (G1 i tak potwierdza powtórką).
2. Różnica tylko w 80 bitach → nie znaczy jeszcze rozjazdu: gra zapisuje wyniki jako `float` (obrót, kąt) albo
   przepuszcza przez `_ftol`. G1 z długimi nagraniami (3 × 10 000 taktów) mierzy, czy i jak często; rzadkie różnice
   naprawia resync. Liczą się klasy z argumentami gry (`game-*`, `float-0..2pi`), nie brzegowe.
3. Różnica we `float` albo w `pow`, albo rozjazdy częste → WP-15: własne funkcje programowe (napisane w projekcie,
   zwykła arytmetyka IEEE — ten sam wynik wszędzie) zamiast **14 miejsc w kodzie gry** (`fsin` / `fcos`
   `0x005FC9B0`, `0x005FC9B6`, `0x005FCA24`, `0x005FCA2A`, `0x004878EE`, `0x004878F6`, `0x0048791A`, `0x00487922`,
   `0x004864E1`; `fptan` `0x0047B95E`, `0x004A17B2`; `fpatan` `0x005FCB6E`; `fyl2x` `0x0050647C`, `0x00506486`) **i
   dwóch funkcji CRT** (`_CIpow` `0x00643030`, `_CIacos` `0x006432E0`), zakładane tylko w procesie co-op.
   Planowany od razu po wyniku tabel, żeby nie czekać do G1. Rodzin `_adj_fprem` i `_trandisp` nie trzeba ruszać —
   gra ich nie wykonuje (§2.8). Które z tych miejsc należą do logiki, a które tylko do rysowania albo dźwięku
   (np. fazy `0x004878EE…`, `_CIpow` z `0x005B345E` / `0x005B346C`): [N] — WP-15 ustala to na początku i zamienia
   tylko miejsca, których wynik dochodzi do symulacji.
4. Wynik zależny od rodzaju rdzenia (P / E) u któregoś gracza (`compare` wypisze `NOTE: … differs between the
   kinds of core`) → wątek gry w co-op przypięty do jednego rodzaju rdzenia.

### 4.7 Uzgodnienie
Po uwierzytelnieniu (§3.7) `HELLO`: wersja protokołu, identyfikator budowy DLL, `Game.exe` (rozmiar, znacznik czasu
PE, hasz pliku bez bajtu `0x116`, wynik `GameExeSupported`), **identyfikator języka** i zestawienie danych:
posortowana lista (ścieżka, rozmiar) plików `DATA\` bez `Savegame*` oraz `<język>\Data\**`, plus hasz treści plików
logiki (`Levels\**\*.rhm`, `*.scb`, `*.rhp`, `Characters\*.rhs`, `Animations\**\*.rhs`, `Configuration\*`,
`robinhood.dic`, `<język>\Data\Text\**`); `.bks`, mapy, dźwięki, filmy — rozmiar. Dokładna lista: WP-21c. Do tego
słowo x87, model procesora, obraz INI i pola profilu `+0x1C`, `+0x51`, `+0x53` (do logów — wiążące są wartości
gospodarza z `SYNC_GO`, §3.5). Twarde warunki: protokół, budowa DLL, `Game.exe`, zestawienie, język, `Renderer=1`.
`WELCOME` (D, nazwy graczy; numer gracza = miejsce z `AUTH_OK`, żeton powrotu też wydaje transport w `AUTH_OK`) albo
`REJECT` z powodem po polsku.

---

## 5. Przebieg sesji

### 5.1 Włączenie, otwarcie sesji, dołączenie
- `SherwoodFix.ini`, sekcja `[Coop]` (dodatek C); w testach zmienne środowiska. Gra w trybie co-op startuje ze skrótu
  z paczki (bez uprawnień administratora). Opcja wiersza poleceń `-GAMEPAD` nie jest w co-op obsługiwana (obiekt
  gamepada ma własną kopię wskaźnika tłumacza i woła silnik poza zdarzeniami, §2.13) — proces z nią odmawia
  otwarcia sesji i dołączenia.
- **Gospodarz**: uruchamia grę, wchodzi do gry jak zwykle, w panelu F10 wybiera „KOOPERACJA → OTWÓRZ SESJĘ” —
  dopiero wtedy mod nasłuchuje. Podaje partnerowi adres, port i hasło.
- **Klient**: adres i hasło w INI albo w panelu ([WKLEJ ADRES] ze schowka); „DOŁĄCZ”. Po uzgodnieniu czeka w menu
  głównym z napisem (okno ramek zaparkowane); niczego nie klika — SYNC wczytuje stan sam i otwiera epokę z nim.
  Dołączenie w trakcie gry to nowa epoka (SYNC ze stanu gospodarza, §3.5).
- Przed stroną panelu (testy do M4): `co host`, `co join`.
- **Proces „jako administrator” (WP-44 ✔, §3.7 pkt 1)**: gospodarz nigdy nie otwiera sesji; klient tylko z
  `[Coop] AllowElevated=1`. Czerwony napis od menu głównego mówi, jak uruchomić grę (`URUCHOM_HOST.cmd` /
  `URUCHOM_KLIENT.cmd` z paczki — `RunAsInvoker` — albo odznaczyć „Uruchom jako administrator” we Właściwościach
  `Game.exe`, także „dla wszystkich użytkowników”); skrypty paczki same odmawiają w oknie z prawami administratora.
- **Zbudowane** (WP-LAN-1, WP-50): dwie równoważne drogi. (a) **`[Coop] AutoSession=1`** (paczka LAN): gospodarz — sieć
  rusza sama przy jego poziomie (etap 255), pierwsza epoka czeka na gracza; klient — z menu głównego łączy się sam co 3 s,
  aż do odmowy, która sama nie minie (złe hasło — 3 złe = ban adresu na 10 min, inna wersja, `REJECT`, brak hasła,
  „jako administrator”). (b) **Strona „KOOPERACJA” w F10**: rola (WYLACZONA / GOSPODARZ / DOLACZ), adres, port, hasło
  (generator `rand_s`, „pokaż”), imię, znaczniki, `StoryClose`, stan, gracze, sieć; przyciski „OTWORZ SESJE” / „DOLACZ” /
  „ROZLACZ” robią to samo co `AutoSession` (`Lan::Request`, impuls 450). Włączenie / wyłączenie co-op i rola w misji —
  „PO RESTARCIE” (haki zakłada start gry); GOSPODARZ ↔ DOLACZ od razu tylko w menu głównym bez sesji; adres, port, hasło,
  imię — od razu, w sesji zablokowane („NAJPIERW ROZLACZ”); znaczniki od razu. Hasło zawsze małymi literami (panel ma
  tylko wielkie litery, klawisze wpisują małe); nie trafia do logu. Panel otwarty = żaden klawisz nie trafia do gry
  (tekst z tej samej drogi DirectInput, pierścień 32 kodów). Panel budowy publicznej bez zmian (OFF bajt w bajt).
- **Napis stanu** (`coop_lan`, jedna linia u góry obrazu, bez polskich liter): „CO-OP GOSPODARZ: WCZYTAJ ZAPIS MISJI …”,
  „GOSPODARZ JESZCZE NIE CZEKA”, „POLACZONO - CZEKAM NA GOSPODARZA”, „CO-OP: GRA - D=3, PING n MS”, „CZEKAM NA: <imię>
  (n S)”, „CO-OP: SYNC NIEUDANY - powód” i napisy rozłączeń (§5.9). Drobne otwarte (WP-LAN-1 §6, WP-LAN-2 §7): napis w
  1280 × 720 w obozie nachodzi na pasek drużyny u góry (kosmetyka; 2560 × 1440 [N]); start sieci gospodarza liczy
  zestawienie danych na wątku gry (~2,2 s przy pierwszym starcie sesji — krótka przycinka); laptop bez HD (folder `hd\` nie
  jest kopiowany), wydajność laptopa przy 2560 × 1440 wewnętrznie [N]; `coop_lab.ps1 -Keep` przy `-Pair` kończy raport
  wyjątkiem `ReadLines` (narzędzie).
- Otwarte [N] (WP-50 §9): fizyczne klawisze w widocznej grze przy wpisywaniu; układy inne niż US / polski programisty;
  przytrzymany Backspace kasuje jeden znak; „OTWORZ SESJE” w trakcie poziomu (droga „poziom bez wczytania”) i ponowne
  otwarcie po „ROZLACZ” w tym samym uruchomieniu; imiona innych klientów przy 3–4 graczach („Gracz N”).

### 5.2 Start misji i każde wczytanie u gospodarza
Gospodarz po prostu gra. Hak `0x00511340`:
- odczyt zakończony powodzeniem („Graj!”, „Wczytaj”, szybki odczyt, „Powtórz misję”) → SYNC z tym plikiem;
- zapis `Restart` na starcie `Run`, gdy nie czeka inne wczytanie → gospodarz dostaje stan 7 z tym plikiem → SYNC.
Po `SYNC_GO` okna otwierane przez logikę na starcie misji (rozmowa, tekst — z danych poziomu, w takcie albo w
`PostInitialize`) otwierają się u wszystkich w tym samym takcie i każdy zamyka swoje. Stałej odprawy w kodzie nie ma;
menu pauzy otwiera się samo tylko po wczytaniu „Continue” — przy SYNC z plikiem `CoopSync` nie wystąpi (u gospodarza,
który sam wczytał „Continue”, jest lokalne — reszta czeka najwyżej D taktów) [K, WP-30b §1.4].

**Zbudowane (WP-41 ✔)**: start misji synchronizuje się **przed `PostInitialize`** (§3.5, „SYNC — stan po M2–M4”) — tekst
startu misji (np. #202 w Nottingham nocą) widzą obaj w tej samej chwili, kto zamknie pierwszy, ma „CZEKAM NA: <imię> –
CZYTA OKNO”, a takt 0 epoki rusza, gdy zamkną wszyscy. Misja wybrana w obozie (V → „Tak”, kod 41 od razu u gospodarza):
klient widzi „GOSPODARZ WYBIERA…”, „GOSPODARZ PRZECHODZI DALEJ”, „SYNCHRONIZACJA”. Menu pauzy po wczytaniu „Continue” (poza
epoką) zamyka każdy sam — bramka wczytania i SYNC na nie czekają („W MENU PAUZY KLIKNIJ KONTYNUUJ” — tylko przy otwartym
oknie gracza). Gospodarz bez klienta w chwili startu — jak dotąd; klient, który dołączy później, tekstu startu nie zobaczy.
[Z]: laboratorium `flow3` 17 / 17 PASS; [N] na żywo — test LAN 5 (`docs\coop\WP-41.md` §5).

### 5.3 Blokady zaznaczenia
- **Tabela blokad** = zaznaczenia graczy: bohater jest trzymany przez gracza p, gdy jest w zaznaczeniu(p). Stan
  wspólny (w haszu, w `SYNC_GO`).
- **Zaznaczenie** (portret, klawisze 1–5, klik, ramka, „zaznacz wszystkich”) to polecenie wykonywane w takcie. Filtr
  „czy da się zaznaczyć” (`0x004C7F50` → `0x00493A80`, §3.8) w kontekście polecenia gracza p zwraca fałsz dla
  bohatera trzymanego przez innego gracza — ramka i „wszyscy” po prostu go pomijają. Bohater wolny albo „niczyj”
  przechodzi do p. Kolejność na liście gracza jest taka, jak ustawia gra: bohater z `vtbl[0x168]() != 0` na
  początku, reszta w kolejności zaznaczania (§2.7).
- **Odznaczenie** (kod 18, klik w pusty teren według reguł gry, zaznaczenie kogoś innego bez dodawania) zwalnia.
  Zaznaczenie z zastąpieniem (kat. 2 kody 13 / 14) wysyła w uchwycie silnika 18(0) przez tłumacza (`0x004DC331`) —
  to odznaczenie dotyczy tylko zaznaczenia(p): zdarzenie zostaje w widoku p, nie idzie do innych graczy ani do świata
  (§3.2; WP-31a, z tabelą blokad WP-32) [K, WP-30c §2]. W obozie ten sam 18(0) zdejmuje wszystkie panele — §5.8.
- **Remis**: dwaj gracze zaznaczają tego samego bohatera w tym samym takcie → wygrywa ten, czyje polecenia w tym
  takcie idą pierwsze; kolejność graczy rotuje co takt (pierwszy = `T mod n`), więc nikt nie ma stałej przewagi,
  a wynik jest ten sam na wszystkich maszynach.
- **Polecenia o bohaterze, którego gracz już nie trzyma**: kliknięcia działają na zaznaczenie(p) z chwili wykonania,
  więc nie dotyczą utraconego bohatera. Zdarzenia z sieci z bohaterem jako argumentem (kat. 2 kody 1, 3, 10, 22,
  35, 36, 39) są porzucane, gdy bohater nie jest w zaznaczeniu(p) — tak samo wszędzie, z licznikiem w logu.
- **Akcje „cała drużyna”**: uchwyty kat. 2 kodów 1, 3, 4, 10 z argumentem 0 chodzą po całym wektorze drużyny, nie
  po zaznaczeniu (§2.6) — bez poprawki gracz ruszałby cudzych bohaterów. Przy wykonaniu takie zdarzenie jest
  rozwijane na bohaterów trzymanych przez gracza p (WP-32).
- **Zmiany listy przez logikę** (kod 18 z walki i `Tick`, skrypty): zdarzenia o konkretnym bohaterze trafiają do
  widoku gracza, który go trzyma (§3.2), więc odznaczenie przez logikę zwalnia blokadę u właściciela. Po takcie
  lista jest czytana i blokady uzgadniane: bohater, który zniknął, jest zwalniany; bohater dodany przez logikę bez
  właściciela (skrypt „zaznacz wszystkich”, funkcja natywna #112) jest „niczyj” — zostaje na liście w takcie
  (skrypty go widzą), a przejąć może go każdy. Tak samo **bohater, który dołącza w trakcie misji** (posiłki: kat. 2
  kod 40 z `Tick` → `0x004E2390`, nowy bohater z danych kampanii) [K, WP-30b §2.4].
- **Polecenia HUD** (`HUD_HERO_STATE`, `HUD_PANEL_ACTION`, §3.3): działają tylko dla bohatera trzymanego przez
  wydającego gracza; celem akcji upuszczonej na portret może być każdy bohater drużyny (założenie z §12, „do potwierdzenia” pkt 1).
- **Przerywnik nie zmienia właścicieli**: gra przy blokadzie wskaźnika (kat. 0 kod 28) kopiuje zaznaczenie do
  `E+0x4A1C` i odznacza wszystkich, a przy zdjęciu blokady (kod 29) zaznacza zapisanych z powrotem kodem 15. Przy
  kodzie 28 zapamiętujemy tabelę blokad, a zdarzenia 15(pc) z kodu 29 trasujemy do poprzedniego właściciela.
- **Rozłączenie i odejście**: nowa epoka bez gracza p (SYNC ze stanu gospodarza); tabela blokad w `SYNC_GO` jest bez
  jego bohaterów — są wolni. `DROP_PLAYER` w `INPUT` gracza w środku epoki nie usuwa (§3.5).
- **Cel akcji**: bohater trzymany przez kogoś może być celem cudzej akcji (leczenie, podanie przedmiotu) — blokada
  dotyczy zaznaczania i rozkazów (założenie do potwierdzenia, §12).
- Na ekranie: własne zaznaczenie jak w grze; bohater trzymany przez innego gracza ma znacznik z jego nazwą
  (po G2); żywy tłumacz stosuje ten sam filtr, więc klawisz zajętego bohatera od razu nic nie robi.

**Zbudowane (WP-32 ✔, znaczniki WP-50a ✔ / WP-LAN-3 ✔)** [K + Z]:
- Tabela blokad = właściciele widoków graczy (`coop_view`); filtr — hak `0x00493A80` (woła go każda droga: tłumacz,
  `SelectPC`, wygląd RHGame, pasek, kontrola portretu, test kursora), odpowiedź według widoku: gracz p — za p; widok żywy —
  za gracza lokalnego; widok niczyich — odmowa dla każdego trzymanego; suma (świat) — bez filtra. **Cel akcji filtr omija**
  (tryby akcji idą inną gałęzią testu kursora) — założenie §12 „do potwierdzenia” pkt 1 działa (akcja na bohatera
  gospodarza w `f2_act`).
- Remis bez osobnego kodu: kolejność rotowana lockstepu (takt 264 — gospodarz, 383 — klient). Porzucanie poleceń o
  bohaterze, którego p nie trzyma — także gdy nie trzyma go nikt (`dropped=`). Przerywnik: kod 28 zapisuje właścicieli,
  15(pc) z kodu 29 trasowane do zapisanego właściciela (`CutOwner`); SYNC w trakcie przerywnika niesie zapis w tabeli.
- **Tabela w `SYNC_GO`** (16 B od +48, protokół 5: półbajt na indeks drużyny, 0xF = nikt; bajty 8–15 — zapis przerywnika);
  po resyncu i powrocie gracze zachowują bohaterów; po wczytaniu gry z menu u gospodarza (nie SYNC) — wszyscy wolni.
  Skrót tabeli co takt w haszu lockstepu (z siecią; zapisywany hasz lekki bez niego). Epoka bez gracza zwalnia jego
  bohaterów; instancja sama po odejściu przenosi bohaterów dawnego numeru na nowy.
- Ramka zostaje regułą gry: ramka tylko nad cudzymi bohaterami zostawia gracza bez zaznaczenia.
- **Znaczniki** (`coop_marks`, nakładka prezentera — z gry tylko odczyt; hasz równy w 1280 × 720 i 2560 × 1440 z lupą):
  kolory graczy 0 bursztyn `#FFC828`, 1 błękit `#46AAFF`, 2 róż, 3 limonka; **domyślnie same romby** nad postaciami
  (własne — mniejsze z białą krawędzią), **imię tylko 2 s po kliknięciu postaci drugiego gracza, wyśrodkowane nad rombem**
  (w świecie i nad rombem portretu); na pasku HUD **romb na portrecie bez ramki**, cudze panele przyciemnione (gra pokazuje
  sumę zaznaczeń jako „zaznaczone”). `[Coop] Markers=0` — nic, `MarkerName=1` — imiona cały czas (decyzje użytkownika
  2026-12-01, §12 pkt 26–27).
- **Niezrobione (WP-32b)**: polecenia HUD (`HUD_HERO_STATE`, `HUD_PANEL_ACTION`) — dziecko `+0x5FC` panelu woła
  `0x004A05A0` wprost i zmienia symulację tylko u klikającego (na testach nie klikać w cudze panele); **akcje „cała
  drużyna”** (klawisze tłumacza `+0x17A`, `+0x17C`) ruszają też bohaterów drugiego gracza (RHGame `0x00513210`); portret
  rozwiniętego panelu wysyła 14(pc) bez kontroli (odmowa dopiero przy wykonaniu); przerywnik zaczęty w poleceniu gracza
  odznacza tylko jego bohaterów [K, N w grze]. [N] znaczniki: wysokości paneli obozu, romb nad postacią na koniu, klik w
  świecie na cudzą postać bez podpowiedzi.

### 5.4 Kamera
Każdy ma swoją. Zoom nie zatrzymuje świata; kamera skryptowa nie wstrzymuje skryptów (§4.2), ale jej cele (punkt,
skok, zoom, śledzony element) trafiają z bloku kamery sesji do każdego widoku — lokalna kamera tam pojedzie. Ruch
kamery wywołany poleceniem zdalnego gracza jest cofany (§3.3). Po resync kamera zostaje tam, gdzie była (§3.5).
Logika wodzi kamerą tylko rozkazami (śledzenie elementu — typ 13) i przy końcu misji (środkowanie na bohaterze,
`0x004C730A`); innego wodzenia za zaznaczonymi w kodzie taktu nie ma [K, WP-30a Q12]. Zbudowane w WP-31b: polecenie
zdalne nie rusza kamery; `coop_cmd` odróżnia środkowanie samego polecenia (kat. 2 kod 19 → `0x004C8120`) od innego ruchu
(linie `N T C`, liczniki `camCentred= camOther=`); A3.3 ✔. Skok kamery z rozkazu wykonanego w poleceniu nie trafia do
kamery sesji — w żadnym przebiegu nie wystąpił [N].

### 5.5 Okna modalne, menu Esc
**Stan po WP-40 / WP-41 (decyzja użytkownika 2026-12-01: „Esc nie powinno w co-op włączać pauzy, tylko gra w tle powinna
działać, jak we wszystkich grach”)** — dawna reguła „wspólne czekanie przy oknach” obowiązuje już tylko dla okien
otwartych **wewnątrz taktu** (rozmowy, teksty skryptu), i to z napisem, na kogo się czeka:
- **Menu Esc — świat tyka pod menu** (WP-40 ✔): hak `0x00512310` liczy głębokość menu; puls 400, gdy menu otwarto w epoce,
  kontekst `Live` i żadne okno nie ma fazy pod sobą — co długość taktu `Session::ModalPass` (warunki `Run` + `RHEngine::Tick`
  przez potok, bramka decyduje, przebieg pętli przez `Tick::RunNested`). Gracz w menu wysyła puste ramki. Menu otwarte poza
  epoką (po wczytaniu „Continue”, przed `PostInitialize`) działa jak dotąd. Stan ustawiony przez poziom pod menu (SYNC: 7,
  koniec misji: 1..3) — moduł zamyka najgłębsze okno jak gra (`0x0053BBE0`) i po menu przywraca stan poziomu. Menu pokazuje
  zamrożone tło (po zamknięciu widok skacze do bieżącego stanu); klawisze skrótów naciśnięte w menu dalej stają się
  poleceniami. Pozycje menu w sesji — tabela niżej. Klawisza pauzy gra nie ma (`[tłumacz+0x1B]` ustawia tylko harness).
- **Okna skryptu w takcie** (rozkazy 12 / 16, #17 / #202 / #239; WP-41 ✔): otwierają się u obu w tym samym takcie, każdy
  czyta i zamyka swoje; świat pod nimi tykać nie może (takt jest na stosie). Szybszy stoi przy bramce z napisem
  „CO-OP: CZEKAM NA: <imię> – CZYTA OKNO (n S)” (`STATUS` `ST_READING`). **Gra idzie dalej, gdy zamkną obaj** (decyzja
  użytkownika 2026-12-01, §12 pkt 28). `[Coop] StoryClose=N` (gospodarza, domyślnie 0): takie okna i tekst startu misji
  zamykają się same u każdego po N s (`0x0053BBE0`; klient bierze N z `STATUS`). Droga do „świat tyka pod oknem
  rozmowy” — symulacja zamyka okno od razu, tekst pokazany później w `Live` — wymaga przechwycenia treści okna; nie
  zrobione.
- Stara reguła (do WP-40): okno zatrzymuje pętlę u jednego gracza; reszta staje po najwyżej D taktach, rysuje dalej,
  widzi „czeka: <gracz>”.
- Okna otwierane przez logikę (rozmowa, tekst, „Debrief” — rozkazy 12 / 16, natywne #17 / #202 / #239, z danych
  poziomu) otwierają się u wszystkich w tym samym takcie (albo poleceniu, albo w `PostInitialize`); każdy zamyka swoje.
  Wyniku nie mają; na czas ich pętli kontekst jest żywy (§3.3) [K, WP-30b §1.2].
- **Okno komunikatu `[pGame+0x29A8]` = okno potwierdzenia `0x005368D0`** (jeden obiekt, §2.15): `Tick` tworzy je u
  wszystkich naraz (cele wykonane), takt stoi tylko na czas animacji, a pytanie tak / nie otwiera rysowanie u każdego
  gracza. W co-op **pytanie otwiera się tylko u gospodarza**; u klienta okno pokazuje „czeka na gospodarza” (hak
  `0x005368D0` albo slot `0x00536500`, WP-41b), a przyciski HUD `pGame+0x27D0` / `+0x28BC`, które to okno otwierają,
  są u klienta zablokowane już w HUD. „Tak” gospodarza: kod 42 w ramce; kody 41 / 44 (obóz) od razu lokalnie u
  gospodarza, nigdy w ramce, potem SYNC (§3.3, §5.8). **„Nie” gospodarza w oknie z `Tick` — polecenie sesji
  `CONFIRM_CLOSE`**, które u wszystkich zamyka okno (`0x00536380(okno, 0)`). Okno z przycisku HUD (`+0x27D0`, `+0x28BC`
  w misji; V i kod 44 w obozie) powstaje tylko u tego, kto kliknął — u gospodarza — i jego „nie” zamyka je lokalnie,
  bez `CONFIRM_CLOSE` [K, WP-30c §6]. **Zbudowane w WP-41** (`coop_flow`): u klienta hak `0x005368D0` wraca od razu
  (rysowanie woła go co klatkę, okno czeka) z napisem „GOSPODARZ WYBIERA – ODPOWIADA ZA OBU”; gospodarz ma `STATUS`
  „wybiera”; „nie” = `CONFIRM_CLOSE` 0x45 w jego następnej ramce. Okna z przycisków HUD (hak `0x0050EA80`, V 41, mapa 44,
  koniec / przerwanie 42) i mapa kampanii (hak `0x0050E880`) — u klienta odmowa z krótkim napisem („MISJĘ ROZPOCZYNA
  GOSPODARZ…”), u gospodarza jak w grze; mapa przy trwającym poziomie → SYNC. [N]: „nie” gospodarza, mapa i odmowy
  przycisków u klienta — w kodzie, bez próby w laboratorium (test LAN 5).
- Okna z wyborem, których wynik wraca do logiki — pytanie `0x00545670`, menu pauzy, mapa kampanii, podsumowanie
  misji — otwiera wejście albo `Run`, nie symulacja; ich wyniki (stany 5 / 6 / 7 / 8, wybór misji) to decyzje
  gospodarza (tabela niżej) albo drogi obozu (WP-30c). Siatka bezpieczeństwa od pierwszej wersji: inny wybór =
  rozjazd = resync. `MODAL_RESULT` zostaje jako rezerwa na przypadki, które pokaże A3.2.
- **Okno w środku polecenia** [K, WP-30a Q15]: rozkazy okna (typy 12 i 16) wykonują się od razu, gdy uchwyt wysyła
  sekwencję albo woła krok sekwencji — kat. 2 kody 1, 13–16, 22, 23, 35–38, 40, klik, dwuklik, przeciąganie, prawy
  przycisk, gest. RHGame otwiera okna przy kat. 0 kodach 12 (pytanie `0x00545670`), 38 (menu pauzy) i 44, a kody
  41 / 42 / 44 same pochodzą z okna potwierdzenia `0x005368D0`. Które sekwencje niosą okno — dane poziomów, A3.2.
  Pętla takiego okna biegnie w kontekście żywym jak każda inna (§3.3).
- Panel F10 nie zatrzymuje gry.

| Akcja | Gospodarz | Klient |
|---|---|---|
| Zapisz, szybki zapis | działa jako polecenie sesji `SAVE_POINT`: w wyznaczonym takcie każda maszyna wykonuje skutki uboczne zapisu (`0x0058A430`), plik pisze tylko gospodarz, z tłumaczem świata w `E+0x68`; zapis nie zmienia generatora. Szybki zapis (kat. 0 kod 11) hak tłumacza zamienia na `SAVE_POINT` — kod 11 nie idzie w ramce. **Zapis z menu Esc** (WP-40 ✔): `C_SAVE_NAMED` (0x44) w następnej ramce — każda maszyna robi `Sync::SavePoint` (gospodarz w swój slot, inni w slot „CoopGospodarz” folderu co-op), napis „ZAPIS SESJI…” | zablokowane w haku `0x00511340` (zapis nie z modułu co-op); w menu Esc odmowa z napisem „ZAPISUJE TYLKO GOSPODARZ…”; kod 11 porzucany już w haku tłumacza |
| Wczytaj, szybki odczyt, Powtórz misję | działa → SYNC (szybki odczyt, kod 12, wykonuje się od razu lokalnie — nigdy w ramce; „Powtórz misję” → SYNC po wczytaniu `Restart`) | zablokowane (kod 12 porzucany w haku tłumacza; w menu Esc stan 0 i napis „WCZYTUJE / MISJE POWTARZA TYLKO GOSPODARZ…”) |
| Odpowiedź na okno „cele wykonane / opuścić poziom?” | „tak” → kod 42 w ramce; „nie” → `CONFIRM_CLOSE` (okno z `Tick`) albo lokalne zamknięcie (okno z przycisku HUD) | pytanie się nie otwiera („czeka na gospodarza”) |
| Opcje gry wpływające na symulację (trudność, `+0x53`; `+0x51` jest lokalne) | zmiana w trakcie epoki → SYNC | zablokowane w sesji |
| Konsola deweloperska (kod 36) | zablokowana (`co cheat` w testach) | zablokowana |
| Start misji z obozu (V, kod 41), mapa kampanii (kod 44), zakończenie misji | działa (41 / 44 od razu lokalnie, potem SYNC) | zablokowane („czeka na gospodarza”) |
| Ikona „Wybierz drużynę” w obozie | działa (`CAMP_ACTION(SEND)` — **WP-61, dziś jeszcze ścieżka gry tylko u klikającego**) | działa (`CAMP_ACTION(SEND)`, rusza jego bohaterów — WP-61) |
| Wyjdź (menu Esc) | poziom się kończy jak w grze; sieć zostaje, następne wczytanie = SYNC; wyjście z gry = `BYE`, klient gra dalej sam (§5.9) | `Lan::StopJoining` + `Session::Shutdown` (`BYE`) — gospodarz gra dalej sam, bohaterowie klienta wolni |
| Kontynuuj, Opcje (menu Esc) | lokalnie, świat tyka pod menu | lokalnie, świat tyka pod menu |
| Opcje, klawisze | lokalne | lokalne |

### 5.6 Utrata fokusu
`GameWndProcHook` przy `WM_ACTIVATEAPP(FALSE)` woła oryginał (zwalnia DirectInput, pauzuje dźwięk), po czym przywraca
flagę aktywności `[0x006A6D27] = 1`. Dopóki okno nie jest na wierzchu: `SetCursorPos` / `ClipCursor` / `ShowCursor`
gry są połykane (pętla misji centruje wskaźnik co przebieg, `0x0050F98E`), a ponawianie `Acquire` jest wstrzymane.
Gracz bez fokusu wysyła puste ramki. Kryterium A4.4: klawisze wpisywane w innym oknie nie trafiają do gry.

**Zbudowane (WP-40 ✔, poprawka WP-40b ✔; decyzja użytkownika: Alt+Tab = gra w tle, §12 pkt 25)**: „gra w tle” działa
**tylko, gdy sesja gra poziom** (trwa epoka albo sieć otwarta i poziom działa) — menu główne i każde menu bez sesji: Alt+Tab
jak bez co-op. Dezaktywacja w sesji: oryginał (DirectInput puszczony, kursor, pauza dźwięku — „dźwięk jak w grze”) + flaga 1
i zapamiętanie; **powrót: wartość gry z powrotem i oryginał — cała aktywacja gry jak w grze jednoosobowej** (`SBInput::Acquire`,
dźwięk, kursor, `SW_RESTORE`). WP-40 wpisywał flagę 1 na stałe — gra przy powrocie uznawała okno za aktywne i pomijała całą
aktywację: martwa mysz i klawisze (zgłoszenie z testu LAN). `SetCursorPos` (import `0x006772A8`, jedyny wołający `Run`)
połykane tylko bez fokusu; `ClipCursor` Game.exe nie importuje; `ShowCursor` bez haka. Log powrotu: „game window activated
- co-op: the game's own activation ran (… -> 1, foreground 1)”. Laboratorium: `co focus off|on` (znacznik `lParam
0x57503431`). [N] — prawdziwy Alt+Tab (ukryte okno lustra fokusu nie dostaje): menu główne, misja u każdego, menu Esc w
sesji (`docs\coop\WP-40b.md` §5) — test LAN użytkownika; flaga aktywności 0 od startu (pierwsze `Acquire` bez fokusu) —
gra stanie do kliknięcia [N, brzegowe].

### 5.7 Koniec misji
- **Kończy gospodarz.** Gdy bohaterowie są w punktach wyjścia, gra pyta o opuszczenie poziomu; w co-op pytanie
  widzi i zatwierdza tylko gospodarz, a jego odpowiedź jest poleceniem wykonywanym u wszystkich. Pytanie to okno
  komunikatu / potwierdzenia (§2.15): tworzy je `Tick`, gdy skrypt zgłosi wykonanie celów (`0x004E3220` →
  `[E+0x4A51]`, pytać = rodzaj misji ∉ {3, 6}; tekst 0xEB, kod 42), albo przyciski HUD w misji (`pGame+0x27D0` 0xEB /
  42, `pGame+0x28BC` 0xEE / 42 — okno tylko u gospodarza) [K, WP-30b §1.3; WP-30c §6]. „Tak” okno zamienia na kat. 0
  kod 42 (kod z `[okno+0xBC]`; obsługuje go silnik `0x004E3260` — wynik `0x00456540`, nagroda liczona z trudności z
  profilu, stąd pola profilu w `SYNC_GO`) — polecenie sesji gospodarza w ramce; „nie” — `CONFIRM_CLOSE` (okno z
  `Tick`) albo lokalnie (okno z przycisku); u klientów pytanie zablokowane (§5.5).
- **Kto liczy warunek** [K, WP-30c §6]: skrypt poziomu. `Tick` co N taktów albo przy `[E+0x4A56]`
  (`0x004C71C8..0x004C71E6`) woła `CheckVictoryCondition` (`0x00404280`): **1** → przy `[E+0x4A50] == 0`
  `0x004E3220(E, pytać)`, pytać = rodzaj misji `[[kampania+0x178]]+0x34` ∉ {3, 6}; **2** → `0x004E3260` od razu —
  koniec bez pytania (`0x004C71F1..0x004C7201`). Natywna #178 (`0x005795C0` → `0x004E3220`) robi to samo ze skryptu
  (38 wywołań, poziomy Str* i Tac*). Pytanie `Tick` otwiera przy `[E+0x4A51]` i `0x004E3CD0(E) == 0` (żaden bohater
  drużyny nie ma `[pc+0x5E8] != 0` — znaczenie pola [N] → WP-62); dla rodzajów 3 / 6 pytania nie ma, jest tylko
  przycisk `+0x27D0` gospodarza.
- **„Wszyscy w punktach wyjścia”** każdy poziom liczy po swojemu: licznik stref wyjścia `Zone_de_sortie_*` ==
  #245 (żywi w drużynie; H02, S05), #246 (każdy żywy bohater w strefie; H03, H04, S04), wiadomości stref do skryptu
  (H07, H10), cele i przedmioty (Emb*), `IsPCSafe` (S02, S03). Gdzie warunek dotyczy bohaterów, liczy się **cała
  drużyna** — w co-op każdy gracz doprowadza swoich. Nic do przechwycenia: WP-62 nie potrzebuje haków na strefy.
- `Tick` zwraca 1/2/3 w tym samym takcie u wszystkich. Gospodarz idzie dalej jak w grze jednoosobowej. U klienta
  hak zwraca 0, bramka zamknięta, nakładka „misja zakończona — czekam na gospodarza”; następny SYNC przynosi zapis
  innego poziomu → `Run` zwraca 7 → `WinMain` przeładowuje poziom (droga gry [K]).
- Porażka: gospodarz wybiera powtórkę albo wczytanie (SYNC), albo wyjście.
- **Zbudowane (WP-41 ✔)**: skrypt zgłasza cele (`0x004E3220`) → `Tick` u obu otwiera okno → gospodarz „tak” → 42 w ramce →
  `0x004E3260` u obu → następny takt zwraca 2 / 3 u obu w tym samym takcie. U klienta etap 905 zamienia wynik na 0 (poziom
  zostaje), puls kończy epokę i chowa czekające okno; napis „MISJA ZAKOŃCZONA – CZEKAM NA: <imię>”; podsumowania misji
  klient nie widzi (jest u gospodarza). Gospodarz idzie dalej jak w grze (`STATUS` „przechodzi dalej”), jego następny poziom
  to SYNC przed `PostInitialize` — klient wczytuje go z wnętrza swojego poziomu (stan 7, nowy `RHGame`). [Z] laboratorium
  (`co flow win`), [N] prawdziwe okno i „nie” gospodarza — test LAN 5.

### 5.8 Obóz
**Do M6 (przejściowo):** obóz tylko u gospodarza; klienci widzą ostatnią klatkę z nakładką „gospodarz w obozie”.
**Stan faktyczny po testach LAN (2026-12-01)**: obóz idzie już w lockstepie jak każdy poziom — SYNC przy wejściu
(„Kontynuuj” w obozie), epoka 1 w obozie 3 596 taktów bez różnic (test LAN 3), start misji V → „Tak” u gospodarza, klient
dostaje misję SYNC-iem (WP-41). Brakuje: **zielona ikona „Wybierz drużynę” jako `CAMP_ACTION(SEND)` dla obu (WP-61 —
następny pakiet obozu)**, panele drużyny po zaznaczeniu z zastąpieniem (WP-60), wysokości paneli obozu dla znaczników [N].

**Pełna wersja — obóz wspólny:**
- Wejście gospodarza do obozu = SYNC z zapisu obozu (zapis na żądanie — obóz nie pisze `Restart` — albo wczytany
  „Continue” / „Sherwood”); obóz jest zwykłym poziomem w lockstepie z tymi samymi blokadami. Faza wczytywania obejmuje
  `Initialize` skryptu przed odczytem i wiadomość 1001 po nim (§3.5 krok 4) [K, WP-30c §7].
- **Wybór bohaterów i drużyna** [K, WP-30c §1–§2]: każdy zaznacza swoich bohaterów (blokady jak w misji) i
  **prowadzi ich do strefy wyjścia obozu** (lokacja 227) — ikoną „Wybierz drużynę” albo zwykłym kliknięciem. Drużyna
  = bohaterowie, którzy weszli do strefy; dopisuje ich skrypt strefy w takcie (#165 / #166) — wspólnie,
  deterministycznie, bez kodu co-op i bez żadnej „sumy zaznaczeń”; limit `[misja+0x72]` pilnuje `EnterZone`
  (`SendAway`). To dokładnie słowa użytkownika („skierować ją do punktu wyjścia”) — §12 „do potwierdzenia” pkt 2
  zamknięty.
- **Ikona „Wybierz drużynę” `pGame+0x21E4` = `CAMP_ACTION(SEND)`** dozwolone **każdemu graczowi**, wykonywane w fazie
  poleceń w kontekście polecenia gracza p — skrypt chodzi po zaznaczeniu (`E+0x49F8` = zaznaczenie(p)) i losuje punkt
  w strefie wspólnym generatorem, więc rusza tylko bohaterów p, tak samo na każdej maszynie. Stan ikony (czynna / nie)
  każdy liczy ze swojego zaznaczenia: `0x00514970` czyta żywe zaznaczenie, a n paneli — lepiej n = zaznaczenie
  lokalne (WP-61).
- **Panele drużyny** `[pGame+0x196C]` są stanem wspólnym (§2.14): wynikają z poleceń zaznaczania wszystkich graczy,
  wykonanych na każdej maszynie; przewijanie `+0x1C48` / `+0x1D14` jest lokalne. Zaznaczenie z zastąpieniem jednego
  gracza wysyła 18(0) i uchwyt RHGame zdejmuje **wszystkie** panele (§3.2) — deterministycznie, ale lista ≠ zaznaczenia
  graczy. WP-60: po fazie poleceń odbudować listę paneli z tabeli blokad (ta sama operacja wszędzie) albo przyjąć
  zachowanie gry, jeśli niczemu nie szkodzi.
- **Wybór misji** — gospodarz: mapa kampanii (`+0x22B0`, `+0x28BC` / kod 44, kod 41 przy `[pGame+0x57]`) otwiera się
  tylko u niego, wybór to wywołania wprost w pętli modalnej. Po zamknięciu mapy — **zapis obozu na żądanie i SYNC**
  (stan kampanii po mapie to więcej niż `[kampania+0x17C]`, a skrypt strefy od razu z niego korzysta: #172, #174,
  #170). `CAMP_ACTION(SET_MISSION)` zamiast SYNC — tylko, gdyby pełny zbiór zapisów mapy okazał się mały [N].
- **Start — przycisk V `pGame+0x27D0`, gospodarz**: `SAVE_POINT` „Sherwood” (zapis `0x0050F3D0` przechodzi przez hak
  `0x00511340`), potem pytanie 0xFD u gospodarza; „tak” = kod 41 — **wykonywany tylko u gospodarza, od razu, nigdy w
  ramce** (41 ustawia stan 4 w słuchaczu RHGame — klient zbudowałby misję sam i zapisał własny `Restart`). Zmiana
  poziomu kończy epokę; klienci czekają na SYNC z `Restart` nowej misji (§5.2; jedna droga, jak przy końcu misji).
  Przy `[pGame+0x57]` (wymiana Wesołych Kompanów na tarcze: kości `rand()%200` w obozie, potem mapa) 41 zostaje w
  obozie → po mapie SYNC jak wyżej. **W ramce z kodów 41 / 42 / 44 zostaje tylko 42.**
- **Akcje interfejsu obozu**: zdarzenia przez tłumacza (zaznaczenie, rozkazy, zajęcia — te robi skrypt w takcie) są
  poleceniami bez dodatkowej pracy. Z pominięciem tłumacza jest tylko pięć przycisków (§2.16): `+0x21E4` →
  `CAMP_ACTION(SEND)` każdego gracza; `+0x27D0` → gospodarz (`SAVE_POINT`, pytanie, 41); `+0x22B0` / `+0x28BC` →
  gospodarz, mapa, SYNC; `+0x1C48` / `+0x1D14` → lokalne. Bariera łapie resztę.
- **`Campaign.bck`** jest migawką kampanii z wejścia na poziom (§2.14) — po wczytaniu nie jest stanem symulacji, a przy
  SYNC wszyscy czytają ten sam plik gospodarza. Hasz pełny obozu pomija pierwszy blok kampanii; WP-60 nie musi tego
  mierzyć w lockstepie (dokładne bajty różnicy — [N], tylko informacyjnie).
- Postęp kampanii jest w pliku zapisu (kampania serializowana w `0x00511340`) — klient dostaje go z każdym SYNC.
  Trudność i `+0x53` profilu niesie `SYNC_GO` (§3.5 krok 7; `+0x51` — §2.17); czas gry w kampanii (statystyka 6) i
  `GetTickCount` mapy są poza symulacją [K, WP-30c §8]. [Z, WP-13, G0]: obóz F3 wczytany z tego samego pliku w dwóch
  procesach — `Initialize` i wiadomość 1001 w fazie, H0 i hasz pełny równe przez 1 205 taktów; niczego nie brakuje
  przy jednym wczytaniu, SYNC po mapie — WP-60.
- [N] → WP-60 (WP-30c §11): czy rozkazy z `Initialize` obozu (przed odczytem) przeżywają odczyt stanu 7 — wczytać
  „Sherwood” z bohaterami w strefie i sprawdzić, czy wychodzą (ważne dla SYNC po mapie); znaczenie `[pc+0x5E8]` i
  `[kampania+0x148]` — pułapka zapisu; #262 w H04 (`ProcessMessage`, rozdzielczość z profilu) — A3.2 na H04.

### 5.9 Rozjazd, rozłączenie
- Rozjazd: §4.3. Nakładka „synchronizacja…”.
- Brak danych od gracza przez 5 s: bramka zamknięta, nakładka (rdzeń zgłasza `Stall`, po 5 s `StallTimeout`; nikogo
  sam nie usuwa). Utrata łącza (`LinkLost`): od razu koniec epoki i zaparkowane okno ramek — inaczej po powrocie ramki
  nowszej epoki zerwałyby łącze znowu. Klient ponawia połączenie po ≤ 250 ms, potem co 2 s (hasło + żeton z
  `AUTH_OK`); po powrocie uzgodnienie i nowa epoka z nim (SYNC). Gospodarz może wybrać „graj dalej” — **nowa epoka
  bez tego gracza** (SYNC ze stanu gospodarza, bohaterowie wolni w tabeli blokad z `SYNC_GO`); gracz połączony, ale
  wyłączony z epoki, dostaje PARK [K / Z, WP-20 L7, L8].
- Utrata gospodarza: klient czeka albo wychodzi do menu; ostatni stan zostaje w jego katalogu co-op.

**Zbudowane (WP-43 ✔)** [K + Z, `docs\coop\WP-43-44.md`]:
- **Gracz wyszedł** (`BYE(Leaving)`, `Kicked`): gospodarz **od razu** `GoOnWithout` — SYNC ze swojego stanu (zapis
  `CoopSync`, wczytanie w miejscu), następna epoka bez niego, jego miejsce wolne. Napis „<IMIĘ> WYSZEDL Z GRY - GRASZ DALEJ
  SAM”.
- **Zerwane łącze** (`Reset`, `Timeout` po 5 s ciszy): **3 s łaski** („<IMIĘ> ROZLACZONY - GRA RUSZY BEZ NIEGO ZA n S”),
  potem to samo; miejsce czeka 120 s, nasłuch wraca tylko dla niego („… MIEJSCE CZEKA NA POWROT (n S)”, potem „NIE WROCIL -
  MIEJSCE WOLNE”). Bohaterowie wolni od nowej epoki (`Lock::EpochBegins`). Najgorszy przypadek wyrwanego kabla ≈ 8 s.
  [Z]: nowa epoka 3,4 s po zabiciu klienta, 25 taktów po 4,3 s.
- **Powrót** na swoje miejsce także po restarcie procesu (bilet `coop_return.bin`, §3.6) → SYNC powodu „powrót”; trzecie
  miejsce niepotrzebne. [Z]: zabity klient wrócił jako gracz 1 przy `MaxPlayers = 2`, 250 taktów równo.
- **Gospodarz wyszedł** (`BYE`): klient od razu „CO-OP: GOSPODARZ ZAKONCZYL SESJE - GRASZ SAM; WYJDZ DO MENU GLOWNEGO, BY
  DOLACZYC PONOWNIE” i gra dalej sam. **Zerwane łącze z gospodarzem**: 15 s prób („POLACZENIE Z GOSPODARZEM UTRACONE -
  PROBUJE WROCIC (n S)”, świat klienta stoi, okno żyje), potem koniec sesji u klienta i gra sam (bohaterowie przechodzą na
  gracza 0). Chce wspólnej gry — Esc → Wyjdź do menu głównego, klient z `AutoSession` dołącza sam (z biletem — na swoje
  miejsce).
- `StallTimeout` (połączony gracz bez ramek, np. czyta okno) dalej nikogo nie usuwa. Wrogi członek epoki jest zrywany, a
  gospodarz gra dalej sam (`wentOn=1`).
- [N]: czyste wyjście klienta przez Esc → Wyjdź (ta sama droga co zerwanie członka, sam `Leaving` nie klikany), powrót w
  czasie 3 s łaski, 3–4 graczy (SYNC pozostałych), przeniesienie biletu między uruchomieniami przez `lan.ps1`; gdy
  gospodarz wróci po 15 s, klient jest już sam (wspólna gra po wyjściu klienta do menu).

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
  `SHERWOODFIX_TEST=1`, `SHERWOODFIX_LAB=<nazwa>`, `SHERWOODFIX_INI`, `SHERWOODFIX_COOP…` (`-Coop 0|1`, `-CoopAddr`,
  `-CoopPort`, `-SaveRoot`, `-TickMs` — WP-00; bez parametru zmienna jest dla instancji usuwana). Koniec po PID. Opis
  skryptu i wyników: `docs\coop\WP-01a.md`, `docs\coop\WP-01b.md`, `docs\coop\WP-00.md` §5.
- **Zmiany w DLL tylko dla testów** (tryb testowy, poza opcją co-op; 1–7 zrobione w WP-01a, 8 i dokończenie 4 w
  WP-00 ✔). Strażnicy kończą proces kodami wyjścia **4–7**, zajętymi dla laboratorium (moduły co-op używają innych):
  1. **strażnik katalogu**: przy `SHERWOODFIX_LAB` katalog bieżący musi być katalogiem EXE — inaczej wpis w logu
     i `TerminateProcess`, kod 4;
  2. **tytuł okna** z dopiskiem (nowy hak IAT `SetWindowTextA`): ` [lab <nazwa>]`, a w każdym innym trybie
     testowym ` [test]` — także ukryte okno dzisiejszych testów w katalogu gracza (żaden skrypt nie szuka okna po
     tytule). Bez tego `FindWindowA` gry kończy drugą instancję i nie pozwala graczowi uruchomić własnej gry. Brak
     haka w instancji laboratorium → kod 7;
  3. **zdarzenia bez nazwy**: hak IAT `CreateEventA` podmienia nazwę na `NULL` w każdym wywołaniu, instalowany w
     `DllMain` (wątek wejścia startuje później) — we wszystkich trybach testowych, bo dotyczy też dzisiejszych testów
     obok gry gracza; brak haka w instancji laboratorium → kod 6;
  4. **`SHERWOODFIX_HDROOT`**: folder `hd\` projektu tylko do odczytu, kolektory `hd\work` wyłączone. WP-01a objął
     tylko tła (`hd\maps`, `hd\maps4k`); WP-00 przełączył na `DDM::HD::HdBaseFolder()` także postacie, ikony, klatki
     pośrednie, czcionki, menu, części menu i minimapy (`ddm_hd_sprites.cpp`, `ddm_hd_font.cpp`, `ddm_hd_menu.cpp`,
     `ddm_hd_patch.cpp`; zrzuty testu do `tools\out\harness` zostają przy `GameDir()`) — [Z] w logu lustra z `-HdRoot`
     0 × `HD sprites: no store`, postacie i interfejs w HD, `hd\` bez zmian; minimapy nieotwierane [N];
  5. **strażnik „gracz ma pierwszeństwo”**: wątek instancji laboratorium co 2 s szuka widocznego okna innego
     `Game.exe` i kończy własny proces, kod 5 (skrypt-nadzorca nie przeżyłby limitu czasu narzędzia);
  6. **`SHERWOODFIX_NOPRESENT`** — pomija `Present` i woła `ID3D11DeviceContext::Flush()`; bez `Flush` pamięć
     i tempo się sypią (§3.4);
  7. **dziennik pełnych ścieżek**: przy `SHERWOODFIX_LAB` hak `CreateFileA` w `diag.cpp` zapisuje do logu pełną
     ścieżkę pierwszego otwarcia `.bks`, plików `Savegame`, `Campaign.bck` i folderu języka (dowód do A0.2);
  8. **mapowanie „bank” bez nazwy** (WP-00 ✔): hak IAT `CreateFileMappingA` podaje `lpName = NULL` we wszystkich
     trybach testowych (§2.4) — inaczej pierwsza uruchomiona instancja narzuca swój `.bks` pozostałym i grze gracza.
     Brak haka w instancji laboratorium → także kod 6 (kod 6 = „nazwany obiekt jądra gry nie dał się odnazwać”:
     zdarzenia albo mapowanie; wolnego kodu w 4–7 nie było).
- Deklaracje `TestHarness::LabName()`, `Diag::LabFileStats()` i `DDM::HD::HdBaseFolder()` są od WP-00 w
  `test_harness.h`, `diag.h`, `ddm\ddm_hd.h`.
- `tools\hctl.ps1` ma `-Root` (domyślnie katalog projektu); `stat` ma na końcu `tick=`, `lab=`, liczniki otwarć
  plików i zdarzeń (WP-01a).
- **Zestawy stanu** (`coopmirror\fixtures\`, opis w `fixture.txt` każdego; każdy z `Campaign.bck`, który kładzie
  `-ResetSaves` — gra czyta go przy „Kontynuuj” i zaraz zapisuje nowy) [Z, WP-01b §2]:
  - **F1** — Lincoln, Robin sam na prawej wieży zamku (punkt „Kontynuuj” z 2026-11-19; WP-01a);
  - **F2** — Nottingham nocą, misja „Robin powrócił do Nottingham / Marion”, **czterech bohaterów** (Robin, Stuteley,
    Sly Poborca, Merlin Garbarz) razem przy świecie ~980,3310, nikt nie zaalarmowany; mapa 2304×3520; „Kontynuuj”
    ~440 taktów po zamknięciu okien startowych misji, `Restart` = start misji. Bohaterowie stoją ~200 px nad dolną
    krawędzią mapy — cel poniżej nich leży pod paskiem interfejsu;
  - **F3** — obóz Sherwood jako „Kontynuuj” profilu 1 (`backups\savegame_camp_test_2026-11-17`); mapa 1920×1088,
    pięciu bohaterów; obóz otwiera się z menu pauzy jak misja; `Campaign.bck` po wczytaniu za każdym razem inny (§2.14).
- **Scenariusze** `tools\coop_scn\*.scn` (WP-01b): `f1_walk` (F1: Robin klawiszem, kamera, cztery przejścia, klawisz
  bohatera 2×), `f2_spread` (F2: trzech bohaterów w trzy strony w ciągu sekundy, potem czwarty, potem wszyscy — początek
  N3), `where_heroes` (pozycje bohaterów 1..5 w świecie). Bez walki (klik w strażnika kończy się walką, a porażka misji
  zatrzymuje takty); gesty `wstroke`, `hstroke` są w języku scenariuszy, nieużyte [N]. **„Klik w świat” jest dziś w
  skrypcie** (kamera strzałkami, potem `moveto` w punkt `(świat − kamera) × zoom` z `stat`): zależy od tempa
  przewijania i od tego, czy punkt da się pokazać, `camto` trwa do kilkunastu sekund, a ruch kamery trafia do nagrania
  jako zdarzenia kat. 0 kod 3. Przy `-Coop 1` (WP-10a ✔) scenariusze używają poleceń DLL z `coop_test` (§6.3):
  `camto` = `co cam`, `wclick` / `hclick` = `co wclick` (bez ruchu kamery), `hero N` = `co hero N`; nowe słowa
  `untilfight [S]`, `untilnofight [S]`; scenariusz N1 — `tools\coop_scn\n1_fight.scn`. Współrzędne ekranu z
  `coop_run.ps1` (2560×1440) nie pasują do INI luster.
- INI luster: 1280×720, bez HD, `VSync=0`, bez klatek pośrednich; osobne przebiegi w konfiguracji gracza (2560×1440,
  HD przez `SHERWOODFIX_HDROOT`) i mieszanej są częścią kryteriów.
- Dźwięk i wskaźnik: `tools\audio_check.ps1 -ProcessId` → „no audio session”; `desktopBlocked=` w `stat`.
- **Tempo** (WP-01b): `-Tempo -Names A,B -Seconds 20` mierzy A samą, obie razem i B samą (zmierzone 25,0 / 25,0 /
  25,0 taktu/s); próg `-MinTickRate` 15/s (nominał 25). `-Run` mierzy tempo wszystkich instancji przez 3 s po wejściu
  do misji i zapisuje `slow=` do `coop_<s>_<tag>_run.txt`. Poniżej progu wynik to „odłożony” (`DEFERRED`, kod 3), nie
  FAIL; różnica haszu jest zawsze FAIL, niezależnie od tempa.
- **Werdykt** (WP-01b): `coop_lab.ps1 -Verdict -Session S -Names A,B -Tags t1,t2` → `tools\coop_compare.py --verdict`
  na plikach haszu dwóch katalogów (jedna nazwa = jedno lustro). Porównywane w każdym takcie: `all`, `humans`,
  `holdrand`, `logic` (liczba `rand()` logiki), `n`, `ctr`; `render`, `sound`, `soundcode`, `ev` tylko wypisane
  (generator dźwięku jest izolowany i różni się nawet między dwiema powtórkami). Takty od 0 bez dziur. Wynik `PASS` |
  `FAIL tick N` | `FAIL only K of N ticks` | `DEFERRED …`. **Tolerancja zaniku** (`--cosmetic-ok`, domyślna w
  `-Verdict`): takt, w którym różnią się tylko `all` / `humans`, jest równy wyłącznie wtedy, gdy oba przebiegi mają
  zrzut elementów tego taktu, a zrzuty różnią się tylko polami zaniku (§4.1 poz. 12) — wynik `PASS (K ticks differ
  only in the drawn-frame fade)`; bez zrzutu `FAIL tick N`. Zrzut co takt (`-DumpEvery 1`) to ~44 MB na 1 600 taktów.
  **`-Strict`** wyłącza tolerancję. Dalsze tryby: `-Run` (zestaw → start → `coop rec|play` → „Kontynuuj” →
  scenariusz → N taktów sesji → stop; `-Busy`, `-RecFrom`), `-Mutual`, `-PriorityTest`, `-UserFiles`, `-AddCampaign`,
  `-MakeFixture -CampaignFrom` — opis w nagłówku skryptu.
- [N] **Ślad tworzenia rozkazów** w plikach sondy: nagranie i powtórka różnią się adresami wywołań od drugiego w
  górę (F1 takt 507: `0x0048D34B…` ↔ `0x00644FA9 0x00643867…`, obszar CRT; F2 takt 357), przy równych rodzajach,
  kolejności i licznikach — hasz od tego nie zależy. Przyczyna (odczyt stosu w sondzie albo inna droga wywołania przy
  wstrzyknięciu) nieustalona (WP-01b §7 pkt 4).
- **Wzorzec A0.1** dla każdego pakietu toru G: nagranie `m1` (F1, `coopmirror\A\tools\out\harness\coop_m1_*`, zrzut
  co takt) i jego powtórka `busy` na budowie WP-01a. Próba: `-Run -Names B -Fixture F1 -Mode play -Session m1 -Tag <t>
  -RecFrom A -DumpEvery 1 -Ticks 1600`, potem `-Verdict -Session m1 -Names A,B -Tags busy,<t> -Strict` → PASS bez
  tolerancji (WP-00 §7.1).
- **Wyścig w `Enter-FromMenu`** (`coop_lab.ps1`, WP-00 §8 pkt 1): gdy pierwszy takt po wczytaniu „Kontynuuj” wypadnie
  między dwoma odczytami `tick` (1,5 s), skrypt uznaje grę za działającą, nie klika „Kontynuuj” i instancja stoi w menu
  pauzy (raz na ~15 wejść do misji). Poprawione w **WP-10a** ✔.
- **`-Run` w trybie co-op** (WP-10a ✔): przy `-Coop 1` sonda się nie instaluje, `-Run` zbroi `co rec` / `co play` /
  `co session` / `co stop`, `-Verdict -Coop 1` porównuje dzienniki wykonania (linie X — polecenia, R — wyniki),
  `-Camera local` = powtórka z własną kamerą. Od WP-10b ten sam przebieg pisze od taktu 0 pliki `coop_<s>_<tag>_hash.txt`
  (format sondy — `-Verdict` bez `-Coop` i `coop_compare.py` czytają go wprost), `_rand.txt`, `_dump.txt`,
  `_census.txt` (+ `_raw.txt` przy `co rawdump`); każdy klucz haszu porównuje `tools\out\coop\wp10b\hashcmp.py`. Zrzut
  co takt od taktu 0: `SHERWOODFIX_COOP_DUMPEVERY=1` w środowisku przed `coop_lab.ps1` (`-DumpEvery` dotyczy tylko
  sondy — dopięcie `co dumpevery` przy `-Coop 1` proponuje WP-10b §6). N1 = nagranie `n1v` (WP-10b; poprzednie `n1b`
  z WP-10a nagrane bez warstwy determinizmu).
- **Zapisy w lustrach co-op** (WP-13 ✔): proces co-op czyta i pisze tylko `Data\Savegame_coop` lustra, w laboratorium
  odświeżany z `Data\Savegame` lustra przy każdym starcie (`-ResetSaves` i `-Run` działają jak dotąd); pliki
  `SAVE_POINT` (`SP1`, `QuickSave`) zostają między przebiegami. Wejście do poziomu bez kliknięcia: `co load <slot>` z
  menu głównego (slot inny niż `Restart` — §2.1); `wp13\lab13.ps1 -Plant` kładzie plik zestawu jako slot.
- **Nagrania M1** (pliki w lustrze nagrywającym, `tools\out\harness\coop_<s>_*`): **N1** `n1v` (A, F1, 3 035 taktów, 150
  poleceń, walka, gesty; WP-10b), **N2** `n2` (A, F2 od `Restart` jako slot `N2Start`, `Initialize` + odprawa w
  `PostInitialize`, `f2_spread`, 2 507 taktów; WP-13 — bez przelotu kamery skryptu), **N3** `n3c` (A, F2, 2 039 taktów;
  WP-11a), **N4** `n4c` (A, F1, skryptowa kamera i okna w takcie, 635 taktów, `SHERWOODFIX_COOP_SCAM=take=144@100` i
  kliknięcie okien 640,526 / HD 1280,886; WP-11c), `n1s` (B, klik zaznaczający w takcie 136 — test listy rysowania i
  testu trafienia; WP-11b), `g13` (A, interfejs do A1.3; G0), `n1g` (N1 z oryginalnym szumem). Zapisy youtubera do sondy
  słuchu: `coopmirror\fixtures\YT_g0\`. Skrypty serii i werdyktów pakietów (`series.ps1`, `verify.py`, `deepcmp.py`,
  `cendiff2.py`, `trapsites.py`, `divcmp.py`) leżą nieśledzone w `tools\out\coop\wp1*\`, `tools\out\coop\g0\`.
- **Werdykt powtórki po M1** (`tools\out\coop\wp12\verify.py`): każdy klucz haszu lekkiego w każdym wspólnym takcie,
  każde losowanie generatora wspólnego, linie X / R (linie R bez pola `cam=` — lokalna kamera nadawcy); hasz pełny
  `total` i `core` takt po takcie wobec przebiegu wzorcowego lustra A (`co deepevery 1`).
- Sieć w laboratorium: tylko `127.0.0.1` (bez pytania Zapory na ekranie gracza).

### 6.2 Testy bez gry
`tools\cooptest\net\`, `tools\cooptest\lockstep\`, `tools\cooptest\x87\` — programy konsolowe x86 z własnym CMake
(ścieżka `cmake` jak w `tools\deploy.ps1`), budowane w `tools\out\coop\ut_<pakiet>`. Nasłuch tylko na `127.0.0.1`.
Sieć: opóźnienie, drganie, zerwania, błędne hasło, limity prób, za długie i błędne komunikaty, cztery połączenia.
Lockstep: sztuczna symulacja, 2–4 graczy, kolejność rotowana, okno ramek.
- **`net_test.exe`** (WP-02 ✔; `--quick`, `--seed N`, `--only T3,T5`): T0–T9 — ładowanie na żądanie, polityka adresów,
  100 000 komunikatów, pliki, zerwanie i powrót, hasło, limity prób, błędne ramki, cztery połączenia, fuzz. Wyniki:
  `tools\cooptest\net\results\`.
- **`lockstep_test.exe`** (WP-20 ✔; te same przełączniki, `--only L2,L8`): L0 format i walidacja, L1 kolejność, L2
  symulacja 2/3/4 graczy z opóźnieniem i drganiem, L3 bramka przy zawieszonym graczu, L4 nadrabianie, L5 zmiana D,
  L6 wstrzyknięta różnica haszu, L7 rozłączenie i powrót na granicy epoki, L8 integracja przez `coop_net` na
  127.0.0.1. Wyniki: `tools\cooptest\lockstep\results\`.

### 6.3 Polecenia testowe `co …`
- **Są (WP-00 ✔)**: `co help`, `co stat` (kamera i zoom jako float, takt silnika, kontekst, haki, potok; tylko
  odczyt, działa też przy `Enabled=0`), `co stall MS` (postój — bramka wstrzymuje takt, ścieżka `RetrySoon`),
  `co catchup N` (gałąź `CatchUp` tempa). Rozdzielnik obsługuje `stat`, `help`, `stall`, `catchup` sam, przed
  modułami; takt sesji do `co stat` dopisze WP-INT — do tego czasu własne polecenie modułu (np. `co session`).
- **Są (WP-10a ✔, `coop_test`)**: `co rec` / `co play` / `co stop`, `co session` (takt sesji, kamera float, zoom,
  liczniki `coop_cmd`), `co wclick X Y [R]` (klik w punkt świata bez ruchu kamery i bez kursora Windows), `co cam X Y`,
  `co hero N`, `co wander on|off`, `co tr` (pola trzech obiektów tłumacza), `co tickblock skip|replay`, `co testhelp`.
  Takt sesji w `co stat` — WP-INT.
- **Są (WP-10b ✔, `coop_det` / `coop_hash`)**: `co det`, `co seed X`, `co noise det|game`, `co voice det|game`,
  `co randdump`, `co dethelp`; `co hash`, `co dump`, `co dumpevery N`, `co randlog [all]`, `co rawdump ID,…`,
  `co hashhelp`.
- **Są (M1)**: WP-11a `coop_trap` — `co trap help|set|off|list|stat|dump|clear`, `co sound off|on|state`; WP-11b
  `coop_view` — `co view [fix|drawlist|guard|volatile on|off]`, `co view fault none|drawlist|flags|cutframe`,
  `co view poke T|off`, `co viewhelp`; WP-11c `coop_cam` — `co scam [on|off|objs]`, `co scam take ID [T]`,
  `co scamhelp`; WP-12 `coop_hash` / `coop_barrier` — `co deephash [census|flip51]`, `co deepevery N`,
  `co barrier [off|light|deep] [passes|nopasses]`, `co barrier hud rect|show|press N`, `co barrier census [auto]`,
  `co barrierhelp`; WP-12b `coop_contest` — `co contest [stat] | fix sprite|rect|titbits|all on|off | census on|off |
  ai ID[,..] | trapai X[,..]`, `co contesthelp`; WP-13 `coop_sync` / `coop_saveroot` — `co save NAME [T | path [T]]`,
  `co load NAME [hold]`, `co go`, `co sync`, `co profile [insert … | restore | own …]`, `co saveroot`, `co synchelp`;
  G0 — `co noise probe on|off` (sonda szumu). Zmienne testowe — dodatek C.
- **Dalej**: `co host` / `co join` · `co lag MS DRGANIE` (`Net::SetSimLag`) · `co freeze MS` (`DebugStall`) ·
  `co corrupt` (`DebugSendRaw`) · `co cheat win`.

### 6.4 Komputer partnera: tabela x87 (G1a) i powtórka (G1)
- **G1a — od razu**: `x87table.exe` (gotowy — WP-03: `tools\out\coop\ut_x87\Release\x87table.exe`, instrukcja
  `tools\cooptest\x87\CZYTAJ.txt`; jeden plik, bez gry, kilka sekund): przy słowie gry `0x027F` (informacyjnie też
  `0x007F`, `0x037F`) liczy `fsin`, `fcos`, `fptan`, `fpatan`, `fyl2x`, `f2xm1`, `fscale`, `fprem` (informacyjnie — gra go nie wykonuje), `fsqrt` i łańcuch
  `pow` skopiowany z CRT gry dla miliona stałych argumentów (klasy z argumentami gry i brzegowe), zapisuje skróty
  wyników 80-bitowych oraz po zaokrągleniu do `double` i `float`, model procesora; na procesorze hybrydowym osobno
  dla każdego rodzaju rdzenia. Wynik użytkownika: `tools\cooptest\x87\results\i9-9900K.txt`. Partner uruchamia
  i odsyła `x87table_result.txt` (zapis jako `results\<procesor>.txt`), porównanie `x87table.exe compare` (WP-03 §6).
  Różnica → §4.6. Program jest niepodpisany — SmartScreen ostrzeże (opisane w `CZYTAJ.txt`).
- **G1 — po G0 (G0 ✔; zestaw robi WP-14 — trwa)**: zestaw `SherwoodCoopKit` (ZIP): testowy `winmm.dll`, INI 1280×720,
  stan wprost w folderze co-op (`Data\Savegame_coop` z `Profiles` — wtedy kopia profili partnera się nie wykona — albo
  własny `SaveRoot`), nagrania N1–N4 (N2 = `n2` + slot `N2Start`, z odprawą w `PostInitialize`), skrypt jednym
  kliknięciem (bez UAC, tryb ukryty, wczytanie bez menu przez `co load <slot>`, powtórki w trybie przyspieszonym, zebranie
  haszy lekkich i pełnych, logu, modelu procesora, zestawienia plików, informacji, gdzie system zapisał pliki;
  przywrócenie `winmm.dll`). Wynik: powtórka partnera ↔ nagranie użytkownika — hasz lekki, losowania, linie X / R i hasz
  pełny `core` (werdykt jak w §6.1).
- **Stan (WP-14 ✔ `a4f9f65`)**: `release\coop\SherwoodCoopKit.zip` (poza repozytorium; 2,7 MB; budowa G0 `246E9FEE…`, ma
  stany z zapisów użytkownika — tylko dla partnera), `tools\coop_kit.ps1 -Compare WYNIK.zip` → `G1: PASS` / `FAIL`. Próba na
  czystym lustrze — PASS. **Laptop użytkownika: G1 PASS** (i5-1235U, rdzenie P i E, tabela x87 EQUAL, 6 / 6). Partner —
  czeka (wysłać ZIP). Otwarte (WP-14 §6): Ctrl+C w oknie skryptu, tryb kopii z prawdziwym `Program Files` / błąd 740,
  procesor hybrydowy bez przypięcia wątku (przy FAIL — `x87table`), SmartScreen / antywirus.

### 6.4a Testy LAN z użytkownikiem (PC + laptop)
Paczka `release\coop\SherwoodCoopLAN.zip` (`tools\coop_lan.ps1`; `-Proba` — próba na sucho na czystych kopiach,
`-ProbaResztki` — resztki po nieudanej próbie), instrukcja `docs\coop\TEST_LAN_PL.md`, w paczce `CZYTAJ.txt`,
`URUCHOM_HOST.cmd`, `URUCHOM_KLIENT.cmd`, `PRZYWROC.cmd`. Skrypt `lan.ps1`: kopia plików gracza i dziennik w
`<gra>\coop\kopia_<czas>\` (tryb „kopia” dla `Program Files` — `_robocze\`), przywracanie w `finally` i przy każdym starcie;
odmowa, gdy w grze są resztki co-op bez kopii; wyniki `WYNIK_LAN_*.zip` bez nazw, ścieżek i hasła (logi, `coop_sync.txt`,
`coop_div_*`). Zapora: profil sieci **publiczny zostaje**, w oknie Zapory zaznaczyć „Sieci publiczne” (decyzja §12 pkt 30).
Każda nowa budowa = nowa paczka na **obu** komputerach (`HELLO` porównuje CRC `winmm.dll`).
| Test | Wynik | Co z niego wyszło |
|---|---|---|
| LAN 1 (2026-12-01) | SYNC u klienta nie ruszył (90 s, PC grał sam) | folder roboczy `<gra>\coop\` zamiast `tools\`, `SYNC_ABORT` / `RS_H0` zamiast ciszy, środkowy przycisk myszy (WP-LAN-2) |
| LAN 2 (`lan_test2`) | 4 470 taktów, 0 różnic | menu Esc / okno u jednego stało 36 s u drugiego, Alt+Tab pauzował → WP-40; martwe wejście po Alt+Tab → WP-40b |
| LAN 3 (`lan_test3`) | obóz 3 596 taktów równo; misja HB — rozjazd w takcie 2625 epoki 2, 87 z 8 394 haszy różnych, bez leczenia | leczenie i zapis danych rozjazdu, ostrzeżenia `.data`, skrypt LAN odporny na resztki, znaczniki po nowemu (WP-LAN-3); „ucięty z prawej” obraz laptopa — z logu to nie okno ani prezenter (kamera klienta 80 px wyżej po SYNC 2); potrzebne zdjęcie ekranu |
| **Następny** | — | najnowsza paczka (WP-50, `winmm.dll` `8E56B3AC…`): obóz → misja długo (pierścień i spis przy rozjeździe), start misji i okna dla obu, koniec misji z „Nie” gospodarza, Alt+Tab, Esc, wyjście i powrót klienta, strona F10, znaczniki, zdjęcie ekranu laptopa (`docs\coop\WP-LAN-3.md` §7, `WP-41.md` §5, `WP-40b.md` §5, `WP-50.md` §9) |

### 6.5 Sesje przez internet (G2, G3)
**G2 — z kolegą**: instrukcja `docs\coop\INTERNET_PL.md` (WP-44): przekierowanie TCP 28100 w routerze na stały adres PC
(tylko TCP, jeden port, bez DMZ / UPnP), sprawdzenie CGNAT (wtedy VPN), okno Zapory, adres publiczny i hasło prywatnie;
czego nie udostępniać (`SherwoodFix.ini` z hasłem, `coop_return.bin`, zrzuty z hasłem); wyłączenie reguły po grze. Zbieranie
— `WYNIK_LAN_*.zip` z paczki LAN (zamiast planowanego `coop_collect`). Plan poniżej — pierwotny:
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

**M0 — laboratorium, rusztowanie, rozpoznanie** — zamknięty poza G1a (A0.1–A0.4 zaliczone; rozpoznanie obozu WP-30c
przesunięte do fali 3, potrzebne dopiero przed M6)
- A0.1 Dwie budowy: bez opcji (`SHERWOODFIX_COOP=OFF`) i z opcją przy `Enabled=0`. W obu: brak haków co-op w logu,
  `coop_lab.ps1 -Smoke` (F1, 500 taktów) bez błędów. Dowód „bez zmian”: nagranie sondy w lustrze na **budowie
  WP-01a** (wzorzec) i powtórka na każdej z dwóch budów — hasz i ciąg losowań równe przez ≥ 1 500 taktów. DLL 1.3.8
  w lustrze się nie uruchamia (nie ma strażników ani zmienionego tytułu okna — WP-01a §4 pkt 3); porównanie budowy
  WP-01a z 1.3.8 robi raz sesja główna w katalogu gry. Pełne `hsoak.ps1` w katalogu gry robi sesja główna przed
  wgraniem czegokolwiek graczowi. Budowy: `tools\out\coop\build` (ON) i `tools\out\coop\build_off` (OFF); procedura
  z wzorcem `m1` — §6.1. **✔ PASS w WP-00** (OFF: 0 symboli `Coop`, 0 linii `Coop:`; ON z `Enabled=0`: bez haków
  co-op; `-Smoke` PASS; powtórka `m1` równa wzorcowi `-Strict` na obu budowach, ≥ 1 629 taktów).
- A0.2 Dwie ukryte instancje z luster grają F1 po 2 000 taktów. Sprawdzone: instancja uruchomiona z cudzym
  katalogiem roboczym kończy się z wpisem w logu; pełne ścieżki otwartych plików (`.bks`, `Savegame`, `Campaign.bck`,
  `1045\`) leżą w lustrze; skróty `DATA\Savegame`, `Campaign.bck`, `SherwoodFix.ini`, `SherwoodFix.log` gracza przed
  i po — równe; `stat` pokazuje trzy zdarzenia bez nazwy; `FindWindow` z tytułem gry zwraca 0; obie „no audio
  session”; brak `File open FAILED`. **✔ PASS w WP-01a.**
- A0.3 Wzajemny wpływ: nagranie sondy na lustrze A w pojedynkę i powtórka przy działającej misji na B — zgodne przez
  ≥ 1 500 taktów. Pierwszeństwo gracza: atrapa okna (poza ekranem) kończy instancje w ≤ 5 s (atrapa
  `tools\out\coop\wp01a\dummy\Game.exe`; w WP-01a pojedyncza instancja skończyła się po 1 s). **✔ PASS w WP-01b**
  (powtórka sama ↔ powtórka obok B bit w bit przez 1 631 taktów; instancje skończyły się po 2,05 s i 0,16 s).
- A0.4 Transport bez gry: 100 000 komunikatów z opóźnieniem 80 ± 30 ms w kolejności; plik 1 MB; zerwanie i powrót
  z żetonem; błędne hasło odrzucone przed parsowaniem; limity prób; komunikaty błędne i za długie zrywają
  połączenie bez awarii; cztery połączenia. **✔ PASS w WP-02** (dwa przebiegi, różne ziarna; także fuzz).
- **G1a** tabela x87 z komputera użytkownika i partnera porównana; przy różnicy WP-15 trafia do planu fal.

**M1 — determinizm na jednym PC** — **zamknięty** (WP-10a … WP-13; G0 ✔ — wszystkie kryteria jeszcze raz na jednej
budowie ON `246E9FEE…`, 43 przebiegi, zero rozjazdów symulacji; `docs\coop\G0.md`)
- A1.1 Nagranie N1 (F1 przez moduł co-op: zaznaczenie, marsz, walka, **dwa gesty miecza**; 3 000 taktów): trzy
  powtórki z identycznym haszem lekkim i ciągiem losowań; także przy takcie 5 ms i zajętym procesorze. **✔ PASS w
  WP-10b** (nagranie `n1v`, 3 035 taktów, 150 poleceń: p1–p3, `t5`, `busy`, `load`, `zoom` — dzienniki X i R, hasz
  lekki w każdym takcie i 3 946 losowań równe; `tools\out\coop\wp10b\verify_n1v.txt`) i **w G0** (także hasz pełny
  `total` i `core` między procesami w każdym takcie).
- A1.2 Powtórki w wariantach, po trzy przebiegi, zero rozjazdów: (a) kamera gdzie indziej; (b) kamera i kursor
  losowo; (c) 1280×720 kontra 2560×1440 HD; (d) klatki pośrednie i VSync wł./wył.; (e) takt 5 ms; (f) dźwięk
  wyłączony; (g) procesor zajęty, niski priorytet; **(h) zoom w tę i z powrotem co ~200 taktów — animacja natywna
  (1280×720) i „lupa” (2560, HD); (i) nagranie N2 od samego startu misji (wczytanie `Restart`, okna otwierane przez
  dane poziomu — rozmowa, tekst, w takcie albo w `PostInitialize` —, przelot kamery) z losowymi postojami 0,5–5 s
  między taktami; (j) nagranie N3 na F2: trzech bohaterów wysłanych naraz w różne strony (początek:
  `tools\coop_scn\f2_spread.scn`), kamera powtórki w innym rogu mapy i w innej rozdzielczości.** **✔ PASS**: (a)–(g),
  (j) — WP-11a (po jednym przebiegu), WP-11b (po trzy, `tools\out\coop\wp11b\verify_a12.txt`); (h) — WP-11c na N4
  (skryptowa kamera: 10 / 10, natywna animacja i „lupa”); (i) — WP-13 na N2 (`n2`, ×3 z postojami 0,5–5 s, hasz pełny
  w każdym takcie) — **bez przelotu kamery skryptu** (start F2 go nie ma; [N] → WP-22); wszystkie jeszcze raz w G0.
- A1.3 Bariera zapisu: 3 000 taktów z użyciem interfejsu (portrety, ekwipunek, mapa, menu Esc, F10) — zero naruszeń
  albo każde opisane i obsłużone. Drogi HUD z §2.16 dostają polecenia dopiero w WP-32: w A1.3 są omijane, a próba
  kontrolna (jedno naciśnięcie przycisku portretu `panel+0x5FC`) musi dać naruszenie wskazane przez barierę. **✔ PASS
  w WP-12 i G0** (`g13`: 3 042 sprawdzenia, jedyne naruszenie = próba kontrolna; N4 z oknami w takcie — 0 naruszeń).
- A1.4 Scena z kwestią mówioną: z hakiem kwestii (§4.1 poz. 20) zgodna w czasie rzeczywistym, przyspieszona i bez
  dźwięku; bez haka (`co voice game`) — zmierzone, ile taktów różni się powrót AI. Scena ze strażnikami przy źródłach
  dźwięku (słuch, §4.1 poz. 33): z hakiem szumu zgodna przy dźwięku wł. / wył. i kamerze blisko / daleko; bez haka
  (`co noise game`) — zmierzone, jak często decyzja AI się różni. **✔ PASS w WP-12 i G0**: kwestia — z hakiem 0 różnic,
  bez haka powrót SI po 22 (40 ms) i 126–163 taktach (5 ms); słuch — każde źródło ma zasięg 0, szum ze źródeł zawsze 0,
  z hakiem i bez to samo (G0 §3).
- A1.5 Zapis w środku powtórki — także gdy wynik drogi czeka na odbiór — nie zmienia dalszych haszy; dwa przebiegi po
  wczytaniu tego samego pliku (z misji, z menu głównego bez kliknięcia, pod innym profilem — z polami profilu z
  §2.17 wstawionymi jak przez `SYNC_GO`) zgodne przez 2 000 taktów; 10 wczytań z rzędu; zapisy gracza i jego
  „Kontynuuj” bez zmian. **✔ PASS w WP-13 i G0** (hasz pełny po `SAVE_POINT` równy wzorcowi w każdym takcie; H0 `core`
  i kamera ×10 identyczne i równe H0 klienta; bez wstawienia pól profilu rozjazd od taktu 1186).
- A1.6 Pułapki sprzętowe: lista odczytów pól LOKALNYCH w czasie `o_EngineTick` pusta poza miejscami
  zneutralizowanymi (w N1, N2, N3). **✔ PASS** — WP-11c (N1, N3, N4), G0 (także N2): 0 nowych miejsc.
- **Bramka G0:** A1.1–A1.6. Jeśli A1.2 nie przejdzie po dwóch rundach poprawek — stop i decyzja użytkownika.
  **✔ GO (2026-11-30, `83659e1`)**: A1.1–A1.6 na jednej budowie, hasz pełny równy między procesami na N1–N4 i w obozie
  F3, H0 gospodarza w miejscu = H0 klienta z menu. Otwarte do M2: awaria wczytania innego poziomu z wnętrza poziomu
  (A2.6, §10 R20), N2 bez przelotu kamery (WP-22), porównanie haszu między maszynami na `core` (WP-21a, WP-22).

**G1 — komputer partnera** (po G0 ✔ i WP-14; w kalendarzu równolegle z M2): powtórki N1–N4 równe nagraniom użytkownika
(hasz lekki, losowania, X / R, hasz pełny `core`). Różne →
analiza i §4.6; dwa nieudane podejścia → stop i decyzja. **✔ PASS na laptopie użytkownika** (2026-11-30, i5-1235U,
6 / 6, x87 EQUAL); partner — czeka. `Game.exe` laptopa różni się od PC tylko bitem LAA (WP-21c: tożsamość po kodzie i
danych przyjmuje taką parę).

**M2 — lockstep na localhost** — **zamknięty** (WP-21a, WP-21b, WP-21c, WP-22)
- A2.1 Dwie instancje, wspólny start z F1 (równe H0: `core` + kamera sesji), polecenia tylko u gospodarza, 2 000
  taktów — hasze lekkie równe w każdym takcie, hasz pełny `core` równy co N taktów i na końcu. **✔ PASS ×2 w WP-21b**
  (2 200 / 2 325 taktów, `core` w każdym takcie), potem jako regresja w każdym pakiecie M3 / M4.
- A2.2 Opóźnienie 80 ± 30 ms: 5 000 taktów, zero rozjazdów; ≤ 1 % taktów spóźnionych ponad 40 ms (*); wstrzymanie
  instancji na 5 s — druga staje po ≤ D taktach i rusza. **✔ PASS w WP-21c** (z `AutoDelay`).
- A2.3 Zamrożenie na 3 s: dogania w ≤ 3 s (*). **✔ PASS w WP-21c.**
- A2.4 20 kolejnych SYNC bez błędu; w miejscu < 5 s (*), z przeładowaniem poziomu < 30 s (*); po resync kamera
  **i zoom** każdej instancji tam, gdzie były, zrzut `-ShotOut` bez pasów; profil gospodarza („Continue”, `Profiles`)
  bez zmian, `Profiles` folderu co-op klienta bez wstawionych pól; start misji z przelotem kamery skryptu w
  `PostInitialize` (zestaw z Emb01 / S01 / S03 / S05) — H0 równe i 1 000 taktów równo. **✔ PASS w WP-22** w części
  SYNC-ów (≥ 20 z rzędu, w miejscu 0,2–0,43 s, z przeładowaniem 0,7–1,9 s, kamera i zoom wracają, profile bez zmian);
  start misji SA rozjeżdżał się w takcie 516 — przyczyna znaleziona i usunięta w WP-INT-1 (3 / 3 PASS, §4.1 poz. 41).
  **Otwarte**: przelot kamery skryptu w `PostInitialize` (brak zestawu), „lupa” HD po wczytaniu w miejscu [N].
- A2.5 Walidacja: zestaw błędnych ramek z programu testowego przeciw instancji — każda zrywa połączenie, instancja
  gra dalej; inny język albo zmieniony plik danych — `REJECT` z powodem. **✔ PASS w WP-21c** (55 / 55; odmowa przy
  uzgodnieniu 6 / 6 z prawdziwym klientem + 8 / 8 z programu), ponownie w WP-INT-1 i WP-44 (protokół 7, 55 / 55).
  [N]: inny język na żywo, `Renderer=0`.
- **A2.6 Wczytanie innego poziomu z wnętrza poziomu** (G0 §6 pkt 2: awaria HE → SA, 1 z 7 przejść): przyczyna ustalona
  — powtórzenie HE → SA z co-op i bez niego (szybki odczyt zapisu SA z HE w grze bez modułu) — i naprawiona albo
  obejście; potem 20 przejść poziom → inny poziom przez SYNC klienta (w tym HE → SA i wszystkie pary z `YT_g0`) bez
  awarii, H0 równe. **✔ PASS w WP-22** w części „20 przejść” (20 / 20 przez SYNC + 55 innych, razem 75 bez awarii);
  awarii nie udało się powtórzyć — przyczyna nieustalona (R20 zostaje: logi z `0x00552D2B`, `0x00649462`).

**M3 — dwóch grających, blokady** — **zamknięty poza A3.1 (długi), A3.2, A3.4** (WP-31a, WP-31b, WP-32 ✔; zostają
WP-33a, WP-33b). Dotąd [Z]: dwaj gracze na F2 — zaznaczanie, ramki, zastąpienie zaznaczenia, akcje uzbrajane obu (rzut,
akcja na dwa kliknięcia, łuk), remis, odmowy, przerywnik, SYNC z tabelą, rozłączenie; 2 609–2 615 taktów, hasz lekki i
`core` równe w każdym takcie, powtórka = nagranie.
- A3.1 Dwie ukryte instancje, F2, polecenia ze skryptu na obu, różne kamery i rozdzielczości: **10 000 taktów,
  identyczny hasz w każdym takcie**, hasz pełny równy na końcu. Blokady: 200 prób zaznaczenia bohatera trzymanego
  przez drugiego gracza (portret, klawisz, ramka, klik) — zero udanych; po odznaczeniu przejęcie udaje się w
  następnym takcie; 100 jednoczesnych zaznaczeń tego samego wolnego bohatera — zwycięzca ten sam na obu maszynach,
  na przemian obaj gracze; łuk, sakiewka i zmiana przedmiotu u obu naraz. Ślad kamery każdej instancji zgodny z jej
  skryptem.
- A3.2 Losowe wejście na obu („małpa”), 3 × 10 000 taktów przyspieszonych: zero rozjazdów albo każdy naprawiony;
  w tym polecenie otwierające okno.
- A3.3 A3.1 przez 2 000 taktów na F1 z klientem-widzem. **✔ PASS w WP-31b** (1600 × 900, własna kamera klienta,
  2 344 takty, ślad kamery = jego skrypt).
- A3.4 Cztery instancje (lustra C, D), F2, 2 000 taktów — hasze równe (projekt na 4 graczy sprawdzony choć raz).
- Otwarte dla WP-33a: A3.1 w pełnej długości (10 000 taktów, 200 prób, 100 remisów) z gestem miecza **klienta** w walce
  (poziom z walką dla obu), pozostałe id akcji (2, 4, 11, 13, 18, 20 …), łuk z celem w zasięgu, polecenia HUD i akcje
  „cała drużyna” (gdy powstaną — WP-32b); dla WP-33b — A3.2 (w tym polecenie otwierające okno w dwóch instancjach) i A3.4.

**M4 — przebieg sesji w misji** — **prawie zamknięty** (WP-40, WP-40b, WP-41, WP-43, WP-44, WP-50 ✔; zostaje reszta
WP-42 i próby na żywo z testu LAN)
- A4.1 Gospodarz startuje misję (z F3 przez obóz u siebie albo ze startu kampanii): obie instancje w misji, H0
  równe, okna otwarte przez logikę na starcie misji (dane poziomu) zamknięte na obu, 1 000 taktów. **✔ w laboratorium
  (WP-41 `flow3` 17 / 17)** i na żywo w teście LAN 3 (obóz → HB); tekst startu u obu — [N] na żywo (test LAN 5).
- A4.2 Wczytanie, szybki odczyt, powtórka misji u gospodarza — po 5 razy; SYNC i równe hasze; próby klienta
  (zapis, wczytanie, powtórka) zablokowane. **Częściowo** — SYNC wczytań ✔ (WP-22, A2.4), blokady klienta w menu Esc ✔
  (WP-40); seria 5 × każde na żywo — otwarte.
- A4.3 Celowy rozjazd ×5: wykryty w ≤ 50 taktach, resync, 2 000 taktów równo, blokady zachowane. **Częściowo** —
  `co corrupt core` / `seed` → SYNC, 150 taktów równo, jeden SYNC rdzenia na poziom (WP-LAN-3), blokady po resyncu ✔
  (WP-32); pełne ×5 z 2 000 taktów — WP-42.
- A4.4 Menu Esc u klienta 10 s; okno z logiki zamykane w różnym czasie; okno „cele wykonane”: pytanie tylko u
  gospodarza, jego „nie” zamyka okno na obu, „tak” kończy misję na obu w tym samym takcie; instancja **widoczna** traci fokus
  (prawdziwy Alt+Tab — użytkownik albo `coop_lab.ps1 -Focus`, gdy komputer bezczynny ≥ 120 s): druga gra dalej,
  wskaźnik Windows wolny, tekst pisany w innym oknie nie trafia do gry, po powrocie wejście działa. **Zmienione decyzją
  użytkownika (WP-40)**: menu Esc nie zatrzymuje nikogo (świat tyka pod menu) — ✔ w laboratorium (`f2_esc`, `f2_esc2`);
  okna skryptu — czekanie z napisem (WP-41 ✔); okno „cele wykonane” — „tak” ✔ w laboratorium, „nie” [N]; prawdziwy
  Alt+Tab (WP-40b) — [N], test LAN użytkownika.
- A4.5 Koniec misji (`co cheat win`): ten sam takt; klient czeka; następny start → SYNC. **✔ w laboratorium (WP-41,
  `co flow win`)**.
- A4.6 Zabicie procesu klienta: komunikat w ≤ 6 s; „graj dalej” = nowa epoka bez niego, jego bohaterowie wolni;
  powrót z żetonem, SYNC (nowa epoka z nim), 1 000 taktów. **✔ PASS w WP-43** (komunikat od razu, nowa epoka po 3,4 s,
  bohaterowie wolni, powrót z biletem po restarcie procesu, SYNC, 250 taktów równo — „1 000 taktów” nie mierzone).
- A4.7 Zabezpieczenia: nasłuchu nie ma, dopóki gospodarz nie otworzy sesji, i znika po komplecie; proces z
  uprawnieniami administratora odmawia; błędne hasła wyczerpują limit i zamykają nasłuch; „wrogi klient” z programu
  testowego nie wywołuje awarii ani zmiany stanu gry. **✔ PASS w WP-44** (nasłuch zmierzony `Get-NetTCPConnection`,
  „administrator” przez flagę testową — gospodarz zawsze odmawia, klient bez `AllowElevated` też; A0.4 z T4h, A2.5
  55 / 55, wrogi członek zerwany, gospodarz gra dalej). [N] prawdziwe UAC, `-GAMEPAD`.
- A4.8 (nowe, WP-50) Sesja otwarta i dołączona wyłącznie ze strony F10 — **✔ PASS** (9 kontroli, 602 takty, `-Strict`);
  panel budowy publicznej bez zmian ✔.
- **Bramka G2:** sesja przez internet (§6.5), misja. Zaliczona: 30 minut bez awarii, ≤ 1 resync na 10 minut, każdy
  rozjazd ze zrzutem. Niezaliczona → rundy poprawek.

**M5 — poprawki po G2.**

**M6 — obóz wspólny i kampania**
- A6.1 Obóz (F3) w dwóch instancjach: obaj zaznaczają bohaterów (blokady jak w misji), panele drużyny równe na obu
  (także po zaznaczeniu z zastąpieniem), bariera bez naruszeń albo każde zamienione na `CAMP_ACTION`; 5 000 taktów
  równo.
- A6.2 Start misji: każdy gracz wysyła swoich bohaterów do strefy wyjścia (ikona `CAMP_ACTION(SEND)` i klik) i drużyna
  = bohaterowie w strefie, równa na obu; wybór misji na mapie i V działają tylko u gospodarza (mapa → SYNC); misja
  rusza u obu z równym H0.
- A6.3 Koniec misji w punktach wyjścia (warunek skryptu poziomu, §5.7): pytanie tylko u gospodarza, ten sam takt
  końca; powrót do obozu u obu.
- A6.4 Trzy misje z rzędu z obozem; zapis u gospodarza i powrót do sesji po ponownym uruchomieniu gry obu graczy.
- **Bramka G3:** sesja przez internet z pełną pętlą obóz → misja → obóz.

**M7 — wydanie** (decyzja użytkownika, §12).

Kolejność: M0 (+G1a) → M1 → G0 → (G1 w tle) → M2 → M3 → M4 → G2 → M5 → M6 → G3 → M7. M3 nie zaczyna się przed
wynikiem G1 (spełnione — G1 na laptopie użytkownika). **Stan 2026-12-02**: M0 (poza G1a partnera), M1, M2 — zamknięte;
M3 — bez WP-33a / WP-33b; M4 — bez reszty WP-42; obóz idzie w lockstepie już przed M6 (test LAN 3), więc WP-61 może iść
przed G2 / równolegle z nim. Następne: test LAN użytkownika z najnowszą paczką → G2 z kolegą.

---

## 8. Pakiety pracy

### 8.1 Tory i zasoby wspólne
| Zasób | Reguła |
|---|---|
| **Tor gry (G)** — budowa DLL, wgranie do luster, uruchamianie gry | **jeden pakiet naraz.** Budowa w `tools\out\coop\build` (`cmake -S src -B tools\out\coop\build -A Win32 -DSHERWOODFIX_COOP=ON -DFETCHCONTENT_SOURCE_DIR_MINHOOK=<projekt>\src\build\_deps\minhook-src`; `cmake` — ścieżka z `tools\deploy.ps1`), wgranie tylko do luster, start tylko przez `coop_lab.ps1`. |
| Katalog gry użytkownika, `src\build`, `tools\deploy.ps1`, `winmm.dll` gracza, `hd\` | tylko sesja główna. Pakiety nie dotykają; `hd\` wyłącznie do odczytu przez `SHERWOODFIX_HDROOT`. |
| **Tor kodu (K)** — bez gry | **do dwóch naraz** obok toru G (razem najwyżej 3 subagentów). Własne pliki, katalog budowy `tools\out\coop\ut_<pakiet>`, tylko programy z `tools\cooptest\`; rozpoznanie — tylko listing i własna notatka. |
| Pliki toru K a budowa DLL | plik z trwającego pakietu toru K nie jest na liście źródeł DLL ani włączany przez pliki z tej listy; dopisuje go pierwszy pakiet toru G, który go używa (WP-21a: `coop_lockstep`, WP-21b: `coop_net`). Nagłówki protokołu są rozdzielone według właściciela (§3.8). |
| Pliki wspólne: `src\CMakeLists.txt`, `dllmain.cpp`, `config.*`, `timing.cpp`, `test_harness.*`, `window_manager.cpp`, `diag.*`, `view_zoom.cpp`, `ui_scale.cpp`, `ddm\ddm_hd.*`, `ddm\ddm_present.cpp`, `ddm\ddm_hd_sprites.cpp`, `ddm\ddm_hd_font.cpp`, `ddm\ddm_hd_menu.cpp`, `ddm\ddm_hd_patch.cpp`, `settings_menu.cpp`, `coop.h`, `coop.cpp`, `coop_tick.*` | WP-01a (zmiany testowe, zrobione), WP-00, potem wyłącznie WP-INT na zlecenie sesji głównej. |
| Haki | tabela własności §3.8; pakiet zakłada tylko swoje. |
| Skrypty zabijające `Game.exe` po nazwie; `htest.ps1` | nie używać, gdy działa laboratorium; `htest.ps1` w pracach co-op wcale. |
| Repozytorium | **subagenci nigdy nie commitują.** Sesja główna przegląda i commituje po przekazaniu (bez `Co-Authored-By`, wiadomość z pliku bez BOM). |

Każdy pakiet oddaje: kod w swoich plikach; notatkę `docs\coop\<pakiet>.md` (co zrobione, co zmierzone z nazwami
plików wyników, co nie wyszło, nowe adresy); w raporcie wynik kryteriów. Pakiety toru G dodatkowo: próbę A0.1
(obie budowy; wzorzec — nagranie `m1` z powtórką `busy` na budowie WP-01a, procedura §6.1) i potwierdzenie, że pliki
gracza są bez zmian. Pakiet, który podpina moduł do DLL, dostaje w zleceniu zgodę na swoją linię `Install()` w
`coop.cpp` (zmiana WP-INT, §3.8).

Model: wszystkie pakiety **Opus 5.5** (decyzja użytkownika 2026-11-29; Fable 5.2 posłużył tylko do planu i audytu).
Wysiłek **max** — rozpoznanie, determinizm, rdzeń lockstepu, kamera, zaznaczenie i blokady, haki w grze; **xhigh** —
skrypty, narzędzia, transport z testami w pętli zwrotnej, dokumenty. Wysiłek każdego pakietu — kolumna w §8.2.

### 8.2 Lista pakietów
Model każdego pakietu: Opus 5.5 (§8.1). ✔ = oddany (commit w „Stan wykonania”).

| Pakiet | Tor gry | Wysiłek | Zależy od | Pliki (własność) | Haki (własność) | Oddaje / kryterium |
|---|---|---|---|---|---|---|
| **WP-01a** ✔ Laboratorium 1: katalog budowy, siedem zmian testowych w DLL (§6.1), lustra z `1045\`, start z katalogiem roboczym, stop po PID, `-Smoke`, F1 | tak | xhigh | — | `tools\coop_lab.ps1`, `tools\hctl.ps1`, `tools\testcfg\coop_*.ini`, `src\test_harness.cpp`, `src\window_manager.cpp`, `src\diag.cpp`, `src\ddm\ddm_hd.cpp`, `src\ddm\ddm_present.cpp` | IAT `CreateEventA`, IAT `SetWindowTextA` | A0.2 (zaliczone); lustra A i B, F1 |
| **WP-01b** ✔ Laboratorium 2: F2 i F3, werdykt dwóch katalogów, wzajemny wpływ, pierwszeństwo gracza, pomiar tempa | tak | xhigh | 01a | `tools\coop_lab.ps1`, `tools\coop_compare.py`, `tools\coop_scn\*` | — | A0.3 (zaliczone); zestawy F2, F3; `-Verdict` z tolerancją zaniku i `-Strict`, `-Tempo`; nagranie wzorcowe `m1` |
| **WP-02** ✔ Transport TCP: uwierzytelnienie, limity prób, kawałki pliku, wiele połączeń, żeton powrotu — z testami | nie | xhigh | — | `src\coop\coop_net.*`, `src\coop\coop_proto_net.h`, `tools\cooptest\net\*` | — | A0.4 (zaliczone); protokół transportu zamrożony |
| **WP-03** ✔ Program tabeli x87 + krótka instrukcja dla partnera | nie | xhigh | — | `tools\cooptest\x87\*` | — | `x87table.exe`, wynik z PC użytkownika → G1a (czeka na plik partnera) |
| **WP-30a** ✔ Rozpoznanie: wejście, tłumacz, zaznaczenie, kamera, drogi (Q1–Q5, Q11–Q16) | nie | max | — | `docs\coop\WP-30a.md` | — | odpowiedzi z adresami; zmiany planu wprowadzone w wersji 2.1 |
| **WP-30b** ✔ Rozpoznanie: interfejs, okna, zapis, dźwięk (Q6–Q10, Q25) | nie | max | — | `docs\coop\WP-30b.md` | — | odpowiedzi z adresami; zmiany planu wprowadzone w wersji 2.2 |
| **WP-30c** ✔ Rozpoznanie: obóz, start i koniec misji (Q17–Q24) i przegląd skryptów poziomów (Q26) — z wynikami WP-30b (HUD obozu, `Campaign.bck`) | nie | max | 30b | `docs\coop\WP-30c.md` | — | odpowiedzi z adresami; zmiany planu wprowadzone w wersji 2.3 |
| **WP-00** ✔ Rusztowanie: opcja CMake, fasada z kontekstami (także `PostInit`), `LiveTranslator()` i `ModInputMappingActive()` z punktami w `test_harness.cpp` (pauza), `view_zoom.cpp` (`RefreshHud`), `ui_scale.cpp` (`Hook_SwingRecognise`), `coop_tick` (potok, puls), zaślepki, `[Coop]`, punkty zaczepienia, `PacerHint`, `SHERWOODFIX_TICKMS`, rozdzielnik `co …`, linia w sondzie. **Uzupełnienia laboratorium z WP-01a**: `SHERWOODFIX_HDROOT` w czterech czytnikach HD (§6.1 pkt 4), trzy deklaracje do nagłówków, mapowanie „bank” bez nazwy (§6.1 pkt 8), zmienne `SHERWOODFIX_COOP…` w `coop_lab.ps1 -Start`; kody wyjścia 4–7 zajęte | tak | max | 01a, 01b (tor gry) | pliki wspólne (§8.1), `src\coop\coop.*`, `coop_tick.*`, zaślepki, `src\coop_probe.cpp` (1 linia), `tools\coop_lab.ps1` (`-Start`) | `0x004C6EF0`, `0x005E1380`, IAT `CreateFileMappingA` (test); punkty fasady | A0.1 (zaliczone na obu budowach); lustro z `-HdRoot` wczytuje postacie HD (zaliczone); odstępstwa: `TickMs()` i część 2 fasady (API dla modułów), kod wyjścia 6 obejmuje też mapowanie „bank” |
| **WP-10a** ✔ Rdzeń poleceń: przechwycenie na wejściu tłumacza, klasy zdarzeń (z BLOKADĄ 36 / 37 i klasą SESJA dla 11 / 12 — §3.3), obiekty tłumacza gracza / świata (cykl życia z §3.3) i żywy, **trasowanie zdarzeń logiki (§3.2)**, oba słuchacze dla poleceń każdego gracza, wykonanie w takcie z D (etap `kCommands` 400; polecenia sesji przed graczami), nagrywanie i powtórka. **Punkt `OnDialog`** (`ClaimDialog`): kontekst żywy na czas pętli okna w każdej fazie symulacji, z wywołaniem zwrotnym dla det / cam / view (§3.3). `coop_proto_cmd.h`: `CmdEvent` z rodzajem polecenia (zarezerwowane `HUD_HERO_STATE`, `HUD_PANEL_ACTION`, `CAMP_ACTION`; dodatek B). **Podpięcie** (WP-00 §9): `Install()` z `Coop::Install()` (jedna linia w `coop.cpp` — zmiana WP-INT, zgoda w zleceniu), `Tick::AddStage`, w HD `ClaimScreenToWorld` / `ClaimSwingRecognised`, w konfiguracji luster 1280×720 własne haki `0x004DEE70` / `0x00547600` (tam ich nikt nie hakuje), `AddCommands("coop_test", …)`, haki tylko przez `Coop::HookGame`, `ContextScope(Ctx::Command, p)`, `SetLiveTranslator`. **`coop_test`** (§6.3): `co rec` / `co play`, `co wclick X Y [R]`, `co cam X Y`, `co hero N`, `co wander on\|off`, stan w jednej linii (takt sesji, kamera float, zoom). **Laboratorium**: poprawka wyścigu `Enter-FromMenu`, `-Run` przy `-Coop 1` na `co …` (sonda wtedy się nie instaluje), `Invoke-WorldClick` / `Move-CameraTo` na `co wclick` / `co cam`. Próby w jednej instancji: drugi tłumacz w działającej grze (blokada powierzchni pod naszym DirectDraw), blok `Tick` `0x004C7633` (gest trzymany do końca walki), decyzja o kodzie 39, okno z danych poziomu otwarte w takcie (pętla w `Live`) | tak | max | 00, 30a, 30b | `coop_cmd.*`, `coop_proto_cmd.h`, `coop_test.*`, `tools\coop_lab.ps1` (`Enter-FromMenu`, `-Run`), `coop.cpp` (1 linia, WP-INT) | `0x005460C0`, `0x004DC2C0`, `0x00512580`, koniec `0x0050B640`, wejście `0x0050A020`, `0x004DEE70`*, `0x00547600`*; punkt `OnDialog` | N1 przechodzi przez moduł co-op z D = 3 (w tym dwa gesty); dziennik wykonania powtórki równy nagraniu; A0.1 — **zaliczone** (dodatkowo: `src\CMakeLists.txt`, `tools\coop_scn\n1_fight.scn`) |
| **WP-10b** ✔ Warstwa determinizmu: zapora RNG w czterech fazach (generator według `Context()`, w pętli okna lokalny), ziarno, `time`, słowo x87 `0x027F` na wejściu każdej fazy (i pomiar słowa w działającej grze), wątek drogi (czekanie po odbiorze i po każdym starcie) i prostokąt, flagi zoomu, **szum otoczenia NPC deterministyczny** (hak `0x0048A830`, wariant „stała”, §4.1 poz. 33), **kwestie mówione** (hak `0x005A8B70`, poza pierwotną listą, §4.1 poz. 20), hasz lekki **bez pól zaniku `+0x480/+0x488/+0x48A/+0x48C`**, zrzuty, pliki sesji testowej | tak | max | 10a | `coop_det.*`, `coop_hash.*` | `0x00642A7D`, `0x00642A70`, `0x00642A9F` (`time`, filtr powrotu `0x00414ABD`), `0x005532A0`, `0x005546E0`, `0x0048A830`, `0x005A8B70` | A1.1 — **zaliczone** (także 5 ms, obciążenie, zoom); A0.1 |
| **WP-11a** ✔ Pomiar przecieków: pułapki sprzętowe DR0–DR3 (okna C / E / A / L, dziewięć grup), warianty A1.2 (a)–(d), (f), (g), (j) po jednym przebiegu — zero rozjazdów; `s5 cam` sondy to nie szum ani kwestia; slot `+0x18` czyta stan taktu (rysowania gry nie — pisze go tylko `MotionSmooth`); `holdrand` z `coop_test` usunięty; `co sound off`. **Lista rysowania, flagi ruchu i `MotionSmooth` przeszły do WP-11b**, pola F czytane w poleceniu — do WP-31a | tak | max | 10b, 01b | `coop_trap.*`, `coop_test.*`, `docs\coop\WP-11a.md` (+ `coop.cpp` 1 linia, `CMakeLists.txt`) | DR0–DR3 + procedura wektorowa (test) | lista pól i miejsc czytających (§2.18); A0.1 |
| **WP-11b** ✔ Pola ulotne `+0x70/+0x71` (migawka + skutek jednej klatki; `+0x92`, `+0xA0`, `+0xA4`), lista rysowania od nowa w etapie 300 i po pętli okna, strażnik `MotionSmooth` (WP-INT `CoopPending` / `CoopRestorePending` tylko w budowie ON), blok widoku polecenia bez zmian (pola animacji zoomu — WP-13) | tak | max | 11a | `coop_det.*`, `coop_view.*` (+ `motion_smooth.*` WP-INT) | — | A1.2 a–g, j ×3 ✔; trzy testy celowane („bez poprawki rozjazd, z nią nie”); A0.1 |
| **WP-11c** ✔ Kamera sesji: blok kamery sesji (§4.2) na kanonicznym widoku 1280 × 720 przy zoomie 1, rozkazy kamery kończone w takcie, cele do kamery lokalnej; kamera lokalna po wczytaniu (zoom — nie); blok odkładany na czas pętli okna; nagranie N4 (skryptowa kamera, wyzwalacz testowy `0x004BA4E0`); API `BeforeLoad` / `AfterLoad` / `PhaseEnter` / `PhaseLeave` / `Session`. Otwarte: pierwsza klatka tła okna przed `OnDialog`, pas `FullHeightView` × `UIScale` (§4.1 poz. 38–39) | tak | max | 11b | `coop_cam.*` | — (bez haka; `0x004CDFC0` niepotrzebny) | A1.2 h ×10 ✔; A1.6 na N1, N3, N4 ✔; test celowany (bez kamery sesji rozjazd w takcie 130); A0.1 |
| **WP-12** ✔ Bariera zapisu (etapy 299 / 850, próba kontrolna HUD `hud press`), hasz pełny `total` / `core` (tłumacz świata — kopia, `0x0058A430` przed haszem, cofnięcie skutków gałęzi zapisu z `[0x006C0BCC]`, maska rozszerzona, `RHGroundMark` w masce), `[el+0x8E]` poza haszem, A1.4. **Znalazł stan sporny** (rysowanie → takt) — do WP-12b | tak | max | 11c, 30b | `coop_barrier.*`, `coop_hash.*` | hak `0x005F52B0` — **stały** (odstępstwo od „na czas haszu”) | A1.3 ✔, A1.4 ✔; hasz pełny równy w tym samym procesie; A0.1 |
| **WP-12b** ✔ (dodany po WP-12) Stan sporny: `S+0x193 = 1`, prostokąty PC / NPC, sortowanie `RHTitbits` przed fazą poleceń i po pętli okna (etap 395 — ostatnie z 24 miejsc potoku); w haszu kanoniczny licznik programu SI, pięć nowych cięć (wskaźniki, bajty niezainicjowane), pola tylko-rysowania LOKALNE; migawka po takcie odrzucona | tak | max | 12 | `coop_contest.*`, `coop_hash.cpp` | `0x00410010` — tylko test (`ailog`) | hasz pełny `total` i `core` równy między procesami w każdym takcie N1 / N3 / N4 (40 / 5 ms, HD, klatki pośrednie; N3 HD — poza kamerą z wczytania, domknięte w WP-13); A0.1 |
| **WP-13** ✔ Wczytanie bez menu (`co load`, `Sync::RequestLoad`; faza `Load` z `Initialize` w każdym nowym `RHGame` i wiadomością 1001 w obozie), `PostInitialize` jako faza z bramką (etap 250), H0, kamera sesji z bajtów pliku (`Hash::SetRawWatch`), `SAVE_POINT` wołający zapis wprost (bez bramki `0x004C7C90`, licznik `[0x006C0BCC]` zachowany), katalog `Data\Savegame_coop`, blokada kopii na „Continue”, pola profilu (`InsertProfile` / `RestoreProfile`); `kMaxStages` 32 (WP-INT); poza listą: `coop_cmd` (`SAVE_POINT` → `Sync::SavePoint`), `coop_hash` (`SetRawWatch`) | tak | max | 10b, 30b | `coop_sync.*`, `coop_saveroot.*` | `0x00511340`, `0x0050F1A0`, `0x00404570`, `0x004C3740`, `0x00578D80` (filtr powrotu `0x0050FD5D`), 6 operandów, `0x0052E1B0` | A1.5 ✔; A1.2 (i) na N2 ×3 ✔ (bez przelotu kamery); N3 w HD ✔; dwie instancje z tym samym plikiem ✔; obóz F3 ✔; A1.6 na N2 — w G0 ✔ |
| **WP-14** ✔ Zestaw dla partnera (G1): stan w folderze co-op, nagrania N1–N4 (N2 z `N2Start`), `co load <slot>` z menu | skrypty: nie; nagrania: tak, krótko | xhigh | 11c, 13, G0 ✔ | `tools\coop_kit.ps1`, `tools\coop_kit\*` | — | próba zestawu na czystym lustrze; ZIP |
| **WP-15** (warunkowy) Zamienniki funkcji przestępnych | tak | max | G1a / G1 | `src\coop\coop_fmath.*` | 14 miejsc w kodzie gry + `_CIpow`, `_CIacos` (§4.6 pkt 3) | ponowne G1 |
| **WP-20** ✔ Rdzeń lockstep bez gry: 2–4 graczy, kolejność rotowana, okno ramek, wymiana haszy | nie | max | 02 | `coop_lockstep.*`, `coop_proto_lockstep.h`, `tools\cooptest\lockstep\*` | — | L0–L8 zaliczone (kolejność, bramka, nadrabianie, zmiana D, różnica haszy, epoki, integracja z `coop_net`) |
| **WP-21a** ✔ Bramka taktu i ramki w jednej instancji (lockstep zamiast kolejki z 10a — ramka zamykana w `kCloseFrame` 100, nie w etapie 400): `coop_lockstep.cpp` do `src\CMakeLists.txt`; obiekt `Lockstep` jako wskaźnik tworzony z sesją; etapy 100 / 200 / 900; `Net::SetFrameWindow(ls.Window())` po `Attempt()` przed wysłaniem, po `Complete()`, po `BeginEpoch` / `EndEpoch`, u klienta przed `Join()`; `Wait` / `NoEpoch` → takt pominięty, `Run` → `Items()` (polecenia sesji, potem gracze), `o_EngineTick`, `Complete(hasz lekki)` (`Hash::LightTick()` / `Valid()` z WP-10b); `Hint()` → `PacerHint()` (WP-20 §6). **Po M1**: start epoki na bramce wczytania (etap 250 `coop_sync`: takt 0 po `PostInitialize`, przytrzymanie jak `co load … hold` / `Sync::Go()`; `Sync::LastLoad()` daje plik, CRC, drogę i H0); hasz między maszynami — lekki w każdym takcie w `INPUT`, pełny **`core`** (nie `total`) co N taktów (G0 §6 pkt 1); **nadrabianie (`CatchUp`, takty bez klatki)** — sprawdzić, że pola ulotne, stan sporny i kolejność `RHTitbits` (rodzaje 5 / 6, [N]) trzymają się bez klatek: powtórka N1 / N3 z `co catchup`, hasz pełny `core` równy; etapy z priorytetami spoza `coop_tick.h` dopisać tam przez WP-INT; miejsc 32 (26 zajęte) | tak | max | 12 ✔, 13 ✔, 20 ✔, G0 ✔; tor gry po WP-14 | `coop_lockstep.*`, `coop_cmd.*`, `coop_session.*` | — (etapy potoku) | gra z D = 3 przeciw sobie; powtórka równa nagraniu (hasz lekki, losowania, X / R, `core`); nadrabianie bez rozjazdu; A0.1 |
| **WP-21b** ✔ Dwie instancje: uzgodnienie, przekazywanie ramek, polecenia gospodarza u klienta. `coop_net.cpp` do `src\CMakeLists.txt` (`ws2_32 bcrypt delayimp`, `/DELAYLOAD`); **`Net` nigdy obiektem statycznym** — wskaźnik na `co host` / `co join`, `Shutdown()` przy wyjściu z gry; `Poll()` w pulsie (priorytet 100) z dławieniem (puls do ~730 000/s); reguły typów `INPUT` (`kNetWindowed`, `kNetStamp`, `kNetRelay`); okno zaparkowane przed `Join`, przy `LinkLost`, w SYNC; reguła „SYNC albo PARK do każdego połączonego przed pierwszą ramką epoki”. Opcja: `Net::SetRelayMask()` w `coop_net` (relay tylko do składu epoki — PARK zbędny). **Po M1**: wspólny start ręcznie — `co load <slot> hold` z **menu głównego** w obu instancjach (WP-13 ✔; slot inny niż `Restart`; wczytanie innego poziomu z wnętrza poziomu omijać do A2.6), porównanie H0 `core` + kamera z `Sync::LastLoad()`, start epoki po `co go` u obu | tak | max | 21a, 02 | `coop_session.*`, `coop_net.*`, `coop_cmd.*` | — | A2.1 (wspólny start ręcznie przez `co load`); A0.1 |
| **WP-21c** ✔ Walidacja poleceń (lista dozwolonych z zakresami, §3.7; treści zdarzeń transport nie sprawdza), zestawienie danych z językiem, narzędzia `co lag`, `co freeze`, `co corrupt` (`Net::SetSimLag`, `DebugStall`, `DebugSendRaw`); dobór D z RTT (§3.4). **Po M1**: uzgodnienie (§4.7) niesie `FullHeightView` i `UIScale` — dopóki pas w przycięciach kamery w takcie zależy od nich (§4.1 poz. 38), różne wartości to twardy warunek w `HELLO`; po WP-INT „pas kanoniczny w kontekstach symulacji” (zlecenie sesji głównej) warunek wypada; A2.3 przy prawdziwym nadrabianiu — hasz pełny `core` | tak | max | 21b | `coop_valid.*`, `coop_session.*`, `tools\cooptest\net\*` (błędne ramki) | — | A2.2, A2.3, A2.5; A0.1 |
| **WP-22** ✔ SYNC: przesył pliku (`Net::SendFile`), zapis jako `CoopSync` w folderze co-op odbiorcy, epoki ze składem graczy i D0 (`BeginEpoch` u wszystkich z tą samą maską), READY / GO (ziarno przez `Det::SetSessionSeed`; pola profilu `+0x1C`, `+0x53` — **bez `+0x51`**). **Gotowe z WP-13 / G0** (używać, nie budować): wczytanie bez menu (`Sync::RequestLoad`), fazy `Load` / `PostInit`, bramka 250 (`PostInitialize` przed taktem 0, przytrzymanie do `SYNC_GO`), sześć bajtów tłumacza, kamera sesji z bajtów pliku, H0 = `Hash::DeepLoad` — **porównanie `core` + kamera, `total` tylko w logu**, `InsertProfile` / `RestoreProfile`. **Do zrobienia po M1**: zoom i stan „lupy” lokalne po wczytaniu (WP-11c §7 pkt 3: nie przez cel `+0x4764` zaraz po odczycie); `Profiles` folderu co-op bez wstawionych pól (przywracanie wokół `0x0055E160`); start misji z przelotem kamery skryptu w `PostInitialize` — zestaw z Emb01 / S01 / S03 / S05 (N2 go nie ma); **A2.6 — awaria wczytania innego poziomu z wnętrza poziomu** (HE → SA; najpierw powtórzenie z co-op i bez — gra czy moduł; plan B §10 R20) | tak | max | 21c | `coop_sync.*`, `coop_session.*` | — | A2.4, **A2.6**; A0.1 |
| **WP-31a** ✔ Widoki graczy: węzły zaznaczenia, F, tłumacz na gracza w dwóch instancjach, konteksty, trasowanie zdarzeń logiki do właściciela bohatera (§3.2: `HolderOf` zamiast zaznaczenia silnika z WP-10a; **zdarzenie z argumentem 0 z uchwytu zdarzenia gracza p — 18(0) z `0x004DC331` przy zaznaczeniu z zastąpieniem — zostaje w widoku p**); blok `Tick` `0x004C7633` odtwarzany domyślnie razem z F gracza (`co tickblock replay`, §12 domyślne 8). Po M1: F pisane przez rysowanie (`E+0x4718`, `+0x471A`, `+0x6C..+0x70`; WP-11a §5.3) i czytane w poleceniu (ramka `E+0x72/+0x73`, przeciąganie `+0x88..0x8A`, strefa `+0xC4..0xCB`) — lista w §2.18; ramka zaznaczania i test trafienia są już deterministyczne (WP-12b) | tak | max | 22, G1, 30a (Q14) | `coop_view.*`, `coop_cmd.*` | — | dwóch grających, 2 000 taktów równo; zaznaczenie z zastąpieniem jednego gracza nie odznacza bohaterów drugiego |
| **WP-31b** ✔ Kamera lokalna przy cudzych poleceniach (także odróżnienie środkowania z polecenia od rozkazu, §4.2), wygląd zaznaczenia cudzych graczy w RHGame (13–16, 18 — tylko w misji; w obozie lista paneli jest wspólna, WP-30c; czy panele `0x005D9090` są wspólne), okno w środku polecenia w dwóch instancjach (mechanizm `OnDialog` z WP-10a), plan B celu pod kursorem | tak | max | 31a | `coop_view.*`, `coop_cmd.*`, `coop_modal.*` (część poleceń) | — | A3.3; ślad kamery |
| **WP-32** ✔ (bez poleceń HUD i akcji „cała drużyna” → WP-32b) Blokady zaznaczenia: filtr, przerywnik bez zmiany właścicieli (kody 28 / 29), akcje „cała drużyna” rozwijane na bohaterów gracza, porzucanie zdarzeń o nietrzymanym bohaterze, bohater z posiłków „niczyj” (§5.3); **polecenia HUD `HUD_HERO_STATE`, `HUD_PANEL_ACTION`** (przechwycenie w kodzie HUD, wykonanie w fazie poleceń, reguła blokad — §2.16, §3.3) | tak | max | 31a | `coop_lock.*`, `coop_cmd.*` (polecenia HUD) | `0x00493A80` albo `0x004C7F50` (wybór w pakiecie, §3.8); miejsca wołania w HUD z §3.8 | część A3.1 o blokadach; portrety bez naruszeń bariery |
| **WP-33a** Długie testy dwóch graczy: scenariusze, poprawki | tak | max | 31b, 32 | `tools\coop_scn\*`, `tools\coop_lab.ps1`, pliki poprawek wskazane w raporcie | — | A3.1 |
| **WP-33b** „Małpa”, cztery instancje, poprawki | tak | max | 33a | jak wyżej | — | A3.2, A3.4 |
| **WP-40** ✔ (+ WP-40b ✔; zmienione decyzją użytkownika: menu Esc bez pauzy, gra w tle; `ClipCursor` / `ShowCursor` bez haka) Tło bez fokusu, statusy okien („czeka: <gracz>” — przez wywołanie zwrotne punktu `OnDialog` z `coop_cmd`; w tablicy obserwatorów jest miejsce — 16, G0), `coop_lab.ps1 -Focus`; punkt w `watchdog.cpp` przez WP-INT | tak | max | 22 | `coop_modal.*`, `tools\coop_lab.ps1` | IAT `SetCursorPos`, `ClipCursor`, `ShowCursor` | A4.4 |
| **WP-41a** ✔ (połączone z WP-41b w WP-41; 41 / 44 poza ramką już w WP-21c; hak `0x0050F710` niepotrzebny) Przebieg gospodarza: wykrycie wczytania, start misji, zapis jako `SAVE_POINT` w sesji, `CONFIRM_CLOSE` po „nie” w oknie z `Tick` (okno z przycisku HUD — lokalnie), zmiana opcji profilu w trakcie epoki → SYNC, obóz przejściowy; **kody 41 / 44 w klasie SESJA wykonywane u gospodarza od razu, poza ramką** (WP-10a wkłada je dziś do ramki), 41 kończy epokę → SYNC z `Restart` | tak | max | 22, 33a | `coop_flow.*`, `coop_cmd.*` (klasa 41 / 44) | `0x0050F710` | A4.1, A4.2 |
| **WP-41b** ✔ (w WP-41: haki `0x005368D0`, `0x0050EA80`, `0x0050E880`; `0x00512310` ma `coop_modal`) Przebieg klienta: koniec misji, blokady akcji (przyciski HUD `pGame+0x27D0` / `+0x28BC`, opcje profilu), **pytanie okna komunikatu / potwierdzenia zablokowane** („czeka na gospodarza”), wykonanie `CONFIRM_CLOSE`, czekanie | tak | max | 41a | `coop_flow.*` | `0x00512310`, `0x005368D0` (albo slot `0x00536500`); `0x00512CB0`, `0x00512EB0` tylko w razie potrzeby (§3.8) | A4.5; część A4.4 |
| **WP-42** (część zrobiona w WP-22 i WP-LAN-3: każdy różny takt, lekki = SYNC, rdzeń = jeden SYNC na poziom, pierścień 256, spis bloków, `coop_lan_divdiff.ps1`, §4.3; **zostaje**: pułapki odczytu na wycięte pola (§9 pkt 19), wskaźnik → id, A4.3 ×5, przyczyna HB z danych następnego testu LAN — R25) Rozjazd: pierścień, zrzuty, resync z tabelą blokad; hasz pełny `core` i części (`DiffParts`, spis bloków) do wskazania winnego; wskaźniki w strumieniu (dziś wycięte) — tłumaczenie wskaźnik → id, jeśli resync tego potrzebuje [N] | tak | max | 22, 32 | `coop_session.*`, `coop_hash.*` | — | A4.3 |
| **WP-43** ✔ Rozłączenia, powroty, zwolnienie blokad — odejście i powrót jako nowe epoki (SYNC / PARK, §3.5), „graj dalej” bez gracza | tak | max | 42 | `coop_session.*`, `coop_net.*` | — | A4.6 |
| **WP-44** ✔ Zabezpieczenia w sesji: nasłuch na żądanie, odmowa przy uprawnieniach administratora i przy `-GAMEPAD` (§5.1), „wrogi klient” | tak, krótko | max | 43 | `coop_session.*`, `tools\cooptest\net\*` | — | A4.7 |
| **WP-50** ✔ (strona F10; nakładka i napis stanu — WP-LAN-1, znaczniki — WP-50a) Nakładka i strona panelu: otwarcie sesji, dołączenie, stan, znaczniki | tak | xhigh | 41b | `coop_ui.*`; przez WP-INT `settings_menu.cpp`, `ddm_present.cpp` | — | §5.1 z panelu, zrzuty `-ShotOut` |
| **WP-51** (zastąpiony paczką LAN WP-LAN-1..3: `tools\coop_lan.ps1`, `docs\coop\TEST_LAN_PL.md`, `docs\coop\INTERNET_PL.md`, wyniki `WYNIK_LAN_*.zip`) Paczka testowa (skrót bez uprawnień), instrukcja (zapora, router, hasło), zbieranie logów | nie | xhigh | 44 | `tools\coop_collect.ps1`, `tools\make_coop_test.ps1`, `docs\COOP_TEST_PL.md` | — | paczka rozpakowana na lustrze działa od zera |
| **WP-LAN-1** ✔ Sesja z `[Coop] AutoSession` bez harnessu, napis stanu, paczka LAN (cienki wycinek WP-50 / WP-40 / WP-41) | tak | xhigh | 32 | `coop_lan.*`, `tools\coop_lan.ps1`, `tools\coop_lan\*`, `docs\coop\TEST_LAN_PL.md` | punkt `DrawOverlay`; etap 255, puls 450 | przepływ z INI end-to-end, próba na sucho |
| **WP-LAN-2** ✔ Poprawki po teście LAN 1: folder roboczy `<gra>\coop\`, `SYNC_ABORT` / `RS_H0` zamiast ciszy (protokół 6), środkowy przycisk myszy | tak | xhigh | LAN-1 | `coop.*`, `coop_session.*`, `coop_sync.*`, `coop_valid.h`, `coop_lan.*` | — | para `-Auto` bez `tools\` u klienta |
| **WP-50a** ✔ Znaczniki właściciela (romby, kolory, imiona, pasek HUD, podpowiedź odmowy) | tak | xhigh | 32 | `coop_marks.*` | — (tylko odczyt) | hasz równy z znacznikami w 1280 i HD z lupą |
| **WP-LAN-3** ✔ Poprawki po teście LAN 3: leczenie i zapis rozjazdu (część WP-42), kontrola `.data`, skrypt LAN odporny na resztki, znaczniki po nowemu | tak | max | 50a, 40b | `coop_session.*`, `coop_lockstep.*`, `coop_hash.*`, `coop_marks.*`, `tools\coop_lan\*`, `tools\coop_lan_divdiff.ps1` | — | `co corrupt core` / `seed` PASS, próby skryptu PASS |
| **WP-INT-1** ✔ Integracja przed M3 (wiersz WP-INT niżej): rozjazd startu SA (konstruktory sekwencji), HE w haszu, pas kanoniczny, punkt `OnBackdrop`, reszta listy | tak | max | 22 | `coop_det.*`, `coop_hash.*`, `widescreen_patch.cpp`, `timing.cpp`, `coop.*`, `coop_session.cpp`, `coop_valid.h` | 10 konstruktorów sekwencji; testowe `0x0048A980`, `0x00551530`, `0x004165E0` | SYNC startu SA 3 / 3, A2.1, A0.1 |
| **WP-32b** Reszta WP-32: **polecenia HUD** `HUD_HERO_STATE`, `HUD_PANEL_ACTION` (dziecko `+0x5FC` → `0x004A05A0` wprost; akcja upuszczona na portret, tryby 6 / 7 / 16), **akcje „cała drużyna”** rozwinięte na bohaterów gracza (RHGame `0x00513210`, klawisze `+0x17A` / `+0x17C`), portret rozwiniętego panelu z kontrolą przed wysłaniem | tak | max | 32 ✔ | `coop_cmd.*`, `coop_lock.*`, `coop_proto_cmd.h` | miejsca wołania w HUD z §3.8 | bariera bez naruszeń przy portretach i przyciskach paneli; część A3.1 |
| **WP-70…** Rundy poprawek po G2 / G3 | tak | max | G2 | według zgłoszenia | — | powtórzenie scenariusza z logu |
| **WP-60** Obóz w lockstepie: SYNC w obozie (zapis na żądanie; faza wczytywania z `Initialize` i wiadomością 1001 — od WP-13), drużyna ze strefy wyjścia (skrypt, bez kodu co-op), panele drużyny wspólne — 18(0) z zaznaczenia z zastąpieniem jednego gracza zdejmuje wszystkie: odbudowa listy z tabeli blokad po fazie poleceń albo zachowanie gry (§5.8); hasz pełny bez pierwszego bloku `Campaign.bck`; [N] z WP-30c §11 (rozkazy `Initialize` po odczycie, `[pc+0x5E8]`, `[kampania+0x148]`) | tak | max | G2, 30c ✔ | `coop_camp.*`, `coop_flow.*` | — | A6.1 |
| **WP-61** (następny pakiet obozu; obóz idzie już w lockstepie — może iść przed WP-60 i G2; V i mapa gospodarza są już w WP-41) Akcje interfejsu obozu: **`CAMP_ACTION(SEND)`** z ikony `+0x21E4` (`0x00578D80(0, 1000)`) — każdy gracz, w kontekście polecenia p, stan ikony z zaznaczenia lokalnego; V `+0x27D0` — gospodarz: `SAVE_POINT` „Sherwood”, pytanie, kod 41 poza ramką; mapa (`+0x22B0`, `+0x28BC` / kod 44, 41 przy `[pGame+0x57]`) — gospodarz, po zamknięciu zapis obozu na żądanie i SYNC; przewijanie `+0x1C48` / `+0x1D14` lokalne | tak | max | 60 | `coop_camp.*`, `coop_proto_cmd.h` | miejsce wołania ikony `0x00510CAC..0x00510CBD` (sam `0x00578D80` ma już hak `coop_sync` — nie drugi hak na tym adresie); uchwyty z WP-30b §4 i WP-30c §2–§4 | A6.2 |
| **WP-62** Koniec misji w punktach wyjścia przez gospodarza (warunek liczy skrypt poziomu — `CheckVictoryCondition` / #178, §5.7; znaczenie `[pc+0x5E8]` — pułapka); przejścia misja ↔ obóz u wszystkich | tak | max | 61 | `coop_flow.*`, `coop_camp.*` | — (nic do przechwycenia, WP-30c §6) | A6.3 |
| **WP-63** Kampania: trzy misje, zapis i powrót | tak | xhigh | 62 | `tools\coop_scn\*`, poprawki | — | A6.4 |
| **WP-INT** Integracja na zlecenie (zmiana pliku wspólnego). **Zaległe po M1 — zrobione w WP-INT-1 ✔** (poza: `HdBaseFolder` w czterech plikach HD i nagłówki z WP-01a §4 — pakiet HD); **zaległe dziś**: `SetRelayMask` (opcja), pas `UIScale` zmieniany w F10 w trakcie sesji jest już bez ryzyka (pas kanoniczny). **Pierwotnie:** (jedno zlecenie w fali 5, przed M3 — A3.1 gra w różnych rozdzielczościach; chwilę wybiera sesja główna): pas kanoniczny (80) w przycięciach `widescreen_patch.cpp` w kontekstach `≠ Live` (§4.1 poz. 38); punkt fasady „tło okna w fazie” w `timing.cpp` / `ui_scale.cpp` (poz. 39); priorytety etapów spoza `coop_tick.h` do nagłówka; usunięcie martwego `FromPostInitialize`; komentarze `coop.h` (`ClaimDialog` — właściciel `coop_cmd`) i `coop.cpp` (kolejność instalacji); takt sesji w `co stat`; `[Coop] InputDelay` przycięte do 15 | tak | max | — | pliki wspólne | — | budowa + A0.1 |

(*) własny hak tylko wtedy, gdy adresu nie zajął `view_zoom.cpp` / `ui_scale.cpp` — czyli poza trybem HD, w tym w
konfiguracji luster 1280×720 (WP-00 §4); w trybie HD punkt fasady.

### 8.3 Pytania dla pakietów rozpoznania (statycznie, każda odpowiedź z adresem i [K])
**WP-30a** — odpowiedziane (`docs\coop\WP-30a.md`; skutki w §2, §3, §4 tej wersji, [N] z jego §10 rozdzielone do
WP-10a, WP-11a, WP-30b, A3.2). Pytania zostają w brzmieniu z wersji 2 — m.in. „funkcja przy `0x00546039`” z Q14 to
końcówka destruktora tłumacza, rejestracja słuchaczy to `0x00547080`.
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

**WP-30b** — odpowiedziane (`docs\coop\WP-30b.md`; skutki w §2.1, §2.2, §2.6, §2.9, §2.14–§2.17, §3, §4, §5 tej
wersji). [N] z jego §8 rozdzielone: okna na starcie poziomów → A3.2 / N2; słuch strażników → A1.4 (WP-12); natywne
#23 / #184 / #188 / #238 w skryptach → WP-30c Q26; `RHGroundMark` → WP-12; panele obozu → WP-30c Q17; wejście do
konsoli bez kodu — bez znaczenia, kod 36 jest zablokowany. Pytania zostają w brzmieniu z wersji 2.1.
- **Q6** Okna HUD (portrety `0x005D7EA0`, panele `0x005D9180`, ekwipunek): wywołania metod postaci i silnika z
  pominięciem tłumacza.
- **Q7** Klasy okien otwieranych z `Tick` i z obsługi zdarzeń (odprawa, rozmowa, koniec misji, pytanie
  `0x00545670`, komunikat `[pGame+0x29A8]`): vtable, gdzie leży wynik, czy wraca do logiki.
- **Q8** Uchwyty RHGame kat. 0 kody 28 (`0x00512A03`), 29 (`0x00513DF0`), 33, 34, 36, 37, 44 (`0x0050E880`), 46
  (`0x00513A60`) i uchwyty silnika `0x004E3260` (kat. 0 kod 42, gałęzie końca misji w `Tick`), `0x004E3100` (kod 45),
  `0x004E2390` (kat. 2 kod 40): co robią, czy zmieniają symulację, czy otwierają okno. (Kody 9, 10, 35, 38 i
  `[tr+0x1B]` rozstrzygnęło WP-30a §5.2.)
- **Q9** Bloki `RHEngine::Serialize 0x004C4570`: które wołania `0x005F52B0` zapisują surowe wskaźniki albo pola
  LOKALNE (do maski haszu pełnego). Znane z WP-30a: kamera i zoom, `+0x476C..`, `+0xD4`, `+0xD8`, `+0x4719`,
  sześć bajtów tłumacza (`0x005472D0`, `0x00547460`), `E+0x4A1C`, `E+0x4668`; [N] czy lista sekwencji niesie
  zakończone sekwencje (usuwa je `0x0058A430`, §2.2).
- **Q10** Co z profilu (nie z zapisu) wpływa na symulację; logika pytająca o dźwięk (`0x005A88E0` przez
  `0x00450B60`); czy logika czyta kopię kamery i zoomu w menedżerze dźwięku (`0x005A8700`, natywna #148).
- **Q25** Wątek drogi i lista rysowania: czym jest `[0x006C0AA8]` czytane w liczeniu drogi (`0x00556990`) i czy
  może różnić się między maszynami; kolejność łączenia wektora `E+0x4998` z `E+0x49D8` (`0x004AA980`) przy równych
  głębiach — czy zależy od adresów (wpływa na testy trafienia z listy `0x004D1D00`).

**WP-30c** — odpowiedziane (`docs\coop\WP-30c.md`; skutki w D13, §2.14–§2.17, §3.2, §3.3, §3.5, §3.7, §4.1, §5.5,
§5.7, §5.8, §12 tej wersji). [N] z jego §11 rozdzielone: rozkazy `Initialize` obozu po odczycie, `[pc+0x5E8]`,
`[kampania+0x148]` → WP-60 / WP-62; pełny zbiór zapisów mapy kampanii → WP-61 (tylko gdyby `SET_MISSION` miało
zastąpić SYNC); #262 w H04 → A3.2; bajty różnicy `Campaign.bck`, podpowiedź 0x12A przycisku V, szybki odczyt w obozie —
bez znaczenia dla co-op. Pytania zostają w brzmieniu z wersji 2.2 (buduje na `docs\coop\WP-30b.md` §2.3 — mapa
kampanii — i §4 — HUD).
- **Q17** Gdzie żyje drużyna misji w obozie (panele `[pGame+0x196C]`, flaga `[panel+0xCA9]`, kampania
  `[0x006C07FC]`), kto ją zapisuje; co woła ikona „Wybierz drużynę”; czy lista paneli zmieniana przyciskami
  `pGame+0x1C48` / `+0x1D14` (`0x0055ED40` / `0x0055ED70`) jest lokalna, czy wspólna.
- **Q18** Wybór misji na mapie kampanii: gdzie zapisany (`[kampania+0x17C]`), który uchwyt, zdarzenie czy wywołanie.
- **Q19** Start: przycisk `pGame+0x21E4` → `0x00578D80(0, 1000)` (wiadomość 1000 do skryptu obozu — co skrypt z nią
  robi) i przycisk `pGame+0x27D0` → zapis „Sherwood” → pytanie → kat. 0 kod 41 → `0x00512A35`; co znaczy
  `[pGame+0x57]`; co sprawdza `0x00514970`; skąd `0x004560D0` / `0x00456A70` biorą skład drużyny.
- **Q20** Czy wybrani bohaterowie idą do wyjścia obozu (rozkazy, strefy) — czemu odpowiada „skierować do punktu
  wyjścia”.
- **Q21** Zajęcia w obozie (trening, wytwarzanie): zdarzenia czy wywołania bezpośrednie.
- **Q22** Koniec misji: strefy wyjścia, warunek pytania „opuścić poziom?”, kto je otwiera, uchwyt odpowiedzi.
- **Q23** Zapis w obozie (`0x0050F3D0`, kiedy), czy wczytanie w miejscu (stan 7) działa w obozie, `0x004C7C90`.
- **Q24** Co w obozie zależy od czasu rzeczywistego albo od profilu; w szczególności która część `Campaign.bck`
  zapisanego po wczytaniu obozu jest za każdym razem inna [Z, WP-01b] i czy to stan symulacji.
- **Q26** Przegląd skryptów poziomów (`*.scb` i pokrewne): które wołają natywne #23 (konsola), #184 / #188
  (`[el+0x8E]` z `[profil+0x51]`), #238 (trudność); jak skrypt obozu obsługuje wiadomość 1000 (natywna #109
  `0x00578D80`, wołana wprost z HUD); które poziomy otwierają okna na starcie (rozkazy 12 / 16, #17 / #202 / #239) —
  dla N2 i A3.2.

### 8.4 Fale (do 2026-12-01 najwyżej 3 subagentów naraz: 1 w torze gry + 2 bez gry; od 2026-12-02 — jeden naraz)
| Fala | Tor gry | Bez gry | Rozłączność plików |
|---|---|---|---|
| **0** ✔ | WP-01a | WP-30a; WP-03, a po nim w tym samym miejscu WP-02 | skrypty laboratorium + pięć plików `src` z listy WP-01a / notatka / `tools\cooptest\x87` / `coop_net.*`, `coop_proto_net.h`, `tools\cooptest\net` |
| **1** ✔ | WP-01b | WP-02, WP-30b | `coop_lab.ps1`, `coop_compare.py`, `coop_scn` / `coop_net.*`, `coop_proto_net.h`, `tools\cooptest\net` / notatka |
| **2** ✔ | WP-00 (razem z uzupełnieniami laboratorium z WP-01a) | WP-20 (WP-30c nieuruchomiony → fala 3) | pliki wspólne, `coop.*`, `coop_tick.*`, zaślepki, `coop_lab.ps1` (`-Start`) / `coop_lockstep.*`, `coop_proto_lockstep.h`, `tools\cooptest\lockstep` (poza źródłami DLL) |
| **3** ✔ | WP-10a → WP-10b | WP-30c (WP-14 i WP-51 nieuruchomione → fala 4) | `coop_cmd`, `coop_proto_cmd.h`, `coop_test`, `coop_lab.ps1` (`Enter-FromMenu`, `-Run`), `coop.cpp` (1 linia, WP-INT), potem `coop_det`, `coop_hash` / `docs\coop\WP-30c.md` |
| **4** ✔ | WP-11a → WP-11b → WP-11c → WP-12 → WP-12b (dodany) → WP-13 (z nim A1.2 i — N2 od startu misji) | — (WP-14 i WP-51 nieuruchomione w tej fali) | szeregowo |
| — | **G0 ✔** (GO, `83659e1`); **WP-14 ✔** (`a4f9f65`); **G1 na laptopie użytkownika ✔** (partner w tle) | WP-51 — zastąpiony paczką LAN | `tools\coop_kit*` |
| **5** ✔ | WP-21a → WP-21b → WP-21c → WP-22; WP-INT-1 (zaległe po M1) | — | szeregowo |
| **6** ✔ (bez 33a / 33b) | WP-31a → WP-31b → WP-32; w przerwach testy LAN użytkownika → WP-LAN-1, WP-LAN-2 | — | szeregowo |
| **7** ✔ (bez reszty 42) | WP-50a → WP-40 → WP-40b → WP-LAN-3 (część WP-42) → WP-41 (= 41a + 41b) → WP-43 / WP-44 → WP-50 | — | szeregowo |
| **8 — teraz** | test LAN użytkownika z najnowszą paczką (bez agenta; poprawki po nim — WP-LAN-n); **G2** z kolegą; WP-61 (ikona „Wybierz drużynę” dla obu); WP-33a; potem WP-42 (reszta, z danymi rozjazdu z testów), WP-32b, WP-33b | — | **jeden agent naraz** (decyzja 2026-12-02), szeregowo |
| — | **G2** | | |
| **9** | WP-70…; WP-60 → WP-62 → WP-63 (WP-61 już w fali 8) | — | szeregowo |
| — | **G3**, wydanie co-op | | |

Od fali 3 praca jest w większości szeregowa — prawie wszystko wymaga gry, a tor gry jest jeden. **Mod publiczny obok
co-op**: wydanie **1.3.9** z poprawką trybu HD w 2 GB przestrzeni adresowej (`docs\MEMORY_2GB.md`, `b9679ff`; budowa OFF,
A0.1 PASS, soak bez flagi 4 GB PASS — szczyt 1 267 MB, największy wolny blok 547 MB) **czeka na zgodę użytkownika** (budowa z
`src`, `make_release.ps1`, tekst README z `MEMORY_2GB.md` §6). Otwarte tam: ścieżki awaryjne nie zaszły w laboratorium (log
kolegi potwierdzi), przebieg z pięcioma dużymi poziomami nie robiony, plik postaci z dysku na HDD [N].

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
   kończy próbą A0.1 na obu budowach. Kod moda nie czyta tłumacza wprost z `[0x006C0C4C]` ani `E+0x68` — bierze go
   z `Coop::LiveTranslator()` (§3.8); kody wyjścia 4–7 należą do strażników laboratorium.
8. **Sonda zostaje narzędziem testowym**, bez zmian poza linią z WP-00.
9. **Haki**: prolog i `ret N` z pliku (`tools\fninfo.py`), porównanie bajtów, przy niezgodności log i brak haka —
   w kodzie co-op wyłącznie przez `Coop::HookGame` / `PatchGameImport` (WP-00). Jeden adres — jeden hak — właściciel
   z tabeli §3.8; punkt fasady ma jednego właściciela (`Claim…`). Haki w innych DLL tylko w `LateInit`.
10. **Kod**: C++20, x86, `/MT`, bez nowych zależności; Winsock i `BCrypt` tylko w `coop_net.*`; pamięć gry, która może
    zniknąć, przez `__try` albo `ReadProcessMemory`; z sieci do gry nie trafia nic nieprzepuszczone przez walidację.
    **Żadnych obiektów z konstruktorem ani destruktorem na poziomie pliku** w modułach co-op (`Net`, `Lockstep` —
    wskaźniki tworzone z sesją; nic nie kończy wątków z `DllMain`).
11. **Sieć w testach**: nasłuch tylko na `127.0.0.1` (programy z `tools\cooptest\` i laboratorium).
12. **Skrypty**: funkcji PowerShell nie nazywać `H`; przywracanie w `finally`; teksty ze ścieżkami Windows przez
    Write / Edit; `cmake` — ścieżka z `tools\deploy.ps1`.
13. **Tempo**: lustra `VSync=0`, przy zablokowanym ekranie `SHERWOODFIX_NOPRESENT`; wynik poniżej progu taktów/s to
    „odłożony”.
14. **Polecenia harnessu zmieniające grę** (`win`, `ambiance`, `pause`, zoom) w testach co-op tylko przez `co …`.
15. **Nie commitować, nie wydawać, nie pobierać z sieci.** Paczka i program dla partnera wychodzą przez sesję główną.
16. **Najpierw pomiar, potem hipoteza**; niesprawdzone oznaczać [N]. Raport krótko, po polsku, ze ścieżkami
    bezwzględnymi.
17. **Potok i puls** (§3.8): moduł rejestruje etapy i puls z własnego `Install()`; takt wstrzymuje tylko etap ≤ 299;
    każda funkcja pulsu sama się dławi (puls bywa wołany ~730 000 razy/s). Miejsc: etapy 32 (26 zajętych), obserwatorzy
    pętli okna 16 (6 zajętych) — `Tick::AddStage` i `AddDialogObserver` przy braku miejsca zwracają `false`: sprawdzać
    wynik i pisać do logu.
18. **Rysowanie a symulacja** (§2.18): pole, które rysowanie pisze między taktami, a symulacja czyta, dostaje w fazach
    symulacji wartość kanoniczną „jak po jednej klatce” — nie migawkę sprzed rysowania (WP-12b); pole czytane tylko przez
    rysowanie zostaje LOKALNE i wypada z haszu pełnego. Każdy nowy kanał sprawdza bariera i hasz pełny `core` między
    dwoma procesami (40 ms, 5 ms, HD).
19. **Zanim pole różne między procesami trafi do wycięć w haszu** — sprawdzić jego czytelników pułapką odczytu (`trapai`,
    DR0–DR3): wycięte „śmieci” bywały wejściem SI (WP-INT-1, §4.1 poz. 41, 45). Odniesienia haszu pełnego po każdej
    zmianie maski (`core`) są nowe — stare pliki `_deep.txt` / `_ls.txt` porównywać tylko z budowami sprzed zmiany.
20. **Ścieżki sesji**: pliki prawdziwej sesji tylko w `Coop::WorkDir()` (`<gra>\coop\`), wyjścia testowe w
    `Coop::TestDir()`; nic na stałe pod `tools\out\harness` (WP-LAN-2 — laboratorium ma ten folder, gracz nie). Każdy
    pakiet, który dotyka sieci albo SYNC, kończy się próbą na sucho paczki LAN na czystych kopiach (`tools\coop_lan.ps1
    -Proba`) — laboratorium z harnessem nie łapie różnic środowiska gracza.
21. **Jeden subagent naraz** (decyzja użytkownika 2026-12-02, §12 pkt 31) — bez równoległych fal; tygodniowe limity
    (§11) pilnuje sesja główna.

---

## 10. Ryzyka i niewiadome (od największego)

| # | Ryzyko | Jak i kiedy mierzone | Plan B |
|---|---|---|---|
| R1 | Widok w symulacji — **w jednej instancji domknięte** (M1: A1.2 i A1.6 ✔ na N1–N4, kamera sesji, lista rysowania, stan sporny; `s5 cam` się nie odtwarza). **W dwóch instancjach (M3)**: cudze zdarzenia przy innej kamerze i rozdzielczości równe (WP-31a, A3.3 ✔ w 1600 × 900), pas (R21) i tło okna (R22) zamknięte w WP-INT-1, akcje uzbrajane — cztery kanały znalezione i zamknięte (WP-31b, §4.1 poz. 43). Zostaje: rozkaz kamery wykonany w poleceniu (`camOther=0` dotąd), pozostałe id akcji, długie przebiegi | A3.1 w pełnej długości, A3.2 (WP-33a / WP-33b) | neutralizacja miejsca po miejscu; cel rozstrzygany u nadawcy (§4.4) |
| R2 | Różne wyniki x87 (także między rdzeniami P i E) — **laptop użytkownika (i5-1235U, P i E) równy: G1 PASS, x87 EQUAL** | G1a (plik użytkownika jest, czeka na partnera), G1 partnera | §4.6: pomiar częstości, resync, WP-15, przypięcie wątku gry |
| R3 | Czas rzeczywisty i klatki w logice: wątek drogi, koniec kwestii mówionej (poz. 20), pola ulotne, stan sporny (poz. 36), `MotionSmooth` (poz. 37) — zneutralizowane w M1 (A1.1, A1.2, A1.4 ✔; hasz pełny równy między procesami przy 40 / 5 ms i w HD); słuch strażników nieczynny w danych gry (G0). Zostaje kanał jeszcze nieznaleziony — trzy ostatnie wyszły dopiero w pomiarze (kwestia — w powtórce 5 ms, stan sporny — w haszu pełnym), statycznie je przeoczono | hasz pełny `core` w G1, A2.x, A3.1, A3.2; bariera | synchronizacja; hak na wywołanie zwrotne jak `0x005A8B70`; wartość kanoniczna „jak po jednej klatce” (§9 pkt 18); czas w taktach zamiast czasu rzeczywistego |
| R4 | Tłumacz na gracza: podstawianie pary wskaźników, ukryci słuchacze, trasowanie zdarzeń logiki do właściciela (w tym zdarzenia z argumentem 0 z polecenia gracza — 18(0)); symulacja poza `Tick` (uchwyty poleceń, `PostInitialize`) — przeoczony kanał | WP-10a ✔ w jednej instancji (drugi obiekt, cykl życia, gesty); **WP-31a ✔ w dwóch instancjach** (R1 / R3 doprecyzowane, widok niczyich; tłumacze dla czterech graczy na każdy `RHGame`); WP-32 ✔ (R1 dla 13–16); bariera A1.3 | plan B z §3.3 (przechwytywanie u słuchacza silnika) |
| R5 | Interfejs zmienia symulację z pominięciem zdarzeń — w misji (portrety: `0x004A05A0`, akcja upuszczona na portret `0x004E17C0` — znane z WP-30b §4), w obozie znane w całości (WP-30c ✔): ikona → skrypt, przycisk V, mapa kampanii, przewijanie lokalne | bariera A1.3 ✔ (próba kontrolna `panel+0x5FC` wskazana), A3.2, A6.1, A6.2 | `HUD_HERO_STATE`, `HUD_PANEL_ACTION` (WP-32), `CAMP_ACTION` (WP-61), `SAVE_POINT`; nowe przypadki jako polecenie; rzadkie — blokada + resync |
| R6 | Nasłuch z internetu: błąd w parserze albo w kodzie gry osiągalny z sieci | A0.4 zaliczone w pętli zwrotnej (z fuzzem); A2.5, A4.7 („wrogi klient”); [N] prawdziwe łącze, NAT, IPv6, Zapora (§3.7) | §3.7; w razie wątpliwości VPN zamiast otwartego portu |
| R7 | Okna modalne z wyborem; pętle okien w środku fazy; koniec misji; przerywniki | listy z WP-30a / WP-30b / WP-30c gotowe; WP-10a ✔ (pętla w `Live`), A4.4, A4.5, G2 | `CONFIRM_CLOSE`, pytanie tylko u gospodarza; resync jako siatka |
| R8 | Wczytanie bez menu zawodzi (menu główne, otwarte okna, obóz) — **zrobione i zmierzone** (WP-13, G0: z menu, w miejscu, obóz F3; A1.5 ✔); zostaje wczytanie innego poziomu z wnętrza poziomu (R20) i otwarte okna w chwili SYNC | A1.5 ✔; A2.4, A2.6 | klient dołącza z menu; awaryjnie jedno kliknięcie „Wczytaj” |
| R9 | Obóz wspólny — mechanika znana (WP-30c ✔: strefa wyjścia, skrypt, pięć przycisków); zostają: SYNC w obozie po mapie (czy rozkazy z `Initialize` przeżywają odczyt [N]), panele zdejmowane przez 18(0) z zaznaczenia innego gracza | A6.1, A6.2 (WP-60, WP-61) | zakres obozu etapami: najpierw wybór drużyny i start, zajęcia później |
| R10 | Zależność od wskaźników / sterty; niezainicjowana pamięć — w strumieniu `Serialize` znalezione (surowe wskaźniki, bajty stosu, licznik SI jako różnica adresów; §4.1 poz. 19), symulacji nie zmieniały | A3.2, G1; WP-42 | wycięte z haszu; tłumaczenie wskaźnik → id przy resync; poprawka punktowa; częstszy resync |
| R11 | Blokady a skrypty: suma zaznaczeń, bohaterowie „niczyi”, przerywniki (kody 28 / 29), samouczek | Q3 (odpowiedź: skrypt zaznacza tylko #112 — „wszyscy” / „nikt”); M3, M6 | reguły dla wskazanych skryptów |
| R12 | Praca w tle bez fokusu (historycznie kruche miejsce) — zbudowane (WP-40); pierwsza wersja zabijała wejście po powrocie (WP-40b — teraz cała aktywacja gry jak bez co-op, tylko w sesji z poziomem) | A4.4; prawdziwy Alt+Tab tylko w teście LAN [N] | utrata fokusu = wspólna pauza |
| R13 | TCP: przycięcia przy utracie pakietów; gwiazda podwaja drogę klient–klient (przy 3–4 graczach i D = 3 czekało 47–59 % taktów, WP-20 L2) | histogram w G2 | D z RTT (§3.4), ENet (zgoda) |
| R14 | Bez uprawnień administratora gra u partnera nie zapisze plików tam, gdzie się spodziewamy | zestaw G1 | instrukcja instalacji poza `Program Files`; `SaveRoot` w profilu użytkownika |
| R15 | Resync za długi; zapis chwilowo niemożliwy (`0x004C7C90`) | A2.4 | zapis przy najbliższej okazji; pauza z napisem |
| R16 | RHGame jest ogniwem symulacji (kod 8 z uchwytów kodów 1, 3 / 4) [K, WP-30a] — wykonywany dla poleceń każdego gracza na każdej maszynie; zostaje ryzyko, że jego uchwyty wyglądu (panele HUD) przy cudzych poleceniach psują lokalny HUD albo dalej zmieniają symulację | bariera, A3.1; **WP-31b ✔: rozstrzygnięte** — uchwyty wyglądu piszą `[panel+0xCA9]`, które czyta logika bohatera i skrypt; **nie pomijać żadnego** (zostaje: pasek HUD pokazuje panele obu graczy — przykryte znacznikami, WP-50a) | filtr samego wyświetlania w kontekście żywym (wektory paska `+0x04 / +0x14 / +0x24`, panel → bohater `[panel+0xE1C]`) |
| R17 | Profil klienta wpływa na symulację — trudność `+0x1C`, `+0x53` (§2.17; `+0x51` nie — WP-30c, WP-12); [Z, WP-13]: inny profil bez wstawienia — rozjazd od taktu 1186, z wstawieniem — równo; wstawione pola mogą trafić do `Profiles` folderu co-op | A1.5 ✔; #262 (rozdzielczość z profilu — `widescreen_patch` wpisuje tam wartości z INI) w skrypcie H04 → A3.2 | pola gospodarza w `SYNC_GO` (WP-22), wstawiane na czas sesji (`Sync::InsertProfile`, WP-13 ✔), przywracanie wokół `0x0055E160` (WP-22); albo twardy warunek w `HELLO` |
| R18 | Instancje na jednym PC wpływają na siebie w nieznany jeszcze sposób | A0.3 zaliczone: druga instancja nie zmienia symulacji pierwszej (bit w bit, WP-01b) | osobna sesja Windows albo drugi komputer |
| R19 | Jeden tor gry = wąskie gardło kalendarza; od 2026-12-02 jeden agent naraz z wyboru użytkownika (limit tygodniowy) | — | kolejność według wartości dla użytkownika („dalej” w „Stanie wykonania”) |
| R20 | **Awaria przy wczytaniu innego poziomu z wnętrza poziomu** (G0 §6 pkt 2: `co load`, przejście HE → SA, 1 z 7 — HC → HD → HE i SC → SD → EF → EG → TQ przeszły): `ACCESS_VIOLATION` (zapis `0xFDD5E007`) w CRT przy końcu starego `RHGame`, tuż po zwolnieniu obiektów tłumacza; stos `free` ← `0x00552D2B` (w `0x00552C40`) ← `0x00552370` ← `0x004BF918`. Przyczyna nieznana — gra czy moduł co-op [N]. Tą drogą pójdzie SYNC klienta, który jest w innym poziomie (koniec misji, wejście do obozu, dołączenie) | A2.6 (WP-22) ✔: **75 zmian poziomu bez awarii** (19 × HE → SA, w tym dokładne powtórzenia przebiegów G0) — nie powtórzona, przyczyna nieustalona (rzadki wyścig albo uszkodzenie sterty z innego miejsca); oszacowanie ≤ 1 na 75. Rozbiórka nie zatrzymuje wątku dróg, ale z modułem jest on wtedy bezczynny. Obserwować: logi z `0x00552D2B`, `0x00649462` (logger awarii zapisze stos) | droga przez menu główne **nic nie da** (do menu też prowadzi `~RHGame` z tą samą rozbiórką) — plan B tylko poprawka w kodzie, gdy awaria wróci z pełnym stosem |
| R21 | Kamera sesji zależna od lokalnej konfiguracji: pas `80 × UIScale` przy `FullHeightView` w przycięciach kamery `widescreen_patch.cpp` także w takcie — przy dolnej krawędzi mapy kopia sesji (pozycja, decyzja środkowania `0x004D90B0` i jej zapis) może się różnić u graczy o innej skali interfejsu | **zamknięte w WP-INT-1** (pas 80 w kontekstach `≠ Live`, protokół 4 bez warunku pasa; 160 ↔ 80 równo); [N] przebieg przy samej dolnej krawędzi | — |
| R22 | Pierwsza klatka tła okna otwartego w fazie rysowana przed `OnDialog` (§2.18): krok kamery na bloku sesji (mógłby skończyć rozkaz albo wysłać zdarzenie zoomu przez tłumacz świata, gdy skrypt ustawi cel zoomu #21 i w tym samym takcie otworzy okno), `rand()` rysowania z generatora wspólnego — liczba losowań rysowania może zależeć od konfiguracji | **zamknięte w WP-INT-1** (`Coop::OnBackdrop` — tło okna w `Live`); okno w poleceniu w dwóch instancjach [N] → A3.2 | — |
| R23 | Takty bez klatki (nadrabianie): pola ulotne, stan sporny i kolejność `RHTitbits` są liczone „jak po jednej klatce”, ale przy prawdziwym nadrabianiu niesprawdzone; rodzaje znaczników 5 / 6 (losujące po kolejności) w nagraniach nie wystąpiły | A2.3 ✔ (WP-21a: 3 530 taktów bez klatki, `core` równy; WP-21c); scena ze znacznikami 5 / 6 — [N] | poprawka w `coop_contest` / `coop_det`; nadrabianie z klatką co takt (jedna zmiana w `CatchUp()`) |
| R24 | Koszt haszu pełnego 6–21 ms (N3 ~21 ms; dwa procesy na jednym PC ~45 ms) — za drogi co takt | H0, resync, co N taktów w A2.x | hasz lekki w każdym takcie, pełny co N taktów i przy SYNC; spis bloków tylko w diagnozie |
| R25 | **Rozjazd w długiej misji dwóch graczy — HB, takt 2625 epoki 2 (test LAN 3)**: takt z rdzeniem, hasz lekki 24 następnych taktów równy → „tylko rdzeń”; potem 87 z 8 394 haszy różnych do końca poziomu, bez ciągłej serii — raczej bajty w rdzeniu (jak HE) niż trwały rozjazd pozycji, ale **przyczyna nieznana** — danych na takt nie było | następny test LAN użytkownika (obóz → misja, długo): `WYNIK_LAN_*.zip` obu maszyn niesie pierścień 256 taktów i spis bloków (`coop_div_*`), `tools\coop_lan_divdiff.ps1` wskaże takt, element, podserializator, bajty; WP-33a (długie przebiegi dwóch graczy w misji) | **dziś leczony SYNC-iem** (lekki = SYNC, rdzeń = jeden SYNC na poziom, WP-LAN-3); poprawka źródła albo wycięcie po sprawdzeniu czytelnika (§9 pkt 19) — WP-42 |
| R26 | Środowisko gracza ≠ laboratorium (harness tworzy `tools\out\harness`, ukryte okna nie mają fokusu, jedna maszyna, `127.0.0.1`) — dwa błędy wyszły dopiero u użytkownika (folder H0, martwe wejście po Alt+Tab) | próba na sucho paczki LAN na czystych kopiach przy każdym pakiecie sieci / SYNC (§9 pkt 20); testy LAN użytkownika; G2 | poprawka po teście (WP-LAN-n); log i `WYNIK_LAN_*.zip` od obu |
| R27 | Prawdziwe łącze przez internet: NAT / CGNAT, Zapora przy nasłuchu na wszystkich adresach, IPv6, przycięcia TCP przy utracie pakietów, D z RTT w praktyce | G2 (`docs\coop\INTERNET_PL.md`) | VPN (Radmin / ZeroTier / Tailscale) przy CGNAT; ENet (zgoda, §3.6) przy przycięciach |

Jeśli lockstep padnie na G0 albo G1: zostaje wspólne sterowanie jedną grą przez strumień (Parsec,
`docs\COOP_PROBE.md`) — bez własnych kamer i blokad.

---

## 11. Szacunek zużycia

**Stan 2026-12-02 (wersja 2.5)**: zużyte **~74 % limitu tygodniowego** (tydzień od 2026-11-29; **nowy tydzień od
2026-12-06**) — od wersji 2.4 (44 %) doszło 18 pakietów (WP-14, 21a, 21b, 21c, 22, INT-1, 31a, 31b, 32, LAN-1, LAN-2, 50a,
40, 40b, LAN-3, 41, 43-44, 50), poprawka 2 GB moda publicznego, scalenia i commity — razem ~30 %, czyli **~1,5 % na pakiet**;
stawka **~1–3 % na pakiet** się potwierdza. Do 2026-12-06 zostaje ~26 % — wystarczy na test LAN z poprawkami, G2 i 2–4
pakiety (WP-61, WP-33a, ewentualne WP-LAN-n). Reguła użytkownika: **jeden agent naraz**, pilnować tygodniowych limitów.

| Odcinek (od wersji 2.5) | Pakiety | Sesje | Limit tygodniowy |
|---|---|---|---|
| Test LAN użytkownika + poprawki | WP-LAN-n (0–2) | 0–2 | ~0–6 % |
| G2 z kolegą + poprawki | WP-70… (1–3) | 1–3 | ~2–9 % |
| Obóz dla obu, długie testy | WP-61, WP-33a | 2 | ~2–6 % |
| Reszta M3 / M4 | WP-42 (reszta), WP-32b, WP-33b | 3 | ~3–9 % |
| M6 i G3 | WP-60, WP-62, WP-63, poprawki po G3 | 4–6 | ~4–18 % |
| Wydanie 1.3.9 moda publicznego (sesja główna) | — | — | ~1 % |
| Sesja główna: zlecanie, scalenia, commity | | — | ~5–10 % |
| **Razem do pełnej wersji** | | **~10–16** | **~17–59 %** — mieści się w następnym tygodniu limitu |

**Historia (wersja 2.4):** Miara: świeże sesje subagentów i procent tygodniowego limitu. **Stawka z rzeczywistego zużycia**: pakiet na Opus 5.5
kosztuje **~1–3 %** limitu tygodniowego (M1: siedem przebiegów — WP-11a, 11b, 11c, 12, 12b, 13, G0 — razem ze
scaleniami i commitami sesji głównej 34 % → 44 %, czyli ~1,4 % na przebieg; pakiety rozpoznania i z długimi seriami
bliżej 3 %). Wszystkie pakiety idą na Opus 5.5 (§8.1). Licznik konta 2026-11-30 po M1 (tydzień od 2026-11-29 14:00):
**44 % limitu wszystkich modeli** — fale 0–4, G0, plan, audyt, scalenia (w tym na Fable 5.2) i przerwane przebiegi.
Względem wersji 2.3 doszły: WP-12b (nieplanowany), zaległy WP-INT po M1, A2.6 w WP-22.

| Odcinek | Pakiety | Sesje | Limit tygodniowy |
|---|---|---|---|
| M0 ✔ (+ WP-20) | 01a, 01b, 02, 03, 30a, 30b, 00; 20 | zrobione (~10) | **rzeczywisty** (2026-11-29 ~23:00): 28 % limitu wszystkich modeli i 40 % osobnego limitu Fable — razem z planem, audytem i scaleniami na Fable 5.2 |
| Fala 3 ✔ | 10a, 10b (M1), 30c (M6) | zrobione (3) | **rzeczywisty**: razem z M0 i scaleniami 34 % (2026-11-30) — ~2 % na pakiet |
| M1 ✔ + G0 ✔ | 11a, 11b, 11c, 12, 12b, 13; G0 | zrobione (7) | **rzeczywisty**: razem ze scaleniami 44 % (2026-11-30) — ~1,4 % na przebieg |
| Zestaw dla partnera | 14 (trwa) | 1 | ~1–3 % |
| M2 | 21a, 21b, 21c, 22 (20 ✔) | 4 | ~4–12 % |
| WP-INT zaległe po M1 | INT | 1 | ~1–3 % |
| M3 | 31a, 31b, 32, 33a, 33b | 5 | ~5–15 % |
| M4 + paczka | 40, 41a, 41b, 42, 43, 44, 50, 51 | 8 | ~8–24 % |
| **Do G2 — pozostało** | | **~19** | **~19–57 %** (przy stawce M1 ~1,5–2 %: ~30–40 %) |
| M5 poprawki po G2 | 70… (3–5) | 3–5 | ~3–15 % |
| M6 obóz i kampania + poprawki po G3 | 60, 61, 62, 63, 70… (30c ✔) | 6–8 | ~6–24 % |
| Sesja główna: zlecanie, przegląd, scalenia, commity | | — | ~10–20 % |
| Zapas na R1–R5, R20–R23 (w tym WP-15) | | 4–7 | ~4–21 % |

Razem do pełnej wersji (po G3): zużyte **44 %**, pozostało **~45–135 %** tygodniowego limitu — przy stawce z M1
(~1,5–2 % na pakiet) realnie ~65–90 %, czyli razem ~110–135 %; co najmniej jeszcze jeden tydzień limitu, w
kalendarzu więcej (jeden tor gry, testy z partnerem co kilka dni, nocne limity sesji). M2 (~4–12 %) mieści się w
bieżącym tygodniu. Punkty wyjścia: G1a (prawie darmo), G1 (po WP-14), G2 (~30–40 % od teraz).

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
| „Skierować do punktu wyjścia” w obozie (słowa z §1) | rozstrzygnięte w wersji 2.3 kodem gry [K, WP-30c §1]: bohater dosłownie idzie do strefy wyjścia obozu (lokacja 227), drużyna = bohaterowie w strefie | D13, §2.14, §5.8: każdy gracz prowadzi swoich (ikona `CAMP_ACTION(SEND)` albo klik), V i mapa — gospodarz |

**Przyjęte domyślnie (zalecenia audytu; można zmienić):**
1. Kod co-op tylko za opcją budowy, poza publicznymi wydaniami co najmniej do G2.
2. Co-op działa bez uprawnień administratora (start ze skrótu z paczki).
3. Program tabeli x87 na obu komputerach w fali 0.
4. W testach także gospodarz gra na osobnym katalogu zapisów (kopia profilu).
5. Przerywniki: kamera skryptowa nie wstrzymuje skryptu („przeskakuje”). Zmierzone w WP-11c: przerywnik ze skryptową
   kamerą biegnie w co-op w innym tempie niż w grze jednoosobowej (rozkazy kamery kończą się w takcie wydania, nie po
   przelocie), ale tak samo u każdego gracza; lokalna kamera dojeżdża do celów sama.
6. Zoom nie zatrzymuje świata.
7. Hasło sesji obowiązkowe poza testami na jednym PC.

**Przyjęte domyślnie po fali 0 (wersja 2.1; można zmienić):**
8. Reakcja gry na koniec walki przy trzymanym przycisku (blok `Tick` `0x004C7633`): **zmienione po WP-10a** — do
   WP-31a pominięta, od WP-31a odtwarzana dla gracza domyślnie razem z jego F (odtworzenie działa, `co tickblock
   replay`). Bez niej po wygranej walce puszczenie przycisku trzymanego od gestu miecza zapewne zrobi ramkę
   zaznaczania i odznaczy bohatera [K]; przypadku nie dało się ustawić w tle [N] (§3.2).
9. Opcja `-GAMEPAD` w co-op nieobsługiwana — proces z nią nie otwiera sesji i nie dołącza (§5.1).
10. Przerywnik nie zmienia właścicieli bohaterów: gra odznacza i zaznacza ich z powrotem, blokady zostają (§5.3).
11. Zapis gospodarza w sesji jest poleceniem `SAVE_POINT` w wyznaczonym takcie (D17) — zapis pojawia się z
    opóźnieniem D taktów, jak każde polecenie.
12. Przełącznik kat. 0 kodu 39 jest jeden dla świata (skrypty #106 / #107 widzą ostatnie przełączenie któregoś
    gracza) — zrobione w WP-10a: kod 39 to **Caps Lock — wyświetlanie krwi przy ciałach**, czysto wizualne;
    naciśnięcie jednego gracza zmienia krew u wszystkich. Alternatywa: kod 39 jako LOKALNE (każdy ma swoją krew,
    świat tylko ze skryptów i pliku) — prosta zmiana klasy (§3.2).

**Przyjęte domyślnie po falach 1–2 (wersja 2.2; można zmienić):**
13. **Opcje gry, które sterują symulacją** (trudność, `[profil+0x53]`) w sesji są opcjami
    gospodarza: `SYNC_GO` je niesie, klient gra z nimi (jego profil na dysku bez zmian), w menu klienta są w sesji
    zablokowane. Alternatywa: twardy warunek w `HELLO` — sesja odmawia, gdy ustawienia się różnią (§3.5 krok 7).
    **`[profil+0x51]` steruje tylko wyglądem** (WP-30c) i nie wchodzi do haszu pełnego (WP-12) — jest opcją każdego
    gracza, wypada z `SYNC_GO` i z blokady menu u klienta (§2.17).
14. **Słuch strażników w co-op liczony deterministycznie** (hak `0x0048A830`, wariant „stała”: żadne źródło dźwięku
    się nie liczy, szum tylko wygasa). **Po G0**: w tej wersji gry każde źródło dźwięku ma zasięg 0, więc szum ze
    źródeł jest zawsze 0 także w oryginale — gracz nie zauważy żadnej różnicy, a hak niczego dziś nie zmienia (§2.9,
    §4.1 poz. 33; czy go zostawić — „do potwierdzenia” pkt 7).
15. **Konsola deweloperska** (kat. 0 kod 36) w co-op zablokowana; oszustwa tylko przez `co cheat` (§3.3).
16. **Okno „cele wykonane / opuścić poziom?”**: pytanie tylko u gospodarza, u klienta napis „czeka na gospodarza”;
    „nie” gospodarza zamyka okno u wszystkich (`CONFIRM_CLOSE`, §5.5).
17. **Odejście gracza w trakcie misji** = nowa epoka bez niego (krótki SYNC u wszystkich, bohaterowie wolni) — nie
    ma usuwania gracza „w locie” (§3.5, §5.9).

**Przyjęte domyślnie po fali 3 (wersja 2.3; można zmienić):**
18. **Kwestie mówione w co-op kończą się dla logiki od razu** (hak `0x005A8B70`, jak w grze z wyłączonym dźwiękiem):
    strażnik po „Hm?” wraca do swoich zajęć od razu, nie po wybrzmieniu kwestii; gracz słyszy ją w całości. Bez tego
    koniec kwestii zależy od czasu rzeczywistego i co-op się rozjeżdża (§2.9, §4.1 poz. 20). Alternatywa: koniec
    kwestii w symulacji po stałej liczbie taktów z długości w banku dźwięku (`0x005A93E0`) — więcej pracy, zachowanie
    bliższe grze z dźwiękiem.
19. **Okna z przycisków HUD** (V, mapa kampanii w obozie; `+0x27D0` / `+0x28BC` w misji) otwierają się tylko u
    gospodarza i jego „nie” zamyka je lokalnie; okno „cele wykonane” z `Tick` jak w pkt 16 (§5.5).

**Przyjęte domyślnie po M1 (wersja 2.4; można zmienić):**
20. **Takt 0 po `Restart` biegnie w co-op po `PostInitialize`** (w grze jednoosobowej przed nią) — o jeden przebieg
    pętli później; bez tego `PostInitialize` (skrypt, okna, kamera) wypadałaby u różnych graczy w różnych taktach
    (§2.1, §3.5 krok 5).
21. **Rysowanie nie zmienia symulacji** — w fazach symulacji pola, które gra liczy w klatce, mają wartość „jak po
    jednej klatce” (§2.18): klik ocenia kształt bieżącej klatki animacji (nie ostatnio narysowany obraz), ramka
    zaznaczania w pierwszym takcie po wczytaniu łapie bohatera tam, gdzie stoi (nie według prostokąta z pliku), ukryty
    człowiek nie niesie oczekującego ruchu do następnego taktu. W zwykłej grze gracz tego nie zauważy (WP-11b, WP-12b §5).
22. **Hasz między maszynami porównuje `core` i kamerę sesji**; `total` (ze stanem spornym) tylko w logach (G0).
23. **Kamera sesji ma kanoniczny widok 1280 × 720 przy zoomie 1** — cele przerywników przelicza się na widok każdego
    gracza; przy krawędzi mapy skok kamery skryptu może pokazać trochę inny wycinek niż w grze jednoosobowej (§4.2).

**Decyzje użytkownika z 2026-12-01 / 12-02 (po testach LAN; wpisane w plan):**
24. **Menu Esc w co-op nie pauzuje** — „Esc nie powinno w co-op włączać pauzy, tylko gra w tle powinna działać, jak we
    wszystkich grach”: świat tyka pod menu, gracz w menu wysyła puste ramki (WP-40, §5.5).
25. **Alt+Tab = gra w tle** — gra nie staje u tego, kto przełączył okno, ani u drugiego; tylko w sesji z poziomem, w menu
    głównym bez sesji jak dotąd (WP-40, WP-40b, §5.6).
26. **Znaczniki = same romby; imię tylko po kliknięciu**, wyśrodkowane nad rombem, 2 s, bez „TRZYMA:”; `MarkerName=1`
    przywraca imiona na stałe (WP-LAN-3, §5.3).
27. **Pasek HUD: romb na portrecie bez ramki** w kolorze trzymającego; przyciemnienie paneli drugiego gracza zostaje (bez
    niego jego rozwinięty panel wyglądałby jak własny) (WP-LAN-3).
28. **Okna czytają obaj, gra idzie dalej, gdy zamkną obaj** — „najlepiej pozwolić przeczytać obojgu… że oboje potwierdzą, to
    idzie dalej”: tekst startu misji i rozmowy u obu, napis „CZEKAM NA: <imię> – CZYTA OKNO”; pytania (cele wykonane, V,
    mapa) — tylko gospodarz; opcjonalne `StoryClose=N` (WP-41, §5.2, §5.5).
29. **Proces „jako administrator”**: gospodarz nigdy, klient tylko z `AllowElevated=1` (decyzja w WP-44, przyjęta; §3.7
    pkt 1).
30. **Test LAN na profilu sieci publicznym** — sieci nie przełączać na „Prywatna”, w oknie Zapory zaznaczyć „Sieci
    publiczne” (WP-LAN-2, §6.4a).
31. **Jeden subagent naraz i tygodniowe limity** — bez równoległych fal; pakiet na Opus 5.5 (wysiłek max / xhigh), Fable
    tylko, gdy użytkownik go nazwie (§8.4, §9 pkt 21, §11).

**Przyjęte domyślnie w M2–M4 (wersja 2.5; można zmienić):**
32. Gracz, który wyszedł, wypada od razu (SYNC bez niego); zerwane łącze — po 3 s łaski; klient bez gospodarza — 15 s prób,
    potem gra sam (WP-43, §5.9).
33. Ramka zaznaczania zostaje regułą gry — ramka tylko nad cudzymi bohaterami zostawia gracza bez zaznaczenia; polecenia o
    bohaterze, którego gracz nie trzyma, są porzucane także, gdy nie trzyma go nikt (WP-32 §8).
34. Podgląd akcji uzbrojonej (łuk celownika, kursor, obrót) odświeża się w co-op raz na takt z opóźnieniem D — koszt
    determinizmu (WP-31b).
35. Zapis z menu Esc gospodarza robi zapis także u klienta (slot „CoopGospodarz” folderu co-op) — ta sama ścieżka zapisu
    wszędzie (WP-40).

**Do potwierdzenia przez użytkownika (plan idzie z założeniem):**
1. **Cel akcji**: czy bohatera trzymanego przez jednego gracza drugi może leczyć albo coś mu podać. *Założenie: tak;
   blokada dotyczy zaznaczania i rozkazów.* Zbudowane tak (filtr omija cel akcji, WP-32).
2. ~~„Skierować do punktu wyjścia” w obozie~~ — **rozstrzygnięte w wersji 2.3** (WP-30c): zielona ikona „Wybierz
   drużynę” wysyła zaznaczonych do strefy wyjścia obozu, a drużyna to bohaterowie w strefie — dokładnie tak, jak
   użytkownik to opisał; ikonę klika każdy dla swoich, V i wybór misji — gospodarz (tabela odpowiedzi wyżej, §5.8).
3. **Remis przy jednoczesnym zaznaczeniu**: pierwszeństwo na przemian. *Założenie: tak.*
4. **Bohater zaznaczony przez samą grę** (np. Robin na starcie misji) **albo dołączający w trakcie misji (posiłki)**
   jest wolny dla każdego. *Założenie: tak.*
5. **Okna z wyborem**: decyduje ten, kto je wywołał; sprawy misji — gospodarz. *Założenie: tak.* (WP-30b: wszystkie
   okna, których wynik wraca do logiki, to dziś sprawy gospodarza — §5.5.)
6. Po testach: czy gospodarz ma grać co-op na swoim zwykłym profilu; czy co-op idzie do publicznego wydania (po G2 / G3).
7. **Hak słuchu strażników `0x0048A830`** (po G0): w tej wersji gry nic nie zmienia (zasięg źródeł 0). *Założenie:
   zostaje jako zabezpieczenie* (koszt pomijalny; chroni, gdyby inne wydanie albo poziom miały źródło z zasięgiem).
   Alternatywa: usunąć — mniej kodu w grze.
8. ~~Jeśli awaria HE → SA (A2.6) okaże się błędem samej gry — SYNC przez menu główne~~ — **nieaktualne** (WP-22): droga
   przez menu ma tę samą rozbiórkę `~RHGame`, a awaria nie wróciła w 75 zmianach poziomu (R20).
9. **Wydanie 1.3.9 moda publicznego** z poprawką trybu HD w 2 GB (`docs\MEMORY_2GB.md`) — czeka na zgodę.
10. **Obraz laptopa „ucięty z prawej”** (test LAN 3) — z logu to nie błąd okna ani prezentera; potrzebne zdjęcie ekranu
    laptopa i opis, czego brakuje.

**Do zrobienia przez użytkownika, gdy przyjdzie pora:** test LAN z najnowszą paczką `release\coop\SherwoodCoopLAN.zip`
(rozpakować od nowa na obu komputerach; lista prób — §6.4a „Następny”) i odesłać oba `WYNIK_LAN_*.zip`; G2 z kolegą według
`docs\coop\INTERNET_PL.md` (przekierowanie portu, Zapora, hasło prywatnie); zgoda na wydanie 1.3.9; przekazać partnerowi
`x87table.exe` i zestaw `SherwoodCoopKit.zip` (G1a / G1 partnera — wyniki z laptopa użytkownika już są).

---

## 13. Odpowiedź na audyt (`docs\COOP_PLAN_AUDIT.md`)

Twierdzenia audytu, na których opierają się zmiany, sprawdziłem w listingu: B1 a–c (`0x004C7248..0x004C7277`,
`0x004C83F7`, `0x004CE7B1..0x004CE7CD`, `0x004CA5FB..0x004CA69B`, `0x004C7479..`, `0x00553354..0x00553391`,
`0x00608400`), M1 (`0x005F0A48..0x005F0A9B`), M2 (`0x004C7926..0x004C7945`, `0x004C743F..0x004C744E`,
`0x00546171..`), M5 (`0x004C473F..0x004C4790`), M6 (`0x004DCFFA..0x004DD03E`, `0x0049D680`), m4, m16.

Wersja 2.1: wyniki fali 0 zmieniły sposób rozwiązania w B1, M2, M3, m2, m3, m8 i m16 — wpisy niżej poprawione
(dowody: `docs\coop\WP-30a.md`, `docs\coop\WP-03.md`). Wersja 2.2: wyniki fal 1–2 zmieniły albo zamknęły B1, M2, M4,
M5, M6, M7, M8, M10, m4, m7, m9, m10, m13 i m16 (dowody: `docs\coop\WP-30b.md`, `WP-02.md`, `WP-20.md`, `WP-01b.md`,
`WP-00.md`). Wersja 2.3: wyniki fali 3 potwierdziły albo zmieniły B1, M2, M3, M4, m1, m3, m7, m8 i m13 (dowody:
`docs\coop\WP-10a.md`, `WP-10b.md`, `WP-30c.md`). Wersja 2.4: M1 i G0 zamknęły w działającej grze B1, M2, M5, m3,
m5, m6, m8 i m15 (dowody: `docs\coop\WP-11a.md`, `WP-11b.md`, `WP-11c.md`, `WP-12.md`, `WP-12b.md`, `WP-13.md`,
`G0.md`).

| Id | Decyzja | Gdzie w planie |
|---|---|---|
| **B1** | **Przyjęte.** Założenie „kamera poza symulacją” było fałszywe. Doszedł WIDOK TAKTU, neutralny prostokąt dróg, kończenie rozkazów kamery w takcie, pułapki sprzętowe. Korekta do pkt 4: rejestry DR dają 4 pola naraz — lista idzie w kilku powtórkach. Po WP-30a Q13: takt czyta też pola, które krok kamery zmienia z rysowania (`[E+0xD8]`, `[E+0x4719]`), a symulacja sama czyta kamerę, viewport i zoom — zamiast haka `0x004CDFC0` **blok kamery sesji** z kanoniczną kamerą w fazach symulacji. Po WP-30b: na czas pętli okna otwartego w fazie blok jest odkładany (krok kamery z tła okna inaczej kończyłby rozkaz po klatkach). WP-10b ✔: prostokąt dróg nieważny i flagi zoomu 0 w takcie (powtórka z zoomem co 200 taktów równa). **M1 ✔**: kamera sesji zbudowana (WP-11c; N4 ze skryptową kamerą — bez niej rozjazd, z nią równo), A1.6 na N1–N4 bez nowych miejsc, rysowanie → symulacja domknięte (pola ulotne, lista rysowania, stan sporny — WP-11b, WP-12b). | D8, D11, §2.12, §3.2, §3.3, §4.1 poz. 5–7, 16, §4.2, §4.3, WP-10b, 11a, 11c, A1.2 h–j, A1.6 |
| **B2** | **Przyjęte.** Błąd w §2.5 wersji 1 poprawiony; start z katalogiem roboczym lustra, strażnik katalogu w DLL, `1045\` w lustrze, skróty plików gracza przed i po. | §2.5, §6.1, WP-01a, A0.2, §9 pkt 2 |
| **M1** | **Przyjęte.** Trzy nazwane zdarzenia; hak podmienia nazwę w każdym wywołaniu, instalowany w `DllMain`. | §2.5, §6.1 pkt 3, WP-01a, A0.2 |
| **M2** | **Przyjęte.** Konteksty haków, tłumacz świata i neutralne F w takcie, przy wczytywaniu i w `PostInitialize`, filtr wyłączony poza poleceniami. Reguła przenoszenia skutków ustalona po WP-30a Q14: zdarzenia logiki są **trasowane** — o bohaterze do widoku gracza, który go trzyma, kody 28 / 29 / 46 do wszystkich tłumaczy (sam tłumacz świata nie wystarcza: kod 22 przy sumie zaznaczeń odznacza wszystkich). Po WP-30b doszedł kontekst pętli okna: w każdej fazie symulacji `OnDialog` wstawia na czas pętli kontekst żywy. WP-10a ✔ (jedna instancja): w kontekście polecenia „światem” reguł jest tłumacz gracza p; po WP-30c zdarzenie z argumentem 0 z uchwytu polecenia p (18(0) z zaznaczenia z zastąpieniem) zostaje w widoku p — WP-31a. **M1 ✔**: fazy `Load` i `PostInit` z tłumaczem świata i trasowaniem (WP-13; N2, obóz F3). | D8, D9, §2.13, §3.2, §3.3, §4.1 poz. 15, WP-10a, WP-31a, A3.1 |
| **M3** | **Przyjęte, rozwiązane inaczej.** Nic nie trzeba liczyć „na zapas”: rozpoznanie gestu biegnie przy wykonaniu na tłumaczu gracza ze śladu odtworzonego z jego zdarzeń ruchu, z blokiem widoku z polecenia. Przy nadaniu liczona jest tylko pozycja świata (bez wykonania); elementu pod kursorem nie trzeba — kliknięcia liczą trafienie od nowa z listy rysowania budowanej przed fazą poleceń (WP-30a Q2). Wariant audytu (wynik `0x00547600` przy nadaniu) zostaje planem B. Potwierdzone w WP-10a / WP-10b: gesty rozpoznane na tłumaczu gracza, równe w każdej powtórce N1. | D9, §3.3, §4.4, Q16, dodatek B, A1.1 (dwa gesty) |
| **M4** | **Przyjęte, rozszerzone po WP-30b.** Okno z logiki ma własną pętlę gry nie tylko w poleceniu, ale w każdej fazie symulacji (głównie w takcie) — `OnDialog` (właściciel `coop_cmd`, WP-10a) przełącza na czas pętli kontekst na żywy. Wynik do logiki oddaje tylko okno potwierdzenia (kod 41 / 42 / 44); „nie” gospodarza = `CONFIRM_CLOSE`, pytanie u klientów zablokowane. Po WP-30c: okna z przycisków HUD powstają tylko u klikającego, więc `CONFIRM_CLOSE` dotyczy tylko okna z `Tick`; 41 / 44 nigdy w ramce (gospodarz lokalnie + SYNC). WP-10a ✔: pętla okna otwartego w takcie biegnie w `Live`. | §2.15, §3.3 „okno otwarte w fazie symulacji”, §5.5, Q7, Q15, WP-10a, WP-31b, WP-41b, A3.2, A4.4 |
| **M5** | **Przyjęte.** Po WP-30b maska haszu pełnego i lista skutków ubocznych gałęzi zapisu rozszerzone (blok `E+0x4780..0x48BF`, minimapa, dźwięk, strefa pod lokalnym wskaźnikiem). **M1 ✔**: hasz pełny zbudowany (WP-12, WP-12b; `total` / `core`, licznik `[0x006C0BCC]`, wskaźniki wycięte), H0 = `core` + kamera (G0), `SAVE_POINT` bez zmiany dalszych haszy (A1.5). | §2.2, §3.5 krok 6, §4.3, WP-11c, WP-12, WP-22, A2.4 |
| **M6** | **Przyjęte i rozszerzone** odpowiedzią użytkownika (publiczny adres). Wykonane w WP-02 (A0.4): HMAC kluczem PBKDF2 z solą sesji, odmowa w podpisanym `AUTH_OK`, żeton powrotu w `AUTH_OK`, limit łączny liczy tylko złe hasła, fuzz dekodera. | D4, §3.6, §3.7, dodatek B, WP-02 ✔, 21c, 44, A0.4, A2.5, A4.7 |
| **M7** | **Przyjęte.** Bez dowiązań, `SHERWOODFIX_HDROOT`, kopiowanie bez `/MIR`. WP-01a objął `HDROOT` tylko tłami; postacie, czcionki i menu — WP-00 (zrobione: 0 × `HD sprites: no store`). | §6.1 pkt 4, §9 pkt 3, WP-01a, WP-00 |
| **M8** | **Przyjęte.** F2 gotowy (WP-01b: czterech bohaterów, scenariusz `f2_spread`). | A0.1, A1.2 h–j, F2 w WP-01b |
| **M9** | **Przyjęte.** Trzy nagłówki protokołu, tabela haków, `coop_tick.cpp`, podział 01 → a/b, 10 → a/b, 21 → a/b/c, 33 → a/b; rdzeń `coop_cmd` powstaje w WP-10a. | §3.8, §8.1–8.4 |
| **M10** | **Przyjęte.** Opcja CMake `SHERWOODFIX_COOP`, domyślnie OFF — zrobiona w WP-00, A0.1 zaliczone na obu budowach. | D2, §3.8, A0.1, §12 |
| **M11** | **Przyjęte.** | §4.7, §6.1, WP-21c, A2.5 |
| **m1** | **Częściowo.** Przyjęte: licznik `u16`, limit 64, sklejanie, reguła przepełnienia. **Odrzucone: „ruchu nie wysyłać”** — gałąź ruchu tłumacza `0x00546A3D..0x00546AC8` buduje ślad gestu i pozycję `[tr+0x84]`; skoro rozpoznanie biegnie przy wykonaniu (M3), tłumacz gracza potrzebuje ruchów na każdej maszynie. Idzie najwyżej jeden ruch na ramkę (~1 KB/s). WP-10a: „trzymany” przycisk gra wysyła w każdym przebiegu — przy trzymaniu jedno polecenie na takt (~1,35 KB/s na gracza); pominięcie wymaga sprawdzenia `0x004DDFB0`. | §3.3, §3.4 |
| **m2** | **Przyjęte** w wariancie „odroczyć całe rozesłanie”: przechwycenie na wejściu tłumacza, wykonanie przez `o_Translator` — z obu słuchaczami na każdej maszynie (WP-30a: RHGame wysyła kod 8 do silnika, więc jest częścią symulacji). | D9, §3.2, §3.3 |
| **m3** | **Częściowo odrzucone.** Zatrzymanie i start wątku drogi są w gałęzi **odczytu**, nie zapisu: `0x0055AAB2..0x0055AAB7` (`mov al,[esi+4]` / `test al,al` / `je 0x0055AF02`), a `[archiwum+4] != 0` to odczyt (`0x00414AAF..0x00414AB4`, `0x005114BC`); gałąź zapisu `0x0055AF02…` tylko pisze. Zapis u samego gospodarza nie rusza więc wątku. Przyjęte: czekanie na wątek po wczytaniu i na wejściu taktu, próba zapisu przy wyniku czekającym na odbiór. Po WP-30a: wątek staje i rusza także w takcie (`0x004D28E0`), więc czekanie idzie po każdym starcie (hak `0x005546E0`). WP-10b ✔: czekanie potrzebne ~10 razy na 3 000 taktów, ≤ 0,15 ms. WP-13 ✔: `SAVE_POINT` przy czekającym wyniku drogi — dalsze hasze równe (A1.5 a). | D12, §2.11, §3.5 krok 4, §4.1 poz. 8, A1.5 |
| **m4** | **Przyjęte.** Kod 21 zablokowany; okno komunikatu na liście okien — po WP-30b to ten sam obiekt co okno potwierdzenia, a takt stoi tylko w czasie jego animacji. | §2.1, §2.15, §3.4, §5.5, Q7 |
| **m5** | **Przyjęte.** Hak `0x0050F1A0` pomija kopię na „Continue”, napis zastąpiony nakładką, w testach gospodarz na osobnym katalogu — miniatura niepotrzebna. WP-13 ✔ (`Data\Savegame_coop`, kopia pomijana dla plików modułu). | D14, §3.5 krok 8, WP-13, A2.4 |
| **m6** | **Przyjęte.** WP-13 ✔: wczytanie bez menu w miejscu i przez nowy `RHGame` — ta sama symulacja od taktu 0. | §2.2, WP-13 |
| **m7** | **Przyjęte.** Blokada w haku `0x00511340`; po WP-30b kody 11 / 12 u klienta porzucane już w haku tłumacza, a z sieci są błędem protokołu (WP-10a ✔); po WP-30c tak samo 41 / 44. | §3.3, §3.7, §5.5 tabela |
| **m8** | **Przyjęte.** H0 haszem pełnym; zapora RNG ma trzy fazy — po WP-30a cztery: polecenia, takt, wczytywanie i `PostInitialize` (H0 po niej). Zapora zrobiona w WP-10b (A1.1); fazy wczytywania i `PostInitialize` — WP-13 ✔ (H0 po niej, `Hash::DeepLoad`, G0). | §3.5, §4.1 poz. 1, 4, 27 |
| **m9** | **Przyjęte.** Nowy hak IAT `SetWindowTextA`, strażnik w DLL, atrapa poza ekranem; A0.3 zaliczone (2,05 s / 0,16 s). | §6.1, WP-01a, WP-01b, A0.3 |
| **m10** | **Przyjęte.** Okno numerów ramek sprawdza transport (WP-02); zakres `[T, zamknięte + 15]` wynika z rachunku rdzenia (WP-20), ustawiany u każdego przed każdym wysłaniem, poza epoką zaparkowany. | §3.4, §3.6, §3.7, dodatek B |
| **m11** | **Przyjęte.** Przełącznik „bez `Present`” woła w zamian `Flush()` — bez tego pamięć i tempo się sypały (WP-01a). | §3.4, §6.1 pkt 6, §9 pkt 13 |
| **m12** | **Przyjęte inaczej:** `coop_lab.ps1 -Focus` po PID zamiast zmian w `gamectl.ps1` (wspólne narzędzie zostaje nietknięte). | WP-40, A4.4 |
| **m13** | **Przyjęte.** Scenariusze w punktach świata — dziś klik w świat przez skrypt (WP-01b), polecenia DLL `co wclick` / `co cam` / `co hero` — zrobione w WP-10a. | §6.1, §6.3, WP-10a |
| **m14** | **Przyjęte.** | §5.6, A4.4 |
| **m15** | **Przyjęte.** WP-11a ✔ zmierzył (czyta takt `0x00464230`, zeruje rysowanie), WP-11b ✔ zneutralizował (migawka + skutek jednej klatki). | §4.1 poz. 13, WP-11a, WP-11b |
| **m16** | **Przyjęte.** Zbiór F ostatecznie z WP-30a Q1 (doszły `+0x71`, `+0x78..+0x87`, `+0xD4`; `+0x49E0` z wersji 2 był błędem przesunięcia — to `E+0x4A40`, stan symulacji); WP-30b dodało `+0x4D85`, `+0x4D88..+0x4D97` (akcja na dwa kliknięcia). | §3.2 zbiór F, §4.3, §6.2, §9 pkt 11–12 |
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
| `0x005F5D60`, `0x005F5DCA`, `0x005F5E30`; IAT `0x00677210` (`0x005F5E3D`) | `.bks`: otwarcie, udostępnianie 0, mapowanie „bank”; `CreateFileMappingA` |
| `0x005F7C30` (napis `0x006C13F0`), `0x006BA018` | katalog bazowy gry z `GetCurrentDirectoryA`; `\Data\Configuration\release.log` |
| `0x0040A2B3` (IAT `0x006772A4`), `0x005E3F58` (IAT `0x0067723C`) | `FindWindowA`; `SetWindowTextA` |
| IAT `0x006771F8`: `0x0061E510`, `0x005F0A8A`, `0x005F0A99` | `CreateEventA`: „Wake up”, „Mouse Event”, „Keyboard Event” |
| `0x005460C0`, `0x00546050`, `0x00545BD0`, `[0x006C0C4C]`, `E+0x68` | tłumacz: obsługa zdarzenia, getter, konstruktor, wskaźniki |
| `0x00545EF0` (`0x00545F22`), `0x00545ED0`, `0x00547080`, `0x00547230`, `0x005472D0`, `0x00547460`, `0x00547560`, `0x00547280` | tłumacz: destruktor (zeruje `[0x006C0C4C]`), destruktor kasujący, dodaj / usuń słuchacza, `Serialize`, blokada wskaźnika w zapisie, `Reset`, koniec przebiegu |
| tabele `0x00546F88` / `0x00546F50`, `0x00546FF8` / `0x00546FA4`, `0x00547034` / `0x00547020`, `0x00547058` / `0x00547044` | tłumacz: kat. 2 i kat. 0 przed rozesłaniem, kat. 2 i kat. 0 po |
| `0x005490F0`, `0x005490A0`, `0x00549120`, `0x005491A0`, `0x00549250`, `0x005492A0`; vtable `0x00679B64` / `68` / `6C` | konstruktory zdarzeń; kategorie 0 / 1 / 2 |
| `0x0050B640`, `0x0050A020` (`0x0050A156..0x0050A165`), `0x0050DE64`, `0x004BF35E`, `0x004BF802` | `RHGame`: konstruktor, destruktor (kasuje tłumacz); rejestracja RHGame i silnika; wyrejestrowanie silnika z `[E+0x68]` |
| `0x004DC2C0`, `0x00512580`, `0x004CA410` | słuchacz silnika, słuchacz RHGame, wykonawca rozkazów silnika |
| `0x00513210`, `0x00513390`, `0x004DBED0`, `0x00490910`, `0x004904C0` | RHGame kody 1 i 3 / 4 → kat. 2 kod 8 → silnik dla całej drużyny; uchwyt kodu 1 (krok sekwencji) |
| `0x0058A940`, `0x0058BA60`, `0x0058A430`, `E+0x43F8` | wysłanie sekwencji (rozkazy od razu); krok menedżera sekwencji; usuwanie zakończonych sekwencji |
| `0x0050FF43..0x00510074`, `0x00404570`, `[pGame+0x58]` | `PostInitialize` z `Run` po rysowaniu; wywołanie funkcji skryptu; „już wykonana” (w pliku zapisu) |
| `0x004DBF20`, `0x004C7F50`, `0x00493A80`, `0x004DC190`, `0x004CDCC0`, `E+0x49F8..0x4A00`, `E+0x493C` | zaznaczenie |
| `E+0x4A1C`, `0x004DCB38..0x004DCC63`, `0x00578710` | kopia zaznaczenia na czas przerywnika (kody 28 / 29); natywna #112 (zaznacz wszystkich / nikogo) |
| `E+0x4A40` (`0x004DC92F`, `0x004C72FD`), `E+0x4668` (`0x005C7AC0`) | „bohater zginął” (kat. 2 kod 20) → koniec misji; znaczniki akcji |
| `0x004DEE70`, `0x004DEBF0`, `0x004DD410`, `0x00547600`, `0x00546A3D..0x00546AC8`, `0x004DEEB0` | `ScreenToWorld`, strefa, najechanie, rozpoznanie gestu, ślad; `WorldToScreen` |
| `0x004D1D00`, `E+0x48F8..0x4900`, `0x004C7D80`, `0x004C7E10`, `0x004C7EB0` | budowa listy rysowania; lista; „element w punkcie” (lista, drużyna, `E+0x495C`) |
| `0x004CDFC0` (`0x004C83F7`), `[E+0x45AC]`, `[E+0xD1]`, `[E+0xD8]`, `[E+0x4719]`, `[E+0x4764]`, `[E+0x4790]`, `[E+0x4791]` | kamera skryptowa i zoom |
| `E+0x4748`, `+0x4750`, `+0x4758`, `+0x45B0`, `+0x45B4`; `0x004D90B0`, `0x005758D0`, `0x004C8120`; natywne #18–#21 `0x00571270`, `0x00571330`, `0x005713F0`, `0x00571200` | blok kamery sesji (z `+0xD8`, `+0x4719`, `+0x45AC`, `+0x4764`); śledzenie, przycięcie celu, środkowanie; ruch / skok / zoom ze skryptu |
| `0x005368D0` (`0x0053699E`), `0x004E3260`, `0x0050E880` | okno potwierdzenia → kat. 0 kod 41 / 42 / 44; uchwyt silnika kodu 42; uchwyt RHGame kodu 44 |
| `0x00535A30`, vtable `0x006796D4`, `0x0050EA80`, `0x00536380`, `0x00536500`, `0x00545220`, `[okno+0xBC]`, `[okno+0xC8]` | okno komunikatu = potwierdzenia: konstruktor, utworzenie z tekstem i kodem, otwarcie / zamknięcie, krok co klatkę, pytanie; kod zdarzenia; animacja |
| `0x00544B80`, `0x0053AAA0`, `0x00517AF0`, `0x0053B6B0`, `0x004C8380`, `0x0052B801`, `0x005F1AC3` | `DoModal`; menedżer okien okna modalnego; klawiatura → zdarzenia tłumacza; tło okna `RenderFrame(0,0)`; `RHEngine::Update`; `rand()` w oknie rozmowy i w drżeniu kursora |
| `0x0052A6E0` / `0x0052B100`, `0x00539730` / `0x0053A1A0`, `0x00539530` / `0x0053A000`; natywne #17 `0x005714A0`, #202 `0x00579F30`, #239 `0x0057B160` | okna rozmowy, tekstu, „Debrief” (konstruktor / otwarcie z rozkazu) |
| `0x005138B0`, `0x0045BC80`, `0x00576170`; `0x004E3220`, `0x004E3100`, `0x004E2390` | konsola (kat. 0 kod 36), jej polecenia, natywna #23; cele wykonane, uchwyt kodu 45 (wygląd), posiłki (kat. 2 kod 40) |
| `0x004A05A0`, `0x004E17C0`, `0x004E0FB0`, `0x004DF550`, `0x004A1900`, `0x0046BB80`, `0x005D7EA0`, `0x00578D80` | HUD z pominięciem tłumacza: stan bohatera z portretu, akcja upuszczona na portret (tryby 6 / 7, 16), dokończenie / przerwanie, wejście portretu; wiadomość do skryptu (#109) |
| `0x0048A830`, `0x0048A980`, `0x0048CEC0`, `0x005B3C40`, `[[0x006C1070]+0x200]`, `0x004D16B0`, `0x005A87F0`, `0x005A7220`, `0x005A88E0` | szum otoczenia NPC, krok NPC, słyszenie, głośność źródła, wektor źródeł, rejestracja źródła z rysowania, włączenie, wyłączenie w aktualizacji dźwięku; dżingiel |
| `0x0055DBB0`, `[profil+0x1C]`, `+0x51`, `+0x53`; `0x005C2EC0`; natywne #238 `0x0057B150`, #184 `0x00579830`, #188 `0x00579880` | getter profilu; trudność, `[el+0x8E]`, znaczniki 5–7; dodanie znacznika `RHTitbits`; skrypt czyta trudność / `[el+0x8E]` |
| `0x00511780`, `0x00549650`, `0x005A9C50`, `0x0051C380`, `0x00462330`; `E+0x4780..0x48BF` | `RHGame::Serialize`, `RHMinimap`, menedżer dźwięku, `RHGroundMark`, `Serialize` elementu; blok widoku 0x140 B w strumieniu |
| `[0x006C0AA8]` | stała `Vec2(64, 64)` — komórka siatki stref (WP-30b Q25) |
| `0x00518930` | obiekt gamepada (`-GAMEPAD`, własna kopia wskaźnika tłumacza) |
| `0x005545C0`, `0x005546E0`, `0x00554750`, `0x005547C0`, `0x005532A0`, `0x004D23D0`, `0x004C755D`, `0x0055AA60`, `[0x006C0D40]`, `0x00608400` | wątek drogi |
| `0x004D28E0` (`0x004D2938`, `0x004D2962`), `0x00552E00` (`0x0046809D`) | stop i start wątku drogi w takcie (zmiana mapy przejść); dopisanie zlecenia |
| `0x00642A7D`, `0x00642A70`, `0x00642A9F`, `0x005A6000..0x005B5800` | `rand`, `srand`, `time`; kod dźwięku |
| `0x006428D2` → `0x00645B48` → `0x0064BA06`; `0x00642B7C`, `0x006433AB`, `0x00644043`; `0x00643030`, `0x006432E0` | jedyne `_controlfp(_PC_53)` (słowo `0x027F`); `_ftol`, `floor`, `ceil`; `_CIpow`, `_CIacos` |
| `0x005FC9B0`, `0x005FC9B6`, `0x005FCA24`, `0x005FCA2A`, `0x004878EE`, `0x004878F6`, `0x0048791A`, `0x00487922`, `0x004864E1`, `0x0047B95E`, `0x004A17B2`, `0x005FCB6E`, `0x0050647C`, `0x00506486` | instrukcje przestępne x87 w kodzie gry (§2.8, §4.6 pkt 3) |
| `0x006A6D27`, `0x005E1380`, `0x0050F98E` | flaga aktywności; `PumpMessages`; centrowanie wskaźnika |
| `0x00513520`, `0x00513620`, `0x005134C0`, `0x00493660`, `0x0050EFB0`, `0x0050EFF0`, `0x0050F010`, `0x00514970`, `0x00512A35`, `0x004560D0`, `0x00456A70` | obóz: panele (dodanie, usunięcie, wszystkie), stan ikony „Wybierz drużynę”, „wszyscy zaznaczeni w drużynie”, kod 41 |
| `kampania+0x1B0..0x1B8`, natywne #165 `0x00579210`, #166 `0x00579280`, #249 `0x0057B5E0`, #250 `0x0057B5F0`, #161 `0x00578680`; `0x00510CAC..0x00510CBD`, `0x00514670`, `0x005145B0`, `[pGame+0x57]` | drużyna misji, dopisanie / wypisanie (skrypt strefy wyjścia, lokacja 227), zaznaczenie dla skryptu, `rand() % n`; ikona `+0x21E4` → wiadomość 1000, przycisk V, wymiana na tarcze |
| `0x0050F855`, `0x0050F896`, `0x0050FD3C..0x0050FD58`, `0x00457560` | `Run`: `Initialize` skryptu przed odczytem, zapis `Campaign.bck`, wiadomość 1001 po odczycie w obozie; zapis `Campaign.bck` |
| `0x004C71C8..0x004C71E6`, `0x00404280`, `0x005795C0`, `0x004E3CD0`, `0x00456540` | `CheckVictoryCondition` z `Tick`; natywna #178; „żaden bohater nie ma `[pc+0x5E8]`”; wynik misji |
| `0x004DC331..0x004DC350` | uchwyt silnika kat. 2 13 / 14: 18(0) przez tłumacza przed zaznaczeniem z zastąpieniem |
| `0x005A8B70` (`0x005A8CE9`), `0x005A9420` (`0x005A972D`, `0x005A97A5`), `0x005A93E0`, `0x0048ED90`, `0x005A8D10` | kwestia z właścicielem (gałąź „bez dźwięku”); aktualizacja dźwięku (`timeGetTime`, wywołanie `vtbl[0x9C]`); długość z banku; uchwyt żołnierza (stan AI `+0xC9C` → 0x79); ucięcie kwestii przez AI |
| `0x00414AB8` / `0x00414ABD`, `0x0040A29B`, `0x00414B4C`, `0x0040A2A1` | `time` w zapisie (adres powrotu), `time` przy starcie gry; `srand` w `Serialize` AI, `srand` przy starcie |
| `0x006C0B3C`, `0x006C0FA8`, `0x006C07FC`, `0x006C0E48` | `RHGame*`, `RHEngine*`, kampania, menedżer profili |
| `0x004C3740` (`0x0050F855`), `0x0050FD58` / `0x0050FD5D`, `0x0052ED80..0x0052EDC9`, `[menu+0xA44]`, `0x00544B30`, `[wm+0x1948]` | `Initialize` skryptu przed odczytem; wiadomość 1001 (wywołanie / powrót); przycisk „Wczytaj” menu głównego, jego stan, zamknięcie pętli; licznik okien modalnych |
| `[0x006C0BCC]`, `0x004C4A41`, `0x004C4C4F`, `0x004C5E30..0x004C5F13`, `0x0055E160` | licznik id klasy `0x00678B54` (podbija każdy zapis); jego zapis do pliku; `RHFastFindGrid` przy zapisie; przycięcie kamery przy odczycie; zapis `Profiles` |
| `0x00464230`, `0x004917E9` / `0x004917EF` (`0x00491570`), `0x00486AE9` / `0x00486AEC` (`0x00486A80`), `0x0055F290`, `0x005BD560` | wykonanie oczekującego ruchu w takcie; zerowanie flag ruchu przez rysowanie PC / NPC; `RHPositionInterface::Update`; głębia `[S+0x1C4]` |
| `0x005BBA00`, `0x005B9E30` (`0x005B9FAC`), `0x005B9CE0`, `0x004CDCC0` → `0x004622D0`, `0x005C72A0` / `0x005C8980`, `0x005C7C40`, `0x005C7CA1`, `0x00415403`, `0x00410010` | rysowanie sprite'a (`S+0x193`); test trafienia co do piksela; prostokąt sprite'a; ramka zaznaczania; sortowanie `RHTitbits`; losowania znaczników 5 / 6; zapis licznika programu SI; interpreter SI |
| `0x004BA4E0`, `0x005B3C20` / `0x005B3C40`, `[src+0x16]`, `0x005A79F0` / `0x005A7900` | „weź” obiekt (wyzwalacz N4); zasięg / głośność źródła dźwięku; zasięg (zawsze 0); dźwięk gry wył. / wł. |
| `0x00552C40` (`0x00552D2B`), `0x00552370`, `0x004BF918` | stos awarii HE → SA (§10 R20) |

## Dodatek B — protokół (wersja 1; sesja dziś **7**)

**Wersje protokołu sesji (`kSessionProto`, `coop_valid.h`)**: 1 — WP-21b (`HELLO` 112 B); 2 — WP-21c (`HELLO` 256 B z
tożsamością `Game.exe` po kodzie i danych, językiem, zestawieniem danych, `Renderer`, pasem; `WELCOME` 48 B z odciskiem
gospodarza; `REJECT` z tekstem po polsku — powody: wersja 1, budowa 2, `Game.exe` 3, język 5, dane z nazwą grupy 6,
`Renderer` 7); 3 — WP-22 (`SYNC_BEGIN`, `SYNC_READY`, `SYNC_GO`, `SYNC_ABORT`, `PARK`, plik rodzaju `kFileSave`); 4 —
WP-INT-1 (bez twardego warunku pasa HUD); 5 — WP-32 (tabela blokad w `SYNC_GO` +48, 16 B); 6 — WP-LAN-2 (`SYNC_READY`
status ≤ `RS_H0` 4, `SYNC_ABORT` powód 1..4 i ponowienie 0 / 1; przyciski ⊆ 0x1FF); **7 — WP-41 (`STATUS` 0x38, 8 B, w obie
strony: `ST_READING`, `ST_CHOOSING`, `ST_GOING_ON` + `StoryClose` gospodarza)**. Typy sesji 0x30–0x38 zajęte (układy w
`coop_session.cpp` przy `enum T_*`), 0x39–0x4F wolne; nowy typ = wpis w `kRules` **i** w regułach kolejności `HostEvent` /
`ClientEvent`. Rekordy sterujące gospodarza: `0x42 SAVE_POINT`, `0x44 C_SAVE_NAMED`, `0x45 CONFIRM_CLOSE`, test: `0x46`,
`0x47`. Flaga `F_STILL` (0x10) w `CmdEvent` (WP-31b — wskaźnik stał, dla `ClickPreview`). Transport bez zmian (wersja 1;
bilet powrotu korzysta z istniejącej flagi powrotu w `AUTH`). Inna budowa i tak jest odrzucana (CRC `winmm.dll` w `HELLO`).
Tabela niżej — projekt z wersji 2.2, częściowo zastąpiony powyższym.

Ramka TCP: `u16 długość` (1..32 768), `u8 typ`, treść. Little-endian. Typy 0x00–0x1F należą do transportu (używane
0x01–0x0A), **≥ 0x20 do aplikacji** — dla transportu nieprzezroczyste, z regułą długości, kierunku i flag
(`SetTypeRules`). Przed uwierzytelnieniem obie strony czytają wyłącznie bloki o stałym rozmiarze — żadne pole długości
nie jest czytane.

**Transport** (`coop_proto_net.h`, zamrożony po WP-02; opis wystarcza do niezależnej implementacji — WP-02 T5d / T5e):
| Typ | Kierunek | Treść |
|---|---|---|
| `0x01 CHALLENGE` | G→K, 43 B | magia `SHCO`, wersja, flagi, sól sesji 16 B, nonce gospodarza 16 B |
| `0x02 AUTH` | K→G, 75 B | magia, wersja, flagi (powrót), miejsce, nonce klienta 16 B, żeton ⊕ maska 16 B, HMAC 32 B |
| `0x03 AUTH_OK` | G→K, 59 B | wynik (0 albo powód odmowy), miejsce, maxPlayers, flagi, id sesji, **żeton powrotu** ⊕ maska, HMAC 32 B |
| `0x04` / `0x05 PING` / `PONG` | oba | `u32 nr, u32 zegar` (RTT) |
| `0x06 BYE` | oba | `u8 powód, u8 szczegół` |
| `0x07 FILE_BEGIN` | według reguły rodzaju | `u8 rodzaj, 3 B zer, u32 tag0, u32 tag1, u32 rozmiar, u32 CRC-32` |
| `0x08 FILE_DATA` | | `u32 przesunięcie` (ściśle kolejne) + 1..32 752 B |
| `0x09 FILE_END` / `0x0A FILE_ABORT` | | `u32 rozmiar, u32 CRC` / pusta |

Klucz `K = PBKDF2-HMAC-SHA-256("SherwoodCoop/1/pw:" ‖ hasło, "SherwoodCoop/1/salt:" ‖ sól, 100 000 iteracji)`;
`AUTH.mac = HMAC(K, "SHCO/1/auth" ‖ nonceG ‖ bajty +0..+42)`; `AUTH_OK.mac = HMAC(K, "SHCO/1/ok" ‖ nonceG ‖ nonceK ‖
bajty +0..+26)`; maski żetonu z osobnymi etykietami dla obu kierunków. Zły HMAC = zamknięcie bez odpowiedzi; odmowa po
poprawnym HMAC — w polu wyniku `AUTH_OK` (podpisana).

**Aplikacja** (≥ 0x20). Z WP-20 (`coop_proto_lockstep.h`): **`0x20 INPUT`** (oba kierunki; flagi `kNetFromClient |
kNetFromHost | kNetWindowed | kNetStamp | kNetRelay`, 16..8 928 B, numer gracza wpisuje gospodarz na offsecie 6),
**`0x21 HASH_RING`** (tylko diagnostyka); proponowany podział reszty: 0x22..0x2F lockstep, 0x30..0x4F sesja,
0x50..0x5F polecenia poza `INPUT` — numery nadają WP-21b / WP-22.
```
INPUT  +0 u16 epoka | +2 u32 ramka | +6 u8 gracz (wpisuje gospodarz) | +7 u8 flagi = 0 | +8 u32 closedAt
       +12 u8 nHash (<= 32) | +13 u8 nCtl (<= 8, tylko gospodarz) | +14 u16 nZdarzen (<= 64)
       +16 nHash x { u32 takt, u64 hasz } | nCtl x { u8 rodzaj, u8 dł (<= 32), bajty } | nZdarzen x { u8 dł (1..128), bajty }
HASH_RING  +0 u16 epoka | +2 u32 pierwszy takt | +6 u16 liczba (<= 512) | liczba x u64
```
`closedAt` — takt nadawcy przy zamknięciu ramki (podstawa `CatchUp` i walidacji); **lista haszy** wszystkich taktów
wykonanych od poprzedniej ramki zamiast jednego; polecenia sesji i `SET_DELAY` jako **rekordy sterujące** (tylko od
gospodarza), nie zdarzenia; każde zdarzenie z **bajtem długości** (format `CmdEvent` zna tylko `coop_proto_cmd.h`);
**ramki 0..D0−1 nie są wysyłane**.

| Typ | Kierunek | Treść |
|---|---|---|
| `HELLO` / `WELCOME` / `REJECT` | K→G / G→K | uzgodnienie (§4.7); numer gracza i żeton powrotu są już w `AUTH_OK` |
| `STATUS` | oba | stan gracza (okno, menu, bez fokusu, wczytuje, obóz) |
| `SYNC_BEGIN` / plik / `SYNC_END` | G→K | epoka, id poziomu, rozmiar, CRC; plik przesyłem transportu `FILE_*` (rodzaj z magią `GSHR`, ≤ 8 MB, epoka i id poziomu w `tag0` / `tag1`) — `SYNC_DATA` = `Net::SendFile` |
| `SYNC_READY` / `SYNC_GO` | K→G / G→K | H0 (`core` i kamera sesji z `Hash::DeepLoad`; `total` tylko do logu) / maska graczy epoki, ziarno, D0, tabela blokad, pola profilu gospodarza `+0x1C`, `+0x53` (`+0x51` wypadło po WP-12) |
| `PARK` | G→K | gracz połączony, ale wyłączony z nowej epoki: okno ramek zaparkowane (§3.5) |
| `DUMP_AT` | G→K | diagnostyka rozjazdu |
| `MODAL_RESULT` | od gracza, który wywołał okno, albo od gospodarza | rezerwa (§5.5) |

**Rekordy sterujące w `INPUT`** (tylko gospodarz; wykonywane na początku taktu, przed zdarzeniami graczy, w kolejności
dodania): `0x01 SET_DELAY` (rdzeń; D 0..15, działa w takcie tej ramki u wszystkich); polecenia sesji `0x40..0x7F`:
`0x40 DROP_PLAYER` (zarezerwowane — **nie usuwa gracza w środku epoki**; odejście = nowa epoka, §3.5), `0x41
DESELECT_ALL`, `0x42 SAVE_POINT` (zapis gospodarza: skutki uboczne zapisu u wszystkich, plik tylko u gospodarza —
D17; wolno go wykonać po `o_EngineTick`, byle tak samo wszędzie), `0x43 TEST_CHEAT`; nowe: **`CONFIRM_CLOSE`** („nie”
gospodarza w oknie z `Tick`, §5.5; numer z zakresu 0x40..0x7F nada WP-41a). Zdarzenie kat. 0 kodu 42 od gospodarza
idzie jako zwykłe zdarzenie jego ramki (§3.7); **kody 11, 12, 41 i 44 nie płyną nigdy** — z sieci to błąd protokołu
(gospodarz wykonuje 12 / 41 / 44 od razu lokalnie i kończy epokę SYNC-iem, §3.3; WP-30c).

**Zdarzenia** (`coop_proto_cmd.h`, WP-10a): `CmdEvent`: `u8 rodzaj` (zdarzenie tłumacza, `HUD_HERO_STATE`,
`HUD_PANEL_ACTION`, `CAMP_ACTION`), `u8 kat`, `u8 flagi` (rodzaj argumentu: liczba / element / przedmiot; jest pozycja
świata; jest cel z planu B §4.4), `u16 kod`, `u32 parametr`, `u32 argument` (0 albo id bohatera drużyny),
`f32 wskaźnik[2]` (piksele klatki gry), `f32 kamera[2]`, `f32 zoom`, `f32 viewport[2]`, `f32 świat[2]`, `u8 nZazn`,
`u32 haszZazn` (kontrola zgodności). 54 bajty, little-endian (≤ 128 z bajtem długości w `INPUT`); `Decode` sprawdza
rozmiar, rodzaj, kategorię, flagi, skończone liczby i zoom (WP-10a ✔). Elementu pod kursorem nie ma (§3.3); id celu
dochodzi tylko w planie B §4.4. Polecenia HUD: `HUD_HERO_STATE(pc)`, `HUD_PANEL_ACTION(tryb, bohater-cel)` (WP-32);
obozu: `CAMP_ACTION(id, argumenty)` — `SEND` (ikona `+0x21E4`, każdy gracz, bez argumentu) i dalsze id w WP-61.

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
| `Name` | puste | imię widoczne u drugiego gracza (ASCII, ≤ 15 znaków; puste = „Gracz 1” u gospodarza, „Gracz N+1” u klienta N; nigdy z Windows); u gospodarza z `HELLO`, u klienta z `WELCOME` (WP-50a) |
| `AutoSession` | 1 (w trybie testowym 0) | gospodarz otwiera sieć sam przy swoim poziomie, klient dołącza sam z menu głównego co 3 s (WP-LAN-1); bez niego — przyciski strony F10 |
| `BindAddress` | — | druga nazwa `Bind`; `*` = wszystkie adresy |
| `Markers` | 1 | 0 = żadnych znaczników (WP-50a) |
| `MarkerName` | 0 | 1 = imię nad rombami drugiego gracza cały czas; domyślnie imię tylko 2 s po kliknięciu (WP-LAN-3) |
| `StoryClose` | 0 | gospodarz: okna skryptu (rozmowy, tekst startu misji) zamykają się same u każdego po N s; 0 = wyłączone (WP-41) |
| `InputDelay` | 3 | D w taktach na start epoki (ustawia gospodarz; potem dobór z RTT, §3.4). Zakres 1..15 — największe D rdzenia lockstepu to 15, a `coop.cpp` (WP-00) przyjmuje dziś 1..16: przycięcie do 15 w WP-21a (WP-INT) |
| `AutoResync` | 1 | resync bez pytania |
| `SaveRoot` | `Data\Savegame_coop` | katalog zapisów procesu co-op (w fazie testów u obu; WP-13 ✔ — odmowa, gdy to folder gracza, leży w nim albo go zawiera; pierwsze uruchomienie kopiuje profile gracza) |
| `BackgroundRun` | 1 | gra nie staje bez fokusu (tylko w sesji z poziomem, WP-40b) |
| `AllowElevated` | 0 | 1 = **klient** może łączyć się z procesu z uprawnieniami administratora; **gospodarz nigdy** (bez wyjątku, WP-44) |

Ustawienia zmieniane ze strony F10 (WP-50) zapisują się do `[Coop]` (`Coop::EditConfig`); hasło zawsze małymi literami.
Pliki co-op poza INI: `<gra>\coop\` (folder roboczy: archiwum haszu pełnego, `coop_sync.txt`, `coop_div_*`, kopie skryptu
LAN `kopia_<czas>\`), `<SaveRoot>\coop_return.bin` (bilet powrotu — nie udostępniać).

Tylko test (`SHERWOODFIX_TEST=1`): `SHERWOODFIX_LAB`, `SHERWOODFIX_HDROOT`, `SHERWOODFIX_NOPRESENT`,
`SHERWOODFIX_TICKMS` (1..1000 ms, działa tylko przy włączonym co-op), `SHERWOODFIX_COOP`, `SHERWOODFIX_COOP_ADDR`,
`SHERWOODFIX_COOP_PORT`, `SHERWOODFIX_SAVEROOT` — w trybie testowym mają pierwszeństwo przed `[Coop]`; `co stat`
pokazuje `by=ini|env|default`. `[Coop]` czyta `coop.cpp` raz, w `DllMain`; hasło trafia do logu tylko jako
„set / none” (WP-00 §5). Doszły w M1 (tylko tryb testowy, przedrostek `SHERWOODFIX_COOP`; obok `_DUMPEVERY` z WP-10b): `_TRAP`, `_TRAPEVERY`,
`_SOUND=off`, `_ATSTART` (polecenia `co` w takcie 0 sesji; WP-11a), `_VIEW` (WP-11b), `_SCAM` (WP-11c),
`_DEEPEVERY`, `_DEEPCENSUS`, `_BARRIER` (WP-12), `_CONTEST`, `_AIPC=raw`, `_HASHLOCAL=off` (WP-12b), `_H0CENSUS`
(WP-13), `_NOISEPROBE` (G0). Doszły w M2–M4: `_PEER=echo|ref:NAME:TAG`, `_LSDEEP`, `_LSLAG` (WP-21a), `_MAXPLAYERS`
(WP-21c), `_KEEPSEED`, `_DATADUMP=T,..`, `_CONTEST="steplog=T1-T2 stepwatch=ID"`, `_LOCALBAND=1` (WP-INT-1), `_AUTO`
(WP-LAN-1), `_STORYCLOSE` / `_STORYCLOSE_MS` (WP-41), `_FAKEELEVATED`, `_ALLOWELEVATED` (WP-44).

---

## Stan wykonania

| Data | Pakiet | Wynik |
|---|---|---|
| 2026-11-29 | plan, wersja 1 | napisany; audyt: 2 BLOCKER, 11 MAJOR, 16 MINOR |
| 2026-11-29 | plan, wersja 2 | audyt i odpowiedzi użytkownika wprowadzone (§13); czeka na start fali 0 |
| 2026-11-29 | WP-01a ✔ `849fbb0` | A0.2 PASS (`tools\out\coop\lab\smoke_20261129_200911.txt`); A0.1 bez porównania z 1.3.8 (wzorzec: budowa WP-01a, §7); otwarte punkty → WP-00 (§6.1 pkt 4, 8) |
| 2026-11-29 | WP-03 ✔ `849fbb0` | `x87table.exe`, wynik i9-9900K; G1a czeka na plik partnera |
| 2026-11-29 | WP-30a ✔ `916ed9b` | Q1–Q5, Q11–Q16 odpowiedziane (`docs\coop\WP-30a.md`) |
| 2026-11-29 | plan, wersja 2.1 | wyniki fali 0 wprowadzone; model pakietów Opus 5.5 (wysiłek max / xhigh, §8.1) |
| 2026-11-29 | WP-02 ✔ `9fdf94b` | A0.4 PASS (`tools\cooptest\net\results\net_test_2026-11-29.txt`; drugi przebieg `--quick --seed 777` — PASS) |
| 2026-11-29 | WP-01b ✔ `2dac563` | A0.3 PASS (`tools\out\coop\lab\mutual_20261129_205446_m1.txt`, `priority_20261129_205523.txt`); F2, F3, `-Verdict` (tolerancja zaniku, `-Strict`), `-Tempo` |
| 2026-11-29 | WP-30b ✔ `4a35674` | Q6–Q10, Q25 odpowiedziane (`docs\coop\WP-30b.md`) |
| 2026-11-29 | WP-00 ✔ `f9fa9d7` | A0.1 PASS na obu budowach (OFF i ON z `Enabled=0`, `-Strict`; `tools\out\coop\lab\verdict_20261129_222154_m1_Abusy-Ba01onfinal.txt`) |
| 2026-11-29 | WP-20 ✔ `c573e83` | L0–L8 PASS (`tools\cooptest\lockstep\results\lockstep_test_2026-11-29.txt`; `--quick --seed 777` — PASS) |
| 2026-11-29 | plan, wersja 2.2 | wyniki fal 1–2 (WP-02, WP-01b, WP-30b, WP-00, WP-20) wprowadzone |
| — | M0 | zamknięty poza G1a — czeka na plik x87 partnera |
| 2026-11-30 | WP-10a ✔ `3500f92` | N1 (F1, D = 3, 151 poleceń, 5 gestów na tłumaczu gracza) przez moduł co-op: dziennik wykonania (linie X) równy w trzech powtórkach; linie R (wyniki) rozchodzą się od polecenia 130 w p2/p3 — świat bez zapory RNG (WP-10b); A0.1 PASS na obu budowach; drugi tłumacz działa; kod 39 = Caps Lock, krew (wygląd; jeden przełącznik dla świata); blok `0x004C7633` pominięty, odtwarzanie proponowane w WP-31a (`docs\coop\WP-10a.md`) |
| 2026-11-30 | WP-10b ✔ `91fca0d` | A1.1 PASS (nagranie `n1v`, 3035 taktów: p1–p3, `t5`, `busy`, `load`, `zoom` — linie X i R 150/150, hasz lekki w każdym takcie, 3946 losowań; `tools\out\coop\wp10b\verify_n1v.txt`); A0.1 PASS obie budowy. **Nowe źródło rozjazdu, do wpisania w §2.9, §3.8, §4.1 (poz. 20 jest błędna):** koniec kwestii mówionej z właścicielem (np. „Hm?” strażnika) zgłaszany logice przez aktualizację dźwięku w czasie rzeczywistym (`0x0048ED90` → stan SI 0x79); hak `0x005A8B70` — w co-op logika kończy kwestię od razu, jak gra z wyłączonym dźwiękiem, gracz słyszy całość (`co voice game` = oryginał). Decyzja użytkownika jak §12 poz. 14. `coop_test.cpp:275` jeszcze sam pisze `holdrand` (WP-INT) (`docs\coop\WP-10b.md`) |
| 2026-11-30 | WP-30c ✔ `9e0593b` | Q17–Q24, Q26 odpowiedziane (`docs\coop\WP-30c.md`): drużyna = bohaterowie w strefie wyjścia obozu (lokacja 227), ikona `+0x21E4` = `CAMP_ACTION(SEND)` każdego gracza, V `+0x27D0` gospodarza; kody 41 / 44 nigdy w ramce; koniec misji liczy skrypt poziomu; `[profil+0x51]` tylko wygląd; 18(0) z zaznaczenia z zastąpieniem (WP-31a / WP-60) |
| 2026-11-30 | plan, wersja 2.3 | wyniki fali 3 (WP-10a, WP-10b, WP-30c) wprowadzone; szacunek z rzeczywistego zużycia (34 % limitu tygodniowego) |
| 2026-11-30 | WP-11a ✔ `c206555` | pułapki DR0–DR3 (`coop_trap`, okna C / E / A / L), A1.2 (a)–(d), (f), (g), (j) po jednym przebiegu — zero rozjazdów; w `o_EngineTick` czytane tylko pola już zneutralizowane; `s5 cam` to nie szum ani kwestia; slot `+0x18` czyta stan taktu; `holdrand` z `coop_test` usunięty; lista rysowania, flagi ruchu i `MotionSmooth` → WP-11b, pola F → WP-31a; A0.1 PASS (`docs\coop\WP-11a.md`) |
| 2026-11-30 | WP-11b ✔ `d4fa96b` | A1.2 (a)–(g), (j) ×3 PASS (`tools\out\coop\wp11b\verify_a12.txt`); pola ulotne `+0x70/+0x71` z „skutkiem jednej klatki”, lista rysowania od nowa (etap 300), strażnik `MotionSmooth` (WP-INT `motion_smooth.*`, tylko ON); trzy testy celowane; poprawka: `0x00464230` = wykonanie ruchu w takcie, nie rysowanie; A0.1 PASS (`docs\coop\WP-11b.md`) |
| 2026-11-30 | WP-11c ✔ `279dd0a` | kamera sesji `coop_cam` (kanoniczny widok 1280 × 720, zoom 1; rozkazy kończone w takcie); nagranie N4; A1.2 (h) 10 / 10, A1.6 na N1 / N3 / N4 PASS; test celowany: bez kamery sesji rozjazd w takcie 130; kamera lokalna po wczytaniu (zoom — nie); otwarte: pierwsza klatka tła okna, pas `FullHeightView` × `UIScale`, tablica obserwatorów okna (4 — naprawione w G0: 16); A0.1 PASS (`docs\coop\WP-11c.md`) |
| 2026-11-30 | WP-12 ✔ `4095438` | bariera zapisu (`coop_barrier`), hasz pełny `total` / `core` (hak `0x005F52B0` stały); A1.3 PASS (jedyne naruszenie — próba kontrolna), A1.4 PASS (kwestia; słuch — 0 różnic); `[el+0x8E]` poza haszem; **znaleziony stan sporny** (rysowanie → takt); A0.1 PASS (`docs\coop\WP-12.md`) |
| 2026-11-30 | WP-12b ✔ `051b106` | stan sporny zneutralizowany (`coop_contest`, etap 395: `S+0x193`, prostokąty, `RHTitbits`); licznik SI kanoniczny, pięć cięć w haszu; hasz pełny równy między procesami na N1 / N3 / N4 przy 40 / 5 ms, HD, klatkach pośrednich (N3 HD poza kamerą z wczytania); `0x00410010` tylko w teście; A0.1 PASS (`docs\coop\WP-12b.md`) |
| 2026-11-30 | WP-13 ✔ `e8ff856` | `coop_sync` / `coop_saveroot`: wczytanie bez menu, fazy `Load` / `PostInit`, bramka 250, H0, kamera sesji z bajtów pliku, `SAVE_POINT` wprost, `Data\Savegame_coop`, pola profilu; haki `0x004C3740`, `0x00578D80` poza dawną §3.8; `kMaxStages` 32; A1.5 PASS, A1.2 (i) N2 ×3 PASS, N3 HD PASS, obóz F3 PASS; A0.1 PASS (`docs\coop\WP-13.md`) |
| 2026-11-30 | G0 ✔ `83659e1` | **GO** — A1.1–A1.6 na jednej budowie ON `246E9FEE…` (43 przebiegi, zero rozjazdów symulacji; A1.6 także na N2), hasz pełny między procesami N1–N4 i obóz równy; H0 = `core` + kamera z maską `S+0x184` (`Hash::DeepLoad`); słuch: każde źródło ma zasięg 0; obserwatorzy okna 16; otwarte do M2: awaria `co load` HE → SA (1 z 7), N2 bez przelotu kamery; A0.1 PASS (`docs\coop\G0.md`) |
| — | M1 | **zamknięty**; G0 zaliczone |
| 2026-11-30 | plan, wersja 2.4 | wyniki M1 i G0 (WP-11a, WP-11b, WP-11c, WP-12, WP-12b, WP-13, G0) wprowadzone; pakiety M2 poprawione, A2.6; szacunek: 44 % limitu tygodniowego |
| 2026-11-30 | WP-14 ✔ `a4f9f65` | zestaw `release\coop\SherwoodCoopKit.zip` (poza repozytorium), próba na czystej kopii: G1 PASS, pliki „partnera” po teście identyczne (`docs\coop\WP-14.md`) |
| 2026-11-30 | WP-21a ✔ `5e08196` | rdzeń lockstepu w DLL (`coop_session`), gra przeciw sobie z D = 3 równa nagraniu; postoje i nadrabianie bez klatek; zmiana D; wstrzyknięta różnica w dokładnym takcie; A0.1 PASS (`docs\coop\WP-21a.md`) |
| 2026-11-30 | WP-21b ✔ `d6e2d14` | **A2.1 PASS ×2**: dwie ukryte instancje przez TCP na 127.0.0.1, wspólny start `co load … hold`, polecenia gospodarza u klienta, hasz lekki i `core` równe w każdym takcie (2200 / 2325); postój, złe hasło, zabity klient; A0.1 PASS (`docs\coop\WP-21b.md`) |
| 2026-11-30 | G1 (laptop użytkownika) ✔ `2deaea2` | **PASS**: Intel i5-1235U (12. generacja, rdzenie P i E — oba zmierzone), Windows 11, gra w `Program Files` (tryb kopii); tabela x87 EQUAL; zestaw 6 / 6 (n1v, n3c, n2 przy 5 i 40 ms) — hasz lekki, losowania, X / R i hasz pełny `core` + `total` równe; zapisy laptopa bez zmian. **Uwaga:** `Game.exe` laptopa ma inną treść niż na PC użytkownika (ten sam rozmiar 2 899 968 B i znacznik `3E257C94`, oba przechodzą sprawdzenie GOG) — symulacji to nie zmienia, ale uzgodnienie (WP-21c) musi takie pary przyjmować; które bajty się różnią — do sprawdzenia (`tools\out\coop\wp14\compare_20261130_182518.txt`). Partner — czeka |
| 2026-11-30 | WP-21c ✔ `a00168d` | **A2.2, A2.3, A2.5 (55 / 55) PASS**; walidacja (`coop_valid`: `OnReceipt` / `OnSend` / `OnExecute`), `HELLO` protokołu 2 z tożsamością `Game.exe` po kodzie i danych (różnica tylko bitem LAA przyjęta, zmieniony bajt kodu odrzucony), językiem i zestawieniem `DATA\` (2 585 plików, 142–158 ms), odmowy 6 / 6 + 8 / 8; D z RTT (`AutoDelay`); `co lag` / `freeze` / `corrupt`; 41 / 44 u gospodarza poza ramką; `Shutdown` w `Hook_ExitProcess`; A0.1 PASS (`docs\coop\WP-21c.md`) |
| 2026-11-30 | WP-22 ✔ `9fa61ef` | **SYNC we wszystkich drogach**; **A2.4 PASS** (≥ 20 z rzędu, 0,2–0,43 s w miejscu, 0,7–1,9 s z przeładowaniem; kamera i zoom wracają; profile bez zmian) poza startem misji SA (rozjazd w takcie 516 → WP-INT-1); **A2.6: 75 zmian poziomu bez awarii**, przyczyna awarii G0 nieustalona (R20); HE: `core` różny przez bajty niezainicjowane → „tylko rdzeń” bez SYNC; hak `0x0055E160`; A0.1 PASS (`docs\coop\WP-22.md`) |
| 2026-11-30 | WP-INT-1 ✔ `26d7b5d` | **rozjazd startu SA znaleziony i usunięty**: `+0x90` / `+0x74` elementu sekwencji ze śmieciami sterty (9 z 10 konstruktorów), czytane przez szyk grupy `0x004165E0` — haki na 10 konstruktorach, SYNC startu SA 3 / 3 PASS (≥ 1 866 taktów); HE wycięte z rdzenia (PASS); pas HUD kanoniczny 80 (protokół 4, 160 ↔ 80 PASS); `OnBackdrop`; `co stat` `level= epoch= etick=`; `coop_attack` 55 / 55; A0.1 PASS (`docs\coop\WP-INT-1.md`) |
| 2026-11-30 | WP-31a ✔ `e22d2be` | widoki graczy (tłumacz, zaznaczenie, F na gracza), R1 / R3 doprecyzowane (widok niczyich); dwaj gracze na F2: **2 615 taktów, lekki i `core` równe w każdym**, zaznaczenie każdego zostaje jego, powtórka = nagranie; A2.1 PASS; blok `Tick` odtwarzany; awaria akcji uzbrojonej przez zdalnego gracza → WP-31b; A0.1 PASS (`docs\coop\WP-31a.md`) |
| 2026-12-01 | WP-31b ✔ `feee640` | akcje uzbrajane obu (rzut, akcja na dwa kliknięcia, łuk): **2 609 taktów bez awarii, lekki i `core` równe**; awaria naprawiona (typ obiektu `[E+0x4724]` w F, `AlignLive`); cztery kanały LOKALNE → SYMULACJA zamknięte (`ClickPreview`, migawka celowania, `operator new` zeruje bloki, `FramePreviews` + haki `0x004DD410` / `0x004C9DA0`); RHGame zostaje dla wszystkich (R16); **A3.3 PASS**; A0.1 PASS (`docs\coop\WP-31b.md`) |
| 2026-12-01 | WP-32 ✔ `5757109` | blokady: hak `0x00493A80`, remis rotowany, odmowy (klawisz, klik, ramka, portret), odznaczenie zwalnia, przerywnik oddaje właścicieli, tabela w `SYNC_GO` (protokół 5) i w haszu lockstepu, rozłączenie zwalnia; lekki i `core` równe w każdym przebiegu; regresje PASS; **niezrobione**: znacznik HUD (→ WP-50a), polecenia HUD i akcje „cała drużyna” (→ WP-32b); A0.1 PASS (`docs\coop\WP-32.md`) |
| 2026-12-01 | WP-LAN-1 ✔ `7d90e38` | `[Coop] AutoSession` bez harnessu, napis stanu, paczka `release\coop\SherwoodCoopLAN.zip`, instrukcja `docs\coop\TEST_LAN_PL.md`; przepływ end-to-end na 127.0.0.1, próba na sucho PASS; A0.1 PASS (`docs\coop\WP-LAN-1.md`) |
| 2026-12-01 | test LAN 1 (PC + laptop) | SYNC klienta nie ruszył: H0 „NOT taken” (archiwum haszu w `tools\`, którego laptop nie ma), PC czekał 90 s i grał sam; środkowy przycisk myszy odrzucany (`tools\out\coop\lan_test1\`) |
| 2026-12-01 | WP-LAN-2 ✔ `44cb601` | folder roboczy `<gra>\coop\` (`Coop::WorkDir` / `TestDir`), `SYNC_ABORT` / `RS_H0` / napis „SYNC NIEUDANY” zamiast ciszy (protokół 6), przyciski ⊆ 0x1FF; Zapora: profil publiczny + „Sieci publiczne”; A0.1 PASS (`docs\coop\WP-LAN-2.md`) |
| 2026-12-01 | test LAN 2 | **4 470 taktów, 0 różnic**; menu Esc / okno u jednego zatrzymywało drugiego (36 s), Alt+Tab pauzował (`lan_test2`) |
| 2026-12-01 | WP-50a ✔ `41d40cc` | znaczniki właściciela (romby, kolory, imiona, pasek HUD, podpowiedź „TRZYMA”); hasz równy w 1280 × 720 i 2560 × 1440 z lupą; A0.1 PASS (`docs\coop\WP-50a.md`) |
| 2026-12-01 | WP-40 ✔ `39d9214` | **menu Esc bez pauzy** (takty pod menu, hak `0x00512310`, puls 400, `C_SAVE_NAMED`, odmowy klienta), gra w tle po Alt+Tab, `SetCursorPos` bez fokusu; laboratorium PASS; A0.1 PASS (`docs\coop\WP-40.md`) |
| 2026-12-01 | WP-40b ✔ `1238448` | martwa mysz i klawisze po Alt+Tab (gra pomijała całą aktywację) — teraz w sesji z poziomem flaga wraca i biegnie aktywacja gry; poza sesją jak bez co-op; prawdziwy Alt+Tab [N] (`docs\coop\WP-40b.md`) |
| 2026-12-01 | test LAN 3 | obóz 3 596 taktów równo; **misja HB: rozjazd w takcie 2625 epoki 2**, 87 z 8 394 haszy różnych bez leczenia; ostrzeżenia `.data`; obraz laptopa „ucięty z prawej”; skrypt LAN po nieudanej próbie wziął DLL co-op za pliki gracza (`lan_test3`) |
| 2026-12-01 | WP-LAN-3 ✔ `67fd251` | **leczenie rozjazdu** (każdy różny takt; lekki = SYNC, rdzeń = jeden SYNC na poziom) i **zapis danych** (pierścień 256 taktów, spis bloków, `coop_lan_divdiff.ps1`) — `co corrupt core` / `seed` PASS; `.data` wyjaśnione; skrypt LAN odporny na resztki (próby PASS); znaczniki po nowemu; przyczyna HB **nieustalona** (R25); A0.1 PASS (`docs\coop\WP-LAN-3.md`) |
| 2026-12-02 | mod publiczny: HD w 2 GB ✔ `b9679ff` | gra kolegi bez flagi LAA padała po ~35 min („brak pamięci”); po poprawce soak bez flagi PASS (szczyt 1 267 MB, największy wolny blok 547 MB), z flagą PASS; A0.1 PASS na OFF; **wydanie 1.3.9 czeka na zgodę** (`docs\MEMORY_2GB.md`) |
| 2026-12-02 | WP-41 ✔ `5c8b401` | **okna dla obu**: start misji SYNC-iem przed `PostInitialize` (tekst startu u obu, takt 0 po zamknięciu u wszystkich), „CZEKAM NA: <imię> – CZYTA OKNO”, `STATUS` (protokół 7), `StoryClose`; pytania tylko u gospodarza (haki `0x005368D0`, `0x0050EA80`, `0x0050E880`), „tak” kończy misję u obu w tym samym takcie, klient czeka (etap 905); `kMaxStages` 48; `flow3` **17 / 17 PASS**; „nie” gospodarza i mapa [N]; A0.1 PASS (`docs\coop\WP-41.md`) |
| 2026-12-02 | WP-43 / WP-44 ✔ `10a1d03` | **A4.6, A4.7 PASS**: gospodarz gra dalej sam (wyjście — od razu, zerwanie — po 3 s; nowa epoka 3,4 s po zabiciu klienta), bohaterowie wolni, powrót na swoje miejsce z biletem `coop_return.bin` po restarcie procesu, klient bez gospodarza gra sam (od razu / po 15 s); gospodarz nigdy „jako administrator”, klient tylko z `AllowElevated=1`; nasłuch tylko w sesji (zmierzony); A0.4 z T4h, A2.5 55 / 55; instrukcja `docs\coop\INTERNET_PL.md`; A0.1 PASS (`docs\coop\WP-43-44.md`) |
| 2026-12-02 | WP-50 ✔ `0f6c2ce` | strona „KOOPERACJA” w F10: sesja otwarta i dołączona wyłącznie z panelu — 9 kontroli PASS, 602 takty, `-Strict` PASS; panel budowy publicznej bez zmian (OFF bajt w bajt); paczka LAN przebudowana (`winmm.dll` `8E56B3AC…`), próba na sucho PASS; A0.1 PASS (`docs\coop\WP-50.md`) |
| — | M2 | **zamknięty** (A2.1–A2.6; otwarte: przelot kamery w `PostInitialize`, „lupa” po wczytaniu) |
| — | M3 | **zamknięty poza WP-33a / WP-33b** (A3.1 w pełnej długości, A3.2, A3.4); A3.3 ✔ |
| — | M4 | **prawie zamknięty**: A4.6, A4.7, A4.8 ✔, A4.1 / A4.5 w laboratorium ✔; zostaje reszta WP-42 (A4.3 ×5) i próby na żywo (A4.2, A4.4 — Alt+Tab, „nie” gospodarza) |
| 2026-12-02 | plan, wersja 2.5 | wyniki WP-14 … WP-50, testów LAN 1–3, G1 laptopa i poprawki 2 GB wprowadzone; §3.8 (haki, etapy, pulsy) według kodu; decyzje 24–35; szacunek: ~74 % limitu tygodniowego (nowy tydzień od 2026-12-06) |
| 2026-12-02 | WP-32b ✔ `c996614` | przycisk panelu `+0x5FC` → `HUD_HERO_STATE`, akcja upuszczona na portret → `HUD_PANEL_ACTION`, klawisze całej drużyny tylko na trzymanych; protokół 8; bariera 0 naruszeń (`docs\coop\WP-32b.md`) |
| 2026-12-02 | WP-61 ✔ `b40583a` | zielona ikona obozu jako `CAMP_ACTION(SEND)` dla każdego gracza (protokół 9), V klienta bez zapisu „Sherwood”, „Nie” gospodarza = resync obozu (`docs\coop\WP-61.md`) |
| 2026-12-02 | R25 ✔ `f406325` | różnica rdzenia przy wyjściu obozu = bajty stosu w rekordzie bodźca SI (`+0x0E`, `+0x16`), nieczytane przez grę — wycięte z haszu; najpewniej też rozjazd HB (`docs\coop\R25.md`) |
| 2026-12-02 | wydanie 1.3.9 ✔ `ffd9059` | publiczny mod: tryb HD w 2 GB pamięci (`docs\MEMORY_2GB.md`); wszystko wypchnięte na GitHuba |
| 2026-12-06 | R26 ✔ `24a35db` | „postacie obok mapy” u klienta (test LAN 4) = stary obraz świata, nie rozjazd: własne wycentrowanie gracza w fazie poleceń zerowało `E+0x48D0` w bloku kamery sesji — pole poza blokiem, `co cam` z odrysowaniem, strażnik `WorldGuard` w obu budowach (spoczynek przy innej kamerze → pełne odrysowanie + wiersz w logu); para przed 4 + 7 trafień, po 0 + 0, 0 różnych haszy, SP i A0.1 bez zmian; paczka LAN „R26-stale-background” (`docs\coop\R26.md`) |
| 2026-12-06 | LAN5 ✔ + wydanie 1.4.0 | test LAN 5: R26 potwierdzony (0 `WorldGuard: hit`); jedyny rozjazd (takt 3625, sam rdzeń) = punkt SI z alarmu (`0x004235A0` wkłada wskaźnik nadawcy tam, gdzie odbiorca rodzaju 0x16 czyta x, y) — wycięty z haszu; „warstwy” ramki zaznaczania (róg z gry D taktów za kursorem w klatkach taktu) — róg pod kursorem w każdej klatce, póki przycisk wciśnięty; wiersz końca epoki liczy epokę; para d1 PASS, SP bez zmian (`docs\coop\LAN5.md`; ryzyka R25, R26). **Co-op w publicznym wydaniu 1.4.0** (budowa ON, `[Coop] Enabled=0` domyślnie, strona F10 „KOOPERACJA”, `URUCHOM_COOP.cmd`) |
| — | **dalej (2026-12-02)** | plan wykonany; zostały: test LAN użytkownika (~17:00) z najnowszą paczką, test procesora kumpla (AMD 9800X3D, `x87table`), G2 przez internet (`docs\coop\INTERNET_PL.md`), kampania we dwóch w trakcie testów, poprawki z testów; na końcu co-op w publicznym wydaniu jako opcja (decyzja użytkownika: tak). Port w skryptach — tylko gdy będzie potrzebny (F10 już pozwala). |
