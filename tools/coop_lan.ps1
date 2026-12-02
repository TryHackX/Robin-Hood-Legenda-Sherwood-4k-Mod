# WP-LAN-1 (docs\coop\WP-LAN-1.md, docs\coop\TEST_LAN_PL.md): the package for the first co-op test of two people on a home
# network - release\coop\SherwoodCoopLAN.zip (untracked): the co-op build of winmm.dll (tools\out\coop\build), the release
# INI (for a computer without one), tools\coop_lan\lan.ps1 with URUCHOM_HOST.cmd / URUCHOM_KLIENT.cmd / PRZYWROC.cmd and
# CZYTAJ.txt. Reads the build and the project; writes only under release\coop\ (and with -Proba under coopmirror\).
#
#   powershell -ExecutionPolicy Bypass -File tools\coop_lan.ps1            build the package
#   powershell -ExecutionPolicy Bypass -File tools\coop_lan.ps1 -Proba     build it, then the DRY RUN on clean copies in
#       coopmirror\lanhost (the host's game folder in place: the game files of mirror A, the saves of fixture F2, a copy of
#       the player's INI and winmm.dll as "his") and coopmirror\lanclient (the client's package; its game = mirror B, read
#       only, "kopia" mode): both packages unpacked from the ZIP, run with -ProbaNaSucho (the mod's test mode: hidden,
#       silent, 127.0.0.1 only), the silence checked, the files before / after compared, the results' ZIPs checked for
#       names and paths. Report: tools\out\coop\wplan1\proba_<stamp>.txt
#   powershell -ExecutionPolicy Bypass -File tools\coop_lan.ps1 -ProbaResztki   WP-LAN-3: build it, then the LEFTOVER cases on
#       coopmirror\lanhost without starting the game: (R1) a co-op winmm.dll + [Coop] INI left in the game folder WITH the
#       earlier run's backup in <game>\coop\kopia_<time> - PRZYWROC (-TylkoPrzywroc) of the NEW package puts the player's files
#       back; (R2) the same WITHOUT a backup - URUCHOM_HOST refuses (exit 2), nothing backed up or changed; (R3) PRZYWROC then
#       says what to do (exit 3). Report: tools\out\coop\wplan3\resztki_<stamp>.txt
param(
    [string]$Dll = '',
    [string]$Version = '1',
    [switch]$Proba,
    [switch]$ProbaResztki,
    [int]$ProbaTakty = 300
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$src     = Join-Path $PSScriptRoot 'coop_lan'
$relDir  = Join-Path $project 'release\coop'
$out     = Join-Path $relDir 'SherwoodCoopLAN.zip'
$stage   = Join-Path $relDir 'SherwoodCoopLAN'
if (-not $Dll) { $Dll = Join-Path $project 'tools\out\coop\build\Release\winmm.dll' }
$copyRoot  = @('Game.exe', 'binkw32.dll', 'Fmod.dll', 'ddraw.dll', 'dxcfg.ini', 'SDL.dll', 'msvcm90.dll', 'msvcp90.dll', 'msvcr90.dll', 'Microsoft.VC90.CRT.manifest')
$dataDirs  = @('Animations', 'Characters', 'Configuration', 'Interface', 'Levels', 'Musics', 'Sounds', 'Text')
$dataFiles = @('robinhood.bks', 'robinhood.dic', 'SaveGame.exe')

function Get-Sha([string]$f) { return (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash }
function Assert-Under([string]$path, [string]$dir) {
    $full = [IO.Path]::GetFullPath($path)
    if (-not $full.StartsWith($dir.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: $full is outside $dir" }
    return $full
}
function Write-Text([string]$from, [string]$to, [switch]$Bom) {
    $text = [IO.File]::ReadAllText($from, [Text.Encoding]::UTF8)
    $text = ($text -replace "`r`n", "`n") -replace "`n", "`r`n"
    New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
    [IO.File]::WriteAllText($to, $text, (New-Object Text.UTF8Encoding($Bom.IsPresent)))
}

# ---------------------------------------------------------------- the package
if (-not (Test-Path -LiteralPath $Dll)) { throw "no co-op build: $Dll" }
$dllFull = (Resolve-Path -LiteralPath $Dll).Path
if (-not $dllFull.StartsWith((Join-Path $project 'tools\out\coop') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: the DLL must come from tools\out\coop\ ($dllFull)" }
$psrc = Get-Content -LiteralPath (Join-Path $src 'lan.ps1') -Raw
if ($psrc -match '[^\x00-\x7F]') { throw 'tools\coop_lan\lan.ps1 must be ASCII (PowerShell 5.1 reads it in the system code page)' }
New-Item -ItemType Directory -Force $relDir | Out-Null
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath (Assert-Under $stage $relDir) -Recurse -Force }
New-Item -ItemType Directory -Force (Join-Path $stage 'pliki') | Out-Null
Write-Text (Join-Path $src 'CZYTAJ.txt') (Join-Path $stage 'CZYTAJ.txt') -Bom
foreach ($c in @('URUCHOM_HOST.cmd', 'URUCHOM_KLIENT.cmd', 'PRZYWROC.cmd')) { Write-Text (Join-Path $src $c) (Join-Path $stage $c) }
Write-Text (Join-Path $src 'lan.ps1') (Join-Path $stage 'pliki\lan.ps1')
Copy-Item -LiteralPath $dllFull -Destination (Join-Path $stage 'pliki\winmm.dll')
Copy-Item -LiteralPath (Join-Path $project 'release\SherwoodFix.ini') -Destination (Join-Path $stage 'pliki\SherwoodFix_lan.ini')
$dllSha = Get-Sha $dllFull
[ordered]@{
    package = 'SherwoodCoopLAN'; version = $Version; built = (Get-Date -Format 'yyyy-MM-dd HH:mm'); wp = 'WP-43/44'
    dll_sha256 = $dllSha; dll_size = (Get-Item -LiteralPath $dllFull).Length
    copy_root = $copyRoot; copy_data_dirs = $dataDirs; copy_data_files = $dataFiles
} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $stage 'pliki\lan.json') -Encoding UTF8
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath (Assert-Under $out $relDir) -Force }
$fs = [IO.File]::Open($out, 'CreateNew')
$za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create)
$count = 0
try {
    foreach ($f in @(Get-ChildItem -LiteralPath $stage -Recurse -File | Sort-Object FullName)) {
        $name = 'SherwoodCoopLAN/' + $f.FullName.Substring($stage.Length + 1).Replace('\', '/')
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($za, $f.FullName, $name, [IO.Compression.CompressionLevel]::Optimal)
        $count++
    }
} finally { $za.Dispose(); $fs.Dispose() }
Remove-Item -LiteralPath (Assert-Under $stage $relDir) -Recurse -Force
$zipItem = Get-Item -LiteralPath $out
Write-Output ("package: {0} ({1:N0} B, {2} files, SHA-256 {3}); winmm.dll {4}" -f $out, $zipItem.Length, $count, (Get-Sha $out), $dllSha.Substring(0, 16))
if (-not $Proba -and -not $ProbaResztki) { exit 0 }

# ---------------------------------------------------------------- WP-LAN-3: the leftover cases (coopmirror\lanhost, no game started)
if ($ProbaResztki) {
    $mirrorRoot = Join-Path $project 'coopmirror'
    $lh = Assert-Under (Join-Path $mirrorRoot 'lanhost') $mirrorRoot
    $wout = Join-Path $project 'tools\out\coop\wp43'
    New-Item -ItemType Directory -Force $wout | Out-Null
    $rep = New-Object System.Collections.Generic.List[string]
    function Add-R([string]$s) { $line = "[{0}] {1}" -f (Get-Date -Format 'HH:mm:ss'), $s; $rep.Add($line); Write-Output $line }
    if (-not (Test-Path -LiteralPath (Join-Path $lh 'Game.exe')) -or -not (Test-Path -LiteralPath (Join-Path $lh 'DATA\robinhood.bks'))) { throw "no game copy in $lh (run -Proba once first)" }
    if (@(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero }).Count) { throw "the player's Game.exe runs - nothing started" }
    $pk = Assert-Under (Join-Path $lh 'SherwoodCoopLAN') $mirrorRoot
    if (Test-Path -LiteralPath $pk) { Remove-Item -LiteralPath $pk -Recurse -Force }
    [IO.Compression.ZipFile]::ExtractToDirectory($out, $lh)
    $lanPs = Join-Path $pk 'pliki\lan.ps1'
    $origDll = Join-Path $project 'winmm.dll'; $origIni = Join-Path $project 'SherwoodFix.ini'      # the player's (read only)
    $shaDll = Get-Sha $origDll; $shaIni = Get-Sha $origIni
    function Set-Leftover {
        Copy-Item -LiteralPath $dllFull -Destination (Join-Path $lh 'winmm.dll') -Force
        $t = @(Get-Content -LiteralPath $origIni) + @('', '[Coop]', 'Enabled=1', 'Role=host', 'AutoSession=1', 'Port=28100', 'SaveRoot=Data\Savegame_coop')
        Set-Content -LiteralPath (Join-Path $lh 'SherwoodFix.ini') -Value $t -Encoding ascii
        $c = Join-Path $lh 'coop'; if (Test-Path -LiteralPath $c) { Remove-Item -LiteralPath (Assert-Under $c $mirrorRoot) -Recurse -Force }
    }
    function Get-SavesDigestR([string]$game) {
        $d = Join-Path $game 'DATA\Savegame'
        if (-not (Test-Path -LiteralPath $d)) { return 'none' }
        $rows = @(Get-ChildItem -LiteralPath $d -Recurse -File -Force | Sort-Object FullName | ForEach-Object { '{0} {1} {2}' -f (Get-Sha $_.FullName), $_.Length, $_.FullName.Substring($game.Length + 1) })
        $sha = [Security.Cryptography.SHA256]::Create()
        return "$($rows.Count) files $([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($rows -join "`n")))).Replace('-', ''))"
    }
    function Invoke-Lan([string[]]$a, [string]$tag) {
        $log = Join-Path $wout "resztki_${pstamp}_$tag.txt"
        $all = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $lanPs) + $a
        $q = (($all | ForEach-Object { if ($_ -match '[\s"]') { '"' + $_.Replace('"', '\"') + '"' } else { $_ } }) -join ' ')
        $pr = Start-Process -FilePath powershell.exe -ArgumentList $q -RedirectStandardOutput $log -RedirectStandardError "$log.err" -WindowStyle Hidden -PassThru
        $null = $pr.Handle
        if (-not $pr.WaitForExit(120000)) { Stop-Process -Id $pr.Id -Force; $null = Add-R "  $tag script PID $($pr.Id) still ran after 120 s - ended" }
        foreach ($l in @(Get-Content -LiteralPath $log)) { if ($l.Trim()) { $null = Add-R "  $tag| $l" } }
        return [int]$pr.ExitCode
    }
    $pstamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $games0 = @(Get-Process -Name Game -ErrorAction SilentlyContinue | ForEach-Object Id)
    $fails = @()
    # R1: the leftover WITH the earlier run's backup in <game>\coop\kopia_<time> (the old package is gone)
    Set-Leftover
    $bk = Join-Path $lh 'coop\kopia_20261201_2240'
    New-Item -ItemType Directory -Force (Join-Path $bk 'kopia') | Out-Null
    Copy-Item -LiteralPath $origDll -Destination (Join-Path $bk 'kopia\winmm.dll'); Copy-Item -LiteralPath $origIni -Destination (Join-Path $bk 'kopia\SherwoodFix.ini')
    New-Item -ItemType Directory -Force (Join-Path $bk 'kopia_zapisow') | Out-Null
    $items = @(@{ rel = 'winmm.dll'; existed = $true; sha = $shaDll; mtime = (Get-Item -LiteralPath $origDll).LastWriteTimeUtc.Ticks },
               @{ rel = 'SherwoodFix.ini'; existed = $true; sha = $shaIni; mtime = (Get-Item -LiteralPath $origIni).LastWriteTimeUtc.Ticks })
    [ordered]@{ game = $lh; root = $lh; mode = 'miejsce'; stamp = '20261201_2240'; started = '2026-12-01T22:40:00'; pid = 0; saveRoot = 'Data\Savegame_coop'; saveRootMade = $false
                items = $items; madeDirs = @('coop'); madeFiles = @(); saves = (Get-SavesDigestR $lh); bak = $bk } | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $bk 'stan.json') -Encoding UTF8
    Add-R "R1: leftover (co-op winmm.dll $((Get-Sha (Join-Path $lh 'winmm.dll')).Substring(0, 16)), [Coop] in the INI) + the backup coop\kopia_20261201_2240 - PRZYWROC of a new package"
    $x = Invoke-Lan @('-TylkoPrzywroc', '-Gra', $lh, '-ProbaNaSucho') 'R1'
    $ok1 = $x -eq 0 -and (Get-Sha (Join-Path $lh 'winmm.dll')) -eq $shaDll -and (Get-Sha (Join-Path $lh 'SherwoodFix.ini')) -eq $shaIni -and -not (Test-Path -LiteralPath (Join-Path $lh 'coop'))
    Add-R ("R1 {0}: exit {1}; winmm.dll = the player's: {2}; INI = the player's: {3}; coop\ (with the backup) removed: {4}" -f $(if ($ok1) { 'PASS' } else { 'FAIL' }), $x,
           ((Get-Sha (Join-Path $lh 'winmm.dll')) -eq $shaDll), ((Get-Sha (Join-Path $lh 'SherwoodFix.ini')) -eq $shaIni), (-not (Test-Path -LiteralPath (Join-Path $lh 'coop'))))
    if (-not $ok1) { $fails += 'R1' }
    # R2: the leftover WITHOUT a backup - the host's start refuses, nothing is backed up or changed, no game starts
    Set-Leftover
    $d0 = "$(Get-Sha (Join-Path $lh 'winmm.dll')) $(Get-Sha (Join-Path $lh 'SherwoodFix.ini'))"
    Add-R 'R2: leftover without any backup - URUCHOM_HOST (-Rola host)'
    $x = Invoke-Lan @('-Rola', 'host', '-Gra', $lh, '-ProbaNaSucho', '-Haslo', 'resztki-1234', '-Imie', 'PC') 'R2'
    $d1 = "$(Get-Sha (Join-Path $lh 'winmm.dll')) $(Get-Sha (Join-Path $lh 'SherwoodFix.ini'))"
    $newGames = @(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { $games0 -notcontains $_.Id })
    $ok2 = $x -eq 2 -and $d0 -eq $d1 -and -not (Test-Path -LiteralPath (Join-Path $lh 'coop')) -and $newGames.Count -eq 0
    Add-R ("R2 {0}: exit {1} (2 = refused); the files unchanged: {2}; no backup made: {3}; no game started: {4}" -f $(if ($ok2) { 'PASS' } else { 'FAIL' }), $x, ($d0 -eq $d1),
           (-not (Test-Path -LiteralPath (Join-Path $lh 'coop'))), ($newGames.Count -eq 0))
    if (-not $ok2) { $fails += 'R2' }
    # R3: PRZYWROC with the leftover and no backup - says what to do (exit 3), changes nothing
    $x = Invoke-Lan @('-TylkoPrzywroc', '-Gra', $lh, '-ProbaNaSucho') 'R3'
    $d2 = "$(Get-Sha (Join-Path $lh 'winmm.dll')) $(Get-Sha (Join-Path $lh 'SherwoodFix.ini'))"
    $ok3 = $x -eq 3 -and $d2 -eq $d0
    Add-R ("R3 {0}: exit {1} (3 = told what to do); the files unchanged: {2}" -f $(if ($ok3) { 'PASS' } else { 'FAIL' }), $x, ($d2 -eq $d0))
    if (-not $ok3) { $fails += 'R3' }
    # the host's copy back to the player's files for the next dry run (-Proba copies them again anyway)
    Copy-Item -LiteralPath $origDll -Destination (Join-Path $lh 'winmm.dll') -Force; Copy-Item -LiteralPath $origIni -Destination (Join-Path $lh 'SherwoodFix.ini') -Force
    Add-R ("LEFTOVER DRY RUN: {0}" -f $(if ($fails.Count) { 'FAIL (' + ($fails -join ', ') + ')' } else { 'PASS' }))
    $file = Join-Path $wout "resztki_$pstamp.txt"
    Set-Content -LiteralPath $file -Value $rep -Encoding UTF8
    Write-Output "  ($file)"
    if ($fails.Count) { exit 1 }
    exit 0
}

# ---------------------------------------------------------------- the dry run (coopmirror\ only)
$mirrorRoot = Join-Path $project 'coopmirror'
$hostDir = Join-Path $mirrorRoot 'lanhost'
$cliDir  = Join-Path $mirrorRoot 'lanclient'
$srcGame = Join-Path $mirrorRoot 'A'           # the game files of the host's clean copy
$cliGame = Join-Path $mirrorRoot 'B'           # the client's game folder (only read: "kopia" mode)
$fx      = Join-Path $mirrorRoot 'fixtures\F2'
$wout    = Join-Path $project 'tools\out\coop\wp50'        # WP-50 (WP-43/44: wp43, WP-41: wp41, WP-LAN-3: wplan3, WP-LAN-2: wplan2, WP-LAN-1: wplan1)
$pstamp  = Get-Date -Format 'yyyyMMdd_HHmmss'
$rep     = New-Object System.Collections.Generic.List[string]
function Add-Rep([string]$s) { $line = "[{0}] {1}" -f (Get-Date -Format 'HH:mm:ss'), $s; $rep.Add($line); Write-Output $line }
function Get-Visible { return @(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero }) }
function Get-Digest([string]$dir, [string[]]$rels) {
    $rows = @()
    foreach ($r in $rels) {
        $f = Join-Path $dir $r
        if (Test-Path -LiteralPath $f -PathType Leaf) { $rows += "$(Get-Sha $f) $r" }
        elseif (Test-Path -LiteralPath $f -PathType Container) {
            foreach ($x in @(Get-ChildItem -LiteralPath $f -Recurse -File -Force | Sort-Object FullName)) { $rows += "$(Get-Sha $x.FullName) $($x.FullName.Substring($dir.Length + 1))" }
        } else { $rows += "MISSING $r" }
    }
    return $rows
}
$visible = @(Get-Visible)
if ($visible.Count) { throw "the player's Game.exe runs with a visible window (PID $($visible[0].Id)) - the dry run starts nothing" }
foreach ($d in @($srcGame, $cliGame)) { if (@(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { try { $_.Path -like "$d\*" } catch { $false } }).Count) { throw "an instance of $d runs" } }
New-Item -ItemType Directory -Force $wout | Out-Null
Add-Rep "dry run ${pstamp}: package $out ($($zipItem.Length) B); host in place in $hostDir, client 'kopia' from $cliGame"
# the host's clean copy: the game files (lists of the kit), the fixture's saves, a copy of the player's INI / winmm.dll / log
$hostDir = Assert-Under $hostDir $mirrorRoot
New-Item -ItemType Directory -Force $hostDir | Out-Null
foreach ($n in $copyRoot) { if (-not (Test-Path -LiteralPath (Join-Path $hostDir $n))) { Copy-Item -LiteralPath (Join-Path $srcGame $n) -Destination (Join-Path $hostDir $n) } }
New-Item -ItemType Directory -Force (Join-Path $hostDir 'DATA') | Out-Null
foreach ($n in $dataDirs) { if (-not (Test-Path -LiteralPath (Join-Path $hostDir "DATA\$n"))) { & robocopy.exe (Join-Path $srcGame "DATA\$n") (Join-Path $hostDir "DATA\$n") /E /COPY:DAT /R:1 /W:1 /XJ /NP /NFL /NDL /NJH /NJS | Out-Null } }
foreach ($n in $dataFiles) { if (-not (Test-Path -LiteralPath (Join-Path $hostDir "DATA\$n"))) { Copy-Item -LiteralPath (Join-Path $srcGame "DATA\$n") -Destination (Join-Path $hostDir "DATA\$n") } }
if (-not (Test-Path -LiteralPath (Join-Path $hostDir '1045\Data'))) { & robocopy.exe (Join-Path $srcGame '1045') (Join-Path $hostDir '1045') /E /COPY:DAT /R:1 /W:1 /XJ /NP /NFL /NDL /NJH /NJS | Out-Null }
$sg = Assert-Under (Join-Path $hostDir 'DATA\Savegame') $mirrorRoot
if (Test-Path -LiteralPath $sg) { Remove-Item -LiteralPath $sg -Recurse -Force }
& robocopy.exe (Join-Path $fx 'Savegame') $sg /E /COPY:DAT /R:1 /W:1 /XJ /NP /NFL /NDL /NJH /NJS | Out-Null
Copy-Item -LiteralPath (Join-Path $fx 'Campaign.bck') -Destination (Join-Path $hostDir 'Campaign.bck') -Force
foreach ($n in @('SherwoodFix.ini', 'winmm.dll', 'SherwoodFix.log')) { Copy-Item -LiteralPath (Join-Path $project $n) -Destination (Join-Path $hostDir $n) -Force }
foreach ($d in @('Data\Savegame_coop', 'Data\Savegame_coop_lan', 'tools', 'coop')) { $x = Join-Path $hostDir $d; if (Test-Path -LiteralPath $x) { Remove-Item -LiteralPath (Assert-Under $x $mirrorRoot) -Recurse -Force } }
# both packages from the ZIP
foreach ($d in @($hostDir, $cliDir)) {
    $pk = Assert-Under (Join-Path $d 'SherwoodCoopLAN') $mirrorRoot
    if (Test-Path -LiteralPath $pk) { Remove-Item -LiteralPath $pk -Recurse -Force }
    New-Item -ItemType Directory -Force $d | Out-Null
    [IO.Compression.ZipFile]::ExtractToDirectory($out, $d)
}
$tracked = @('winmm.dll', 'SherwoodFix.ini', 'SherwoodFix.log', 'dxcfg.ini', 'Campaign.bck', 'DATA\Configuration', 'DATA\Savegame')
$beforeH = @(Get-Digest $hostDir $tracked)
$beforeC = @(Get-Digest $cliGame ($tracked + @('Data\Savegame_coop')))
function Get-Entries([string]$dir) { return @(@(Get-ChildItem -LiteralPath $dir -Force | ForEach-Object Name) + @(Get-ChildItem -LiteralPath (Join-Path $dir 'DATA') -Force | ForEach-Object { "DATA\$($_.Name)" }) | Sort-Object) }
$dirsH = @(Get-Entries $hostDir)
Add-Rep ("before: host {0} rows, client's game {1} rows; host folder: {2}" -f $beforeH.Count, $beforeC.Count, ($dirsH -join ','))
$pw = 'proba-' + (Get-Random -Minimum 1000 -Maximum 9999) + '-lan'
$logH = Join-Path $wout "proba_${pstamp}_host.txt"; $logC = Join-Path $wout "proba_${pstamp}_client.txt"
# WP-50a: the names of the dry run's players (-Imie) - they show in the [Coop] INI line and in HELLO / WELCOME
$argsH = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $hostDir 'SherwoodCoopLAN\pliki\lan.ps1'), '-Rola', 'host', '-ProbaNaSucho', '-Haslo', $pw, '-ProbaTakty', "$ProbaTakty", '-Imie', 'PC')
$argsC = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $cliDir 'SherwoodCoopLAN\pliki\lan.ps1'), '-Rola', 'klient', '-Gra', $cliGame, '-Tryb', 'kopia', '-ProbaNaSucho', '-Adres', '127.0.0.1', '-Haslo', $pw, '-ProbaTakty', "$ProbaTakty", '-Imie', 'Laptop')
function Join-Args([string[]]$a) { return (($a | ForEach-Object { if ($_ -match '[\s"]') { '"' + $_.Replace('"', '\"') + '"' } else { $_ } }) -join ' ') }
$ph = Start-Process -FilePath powershell.exe -ArgumentList (Join-Args $argsH) -RedirectStandardOutput $logH -RedirectStandardError "$logH.err" -WindowStyle Hidden -PassThru
$null = $ph.Handle       # keeps the exit code readable after the process has ended
Start-Sleep -Seconds 2
$pc = Start-Process -FilePath powershell.exe -ArgumentList (Join-Args $argsC) -RedirectStandardOutput $logC -RedirectStandardError "$logC.err" -WindowStyle Hidden -PassThru
$null = $pc.Handle
Add-Rep "scripts started: host PID $($ph.Id), client PID $($pc.Id)"
# the silence of both games while the epoch runs (never muted - only listened to)
$audio = @{}
$script:bakOk = $false
$sw = [Diagnostics.Stopwatch]::StartNew()
while ((-not $ph.HasExited -or -not $pc.HasExited) -and $sw.Elapsed.TotalMinutes -lt 15) {
    foreach ($x in @(@('host', $hostDir), @('client', $cliDir))) {
        if ($audio.ContainsKey($x[0])) { continue }
        $pidFile = Join-Path $x[1] 'SherwoodCoopLAN\_robocze\pid.txt'
        if (-not (Test-Path -LiteralPath $pidFile)) { continue }
        $gp = [int](Get-Content -LiteralPath $pidFile | Select-Object -First 1)
        $g = Get-Process -Id $gp -ErrorAction SilentlyContinue
        if ($g -and ((Get-Date) - $g.StartTime).TotalSeconds -gt 25) {
            $audio[$x[0]] = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $project 'tools\audio_check.ps1') -ProcessId $gp -Seconds 2 | Out-String).Trim()
            Add-Rep "$($x[0]) audio (PID $gp): $($audio[$x[0]])"
            if ($g.MainWindowHandle -ne [IntPtr]::Zero) { Add-Rep "$($x[0]) PID $gp HAS A VISIBLE WINDOW" }
            if ($x[0] -eq 'host') {
                # WP-LAN-3: while the game runs, the backup and its journal are in <game>\coop\kopia_<time>, not in the package
                $jIn = @(Get-ChildItem -LiteralPath (Join-Path $hostDir 'coop') -Directory -Filter 'kopia_*' -ErrorAction SilentlyContinue | Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'stan.json') })
                $jOld = Test-Path -LiteralPath (Join-Path $hostDir 'SherwoodCoopLAN\_robocze\stan.json')
                $script:bakOk = ($jIn.Count -eq 1 -and -not $jOld -and (Test-Path -LiteralPath (Join-Path $jIn[0].FullName 'kopia\winmm.dll')))
                Add-Rep ("host backup during the run: {0} journal(s) in <game>\coop\kopia_* (with kopia\winmm.dll), the package's _robocze\stan.json: {1} -> {2}" -f $jIn.Count, $jOld, $(if ($script:bakOk) { 'PASS' } else { 'FAIL' }))
            }
        }
    }
    if ($sw.Elapsed.TotalSeconds % 30 -lt 2) { foreach ($v in @(Get-Visible)) { Add-Rep "visible Game.exe PID $($v.Id) - $($v.Path)" } }
    Start-Sleep -Seconds 2
}
foreach ($p in @($ph, $pc)) { if (-not $p.HasExited) { Add-Rep "script PID $($p.Id) still runs after 15 min - ended"; Stop-Process -Id $p.Id -Force } }
$ph.WaitForExit(); $pc.WaitForExit()
Add-Rep "host script exit $($ph.ExitCode), client script exit $($pc.ExitCode)"
foreach ($f in @($logH, $logC)) { foreach ($l in @(Get-Content -LiteralPath $f | Where-Object { $_ -match 'proba|BLAD|PASS|FAIL|Przywrac|przywroc|Tryb|Ustawienia|Gra zakon|WYNIK|Gotowe|Kopia|zapisy sesji|Imie w grze' })) { Add-Rep "  $(Split-Path -Leaf $f)| $l" } }
# the files after
$afterH = @(Get-Digest $hostDir $tracked)
$afterC = @(Get-Digest $cliGame ($tracked + @('Data\Savegame_coop')))
$dirsH2 = @(Get-Entries $hostDir)
$dH = @(Compare-Object $beforeH $afterH); $dC = @(Compare-Object $beforeC $afterC)
Add-Rep ("host folder files before = after: {0}{1}" -f $(if ($dH.Count) { 'NO' } else { 'yes' }), $(if ($dH.Count) { ' - ' + (($dH | ForEach-Object { "$($_.SideIndicator)$($_.InputObject)" }) -join '; ') } else { '' }))
Add-Rep ("host folder entries before = after: {0} ({1})" -f $(if (($dirsH -join ',') -eq ($dirsH2 -join ',')) { 'yes' } else { 'NO' }), ($dirsH2 -join ','))
Add-Rep ("client's game folder (read only) before = after: {0}" -f $(if ($dC.Count) { 'NO' } else { 'yes' }))
$cliCopy = Join-Path $cliDir 'SherwoodCoopLAN\_robocze\gra'
Add-Rep ("client's copy of the game removed: {0}" -f $(if (Test-Path -LiteralPath $cliCopy) { 'NO' } else { 'yes' }))
# the results' ZIPs: present, and without this computer's names and paths
$bad = @()
foreach ($d in @($hostDir, $cliDir)) {
    foreach ($z in @(Get-ChildItem -LiteralPath (Join-Path $d 'SherwoodCoopLAN') -Filter 'WYNIK_LAN_*.zip' | Sort-Object LastWriteTime | Select-Object -Last 1)) {
        $za = [IO.Compression.ZipFile]::OpenRead($z.FullName)
        try {
            $names = @($za.Entries | ForEach-Object FullName)
            Add-Rep "result $($z.Name) ($($z.Length) B): $($names -join ', ')"
            foreach ($e in $za.Entries) {
                if ($e.FullName -match '\.bmp$') { continue }
                $sr = New-Object IO.StreamReader($e.Open(), [Text.Encoding]::GetEncoding(28591)); $t = $sr.ReadToEnd(); $sr.Close()
                foreach ($needle in @($env:USERNAME, $env:COMPUTERNAME, $project, $mirrorRoot, 'C:\Users\')) {
                    if ($needle -and $t.IndexOf($needle, [StringComparison]::OrdinalIgnoreCase) -ge 0) { $bad += "$($z.Name)/$($e.FullName) holds '$needle'" }
                }
                if ($pw -and $t.Contains($pw)) { $bad += "$($z.Name)/$($e.FullName) holds the password" }
            }
        } finally { $za.Dispose() }
    }
}
Add-Rep ("results without names, paths and the password: {0}" -f $(if ($bad.Count) { 'NO - ' + ($bad -join '; ') } else { 'yes' }))
$silent = ($audio.Count -eq 2 -and @($audio.Values | Where-Object { $_ -notmatch 'no audio session' }).Count -eq 0)
$ok = ($script:bakOk -and $ph.ExitCode -eq 0 -and $pc.ExitCode -eq 0 -and $dH.Count -eq 0 -and $dC.Count -eq 0 -and ($dirsH -join ',') -eq ($dirsH2 -join ',') -and -not (Test-Path -LiteralPath $cliCopy) -and $bad.Count -eq 0 -and $silent)
Add-Rep ("DRY RUN: {0}" -f $(if ($ok) { 'PASS' } else { "FAIL (silent=$silent)" }))
$file = Join-Path $wout "proba_$pstamp.txt"
Set-Content -LiteralPath $file -Value $rep -Encoding UTF8
Write-Output "  ($file)"
if (-not $ok) { exit 1 }
