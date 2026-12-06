#Requires -Version 7.0
[CmdletBinding()]
param(
    [version]$PackageVersion
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$payload = Join-Path $root 'build/native-payload'
$store = Join-Path $root 'native/store'
$dist = Join-Path $root 'dist/store'
$required = @(
    'HexagonProxy.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Network.dll', 'Qt6Widgets.dll',
    'platforms/qwindows.dll', 'tls/qschannelbackend.dll', 'files.list',
    'resources/third_party/mihomo/manifest.json', 'resources/third_party/Mihomo-LICENSE.txt',
    'resources/THIRD_PARTY_NOTICES.md'
)
foreach ($relative in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $payload $relative) -PathType Leaf)) {
        throw "Missing $relative. Prepare the release with tools/build_native.ps1 -Package."
    }
}
$stagedExe = Join-Path $payload 'HexagonProxy.exe'
$builtExe = Join-Path $root 'build/native/HexagonProxy.exe'
if ((Get-FileHash -LiteralPath $stagedExe).Hash -ne (Get-FileHash -LiteralPath $builtExe).Hash) {
    throw 'The staged client differs from the latest native build. Run tools/build_native.ps1 -Package first.'
}

$sourceVersion = (Get-Item -LiteralPath $stagedExe).VersionInfo
if (-not $PackageVersion) {
    # Store requires a nonzero major version and reserves the fourth component.
    $PackageVersion = [version]::new($sourceVersion.ProductMajorPart + 1,
        $sourceVersion.ProductMinorPart, $sourceVersion.ProductBuildPart, 0)
}
if ($PackageVersion.Major -lt 1 -or $PackageVersion.Major -gt 65535 -or $PackageVersion.Minor -gt 65535 -or
    $PackageVersion.Build -lt 0 -or $PackageVersion.Build -gt 65535 -or $PackageVersion.Revision -ne 0) {
    throw 'Expected Store package version M.m.b.0 (M from 1 to 65535, m and b from 0 to 65535).'
}

$coreDir = Join-Path $payload 'resources/third_party/mihomo'
$core = Get-Content -LiteralPath (Join-Path $root 'third_party/mihomo/manifest.json') -Raw | ConvertFrom-Json
$bundled = Get-Content -LiteralPath (Join-Path $coreDir 'manifest.json') -Raw | ConvertFrom-Json
if ($bundled.version -ne $core.version -or $bundled.archive -ne $core.archive -or
    $bundled.sha256 -ne $core.sha256 -or (Get-FileHash -LiteralPath (Join-Path $coreDir $core.archive)).Hash -ne $core.sha256) {
    throw 'The native payload does not contain the expected verified Mihomo release.'
}

$sdk = if ($env:WindowsSdkDir) { $env:WindowsSdkDir } else { Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10' }
$makeappx = Get-ChildItem -Path (Join-Path $sdk 'bin/*/x64/makeappx.exe') -File |
    Where-Object { $_.Directory.Parent.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1
if (-not $makeappx) { throw 'Install the Windows SDK with x64 MakeAppx.' }

$work = Join-Path $root ('build/store-' + [guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($work)
$manifest = Join-Path $work 'AppxManifest.xml'
$map = Join-Path $work 'mapping.txt'
$temporaryPackage = Join-Path $work 'HexagonProxy.msix'
try {
    $template = Get-Content -LiteralPath (Join-Path $store 'AppxManifest.xml.in') -Raw -Encoding utf8
    [IO.File]::WriteAllText($manifest, $template.Replace('@PACKAGE_VERSION@', $PackageVersion.ToString()))

    # Reuse the deployment inventory made by package_native.ps1. files.list itself
    # is specific to the portable bootstrap and is not part of the Store package.
    $mapping = [Collections.Generic.List[string]]::new()
    $mapping.Add('[Files]')
    $mapping.Add(('"{0}" "AppxManifest.xml"' -f $manifest))
    foreach ($relative in (Get-Content -LiteralPath (Join-Path $payload 'files.list') -Encoding utf8)) {
        $mapping.Add(('"{0}" "{1}"' -f (Join-Path $payload $relative), $relative.Replace('/', '\')))
    }
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $store 'Assets') -File -Filter '*.png')) {
        $mapping.Add(('"{0}" "Assets\{1}"' -f $file.FullName, $file.Name))
    }
    [IO.File]::WriteAllLines($map, $mapping, [Text.UTF8Encoding]::new($true))
    & $makeappx.FullName pack /f $map /p $temporaryPackage /h SHA256
    if ($LASTEXITCODE -ne 0) { throw "MakeAppx validation or packaging failed ($LASTEXITCODE)." }

    [void][IO.Directory]::CreateDirectory($dist)
    $target = Join-Path $dist "HexagonProxy_${PackageVersion}_x64.msix"
    [IO.File]::Move($temporaryPackage, $target, $true)
    Write-Output "Store upload: $target"
} finally {
    foreach ($file in @($manifest, $map, $temporaryPackage)) { [IO.File]::Delete($file) }
    [IO.Directory]::Delete($work)
}
