# Co-op laboratory: several hidden instances of the game on one PC, each in its OWN COPY of the game ("mirror",
# coopmirror\<name> in the project folder). Plan: docs\COOP_PLAN.md section 6.1, rules section 9; notes: docs\coop\WP-01a.md.
#
# Why copies: the game takes Data\Savegame, Data\RobinHood.bks, Campaign.bck and the language folder (1045\) from the
# process's WORKING DIRECTORY. An instance is therefore always started with -WorkingDirectory <mirror>, and the DLL ends
# a laboratory instance whose working directory is another folder. The player's game folder is never written to.
#
#   -MakeFixture [-Fixture F1] [-From dir]   a state of the saves -> coopmirror\fixtures\<F>\Savegame (never overwritten)
#   -Setup   [-Names A,B] [-Fixture F1]      build or refresh the mirrors: the game's files by explicit lists, DATA\ without
#                                            Savegame, 1045\, and DATA\Savegame from the fixture. No links of any kind,
#                                            no robocopy /MIR or /PURGE; deletes only files inside coopmirror\, one by one
#   -ResetSaves [-Names ..] [-Fixture F1]    only DATA\Savegame of the mirrors back to the fixture
#   -Deploy  [-Names ..] [-Dll f] [-Ini f]   the laboratory build's winmm.dll (tools\out\coop\build\Release) and the
#                                            instance's settings (tools\testcfg\coop_<name>.ini) into the mirrors - only there
#   -Start   [-Names ..] [-HdRoot] [-NoPresent]   start hidden instances (SHERWOODFIX_TEST=1, SHERWOODFIX_LAB=<name>,
#                                            SHERWOODFIX_INI, __COMPAT_LAYER=RunAsInvoker; -HdRoot: the project's hd\ read
#                                            only; -NoPresent: frames drawn but not presented). REFUSES while any Game.exe
#                                            that is not a laboratory instance runs (the player's game above all)
#   -Stop    [-Names ..]                     end the instances of these mirrors - by process id, never by name
#   -Status                                  what runs, and each instance's "stat"
#   -Smoke   [-Names ..] [-Ticks N] [-Keep] [-NoReset]   saves from the fixture, start, load the fixture's Continue point,
#                                            play N engine ticks (default 500), check, stop (unless -Keep); verdict
#                                            PASS / FAIL / DEFERRED (too slow to tell) and a result file in tools\out\coop\lab
#   -BadCwdTest [-Names A]                   proof of the DLL's guard: start with a wrong working directory (an empty folder
#                                            inside coopmirror\) - the instance must end itself with a log line
# Drive a running instance:  tools\hctl.ps1 -Root coopmirror\A -Cmd "stat"
param(
    [switch]$MakeFixture, [switch]$Setup, [switch]$ResetSaves, [switch]$Deploy, [switch]$Start, [switch]$Stop,
    [switch]$Status, [switch]$Smoke, [switch]$BadCwdTest,
    [string]$Names = 'A,B', [string]$Fixture = 'F1', [string]$From = '', [int]$Ticks = 500,
    [string]$Dll = '', [string]$Ini = '', [switch]$HdRoot, [switch]$NoPresent, [switch]$Keep, [switch]$NoReset,
    [double]$MinTickRate = 15
)

$ErrorActionPreference = 'Stop'
$project    = Split-Path -Parent $PSScriptRoot
$mirrorRoot = Join-Path $project 'coopmirror'
$labOut     = Join-Path $project 'tools\out\coop\lab'
$buildDll   = Join-Path $project 'tools\out\coop\build\Release\winmm.dll'
$gameTitle  = 'Robin Hood - Legend Of Sherwood'
$gameClass  = 'SBDRAW'

# What a mirror is made of - explicit lists (docs\COOP_PLAN.md section 6.1). Not copied: winmm.dll, SherwoodFix.ini / .log
# (the mirror gets its own by -Deploy), hd\, backups\, src\, tools\, docs\, DATA\Savegame (from a fixture).
$rootFiles = @('Game.exe', 'binkw32.dll', 'Fmod.dll', 'ddraw.dll', 'dxcfg.ini', 'SDL.dll', 'msvcm90.dll', 'msvcp90.dll',
               'msvcr90.dll', 'Microsoft.VC90.CRT.manifest', 'Campaign.bck')
$dataDirs  = @('Animations', 'Characters', 'Configuration', 'Interface', 'Levels', 'Musics', 'Sounds', 'Text')
$dataFiles = @('robinhood.bks', 'robinhood.dic', 'SaveGame.exe')
$langDirs  = @('1045\Data')
# the Continue point in Lincoln the probe of 2026-11-19 played (docs\COOP_PROBE.md): the copy of the saves made right
# before its first session (tools\out\harness\coop_explore1_* of 00:25)
$fixtureSources = @{ 'F1' = 'backups\savegame_before_test_2026-11-19_001950' }

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class CoopLabNative {
    delegate bool EnumProc(IntPtr hwnd, IntPtr lp);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr lp);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Ansi)] static extern int GetWindowTextA(IntPtr hwnd, StringBuilder text, int max);
    [DllImport("user32.dll", CharSet = CharSet.Ansi)] static extern int GetClassNameA(IntPtr hwnd, StringBuilder text, int max);
    [DllImport("user32.dll", CharSet = CharSet.Ansi)] public static extern IntPtr FindWindowA(string cls, string title);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr h, uint flags, StringBuilder name, ref uint size);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    // the program's file, also of a process that runs as administrator ("" = Windows will not say)
    public static string ImagePath(uint pid) {
        IntPtr h = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, false, pid);
        if (h == IntPtr.Zero) return "";
        StringBuilder sb = new StringBuilder(1024);
        uint n = 1024;
        string r = QueryFullProcessImageNameW(h, 0, sb, ref n) ? sb.ToString() : "";
        CloseHandle(h);
        return r;
    }
    // every top-level window of the process: "<1 visible / 0 hidden>|<class>|<title>"
    public static List<string> Windows(uint pid) {
        List<string> list = new List<string>();
        EnumWindows(delegate(IntPtr hwnd, IntPtr lp) {
            uint p;
            GetWindowThreadProcessId(hwnd, out p);
            if (p == pid) {
                StringBuilder c = new StringBuilder(128), t = new StringBuilder(256);
                GetClassNameA(hwnd, c, 128);
                GetWindowTextA(hwnd, t, 256);
                list.Add((IsWindowVisible(hwnd) ? "1" : "0") + "|" + c + "|" + t);
            }
            return true;
        }, IntPtr.Zero);
        return list;
    }
}
'@

# ---------------------------------------------------------------- names and paths
function Get-NameList {
    $list = @($Names -split '[,; ]+' | Where-Object { $_ })
    foreach ($n in $list) { if ($n -notmatch '^[A-Za-z0-9_-]{1,16}$') { throw "bad instance name '$n' (letters, digits, _ and - only)" } }
    if ($list.Count -eq 0) { throw 'no instance names' }
    return $list
}
function Get-MirrorDir([string]$name) { return (Join-Path $mirrorRoot $name) }

# Everything this script writes or deletes lies inside coopmirror\ (or tools\out\coop\lab for results).
function Assert-Inside([string]$path) {
    $full = [IO.Path]::GetFullPath($path)
    if (-not $full.StartsWith($mirrorRoot + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: $full is not inside $mirrorRoot" }
    return $full
}
function Test-IsLink([string]$path) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    return ($item -and (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0))
}
# No junction or symbolic link from coopmirror\ down to $path, nor anywhere below it: a copy or a delete through a link
# would land in another folder (the audit measured robocopy /MIR deleting a link's target).
function Assert-NoLinks([string]$path) {
    $full = Assert-Inside $path
    if (Test-IsLink $mirrorRoot) { throw "REFUSED: $mirrorRoot is a link" }
    $walk = $mirrorRoot
    foreach ($part in $full.Substring($mirrorRoot.Length + 1).Split('\')) {
        $walk = Join-Path $walk $part
        if (Test-IsLink $walk) { throw "REFUSED: $walk is a link" }
    }
    if (Test-Path -LiteralPath $full -PathType Container) {
        $links = @(Get-ChildItem -LiteralPath $full -Recurse -Force -Attributes ReparsePoint -ErrorAction SilentlyContinue)
        if ($links.Count -gt 0) { throw "REFUSED: link inside the mirror: $($links[0].FullName)" }
    }
}
# Delete files one by one, by an explicit list, inside coopmirror\ only; never a folder, never a link.
function Remove-Listed([string[]]$files) {
    foreach ($f in $files) {
        $full = Assert-Inside $f
        $item = Get-Item -LiteralPath $full -Force -ErrorAction SilentlyContinue
        if (-not $item) { continue }
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "REFUSED: $full is a link" }
        if ($item.PSIsContainer) { throw "REFUSED: $full is a folder" }
        if ($item.IsReadOnly) { $item.IsReadOnly = $false }
        [IO.File]::Delete($full)
    }
}
# robocopy without any option that deletes: /E (or the named files of one folder), junctions not followed.
function Copy-Listed([string]$src, [string]$dst, [string[]]$files = @()) {
    $dstFull = Assert-Inside $dst
    if (-not (Test-Path -LiteralPath $src -PathType Container)) { throw "missing source folder: $src" }
    $opts = @('/COPY:DAT', '/DCOPY:T', '/R:1', '/W:1', '/XJ', '/NP', '/NFL', '/NDL', '/NJH', '/NJS')
    if ($files.Count -eq 0) { $opts += '/E' }
    $list = @($src, $dstFull) + $files + $opts
    & robocopy.exe @list | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed (exit $LASTEXITCODE): $src -> $dstFull" }
}
function Get-TreeSize([string]$path) {
    if (Test-Path -LiteralPath $path -PathType Leaf) { return (Get-Item -LiteralPath $path).Length }
    $sum = (Get-ChildItem -LiteralPath $path -Recurse -File -Force -ErrorAction SilentlyContinue | Measure-Object Length -Sum).Sum
    if ($sum) { return [long]$sum } else { return [long]0 }
}

# ---------------------------------------------------------------- processes
# Every Game.exe: Id, Path ('' = unknown), Visible (shows a window), Lab (the mirror it runs from, '' = not ours).
function Get-GameProcs {
    $out = @()
    foreach ($p in @(Get-Process -Name Game -ErrorAction SilentlyContinue)) {
        $path = [CoopLabNative]::ImagePath([uint32]$p.Id)
        $wins = @([CoopLabNative]::Windows([uint32]$p.Id))
        $lab = ''
        if ($path -and $path.StartsWith($mirrorRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
            $lab = $path.Substring($mirrorRoot.Length + 1).Split('\')[0]
        }
        $out += [pscustomobject]@{ Id = $p.Id; Path = $path; Visible = [bool](@($wins | Where-Object { $_ -like '1|*' }).Count); Lab = $lab; Windows = $wins }
    }
    return $out
}
# The rule before every start (docs\COOP_PLAN.md section 9.1): nothing while a Game.exe that is not a laboratory instance runs.
function Get-ForeignGame {
    $foreign = @(Get-GameProcs | Where-Object { -not $_.Lab })
    if ($foreign.Count -eq 0) { return '' }
    $f = $foreign[0]
    if ($f.Visible) { return "the player's Game.exe runs with a visible window (PID $($f.Id)) - the laboratory starts nothing" }
    return "a Game.exe that is not a laboratory instance runs (PID $($f.Id), hidden, $($f.Path)) - end that test first"
}
function Get-InstanceProcs([string]$name) {
    $exe = Join-Path (Get-MirrorDir $name) 'Game.exe'
    return @(Get-GameProcs | Where-Object { $_.Path -and ($_.Path -ieq $exe) })
}

# ---------------------------------------------------------------- command channel of one instance (as tools\hctl.ps1)
function Send-Lab([string]$name, [string]$c, [int]$timeoutMs = 15000) {
    $dir = Assert-Inside (Join-Path (Get-MirrorDir $name) 'tools\out\harness')
    New-Item -ItemType Directory -Force $dir | Out-Null
    $cmdFile = Join-Path $dir 'cmd.txt'; $ackFile = Join-Path $dir 'ack.txt'; $seqFile = Join-Path $dir 'seq.txt'
    $seq = 1
    if (Test-Path -LiteralPath $seqFile) { $seq = [int](Get-Content -LiteralPath $seqFile | Select-Object -First 1) + 1 }
    Set-Content -LiteralPath $seqFile -Value $seq -Encoding ascii
    $fs = [IO.File]::Open($cmdFile, 'Append', 'Write', 'ReadWrite')
    $bytes = [Text.Encoding]::ASCII.GetBytes("$seq $c`n")
    $fs.Write($bytes, 0, $bytes.Length)
    $fs.Close()
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
        if (Test-Path -LiteralPath $ackFile) {
            $fsr = [IO.File]::Open($ackFile, 'Open', 'Read', 'ReadWrite')
            $sr = New-Object IO.StreamReader($fsr)
            $text = $sr.ReadToEnd()
            $sr.Close()
            $hit = $text -split "`n" | Where-Object { $_ -match "^$seq " } | Select-Object -Last 1
            if ($hit) { return $hit.Trim().Substring("$seq ".Length) }
        }
        Start-Sleep -Milliseconds 30
    }
    return "err no answer in $timeoutMs ms"
}
function Get-Field([string]$stat, [string]$key) {
    if ($stat -match "(?:^| )$key=(\S+)") { return $matches[1] }
    return ''
}
function Get-Tick([string]$name) {
    $t = Get-Field (Send-Lab $name 'stat' 5000) 'tick'
    if ($t -match '^\d+$') { return [int]$t }
    return -1
}
function Read-MirrorLog([string]$name) {
    $log = Join-Path (Get-MirrorDir $name) 'SherwoodFix.log'
    if (-not (Test-Path -LiteralPath $log)) { return @() }
    $fs = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    $sr = New-Object IO.StreamReader($fs)
    $text = $sr.ReadToEnd()
    $sr.Close()
    return @($text -split "`r?`n")
}

# ---------------------------------------------------------------- fixtures and saves
function New-Fixture([string]$fixture, [string]$source) {
    if ($fixture -notmatch '^[A-Za-z0-9_-]{1,16}$') { throw "bad fixture name '$fixture'" }
    if (-not $source) { $source = $fixtureSources[$fixture] }
    if (-not $source) { throw "fixture ${fixture}: no known source - give -From <folder with Profiles and Profile_00x>" }
    $src = if ([IO.Path]::IsPathRooted($source)) { $source } else { Join-Path $project $source }
    if (-not (Test-Path -LiteralPath (Join-Path $src 'Profiles'))) { throw "fixture ${fixture}: no Profiles file in $src" }
    $fx = Assert-Inside (Join-Path $mirrorRoot "fixtures\$fixture")
    if (Test-Path -LiteralPath $fx) { throw "fixture $fixture exists already ($fx) - a fixture is never overwritten" }
    $dst = Join-Path $fx 'Savegame'
    New-Item -ItemType Directory -Force $dst | Out-Null
    Assert-NoLinks $fx
    $srcFull = (Resolve-Path -LiteralPath $src).Path.TrimEnd('\')
    $lines = @("fixture $fixture", "source: $srcFull", "made: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')", '')
    foreach ($f in @(Get-ChildItem -LiteralPath $srcFull -Recurse -File -Force | Sort-Object FullName)) {
        $rel = $f.FullName.Substring($srcFull.Length + 1)
        $to = Assert-Inside (Join-Path $dst $rel)
        New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $to
        $lines += ('{0}  {1,9}  {2:yyyy-MM-dd HH:mm:ss}  {3}' -f (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash, $f.Length, $f.LastWriteTime, $rel)
    }
    Set-Content -LiteralPath (Join-Path $fx 'fixture.txt') -Value $lines -Encoding ascii
    Write-Output "fixture ${fixture}: $($lines.Count - 4) files from $srcFull -> $dst"
}
function Reset-Saves([string]$name, [string]$fixture) {
    $src = Join-Path $mirrorRoot "fixtures\$fixture\Savegame"
    if (-not (Test-Path -LiteralPath (Join-Path $src 'Profiles'))) { throw "no fixture $fixture ($src) - run -MakeFixture" }
    if (@(Get-InstanceProcs $name).Count -gt 0) { throw "instance $name is running - stop it before its saves are replaced" }
    $dst = Assert-Inside (Join-Path (Get-MirrorDir $name) 'DATA\Savegame')
    New-Item -ItemType Directory -Force $dst | Out-Null
    Assert-NoLinks $dst
    Remove-Listed @(Get-ChildItem -LiteralPath $dst -Recurse -File -Force | ForEach-Object { $_.FullName })
    foreach ($d in @(Get-ChildItem -LiteralPath $dst -Recurse -Directory -Force | Sort-Object { $_.FullName.Length } -Descending)) {
        [IO.Directory]::Delete((Assert-Inside $d.FullName), $false)     # empty folders only
    }
    $n = 0
    foreach ($f in @(Get-ChildItem -LiteralPath $src -Recurse -File -Force)) {
        $to = Assert-Inside (Join-Path $dst $f.FullName.Substring($src.Length + 1))
        New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $to
        $n++
    }
    # the game's Campaign.bck belongs to the state too: written anew when a mission starts, read when a game is saved
    return "saves of $name = fixture $fixture ($n files)"
}

# ---------------------------------------------------------------- setup, deploy
function Invoke-Setup {
    $busy = Get-ForeignGame
    if ($busy) { throw "not now: $busy (the sprite bank is open exclusively while a game runs)" }
    foreach ($f in $rootFiles) { if (-not (Test-Path -LiteralPath (Join-Path $project $f) -PathType Leaf)) { throw "missing game file: $f" } }
    foreach ($d in $dataDirs)  { if (-not (Test-Path -LiteralPath (Join-Path $project "DATA\$d") -PathType Container)) { throw "missing folder: DATA\$d" } }
    foreach ($f in $dataFiles) { if (-not (Test-Path -LiteralPath (Join-Path $project "DATA\$f") -PathType Leaf)) { throw "missing file: DATA\$f" } }
    foreach ($d in $langDirs)  { if (-not (Test-Path -LiteralPath (Join-Path $project $d) -PathType Container)) { throw "missing folder: $d" } }
    $known = $dataDirs + $dataFiles + @('Savegame')
    foreach ($e in @(Get-ChildItem -LiteralPath (Join-Path $project 'DATA') -Force)) {
        if ($known -notcontains $e.Name) { Write-Output "note: DATA\$($e.Name) is not on the list - not copied" }
    }

    New-Item -ItemType Directory -Force $mirrorRoot | Out-Null
    if (Test-IsLink $mirrorRoot) { throw "REFUSED: $mirrorRoot is a link" }
    if (-not (Test-Path -LiteralPath (Join-Path $mirrorRoot "fixtures\$Fixture\Savegame\Profiles"))) { New-Fixture $Fixture $From }

    # free space: what one mirror takes, for every mirror that does not exist yet, and 2 GB to spare
    $one = [long]0
    foreach ($f in $rootFiles) { $one += Get-TreeSize (Join-Path $project $f) }
    foreach ($d in $dataDirs)  { $one += Get-TreeSize (Join-Path $project "DATA\$d") }
    foreach ($f in $dataFiles) { $one += Get-TreeSize (Join-Path $project "DATA\$f") }
    foreach ($d in $langDirs)  { $one += Get-TreeSize (Join-Path $project $d) }
    $names = @(Get-NameList)
    $new = @($names | Where-Object { -not (Test-Path -LiteralPath (Join-Path (Get-MirrorDir $_) 'DATA\robinhood.bks')) }).Count
    $free = (Get-PSDrive -Name $mirrorRoot.Substring(0, 1)).Free
    $need = $one * $new + 2GB
    Write-Output ("one mirror: {0:N0} MB; new mirrors: {1}; needed with reserve: {2:N0} MB; free on {3}: {4:N0} MB" -f ($one / 1MB), $new, ($need / 1MB), $mirrorRoot.Substring(0, 2), ($free / 1MB))
    if ($free -lt $need) { throw 'not enough free space for the mirrors' }

    foreach ($name in $names) {
        if (@(Get-InstanceProcs $name).Count -gt 0) { throw "instance $name is running - stop it first" }
        $dir = Get-MirrorDir $name
        New-Item -ItemType Directory -Force $dir | Out-Null
        Assert-NoLinks $dir
        Copy-Listed $project $dir $rootFiles
        foreach ($d in $dataDirs) { Copy-Listed (Join-Path $project "DATA\$d") (Join-Path $dir "DATA\$d") }
        Copy-Listed (Join-Path $project 'DATA') (Join-Path $dir 'DATA') $dataFiles
        foreach ($d in $langDirs) { Copy-Listed (Join-Path $project $d) (Join-Path $dir $d) }
        Assert-NoLinks $dir
        Write-Output (Reset-Saves $name $Fixture)
        $count = @(Get-ChildItem -LiteralPath $dir -Recurse -File -Force).Count
        Write-Output ("mirror {0}: {1} files, {2:N0} MB in {3}" -f $name, $count, ((Get-TreeSize $dir) / 1MB), $dir)
    }
}

function Invoke-Deploy {
    $dllSrc = if ($Dll) { if ([IO.Path]::IsPathRooted($Dll)) { $Dll } else { Join-Path $project $Dll } } else { $buildDll }
    if (-not (Test-Path -LiteralPath $dllSrc -PathType Leaf)) { throw "no built DLL: $dllSrc (cmake --build tools\out\coop\build --config Release)" }
    $dllFull = (Resolve-Path -LiteralPath $dllSrc).Path
    # only a laboratory build goes into a mirror; the player's winmm.dll and src\build are not this script's business
    if (-not $dllFull.StartsWith((Join-Path $project 'tools\out\coop') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: the DLL must come from tools\out\coop\ ($dllFull)" }
    foreach ($name in @(Get-NameList)) {
        $dir = Get-MirrorDir $name
        if (-not (Test-Path -LiteralPath (Join-Path $dir 'Game.exe'))) { throw "no mirror $name - run -Setup" }
        if (@(Get-InstanceProcs $name).Count -gt 0) { throw "instance $name is running - stop it before a deploy" }
        Assert-NoLinks $dir
        $iniSrc = if ($Ini) { if ([IO.Path]::IsPathRooted($Ini)) { $Ini } else { Join-Path $project $Ini } } else { Join-Path $project "tools\testcfg\coop_$name.ini" }
        if (-not (Test-Path -LiteralPath $iniSrc -PathType Leaf)) { throw "no settings file for ${name}: $iniSrc" }
        Copy-Item -LiteralPath $dllFull -Destination (Assert-Inside (Join-Path $dir 'winmm.dll')) -Force
        Copy-Item -LiteralPath $iniSrc -Destination (Assert-Inside (Join-Path $dir 'SherwoodFix.ini')) -Force
        Write-Output ("deployed to {0}: winmm.dll {1} bytes sha256 {2}; settings {3}" -f $name, (Get-Item -LiteralPath $dllFull).Length,
                      (Get-FileHash -LiteralPath (Join-Path $dir 'winmm.dll') -Algorithm SHA256).Hash.Substring(0, 16), (Split-Path -Leaf $iniSrc))
    }
}

# ---------------------------------------------------------------- start, stop
function Start-Instance([string]$name, [string]$workDir = '') {
    $busy = Get-ForeignGame
    if ($busy) { throw "not started: $busy" }
    $dir = Get-MirrorDir $name
    foreach ($need in @('Game.exe', 'winmm.dll', 'SherwoodFix.ini', 'DATA\robinhood.bks', 'DATA\Savegame\Profiles', '1045\Data')) {
        if (-not (Test-Path -LiteralPath (Join-Path $dir $need))) { throw "mirror $name is incomplete: no $need (run -Setup / -Deploy)" }
    }
    if (@(Get-InstanceProcs $name).Count -gt 0) { throw "instance $name is already running" }
    Assert-NoLinks $dir
    $cwd = if ($workDir) { $workDir } else { $dir }
    # the log of the previous run is kept once; commands and answers of the previous run are not this run's
    $log = Join-Path $dir 'SherwoodFix.log'
    if (Test-Path -LiteralPath $log) { Copy-Item -LiteralPath $log -Destination (Assert-Inside (Join-Path $dir 'SherwoodFix.prev.log')) -Force }
    Remove-Listed @('cmd.txt', 'ack.txt', 'seq.txt' | ForEach-Object { Join-Path $dir "tools\out\harness\$_" })

    $vars = @{
        '__COMPAT_LAYER'            = 'RunAsInvoker DWM8And16BitMitigation 8And16BitAggregateBlts HighDpiAware'
        'SHERWOODFIX_TEST'          = '1'
        'SHERWOODFIX_LAB'           = $name
        'SHERWOODFIX_INI'           = (Join-Path $dir 'SherwoodFix.ini')
        'SHERWOODFIX_NO_FOREGROUND' = '1'
        'SHERWOODFIX_HDROOT'        = $(if ($HdRoot) { Join-Path $project 'hd' } else { $null })
        'SHERWOODFIX_NOPRESENT'     = $(if ($NoPresent) { '1' } else { $null })
        'SHERWOODFIX_QUIET'         = $null
        'SHERWOODFIX_IGNORE_LEFTOVER' = $null
    }
    $saved = @{}
    try {
        foreach ($k in @($vars.Keys)) {
            $saved[$k] = [Environment]::GetEnvironmentVariable($k, 'Process')
            [Environment]::SetEnvironmentVariable($k, $vars[$k], 'Process')
        }
        $p = Start-Process -FilePath (Join-Path $dir 'Game.exe') -WorkingDirectory $cwd -PassThru
        $null = $p.Handle       # keeps the exit code readable after the process has ended
    } finally {
        foreach ($k in @($saved.Keys)) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') }
    }
    Set-Content -LiteralPath (Assert-Inside (Join-Path $dir 'lab.pid')) -Value $p.Id -Encoding ascii
    return $p
}

# By process id only: the processes whose program file is this mirror's Game.exe.
function Stop-Instance([string]$name) {
    $dir = Get-MirrorDir $name
    $procs = @(Get-InstanceProcs $name)
    if ($procs.Count -eq 0) {
        Remove-Listed @(Join-Path $dir 'lab.pid')
        return "${name}: not running"
    }
    [void](Send-Lab $name 'quit' 2500)
    $how = 'quit'
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt 8000 -and (@(Get-InstanceProcs $name).Count -gt 0)) { Start-Sleep -Milliseconds 300 }
    foreach ($p in @(Get-InstanceProcs $name)) {
        $how = 'ended by process id'
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    }
    Start-Sleep -Milliseconds 500
    $left = @(Get-InstanceProcs $name)
    Remove-Listed @(Join-Path $dir 'lab.pid')
    if ($left.Count -gt 0) { return "${name}: STILL RUNNING (PID $($left[0].Id))" }
    return "${name}: stopped ($how; PID $(($procs | ForEach-Object { $_.Id }) -join ', '))"
}

# ---------------------------------------------------------------- smoke
# From a fresh start to the running mission of the fixture's Continue point. Returns '' or what went wrong.
function Enter-Mission([string]$name) {
    $st = ''
    foreach ($i in 1..60) { Start-Sleep -Milliseconds 500; $st = Send-Lab $name 'stat' 3000; if ($st -match '^ok') { break } }
    if ($st -notmatch '^ok') { return "no answer from the game ($st)" }
    if ((Get-Field $st 'lab') -ne $name) { return "this winmm.dll is not a laboratory build (no lab=$name in stat)" }
    if ($st -notmatch 'desktopBlocked=') { return 'the pointer is not isolated (no desktopBlocked= in stat)' }
    # The start: a moment at the game's resolution, then the slide show and the intro video (both 640x480), then the
    # main menu. One Esc per slide show / video, only while one is on; the menu is reached when the frame has left
    # 640x480 AFTER having been there (a first run of this script took the moment before the videos for the menu and
    # clicked into the slide show). No video within 20 s: the menu is taken as reached.
    $sawVideo = $false; $calm = 0
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt 120) {
        $st = Send-Lab $name 'stat' 5000
        if ($st -match 'internal=640x480') {
            $sawVideo = $true; $calm = 0
            [void](Send-Lab $name 'key 0x01')
            Start-Sleep -Milliseconds 1300
            continue
        }
        if ($sawVideo -or $sw.Elapsed.TotalSeconds -gt 20) { $calm++; if ($calm -ge 3) { break } }
        Start-Sleep -Milliseconds 600
    }
    $st = Send-Lab $name 'stat' 5000
    if ($st -notmatch 'internal=(\d+)x(\d+)' -or $st -match 'internal=640x480') { return "the main menu was not reached: $st" }
    $w = [int]$matches[1]; $h = [int]$matches[2]
    # main menu (art centred on the frame): "Graj!" is 234 px right of and 27 px above the centre
    $mv = Send-Lab $name ("moveto {0} {1}" -f ([int]($w / 2) + 234), ([int]($h / 2) - 27))
    if ($mv -notmatch '^ok') { return "the pointer did not reach 'Graj!': $mv" }
    [void](Send-Lab $name 'click')
    $ok = $false
    foreach ($i in 1..80) { Start-Sleep -Milliseconds 500; $st = Send-Lab $name 'stat' 5000; if ($st -match 'engine=1 map=[1-9]') { $ok = $true; break } }
    if (-not $ok) { return "the mission did not load ($st)" }
    Start-Sleep -Seconds 2
    # a Continue point opens with the pause menu: "Kontynuuj" is 236 px right of and 14 px below the centre
    # (the engine's tick counter stands while that menu is up). One click, then up to 15 s for the first tick: in the
    # player's HD settings the first frames after a load take long, and a second click would land in the world.
    $t1 = Get-Tick $name; Start-Sleep -Milliseconds 1500; $t2 = Get-Tick $name
    if ($t2 -gt $t1) { return '' }
    foreach ($attempt in 1..2) {
        $mv = Send-Lab $name ("moveto {0} {1}" -f ([int]($w / 2) + 236), ([int]($h / 2) + 14))
        if ($mv -notmatch '^ok') { Start-Sleep -Seconds 2; continue }
        [void](Send-Lab $name 'click')
        foreach ($i in 1..30) { Start-Sleep -Milliseconds 500; $t2 = Get-Tick $name; if ($t2 -gt $t1) { return '' } }
    }
    return "the engine does not tick after 'Kontynuuj' (tick $t2)"
}

function Invoke-Smoke {
    $names = @(Get-NameList)
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $resultFile = Join-Path $labOut "smoke_$stamp.txt"
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab smoke ${stamp}: instances $($names -join ', '), fixture $Fixture, $Ticks ticks")
    $state = @{}
    $started = @()
    try {
        foreach ($name in $names) {
            if (-not $NoReset) { $report.Add((Reset-Saves $name $Fixture)) }
        }
        foreach ($name in $names) {
            $p = Start-Instance $name
            $started += $name
            $state[$name] = @{ Pid = $p.Id; Fail = @(); Tick0 = -1; Tick = -1; T0 = $null; Seconds = 0.0; Done = $false }
            $report.Add("started $name PID=$($p.Id)")
        }
        foreach ($name in $names) {
            $err = Enter-Mission $name
            $s = $state[$name]
            if ($err) { $s.Fail += $err; $s.Done = $true; continue }
            $s.Tick0 = Get-Tick $name
            $s.Tick = $s.Tick0
            $s.T0 = [Diagnostics.Stopwatch]::StartNew()
            $report.Add("$name in the mission at tick $($s.Tick0): $(Send-Lab $name 'stat' 5000)")
        }
        # play: the mission runs by itself (guards, animals, sounds); the camera is moved now and then (arrow keys:
        # the same in every resolution)
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        $limitSec = [int]($Ticks / 25.0 * 3 + 90)
        $round = 0
        $keys = @('0xCD', '0xD0', '0xCB', '0xC8')
        while ($true) {
            $open = @($names | Where-Object { -not $state[$_].Done })
            if ($open.Count -eq 0) { break }
            Start-Sleep -Seconds 2
            $round++
            foreach ($name in $open) {
                $s = $state[$name]
                if (-not (Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)) { $s.Fail += "the process ended at tick $($s.Tick)"; $s.Done = $true; continue }
                if (($round % 5) -eq 0) { [void](Send-Lab $name ("key {0} 300" -f $keys[([int]($round / 5)) % 4]) 5000) }
                $t = Get-Tick $name
                if ($t -ge 0) { $s.Tick = $t; $s.Seconds = $s.T0.Elapsed.TotalSeconds }
                if ($s.Tick - $s.Tick0 -ge $Ticks) { $s.Done = $true }
            }
            if ($deadline.Elapsed.TotalSeconds -gt $limitSec) { break }
        }

        # checks, while the instances still run
        $titleHit = [CoopLabNative]::FindWindowA($gameClass, $gameTitle)
        $report.Add("FindWindowA(`"$gameClass`", `"$gameTitle`") = $titleHit (0 = the player's game can start, a second instance too)")
        foreach ($name in $names) {
            $s = $state[$name]
            $played = $s.Tick - $s.Tick0
            $rate = if ($s.Seconds -gt 0) { $played / $s.Seconds } else { 0 }
            $s.Rate = $rate
            if ($s.Tick0 -ge 0 -and $played -lt $Ticks) {
                if ($rate -lt $MinTickRate -and (Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)) { $s.Slow = $true }
                $s.Fail += "only $played of $Ticks ticks in $([int]$s.Seconds) s"
            }
            $alive = [bool](Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)
            if ($alive) {
                $st = Send-Lab $name 'stat' 5000
                $report.Add("$name stat: $st")
                if ((Get-Field $st 'fileOutside') -ne '0') { $s.Fail += "files opened outside the mirror: fileOutside=$(Get-Field $st 'fileOutside')" }
                if ((Get-Field $st 'eventsNamed') -ne '0') { $s.Fail += "named events: eventsNamed=$(Get-Field $st 'eventsNamed')" }
                if ([int]('0' + (Get-Field $st 'eventsUnnamed')) -lt 3) { $s.Fail += "fewer than three unnamed events: eventsUnnamed=$(Get-Field $st 'eventsUnnamed')" }
                $own = [CoopLabNative]::FindWindowA($gameClass, "$gameTitle [lab $name]")
                $report.Add("$name window `"$gameTitle [lab $name]`": $own; windows of PID $($s.Pid): $(([CoopLabNative]::Windows([uint32]$s.Pid)) -join ' ; ')")
                if ($own -eq [IntPtr]::Zero) { $s.Fail += 'its own window title was not found' }
                $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId $s.Pid -Seconds 3 | Out-String).Trim()
                $report.Add("$name audio: $audio")
                if ($audio -notmatch 'no audio session') { $s.Fail += "audio: $audio" }
            }
            if ($titleHit -ne [IntPtr]::Zero) { $s.Fail += 'a window with the game''s own title exists' }
            $log = @(Read-MirrorLog $name)
            foreach ($pattern in @('File open FAILED', 'EXCEPTION ', 'LAB path OUTSIDE', '\[ERROR\]')) {
                $hits = @($log | Where-Object { $_ -match $pattern })
                if ($hits.Count -gt 0) { $s.Fail += "log: $($hits.Count) x '$pattern' (first: $($hits[0]))" }
            }
            $report.Add("$name log: $($log.Count) lines; LAB path lines: $(@($log | Where-Object { $_ -match 'LAB path' }).Count)")
            foreach ($l in @($log | Where-Object { $_ -match 'LAB |CreateEventA|window title|Perf\(5s\)' } | Select-Object -First 400)) { $report.Add("  $name| $l") }
            Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $name) 'SherwoodFix.log') -Destination (Join-Path $labOut "smoke_${stamp}_$name.log") -Force -ErrorAction SilentlyContinue
        }
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        foreach ($name in $names) { if (-not $state.ContainsKey($name)) { $state[$name] = @{ Pid = 0; Fail = @(); Tick0 = -1; Tick = -1; Seconds = 0.0; Rate = 0 } }; $state[$name].Fail += "script error: $($_.Exception.Message)" }
    } finally {
        if (-not $Keep) { foreach ($name in $started) { $report.Add((Stop-Instance $name)) } }
    }

    $verdict = 'PASS'
    foreach ($name in $names) {
        $s = $state[$name]
        $line = "SMOKE {0}: {1} - {2} ticks in {3:F0} s ({4:F1} ticks/s)" -f $name, $(if ($s.Fail.Count) { 'FAIL' } else { 'PASS' }), ($s.Tick - $s.Tick0), $s.Seconds, $s.Rate
        if ($s.Fail.Count) { $line += ': ' + ($s.Fail -join '; ') }
        $report.Add($line)
        Write-Output $line
        if ($s.Fail.Count) {
            # too slow to play the ticks in time, and nothing else wrong: no verdict on the build
            $onlySlow = $s.Slow -and (@($s.Fail | Where-Object { $_ -notmatch '^only \d+ of' }).Count -eq 0)
            if ($onlySlow -and $verdict -ne 'FAIL') { $verdict = 'DEFERRED' } else { $verdict = 'FAIL' }
        }
    }
    $report.Add("VERDICT: $verdict")
    Set-Content -LiteralPath $resultFile -Value $report -Encoding utf8
    Write-Output "VERDICT: $verdict   ($resultFile)"
}

# ---------------------------------------------------------------- main
try {
    if ($MakeFixture) { New-Item -ItemType Directory -Force $mirrorRoot | Out-Null; New-Fixture $Fixture $From }
    if ($Setup)       { Invoke-Setup }
    if ($ResetSaves)  { foreach ($n in @(Get-NameList)) { Write-Output (Reset-Saves $n $Fixture) } }
    if ($Deploy)      { Invoke-Deploy }
    if ($Start) {
        foreach ($n in @(Get-NameList)) {
            $p = Start-Instance $n
            Write-Output "started $n PID=$($p.Id) in $(Get-MirrorDir $n)"
        }
    }
    if ($BadCwdTest) {
        # the wrong working directory is an empty folder inside coopmirror\ - never the player's folder
        $n = @(Get-NameList)[0]
        $bad = Assert-Inside (Join-Path $mirrorRoot '_wrong_cwd')
        New-Item -ItemType Directory -Force $bad | Out-Null
        $p = Start-Instance $n $bad
        $gone = $p.WaitForExit(15000)
        $code = if ($gone) { $p.ExitCode } else { 'still running' }
        if (-not $gone) { Write-Output (Stop-Instance $n) } else { Remove-Listed @(Join-Path (Get-MirrorDir $n) 'lab.pid') }
        $line = @(Read-MirrorLog $n | Where-Object { $_ -match 'working directory' }) | Select-Object -Last 1
        $left = @(Get-ChildItem -LiteralPath $bad -Force).Count
        Write-Output "BadCwdTest ${n}: working directory $bad; ended by itself: $gone; exit code: $code; files left in that folder: $left"
        Write-Output "  log: $line"
        Write-Output $(if ($gone -and $code -eq 4 -and $line -match 'NOT the folder of Game.exe') { 'BadCwdTest: PASS' } else { 'BadCwdTest: FAIL' })
    }
    if ($Smoke)  { Invoke-Smoke }
    if ($Stop)   { foreach ($n in @(Get-NameList)) { Write-Output (Stop-Instance $n) } }
    if ($Status) {
        $all = @(Get-GameProcs)
        if ($all.Count -eq 0) { Write-Output 'no Game.exe runs' }
        foreach ($g in $all) {
            Write-Output ("PID {0}  {1}  visible window: {2}  {3}" -f $g.Id, $(if ($g.Lab) { "laboratory $($g.Lab)" } else { 'NOT a laboratory instance' }), $g.Visible, $g.Path)
            if ($g.Lab) { Write-Output ("    {0}" -f (Send-Lab $g.Lab 'stat' 3000)) }
        }
        Write-Output ("FindWindowA(`"$gameClass`", `"$gameTitle`") = {0}" -f [CoopLabNative]::FindWindowA($gameClass, $gameTitle))
    }
} catch {
    Write-Output "coop_lab: $($_.Exception.Message)"
    exit 1
}
