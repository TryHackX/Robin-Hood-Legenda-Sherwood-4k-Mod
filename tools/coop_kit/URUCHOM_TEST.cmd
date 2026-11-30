@echo off
rem SherwoodCoopKit: test wspolnej gry (co-op) - jedno klikniecie, bez uprawnien administratora.
title Robin Hood - test co-op (SherwoodCoopKit)
if not exist "%~dp0pliki\test_coop.ps1" (
    echo.
    echo Brakuje plikow zestawu. Najpierw wypakuj CALE archiwum ZIP:
    echo prawy klik na SherwoodCoopKit.zip -^> Wyodrebnij wszystkie,
    echo potem uruchom URUCHOM_TEST.cmd z wypakowanego folderu.
    echo.
    pause
    exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pliki\test_coop.ps1" %*
exit /b %errorlevel%
