# Test co-op w sieci domowej: PC + laptop, krok po kroku

Pierwsza próba wspólnej gry dwóch osób. PC jest **gospodarzem** (otwiera sesję), laptop jest **klientem** (dołącza).
Paczka: `release\coop\SherwoodCoopLAN.zip` w folderze gry na PC. Szczegóły techniczne: `docs\coop\WP-LAN-1.md`,
poprawki po pierwszej próbie: `docs\coop\WP-LAN-2.md`.

**Druga próba (po 1.12): co jest inaczej.** Laptop w pierwszej próbie nie mógł policzyć „odcisku” stanu (H0), bo mod
szukał folderu, który istnieje tylko na PC — PC czekał 90 s i grał sam. Teraz każdy komputer ma własny folder roboczy
`coop\` obok gry, a gdy synchronizacja się nie uda, oba ekrany od razu pokażą „CO-OP: SYNC NIEUDANY - powód”, bez
90 s czekania. Wciśnięcie kółka myszy (środkowy przycisk) nie gubi już kliknięć. Paczka jest nowa: **wypakuj ją na obu
komputerach od nowa** (stary folder paczki usuń albo nadpisz).

Napisy moda na ekranie są bez polskich liter (czcionka panelu ich nie ma), np. „CO-OP: LACZENIE”.

**Przez internet** (partner poza Twoją siecią domową): ta sama paczka, a do tego przekierowanie portu TCP 28100 w routerze,
zgoda Zapory, adres publiczny i hasło przekazane prywatnie — krok po kroku w `docs\coop\INTERNET_PL.md`. Tam też: co się
dzieje, gdy ktoś wypadnie (WP-43), i dlaczego gra nie może działać jako administrator (WP-44).

## 0. Przygotowanie (raz)

1. PC i laptop muszą być w tej samej sieci domowej (ten sam router, kabel albo Wi-Fi).
2. Na obu komputerach musi być gra z GOG. Na laptopie gra w `Program Files` jest w porządku, bo skrypt robi jej kopię.
3. Skopiuj `SherwoodCoopLAN.zip` na laptopa (pendrive, udział sieciowy albo poczta). Na obu komputerach:
   prawy klik na ZIP → „Wyodrębnij wszystkie”. Na PC możesz go wypakować na miejscu, w `release\coop\`.
4. Na laptopie potrzebujesz ok. 2 GB wolnego miejsca na dysku z paczką (kopia gry na czas próby).
5. **Sieć na PC jest ustawiona jako „Publiczna”** (`Ethernet: Public`) i **tak może zostać**. Nie trzeba jej
   przełączać na „Prywatna”: wystarczy, że w oknie Zapory (krok 1.7) zaznaczysz **„Sieci publiczne”**. W pierwszej
   próbie laptop połączył się właśnie tak.

## 1. PC (gospodarz)

1. Zamknij grę, jeśli działa.
2. Dwuklik `URUCHOM_HOST.cmd` w wypakowanym folderze. Kliknij zwyczajnie, **nie** wybieraj „Uruchom jako
   administrator”.
3. Okno pokaże zieloną ramkę z danymi: **adres** (np. `192.168.1.10`; pierwszy, opisany „najpewniej ten”),
   **hasło** (np. `lis-4821-dab`) i **port** 28100. Zrób zdjęcie telefonem, bo te dane wpiszesz na laptopie.
4. Gra uruchomi się normalnie, z Twoimi ustawieniami i z HD. Na górze ekranu zobaczysz napis „CO-OP GOSPODARZ:
   WCZYTAJ ZAPIS MISJI - SESJA OTWORZY SIE SAMA”.
5. **Wczytaj zapis**: Graj → Kontynuuj albo Wczytaj. Najlepiej zapis z misji. Obóz Sherwood (Twoje „Kontynuuj”) też
   przejdzie synchronizację, ale w obozie na razie się nie gra: zacznij z niego misję (mapa kampanii → V → „Tak”),
   a laptop po kilku sekundach sam wczyta tę misję. Po wczytaniu otworzy się menu pauzy, więc kliknij „Kontynuuj”.
6. Napis zmieni się na „CO-OP: CZEKAM NA GRACZA - PORT 28100”. Świat stoi i tak ma być: ruszy razem z laptopem.
7. Windows może pokazać okno Zapory („Zapora Windows Defender zablokowała niektóre funkcje tej aplikacji”, Game.exe).
   Zaznacz **„Sieci publiczne”** (Twoja sieć jest publiczna; możesz zaznaczyć też „Sieci prywatne”) i kliknij
   **„Zezwól na dostęp”**. Może jeszcze zapytać o zgodę administratora, wtedy kliknij „Tak”. Gra może się przy tym
   zminimalizować, więc wróć do niej z paska zadań. Jeśli okno się nie pojawi, reguła z pierwszej próby już jest.
   - Jeśli przez pomyłkę klikniesz „Anuluj”, wejdź w Panel sterowania → Zapora Windows Defender → „Zezwalaj aplikacji lub
     funkcji przez Zaporę” → „Zmień ustawienia” → przy Game.exe (Robin Hood) zaznacz „Publiczne” → OK.

## 2. Laptop (klient)

1. Dwuklik `URUCHOM_KLIENT.cmd`.
2. Wpisz adres i hasło z okna na PC, po każdym naciśnij Enter.
3. Skrypt skopiuje grę do swojego folderu (`_robocze\gra`, ok. 1 GB, to chwilę potrwa) i ją uruchomi. Gra w
   `Program Files` się nie zmienia.
4. Filmy na starcie pomiń klawiszem Esc, jak zwykle. **W menu głównym nic nie klikaj.** Na górze zobaczysz napisy
   w tej kolejności:
   - „CO-OP: LACZENIE Z 192.168.1.10:28100 (PROBA n)”. Próba co 3 s. Dopisek „GOSPODARZ JESZCZE NIE CZEKA” znaczy,
     że PC jeszcze nie wczytał zapisu albo blokuje go Zapora.
   - „CO-OP: POLACZONO - CZEKAM NA GOSPODARZA”
   - „CO-OP: SYNCHRONIZACJA - WCZYTUJE STAN GOSPODARZA”. Gra sama wczyta misję z PC.
5. Jeśli otworzy się menu pauzy (napis „W MENU PAUZY KLIKNIJ KONTYNUUJ”), kliknij „Kontynuuj” **od razu**. PC czeka na
   laptopa najwyżej 90 s, potem zaczyna sam.
6. Na obu ekranach pojawi się „CO-OP: GRA - D=3, PING … MS”. Gracie razem.

## 3. Co wypróbować

1. **Każdy zaznacza swoich bohaterów**: klik w bohatera, w portret albo klawisze 1–5. Na przykład PC bierze Robina,
   laptop Stuteleya.
2. **Spróbuj zaznaczyć bohatera, którego trzyma drugi gracz.** Nie powinno się dać: klawisz, klik i ramka go pomijają.
3. **Drugi gracz go odznacza** (klik w pusty teren albo zaznaczenie kogoś innego). Teraz pierwszy może go przejąć.
4. **Chodzenie**: klikajcie w ziemię jednocześnie, w różne miejsca.
5. **Walka**: podejdźcie do strażników i spróbujcie gestów miecza.
6. **Akcje bohaterów** (ikony akcji): łuk, rzut, leczenie. Celem może być także bohater drugiego gracza.
7. Patrzcie na napis u góry. „CO-OP: CZEKAM NA: <imię> – CZYTA OKNO (n S)” (WP-41) znaczy, że drugi czyta okno
   rozmowy albo tekstu misji – oba okna widzicie obaj, gra idzie dalej, gdy zamkną obaj; „GOSPODARZ WYBIERA…” – PC
   odpowiada na pytanie albo jest na mapie kampanii; samo „CZEKAM NA: <imię> (n S)” – drugi komputer stoi z innego powodu.
8. **Menu Esc (WP-40)**: niech jeden z was otworzy menu Esc na 15–20 s, a drugi w tym czasie chodzi i walczy. Drugi
   NIE powinien stanąć; świat u gracza w menu idzie dalej (po zamknięciu menu zobaczy, co się zmieniło).
9. **Alt+Tab (WP-40)**: jeden przełącza się na inne okno (np. Notatnik) na 15–20 s i coś tam pisze. Gra drugiego idzie
   dalej, kursor Windows jest wolny, tekst z Notatnika nie trafia do gry. Po powrocie (klik w grę albo Alt+Tab) mysz i
   klawiatura działają od razu.
10. **Zapis z menu Esc na PC** (Esc → Zapisz, nazwa): po chwili napis „ZAPIS SESJI”, zapis jest u obu (laptop dostaje
    kopię „CoopGospodarz”). Na laptopie Esc → Zapisz / Wczytaj / Powtórz misję: napis, że robi to tylko gospodarz,
    gra idzie dalej.
11. Na koniec, jeśli wszystko gra: wczytaj na PC inny zapis misji (Esc → Wczytaj). Obaj powinniście przejść do niego
    po krótkiej synchronizacji.

Zapisuj, co działało, a co nie, z godziną. Logi i tak zbiorą się same.

## 4. Czego na razie unikać (znane braki)

- **Menu Esc i Alt+Tab już nie zatrzymują drugiego gracza** (WP-40): gra idzie dalej w tle i pod menu. Gracz w menu albo
  bez fokusu po prostu nic nie robi.
- **Okna rozmów i tekstów misji** (otwiera je skrypt misji u obu naraz) nadal zatrzymują: każdy zamyka swoje, a ten,
  kto zamknie pierwszy, czeka na drugiego („CZEKAM NA DRUGIEGO GRACZA”). Na starcie misji (i po „Powtórz misję”) PC
  musi najpierw zamknąć tekst misji, dopiero potem laptop dostaje synchronizację.
- **Zapis / wczytanie / „Powtórz misję” z menu Esc** ma tylko PC. Laptop dostaje napis i gra dalej. „Wyjdź” na laptopie
  kończy jego udział w sesji (PC gra dalej sam; laptop dołączy znowu dopiero po ponownym uruchomieniu skryptu).
- **Klawisze „cała drużyna”** (rozkaz dla całej drużyny) działają od WP-32b tylko na bohaterów, których trzyma naciskający
  (nigdy na bohaterów drugiego gracza ani wolnych); „zaznacz wszystkich” bierze tylko wolnych (WP-32).
- **Przycisk panelu bohatera** (rozwijany panel przy portrecie) i **akcja upuszczona na portret** idą od WP-32b jako
  polecenia u obu. Przycisk działa tylko na własnym bohaterze (na cudzym napis „TRZYMA: …”, na wolnym nic — najpierw go
  zaznacz); akcję można upuścić na portret każdego bohatera.
- **Obóz Sherwood**: synchronizacja przez obóz i start misji z mapy kampanii (V) działają (laptop dostaje misję sam),
  ale samej gry w obozie co-op jeszcze nie obsługuje. Misję zaczyna PC.
- **Okno „cele wykonane / opuścić poziom?”** obsługuje tylko PC (WP-41: na laptopie pytanie się nie otwiera, „Tak” PC
  kończy misję u obu, laptop czeka na następny etap z napisem „MISJA ZAKOŃCZONA”; „Nie” zamyka okno u obu).
- Przy **rozjeździe** (różny stan gry na obu komputerach) PC sam robi resync: krótka synchronizacja i stan wczytany
  od nowa. Jeśli zdarza się często, zanotuj kiedy.

## 5. Koniec, przywracanie, logi

1. Wyjdźcie z gry normalnie: Esc → Wyjdź → wyjście z gry. Kolejność komputerów nie ma znaczenia.
2. Okno skryptu na każdym komputerze samo przywróci pliki gry („Pliki gry przywrócone i sprawdzone”) i pokaże plik
   `WYNIK_LAN_HOST_….zip` albo `WYNIK_LAN_KLIENT_….zip`. Logi w nim są bez nazwy użytkownika i ścieżek. Enter zamyka
   okno.
3. Skopiuj `WYNIK_LAN_KLIENT_….zip` z laptopa na PC do folderu gry, do `release\coop\wyniki\` (utwórz ten folder).
   Tam też włóż `WYNIK_LAN_HOST_….zip`. Potem napisz mi, co widzieliście.
4. Jeśli okno skryptu zamknęło się za wcześnie albo komputer się zawiesił, uruchom `PRZYWROC.cmd`. Ponowne uruchomienie
   `URUCHOM_….cmd` też najpierw wszystko przywraca.
5. Twoje zapisy (`DATA\Savegame`) są tylko czytane. Gra w co-op zapisuje do `Data\Savegame_coop`. Po próbie ten folder
   trafia do `_robocze\zapisy_coop_…` w paczce, a folder gry wraca do stanu sprzed próby.
6. Na PC przywracane są: `winmm.dll`, `SherwoodFix.ini` (ustawienia zmienione w trakcie próby, np. w panelu F10, nie
   zostaną), `SherwoodFix.log`, `dxcfg.ini`, `Campaign.bck` i `DATA\Configuration`.
7. Reguła Zapory dla Game.exe zostaje. Nasłuch jest tylko w sesji co-op, więc w zwykłej grze nic się nie zmienia.
8. Folder roboczy `coop\` (obok `Game.exe`) skrypt na PC usuwa po próbie; jego plik `coop_sync.txt` trafia do WYNIK.

## 6. Gdy coś nie działa

| Napis | Co zrobić |
|---|---|
| Laptop: „GOSPODARZ JESZCZE NIE CZEKA” przez dłuższy czas | PC nie wczytał jeszcze zapisu albo laptop nie może się połączyć. Sprawdź adres (pierwszy w zielonej ramce) i regułę Zapory dla Game.exe na PC (zaznaczone „Publiczne”). |
| „CO-OP: SYNC NIEUDANY - …” (na obu) | Synchronizacja się nie udała, powód jest w napisie (np. „BRAK HASZU H0”). PC gra wtedy sam. Na PC wczytaj zapis jeszcze raz (Esc → Wczytaj): laptop spróbuje od nowa sam. Zrób zdjęcie napisu. |
| Laptop: „ZLE HASLO ALBO GOSPODARZ ODRZUCA POLACZENIA” | Laptop przestaje próbować. Wyjdź z gry i uruchom `URUCHOM_KLIENT.cmd` jeszcze raz z poprawnym hasłem. Uwaga: 3 złe hasła sprawiają, że PC ignoruje laptopa przez 10 minut. |
| Laptop: „ODRZUCONO - …” | Inna wersja gry, danych albo moda; tekst mówi, co się różni. Zrób zdjęcie. |
| PC: „GRASZ SAM”, a laptop: „POLACZONO - CZEKAM NA GOSPODARZA” | Laptop nie zdążył w 90 s (menu pauzy). Na PC wczytaj zapis jeszcze raz (Esc → Wczytaj). Laptop dostanie go sam. |
| PC: „GRACZ POLACZONY - ZAMKNIJ MENU PAUZY (KONTYNUUJ)” | Na PC kliknij „Kontynuuj” w menu pauzy. Synchronizacja ruszy dopiero wtedy. |
| „CO-OP: CZEKAM NA DRUGIEGO GRACZA” długo | Drugi komputer ma otwarte okno rozmowy / tekstu misji albo się zawiesił (menu Esc i Alt+Tab już nie zatrzymują). |
| PC: „GRACZ ROZLACZONY - CZEKAM NA JEGO POWROT” | Połączenie zerwane. Laptop przez 2 minuty sam próbuje wrócić. Jeśli nie wróci, wyjdźcie z gry i zacznijcie od początku. |
| Laptop: „ROZLACZONO - WYJDZ DO MENU GLOWNEGO…” | Wyjdź do menu głównego, a laptop połączy się sam, gdy PC znowu czeka. |
| PC: „SESJA ZAKONCZONA - …” albo „SESJA NIE RUSZYLA” | Zrób zdjęcie napisu i wyjdź z gry. Log trafi do WYNIK. |
