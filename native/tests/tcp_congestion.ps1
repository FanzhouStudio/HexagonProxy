param([Parameter(Mandatory)][string]$TestDirectory)
$ErrorActionPreference = 'Stop'
enum TestAlgorithm { CUBIC; CTCP; BBR2; LEDBAT }
$state = @{ algorithm = [TestAlgorithm]::CTCP; calls = 0; cancel = $false; ignore = $false }
$backup = Join-Path $TestDirectory 'previous'
$outputFile = Join-Path $TestDirectory 'result.json'

function Get-NetTCPSetting([string]$SettingName) {
    if ($SettingName -ne 'Internet') { throw 'Unexpected TCP template' }
    @{ CongestionProvider = $state.algorithm }
}
function Start-Process($FilePath, $ArgumentList, $Verb, $WindowStyle, [switch]$Wait, [switch]$PassThru) {
    if ($FilePath -ne (Join-Path ([Environment]::SystemDirectory) 'netsh.exe') -or $Verb -ne 'RunAs' -or
        $ArgumentList.Count -ne 6 -or ($ArgumentList[0..4] -join ' ') -ne 'interface tcp set supplemental template=internet') {
        throw 'Unexpected privileged command'
    }
    $state.calls++
    if ($state.cancel) { throw [ComponentModel.Win32Exception]::new(1223) }
    if (-not $state.ignore) { $state.algorithm = [TestAlgorithm]($ArgumentList[5].Split('=')[1]) }
    @{ ExitCode = 0 }
}
function Invoke-Action($name) {
    & (Join-Path $PSScriptRoot '../../scripts/windows_tcp_congestion.ps1') -Action $name -BackupPath $backup -ResultPath $outputFile
    Get-Content -LiteralPath $outputFile -Raw | ConvertFrom-Json
}
$r = Invoke-Action inspect
if (-not $r.canEnable -or $r.provider -ne 'CTCP' -or $state.calls) { throw 'Inspect failed' }
$state.cancel = $true
$r = Invoke-Action enable
if ($r.ok -or $r.message -ne 'cancelled' -or (Test-Path $backup)) { throw 'Cancellation failed' }
$state.cancel = $false
$state.ignore = $true
$r = Invoke-Action enable
if ($r.ok -or $r.message -ne 'notApplied') { throw 'Unchanged provider reported success' }
$state.ignore = $false
$r = Invoke-Action enable
if (-not $r.ok -or $r.provider -ne 'BBR2' -or $r.previous -ne 'CTCP') { throw 'Enable failed' }
$r = Invoke-Action restore
if (-not $r.ok -or $r.provider -ne 'CTCP' -or (Test-Path $backup)) { throw 'Restore failed' }
$state.algorithm = [TestAlgorithm]::BBR2
$count = $state.calls
$r = Invoke-Action restore
if ($r.ok -or $state.calls -ne $count) { throw 'Changed pre-existing BBR2' }
$state.algorithm = [TestAlgorithm]::LEDBAT
$r = Invoke-Action enable
if ($r.ok -or $state.calls -ne $count) { throw 'Changed unsupported provider' }
