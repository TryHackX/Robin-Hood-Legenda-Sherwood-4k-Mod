@echo off
rem SherwoodEngineFix - Robin Hood: Legenda Sherwood ze zwyklymi uprawnieniami (potrzebne do gry we dwoje, co-op).
rem Instalator GOG zaznacza Game.exe "Uruchom ten program jako administrator", a co-op w grze z prawami
rem administratora sie wylacza (bezpieczenstwo sieci). Ten plik uruchamia Game.exe z tego folderu bez praw
rem administratora - tak jak skrypty testow LAN - i niczego nie zmienia w systemie ani w plikach gry.
rem Musi lezec w folderze gry, obok Game.exe. Gra jednoosobowa dziala tak samo, jak uruchomiona z GOG Galaxy.
rem English: starts Game.exe from this folder without administrator rights (co-op refuses an elevated game). It must
rem lie next to Game.exe and changes nothing in Windows or in the game's files. A game in Program Files started this way
rem has what it writes kept by Windows in %LOCALAPPDATA%\VirtualStore\... (see the README, "Co-op for two players").
setlocal
set "SFX_DIR=%~dp0"
if not exist "%SFX_DIR%Game.exe" (
    echo Ten plik musi lezec w folderze gry, obok Game.exe. / Put this file next to Game.exe.
    pause
    exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$d = $env:SFX_DIR; $p = New-Object Diagnostics.ProcessStartInfo; $p.FileName = Join-Path $d 'Game.exe'; $p.WorkingDirectory = $d; $p.UseShellExecute = $false; $p.EnvironmentVariables['__COMPAT_LAYER'] = 'RunAsInvoker DWM8And16BitMitigation 8And16BitAggregateBlts HighDpiAware'; try { [void][Diagnostics.Process]::Start($p) } catch { Write-Host ('Gra nie ruszyla bez praw administratora: ' + $_.Exception.Message); Write-Host 'W oknie Wlasciwosci pliku Game.exe, zakladka Zgodnosc (takze pod przyciskiem Zmien ustawienia dla wszystkich uzytkownikow), odznacz opcje Uruchom ten program jako administrator i uruchom gre zwyczajnie.'; Write-Host ''; Write-Host ('The game did not start without administrator rights: ' + $_.Exception.Message); Write-Host 'In the Properties of Game.exe, Compatibility tab (also under Change settings for all users), untick Run this program as an administrator and start the game normally.'; exit 1 }"
if errorlevel 1 pause
endlocal
