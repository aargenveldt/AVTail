<#
.SYNOPSIS
    Checks an AVTail release folder: SSH signature of SHA256SUMS.txt, the
    checksums of all listed files and (if present) the Authenticode signatures.

.PARAMETER Path
    Release folder with SHA256SUMS.txt and SHA256SUMS.txt.sig.

.PARAMETER AllowedSigners
    allowed_signers file with the public key. Default: tools\release-signing\allowed_signers.

.PARAMETER CodeSignCertificate
    Public certificate (.cer) of the self-signed Authenticode signature.
    Default: tools\release-signing\AVTail-codesign.cer (if present).

.EXAMPLE
    .\tools\Verify-Release.ps1 -Path .\dist\AVTail-1.0.0.250-8d7291f
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Path,
    [string]$AllowedSigners = (Join-Path $PSScriptRoot 'release-signing\allowed_signers'),
    [string]$CodeSignCertificate = (Join-Path $PSScriptRoot 'release-signing\AVTail-codesign.cer')
)

$ErrorActionPreference = 'Stop'
$identity = 'aargenveldt'
$namespace = 'avtail-release'
$sums = Join-Path $Path 'SHA256SUMS.txt'
$signature = "$sums.sig"
$failed = $false

foreach ($file in @($sums, $signature, $AllowedSigners)) {
    if (-not (Test-Path $file)) { throw "Missing: $file" }
}

# --- 1. Signature of the checksum list -----------------------------------------
$keygen = Join-Path $env:SystemRoot 'System32\OpenSSH\ssh-keygen.exe'
if (-not (Test-Path $keygen)) { $keygen = (Get-Command ssh-keygen.exe).Source }
$out = [System.IO.Path]::GetTempFileName()
$err = [System.IO.Path]::GetTempFileName()
try {
    # The signed data comes on stdin, byte for byte (no PowerShell pipeline).
    $process = Start-Process -FilePath $keygen -NoNewWindow -Wait -PassThru `
        -ArgumentList @('-Y', 'verify', '-f', "`"$AllowedSigners`"", '-I', $identity, '-n', $namespace, '-s', "`"$signature`"") `
        -RedirectStandardInput $sums -RedirectStandardOutput $out -RedirectStandardError $err
    $message = ((Get-Content $out -Raw) + (Get-Content $err -Raw)).Trim()
} finally {
    Remove-Item $out, $err -ErrorAction SilentlyContinue
}
if ($process.ExitCode -eq 0) {
    Write-Host "OK    signature: $message"
} else {
    Write-Host "FAIL  signature: $message" -ForegroundColor Red
    $failed = $true
}

# --- 2. Checksums --------------------------------------------------------------
$listed = @{}
foreach ($line in [System.IO.File]::ReadAllLines($sums)) {
    if ($line -notmatch '^([0-9a-f]{64}) \*(.+)$') {
        if ($line.Trim()) { Write-Host "FAIL  bad line: $line" -ForegroundColor Red; $failed = $true }
        continue
    }
    $name = $Matches[2]
    $listed[$name] = $true
    $file = Join-Path $Path $name
    if (-not (Test-Path $file)) {
        Write-Host "FAIL  missing: $name" -ForegroundColor Red; $failed = $true; continue
    }
    $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    if ($hash -eq $Matches[1]) { Write-Host "OK    sha256:    $name" }
    else { Write-Host "FAIL  sha256:    $name (modified)" -ForegroundColor Red; $failed = $true }
}
Get-ChildItem -Path $Path -File | Where-Object {
    $_.Name -ne 'SHA256SUMS.txt' -and $_.Name -ne 'SHA256SUMS.txt.sig' -and -not $listed.ContainsKey($_.Name)
} | ForEach-Object { Write-Host "WARN  not listed: $($_.Name)" -ForegroundColor Yellow }

# --- 3. Authenticode (only where present) --------------------------------------
$expected = $null
if (Test-Path $CodeSignCertificate) {
    $expected = (New-Object System.Security.Cryptography.X509Certificates.X509Certificate2($CodeSignCertificate)).Thumbprint
}
Get-ChildItem -Path $Path -Filter *.exe | ForEach-Object {
    $sig = Get-AuthenticodeSignature $_.FullName
    if ($sig.Status -eq 'NotSigned') { return }
    if ($sig.Status -eq 'HashMismatch') {
        Write-Host "FAIL  authenticode: $($_.Name) (modified after signing)" -ForegroundColor Red; $failed = $true; return
    }
    $thumb = if ($sig.SignerCertificate) { $sig.SignerCertificate.Thumbprint } else { '' }
    if ($expected -and $thumb -ne $expected) {
        Write-Host "FAIL  authenticode: $($_.Name) signed by an unknown certificate ($thumb)" -ForegroundColor Red; $failed = $true; return
    }
    # A self-signed certificate is "UnknownError"/untrusted on machines that do
    # not trust it - the hash is still intact, which is what counts here.
    Write-Host "OK    authenticode: $($_.Name) ($($sig.Status), $thumb)"
}

if ($failed) {
    Write-Host 'RESULT: FAILED' -ForegroundColor Red
    exit 1
}
Write-Host 'RESULT: OK'
