@echo off
rem SherwoodCoopLAN: KLIENT (laptop) - dolacza do gospodarza w sieci domowej. Jedno klikniecie, bez uprawnien administratora.
title Robin Hood - co-op w sieci domowej: KLIENT
if not exist "%~dp0pliki\lan.ps1" (
    echo.
    echo Brakuje plikow paczki. Najpierw wypakuj CALE archiwum ZIP:
    echo prawy klik na SherwoodCoopLAN.zip -^> Wyodrebnij wszystkie,
    echo potem uruchom URUCHOM_KLIENT.cmd z wypakowanego folderu.
    echo.
    pause
    exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pliki\lan.ps1" -Rola klient %*
exit /b %errorlevel%
