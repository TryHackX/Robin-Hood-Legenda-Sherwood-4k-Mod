# WP-LAN-3 — poprawki po trzecim teście w sieci domowej (2026-12-01)

Test 3 (PC = gospodarz, laptop = klient; logi `tools\out\coop\lan_test3\`): epoka 1 w obozie 3 596 taktów bez różnic,
potem misja HB (SYNC 2) i **rozjazd w takcie 2625 epoki 2**, którego nic nie wyleczyło (87 z 8 394 porównanych haszy
różnych). Do tego ostrzeżenia „Game.exe .data differ after it”, „ucięty z prawej” obraz laptopa i skrypt LAN, który po
nieudanej próbie wziął DLL co-op i INI z `[Coop]` za pliki gracza. Oznaczenia: [K] z kodu, [Z] zmierzone, [N] nie sprawdzone.

## 1. Rozjazd: leczenie i zapis danych (część WP-42)

**Co się stało w HB** [Z, log gospodarza]: takt 2625 to takt z rdzeniem haszu pełnego (N=25). WP-22 rozstrzyga taki rozjazd
haszem lekkim 24 następnych taktów — były równe, więc „tylko rdzeń, bez SYNC”. Rdzeń `Lockstep` zgłasza `Divergence` **raz
na gracza i epokę**, więc każdy późniejszy różny takt (łącznie 87) przeszedł bez reakcji do końca poziomu. 87 różnic na
~230 taktów z rdzeniem po 2625 i brak ciągłej serii wskazują raczej na rdzeń (jak bajty niezainicjowane w HE, WP-22 §5) niż
na trwały rozjazd pozycji — trwała różnica pozycji dawałaby różny hasz lekki w prawie każdym takcie. Danych na takt nie było.

**Teraz** [K]:
- `Lockstep::PollMismatch` — każdy różny takt (pierścień 64), nie tylko pierwszy. Sesja dzieli je na lekkie i z rdzeniem.
- Gospodarz: **różny takt lekki = SYNC** w dowolnej chwili epoki; **sam rdzeń = jeden SYNC na poziom** (prawdziwą różnicę,
  której hasz lekki jeszcze nie widzi, np. SI, to leczy; śmieci w bajtach, jak w HE, wracają po nim i drugiego SYNC-u na tym
  poziomie już nie dostają — bez pętli). Limit WP-22 (5 SYNC-ów rozjazdu na 120 s) zostaje.
- Obie maszyny trzymają **pierścień 256 taktów**: polecenia wykonane w takcie (gracz, S/E, kod, długość, bajty), hasz lekki,
  hasz lockstepu, rdzeń. Przy pierwszym różnym takcie epoki każda pisze `<gra>\coop\coop_div_e<epoka>_t<takt>_p<gracz>_ring.txt`
  (pierścień + części ostatniego haszu pełnego: element / podserializator / pole z FNV) i w takcie
  `((pierwszy + 40) / N + 1) · N` — tym samym u obu — **spis bloków** (`…_census.txt`, ~6 MB, tylko 3 pierwsze na uruchomienie).
  SYNC gospodarza czeka do tego taktu + D + 2 (klient go już wykonał) — 2–3 s.
- Napis na obu ekranach: gospodarz „CO-OP: ROZJAZD STANU - SYNCHRONIZUJE GRE”, klient „ROZJAZD STANU - ZAPISUJE DANE
  DIAGNOSTYCZNE”, a przy `SYNC_BEGIN` z powodu rozjazdu „ROZJAZD STANU - GOSPODARZ SYNCHRONIZUJE GRE”.
- Koniec epoki w logu: „epoch N's differing ticks: X light, Y core”. Test: `co corrupt core` (rdzeń wmieszany u tej maszyny
  odwrócony — stan gry nietknięty).
- Porównanie danych z dwóch maszyn: `tools\coop_lan_divdiff.ps1 -A <ring hosta> -B <ring klienta>` (różne takty pierścienia,
  części, bloki spisu bez `MASKED` i bez adnotacji wskaźników `pc=` / `base=`).

**Dowód w laboratorium** [Z] (`tools\out\coop\wplan3\divrun.ps1`, A = gospodarz, B = klient, F1/SP1, 127.0.0.1, ukryte, cisza):
`syncrun_20261201_234007_div.txt` — **PASS**: `co corrupt core` → rozjazd w takcie 175 (rdzeń) → jeden SYNC (epoka 2 po
3,0 s, 150 taktów równo); drugi `co corrupt core` na tym samym poziomie → bez SYNC (epoka bez zmian, `coreOnly` 1 → 2);
`co corrupt seed` → SYNC (epoka 3 po 0,5 s, 150 taktów równo). Pliki obu stron (`divrun_20261201_234007_*`): ring ~75 KB,
spis 5,8 MB (105 732 wiersze). `divdiff_e1.txt`: różni się tylko takt 175 (h i rdzeń), części 0 z 1 803, spis 0 bloków —
zgodnie z tym, że odwrócony był tylko hasz.

## 2. „.data differ after it” — skutki uboczne haszu pełnego

[K, Z z `tools\out\Game.exe.asm`]: nic z tego nie jest stanem, który hasz zostawia:
- `0x6C1220..0x6C1274`, `0x6C1300/04` — kolejki zdarzeń wątku wejścia `SBInputThreadProc` (`0x005F0CB9`: licznik
  `[0x6C1268]++`, flaga `[0x6C1270]`, blokada `0x6C1230`). Pisze je **inny wątek** w trakcie 2,5 ms haszu.
- `0x6C1030 / 0x6C1034` — `_Nilrefs` / `_Nil` drzewa STL (MSVC) wspólne dla mapy obiektów sekwencji (`0x005865A0` ++,
  `0x00586790` --, zwolnienie przy 0). Zmieniają się, gdy `0x0058A430` usuwa zakończone sekwencje (linia haszu „sequences
  19 -> 15”) — to znany, zamierzony efekt gałęzi zapisu (§4.3), ten sam w tym samym takcie na każdej maszynie; WP-12 zmierzył,
  że powtórki z haszem co takt = nagrania bez niego. **Przywrócenie byłoby błędem** (zostawiłoby zwolniony węzeł w użyciu).

Zmiana: kontrola `.data` liczy te dwa rodzaje osobno (jedna linia INFO), ostrzega tylko o reszcie i o węźle STL bez
usuniętej sekwencji. Stan gry ani hasze się nie zmieniły (A0.1 i werdykty niżej). **Przyczyny HB nie odtworzyłem** — długiej
sesji dwóch graczy w misji nie puszczałem (budżet). Następny test LAN da w `WYNIK_LAN_*.zip` pierścień i spis obu maszyn:
czy polecenia były te same, czy pierwszy różny takt jest lekki czy z rdzeniem, który element / podserializator różni się
(części) i jakie bajty (spis) — `coop_lan_divdiff.ps1` wskaże to w minutę.

## 3. Skrypt LAN — kopia poza paczką, resztki po nieudanej próbie

[K] `tools\coop_lan\lan.ps1`:
- Kopia i dziennik w trybie „miejsce”: `<gra>\coop\kopia_<czas>\` (`stan.json`, `kopia\`, `kopia_zapisow\`), zapisane od razu;
  w trybie „kopia”: `_robocze\kopia_<czas>\`. Folder `coop` zrobiony przez próbę znika dopiero po czystym przywróceniu.
- Start (i `PRZYWROC.cmd`): najpierw folder gry, potem **wszystkie** dzienniki — `<gra>\coop\kopia_*`, `_robocze\kopia_*` i stary
  `_robocze\stan.json` — przywracane przed czymkolwiek. Paczka podmieniona albo usunięta niczego już nie gubi.
- **Resztki**: `winmm.dll` z kodem co-op (tekst `Coop: session - `, którego wydania 1.x nie mają; sprawdzone: 1.3.8
  `7C8AB69E…` nie, budowy ON tak, OFF nie) albo `[Coop]` w `SherwoodFix.ini`. Bez znalezionej kopii: w trybie „miejsce”
  odmowa (kod 2) z instrukcją; `PRZYWROC.cmd` mówi, co wgrać (kod 3); w trybie „kopia” tylko uwaga.
- `MarkerName` domyślnie 0, opisy w INI i w `CZYTAJ.txt` po nowemu; `coop_div_*` z folderu `coop` idą do wyniku.

Próby na czystych kopiach [Z]: `coop_lan.ps1 -Proba` — `tools\out\coop\wplan3\proba_20261201_235030.txt` **PASS** (w trakcie gry
dziennik w `lanhost\coop\kopia_*` z `kopia\winmm.dll`, w paczce brak; pliki przed = po; wpisy folderu przed = po; cisza; wyniki
bez nazw, ścieżek i hasła). `coop_lan.ps1 -ProbaResztki` — `resztki_20261201_235147.txt` **PASS**: R1 resztki + kopia w
`coop\kopia_20261201_2240` → `PRZYWROC` nowej paczki przywraca pliki gracza (kod 0, `coop\` usunięty); R2 resztki bez kopii →
start odmawia (kod 2, nic nie zmienione, bez kopii, gra nieuruchomiona); R3 `PRZYWROC` bez kopii → instrukcja (kod 3).

## 4. Znaczniki po nowemu

[K] `coop_marks`: domyślnie **same romby**, bez imion. Imię — samo, bez „TRZYMA:”, **wyśrodkowane nad rombem** — tylko przez 2 s
po kliknięciu postaci drugiego gracza (w świecie i nad rombem portretu, który wtedy mruga większy). Pasek na dole **bez ramek**:
romb w kolorze trzymającego na portrecie. **Przyciemnienie paneli drugiego gracza zostawiłem**: gra pokazuje sumę zaznaczeń
jako „zaznaczone” (WP-31b §9 pkt 1), więc bez niego jego rozwinięty panel wyglądałby jak Twój. `Markers=0` wyłącza wszystko,
`MarkerName=1` = imię nad rombami drugiego gracza cały czas (domyślnie 0; `co marks names on|off`).

Zrzuty `-ShotOut` 2560×1440, UIScale 2 (`tools\coop_scn\f2_marks_lan3.pscn`, `tools\out\coop\wplan3\shots\`):
`wplan3_host_default`, `wplan3_host_names` („LAPTOP” nad niebieskim rombem), `wplan3_client_default`, `wplan3_client_hint`
(„PC” nad rombem Robina i nad jego portretem), `wplan3_client_names`; podglądy `composite_host.png`, `composite_client.png`.
Para z haszem pełnym co takt: `tools\out\coop\lab\verdict_20261201_234409_l3_Arec-Bl3-c-rec.txt` **PASS** (hasz lekki równy
w 561 taktach, rdzeń w 560).

## 5. Obraz laptopa „ucięty z prawej”

[Z, log klienta]: monitor 1920×1080, okno bez ramki 1920×1080 w 0,0, `SetProcessDPIAware` (bez wirtualizacji DPI),
rozdzielczość wewnętrzna 2560×1440, prezenter: bufor 1920×1080, tekstura klatki 2560×1440 — cała klatka skalowana ×0,75 na
całe okno. W tej drodze nic nie ucina prawej strony; z logu to **nie jest błąd okna ani prezentera moda**. Jedyna różnica:
po SYNC 2 kamera lokalna klienta stała 80 px wyżej (`local=0,2160` wobec `0,2240` u gospodarza) — przesunięcie w pionie, nie
cięcie z prawej. Do rozstrzygnięcia potrzebne zdjęcie ekranu laptopa (telefonem) i opis, czego brakuje.

## 6. A0.1, budowy, paczka, pliki gracza

- Budowy (`tools\out\coop\wplan3\build.ps1`, 0 ostrzeżeń): ON `DF56F72A0AEBA49C…` (1 392 128 B), OFF `F4ADEA588204A566…`
  (886 784 B; kod OFF bez zmian, inny tylko znacznik czasu konsolidacji).
- **A0.1 PASS na obu** (`tools\out\coop\wplan3\a01_final.txt`): OFF i ON z `Enabled=0` — `-Smoke` PASS (A 529, B 553 taktów),
  powtórka `m1` ↔ `A/busy` `-Strict` PASS (`verdict_20261201_234713_m1_Abusy-Ba01offlan3.txt`,
  `verdict_20261201_234953_m1_Abusy-Ba01onlan3.txt`); log OFF: 0 linii `Coop:`, ON: 1 linia „co-op OFF”, 0 `[ERROR]`.
  Lustra A i B mają na końcu ON `DF56F72A…` z `coop_A.ini` / `coop_B.ini`.
- Paczka `release\coop\SherwoodCoopLAN.zip` (737 142 B, SHA-256 `D835AE9AF671430A…`, winmm.dll `DF56F72A…`, `lan.json` wp
  WP-LAN-3); próby z §3 szły na tej samej zawartości (różni się tylko czas w `lan.json`).
- Pliki gracza: `tools\out\coop\wplan3\user_files_before.txt` = `user_files_after.txt` (winmm.dll 1.3.8 `7C8AB69E…`, INI bez
  `[Coop]`). Folder `<gra>\coop\` z `coop_sync.txt` 23:08 jest z testu LAN 3, nie z tej pracy. Bez `deploy.ps1`, `src\build`,
  `htest.ps1`, commitów i pobrań; instancje kończone po PID.

## 7. Do sprawdzenia przez użytkownika (test LAN 4)
1. Ta sama droga co w teście 3 (obóz → misja HB, długo). Gdy pojawi się „ROZJAZD STANU”: czy po 2–3 s jest „SYNCHRONIZACJA”
   i gra idzie dalej równo. Odesłać oba `WYNIK_LAN_*.zip` (mają `coop_div_*`).
2. Znaczniki: same romby; klik w postać drugiego gracza → jego imię nad rombem; na pasku romby bez ramek.
3. Laptop: zdjęcie ekranu, jeśli obraz dalej wygląda na ucięty.
4. Paczkę rozpakować do nowego folderu; stara `_robocze` nie jest już potrzebna (kopie leżą w `<gra>\coop\kopia_…`).
