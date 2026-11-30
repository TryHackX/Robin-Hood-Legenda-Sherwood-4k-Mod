# WP-14 / gate G1 (docs\COOP_PLAN.md section 6.4, docs\coop\WP-14.md): the partner's result WYNIK_*.zip against the
# references in the kit (release\coop\SherwoodCoopKit.zip, pliki\wzorce\). Per run (session x tick length):
#   - against the RECORDING (made on this PC): every key of the light hash in every common tick (all humans holdrand
#     light logic n ctr res noise h bad), the shared generator's calls (tick, phase, site, value), the X lines (commands
#     executed) and the R lines (their results, without the local camera field cam=) - as tools\out\coop\wp12\verify.py;
#   - against G0's REFERENCE REPLAY (this PC, the same build): the full hash, core (the verdict) and total (reported).
# PASS = all equal over at least min_ticks common ticks; else FAIL with the first differing tick and what differed.
# Then the partner's game files against this PC's manifest (which files differ / are missing / are extra), his
# system.txt and the check of his own files (pliki_gracza.txt).
#   powershell -ExecutionPolicy Bypass -File tools\coop_kit_compare.ps1 -Wynik <WYNIK_....zip> [-Zestaw <kit.zip>] [-Out <file>]
# Unpacks into tools\out\coop\wp14\cmp_<stamp>\ (the partner's ZIP is data: only read, never run). Last line:
# "G1: PASS" or "G1: FAIL ...". Exit code 0 / 1.
param(
    [Parameter(Mandatory = $true)][string]$Wynik,
    [string]$Zestaw = '',
    [string]$Out = ''
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
if (-not $Zestaw) { $Zestaw = Join-Path $project 'release\coop\SherwoodCoopKit.zip' }
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$work = Join-Path $project "tools\out\coop\wp14\cmp_$stamp"
if (-not $Out) { $Out = Join-Path $project "tools\out\coop\wp14\compare_$stamp.txt" }
$lines = New-Object System.Collections.Generic.List[string]
function Note([string]$s) { $lines.Add($s); Write-Output $s }

# ---- unpack (entries checked: no absolute paths, no '..')
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
function Expand-Safe([string]$zip, [string]$to) {
    New-Item -ItemType Directory -Force $to | Out-Null
    $za = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        foreach ($e in $za.Entries) {
            if (-not $e.Name) { continue }
            $rel = $e.FullName.Replace('/', '\')
            if ($rel -match '(^|\\)\.\.(\\|$)' -or [IO.Path]::IsPathRooted($rel)) { throw "unsafe entry in ${zip}: $($e.FullName)" }
            $dst = Join-Path $to $rel
            New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $dst, $true)
        }
    } finally { $za.Dispose() }
}
Expand-Safe ([IO.Path]::GetFullPath($Zestaw)) (Join-Path $work 'kit')
Expand-Safe ([IO.Path]::GetFullPath($Wynik)) (Join-Path $work 'wynik')
$kitP = Join-Path $work 'kit\SherwoodCoopKit\pliki'
$kit = Get-Content -LiteralPath (Join-Path $kitP 'kit.json') -Raw | ConvertFrom-Json
$res = Join-Path $work 'wynik'

# ---- loaders (the formats of coop_hash / coop_test; tools\out\coop\wp11a\divcmp.py)
$keys = @('all', 'humans', 'holdrand', 'light', 'logic', 'n', 'ctr', 'res', 'noise', 'h', 'bad')
function Load-Hash([string]$p) {
    $rows = @{}
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    foreach ($line in [IO.File]::ReadLines($p)) {
        if ($line.StartsWith('#')) { continue }
        $q = $line.Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
        if ($q.Count -lt 4) { continue }
        $kv = @{ all = $q[1]; humans = $q[2]; holdrand = $q[3] }
        for ($i = 4; $i -lt $q.Count; $i++) { $e = $q[$i].IndexOf('='); if ($e -gt 0) { $kv[$q[$i].Substring(0, $e)] = $q[$i].Substring($e + 1) } }
        $rows[[int]$q[0]] = $kv
    }
    return $rows
}
function Load-Rand([string]$p) {
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($line in [IO.File]::ReadLines($p)) {
        if ($line.StartsWith('#')) { continue }
        $q = $line.Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
        if ($q.Count -eq 4 -and $q[1] -cmatch '^[a-z]+$') { $out.Add(($q -join ' ')) }
    }
    return , $out
}
function Load-Exec([string]$p, [string]$kind) {
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($line in [IO.File]::ReadLines($p)) {
        if ($line.StartsWith("$kind ")) { $out.Add($(if ($kind -eq 'R') { $line -replace ' cam=\S+', '' } else { $line })) }
    }
    return , $out
}
function Load-Deep([string]$p) {
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    $rows = @{}
    foreach ($line in [IO.File]::ReadLines($p)) {
        if ($line -notmatch '^(\d+) ([0-9A-F]{16}) .*?core=([0-9A-F]{16})') { continue }
        $rows[[int]$matches[1]] = @($matches[2], $matches[3])
    }
    return $rows
}
function TickOf([string]$line) { return [int]($line.Split(' ')[1]) }
# first index where two lists differ (or where the shorter ends), -1 = equal
function First-Diff($a, $b) {
    $n = [Math]::Min($a.Count, $b.Count)
    for ($i = 0; $i -lt $n; $i++) { if ($a[$i] -cne $b[$i]) { return $i } }
    if ($a.Count -ne $b.Count) { return $n }
    return -1
}

function Compare-Run($run, [int]$tm) {
    $s = $run.session; $tag = "k$tm"
    $dir = Join-Path $res "przebiegi\${s}_$tag"
    $ref = Join-Path $kitP 'wzorce'
    $rec = Join-Path $kitP 'nagrania'
    if (-not (Test-Path -LiteralPath $dir)) { return @($false, "$s $tag : FAIL | brak przebiegu w wyniku", -1) }
    $info = @{}
    $pf = Join-Path $dir 'przebieg.txt'
    if (Test-Path -LiteralPath $pf) { foreach ($l in [IO.File]::ReadAllLines($pf)) { $e = $l.IndexOf('='); if ($e -gt 0) { $info[$l.Substring(0, $e)] = $l.Substring($e + 1) } } }
    $notes = @(); $first = $null
    function Mark([int]$t) { if ($null -eq $script:firstT -or $t -lt $script:firstT) { $script:firstT = $t } }
    $script:firstT = $null
    # light hash against the recording
    $ha = Load-Hash (Join-Path $ref "coop_${s}_rec_hash.txt"); $hb = Load-Hash (Join-Path $dir "coop_${s}_${tag}_hash.txt")
    if ($null -eq $hb) { return @($false, "$s $tag : FAIL | brak pliku haszu ($($info['fail']))", -1) }
    $common = @($ha.Keys | Where-Object { $hb.ContainsKey($_) } | Sort-Object)
    $last = if ($common.Count) { $common[-1] } else { -1 }
    $keyNotes = @()
    foreach ($k in $keys) {
        foreach ($t in $common) { if ($ha[$t][$k] -cne $hb[$t][$k]) { $keyNotes += "$k@$t"; Mark $t; break } }
    }
    $lightTxt = "common=$($common.Count) keys=$(if ($keyNotes.Count) { $keyNotes -join ',' } else { 'equal' })"
    if ($keyNotes.Count) { $notes += 'light' }
    # rand
    $ra = Load-Rand (Join-Path $ref "coop_${s}_rec_rand.txt"); $rb = Load-Rand (Join-Path $dir "coop_${s}_${tag}_rand.txt")
    if ($null -eq $rb) { $randTxt = 'rand missing'; $notes += 'rand?' }
    else {
        $ra = @($ra | Where-Object { [int]($_.Split(' ')[0]) -le $last }); $rb = @($rb | Where-Object { [int]($_.Split(' ')[0]) -le $last })
        $k = First-Diff $ra $rb
        if ($k -lt 0) { $randTxt = "rand $($ra.Count)=" }
        else { $t = if ($k -lt $ra.Count) { [int]($ra[$k].Split(' ')[0]) } else { [int]($rb[$k].Split(' ')[0]) }; Mark $t; $randTxt = "rand differs at call #$k (tick $t)"; $notes += 'rand' }
    }
    # X / R
    $exTxt = @()
    foreach ($kind in @('X', 'R')) {
        $la = Load-Exec (Join-Path $rec "coop_${s}_rec_exec.txt") $kind; $lb = Load-Exec (Join-Path $dir "coop_${s}_${tag}_exec.txt") $kind
        if ($null -eq $lb) { $exTxt += "$kind missing"; $notes += "$kind?"; continue }
        $la = @($la | Where-Object { (TickOf $_) -le $last }); $lb = @($lb | Where-Object { (TickOf $_) -le $last })
        $k = First-Diff $la $lb
        if ($k -lt 0) { $exTxt += "$kind $($la.Count)=" }
        else { $t = if ($k -lt $la.Count) { TickOf $la[$k] } else { TickOf $lb[$k] }; Mark $t; $exTxt += "$kind differs at line $($k + 1) (tick $t)"; $notes += $kind }
    }
    # the full hash against G0's reference replay
    $da = Load-Deep (Join-Path $ref "coop_${s}_$($run.ref_tag)_deep.txt"); $db = Load-Deep (Join-Path $dir "coop_${s}_${tag}_deep.txt")
    if ($null -eq $db) { $deepTxt = 'deep: no file'; $notes += 'deep?' }
    else {
        $dc = @($da.Keys | Where-Object { $db.ContainsKey($_) } | Sort-Object)
        $tot = @($dc | Where-Object { $da[$_][0] -cne $db[$_][0] }); $core = @($dc | Where-Object { $da[$_][1] -cne $db[$_][1] })
        if ($core.Count) { Mark $core[0]; $notes += 'core' }
        $deepTxt = "deep vs $($run.ref_tag): core $(if ($core.Count) { "DIFFERS (first $($core[0]), $($core.Count) ticks)" } else { 'equal' }), total $(if ($tot.Count) { "differs (first $($tot[0]), $($tot.Count) ticks)" } else { 'equal' }) common=$($dc.Count)"
    }
    $min = [int]$run.min_ticks
    if ($common.Count -lt $min) { $notes += "only $($common.Count) of $min ticks" }
    if ($info['fail']) { $notes += "run: $($info['fail'])" }
    $ok = ($notes.Count -eq 0)
    $firstTxt = if ($null -ne $script:firstT) { " | FIRST DIFFERING TICK $($script:firstT)" } else { '' }
    $tempo = if ($info['tempo']) { " | $($info['tempo']) ticks/s" } else { '' }
    $line = "$s $tag : $(if ($ok) { 'PASS' } else { 'FAIL' })$firstTxt | light vs rec: $lightTxt $randTxt $($exTxt -join ' ') | $deepTxt$tempo$(if (-not $ok) { ' | ' + ($notes -join '; ') })"
    return @($ok, $line, $(if ($null -ne $script:firstT) { $script:firstT } else { -1 }))
}

Note "# coop_kit_compare $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'): $Wynik against $Zestaw (kit $($kit.version), built $($kit.built))"
$sys = Join-Path $res 'system.txt'
if (Test-Path -LiteralPath $sys) { foreach ($l in [IO.File]::ReadAllLines($sys)) { if ($l -match '^(cpu|cpu_id|cpu_reg|os|game_folder|game_exe|dll):') { Note "  $l" } } } else { Note '  system.txt: missing' }
$allOk = $true
$fails = @()
foreach ($tm in @($kit.tick_ms)) {
    foreach ($r in @($kit.runs)) {
        $c = Compare-Run $r ([int]$tm)
        Note $c[1]
        if (-not $c[0]) { $allOk = $false; $fails += "$($r.session) k$tm$(if ($c[2] -ge 0) { " od taktu $($c[2])" })" }
    }
}
# ---- the game's files
$mine = @{}; $his = @{}
foreach ($l in [IO.File]::ReadAllLines((Join-Path $kitP 'wzorce\manifest_gry.txt'))) { $q = $l.Split(' ', 3); if ($q.Count -eq 3) { $mine[$q[2].ToLowerInvariant()] = @($q[0], $q[1], $q[2]) } }
$mf = Join-Path $res 'manifest_gry.txt'
$fileVerdict = ''
if (Test-Path -LiteralPath $mf) {
    foreach ($l in [IO.File]::ReadAllLines($mf)) { $q = $l.Split(' ', 3); if ($q.Count -eq 3) { $his[$q[2].ToLowerInvariant()] = @($q[0], $q[1], $q[2]) } }
    $same = 0; $diff = @(); $missing = @(); $extra = @()
    foreach ($k in $mine.Keys) {
        if (-not $his.ContainsKey($k) -or $his[$k][0] -eq 'MISSING') { if ($mine[$k][0] -ne 'MISSING') { $missing += $mine[$k][2] }; continue }
        if ($his[$k][0] -eq $mine[$k][0]) { $same++ } else { $diff += ('{0} (u nas {1} B {2}, u partnera {3} B {4})' -f $mine[$k][2], $mine[$k][1], $mine[$k][0].Substring(0, [Math]::Min(16, $mine[$k][0].Length)), $his[$k][1], $his[$k][0].Substring(0, [Math]::Min(16, $his[$k][0].Length))) }
    }
    foreach ($k in $his.Keys) { if (-not $mine.ContainsKey($k) -and $his[$k][0] -ne 'MISSING') { $extra += $his[$k][2] } }
    $fileVerdict = "files: $same equal, $($diff.Count) differ, $($missing.Count) missing at the partner, $($extra.Count) extra at the partner"
    Note $fileVerdict
    foreach ($d in @($diff | Sort-Object | Select-Object -First 60)) { Note "  DIFFERS  $d" }
    foreach ($d in @($missing | Sort-Object | Select-Object -First 30)) { Note "  MISSING  $d" }
    foreach ($d in @($extra | Sort-Object | Select-Object -First 30)) { Note "  EXTRA    $d" }
} else { $fileVerdict = 'files: manifest_gry.txt missing'; Note $fileVerdict }
$pg = Join-Path $res 'pliki_gracza.txt'
if (Test-Path -LiteralPath $pg) { foreach ($l in [IO.File]::ReadAllLines($pg)) { if ($l -match '^(tryb|DATA\\Savegame|przywracanie|ROZNE)') { Note "  partner's own files: $l" } } }
$verdict = if ($allOk) { 'G1: PASS' } else { "G1: FAIL - $($fails -join '; ')" }
if ($fileVerdict -match ' ([1-9]\d*) differ| ([1-9]\d*) missing') { $verdict += " (game files differ - see above)" }
Note $verdict
New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
Set-Content -LiteralPath $Out -Value $lines -Encoding UTF8
Write-Output "-> $Out"
if ($allOk) { exit 0 } else { exit 1 }
