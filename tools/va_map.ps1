# The address space of a running (laboratory) Game.exe, read from outside through VirtualQueryEx (docs\MEMORY_2GB.md).
# One line per allocation (a reservation and its regions) of at least -MinMB, largest first, with the mapped file's name;
# then the private allocations counted by size. Read only: the process is opened with QUERY_INFORMATION | VM_READ.
#   tools\va_map.ps1 -ProcessId 1234 [-MinMB 1] [-Top 60] [-Out tools\out\coop\mem2gb\vamap_x.txt]
param([Parameter(Mandatory = $true)][int]$ProcessId, [double]$MinMB = 1, [int]$Top = 60, [string]$Out = '')
$ErrorActionPreference = 'Stop'
if (-not ('VaMapNative' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class VaMapNative {
    [StructLayout(LayoutKind.Sequential)]
    public struct MBI64 { public ulong BaseAddress, AllocationBase; public uint AllocationProtect, _a1; public ulong RegionSize; public uint State, Protect, Type, _a2; }
    [DllImport("kernel32.dll", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll")] public static extern IntPtr VirtualQueryEx(IntPtr h, IntPtr addr, out MBI64 mbi, IntPtr len);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern uint K32GetMappedFileNameW(IntPtr h, IntPtr addr, StringBuilder name, uint size);
}
'@
}
$h = [VaMapNative]::OpenProcess(0x0410, $false, $ProcessId)
if ($h -eq [IntPtr]::Zero) { throw "cannot open process $ProcessId" }
$allocs = New-Object System.Collections.Generic.List[object]
$free = 0L; $largest = 0L; $sum = @{ 0x20000 = 0L; 0x40000 = 0L; 0x1000000 = 0L }
try {
    $addr = [uint64]0x10000; $end = [uint64]0x100000000
    $cur = $null
    while ($addr -lt $end) {
        $m = New-Object VaMapNative+MBI64
        $r = [VaMapNative]::VirtualQueryEx($h, [IntPtr][int64]$addr, [ref]$m, [IntPtr]48)
        if ($r -eq [IntPtr]::Zero) { break }
        # a 32-bit process without LARGE_ADDRESS_AWARE: WOW64 reserves everything from 0x7FFF0000 up (2 GB) - not usable, not counted
        if ($m.BaseAddress -ge 0x7FFF0000 -and $m.State -eq 0x2000 -and $m.RegionSize -ge 1GB) { break }
        if ($m.State -eq 0x10000) {
            $free += [int64]$m.RegionSize; if ([int64]$m.RegionSize -gt $largest) { $largest = [int64]$m.RegionSize }
            $cur = $null
        } else {
            $sum[[int]$m.Type] += [int64]$m.RegionSize
            if ($cur -and $cur.Base -eq $m.AllocationBase) {
                $cur.Size += [int64]$m.RegionSize; if ($m.State -eq 0x1000) { $cur.Commit += [int64]$m.RegionSize }
            } else {
                $cur = [pscustomobject]@{ Base = $m.AllocationBase; Size = [int64]$m.RegionSize; Commit = $(if ($m.State -eq 0x1000) { [int64]$m.RegionSize } else { 0L }); Type = [int]$m.Type; Name = '' }
                $allocs.Add($cur)
            }
        }
        $addr = $m.BaseAddress + $m.RegionSize
    }
    foreach ($a in $allocs) {
        if ($a.Type -ne 0x20000 -and $a.Size -ge $MinMB * 1MB) {
            $sb = New-Object System.Text.StringBuilder 520
            if ([VaMapNative]::K32GetMappedFileNameW($h, [IntPtr][int64]$a.Base, $sb, 520) -gt 0) { $a.Name = Split-Path -Leaf $sb.ToString() }
        }
    }
} finally { [void][VaMapNative]::CloseHandle($h) }
$typeName = @{ 0x20000 = 'private'; 0x40000 = 'mapped'; 0x1000000 = 'program' }
$used = $sum[0x20000] + $sum[0x40000] + $sum[0x1000000]
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add(("PID {0} {1}: used {2:N0} MB (private {3:N0}, mapped {4:N0}, programs {5:N0}), free {6:N0} MB, largest free block {7:N0} MB, {8} allocations" -f
    $ProcessId, (Get-Date -Format 'HH:mm:ss'), ($used / 1MB), ($sum[0x20000] / 1MB), ($sum[0x40000] / 1MB), ($sum[0x1000000] / 1MB), ($free / 1MB), ($largest / 1MB), $allocs.Count))
foreach ($a in @($allocs | Where-Object { $_.Size -ge $MinMB * 1MB } | Sort-Object Size -Descending | Select-Object -First $Top)) {
    $lines.Add(("{0,8:N1} MB  {1:X8}  {2,-8} committed {3,7:N1} MB  {4}" -f ($a.Size / 1MB), $a.Base, $typeName[$a.Type], ($a.Commit / 1MB), $a.Name))
}
$lines.Add('private allocations by size:')
foreach ($g in @($allocs | Where-Object { $_.Type -eq 0x20000 } | Group-Object { [math]::Round($_.Size / 1MB, 1) } | Sort-Object { [double]$_.Name } -Descending)) {
    $lines.Add(("  {0,7} MB x {1,4} = {2,8:N1} MB (committed {3:N1} MB)" -f $g.Name, $g.Count, (($g.Group | Measure-Object Size -Sum).Sum / 1MB), (($g.Group | Measure-Object Commit -Sum).Sum / 1MB)))
}
if ($Out) { Set-Content -LiteralPath $Out -Value $lines -Encoding utf8 }
$lines
