<#
.SYNOPSIS
    Collects the AVTail release builds, signs them and writes signed checksums.

.DESCRIPTION
    1. Takes AVTail.exe from build\release\bin (x64) and build\x86-win7-release\bin (x86).
    2. Optionally signs both with Authenticode (self-signed certificate from
       Cert:\CurrentUser\My, see README "Release signieren").
    3. Writes SHA256SUMS.txt over all files of the release folder.
    4. Signs SHA256SUMS.txt with an SSH key (ssh-keygen -Y sign, namespace
       "avtail-release") -> SHA256SUMS.txt.sig.
    5. Checks the result with Verify-Release.ps1.

    The release folder is dist\AVTail-<version>\ (not versioned, see .gitignore).
    The script never asks for or stores a passphrase itself: ssh-keygen asks
    for it on the console.

.PARAMETER KeyFile
    Private SSH key. Default: $env:AVTAIL_SIGNING_KEY.

.PARAMETER Authenticode
    Also sign the EXEs with Authenticode.

.PARAMETER CertThumbprint
    Thumbprint of the code signing certificate in Cert:\CurrentUser\My.
    Default: $env:AVTAIL_CODESIGN_THUMBPRINT.

.PARAMETER TimestampUrl
    RFC 3161 time stamp server for Authenticode (optional; only the hash is sent).

.PARAMETER OutputRoot
    Parent folder of the release folder. Default: <repo>\dist.

.PARAMETER AllowDirty
    Accept builds from a working tree with uncommitted changes (version ends with "+").

.PARAMETER Force
    Replace an existing release folder.

.EXAMPLE
    .\tools\Sign-Release.ps1

.EXAMPLE
    .\tools\Sign-Release.ps1 -Authenticode -TimestampUrl http://timestamp.digicert.com
#>
[CmdletBinding()]
param(
    [string]$KeyFile = $env:AVTAIL_SIGNING_KEY,
    [switch]$Authenticode,
    [string]$CertThumbprint = $env:AVTAIL_CODESIGN_THUMBPRINT,
    [string]$TimestampUrl,
    [string]$OutputRoot,
    [switch]$AllowDirty,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $OutputRoot) { $OutputRoot = Join-Path $repo 'dist' }
$namespace = 'avtail-release'

function Get-SshKeygen {
    $system = Join-Path $env:SystemRoot 'System32\OpenSSH\ssh-keygen.exe'
    if (Test-Path $system) { return $system }
    $command = Get-Command ssh-keygen.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    throw 'ssh-keygen.exe not found (Windows feature "OpenSSH Client").'
}

function Get-SignTool {
    $kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    $tool = Get-ChildItem -Path $kits -Filter signtool.exe -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.Directory.Name -eq 'x64' } |
        Sort-Object { $_.Directory.Parent.Name } -Descending |
        Select-Object -First 1
    if (-not $tool) { throw 'signtool.exe not found (Windows SDK).' }
    return $tool.FullName
}

# --- Inputs ------------------------------------------------------------------
if (-not $KeyFile) { throw 'No signing key: pass -KeyFile or set AVTAIL_SIGNING_KEY.' }
if (-not (Test-Path $KeyFile)) { throw "Signing key not found: $KeyFile" }
$allowedSigners = Join-Path $PSScriptRoot 'release-signing\allowed_signers'
if (-not (Test-Path $allowedSigners)) { throw "Missing $allowedSigners (public key, see README)." }

$builds = @(
    @{ Source = Join-Path $repo 'build\release\bin\AVTail.exe';         Name = 'AVTail-x64.exe' },
    @{ Source = Join-Path $repo 'build\x86-win7-release\bin\AVTail.exe'; Name = 'AVTail-x86.exe' }
)
$version = $null
foreach ($build in $builds) {
    if (-not (Test-Path $build.Source)) { throw "Release build missing: $($build.Source)" }
    $info = (Get-Item $build.Source).VersionInfo.ProductVersion
    if (-not $info) { throw "No version information in $($build.Source)" }
    if ($null -eq $version) { $version = $info }
    elseif ($version -ne $info) { throw "Version mismatch: $version vs. $info ($($build.Source)) - rebuild both." }
}
if ($version.EndsWith('+') -and -not $AllowDirty) {
    throw "Version $version was built from uncommitted changes. Commit, rebuild, or pass -AllowDirty."
}

$safeVersion = $version -replace '[^0-9A-Za-z.+-]', '_'
$target = Join-Path $OutputRoot "AVTail-$safeVersion"
if (Test-Path $target) {
    if (-not $Force) { throw "$target exists - pass -Force to replace it." }
    Remove-Item -Recurse -Force $target
}
New-Item -ItemType Directory -Force $target | Out-Null
Write-Host "Release $version -> $target"

# --- Copy ----------------------------------------------------------------------
foreach ($build in $builds) {
    Copy-Item $build.Source (Join-Path $target $build.Name)
}

# --- Authenticode --------------------------------------------------------------
if ($Authenticode) {
    if (-not $CertThumbprint) { throw 'No certificate: pass -CertThumbprint or set AVTAIL_CODESIGN_THUMBPRINT.' }
    $thumb = $CertThumbprint -replace '\s', ''
    if (-not (Test-Path "Cert:\CurrentUser\My\$thumb")) { throw "Certificate $thumb not in Cert:\CurrentUser\My." }
    $signtool = Get-SignTool
    foreach ($build in $builds) {
        $file = Join-Path $target $build.Name
        $arguments = @('sign', '/sha1', $thumb, '/s', 'My', '/fd', 'sha256')
        if ($TimestampUrl) { $arguments += @('/tr', $TimestampUrl, '/td', 'sha256') }
        $arguments += $file
        & $signtool @arguments
        if ($LASTEXITCODE -ne 0) { throw "signtool failed for $file" }
    }
}

# --- Checksums -----------------------------------------------------------------
$sums = Join-Path $target 'SHA256SUMS.txt'
$lines = Get-ChildItem -Path $target -File | Sort-Object Name | ForEach-Object {
    $hash = (Get-FileHash -Algorithm SHA256 $_.FullName).Hash.ToLowerInvariant()
    "$hash *$($_.Name)"
}
# LF only and no BOM: the format of sha256sum, checkable on any system.
[System.IO.File]::WriteAllText($sums, (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))

# --- SSH signature -------------------------------------------------------------
$keygen = Get-SshKeygen
Write-Host 'Signing SHA256SUMS.txt (ssh-keygen asks for the key passphrase) ...'
& $keygen -Y sign -f $KeyFile -n $namespace $sums
if ($LASTEXITCODE -ne 0) { throw 'ssh-keygen -Y sign failed.' }

# --- Check ---------------------------------------------------------------------
& (Join-Path $PSScriptRoot 'Verify-Release.ps1') -Path $target
if (-not $?) { throw 'Verification of the new release failed.' }
Write-Host "Done: $target"
