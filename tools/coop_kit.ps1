# WP-14 (docs\COOP_PLAN.md section 6.4, gate G1; notes docs\coop\WP-14.md): builds the partner's kit
# release\coop\SherwoodCoopKit.zip (untracked) - the G0 co-op build of winmm.dll, an INI at 1280x720 without HD (the one
# of mirror A in G0), the fixtures F1 / F2 for the co-op save folder, the recordings n1v / n3c / n2 with their reference
# files (the recording's light hash, rand, X / R, and the full hash of the reference replay of G0), a manifest of this
# PC's game files, the partner's one-click script (tools\coop_kit\test_coop.ps1 + URUCHOM_TEST.cmd / PRZYWROC.cmd) and
# CZYTAJ.txt. Reads the game folder, coopmirror\ and tools\out\coop\build only; writes only under release\coop\.
#
#   powershell -ExecutionPolicy Bypass -File tools\coop_kit.ps1                 build the kit
#   powershell -ExecutionPolicy Bypass -File tools\coop_kit.ps1 -Compare WYNIK.zip   = tools\coop_kit_compare.ps1
param(
    [string]$Out = '',
    [string]$Dll = '',
    [string]$DllSha = '246E9FEE30ECFB294D98ECFA479D40F5267566F04F3A9EAA15D5901E6031DA4C',   # the G0 build (docs\coop\G0.md section 1)
    [string]$Version = '1',
    [string]$Compare = ''
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
if ($Compare) { & (Join-Path $PSScriptRoot 'coop_kit_compare.ps1') -Wynik $Compare; exit $LASTEXITCODE }
$src     = Join-Path $PSScriptRoot 'coop_kit'
$relDir  = Join-Path $project 'release\coop'
if (-not $Out) { $Out = Join-Path $relDir 'SherwoodCoopKit.zip' }
if (-not $Dll) { $Dll = Join-Path $project 'tools\out\coop\build\Release\winmm.dll' }
$stage   = Join-Path $relDir 'SherwoodCoopKit'
$harA    = Join-Path $project 'coopmirror\A\tools\out\harness'
$fixRoot = Join-Path $project 'coopmirror\fixtures'

# What runs on the partner's PC (order = order of the runs; every run at every tick length). Entry "menu" = the main
# menu's "Graj!" + "Kontynuuj" of the fixture's Continue point, as tools\coop_lab.ps1 -Run did for n1v / n3c; "load" =
# "co load <slot>" from the main menu with the fixture's file <plant> laid as <slot> (WP-13; n2 = F2's Restart as
# N2Start, the briefing clicked away at <dismiss>). ref_tag = G0's reference replay in mirror A (its full hash).
$runs = @(
    [ordered]@{ session = 'n1v'; fixture = 'F1'; entry = 'menu'; ticks = 3000; min_ticks = 2900; ref_tag = 'g1a' },
    [ordered]@{ session = 'n3c'; fixture = 'F2'; entry = 'menu'; ticks = 2000; min_ticks = 1900; ref_tag = 'g3a' },
    [ordered]@{ session = 'n2';  fixture = 'F2'; entry = 'load'; slot = 'N2Start'; plant = 'Restart'; dismiss = '640,526'; ticks = 2500; min_ticks = 2400; ref_tag = 'g2a' }
)
$tickMs = @(5, 40)
# the game's files for the manifest (the root's program files; DATA\ without DATA\Savegame*, and 1045\ go whole) and for a
# copy of the game (the laboratory's lists, tools\coop_lab.ps1)
$manifestRoot = @('Game.exe', 'binkw32.dll', 'Fmod.dll', 'ddraw.dll', 'dxcfg.ini', 'SDL.dll', 'msvcm90.dll', 'msvcp90.dll', 'msvcr90.dll',
                  'Microsoft.VC90.CRT.manifest', 'goggame-1207659008.info')
$copyRoot  = @('Game.exe', 'binkw32.dll', 'Fmod.dll', 'ddraw.dll', 'dxcfg.ini', 'SDL.dll', 'msvcm90.dll', 'msvcp90.dll', 'msvcr90.dll', 'Microsoft.VC90.CRT.manifest')
$dataDirs  = @('Animations', 'Characters', 'Configuration', 'Interface', 'Levels', 'Musics', 'Sounds', 'Text')
$dataFiles = @('robinhood.bks', 'robinhood.dic', 'SaveGame.exe')

function Get-Sha([string]$f) { return (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash }
function Assert-Under([string]$path, [string]$dir) {
    $full = [IO.Path]::GetFullPath($path)
    if (-not $full.StartsWith($dir.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: $full is outside $dir" }
    return $full
}
function Copy-To([string]$from, [string]$relTo) {
    if (-not (Test-Path -LiteralPath $from)) { throw "missing: $from" }
    $to = Assert-Under (Join-Path $stage $relTo) $stage
    New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
    Copy-Item -LiteralPath $from -Destination $to -Force
}
# text with CRLF (and a BOM for UTF-8 texts with Polish letters - Notepad, cmd)
function Write-Text([string]$from, [string]$relTo, [switch]$Bom) {
    $text = [IO.File]::ReadAllText($from, [Text.Encoding]::UTF8)
    $text = ($text -replace "`r`n", "`n") -replace "`n", "`r`n"
    $to = Assert-Under (Join-Path $stage $relTo) $stage
    New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
    [IO.File]::WriteAllText($to, $text, (New-Object Text.UTF8Encoding($Bom.IsPresent)))
}

# ---- checks
$dllHash = Get-Sha $Dll
if ($dllHash -ne $DllSha) { throw "winmm.dll $Dll is $dllHash, not the G0 build $DllSha (-DllSha to choose another)" }
$exeSha = Get-Sha (Join-Path $project 'Game.exe')
$psrc = Get-Content -LiteralPath (Join-Path $src 'test_coop.ps1') -Raw
if ($psrc -match '[^\x00-\x7F]') { throw 'tools\coop_kit\test_coop.ps1 must be ASCII (PowerShell 5.1 reads it in the system code page)' }

# ---- the stage (only release\coop\SherwoodCoopKit\ is ever removed)
New-Item -ItemType Directory -Force $relDir | Out-Null
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath (Assert-Under $stage $relDir) -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null

Write-Text (Join-Path $src 'CZYTAJ.txt') 'CZYTAJ.txt' -Bom
Write-Text (Join-Path $src 'URUCHOM_TEST.cmd') 'URUCHOM_TEST.cmd'
Write-Text (Join-Path $src 'PRZYWROC.cmd') 'PRZYWROC.cmd'
Write-Text (Join-Path $src 'test_coop.ps1') 'pliki\test_coop.ps1'
Copy-To (Join-Path $project 'tools\audio_check.ps1') 'pliki\audio_check.ps1'
Copy-To $Dll 'pliki\winmm.dll'
Copy-To (Join-Path $project 'tools\testcfg\coop_A.ini') 'pliki\SherwoodFix_test.ini'
foreach ($fx in @($runs | ForEach-Object { $_.fixture } | Sort-Object -Unique)) {
    $fsrc = Join-Path $fixRoot $fx
    foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $fsrc 'Savegame') -Recurse -File)) { Copy-To $f.FullName ("pliki\zapisy\$fx\Savegame\" + $f.FullName.Substring((Join-Path $fsrc 'Savegame').Length + 1)) }
    Copy-To (Join-Path $fsrc 'Campaign.bck') "pliki\zapisy\$fx\Campaign.bck"
}
foreach ($r in $runs) {
    $s = $r.session
    Copy-To (Join-Path $harA "coop_${s}_cmds.txt") "pliki\nagrania\coop_${s}_cmds.txt"
    Copy-To (Join-Path $harA "coop_${s}_rec_exec.txt") "pliki\nagrania\coop_${s}_rec_exec.txt"
    foreach ($k in @('hash', 'rand')) { Copy-To (Join-Path $harA "coop_${s}_rec_$k.txt") "pliki\wzorce\coop_${s}_rec_$k.txt" }
    foreach ($k in @('hash', 'rand', 'exec', 'deep')) { Copy-To (Join-Path $harA "coop_${s}_$($r.ref_tag)_$k.txt") "pliki\wzorce\coop_${s}_$($r.ref_tag)_$k.txt" }
}
# the manifest of this PC's game files (read only) - the same rows the partner's script writes
$rows = New-Object System.Collections.Generic.List[string]
foreach ($n in $manifestRoot) { $f = Join-Path $project $n; if (Test-Path -LiteralPath $f -PathType Leaf) { $rows.Add(('{0} {1} {2}' -f (Get-Sha $f), (Get-Item -LiteralPath $f).Length, $n)) } else { $rows.Add("MISSING 0 $n") } }
foreach ($top in @('DATA', '1045')) {
    foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $project $top) -Recurse -File -Force)) {
        $rel = $f.FullName.Substring($project.Length + 1)
        if ($rel -match '^DATA\\Savegame') { continue }
        $rows.Add(('{0} {1} {2}' -f (Get-Sha $f.FullName), $f.Length, $rel))
    }
}
$manifest = @($rows | Sort-Object { $_.Split(' ', 3)[2].ToLowerInvariant() })
Set-Content -LiteralPath (Join-Path $stage 'pliki\wzorce\manifest_gry.txt') -Value $manifest -Encoding UTF8

$kitInfo = [ordered]@{
    kit = 'SherwoodCoopKit'; version = $Version; built = (Get-Date -Format 'yyyy-MM-dd HH:mm'); gate = 'G1 (docs\COOP_PLAN.md 6.4)'
    dll_sha256 = $dllHash; game_exe_sha256 = $exeSha; game_exe_size = (Get-Item -LiteralPath (Join-Path $project 'Game.exe')).Length
    tick_ms = $tickMs; runs = $runs
    manifest_root = $manifestRoot; copy_root = $copyRoot; copy_data_dirs = $dataDirs; copy_data_files = $dataFiles
}
$kitInfo | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $stage 'pliki\kit.json') -Encoding UTF8

# ---- the ZIP: entries "SherwoodCoopKit/..." with '/' (Compress-Archive of PowerShell 5.1 writes '\')
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$outFull = Assert-Under $Out $relDir
if (Test-Path -LiteralPath $outFull) { Remove-Item -LiteralPath $outFull -Force }
$fs = [IO.File]::Open($outFull, 'CreateNew')
$za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create)
$count = 0
try {
    foreach ($f in @(Get-ChildItem -LiteralPath $stage -Recurse -File | Sort-Object FullName)) {
        $name = 'SherwoodCoopKit/' + $f.FullName.Substring($stage.Length + 1).Replace('\', '/')
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($za, $f.FullName, $name, [IO.Compression.CompressionLevel]::Optimal)
        $count++
    }
} finally { $za.Dispose(); $fs.Dispose() }
Remove-Item -LiteralPath (Assert-Under $stage $relDir) -Recurse -Force      # the ZIP is the kit; the stage goes
$zipItem = Get-Item -LiteralPath $outFull
Write-Output ("kit: {0} ({1:N0} B, {2} files, SHA-256 {3})" -f $outFull, $zipItem.Length, $count, (Get-Sha $outFull))
Write-Output ("  winmm.dll {0}, Game.exe {1}, manifest {2} files, runs {3} x tick {4} ms" -f $dllHash.Substring(0, 16), $exeSha.Substring(0, 16), $manifest.Count, (($runs | ForEach-Object { $_.session }) -join ','), ($tickMs -join '/'))
