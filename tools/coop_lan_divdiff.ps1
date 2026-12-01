# WP-LAN-3 (docs\coop\WP-LAN-3.md section 1): what differs between the two machines' divergence captures - the files
# coop_div_e<epoch>_t<tick>_p<player>_ring.txt / _census.txt that the co-op DLL writes into <game>\coop\ and the LAN
# script packs into WYNIK_LAN_*.zip. Read only.
#   powershell -ExecutionPolicy Bypass -File tools\coop_lan_divdiff.ps1 -A <host ring.txt> -B <client ring.txt> [-Max 40]
# The census files are taken beside the ring files (same stem). Reported: the ring's ticks whose hashes or commands differ,
# the full hash's parts (element / sub-serializer / field) with another FNV, the census's hashed raw blocks that differ
# (MASKED blocks and the AI annotations pc= / base= - raw pointers - left out).
param([Parameter(Mandatory = $true)][string]$A, [Parameter(Mandatory = $true)][string]$B, [int]$Max = 40)
$ErrorActionPreference = 'Stop'
function Read-Ring([string]$f) {
    $t = @{}; $p = @{}
    foreach ($l in [IO.File]::ReadLines($f)) {
        if ($l -match '^T (\d+) ') { $t[[int]$matches[1]] = ($l -replace '  <<< FIRST DIFF$', '') }
        elseif ($l -match '^P (\d+) (\S+) (\d+) ([0-9A-F]{16})') { $p[[int]$matches[1]] = "$($matches[2]) $($matches[3]) $($matches[4])" }
    }
    return @{ T = $t; P = $p }
}
$ra = Read-Ring $A; $rb = Read-Ring $B
Write-Output "ring A: $A"; Write-Output "ring B: $B"
foreach ($f in @($A, $B)) { Get-Content -LiteralPath $f -TotalCount 2 | ForEach-Object { "  $_" } }
$n = 0
foreach ($k in @($ra.T.Keys | Sort-Object)) {
    if (-not $rb.T.ContainsKey($k)) { continue }
    if ($ra.T[$k] -ne $rb.T[$k]) {
        $n++
        if ($n -le $Max) { Write-Output "tick $k differs:"; Write-Output "  A $($ra.T[$k])"; Write-Output "  B $($rb.T[$k])" }
    }
}
Write-Output "ring: $n of the common ticks differ (hashes or commands)"
$n = 0
foreach ($k in @($ra.P.Keys | Sort-Object)) {
    if ($rb.P.ContainsKey($k) -and $ra.P[$k] -ne $rb.P[$k]) {
        $n++
        if ($n -le $Max) { Write-Output "part $k differs: A $($ra.P[$k]) / B $($rb.P[$k])" }
    }
}
Write-Output "parts of the last full hash: $n differ ($($ra.P.Count) / $($rb.P.Count) parts)"
$ca = $A -replace '_ring\.txt$', '_census.txt'; $cb = $B -replace '_ring\.txt$', '_census.txt'
if ((Test-Path -LiteralPath $ca) -and (Test-Path -LiteralPath $cb)) {
    # (the offset inside an element's sub-object, "el103+20D8", is known only where the heap lays it out the same way)
    $clean = { param($l) (($l -replace ' pc=\S+ base=\S+', '') -replace '(el\d+)\+[0-9A-F]+', '$1') }
    $la = @([IO.File]::ReadLines($ca) | Where-Object { $_ -notmatch ' MASKED' -and $_ -notmatch '^#' } | ForEach-Object { & $clean $_ })
    $lb = @([IO.File]::ReadLines($cb) | Where-Object { $_ -notmatch ' MASKED' -and $_ -notmatch '^#' } | ForEach-Object { & $clean $_ })
    Write-Output "census A: $((Get-Content -LiteralPath $ca -TotalCount 1)) ($($la.Count) hashed blocks); B: $((Get-Content -LiteralPath $cb -TotalCount 1)) ($($lb.Count))"
    $m = [Math]::Min($la.Count, $lb.Count); $n = 0
    for ($i = 0; $i -lt $m; $i++) {
        if ($la[$i] -ne $lb[$i]) {
            $n++
            if ($n -le $Max) { Write-Output "block $i differs:"; Write-Output "  A $($la[$i])"; Write-Output "  B $($lb[$i])" }
        }
    }
    Write-Output "census: $n hashed blocks differ$(if ($la.Count -ne $lb.Count) { " (the counts differ: the structure - look at the first block above)" })"
} else { Write-Output 'census: not both present' }
