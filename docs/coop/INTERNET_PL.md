# Co-op przez internet: port, zapora, adres i hasło

**Od wersji 1.4.0 co-op jest w publicznym wydaniu moda:** zamiast skryptów paczki LAN wystarczy panel F10 → „KOOPERACJA”
(rola, adres, hasło, imię) i start gry przez `URUCHOM_COOP.cmd` z archiwum moda — opis w `README.md`, rozdział „Co-op”.
Router, Zapora, CGNAT / VPN i zasady dotyczące hasła poniżej są takie same; „okno skryptu” z adresem i hasłem zastępuje
wtedy strona F10 (hasło: „HASLO - WYGENERUJ NOWE”, adres lokalny PC: polecenie `ipconfig`). Gra w `C:\Program Files (x86)\…`
działa, ale bez praw administratora Windows odkłada to, co gra zapisuje w swoim folderze (zapisy co-op, `SherwoodFix.log`,
zmiany z F10), do `%LOCALAPPDATA%\VirtualStore\Program Files (x86)\GOG Galaxy\Games\Robin Hood - The Legend of Sherwood\`
— tam szukać logu; prościej trzymać grę poza *Program Files* (np. `C:\GOG Games\…`).

Uzupełnienie `docs\coop\TEST_LAN_PL.md` (ta sama paczka `SherwoodCoopLAN.zip`, te same skrypty). Różnica jest jedna: laptop
nie stoi w Twojej sieci domowej, więc musi trafić do Twojego PC **przez router** — po adresie publicznym i porcie TCP 28100.

## 1. Co potrzebne

- Obaj macie **tę samą paczkę** (ten sam `winmm.dll`). Inna wersja u partnera = odmowa z powodem na ekranie.
- Gospodarz (PC) ustawia raz: przekierowanie portu w routerze i zgodę Zapory Windows. Klient (partner) **niczego nie
  otwiera** — tylko się łączy.
- Gra **nie może działać jako administrator** (pkt 5). Startujcie zawsze przez `URUCHOM_HOST.cmd` / `URUCHOM_KLIENT.cmd`.

## 2. Gospodarz: przekierowanie portu TCP 28100

1. Uruchom `URUCHOM_HOST.cmd`. Zielona ramka pokaże **lokalny adres PC** (np. `192.168.1.10`) — zapisz go.
2. Otwórz stronę routera (zwykle `http://192.168.1.1` albo `http://192.168.0.1`; adres i hasło są na naklejce routera).
3. Znajdź „Przekierowanie portów” (nazywa się też *Port forwarding*, *Virtual server*, *NAT*). Dodaj **jedną** regułę:
   - protokół: **TCP** (nie „TCP/UDP”, nie „wszystkie”),
   - port zewnętrzny: **28100**, port wewnętrzny: **28100**,
   - adres docelowy: lokalny adres PC z pkt 1.
4. W tym samym routerze ustaw PC **stały adres** (rezerwacja DHCP / *Static lease*) — inaczej po restarcie routera PC może
   dostać inny adres i reguła przestanie działać.
5. **Nie włączaj** „DMZ” ani „UPnP dla wszystkiego” — otwierają cały komputer, a potrzebny jest jeden port.

**CGNAT (sprawdź raz):** porównaj adres „WAN / Internet” na stronie routera z adresem, który pokazuje dowolna strona typu
„jaki mam IP”. Jeśli są **różne** albo adres WAN zaczyna się od `100.64.`–`100.127.`, `10.`, `172.16.`–`172.31.` lub `192.168.`,
dostawca internetu daje wspólny adres i przekierowanie nie zadziała. Wtedy zostaje VPN dla graczy (np. Tailscale, ZeroTier,
Radmin VPN): obaj instalujecie ten sam, a klient wpisuje **adres VPN** PC zamiast publicznego — bez przekierowania portu.

## 3. Gospodarz: Zapora Windows

Przy pierwszym otwarciu sesji Windows zapyta o `Game.exe` („Zapora Windows Defender zablokowała niektóre funkcje…”):
zaznacz **„Sieci publiczne”** (można oba pola) i kliknij **„Zezwól na dostęp”**. Jeśli okno zniknęło albo kliknąłeś
„Anuluj”: Panel sterowania → Zapora Windows Defender → „Zezwalaj aplikacji…” → `Game.exe` z folderu gry → oba pola.

Gra nasłuchuje **tylko w trakcie sesji**: od chwili, gdy na PC trwa poziom z otwartą sesją („CZEKAM NA GRACZA”), do
dołączenia partnera — wtedy nasłuch się zamyka. Otwiera się ponownie tylko wtedy, gdy partnerowi zerwie się połączenie, i
wpuszcza wyłącznie jego (hasło + żeton powrotu), na 120 s. W menu, przed sesją i po wyjściu z gry na porcie 28100 nic nie
odpowiada.

## 4. Co podać partnerowi (i jak)

- **adres publiczny** PC (strona „jaki mam IP” albo adres WAN routera), **port** 28100, **hasło** z zielonej ramki;
- przekaż je **prywatnie** (komunikator, SMS) — nigdy na publicznym czacie, forum ani na streamie;
- partner uruchamia `URUCHOM_KLIENT.cmd` i wpisuje adres publiczny oraz hasło. Napis „ŁĄCZENIE … – GOSPODARZ JESZCZE NIE
  CZEKA” znaczy, że połączenie nie dochodzi: sprawdź regułę w routerze, zgodę Zapory i czy na PC widać „CZEKAM NA GRACZA”.

## 5. Czego NIE udostępniać i czego nie robić

- `SherwoodFix.ini` (sekcja `[Coop]` ma hasło sesji) i `Data\Savegame_coop\coop_return.bin` (żeton powrotu partnera) —
  nie wysyłaj ich nikomu; wyniki próby (`WYNIK_LAN_…zip`) są bez hasła, nazw i ścieżek;
- zrzutów ekranu i nagrań okna skryptu z hasłem;
- hasła z innych kont — skrypt sam generuje nowe przy każdym uruchomieniu (min. 8 znaków);
- **uruchamiania gry jako administrator** — co-op wtedy odmawia, a na górze ekranu stoi napis „CO-OP WYŁĄCZONE – GRA JAKO
  ADMINISTRATOR”. Naprawa: start przez `URUCHOM_HOST.cmd` / `URUCHOM_KLIENT.cmd` (zwykłym dwuklikiem) albo we
  właściwościach `Game.exe` → Zgodność odznacz „Uruchom ten program jako administrator” (także pod „Zmień ustawienia dla
  wszystkich użytkowników”). GOG potrafi zaznaczyć to pole sam przy instalacji;
- po skończonym graniu **wyłącz regułę** przekierowania w routerze (gra i tak nie nasłuchuje poza sesją, ale zamknięty port
  to mniej pytań od skanerów z internetu).

**Bez szyfrowania:** hasła nikt nie podsłucha (idzie tylko jego skrót z solą), ale ktoś „na drodze” pakietów (np. w obcej
sieci Wi-Fi) widzi polecenia i zapis gry. Grajcie z zaufaną osobą i z domowych sieci.

## 6. Gdy ktoś wypadnie (od WP-43)

- **Partner zamknie grę albo mu padnie**: PC gra dalej sam — po wyjściu od razu, po zerwanym łączu po ~3 s (napis
  „<IMIĘ> ROZŁĄCZONY – GRA RUSZY BEZ NIEGO ZA n S”, potem „… GRASZ DALEJ, MIEJSCE CZEKA NA POWRÓT”). Jego bohaterowie są
  wolni. Partner uruchamia grę ponownie tym samym skryptem — wraca **na swoje miejsce** (synchronizacja, chwila pauzy).
- **PC zamknie grę albo mu padnie**: partner widzi „CO-OP: GOSPODARZ ZAKOŃCZYŁ SESJĘ” (po zerwanym łączu po ~15 s prób
  powrotu) i może grać dalej sam albo wyjść. Do wspólnej gry: PC otwiera sesję od nowa, partner wychodzi do menu głównego —
  połączy się sam.

## 7. Ustawienia (SherwoodFix.ini, sekcja `[Coop]`)

| Klucz | Znaczenie |
|---|---|
| `Port` | port TCP (domyślnie 28100) — u obu ten sam; skrypty: `-Port n` |
| `Bind` | adres nasłuchu gospodarza; puste = wszystkie (IPv4 i IPv6), np. `Bind=192.168.1.10` = tylko ta karta sieciowa |
| `Password` | hasło sesji (skrypt wpisuje je sam) |
| `AllowElevated` | `1` = **klient** może łączyć się z gry uruchomionej jako administrator (na własne ryzyko); gospodarz nigdy |
