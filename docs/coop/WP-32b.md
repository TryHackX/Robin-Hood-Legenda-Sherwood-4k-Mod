# WP-32b — Drogi HUD i klawisze „cała drużyna” w co-op (2026-12-02)

Pakiet toru gry z `docs\COOP_PLAN.md` §8 (reszta WP-32: §2.16, §3.3, §5.3; R5). Użytkownik spał — decyzje według domyślnych
planu (§8 niżej). Oznaczenia: [K] z kodu, [Z] zmierzone, [N] niesprawdzone. Wyniki: `tools\out\coop\wp32b\` i
`tools\out\coop\lab\` (niżej same nazwy plików). Nic nie zatwierdzone (commit robi sesja główna).

**Wynik.** Trzy drogi HUD, które wołały symulację z pominięciem tłumacza, są **poleceniami** (`HUD_HERO_STATE`,
`HUD_PANEL_ACTION`, protokół sesji **8**): przycisk panelu `+0x5FC`, akcja upuszczona na portret i jej dokończenie. Klik
niczego nie zmienia u klikającego — to samo wywołanie gry biegnie w takcie T+D u wszystkich, w widoku i kontekście gracza,
z regułą blokad. **Klawisze „cała drużyna”** (kat. 2 kody 1 / 3 / 4 / 10 z argumentem 0) działają tylko na bohaterów
trzymanych przez naciskającego. Dwa przebiegi pary z **barierą zapisu `deep passes` u obu** i haszem pełnym co takt:
**0 naruszeń** (A 1 309 + 996 sprawdzeń, B 1 313 + 999), **hasz lekki i `core` równe** (1 310 i 997 taktów), linie
H / Q / P dzienników wykonania A = B. W drugim przebiegu **prawdziwe kliknięcia** w portrety z uzbrojoną akcją przeszły przez
haki (klient → wolny bohater, klient → bohater gospodarza, gospodarz → bohater klienta). **A0.1 PASS na obu budowach** (§6).
**Rozjazdu HB te drogi raczej nie tłumaczą** (§7).

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_proto_cmd.h` | rodzaje `K_HUD_HERO_STATE` (2), `K_HUD_PANEL_ACTION` (3) już nie zarezerwowane; stałe `kHudHeroStateButton` (0x5FC), `kHudFinishInterrupt` (0x80), `kHudFinishSlot` (0x81), `HudDropMode`, `IsHudKind`; `Decode`: rodzaj HUD = kat. 0, `F_ARG_ELEMENT`, bohater ≠ 0 (`K_CAMP_ACTION` dalej `D_RESERVED`) |
| `src\coop\coop_valid.h` | `CheckHud` (zakresy niżej), `CheckFloats` (wydzielone z `CheckEvent`), **`kSessionProto` = 8**; `Valid::Exec` + `kind`, `targetPtr` |
| `src\coop\coop_valid.cpp` | `OnExecute`: rodzaj HUD — id bohatera (i celu upuszczenia) na wskaźnik TEJ maszyny (bohater, który odszedł — Skip wszędzie; id nigdy niewidziane — Refuse, błąd protokołu nadawcy) |
| `src\coop\coop_cmd.h`, `.cpp` | 5 haków (§2), `CaptureHud` (polecenie gracza lokalnego), `ExecuteHud` (wywołanie w takcie), rozwinięcie „cała drużyna” w `Execute`, licznik `co hud`, pomocnicze testu (`TestHudButton`, `TestHudDrop`, `TestHudState`), stan przycisku w etapie 400 (`HudTestStates`, tylko test) |
| `src\coop\coop_test.cpp` | `co hudbtn N [nocheck] [at S]`, `co huddrop N TRYB [at S]`, `co party KOD SLOT [at S]`, `co hudstate N TAKT`, `co hud` |
| `tools\coop_scn\f2_hud.pscn`, `f2_hud2.pscn` (nowe) | scenariusze §5 |
| `tools\coop_lan.ps1`, `tools\coop_lan\CZYTAJ.txt`, `docs\coop\TEST_LAN_PL.md` | etykieta paczki `WP-32b`; zdania o klawiszach „cała drużyna” i przycisku panelu (już nie „unikajcie”) |

Budowy (`tools\out\coop\wp32b\build.ps1`, 0 ostrzeżeń): ON `tools\out\coop\build` — **`92C775896B3C1189`** (1 455 616 B);
OFF `tools\out\coop\build_off` — **`DEEFE8C09FDD9BA8`** (899 072 B; źródła budowy OFF nietknięte — CMake nic nie
przebudował). Pomocnicze (nieśledzone, `tools\out\coop\wp32b\`): `build.ps1`, `userfiles.ps1`, `a01.ps1` (kopie z WP-LAN-3),
`run.ps1` (para + werdykt + jeden plik `summary_*.txt`).

## 2. Każda droga — co robi teraz

Haki zakłada tylko `Cmd::Install()` (co-op włączony), wszystkie pięć albo żaden (`HookGame`, prologi z pliku). Rozpoznanie po
**miejscu wołania** (adres powrotu) i kontekście `Live`; każde inne wołanie przechodzi jak w grze (logika: `0x004E3260` na
końcu misji, wczytanie panelu `0x005D9493`, próba kontrolna bariery `co barrier hud press`).

| Droga [K] | Wywołanie gry | Teraz w co-op |
|---|---|---|
| **Przycisk panelu `+0x5FC`** (`0x005D834D..0x005D835A`) | `0x004A05A0(pc)` (powrót `0x005D8358`), zaraz potem `0x005D7530(panel)` (`0x005D835F`) | oba pominięte u klikającego; **przed wysłaniem**: bohater musi być trzymany przez klikającego — inaczej odmowa z podpowiedzią WP-50a „TRZYMA: …” (bohater wolny: odmowa bez podpowiedzi, linia logu). Polecenie `HUD_HERO_STATE(bohater)`. **W takcie** u wszystkich: blokada jeszcze raz (inny trzyma / nikt → `Q hud refused`, podpowiedź u wydającego), stan przycisku `[[pc+0x600]+0x16]` (już zgaszony → pominięte — podwójny klik), potem `0x004A05A0(pc)` i `0x005D7530([pc+0x4EC])` w widoku gracza. Panel w takcie, nie przy kliku: jego `+0xCA7` jest w zapisie (wczytanie `0x005D9470..0x005D9493`) |
| **Akcja trybu 6 / 7 / 16 upuszczona na portret** (`0x005D7EA0` → `0x005D9F00`) | `0x004E17C0(E, cel, tryb)` (powrót `0x005DA170`) | pominięte; polecenie `HUD_PANEL_ACTION(tryb, aktor = pierwszy zaznaczony gracza, cel)`. Część interfejsu `0x005D9F00` (kursor, pola panelu `+0xCAA..+0xCB2`, kursor listy) zostaje lokalnie — bariera: bez zmiany stanu w haszu [Z]. **W takcie**: aktor trzymany przez wydającego, tłumacz gracza dalej w trybie (`+0xA2`), dla 6 / 7 `E+0x4D85 ≠ 0` (jak warunek gry), aktor dalej pierwszy w zaznaczeniu gracza, `cel->vtbl[0x18](punkt, aktor, 0xD / 0xB)` (sprawdzenie gry sprzed wywołania) — potem `0x004E17C0` (para tłumacza = gracza, więc `0x00546050` daje jego `+0x20`). **Cel: każdy bohater drużyny** (§5.3 — trzymany przez innego też) |
| **Dokończenie na puszczeniu** (`0x005D7FAD..0x005D7FE7`) | `0x004A1900(pc, slot)` (`0x005D7FCA`) albo `0x0046BB80(pc)` (`0x005D7FD7`) | pominięte; `HUD_PANEL_ACTION(0x81, aktor, slot)` / `(0x80, aktor)`; w takcie aktor trzymany przez wydającego → to wywołanie w jego widoku. [K] — w testach nie wystąpiło (§9 pkt 2) |
| **Klawisze „cała drużyna”** (`+0x17A` → 1(0, slot), `+0x17C` → 4(0, 0); 3 / 10 z argumentem 0) | pętle po całej drużynie: silnik `E+0x48DC` (`0x004DC51A..`), RHGame `0x00513210` / `0x00513390` i ich 8(0, slot) → `0x004DBED0` | dalej polecenie tłumacza, ale **przy wykonaniu rozwinięte**: to samo zdarzenie raz na bohatera trzymanego przez wydającego, w kolejności drużyny (forma „na bohatera” — jak przyciski panelu HUD). Cudzych i wolnych nie rusza; nie trzyma nikogo → pominięte. 8(0, slot) (zawsze cała drużyna) nie powstaje — gałąź jednego bohatera RHGame (`0x005132FB`) go nie wysyła. Linia `P party … heroes=…` w dzienniku |
| Portret / twarz panelu (14(pc)), przycisk głosu `+0x7BC` (39), przycisk `+0x6C8` (kamera) | — | bez zmian: dwa pierwsze to polecenia tłumacza (WP-32 / WP-50a: odmowa w takcie z podpowiedzią), kamera lokalna |

## 3. Protokół i walidacja [K]
- **Protokół sesji 8** — obie strony z tej budowy (7 → odmowa w `HELLO` z komunikatem). Paczka LAN złożona z `92C77589…`.
- `CheckHud` (nadawca przed wysłaniem, odbiorca przy odbiorze i wykonaniu): kat. 0; flagi dokładnie `F_ARG_ELEMENT | F_HAS_WORLD`;
  bohater ≠ 0; `HUD_HERO_STATE`: kod 0, parametr 0x5FC; `HUD_PANEL_ACTION`: kod 6 / 7 / 16 (parametr = id celu ≠ 0), 0x81
  (slot ≤ 0xFFFF), 0x80 (parametr 0); liczby zmiennoprzecinkowe jak dla tłumacza (`CheckFloats`). Inaczej `V_*` = błąd
  protokołu nadawcy.
- `tools\cooptest\net\coop_attack.cpp` przypadek `kindHud` (zdarzenie tłumacza z rodzajem 2) oczekuje `V_KIND` — teraz
  odmowa przychodzi jako `V_FLAGS` (bez bohatera). Dalej odmowa; oczekiwanie do poprawienia przy najbliższej pracy w
  `tools\cooptest` (poza listą plików tego zlecenia).

## 4. Bariera (WP-12) łapie te drogi
Bariera porównuje hasz na końcu taktu T z haszem przed fazą poleceń T+1 — klik zmieniający symulację między taktami to
naruszenie (WP-12: próba kontrolna `+0x5FC` dała „lekki i rdzeń inne”). Teraz kliki zostawiają stan nietknięty do taktu
polecenia, a próba kontrolna `co barrier hud press N` dalej woła grę wprost (przechodzi przez hak — inny adres powrotu) i dalej
jest naruszeniem — bariera nadal ją widzi.

## 5. Pomiary (budowa ON `92C77589…`)

Każdy start poprzedzony `Get-Process Game` (i strażnikiem skryptów) — gry gracza nie było; tylko lustra A (gospodarz) / B
(klient), 1280 × 720, takt 40 ms, D = 3; sieć wyłącznie `127.0.0.1:28100` (`CHECK listen127: PASS`); u obu
`SHERWOODFIX_COOP_BARRIER=deep passes` i `SHERWOODFIX_COOP_DEEPEVERY=1`; instancje ukryte, kończone po PID.

| Przebieg | Co | Wynik | Dowód |
|---|---|---|---|
| **h1** `f2_hud`, 1 310 taktów | gospodarz 271 + 272, klient 274, 273 wolny. Stan przycisku (`co hudstate`) dla 271 / 273 / 274 w takcie 200 u obu. Przycisk: własny (gospodarz 271, klient 274 — takty 248 / 249 `H run`), cudzy (gospodarz na 274 bez kontroli → `Q hud refused … holder=1` w 273; klient na 271 → odmowa przed wysłaniem, podpowiedź), wolny (klient na 273 bez kontroli → `holder=-1` w 287). Upuszczenie (`co huddrop`): klient (274, tryb 6) na 271 gospodarza → `H run drop(6)` w 387; gospodarz z trybem innym niż 6 → `H skip … not armed` w 784. Klawisze: gospodarz 1(0, 0) → `heroes=271,272` (593), klient 1(0, 0) → `274` (986), gospodarz 4(0, 0) → `271,272` (998). Faza 2: przycisk w tym samym takcie 934 — gospodarz na swoim 272 `H run`, klient na nim → `Q hud refused … holder=0` | **PASS** — bariera A: 1 309 sprawdzeń, B: 1 313, **0 naruszeń** (light 0, core 0); werdykt `-Strict`: lekki 1 310 / `core` 1 310 taktów równe, losowania 5 452 = 5 452; linie H / Q / P A = B (poza numerami `seq=` nadawcy) | `summary_20261202_035457_h1.txt`, `pair_20261202_035459_h1_play.txt`, `verdict_20261202_035635_h1_Arec-Bh1-c-rec.txt` |
| **h2** `f2_hud2`, 997 taktów | **prawdziwe kliki** (`moveto` / `click`) w portrety z uzbrojoną akcją 6: klient na wolnego 273 (`H run drop(6) player=1 … param=273`, takt 273), klient na 271 gospodarza (448), gospodarz (274) na 273 klienta (692); anulowanie prawym przyciskiem; klawisz 4(0, 0) obu w jednym takcie → gospodarz `274` (793), klient `273` (794) | **PASS** — `co hud` u klikających `taken=drop:2` (B) / `drop:1` (A) — przechwycone hakiem `0x004E17C0` z miejsca `0x005DA170`; bariera A 996 / B 999 sprawdzeń, **0 naruszeń**; werdykt: lekki 997 / `core` 996 taktów równe; linie H / Q / P A = B | `summary_20261202_035827_h2.txt`, `pair_20261202_035829_h2_play.txt`, `verdict_20261202_035948_h2_Arec-Bh2-c-rec.txt` |

W h1 faza 2 nie zamieniła bohaterów: uzbrojona akcja dwukliknięciowa klienta „zjadła” jego klawisz bohatera (gra), więc
gospodarz dostał odmowę 274 (`Q lock refused`, takt 693) — wyniki dalej równe, a h2 (z anulowaniem akcji) zrobił tę część.

## 6. A0.1
**A0.1 PASS na obu budowach** (`tools\out\coop\wp32b\a01_final.txt`, skrypt WP-LAN-3 ze znacznikami `a01off32b` /
`a01on32b`). OFF `DEEFE8C0…`: `-Smoke` PASS (A 527, B 553 takty, `smoke_20261202_040022.txt`), powtórka `m1` ↔ `A/busy`
`-Strict` PASS — 1 630 wspólnych taktów identycznych (`verdict_20261202_040254_m1_Abusy-Ba01off32b.txt`), w logu przebiegu
(`run_20261202_040120_B.log`) 0 linii `Coop:`. ON `92C77589…` z `Enabled=0`: `-Smoke` PASS (530 / 554,
`smoke_20261202_040255.txt`), `m1` `-Strict` PASS (`verdict_20261202_040526_m1_Abusy-Ba01on32b.txt`), w logu
(`run_20261202_040353_B.log`) jedna linia „co-op OFF … no co-op hook”, 0 `[ERROR]` — haki WP-32b zakłada tylko
`Coop::Install()`. Lustra A i B mają na końcu ON `92C77589…` z `coop_A.ini` / `coop_B.ini`.

## 7. Czy to tłumaczy rozjazd HB (R25)?
**Raczej nie.** HB (test LAN 3, takt 2625 epoki 2): różny tylko **rdzeń**, hasz lekki 24 następnych taktów równy, potem
87 różnic na ~230 taktów z rdzeniem, bez ciągłej serii (`docs\coop\WP-LAN-3.md` §1).
- **Klawisze „cała drużyna”** były już wcześniej poleceniami, wykonywanymi tak samo u obu (ruszały cudzych bohaterów, ale
  identycznie) — rozjazdu dać nie mogły.
- **Przycisk `+0x5FC`** zmienia stan i animację bohatera — WP-12: próba kontrolna dała od razu inny hasz **lekki** i rdzeń
  (części: bohater, sekwencje). **Akcja upuszczona na portret** rusza bohatera (droga, animacja, akcja) — też hasz lekki,
  trwale. HB miał hasz lekki równy, więc żadna z tych dróg nie pasuje do jego śladu.
- Lokalne skutki samego kliku (pola panelu `+0xCAA..+0xCB2`, kursor listy zaznaczenia) — bariera w h2 przy trzech
  prawdziwych klikach: 0 zmian lekkiego i rdzenia między taktami, więc i ten kanał odpada.
Przyczyna HB zostaje w R25 — dane z pierścienia `coop_div_*` następnego testu LAN (WP-42). Po WP-32b te drogi na pewno nie
dadzą rozjazdu w kolejnych testach.

## 8. Decyzje (użytkownik śpi — według domyślnych planu)
1. **Klawisze „cała drużyna” = bohaterowie trzymani przez gracza, bez wolnych** (§5.3: polecenie działa na zaznaczenie
   gracza; WP-32 decyzja 5 porzuca polecenia o wolnym bohaterze). Skutek: gracz **sam w sesji** rusza tym klawiszem tylko
   zaznaczonych (w grze jednoosobowej — wszystkich). Zmiana na „trzymani + wolni” to jeden warunek w `HeldInParty`.
2. **Rozwinięcie na bohaterów** (zdarzenie „na bohatera” raz na każdego), nie podmiana wektorów drużyny na czas polecenia —
   tylko drogi gry, bez ryzyka indeksów drużyny w sekwencjach; 8(0, slot) „nikt nie ma slotu” (zawsze cała drużyna) nie
   powstaje.
3. **Przycisk `+0x5FC` tylko na własnym bohaterze**; wolny — odmowa (bez podpowiedzi na ekranie: podpowiedź WP-50a pokazuje
   trzymającego, a wolnego nikt nie trzyma).
4. **Cel upuszczenia — każdy bohater drużyny** (plan §5.3 / §12 „do potwierdzenia” pkt 1, jak cel akcji w świecie).
5. **Kontrola przed wysłaniem i przy wykonaniu** — odmowa od razu z podpowiedzią, a wykonanie decyduje tak samo na każdej
   maszynie (tabela mogła się zmienić w D taktach).
6. **Panel `0x005D7530` w takcie u wszystkich** (jego stan jest w zapisie), nie u klikającego.
7. Gdyby haki się nie założyły (inny `Game.exe`): błąd w logu, drogi zostają lokalne — zablokować się ich wtedy nie da
   (blokada też wymaga haka), a polecenie HUD z sieci jest pomijane z powodem. Tożsamość `Game.exe` w `HELLO` sprawia, że
   dotyczyłoby to obu maszyn naraz.

## 9. Ograniczenia
1. **Przycisk `+0x5FC` prawdziwym kliknięciem — nie sprawdzony** [N]: na F2 żaden bohater nie jest w stanie przycisku
   (WP-12 §7 pkt 2). Test woła tę samą funkcję co hak (`co hudbtn` → `CaptureHud`); stan przycisku robi `co hudstate`
   (flaga i `0x005D73D0` jak kod bohatera) w etapie 400 u obu. Rozpoznanie miejsca `0x005D8358` to ta sama mechanika co
   `0x005DA170`, sprawdzona prawdziwym klikiem [Z].
2. **Dokończenie upuszczenia** (`0x004A1900` / `0x0046BB80`) nie wystąpiło: klik laboratorium nie spełnił warunków puszczenia
   `0x005D7EF9..` (tak samo jak bez co-op — `0x004E17C0` nie rusza pól panelu) [K].
3. Podpowiedź przy wolnym bohaterze — brak (decyzja 3).
4. `coop_attack` `kindHud` — inny kod odmowy (§3).

## 10. Paczka, pliki gracza
- **Paczka** `release\coop\SherwoodCoopLAN.zip` (`tools\coop_lan.ps1`): 772 374 B, SHA-256 `C763F71C332CF49A…`, 8 plików,
  `pliki\winmm.dll` = `92C775896B3C1189…`, `lan.json` wp „WP-32b”, nowe zdania w `CZYTAJ.txt`. **Protokół 8 — oba komputery
  muszą mieć tę paczkę.** Próby na sucho (`-Proba`) nie robiłem: `lan.ps1` bez zmian, a sesję dwóch graczy tej budowy
  sprawdziły h1 / h2.
- Pliki gracza: `tools\out\coop\wp32b\user_files_before.txt` = `user_files_after.txt` (23 pliki; `winmm.dll` 1.3.8
  `7C8AB69E…`, INI bez `[Coop]`). Od wzorca `wp10b` różni się 6 linii — gra gracza zmieniła je przed tym pakietem (zapisy,
  log, INI); `Data\Savegame_coop` jest z testu LAN użytkownika (2026-12-01 22:24–23:08), nie z tego pakietu.
  `tools\deploy.ps1`, `src\build` (poza MinHookiem czytanym przez CMake) i `htest.ps1` nieużywane; nic nie commitowane ani
  pobierane; instancje kończone po PID przez laboratorium; na końcu żaden `Game.exe`.
