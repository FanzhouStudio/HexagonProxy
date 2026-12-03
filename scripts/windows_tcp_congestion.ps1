param(
    [Parameter(Mandatory)][ValidateSet('inspect', 'enable', 'restore')][string]$Action,
    [Parameter(Mandatory)][string]$BackupPath,
    [Parameter(Mandatory)][string]$ResultPath
)
$ErrorActionPreference = 'Stop'
$utf8 = [Text.UTF8Encoding]::new($false)
$restorable = @('CUBIC', 'CTCP', 'DCTCP', 'DEFAULT')
$result = @{ ok = $false; provider = ''; previous = ''; canEnable = $false; message = '' }

function Read-TcpState {
    $setting = (Get-NetTCPSetting -SettingName Internet -ErrorAction Stop).CongestionProvider
    $result.provider = $setting.ToString().ToUpperInvariant()
    $result.canEnable = $result.provider -in $restorable -and 'BBR2' -in [Enum]::GetNames($setting.GetType())
    $result.previous = ''
    if ([IO.File]::Exists($BackupPath)) {
        $saved = [IO.File]::ReadAllText($BackupPath).Trim()
        if ($saved -in $restorable) { $result.previous = $saved }
    }
}

try {
    Read-TcpState
    if ($Action -ne 'inspect') {
        if ($Action -eq 'enable') {
            if (-not $result.canEnable) { throw 'unavailable' }
            # Persist the observed algorithm before asking Windows to switch it.
            $pending = $BackupPath + '.' + [guid]::NewGuid().ToString('N')
            try {
                [IO.File]::WriteAllText($pending, $result.provider, $utf8)
                # A saved value from an older switch is obsolete when BBR2 is off.
                [IO.File]::Delete($BackupPath)
                [IO.File]::Move($pending, $BackupPath)
            } finally {
                if ([IO.File]::Exists($pending)) { [IO.File]::Delete($pending) }
            }
            $target = 'BBR2'
        } else {
            if ($result.provider -ne 'BBR2' -or -not $result.previous) { throw 'noRestore' }
            $target = $result.previous
        }
        # Only the system netsh binary runs elevated, with a fixed template and allowlisted provider.
        $argument = $target.ToLowerInvariant()
        $netsh = Join-Path ([Environment]::SystemDirectory) 'netsh.exe'
        $process = Start-Process -FilePath $netsh -ArgumentList @('interface','tcp','set','supplemental','template=internet',("congestionprovider=" + $argument)) -Verb RunAs -WindowStyle Hidden -Wait -PassThru
        Read-TcpState
        if ($process.ExitCode -ne 0 -or $result.provider -ne $target) { throw 'notApplied' }
        if ($Action -eq 'restore') {
            [IO.File]::Delete($BackupPath)
            $result.previous = ''
        }
    }
    $result.ok = $true
} catch {
    $failure = $_.Exception
    $result.message = $failure.Message
    while ($null -ne $failure) {
        if ($failure -is [ComponentModel.Win32Exception] -and $failure.NativeErrorCode -eq 1223) {
            $result.message = 'cancelled'
        }
        $failure = $failure.InnerException
    }
    if ($Action -ne 'inspect') {
        $result.provider = ''
        $result.canEnable = $false
        try {
            Read-TcpState
            if ($Action -eq 'enable' -and $result.provider -eq $result.previous) {
                [IO.File]::Delete($BackupPath)
                $result.previous = ''
            }
        } catch { }
    }
}
[IO.File]::WriteAllText($ResultPath, (ConvertTo-Json $result -Compress), $utf8)
