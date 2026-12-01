@echo off
rem SherwoodCoopLAN: tylko przywrocenie plikow gry po przerwanej probie (np. zamkniete okno skryptu).
title Robin Hood - przywracanie po probie co-op
if not exist "%~dp0pliki\lan.ps1" (
    echo Brakuje plikow paczki - uruchom PRZYWROC.cmd z wypakowanego folderu SherwoodCoopLAN.
    pause
    exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pliki\lan.ps1" -TylkoPrzywroc
echo.
pause
