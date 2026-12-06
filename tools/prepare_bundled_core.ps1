$ErrorActionPreference = 'Stop'
$coreDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'third_party/mihomo'
$manifest = Get-Content -LiteralPath (Join-Path $coreDir 'manifest.json') -Raw | ConvertFrom-Json
$version = $manifest.version
$archive = $manifest.archive
if ($version -notmatch '^v\d+\.\d+\.\d+$' -or $archive -cne "mihomo-windows-amd64-compatible-$version.zip" -or
    $manifest.sha256 -notmatch '^[0-9a-f]{64}$') {
    throw 'Invalid pinned Mihomo archive in third_party/mihomo/manifest.json'
}

$destination = Join-Path $coreDir $archive
if (Test-Path -LiteralPath $destination -PathType Leaf) {
    if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -eq $manifest.sha256) {
        return
    }
    Write-Warning "Cached Mihomo archive failed SHA-256 verification. Fetching $archive again."
}

$url = "https://github.com/MetaCubeX/mihomo/releases/download/$version/$archive"
$tempFile = Join-Path $coreDir ('.' + [guid]::NewGuid().ToString('N') + '.tmp')
try {
    Write-Host "Downloading pinned Mihomo core: $archive"
    Invoke-WebRequest -Uri $url -OutFile $tempFile -TimeoutSec 180
    if ((Get-FileHash -LiteralPath $tempFile -Algorithm SHA256).Hash -ne $manifest.sha256) {
        throw "Official Mihomo archive does not match the pinned SHA-256: $archive"
    }
    [IO.File]::Move($tempFile, $destination, $true)
} finally {
    if (Test-Path -LiteralPath $tempFile) {
        Remove-Item -LiteralPath $tempFile -Force
    }
}
