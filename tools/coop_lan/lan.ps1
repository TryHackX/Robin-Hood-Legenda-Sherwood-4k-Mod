# SherwoodCoopLAN - the first co-op test of two people on a home network (docs\coop\WP-LAN-1.md, docs\coop\TEST_LAN_PL.md).
# Started by URUCHOM_HOST.cmd (the PC that hosts) or URUCHOM_KLIENT.cmd (the other computer), PRZYWROC.cmd = only the
# recovery. ASCII only: Windows PowerShell 5.1 reads a file without a BOM in the system code page.
#
# What it does (tools\coop_kit\test_coop.ps1's machinery): finds the GOG game and checks Game.exe as winmm.dll does; backs
# up winmm.dll, SherwoodFix.ini / .log, dxcfg.ini, Campaign.bck and DATA\Configuration\* (WP-LAN-3: backup and journal in
# <game>\coop\kopia_<time>\, outside the package - a closed window is put right at the next start of ANY package or by
# PRZYWROC.cmd; a co-op winmm.dll or [Coop] in the INI is never backed up as the player's); puts the co-op winmm.dll and an INI with [Coop] in
# place (the game folder's own INI kept - its graphics, HD - with the [Coop] section added); starts the game VISIBLY, in
# the normal mode of the mod, without administrator rights; waits until the game ends; collects the run's log into
# WYNIK_LAN_<rola>_<czas>.zip (without user names and paths); puts every file back and checks it by its hash.
# DATA\Savegame is only read (hashed before / after; a copy kept until the end and used only if it changed); the co-op
# process saves into its own folder (Data\Savegame_coop, made from the profiles at its first use, moved into
# _robocze\zapisy_coop_<czas> at the end). A game folder that is not writable (Program Files): "kopia" mode - the game's
# files are copied into _robocze\gra (with the profiles) and the game runs there; the game folder is only read.
#
#   -Rola host|klient           the PC that hosts / the computer that joins
#   -Gra <folder>               the game folder (else: the package's parent folders, GOG's registry, the usual folders)
#   -Tryb auto|miejsce|kopia    auto = in place when the folder is writable
#   -Adres a -Haslo h -Port n   (klient) the host's address and password without asking; (host) -Haslo instead of a new one
#   -TylkoPrzywroc              only the recovery from the journal (PRZYWROC.cmd)
#   -ProbaNaSucho [-ProbaTakty N]   the DRY RUN of the mod's author: the game in the mod's TEST MODE (hidden, silent, the
#                               network on 127.0.0.1 only), driven by this script through tools\out\harness\cmd.txt: the host
#                               loads its Continue point, the client joins by itself, both play N epoch ticks and quit
param(
    [ValidateSet('host', 'klient')][string]$Rola = 'host',
    [string]$Gra = '',
    [ValidateSet('auto', 'miejsce', 'kopia')][string]$Tryb = 'auto',
    [string]$Adres = '',
    [string]$Haslo = '',
    [int]$Port = 28100,
    [string]$Imie = '',
    [ValidateSet('', '0', '1')][string]$Znaczniki = '',
    [ValidateSet('', '0', '1')][string]$ImieZnacznika = '',
    [switch]$TylkoPrzywroc,
    [switch]$ProbaNaSucho,
    [int]$ProbaTakty = 300
)
$ErrorActionPreference = 'Stop'
$pliki   = $PSScriptRoot                                  # <package>\pliki
$pkgDir  = Split-Path -Parent $pliki                      # <package>
$work    = Join-Path $pkgDir '_robocze'
# WP-LAN-3: the backups and the journal live OUTSIDE the package - in place: <game>\coop\kopia_<time>\ (stan.json, kopia\,
# kopia_zapisow\); "kopia" mode (the game folder only read): _robocze\kopia_<time>\. Replacing or deleting the package loses
# neither; every journal found (also the old _robocze\stan.json) is put right before anything else.
$script:journal = ''
$info    = Get-Content -LiteralPath (Join-Path $pliki 'lan.json') -Raw | ConvertFrom-Json
$interactive = [Environment]::UserInteractive -and -not [Console]::IsInputRedirected -and -not $ProbaNaSucho
$report  = New-Object System.Collections.Generic.List[string]
$stamp   = Get-Date -Format 'yyyyMMdd_HHmm'
$rolaTxt = $(if ($Rola -eq 'host') { 'HOST' } else { 'KLIENT' })
$resDir  = Join-Path $work "wynik_${rolaTxt}_$stamp"
$compat  = 'RunAsInvoker DWM8And16BitMitigation 8And16BitAggregateBlts HighDpiAware'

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
    # the package unpacked into the game folder, or deeper in it (release\coop\SherwoodCoopLAN)
    $d = $pkgDir
    foreach ($i in 1..3) { $d = Split-Path -Parent $d; if (-not $d) { break }; if (Test-GameDir $d) { return $d } }
    foreach ($k in @("HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games\$gogId", "HKLM:\SOFTWARE\GOG.com\Games\$gogId", "HKCU:\SOFTWARE\GOG.com\Games\$gogId")) {
        try { $p = (Get-ItemProperty -LiteralPath $k -ErrorAction Stop).path; if (Test-GameDir $p) { return $p.TrimEnd('\') } } catch { }
    }
    $rels = @('GOG Games', 'GOG Galaxy\Games', 'Program Files (x86)\GOG Galaxy\Games', 'Program Files (x86)\GOG.com', 'Program Files\GOG Galaxy\Games', 'Games', 'Gry')
    foreach ($drv in @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady })) {
        foreach ($rel in $rels) {
            $base = Join-Path $drv.RootDirectory.FullName $rel
            if (-not (Test-Path -LiteralPath $base)) { continue }
            foreach ($g in @(Get-ChildItem -LiteralPath $base -Directory -Filter 'Robin Hood*' -ErrorAction SilentlyContinue)) { if (Test-GameDir $g.FullName) { return $g.FullName } }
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
# The check winmm.dll makes (src\dllmain.cpp kSignatures): eleven routines of the GOG Game.exe, byte for byte.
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
function Test-Writable([string]$d) {
    $probe = Join-Path $d ('_sherwoodlan_proba_{0}.tmp' -f $PID)
    try { [IO.File]::WriteAllText($probe, 'x'); Remove-Item -LiteralPath $probe -Force; return $true } catch { return $false }
}
function Test-Elevated {
    try { return ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) } catch { return $false }
}
# Game.exe with a visible window: the player's own game (the dry run: never next to it)
function Get-VisibleGames { return @(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero }) }

# ------------------------------------------------------------------------------------------- what is protected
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
function Save-Journal($j) { $j | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $script:journal -Encoding UTF8 }
# WP-LAN-3: every journal of an unfinished run - the old place in this package, then <game>\coop\kopia_*\ and _robocze\kopia_*\
function Get-Journals([string]$game) {
    $list = @()
    $legacy = Join-Path $work 'stan.json'
    if (Test-Path -LiteralPath $legacy) { $list += $legacy }
    $bases = @($work)
    if ($game) { $bases = @((Join-Path $game 'coop')) + $bases }
    foreach ($base in $bases) {
        if (-not (Test-Path -LiteralPath $base)) { continue }
        foreach ($d in @(Get-ChildItem -LiteralPath $base -Directory -Filter 'kopia_*' -ErrorAction SilentlyContinue | Sort-Object Name -Descending)) {
            $f = Join-Path $d.FullName 'stan.json'
            if (Test-Path -LiteralPath $f) { $list += $f }
        }
    }
    return $list
}
# WP-LAN-3: a co-op build of winmm.dll - its own texts (the 1.x releases of the mod have no co-op code at all)
function Test-CoopDll([string]$f) {
    if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { return $false }
    try {
        $t = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($f))
        return ($t.Contains('Coop: session - ') -or $t.Contains('SherwoodCoopBuild'))
    } catch { return $false }
}
function Test-CoopIni([string]$f) {
    if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { return $false }
    return [bool](@(Get-Content -LiteralPath $f -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\s*\[Coop\]\s*$' }).Count)
}
function Get-Leftover([string]$game) {
    $left = @()
    if (Test-CoopDll (Join-Path $game 'winmm.dll')) { $left += 'winmm.dll to wersja co-op' }
    if (Test-CoopIni (Join-Path $game 'SherwoodFix.ini')) { $left += 'SherwoodFix.ini ma sekcje [Coop]' }
    return $left
}
function Copy-Tree([string]$from, [string]$to) {
    New-Item -ItemType Directory -Force $to | Out-Null
    foreach ($f in @(Get-ChildItem -LiteralPath $from -Recurse -File -Force)) {
        $dst = Join-Path $to $f.FullName.Substring($from.Length + 1)
        New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $dst -Force
    }
}

# Everything back as it was - from the journal; safe to call twice. Returns the list of problems ('' = none).
function Restore-All {
    if (-not $script:journal -or -not (Test-Path -LiteralPath $script:journal)) { return @() }
    $j = Get-Content -LiteralPath $script:journal -Raw | ConvertFrom-Json
    # WP-LAN-3: the backup folder of this journal (an old journal: the package's _robocze)
    $bakDir = if ($j.PSObject.Properties['bak'] -and $j.bak) { [string]$j.bak } else { $work }
    $problems = @()
    # 1. the game this package started (by its process id, only when it is the Game.exe of this package's run)
    if ($j.pid) {
        try {
            $p = Get-Process -Id ([int]$j.pid) -ErrorAction Stop
            $path = ''; try { $path = $p.Path } catch { }
            if ($p.ProcessName -eq 'Game' -and $path -and $path.StartsWith($j.root, [StringComparison]::OrdinalIgnoreCase)) {
                Stop-Process -Id $p.Id -Force
                $p.WaitForExit(15000) | Out-Null
                Say "zatrzymany Game.exe tej proby (PID $($j.pid))"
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
                        Copy-Item -LiteralPath (Join-Path $bakDir "kopia\$($it.rel)") -Destination $target -Force     # (the copy keeps the time)
                    }
                    if ((Get-Sha $target) -ne $it.sha) { $problems += "$($it.rel): po przywroceniu inna zawartosc" }
                } elseif (Test-Path -LiteralPath $target) {
                    Remove-Item -LiteralPath $target -Force
                }
            } catch { $problems += "$($it.rel): $($_.Exception.Message)" }
        }
        # the co-op save folder this run made: kept aside in the package (not deleted), the game folder as before
        if ($j.saveRootMade) {
            $sr = Join-Path $game $j.saveRoot
            if (Test-Path -LiteralPath $sr) {
                try {
                    $aside = Join-Path $work "zapisy_coop_$($j.stamp)"
                    Copy-Tree $sr $aside
                    Remove-Item -LiteralPath $sr -Recurse -Force
                    Say "zapisy sesji co-op przeniesione do $aside"
                } catch { $problems += "$($j.saveRoot): $($_.Exception.Message)" }
            }
        }
        foreach ($d in @($j.madeDirs)) {
            if ($d -eq 'coop') { continue }     # WP-LAN-3: it holds the backup - removed at the very end, after a clean restore
            $full = Join-Path $game $d
            try { if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force } } catch { $problems += "${d}: $($_.Exception.Message)" }
        }
        foreach ($f in @($j.madeFiles)) {
            $full = Join-Path $game $f
            try { if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Force } } catch { $problems += "${f}: $($_.Exception.Message)" }
        }
    }
    # the player's saves: only read - if they changed anyway, the copy goes back (new files are moved aside)
    $digest = Get-SavesDigest $game
    if ($digest -ne $j.saves) {
        $problems += "DATA\Savegame zmienil sie w trakcie proby ($($j.saves) -> $digest) - przywracam z kopii"
        $copy = Join-Path $bakDir 'kopia_zapisow'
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
    if ($j.mode -eq 'kopia') {
        try { if (Test-Path -LiteralPath (Join-Path $work 'gra')) { Remove-Item -LiteralPath (Join-Path $work 'gra') -Recurse -Force } } catch { $problems += "kopia gry: $($_.Exception.Message)" }
    }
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
        Remove-Item -LiteralPath $script:journal -Force
        foreach ($d in @('kopia', 'kopia_zapisow')) { $full = Join-Path $bakDir $d; if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force } }
        if ($bakDir -ne $work -and (Test-Path -LiteralPath $bakDir)) { Remove-Item -LiteralPath $bakDir -Recurse -Force }
        # the co-op work folder this run made (its files are in the result already): now, with the backup done
        if ($j.mode -eq 'miejsce' -and @($j.madeDirs) -contains 'coop') {
            $full = Join-Path $game 'coop'
            try { if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Recurse -Force } } catch { Say "coop: $($_.Exception.Message)" 'Yellow' }
        }
    } else {
        Save-Journal $j
    }
    return $problems
}

# ------------------------------------------------------------------------------------------- the network, the INI
function Get-LanAddresses {
    $rows = @()
    try {
        foreach ($a in @(Get-NetIPAddress -AddressFamily IPv4 -ErrorAction Stop)) {
            if ($a.IPAddress -match '^(127\.|169\.254\.)') { continue }
            $virtual = ($a.InterfaceAlias -match 'vEthernet|VirtualBox|VMware|Hyper-V|WSL|Loopback|Bluetooth|Tailscale|ZeroTier|Radmin|Hamachi|VPN')
            $rows += [pscustomobject]@{ Ip = $a.IPAddress; Alias = $a.InterfaceAlias; Virtual = $virtual }
        }
    } catch {
        foreach ($a in @([Net.Dns]::GetHostAddresses([Net.Dns]::GetHostName()) | Where-Object { $_.AddressFamily -eq 'InterNetwork' })) {
            if ("$a" -notmatch '^(127\.|169\.254\.)') { $rows += [pscustomobject]@{ Ip = "$a"; Alias = '?'; Virtual = $false } }
        }
    }
    return @($rows | Sort-Object Virtual, Ip)
}
function Get-NetProfiles {
    try { return @(Get-NetConnectionProfile -ErrorAction Stop | ForEach-Object { "$($_.InterfaceAlias)=$($_.NetworkCategory)" }) } catch { return @() }
}
function New-Password {
    $words = @('las', 'luk', 'miecz', 'szeryf', 'zamek', 'dab', 'sowa', 'lis', 'wilk', 'jelen', 'rzeka', 'most', 'wieza', 'kaptur', 'sakwa', 'grot')
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    $b = New-Object byte[] 4
    $rng.GetBytes($b)
    return '{0}-{1}-{2}' -f $words[$b[0] % $words.Count], (([BitConverter]::ToUInt16($b, 2) % 9000) + 1000), $words[$b[1] % $words.Count]
}
# The INI's text in its own encoding (UTF-16 / UTF-8 with a BOM, else byte for byte) - written back the same way
function Read-Ini([string]$f) {
    $bytes = [IO.File]::ReadAllBytes($f)
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) { return @{ Enc = (New-Object Text.UnicodeEncoding($false, $true)); Text = [Text.Encoding]::Unicode.GetString($bytes, 2, $bytes.Length - 2) } }
    if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) { return @{ Enc = (New-Object Text.UTF8Encoding($true)); Text = [Text.Encoding]::UTF8.GetString($bytes, 3, $bytes.Length - 3) } }
    $latin = [Text.Encoding]::GetEncoding(28591)
    return @{ Enc = $latin; Text = $latin.GetString($bytes) }
}
# WP-50a: a key of the [Coop] section of an INI ('' when none) - the player's own Name / Markers / MarkerName are kept
function Get-CoopValue([string]$f, [string]$key) {
    if (-not (Test-Path -LiteralPath $f)) { return '' }
    $sec = ''
    foreach ($l in @((Read-Ini $f).Text -split "`r?`n")) {
        if ($l -match '^\s*\[(.+?)\]\s*$') { $sec = $matches[1].Trim(); continue }
        if ($sec -ieq 'Coop' -and $l -match "^\s*$key\s*=\s*(.*?)\s*$") { return $matches[1] }
    }
    return ''
}
# WP-50a: a player's name - letters, digits, space, '-', '_' (ASCII: the game's overlay has no Polish letters), at most 15
function Get-CleanName([string]$n) {
    $c = (($n -replace '[^A-Za-z0-9 _\-]', '') -replace '\s+', ' ').Trim()
    if ($c.Length -gt 15) { $c = $c.Substring(0, 15).Trim() }
    return $c
}
# The INI of the run: the settings of $source (the game folder's own INI, or the package's) without any [Coop] section,
# Renderer=1 (the handshake's condition), then [Coop]
function Write-CoopIni([string]$source, [string]$target, $coop) {
    $ini = Read-Ini $source
    $out = New-Object System.Collections.Generic.List[string]
    $skip = $false; $inDisplay = $false; $sawDisplay = $false; $renderer = $false
    foreach ($l in @($ini.Text -split "`r?`n")) {
        if ($l -match '^\s*\[(.+?)\]\s*$') {
            $sec = $matches[1].Trim()
            $skip = ($sec -ieq 'Coop')
            if ($inDisplay -and -not $renderer) { $out.Add('Renderer=1'); $renderer = $true }
            $inDisplay = ($sec -ieq 'Display'); if ($inDisplay) { $sawDisplay = $true }
        }
        if ($skip) { continue }
        if ($inDisplay -and $l -match '^\s*Renderer\s*=') { $out.Add('Renderer=1'); $renderer = $true; continue }
        $out.Add($l)
    }
    if ($inDisplay -and -not $renderer) { $out.Add('Renderer=1'); $renderer = $true }
    if (-not $sawDisplay) { $out.Add('[Display]'); $out.Add('Renderer=1') }
    while ($out.Count -and $out[$out.Count - 1] -eq '') { $out.RemoveAt($out.Count - 1) }
    $out.Add('')
    $out.Add('[Coop]')
    foreach ($k in $coop.Keys) { if ($k.StartsWith(';')) { $out.Add($k) } else { $out.Add("$k=$($coop[$k])") } }   # WP-50a: ';' = a comment line
    $out.Add('')
    $bytes = $ini.Enc.GetPreamble() + $ini.Enc.GetBytes(($out -join "`r`n"))
    [IO.File]::WriteAllBytes($target, $bytes)
}

# ------------------------------------------------------------------------------------------- the game
function Start-Game([string]$root, $j) {
    $visible = @(Get-VisibleGames)
    if ($visible.Count) { throw "GRA_DZIALA: dziala Game.exe z oknem (PID $($visible[0].Id)) - zamknij gre i uruchom jeszcze raz" }
    $mine = @(Get-Process -Name Game -ErrorAction SilentlyContinue | Where-Object { try { $_.Path -ieq (Join-Path $root 'Game.exe') } catch { $false } })
    if ($mine.Count) { throw "GRA_DZIALA: Game.exe z tego folderu juz dziala (PID $($mine[0].Id)) - zamknij go (Menedzer zadan) i uruchom jeszcze raz" }
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $root 'Game.exe'
    $psi.WorkingDirectory = $root
    $psi.UseShellExecute = $false          # CreateProcess: never a UAC prompt; RunAsInvoker = without administrator rights
    foreach ($k in @($psi.EnvironmentVariables.Keys | Where-Object { "$_" -like 'SHERWOODFIX_*' })) { $psi.EnvironmentVariables.Remove($k) }
    $psi.EnvironmentVariables['__COMPAT_LAYER'] = $compat
    if ($ProbaNaSucho) {
        # the mod's test mode: an own hidden desktop, no sound, input only from this script; the network on 127.0.0.1 only
        $psi.EnvironmentVariables['SHERWOODFIX_TEST'] = '1'
        $psi.EnvironmentVariables['SHERWOODFIX_NO_FOREGROUND'] = '1'
    }
    try { $p = [Diagnostics.Process]::Start($psi) }
    catch [ComponentModel.Win32Exception] {
        if ($_.Exception.NativeErrorCode -eq 740) { throw 'ELEVATION740' }
        throw
    }
    $j.pid = $p.Id
    Save-Journal $j
    Set-Content -LiteralPath (Join-Path $work 'pid.txt') -Value $p.Id -Encoding ascii
    return $p
}

# ---- the dry run's driver (test mode: tools\out\harness\cmd.txt of the game folder)
$script:seq = 0
$script:harness = ''
function Send-Cmd([string]$c, [int]$timeoutMs = 15000) {
    $script:seq++
    $seq = $script:seq
    New-Item -ItemType Directory -Force $script:harness | Out-Null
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
# Host: "co load Continue" (the profile's Continue point, as the main menu's "Kontynuuj"); both: the pause menu's
# "Kontynuuj" after a Continue load (until the load gate's H0), the epoch with both players, N ticks, then quit.
function Invoke-Proba($p, [string]$root) {
    $script:harness = Join-Path $root 'tools\out\harness'
    $err = Wait-MainMenu
    if ($err) { throw "proba: $err" }
    Say "proba: menu glowne; co lan: $(Send-Cmd 'co lan')"
    if ($Rola -eq 'host') {
        Start-Sleep -Seconds 3
        $r = Send-Cmd 'co load Continue'
        Say "proba: co load Continue -> $r"
        if ($r -notmatch '^ok') { throw "proba: co load: $r" }
    }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $lastClick = 0; $done = $false; $seen = ''
    while ($sw.Elapsed.TotalSeconds -lt 300 -and -not $p.HasExited) {
        $ls = Send-Cmd 'co ls' 5000
        $sync = Send-Cmd 'co sync' 5000
        $line = "$(Get-Field $ls 'epoch')/$(Get-Field $ls 'in')/$(Get-Field $ls 'players')"
        if ($line -ne $seen) { $seen = $line; Say "proba: epoch/in/players = $line; co lan: $(Send-Cmd 'co lan')" }
        if ((Get-Field $ls 'in') -eq '1' -and (Get-Field $ls 'players') -eq '0,1' -and [int](Get-Field $ls 'next') -ge $ProbaTakty) { $done = $true; break }
        # the pause menu a Continue point opens after its load (at the host after its first tick attempt, at the client after
        # the SYNC's load): "Kontynuuj" clicked while no epoch runs - as a player would (a click before the epoch is dropped)
        if ($sync -match 'level=1 ' -and $sync -match 'last load [1-9]' -and (Get-Field $ls 'in') -ne '1' -and $sw.Elapsed.TotalSeconds - $lastClick -gt 4) {
            $st = Send-Cmd 'stat' 5000
            if ($st -match 'internal=(\d+)x(\d+)') {
                $x = [int]([int]$matches[1] / 2) + 236; $y = [int]([int]$matches[2] / 2) + 14
                Say "proba: menu pauzy - Kontynuuj ($x,$y): $(Send-Cmd "moveto $x $y") / $(Send-Cmd 'click')"
            }
            $lastClick = $sw.Elapsed.TotalSeconds
        }
        Start-Sleep -Milliseconds 1000
    }
    foreach ($c in @('co lan', 'co ls', 'co net')) { Say "proba: $c -> $(Send-Cmd $c 5000)" }
    Say "proba: shotout -> $(Send-Cmd "shotout proba_$($Rola)" 8000)"
    if (-not $done) { Say 'proba: epoka z oboma graczami nie doszla do zadanej liczby taktow' 'Red' }
    $script:probaOk = $done -and ((Get-Field (Send-Cmd 'co ls' 5000) 'mismatches') -eq '0')
    if ($Rola -eq 'host') { Start-Sleep -Seconds 3 }
    [void](Send-Cmd 'quit' 2500)
    if (-not $p.WaitForExit(15000)) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $p.WaitForExit(10000) | Out-Null; Say 'proba: gra zakonczona po numerze procesu' }
}

# ---- the result (without paths and names of this computer)
function Remove-Personal([string]$dir, [string[]]$paths) {
    $rules = New-Object System.Collections.Generic.List[object]
    foreach ($p in $paths) {
        if (-not $p) { continue }
        $to = if ($p -eq $pkgDir) { '<PAKIET>' } elseif ($p -eq $env:USERPROFILE) { '<PROFIL>' } else { '<GRA>' }
        $rules.Add([pscustomobject]@{ re = [regex]::Escape($p.TrimEnd('\')); to = $to; len = $p.Length })
    }
    if ($env:USERNAME) { $rules.Add([pscustomobject]@{ re = '[A-Za-z]:\\(Users|Documents and Settings)\\' + [regex]::Escape($env:USERNAME) + '(?=\\|\b)'; to = '<PROFIL>'; len = 5 }) }
    foreach ($w in @(@($env:USERNAME, '<UZYTKOWNIK>'), @($env:COMPUTERNAME, '<KOMPUTER>'))) {
        if ($w[0] -and $w[0].Length -ge 3) { $rules.Add([pscustomobject]@{ re = '\b' + [regex]::Escape($w[0]) + '\b'; to = $w[1]; len = 0 }) }
    }
    # any other user folder or drive path left (e.g. a path the game logged in another form)
    $rules.Add([pscustomobject]@{ re = '[A-Za-z]:\\Users\\[^\\\s"'']+'; to = '<PROFIL>'; len = -1 })
    $ordered = @($rules | Sort-Object -Property len -Descending)
    $n = 0
    $enc = [Text.Encoding]::GetEncoding(28591)
    foreach ($f in @(Get-ChildItem -LiteralPath $dir -Recurse -File)) {
        $text = [IO.File]::ReadAllText($f.FullName, $enc)
        $new = $text
        foreach ($r in $ordered) { $new = [regex]::Replace($new, $r.re, $r.to.Replace('$', '$$'), 'IgnoreCase') }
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
function Write-SystemInfo([string]$file, [string]$game, $exeCheck, [string]$mode) {
    $l = @("SherwoodCoopLAN $($info.version) (zbudowany $($info.built)), rola $Rola, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')$(if ($ProbaNaSucho) { ', PROBA NA SUCHO (tryb testowy)' })")
    try { foreach ($c in @(Get-CimInstance Win32_Processor)) { $l += "cpu: $($c.Name.Trim()) | cores=$($c.NumberOfCores) logical=$($c.NumberOfLogicalProcessors)" } } catch { }
    try {
        $os = Get-CimInstance Win32_OperatingSystem
        $cv = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
        $l += "os: $($os.Caption) $($os.OSArchitecture) | $($cv.DisplayVersion) build $($cv.CurrentBuildNumber).$($cv.UBR) | locale $($os.Locale)"
        $l += ('ram_gb: {0:N1}' -f ($os.TotalVisibleMemorySize / 1MB))
    } catch { }
    try { foreach ($g in @(Get-CimInstance Win32_VideoController)) { $l += "gpu: $($g.Name) | driver $($g.DriverVersion) | $($g.CurrentHorizontalResolution)x$($g.CurrentVerticalResolution)" } } catch { }
    $l += "game_folder: $(if ($game -match '\\Program Files') { 'Program Files' } else { 'inny' }) | mode $mode"
    $l += "game_exe: size $($exeCheck.size) stamp $($exeCheck.stamp) gog_check $(if ($exeCheck.ok) { 'OK' } else { 'FAIL ' + $exeCheck.why }) sha256 $($exeCheck.sha)"
    $l += "dll: $($info.dll_sha256)"
    $l += "net_profiles: $((Get-NetProfiles) -join ', ')"
    $l += "ipv4: $((@(Get-LanAddresses) | ForEach-Object { "$($_.Ip) ($($_.Alias))" }) -join ', ')"
    Set-Content -LiteralPath $file -Value $l -Encoding UTF8
}

# ------------------------------------------------------------------------------------------- main
$exitCode = 0
$script:restoreLines = @()
$script:probaOk = $false
Write-Host ''
Write-Host "  Robin Hood - Legenda Sherwood: wspolna gra (co-op) w sieci domowej - $(if ($Rola -eq 'host') { 'GOSPODARZ (ten komputer otwiera sesje)' } else { 'KLIENT (ten komputer dolacza)' })" -ForegroundColor Cyan
if ($ProbaNaSucho) { Write-Host '  PROBA NA SUCHO: gra w trybie testowym moda - bez okna i bez dzwieku, siec tylko 127.0.0.1.' -ForegroundColor Cyan }
Write-Host ''
if (-not (Test-Path -LiteralPath (Join-Path $pliki 'winmm.dll'))) {
    Write-Host 'Brakuje plikow paczki - najpierw wypakuj CALE archiwum ZIP (prawy klik -> Wyodrebnij wszystkie), potem uruchom plik .cmd z wypakowanego folderu.' -ForegroundColor Red
    exit 2
}
New-Item -ItemType Directory -Force $work | Out-Null
# WP-LAN-3: the game folder first - the backups of an unfinished run are there (coop\kopia_<time>), not in the package
$game = Find-Game
$gameOk = [bool]($game -and (Test-GameDir $game))
if ($gameOk) { $game = $game.TrimEnd('\') }
$restored = 0
foreach ($jf in @(Get-Journals $(if ($gameOk) { $game } else { '' }))) {
    $script:journal = $jf
    $where = if ($jf.StartsWith($work, [StringComparison]::OrdinalIgnoreCase)) { 'kopia w tej paczce' } else { 'kopia w folderze gry: coop\' + (Split-Path -Leaf (Split-Path -Parent $jf)) }
    Say "Poprzednia proba nie zakonczyla sie - przywracam pliki z kopii ($where)." 'Yellow'
    $pr = @(Restore-All)
    if ($pr.Count) { Say "Przywracanie: $($pr -join '; ')" 'Red'; Say 'Nie wszystko udalo sie przywrocic - kopie zostaja (folder gry: coop\kopia_...). Uruchom PRZYWROC.cmd jeszcze raz.' 'Red'; if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }; exit 3 }
    Say 'Przywrocone.' 'Green'
    $restored++
}
$script:journal = ''
if ($TylkoPrzywroc) {
    $left = if ($gameOk) { @(Get-Leftover $game) } else { @() }
    if ($left.Count) {
        Say ("W folderze gry nadal jest stan po probie co-op ({0}), a kopii sprzed niej nie znalazlem. Wgraj z powrotem swoj winmm.dll i SherwoodFix.ini (z wydania moda, np. 1.3.8)." -f ($left -join ', ')) 'Red'
        exit 3
    }
    if (-not $restored) { Say 'Nie bylo nic do przywrocenia - pliki gry sa w porzadku.' 'Green' }
    Say 'Nic wiecej do zrobienia.'
    exit 0
}
if (Test-Elevated) {
    Say 'To okno dziala z uprawnieniami administratora - gra w co-op nie moze tak dzialac (bezpieczenstwo sieci). Uruchom plik .cmd zwyklym podwojnym kliknieciem, bez "Uruchom jako administrator".' 'Red'
    if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }
    exit 2
}
if (-not $gameOk) { Say 'Nie znalazlem folderu gry (Game.exe + DATA\robinhood.bks).' 'Red'; if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }; exit 2 }
$exe = Join-Path $game 'Game.exe'
$exeCheck = Test-GameExe $exe
$exeCheck['sha'] = Get-Sha $exe
Say "Gra: $game"
Say ("Game.exe: {0} B, znacznik {1}, sprawdzenie GOG: {2}" -f $exeCheck.size, $exeCheck.stamp, $(if ($exeCheck.ok) { 'OK' } else { 'NIE - ' + $exeCheck.why }))
if (-not $exeCheck.ok) { Say 'To nie jest wersja GOG gry, z ktora dziala mod.' 'Red'; if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }; exit 2 }
if (-not (Test-Path -LiteralPath (Join-Path $game '1045\Data'))) { Say 'Brak folderu 1045\Data (polska wersja jezykowa).' 'Red'; if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }; exit 2 }
$writable = Test-Writable $game
$mode = $Tryb
if ($mode -eq 'auto') { $mode = if ($writable) { 'miejsce' } else { 'kopia' } }
Say ("Tryb: {0} (folder gry {1})" -f $mode, $(if ($writable) { 'zapisywalny' } else { 'tylko do odczytu - gra uruchomi sie z kopii' }))
if ($mode -eq 'kopia' -and $Rola -eq 'host') { Say 'Uwaga: w trybie kopii nie ma grafiki HD (folder hd\ nie jest kopiowany).' 'Yellow' }
# WP-LAN-3: a co-op winmm.dll or an INI with [Coop] in the game folder is what an earlier run left (its backup was not found
# above) - never taken for the player's own files
$left = @(Get-Leftover $game)
if ($left.Count) {
    if ($mode -eq 'miejsce') {
        Say ("W folderze gry zostal stan po wczesniejszej probie co-op ({0}) - to nie sa Twoje pliki, wiec nie zrobie z nich kopii i nic nie uruchomie." -f ($left -join ', ')) 'Red'
        Say 'Uruchom PRZYWROC.cmd z paczki, ktora robila tamta probe (jesli jeszcze ja masz), albo wgraj z powrotem swoj winmm.dll i SherwoodFix.ini z wydania moda (np. 1.3.8). Potem uruchom ten plik jeszcze raz.' 'Red'
        if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }
        exit 2
    }
    Say ("Uwaga: w folderze gry jest stan po probie co-op ({0}); ta proba go nie rusza (tryb kopii, folder gry tylko czytany)." -f ($left -join ', ')) 'Yellow'
}

# ---- the session's data
$password = $Haslo
$address = $Adres
if ($Rola -eq 'host') {
    if (-not $password) { $password = New-Password }
    if ($password.Length -lt 8) { Say 'Haslo musi miec co najmniej 8 znakow.' 'Red'; exit 2 }
    $ips = @(Get-LanAddresses)
    Write-Host ''
    Write-Host '  ===================================================================' -ForegroundColor Green
    Write-Host '   PODAJ TE DANE NA LAPTOPIE (URUCHOM_KLIENT.cmd):' -ForegroundColor Green
    if ($ProbaNaSucho) { Write-Host '     adres:  127.0.0.1   (proba na sucho)' -ForegroundColor Green }
    elseif ($ips.Count -eq 0) { Write-Host '     adres:  (nie znalazlem adresu IPv4 w sieci - sprawdz polaczenie)' -ForegroundColor Red }
    else {
        $first = $true
        foreach ($a in $ips) {
            Write-Host ('     adres:  {0,-16} ({1}{2})' -f $a.Ip, $a.Alias, $(if ($a.Virtual) { ', siec wirtualna - raczej nie ta' } elseif ($first) { ' - najpewniej ten' } else { '' })) -ForegroundColor Green
            if (-not $a.Virtual) { $first = $false }
        }
    }
    Write-Host ('     haslo:  {0}' -f $password) -ForegroundColor Green
    Write-Host ('     port:   {0}' -f $Port) -ForegroundColor Green
    Write-Host '  ===================================================================' -ForegroundColor Green
    Write-Host ''
    Say ("Adresy IPv4: {0}; port {1}" -f (($ips | ForEach-Object { $_.Ip }) -join ', '), $Port)
    $profiles = @(Get-NetProfiles)
    if (@($profiles | Where-Object { $_ -match '=Public$' }).Count -and -not $ProbaNaSucho) {
        Say "Siec w Windows jest ustawiona jako PUBLICZNA ($($profiles -join ', ')) - to nie przeszkadza, nie trzeba jej zmieniac." 'Yellow'
        Say '  W oknie Zapory (pojawi sie przy pierwszym otwarciu sesji) zaznacz "Sieci publiczne" i kliknij "Zezwol na dostep".' 'Yellow'
    }
    if (-not $ProbaNaSucho) {
        Say 'Po wczytaniu zapisu Windows moze zapytac o Zapore dla Game.exe: zaznacz typ tej sieci (publiczne / prywatne) i kliknij "Zezwol na dostep".' 'Yellow'
    }
} else {
    if ($ProbaNaSucho -and -not $address) { $address = '127.0.0.1' }
    while (-not $address) {
        $address = (Read-Host 'Adres gospodarza (np. 192.168.1.10) - pokazuje go okno na PC').Trim()
        if ($address -and $address -notmatch '^[A-Za-z0-9.\-:]+$') { Write-Host 'To nie wyglada na adres.' -ForegroundColor Red; $address = '' }
    }
    while (-not $password) {
        $password = (Read-Host 'Haslo z okna na PC').Trim()
        if ($password -and $password.Length -lt 8) { Write-Host 'Haslo ma co najmniej 8 znakow - sprawdz.' -ForegroundColor Red; $password = '' }
    }
    Say "Gospodarz: ${address}:$Port"
}
if ($password -match '[\r\n=;]') { Say 'Haslo nie moze zawierac znakow = ; ani konca linii.' 'Red'; exit 2 }
# WP-50a: the player's name shown to the other one (beside his heroes' diamonds, on the HUD strip) - asked once; Enter = the
# name of the game folder's own INI ([Coop] Name) or the default "Gracz 1" (PC) / "Gracz 2" (laptop); never taken from Windows
$ownIni = Join-Path $game 'SherwoodFix.ini'
$name = Get-CleanName $(if ($Imie) { $Imie } else { Get-CoopValue $ownIni 'Name' })
if ($interactive -and -not $Imie) {
    $def = if ($name) { $name } elseif ($Rola -eq 'host') { 'Gracz 1' } else { 'Gracz 2' }
    $typed = (Read-Host "Twoje imie w grze (bez polskich znakow, do 15) - Enter = $def").Trim()
    if ($typed) { $name = Get-CleanName $typed }
}
$markers = if ($Znaczniki) { $Znaczniki } elseif ((Get-CoopValue $ownIni 'Markers') -eq '0') { '0' } else { '1' }
$markerName = if ($ImieZnacznika) { $ImieZnacznika } elseif ((Get-CoopValue $ownIni 'MarkerName') -eq '1') { '1' } else { '0' }   # WP-LAN-3: default 0
$storyClose = Get-CoopValue $ownIni 'StoryClose'                    # WP-41: the player's own value kept; default 0 (off)
if ($storyClose -notmatch '^\d{1,4}$') { $storyClose = '0' }
Say ("Imie w grze: {0}; znaczniki: {1}; imiona zawsze nad rombami: {2}." -f $(if ($name) { $name } else { 'domyslne (Gracz 1 / Gracz 2)' }),
     $(if ($markers -eq '1') { 'tak' } else { 'nie' }), $(if ($markerName -eq '1') { 'tak' } else { 'nie' }))

$running = @(Get-VisibleGames)
if ($running.Count) { Say 'Gra jest uruchomiona (Game.exe z oknem). Zamknij ja i uruchom jeszcze raz.' 'Red'; if ($interactive) { Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }; exit 2 }
New-Item -ItemType Directory -Force $resDir | Out-Null
$keepAwake = $false
try {
    Add-Type -Namespace SherwoodLan -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'
    [void][SherwoodLan.Power]::SetThreadExecutionState([uint32]'0x80000003')
    $keepAwake = $true
} catch { }

$played = $false
for ($attempt = 1; $attempt -le 2; $attempt++) {
    $retryCopy = $false
    try {
        $root = if ($mode -eq 'kopia') { Join-Path $work 'gra' } else { $game }
        # the co-op save folder: Data\Savegame_coop - unless one is there without this package's marker
        $saveRoot = 'Data\Savegame_coop'
        foreach ($cand in @('Data\Savegame_coop', 'Data\Savegame_coop_lan', '')) {
            if (-not $cand) { throw 'Data\Savegame_coop i Data\Savegame_coop_lan juz istnieja - proba nie bedzie ich ruszac.' }
            $full = Join-Path $root $cand
            if (-not (Test-Path -LiteralPath $full) -or (Test-Path -LiteralPath (Join-Path $full '_sherwoodcooplan.txt'))) { $saveRoot = $cand; break }
        }
        $saveRootMade = -not (Test-Path -LiteralPath (Join-Path $root $saveRoot))
        # WP-LAN-3: the backup folder outside the package (in place: <game>\coop\kopia_<time>) - "coop" made by this run is
        # known BEFORE the backup folder makes it
        $coopMade = -not (Test-Path -LiteralPath (Join-Path $game 'coop'))
        $bak = if ($mode -eq 'miejsce') { Join-Path $game "coop\kopia_$stamp" } else { Join-Path $work "kopia_$stamp" }
        if (Test-Path -LiteralPath $bak) { Remove-Item -LiteralPath $bak -Recurse -Force }
        New-Item -ItemType Directory -Force $bak | Out-Null
        $script:journal = Join-Path $bak 'stan.json'
        $j = [pscustomobject]@{ game = $game; root = $root; mode = $mode; stamp = $stamp; started = (Get-Date).ToString('s'); pid = 0; saveRoot = $saveRoot
                                saveRootMade = ($saveRootMade -and $mode -eq 'miejsce'); items = @(); madeDirs = @(); madeFiles = @(); saves = (Get-SavesDigest $game)
                                bak = $bak }
        Save-Journal $j                     # at once: a window closed during the copies still finds this run
        $copyOfSaves = Join-Path $bak 'kopia_zapisow'
        if (Test-Path -LiteralPath $copyOfSaves) { Remove-Item -LiteralPath $copyOfSaves -Recurse -Force }
        if (Test-Path -LiteralPath (Join-Path $game 'DATA\Savegame')) { Copy-Item -LiteralPath (Join-Path $game 'DATA\Savegame') -Destination $copyOfSaves -Recurse -Force }
        else { New-Item -ItemType Directory -Force $copyOfSaves | Out-Null }
        if ($mode -eq 'miejsce') {
            $items = @()
            foreach ($rel in @(Get-TrackedList $game)) {
                $f = Join-Path $game $rel
                if (Test-Path -LiteralPath $f -PathType Leaf) {
                    $to = Join-Path $bak "kopia\$rel"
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
            # the mod's own files of a run (a test run writes into tools\out\harness): only those this run made go at the end
            $made = @()
            if ($ProbaNaSucho) {
                if (-not (Test-Path -LiteralPath (Join-Path $game 'tools'))) { $made += 'tools' }
                elseif (-not (Test-Path -LiteralPath (Join-Path $game 'tools\out'))) { $made += 'tools\out' }
                elseif (-not (Test-Path -LiteralPath (Join-Path $game 'tools\out\harness'))) { $made += 'tools\out\harness' }
                else { $j.madeFiles = @('tools\out\harness\cmd.txt', 'tools\out\harness\ack.txt', "tools\out\harness\proba_$Rola.bmp") }
            }
            # WP-LAN-2: the DLL's co-op work folder <game>\coop\ (the full hash's archive, coop_sync.txt) - this run's own
            # when it was not there before: its coop_sync.txt goes into the result, then the folder goes
            if ($coopMade) { $made += 'coop' }
            $j.madeDirs = $made
        }
        Save-Journal $j
        Say ("Kopia bezpieczenstwa zrobiona ({0} plikow gry, zapisy: {1})." -f @($j.items | Where-Object { $_.existed }).Count, $j.saves)
        # ---- the place the game runs in
        if ($mode -eq 'kopia') {
            $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($work))).AvailableFreeSpace
            if ($free -lt 1.6GB) { throw ("za malo miejsca na dysku z paczka: {0:N1} GB wolne, potrzeba ok. 1,6 GB - przenies paczke na inny dysk" -f ($free / 1GB)) }
            Say 'Kopiuje pliki gry do folderu paczki (ok. 1 GB; folder gry jest tylko czytany)...'
            if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
            New-Item -ItemType Directory -Force $root | Out-Null
            foreach ($n in @($info.copy_root)) { $f = Join-Path $game $n; if (Test-Path -LiteralPath $f -PathType Leaf) { Copy-Item -LiteralPath $f -Destination (Join-Path $root $n) -Force } }
            New-Item -ItemType Directory -Force (Join-Path $root 'DATA') | Out-Null
            foreach ($n in @($info.copy_data_dirs)) { $f = Join-Path $game "DATA\$n"; if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination (Join-Path $root "DATA\$n") -Recurse -Force } }
            foreach ($n in @($info.copy_data_files)) { $f = Join-Path $game "DATA\$n"; if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination (Join-Path $root "DATA\$n") -Force } }
            New-Item -ItemType Directory -Force (Join-Path $root '1045') | Out-Null
            Copy-Item -LiteralPath (Join-Path $game '1045\Data') -Destination (Join-Path $root '1045\Data') -Recurse -Force
            # the profiles (read only): the co-op folder of the copy is made from them at the first start
            $sgFrom = Join-Path $game 'DATA\Savegame'; $sgTo = Join-Path $root 'DATA\Savegame'
            New-Item -ItemType Directory -Force $sgTo | Out-Null
            if (Test-Path -LiteralPath (Join-Path $sgFrom 'Profiles')) {
                Copy-Item -LiteralPath (Join-Path $sgFrom 'Profiles') -Destination $sgTo -Force
                foreach ($d in @(Get-ChildItem -LiteralPath $sgFrom -Directory -Filter 'Profile_*' -ErrorAction SilentlyContinue)) { Copy-Item -LiteralPath $d.FullName -Destination (Join-Path $sgTo $d.Name) -Recurse -Force }
            }
            $camp = Join-Path $game 'Campaign.bck'
            if (Test-Path -LiteralPath $camp) { Copy-Item -LiteralPath $camp -Destination (Join-Path $root 'Campaign.bck') -Force }
        }
        # the co-op folder's marker (the folder is this package's; the DLL fills it from the profiles at its first use)
        New-Item -ItemType Directory -Force (Join-Path $root $saveRoot) | Out-Null
        Set-Content -LiteralPath (Join-Path $root "$saveRoot\_sherwoodcooplan.txt") -Value "SherwoodCoopLAN $stamp - folder zapisow sesji co-op" -Encoding ascii
        if ($Rola -ne 'host') {
            # WP-43: the return ticket of the previous run (its game ended without leaving the session - a crash, a kill) was moved
            # aside with its save folder; back into this one, so that this game returns into its place (younger than 30 min only)
            $dstTk = Join-Path $root "$saveRoot\coop_return.bin"
            $tk = @(Get-ChildItem -LiteralPath $work -Directory -Filter 'zapisy_coop_*' -ErrorAction SilentlyContinue | ForEach-Object { Join-Path $_.FullName 'coop_return.bin' } |
                    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | ForEach-Object { Get-Item -LiteralPath $_ } |
                    Where-Object { $_.LastWriteTime -gt (Get-Date).AddMinutes(-30) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1)
            if ($tk.Count -and -not (Test-Path -LiteralPath $dstTk)) {
                Copy-Item -LiteralPath $tk[0].FullName -Destination $dstTk
                Say 'Zeton powrotu z poprzedniego uruchomienia: gra wroci na swoje miejsce w sesji gospodarza.'
            }
        }
        Copy-Item -LiteralPath (Join-Path $pliki 'winmm.dll') -Destination (Join-Path $root 'winmm.dll') -Force
        if ((Get-Sha (Join-Path $root 'winmm.dll')) -ne $info.dll_sha256) { throw 'winmm.dll paczki nie zgadza sie z jej opisem (lan.json)' }
        # the INI: the game folder's own (its graphics; in "kopia" mode read from the game folder) + [Coop]
        $own = Join-Path $game 'SherwoodFix.ini'
        $src = if (Test-Path -LiteralPath $own) { $own } else { Join-Path $pliki 'SherwoodFix_lan.ini' }
        if ($mode -eq 'miejsce' -and (Test-Path -LiteralPath $own)) { $src = Join-Path $bak 'kopia\SherwoodFix.ini' }
        $coop = [ordered]@{ Enabled = '1'; Role = $(if ($Rola -eq 'host') { 'host' } else { 'join' }); AutoSession = '1'; Port = "$Port"; Password = $password; SaveRoot = $saveRoot }
        if ($Rola -eq 'host') { $coop['Bind'] = $(if ($ProbaNaSucho) { '127.0.0.1' } else { '' }) } else { $coop['Address'] = $address }
        # WP-50a: this computer's own choices - the name goes to the other player, the markers are never sent
        $coop['; Name - twoje imie u drugiego gracza (ASCII, do 15 znakow; puste = Gracz 1 na PC / Gracz 2 na laptopie)'] = ''
        $coop['Name'] = $name
        $coop['; Markers=1 - romb w kolorze gracza nad trzymanymi postaciami i na ich portretach na pasku na dole; 0 = bez znacznikow'] = ''
        $coop['Markers'] = $markers
        $coop['; MarkerName=1 - nad rombami postaci drugiego gracza zawsze jego imie; 0 = imie tylko przez 2 s po kliknieciu jego postaci'] = ''
        $coop['MarkerName'] = $markerName
        if ($Rola -eq 'host') {
            # WP-41: the host's choice for both - the windows of the mission's script close by themselves after N s (0 = each closes his own)
            $coop['; StoryClose=N - (tylko PC) okna misji (tekst na starcie, rozmowy) zamkna sie same u obu po N sekundach; 0 = kazdy zamyka swoje'] = ''
            $coop['StoryClose'] = $storyClose
        }
        Write-CoopIni $src (Join-Path $root 'SherwoodFix.ini') $coop
        Say ("Ustawienia: {0} + sekcja [Coop] (rola {1}, port {2}, zapisy {3})." -f $(if ($src -like "$pliki*") { 'INI paczki' } else { 'wlasne INI gry' }), $coop.Role, $Port, $saveRoot)
        # ---- the game
        Say $(if ($Rola -eq 'host') { 'Uruchamiam gre. WCZYTAJ ZAPIS MISJI (Graj -> Kontynuuj albo Wczytaj) - sesja otworzy sie sama i zaczeka na laptopa.' } else { 'Uruchamiam gre. W MENU GLOWNYM NIC NIE KLIKAJ - gra polaczy sie sama i wczyta stan gospodarza.' }) 'Cyan'
        $p = Start-Game $root $j
        $null = $p.Handle
        Say "Gra uruchomiona (PID $($p.Id)). Gdy skonczycie: wyjdz z gry normalnie (Esc -> Wyjdz); to okno samo przywroci pliki i spakuje logi."
        if ($ProbaNaSucho) { Invoke-Proba $p $root }
        $p.WaitForExit()
        $played = $true
        Say "Gra zakonczona (kod $($p.ExitCode))."
        # the run's files into the result BEFORE the player's are put back
        foreach ($n in @('SherwoodFix.log')) { $f = Join-Path $root $n; if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f -Destination (Join-Path $resDir $n) -Force } }
        $sf = Join-Path $root 'coop\coop_sync.txt'           # WP-LAN-2: the co-op work folder (never tools\)
        if (Test-Path -LiteralPath $sf) { Copy-Item -LiteralPath $sf -Destination (Join-Path $resDir 'coop_sync.txt') -Force }
        # WP-LAN-3: the divergence captures (ring + census of both machines' state) - into the result, then off the game folder
        foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $root 'coop') -Filter 'coop_div_*' -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 12)) {
            Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $resDir $f.Name) -Force
            try { Remove-Item -LiteralPath $f.FullName -Force } catch { }
        }
        $shot = Join-Path $root "tools\out\harness\proba_$Rola.bmp"
        if (Test-Path -LiteralPath $shot) { Copy-Item -LiteralPath $shot -Destination (Join-Path $resDir "proba_$Rola.bmp") -Force }
        $iniLines = @(Get-Content -LiteralPath (Join-Path $root 'SherwoodFix.ini') | Where-Object { $_ -match '^\s*\[|^(Width|Height|Renderer|FullHeightView|UIScale|HDView|WindowWidth|WindowHeight|Enabled|Role|AutoSession|Port|Bind|Address|SaveRoot|Markers|MarkerName|StoryClose)\s*=' })
        Set-Content -LiteralPath (Join-Path $resDir 'ustawienia.txt') -Value $iniLines -Encoding UTF8
    } catch {
        $m = $_.Exception.Message
        if ($m -eq 'ELEVATION740' -and $mode -eq 'miejsce' -and $attempt -eq 1) {
            Say 'Windows wymaga dla tej gry uprawnien administratora - przechodze na kopie gry w folderze paczki.' 'Yellow'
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
if ($keepAwake) { try { [void][SherwoodLan.Power]::SetThreadExecutionState([uint32]'0x80000000') } catch { } }

# ---- the result: the log of the run, the system, the restore - without paths and names of this PC
try {
    Write-SystemInfo (Join-Path $resDir 'system.txt') $game $exeCheck $mode
    Set-Content -LiteralPath (Join-Path $resDir 'pliki_gracza.txt') -Value $script:restoreLines -Encoding UTF8
    if ($ProbaNaSucho) { Say ("Proba na sucho: {0}" -f $(if ($script:probaOk) { 'PASS (epoka z oboma graczami, zero roznic haszy)' } else { 'FAIL' })) $(if ($script:probaOk) { 'Green' } else { 'Red' }) }
    Set-Content -LiteralPath (Join-Path $resDir 'raport.txt') -Value $report -Encoding UTF8
    $cleaned = Remove-Personal $resDir @($game, $pkgDir, $env:USERPROFILE)
    $zip = Join-Path $pkgDir "WYNIK_LAN_${rolaTxt}_$stamp.zip"
    New-Zip $resDir $zip
    Remove-Item -LiteralPath $resDir -Recurse -Force
    Write-Host ''
    Write-Host 'Gotowe. Logi tej proby sa w pliku:' -ForegroundColor Green
    Write-Host "  $zip" -ForegroundColor Green
    Write-Host ("  ({0} KB; sciezki i nazwa uzytkownika usuniete z {1} plikow)" -f [int]((Get-Item -LiteralPath $zip).Length / 1KB), $cleaned)
    if ($interactive) { try { Start-Process -FilePath explorer.exe -ArgumentList "/select,`"$zip`"" } catch { } }
} catch {
    Write-Host "Nie udalo sie spakowac logow: $($_.Exception.Message)" -ForegroundColor Red
    $exitCode = 4
}
if ($ProbaNaSucho -and -not $script:probaOk -and $exitCode -eq 0) { $exitCode = 1 }
if ($interactive) { Write-Host ''; Read-Host 'Nacisnij Enter, aby zamknac' | Out-Null }
exit $exitCode
