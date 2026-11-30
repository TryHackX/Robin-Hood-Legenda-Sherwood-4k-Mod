# SherwoodCoopKit - the co-op test for gate G1 (docs\COOP_PLAN.md section 6.4, docs\coop\WP-14.md), run on the PARTNER'S PC.
# Started by URUCHOM_TEST.cmd (one double click, no administrator, no UAC). ASCII only: Windows PowerShell 5.1 reads a
# file without a BOM in the system code page.
#
# What it does: finds the GOG game, checks Game.exe as winmm.dll does (the GOG edition's routines), then replays the
# recordings of kit.json (each at every tick length of kit.json) in a HIDDEN, SILENT instance of the game (test mode of
# the mod: own desktop, no sound, input only from this script through tools\out\harness\cmd.txt - files, no network
# port), collects the hash files, logs, the CPU / OS, a manifest of the game's files, and zips them for sending back.
#
# The player's files: in the game folder ("miejsce" mode) winmm.dll, SherwoodFix.ini / .log, dxcfg.ini, Campaign.bck and
# DATA\Configuration\* are copied to _robocze\kopia first and put back at the end (finally; after a closed window: at the
# next start, or PRZYWROC.cmd - the journal _robocze\stan.json). DATA\Savegame is only read (hashed before / after; a copy
# is kept until the end and used only if it changed). The co-op process saves into its own folder (Data\Savegame_coop,
# made from the kit's fixtures and removed at the end). A game folder that is not writable without administrator rights
# (Program Files) or marked "run as administrator": "kopia" mode - the game's files are copied into _robocze\gra and the
# test runs there; the game folder is then only read.
#
#   URUCHOM_TEST.cmd                         the partner's way
#   -Gra <folder>                            the game folder (else: the kit's parent folder, GOG's registry, the usual
#                                            folders on every fixed drive, a folder dialog)
#   -Tryb auto|miejsce|kopia                 auto = miejsce when allowed
#   -Tylko n1v,n2  -Takty 5                  a subset (tests of the kit)
#   -TylkoPrzywroc                           only the recovery from the journal (PRZYWROC.cmd)
#   -TylkoSzukaj                             only find and check the game folder; changes nothing
param(
    [string]$Gra = '',
    [ValidateSet('auto', 'miejsce', 'kopia')][string]$Tryb = 'auto',
    [string]$Tylko = '',
    [string]$Takty = '',
    [switch]$TylkoPrzywroc,
    [switch]$TylkoSzukaj
)
$ErrorActionPreference = 'Stop'
$pliki   = $PSScriptRoot                                  # <kit>\pliki
$kitDir  = Split-Path -Parent $pliki                      # <kit>
$work    = Join-Path $kitDir '_robocze'
$journal = Join-Path $work 'stan.json'
$kit     = Get-Content -LiteralPath (Join-Path $pliki 'kit.json') -Raw | ConvertFrom-Json
$interactive = [Environment]::UserInteractive -and -not [Console]::IsInputRedirected
$report  = New-Object System.Collections.Generic.List[string]
$stamp   = Get-Date -Format 'yyyyMMdd_HHmm'
$resDir  = Join-Path $work "wynik_$stamp"

function Say([string]$s, [string]$color = '') {
    $line = '[{0}] {1}' -f (Get-Date -Format 'HH:mm:ss'), $s
    $report.Add($line)
    if ($color) { Write-Host $line -ForegroundColor $color } else { Write-Host $line }
}
function Get-Sha([string]$f) { return (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash }

# ------------------------------------------------------------------------------------------- the game folder
$gogId = '1207659008'
function Test-GameDir([string]$d) {
    if (-not $d) { return $false }
    return (Test-Path -LiteralPath (Join-Path $d 'Game.exe') -PathType Leaf) -and (Test-Path -LiteralPath (Join-Path $d 'DATA\robinhood.bks') -PathType Leaf)
}
function Find-Game {
    if ($Gra) { return [IO.Path]::GetFullPath($Gra) }
    $parent = Split-Path -Parent $kitDir
    if (Test-GameDir $parent) { return $parent }
    foreach ($k in @("HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games\$gogId", "HKLM:\SOFTWARE\GOG.com\Games\$gogId", "HKCU:\SOFTWARE\GOG.com\Games\$gogId")) {
        try { $p = (Get-ItemProperty -LiteralPath $k -ErrorAction Stop).path; if (Test-GameDir $p) { return $p.TrimEnd('\') } } catch { }
    }
    $rels = @('GOG Games', 'GOG Galaxy\Games', 'Program Files (x86)\GOG Galaxy\Games', 'Program Files (x86)\GOG.com', 'Program Files\GOG Galaxy\Games', 'Games', 'Gry')
    foreach ($drv in @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady })) {
        foreach ($rel in $rels) {
            $base = Join-Path $drv.RootDirectory.FullName $rel
            if (-not (Test-Path -LiteralPath $base)) { continue }
            foreach ($d in @(Get-ChildItem -LiteralPath $base -Directory -Filter 'Robin Hood*' -ErrorAction SilentlyContinue)) { if (Test-GameDir $d.FullName) { return $d.FullName } }
        }
    }
    if (-not $interactive) { return '' }
    Say 'Nie znalazlem gry automatycznie - wskaz jej folder (ten z plikiem Game.exe) w oknie, ktore sie otworzy.' 'Yellow'
    try {
        Add-Type -AssemblyName System.Windows.Forms
        $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
        $dlg.Description = 'Folder gry Robin Hood - Legenda Sherwood (z plikiem Game.exe)'
        if ($dlg.ShowDialog() -eq 'OK' -and (Test-GameDir $dlg.SelectedPath)) { return $dlg.SelectedPath }
    } catch { }
    return ''
}
# The check winmm.dll makes (src\dllmain.cpp kSignatures): eleven routines of the GOG Game.exe, byte for byte - here read
# from the file through its section table instead of from memory.
$signatures = @(
    @(0x0060F250, '53 56 57 8B 3D C8 72 67 00 FF'), @(0x005ECBD0, '6A FF 68 78 29 67 00 64 A1 00'),
    @(0x0053B330, '6A FF 68 38 6C 66 00 64 A1 00'), @(0x004D0400, '64 A1 00 00 00 00 6A FF 68 20'),
    @(0x005BBA00, '6A FF 68 7B F5 66 00 64 A1 00'), @(0x004C1AB0, '53 56 8B 74 24 0C 57 6A 04 68'),
    @(0x004DEE70, 'D9 05 9C 74 67 00 D8 B1 5C 47'), @(0x0060F8F0, '83 EC 20 8D 44 24 00 50 FF 15'),
    @(0x005F1CA0, '64 A1 00 00 00 00 6A FF 68 20'), @(0x0053C390, '83 EC 10 53 55 56 8B F1 57 8B'),
    @(0x00622EB4, '55 89 E5 60 8B 55 18 8B 4D 14'))
function Test-GameExe([string]$exe) {
    $b = [IO.File]::ReadAllBytes($exe)
    $r = [ordered]@{ ok = $false; size = $b.Length; stamp = ''; bad = 0; why = '' }
    if ($b.Length -lt 0x400 -or $b[0] -ne 0x4D -or $b[1] -ne 0x5A) { $r.why = 'not a program file'; return $r }
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    if ($pe -lt 0 -or $pe + 0x200 -gt $b.Length -or $b[$pe] -ne 0x50 -or $b[$pe + 1] -ne 0x45) { $r.why = 'no PE header'; return $r }
    $nsec = [BitConverter]::ToUInt16($b, $pe + 6)
    $r.stamp = '{0:X8}' -f [BitConverter]::ToUInt32($b, $pe + 8)
    $optSize = [BitConverter]::ToUInt16($b, $pe + 20)
    $opt = $pe + 24
    $base = [BitConverter]::ToUInt32($b, $opt + 28)
    $sec = $opt + $optSize
    foreach ($s in $signatures) {
        $rva = [int64]$s[0] - $base
        $off = -1
        for ($i = 0; $i -lt $nsec; $i++) {
            $h = $sec + 40 * $i
            $va = [BitConverter]::ToUInt32($b, $h + 12); $vs = [BitConverter]::ToUInt32($b, $h + 8)
            $raw = [BitConverter]::ToUInt32($b, $h + 20); $rs = [BitConverter]::ToUInt32($b, $h + 16)
            if ($rva -ge $va -and $rva -lt $va + [Math]::Max($vs, $rs)) { $off = $rva - $va + $raw; break }
        }
        $want = @($s[1] -split ' ' | ForEach-Object { [Convert]::ToByte($_, 16) })
        $same = ($off -ge 0 -and $off + $want.Count -le $b.Length)
        if ($same) { for ($j = 0; $j -lt $want.Count; $j++) { if ($b[$off + $j] -ne $want[$j]) { $same = $false; break } } }
        if (-not $same) { $r.bad++ }
    }
    $r.ok = ($r.bad -eq 0)
    if (-not $r.ok) { $r.why = "$($r.bad) of $($signatures.Count) known routines differ" }
    return $r
}
# Is Game.exe marked "run as administrator" for this path (GOG sets RUNASADMIN in its launch flags)?
function Test-AdminLayer([string]$exe) {
    foreach ($k in @('HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers', 'HKLM:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers',
                     'HKLM:\Software\WOW6432Node\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers')) {
        try {
            $props = (Get-ItemProperty -LiteralPath $k -ErrorAction Stop).PSObject.Properties
            foreach ($p in $props) { if ($p.Name -ieq $exe -and "$($p.Value)" -match 'RUNASADMIN') { return $true } }
        } catch { }
    }
    return $false
}
function Test-Writable([string]$d) {
    $probe = Join-Path $d ('_sherwoodkit_proba_{0}.tmp' -f $PID)
    try { [IO.File]::WriteAllText($probe, 'x'); Remove-Item -LiteralPath $probe -Force; return $true } catch { return $false }
}

# ------------------------------------------------------------------------------------------- what is protected
# Files of the game folder the test may change: copied before, put back after (in "miejsce" mode).
function Get-TrackedList([string]$game) {
    $list = @('winmm.dll', 'SherwoodFix.ini', 'SherwoodFix.log', 'dxcfg.ini', 'Campaign.bck')
    $cfg = Join-Path $game 'DATA\Configuration'
    if (Test-Path -LiteralPath $cfg) { $list += @(Get-ChildItem -LiteralPath $cfg -File -Force | ForEach-Object { "DATA\Configuration\$($_.Name)" }) }
    return $list
}
function Get-SavesDigest([string]$game) {
    $d = Join-Path $game 'DATA\Savegame'
    if (-not (Test-Path -LiteralPath $d)) { return 'none' }
    $rows = @(Get-ChildItem -LiteralPath $d -Recurse -File -Force | Sort-Object FullName | ForEach-Object { '{0} {1} {2}' -f (Get-Sha $_.FullName), $_.Length, $_.FullName.Substring($game.Length + 1) })
    $sha = [Security.Cryptography.SHA256]::Create()
    $h = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($rows -join "`n")))).Replace('-', '')
    return "$($rows.Count) files $h"
}
function Save-Journal($j) { $j | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $journal -Encoding UTF8 }

# Everything back as it was - from the journal; safe to call twice. Returns the list of problems ('' = none).
function Restore-All {
    if (-not (Test-Path -LiteralPath $journal)) { return @() }
    $j = Get-Content -LiteralPath $journal -Raw | ConvertFrom-Json
    $problems = @()
    # 1. the test's Game.exe (by its process id, only when it is the Game.exe this kit started)
    if ($j.pid) {
        try {
            $p = Get-Process -Id ([int]$j.pid) -ErrorAction Stop
            $path = ''; try { $path = $p.Path } catch { }
            if ($p.ProcessName -eq 'Game' -and $path -and $path.StartsWith($j.root, [StringComparison]::OrdinalIgnoreCase)) {
                Stop-Process -Id $p.Id -Force
                $p.WaitForExit(15000) | Out-Null
                Say "zatrzymany testowy Game.exe (PID $($j.pid))"
            }
        } catch { }
        $j.pid = 0
    }
    Start-Sleep -Milliseconds 500
    $game = $j.game
    if ($j.mode -eq 'miejsce') {
        foreach ($it in @($j.items)) {
            $target = Join-Path $game $it.rel
            try {
                if ($it.existed) {
                    $now = if (Test-Path -LiteralPath $target) { Get-Sha $target } else { '' }
                    $mtimeNow = if (Test-Path -LiteralPath $target) { (Get-Item -LiteralPath $target -Force).LastWriteTimeUtc.Ticks } else { 0 }
                    if ($now -ne $it.sha -or $mtimeNow -ne [int64]$it.mtime) {
                        Copy-Item -LiteralPath (Join-Path $work "kopia\$($it.rel)") -Destination $target -Force
                    }
                    if ((Get-Sha $target) -ne $it.sha) { $problems += "$($it.rel): po przywroceniu inna zawartosc" }
                } elseif (Test-Path -LiteralPath $target) {
                    Remove-Item -LiteralPath $target -Force
                }
            } catch { $problems += "$($it.rel): $($_.Exception.Message)" }
        }
    }
    # 2. the folders this test made (only those that were not there before it started)
    foreach ($d in @($j.madeDirs)) {
        $full = Join-Path $j.root $d
        try { if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force } } catch { $problems += "${d}: $($_.Exception.Message)" }
    }
    foreach ($f in @($j.madeFiles)) {
        $full = Join-Path $j.root $f
        try { if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Force } } catch { $problems += "${f}: $($_.Exception.Message)" }
    }
    # 3. the player's saves: only read by the test - if they changed anyway, the copy goes back (new files are moved aside)
    $digest = Get-SavesDigest $game
    if ($digest -ne $j.saves) {
        $problems += "DATA\Savegame zmienil sie w trakcie testu ($($j.saves) -> $digest) - przywracam z kopii"
        $copy = Join-Path $work 'kopia_zapisow'
        $sg = Join-Path $game 'DATA\Savegame'
        foreach ($f in @(Get-ChildItem -LiteralPath $sg -Recurse -File -Force)) {
            $rel = $f.FullName.Substring($sg.Length + 1)
            if (-not (Test-Path -LiteralPath (Join-Path $copy $rel))) {
                $aside = Join-Path $work "nowe_pliki_zapisow\$rel"
                New-Item -ItemType Directory -Force (Split-Path -Parent $aside) | Out-Null
                Move-Item -LiteralPath $f.FullName -Destination $aside -Force
            }
        }
        foreach ($f in @(Get-ChildItem -LiteralPath $copy -Recurse -File -Force)) {
            $rel = $f.FullName.Substring($copy.Length + 1)
            $to = Join-Path $sg $rel
            New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
            Copy-Item -LiteralPath $f.FullName -Destination $to -Force
        }
        $digest = Get-SavesDigest $game
        if ($digest -ne $j.saves) { $problems += "DATA\Savegame po przywroceniu nadal inny: $digest" }
    }
    $j | Add-Member -NotePropertyName savesAfter -NotePropertyValue $digest -Force
    # 4. the copy of the game ("kopia" mode)
    if ($j.mode -eq 'kopia') {
        try { if (Test-Path -LiteralPath (Join-Path $work 'gra')) { Remove-Item -LiteralPath (Join-Path $work 'gra') -Recurse -Force } } catch { $problems += "kopia gry: $($_.Exception.Message)" }
    }
    # the record of what was checked (for the result), then the journal and the backups go
    $lines = @("tryb: $($j.mode)", "DATA\Savegame przed: $($j.saves)", "DATA\Savegame po:    $digest")
    if ($j.mode -eq 'miejsce') {
        foreach ($it in @($j.items)) {
            $target = Join-Path $game $it.rel
            $now = if (Test-Path -LiteralPath $target) { Get-Sha $target } else { 'brak' }
            $was = if ($it.existed) { $it.sha } else { 'brak' }
            $lines += ('{0} {1} {2}  {3}' -f $(if ($now -eq $was) { 'OK  ' } else { 'ROZNE' }), $was, $now, $it.rel)
        }
    }
    $lines += "przywracanie: $(if ($problems.Count) { 'PROBLEMY: ' + ($problems -join '; ') } else { 'bez problemow' })"
    $script:restoreLines = $lines
    if ($problems.Count -eq 0) {
        Remove-Item -LiteralPath $journal -Force
        foreach ($d in @('kopia', 'kopia_zapisow')) { $full = Join-Path $work $d; if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force } }
    } else {
        Save-Journal $j
    }
    return $problems
}

# ------------------------------------------------------------------------------------------- the instance
$script:seq = 0
$script:harness = ''
function Send-Cmd([string]$c, [int]$timeoutMs = 15000) {
    $script:seq++
    $seq = $script:seq
    $fs = [IO.File]::Open((Join-Path $script:harness 'cmd.txt'), 'Append', 'Write', 'ReadWrite')
    $bytes = [Text.Encoding]::ASCII.GetBytes("$seq $c`n")
    $fs.Write($bytes, 0, $bytes.Length); $fs.Close()
    $ack = Join-Path $script:harness 'ack.txt'
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        if (Test-Path -LiteralPath $ack) {
            try {
                $fsr = [IO.File]::Open($ack, 'Open', 'Read', 'ReadWrite'); $sr = New-Object IO.StreamReader($fsr); $text = $sr.ReadToEnd(); $sr.Close()
                $hit = $text -split "`n" | Where-Object { $_ -match "^$seq " } | Select-Object -Last 1
                if ($hit) { return $hit.Trim().Substring("$seq ".Length) }
            } catch { }
        }
        Start-Sleep -Milliseconds 30
    }
    return "err no answer in $timeoutMs ms"
}
function Get-Field([string]$stat, [string]$key) { if ($stat -match "(?:^| )$key=(\S+)") { return $matches[1] }; return '' }
function Get-Tick { $t = Get-Field (Send-Cmd 'stat' 5000) 'tick'; if ($t -match '^\d+$') { return [int]$t }; return -1 }
function Get-SessionTick { $st = Send-Cmd 'co session' 5000; if ($st -match '^ok session=(rec|play) .*? tick=(\d+)') { return [int]$matches[2] }; return -1 }
function Read-GameLog([string]$root) {
    $log = Join-Path $root 'SherwoodFix.log'
    if (-not (Test-Path -LiteralPath $log)) { return @() }
    try { $fs = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite'); $sr = New-Object IO.StreamReader($fs, [Text.Encoding]::Default); $t = $sr.ReadToEnd(); $sr.Close(); return @($t -split "`r?`n") } catch { return @() }
}
function Get-OtherGames([int]$mine) {
    return @(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { $_.Id -ne $mine })
}
# As tools\coop_lab.ps1 Wait-MainMenu: the start's slide show and video (640x480) skipped with Esc, then the main menu.
function Wait-MainMenu {
    $st = ''
    foreach ($i in 1..60) { Start-Sleep -Milliseconds 500; $st = Send-Cmd 'stat' 3000; if ($st -match '^ok') { break } }
    if ($st -notmatch '^ok') { return "gra nie odpowiada ($st)" }
    if ($st -notmatch 'desktopBlocked=') { return 'kursor nie jest odciety od pulpitu (brak desktopBlocked= w stat)' }
    $sawVideo = $false; $calm = 0
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt 120) {
        $st = Send-Cmd 'stat' 5000
        if ($st -match 'internal=640x480') { $sawVideo = $true; $calm = 0; [void](Send-Cmd 'key 0x01'); Start-Sleep -Milliseconds 1300; continue }
        if ($sawVideo -or $sw.Elapsed.TotalSeconds -gt 20) { $calm++; if ($calm -ge 3) { break } }
        Start-Sleep -Milliseconds 600
    }
    $st = Send-Cmd 'stat' 5000
    if ($st -notmatch 'internal=(\d+)x(\d+)' -or $st -match 'internal=640x480') { return "menu glowne nie pojawilo sie: $st" }
    return ''
}
# As tools\coop_lab.ps1 Enter-FromMenu: "Graj!" (the profile's Continue point), the pause menu, "Kontynuuj".
function Enter-FromMenu {
    $st = Send-Cmd 'stat' 5000
    if ($st -notmatch 'internal=(\d+)x(\d+)' -or $st -match 'internal=640x480') { return "to nie menu glowne: $st" }
    $w = [int]$matches[1]; $h = [int]$matches[2]
    $mv = Send-Cmd ("moveto {0} {1}" -f ([int]($w / 2) + 234), ([int]($h / 2) - 27))
    if ($mv -notmatch '^ok') { return "kursor nie doszedl do 'Graj!': $mv" }
    [void](Send-Cmd 'click')
    $ok = $false
    foreach ($i in 1..80) { Start-Sleep -Milliseconds 500; $st = Send-Cmd 'stat' 5000; if ($st -match 'engine=1 map=[1-9]') { $ok = $true; break } }
    if (-not $ok) { return "misja sie nie wczytala ($st)" }
    Start-Sleep -Seconds 2
    $t1 = Get-Tick; $stand = $false; $grows = 0
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt 12) {
        Start-Sleep -Milliseconds 800
        $t2 = Get-Tick
        if ($t2 -ge 0 -and $t2 -eq $t1) { $stand = $true; break }
        if ($t2 -gt $t1) { $grows += ($t2 - $t1) }
        $t1 = $t2
    }
    if (-not $stand) { if ($grows -ge 50) { return '' }; return "licznik taktow ani nie stoi w menu pauzy, ani nie rosnie (takt $t1)" }
    $t2 = $t1
    foreach ($attempt in 1..2) {
        $mv = Send-Cmd ("moveto {0} {1}" -f ([int]($w / 2) + 236), ([int]($h / 2) + 14))
        if ($mv -notmatch '^ok') { Start-Sleep -Seconds 2; continue }
        [void](Send-Cmd 'click')
        foreach ($i in 1..30) { Start-Sleep -Milliseconds 500; $t2 = Get-Tick; if ($t2 -gt $t1 + 2) { return '' } }
        $t1 = Get-Tick
    }
    return "gra nie rusza po 'Kontynuuj' (takt $t2)"
}
# As tools\out\coop\g0\lab.ps1 -LoadKey: "co load SLOT" from the main menu (no click), then the briefing clicked away
# while the session has no tick yet.
function Enter-ByLoad($run) {
    $r = Send-Cmd "co load $($run.slot)"
    if ($r -notmatch '^ok') { return "co load: $r" }
    $ok = $false; $s = ''
    foreach ($i in 1..160) { Start-Sleep -Milliseconds 500; $s = Send-Cmd 'co sync' 5000; if ($s -match 'level=1 ' -and $s -match 'last load [1-9]') { $ok = $true; break } }
    if (-not $ok) { return "wczytanie nie nastapilo: $s" }
    if ($run.dismiss) {
        $xy = $run.dismiss -split ','
        foreach ($i in 1..12) {
            Start-Sleep -Milliseconds 1500
            if ((Get-SessionTick) -ge 0) { break }
            [void](Send-Cmd "moveto $($xy[0]) $($xy[1])"); [void](Send-Cmd 'click')
        }
    }
    return ''
}

function Start-Game([string]$root, [int]$tickMs, $j) {
    $others = @(Get-Process -Name Game -ErrorAction SilentlyContinue)
    if ($others.Count) { throw "GRA_DZIALA: dziala Game.exe (PID $($others[0].Id)) - zamknij gre i uruchom test jeszcze raz" }
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $root 'Game.exe'
    $psi.WorkingDirectory = $root
    $psi.UseShellExecute = $false          # CreateProcess: never a UAC prompt (an exe that demands elevation fails with 740)
    $vars = [ordered]@{
        '__COMPAT_LAYER'              = 'RunAsInvoker DWM8And16BitMitigation 8And16BitAggregateBlts HighDpiAware'
        'SHERWOODFIX_TEST'            = '1'
        'SHERWOODFIX_INI'             = (Join-Path $pliki 'SherwoodFix_test.ini')
        'SHERWOODFIX_NO_FOREGROUND'   = '1'
        'SHERWOODFIX_COOP'            = '1'
        'SHERWOODFIX_SAVEROOT'        = $j.saveRoot
        'SHERWOODFIX_COOP_DEEPEVERY'  = '1'
    }
    if ($tickMs -ne 40) { $vars['SHERWOODFIX_TICKMS'] = "$tickMs" }
    foreach ($k in @('SHERWOODFIX_LAB', 'SHERWOODFIX_TICKMS', 'SHERWOODFIX_HDROOT', 'SHERWOODFIX_QUIET', 'SHERWOODFIX_NOPRESENT', 'SHERWOODFIX_COOP_ADDR', 'SHERWOODFIX_COOP_PORT')) {
        if ($psi.EnvironmentVariables.ContainsKey($k)) { $psi.EnvironmentVariables.Remove($k) }
    }
    foreach ($k in $vars.Keys) { $psi.EnvironmentVariables[$k] = $vars[$k] }
    try { $p = [Diagnostics.Process]::Start($psi) }
    catch [ComponentModel.Win32Exception] {
        if ($_.Exception.NativeErrorCode -eq 740) { throw 'ELEVATION740' }
        throw
    }
    $j.pid = $p.Id
    Save-Journal $j
    return $p
}
function Stop-Game($p) {
    if (-not $p -or $p.HasExited) { return 'juz zakonczony' }
    [void](Send-Cmd 'quit' 2500)
    if ($p.WaitForExit(8000)) { return 'quit' }
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    $p.WaitForExit(10000) | Out-Null
    return 'zakonczony po numerze procesu'
}

# One replay: the co-op folder and Campaign.bck from the fixture, the recording's files into tools\out\harness, a hidden
# instance, "co play", the level, N session ticks, the files of the run into the result.
function Invoke-Run([string]$root, $run, [int]$tickMs, $j, [string]$label) {
    $tag = "k$tickMs"
    $s = $run.session
    $info = [ordered]@{ session = $s; tag = $tag; tick_ms = $tickMs; fixture = $run.fixture; entry = $run.entry; wanted = [int]$run.ticks; ticks = -1; tempo = ''; result = ''; fail = '' }
    $fail = @()
    $p = $null
    $t0 = Get-Date
    try {
        $script:harness = Join-Path $root 'tools\out\harness'
        New-Item -ItemType Directory -Force $script:harness | Out-Null
        foreach ($f in @(Get-ChildItem -LiteralPath $script:harness -File -Force | Where-Object { $_.Name -like "coop_${s}_${tag}_*" -or $_.Name -in @('cmd.txt', 'ack.txt', 'seq.txt', 'coop_sync.txt') })) { Remove-Item -LiteralPath $f.FullName -Force }
        $script:seq = 0
        foreach ($leaf in @("coop_${s}_cmds.txt", "coop_${s}_rec_exec.txt")) { Copy-Item -LiteralPath (Join-Path $pliki "nagrania\$leaf") -Destination (Join-Path $script:harness $leaf) -Force }
        # the co-op save folder = the fixture (as the laboratory's -ResetSaves + the DLL's refresh), the slot planted
        $sr = Join-Path $root $j.saveRoot
        if (Test-Path -LiteralPath $sr) { Remove-Item -LiteralPath $sr -Recurse -Force }
        Copy-Item -LiteralPath (Join-Path $pliki "zapisy\$($run.fixture)\Savegame") -Destination $sr -Recurse -Force
        Set-Content -LiteralPath (Join-Path $sr '_sherwoodcoopkit.txt') -Value 'SherwoodCoopKit: folder testu co-op (usuwany po tescie)' -Encoding ascii
        if ($run.slot -and $run.plant) {
            foreach ($suffix in @('', '_t')) {
                $from = Join-Path $pliki "zapisy\$($run.fixture)\Savegame\Profile_001\$($run.plant)$suffix"
                if (Test-Path -LiteralPath $from) { Copy-Item -LiteralPath $from -Destination (Join-Path $sr "Profile_001\$($run.slot)$suffix") -Force }
            }
        }
        Copy-Item -LiteralPath (Join-Path $pliki "zapisy\$($run.fixture)\Campaign.bck") -Destination (Join-Path $root 'Campaign.bck') -Force
        Say "$label - start ukrytej gry (takt $tickMs ms)"
        $p = Start-Game $root $tickMs $j
        $err = Wait-MainMenu
        if ($err) { throw $err }
        $saveLine = @(Read-GameLog $root | Where-Object { $_ -like "*saveroot - the game's save folder is '*" } | Select-Object -First 1)
        $redirected = ($saveLine.Count -eq 1) -and ($saveLine[0] -match "save folder is '([^']+)'") -and ($matches[1] -eq $j.saveRoot)
        if (-not $redirected) { throw "mod nie przekierowal zapisow do $($j.saveRoot) - test przerwany (zapisy gracza nietkniete)" }
        $arm = Send-Cmd "co play $s $tag"
        if ($arm -notmatch '^ok armed') { throw "modul co-op nie przyjal powtorki: $arm" }
        $err = if ($run.entry -eq 'load') { Enter-ByLoad $run } else { Enter-FromMenu }
        if ($err) { throw $err }
        $tick0 = Get-Date
        $last = -2; $stall = [Diagnostics.Stopwatch]::StartNew(); $lim = [Diagnostics.Stopwatch]::StartNew()
        $limitSec = [int]([int]$run.ticks / 25 * 3 + 120)
        $shown = -1000
        while ($true) {
            if ($p.HasExited) { throw "gra zakonczyla sie sama w takcie $last (kod $($p.ExitCode))" }
            $o = @(Get-OtherGames $p.Id)
            if ($o.Count) { throw "GRA_DZIALA: uruchomiono gre (Game.exe PID $($o[0].Id)) - test przerwany" }
            $t = Get-SessionTick
            if ($t -ne $last) { $last = $t; $stall.Restart() }
            if ($t -ge [int]$run.ticks) { break }
            if ($stall.Elapsed.TotalSeconds -gt 40) { throw "brak taktu przez 40 s (takt $t)" }
            if ($lim.Elapsed.TotalSeconds -gt $limitSec) { throw "tylko $t z $($run.ticks) taktow w $limitSec s" }
            if ($t - $shown -ge 500) { Write-Host ("    takt {0} / {1}" -f $t, $run.ticks); $shown = $t }
            Start-Sleep -Milliseconds 1000
        }
        $info.ticks = $last
        $sec = ((Get-Date) - $tick0).TotalSeconds
        if ($sec -gt 0) { $info.tempo = '{0:N1}' -f ($last / $sec) }
        $info.result = Send-Cmd 'co session' 5000
        $info['tr'] = Send-Cmd 'co tr' 5000
        $info['stop'] = Send-Cmd 'co stop' 8000
        $info['stat'] = Send-Cmd 'stat' 5000
        try {
            $a = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $pliki 'audio_check.ps1') -ProcessId $p.Id -Seconds 2 2>&1 | ForEach-Object { "$_" })
            $info['audio'] = ($a -join ' ').Trim()
        } catch { $info['audio'] = "sprawdzenie dzwieku nie zadzialalo: $($_.Exception.Message)" }
    } catch {
        $m = $_.Exception.Message
        if ($m -eq 'ELEVATION740' -or $m -like 'GRA_DZIALA*') { throw }
        $fail += $m
    } finally {
        if ($p) { $info['stopped'] = Stop-Game $p; $j.pid = 0; Save-Journal $j }
    }
    # the run's files into the result
    $dst = Join-Path $resDir "przebiegi\${s}_$tag"
    New-Item -ItemType Directory -Force $dst | Out-Null
    if ($script:harness -and (Test-Path -LiteralPath $script:harness)) {
        foreach ($f in @(Get-ChildItem -LiteralPath $script:harness -File -Force | Where-Object { $_.Name -like "coop_${s}_${tag}_*" })) { Copy-Item -LiteralPath $f.FullName -Destination $dst -Force }
        $sync = Join-Path $script:harness 'coop_sync.txt'
        if (Test-Path -LiteralPath $sync) { Copy-Item -LiteralPath $sync -Destination (Join-Path $dst 'coop_sync.txt') -Force }
    }
    $log = Join-Path $root 'SherwoodFix.log'
    if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log -Destination (Join-Path $dst 'SherwoodFix.log') -Force }
    if ($info.ticks -lt [int]$run.ticks) { $fail += "takty: $($info.ticks) z $($run.ticks)" }
    if ($info.result -and $info.result -notmatch 'misX=0/\d+ misR=0') { $fail += 'dziennik polecen inny niz w nagraniu (misX / misR)' }
    if ($info['audio'] -and $info['audio'] -notmatch 'no audio session') { $fail += "dzwiek: $($info['audio'])" }
    $info.fail = ($fail -join '; ')
    $info['seconds'] = [int]((Get-Date) - $t0).TotalSeconds
    $info.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" } | Set-Content -LiteralPath (Join-Path $dst 'przebieg.txt') -Encoding UTF8
    if ($fail.Count) { Say "$label - NIE UDALO SIE: $($info.fail)" 'Red' }
    else { Say ("$label - gotowe: {0} taktow, {1} taktow/s, {2} s" -f $info.ticks, $info.tempo, $info['seconds']) 'Green' }
    return ($fail.Count -eq 0)
}

# ------------------------------------------------------------------------------------------- information and the result
function Write-SystemInfo([string]$file, [string]$game, $exeCheck, [string]$mode) {
    $l = @("SherwoodCoopKit $($kit.version) (zbudowany $($kit.built)), test $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
    try {
        foreach ($c in @(Get-CimInstance Win32_Processor)) {
            $l += "cpu: $($c.Name.Trim())"
            $l += "cpu_id: $($c.Manufacturer) | $($c.Caption) | cores=$($c.NumberOfCores) logical=$($c.NumberOfLogicalProcessors) max_mhz=$($c.MaxClockSpeed) l2_kb=$($c.L2CacheSize) l3_kb=$($c.L3CacheSize)"
        }
    } catch { $l += "cpu: ? ($($_.Exception.Message))" }
    try { $r = Get-ItemProperty -LiteralPath 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0'; $l += "cpu_reg: $($r.ProcessorNameString.Trim()) | $($r.Identifier) | $($r.VendorIdentifier)" } catch { }
    try {
        $os = Get-CimInstance Win32_OperatingSystem
        $cv = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
        $l += "os: $($os.Caption) $($os.OSArchitecture) | version $($os.Version) | $($cv.DisplayVersion) build $($cv.CurrentBuildNumber).$($cv.UBR) | locale $($os.Locale)"
        $l += ('ram_gb: {0:N1}' -f ($os.TotalVisibleMemorySize / 1MB))
    } catch { $l += "os: ? ($($_.Exception.Message))" }
    try { foreach ($g in @(Get-CimInstance Win32_VideoController)) { $l += "gpu: $($g.Name) | driver $($g.DriverVersion)" } } catch { }
    $l += "powershell: $($PSVersionTable.PSVersion)"
    $loc = if ($game -match '\\Program Files') { 'Program Files' } else { 'inny' }
    $l += "game_folder: $loc | mode $mode"
    $l += "game_exe: sha256 $($exeCheck.sha) size $($exeCheck.size) stamp $($exeCheck.stamp) gog_check $(if ($exeCheck.ok) { 'OK' } else { 'FAIL ' + $exeCheck.why }) same_as_reference $($exeCheck.sha -eq $kit.game_exe_sha256)"
    $l += "dll: $($kit.dll_sha256)"
    Set-Content -LiteralPath $file -Value $l -Encoding UTF8
}
# The game's files: SHA-256 and size of DATA\ (without the saves), 1045\ and the program files of the root.
function Write-Manifest([string]$game, [string]$file) {
    $rows = New-Object System.Collections.Generic.List[string]
    foreach ($n in @($kit.manifest_root)) { $f = Join-Path $game $n; if (Test-Path -LiteralPath $f -PathType Leaf) { $rows.Add(('{0} {1} {2}' -f (Get-Sha $f), (Get-Item -LiteralPath $f -Force).Length, $n)) } else { $rows.Add("MISSING 0 $n") } }
    foreach ($top in @('DATA', '1045')) {
        $d = Join-Path $game $top
        if (-not (Test-Path -LiteralPath $d)) { $rows.Add("MISSING 0 $top\"); continue }
        foreach ($f in @(Get-ChildItem -LiteralPath $d -Recurse -File -Force)) {
            $rel = $f.FullName.Substring($game.Length + 1)
            if ($rel -match '^DATA\\Savegame') { continue }
            $rows.Add(('{0} {1} {2}' -f (Get-Sha $f.FullName), $f.Length, $rel))
        }
    }
    $sorted = @($rows | Sort-Object { $_.Split(' ', 3)[2].ToLowerInvariant() })
    Set-Content -LiteralPath $file -Value $sorted -Encoding UTF8
    return $sorted.Count
}
# Paths and names of this computer out of every text file of the result.
#   Paths (the game folder, the kit, the user profile, C:\Users\<name>) go out of every file - they cannot collide with
#   the hex of the data files. The bare user / computer name (whole words, 3+ characters) only out of the texts that are
#   not data (logs, reports): in the hash files it could hit hex digits.
function Remove-Personal([string]$dir, [string[]]$paths) {
    $rules = New-Object System.Collections.Generic.List[object]
    foreach ($p in $paths) {
        if (-not $p) { continue }
        $to = if ($p -eq $kitDir) { '<ZESTAW>' } elseif ($p -eq $env:USERPROFILE) { '<PROFIL>' } else { '<GRA>' }
        $rules.Add([pscustomobject]@{ re = [regex]::Escape($p.TrimEnd('\')); to = $to; len = $p.Length; data = $true })
    }
    if ($env:USERNAME) { $rules.Add([pscustomobject]@{ re = '[A-Za-z]:\\(Users|Documents and Settings)\\' + [regex]::Escape($env:USERNAME) + '(?=\\|\b)'; to = '<PROFIL>'; len = 5; data = $true }) }
    foreach ($w in @(@($env:USERNAME, '<UZYTKOWNIK>'), @($env:COMPUTERNAME, '<KOMPUTER>'))) {
        if ($w[0] -and $w[0].Length -ge 3) { $rules.Add([pscustomobject]@{ re = '\b' + [regex]::Escape($w[0]) + '\b'; to = $w[1]; len = 0; data = $false }) }
    }
    $ordered = @($rules | Sort-Object -Property len -Descending)
    $n = 0
    $enc = [Text.Encoding]::Default
    foreach ($f in @(Get-ChildItem -LiteralPath $dir -Recurse -File)) {
        $isData = $f.Name -match '^coop_.*_(hash|rand|exec|deep|dump|census|raw|trap|view|cam|barrier|contest)\.txt$' -or $f.Name -eq 'manifest_gry.txt'
        $text = [IO.File]::ReadAllText($f.FullName, $enc)
        $new = $text
        foreach ($r in $ordered) { if ($r.data -or -not $isData) { $new = [regex]::Replace($new, $r.re, $r.to.Replace('$', '$$'), 'IgnoreCase') } }
        if ($new -ne $text) { [IO.File]::WriteAllText($f.FullName, $new, $enc); $n++ }
    }
    return $n
}
function New-Zip([string]$dir, [string]$zip) {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    $fs = [IO.File]::Open($zip, 'CreateNew')
    $za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($f in @(Get-ChildItem -LiteralPath $dir -Recurse -File)) {
            $name = $f.FullName.Substring($dir.Length + 1).Replace('\', '/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($za, $f.FullName, $name, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $za.Dispose(); $fs.Dispose() }
}

# ------------------------------------------------------------------------------------------- main
$exitCode = 0
$script:restoreLines = @()
Write-Host ''
Write-Host '  Robin Hood - Legenda Sherwood: test wspolnej gry (co-op), zestaw SherwoodCoopKit' -ForegroundColor Cyan
if (-not $TylkoPrzywroc -and -not $TylkoSzukaj) { Write-Host '  Gra uruchomi sie w tle - bez okna i bez dzwieku. Nie uruchamiaj gry, dopoki test trwa.' -ForegroundColor Cyan }
Write-Host ''
if (-not (Test-Path -LiteralPath (Join-Path $pliki 'winmm.dll'))) {
    Write-Host 'Brakuje plikow zestawu - najpierw wypakuj CALE archiwum ZIP (prawy klik -> Wyodrebnij wszystkie), potem uruchom URUCHOM_TEST.cmd z wypakowanego folderu.' -ForegroundColor Red
    exit 2
}
New-Item -ItemType Directory -Force $work | Out-Null
# a test that did not end (a closed window): first everything back
if (Test-Path -LiteralPath $journal) {
    Say 'Poprzedni test nie zakonczyl sie - przywracam pliki z kopii.' 'Yellow'
    $pr = @(Restore-All)
    if ($pr.Count) { Say "Przywracanie: $($pr -join '; ')" 'Red'; Say 'Nie wszystko udalo sie przywrocic - kopie zostaja w folderze _robocze. Napisz do osoby, od ktorej masz zestaw.' 'Red'; exit 3 }
    Say 'Przywrocone.' 'Green'
}
if ($TylkoPrzywroc) { Say 'Nic wiecej do zrobienia.'; exit 0 }

$game = Find-Game
if (-not (Test-GameDir $game)) { Say 'Nie znalazlem folderu gry (Game.exe + DATA\robinhood.bks). Uruchom jeszcze raz i wskaz folder gry.' 'Red'; exit 2 }
$game = $game.TrimEnd('\')
$exe = Join-Path $game 'Game.exe'
$exeCheck = Test-GameExe $exe
$exeCheck['sha'] = Get-Sha $exe
Say "Gra: $game"
Say ("Game.exe: {0} B, znacznik {1}, sprawdzenie GOG: {2}{3}" -f $exeCheck.size, $exeCheck.stamp, $(if ($exeCheck.ok) { 'OK' } else { 'NIE - ' + $exeCheck.why }), $(if ($exeCheck.sha -eq $kit.game_exe_sha256) { ', identyczny z wzorcem' } else { ', INNY niz wzorzec' }))
if (-not $exeCheck.ok) { Say 'To nie jest wersja GOG gry, z ktora dziala mod - test nie ma sensu. Napisz do osoby, od ktorej masz zestaw.' 'Red'; exit 2 }
if (-not (Test-Path -LiteralPath (Join-Path $game '1045\Data'))) { Say 'Brak folderu 1045\Data (polska wersja jezykowa) - test nie ma sensu. Napisz do osoby, od ktorej masz zestaw.' 'Red'; exit 2 }
$adminLayer = Test-AdminLayer $exe
$writable = Test-Writable $game
$mode = $Tryb
if ($mode -eq 'auto') { $mode = if ($writable -and -not $adminLayer) { 'miejsce' } else { 'kopia' } }
Say ("Tryb: {0} (folder gry {1}, oznaczenie 'jako administrator': {2})" -f $mode, $(if ($writable) { 'zapisywalny' } else { 'tylko do odczytu' }), $(if ($adminLayer) { 'tak' } else { 'nie' }))
if ($TylkoSzukaj) { exit 0 }
$running = @(Get-Process -Name Game -ErrorAction SilentlyContinue)
if ($running.Count) { Say 'Gra jest uruchomiona (Game.exe). Zamknij ja i uruchom test jeszcze raz.' 'Red'; exit 2 }

$sessions = @($kit.runs | Where-Object { -not $Tylko -or (@($Tylko -split ',') -contains $_.session) })
$tickList = if ($Takty) { @($Takty -split ',' | ForEach-Object { [int]$_ }) } else { @($kit.tick_ms | ForEach-Object { [int]$_ }) }
$plan = @()
foreach ($tm in $tickList) { foreach ($r in $sessions) { $plan += , @($r, $tm) } }
New-Item -ItemType Directory -Force $resDir | Out-Null
$okRuns = 0
$keepAwake = $false
try {
    Add-Type -Namespace SherwoodKit -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'
    [void][SherwoodKit.Power]::SetThreadExecutionState([uint32]'0x80000003')     # ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED
    $keepAwake = $true
} catch { }

for ($attempt = 1; $attempt -le 2; $attempt++) {
    $retryCopy = $false
    try {
        # ---- the journal and the backups BEFORE anything changes
        $root = if ($mode -eq 'kopia') { Join-Path $work 'gra' } else { $game }
        # the co-op save folder: Data\Savegame_coop - unless the player has one of his own (no marker of this kit in it)
        $saveRoot = 'Data\Savegame_coop'
        foreach ($cand in @('Data\Savegame_coop', 'Data\Savegame_coopkit', '')) {
            if (-not $cand) { throw 'Data\Savegame_coop i Data\Savegame_coopkit juz istnieja - test nie bedzie ich ruszal. Napisz do osoby, od ktorej masz zestaw.' }
            $full = Join-Path $root $cand
            if (-not (Test-Path -LiteralPath $full) -or (Test-Path -LiteralPath (Join-Path $full '_sherwoodcoopkit.txt'))) { $saveRoot = $cand; break }
        }
        $j = [pscustomobject]@{ game = $game; root = $root; mode = $mode; started = (Get-Date).ToString('s'); pid = 0; saveRoot = $saveRoot; items = @(); madeDirs = @(); madeFiles = @(); saves = (Get-SavesDigest $game) }
        $copyOfSaves = Join-Path $work 'kopia_zapisow'
        if (Test-Path -LiteralPath $copyOfSaves) { Remove-Item -LiteralPath $copyOfSaves -Recurse -Force }
        if (Test-Path -LiteralPath (Join-Path $game 'DATA\Savegame')) { Copy-Item -LiteralPath (Join-Path $game 'DATA\Savegame') -Destination $copyOfSaves -Recurse -Force }
        else { New-Item -ItemType Directory -Force $copyOfSaves | Out-Null }
        if ($mode -eq 'miejsce') {
            $items = @()
            foreach ($rel in @(Get-TrackedList $game)) {
                $f = Join-Path $game $rel
                if (Test-Path -LiteralPath $f -PathType Leaf) {
                    $to = Join-Path $work "kopia\$rel"
                    New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
                    Copy-Item -LiteralPath $f -Destination $to -Force
                    $sha = Get-Sha $f
                    if ((Get-Sha $to) -ne $sha) { throw "kopia $rel nie zgadza sie z oryginalem" }
                    $items += [pscustomobject]@{ rel = $rel; existed = $true; sha = $sha; mtime = (Get-Item -LiteralPath $f -Force).LastWriteTimeUtc.Ticks }
                } else {
                    $items += [pscustomobject]@{ rel = $rel; existed = $false; sha = ''; mtime = 0 }
                }
            }
            $j.items = $items
            $made = @()
            foreach ($d in @('tools', $saveRoot)) { if (-not (Test-Path -LiteralPath (Join-Path $game $d))) { $made += $d } }
            if ((Test-Path -LiteralPath (Join-Path $game 'tools')) -and -not (Test-Path -LiteralPath (Join-Path $game 'tools\out'))) { $made += 'tools\out' }
            elseif ((Test-Path -LiteralPath (Join-Path $game 'tools\out')) -and -not (Test-Path -LiteralPath (Join-Path $game 'tools\out\harness'))) { $made += 'tools\out\harness' }
            if (Test-Path -LiteralPath (Join-Path $game 'tools\out\harness')) {
                # a harness folder of its own (the mod's author's PC): only this kit's files go at the end
                $j.madeFiles = @('tools\out\harness\cmd.txt', 'tools\out\harness\ack.txt', 'tools\out\harness\coop_sync.txt')
                foreach ($r in $kit.runs) { foreach ($tm in $kit.tick_ms) { foreach ($k in @('hash', 'rand', 'exec', 'deep', 'dump', 'run', 'cam', 'view', 'trap', 'census', 'barrier', 'contest')) { $j.madeFiles += "tools\out\harness\coop_$($r.session)_k${tm}_$k.txt" } }; $j.madeFiles += @("tools\out\harness\coop_$($r.session)_cmds.txt", "tools\out\harness\coop_$($r.session)_rec_exec.txt") }
            }
            if ($saveRoot -notin $made) { $made += $saveRoot }      # a leftover of this kit (its marker is inside)
            $j.madeDirs = $made
        }
        Save-Journal $j
        Say ("Kopia bezpieczenstwa zrobiona ({0} plikow gry, zapisy: {1})." -f @($j.items | Where-Object { $_.existed }).Count, $j.saves)
        # ---- the place the test runs in
        if ($mode -eq 'kopia') {
            $need = 1.6GB
            $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($work))).AvailableFreeSpace
            if ($free -lt $need) { throw ("za malo miejsca na dysku z zestawem: {0:N1} GB wolne, potrzeba ok. 1,6 GB - przenies zestaw na inny dysk" -f ($free / 1GB)) }
            Say 'Kopiuje pliki gry do folderu zestawu (ok. 1 GB, folder gry jest tylko czytany)...'
            if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
            New-Item -ItemType Directory -Force $root | Out-Null
            foreach ($n in @($kit.copy_root)) { $f = Join-Path $game $n; if (Test-Path -LiteralPath $f -PathType Leaf) { Copy-Item -LiteralPath $f -Destination (Join-Path $root $n) -Force } }
            New-Item -ItemType Directory -Force (Join-Path $root 'DATA') | Out-Null
            foreach ($n in @($kit.copy_data_dirs)) { $f = Join-Path $game "DATA\$n"; if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination (Join-Path $root "DATA\$n") -Recurse -Force } }
            foreach ($n in @($kit.copy_data_files)) { $f = Join-Path $game "DATA\$n"; if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination (Join-Path $root "DATA\$n") -Force } }
            New-Item -ItemType Directory -Force (Join-Path $root '1045') | Out-Null
            Copy-Item -LiteralPath (Join-Path $game '1045\Data') -Destination (Join-Path $root '1045\Data') -Recurse -Force
            New-Item -ItemType Directory -Force (Join-Path $root 'DATA\Savegame') | Out-Null
        }
        Copy-Item -LiteralPath (Join-Path $pliki 'winmm.dll') -Destination (Join-Path $root 'winmm.dll') -Force
        if ((Get-Sha (Join-Path $root 'winmm.dll')) -ne $kit.dll_sha256) { throw 'winmm.dll testu nie zgadza sie z zestawem' }
        # ---- the replays
        $i = 0
        foreach ($pl in $plan) {
            $i++
            $label = "Przebieg $i/$($plan.Count): $($pl[0].session), takt $($pl[1]) ms"
            if (Invoke-Run $root $pl[0] $pl[1] $j $label) { $okRuns++ }
        }
    } catch {
        $m = $_.Exception.Message
        if ($m -eq 'ELEVATION740' -and $mode -eq 'miejsce' -and $attempt -eq 1) {
            Say 'Windows wymaga dla tej gry uprawnien administratora - przechodze na kopie gry w folderze zestawu.' 'Yellow'
            $retryCopy = $true
        } else {
            Say "BLAD: $($m -replace '^GRA_DZIALA: ', '')" 'Red'
            $exitCode = 1
        }
    } finally {
        $pr = @(Restore-All)
        if ($pr.Count) { Say "Przywracanie: $($pr -join '; ')" 'Red'; $exitCode = 3 }
        else { Say 'Pliki gry przywrocone i sprawdzone.' 'Green' }
    }
    if ($retryCopy -and $exitCode -eq 0) { $mode = 'kopia'; continue }
    break
}
if ($keepAwake) { try { [void][SherwoodKit.Power]::SetThreadExecutionState([uint32]'0x80000000') } catch { } }

# ---- the result: information, manifest, the player's files check, the report - without paths and names of this PC
try {
    Say 'Zbieram informacje o komputerze i plikach gry...'
    Write-SystemInfo (Join-Path $resDir 'system.txt') $game $exeCheck $mode
    $n = Write-Manifest $game (Join-Path $resDir 'manifest_gry.txt')
    Say "Zestawienie plikow gry: $n plikow."
    Set-Content -LiteralPath (Join-Path $resDir 'pliki_gracza.txt') -Value $script:restoreLines -Encoding UTF8
    Say ("Przebiegi udane: {0} z {1}." -f $okRuns, $plan.Count) $(if ($okRuns -eq $plan.Count) { 'Green' } else { 'Yellow' })
    Set-Content -LiteralPath (Join-Path $resDir 'raport.txt') -Value $report -Encoding UTF8
    $cleaned = Remove-Personal $resDir @($game, $kitDir, $env:USERPROFILE)
    $zip = Join-Path $kitDir "WYNIK_$stamp.zip"
    New-Zip $resDir $zip
    Remove-Item -LiteralPath $resDir -Recurse -Force
    if (@(Get-ChildItem -LiteralPath $work -Force).Count -eq 0) { Remove-Item -LiteralPath $work -Force }
    Write-Host ''
    Write-Host "Gotowe. Odeslij ten plik:" -ForegroundColor Green
    Write-Host "  $zip" -ForegroundColor Green
    Write-Host ("  ({0} KB; sciezki i nazwa uzytkownika usuniete z {1} plikow)" -f [int]((Get-Item -LiteralPath $zip).Length / 1KB), $cleaned)
    if ($interactive) { try { Start-Process -FilePath explorer.exe -ArgumentList "/select,`"$zip`"" } catch { } }
} catch {
    Write-Host "Nie udalo sie spakowac wyniku: $($_.Exception.Message)" -ForegroundColor Red
    $exitCode = 4
}
if ($okRuns -lt $plan.Count -and $exitCode -eq 0) { $exitCode = 1 }
if ($interactive) { Write-Host ''; Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }
exit $exitCode
