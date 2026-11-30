# WP-21b — Dwie instancje: lockstep przez sieć (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: transport `coop_net` (WP-02) w DLL, sesja z prawdziwym łączem — uzgodnienie
(`HELLO` / `WELCOME` / `REJECT`), `SYNC_READY` / `SYNC_GO` z H0 (`core` + kamera sesji z `Sync::LastLoad()`), ramki `INPUT`
przez TCP, wymiana haszy w ramkach — oraz tryb `-Pair` w `tools\coop_lab.ps1`. Oznaczenia jak w planie: [K] z kodu,
[Z] zmierzone, [N] niesprawdzone. Wyniki: raporty i werdykty w `tools\out\coop\lab\` (niżej same nazwy plików), pliki
sesji w `coopmirror\<A|B>\tools\out\harness\`, pomocnicze w `tools\out\coop\wp21b\`. Nic nie zostało zatwierdzone (commit
robi sesja główna).

**Wynik: A2.1 PASS** (dwa przebiegi), postój jednej instancji wstrzymuje drugą i obie doganiają — PASS, złe hasło
odrzucone — PASS, zabicie procesu klienta nie wywraca gospodarza — PASS, A0.1 na obu budowach — §4.3.

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_session.h`, `coop_session.cpp` | sesja z transportem: `co host` / `co join` (wskaźnik `Net`, nigdy obiekt statyczny), reguły typów, uzgodnienie, `SYNC_READY` / `SYNC_GO` / `SYNC_ABORT` / `PARK`, ramki przez `Net::Send` / `Poll` → `OnInput(slot)`, okno ramek transportu = `Lockstep::Window()`, puls 100 `kPulseNet` (dławiony do 1 ms), polecenia `co host|join|leave|net|lag|freeze`; publiczne `LocalPlayer()`, `Shutdown(why)`. Kod WP-21a (wirtualny partner, nadrabianie, plik `_ls.txt`) bez zmian w działaniu, gdy sieci nie ma |
| `src\coop\coop_cmd.h`, `coop_cmd.cpp` | `Cmd::LocalPlayer()` = `Session::LocalPlayer()` (było stałe 0): u klienta wejście lokalne to gracz 1, polecenia gospodarza (gracz 0) są dla niego zdalne — nie przesuwają kamery lokalnej, nie wyrównują żywego tłumacza |
| `src\coop\coop.cpp` (WP-INT) | zmienne testowe `SHERWOODFIX_COOP_ROLE` (`host` / `join`) i `SHERWOODFIX_COOP_PASSWORD` (hasło do `[Coop] Password`, bufor czyszczony, w logu tylko „set / none”); komentarz przy `Session::Install()` |
| `src\coop\coop.h` (WP-INT) | komentarz listy zmiennych testowych |
| `src\CMakeLists.txt` | `coop/coop_net.cpp` na liście budowy ON; `ws2_32 bcrypt delayimp`, `/DELAYLOAD:ws2_32.dll /DELAYLOAD:bcrypt.dll` — tylko w gałęzi `SHERWOODFIX_COOP` |
| `tools\coop_lab.ps1` | tryb `-Pair` (gospodarz + klient, opis w nagłówku), `-SessionB` w `-Verdict` (przebieg B pod inną nazwą sesji, `--name-b`), w `-Verdict` porównanie kolumny `light=` (`Compare-HashColumn`) i `core` haszu pełnego z `_deep.txt` (`Compare-DeepCore`), zmienne tylko dla jednej instancji (`$script:InstanceEnv`), `SHERWOODFIX_COOP_ROLE` / `_PASSWORD` nigdy nie dziedziczone |
| `src\coop\coop_net.*`, `coop_proto_*.h`, `coop_lockstep.*` | **bez zmian** (`coop_net` wpięty tylko listą źródeł i opcjami linkera) |

Budowy (`tools\out\coop\wp21b\build.ps1`, linia z §8.1): 0 ostrzeżeń kompilatora i linkera (`build_on.log`, `build_off.log`).

| Budowa | Katalog | SHA-256 | Rozmiar |
|---|---|---|---|
| ON | `tools\out\coop\build` | `6613E1F5C9CAE2AB9C4E4B2C6C9546713F593C092317EBA2CFE82A29D3EC0866` (każdy przebieg §4) | 1 243 648 B |
| OFF | `tools\out\coop\build_off` | `26665DFE6D33B20A0E4FBD600E96F60E2C0B45FE1BD9DB299545C4FCDE0A322C` | 886 784 B (jak WP-21a) |

[K] `dumpbin /imports` ON: `WS2_32.dll` i `bcrypt.dll` w sekcji **delay load imports** (ładowane dopiero przez `Host()` /
`Join()` → `WSAStartup`; `bcrypt` — w wątku sieci), `ADVAPI32.dll` zwykły import jak w OFF. OFF: te same importy co dotąd
(bez `WS2_32` / `bcrypt`), w mapie 0 symboli `@Coop@@`. Mapa ON: 0 inicjatorów dynamicznych (`??__E`) modułów co-op
(`kRules` jest `constexpr`, stan sesji to zwykłe tablice i wskaźniki).

## 2. Jak to działa

**Start sieci** [K]. `co host` / `co join [ADDR] [badpass]` (wątek harnessu) zostawiają prośbę; puls 100 (wątek gry) robi
resztę: przy pierwszym starcie `new Net` + `SetTypeRules` (typy niżej), tożsamość maszyny (CRC-32 i rozmiar własnego
`winmm.dll`, `Game.exe`: rozmiar, znacznik czasu PE, CRC-32 z bajtem `0x116` jako 0; słowo x87, CPU), koniec epoki
grającej w pojedynkę, **okno ramek zaparkowane przed `Host()` / `Join()`**. `NetConfig` z `[Coop]` (`Port`, `Bind`,
`Password`, `MaxPlayers`, `Address`, `AllowElevated`) i zmiennych testowych; **w trybie testowym `loopbackOnly`, nasłuch na
`127.0.0.1`, klient tylko na adresy pętli zwrotnej** (domyślnie `127.0.0.1`). Poza trybem testowym `Bind` z INI (dla gry przez
internet w późniejszym pakiecie) [N]. `co leave` / `Session::Shutdown(why)` — `Net::Shutdown(200)` (BYE, kolejka wychodzi),
obiekt zostaje do ponownego użycia, nigdy nie jest kasowany.

**Komunikaty sesji** (typy aplikacji 0x30–0x36, dodatek B; stałe rozmiary, każdy sprawdzony przez transport regułą
kierunku i długości, a potem pole po polu): `0x30 HELLO` K→G 112 B (wersja protokołu sesji 1, ostatnia epoka, CRC i rozmiar
`winmm.dll`, rozmiar / znacznik / CRC `Game.exe`, x87, D klienta — niewiążące, nazwa, CPU); `0x31 WELCOME` G→K 40 B (numer
gracza, D0, N haszu pełnego, nazwa gospodarza); `0x32 REJECT` G→K 3–202 B (powód 1 wersja / 2 budowa / 3 `Game.exe` /
4 stan, tekst po polsku bez znaków diakrytycznych), po nim `DropPeer`; `0x33 SYNC_READY` K→G 72 B (wczytanie: numer,
rozmiar, CRC, H0 `core` / kamera / `total`, takt H0, ostatnia epoka, nazwa slotu); `0x34 SYNC_GO` G→K 40 B (epoka, maska
graczy, D0, N, ziarno = 0 — „bez zmiany”, H0 gospodarza, CRC i rozmiar jego pliku); `0x35 SYNC_ABORT` G→K 24 B (H0 różne);
`0x36 PARK` G→K 4 B. `INPUT` (0x20) z regułą WP-20: oba kierunki, `kNetWindowed | kNetStamp | kNetRelay`, 16–8 928 B,
numer gracza na offsecie 6. Gospodarz bez `HELLO` przez 10 s → `DropPeer`.

**Start epoki** [K, Z]. Z siecią etap 260 nigdy nie zaczyna epoki sam:
- klient, gdy bramka wczytania przepuściła próbę (po `co go`, `PostInitialize` i H0), wysyła raz na wczytanie
  `SYNC_READY` i trzyma takt 0;
- gospodarz trzyma takt 0, dopóki **każdy połączony klient** nie przyśle `SYNC_READY` z H0 `core` i kamerą równymi jego
  własnym (`Sync::LastLoad()`); różne → `SYNC_ABORT` i dalej czeka (ponowienie — WP-22). Potem `BeginEpoch` (epoka nowsza od
  jego i od „ostatniej epoki” każdego członka — rdzeń odrzuca starszą), okno, `SYNC_GO` do członków (`PARK` do połączonych
  spoza epoki), `Sync::Go()` (bez skutku — patrz §5 pkt 1) i od razu próba taktu 0;
- klient bierze `SYNC_GO` w pętli `Poll` i **zaczyna epokę, zanim zdejmie następny komunikat** (sprawdza: H0 gospodarza =
  jego H0 tego wczytania, maska z gospodarzem i z nim, D0 1..15). Gdy się nie da teraz (takt w toku, inna faza), `SYNC_GO`
  czeka, a `Poll` stoi — ramki nowej epoki nie trafią na zaparkowane okno (transport wyrzuciłby je po cichu jako starsze).
- N haszu pełnego (`core` co N taktów w haszu lockstepu) jest gospodarza — z `WELCOME` / `SYNC_GO`; klient używa go w epoce
  niezależnie od własnego `SHERWOODFIX_COOP_LSDEEP` (w przebiegach klient miał 7 — `co ls` `every=7 N=25`, 0 różnic).

**Ramki** [K]. `SetOurWindow()` ustawia teraz także `Net::SetFrameWindow` (wszystkie miejsca WP-21a: po `Attempt` przed
wysłaniem, po `Complete`, po `BeginEpoch` / `EndEpoch`, zaparkowane przed `Join`). `SendOurs()`: gospodarz — `Send(slot)` do
każdego członka epoki (nie `kNetAll`), klient — do gospodarza. `Exchange()` z siecią = `NetPump`: `OnInput(dane, slot)`
(u klienta slot 0); `Rejected` → gospodarz `DropPeer`, klient kończy epokę. `LinkLost` u klienta kończy epokę od razu (okno
zaparkowane); po `LinkRestored` klient wysyła `HELLO` znowu (powrót do epoki — WP-22). Zdarzenia transportu (`PeerJoined`,
`PeerLost`, `PeerRestored`, `PeerLeft`, `Listener*`, `Joined`, `JoinFailed`, `Left`, `Fatal`) — log `Coop: session - …`,
dziennik transportu — `Coop: net - …` (poziom 2 → `[ERROR]`, 1 → `[WARN]`). Wirtualny partner przy sieci wyłączony.

**Polecenia** [K, Z]. Etap 400 jak w WP-21a: elementy rdzenia w jego kolejności. `coop_cmd` ma obiekt tłumacza tylko gracza 0
(`g_nPlayers = 1`), więc **u klienta polecenia gospodarza (gracz 0) wykonują się na tym obiekcie**, a polecenia gracza ≠ 0
są pomijane na każdej maszynie tak samo (WP-31a). `Cmd::LocalPlayer()` u klienta = 1.

**Laboratorium `-Pair`** [K]. Gospodarz = pierwsza nazwa, klient = druga; zmienne tylko dla swojej instancji
(`SHERWOODFIX_COOP_ROLE`, `_PORT`, `_PASSWORD` — wartość testowa skryptu, `-Password` zmienia; klient `_ADDR=127.0.0.1`;
`-HostEnv` / `-ClientEnv`). Kolejno: zapisy z zestawu, start obu, w menu głównym `co play <s> <tag>` u gospodarza (jego
powtórka zasila lockstep) i `co rec <s2>` u klienta (pliki haszu, bez wejścia), `co host`, sprawdzenie gniazd nasłuchu
(`Get-NetTCPConnection`), opcjonalnie `co join badpass`, `co join`, `co load <slot> hold` u obu, „Kontynuuj” menu pauzy
(punkt F1 otwiera je także po `co load` — §5 pkt 2), `co go` u obu, czekanie na H0 i epokę, takty z postojami `co stall`
w zadanych taktach, stan końcowy, cisza (`audio_check.ps1`), opcjonalnie zabicie klienta po PID, `co stop`, zatrzymanie po
PID. Raport `pair_<data>_<s>_<tag>.txt`, logi `pair_<data>_<A|B>.log`.

## 3. Haki, etapy, puls

Haków w grze — **brak** nowych. Etapy jak w WP-21a (100, 200, 260, 900; przebieg 680); **nowy puls 100 `kPulseNet`**
(prośby poleceń, `Poll` co ≥ 1 ms z budżetem 256 zdarzeń, termin `HELLO`); puls 200 — już tylko wirtualny partner i
zgłoszenia. Miejsca: etapy 30 z 32, pulsy 4 z 16. Polecenia: `co host`, `co join [ADDR] [badpass]`, `co leave`, `co net`,
`co lag MS [JITTER]` (`SetSimLag`), `co freeze MS` (`DebugStall`), `co nethelp`; `co ls` pokazuje `me=`, `net=`, `N=`,
`netHeld=`. Zmienne testowe: `SHERWOODFIX_COOP_ROLE`, `SHERWOODFIX_COOP_PASSWORD` (plus dotychczasowe `_ADDR`, `_PORT`).

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (i strażnikiem `coop_lab.ps1`: żaden `Game.exe` spoza `coopmirror\`) — gra
gracza nie działała ani razu. Tylko lustra A / B z własnym katalogiem roboczym, 1280 × 720, bez HD, takt 40 ms; instancje
kończone po PID (klient w teście zabicia — `Stop-Process -Id`). Sieć: wyłącznie `127.0.0.1:28100` (raport:
`listening sockets on port 28100: 127.0.0.1:28100`). Hasz pełny co takt do `_deep.txt` (`SHERWOODFIX_COOP_DEEPEVERY=1` u obu).

### 4.1 Kryteria

| Kryterium | Przebieg | Wynik | Dowód |
|---|---|---|---|
| **A2.1** — dwie ukryte instancje przez 127.0.0.1, wspólny start `co load Continue hold` z menu głównego (F1), polecenia tylko u gospodarza (powtórka N1 `n1v`), ≥ 2 000 taktów, hasze równe w każdym takcie | `h21`: A gospodarz `co play n1v h21`, B klient `co rec n1v-c` | **PASS** — H0 równe u obu: `core 81CD46CD90798131`, kamera `8EE46C28C266EECE` (total `C5DEDAB8…` też; to samo `core` co `l1a` WP-21a); epoka 1 = takt poziomu 0 u obu. Werdykt `-Strict` na 2 200 wspólnych taktach: `all`, `humans`, `holdrand`, `logic`, `n`, `ctr`, **hasz lekki `light=` w każdym takcie**, **`core` haszu pełnego w każdym takcie** — identyczne; losowania wspólnego generatora 2 847 = 2 847. W samym lockstepie: gospodarz porównał 2 206 haszy klienta, klient 2 208 haszy gospodarza (lekki + `core` co 25) — **0 różnic**. Klient wykonał 150 poleceń gospodarza: linie X i R 150 / 150 identyczne z gospodarzem (powtórka gospodarza = nagranie: `compared=150/150 misX=0 misR=0`) | `pair_20261130_180825_n1v_h21.txt`, `verdict_20261130_181136_n1v_Ah21-Bn1v-c-rec.txt`, `coop_n1v_h21_*` (A), `coop_n1v-c_rec_*` (B) |
| (powtórzenie) | `h22`: to samo, inne postoje | **PASS** — 2 325 wspólnych taktów: wszystkie klucze, `light=`, `core` identyczne; 2 986 losowań | `pair_20261130_181159_n1v_h22.txt`, `verdict_20261130_181420_n1v_Ah22-Bn1v-c2-rec.txt` |
| **Postój jednej instancji wstrzymuje drugą, obie doganiają** | `h21`: `co stall 3000` u B (takt 603), u A (1 413); `h22`: 4 000 ms u B (904), 2 500 ms u A (1 706) | **PASS** — druga instancja staje (zgłoszenia `Stall` po 1 s → `StallEnd`: `h21` 2 887 / 2 802 ms, `h22` 3 844 / 2 322 ms), potem wstrzymana dogania: takty z pętli nadrabiania bez klatki (`_ls.txt`: `b=1 cu=1`, np. B 906–907 w `h22`; `catchUpTicks=2` u każdej); hasze dalej równe | raporty jw., `coop_n1v-c2_rec_ls.txt` (B), `coop_n1v_h22_ls.txt` (A), logi `pair_*_A.log` / `_B.log` |
| **Złe hasło odrzucone** | `co join badpass` przed właściwym | **PASS** (oba przebiegi) — klient `JoinFailed(AuthFailed)` po 231 ms („zle haslo albo gospodarz odrzuca polaczenia”), sieć klienta zamknięta; gospodarz: `accepted=1 authOk=0 badMac=1`, w logu „attempt from 127.0.0.1 refused: wrong password (1 from this address, 1 in total)”; zaraz potem właściwy `co join` — `WELCOME` | raporty (`CHECK badPassword: PASS`) |
| **Zabicie procesu klienta nie wywraca gospodarza** | po taktach: `Stop-Process -Id` klienta | **PASS** (oba) — gospodarz żyje, odpowiada (`stat`), `PeerLost(Reset)` → `peer1=lost`, nasłuch wraca tylko dla powracającego, bramka czeka (`Stall` → `StallTimeout` po 5 s, takt silnika stoi), 4 nieudane `Send` (`NotConnected`) zgłoszone w logu; w logu gospodarza 0 `[ERROR]`, 0 `EXCEPTION` | raporty (`CHECK killClient: PASS`) |
| N haszu pełnego wszędzie to samo | klient z `SHERWOODFIX_COOP_LSDEEP=7` | **PASS** — klient użył N = 25 gospodarza (`co ls`: `N=25`, `every=7`), 0 różnic | raporty (`end co ls`) |
| Cisza | `audio_check.ps1` | „no audio session” u A (oba przebiegi) i u B (`h22`; w `h21` klient został zabity przed sprawdzeniem — kolejność poprawiona) | raporty |
| **A0.1** | `a01.ps1` (procedura §6.1, znaczniki `a01offwp21b` / `a01onwp21b`) | §4.3 | `a01_final.txt` |

Pierwsza próba (`pair_20261130_180554_n1v_h21.txt`) — **przerwana**: uzgodnienie i złe hasło przeszły, ale epoka nie
ruszyła — punkt „Kontynuuj” F1 po `co load` z menu też otwiera menu pauzy (stos gospodarza w `0x00512310`), jego pętla
trzymała grę przed pierwszą próbą taktu (H0 nie było). Poprawka w `-Pair`: klik „Kontynuuj” po wczytaniu (§5 pkt 2).

### 4.2 Liczby [Z]
- Uzgodnienie: złe hasło → `AuthFailed` po 231 ms; właściwe → `WELCOME` po ~0,5 s (PBKDF2 gospodarza 232 ms, raz na sesję).
- Start epoki (`h21`): H0 gospodarza 10,4 ms po `co go`; `SYNC_READY` klienta → epoka gospodarza w tym samym przebiegu
  (20 ms po jego H0) → epoka klienta 8 ms później (`h22`: 7 ms).
- Tempo na starcie 25,0 / 25,1 taktu/s u obu (z haszem pełnym co takt). Ruch przez 2 214 taktów: gospodarz 71 184 B do
  siebie, 79 325 B wysłane (ramka bez poleceń 28 B + nagłówek). `rtt=0` (pętla zwrotna, rozdzielczość 1 ms).
- `_deep.txt` różni się od siebie tylko o takty po `co stop` gospodarza (gospodarz miał 2 217 / 2 348 taktów, bo po zabiciu
  klienta wykonał jeszcze kilka z zapasu D); zrzuty elementów co 50 taktów różnią się tylko polami zanikania zaznaczenia
  `+0x480` / `+0x488` (rysowanie: kamera gospodarza idzie za nagraniem, klienta stoi) — poza haszem lekkim i `core`.

### 4.3 A0.1 i pliki gracza
**A0.1 PASS na obu budowach** (`tools\out\coop\wp21b\a01.ps1` = skrypt WP-21a ze znacznikami `a01offwp21b` /
`a01onwp21b`, wynik `a01_final.txt`). OFF `26665DFE…`: `-Smoke` PASS (A 527, B 552 takty, `smoke_20261130_181444.txt`),
powtórka `m1` ↔ `A/busy` `-Strict` PASS — `all`, `humans`, `holdrand`, `logic`, `n`, `ctr` identyczne w 1 631 taktach, zrzuty
elementów identyczne, 2 121 losowań (`verdict_20261130_182034_m1_Abusy-Ba01offwp21b.txt`); w logu przebiegu
(`run_20261130_181546_B.log`) 0 linii `Coop:`. ON `6613E1F5…` z `Enabled=0`: `-Smoke` PASS (528 / 553,
`smoke_20261130_181729.txt`), `m1` `-Strict` PASS (`verdict_20261130_182044_m1_Abusy-Ba01onwp21b.txt`), w logu
(`run_20261130_181831_B.log`) jedna linia „co-op OFF … no co-op hook”, 0 linii `Coop: hook` / `session`, 0 `[ERROR]`.
Lustra A i B mają na końcu ON z `coop_A.ini` / `coop_B.ini`. Uwaga: pierwszy zapis werdyktów w `a01_final.txt` mówi
„FAIL light tick -1” — to błąd nowego porównania kolumny `light=` w `-Verdict` (pliki sondy z budowy WP-01a jej nie mają);
poprawione (kolumny brak w którymś pliku → nieporównywana) i oba werdykty powtórzone na tych samych plikach — PASS (wyżej).

Pliki gracza: `user_files_before.txt` = `user_files_after.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt`
(23 pliki, **bez zmian**); `hd\` nieużywany (`hd_before.txt` = `hd_after.txt`, 0 różnic). `tools\deploy.ps1`, `src\build`
(poza MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie commitowane, nic nie
pobierane; żaden `Game.exe` nie został. Zrzuty elementów co takt z powtórek A0.1 (88,7 MB, nigdzie niecytowane — wynik
jest w werdyktach) skasowane po jawnej liście (`deleted_dumps.txt`); zostały hasze, losowania, dzienniki X / R, `_deep`,
`_ls` i zrzuty co 50 taktów przebiegów `-Pair` (po 1,3 MB).

## 5. Co nie wyszło, ograniczenia, odstępstwa

1. **`co load … hold` trzyma takt przed H0.** Bramka `coop_sync` (250) przy `hold` zwraca „wstrzymaj” przed sprawdzeniem
   `PostInitialize` i przed H0, więc H0 powstaje dopiero po `Sync::Go()`. Dlatego zgodnie z §8.2 („start epoki po `co go` u
   obu”) laboratorium wysyła `co go` do obu, a **takt 0 trzyma etap 260 sesji** do `SYNC_GO`; `Sync::Go()` wołane przez sesję
   (gospodarz przy starcie epoki, klient przy `SYNC_GO`) nie ma wtedy skutku. Notatka WP-21a §6 pkt 2 zakładała, że
   gospodarz trzyma `hold` aż do kompletu `SYNC_READY` — bez H0 nie byłoby czego porównać.
2. **Punkt F1 („Continue”) otwiera menu pauzy także po `co load` z menu głównego** (`SP1` z G0 — nie). `-Pair` klika
   „Kontynuuj” (jak `Enter-FromMenu`); klik poza menu przed taktem 0 przepada z otwartą ramką.
3. **Brak `Shutdown()` przy wyjściu z gry**: gra kończy się przez hak `ExitProcess` w `watchdog.cpp` (`TerminateProcess`),
   system zamyka gniazda, druga strona widzi `Reset` (jak przy zabiciu — zmierzone). Łagodne `BYE(Leaving)` wymaga jednej
   linii `Coop::Session::Shutdown("the game ends")` (albo punktu fasady) w `Hook_ExitProcess` — WP-INT, nie zrobione
   (plik spoza listy pakietu). `co leave` robi to na żądanie.
4. `tools\coop_compare.py --keys` liczy tylko klucze ze swojej listy — `light` podany w `-Fields` był po cichu pomijany;
   `-Verdict` porównuje więc `light=` sam (`Compare-HashColumn`; tylko gdy oba pliki mają tę kolumnę — pliki sondy jej nie
   mają). `-Verdict -Coop 1` (linie X / R) nie zna `-SessionB` —
   X / R gospodarz ↔ klient porównane poza skryptem (linie identyczne, §4.1).
5. Numer polecenia (`seq`) gracza zdalnego to licznik odbiorcy; w N1 numery nagrania są kolejne od 0, więc linie X zgodne —
   ogólnie nie musi tak być (WP-21a §6 pkt 5).
6. Niesprawdzone [N]: proces z uprawnieniami administratora (`Elevated`; laboratorium ma `RunAsInvoker`), `Bind` poza trybem
   testowym, `PARK` (przy 2 graczach nie wystąpił), `SYNC_ABORT` (H0 zawsze równe), `REJECT` (ta sama budowa u obu), `co lag` /
   `co freeze` (dodane, nieuruchomione), `Rejected` ramki z sieci.

## 6. Dla WP-21c i WP-22

**WP-21c** (walidacja, pełne uzgodnienie):
1. `HELLO` ma dziś: wersję protokołu sesji (1), CRC-32 i rozmiar `winmm.dll`, `Game.exe` (rozmiar, znacznik PE, CRC-32 z
   bajtem `0x116` = 0), x87, CPU, nazwę, D, ostatnią epokę; twarde warunki: wersja, budowa, `Game.exe` (`REJECT` 1–3).
   Brakuje (§4.7): identyfikatora języka, zestawienia `DATA\` / `<język>\Data`, haszu plików logiki, `Renderer=1`, pól profilu
   do logu. Format `HELLO` jest stały (112 B) — rozszerzenie = nowa wersja protokołu sesji (`kSessionProto`) albo nowy typ.
2. Treść zdarzeń z sieci przechodzi dziś tylko przez `CmdProto::Decode`; polecenia graczy ≠ 0 nie są wykonywane (WP-31a),
   więc `coop_valid` ma wejść przed wykonaniem w `TickItems` / `coop_cmd`. `Rejected` z rdzenia już zrywa łącze (gospodarz
   `DropPeer`, klient kończy epokę) — do A2.5 brakuje programu z błędnymi ramkami albo `co corrupt` (`DebugSendRaw`).
3. Typy 0x30–0x36 zajęte (układy w `coop_session.cpp`, przy `enum T_*`); 0x37–0x4F wolne.

**WP-22** (SYNC z plikiem, resync):
1. Wczytanie `CoopSync` u klienta **bez `hold`** (albo z `Sync::Go()` zaraz po wczytaniu) — trzymanie taktu 0 to etap 260
   sesji; inaczej nie będzie H0 (§5 pkt 1). Gospodarz zaczyna epokę, gdy każdy połączony klient jest gotowy — dziś bez
   limitu czasu i bez wyłączania gracza (PARK jest, nieużyty).
2. Koniec epoki po jednej stronie (wczytanie, koniec poziomu, `LinkLost`, odrzucona ramka) jest dziś cichy dla drugiej —
   ona stoi na bramce (`StallTimeout`). Powrót klienta (`LinkRestored` → `HELLO` → `WELCOME`) nie wraca do epoki: nowa epoka
   ze stanu gospodarza to SYNC.
3. `SYNC_ABORT` bez ponowienia i bez zrzutów (§3.5 krok 6). `SYNC_GO` ma pole ziarna (0) i flagi; pól profilu (`+0x1C`,
   `+0x53`) i tabeli blokad jeszcze nie ma (lustra mają ten sam profil) — rozszerzenie = nowa wersja `kSessionProto`.
4. Pliki: transport ma `SendFile` / `FileReceived` z regułami rodzajów — sesja nie rejestruje jeszcze żadnego rodzaju
   (`SetFileRules`), więc `FILE_*` z sieci to dziś błąd protokołu.
5. `Shutdown` przy wyjściu z gry — §5 pkt 3 (WP-INT). `Net` żyje do końca procesu (wskaźnik, nigdy kasowany).
6. Laboratorium: `-Pair` kładzie ten sam zestaw w obu lustrach; przy SYNC z plikiem klient powinien startować z innym
   stanem (np. inny slot albo menu), żeby było co przesyłać. `-KillClient` i `-BadPassword` gotowe do A4.6 / A4.7.
