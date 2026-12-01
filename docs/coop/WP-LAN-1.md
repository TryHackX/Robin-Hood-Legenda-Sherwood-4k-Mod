# WP-LAN-1 — pierwsza próba dwóch ludzi w sieci domowej: sesja z `[Coop]` bez harnessu, paczka, napis stanu (2026-12-01)

Cienki, bezpieczny wycinek WP-50 (strona F10) i WP-40/41, żeby użytkownik mógł rano zagrać PC (gospodarz) + laptop
(klient). Instrukcja dla użytkownika: `docs\coop\TEST_LAN_PL.md`. Oznaczenia jak w planie: [K] z kodu, [Z] zmierzone,
[N] niesprawdzone. Wyniki: `tools\out\coop\wplan1\` i `tools\out\coop\lab\`. Nic nie zostało zatwierdzone (commit robi
sesja główna).

**Wynik:** przepływ z INI działa end-to-end w laboratorium (127.0.0.1): gospodarz otwiera sesję przy swoim poziomie i
trzyma takt 0, klient łączy się sam z menu głównego (próby co 3 s), SYNC, obaj grają scenariusz dwóch graczy — hasz lekki
i `core` równe w każdym takcie. Paczka `release\coop\SherwoodCoopLAN.zip` przechodzi próbę na sucho na czystych kopiach
(ukrycie, cisza, pliki przywrócone, wyniki bez nazw i ścieżek), także przerwaną próbę z `PRZYWROC`. A0.1 — §4.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_lan.h`, `.cpp` (nowe) | moduł „lan”: `[Coop] AutoSession` — gospodarz: sieć jak `co host` w puls 450, gdy jego poziom jest (kontekst Live), najpóźniej w etapie taktu **255** `kLanStart` (przed 260, który inaczej zacząłby epokę gospodarza samego); pierwsza epoka czeka na gracza (`Session::SetHoldForPlayer`). Klient: w menu głównym (`Sync::MainMenuUp`) sieć jak `co join` (`[Coop] Address`), po nieudanej próbie znowu po 3 s; przestaje przy odmowie, która sama nie minie (złe hasło — 3 złe = ban adresu na 10 min u gospodarza —, inna wersja/protokół, `REJECT`, brak hasła, proces z uprawnieniami admina). Napis stanu (właściciel punktu fasady `DrawOverlay`): jedna linia `SettingsMenu::DrawLabel`, góra-środek obrazu prezentera, poniżej linii FPS, skala 2 od 1000 px wysokości; tekst budowany w pulsie co 100 ms, zmiana rodzaju napisu idzie do logu `Coop: lan - status: …`. Polecenie `co lan`. |
| `src\coop\coop_session.h`, `.cpp` | `LanState` / `GetLanState` (rola, nasłuch, gracze w uzgodnieniu / przyjęci / utraceni, epoka, członkowie, D, RTT, SYNC w toku, czekanie bramki, ostatni koniec sieci: rodzaj, powód, tekst), `StartNet(host)` (= `NetStart` na wątku gry), `SetHoldForPlayer`; w `HostTryStart`: **trzymanie taktu 0 dla pierwszego gracza** (zamiast epoki samemu; `WELCOME` daje ofertę tej samej bramce) i **poziom bez wczytania** (misja zaczęta, nie wczytana) → `AskResync(SR_START)` — zapis `CoopSync` i wczytanie w miejscu (§5.2; wcześniej gospodarz trzymał takt bez końca); klasyfikacja końca sieci (`JoinFailed` / `Left` / `REJECT` / niezgodny `WELCOME` / odmowa `Host`/`Join`). |
| `src\coop\coop_sync.h`, `.cpp` | `MainMenuUp()` — obiekt menu głównego żyje (jego vtable) i nie ma poziomu. |
| `src\coop\coop.h`, `coop.cpp` (pliki wspólne, linie WP-INT) | `Settings::autoSession` (`[Coop] AutoSession`, domyślnie 1, w trybie testowym 0; `SHERWOODFIX_COOP_AUTO`), `BindAddress` jako druga nazwa `Bind`, `*` = wszystkie adresy; linia `Lan::Install()` po `Session::Install()`; linia logu startu. |
| `src\coop\coop_tick.h` (wspólny) | priorytety `kLanStart = 255`, `kPulseLan = 450`. |
| `src\CMakeLists.txt` | `coop/coop_lan.cpp` (tylko budowa ON). |
| `tools\coop_lab.ps1` | `-Pair … -Auto` (oba z `SHERWOODFIX_COOP_AUTO=1`, bez `co host` / `co join` / `hold` / `co go`; sprawdzenia `noListenBeforeLevel`, `listen127` z logu gospodarza, `autoJoin`; `co lan` i `shotout` na końcu); w `.pscn` także `shotout NAZWA`. |
| `tools\coop_lan.ps1` (nowy) | buduje paczkę; `-Proba` = próba na sucho na czystych kopiach (`coopmirror\lanhost`, `coopmirror\lanclient`). |
| `tools\coop_lan\` (nowe) | `lan.ps1` (ASCII, maszyneria zestawu WP-14: szukanie i sprawdzenie gry GOG, dziennik `_robocze\stan.json`, kopia i przywracanie w `finally`, tryb kopii dla `Program Files`), `URUCHOM_HOST.cmd`, `URUCHOM_KLIENT.cmd`, `PRZYWROC.cmd`, `CZYTAJ.txt`. |

Poza dozwolonymi plikami — nic (prezenter i `settings_menu` bez zmian: punkt fasady `Coop::DrawOverlay` istniał od WP-00,
`SettingsMenu::DrawLabel` jest publiczny).

## 2. Przepływ [K + Z]

**Gospodarz** (`Enabled=1`, `Role=host`, `AutoSession=1`, `Port`, `Password`, `Bind`/`BindAddress`): menu główne — napis
„CO-OP GOSPODARZ: WCZYTAJ ZAPIS MISJI - SESJA OTWORZY SIE SAMA”, sieci brak (sprawdzenie `noListenBeforeLevel`). Wczytanie
(menu, `co load`) → bramka 250 (H0) → etap 255: sieć (`listening on 127.0.0.1:28100 … loopback only (test mode)`; poza
trybem testowym `Bind`, puste = wszystkie adresy) → 260: `the host holds level tick 0 … for the first player`. Wczytanie
punktu „Continue” otwiera potem menu pauzy (pętla okna, takty stoją) — `WELCOME` przychodzi w pulsie, ofertę daje
pierwszy takt po zamknięciu menu (napis „GRACZ POLACZONY - ZAMKNIJ MENU PAUZY (KONTYNUUJ)”). Oferta → SYNC (WP-22) →
epoka 1 z graczami 0,1 → „CO-OP: GRA - D=3, PING n MS”; czekanie bramki ≥ 0,6 s → „CZEKAM NA DRUGIEGO GRACZA (n S)”.
Pierwsza epoka z klientem zdejmuje trzymanie (kolejne wczytania gospodarza = zwykły SYNC; po odejściu klienta gospodarz gra
sam).

**Klient** (`Role=join`, `Address`, `Port`, `Password`): menu główne → próba (`joining failed: ConnectFailed/10061`, dopóki
gospodarz nie słucha — „GOSPODARZ JESZCZE NIE CZEKA”) → co 3 s → `WELCOME` → „POLACZONO - CZEKAM NA GOSPODARZA” →
`SYNC_BEGIN` + plik → wczytanie z menu bez kliknięcia → (menu pauzy z pliku Continue: „W MENU PAUZY KLIKNIJ KONTYNUUJ”) →
`SYNC_READY` → `SYNC_GO` → epoka.

## 3. Pomiary

Każdy start poprzedzony `Get-Process Game` (strażnik laboratorium i skryptów); gry użytkownika nie było. Tylko lustra
(A, B, `lanhost`, kopia klienta w `lanclient`), każde z własnym katalogiem roboczym; sieć wyłącznie 127.0.0.1; cisza —
`audio_check.ps1` „no audio session” przy każdej instancji; instancje kończone po PID (skrypty: `quit`, potem PID).

| Co | Przebieg | Wynik | Dowód |
|---|---|---|---|
| Przepływ z INI w laboratorium | `-Pair -Auto -Names A,B -Fixture F2 -LoadSlot Continue -HostRec -Session lan3 -PairScenario f2_lock -Ticks 1200`, hasz pełny co takt (scenariusz WP-32: każdy bierze swoich, remisy, odmowy klawisz / klik / ramka, odznaczenie i przejęcie) | **PASS** — `noListenBeforeLevel`, `listen127`, `autoJoin` PASS; klient dołączył sam; epoka 1 gracze 0,1; 1 203 / 1 205 taktów, 0 czekań; `-Strict`: lekki równy w 1 344, `core` w 1 343 wspólnych taktach | `tools\out\coop\lab\pair_20261201_030431_lan3_play.txt`, `verdict_20261201_030556_lan3_Arec-Blan3-c-rec.txt` (wcześniej to samo na budowach pośrednich: `…023329_lan1…`, `…025440_lan2…`) |
| Próba na sucho paczki | `tools\coop_lan.ps1 -Proba -ProbaTakty 1200`: host na miejscu w `coopmirror\lanhost` (pliki gry z A, zapisy F2, kopia INI i `winmm.dll` użytkownika jako „jego” — INI 2560 × 1440 z HD), klient w trybie kopii z lustra B (tylko czytane); obie paczki z ZIP-a | **PASS** — oba skrypty kod 0, „Proba na sucho: PASS (epoka z oboma graczami, zero roznic haszy)” (`co ls mismatches=0` po 1 200 taktach); log: `co-op ON ([Coop] Enabled=1, ini)`; pliki i wpisy folderu hosta przed = po; folder B przed = po; kopia gry klienta usunięta; WYNIK bez nazwy użytkownika, komputera, ścieżek i hasła; cisza obu | `tools\out\coop\wplan1\proba_20261201_030601.txt` (+ `_host.txt`, `_client.txt`), `proba_console_final.txt` |
| Przerwana próba | `interrupt.ps1`: skrypt hosta zabity po PID przy działającej grze, potem `lan.ps1 -TylkoPrzywroc` | **PASS** — gra zatrzymana po PID z dziennika, pliki i wpisy przed = po, dziennik usunięty | `tools\out\coop\wplan1\interrupt.txt` |
| Napis stanu | `shotout` 1280 × 720 (A, B) i 2560 × 1440 (INI użytkownika, linia FPS włączona) | widoczny, góra-środek; pierwsza wersja (y = 6) nachodziła przy 1440 na linię FPS — przesunięta na y = 28 × skala | `tools\out\coop\wplan1\status_A.png`, `status_B.png`, `status_host1440.png` |

Budowy (`tools\out\coop\wplan1\build.ps1`, linia §8.1, 0 ostrzeżeń): ON `tools\out\coop\build` — **końcowa
`6FBA4E47E360F974…`** (1 362 944 B; w paczce, w lustrach A i B); pośrednie `61EFFA06…` (lan1), `84B4DC17…`, `D55BDB4C…` (lan2,
A0.1 ON pierwszy raz) różnią się tylko napisami i miejscem linii. OFF `tools\out\coop\build_off` — `DE529DAB5894D08F…`
(886 784 B; źródła budowy OFF bez zmian). Paczka: `release\coop\SherwoodCoopLAN.zip`, **718 294 B**, 8 plików, SHA-256
`727733D9…` (próba na sucho na tym ZIP-ie).

## 4. A0.1

**PASS na obu budowach** (`tools\out\coop\wplan1\a01.ps1` = skrypt WP-32, znaczniki `a01offlan` / `a01onlan`; wyniki
`a01_final.txt`, `a01_final_on.txt`). OFF `DE529DAB…`: `-Smoke` PASS (A 528, B 552 taktów, `smoke_20261201_025903.txt`),
powtórka `m1` ↔ `A/busy` `-Strict` PASS (`verdict_20261201_030135_m1_Abusy-Ba01offlan.txt`). ON końcowa `6FBA4E47…` z
`Enabled=0`: `-Smoke` PASS (529 / 555, `smoke_20261201_030734.txt`), `m1` `-Strict` PASS
(`verdict_20261201_031010_m1_Abusy-Ba01onlan.txt`); w logu przebiegu (`run_20261201_030832_B.log`) jedna linia `Coop:`
(„co-op OFF … no co-op hook”), 0 linii `Coop: lan`, 0 `[ERROR]` — `Lan::Install` woła tylko `Coop::Install()` z włączonym
co-op. To samo PASS na `D55BDB4C…`. Lustra A i B mają na końcu ON `6FBA4E47…` z `coop_A.ini` / `coop_B.ini`. Zrzuty
elementów z powtórek A0.1 (2 × 44 MB) i klatki BMP przebiegów skasowane po jawnej liście (`deleted_dumps.txt`).

## 5. Pliki gracza

`user_files_before.txt` = `user_files_after.txt` (w `tools\out\coop\wplan1\`) = wzorzec
`tools\out\coop\wp10b\user_files_after.txt` (23 pliki: `winmm.dll`, INI, log, `DATA\Savegame`, `Campaign.bck` … — **bez
zmian**); `hd\`: 3 786 plików, 23 980 867 667 B, najnowszy 2026-11-23 — przed = po (`hd_before.txt`, `hd_after.txt`); w
katalogu gry nie ma `Data\Savegame_coop`; do katalogu gry nic nie skopiowano (z niego czytane: INI, `winmm.dll`, log jako
„pliki gracza” próby w `coopmirror\lanhost`). `tools\deploy.ps1`, `src\build` (poza MinHookiem czytanym przez CMake) i
`htest.ps1` nieużywane; nic nie zatwierdzone, nic nie pobrane; na końcu żaden `Game.exe`.

Zostaje do ponownej próby: `coopmirror\lanhost` (czysta kopia gry, ok. 1,2 GB; z kopią INI / `winmm.dll` / logu użytkownika),
`coopmirror\lanclient` (paczka klienta z ostatnim WYNIK).

## 6. Znane ograniczenia (do TEST_LAN_PL §4)

1. **Nasłuch na wszystkich adresach i Zapora Windows** [N]: dziś w nocy tylko 127.0.0.1 (zakaz okna Zapory). Profil sieci PC
   to **Public** (`Get-NetConnectionProfile`) — instrukcja każe przełączyć na „Prywatna” albo zezwolić w oknie Zapory.
   Pierwsze połączenie przez prawdziwą sieć, IPv6, NAT — niesprawdzone.
2. **Menu pauzy po wczytaniu „Continue”** u gospodarza i klienta trzeba zamknąć ręcznie; gospodarz czeka na `SYNC_READY`
   klienta najwyżej 90 s, potem epoka idzie bez niego (`PARK`) — wtedy pomaga ponowne wczytanie zapisu na PC.
3. Z planu (WP-40/41/32): okna i menu Esc zatrzymują obu, brak fokusu zatrzymuje drugiego, klawisze „cała drużyna” ruszają
   cudzych bohaterów, przycisk panelu `+0x5FC` zmienia symulację lokalnie, obóz / start misji z mapy kampanii poza co-op,
   odejście klienta w epoce zatrzymuje bramkę gospodarza (decyzja WP-43).
4. **Poziom bez wczytania** (misja zaczęta, nie wczytana) idzie przez `AskResync(SR_START)` [K] — nie sprawdzone w grze.
5. Laptop bez HD (folder `hd\` nie jest kopiowany); wydajność laptopa przy INI wydania (2560 × 1440 wewnętrznie) [N].
6. Napis stanu bez polskich liter (czcionka panelu); zajmuje punkt `DrawOverlay`, który przejmie strona WP-50.
