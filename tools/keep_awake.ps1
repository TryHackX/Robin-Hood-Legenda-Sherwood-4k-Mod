# Keeps Windows from idle-sleeping while long background work runs (overnight test runs, subagents), without
# changing any power setting: SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED) held by this process.
# The display may still turn off. Ends after -Hours, when -StopFile appears, or when the process is ended.
#   powershell -ExecutionPolicy Bypass -File tools\keep_awake.ps1 -Hours 10 -StopFile tools\out\keep_awake.stop
param(
    [double]$Hours = 9,
    [string]$StopFile = ""
)

Add-Type -Namespace SherwoodKeepAwake -Name Power -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll")]
public static extern uint SetThreadExecutionState(uint esFlags);
'@

$ES_CONTINUOUS      = [uint32]2147483648
$ES_SYSTEM_REQUIRED = [uint32]1
$end = (Get-Date).AddHours($Hours)
try {
    [void][SherwoodKeepAwake.Power]::SetThreadExecutionState($ES_CONTINUOUS -bor $ES_SYSTEM_REQUIRED)
    Write-Output ("keep_awake: holding until {0:yyyy-MM-dd HH:mm}" -f $end)
    while ((Get-Date) -lt $end) {
        if ($StopFile -and (Test-Path -LiteralPath $StopFile)) { Write-Output "keep_awake: stop file found"; break }
        Start-Sleep -Seconds 30
    }
} finally {
    [void][SherwoodKeepAwake.Power]::SetThreadExecutionState($ES_CONTINUOUS)
    Write-Output "keep_awake: released"
}
