<#
.SYNOPSIS
    Cuts the entries of a release out of the version history in README.md.

.DESCRIPTION
    Reads the section "## Version history" of README.md and returns the
    entries (### headings with their bullets) of every version after
    -PreviousVersion up to and including -Version, newest first - the
    changes a release brings compared with the previous one.

    Used by .github/workflows/release.yml for the description of the draft
    release; runs in Windows PowerShell 5.1 and PowerShell 7.

    Fails if README.md has no entry for -Version: every version change needs
    one (see README, section "Versioning").

.PARAMETER Version
    Version of the release, e.g. 1.8.0.

.PARAMETER PreviousVersion
    Version of the previous published release, e.g. 1.1.1. Empty: only the
    entry of -Version.

.PARAMETER Readme
    Path of README.md (default: README.md in the repository root).

.EXAMPLE
    tools\Get-ReleaseNotes.ps1 -Version 1.8.0 -PreviousVersion 1.1.1
#>
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$PreviousVersion = '',
    [string]$Readme = (Join-Path (Split-Path $PSScriptRoot -Parent) 'README.md')
)

$ErrorActionPreference = 'Stop'

$current = [version]$Version
$previous = $null
if ($PreviousVersion) {
    $previous = [version]$PreviousVersion
}

$lines = [System.IO.File]::ReadAllLines($Readme, [System.Text.Encoding]::UTF8)

# Abschnitt "## Version history" bis zur naechsten Trennlinie bzw. "## ".
$start = -1
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match '^## Version history\s*$') {
        $start = $i + 1
        break
    }
}
if ($start -lt 0) {
    throw "No section '## Version history' in $Readme"
}

$entries = New-Object System.Collections.Generic.List[object]
$entry = $null
for ($i = $start; $i -lt $lines.Count; $i++) {
    $line = $lines[$i]
    if ($line -match '^(## |---\s*$)') {
        break
    }
    if ($line -match '^### \[?(\d+\.\d+\.\d+)') {
        $entry = [pscustomobject]@{ Version = [version]$Matches[1]; Lines = New-Object System.Collections.Generic.List[string] }
        $entries.Add($entry)
    }
    if ($entry) {
        $entry.Lines.Add($line)
    }
}

if (-not ($entries | Where-Object { $_.Version -eq $current })) {
    throw "README.md has no version history entry for $Version"
}

$selected = $entries | Where-Object {
    $_.Version -le $current -and (-not $previous -or $_.Version -gt $previous)
} | Sort-Object Version -Descending

$out = New-Object System.Collections.Generic.List[string]
foreach ($e in $selected) {
    # Leerzeilen am Ende eines Eintrags weglassen, eine zwischen den Eintraegen.
    $text = ($e.Lines -join "`n").TrimEnd()
    $out.Add($text)
}
$out -join "`n`n"
