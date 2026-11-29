# Audyt planu co-op (`docs\COOP_PLAN.md`) — 2026-11-29

Audyt niezależny, tylko czytanie: plan, `COOP_PROBE.md`, `RE_NOTES.md`, źródła `src\`, skrypty `tools\`, listing
`tools\out\Game.exe.asm` i sam plik `Game.exe` (tabele skoków, napisy). Nic nie było budowane, wgrywane ani
uruchamiane (gra, harness). Jedyny eksperyment: zachowanie `Remove-Item` / `robocopy` wobec dowiązania katalogu, na
atrapie w katalogu tymczasowym sesji (poza projektem). Pliki pomocnicze: `tools\out\coop_audit\` (wycinki, graf wywołań).
`COOP_PLAN.md` nie został zmieniony.

Legenda dowodów: **[K]** z listingu / pliku `Game.exe` / źródeł, sprawdzone przeze mnie; **[Z]** zmierzone (dane sondy
z `tools\out\harness\`, eksperyment na atrapie, `df`/`du`); **[N]** nie dało się rozstrzygnąć statycznie.

## 0. Wynik w skrócie

| Waga | Liczba | Identyfikatory |
|---|---|---|
| BLOCKER | 2 | B1, B2 |
| MAJOR | 11 | M1–M11 |
| MINOR | 16 | m1–m16 |

- **B1** — założenie D7 „stan lokalny (kamera) nie jest czytany w takcie” jest fałszywe w trzech sprawdzonych
  miejscach: zoom zamraża logikę w `Tick`, kamerę skryptową krokuje rysowanie i to ono kończy rozkazy sekwencji,
  a `Tick` ustala kolejność wyszukiwania dróg według prostokąta widoku. Bez „kanonicznego widoku taktu” własne kamery
  rozjeżdżają symulację; bramka G0 w obecnym kształcie tego nie wykryje.
- **B2** — izolacja laboratorium nie wynika ze ścieżki `Game.exe`: gra otwiera `Data\…`, `Campaign.bck` i folder
  języka względem **bieżącego katalogu procesu**. Instancja z lustra uruchomiona z katalogiem roboczym projektu
  pracuje na zapisach, `.bks` i `Campaign.bck` gracza.
- Plan jest poza tym rzetelny: ~40 adresów i sygnatur z §2 zgadza się z listingiem (§4 niżej), rdzeń lockstepu
  (ramki, bramka, epoki, SYNC plikiem zapisu) jest spójny, a sztuczka z `time` → `holdrand` jest poprawna.
- **Fala 0:** WP-02 i WP-30a mogą ruszyć (30a z dopisanymi pytaniami, §6). **WP-01 nie w obecnym brzmieniu** —
  najpierw B2, M1, M7 i podział pakietu (§6). Fala 1 (WP-00 ∥ WP-20) ma konflikt o `coop_proto.h` (M9).

---

## 1. BLOCKER

### B1. Kamera i zoom wchodzą do symulacji — trzy sprawdzone drogi (plan: D7, §3.2, §3.3 „klasa LOKALNE”, §4.1, §5.4)

Plan: „LOKALNE (kamera, zoom…) — nigdy nie czytane w takcie”, „kamera nie wchodzi do symulacji [Z]”, „skryptowe ruchy
kamery dzieją się w takcie u wszystkich”, zoom (kat. 0 kody 5/6) wykonywany od razu i nie wysyłany.

**(a) Animacja zoomu zamraża logikę.** [K] `RHEngine::Tick`, `0x004C7248..0x004C7277`: licznik `[E+0x4A94]` rośnie,
po czym `[E+0x4790]==1` albo `[E+0x4791]==1` (albo `[E+0xD0]==1`) → skok do `0x004C7C59` → `xor eax,eax; ret` — reszta
taktu (drogi, elementy, sekwencje) się nie wykonuje. Flagi ustawiają wyłącznie funkcje zoomu `0x004DBE40`
(`0x004DBEA8`: `[E+0x4790]=1`) i `0x004DBDB0` (`0x004DBE17`: `[E+0x4791]=1`), wołane z gałęzi kat. 0 kod 5/6 słuchacza
(`0x004DCAF9`, `0x004DCB07`); kasuje je **rysowanie** — `RHEngine::Update` `0x004C91DD`, `0x004C925A`. Mod omija tę
animację tylko wtedy, gdy działa „lupa” (`Width >= 2048 && HDView && Renderer==1 &&
Presenter==0` (`src\view_zoom.cpp:692`), i `SmoothZoom=1`); w każdej innej konfiguracji (INI luster 1280×720, partner
poniżej 2048 px, `SmoothZoom=0`) `Hook_ZoomIn/Out` woła oryginał (`view_zoom.cpp:230–244`), a bez instalacji haków
oryginał działa wprost.
Skutek: gracz kręci kółkiem → jego instancja przez czas animacji nie liczy świata w kolejnych wywołaniach `Tick`
(licznik taktów i hasz idą dalej), druga instancja liczy. Ile wywołań trwa animacja: [N], do pomiaru.

**(b) Kamerę skryptową krokuje rysowanie i to ono kończy rozkaz sekwencji.** [K] `0x004CDFC0` (podążanie za
elementem `[E+0xD8]` przy `[E+0x4719]`, dojazd do celu, zoom do `[E+0x4764]`) ma jedno wywołanie — `0x004C83F7`,
pierwsza rzecz w `RHEngine::Update` (rysowanie). Gdy kamera dotrze, woła `order->vtbl[3](0, 1)` na czekającym rozkazie
`[E+0x45AC]` (`0x004CE7B1..0x004CE7CD`, `0x004CEBF0..0x004CEC02`) — to samo „rozkaz wykonany”, które wykonawca rozkazów
silnika `0x004CA410` woła od razu dla rozkazów natychmiastowych. Rozkaz kamery trafia do `[E+0x45AC]` w `0x004CA612` /
`0x004CA7FE` (logika, w takcie). Sekwencja skryptu rusza więc dalej po tylu **klatkach**, ile zajął dojazd, a ten zależy
od viewportu, zoomu i ograniczenia kamery do mapy. W co-op liczba `RenderFrame` na takt nie jest stała (takt pominięty
przez bramkę też rysuje — §3.4 planu; tło okna `RenderFrame(0,0)`), a geometria jest u każdego inna. Start prawie każdej
misji ma przelot kamery i odprawę (czyli postój bramki). Ta sama funkcja z rysowania zeruje też pola z pliku zapisu:
śledzony element i flagę `[E+0xD8]`, `[E+0x4719]`, gdy element przestał się nadawać (`0x004CE051..0x004CE057`).

**(c) Kolejność wyszukiwania dróg zależy od widoku.** [K] `Tick` `0x004C7479..0x004C74E7` składa prostokąt: lewy górny
róg = kamera `E+0x4738`, prawy dolny = kamera + (viewport `E+0x4728` − (0, 80)) / zoom `E+0x475C`; `0x004C755D` →
`0x004D23D0` → trzeci argument `0x005532A0`. Tam (`0x00553354..0x00553391`, bliźniaczo `0x0055350C..0x00553549`) każde
czekające zlecenie dostaje klasę `[req+0x2D]` = 2, gdy jego punkt `req+8` leży w prostokącie (`0x00608400`), inaczej 3;
kolejka jest sortowana po klasie (`0x005533B3..0x00553481`) i zlecana jest głowa (`0x00553493..0x005534AF`; priorytet
wątku `0x00552D50`). Jedno zlecenie na takt → przy dwóch i więcej czekających o tym, kto dostanie drogę w którym
takcie, decyduje lokalna kamera, rozdzielczość i zoom. To samo dotyczy pomysłu z §4.1 poz. 23 — synchronizacja wątku
ustala *kiedy*, nie *w jakiej kolejności*.

Uwaga do danych sondy [Z]: w serii `s5 cam` pierwsza różnica to rozkaz z `0x00472F7F` zamiast `0x00468109` w takcie 679
(`coop_s5_cam_orders.txt` kontra `coop_s5_p1_orders.txt`), a nie zlecenie drogi — (c) jest znaleziskiem z kodu, nie
wyjaśnieniem tamtego rozjazdu. Scenariusz sondy (jeden bohater, środek misji, bez zoomu i bez przelotu kamery) żadnej
z trzech dróg nie ćwiczył.

**Zmiana w planie**
1. Do §3.2 dopisać czwarty rodzaj stanu: **WIDOK TAKTU** — kanoniczne wartości pól, które `Tick` czyta, ustawiane
   na wejściu `o_EngineTick` i zdejmowane po nim. Na początek: `[E+0x4790]`, `[E+0x4791]` = 0 na czas taktu (świat nie
   staje przy zoomie — świadome odstępstwo od oryginału); prostokąt przekazywany do `0x005532A0` nieważny (`+0x10 = 0`
   → `0x00608400` zwraca 0 → wszystkie zlecenia klasy 3, kolejność zgłoszeń) — w haku, który plan i tak tam zakłada.
2. Nowy pakiet przed G0 (np. **WP-11c „kamera sesji”**): rozkazy kamery w co-op nie mogą kończyć się z rysowania.
   Najprostsza wersja: hak `0x004CDFC0` chowa `[E+0x45AC]` na czas wywołań z rysowania, a rozkaz kamery kończy się
   w takcie od razu — tak jak robi to gałąź `[E+0xD1]==1` w `0x004CA61D..0x004CA69B` (kamera lokalna może dojechać
   wizualnie sama). Wersja pełna (krok kamery sesji raz na takt, na kanonicznym viewporcie) — później, jeśli tempo
   przerywników okaże się ważne. Decyzja użytkownika: §7 pkt 5.
3. Kody 5/6 zostają LOKALNE, ale §3.3 ma to mówić razem z pkt 1 (inaczej są sprzeczne z `Tick`).
4. WP-11a dostaje narzędzie zamiast samego porównywania haszy: w trybie testowym pułapki sprzętowe (DR0–DR3, procedura
   wektorowa) na odczyt `E+0x4728`, `+0x4738`, `+0x475C`, `+0x4790/1`, `+0x48C0` i bajtów tłumacza w czasie
   `o_EngineTick`, z listą adresów czytających. Kryterium: lista pusta poza miejscami zneutralizowanymi.
5. G0 rozszerzyć (M8) — bez tego bramka przejdzie na F1 i problem wróci w M4 albo dopiero w G2.

### B2. Lustro nie izoluje danych: ścieżki gry są względne wobec bieżącego katalogu (plan: §2.5, §6.1, D12, §9 pkt 2)

Plan: „log, kanał poleceń i **katalog zapisów** są wyznaczane od katalogu `Game.exe`”; `coop_lab.ps1` uruchamia
instancje przez `Start-Process` ze zmiennymi środowiska — o katalogu roboczym ani słowa.

[K] Od katalogu EXE liczy wyłącznie kod moda (`GetModuleFileNameA`: log, INI, kanał, `hd\`). Gra:
- `"Data\Savegame"` (`0x006A7298`) idzie wprost do `0x005F6400` (istnieje?) i `0x005F5D30` (utwórz) w `WinMain`
  (`0x0040A749`, `0x0040A79D`) i do globalnego napisu `0x006C05E0`; `Data\RobinHood.bks` tak samo (w logu moda widać
  ścieżkę względną);
- `Campaign.bck` (`0x006ABD74`) — bez katalogu: zapisywany na starcie każdego `Run` (`0x0050F896` → `0x00457560`),
  czytany przy każdym zapisie gry (`0x00511474` → `0x004576F0`, kopia do pliku zapisu);
- folder języka (`1045\`) szukany przez sprawdzanie, który katalog o nazwie z tabeli (`0x006A6DAC` „1031” …
  `0x006A6D64` „1045” …) istnieje (`0x004092F4..0x004093A1`, test `0x005F6400` na samej nazwie), gdy w rejestrze nie
  ma wartości `Language` (u gracza nie ma — sprawdzone `reg query`);
- gra nie ustawia katalogu bieżącego na starcie: trzy użycia `SetCurrentDirectoryA` (`0x004E3548`, `0x0050F587`,
  `0x00528195`) to pary „zapamiętaj / przywróć”; mod nie woła jej wcale.
`tools\gamectl.ps1:107` dlatego podaje `-WorkingDirectory $root`. `Start-Process` bez tego parametru dziedziczy katalog
sesji PowerShell — przy zwyczaju `powershell -File tools\…` z katalogu projektu jest to **folder gry gracza**.

Skutek planu wykonanego dosłownie: instancja z `coopmirror\A` pisze log i kanał do lustra (wygląda na odizolowaną),
a czyta i nadpisuje `DATA\Savegame` gracza (`Restart*` przy każdym starcie misji, „Continue” przy każdym wczytaniu —
`0x0050F1A0`, `Profiles`), jego `Campaign.bck` i blokuje jego `.bks` (druga instancja pada po 2 s).

**Zmiana w planie**
1. §2.5 poprawić: katalog zapisów, `.bks`, `Campaign.bck`, folder języka = bieżący katalog procesu.
2. §6.1 / WP-01: `Start-Process -WorkingDirectory <lustro>` obowiązkowo; w DLL, gdy ustawione `SHERWOODFIX_LAB`:
   na starcie porównanie `GetCurrentDirectory` z katalogiem EXE, przy różnicy wpis do logu i `TerminateProcess`
   (trzecia drobna zmiana „pod testy”, obok tytułu okna i zdarzeń).
3. A0.2: dopisać sprawdzenie uchwytów / ścieżek z logu moda (hak `CreateFileA` w `diag.cpp` zna pełne ścieżki) oraz
   skróty przed / po dla `DATA\Savegame`, `Campaign.bck`, `SherwoodFix.ini`, `SherwoodFix.log` gracza.
4. Lista zawartości lustra: dodać `1045\` (244 MB [Z]: `Cinematics`, `Sounds`, `Text\Dialogues`, `Interface`) —
   bez niego instancja nie ma tekstów ani mowy; lustro to ~1,0 GB, nie 0,8.
5. Sprawdzone, nieszkodliwe: zestaw dla partnera i sesja G2 nadpisują `Campaign.bck` w jego folderze gry, ale plik jest
   pisany od nowa na starcie każdego `Run`, a czytany tylko przy zapisie (jedyne wywołania `0x00457560`, `0x004576F0`).
   Wpis `HKLM\…\Robin Hood 1.0\Path` = bieżący katalog (`0x0040A0D0`) — instancja bez uprawnień go nie zmienia.

---

## 2. MAJOR

### M1. Nazwane zdarzenia są trzy, nie jedno (plan: §0, §2.11, §6.1, §8.1, dodatek C)
Plan: `"Wake up"` to „jedyne `CreateEventA` gry”. [K] Slot IAT `0x006771F8` ma dwa odwołania: `0x0061E510` (SBEvent)
i `0x005F0A48` w wątku wejścia `0x005F09E0`, który tworzy **`CreateEventA(0,0,0,"Mouse Event")`** (`0x005F0A8A` →
`[0x006C1330]`, napis `0x006B9D5C`) i **`"Keyboard Event"`** (`0x005F0A99` → `[0x006C1334]`, `0x006B9D4C`) —
samokasujące zdarzenia powiadomień DirectInput, na które wątek czeka w `0x005F0B0F`. Instancja testowa czeka na nich
z limitem 4 ms (`src\input_fix.cpp:268–273`), więc „zjada” sygnały przeznaczone dla innego procesu; sygnał klawiatury
zjedzony graczowi = klawisz zadziała dopiero przy następnym zdarzeniu. Dotyczy luster między sobą, gry gracza
uruchomionej przy żywych lustrach i — już dziś — testów w tle obok gry gracza.
**Zmiana:** hak IAT podmienia nazwę na `NULL` dla **każdego** wywołania (nie „zamiast Wake up”), instalowany w
`DllMain` przed `WinMain` (wątek wejścia startuje w `0x005F146F`). Poprawić §2.11 i tabelę §8.1. A0.2: w `stat` trzy
uchwyty bez nazwy. [N] czy `CreateEventA` na istniejącym zdarzeniu procesu z uprawnieniami administratora powiedzie
się z procesu bez uprawnień (żąda `EVENT_ALL_ACCESS`) — po zmianie bez znaczenia.

### M2. Logika sama wysyła zdarzenia przez tłumacza w takcie; „widok gracza” tego nie obejmuje (plan: §3.2, §3.3, D8, D9, §5.3)
Plan: WIDOK(p) „zmieniany wyłącznie przez wykonanie zdarzeń gracza p”; filtr `0x004C7F50` poza fazą poleceń działa
„dla gracza lokalnego”. [K] W `Tick` i w kodzie postaci powstają zdarzenia kat. 2 i 0 wysyłane do `0x005460C0`:
kod 18 (odznacz: `Tick` `0x004C7926..0x004C7945`; logika walki `0x0047452C..0x00474541`), 40 (`Tick` `0x004C743F..0x004C744E`),
22 (bieżący przedmiot: `0x004744F8..0x0047450D`), 6 (`0x0049111D..0x00491132`), z wykonawcy rozkazów `0x004CA410`:
kat. 0 kody 28/29 i 46 (`0x004CA45F`, `0x004CA4A1`, `0x004CA82D`), kat. 2 kody 26/27 i 11/12 (`0x004CA4F3`,
`0x004CA52F`, `0x004CA599`). Dalsze miejsca tworzenia w kodzie postaci (kody 20, 23, 32/33, kat. 0 33/34 — np.
`0x00493C60`, `0x00475D7A`, `0x0049706D`, `0x004971E0`) — do potwierdzenia w WP-30a; kody 1, 3, 10, 35, 36 z
`0x0048F6D1..0x0048FC8B` to obiekty zdarzeń przygotowane dla przycisków HUD, nie wysyłka.
Tłumacz przed rozesłaniem i po nim czyta i zapisuje **żywe** bajty: kod 6 jest porzucany albo nie według `[tr+0x20]`
(`0x00546171..0x00546180`), 12 i 21 pytają „czy zaznaczona jest dokładnie jedna postać” (`0x00546784`, `0x0054619C`),
28/29 ustawiają blokadę wskaźnika `[tr+0x23]`, 46 zeruje część pól `+0x14..+0x1F` (`0x00547560`), po rozesłaniu kodów 13–18
idą zdarzenia następcze i zerowanie `[tr+0xA8]` (`0x00546C94..0x00546DE5`). Uchwyt silnika kodu 22 czyta `[tr+0x20]`
(`0x004DCFFA..0x004DD003`) i przestawia `E+0x471A..0x4724` (uzbrojona akcja — pola z pliku zapisu,
`0x004C4CB3..0x004C4CCE`). W takcie żywy tłumacz należy do gracza lokalnego, a „dokładnie jedna zaznaczona” liczy sumę.
Skutek: (1) wynik zdarzeń logiki zależy od lokalnego stanu wejścia (klawisz modyfikatora, tryb kursora) → rozjazd pól
zapisywanych; (2) zdarzenia o cudzym bohaterze przestawiają mój kursor i uzbrojoną akcję; (3) reguła filtra własności
„poza fazą poleceń — gracz lokalny” obejmuje też wywołania, które nie są wejściem gracza: przy budowie poziomu gra
sama zaznacza postać przez tłumacza (kod 13 z `0x004C18EB` → gałąź `0x00546540`). Tu skutek znika (zaznaczenie
nadpisuje wczytany plik), ale każde takie wywołanie w takcie dałoby wynik zależny od maszyny.
**Zmiana:** w §3.2 określić konteksty haków: *faza poleceń gracza p* (widok p, filtr p), *takt* oraz *wczytywanie*
(kanoniczne bajty tłumacza i pola F — neutralne; filtr wyłączony; zaznaczenie = suma), *żywe wejście* (gracz lokalny). Dopisać
regułę, co z bajtów tłumacza zmienionych przez takt przechodzi do żywego tłumacza (blokada `+0x23`, zerowanie 46 —
u wszystkich; zmiany dotyczące postaci — tylko u właściciela). WP-30a: pytanie Q14 (§6). WP-31a nie zaczynać bez tej
decyzji; A3.1 uzupełnić o łuk / sakiewkę / zmianę przedmiotu u obu graczy naraz i hasz pełny.

### M3. Kontekst polecenia nie powstaje „sam” — nadawca nie wykonuje zdarzenia (plan: §3.3, dodatek B `CmdEvent`)
Sonda zbierała kontekst **w trakcie żywego wykonania** (wynik `ScreenToWorld`, wyniki `0x00547600`), bo nagrywając
wykonywała zdarzenie (`src\coop_probe.cpp:737–756`). W planie nadawca tylko przechwytuje; uchwyt biegnie D taktów
później. „Wyniki rozpoznania gestu” nie istnieją więc w chwili nadania, a ślad gestu (`tr+0x5C`, lista na stercie;
`tr+0x2C`) nie leży w kopiowanych zakresach `+0x14..+0x2B`, `+0x84..+0xAB` i do czasu wykonania zmieni się (tłumacz
dopisuje punkty przy każdym ruchu, `0x00546A68`).
**Zmiana:** §3.3 ma powiedzieć, jak nadawca liczy każdy element kontekstu bez wykonania: pozycja świata — własne
wywołanie haka `ScreenToWorld`; cel pod kursorem — odczyt stanu najechania; gest — albo jawne wywołanie
`0x00547600` przy nadaniu dla każdej zaznaczonej postaci z bronią (argumenty do ustalenia w WP-30a Q1), albo punkty
śladu w poleceniu (do 350 punktów; wtedy `CmdEvent` o zmiennej długości i limit ramki z m10). Kryterium A1.1 musi
zawierać dwa gesty miecza przez moduł co-op, nie przez sondę.

### M4. Okno otwarte w środku wykonywania polecenia (plan: §3.3, §5.5)
[Z] Seria s2 sondy: okno modalne otworzyło się wewnątrz obsługi zdarzenia (puszczenie przycisku po geście);
RE_NOTES: „w co-op to osobny przypadek”. Plan go nie rozpisuje. W fazie poleceń pętla okna `0x0053C390` ruszy z
**wczytanym widokiem obcego gracza** (zaznaczenie, bajty tłumacza, kamera z polecenia) — tło okna to
`RenderFrame(0,0)`, wejście idzie do okna, a wynik okna z wyborem policzy każda maszyna sama.
**Zmiana:** `Coop::OnDialog(entering)` w fazie poleceń przywraca stan lokalny przed pętlą i wczytuje widok p po niej;
wynik okna otwartego przez polecenie gracza p pochodzi od **gracza p** (nie „od gospodarza”) — `MODAL_RESULT` z numerem
polecenia. WP-30a/b: lista uchwytów słuchacza, które wołają `0x0053BB80` / `0x00545670` (Q15). Kryterium w A3.2.

### M5. Plik zapisu niesie kamerę i zoom gospodarza (plan: §3.5, §5.4, §5.9)
[K] `RHEngine::Serialize` zapisuje `E+0x4738` (kamera, `0x004C473F`), `+0x475C` (zoom, `0x004C4785`), `+0x4748`,
`+0x4758`, `+0x4760`, `+0x4764`, `+0x4780`, flagę podążania `+0x4719` (`0x004C4BBC`), licznik taktów `+0x4A94`
(`0x004C49B3`). Każdy SYNC — także automatyczny resync w środku gry — przenosi więc kamerę klienta tam, gdzie patrzy
gospodarz, i ustawia jego zoom (z rozdzielczości 2560 i „lupy” na maszynę 1280 albo odwrotnie; `CanZoomOut`
`0x004C7CF0` zależy od viewportu).
**Zmiana:** §3.5 krok 6: przy wczytaniu w miejscu — zapamiętać i przywrócić lokalną kamerę, zoom i stan `ViewZoom`
(`g_zTarget`), przy nowym poziomie — ustawienia lokalne (`ViewZoom::PrepareLevel`). Kryterium A2.4 / A4.3: po resync
kamera instancji w tym samym miejscu (± ograniczenie do mapy), zrzut `-ShotOut` bez pasów.

### M6. Sieć: powierzchnia ataku i zabezpieczenia poniżej potrzeb (plan: §3.6, §5.1, dodatki B, C, R17)
- [K] Gra GOG działa jako administrator (`RUNASADMIN`; mod to loguje, `dllmain.cpp:324–338`). DLL w takim procesie
  nasłuchuje „od startu”, hasło jest opcjonalne, adresu nasłuchu nie da się wskazać.
- Plan widzi ryzyko tylko w pliku zapisu. Tymczasem **strumień `INPUT`** podaje zdalne wartości kodowi z 2002 r.:
  uchwyt kodu 22 przekazuje `param & 0xFFFF` do `0x0049D680(pc, idx)` (`0x004DD032..0x004DD03E`), która wpisuje go
  jako bieżący przedmiot `[pc+0x500]` (`0x0049D6AB`) bez kontroli zakresu w tym miejscu; ten sam styl widać w
  tłumaczu — `[[pc+0x5FC] + param*4 + 0x48]` prosto z parametru zdarzenia (`0x005461C7..0x005461D0`). Do tego bajty
  `trA/trB` kopiowane do żywego obiektu i `świat[2]` jako dowolne liczby (NaN). „Pola wskaźnikowe wyzerowane” to
  obietnica nadawcy, nie kontrola odbiorcy.
- Laboratorium: nasłuch na `0.0.0.0` w ukrytej instancji (i w programach `tools\cooptest\net`) wywoła okno Zapory
  Windows na ekranie gracza.
**Zmiana:** (1) sekret sesji obowiązkowy poza pętlą zwrotną, sprawdzany w `HELLO` zanim cokolwiek innego zostanie
sparsowane; jedno połączenie na miejsce gracza, nasłuch zamykany po zapełnieniu sesji; klucz `Bind=` w `[Coop]`,
w laboratorium i testach bez gry zawsze `127.0.0.1`. (2) Odbiorca **buduje** zdarzenie od zera (vtable według
kategorii: `0x00679B64/68/6C`), z drutu bierze tylko pola skalarne po tabeli dozwolonych (kat., kod) z zakresami
parametru, id rozwiązane do istniejącego elementu właściwego typu, liczby skończone i w granicach mapy; ta sama
walidacja u nadawcy — odrzut tylko u odbiorcy byłby rozjazdem, więc niezgodność = zerwanie sesji. (3) `gracz` z ramki
ignorowany — liczy się połączenie. (4) Nagłówek zapisu sprawdzany przed oddaniem grze (`GSHR`, wersja `0x30`, znany
id poziomu, rozmiar); `0x0056EA70` sama przepuszcza zły nagłówek przy wersji ≠ `0x30`. (5) Do decyzji użytkownika:
sesje co-op bez uprawnień administratora (§7 pkt 2).

### M7. `hd\` przez dowiązanie w lustrze + odświeżanie `robocopy` = ryzyko skasowania `hd\` gracza (plan: §6.1)
[Z] Na atrapie (PowerShell 5.1.26100): `robocopy <źródło> <lustro> /MIR` przy dowiązaniu `lustro\hd → cel` usunęło
dowiązanie **i wszystkie pliki celu**; z `/XD hd` — nie; `Remove-Item -Recurse -Force` na folderze z dowiązaniem celu
nie ruszyło. U gracza `hd\` to 23 GB wyników wielogodzinnego generowania.
**Zmiana:** żadnych dowiązań do `hd\` w katalogach, które skrypt odświeża. Zamiast tego czwarta zmiana testowa w DLL:
`SHERWOODFIX_HDROOT` (tylko `SHERWOODFIX_TEST=1`) wskazuje folder `hd\` projektu do odczytu (`DDM::HD` liczy ścieżkę od
EXE — `ddm_hd.cpp:156`; kolektory `hd\work` wyłączone, gdy zmienna jest ustawiona). `coop_lab.ps1 -Setup` kopiuje
`DATA\` i `1045\` osobnymi wywołaniami z jawną listą, bez `/MIR` / `/PURGE` na korzeniu lustra.

### M8. Bramka G0 nie ćwiczy tego, co pęka (plan: §7 M1, §6.1 zestawy)
A1.1–A1.5 biegną na F1 (środek misji w Lincoln, jeden bohater). Nie ma w nich: animacji zoomu, przelotu kamery
i odprawy ze startu misji, postoju bramki w trakcie skryptu kamery, kilku bohaterów idących naraz przy kamerach
w różnych miejscach, różnych viewportów przy czekających zleceniach drogi. G0 przejdzie, a B1 wyjdzie w M4 (start
misji z obozu) albo w G2.
**Zmiana:** do A1.2 dopisać warianty: (h) zoom w tę i z powrotem co ~200 taktów — natywna animacja (1280×720) i lupa
(2560, HD); (i) nagranie od samego startu misji (wczytanie pliku `Restart`, odprawa, przelot kamery) z losowymi
postojami 0,5–5 s wstrzykiwanymi między takty; (j) F2 z trzema bohaterami wysyłanymi jednocześnie w różne strony,
kamera powtórki w innym rogu mapy i w innej rozdzielczości. F2 jest więc potrzebny w M1, nie dopiero w M3.
Do A0.1 dopisać dowód „co-op wyłączony = bez zmian”: nagranie sondy na DLL 1.3.8 i powtórka na nowym DLL z
`Enabled=0` — hasz i ciąg losowań równe przez ≥ 1 500 taktów.

### M9. Pakiety: konflikt w fali 1, brak właściciela haków, WP-01 za duży (plan: §8.1–§8.3)
- **Fala 1:** WP-00 (tor G) dopisuje `coop_net.cpp` do źródeł DLL, a ten włącza `coop_proto.h`, który w tym samym
  czasie zmienia WP-20 (tor K). Reguła „pliku trwającego pakietu K nie ma na liście źródeł DLL” nie obejmuje nagłówków.
  Zmiana: `coop_proto_net.h` (ramkowanie, zamrożony po WP-02) i `coop_proto_lockstep.h` (WP-20), albo WP-00 dołącza
  `coop_net.cpp` dopiero po WP-20.
- **Haki bez właściciela:** w haku `Tick` kod mają mieć `coop_det`, `coop_lockstep`, `coop_cmd`, `coop_view`,
  `coop_hash`, `coop_barrier`, `coop_flow`; w haku słuchacza — `coop_cmd` i nagrywanie z WP-10 (`coop_test`), choć
  `coop_cmd.*` należy do WP-21a, a „jeden adres — jeden hak”. Zmiana: tabela „adres haka → plik → pakiet” w §3.7
  i jeden plik potoku taktu (np. `coop_tick.cpp`, właściciel WP-00, potem WP-INT) wołający moduły w kolejności z §3.3;
  rdzeń przechwytywania / wykonania zdarzenia powstaje w WP-10 jako `coop_cmd.*`, WP-21a go rozszerza.
- **WP-01** zawiera: drugi katalog budowy, zmiany w DLL, lustra, `coop_lab.ps1` z nadzorem, `hctl -Root`,
  `coop_compare.py`, trzy zestawy stanu (F2 wymaga przejścia obozu w ukrytej instancji — według notatek projektu
  żmudne), siedem pomiarów A0.2. To dwa pakiety: **01a** (budowa, zmiany w DLL, lustra, start/stop, `-Smoke`, F1, A0.2
  bez wzajemnego wpływu) i **01b** (F2, F3, werdykt, próba wzajemnego wpływu, pierwszeństwo gracza).
- WP-21b (uzgodnienie + strumień poleceń + `co lag` / `co freeze` + trzy kryteria) i WP-33 (testy „do skutku”)
  też nie zmieszczą się w jednej sesji; rozbić albo z góry liczyć jako 2–3.

### M10. Bezpieczeństwo gry jednoosobowej tylko na fladze czasu wykonania (plan: D2, §3.7, §9 pkt 6, §12 pkt 8)
WP-00 zmienia 12 plików wspólnych (`timing.cpp`, `window_manager.cpp`, `ui_scale.cpp`…), a każde następne publiczne
wydanie moda z tego drzewa niosłoby kod sieciowy (nasłuch, przesył plików) w proxy `winmm.dll` — wyłączony, ale
obecny: ryzyko fałszywych alarmów antywirusa i każdego błędu w rusztowaniu u wszystkich graczy.
**Zmiana:** opcja CMake `SHERWOODFIX_COOP` (domyślnie OFF; ON w budowie toru G i paczce testowej): bez niej `Coop::*`
to puste funkcje `inline`, `src\coop\*` i `ws2_32` nie wchodzą do DLL. Wydania publiczne do decyzji z §12 pkt 8
budowane z OFF; A0.1 sprawdza obie budowy. Decyzja użytkownika potrzebna przed WP-00, nie „po G2”.

### M11. Uzgodnienie i lustra pomijają folder języka (plan: §4.5, §6.1, §6.5)
[K/Z] Mowa, teksty dialogów i przerywniki leżą w `1045\Data\` (244 MB), poza `DATA\`; wybór folderu — B2.
Zestawienie z §4.5 obejmuje tylko `DATA\`, więc inna wersja językowa partnera (inne długości kwestii → R5) przejdzie
uzgodnienie. **Zmiana:** zestawienie obejmuje `<język>\Data\**` (rozmiary; `Text\**` z haszem) i sam identyfikator
języka; lustra — patrz B2 pkt 4.

---

## 3. MINOR

- **m1 (§3.4, dodatek B)** Licznik zdarzeń w ramce to `u8`, a zdarzenie ruchu wskaźnika powstaje raz na przebieg
  pętli (`0x0050FB33`); przy postoju bramki z `RetrySoon` (przebieg na odświeżenie) w jednej otwartej ramce zbierze
  się ich setki. [Z] W nagraniach sondy: zwykle 1 zdarzenie na takt, w seriach kliknięć do 12–14. Gałąź ruchu
  (kat. 1 podtyp 1) w silniku tylko przelicza strefę (§2.6 planu) → klasa LOKALNE, nie wysyłać; dla reszty limit
  i reguła przepełnienia (odrzut u nadawcy, wpis w logu).
- **m2 (§3.3)** Odraczany jest tylko słuchacz silnika; RHGame dostaje zdarzenie przy nadaniu, a zdarzenia następcze
  tłumacza (`0x00546C5F..0x00546F35`: kody 7, 22, kat. 0 33, 46) idą od razu — przed wykonaniem zdarzenia, którego
  dotyczą. Opisać: albo odraczać całe rozesłanie (oba słuchacze, w kolejności wektora `[tr+8]`), albo lista kodów,
  które RHGame ma dostać dopiero przy wykonaniu.
- **m3 (§4.1 poz. 3, 23)** Zapis zatrzymuje i uruchamia od nowa wątek drogi (`0x0055AA60`: `0x0055AABF` →
  `0x00554750`, `0x0055AED5` → `0x005546E0`); start z niepustą kolejką zleca zadanie poza hakiem `0x005532A0`.
  A1.5: zapis u gospodarza w chwili, gdy zlecenie drogi jest w toku / odebrane-nieodebrane.
- **m4 (§5.5, Q8)** Odpowiedź na [N]: `[tr+0x18]` przełącza tłumacz na kat. 0 kod 21 (`0x00546B69..0x00546B71`),
  kod pochodzi z obsługi klawiszy `0x00517B33` (klawisz z pola `+0x18E` obiektu klawiszy, za tablicą `+0x14C` — nie
  ma go na ekranie opcji). W co-op: zablokować albo polecenie sesji. `[pGame+0x29A8]` wygląda na okno komunikatu
  tworzone z `Tick` (`0x004C6FE1..0x004C700D` → `0x0050EA80`, zapis `0x0050EAE7`), nie modalne — pauzuje takt, dopóki
  gracz go nie zamknie; pasuje do modelu „każdy zamyka swoje”, dopisać do listy okien w WP-30b.
- **m5 (§3.5)** Każdy SYNC u gospodarza: napis „gra zapisana / wczytana” na ekranie (`0x005116B4..0x005116E3`, plik
  nie jest ani `Restart`, ani `Sherwood`) i kopia `CoopSync` na jego „Continue” + zapis `Profiles` (`0x0050F1A0`).
  Natywne wczytanie robi to samo, ale resync robi to co kilka minut — powiedzieć użytkownikowi przy decyzji 5.
  U klienta brak `CoopSync_t` (obrazek) — kopia na „Continue” bez miniatury; przesłać albo pominąć świadomie.
- **m6 (§2.2, §3.5)** `RHSaveGame` bierze `std::string` / `std::wstring` VC6 (licznik odwołań w bajcie przed buforem;
  konstruktor dzieli bufor — `0x0056E2EC`, `0x0056E3B1..0x0056E3DD`). Argumenty budować funkcjami gry (`0x004021C0`
  przypisanie z bufora — tak robi `WinMain`) i alokatorem gry; wpisać do WP-13.
- **m7 (§5.5 tabela)** Zapis z menu pauzy wykonuje się wewnątrz `0x00512310` (`0x005124B3`), więc „sprawdzenie wyniku
  po powrocie” nie zablokuje go u klienta. Punkt blokady: hak `0x00511340` w trybie zapisu.
- **m8 (§3.5 krok 5, §4.1 poz. 4)** H0 liczyć haszem pełnym (lekki nie widzi AI, sekwencji, skryptów). Zapora RNG
  ma trzy fazy wspólne, nie dwie: polecenia, takt i **wczytywanie** (inaczej losowania z `0x0047EF70` po
  `0x004C5C9F` pójdą generatorem lokalnym).
- **m9 (§6.1)** Hak `SetWindowTextA` to nowy kod — w `window_manager.cpp` jest tylko hak `CreateWindowExA`
  (okno powstaje z innym tytułem, właściwy ustawia `0x005E3F58`). Nadzór „gracz ma pierwszeństwo” przenieść do DLL
  (wątek strażnika instancji laboratorium co 2 s szuka widocznego okna innego `Game.exe` i kończy własny proces):
  skrypt-nadzorca nie przeżyje limitu czasu wywołania narzędzia ani zabicia powłoki. Atrapa okna do tej próby —
  poza ekranem, gdy gracz jest przy komputerze.
- **m10 (dodatek B)** Ramka `u16` (65 535 B): `SYNC_DATA` w kawałkach, limit zdarzeń × rozmiar ≤ ramka; okno numerów
  ramek (odrzut ramek dalej niż N przed bieżącym taktem — inaczej bufor rośnie bez granic); dla > 2 graczy zapisać
  topologię (gwiazda przez gospodarza).
- **m11 (§3.4, §9 pkt 11)** Tryb przyspieszony a zablokowany ekran: prezentacja ukrytego okna bywa dławiona do
  ~4 kl./s, a każdy przebieg pętli prezentuje raz → 10 000 taktów trwa 40 min. `VSync=0` może nie wystarczyć [N].
  Dodać przełącznik laboratorium „bez Present” (rysowanie zostaje — ono jest przedmiotem testu) i próg taktów/s,
  poniżej którego wynik to „odłożony”, nie FAIL. `[E+0xD1]` (natywny tryb bez prezentacji i bez ogranicznika,
  `0x005100E5`, `0x005106C1`) zmienia też zachowanie rozkazów (`0x004CA61D`, `0x004CA809`) — nie używać.
- **m12 (§7 A4.4, §8.2)** `gamectl.ps1` nie ma `-Root` i działa na „jakimkolwiek `Game.exe` z oknem”; próba Alt+Tab
  na instancji z lustra wymaga jego rozszerzenia — dopisać plik do WP-40 (albo WP-01b).
- **m13 (§7 A1.1)** Scenariusz `coop_run.ps1` ma współrzędne dla 2560×1440 i punktu „Kontynuuj” z 2026-11-19; INI
  luster to 1280×720. Przeliczyć albo nagrywać N1 w konfiguracji gracza (wtedy potrzebne M7).
- **m14 (§5.6)** Po przywróceniu flagi aktywności mod ponawia `Acquire` co 100 ms (`input_fix.cpp`); potwierdzić
  w A4.4, że bez fokusu klawisze wpisywane w innym oknie nie trafiają do gry (tryb współpracy urządzeń DirectInput: [N]).
- **m15 (§4.4, WP-11a)** Rysowanie sortuje główną listę elementów `E+0x49D8` w miejscu (`0x004D1D33`, komparator
  `0x00462A30`: głębia `[S+0x1C4]`, przy remisie id — porządek ścisły) według pozycji z chwili rysowania, a
  `SmoothMotion` na ten czas wpisuje pozycje pośrednie. `Tick` chodzi po liście `E+0x48D8` sortowanej po id
  (`0x004D17E0`), więc ryzyko jest małe; dopisać kolejność `E+0x49D8` i `[S+0x1C4]` do zrzutów różnic.
- **m16 (§8.1, §3.2)** Dla wykonawców: ścieżka `cmake` jest w `tools\deploy.ps1` (nie ma go w PATH); programy z
  `tools\cooptest\` nasłuchują tylko na `127.0.0.1` (M6). Dla Q1 (zbiór F) gotowy punkt wyjścia: po wczytaniu gra
  sama zeruje swoje pola wejścia — `0x004C5DE0..0x004C5E29`: `E+0x6C`, `+0x72..+0x74`, `+0x88`, `+0x89`, `+0x8A`,
  `+0x8C`, `+0x90`, `+0xC4`, `+0xC8`, `+0xCC`, `+0x4718`, `+0x471A`, oraz `[E+0xD2] = 1`; lista z §3.2 planu
  nie ma `+0x88`, `+0x89`, `+0x8C`, `+0x90`, `+0x4718`, `+0x471A`.

---

## 4. Twierdzenia planu sprawdzone i potwierdzone [K]

1. `RHGame::Run` `0x0050F710`, prolog, jedno wywołanie `0x0040B3E4`; tabela stanów `0x00510484` (1/3 → `0x0050FE21`,
   2 → `0x0050FDA4`, 4 → `0x005102EA`, 5 → `0x0050FD91`, 6 → `0x00510225`, 7 → `0x0050FCBE`, 8 → `0x0050FD65`).
2. Warunki pominięcia taktu (`0x0050FEB4..0x0050FEEB`), wynik `Tick` → `[pGame+0x3550]`, jedno wywołanie `0x0050FEE6`;
   ogranicznik 40 ms `0x00510114` i gałąź 400 ms `0x005100FC`; pętla nie nadrabia.
3. `0x00511340`: `thiscall`, `ret 0xC`, siedem wywołań — dokładnie te z planu; tryb archiwum = zapis + 1; kampania
   (`0x004576F0` / `0x00452F20`) i `RHEngine::Serialize 0x004C4570`; `[pGame+0x5B] = 0x0056E790(zapis)`.
4. `0x0050F1A0`: kopia na „Continue” dla plików innych niż Continue / Restart. `0x0050F2D0`: `Restart`, nic w obozie.
5. Stan 7: plik istnieje → poziom równy → wczytanie w miejscu, inaczej `Run` zwraca 7; `WinMain` `0x0040B56B`,
   `0x0040B3C3`; wynik menu 3 (tabela `0x0040BAF8`), `[menu+0xA40]`, `[menu+0xA48]`.
6. `RHSaveGame`: konstruktor `0x0056E2A0` (`ret 0xC`), układ pól, `0x0056ECC0`, `0x0056E5D0`, `0x0063A1D0` = `[+4]`.
7. Sześć operandów `"Data\Savegame"` pod podanymi adresami; długość przez `repne scasb`; łatka przed `WinMain` wykonalna.
8. `.bks`: `0x005F5D60`, tryb udostępniania 0 (`0x005F5DCA`), mapowanie o nazwie `bank`; jedno wywołanie `0x00504195`.
9. Kontrola jednego egzemplarza `FindWindowA("SBDRAW", tytuł)` w `0x0040A2B3` + `PostMessageA(WM_ACTIVATEAPP)`;
   jedno `SetWindowTextA`. „Izolacja pulpitu” trybu testowego to haki `user32`, nie osobny pulpit — okna luster
   są więc widoczne dla `FindWindow`; zmiana tytułu jest konieczna i dla tej kontroli wystarcza.
10. `EndLeftoverInstances` pomija `Game.exe` z innej ścieżki — z zastrzeżeniem: gdy `OpenProcess` się nie uda (cudzy
    proces z uprawnieniami administratora), ścieżka nie jest sprawdzana i nowa kopia sama się wyłącza
    (`watchdog.cpp:409–420`); dla laboratorium to zachowanie pożądane.
11. Wątek drogi: procedura `0x005545C0`, stany, `0x005532A0` (`ret 0xC`, prolog, jedno wywołanie `0x004D2418`),
    drugie miejsce zlecania `0x0055373A`. Liczenie `0x005547C0` nie sięga `rand()` wywołaniami bezpośrednimi
    (157 funkcji). Serializacja menedżera dróg `0x0055AA60` zatrzymuje i uruchamia wątek (m3); czy kolejka jest
    w pliku — [N], zostaje w Q11.
12. Ziarno: `0x00414AB8 call time` → `[0x006C0784]` → plik → `srand`; `srand` = `[ptd+0x14] = ziarno`, więc `time`
    zwracające `holdrand` daje zapis bez zmiany generatora i wierne odtworzenie przy odczycie.
13. Zaznaczenie: `SelectPC` wołana tylko z `0x004DC379`, `0x004DC390`; `0x004C7F50` z 4 miejsc; lista `E+0x49F8` ma
    pamięć kursora (`+0xC`, `+0x14`) i flagę zmiany `+0x10` — przepinanie węzłów wymaga ustawienia flagi.
    Zaznaczenie i liczniki `[0x006C081C]`, `[0x006C0C6C]` są w pliku zapisu (`0x004C46AD`, `0x004C49FC`, `0x0054E9B7`).
14. Liczby zmiennoprzecinkowe: wykaz instrukcji przestępnych x87 zgodny co do sztuki; `cpuid` tylko w rozpoznaniu
    procesora; w `src\` brak `_controlfp` / `fldcw`.
15. Pętla okna: zamknięcie przy stanie 5/6/7 po skrócie (`0x0053C4B4..0x0053C4C5`), `PumpMessages` raz na przebieg.
16. Prologi i `ret N` wszystkich haków z §2.10 (`tools\fninfo.py`); adresy „wolne” nie są zajęte przez inne moduły
    moda (`0x005460C0` mod tylko **woła** — `view_zoom.cpp:60`, kat. 0 kod 9).
17. `src\CMakeLists.txt` ma jawną listę plików (nowe pliki nie wejdą same); `FETCHCONTENT_SOURCE_DIR_MINHOOK` — poprawna nazwa.
18. [Z] Wolne miejsce na G: 118 GB; `DATA\` 768 MB, `1045\` 244 MB, `hd\` 23 GB; zestawy F1 i F3 istnieją w `backups\`.

## 5. Czego nie dało się sprawdzić statycznie

- Pełna lista odczytów kamery / tłumacza w takcie przez wywołania wirtualne (metody elementów) — stąd pułapki
  sprzętowe w B1 pkt 4. `[E+0xD0]` (trzeci warunek zamrożenia taktu): znaleziony tylko zapis w konstruktorze.
- Czy uzbrojona akcja `E+0x471A..0x4724` i zdarzenia logiki przez tłumacza (M2) dają rozjazd w praktyce i jak często.
- Zbiór F, lista rysowania a cel kliknięcia, najechanie jako przyczyna rozjazdu `cam` — pomiar (WP-11a).
- x87 między procesorami (G1); słowo sterujące przy wrapperze GOG.
- Wstrzyknięcie wyniku menu głównego, równoważność wczytania w miejscu i przez nowy `RHGame`, samowystarczalność zapisu
  przy innym profilu (trudność) — A1.5.
- Logika czekająca na dźwięk: `0x005A88E0` (wołana z logiki przez `0x00450B60`) pyta `FSOUND_IsPlaying` — co robi
  z wynikiem, wymaga czytania wołających; `0x005A8220` zwraca „słyszalny / nie”, w sprawdzonym miejscu
  (`0x0047347C`) wynik jest pomijany.
- Zachowanie Zapory Windows, dławienie `Present` przy zablokowanym ekranie, `CreateEventA` między poziomami uprawnień.

## 6. Pakiety i fale — co zmienić przed startem

**Fala 0**
- **WP-02** — bez zmian merytorycznych; dopisać: tylko `127.0.0.1`, sekret w `HELLO` przed resztą parsowania,
  okno numerów ramek, nagłówek `coop_proto_net.h` (M6, M9, m10).
- **WP-30a** — może ruszyć; dopisać pytania:
  **Q12** wszystkie miejsca w `Tick` i jego funkcjach czytające `E+0x4728..0x4764`, `+0x4790/1`, `+0x48C0`, `+0x4898`,
  `[E+0xD0]` — punkt wyjścia: B1; **Q13** krok kamery `0x004CDFC0`: pola, typy rozkazów w `0x004CA410` ustawiające
  `[E+0x45AC]`, `[E+0xD8]`/`[E+0x4719]`, gałąź `[E+0xD1]`; **Q14** zdarzenia wysyłane przez logikę do tłumacza
  (lista z M2) — które bajty tłumacza i pola `E` czytają i zapisują po drodze, czego dotyczą (postać / wszyscy);
  **Q15** uchwyty słuchacza otwierające okno (`0x0053BB80`, `0x00545670`); **Q16** argumenty `0x00547600` i czy da
  się ją wołać przy nadaniu (M3).
- **WP-01** — **nie w obecnym brzmieniu.** Najpierw: B2 (katalog roboczy + strażnik w DLL + `1045\`), M1 (trzy
  zdarzenia), M7 (bez dowiązania `hd\`), m9 (nadzór w DLL, nowy hak tytułu), podział na 01a / 01b (M9), A0.2 według B2 pkt 3.

**Fala 1**
- **WP-00** — przed startem: decyzja o opcji budowy (M10), tabela haków i plik potoku taktu (M9), fasada uzupełniona
  o „widok taktu” i konteksty (B1, M2), `Bind`, sekret. Rozdzielić `coop_proto.h` albo przesunąć dołączenie `coop_net.cpp`.
- **WP-30b** — dopisać m4 (odpowiedzi już są), okno `[pGame+0x29A8]`, M4.

**Dalej**
- WP-10: neutralizacja prostokąta widoku w haku `0x005532A0`, flagi zoomu, rdzeń `coop_cmd` (M9), gesty (M3).
- Nowy **WP-11c** (kamera sesji) między WP-11b a WP-12; G0 według M8; F2 przeniesiony do 01b / M1.
- WP-13: m5, m6, m7, M5. WP-21b: M6 (walidacja), M11, podział. WP-31a: dopiero po decyzji z M2.

## 7. Szacunek i decyzje użytkownika

**Szacunek.** Liczba pakietów do G2 rośnie z 26 do ~31–33 (01a/01b, 11c, 21b na dwa, walidacja, zapas na M2 i M4),
a M1 jest cięższy, niż zakłada plan (trzy sprawdzone przecieki kamery plus nieznana reszta z pułapek). Moja ocena:
do G2 **~75–110 %** tygodniowego limitu (plan: 55–75 %), całość **~130–190 %** (plan: 90–140 %), czyli 3–5 tygodni
kalendarza. G0 wypada po ~35–50 %, nie po 25–30 %. Punkty wyjścia zostają te same i są dobrze dobrane.

**Decyzje, które trzeba podjąć wcześniej, niż mówi plan**
1. **Kod co-op poza publicznymi wydaniami do G2** (opcja budowy, M10) — przed WP-00.
2. **Uprawnienia:** czy sesje co-op mają działać bez praw administratora (zalecane; M6) — przed paczką G2,
   ale wpływa na instrukcję i na test Zapory.
3. **Procesor partnera już teraz** i zgoda na **minutowy program bez gry** (tabela `fsin`/`fcos`/`fptan`/`fpatan`/
   `fyl2x` na jego PC i na PC użytkownika). Rozstrzyga R2 przed wydaniem ~40 % limitu na M1, zamiast po nim; jeśli
   tabele się różnią, WP-15 planuje się od razu.
4. **Profil gospodarza:** każdy SYNC nadpisuje jego „Kontynuuj” i postęp kampanii idzie w jego profil (m5). Zalecenie:
   w testach G2 także gospodarz na `SaveRoot` (kopia profilu); decyzja przed WP-13.
5. **Przerywniki:** w pierwszej wersji kamera skryptowa „przeskakuje” (rozkaz kamery kończy się w takcie) — zgoda
   albo droższa kamera sesji (B1 pkt 2).
6. **Zoom nie zatrzymuje świata** w co-op (dziś animacja zoomu zamraża grę na ułamek sekundy) — do wiadomości.
7. **Hasło sesji obowiązkowe** poza testami na jednym PC (M6).

## Dodatek — adresy, które doszły w audycie

| Adres | Co | Dotyczy |
|---|---|---|
| `0x004C7248..0x004C7277` → `0x004C7C59` | `Tick`: wyjście bez logiki przy `[E+0x4790]`, `[E+0x4791]`, `[E+0xD0]` | B1a |
| `0x004DBEA8`, `0x004DBE17`; `0x004C91DD`, `0x004C925A` | ustawienie flag zoomu (wejście) / skasowanie (rysowanie) | B1a |
| `0x004CDFC0` (wywołanie `0x004C83F7`) | krok kamery skryptowej w `RHEngine::Update` | B1b |
| `[E+0x45AC]`; `0x004CA612`, `0x004CA7FE`; `0x004CE7CA`, `0x004CEBFF` | czekający rozkaz kamery: ustawienie w logice, „wykonany” z rysowania | B1b |
| `[E+0xD8]`, `[E+0x4719]`, `[E+0x4764]` | element śledzony przez kamerę, flaga, cel zoomu | B1b |
| `0x004C7479..0x004C74E7`, `0x004C755D` | `Tick`: prostokąt widoku → `0x004D23D0` | B1c |
| `0x00553354..0x00553391`, `0x0055350C..0x00553549`, `[req+0x2D]`, `0x00608400` | klasa zlecenia drogi według prostokąta, test punktu | B1c |
| `0x00552D50` | priorytet wątku drogi według klasy zlecenia | B1c |
| `0x0055AA60` (`0x0055AABF`, `0x0055AED5`) | serializacja menedżera dróg: stop / start wątku | m3 |
| `0x00457560` (`0x0050F896`), `0x004576F0` (`0x00511474`), `0x006ABD74` | `Campaign.bck`: zapis na starcie `Run`, odczyt przy zapisie gry | B2 |
| `0x004090D0`, `0x004092F4..0x004093A1`, `0x006A6DAC` | wybór folderu języka | B2, M11 |
| `0x0040A0D0` (`0x0040A814`) | wpis rejestru `Path` = bieżący katalog | B2 |
| `0x005F0A48`, `0x005F0A8A`, `0x005F0A99`, `0x006B9D5C`, `0x006B9D4C` | zdarzenia „Mouse Event”, „Keyboard Event” | M1 |
| `0x004CA410` | wykonawca rozkazów silnika (zdarzenia do tłumacza, kamera, okna) | B1b, M2 |
| `0x00546F50`/`0x00546F88`, `0x00547020`/`0x00547034`, `0x00547044`/`0x00547058` | tłumacz: tabele kat. 2 przed rozesłaniem, kat. 2 i kat. 0 po rozesłaniu | M2, m2 |
| `0x00546B69`, `0x00517B33` | przełącznik `[tr+0x18]` (kat. 0 kod 21) i jego źródło | m4 |
| `0x004DCFD0` (`0x004DCFFA..0x004DD03E`) | uchwyt kodu 22: czyta `[tr+0x20]`, indeks z parametru | M2, M6 |
| `0x0056EA70` | nagłówek zapisu `GSHR`, wersja `0x30`, id poziomu | M6 |
| `0x005116B4..0x005116E3` | napis „zapisano / wczytano” po każdym zapisie i odczycie | m5 |
| `0x004D1D00` (`0x004D1D33`), `0x00462A30`, `0x004D1840` / `0x004D17E0` | sortowanie list elementów (rysowanie: głębia + id; lista taktu: id) | m15 |
