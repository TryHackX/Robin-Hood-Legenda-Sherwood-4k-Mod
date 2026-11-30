@echo off
rem SherwoodCoopKit: tylko przywrocenie plikow gry po przerwanym tescie (np. zamkniete okno).
title Robin Hood - przywracanie po tescie co-op
if not exist "%~dp0pliki\test_coop.ps1" (
    echo Brakuje plikow zestawu - uruchom PRZYWROC.cmd z wypakowanego folderu SherwoodCoopKit.
    pause
    exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pliki\test_coop.ps1" -TylkoPrzywroc
echo.
pause
