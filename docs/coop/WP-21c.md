# WP-21c — Walidacja poleceń, uzgodnienie z zestawieniem danych i językiem, `co lag` / `co freeze` (2026-11-30)

Pakiet toru gry z `docs\COOP_PLAN.md` §8.2: walidacja wszystkiego, co przychodzi z sieci (§3.7 pkt 5 i tabela), pełne
uzgodnienie (§4.7) z zestawieniem danych `DATA\` i folderu języka, warunki `FullHeightView` / `UIScale` w `HELLO`, dobór
D z RTT (§3.4), narzędzia `co lag`, `co freeze`, `co corrupt` i wrogi klient testowy. Oznaczenia jak w planie: [K] z kodu,
[Z] zmierzone, [N] niesprawdzone. Wyniki: raporty i werdykty w `tools\out\coop\lab\` (niżej same nazwy plików),
pomocnicze w `tools\out\coop\wp21c\`. Nic nie zostało zatwierdzone (commit robi sesja główna).

**Wynik: A2.2 PASS, A2.3 PASS, A2.5 PASS (55 / 55 przypadków), odmowa przy uzgodnieniu PASS (6 / 6 z prawdziwym klientem
+ 8 / 8 z programu testowego), Game.exe różny tylko bitem LARGE_ADDRESS_AWARE — przyjęty, ze zmienionym bajtem kodu —
odrzucony (PASS), A0.1 PASS na obu budowach.**

## 1. Co powstało

| Plik | Zmiana |
|---|---|
| `src\coop\coop_valid.h` (nowy) | `Coop::ValidProto` — czyste C++ (bez Windows, bez alokacji; używa go też program testowy): lista dozwolonych (kategoria, kod) z regułą parametru i argumentu, granice liczb, sprawdzenie zdarzenia, rekordu sterującego i całej ramki `INPUT`, numery i układ komunikatów sesji (`HELLO` protokołu 2, `WELCOME`, powody `REJECT`), tożsamość `Game.exe` po kodzie i danych (`ExeIdentity`). `Coop::Valid` — API DLL |
| `src\coop\coop_valid.cpp` (nowy) | kontrola przy odbiorze (`OnReceipt`), u nadawcy (`OnSend`), przy wykonaniu (`OnExecute`), zbiór id bohaterów poziomu (`NoteParty`, `LevelReset`), zestawienie danych (`GetManifest`), tożsamość `Game.exe` z pliku (`GetExeId`), polecenie `co valid` |
| `src\coop\coop_session.h`, `.cpp` | `HELLO` protokołu 2 (tożsamość liczona raz, kopia w trybie testowym do `tools\out\harness\coop_hello_<lab>.bin`), wszystkie twarde warunki u gospodarza z powodem po polsku, `WELCOME` z odciskiem tożsamości gospodarza (klient porównuje), kolejność komunikatów (jeden `HELLO` na połączenie, `INPUT` / `SYNC_READY` dopiero po `WELCOME`, u klienta `SYNC_*` / `PARK` dopiero po `WELCOME`), każda odebrana ramka przez `Valid::OnReceipt` przed rdzeniem, każde polecenie lokalne przez `Valid::OnSend` przed ramką, ramki innych klientów (relay) odrzucone u klienta bez zrywania sesji, odroczone `DropPeer` po `REJECT`, `RefuseSender` (odmowa przy wykonaniu), D z RTT (`AutoDelay`, `co ls autodelay on|off`), `co corrupt raw|ev …`, liczniki w `co net` |
| `src\coop\coop_cmd.cpp` (zaczepy walidacji) | `Execute` buduje zdarzenie gry z `Valid::OnExecute` (skalary sprawdzone, bohater z wektora drużyny tej maszyny, punkt świata i kamera przycięte do mapy); `NoteParty` w etapie poleceń; `LevelReset` przy nowym `RHGame`; kody kat. 0 41 / 44 u gospodarza wykonywane od razu lokalnie (jak 12), nie w ramce — §5 pkt 6 |
| `src\coop\coop.cpp`, `coop.h` (WP-INT) | zmienna testowa `SHERWOODFIX_COOP_MAXPLAYERS` (miejsce dla atakującego w A2.5); komentarz listy zmiennych |
| `src\watchdog.cpp` (WP-INT, jedna linia + include) | `Hook_ExitProcess`: `Coop::Session::Shutdown("the game ends")` tylko przy `Coop::Enabled()` i budowie ON — `BYE(Leaving)` zamiast zerwanego łącza |
| `src\CMakeLists.txt` | `coop/coop_valid.cpp` na liście budowy ON |
| `tools\cooptest\net\coop_attack.cpp` (nowy), `CMakeLists.txt` | wrogi klient A2.5 (55 przypadków), `--exetest` (LAA / bajt kodu), `--exeid` |
| `tools\coop_lab.ps1` | `-Pair … -Actions "T:NAME:co …\|…"`, `-Attack all\|lista -AttackAt T`, `-CorruptClient "ev …"`, linie `WAITS` (czekanie bramki z plików `_ls.txt`), tryb `-Handshake -Cases …`; sprawdzenie portu pomija gniazda `TIME_WAIT` |

Budowy (`tools\out\coop\wp21c\build.ps1`, linia z §8.1): 0 ostrzeżeń kompilatora i linkera.

| Budowa | Katalog | SHA-256 | Rozmiar |
|---|---|---|---|
| ON | `tools\out\coop\build` | `361CD5C7C652B6AD9D0E7C317F13BF6C1B33158EBD9D7A79CE9E0838455352AC` (A2.2 drugi przebieg, A2.3, A0.1; A2.5 i uzgodnienie na `A0EE42A1…` — ta sama walidacja i uzgodnienie, bez `AutoDelay`) | 1 296 384 B |
| OFF | `tools\out\coop\build_off` | `73DE9898EDBD74985223815FBF0426D4C26D7350099B09C19E3F0514513574F6` | 886 784 B |

[K] Mapa OFF: 0 symboli `@Coop@@`. Mapa ON: inicjatory dynamiczne (`??__E`) tylko sondy (`coop_probe`, jak dotąd) — `coop_valid`
i `coop_session` mają wyłącznie zwykłe tablice i wartości (§9 pkt 10).

## 2. Walidacja

### 2.1 Gdzie i co się dzieje

| Miejsce | Co | Skutek odmowy |
|---|---|---|
| **odbiór** — `OnNetInput` (gospodarz i klient), przed rdzeniem lockstepu | kolejność (u gospodarza `INPUT` tylko od klienta po `WELCOME`), potem `Valid::OnReceipt`: struktura ramki, każdy rekord sterujący (tylko gospodarza, tylko `SET_DELAY` 0..15 i `SAVE_POINT` bez danych), każde zdarzenie: `CmdProto::Decode` + reguły bajtów (§2.2), a gdy stan poziomu da się czytać (poziom trwa, nie wczytanie — odczyty przez `ReadMem`): id bohatera z drużyny tego poziomu (teraz albo wcześniej — §2.3) i akcja bohatera; dopiero potem rdzeń (`Lockstep::OnInput`) | gospodarz: `DropPeer`, `BYE(Kicked)` ze szczegółem `0x40 + powód` (rdzeń: `0x80 + LsError`); klient: ramka gospodarza → koniec sesji z nim („the host broke the protocol”); ramka innego klienta przekazana przez gospodarza → odrzucona tylko tu (gospodarz zrywa jej nadawcę) |
| **nadawca** — `CloseAndAttempt`, każde polecenie zamykanej ramki (na żywo i z powtórki) | `Valid::OnSend` = te same reguły co przy odbiorze | polecenie nie wychodzi (linia w logu) — poprawny gracz nie wyśle niczego, co inni odrzucą |
| **wykonanie** — `Cmd::Execute`, etap poleceń taktu, na każdej maszynie | `Valid::OnExecute`: reguły bajtów jeszcze raz, bohater rozwiązany w wektorze drużyny TEJ maszyny, akcja bohatera, punkt świata do `[0, mapa + 4096]`, kamera do `[−4096, mapa + 4096]`; z tych skalarów zdarzenie budują konstruktory gry (`BuildEvent`) | `Skip` (bohatera nie ma już w drużynie — mógł odejść między wysłaniem a wykonaniem): nie wykonane nigdzie; `Refuse` (id nigdy nie było bohaterem poziomu, akcji brak): nie wykonane nigdzie i błąd protokołu nadawcy — gospodarz zrywa klienta w następnym pulsie, klient opuszcza gospodarza |

Werdykt przy wykonaniu zależy tylko od stanu symulacji (drużyna, tablice akcji, wymiary mapy), więc jest ten sam na każdej
maszynie — stan zostaje równy także przy odmowie.

### 2.2 Lista dozwolonych (z bajtów) [K]

| Zdarzenie | Parametr | Argument |
|---|---|---|
| kat. 1 podtyp 1 (ruch) | 0 (`0x00549120`) | — |
| kat. 1 podtyp 2 | 0..2 | — |
| kat. 1 podtyp 3 (przyciski) | ≠ 0, ⊆ `0xDB` | — |
| kat. 0 kody 13–18, 26, 27, 39 | 0 (klawiatura: `0x005490F0`) | — |
| kat. 0 kod 42 | 0, **tylko od gospodarza** | — |
| kat. 2 kody 1, 3, 10 | slot 0..2 | 0 albo bohater |
| kat. 2 kody 4, 38 | 0 | 0 |
| kat. 2 kody 5, 9 | **0..2** (zawężenie, §2.3) | 0 |
| kat. 2 kody 13, 18 | 0 | 0 albo bohater |
| kat. 2 kody 14, 39 | 0 | bohater |
| kat. 2 kod 21 | slot 0..2 | 0 |
| kat. 2 kod 22 | 0, albo z bohaterem jedna z jego trzech akcji; **(0, akcja ≠ 0) odrzucone** (§2.3) | 0 albo bohater |
| kat. 2 kody 35, 36 | **jedna z trzech akcji bohatera z argumentu** (§2.3) | bohater |
| kat. 2 kod 37 | 0 / 1 | 0 |
| zawsze | rodzaj `K_TRANSLATOR` (zarezerwowane HUD / obóz → odmowa do WP-32 / WP-61); flaga `F_HAS_WORLD` wymagana, `F_HAS_TARGET` odrzucona, argument tylko „brak” / „element” | wskaźnik −64..16 384, kamera i punkt świata −16 384..65 536, zoom 0,05..16, viewport 16..16 384 (oprócz `Decode`: skończone, ±1e6) |

Odrzucane z powodem: **nigdy z sieci** kat. 0 kody 11, 12, 41, 44, 21, 36, 37; kod 42 od klienta; **wewnętrzne** kat. 0 22, 25,
28–34, 43, 46, kat. 2 2, 6–8, 11, 12, 15–17, 19, 20, 23, 25–33, 40; **lokalne** kat. 0 1–10, 19, 20, 23, 24, 35, 38, 40, 45, kat. 2
41, 42; reszta — **nieznane**. Rekordy sterujące `DROP_PLAYER`, `DESELECT_ALL`, `TEST_CHEAT` i nieznane 0x40..0x7F — odmowa (ta
budowa ich nie wysyła; rdzeń przepuszczał każdy rodzaj sesji).

### 2.3 Co znalazłem w kodzie gry [K]

- **kat. 2 kody 5 / 9 — zdalne wykonanie kodu przy parametrze spoza 0..2.** Nadawcy z HUD (`0x005108DB`, `0x00510925`,
  `0x00510F17`, `0x00510F61`, `0x00514036`, `0x00514078`) dają 0..2: kod 5 — wynik `0x00514470` (0..2), kod 9 —
  (`[pGame+0x355C]` + 1) mod 3. Słuchacz RHGame `0x005130C0` / `0x00513110` woła `0x00510FC0` → `0x005D8F20(panel, idx)`, który
  indeksuje `[panel+idx·4+0xC88]`, `[panel+idx+0xC94]`, `[panel+idx·0x104+0x97C]` i woła `call [edx+0x50]` przez wskaźnik
  stamtąd. Kod 9 dodatkowo zapisuje parametr do `[pGame+0x355C]` (zatrute byłoby też następne lokalne naciśnięcie). Plan
  dopuszczał „u16” — zawężone do 0..2.
- **kat. 2 kody 35 / 36**: przyciski panelu bohatera (`0x0048FB50..0x0048FC8B`) budują (bohater, `[[pc+0x5FC]+0x48/0x4C/0x50]`);
  silnik `0x004DC8A9` robi z tego sekwencję `0x005866A0(1, 0x67, pc)` z parametrem `0xB` = akcja. Parametr musi być jedną
  z trzech akcji bohatera (jak `0x0049D590`, z aliasem 0xD → 0xE).
- **kat. 2 kod 22**: z wejścia tylko (bohater, akcja k), (bohater, 0) z panelu i (0, 0) z `0x005DA000`. Akcja bez slotu daje
  w tłumaczu odczyt `[pc+0xFFFF+0x508]` (`0x00546294`, `0x00546318`), a `0x0049D680` → `0x005D9700(panel, −1)` i
  `[pc+0x500] = id`. (0, akcja ≠ 0) dotyczyłoby wszystkich zaznaczonych — z wejścia nie przychodzi, więc odmowa z bajtów.
- **Tablica akcji bohatera** `[pc+0x5FC]` jest pisana tylko przy tworzeniu bohatera i w jego `Serialize` (`0x00493E39`) —
  w epoce stała, więc sprawdzenie akcji przy odbiorze nie ma wyścigu.
- **Wektor drużyny traci bohaterów** (`0x004D8B42`: element rodzaju 0xC usunięty ze świata — np. wyjście bohatera). Id
  bohatera z polecenia może więc zniknąć między wysłaniem a wykonaniem: przy odbiorze id jest przyjęte, gdy bohater jest w
  drużynie albo był w niej w którymś etapie poleceń tego poziomu (`NoteParty`); przy wykonaniu — `Skip` bez kary.
- **Strefa pod punktem świata**: `0x004DEBF0` sprawdza tylko górną granicę (`mapa > punkt`, `0x004DEC73`), a `0x004E8FC0`
  liczy indeks siatki `(y >> 6, x >> 6)` i `0x004E89D0` czyta `[+0x403C] + idx·40` bez dolnej granicy — punkt ujemny = odczyt
  przed tablicą. Dlatego punkt świata jest wymagany (bez niego odbiorca liczyłby go z kamery polecenia) i przy wykonaniu
  przycinany do ≥ 0.
- Ruch (kat. 1 podtyp 1) ma parametr 0 (`0x00549120` → `0x00549070`), klawisze kat. 0 — 0 (`0x005490F0`). Polecenia N1
  (`n1v`, 150) przeszły kontrolę nadawcy i odbiorcy bez jednej odmowy (`co valid`: `sendDropped=0`, `execClamped=0`).

## 3. Uzgodnienie (`HELLO` protokołu 2)

Układ w `coop_valid.h` (256 B, `kSessionProto = 2`). Liczone raz na proces przy pierwszym `co host` / `co join` (tożsamość
i zestawienie trzymane do końca procesu):
- **budowa moda**: CRC-32 i rozmiar `winmm.dll` (jak w WP-21b);
- **`Game.exe` po kodzie i danych** (polecenie koordynatora 2026-11-30): CRC-32 sekcji z kodem lub danymi zainicjowanymi
  bez `.rsrc` / `.reloc` (u GOG: `.text`, `.rdata`, `.data`) — nazwa, adres i rozmiar wirtualny, rozmiar surowy, flagi,
  bajty — plus punkt wejścia, baza i rozmiar obrazu. **Pominięte**: `Characteristics` (bit LARGE_ADDRESS_AWARE „4GB patcha”,
  bajt pliku `0x116`: 0x012F u użytkownika, 0x010F na laptopie), `CheckSum`, znacznik czasu, wersje linkera,
  `DllCharacteristics`, rozmiary stosu / sterty, nakładka za ostatnią sekcją. Do logu: rozmiar, znacznik, `Characteristics`.
  Działający mod oznacza już zgodność z `kSignatures` (`dllmain.cpp`) — inaczej co-op w ogóle nie rusza;
- **język**: folder tak, jak wybiera go gra (`0x004090DE`: wartość `Language` w `HKLM\Software\Spellbound Software\Robin
  Hood 1.0`, a gdy jej folderu nie ma — pierwszy istniejący z listy gry `0000, 1054, 2052, …, 1045, …`); tu `1045`
  (w rejestrze wartości nie ma);
- **zestawienie danych**: `DATA\` bez `Savegame*` (także `Savegame_coop`) i bez `*.log` (`DATA\Configuration\release.log`
  gra pisze przy każdym starcie) oraz cały folder języka; posortowana lista (ścieżka małymi literami, rozmiar, CRC-32
  treści albo 0) w 11 grupach — `DATA\Levels` (treść: `*.rhm`, `*.scb`, `*.rhp`; mapy `.map` / `.min` rozmiar),
  `DATA\Characters`, `DATA\Animations`, `DATA\Configuration`, `DATA\Text` (treść), `DATA\Interface`, `DATA\Sounds`,
  `DATA\Musics` (rozmiar), `DATA` pozostałe (treść tylko `robinhood.dic`; `robinhood.bks`, `SaveGame.exe` — rozmiar),
  `<język>\Data\Text` (treść), `<język>` pozostałe (dźwięki, filmy, interfejs — rozmiar); FNV-1a-64 grup i całości. [Z]
  2 585 plików, 549 z treścią (55 825 046 B), **142–158 ms** w lustrze (`co valid`, log `Coop: valid - the data manifest`);
- **ustawienia**: `Renderer` (warunek: 1 u obu), **pas HUD przycięć kamery w takcie** = `FullHeightView ? 80 × czynnik
  UIScale w mocy : 80` (dokładnie to, co czyta `widescreen_patch.cpp` `hudStrip`; warunek: równy) oraz do logu surowe
  `FullHeightView`, `UIScale`, czynnik, rozdzielczość, `HDView`, `SmoothZoom`, takt, słowo x87, procesor, pola profilu
  `+0x1C`, `+0x51`, `+0x53`.

Kolejność odmów u gospodarza: wersja (1; `HELLO` protokołu 1 ma 112 B — transport przepuszcza 112..256 B, żeby odmowa miała
powód), budowa (2), `Game.exe` (3), język (5), dane — z nazwą pierwszej różnej grupy (6), `Renderer` i pas (7). `REJECT`
idzie z tekstem po polsku (ASCII), gospodarz loguje „player n REFUSED (k): …”, klient „the host REFUSED this machine (k): …”
i kończy sieć z `end='REJECT k: …'` w `co net`. `WELCOME` (48 B) niesie odcisk tożsamości gospodarza (FNV-1a-64 twardych pól):
klient porównuje go z własnym i opuszcza gospodarza, który by sprawdzenia pominął.

**Poprawka po pierwszym pomiarze** [Z]: `DropPeer` zaraz po `REJECT` docierał do klienta jako goły `Kicked/3` — transport
(`coop_net.cpp`, pętla wątku sieci) wykonuje polecenia (`DropPeer`) przed elementami kolejki wysyłanymi w tej samej partii,
więc `REJECT` ginął (3 z 4 odmów w `handshake_20261130_185703.txt`). Teraz gospodarz po `REJECT` tylko oznacza miejsce
(`rejected`); klient sam odchodzi (`BYE(Leaving)`), a kto nie odejdzie, jest zrywany po 1,5 s.

**Dobór D z RTT** (§3.4, gospodarz, raz na sekundę w epoce): ostatnie 8 próbek RTT transportu na klienta, RTT = mediana,
drganie = średnie odchylenie od mediany bez największej próbki (pojedynczy postój to nie opóźnienie); D = ⌈(RTT + 2 ·
drganie) / takt⌉ + 1 w granicach D0..15 przez `SET_DELAY` w następnej ramce; podniesienie od razu, obniżenie po 10 s niższej
wartości. Ręczne `co ls delay` wyłącza regułę (`co ls autodelay on|off`); stan w `co net` (`autoD=`).

## 4. Pomiary

Każdy start poprzedzony `Get-Process Game` (i strażnikiem `coop_lab.ps1`) — gra gracza nie działała ani razu. Tylko lustra
A / B z własnym katalogiem roboczym, 1280 × 720, takt 40 ms; sieć wyłącznie `127.0.0.1:28100`; instancje kończone po PID.
Przebiegi `-Pair`: A gospodarz powtarza N1 (`n1v`), B klient bez wejścia; hasz pełny co takt (`SHERWOODFIX_COOP_DEEPEVERY=1`).

### 4.1 Kryteria

| Kryterium | Przebieg | Wynik | Dowód |
|---|---|---|---|
| **A2.2** opóźnienie 80 ± 30 ms (`co lag 80 30` po obu stronach od taktu ~87), 5 000 taktów, postoje 5 s | `l23` (D z RTT) | **PASS** — werdykt `-Strict`: hasz lekki i `core` haszu pełnego identyczne w **5 157** wspólnych taktach; w lockstepie 0 różnic. Spóźnione > 40 ms poza oknami postojów: gospodarz **3 z 4 751 = 0,06 %** (maks. 42 ms), klient 0 z 4 756. D: 3 → 7 po ~4 s (RTT mediana 179 ms, drganie 13 ms), w biegu 6–8 (11 zmian, każda w tym samym takcie u obu). Postój B 5 s (ostatni takt B 2 511): A wykonał jeszcze 8 taktów (2 512–2 519 = D + 1 przy D = 7), czekał 4 843 ms, potem ani jeden takt > 40 ms; postój A (ostatni 4 009): B 8 taktów dalej, 4 686 ms, potem 0 | `pair_20261130_191459_n1v_l23.txt`, `verdict_20261130_191915_n1v_Al23-Bn1v-c-rec.txt`, `pair_20261130_191459_A.log` |
| (A2.2 przy stałym D = 3) | `l22` (budowa bez `AutoDelay`) | spóźnione > 40 ms: gospodarz **58 z 4 751 = 1,22 %** (maks. 56 ms), klient 21 = 0,44 % — powyżej wstępnego progu 1 % (*) u gospodarza; hasze w lockstepie 5 014 / 5 017 porównane, 0 różnic; postoje — druga strona staje po D(+1) taktach. Stąd dobór D z RTT | `pair_20261130_190643_n1v_l22.txt` |
| **A2.3** zamrożenie 3 s (`co freeze 3000` = wątek sieci udaje martwego) u B (takt 400) i u A (900); prawdziwe nadrabianie: `co ls delay 10` (1 300), postój B 3 s (1 500) i A 3 s (1 850), `co ls delay 3` (2 250) | `f23` | **PASS** — werdykt `-Strict`: hasz lekki i `core` identyczne we **wszystkich 2 738** wspólnych taktach. Zamrożenie B (od taktu 406): obie strony stanęły na takcie 411 (A 2 885 ms, B 2 920 ms), po odmrożeniu **żaden takt nie czekał > 40 ms** — para wraca od razu (≤ 3 s: tak, 0 s); zamrożenie A (909): stanęły na 915 / 916 (2 876 / 2 922 ms), potem 0 spóźnionych. **Prawdziwe nadrabianie** przy D = 10: postój B (ostatni takt 1 512) — A poszedł 11 taktów dalej i czekał 2 697 ms; B po wznowieniu wykonał **15 taktów bez klatki** (1 514–1 528, jeden przebieg pętli: `kMaxCatchUpPass` = 15); postój A (ostatni 1 862) — A nadrobił 15 (1 864–1 878) + 1. Poza oknami zdarzeń 0 taktów czekało. R23 (pola ulotne, stan sporny, kolejność `RHTitbits` bez klatek) — bez rozjazdu, `core` co takt | `pair_20261130_191930_n1v_f23.txt`, `verdict_20261130_192218_n1v_Af23-Bf23-c-rec.txt`, `coop_n1v_f23_ls.txt` (A), `coop_f23-c_rec_ls.txt` (B) |
| **A2.5** wrogi klient (`coop_attack.exe`, 3. gracz z tożsamością gospodarza, `SHERWOODFIX_COOP_MAXPLAYERS=3`) przeciw A w trakcie epoki A–B; na końcu B (członek epoki) wysyła niesprawdzone kat. 0 kod 36 (`co corrupt ev 0 36 0 0`) | `v26` | **PASS** — **55 / 55**: 42 ramki o złej treści (kody 36, 37, 11, 12, 41, 44, 21; 42 od klienta; wewnętrzne, lokalne, nieznane; kategoria 3; rodzaje zarezerwowane; slot 7, panel HUD 65 535, slot 3, 2 zamiast 0/1, przyciski 0x24, kółko 3, parametr klawisza; **id 0xDEADBEEF**, brak bohatera, bohater przy kodzie bez argumentu, **akcja 0x7777 bohatera 157**, akcja bez bohatera; NaN, zoom 1 000 i 50, punkt świata −50 000, wskaźnik 99 999, viewport 0; `F_HAS_TARGET`, argument „przedmiot”, brak punktu świata; zdarzenie 53 B; rekordy `SAVE_POINT` i `TEST_CHEAT` od klienta) — każda zerwana z oczekiwanym `Kicked 0x40+powód` w ~0,25–0,34 s; poprawne polecenie nie-członka → rdzeń `NotMember` (`0x83`); `INPUT` i `SYNC_READY` przed `HELLO`, drugi `HELLO` → kolejność (`0x50`); 16 bajtów bez ramki → błąd protokołu transportu; 7 `HELLO` z różnicą → `REJECT` z właściwym powodem i tekstem, `HELLO` różny tylko `Characteristics` → `WELCOME`. A i B grały dalej: **werdykt `-Strict` — hasz lekki i `core` identyczne w 1 650 wspólnych taktach**; B dostał te same 42 złe ramki przez relay, odrzucił je u siebie (`relayIgnored`) i nie przerwał epoki. Wrogi członek B: A odrzucił ramkę przy odbiorze (`forbidden code`), zerwał B (`Kicked/71`), żyje (`stat` ok, `peer1=free`) | `pair_20261130_190434_n1v_v26.txt`, `attack_20261130_190434.txt`, `verdict_20261130_190629_n1v_Av26-Bn1v-c-rec.txt` |
| **Odmowa przy uzgodnieniu** — prawdziwy klient B z jedną różnicą w swoim lustrze (przywracaną w `finally`, SHA-256 po przywróceniu równe) | `-Handshake` | **PASS** — `base`: `WELCOME`; **`laa`** (bajt `0x116` `Game.exe` B 2F → 0F): **`WELCOME`**; **`code`** (bajt `0x9D5D6` = `nop` pod VA `0x0049D5D6` 90 → CC): `REJECT 3` „Inny Game.exe (kod i dane programu): gospodarz 56EED4A4, klient 9958F919”; `dataSize` (plik `.wav` w `1045\Data\Sounds` o bajt dłuższy): `REJECT 6` „… w 1045 (other files) …”; `dataContent` (jeden bajt skryptu `DATA\Levels\Emb01_FoA_EC.scb`): `REJECT 6` „… w DATA\Levels …”; `band` (B 2560 × 1440, `UIScale=2`): `REJECT 7` „Inny pas HUD w kamerze …: gospodarz 80 px (1 / 1), klient 160 px (1 / 2)”; powód w logu gospodarza i w `co net` klienta | `handshake_20261130_190022.txt` (+ `_A.log`, `_B.log`); pierwszy przebieg z błędem `REJECT` → §3: `handshake_20261130_185703.txt` |
| `Game.exe` LAA / bajt kodu bez gry | `coop_attack.exe --exetest` | **PASS** — oryginał `56EED4A4`, z odwróconym LAA `56EED4A4` (równe), z bajtem kodu `9958F919` (różne); `Game.exe` gracza i obu luster `56EED4A4` | `tools\out\coop\wp21c\exetest.txt` |
| **A0.1** | `a01.ps1` (znaczniki `a01offwp21c` / `a01onwp21c`) | **PASS na obu budowach** — §4.3 | `tools\out\coop\wp21c\a01_final.txt` |

### 4.2 Liczby [Z]
- Uzgodnienie z prawdziwym klientem: `HELLO` → `WELCOME` / `REJECT` w < 1 ms u gospodarza; tożsamość i zestawienie klienta
  przy `co join` 142–158 ms (raz na proces).
- Wrogi klient: od połączenia do zerwania 0,20–0,34 s na przypadek; odmowy `HELLO` 1,7 s (odroczone `DropPeer` 1,5 s).
- `co valid` gospodarza po ataku: `recvRefused=42`, `orderDrops=3`, `coreDrops=1`, `sendChecked=150`, `sendDropped=0`,
  `execChecked=150`, `execSkipped=0`, `execRefused=0`, `execClamped=0`, `deferred=0`.
- Tempo na starcie każdego przebiegu `-Pair` 24,7–25,2 taktu/s u obu (z haszem pełnym co takt).
- Druga strona po postoju partnera staje po D + 1 taktach (D = 3: 3–4; D = 7: 8; D = 10: 11) — jak WP-20 L3 (≤ D + 1).

### 4.3 A0.1 i pliki gracza
**A0.1 PASS na obu budowach** (`tools\out\coop\wp21c\a01.ps1` = skrypt WP-21b z nowymi znacznikami, wynik `a01_final.txt`).
OFF `73DE9898…`: `-Smoke` PASS (A 529, B 552 takty, `smoke_20261130_192230.txt`), powtórka `m1` ↔ `A/busy` `-Strict` — `all`,
`humans`, `holdrand`, `logic` identyczne w 1 631 taktach (`verdict_20261130_192509_m1_Abusy-Ba01offwp21c.txt`); w logu przebiegu
(`run_20261130_192331_B.log`) 0 linii `Coop:`. ON `361CD5C7…` z `Enabled=0`: `-Smoke` PASS (528 / 553,
`smoke_20261130_192510.txt`), `m1` `-Strict` identyczne w 1 629 taktach (`verdict_20261130_192750_m1_Abusy-Ba01onwp21c.txt`), w logu
(`run_20261130_192615_B.log`) jedna linia „co-op OFF … no co-op hook”, 0 linii `Coop: hook` / `session`, 0 `[ERROR]`. Lustra A i B
mają na końcu ON `361CD5C7…` z `coop_A.ini` / `coop_B.ini`; `Game.exe`, plik `.wav` i skrypt `.scb` lustra B po przypadkach
`-Handshake` równe kopiom z lustra A (SHA-256).

Pliki gracza: `user_files_before.txt` = `user_files_after.txt` = wzorzec `tools\out\coop\wp10b\user_files_after.txt` (23 pliki,
**bez zmian**); `hd\` nieużywany (`hd_before.txt` = `hd_after.txt`). `Game.exe` gracza tylko czytany (`exetest.txt`).
`tools\deploy.ps1`, `src\build` (poza MinHookiem z `src\build\_deps` czytanym przez CMake) i `htest.ps1` nieużywane; nic nie
commitowane, nic nie pobierane; żaden `Game.exe` nie został. Zrzuty elementów co takt z powtórek A0.1 (84,3 MB, niecytowane)
skasowane po jawnej liście (`deleted_dumps.txt`).

## 5. Co nie wyszło, ograniczenia, odstępstwa
1. **`DropPeer` wyprzedza wiadomości z tej samej partii** (transport, §3) — obejście w sesji (odroczone zerwanie); sam
   `coop_net` niezmieniony (plik WP-02). Inne miejsca, które wysyłają coś tuż przed `DropPeer`, muszą robić to samo.
2. **Relay przed walidacją**: wątek sieci gospodarza przekazuje `INPUT` klienta pozostałym, zanim wątek gry gospodarza go
   sprawdzi. Dlatego klient waliduje także ramki innych klientów i odrzuca je u siebie bez zrywania z gospodarzem
   (zmierzone w A2.5: 42 / 42). Gdy nadawca jest członkiem epoki, jego ramki brakuje u wszystkich — bramka czeka do decyzji
   gospodarza (nowa epoka bez niego: WP-43). Czystsze byłoby przekazywanie po walidacji albo `SetRelayMask` (zmiana
   `coop_net`, WP-43 / WP-44).
3. **Zerwanie członka epoki zatrzymuje bramkę gospodarza** (`co corrupt`, A2.5 koniec): gospodarz żyje i nasłuchuje, ale
   takt czeka na ramki zerwanego (`StallTimeout`) — „graj dalej” to WP-43.
4. **Błąd protokołu transportu zostawia miejsce na powrót 120 s** (WP-02, z założenia) — kolejny nowy gracz dostaje `Full`.
   Pierwszy przebieg ataku (`attack_20261130_190234.txt`, 47 / 55) miał przez to 8 przypadków `HELLO` po przypadku `raw`;
   `raw` jest teraz ostatni.
5. **Pas HUD sprawdzany tylko w `HELLO`**: panel F10 może zmienić `UIScale` / `FullHeightView` w trakcie sesji [N] — do
   WP-INT „pas kanoniczny w kontekstach symulacji” to ryzyko rozjazdu; wtedy warunek z `HELLO` wypada.
6. **Kody 41 / 44 u gospodarza wykonywane od razu, poza ramką** (`coop_cmd` `TakeSession`, jak kod 12) — wcześniej szły w
   ramce gospodarza, a walidacja klienta odrzuca je z sieci (§3.3 planu), więc poprawny gospodarz zostałby zerwany. To
   wejście w zakres WP-41a (który zrobi z nich koniec epoki i SYNC); dziś epoka kończy się po stronie gospodarza bez SYNC.
7. Niesprawdzone na żywo [N]: inny język (brak drugiego folderu językowego; logika odmowy sprawdzona przypadkiem
   `helloLang`, folder języka w zestawieniu — przypadkiem `dataSize`), `Renderer=0` (`helloRenderer`; prawdziwa instancja z
   wrapperem GOG w trybie ukrytym — nie ryzykowałem okna na ekranie użytkownika), odmowa przy wykonaniu (`Refuse` w
   `OnExecute`) — przy odbiorze łapane jest wszystko, co da się sprawdzić, więc w testach nie wystąpiła; ścieżka zbudowana
   i opisana, test celowany wymaga członka epoki z poleceniem o id, które przeszło odbiór (WP-43 / WP-44).
8. Odmowa przy odbiorze dla id bohatera, który właśnie DOŁĄCZYŁ do drużyny (posiłki), gdy odbiorca jest kilka taktów za
   nadawcą — teoretyczny fałszywy alarm (okno ≤ D taktów od dołączenia) [N].
9. `co lag` dotyczy wszystkiego, co strona wysyła (także `PING`), z zachowaniem kolejności — RTT z transportu (~165–193 ms
   przy 80 ± 30 po obu stronach) jest więc RTT „łącza”, nie dwa razy jednostronne opóźnienie.

## 6. Dla WP-22
1. **Format**: `HELLO` / `WELCOME` protokołu 2 w `coop_valid.h` (`ValidProto`); rozszerzenie `SYNC_GO` o pola profilu i
   tabelę blokad = nowa wersja `kSessionProto` (3) i nowe długości w `kRules`. Nowe typy (0x37–0x4F wolne) dopisać do
   `kRules` **i** do reguł kolejności w `HostEvent` / `ClientEvent` (stan `PS_*` / `g_welcomed`).
2. **Plik `CoopSync`**: transport ma `SetFileRules`; sesja nie rejestruje jeszcze rodzaju pliku — `FILE_*` z sieci to dziś błąd
   protokołu. Przy rejestracji: rodzaj z magią `GSHR`, ≤ 8 MB; treść pliku nie przechodzi przez `coop_valid` — sprawdza ją
   gra przy wczytaniu (nagłówek, §3.5 krok 3).
3. **Odmowy**: `DropForProtocol` (gospodarz, od razu), `SendReject` (odroczone 1,5 s), `LeaveForProtocol` (klient),
   `Session::RefuseSender` (z etapu poleceń). Po `LeaveForProtocol` klient nie wraca sam (transport zamknięty) — resync go
   nie podejmie.
4. **Zbiór id bohaterów** (`Valid::NoteParty`) jest per `RHGame` (`LevelReset` w `MakeObjects`); wczytanie w miejscu go nie
   czyści (stare id są tylko tolerowane przy `Skip`). Nowy poziom z SYNC = nowy `RHGame` = nowy zbiór.
5. **D z RTT** działa w epoce gospodarza; `D0` nowej epoki = D z końca poprzedniej (§3.5) — WP-22 przekazuje je w
   `SYNC_GO`; ręczne `co ls delay` wyłącza regułę do `co ls autodelay on`.
6. **Laboratorium**: `-Pair -Actions` (dowolne `co …` w takcie), `-Attack`, `-CorruptClient`, `-Handshake` (różnice w lustrze
   klienta z przywracaniem) — do A2.4 / A2.6 można dopisać przypadki SYNC tym samym `-Actions`. Uwaga: przebiegi `-Pair` z
   tym samym `-SessionB` nadpisują pliki klienta poprzedniego przebiegu — werdykt robić od razu albo podać `-SessionB`.
7. Kody 41 / 44 gospodarza kończą dziś epokę bez SYNC (§5 pkt 6) — WP-22 / WP-41a.
