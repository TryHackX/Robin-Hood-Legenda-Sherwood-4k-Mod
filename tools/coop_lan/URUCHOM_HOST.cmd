@echo off
rem SherwoodCoopLAN: GOSPODARZ (PC) - wspolna gra w sieci domowej. Jedno klikniecie, bez uprawnien administratora.
title Robin Hood - co-op w sieci domowej: GOSPODARZ
if not exist "%~dp0pliki\lan.ps1" (
    echo.
    echo Brakuje plikow paczki. Najpierw wypakuj CALE archiwum ZIP:
    echo prawy klik na SherwoodCoopLAN.zip -^> Wyodrebnij wszystkie,
    echo potem uruchom URUCHOM_HOST.cmd z wypakowanego folderu.
    echo.
    pause
    exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pliki\lan.ps1" -Rola host %*
exit /b %errorlevel%
