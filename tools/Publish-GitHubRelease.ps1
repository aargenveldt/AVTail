<#
.SYNOPSIS
    Signs a draft release created by the GitHub workflow (.github/workflows/release.yml)
    and publishes it.

.DESCRIPTION
    The CI builds and tests the EXEs, attests their build provenance and creates
    a DRAFT release with the EXEs, LICENSE, THIRD-PARTY-NOTICES.txt and
    SHA256SUMS.txt - but never signs: the private SSH key stays offline. This
    script finishes the release on the maintainer's machine:

    1. Downloads the assets of the draft release into dist\AVTail-<tag>-ci\.
    2. Checks every checksum in SHA256SUMS.txt and the build provenance of both
       EXEs (gh attestation verify - proves they were built by the workflow of
       this repository from the tagged commit).
    3. Signs SHA256SUMS.txt with the SSH key (ssh-keygen asks for the
       passphrase) and checks the result with Verify-Release.ps1.
    4. Uploads SHA256SUMS.txt.sig to the draft.
    5. With -Publish: publishes the release (draft -> public).

    Authenticode is not available here: signing the EXEs would change them after
    the attested build.

    Requires the GitHub CLI (gh), logged in with write access to the repository.

.PARAMETER Tag
    Release tag, e.g. v1.0.0.

.PARAMETER KeyFile
    Private SSH key. Default: $env:AVTAIL_SIGNING_KEY.

.PARAMETER Publish
    Publish the release after uploading the signature. Without it the release
    stays a draft (check it on GitHub, then publish it there or with
    gh release edit <tag> --draft=false).

.PARAMETER Force
    Replace an existing download folder.

.EXAMPLE
    .\tools\Publish-GitHubRelease.ps1 -Tag v1.0.0

.EXAMPLE
    .\tools\Publish-GitHubRelease.ps1 -Tag v1.0.0 -Publish
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Tag,
    [string]$KeyFile = $env:AVTAIL_SIGNING_KEY,
    [switch]$Publish,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$namespace = 'avtail-release'

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'GitHub CLI (gh) not found.' }
if (-not $KeyFile) { throw 'No signing key: pass -KeyFile or set AVTAIL_SIGNING_KEY.' }
if (-not (Test-Path $KeyFile)) { throw "Signing key not found: $KeyFile" }

# Repository on GitHub (owner/name) from the origin remote of this clone.
$remote = (git -C $repo remote get-url origin).Trim()
if ($remote -notmatch 'github\.com[:/](.+?)(\.git)?$') { throw "origin is not a GitHub repository: $remote" }
$slug = $Matches[1]

$info = gh release view $Tag -R $slug --json isDraft,name | ConvertFrom-Json
if ($LASTEXITCODE -ne 0) { throw "Release $Tag not found in $slug." }
if (-not $info.isDraft) { throw "Release $Tag is already published - signing it now would change public files." }

# --- 1. Download ---------------------------------------------------------------
$target = Join-Path $repo "dist\AVTail-$Tag-ci"
if (Test-Path $target) {
    if (-not $Force) { throw "$target exists - pass -Force to replace it." }
    Remove-Item -Recurse -Force $target
}
New-Item -ItemType Directory -Force $target | Out-Null
gh release download $Tag -R $slug -D $target
if ($LASTEXITCODE -ne 0) { throw 'Download failed.' }
if (Test-Path (Join-Path $target 'SHA256SUMS.txt.sig')) { throw 'The draft already has a signature.' }
Write-Host "Draft $Tag ($($info.name)) -> $target"

# --- 2. Checks before signing ----------------------------------------------------
$sums = Join-Path $target 'SHA256SUMS.txt'
if (-not (Test-Path $sums)) { throw 'SHA256SUMS.txt missing in the draft.' }
$listed = @{}
foreach ($line in [System.IO.File]::ReadAllLines($sums)) {
    if (-not $line.Trim()) { continue }
    if ($line -notmatch '^([0-9a-f]{64}) \*(.+)$') { throw "Bad line in SHA256SUMS.txt: $line" }
    $name = $Matches[2]
    $file = Join-Path $target $name
    if (-not (Test-Path $file)) { throw "Listed but missing: $name" }
    $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    if ($hash -ne $Matches[1]) { throw "Checksum mismatch: $name" }
    $listed[$name] = $true
    Write-Host "OK    sha256:     $name"
}
foreach ($required in @('AVTail-x64.exe', 'AVTail-x86.exe', 'LICENSE', 'THIRD-PARTY-NOTICES.txt')) {
    if (-not $listed.ContainsKey($required)) { throw "Not in SHA256SUMS.txt: $required" }
}
Get-ChildItem -Path $target -File | Where-Object { $_.Name -ne 'SHA256SUMS.txt' -and -not $listed.ContainsKey($_.Name) } |
    ForEach-Object { throw "Unexpected file in the draft: $($_.Name)" }

foreach ($exe in @('AVTail-x64.exe', 'AVTail-x86.exe')) {
    gh attestation verify (Join-Path $target $exe) -R $slug | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Build provenance of $exe could not be verified." }
    Write-Host "OK    provenance: $exe"
}

# --- 3. Sign -----------------------------------------------------------------------
$keygen = Join-Path $env:SystemRoot 'System32\OpenSSH\ssh-keygen.exe'
if (-not (Test-Path $keygen)) { $keygen = (Get-Command ssh-keygen.exe).Source }
Write-Host 'Signing SHA256SUMS.txt (ssh-keygen asks for the key passphrase) ...'
& $keygen -Y sign -f $KeyFile -n $namespace $sums
if ($LASTEXITCODE -ne 0) { throw 'ssh-keygen -Y sign failed.' }
& (Join-Path $PSScriptRoot 'Verify-Release.ps1') -Path $target
if (-not $?) { throw 'Verification failed - nothing uploaded.' }

# --- 4./5. Upload, publish -------------------------------------------------------
gh release upload $Tag (Join-Path $target 'SHA256SUMS.txt.sig') -R $slug
if ($LASTEXITCODE -ne 0) { throw 'Upload of the signature failed.' }
Write-Host "Signature uploaded to the draft $Tag."
if ($Publish) {
    gh release edit $Tag -R $slug --draft=false
    if ($LASTEXITCODE -ne 0) { throw 'Publishing failed.' }
    Write-Host "Release $Tag published."
} else {
    Write-Host "Release $Tag is still a draft - publish it on GitHub or with: gh release edit $Tag -R $slug --draft=false"
}
