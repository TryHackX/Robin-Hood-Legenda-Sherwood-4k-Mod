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
#            [-Coop 0|1] [-CoopAddr a] [-CoopPort n] [-SaveRoot dir] [-TickMs n]   co-op of a SHERWOODFIX_COOP build
#                                            (docs\COOP_PLAN.md appendix C, WP-00): SHERWOODFIX_COOP (overrides [Coop]
#                                            Enabled of the mirror's INI), _COOP_ADDR, _COOP_PORT, SHERWOODFIX_SAVEROOT,
#                                            SHERWOODFIX_TICKMS (a tick every n ms; only with co-op on). Not given = not
#                                            set for the instance. Every mode that starts instances (-Smoke, -Run ...) passes them
#   -Stop    [-Names ..]                     end the instances of these mirrors - by process id, never by name
#   -Status                                  what runs, and each instance's "stat"
#   -Smoke   [-Names ..] [-Ticks N] [-Keep] [-NoReset]   saves from the fixture, start, load the fixture's Continue point,
#                                            play N engine ticks (default 500), check, stop (unless -Keep); verdict
#                                            PASS / FAIL / DEFERRED (too slow to tell) and a result file in tools\out\coop\lab
#   -MemSoak -Names M [-Fixture F2] [-Minutes 30] [-Entries 0,1,2,3,4] [-HdRoot] [-Keep] [-NoReset]   the 2 GB address
#                                            space (docs\MEMORY_2GB.md): one instance plays rounds of camera, zoom and lupa,
#                                            each with a level change through the load screen (its entries -Entries in turn);
#                                            the DLL's "Memory (...)" lines -> tools\out\coop\mem2gb
#   -BadCwdTest [-Names A]                   proof of the DLL's guard: start with a wrong working directory (an empty folder
#                                            inside coopmirror\) - the instance must end itself with a log line
#
# Second part (docs\coop\WP-01b.md):
#   -MakeFixture -Fixture F2 -From coopmirror\A\DATA\Savegame [-CampaignFrom coopmirror\A\Campaign.bck] [-Note "text"]
#                                            a fixture from a state made in a mirror; only Profiles and Profile_NNN\ are
#                                            taken; Campaign.bck (the game rewrites it at every load) is kept beside them
#                                            and put back by -ResetSaves
#   -AddCampaign -Fixture F1 -CampaignFrom coopmirror\A\Campaign.bck [-Note "text"]
#                                            an existing fixture without Campaign.bck gets one (from a mirror only)
#   -Run -Names A [-Busy B] [-Fixture F1] [-Scenario name] [-Mode rec|play|none] -Session s [-Tag play] [-Ticks N]
#        [-RecFrom A] [-Camera "x y"] [-Isolate 64] [-DumpEvery 50] [-Keep] [-NoReset]
#                                            one run of the probe (src\coop_probe.h) in the instances -Names: saves from
#                                            the fixture, start, arm "coop rec|play" in the main menu, load the Continue
#                                            point, measure the tempo, play the scenario tools\coop_scn\<name>.scn, wait
#                                            for N session ticks, stop. -Busy: instances that only play the mission
#                                            meanwhile. -RecFrom: replay the recording made in that instance. Hash files:
#                                            coopmirror\<n>\tools\out\harness\coop_<s>_<tag>_hash.txt (+ _run.txt)
#   -Verdict -Session s [-Names A,B] [-Tags rec,play] [-MinTicks 1500] [-Fields all,humans,..] [-Strict]
#                                            per-tick comparison of two runs through tools\coop_compare.py: one name =
#                                            both runs in that instance's folder, two names = two folders; one tag = the
#                                            same in both. Last line: PASS | FAIL tick N | FAIL only K of N ticks |
#                                            DEFERRED (too few ticks AND the tempo was below -MinTickRate). A tick whose
#                                            state hash differs ONLY by the drawn-frame selection fade (proven by the
#                                            element dumps of that tick in both runs: -DumpEvery 1) counts as equal and
#                                            is named in the verdict ("PASS (K ticks differ only in ...)"); -Strict: not
#   -Tempo [-Names A,B] [-Seconds 20]        ticks per second of each instance alone and of all together; OK | SLOW
#   -Mutual -Session s [-Names A,B] [-Scenario name] [-Ticks 1600]
#                                            A0.3: record in the first instance alone, replay it alone (control), replay
#                                            it while the second plays the mission; three verdicts (rec-solo, rec-busy,
#                                            solo-busy), element dumps every tick unless -DumpEvery is given
#   -PriorityTest [-Names A,B]               A0.3: a stand-in "player's Game.exe" (a window outside the screen) started
#                                            AFTER the instances must end each of them within 5 s (exit code 5)
#   -UserFiles -Out file [-Against file]     SHA-256 of the player's DATA\Savegame, DATA\Configuration, Campaign.bck,
#                                            SherwoodFix.ini / .log and winmm.dll (read only) -> file; -Against: compare
#
# Co-op module (WP-10a, docs\coop\WP-10a.md): with -Coop 1 the probe is not installed, so
#   -Run ... -Coop 1                         arms "co rec <s>" / "co play <s> <tag>" (coop_test) instead of the probe;
#        [-Camera local]                     the replay keeps its own camera (default: the recording's, per tick);
#                                            files coop_<s>_cmds.txt (+ coop_<s>_rec_exec.txt) and coop_<s>_<tag>_exec.txt;
#                                            -RecFrom copies the first two; the scenario's camto / wclick / hclick / hero
#                                            use "co cam" / "co wclick" / "co hero" (strokes keep the harness's mouse)
#   -Verdict -Coop 1 -Session s -Names A[,B] -Tags rec,play
#                                            the two execution logs line by line over the ticks both played: X lines (the
#                                            commands executed) decide PASS / FAIL, R (results) and N (trials) reported
# Two instances in lockstep over the network (WP-21b, docs\coop\WP-21b.md): the first name is the HOST, the second the CLIENT
#   -Pair -Names A,B -Session s -Tag t [-RecFrom A] [-SessionB s2] [-Fixture F1] [-LoadSlot Continue] [-Ticks 2000]
#         [-CoopPort 28100] [-Password p] [-BadPassword] [-Stalls "T:NAME:MS,..."] [-KillClient] [-HostEnv "K=V;.."] [-ClientEnv "K=V;.."]
#                                            both start with co-op on (SHERWOODFIX_COOP_ROLE / _PORT / _PASSWORD, the client
#                                            _ADDR=127.0.0.1); in the main menu the host arms "co play s t" (its replay feeds
#                                            the lockstep), the client "co rec s2" (default "s-c": its hash files, no input);
#                                            "co host"; -BadPassword: first "co join badpass" (must be refused), then "co join";
#                                            both "co load <slot> hold", then "co go" - the epoch begins with SYNC_READY /
#                                            SYNC_GO (H0 core + camera); -Stalls: "co stall MS" in NAME at its session tick T;
#                                            -KillClient: at the end the client's process is ended by its id and the host
#                                            must live on. Network on 127.0.0.1 only. Report: tools\out\coop\lab\pair_*.txt
#   -Verdict -Session s -SessionB s2 -Names A,B -Tags t,rec [-Fields all,humans,holdrand,logic,n,ctr,light] -Strict
#                                            run B of another session name; with both runs' coop_<s>_<tag>_deep.txt (the full
#                                            hash every tick, SHERWOODFIX_COOP_DEEPEVERY=1) also the core of it, tick by tick
# WP-21c (docs\coop\WP-21c.md):
#   -Pair ... [-Actions "T:NAME:co command|T:NAME:co command"]   any "co ..." command in NAME at its session tick T (co lag,
#                                            co freeze, co ls delay, co stall ...); the report counts the gate's waits of every
#                                            tick from both runs' coop_<s>_<tag>_ls.txt (w > 40 ms, outside the stalls and freezes)
#   -Pair ... [-Attack all|case,case] [-AttackAt T]   the host with SHERWOODFIX_COOP_MAXPLAYERS=3; at the host's session tick T
#                                            tools\out\coop\ut_net\Release\coop_attack.exe joins as a third player with the
#                                            host's HELLO and sends every case (A2.5) - each must be dropped with its reason,
#                                            while host and client play on; report tools\out\coop\lab\attack_<stamp>.txt
#   -Pair ... [-CorruptClient "ev CAT CODE PARAM ARG"]   after the run the client puts one unchecked event into its next
#                                            frame (co corrupt): the host must drop it and live on
#   -Handshake -Names A,B [-Cases base,laa,code,dataSize,dataContent,band]   the host listens, the client joins from the main
#                                            menu with one difference each: its Game.exe's LARGE_ADDRESS_AWARE bit (accepted),
#                                            one code byte (refused), a data file of the language folder one byte longer /
#                                            a level script with one byte changed (refused), 2560x1440 with UIScale 2 (the HUD
#                                            band 160 against 80: accepted since protocol 4, WP-INT-1 - refused before).
#                                            Every change only in coopmirror\<client>, put back in
#                                            finally and checked by its hash. Report tools\out\coop\lab\handshake_<stamp>.txt
# WP-22 (docs\coop\WP-22.md): -Pair is a SYNC now - only the HOST loads -LoadSlot ("co load <slot> hold", "co go"); the client
# waits in the main menu and gets the host's file (SYNC_BEGIN + FILE_*), loads it without a click and answers SYNC_READY.
#   -Pair ... [-HostRec]                     the host records ("co rec <s>") instead of replaying - no recording needed
#   -Pair ... [-JoinAt T]                    the client joins only at the host's session tick T (the host plays alone before)
#   -Pair ... [-RestartClientAt T]           at the host's session tick T the client's process is ended by its id, started
#                                            again, arms "co rec <s2>r" and joins (a new player; the host needs
#                                            SHERWOODFIX_COOP_MAXPLAYERS=3 in -HostEnv while the lost place waits 120 s)
#   -Pair ... [-ExpectDivergence]            a divergence is the test (co corrupt seed): the last epoch must be clean
# WP-INT-1 (docs\coop\WP-INT-1.md):
#   -Pair ... [-CloseDialog]                 a window the level's script opens at tick 0 (SAStart: the mission's start) is
#                                            closed at each instance by itself after the epoch began (host first): click,
#                                            Enter, click at the middle of the frame - as G0's probe and WP-22's syncrun did
#   -Actions may hold "co resync" (the host's SYNC now), "co load SLOT" (the host's level change), "co syncbad" (client)
# WP-31a (docs\coop\WP-31a.md): two players acting
#   -Pair ... [-PairScenario name]           tools\coop_scn\<name>.pscn: lines "T host|client co ..." (WP-31b: or "shot NAME",
#                                            the frame as <mirror>\tools\out\harness\NAME.bmp; WP-32: or "moveto X Y" / "click",
#                                            the harness's pointer in frame pixels) - joined to -Actions (each fires when that
#                                            instance's session tick reaches T); e.g. f2_two.pscn, f2_lock.pscn, f2_lock_sync.pscn
#   -Pair ... [-ClientPlay]                  the client replays ITS recording (co play <s2> <tag>: coop_<s2>_cmds.txt in its
#                                            harness folder) instead of recording - with the host's replay (-Session of a
#                                            -HostRec run) the run is the replay of a two-player recording; its files
#                                            coop_<s2>_<tag>_*
# WP-LAN-1 (docs\coop\WP-LAN-1.md): the session without the harness's network commands
#   -Pair ... -Auto                          both with SHERWOODFIX_COOP_AUTO=1 ([Coop] AutoSession, coop_lan): no "co host",
#                                            no "co join", no "hold" / "co go" - the host loads -LoadSlot ("co load <slot>",
#                                            the game's own load from the main menu), its network starts at that level and its
#                                            first epoch waits for the client, which joins from its main menu by itself
#                                            (attempts every 3 s); the lines "co lan" of both go into the report
# WP-50 (docs\coop\WP-50.md): the F10 page "KOOPERACJA" (coop_ui) drives the session
#   -Pair ... -Panel                         as -Auto, but AutoSession stays off and nothing of the network comes from the
#                                            variables: in the main menu the HOST opens F10, goes to the page ("settings page"),
#                                            generates a password ("HASLO - WYGENERUJ NOWE", shown) and presses "OTWORZ SESJE";
#                                            the CLIENT types the address 127.0.0.1, that password and the name "laptop" key by
#                                            key (the harness's "key 0xNN": Delete, the letters, Enter) and presses "DOLACZ";
#                                            both close F10, then the flow of -Auto. At the end: the page in the game at both
#                                            (state, shotout wp50_<stamp>_<n>_game), "co stop", then "ROZLACZ" on the client's
#                                            page - the host must see it leave. The password never goes into the report.
#   -PanelShots -Names A[,B] [-ShotTag t]    no session: each instance to the main menu, F10 open - the presented picture of
#                                            page 1 (panel_<t>_<n>_p1) and of the page KOOPERACJA (_p2; the second instance
#                                            switches its role to DOLACZ there first - live: main menu, no session); the states
#                                            into tools\out\coop\lab\panelshots_<stamp>_<t>.txt. A public build has no page.
# Entering the mission (Enter-FromMenu): after the load the tick counter has to STAND (the pause menu) before
# "Kontynuuj" is clicked, and to grow after it (WP-00 section 8 item 1: once in ~15 entries the first tick fell
# between two reads and the instance stayed in the menu).
# Drive a running instance:  tools\hctl.ps1 -Root coopmirror\A -Cmd "stat"
param(
    [switch]$MakeFixture, [switch]$Setup, [switch]$ResetSaves, [switch]$Deploy, [switch]$Start, [switch]$Stop,
    [switch]$Status, [switch]$Smoke, [switch]$BadCwdTest,
    [switch]$Run, [switch]$Verdict, [switch]$Tempo, [switch]$Mutual, [switch]$PriorityTest, [switch]$UserFiles, [switch]$AddCampaign,
    [string]$Names = 'A,B', [string]$Fixture = 'F1', [string]$From = '', [int]$Ticks = 500,
    [string]$Dll = '', [string]$Ini = '', [switch]$HdRoot, [switch]$NoPresent, [switch]$Keep, [switch]$NoReset,
    [double]$MinTickRate = 15,
    [string]$Scenario = '', [ValidateSet('rec', 'play', 'none')][string]$Mode = 'none', [string]$Session = '',
    [string]$Tag = 'play', [string]$Tags = '', [string]$Busy = '', [string]$RecFrom = '', [string]$Camera = '',
    [int]$Isolate = 64, [int]$DumpEvery = 50, [int]$MinTicks = 1500, [string]$Fields = '', [int]$Seconds = 20,
    [string]$Note = '', [string]$CampaignFrom = '', [string]$Out = '', [string]$Against = '', [switch]$Strict,
    [ValidateSet('0', '1')][string]$Coop = '', [string]$CoopAddr = '', [int]$CoopPort = 0, [string]$SaveRoot = '', [int]$TickMs = 0,
    [switch]$Pair, [string]$SessionB = '', [string]$LoadSlot = 'Continue', [string]$Password = '', [switch]$BadPassword, [string]$Stalls = '',
    [switch]$KillClient, [string]$HostEnv = '', [string]$ClientEnv = '',
    [string]$Actions = '', [string]$Attack = '', [int]$AttackAt = 300, [string]$CorruptClient = '', [switch]$Handshake, [string]$Cases = '',
    [switch]$HostRec, [int]$JoinAt = 0, [int]$RestartClientAt = 0, [switch]$ExpectDivergence, [switch]$CloseDialog,
    [switch]$ClientPlay, [string]$PairScenario = '', [switch]$Auto, [switch]$MemSoak, [int]$Minutes = 30, [string]$Entries = '0,1,2,3,4',
    [switch]$Panel, [switch]$PanelShots, [string]$ShotTag = 'p'
)
$dumpEveryGiven = $PSBoundParameters.ContainsKey('DumpEvery')
# -Coop 1: the instances run with co-op on - the probe is not installed (WP-00), -Run records and replays through the
# co-op module ("co rec|play", coop_test of WP-10a), the scenario's world clicks, camera moves and hero keys use
# "co wclick", "co cam", "co hero", and -Verdict compares the execution logs
$script:CoopMode = ($Coop -eq '1')
# WP-21b: variables for one instance only (name -> @{ VAR = value or $null }), set by -Pair before Start-Instance
$script:InstanceEnv = @{}
# the laboratory's session password (a test value of this script; -Password gives another)
$labPassword = 'sherwood-lab-21b'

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
# F3: the camp of Sherwood as a Continue point (made 2026-11-17 with the test command "win"; docs\coop\WP-01b.md).
# F2 (a mission with three heroes) is made in a mirror and has no source in backups\.
$fixtureSources = @{ 'F1' = 'backups\savegame_before_test_2026-11-19_001950'; 'F3' = 'backups\savegame_camp_test_2026-11-17' }
$scnDir     = Join-Path $project 'tools\coop_scn'
$compare    = Join-Path $PSScriptRoot 'coop_compare.py'
$dummyGame  = Join-Path $project 'tools\out\coop\wp01a\dummy\Game.exe'
$nominalTickRate = 25.0      # RHGame::Run: one engine tick per 40 ms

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
    $lines = @("fixture $fixture", "source: $srcFull", "made: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')")
    if ($Note) { $lines += "note: $Note" }
    $lines += ''
    $head = $lines.Count
    # what the game reads: the file Profiles and the folders Profile_NNN (their files, no subfolders). Anything else in
    # the source (e.g. the variants kept beside the camp state in backups\) is named in the note and left out.
    $skipped = @()
    foreach ($f in @(Get-ChildItem -LiteralPath $srcFull -Recurse -File -Force | Sort-Object FullName)) {
        $rel = $f.FullName.Substring($srcFull.Length + 1)
        if ($rel -notmatch '^(Profiles|Profile_\d+\\[^\\]+)$') { $skipped += $rel; continue }
        $to = Assert-Inside (Join-Path $dst $rel)
        New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $to
        $lines += ('{0}  {1,9}  {2:yyyy-MM-dd HH:mm:ss}  {3}' -f (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash, $f.Length, $f.LastWriteTime, $rel)
    }
    $count = $lines.Count - $head
    if ($CampaignFrom) {
        $camp = if ([IO.Path]::IsPathRooted($CampaignFrom)) { $CampaignFrom } else { Join-Path $project $CampaignFrom }
        if (-not (Test-Path -LiteralPath $camp -PathType Leaf)) { throw "fixture ${fixture}: no file $camp" }
        $to = Assert-Inside (Join-Path $fx 'Campaign.bck')
        Copy-Item -LiteralPath $camp -Destination $to
        $ci = Get-Item -LiteralPath $to
        $lines += ('{0}  {1,9}  {2:yyyy-MM-dd HH:mm:ss}  {3}' -f (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash, $ci.Length, $ci.LastWriteTime, '..\Campaign.bck (the mirror''s root)')
    }
    if ($skipped.Count) { $lines += ''; $lines += "not copied ($($skipped.Count)): $($skipped -join ', ')" }
    Set-Content -LiteralPath (Join-Path $fx 'fixture.txt') -Value $lines -Encoding ascii
    Write-Output "fixture ${fixture}: $count files from $srcFull -> $dst$(if ($CampaignFrom) { ' + Campaign.bck' })$(if ($skipped.Count) { "; $($skipped.Count) files not copied" })"
}
# -AddCampaign: give an existing fixture its Campaign.bck (only when it has none; a line is added to fixture.txt).
# The game reads Campaign.bck when it loads a Continue point and writes it anew right after; a fixture with its own
# copy makes the mirror's file the same before every run in every mirror.
function Add-FixtureCampaign([string]$fixture, [string]$source) {
    $fx = Assert-Inside (Join-Path $mirrorRoot "fixtures\$fixture")
    if (-not (Test-Path -LiteralPath (Join-Path $fx 'Savegame\Profiles'))) { throw "no fixture $fixture" }
    $to = Assert-Inside (Join-Path $fx 'Campaign.bck')
    if (Test-Path -LiteralPath $to) { throw "fixture $fixture has a Campaign.bck already - a fixture is never overwritten" }
    if (-not $source) { throw '-AddCampaign needs -CampaignFrom <file>' }
    $src = if ([IO.Path]::IsPathRooted($source)) { $source } else { Join-Path $project $source }
    $srcFull = [IO.Path]::GetFullPath($src)
    if (-not $srcFull.StartsWith($mirrorRoot + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: the Campaign.bck must come from a mirror ($srcFull), not from the player's folder" }
    Assert-NoLinks $fx
    Copy-Item -LiteralPath $srcFull -Destination $to
    $ci = Get-Item -LiteralPath $to
    $line = ('{0}  {1,9}  {2:yyyy-MM-dd HH:mm:ss}  {3}' -f (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash, $ci.Length, $ci.LastWriteTime, '..\Campaign.bck (the mirror''s root)')
    $note = "added $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'): Campaign.bck from $srcFull$(if ($Note) { " - $Note" })"
    Add-Content -LiteralPath (Join-Path $fx 'fixture.txt') -Value @('', $note, $line) -Encoding ascii
    Write-Output "fixture ${fixture}: $note"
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
    # the game's Campaign.bck belongs to the state too: written anew when a mission starts, read when a game is saved.
    # A fixture that has one (coopmirror\fixtures\<F>\Campaign.bck) puts it back into the mirror's root.
    $camp = Join-Path $mirrorRoot "fixtures\$fixture\Campaign.bck"
    $withCamp = ''
    if (Test-Path -LiteralPath $camp -PathType Leaf) {
        $to = Assert-Inside (Join-Path (Get-MirrorDir $name) 'Campaign.bck')
        if (Test-IsLink $to) { throw "REFUSED: $to is a link" }
        Copy-Item -LiteralPath $camp -Destination $to -Force
        $withCamp = ' + Campaign.bck'
    }
    return "saves of $name = fixture $fixture ($n files$withCamp)"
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
        # co-op of a SHERWOODFIX_COOP build (WP-00); $null = not set for the instance (also not inherited from this shell)
        'SHERWOODFIX_COOP'          = $(if ($Coop -ne '') { $Coop } else { $null })
        'SHERWOODFIX_COOP_ADDR'     = $(if ($CoopAddr) { $CoopAddr } else { $null })
        'SHERWOODFIX_COOP_PORT'     = $(if ($CoopPort -gt 0) { "$CoopPort" } else { $null })
        'SHERWOODFIX_SAVEROOT'      = $(if ($SaveRoot) { $SaveRoot } else { $null })
        'SHERWOODFIX_TICKMS'        = $(if ($TickMs -gt 0) { "$TickMs" } else { $null })
        # WP-21b: the network's role and password - only for the instances -Pair names
        'SHERWOODFIX_COOP_ROLE'     = $null
        'SHERWOODFIX_COOP_PASSWORD' = $null
    }
    if ($script:InstanceEnv.ContainsKey($name)) { foreach ($k in @($script:InstanceEnv[$name].Keys)) { $vars[$k] = $script:InstanceEnv[$name][$k] } }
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
    $err = Wait-MainMenu $name
    if ($err) { return $err }
    return (Enter-FromMenu $name)
}
# From a fresh start to the main menu (a probe session is armed there: "coop rec" starts at the level's first tick).
function Wait-MainMenu([string]$name) {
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
    return ''
}
# From the main menu to the running state of the fixture's Continue point (a mission or the camp).
function Enter-FromMenu([string]$name) {
    $st = Send-Lab $name 'stat' 5000
    if ($st -notmatch 'internal=(\d+)x(\d+)' -or $st -match 'internal=640x480') { return "not in the main menu: $st" }
    $w = [int]$matches[1]; $h = [int]$matches[2]
    # main menu (art centred on the frame): "Graj!" is 234 px right of and 27 px above the centre
    $mv = Send-Lab $name ("moveto {0} {1}" -f ([int]($w / 2) + 234), ([int]($h / 2) - 27))
    if ($mv -notmatch '^ok') { return "the pointer did not reach 'Graj!': $mv" }
    [void](Send-Lab $name 'click')
    $ok = $false
    foreach ($i in 1..80) { Start-Sleep -Milliseconds 500; $st = Send-Lab $name 'stat' 5000; if ($st -match 'engine=1 map=[1-9]') { $ok = $true; break } }
    if (-not $ok) { return "the mission did not load ($st)" }
    Start-Sleep -Seconds 2
    # A Continue point opens with the pause menu: "Kontynuuj" is 236 px right of and 14 px below the centre (the
    # engine's tick counter stands while that menu is up). WP-10a, the race of WP-00 section 8 item 1: the first tick
    # after the load can fall between two reads, so a growing counter alone does not tell that the game runs - the
    # menu opens right after it. Now: wait until the counter STANDS (two reads 0.8 s apart equal: the menu is up),
    # then click "Kontynuuj" and check that the counter grows by more than a tick or two; a counter that keeps
    # growing for 12 s (a load without the pause menu) counts as running - no click, it would land in the world.
    $t1 = Get-Tick $name; $stand = $false; $grows = 0
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt 12) {
        Start-Sleep -Milliseconds 800
        $t2 = Get-Tick $name
        if ($t2 -ge 0 -and $t2 -eq $t1) { $stand = $true; break }
        if ($t2 -gt $t1) { $grows += ($t2 - $t1) }
        $t1 = $t2
    }
    if (-not $stand) {
        if ($grows -ge 50) { return '' }
        return "the engine's tick neither stands in the pause menu nor runs after the load (tick $t1)"
    }
    foreach ($attempt in 1..2) {
        $mv = Send-Lab $name ("moveto {0} {1}" -f ([int]($w / 2) + 236), ([int]($h / 2) + 14))
        if ($mv -notmatch '^ok') { Start-Sleep -Seconds 2; continue }
        [void](Send-Lab $name 'click')
        foreach ($i in 1..30) {
            Start-Sleep -Milliseconds 500
            $t2 = Get-Tick $name
            if ($t2 -gt $t1 + 2) { return '' }
        }
        $t1 = Get-Tick $name
    }
    return "the engine does not tick after 'Kontynuuj' (tick $t2)"
}

# ---------------------------------------------------------------- the 2 GB address space (docs\MEMORY_2GB.md)
# A long session in ONE instance (-HdRoot for the full HD mode): the fixture's Continue point, then rounds of play (the
# camera, the game's zoom 2.0 <-> 1.0, the smooth zoom "lupa") and a level change through the pause menu's load screen,
# its entries in turn (fixture F2: the camp, two quick saves, two missions; entry k at frame y = 497 + 15 k). The DLL's
# "Memory (...)" lines give the address space. FAIL: the game's out-of-memory, an HD picture that could not be mapped,
# a failed 4x picture, the process's end. Report tools\out\coop\mem2gb\memsoak_<stamp>_<name>.txt (+ the log).
function Invoke-MemSoak {
    $name = @(Get-NameList)[0]
    $memOut = Join-Path $project 'tools\out\coop\mem2gb'
    New-Item -ItemType Directory -Force $memOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $resultFile = Join-Path $memOut "memsoak_${stamp}_$name.txt"
    $report = New-Object System.Collections.Generic.List[string]
    $laa = (([IO.File]::ReadAllBytes((Join-Path (Get-MirrorDir $name) 'Game.exe')))[0x116] -band 0x20) -ne 0
    $report.Add("coop_lab memsoak ${stamp}: instance $name, fixture $Fixture, $Minutes min, its Game.exe LARGE_ADDRESS_AWARE=$laa")
    $fail = @()
    $p = $null
    $round = 0; $loads = 0
    try {
        if (-not $NoReset) { $report.Add((Reset-Saves $name $Fixture)) }
        $p = Start-Instance $name
        $report.Add("started $name PID=$($p.Id)")
        $err = Enter-Mission $name
        if ($err) { throw "entering the mission: $err" }
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $play = @('key 0xCD 700', 'lupa 3', 'sleep 3', 'key 0xD0 700', 'lupa 1', 'sleep 2', 'zoomout', 'sleep 3', 'key 0xCB 900',
                  'zoomin', 'sleep 3', 'lupa 4', 'key 0xC8 900', 'sleep 3', 'lupa 1', 'sleep 2')
        while ($sw.Elapsed.TotalMinutes -lt $Minutes) {
            $round++
            foreach ($c in $play) {
                if (-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { break }
                if ($c -match '^sleep (\d+)$') { Start-Sleep -Seconds ([int]$matches[1]); continue }
                [void](Send-Lab $name $c 15000)
                Start-Sleep -Milliseconds 400
            }
            if (-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { $fail += "the process ended in round $round"; break }
            $list = @(Get-ListOf $Entries | ForEach-Object { [int]$_ })
            $entry = $list[($round - 1) % $list.Count]
            foreach ($c in @('key 0x01', 'sleep 2', 'moveto 1516 776', 'click', 'sleep 2', ("moveto 1007 {0}" -f (497 + 15 * $entry)), 'click', 'sleep 1',
                             'moveto 1514 857', 'click', 'sleep 12')) {
                if ($c -match '^sleep (\d+)$') { Start-Sleep -Seconds ([int]$matches[1]); continue }
                [void](Send-Lab $name $c 15000)
                Start-Sleep -Milliseconds 300
            }
            if (-not (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) { $fail += "the process ended loading entry $entry in round $round"; break }
            # a load that stands in the pause menu: "Kontynuuj"
            $t1 = Get-Tick $name; Start-Sleep -Milliseconds 1500; $t2 = Get-Tick $name
            if ($t2 -ge 0 -and $t2 -eq $t1) { [void](Send-Lab $name 'moveto 1516 734'); [void](Send-Lab $name 'click'); Start-Sleep -Seconds 2 }
            $loads++
            $st = Send-Lab $name 'stat' 5000
            $mem = @(Read-MirrorLog $name | Where-Object { $_ -match 'Memory \(' }) | Select-Object -Last 1
            $report.Add(("round {0,3} {1,5:F1} min, entry {2}: map={3} tick={4} | {5}" -f $round, $sw.Elapsed.TotalMinutes, $entry, (Get-Field $st 'map'),
                         (Get-Field $st 'tick'), $(if ($mem) { $mem.Substring([Math]::Min(15, $mem.Length)) } else { '-' })))
        }
        if ($p -and (Get-Process -Id $p.Id -ErrorAction SilentlyContinue)) {
            $va = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'va_map.ps1') -ProcessId $p.Id -MinMB 4 -Top 30 `
                     -Out (Join-Path $memOut "memsoak_${stamp}_${name}_vamap.txt") | Select-Object -First 1)
            $report.Add("address space at the end (va_map.ps1): $va")
            $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId $p.Id -Seconds 3 | Out-String).Trim()
            $report.Add("audio: $audio")
            if ($audio -notmatch 'no audio session') { $fail += "audio: $audio" }
        }
    } catch {
        $fail += "script error: $($_.Exception.Message)"
    } finally {
        if (-not $Keep) { $report.Add((Stop-Instance $name)) }
    }
    $log = @(Read-MirrorLog $name)
    foreach ($pattern in @('out of memory', 'could not be mapped', 'cannot be read', 'no texture of', 'ExitProcess\([1-9]', 'EXCEPTION ', 'FATAL')) {
        $hits = @($log | Where-Object { $_ -match $pattern })
        if ($hits.Count -gt 0) { $fail += "log: $($hits.Count) x '$pattern' (first: $($hits[0]))" }
    }
    foreach ($l in @($log | Where-Object { $_ -match 'Memory: |Memory \((grew|largest|after)|MemoryOpt|lowered|start notice|in use \(|4x level' })) { $report.Add("  log| $l") }
    $peak = @($log | Where-Object { $_ -match 'Memory \(' }) | Select-Object -Last 1
    $line = "MEMSOAK {0}: {1} - {2} rounds, {3} level loads; last: {4}" -f $name, $(if ($fail.Count) { 'FAIL' } else { 'PASS' }), $round, $loads, $peak
    if ($fail.Count) { $line += ' | ' + ($fail -join '; ') }
    $report.Add($line)
    Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $name) 'SherwoodFix.log') -Destination (Join-Path $memOut "memsoak_${stamp}_$name.log") -Force -ErrorAction SilentlyContinue
    Set-Content -LiteralPath $resultFile -Value $report -Encoding utf8
    Write-Output $line
    Write-Output "($resultFile)"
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

# ================================================================ second part (docs\coop\WP-01b.md)
function Get-ListOf([string]$text) { return @($text -split '[,; ]+' | Where-Object { $_ }) }
function Get-HarnessDir([string]$name) { return (Join-Path (Get-MirrorDir $name) 'tools\out\harness') }
# WP-LAN-2: the co-op work folder of an instance (the full hash's archive, coop_sync.txt) - <mirror>\coop, never tools\
function Get-CoopWorkDir([string]$name) { return (Join-Path (Get-MirrorDir $name) 'coop') }
function Format-Num([double]$v, [int]$digits = 1) { return $v.ToString("F$digits", [Globalization.CultureInfo]::InvariantCulture) }

# ---------------------------------------------------------------- tempo
# Engine ticks per second of several instances over the same span of time (-1 = no answer).
function Measure-TickRate([string[]]$list, [double]$seconds) {
    $first = @{}; $rates = @{}
    foreach ($n in $list) { $t = Get-Tick $n; $first[$n] = @{ Tick = $t; Sw = [Diagnostics.Stopwatch]::StartNew() } }
    Start-Sleep -Milliseconds ([int]($seconds * 1000))
    foreach ($n in $list) {
        $t = Get-Tick $n
        $span = $first[$n].Sw.Elapsed.TotalSeconds
        $rates[$n] = if ($t -ge 0 -and $first[$n].Tick -ge 0 -and $span -gt 0) { ($t - $first[$n].Tick) / $span } else { -1.0 }
    }
    return $rates
}
# The last "Perf(5s)" line of an instance's log: what one tick costs (Work) - the tempo's reason when it is low.
function Get-LastPerf([string]$name) {
    $hit = @(Read-MirrorLog $name | Where-Object { $_ -match 'Perf\(5s\): (Tick=\S+ Work=\S+ \(max \d+\))' } | Select-Object -Last 1)
    if ($hit.Count -and $hit[0] -match 'Perf\(5s\): (Tick=\S+ Work=\S+ \(max \d+\))') { return $matches[1] }
    return ''
}

function Invoke-Tempo {
    $names = @(Get-NameList)
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab tempo ${stamp}: instances $($names -join ', '), fixture $Fixture, $Seconds s per measurement, threshold $MinTickRate ticks/s (nominal $nominalTickRate)")
    $started = @(); $worst = 1e9; $bad = @()
    try {
        foreach ($n in $names) { if (-not $NoReset) { $report.Add((Reset-Saves $n $Fixture)) } }
        $note = {
            param($label, $rates)
            foreach ($n in @($rates.Keys | Sort-Object)) {
                $r = $rates[$n]
                $line = 'TEMPO {0} {1}: {2} ticks/s   [{3}]' -f $n, $label, (Format-Num $r), (Get-LastPerf $n)
                $report.Add($line)
                if ($r -lt $script:worstRate) { $script:worstRate = $r }
            }
        }
        $script:worstRate = 1e9
        $first = $names[0]
        $p = Start-Instance $first; $started += $first
        $err = Enter-Mission $first
        if ($err) { throw "${first}: $err" }
        Start-Sleep -Seconds 3
        & $note 'alone' (Measure-TickRate @($first) $Seconds)
        if ($names.Count -gt 1) {
            foreach ($n in @($names | Select-Object -Skip 1)) {
                $p = Start-Instance $n; $started += $n
                $err = Enter-Mission $n
                if ($err) { throw "${n}: $err" }
            }
            Start-Sleep -Seconds 3
            & $note "with $($names.Count) instances" (Measure-TickRate $names $Seconds)
            $lastName = $names[-1]
            foreach ($n in @($names | Where-Object { $_ -ne $lastName })) { $report.Add((Stop-Instance $n)); $started = @($started | Where-Object { $_ -ne $n }) }
            Start-Sleep -Seconds 3
            & $note 'alone' (Measure-TickRate @($lastName) $Seconds)
        }
        $worst = $script:worstRate
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        $bad += $_.Exception.Message
    } finally {
        foreach ($n in $started) { $report.Add((Stop-Instance $n)) }
    }
    $verdict = if ($bad.Count) { 'ERROR' } elseif ($worst -lt $MinTickRate) { "SLOW (lowest $(Format-Num $worst) ticks/s, threshold $MinTickRate) - test verdicts on this machine now would be DEFERRED" } else { "OK (lowest $(Format-Num $worst) ticks/s, threshold $MinTickRate)" }
    $report.Add("TEMPO: $verdict")
    $file = Join-Path $labOut "tempo_$stamp.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    foreach ($l in @($report | Where-Object { $_ -match '^(TEMPO|ERROR)' })) { Write-Output $l }
    Write-Output "  ($file)"
    if ($bad.Count) { $script:exitCode = 1 } elseif ($worst -lt $MinTickRate) { $script:exitCode = 3 }
}

# ---------------------------------------------------------------- scenarios: tools\coop_scn\<name>.scn
# Nothing in a scenario is a screen position. World points are turned into the pointer position from the camera, the
# zoom and the frame size of THIS instance ("stat"), so one file plays in 1280x720 and in 2560x1440 alike; heroes are
# chosen by their keys (read from the game's key table). Lines ('#' starts a comment):
#   at N                  wait until tick N of the probe session (-Mode none: N engine ticks after the scenario's start)
#   wait MS               sleep
#   hero N | heroes | nohero        the key of hero N (1..5) / "all heroes" / "no hero"
#   cam left|right|up|down MS       an arrow key held for MS (the camera)
#   camto WX WY           arrow keys until the world point is well inside the view (feedback from "stat")
#   wclick WX WY [R]      click (R: right button) at a world point - the camera is brought there first if needed
#   hclick DX DY [R]      the same, at an offset (world pixels) from the first selected hero
#   wstroke WX WY DX DY   a sword stroke: button down at the world point, the pointer moved by DX,DY world pixels, up
#   hstroke OX OY DX DY   the same, starting at an offset from the first selected hero
#   note TEXT             a line in the run's report with the tick, the view and the selected hero's position
#   untilfight [S]        (-Coop 1) wait at most S s (60) until "co session" shows fight=1 (the selected hero fights)
#   untilnofight [S]      (-Coop 1) the same until fight=0 (the fight is over)
#   anything else         a command of the test harness as it is (key 0x39, hold 0x2A, release 0x2A, coop camera X Y,
#                         co tickblock replay ...)
# With -Coop 1: camto = "co cam", wclick / hclick = "co wclick" (no camera move), hero N = "co hero N" (WP-10a).
$enginePtrAddr = 0x006C0FA8      # RHEngine* of the running level (src\test_harness.cpp)
$keyTableAddr  = 0x006C0B54      # the keyboard object; its key codes (DIK, 16 bits each) start at +0x14C
$arrowKeys = @{ left = '0xCB'; right = '0xCD'; up = '0xC8'; down = '0xD0' }

function Read-Mem([string]$name, [long]$addr, [int]$len) {
    $a = Send-Lab $name ('mem 0x{0:X} {1}' -f $addr, $len) 5000
    if ($a -notmatch '^ok ((?:[0-9A-Fa-f]{2} ?)+)') { return $null }
    $bytes = [byte[]]@($matches[1].Trim() -split ' +' | ForEach-Object { [Convert]::ToByte($_, 16) })
    return ,$bytes
}
function Read-U32([string]$name, [long]$addr) {
    $b = Read-Mem $name $addr 4
    if ($null -eq $b -or $b.Length -lt 4) { return [long]0 }
    return [long][BitConverter]::ToUInt32($b, 0)
}
# The keys of the heroes as the game has them now (Options -> Keyboard): hero 1..5 at +0x15A.., all +0x164, none +0x166
# (docs\coop\WP-30a.md, tools\out\coop_30a\keys_events.txt). Unreadable: the default keys 1..5.
function Get-HeroKeys([string]$name) {
    $keys = @{ Hero = @(0x02, 0x03, 0x04, 0x05, 0x06); All = 0; None = 0; FromGame = $false }
    $kbd = Read-U32 $name $keyTableAddr
    if ($kbd -gt 0x10000) {
        $b = Read-Mem $name ($kbd + 0x15A) 14
        if ($null -ne $b -and $b.Length -ge 14) {
            $h = @(); for ($i = 0; $i -lt 5; $i++) { $h += [int][BitConverter]::ToUInt16($b, $i * 2) }
            if (@($h | Where-Object { $_ -ge 1 -and $_ -le 0xFF }).Count -eq 5) {
                $keys.Hero = $h; $keys.All = [int][BitConverter]::ToUInt16($b, 10); $keys.None = [int][BitConverter]::ToUInt16($b, 12); $keys.FromGame = $true
            }
        }
    }
    return $keys
}
# The level position of the first selected hero: [[[E+0x49FC]]+8] = the hero, [hero+0x50]+0x24 = x, y (docs\RE_NOTES.md).
function Get-SelectedHeroPos([string]$name) {
    $e = Read-U32 $name $enginePtrAddr;      if ($e -lt 0x10000) { return $null }
    $head = Read-U32 $name ($e + 0x49FC);    if ($head -lt 0x10000) { return $null }
    $node = Read-U32 $name $head;            if ($node -lt 0x10000 -or $node -eq $head) { return $null }
    $pc = Read-U32 $name ($node + 8);        if ($pc -lt 0x10000) { return $null }
    $s = Read-U32 $name ($pc + 0x50);        if ($s -lt 0x10000) { return $null }
    $b = Read-Mem $name ($s + 0x24) 8
    if ($null -eq $b -or $b.Length -lt 8) { return $null }
    return @([double][BitConverter]::ToSingle($b, 0), [double][BitConverter]::ToSingle($b, 4))
}
function Get-SelectedCount([string]$name) {
    $e = Read-U32 $name $enginePtrAddr
    if ($e -lt 0x10000) { return -1 }
    return [int](Read-U32 $name ($e + 0x4A00))
}
# The frame, the map, the camera (world position of the frame's top left corner) and the zoom of an instance.
function Get-View([string]$name) {
    $st = Send-Lab $name 'stat' 5000
    if ($st -notmatch 'internal=(\d+)x(\d+) engine=1 map=(\d+)x(\d+) viewport=(\d+)x(\d+) cam=(-?\d+),(-?\d+) zoom=([\d.]+)') { return $null }
    $m = $matches
    $zoom = [double]::Parse($m[9], [Globalization.CultureInfo]::InvariantCulture)
    if ($zoom -le 0) { return $null }
    return [pscustomobject]@{ W = [int]$m[1]; H = [int]$m[2]; MapW = [int]$m[3]; MapH = [int]$m[4]; CamX = [double]$m[7]; CamY = [double]$m[8]; Zoom = $zoom }
}
# world point -> pointer position: (world - camera) * zoom (the game's own ScreenToWorld 0x004DEE70, reversed)
function Convert-WorldToScreen($v, [double]$wx, [double]$wy) {
    return @([int][Math]::Round(($wx - $v.CamX) * $v.Zoom), [int][Math]::Round(($wy - $v.CamY) * $v.Zoom))
}
# The part of the frame where a click reaches the world in every layout: not the interface strip at the bottom, not the
# buttons and the map in the top right corner, not the frame's edge. Fractions of the frame, so of any resolution.
function Test-InView($v, [int]$sx, [int]$sy, [switch]$Loose) {
    # Loose (the camera stands at the map's edge): the whole world part of the frame except its outer rim, the strip
    # at the bottom and the top right corner (buttons, map) - a hero at the map's right edge is drawn there
    if ($Loose) {
        if ($sx -gt 0.78 * $v.W -and $sy -lt 0.30 * $v.H) { return $false }
        return ($sx -ge 0.02 * $v.W -and $sx -le 0.97 * $v.W -and $sy -ge 0.04 * $v.H -and $sy -le 0.76 * $v.H)
    }
    return ($sx -ge 0.08 * $v.W -and $sx -le 0.78 * $v.W -and $sy -ge 0.12 * $v.H -and $sy -le 0.70 * $v.H)
}
function Move-CameraTo([string]$name, [double]$wx, [double]$wy) {
    if ($script:CoopMode) {
        # co-op module (WP-10a): "co cam X Y" puts the camera (the frame's top left corner) there at the next tick -
        # the point 0.43 / 0.41 into the frame, as below; the DLL keeps the camera inside the map
        $v = Get-View $name
        if (-not $v) { return 'no view ("stat" shows no level)' }
        $cx = $wx - 0.43 * $v.W / $v.Zoom; $cy = $wy - 0.41 * $v.H / $v.Zoom
        $a = Send-Lab $name ('co cam {0} {1}' -f (Format-Num $cx 1), (Format-Num $cy 1))
        if ($a -notmatch '^ok') { return "co cam: $a" }
        Start-Sleep -Milliseconds 250
        $v = Get-View $name
        if (-not $v) { return 'no view after co cam' }
        $s = Convert-WorldToScreen $v $wx $wy
        if (Test-InView $v $s[0] $s[1] -Loose) { return '' }
        return "after co cam the point $wx,$wy is at $($s[0]),$($s[1]) of the frame (the map's edge?)"
    }
    $speed = 0.75       # world pixels per millisecond of a held arrow key - corrected by what each step did
    $stuck = 0
    for ($i = 0; $i -lt 20; $i++) {
        $v = Get-View $name
        if (-not $v) { return 'no view ("stat" shows no level)' }
        $s = Convert-WorldToScreen $v $wx $wy
        if (Test-InView $v $s[0] $s[1]) { return '' }
        if ($stuck -ge 2) {
            if (Test-InView $v $s[0] $s[1] -Loose) { return '' }      # the map's edge: the point cannot come closer to the middle
            return "the camera does not move further and the point $wx,$wy is at $($s[0]),$($s[1]) of the frame"
        }
        # the camera that puts the point into the middle of that part of the frame - within the map: the camera
        # (the frame's top left corner) stays between 0 and the map's size minus the frame's (in world pixels)
        $maxX = [Math]::Max(0.0, $v.MapW - $v.W / $v.Zoom); $maxY = [Math]::Max(0.0, $v.MapH - $v.H / $v.Zoom)
        $dx = [Math]::Max(0.0, [Math]::Min($maxX, $wx - (0.43 * $v.W / $v.Zoom))) - $v.CamX
        $dy = [Math]::Max(0.0, [Math]::Min($maxY, $wy - (0.41 * $v.H / $v.Zoom))) - $v.CamY
        if ([Math]::Abs($dx) -lt 3 -and [Math]::Abs($dy) -lt 3) {
            if (Test-InView $v $s[0] $s[1] -Loose) { return '' }
            return "the point $wx,$wy is at $($s[0]),$($s[1]) of the frame with the camera at the map's edge"
        }
        $horizontal = ([Math]::Abs($dx) -ge [Math]::Abs($dy))
        if ($stuck -eq 1) { $horizontal = -not $horizontal }           # that axis is at the map's edge: try the other
        if ($horizontal) { $dik = if ($dx -gt 0) { $arrowKeys.right } else { $arrowKeys.left }; $dist = [Math]::Abs($dx) }
        else             { $dik = if ($dy -gt 0) { $arrowKeys.down } else { $arrowKeys.up };    $dist = [Math]::Abs($dy) }
        $ms = [int][Math]::Max(60, [Math]::Min(2500, $dist / $speed))
        [void](Send-Lab $name "key $dik $ms" ($ms + 8000))
        Start-Sleep -Milliseconds 150
        $v2 = Get-View $name
        if (-not $v2) { return 'no view after a camera step' }
        $moved = if ($horizontal) { [Math]::Abs($v2.CamX - $v.CamX) } else { [Math]::Abs($v2.CamY - $v.CamY) }
        if ($moved -lt 2) { $stuck++ } else { $stuck = 0; $speed = [Math]::Max(0.15, [Math]::Min(4.0, $moved / $ms)) }
    }
    return "the camera did not reach the point $wx,$wy in 20 steps"
}
function Invoke-WorldPointer([string]$name, [double]$wx, [double]$wy) {
    $err = Move-CameraTo $name $wx $wy
    if ($err) { return $err }
    $v = Get-View $name
    $s = Convert-WorldToScreen $v $wx $wy
    $mv = Send-Lab $name "moveto $($s[0]) $($s[1])"
    if ($mv -notmatch '^ok') { return "the pointer did not reach $($s[0]),$($s[1]): $mv" }
    return ''
}
function Invoke-WorldClick([string]$name, [double]$wx, [double]$wy, [string]$button) {
    if ($script:CoopMode) {
        # co-op module (WP-10a): the click goes into the translator at the world point - no camera move, no cursor
        $a = Send-Lab $name ('co wclick {0} {1}{2}' -f (Format-Num $wx 1), (Format-Num $wy 1), $(if ($button -match '^[Rr]') { ' R' } else { '' }))
        if ($a -notmatch '^ok') { return "co wclick: $a" }
        return ''
    }
    $err = Invoke-WorldPointer $name $wx $wy
    if ($err) { return $err }
    $ck = Send-Lab $name $(if ($button -match '^[Rr]') { 'click R' } else { 'click' })
    if ($ck -notmatch '^ok') { return "click: $ck" }
    return ''
}
function Invoke-WorldStroke([string]$name, [double]$wx, [double]$wy, [double]$dx, [double]$dy) {
    $err = Invoke-WorldPointer $name $wx $wy
    if ($err) { return $err }
    $v = Get-View $name
    $stepX = [int][Math]::Round($dx * $v.Zoom / 3); $stepY = [int][Math]::Round($dy * $v.Zoom / 3)
    foreach ($c in @('down', "move $stepX $stepY", "move $stepX $stepY", "move $stepX $stepY", 'up')) {
        $a = Send-Lab $name $c
        if ($a -notmatch '^ok') { [void](Send-Lab $name 'up'); return "${c}: $a" }
    }
    return ''
}
# The tick a scenario counts in: the session's (rec, play) or engine ticks since the scenario began (none). The session
# is the probe's ("coop stat") or, with -Coop 1, the co-op module's ("co session", coop_test of WP-10a).
function Get-RunTick([string]$name, [string]$mode, [int]$tick0) {
    if ($mode -eq 'none') { $t = Get-Tick $name; if ($t -lt 0) { return -1 }; return ($t - $tick0) }
    if ($script:CoopMode) {
        $st = Send-Lab $name 'co session' 5000
        if ($st -match '^ok session=(rec|play) .*? tick=(\d+)') { return [int]$matches[2] }
        return -1
    }
    $st = Send-Lab $name 'coop stat' 5000
    if ($st -match '^mode=[34] name=\S* tick=(\d+)') { return [int]$matches[1] }
    return -1
}
function Wait-RunTick([string]$name, [string]$mode, [int]$tick0, [int]$target, [int]$stallSec = 25) {
    $last = -2; $stall = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        $t = Get-RunTick $name $mode $tick0
        if ($t -ge $target) { return '' }
        if ($t -ne $last) { $last = $t; $stall.Restart() }
        elseif ($stall.Elapsed.TotalSeconds -gt $stallSec) { return "no tick for $stallSec s at tick $t (waiting for tick $target)" }
        Start-Sleep -Milliseconds 80
    }
}
# Plays a scenario file in one instance. Returns '' or what went wrong (the scenario stops at the first failed line).
function Invoke-Scenario([string]$name, [string]$file, [string]$mode, $report) {
    $keys = $null
    $tick0 = Get-Tick $name
    $lineNo = 0
    foreach ($raw in @(Get-Content -LiteralPath $file)) {
        $lineNo++
        $line = ($raw -replace '#.*$', '').Trim()
        if (-not $line) { continue }
        $p = @($line -split '\s+')
        $verb = $p[0].ToLowerInvariant()
        $err = ''; $info = ''
        $num = { param($i) [double]::Parse($p[$i], [Globalization.CultureInfo]::InvariantCulture) }
        try {
            if ($verb -eq 'at') { $err = Wait-RunTick $name $mode $tick0 ([int]$p[1]) }
            elseif ($verb -eq 'wait') { Start-Sleep -Milliseconds ([int]$p[1]) }
            elseif ($verb -eq 'hero' -and $script:CoopMode) {
                # co-op module (WP-10a): hero N selected as his key does, through the translator; the answer has his position
                $a = Send-Lab $name "co hero $([int]$p[1])"
                if ($a -notmatch '^ok') { $err = $a } else { Start-Sleep -Milliseconds 300; $info = "$a; selected: $(Get-SelectedCount $name)" }
            }
            elseif ($verb -eq 'hero' -or $verb -eq 'heroes' -or $verb -eq 'nohero') {
                if (-not $keys) { $keys = Get-HeroKeys $name; $report.Add(('  {0} hero keys: {1}; all {2}; none {3}{4}' -f $name, (($keys.Hero | ForEach-Object { '0x{0:X2}' -f $_ }) -join ' '), ('0x{0:X2}' -f $keys.All), ('0x{0:X2}' -f $keys.None), $(if ($keys.FromGame) { '' } else { ' (defaults: the key table was not readable)' }))) }
                $dik = if ($verb -eq 'hero') { $keys.Hero[[int]$p[1] - 1] } elseif ($verb -eq 'heroes') { $keys.All } else { $keys.None }
                if (-not $dik) { $err = "no key for '$verb' in the game's key table" }
                else {
                    $a = Send-Lab $name ('key 0x{0:X2}' -f $dik)
                    if ($a -notmatch '^ok') { $err = $a } else { Start-Sleep -Milliseconds 200; $info = "selected: $(Get-SelectedCount $name)" }
                }
            }
            elseif ($verb -eq 'cam') {
                $dik = $arrowKeys[$p[1].ToLowerInvariant()]
                if (-not $dik) { $err = 'usage: cam left|right|up|down MS' } else { $a = Send-Lab $name "key $dik $([int]$p[2])" ([int]$p[2] + 8000); if ($a -notmatch '^ok') { $err = $a } }
            }
            elseif ($verb -eq 'camto') { $err = Move-CameraTo $name (& $num 1) (& $num 2) }
            elseif ($verb -eq 'wclick') { $err = Invoke-WorldClick $name (& $num 1) (& $num 2) $(if ($p.Count -gt 3) { $p[3] } else { '' }) }
            elseif ($verb -eq 'wstroke') { $err = Invoke-WorldStroke $name (& $num 1) (& $num 2) (& $num 3) (& $num 4) }
            elseif ($verb -eq 'hclick' -or $verb -eq 'hstroke') {
                $pos = Get-SelectedHeroPos $name
                if (-not $pos) { $err = 'no selected hero' }
                else {
                    $wx = $pos[0] + (& $num 1); $wy = $pos[1] + (& $num 2)
                    $info = 'hero at {0},{1} -> {2},{3}' -f (Format-Num $pos[0]), (Format-Num $pos[1]), (Format-Num $wx), (Format-Num $wy)
                    if ($verb -eq 'hclick') { $err = Invoke-WorldClick $name $wx $wy $(if ($p.Count -gt 3) { $p[3] } else { '' }) }
                    else { $err = Invoke-WorldStroke $name $wx $wy (& $num 3) (& $num 4) }
                }
            }
            elseif ($verb -eq 'note') {
                $v = Get-View $name; $pos = Get-SelectedHeroPos $name
                $info = 'view {0}x{1} cam {2},{3} zoom {4}; selected {5}{6}' -f $v.W, $v.H, $v.CamX, $v.CamY, (Format-Num $v.Zoom 2), (Get-SelectedCount $name), $(if ($pos) { '; first at ' + (Format-Num $pos[0]) + ',' + (Format-Num $pos[1]) } else { '' })
            }
            elseif ($verb -eq 'untilnofight' -or $verb -eq 'untilfight') {
                # co-op module: wait (at most N s) until "co session" shows that the selected hero fights / does not
                $limitS = if ($p.Count -gt 1) { [int]$p[1] } else { 60 }
                $want = if ($verb -eq 'untilfight') { ' fight=1' } else { ' fight=0' }
                $swf = [Diagnostics.Stopwatch]::StartNew(); $reached = $false
                while ($swf.Elapsed.TotalSeconds -lt $limitS) {
                    $st = Send-Lab $name 'co session' 5000
                    if ($st -match $want) { $reached = $true; break }
                    Start-Sleep -Milliseconds 120
                }
                if (-not $reached) { $err = "no '$($want.Trim())' within $limitS s" } else { $info = "'$($want.Trim())' after $(Format-Num $swf.Elapsed.TotalSeconds) s" }
            }
            else {
                $a = Send-Lab $name $line
                if ($a -notmatch '^(ok|mode=)') { $err = $a } else { $info = $a }
            }
        } catch {
            $err = "line not understood ($($_.Exception.Message))"
        }
        $report.Add(('  {0} [{1,5}] {2}{3}' -f $name, (Get-RunTick $name $mode $tick0), $line, $(if ($err) { "  -> FAILED: $err" } elseif ($info) { "  -> $info" } else { '' })))
        if ($err) { return "line ${lineNo} '$line': $err" }
    }
    return ''
}

# ---------------------------------------------------------------- one run of the probe
function Invoke-RunCore([string[]]$testNames, [string[]]$busyNames, [string]$mode, [string]$tag, [string]$scenario, [string]$recFrom) {
    $label = if ($mode -eq 'rec') { 'rec' } else { $tag }
    if ($mode -ne 'none') {
        if ($Session -notmatch '^[A-Za-z0-9-]{1,24}$') { throw "-Session: letters, digits and '-' only (it is part of the probe's file names)" }
        if ($label -notmatch '^[A-Za-z0-9-]{1,24}$' -or $label -eq 'events' -or ($mode -eq 'play' -and $label -eq 'rec')) { throw "-Tag: letters, digits and '-' only, not 'rec' or 'events'" }
    }
    $scnFile = ''
    if ($scenario) {
        $scnFile = if (Test-Path -LiteralPath $scenario -PathType Leaf) { (Resolve-Path -LiteralPath $scenario).Path } else { Join-Path $scnDir "$scenario.scn" }
        if (-not (Test-Path -LiteralPath $scnFile -PathType Leaf)) { throw "no scenario file $scnFile" }
    }
    foreach ($n in $busyNames) { if ($testNames -contains $n) { throw "instance $n is both under test and busy" } }
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $all = @($busyNames) + @($testNames)
    $report.Add("coop_lab run ${stamp}: instances $($testNames -join ', ')$(if ($busyNames.Count) { "; busy with the mission meanwhile: $($busyNames -join ', ')" }), fixture $Fixture, mode $mode, session '$Session', tag '$label', scenario '$scenario', $Ticks ticks")
    $state = @{}
    foreach ($n in $all) { $state[$n] = @{ Pid = 0; Fail = @(); Ticks = -1; Tick0 = -1; Tempo = -1.0; Slow = $false; Done = $false; BusyTick0 = -1; BusyTicks = -1; Stall = $null; CoopStat = '' } }
    $started = @()
    try {
        foreach ($n in $all) { if (-not $NoReset) { $report.Add((Reset-Saves $n $Fixture)) } }
        # the recording's files: the probe's events and hashes, or (-Coop 1) the co-op module's commands and its
        # execution log (coop_test, WP-10a)
        $recLeaves = if ($script:CoopMode) { @("coop_${Session}_cmds.txt", "coop_${Session}_rec_exec.txt") } else { @("coop_${Session}_events.txt", "coop_${Session}_rec_hash.txt") }
        foreach ($n in $testNames) {
            if ($mode -eq 'none') { continue }
            $hd = Assert-Inside (Get-HarnessDir $n)
            New-Item -ItemType Directory -Force $hd | Out-Null
            # an earlier run's files under this name would be compared if this run never started
            $old = @('hash', 'dump', 'rand', 'orders', 'run', 'exec' | ForEach-Object { Join-Path $hd "coop_${Session}_${label}_$_.txt" })
            if ($mode -eq 'rec') { $old += (Join-Path $hd $recLeaves[0]) }
            Remove-Listed $old
            if ($mode -eq 'play' -and $recFrom -and $recFrom -ne $n) {
                foreach ($leaf in $recLeaves) {
                    $srcFile = Join-Path (Get-HarnessDir $recFrom) $leaf
                    if (-not (Test-Path -LiteralPath $srcFile)) { throw "no recording '$Session' in instance $recFrom ($srcFile)" }
                    Copy-Item -LiteralPath $srcFile -Destination (Assert-Inside (Join-Path $hd $leaf)) -Force
                }
                $report.Add("$n replays the recording made in ${recFrom}: $($recLeaves -join ', ') copied to $hd")
            }
            if ($mode -eq 'play' -and -not (Test-Path -LiteralPath (Join-Path $hd $recLeaves[0]))) { throw "no recording '$Session' in instance $n ($hd) - record first, or name the recording's instance with -RecFrom" }
        }
        # the busy instances first: their mission runs while the instances under test start, load and play
        foreach ($n in $busyNames) {
            $p = Start-Instance $n; $started += $n; $state[$n].Pid = $p.Id
            $report.Add("started $n PID=$($p.Id) (busy)")
        }
        foreach ($n in $busyNames) {
            $err = Enter-Mission $n
            if ($err) { $state[$n].Fail += $err; continue }
            $state[$n].BusyTick0 = Get-Tick $n
            $report.Add("$n (busy) plays from tick $($state[$n].BusyTick0)")
        }
        foreach ($n in $testNames) {
            $p = Start-Instance $n; $started += $n; $state[$n].Pid = $p.Id
            $report.Add("started $n PID=$($p.Id)")
        }
        foreach ($n in $testNames) {
            $s = $state[$n]
            $err = Wait-MainMenu $n
            if (-not $err -and $mode -ne 'none' -and $script:CoopMode) {
                # -Coop 1: the probe is not installed (WP-00); the co-op module records and replays (coop_test, WP-10a).
                # Armed in the main menu: the session's tick 0 is the first tick of the loaded level. -Camera local: the
                # replay keeps this instance's camera instead of the recording's
                $arm = if ($mode -eq 'rec') { Send-Lab $n "co rec $Session" } else { Send-Lab $n ("co play $Session $label" + $(if ($Camera -eq 'local') { ' cam=local' } else { '' })) }
                $report.Add("$n $arm")
                if ($arm -notmatch '^ok armed') { $err = "the co-op module did not arm: $arm" }
            }
            elseif (-not $err -and $mode -ne 'none') {
                # armed in the main menu: the session's tick 0 is the first engine tick of the loaded level
                $report.Add("$n $(Send-Lab $n "coop isolate $Isolate"); $(Send-Lab $n "coop dumpevery $DumpEvery")")
                if ($Camera -and $mode -eq 'play') { $report.Add("$n $(Send-Lab $n "coop camera $Camera")") }
                $arm = if ($mode -eq 'rec') { Send-Lab $n "coop rec $Session" } else { Send-Lab $n "coop play $Session $label" }
                $report.Add("$n $arm")
                if ($arm -notmatch '^ok armed') { $err = "the probe did not arm: $arm" }
            }
            if (-not $err) { $err = Enter-FromMenu $n }
            if ($err) { $s.Fail += $err; continue }
            $s.Tick0 = Get-Tick $n
            $report.Add("$n plays from engine tick $($s.Tick0): $(Send-Lab $n 'stat' 5000)")
        }
        # the tempo at the start, all instances at once (docs\COOP_PLAN.md section 6.1): below the threshold, a run
        # that then lacks ticks is DEFERRED, not failed
        $live = @($all | Where-Object { $state[$_].Fail.Count -eq 0 })
        if ($live.Count) {
            $rates = Measure-TickRate $live 3
            foreach ($n in $live) {
                $state[$n].Tempo = $rates[$n]; $state[$n].Slow = ($rates[$n] -lt $MinTickRate)
                $report.Add(('{0} tempo at the start: {1} ticks/s{2}' -f $n, (Format-Num $rates[$n]), $(if ($state[$n].Slow) { " - BELOW the threshold $MinTickRate" } else { '' })))
            }
        }
        foreach ($n in $testNames) {
            $s = $state[$n]
            if ($s.Fail.Count -or -not $scnFile) { continue }
            $report.Add("$n scenario $scnFile")
            $err = Invoke-Scenario $n $scnFile $mode $report
            if ($err) { $s.Fail += "scenario: $err" }
        }
        # wait for the ticks; the busy instances get a camera key now and then (as in -Smoke)
        $limit = [Diagnostics.Stopwatch]::StartNew()
        $limitSec = [int]($Ticks / $nominalTickRate * 3 + 90)
        $round = 0
        $arrows = @('0xCD', '0xD0', '0xCB', '0xC8')
        foreach ($n in $testNames) { $state[$n].Stall = [Diagnostics.Stopwatch]::StartNew() }
        while ($true) {
            $open = @($testNames | Where-Object { $state[$_].Fail.Count -eq 0 -and -not $state[$_].Done })
            if ($open.Count -eq 0) { break }
            foreach ($n in $open) {
                $s = $state[$n]
                if (-not (Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)) { $s.Fail += "the process ended at tick $($s.Ticks)"; continue }
                $t = Get-RunTick $n $mode $s.Tick0
                if ($t -ge 0 -and $t -ne $s.Ticks) { $s.Ticks = $t; $s.Stall.Restart() }
                if ($s.Ticks -ge $Ticks) { $s.Done = $true }
                elseif ($s.Stall.Elapsed.TotalSeconds -gt 30) { $s.Fail += "no tick for 30 s at tick $($s.Ticks) of $Ticks (mission over, or a window is open?)" }
                elseif ($limit.Elapsed.TotalSeconds -gt $limitSec) { $s.Fail += "only $($s.Ticks) of $Ticks ticks in $limitSec s" }
            }
            $round++
            if (($round % 10) -eq 0) {
                foreach ($n in $busyNames) { if ($state[$n].Fail.Count -eq 0) { [void](Send-Lab $n ("key {0} 300" -f $arrows[([int]($round / 10)) % 4]) 5000) } }
            }
            Start-Sleep -Milliseconds 1000
        }
        foreach ($n in $testNames) {
            $s = $state[$n]
            if (-not (Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)) { continue }
            if ($mode -ne 'none' -and $script:CoopMode) {
                $s.CoopStat = Send-Lab $n 'co session' 5000
                $report.Add("$n end: $($s.CoopStat)")
                $report.Add("$n $(Send-Lab $n 'co tr' 5000)")
                $report.Add("$n $(Send-Lab $n 'co stop' 8000)")
            }
            elseif ($mode -ne 'none') {
                $s.CoopStat = Send-Lab $n 'coop stat' 5000
                $report.Add("$n end: $($s.CoopStat)")
                $report.Add("$n $(Send-Lab $n 'coop stop' 8000)")
            }
            $report.Add("$n stat: $(Send-Lab $n 'stat' 5000)")
        }
        foreach ($n in $busyNames) {
            $s = $state[$n]
            if ($s.Fail.Count) { continue }
            if (-not (Get-Process -Id $s.Pid -ErrorAction SilentlyContinue)) { $s.Fail += 'the busy instance ended during the run'; continue }
            $s.BusyTicks = (Get-Tick $n) - $s.BusyTick0
            $report.Add("$n (busy) played $($s.BusyTicks) ticks meanwhile; stat: $(Send-Lab $n 'stat' 5000)")
            if ($s.BusyTicks -lt 100) { $s.Fail += "the busy instance played only $($s.BusyTicks) ticks" }
        }
        foreach ($n in $all) {
            # silence (docs\COOP_PLAN.md section 9.4): no audio session of the instance - checked, never muted
            if ($state[$n].Pid -and (Get-Process -Id $state[$n].Pid -ErrorAction SilentlyContinue)) {
                $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId $state[$n].Pid -Seconds 2 | Out-String).Trim()
                $report.Add("$n audio: $audio")
                if ($audio -notmatch 'no audio session') { $state[$n].Fail += "audio: $audio" }
            }
            $log = @(Read-MirrorLog $n)
            foreach ($pattern in @('File open FAILED', 'EXCEPTION ', 'LAB path OUTSIDE', '\[ERROR\]')) {
                $hits = @($log | Where-Object { $_ -match $pattern })
                if ($hits.Count -gt 0) { $state[$n].Fail += "log: $($hits.Count) x '$pattern' (first: $($hits[0]))" }
            }
            foreach ($l in @($log | Where-Object { $_ -match 'COOP PROBE: (record|replay) session|Coop: test - (record|replay) session|Coop: test - replay: |Coop: cmd - (RHGame|swing|tick \d+)' } | Select-Object -First 60)) { $report.Add("  $n| $l") }
            Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $n) 'SherwoodFix.log') -Destination (Join-Path $labOut "run_${stamp}_$n.log") -Force -ErrorAction SilentlyContinue
        }
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        foreach ($n in $all) { $state[$n].Fail += "script error: $($_.Exception.Message)" }
    } finally {
        if (-not $Keep) { foreach ($n in $started) { $report.Add((Stop-Instance $n)) } }
    }
    foreach ($n in $testNames) {
        $s = $state[$n]
        $line = 'RUN {0} ({1} {2}/{3}): {4} - {5} ticks, tempo at the start {6} ticks/s{7}' -f $n, $mode, $Session, $label, $(if ($s.Fail.Count) { 'NOT DONE' } else { 'done' }), $s.Ticks, (Format-Num $s.Tempo), $(if ($s.Slow) { ' (SLOW)' } else { '' })
        if ($s.Fail.Count) { $line += ': ' + ($s.Fail -join '; ') }
        $report.Add($line)
        if ($mode -ne 'none') {
            # what -Verdict needs to tell "too slow to tell" from "failed"
            $info = @("session=$Session", "tag=$label", "mode=$mode", "instance=$n", "fixture=$Fixture", "scenario=$scenario", "ticks=$($s.Ticks)", "wanted=$Ticks",
                      "tempo=$(Format-Num $s.Tempo)", "min_tick_rate=$MinTickRate", "slow=$(if ($s.Slow) { 1 } else { 0 })", "busy=$($busyNames -join ',')",
                      "date=$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')", "fail=$($s.Fail -join '; ')", "end=$($s.CoopStat)")
            Set-Content -LiteralPath (Assert-Inside (Join-Path (Get-HarnessDir $n) "coop_${Session}_${label}_run.txt")) -Value $info -Encoding ascii
        }
    }
    foreach ($n in $busyNames) {
        $s = $state[$n]
        $report.Add(('BUSY {0}: {1} - {2} ticks meanwhile, tempo at the start {3} ticks/s{4}' -f $n, $(if ($s.Fail.Count) { 'FAILED' } else { 'ok' }), $s.BusyTicks, (Format-Num $s.Tempo), $(if ($s.Fail.Count) { ': ' + ($s.Fail -join '; ') } else { '' })))
    }
    $file = Join-Path $labOut "run_${stamp}_${Session}_$label.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    return @{ State = $state; Report = $report; File = $file }
}
function Write-RunSummary($run) {
    foreach ($l in @($run.Report | Where-Object { $_ -match '^(RUN|BUSY|ERROR)' })) { Write-Output $l }
    Write-Output "  ($($run.File))"
    if (@($run.State.Values | Where-Object { $_.Fail.Count }).Count) { $script:exitCode = 1 }
}

# ---------------------------------------------------------------- verdict
function Read-RunInfo([string]$name, [string]$session, [string]$tag) {
    $info = @{}
    $f = Join-Path (Get-HarnessDir $name) "coop_${session}_${tag}_run.txt"
    if (Test-Path -LiteralPath $f) { foreach ($l in @(Get-Content -LiteralPath $f)) { if ($l -match '^(\w+)=(.*)$') { $info[$matches[1]] = $matches[2] } } }
    return $info
}
# Two runs compared tick by tick (tools\coop_compare.py --verdict). Returns @{ Verdict; Text }:
#   PASS | FAIL tick N | FAIL only K of N ticks | DEFERRED ... (too few ticks and a run's tempo was below the threshold)
function Get-Verdict([string]$nameA, [string]$nameB, [string]$session, [string]$tagA, [string]$tagB, [int]$minTicks) {
    $py = Get-Command python -ErrorAction SilentlyContinue
    if (-not $py) { throw 'python is not in PATH (tools\coop_compare.py needs it)' }
    $argList = @($compare, $session, $tagA, $tagB, '--dir-a', (Get-HarnessDir $nameA), '--dir-b', (Get-HarnessDir $nameB), '--verdict', '--min-ticks', "$minTicks")
    if ($SessionB) { $argList += @('--name-b', $SessionB) }
    if ($Fields) { $argList += @('--keys', $Fields) }
    if (-not $Strict) { $argList += '--cosmetic-ok' }
    $text = @(& $py.Source @argList | ForEach-Object { "$_" })
    $last = if ($text.Count) { $text[-1].Trim() } else { '' }
    $verdict = 'FAIL (no verdict from coop_compare.py)'
    if ($last -eq 'PASS' -or $last -match '^FAIL tick \d+$') { $verdict = $last }
    $cos = @($text | Where-Object { $_ -match '^\s+cosmetic only: (\d+) ticks' } | Select-Object -First 1)
    if ($last -eq 'PASS' -and $cos.Count -and $cos[0] -match 'cosmetic only: (\d+) ticks') { $verdict = "PASS ($($matches[1]) ticks differ only in the drawn-frame fade)" }
    elseif ($last -match '^SHORT (\d+)$') {
        $have = [int]$matches[1]
        $slow = @()
        foreach ($side in @(@($nameA, $tagA, $session), @($nameB, $tagB, $(if ($SessionB) { $SessionB } else { $session })))) {
            $info = Read-RunInfo $side[0] $side[2] $side[1]
            if ($info['slow'] -eq '1') { $slow += "$($side[0])/$($side[1]) $($info['tempo']) ticks/s" }
        }
        $verdict = if ($slow.Count) { "DEFERRED ($have of $minTicks ticks; the tempo was below the threshold: $($slow -join ', '))" } else { "FAIL only $have of $minTicks ticks" }
    }
    return @{ Verdict = $verdict; Text = $text }
}
# The co-op module's execution logs (coop_<s>_<tag>_exec.txt, coop_test of WP-10a) of two runs: X lines = the commands
# as executed (tick, player, number, the event, the view, the world point, the CmdEvent's hash), R lines = what each did
# (ScreenToWorld answers, swing results, the listeners' events, the selection after it, the cursor mode), N lines =
# trials (Tick block, dialogs in a phase). Compared over the ticks both runs played ("# end ticks=N"). The verdict is
# on the X lines (the replay executed exactly the recorded commands at the same ticks); R and N are reported.
function Read-ExecLog([string]$file) {
    $log = @{ X = New-Object System.Collections.Generic.List[object]; R = New-Object System.Collections.Generic.List[object]; N = New-Object System.Collections.Generic.List[object]; End = -1; Last = -1 }
    foreach ($l in [IO.File]::ReadAllLines($file)) {
        if ($l -match '^# end ticks=(\d+)') { $log.End = [int]$matches[1]; continue }
        if ($l -match '^([XRN]) (\d+) ') {
            $t = [int]$matches[2]
            $log[$matches[1]].Add([pscustomobject]@{ Tick = $t; Line = $l })
            if ($t -gt $log.Last) { $log.Last = $t }
        }
    }
    return $log
}
function Get-CoopVerdict([string]$nameA, [string]$nameB, [string]$session, [string]$tagA, [string]$tagB) {
    $fa = Join-Path (Get-HarnessDir $nameA) "coop_${session}_${tagA}_exec.txt"
    $fb = Join-Path (Get-HarnessDir $nameB) "coop_${session}_${tagB}_exec.txt"
    foreach ($f in @($fa, $fb)) { if (-not (Test-Path -LiteralPath $f)) { throw "no execution log $f" } }
    $a = Read-ExecLog $fa; $b = Read-ExecLog $fb
    $endA = if ($a.End -ge 0) { $a.End } else { $a.Last + 1 }
    $endB = if ($b.End -ge 0) { $b.End } else { $b.Last + 1 }
    $limit = [Math]::Min($endA, $endB)
    $text = New-Object System.Collections.Generic.List[string]
    $text.Add("A: $fa ($endA ticks, $($a.X.Count) X / $($a.R.Count) R / $($a.N.Count) N lines)")
    $text.Add("B: $fb ($endB ticks, $($b.X.Count) X / $($b.R.Count) R / $($b.N.Count) N lines)")
    $text.Add("compared: the lines of ticks 0..$($limit - 1)")
    $result = @{}
    foreach ($kind in @('X', 'R', 'N')) {
        $la = @($a[$kind] | Where-Object { $_.Tick -lt $limit } | ForEach-Object { $_.Line })
        $lb = @($b[$kind] | Where-Object { $_.Tick -lt $limit } | ForEach-Object { $_.Line })
        $first = -1
        for ($i = 0; $i -lt [Math]::Max($la.Count, $lb.Count); $i++) {
            $x = if ($i -lt $la.Count) { $la[$i] } else { '(none)' }; $y = if ($i -lt $lb.Count) { $lb[$i] } else { '(none)' }
            if ($x -ne $y) { $first = $i; break }
        }
        $result[$kind] = @{ A = $la.Count; B = $lb.Count; First = $first }
        if ($first -lt 0) { $text.Add(("{0} lines: {1} = {2} - EQUAL" -f $kind, $la.Count, $lb.Count)) }
        else {
            $text.Add(("{0} lines: {1} / {2} - the first difference at line {3}:" -f $kind, $la.Count, $lb.Count, $first))
            $text.Add("  A: $(if ($first -lt $la.Count) { $la[$first] } else { '(none)' })")
            $text.Add("  B: $(if ($first -lt $lb.Count) { $lb[$first] } else { '(none)' })")
        }
    }
    $sw = @($a.R | Where-Object { $_.Tick -lt $limit -and $_.Line -match ' sw=\d' } | ForEach-Object { if ($_.Line -match ' sw=(\S+)') { "tick $($_.Tick): $($matches[1])" } })
    $text.Add("swing recognitions in A's R lines: $($sw.Count)$(if ($sw.Count) { ' - ' + ($sw -join '; ') })")
    $verdict = if ($result.X.A -eq 0) { 'FAIL (no executed command to compare)' }
               elseif ($result.X.First -ge 0) { "FAIL X line $($result.X.First)" }
               elseif ($result.R.First -ge 0) { "PASS (the commands executed equal: $($result.X.A) X lines; the results differ from R line $($result.R.First))" }
               else { "PASS ($($result.X.A) X lines and $($result.R.A) R lines equal)" }
    return @{ Verdict = $verdict; Text = $text }
}

function Invoke-Verdict {
    if (-not $Session) { throw '-Verdict needs -Session <name>' }
    $names = @(Get-NameList)
    $tags = @(Get-ListOf $(if ($Tags) { $Tags } else { 'rec,play' }))
    $nameA = $names[0]; $nameB = if ($names.Count -gt 1) { $names[1] } else { $names[0] }
    $tagA = $tags[0];   $tagB = if ($tags.Count -gt 1) { $tags[1] } else { $tags[0] }
    if ($nameA -eq $nameB -and $tagA -eq $tagB) { throw '-Verdict: one instance and one tag - nothing to compare (two -Names or two -Tags)' }
    if ($script:CoopMode) {
        $v = Get-CoopVerdict $nameA $nameB $Session $tagA $tagB
        New-Item -ItemType Directory -Force $labOut | Out-Null
        $file = Join-Path $labOut ("verdict_{0}_{1}_{2}{3}-{4}{5}_exec.txt" -f (Get-Date -Format 'yyyyMMdd_HHmmss'), $Session, $nameA, $tagA, $nameB, $tagB)
        $head = "coop_lab verdict (co-op module, execution logs): session '$Session', $nameA/$tagA against $nameB/$tagB"
        Set-Content -LiteralPath $file -Value (@($head) + @($v.Text) + @("VERDICT: $($v.Verdict)")) -Encoding utf8
        Write-Output $head
        foreach ($l in $v.Text) { Write-Output $l }
        Write-Output "  ($file)"
        Write-Output $v.Verdict
        if ($v.Verdict -like 'FAIL*') { $script:exitCode = 1 }
        return
    }
    $v = Get-Verdict $nameA $nameB $Session $tagA $tagB $MinTicks
    # WP-21b: the core of the full hash, tick by tick, when both runs wrote it (SHERWOODFIX_COOP_DEEPEVERY / co deepevery)
    $sessB = if ($SessionB) { $SessionB } else { $Session }
    $dc = Compare-DeepCore (Join-Path (Get-HarnessDir $nameA) "coop_${Session}_${tagA}_deep.txt") (Join-Path (Get-HarnessDir $nameB) "coop_${sessB}_${tagB}_deep.txt")
    $body = @($v.Text | Select-Object -SkipLast 1)
    $lc = Compare-HashColumn (Join-Path (Get-HarnessDir $nameA) "coop_${Session}_${tagA}_hash.txt") (Join-Path (Get-HarnessDir $nameB) "coop_${sessB}_${tagB}_hash.txt") 'light'
    if ($lc) {
        $body += 'the light hash (light=, the lockstep hash of every tick without the core):'
        $body += $lc.Text
        if ($lc.Fail -and $v.Verdict -like 'PASS*') { $v.Verdict = "FAIL light tick $($lc.First)" }
        elseif ($v.Verdict -like 'PASS*') { $v.Verdict += "; the light hash equal in $($lc.Common) ticks" }
    }
    if ($dc) {
        $body += $dc.Text
        if ($dc.Fail -and $v.Verdict -like 'PASS*') { $v.Verdict = "FAIL core tick $($dc.First)" }
        elseif ($v.Verdict -like 'PASS*') { $v.Verdict += "; the core of the full hash equal in $($dc.Common) ticks" }
    }
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $file = Join-Path $labOut ("verdict_{0}_{1}_{2}{3}-{4}{5}{6}.txt" -f (Get-Date -Format 'yyyyMMdd_HHmmss'), $Session, $nameA, $tagA, $nameB, $(if ($SessionB) { "$SessionB-" } else { '' }), $tagB)
    $head = "coop_lab verdict: session '$Session'$(if ($SessionB) { " (B: '$SessionB')" }), $nameA/$tagA against $nameB/$tagB, at least $MinTicks ticks"
    Set-Content -LiteralPath $file -Value (@($head) + $body + @("VERDICT: $($v.Verdict)")) -Encoding utf8
    Write-Output $head
    foreach ($l in $body) { Write-Output $l }
    Write-Output "  ($file)"
    Write-Output $v.Verdict
    if ($v.Verdict -like 'FAIL*') { $script:exitCode = 1 } elseif ($v.Verdict -like 'DEFERRED*') { $script:exitCode = 3 }
}

# ---------------------------------------------------------------- two instances in lockstep over the network (WP-21b)
# The core of the full hash of two runs (coop_<s>_<tag>_deep.txt of coop_hash: "<tick> <total> core=..."), tick by tick.
# $null when a file is missing; else @{ Text; Fail; First; Common }.
function Compare-DeepCore([string]$fa, [string]$fb) {
    if (-not (Test-Path -LiteralPath $fa) -or -not (Test-Path -LiteralPath $fb)) { return $null }
    $read = {
        param($f)
        $h = @{}
        foreach ($l in [IO.File]::ReadLines($f)) { if ($l -match '^(\d+) [0-9A-F]+ core=([0-9A-F]+)') { $h[[int]$matches[1]] = $matches[2] } }
        return $h
    }
    $a = & $read $fa; $b = & $read $fb
    $common = @($a.Keys | Where-Object { $b.ContainsKey($_) } | Sort-Object)
    $first = -1; $diff = 0
    foreach ($t in $common) { if ($a[$t] -ne $b[$t]) { $diff++; if ($first -lt 0) { $first = $t } } }
    $text = @("core of the full hash: $fa ($($a.Count) ticks) / $fb ($($b.Count) ticks), common $($common.Count)" + $(if ($common.Count) { " ($($common[0])..$($common[-1]))" } else { '' }))
    if ($common.Count -eq 0) { $text += '  core: no common tick'; return @{ Text = $text; Fail = $true; First = -1; Common = 0 } }
    if ($diff) { $text += "  core: $diff of $($common.Count) common ticks DIFFER, the first at tick $first ($($a[$first]) vs $($b[$first]))" }
    else { $text += "  core: identical in all $($common.Count) common ticks" }
    return @{ Text = $text; Fail = ($diff -gt 0); First = $first; Common = $common.Count }
}
# One "key=value" column of two hash files (coop_<s>_<tag>_hash.txt), tick by tick - the light hash (light=) is not among
# the keys tools\coop_compare.py computes (its --keys only selects from its own list). $null when a file is missing.
function Compare-HashColumn([string]$fa, [string]$fb, [string]$key) {
    if (-not (Test-Path -LiteralPath $fa) -or -not (Test-Path -LiteralPath $fb)) { return $null }
    $read = {
        param($f)
        $h = @{}
        foreach ($l in [IO.File]::ReadLines($f)) { if ($l -match "^(\d+) .* $key=(\S+)") { $h[[int]$matches[1]] = $matches[2] } }
        return $h
    }
    $a = & $read $fa; $b = & $read $fb
    if ($a.Count -eq 0 -or $b.Count -eq 0) { return $null }      # a file without that column (the probe's): not compared
    $common = @($a.Keys | Where-Object { $b.ContainsKey($_) } | Sort-Object)
    $first = -1; $diff = 0
    foreach ($t in $common) { if ($a[$t] -ne $b[$t]) { $diff++; if ($first -lt 0) { $first = $t } } }
    $text = @("  ${key}: " + $(if ($common.Count -eq 0) { 'no common tick' } elseif ($diff) { "$diff of $($common.Count) common ticks DIFFER, the first at tick $first ($($a[$first]) vs $($b[$first]))" } else { "identical in all $($common.Count) common ticks ($($common[0])..$($common[-1]))" }))
    return @{ Text = $text; Fail = ($diff -gt 0 -or $common.Count -eq 0); First = $first; Common = $common.Count }
}
function Get-CoField([string]$text, [string]$key) {
    if ($text -match "(?:^| )$key=(\S+)") { return $matches[1] }
    return ''
}
# Sends $cmd to $name until $ok says yes or $seconds pass. Returns @{ Ok; Text }.
function Wait-Answer([string]$name, [string]$cmd, [scriptblock]$ok, [int]$seconds) {
    $sw = [Diagnostics.Stopwatch]::StartNew(); $last = ''
    while ($sw.Elapsed.TotalSeconds -lt $seconds) {
        $last = Send-Lab $name $cmd 5000
        if (& $ok $last) { return @{ Ok = $true; Text = $last } }
        Start-Sleep -Milliseconds 300
    }
    return @{ Ok = $false; Text = $last }
}
# WP-21c (A2.2, A2.3): the gate's waits of one run from its coop_<s>_<tag>_ls.txt ("<epoch tick> <hash> ... st=<session tick>
# ... w=<ms> ... b=<catch-up>"). $events: @{ At = session tick; Ms = the stall / freeze; Name }. Lines: the totals outside the
# events' windows (from the event to Ms/40 + 75 ticks after it) and, per event, the first tick that waited >= 300 ms, how long,
# how many ticks after the event tick it came, and how many ticks after it still waited > 40 ms (the catching up).
function Get-WaitStats([string]$file, $events, [string]$who) {
    $out = New-Object System.Collections.Generic.List[string]
    if (-not (Test-Path -LiteralPath $file)) { $out.Add("${who}: no $file"); return ,$out }
    $rows = New-Object System.Collections.Generic.List[object]
    foreach ($l in [IO.File]::ReadLines($file)) {
        if ($l -match '^(\d+) [0-9A-F]{16} .* st=(\d+) D=(\d+) w=(\d+) a=(-?\d+) nf=(\d) b=(\d) cu=(\d)') {
            $rows.Add([pscustomobject]@{ T = [int]$matches[1]; St = [int]$matches[2]; D = [int]$matches[3]; W = [int]$matches[4]; B = [int]$matches[7] })
        }
    }
    $inEvent = { param($st) foreach ($ev in $events) { if ($st -ge $ev.At - 2 -and $st -le $ev.At + [int]($ev.Ms / 40) + 75) { return $true } }; return $false }
    $all = @($rows | Where-Object { -not (& $inEvent $_.St) })
    $late = @($all | Where-Object { $_.W -gt 40 }).Count
    $waited = @($all | Where-Object { $_.W -gt 0 }).Count
    $maxW = ($all | Measure-Object -Property W -Maximum).Maximum
    $pct = if ($all.Count) { 100.0 * $late / $all.Count } else { 0 }
    $out.Add(('{0}: {1} ticks ({2} outside the events): waited {3}, late > 40 ms {4} = {5}%, max {6} ms; catch-up ticks (b=1) {7}' -f $who, $rows.Count, $all.Count,
              $waited, $late, (Format-Num $pct 2), $maxW, @($rows | Where-Object { $_.B -eq 1 }).Count))
    foreach ($ev in $events) {
        $win = @($rows | Where-Object { $_.St -ge $ev.At - 2 -and $_.St -le $ev.At + [int]($ev.Ms / 40) + 75 })
        $big = @($win | Where-Object { $_.W -ge 300 } | Select-Object -First 1)
        if (-not $big.Count) { $out.Add(('{0}:   {1} at session tick {2}: no wait >= 300 ms in the window ({3} ticks, max {4} ms)' -f $who, $ev.Name, $ev.At, $win.Count, ($win | Measure-Object -Property W -Maximum).Maximum)); continue }
        $after = @($win | Where-Object { $_.St -gt $big[0].St -and $_.W -gt 40 }).Count
        $cu = @($win | Where-Object { $_.B -eq 1 }).Count
        $out.Add(('{0}:   {1} at session tick {2}: first long wait at tick {3} (+{4}) - {5} ms; after it {6} ticks still waited > 40 ms; catch-up ticks {7}; D {8}' -f
                  $who, $ev.Name, $ev.At, $big[0].St, ($big[0].St - $ev.At), $big[0].W, $after, $cu, $big[0].D))
    }
    return ,$out
}
function ConvertTo-EnvTable([string]$text) {
    $t = @{}
    foreach ($kv in @($text -split ';' | Where-Object { $_.Trim() })) {
        $k, $v = $kv.Split('=', 2)
        if ($k.Trim() -notmatch '^SHERWOODFIX_[A-Z0-9_]+$') { throw "not a SHERWOODFIX_ variable: '$kv'" }
        $t[$k.Trim()] = $(if ($null -eq $v -or $v -eq '') { $null } else { $v })
    }
    return $t
}
# A2.1 (docs\COOP_PLAN.md section 7, WP-21b): the host replays a recording, the client executes the host's commands from the
# lockstep's frames; both load the same slot from the main menu with "co load <slot> hold" and "co go"; the epoch begins with
# SYNC_READY / SYNC_GO. Optional: a wrong password first (-BadPassword), stalls (-Stalls), the client's process ended at the
# end (-KillClient). One report: tools\out\coop\lab\pair_<stamp>_<session>_<tag>.txt.
# ---------------------------------------------------------------- WP-50: the F10 page "KOOPERACJA"
# DirectInput scan codes of what the page's text rows take (letters of the US layout, digits, '.', '-', space)
$script:PanelKeys = @{ '1' = 0x02; '2' = 0x03; '3' = 0x04; '4' = 0x05; '5' = 0x06; '6' = 0x07; '7' = 0x08; '8' = 0x09; '9' = 0x0A; '0' = 0x0B
    '-' = 0x0C; '.' = 0x34; ' ' = 0x39; 'q' = 0x10; 'w' = 0x11; 'e' = 0x12; 'r' = 0x13; 't' = 0x14; 'y' = 0x15; 'u' = 0x16; 'i' = 0x17
    'o' = 0x18; 'p' = 0x19; 'a' = 0x1E; 's' = 0x1F; 'd' = 0x20; 'f' = 0x21; 'g' = 0x22; 'h' = 0x23; 'j' = 0x24; 'k' = 0x25; 'l' = 0x26
    'z' = 0x2C; 'x' = 0x2D; 'c' = 0x2E; 'v' = 0x2F; 'b' = 0x30; 'n' = 0x31; 'm' = 0x32 }
function Hide-Pw([string]$text, [string]$pw) {
    if ($pw) { return [regex]::Replace($text, [regex]::Escape($pw), '<haslo>', 'IgnoreCase') }
    return $text
}
# the page's selection to its row (coop_ui's numbering; the arrows skip the read-only rows)
function Invoke-PanelGo([string]$name, [int]$row) {
    for ($k = 0; $k -lt 24; $k++) {
        $st = Send-Lab $name 'settings state'
        if ($st -notmatch ' sel=(\d+) ') { return $false }
        if ([int]$matches[1] -eq $row) { return $true }
        [void](Send-Lab $name 'settings down')
    }
    return $false
}
# a text row typed as a player does: Enter on it (the right arrow), Delete (all of it), the text key by key, Enter - the
# harness's keys go the game's DirectInput way into the panel (settings_menu's filter). '' = done, else what went wrong
function Invoke-PanelType([string]$name, [int]$row, [string]$text) {
    if (-not (Invoke-PanelGo $name $row)) { return "no row $row" }
    $a = Send-Lab $name 'settings right'
    if ($a -notmatch " edit=$row ") { return "row $row did not begin its text" }
    [void](Send-Lab $name 'key 0xD3')
    foreach ($c in $text.ToLowerInvariant().ToCharArray()) {
        $k = $script:PanelKeys[[string]$c]
        if ($null -eq $k) { return "no key for one of the characters" }
        [void](Send-Lab $name ('key 0x{0:X2}' -f $k))
    }
    [void](Send-Lab $name 'key 0x1C')
    $st = Send-Lab $name 'settings state'
    if ($st -notmatch ' edit=-1 ') { return "row $row still typed after Enter" }
    return ''
}

function Invoke-PanelShots {
    $names = @(Get-NameList)
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab panelshots ${stamp} (tag $ShotTag): $($names -join ',')$(if ($script:CoopMode) { ', co-op on (SHERWOODFIX_COOP=1)' } else { '' })")
    $started = @()
    try {
        foreach ($n in $names) { $p = Start-Instance $n; $started += $n; $report.Add("started $n PID=$($p.Id)") }
        foreach ($n in $names) { $err = Wait-MainMenu $n; if ($err) { throw "${n}: $err" } }
        $i = 0
        foreach ($n in $names) {
            $report.Add("$n settings open: $(Send-Lab $n 'settings open')")
            Start-Sleep -Milliseconds 500
            $report.Add("$n shotout p1: $(Send-Lab $n "shotout panel_${ShotTag}_${n}_p1" 8000)")
            $pg = Send-Lab $n 'settings page'
            if ($pg -match 'page=coop') {
                if ($i -eq 1) {
                    [void](Invoke-PanelGo $n 1)
                    $report.Add("$n role (live in the main menu): $(Send-Lab $n 'settings right')")
                }
                Start-Sleep -Milliseconds 500
                $report.Add("$n page KOOPERACJA: $(Send-Lab $n 'settings state')")
                $report.Add("$n shotout p2: $(Send-Lab $n "shotout panel_${ShotTag}_${n}_p2" 8000)")
                [void](Send-Lab $n 'settings page')
            } else {
                $report.Add("$n no page KOOPERACJA (a public build): $pg")
            }
            $report.Add("$n settings close: $(Send-Lab $n 'settings close')")
            $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId (@(Get-InstanceProcs $n)[0].Id) -Seconds 2 | Out-String).Trim()
            $report.Add("$n audio: $audio")
            if ($audio -notmatch 'no audio session') { $script:exitCode = 1 }
            $i++
        }
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        $script:exitCode = 1
    } finally {
        foreach ($n in $started) { $report.Add((Stop-Instance $n)) }
    }
    $file = Join-Path $labOut "panelshots_${stamp}_$ShotTag.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    foreach ($l in $report) { Write-Output $l }
    Write-Output "  ($file)"
}

function Invoke-Pair {
    $names = @(Get-NameList)
    if ($names.Count -ne 2) { throw '-Pair needs two instances: -Names HOST,CLIENT' }
    $hn = $names[0]; $cn = $names[1]
    if ($Session -notmatch '^[A-Za-z0-9-]{1,24}$') { throw '-Pair needs -Session (the recording the host replays)' }
    if ($Tag -notmatch '^[A-Za-z0-9-]{1,24}$' -or $Tag -eq 'rec' -or $Tag -eq 'events') { throw "-Tag: letters, digits and '-' only, not 'rec'" }
    $sessC = if ($SessionB) { $SessionB } else { "$Session-c" }
    # WP-22: the host records instead of replaying (-HostRec): its files are coop_<s>_rec_*
    $hostMode = if ($HostRec) { 'rec' } else { 'play' }
    $hostTag = if ($HostRec) { 'rec' } else { $Tag }
    # WP-31a: the client replays its own recording (-ClientPlay) instead of recording
    $clientMode = if ($ClientPlay) { 'play' } else { 'rec' }
    $clientTag = if ($ClientPlay) { $Tag } else { 'rec' }
    $clientNow = $sessC
    if ($sessC -notmatch '^[A-Za-z0-9-]{1,24}$') { throw "-SessionB: letters, digits and '-' only" }
    if ($LoadSlot -notmatch '^[A-Za-z0-9_-]{1,40}$' -or $LoadSlot -eq 'Restart') { throw '-LoadSlot: a slot name of the profile, not Restart' }
    $port = if ($CoopPort -gt 0) { $CoopPort } else { 28100 }
    $pw = if ($Password) { $Password } else { $labPassword }
    $inUse = @(Get-NetTCPConnection -LocalPort $port -ErrorAction SilentlyContinue | Where-Object { $_.State -ne "TimeWait" })
    if ($inUse.Count) { throw "port $port is in use (PID $($inUse[0].OwningProcess)) - another -CoopPort" }
    $script:Coop = '1'; $script:CoopMode = $true
    $hostVars = @{ 'SHERWOODFIX_COOP_ROLE' = 'host'; 'SHERWOODFIX_COOP_PORT' = "$port"; 'SHERWOODFIX_COOP_PASSWORD' = $pw; 'SHERWOODFIX_COOP_ADDR' = $null }
    $clientVars = @{ 'SHERWOODFIX_COOP_ROLE' = 'join'; 'SHERWOODFIX_COOP_PORT' = "$port"; 'SHERWOODFIX_COOP_PASSWORD' = $pw; 'SHERWOODFIX_COOP_ADDR' = '127.0.0.1' }
    # WP-LAN-1: [Coop] AutoSession of both (coop_lan) - the harness sends no network command
    $autoVal = $(if ($Auto) { '1' } else { $null })
    $hostVars['SHERWOODFIX_COOP_AUTO'] = $autoVal; $clientVars['SHERWOODFIX_COOP_AUTO'] = $autoVal
    # WP-50: -Panel - the F10 page starts the flow of -Auto; the host's password, the client's address and password come from it
    $flow = ($Auto -or $Panel)
    if ($Panel) {
        if ($Auto) { throw '-Panel: not with -Auto (the page starts that flow)' }
        $hostVars['SHERWOODFIX_COOP_PASSWORD'] = $null
        $clientVars['SHERWOODFIX_COOP_PASSWORD'] = $null; $clientVars['SHERWOODFIX_COOP_ADDR'] = $null
    }
    $pwShown = ''
    if ($flow -and ($BadPassword -or $JoinAt -gt 0 -or $RestartClientAt -gt 0 -or $Attack)) { throw '-Auto / -Panel: not with -BadPassword, -JoinAt, -RestartClientAt or -Attack' }
    $he = ConvertTo-EnvTable $HostEnv; foreach ($k in $he.Keys) { $hostVars[$k] = $he[$k] }
    $ce = ConvertTo-EnvTable $ClientEnv; foreach ($k in $ce.Keys) { $clientVars[$k] = $ce[$k] }
    $script:InstanceEnv[$hn] = $hostVars
    $script:InstanceEnv[$cn] = $clientVars
    $stallList = @()
    foreach ($x in @($Stalls -split ',' | Where-Object { $_.Trim() })) {
        if ($x.Trim() -notmatch '^(\d+):([A-Za-z0-9_-]+):(\d+)$' -or @($hn, $cn) -notcontains $matches[2]) { throw "-Stalls: T:NAME:MS with NAME $hn or $cn ('$x')" }
        $stallList += [pscustomobject]@{ At = [int]$matches[1]; Who = $matches[2]; Ms = [int]$matches[3]; Done = $false }
    }
    # WP-21c: any "co ..." command at a session tick (co lag, co freeze, co ls delay, co stall ...)
    $actionList = @()
    foreach ($x in @($Actions -split '\|' | Where-Object { $_.Trim() })) {
        if ($x.Trim() -notmatch '^(\d+):([A-Za-z0-9_-]+):(co [A-Za-z0-9 ._-]+)$' -or @($hn, $cn) -notcontains $matches[2]) { throw "-Actions: T:NAME:co ... with NAME $hn or $cn ('$x')" }
        $actionList += [pscustomobject]@{ At = [int]$matches[1]; Who = $matches[2]; Cmd = $matches[3].Trim(); Done = $false; Ms = 0 }
        if ($matches[3] -match '^co (?:stall|freeze) (\d+)') { $actionList[-1].Ms = [int]$matches[1] }
    }
    # WP-31a: a two-player scenario file - "T host|client co ..." per line (# comments)
    if ($PairScenario) {
        $scnFile = Join-Path $PSScriptRoot "coop_scn\$PairScenario.pscn"
        if (-not (Test-Path -LiteralPath $scnFile)) { throw "-PairScenario: $scnFile is missing" }
        foreach ($line in @(Get-Content -LiteralPath $scnFile)) {
            $l = ($line -replace '#.*$', '').Trim()
            if (-not $l) { continue }
            # WP-31b: also "shot NAME" (the harness's frame -> <mirror>\tools\out\harness\NAME.bmp); WP-32: "moveto X Y" and "click"
            # (the harness's pointer in frame pixels - a portrait of the HUD)
            # WP-LAN-1: or "shotout NAME" (the PRESENTED picture - with the co-op status line); WP-50a: or "lupa Z" (the smooth
            # zoom's effective zoom Z - the harness's "lupa")
            # WP-40: or "key 0xNN [MS]" (the harness's key, DirectInput scan code - 0x01 Esc opens the game's Esc menu)
            # R26: or "wheel N" (the harness's mouse wheel, N notches, negative = towards the player: the smooth zoom about the pointer)
            # LAN5: or "down" / "up" (the harness's left button pressed / let go - a drag of the selection frame with "moveto" between)
            # 1.4.1: or "settings open|close|page|up|down|left|right|enter|esc|state" (the F10 panel - its texts in both languages)
            if ($l -notmatch '^(\d+)\s+(host|client)\s+((?:co|shot|shotout|lupa) [A-Za-z0-9 ._,:+-]+|moveto \d+ \d+|cursor|mem 0x[0-9A-Fa-f]+ \d+|click|down|up|key 0x[0-9A-Fa-f]{1,2}(?: \d+)?|wheel -?\d+|settings (?:open|close|page|up|down|left|right|enter|esc|state))$') { throw "-PairScenario ${PairScenario}: not 'T host|client co ...|shot(out) NAME|lupa Z|moveto X Y|click|down|up|key 0xNN [MS]|wheel N|settings WORD': '$line'" }
            $who = if ($matches[2] -eq 'host') { $hn } else { $cn }
            $actionList += [pscustomobject]@{ At = [int]$matches[1]; Who = $who; Cmd = $matches[3].Trim(); Done = $false; Ms = 0 }
        }
        # (the file is in tick order: actions due together fire in its order)
    }
    $attackExe = Join-Path $project 'tools\out\coop\ut_net\Release\coop_attack.exe'
    if ($Attack) {
        if (-not (Test-Path -LiteralPath $attackExe)) { throw "-Attack: $attackExe is missing (cmake --build tools\out\coop\ut_net --target coop_attack)" }
        $hostVars['SHERWOODFIX_COOP_MAXPLAYERS'] = '3'
    }
    $attackDone = $false
    $joined = $false; $restarted = $false
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab pair ${stamp}: host $hn $(if ($HostRec) { "records '$Session'" } else { "replays '$Session' (tag $Tag)" }), client $cn $(if ($ClientPlay) { "replays '$sessC' (tag $Tag)" } else { "records '$sessC'" })$(if ($PairScenario) { ", scenario $PairScenario" }); fixture $Fixture; both 'co load $LoadSlot hold' from the main menu, then 'co go'; 127.0.0.1:$port; $Ticks ticks" +
                $(if ($stallList.Count) { "; stalls $Stalls" } else { '' }) + $(if ($BadPassword) { '; a wrong password first' } else { '' }) + $(if ($KillClient) { "; the client's process ended at the end" } else { '' }) +
                $(if ($HostEnv) { "; host env $HostEnv" } else { '' }) + $(if ($ClientEnv) { "; client env $ClientEnv" } else { '' }))
    $state = @{}
    foreach ($n in @($hn, $cn)) { $state[$n] = @{ Pid = 0; Fail = @(); Ticks = -1; Tempo = -1.0; Slow = $false; End = '' } }
    $started = @(); $checks = [ordered]@{}
    try {
        foreach ($n in @($hn, $cn)) { if (-not $NoReset) { $report.Add((Reset-Saves $n $Fixture)) } }
        $hdH = Assert-Inside (Get-HarnessDir $hn); $hdC = Assert-Inside (Get-HarnessDir $cn)
        New-Item -ItemType Directory -Force $hdH, $hdC | Out-Null
        # an earlier run's files under these names would be compared if this run never started
        Remove-Listed @('hash', 'dump', 'rand', 'run', 'exec', 'deep', 'ls', 'census', 'view', 'trap', 'cam' | ForEach-Object { Join-Path $hdH "coop_${Session}_${hostTag}_$_.txt" })
        # WP-LAN-2: coop_sync.txt lives in the co-op work folder <mirror>\coop\ (never tools\); an old one in the harness folder goes too
        Remove-Listed @('coop_sync.txt' | ForEach-Object { Join-Path $hdH $_; Join-Path $hdC $_; Join-Path (Get-CoopWorkDir $hn) $_; Join-Path (Get-CoopWorkDir $cn) $_ })
        if ($ClientPlay) {
            # WP-31a: the client's recording stays (it is replayed); only this replay's files go
            Remove-Listed @('hash', 'dump', 'rand', 'run', 'exec', 'deep', 'ls', 'census', 'view', 'trap', 'cam' | ForEach-Object { Join-Path $hdC "coop_${sessC}_${clientTag}_$_.txt" })
            if (-not (Test-Path -LiteralPath (Join-Path $hdC "coop_${sessC}_cmds.txt"))) { throw "-ClientPlay: no recording '$sessC' in instance $cn ($hdC)" }
        } else {
            Remove-Listed (@('hash', 'dump', 'rand', 'run', 'exec', 'deep', 'ls', 'census', 'view', 'trap', 'cam' | ForEach-Object { Join-Path $hdC "coop_${sessC}_rec_$_.txt" }) + @(Join-Path $hdC "coop_${sessC}_cmds.txt"))
        }
        $recLeaves = @("coop_${Session}_cmds.txt", "coop_${Session}_rec_exec.txt")
        if ($RecFrom -and $RecFrom -ne $hn) {
            foreach ($leaf in $recLeaves) {
                $srcFile = Join-Path (Get-HarnessDir $RecFrom) $leaf
                if (-not (Test-Path -LiteralPath $srcFile)) { throw "no recording '$Session' in instance $RecFrom ($srcFile)" }
                Copy-Item -LiteralPath $srcFile -Destination (Assert-Inside (Join-Path $hdH $leaf)) -Force
            }
            $report.Add("$hn replays the recording made in ${RecFrom}: copied")
        }
        if (-not $HostRec -and -not (Test-Path -LiteralPath (Join-Path $hdH $recLeaves[0]))) { throw "no recording '$Session' in instance $hn ($hdH)" }
        foreach ($n in @($hn, $cn)) {
            $p = Start-Instance $n; $started += $n; $state[$n].Pid = $p.Id
            $report.Add("started $n PID=$($p.Id) as the $(if ($n -eq $hn) { 'host' } else { 'client' })")
        }
        foreach ($n in @($hn, $cn)) { $err = Wait-MainMenu $n; if ($err) { throw "${n}: $err" } }
        # the test sessions armed in the main menu: their tick 0 is the first tick of the loaded level = epoch tick 0
        $a = if ($HostRec) { Send-Lab $hn "co rec $Session" } else { Send-Lab $hn "co play $Session $Tag" }
        $report.Add("$hn $a"); if ($a -notmatch '^ok armed') { throw "the host's session did not arm: $a" }
        $a = if ($ClientPlay) { Send-Lab $cn "co play $sessC $Tag" } else { Send-Lab $cn "co rec $sessC" }
        $report.Add("$cn $a"); if ($a -notmatch '^ok armed') { throw "the client's session did not arm: $a" }
        # the network
        if ($Panel) {
            # WP-50: the page at both (F10 open, "settings page"), as a player would use it in the main menu
            foreach ($n in @($hn, $cn)) {
                [void](Send-Lab $n 'settings open')
                $pg = Send-Lab $n 'settings page'
                if ($pg -notmatch 'page=coop') { throw "${n}: no page KOOPERACJA ($pg)" }
                $report.Add("$n F10 page KOOPERACJA: $pg")
            }
            # the host: a new password (shown at once), "OTWORZ SESJE"
            if (-not (Invoke-PanelGo $hn 6)) { throw "${hn}: the page has no row 6" }
            $g = Send-Lab $hn 'settings right'
            if ($g -notmatch 'HASLO SESJI=([A-Za-z0-9.-]{8,}) ') { throw "${hn}: no new password on the page" }
            $pwShown = $matches[1].ToLowerInvariant()
            $report.Add("$hn HASLO - WYGENERUJ NOWE: $(Hide-Pw $g $pwShown)")
            if (-not (Invoke-PanelGo $hn 15)) { throw "${hn}: the page has no row 15" }
            [void](Send-Lab $hn 'settings right')
            Start-Sleep -Milliseconds 700
            $st = Send-Lab $hn 'settings state'
            $report.Add("$hn OTWORZ SESJE: $(Hide-Pw $st $pwShown)")
            $checks['panelOpen'] = ($st -match 'STAN SESJI=GOSPODARZ - OTWORZY SIE W MISJI' -and $st -match ('HASLO SESJI=' + [regex]::Escape($pwShown.ToUpperInvariant()) + ' '))
            $report.Add("$hn shotout: $(Send-Lab $hn "shotout wp50_${stamp}_${hn}_menu" 8000)")
            # the client: address, password and name typed key by key, "DOLACZ"
            foreach ($t in @(@(2, '127.0.0.1', 'address'), @(4, $pwShown, 'password'), @(7, 'laptop', 'name'))) {
                $e = Invoke-PanelType $cn $t[0] $t[1]
                $report.Add("$cn typed the $($t[2]): $(if ($e) { "FAILED - $e" } else { 'ok' })")
                if ($e) { throw "${cn}: the $($t[2]) was not typed: $e" }
            }
            Start-Sleep -Milliseconds 2700          # the row's short word "ZAPISANE" goes (2.5 s)
            $st = Send-Lab $cn 'settings state'
            $report.Add("$cn after typing: $(Hide-Pw $st $pwShown)")
            $stars = '\*' * $pwShown.Length
            $checks['panelTyped'] = ($st -match 'ADRES GOSPODARZA \(DLA DOLACZ\)=127\.0\.0\.1 ' -and $st -match "HASLO SESJI=$stars " -and $st -match 'IMIE \(WIDZI JE DRUGI GRACZ\)=LAPTOP ')
            if (-not (Invoke-PanelGo $cn 16)) { throw "${cn}: the page has no row 16" }
            [void](Send-Lab $cn 'settings right')
            Start-Sleep -Milliseconds 700
            $st = Send-Lab $cn 'settings state'
            $report.Add("$cn DOLACZ: $(Hide-Pw $st $pwShown)")
            $checks['panelJoin'] = ($st -match 'STAN SESJI=KLIENT - (DOLACZA Z MENU GLOWNEGO|LACZENIE)')
            $report.Add("$cn shotout: $(Send-Lab $cn "shotout wp50_${stamp}_${cn}_menu" 8000)")
            foreach ($n in @($hn, $cn)) { $report.Add("$n settings close: $((Send-Lab $n 'settings close') -replace ' \|.*$', '')") }
        }
        if ($flow) {
            # WP-LAN-1: nobody listens before the host's level - the client's attempts fail meanwhile and go on
            $report.Add("$hn co lan: $(Send-Lab $hn 'co lan')")
            $report.Add("$cn co lan: $(Send-Lab $cn 'co lan')")
            Start-Sleep -Seconds 4
            $report.Add("$cn co lan (before the host's level): $(Send-Lab $cn 'co lan')")
            $report.Add("$cn co net: $(Send-Lab $cn 'co net')")
            $checks['noListenBeforeLevel'] = (@(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue).Count -eq 0)
        } else {
        $report.Add("$hn $(Send-Lab $hn 'co host')")
        $w = Wait-Answer $hn 'co net' { param($t) (Get-CoField $t 'state') -eq 'listening' } 20
        $report.Add("$hn co net: $($w.Text)")
        if (-not $w.Ok) { throw 'the host does not listen' }
        $listen = @(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue | ForEach-Object { "$($_.LocalAddress):$($_.LocalPort) PID $($_.OwningProcess)" })
        $report.Add("listening sockets on port ${port}: $($listen -join ', ')")
        $checks['listen127'] = ($listen.Count -ge 1 -and @($listen | Where-Object { $_ -notlike '127.0.0.1:*' }).Count -eq 0)
        }
        if ($BadPassword) {
            $report.Add("$cn $(Send-Lab $cn 'co join badpass')")
            $w = Wait-Answer $cn 'co net' { param($t) $t -match "role=off state=ended .*end='joining failed" } 25
            $report.Add("$cn co net (wrong password): $($w.Text)")
            $hnet = Send-Lab $hn 'co net'
            $report.Add("$hn co net (after the wrong password): $hnet")
            $checks['badPassword'] = ($w.Ok -and $w.Text -match 'AuthFailed' -and (Get-CoField $hnet 'badMac') -eq '1' -and (Get-CoField $hnet 'authOk') -eq '0')
        }
        $joinClient = {
            param($who)
            $report.Add("$who $(Send-Lab $who 'co join')")
            $w = Wait-Answer $who 'co net' { param($t) (Get-CoField $t 'state') -eq 'welcomed' } 30
            $report.Add("$who co net: $($w.Text)")
            if (-not $w.Ok) { throw 'the client was not welcomed' }
            $report.Add("$hn co net: $(Send-Lab $hn 'co net')")
        }
        if ($JoinAt -le 0 -and -not $flow) { & $joinClient $cn }
        # WP-22: only the host loads; the client gets the file by the SYNC (SYNC_BEGIN + FILE_*), loads it from its main menu
        $loaders = @($hn)
        $holdWord = $(if ($flow) { '' } else { ' hold' })
        foreach ($n in $loaders) {
            $r = Send-Lab $n "co load $LoadSlot$holdWord"; $report.Add("$n co load $LoadSlot${holdWord}: $r")
            if ($r -notmatch '^ok') { throw "co load at ${n}: $r" }
        }
        foreach ($n in $loaders) {
            $w = Wait-Answer $n 'co sync' { param($t) $t -match 'level=1 ' -and $t -match 'last load [1-9]' } 90
            $report.Add("$n loaded: $($w.Text)")
            if (-not $w.Ok) { throw "${n}: the load did not happen" }
        }
        # the F1 Continue point opens the game's pause menu after the load (its loop holds the game before the first tick
        # attempt): "Kontynuuj" clicked as Enter-FromMenu does - before tick 0 a click elsewhere is dropped with the open frame
        $pauseClick = ($LoadSlot -eq 'Continue')
        $clickPause = {
            param($n)
            $st = Send-Lab $n 'stat' 5000
            if ($st -notmatch 'internal=(\d+)x(\d+)') { return "no frame size ($st)" }
            $x = [int]([int]$matches[1] / 2) + 236; $y = [int]([int]$matches[2] / 2) + 14
            return "moveto $x $y -> $(Send-Lab $n "moveto $x $y"); click -> $(Send-Lab $n 'click')"
        }
        Start-Sleep -Milliseconds 2000
        if ($pauseClick) { foreach ($n in $loaders) { $report.Add("$n the pause menu's 'Kontynuuj': $(& $clickPause $n)") } }
        Start-Sleep -Milliseconds 500
        if (-not $flow) { foreach ($n in $loaders) { $report.Add("$n co go: $(Send-Lab $n 'co go')") } }
        # H0 is taken when the load gate opens (after co go and the pause menu); one more click where it does not come
        foreach ($n in $loaders) {
            $w = Wait-Answer $n 'co sync' { param($t) $t -match ' h0=1 ' } 12
            if (-not $w.Ok -and $pauseClick) {
                $report.Add("$n no H0 after 12 s - the pause menu's 'Kontynuuj' again: $(& $clickPause $n)")
                $w = Wait-Answer $n 'co sync' { param($t) $t -match ' h0=1 ' } 15
            }
            $report.Add("$n H0: $($w.Text)")
            if (-not $w.Ok) { throw "${n}: no H0 (the load gate did not open)" }
        }
        if ($flow) {
            # WP-LAN-1: the host's level opened its session (listening, 127.0.0.1 in test mode); the client joins by itself
            $w = Wait-Answer $hn 'co net' { param($t) (Get-CoField $t 'role') -eq 'host' } 20
            $report.Add("$hn co net (its level is there): $($w.Text)")
            if (-not $w.Ok) { throw 'AutoSession: the host did not open its session at its level' }
            Start-Sleep -Milliseconds 500
            $listen = @(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue | ForEach-Object { "$($_.LocalAddress):$($_.LocalPort) PID $($_.OwningProcess)" })
            $report.Add("listening sockets on port ${port}: $($listen -join ', ')")
            # the client may have taken the only place already (the listener closes: SessionFull) - the host's log names the address
            $startLine = @(Read-MirrorLog $hn | Where-Object { $_ -match 'the network starts as the HOST: listening on' } | Select-Object -Last 1)
            $report.Add("$hn log: $($startLine -join '')")
            $checks['listen127'] = ($startLine.Count -eq 1 -and $startLine[0] -match 'listening on 127\.0\.0\.1:' -and @($listen | Where-Object { $_ -notlike '127.0.0.1:*' }).Count -eq 0)
            $report.Add("$hn co lan: $(Send-Lab $hn 'co lan')")
            $report.Add("$hn co ls (held for the player): $(Send-Lab $hn 'co ls')")
            $w = Wait-Answer $cn 'co net' { param($t) (Get-CoField $t 'state') -eq 'welcomed' } 40
            $report.Add("$cn co net (joined by itself): $($w.Text)")
            $report.Add("$cn co lan: $(Send-Lab $cn 'co lan')")
            if (-not $w.Ok) { throw 'AutoSession: the client did not join by itself' }
            $checks['autoJoin'] = $true
            # WP-LAN-2: the host's pause menu may open only AFTER the click above (the camp F3: the network's start computes
            # the data manifest on the game's thread, ~2 s) - its status line says so; "Kontynuuj" again until it does not
            if ($pauseClick) {
                for ($k = 0; $k -lt 6; $k++) {
                    $l = Send-Lab $hn 'co lan'
                    if ($l -notmatch 'ZAMKNIJ MENU PAUZY') { break }
                    $report.Add("$hn the status line asks to close the pause menu - 'Kontynuuj': $(& $clickPause $hn)")
                    Start-Sleep -Milliseconds 2000
                }
            }
        }
        # WP-INT-1: the F1 Continue point opens the pause menu at the CLIENT too (it loads the host's file by the SYNC):
        # "Kontynuuj" clicked there until its H0 is taken (its SYNC_READY needs it) - A2.1 with N1 replayed by the host
        if ($pauseClick -and $JoinAt -le 0) {
            $sw = [Diagnostics.Stopwatch]::StartNew()
            while ($sw.Elapsed.TotalSeconds -lt 40) {
                $cs = Send-Lab $cn 'co sync' 5000
                if ($cs -match ' h0=1 ') { $report.Add("$cn H0 (after the pause menu): $cs"); break }
                if ($cs -match 'level=1 ' -and $cs -match 'last load [1-9]') { $report.Add("$cn the pause menu's 'Kontynuuj': $(& $clickPause $cn)") }
                Start-Sleep -Milliseconds 2000
            }
        }
        $closeDialogs = {
            # WP-INT-1: the window the script opened at tick 0 - closed at each instance by itself, the host first
            Start-Sleep -Seconds 2
            foreach ($n in @($hn, $cn)) {
                $st = Send-Lab $n 'stat' 5000
                $mx = 640; $my = 526
                if ($st -match 'internal=(\d+)x(\d+)') { $mx = [int]([int]$matches[1] / 2); $my = [int]([int]$matches[2] / 2) + 166 }
                $r1 = Send-Lab $n "moveto $mx $my"; $r2 = Send-Lab $n 'click'
                Start-Sleep -Milliseconds 1500; $r3 = Send-Lab $n 'key 0x1C'
                Start-Sleep -Milliseconds 1000; $r4 = Send-Lab $n "moveto $mx $my"; $r5 = Send-Lab $n 'click'
                $report.Add("$n the script's window closed at ($mx,$my): $r1; $r2; Enter $r3; $r4; $r5")
            }
        }
        $closedEarly = $false
        $epochWaitList = if ($JoinAt -le 0) { @($hn, $cn) } else { @($hn) }
        foreach ($n in $epochWaitList) {
            $w = Wait-Answer $n 'co ls' { param($t) (Get-CoField $t 'in') -eq '1' } $(if ($CloseDialog -and -not $closedEarly) { 15 } else { 60 })
            if (-not $w.Ok -and $CloseDialog -and -not $closedEarly) {
                # NET2 (HAStart, the mission's start): the script's window opened before "co ls" answered in=1 - its loop
                # keeps the answer at in=0; closed now, then the wait again
                $report.Add("$n co ls before the script's window was closed: $($w.Text)")
                & $closeDialogs
                $closedEarly = $true
                $w = Wait-Answer $n 'co ls' { param($t) (Get-CoField $t 'in') -eq '1' } 60
            }
            $report.Add("$n co ls: $($w.Text)")
            if (-not $w.Ok) { throw "${n}: no epoch began" }
        }
        foreach ($n in @($hn, $cn)) { $report.Add("$n co sync: $(Send-Lab $n 'co sync' 5000)") }
        if ($CloseDialog -and -not $closedEarly) { & $closeDialogs }
        $rates = Measure-TickRate @($hn, $cn) 3
        foreach ($n in @($hn, $cn)) {
            $state[$n].Tempo = $rates[$n]; $state[$n].Slow = ($rates[$n] -lt $MinTickRate)
            $report.Add(('{0} tempo at the start: {1} ticks/s{2}' -f $n, (Format-Num $rates[$n]), $(if ($state[$n].Slow) { " - BELOW the threshold $MinTickRate" } else { '' })))
        }
        # the run: both session ticks to -Ticks; the stalls at their ticks
        $limit = [Diagnostics.Stopwatch]::StartNew()
        $limitSec = [int]($Ticks / $nominalTickRate * 3 + 120 + (($stallList | Measure-Object -Property Ms -Sum).Sum / 1000))
        $quiet = [Diagnostics.Stopwatch]::StartNew(); $lastSum = -1
        while ($true) {
            foreach ($n in @($hn, $cn)) {
                if (-not (Get-Process -Id $state[$n].Pid -ErrorAction SilentlyContinue)) { throw "the process of $n ended at its tick $($state[$n].Ticks)" }
                $t = Get-RunTick $n $(if ($n -eq $hn) { $hostMode } else { $clientMode }) 0
                if ($t -ge 0) { $state[$n].Ticks = $t }
            }
            if ($JoinAt -gt 0 -and -not $joined -and $state[$hn].Ticks -ge $JoinAt) {
                $joined = $true
                $report.Add("join: $cn joins at the host's session tick $($state[$hn].Ticks)")
                & $joinClient $cn
                $w = Wait-Answer $cn 'co ls' { param($t) (Get-CoField $t 'in') -eq '1' } 90
                $report.Add("$cn after the join, co ls: $($w.Text)"); $report.Add("$hn after the join, co net: $(Send-Lab $hn 'co net' 5000)")
                if (-not $w.Ok) { throw "${cn}: no epoch after the join" }
                $quiet.Restart()
            }
            if ($RestartClientAt -gt 0 -and -not $restarted -and $state[$hn].Ticks -ge $RestartClientAt) {
                $restarted = $true
                $report.Add("restart: $cn KILLED by process id $($state[$cn].Pid) at the host's session tick $($state[$hn].Ticks) (client $($state[$cn].Ticks))")
                Stop-Process -Id $state[$cn].Pid -Force -ErrorAction SilentlyContinue
                Start-Sleep -Seconds 3
                $report.Add("$hn after the kill, co net: $(Send-Lab $hn 'co net' 5000)")
                $p2 = Start-Instance $cn; $state[$cn].Pid = $p2.Id; $state[$cn].Ticks = 0
                $report.Add("started $cn again PID=$($p2.Id)")
                $err = Wait-MainMenu $cn; if ($err) { throw "${cn} after the restart: $err" }
                $clientNow = "${sessC}r"
                Remove-Listed (@('hash', 'dump', 'rand', 'run', 'exec', 'deep', 'ls', 'census', 'view', 'trap', 'cam' | ForEach-Object { Join-Path $hdC "coop_${clientNow}_rec_$_.txt" }) + @(Join-Path $hdC "coop_${clientNow}_cmds.txt"))
                $a = Send-Lab $cn "co rec $clientNow"; $report.Add("$cn $a")
                & $joinClient $cn
                $w = Wait-Answer $cn 'co ls' { param($t) (Get-CoField $t 'in') -eq '1' } 120
                $report.Add("$cn after the return, co ls: $($w.Text)"); $report.Add("$hn after the return, co net: $(Send-Lab $hn 'co net' 5000)")
                if (-not $w.Ok) { throw "${cn}: no epoch after the return" }
                $quiet.Restart()
            }
            foreach ($s in $stallList) {
                if ($s.Done -or $state[$s.Who].Ticks -lt $s.At) { continue }
                $other = if ($s.Who -eq $hn) { $cn } else { $hn }
                $r = Send-Lab $s.Who "co stall $($s.Ms)"
                $s.Done = $true
                $report.Add("stall: $($s.Who) 'co stall $($s.Ms)' at its session tick $($state[$s.Who].Ticks) ($other at $($state[$other].Ticks)) -> $r")
            }
            foreach ($act in $actionList) {
                if ($act.Done -or $state[$act.Who].Ticks -lt $act.At) { continue }
                $other = if ($act.Who -eq $hn) { $cn } else { $hn }
                $r = Send-Lab $act.Who $act.Cmd
                $act.Done = $true
                $act | Add-Member -NotePropertyName FiredAt -NotePropertyValue $state[$act.Who].Ticks -Force
                $report.Add("action: $($act.Who) '$($act.Cmd)' at its session tick $($state[$act.Who].Ticks) ($other at $($state[$other].Ticks)) -> $r")
            }
            if ($Attack -and -not $attackDone -and $state[$hn].Ticks -ge $AttackAt) {
                $attackDone = $true
                $ls = Send-Lab $hn 'co ls' 5000
                $epochNo = Get-CoField $ls 'epoch'
                # a hero of the party: [[0x6C0FA8]+0x493C][0] -> its element id at +0xC
                $hero = 0
                $e = Read-U32 $hn $enginePtrAddr
                if ($e -gt 0x10000) { $tb = Read-U32 $hn ($e + 0x493C); if ($tb -gt 0x10000) { $h0 = Read-U32 $hn $tb; if ($h0 -gt 0x10000) { $hero = Read-U32 $hn ($h0 + 0xC) } } }
                $helloFile = Join-Path (Get-HarnessDir $hn) "coop_hello_$hn.bin"
                $attackOut = Join-Path $labOut "attack_${stamp}.txt"
                $cmdArgs = @('--port', "$port", '--password', $pw, '--hello', $helloFile, '--epoch', "$epochNo", '--hero', "$hero", '--out', $attackOut)
                if ($Attack -ne 'all') { $cmdArgs += @('--only', $Attack) }
                $report.Add("attack at host tick $($state[$hn].Ticks) (client $($state[$cn].Ticks)): epoch $epochNo, hero id $hero, $attackExe (password not shown)")
                $att = @(& $attackExe @cmdArgs 2>&1 | ForEach-Object { "$_" })
                foreach ($l in $att) { $report.Add("  attack| $l") }
                $checks['attack'] = (@($att | Where-Object { $_ -match '^ATTACK PASS' }).Count -eq 1)
                $report.Add("$hn after the attack: co net: $(Send-Lab $hn 'co net' 5000)")
                $report.Add("$hn after the attack: co valid: $(Send-Lab $hn 'co valid' 5000)")
                $report.Add("$cn after the attack: co valid: $(Send-Lab $cn 'co valid' 5000)")
                $quiet.Restart()
            }
            $clientNeed = if ($RestartClientAt -gt 0) { [Math]::Max(300, $Ticks - $RestartClientAt - 400) } elseif ($JoinAt -gt 0) { [Math]::Max(300, $Ticks - $JoinAt - 400) } else { $Ticks }
            if ($state[$hn].Ticks -ge $Ticks -and $state[$cn].Ticks -ge $clientNeed) { break }
            $sum = $state[$hn].Ticks + $state[$cn].Ticks
            if ($sum -ne $lastSum) { $lastSum = $sum; $quiet.Restart() }
            elseif ($quiet.Elapsed.TotalSeconds -gt 40) { throw "no tick for 40 s (host $($state[$hn].Ticks), client $($state[$cn].Ticks))" }
            if ($limit.Elapsed.TotalSeconds -gt $limitSec) { throw "only $($state[$hn].Ticks) / $($state[$cn].Ticks) of $Ticks ticks in $limitSec s" }
            Start-Sleep -Milliseconds 500
        }
        foreach ($n in @($hn, $cn)) {
            $state[$n].End = Send-Lab $n 'co ls' 5000
            $report.Add("$n end co ls: $($state[$n].End)")
            $report.Add("$n end co net: $(Send-Lab $n 'co net' 5000)")
            $report.Add("$n end co session: $(Send-Lab $n 'co session' 5000)")
        }
        foreach ($n in @($hn, $cn)) {
            $mis = Get-CoField $state[$n].End 'mismatches'; $emis = Get-CoField $state[$n].End 'epochMis'
            if ($ExpectDivergence) {
                # WP-22: the corruption's epoch differs (expected); the epoch after the SYNC must be clean
                if ($emis -ne '0') { $state[$n].Fail += "the last epoch has $emis differing hashes" }
            } elseif ($mis -ne '0') { $state[$n].Fail += "the lockstep reports $mis differing hashes (first $(Get-CoField $state[$n].End 'firstDiv'))" }
            $report.Add("$n end co sync: $(Send-Lab $n 'co sync' 5000)")
        }
        if ($flow) {
            # WP-LAN-1: the status line of both and the presented picture with it (<mirror>\tools\out\harness\lan_<stamp>_<n>.bmp)
            foreach ($n in @($hn, $cn)) {
                $report.Add("$n end co lan: $(Send-Lab $n 'co lan' 5000)")
                $report.Add("$n shotout: $(Send-Lab $n "shotout lan_${stamp}_$n" 8000)")
            }
        }
        if ($Panel) {
            # WP-50: the page in the game - the session's state, the players with their names and slots, ping and D
            foreach ($n in @($hn, $cn)) {
                [void](Send-Lab $n 'settings open')
                Start-Sleep -Milliseconds 500
                $st = Send-Lab $n 'settings state'
                $report.Add("$n F10 page in the game: $(Hide-Pw $st $pwShown)")
                $report.Add("$n shotout: $(Send-Lab $n "shotout wp50_${stamp}_${n}_game" 8000)")
                if ($n -eq $hn) { $checks['panelHostState'] = ($st -match 'STAN SESJI=GOSPODARZ - GRA, 2 GRACZY' -and $st -match 'GRACZE=1:PC \(TY\)  2:LAPTOP ' -and $st -match 'PING / OPOZNIENIE D=\d+ MS, D=\d+ ') }
                else { $checks['panelClientState'] = ($st -match 'STAN SESJI=KLIENT - GRA, 2 GRACZY' -and $st -match 'GRACZE=1:PC  2:LAPTOP \(TY\) ' -and $st -match 'PING / OPOZNIENIE D=\d+ MS, D=\d+ ') }
                [void](Send-Lab $n 'settings close')
            }
        }
        foreach ($n in @($hn, $cn)) {
            # silence (docs\COOP_PLAN.md section 9.4): checked while both run, never muted
            $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId $state[$n].Pid -Seconds 2 | Out-String).Trim()
            $report.Add("$n audio: $audio")
            if ($audio -notmatch 'no audio session') { $state[$n].Fail += "audio: $audio" }
        }
        if ($CorruptClient) {
            # WP-21c: a member of the epoch turns hostile - one unchecked event in its next frame; the host refuses the frame
            # at receipt, drops the client and lives on (its gate then waits: the decision is WP-43's)
            $r = Send-Lab $cn "co corrupt $CorruptClient"
            $report.Add("$cn co corrupt ${CorruptClient}: $r (host at tick $($state[$hn].Ticks))")
            Start-Sleep -Seconds 4
            $alive = [bool](Get-Process -Id $state[$hn].Pid -ErrorAction SilentlyContinue)
            $st = Send-Lab $hn 'stat' 5000
            $hnet = Send-Lab $hn 'co net' 5000
            $report.Add("$hn after the corrupt frame: alive=$alive; co net: $hnet")
            $report.Add("$hn after the corrupt frame: co valid: $(Send-Lab $hn 'co valid' 5000)")
            $report.Add("$cn after the corrupt frame: co net: $(Send-Lab $cn 'co net' 5000)")
            $checks['corruptClient'] = ($alive -and $st -match '^ok' -and (Get-CoField $hnet 'peer1') -like 'free*' -and [int](Get-CoField $hnet 'protoDrops') -ge 1)
        }
        if ($KillClient) {
            # the client's process ended by its id (as a crash would): the host must live on, see the link lost and wait
            $report.Add("$cn KILLED by process id $($state[$cn].Pid) (host at tick $($state[$hn].Ticks))")
            Stop-Process -Id $state[$cn].Pid -Force -ErrorAction SilentlyContinue
            Start-Sleep -Seconds 9
            $alive = [bool](Get-Process -Id $state[$hn].Pid -ErrorAction SilentlyContinue)
            $st = Send-Lab $hn 'stat' 5000
            $hnet = Send-Lab $hn 'co net' 5000
            $hls = Send-Lab $hn 'co ls' 5000
            $report.Add("$hn after the kill: alive=$alive; stat: $st")
            $report.Add("$hn after the kill: co net: $hnet")
            $report.Add("$hn after the kill: co ls: $hls")
            $t1 = Get-Tick $hn; Start-Sleep -Seconds 2; $t2 = Get-Tick $hn
            $report.Add("$hn engine tick $t1 -> $t2 in 2 s (the gate holds: the client's frames do not come)")
            $checks['killClient'] = ($alive -and $st -match '^ok' -and (Get-CoField $hnet 'peer1') -like 'lost*' -and $hls -match 'notices=\d+/[1-9]')
        }
        foreach ($n in @($hn, $cn)) {
            if ($state[$n].Pid -and (Get-Process -Id $state[$n].Pid -ErrorAction SilentlyContinue)) { $report.Add("$n $(Send-Lab $n 'co stop' 8000)") }
        }
        if ($Panel) {
            # WP-50: "ROZLACZ" on the client's page (after "co stop": the recorded ticks are over) - BYE, the host plays on alone
            [void](Send-Lab $cn 'settings open')
            if (-not (Invoke-PanelGo $cn 17)) { throw "${cn}: the page has no row 17" }
            [void](Send-Lab $cn 'settings right')
            Start-Sleep -Seconds 4
            $cnet = Send-Lab $cn 'co net' 5000; $hnet = Send-Lab $hn 'co net' 5000
            $report.Add("$cn after ROZLACZ: co net: $cnet")
            $report.Add("$hn after ROZLACZ: co net: $hnet")
            $st = Send-Lab $cn 'settings state'
            $report.Add("$cn F10 page after ROZLACZ: $(Hide-Pw $st $pwShown)")
            $report.Add("$cn shotout: $(Send-Lab $cn "shotout wp50_${stamp}_${cn}_left" 8000)")
            [void](Send-Lab $cn 'settings close')
            [void](Send-Lab $hn 'settings open'); Start-Sleep -Milliseconds 500
            $hs = Send-Lab $hn 'settings state'
            $report.Add("$hn F10 page after the client left: $(Hide-Pw $hs $pwShown)")
            $report.Add("$hn shotout: $(Send-Lab $hn "shotout wp50_${stamp}_${hn}_left" 8000)")
            [void](Send-Lab $hn 'settings close')
            $checks['panelLeave'] = ((Get-CoField $cnet 'role') -eq 'off' -and (Get-CoField $hnet 'peer1') -notmatch '^(welcomed|ready|authed)' -and $st -match 'STAN SESJI=(NIEAKTYWNA|ZAKONCZONA)')
        }
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        foreach ($n in @($hn, $cn)) { $state[$n].Fail += "script error: $($_.Exception.Message)" }
    } finally {
        if (-not $Keep) { foreach ($n in $started) { $report.Add((Stop-Instance $n)) } }
        $script:InstanceEnv = @{}
    }
    foreach ($n in @($hn, $cn)) {
        $log = @(Read-MirrorLog $n)
        foreach ($pattern in @('File open FAILED', 'EXCEPTION ', 'LAB path OUTSIDE', '\[ERROR\]')) {
            $hits = @($log | Where-Object { $_ -match $pattern })
            if ($hits.Count -gt 0) { $state[$n].Fail += "log: $($hits.Count) x '$pattern' (first: $($hits[0]))" }
        }
        foreach ($l in @($log | Where-Object { $_ -match 'Coop: (session - (HELLO|WELCOME|SYNC|PARK|TEST|the file of SYNC|no SYNC|the host (holds|listens|REFUSED|broke)|epoch \d+ (begins|ends)|player \d+ (joined|LOST|REFUSED|left|DROPPED)|joined the host|joining failed|the network (starts|ends)|the link|this machine|H0 of|a command of player|a frame of player|TEST:)|net - |valid - the data|test - (record|replay) session|lan - )' } | Select-Object -First 160)) { $report.Add("  $n| $l") }
        Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $n) 'SherwoodFix.log') -Destination (Join-Path $labOut "pair_${stamp}_$n.log") -Force -ErrorAction SilentlyContinue
    }
    # WP-21c: the gate's waits of every tick (A2.2: late > 40 ms; per stall / freeze: who stood, when, and the catching up)
    $events = @()
    foreach ($s in $stallList) { $events += [pscustomobject]@{ At = $s.At; Ms = $s.Ms; Name = "co stall $($s.Ms) in $($s.Who)" } }
    foreach ($act in $actionList) { if ($act.Ms -gt 0) { $events += [pscustomobject]@{ At = $act.At; Ms = $act.Ms; Name = "$($act.Cmd) in $($act.Who)" } } }
    $wsH = Get-WaitStats (Join-Path (Get-HarnessDir $hn) "coop_${Session}_${hostTag}_ls.txt") $events $hn
    $wsC = Get-WaitStats (Join-Path (Get-HarnessDir $cn) "coop_${clientNow}_${clientTag}_ls.txt") $events $cn
    foreach ($n in @($hn, $cn)) { $sf = Join-Path (Get-CoopWorkDir $n) 'coop_sync.txt'; if (Test-Path -LiteralPath $sf) { Copy-Item -LiteralPath $sf -Destination (Join-Path $labOut "pair_${stamp}_${n}_sync.txt") -Force } }
    foreach ($l in @($wsH) + @($wsC)) { $report.Add("WAITS $l") }
    foreach ($k in $checks.Keys) { $report.Add("CHECK ${k}: $(if ($checks[$k]) { 'PASS' } else { 'FAIL' })") }
    foreach ($n in @($hn, $cn)) {
        $s = $state[$n]
        $sess = if ($n -eq $hn) { $Session } else { $clientNow }; $tg = if ($n -eq $hn) { $hostTag } else { $clientTag }
        $report.Add(('PAIR {0} ({1} {2}/{3}): {4} - {5} ticks, tempo at the start {6} ticks/s{7}' -f $n, $(if ($n -eq $hn) { 'host' } else { 'client' }), $sess, $tg,
                     $(if ($s.Fail.Count) { 'NOT DONE' } else { 'done' }), $s.Ticks, (Format-Num $s.Tempo), $(if ($s.Fail.Count) { ': ' + ($s.Fail -join '; ') } else { '' })))
        $info = @("session=$sess", "tag=$tg", "mode=$(if ($n -eq $hn) { $hostMode } else { $clientMode })", "instance=$n", "fixture=$Fixture", "scenario=$PairScenario", "ticks=$($s.Ticks)", "wanted=$Ticks",
                  "tempo=$(Format-Num $s.Tempo)", "min_tick_rate=$MinTickRate", "slow=$(if ($s.Slow) { 1 } else { 0 })", "busy=", "pair=$hn,$cn",
                  "date=$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')", "fail=$($s.Fail -join '; ')", "end=$($s.End)")
        $hd = Get-HarnessDir $n
        if (Test-Path -LiteralPath $hd) { Set-Content -LiteralPath (Assert-Inside (Join-Path $hd "coop_${sess}_${tg}_run.txt")) -Value $info -Encoding ascii }
    }
    $file = Join-Path $labOut "pair_${stamp}_${Session}_$Tag.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    foreach ($l in @($report | Where-Object { $_ -match '^(PAIR|CHECK|ERROR|WAITS)' })) { Write-Output $l }
    Write-Output "  ($file)"
    if (@($state.Values | Where-Object { $_.Fail.Count }).Count -or @($checks.Values | Where-Object { -not $_ }).Count) { $script:exitCode = 1 }
}

# WP-21c: the handshake with real instances. The host listens once; per case the client's mirror gets ONE difference (kept
# in memory, put back in finally, checked by its SHA-256), the client starts, joins from the main menu and is welcomed or
# refused - the reason on both sides (the client's "co net" end='REJECT n: ...', the host's log "player n REFUSED").
function Invoke-Handshake {
    $names = @(Get-NameList)
    if ($names.Count -ne 2) { throw '-Handshake needs two instances: -Names HOST,CLIENT' }
    $hn = $names[0]; $cn = $names[1]
    $caseList = if ($Cases) { @(Get-ListOf $Cases) } else { @('base', 'laa', 'code', 'dataSize', 'dataContent', 'band') }
    $port = if ($CoopPort -gt 0) { $CoopPort } else { 28100 }
    $pw = if ($Password) { $Password } else { $labPassword }
    $inUse = @(Get-NetTCPConnection -LocalPort $port -ErrorAction SilentlyContinue | Where-Object { $_.State -ne "TimeWait" })
    if ($inUse.Count) { throw "port $port is in use (PID $($inUse[0].OwningProcess)) - another -CoopPort" }
    $script:Coop = '1'; $script:CoopMode = $true
    $script:InstanceEnv[$hn] = @{ 'SHERWOODFIX_COOP_ROLE' = 'host'; 'SHERWOODFIX_COOP_PORT' = "$port"; 'SHERWOODFIX_COOP_PASSWORD' = $pw; 'SHERWOODFIX_COOP_ADDR' = $null }
    $script:InstanceEnv[$cn] = @{ 'SHERWOODFIX_COOP_ROLE' = 'join'; 'SHERWOODFIX_COOP_PORT' = "$port"; 'SHERWOODFIX_COOP_PASSWORD' = $pw; 'SHERWOODFIX_COOP_ADDR' = '127.0.0.1' }
    $cdir = Get-MirrorDir $cn
    $exe = Assert-Inside (Join-Path $cdir 'Game.exe')
    $ini = Assert-Inside (Join-Path $cdir 'SherwoodFix.ini')
    $wav = @(Get-ChildItem -LiteralPath (Join-Path $cdir '1045\Data\Sounds') -Recurse -File -Filter '*.wav' | Sort-Object FullName | Select-Object -First 1)
    $scb = @(Get-ChildItem -LiteralPath (Join-Path $cdir 'DATA\Levels') -File -Filter '*.scb' | Sort-Object Name | Select-Object -First 1)
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab handshake ${stamp}: host $hn, client $cn joins from the main menu; cases $($caseList -join ', '); 127.0.0.1:$port")
    $results = [ordered]@{}
    $saved = $null          # @{ Path; Bytes; Hash } of the file a case changed
    $hostPid = 0; $started = @()
    $sha = { param($f) (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash }
    try {
        foreach ($n in @($hn, $cn)) { if (-not $NoReset) { $report.Add((Reset-Saves $n $Fixture)) } }
        $p = Start-Instance $hn; $started += $hn; $hostPid = $p.Id
        $err = Wait-MainMenu $hn; if ($err) { throw "${hn}: $err" }
        $report.Add("$hn $(Send-Lab $hn 'co host')")
        $w = Wait-Answer $hn 'co net' { param($t) (Get-CoField $t 'state') -eq 'listening' } 20
        if (-not $w.Ok) { throw 'the host does not listen' }
        foreach ($case in $caseList) {
            # WP-INT-1 (protocol 4): another HUD band (UIScale 2 at 2560x1440) is welcome - the simulation's band is canonical
            $expectWelcome = @('base', 'laa', 'band') -contains $case
            $file = switch ($case) { 'laa' { $exe } 'code' { $exe } 'dataSize' { $wav[0].FullName } 'dataContent' { $scb[0].FullName } 'band' { $ini } default { '' } }
            $saved = $null
            try {
                if ($file) {
                    $file = Assert-Inside $file
                    $bytes = [IO.File]::ReadAllBytes($file)
                    $saved = @{ Path = $file; Bytes = $bytes; Hash = (& $sha $file) }
                    $nb = [byte[]]$bytes.Clone()
                    switch ($case) {
                        'laa' { if ($nb[0x116] -ne 0x2F) { throw "Game.exe byte 0x116 is $('{0:X2}' -f $nb[0x116]), not 2F" }; $nb[0x116] = 0x0F }
                        'code' { if ($nb[0x9D5D6] -ne 0x90) { throw "Game.exe byte 0x9D5D6 is $('{0:X2}' -f $nb[0x9D5D6]), not 90 (a nop)" }; $nb[0x9D5D6] = 0xCC }
                        'dataSize' { $nb = [byte[]]($bytes + [byte]0) }
                        'dataContent' { $nb[$nb.Length - 1] = [byte]($nb[$nb.Length - 1] -bxor 0x01) }
                        'band' {
                            $text = [Text.Encoding]::ASCII.GetString($bytes)
                            foreach ($kv in @('Width=2560', 'Height=1440', 'WindowWidth=2560', 'WindowHeight=1440', 'UIScale=2')) {
                                $k = $kv.Split('=')[0]
                                $text = [regex]::Replace($text, "(?m)^$k=\d+", $kv)
                            }
                            $nb = [Text.Encoding]::ASCII.GetBytes($text)
                        }
                    }
                    [IO.File]::WriteAllBytes($file, $nb)
                    $report.Add("case ${case}: $file changed ($($bytes.Length) -> $($nb.Length) bytes, SHA-256 $(& $sha $file))")
                } else {
                    $report.Add("case ${case}: the client's mirror as it is")
                }
                $logBefore = @(Read-MirrorLog $hn).Count
                $pc = Start-Instance $cn; $started += $cn
                $err = Wait-MainMenu $cn; if ($err) { throw "${cn}: $err" }
                $report.Add("  $cn $(Send-Lab $cn 'co join')")
                $w = Wait-Answer $cn 'co net' { param($t) (Get-CoField $t 'state') -eq 'welcomed' -or $t -match 'state=ended' } 30
                $report.Add("  $cn co net: $($w.Text)")
                Start-Sleep -Milliseconds 500
                $hostLines = @(Read-MirrorLog $hn | Select-Object -Skip $logBefore | Where-Object { $_ -match 'Coop: session - (HELLO from|player \d+ (REFUSED|joined|left|DROPPED)|WELCOME to)' })
                foreach ($l in $hostLines) { $report.Add("  $hn| $l") }
                $cLines = @(Read-MirrorLog $cn | Where-Object { $_ -match 'Coop: (session - (this machine|the host REFUSED|WELCOME from|HELLO to)|valid - (Game.exe|the data manifest))' })
                foreach ($l in $cLines) { $report.Add("  $cn| $l") }
                $welcomed = (Get-CoField $w.Text 'state') -eq 'welcomed'
                $refused = $w.Text -match "end='REJECT (\d+):"
                $hostRefused = @($hostLines | Where-Object { $_ -match 'REFUSED' }).Count -ge 1
                $ok = if ($expectWelcome) { $welcomed -and -not $hostRefused } else { $refused -and $hostRefused -and -not $welcomed }
                $results[$case] = $ok
                $report.Add("CASE ${case}: $(if ($ok) { 'PASS' } else { 'FAIL' }) - expected $(if ($expectWelcome) { 'WELCOME' } else { 'REJECT with the reason on both sides' })")
                if ($welcomed) { [void](Send-Lab $cn 'co leave') ; Start-Sleep -Milliseconds 800 }
            } finally {
                if ((@(Get-InstanceProcs $cn)).Count) { $report.Add("  $(Stop-Instance $cn)") }
                if ($null -ne $saved) {
                    [IO.File]::WriteAllBytes($saved.Path, $saved.Bytes)
                    $h = & $sha $saved.Path
                    $report.Add("  restored $($saved.Path): $(if ($h -eq $saved.Hash) { 'SHA-256 equal to the original' } else { "DIFFERENT ($h vs $($saved.Hash))" })")
                    if ($h -ne $saved.Hash) { $results["restore-$case"] = $false }
                    $saved = $null
                }
            }
        }
        $report.Add("$hn end co net: $(Send-Lab $hn 'co net' 5000)")
        $audio = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'audio_check.ps1') -ProcessId $hostPid -Seconds 2 | Out-String).Trim()
        $report.Add("$hn audio: $audio")
        $results['silence'] = ($audio -match 'no audio session')
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        $results['script'] = $false
    } finally {
        foreach ($n in @($cn, $hn)) { if ((@(Get-InstanceProcs $n)).Count) { $report.Add((Stop-Instance $n)) } }
        $script:InstanceEnv = @{}
    }
    foreach ($n in @($hn, $cn)) {
        $log = @(Read-MirrorLog $n)
        foreach ($pattern in @('File open FAILED', 'EXCEPTION ', 'LAB path OUTSIDE')) {
            $hits = @($log | Where-Object { $_ -match $pattern })
            if ($hits.Count -gt 0) { $results["log-$n"] = $false; $report.Add("log ${n}: $($hits.Count) x '$pattern' (first: $($hits[0]))") }
        }
        Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $n) 'SherwoodFix.log') -Destination (Join-Path $labOut "handshake_${stamp}_$n.log") -Force -ErrorAction SilentlyContinue
    }
    foreach ($k in $results.Keys) { $report.Add("HANDSHAKE ${k}: $(if ($results[$k]) { 'PASS' } else { 'FAIL' })") }
    $file = Join-Path $labOut "handshake_${stamp}.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    foreach ($l in @($report | Where-Object { $_ -match '^(HANDSHAKE|CASE|ERROR)' })) { Write-Output $l }
    Write-Output "  ($file)"
    if (@($results.Values | Where-Object { -not $_ }).Count) { $script:exitCode = 1 }
}

# ---------------------------------------------------------------- A0.3: mutual influence, the player's priority
function Invoke-Mutual {
    if (-not $Session) { throw '-Mutual needs -Session <name>' }
    $names = @(Get-NameList)
    if ($names.Count -lt 2) { throw '-Mutual needs two instances (-Names A,B)' }
    $a = $names[0]; $b = $names[1]
    # an element dump of every tick: what tells a tick whose state hash differs only by the drawn-frame fade
    if (-not $dumpEveryGiven) { $script:DumpEvery = 1 }
    $sum = New-Object System.Collections.Generic.List[string]
    $sum.Add("A0.3 mutual influence: recording '$Session' in $a alone, replay in $a alone (control), replay in $a while $b plays the mission; fixture $Fixture, scenario '$Scenario', $Ticks ticks, verdict over at least $MinTicks, element dump every $DumpEvery ticks$(if ($Strict) { ', strict (no cosmetic tolerance)' })")
    $runs = @(
        @{ Mode = 'rec';  Tag = 'rec';  Busy = @();   Scn = $Scenario },
        @{ Mode = 'play'; Tag = 'solo'; Busy = @();   Scn = '' },
        @{ Mode = 'play'; Tag = 'busy'; Busy = @($b); Scn = '' }
    )
    foreach ($r in $runs) {
        $run = Invoke-RunCore @($a) $r.Busy $r.Mode $r.Tag $r.Scn ''
        foreach ($l in @($run.Report | Where-Object { $_ -match '^(RUN|BUSY|ERROR)' })) { $sum.Add($l) }
        $sum.Add("  ($($run.File))")
    }
    $control = Get-Verdict $a $a $Session 'rec' 'solo' $MinTicks
    $mutual  = Get-Verdict $a $a $Session 'rec' 'busy' $MinTicks
    $pairwise = Get-Verdict $a $a $Session 'solo' 'busy' $MinTicks
    foreach ($pair in @(@('control: recording against the replay alone', $control), @("recording against the replay while $b plays", $mutual),
                        @("replay alone against the replay while $b plays", $pairwise))) {
        $sum.Add("--- $($pair[0])")
        foreach ($l in @($pair[1].Text | Select-Object -SkipLast 1)) { $sum.Add("  $l") }
        $sum.Add("  VERDICT: $($pair[1].Verdict)")
    }
    $sum.Add("A0.3 control (recording - replay alone):               $($control.Verdict)")
    $sum.Add("A0.3 mutual influence (recording - replay beside $b):   $($mutual.Verdict)")
    $sum.Add("A0.3 the two replays (alone - beside $b):               $($pairwise.Verdict)")
    $file = Join-Path $labOut ("mutual_{0}_{1}.txt" -f (Get-Date -Format 'yyyyMMdd_HHmmss'), $Session)
    Set-Content -LiteralPath $file -Value $sum -Encoding utf8
    foreach ($l in @($sum | Where-Object { $_ -match '^(A0\.3|RUN|BUSY|ERROR|  \()' })) { Write-Output $l }
    Write-Output "  ($file)"
    $all3 = @($control.Verdict, $mutual.Verdict, $pairwise.Verdict)
    if (@($all3 | Where-Object { $_ -like 'FAIL*' }).Count) { $script:exitCode = 1 } elseif (@($all3 | Where-Object { $_ -notlike 'PASS*' }).Count) { $script:exitCode = 3 }
}

# "The player has priority": a Game.exe that is not ours shows a window -> every laboratory instance ends itself (the
# DLL's guard looks every 2 s). The stand-in is started AFTER the instances: -Start refuses while it runs.
function Invoke-PriorityTest {
    $names = @(Get-NameList)
    if (-not (Test-Path -LiteralPath $dummyGame -PathType Leaf)) { throw "no stand-in program $dummyGame (docs\coop\WP-01a.md)" }
    New-Item -ItemType Directory -Force $labOut | Out-Null
    $stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
    $report = New-Object System.Collections.Generic.List[string]
    $report.Add("coop_lab priority test ${stamp}: instances $($names -join ', '), fixture $Fixture; the stand-in: $dummyGame")
    $procs = @{}; $started = @(); $fail = @(); $dummy = $null
    try {
        foreach ($n in $names) { if (-not $NoReset) { $report.Add((Reset-Saves $n $Fixture)) } }
        foreach ($n in $names) { $procs[$n] = Start-Instance $n; $started += $n; $report.Add("started $n PID=$($procs[$n].Id)") }
        foreach ($n in $names) {
            $err = Enter-Mission $n
            if ($err) { throw "${n}: $err" }
        }
        $rates = Measure-TickRate $names 3
        foreach ($n in $names) { $report.Add("$n plays the mission: $(Format-Num $rates[$n]) ticks/s") ; if ($rates[$n] -le 0) { throw "$n does not tick" } }
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $dummy = Start-Process -FilePath $dummyGame -ArgumentList '40' -WorkingDirectory (Split-Path -Parent $dummyGame) -PassThru
        $report.Add("the stand-in started: PID $($dummy.Id)")
        $shown = -1.0; $ended = @{}
        while ($sw.Elapsed.TotalSeconds -lt 20 -and $ended.Count -lt $names.Count) {
            if ($shown -lt 0 -and @([CoopLabNative]::Windows([uint32]$dummy.Id) | Where-Object { $_ -like '1|*' }).Count) {
                $shown = $sw.Elapsed.TotalSeconds
                $report.Add(("the stand-in's window is visible {0} s after its start: {1}" -f (Format-Num $shown 2), (([CoopLabNative]::Windows([uint32]$dummy.Id)) -join ' ; ')))
            }
            foreach ($n in $names) { if (-not $ended.ContainsKey($n) -and $procs[$n].HasExited) { $ended[$n] = $sw.Elapsed.TotalSeconds } }
            Start-Sleep -Milliseconds 50
        }
        foreach ($n in $names) {
            if (-not $ended.ContainsKey($n)) { $fail += "$n still runs 20 s after the stand-in's start"; continue }
            $fromStart = $ended[$n]; $fromWindow = if ($shown -ge 0) { $ended[$n] - $shown } else { $ended[$n] }
            $code = $procs[$n].ExitCode
            $line = @(Read-MirrorLog $n | Where-Object { $_ -match 'the player has priority' }) | Select-Object -Last 1
            $report.Add(("{0} ended {1} s after the stand-in's start ({2} s after its window was seen), exit code {3}" -f $n, (Format-Num $fromStart 2), (Format-Num $fromWindow 2), $code))
            $report.Add("  $n| $line")
            if ($fromStart -gt 5.0) { $fail += "$n needed $(Format-Num $fromStart 2) s (limit 5 s)" }
            if ($code -ne 5) { $fail += "$n exit code $code (the guard ends with 5)" }
            if (-not $line) { $fail += "${n}: no 'the player has priority' line in its log" }
            Copy-Item -LiteralPath (Join-Path (Get-MirrorDir $n) 'SherwoodFix.log') -Destination (Join-Path $labOut "priority_${stamp}_$n.log") -Force -ErrorAction SilentlyContinue
        }
    } catch {
        $report.Add("ERROR: $($_.Exception.Message)")
        $fail += "script error: $($_.Exception.Message)"
    } finally {
        if ($dummy -and -not $dummy.HasExited) { Stop-Process -Id $dummy.Id -Force -ErrorAction SilentlyContinue; $report.Add("the stand-in ended by process id $($dummy.Id)") }
        foreach ($n in $started) { $report.Add((Stop-Instance $n)) }
    }
    $verdict = if ($fail.Count) { 'FAIL: ' + ($fail -join '; ') } else { 'PASS' }
    $report.Add("PRIORITY: $verdict")
    $file = Join-Path $labOut "priority_$stamp.txt"
    Set-Content -LiteralPath $file -Value $report -Encoding utf8
    foreach ($l in @($report | Where-Object { $_ -match 'ended .* after|^ERROR|^PRIORITY' })) { Write-Output $l }
    Write-Output "  ($file)"
    if ($fail.Count) { $script:exitCode = 1 }
}

# ---------------------------------------------------------------- the player's files: read, hash, compare
function Invoke-UserFiles {
    if (-not $Out) { throw '-UserFiles needs -Out <file under tools\out\coop\>' }
    $outFull = [IO.Path]::GetFullPath($(if ([IO.Path]::IsPathRooted($Out)) { $Out } else { Join-Path $project $Out }))
    if (-not $outFull.StartsWith((Join-Path $project 'tools\out\coop') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "REFUSED: -Out must lie under tools\out\coop\ ($outFull)" }
    $files = @()
    foreach ($d in @('DATA\Savegame', 'DATA\Configuration')) {
        $files += @(Get-ChildItem -LiteralPath (Join-Path $project $d) -Recurse -File -Force | Sort-Object FullName | ForEach-Object { $_.FullName })
    }
    $files += @('Campaign.bck', 'SherwoodFix.ini', 'SherwoodFix.log', 'winmm.dll' | ForEach-Object { Join-Path $project $_ })
    $lines = @()
    foreach ($f in $files) {
        $rel = $f.Substring($project.Length + 1)
        $item = Get-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue
        if (-not $item) { $lines += ('{0,-64}  {1,10}  {2,-19}  {3}' -f 'MISSING', '', '', $rel); continue }
        $hash = try { (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash } catch { 'UNREADABLE' }
        $lines += ('{0,-64}  {1,10}  {2:yyyy-MM-dd HH:mm:ss}  {3}' -f $hash, $item.Length, $item.LastWriteTime, $rel)
    }
    New-Item -ItemType Directory -Force (Split-Path -Parent $outFull) | Out-Null
    Set-Content -LiteralPath $outFull -Value $lines -Encoding ascii
    Write-Output "the player's files: $($lines.Count) hashed -> $outFull"
    if ($Against) {
        $ref = if ([IO.Path]::IsPathRooted($Against)) { $Against } else { Join-Path $project $Against }
        $before = @(Get-Content -LiteralPath $ref)
        $diff = @(Compare-Object $before $lines)
        if ($diff.Count -eq 0) { Write-Output "the player's files: UNCHANGED against $ref ($($lines.Count) files)" }
        else {
            Write-Output "the player's files: CHANGED against $ref"
            foreach ($d in $diff) { Write-Output ("  {0} {1}" -f $(if ($d.SideIndicator -eq '<=') { 'before' } else { 'now   ' }), $d.InputObject) }
            $script:exitCode = 1
        }
    }
}

# ---------------------------------------------------------------- main
$script:exitCode = 0
try {
    if ($MakeFixture) { New-Item -ItemType Directory -Force $mirrorRoot | Out-Null; New-Fixture $Fixture $From }
    if ($AddCampaign) { Add-FixtureCampaign $Fixture $CampaignFrom }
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
    if ($MemSoak)      { Invoke-MemSoak }
    if ($UserFiles)    { Invoke-UserFiles }
    if ($Tempo)        { Invoke-Tempo }
    if ($Run)          { Write-RunSummary (Invoke-RunCore @(Get-NameList) @(Get-ListOf $Busy) $Mode $Tag $Scenario $RecFrom) }
    if ($Mutual)       { Invoke-Mutual }
    if ($Pair)         { Invoke-Pair }
    if ($PanelShots)   { Invoke-PanelShots }
    if ($Handshake)    { Invoke-Handshake }
    if ($PriorityTest) { Invoke-PriorityTest }
    if ($Verdict)      { Invoke-Verdict }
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
exit $script:exitCode
