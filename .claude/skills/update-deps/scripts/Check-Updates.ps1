<#
.SYNOPSIS
    Compares the vcpkg libraries of AVTail with the current vcpkg catalog and
    lists the open "Dependency update available" issues. Changes nothing.

.DESCRIPTION
    Same comparison as .github/workflows/deps-check.yml. Requires the GitHub
    CLI (gh), logged in. Run it inside the repository.
    Last line: "UPDATES: yes" or "UPDATES: no". Exit code 1 on errors.
#>
$ErrorActionPreference = 'Stop'
$root = git rev-parse --show-toplevel
if ($LASTEXITCODE -ne 0) { throw 'Not inside a Git repository.' }

$manifest = Get-Content (Join-Path $root 'vcpkg.json') -Raw | ConvertFrom-Json
$baseline = $manifest.'builtin-baseline'
if ($baseline -notmatch '^[0-9a-f]{40}$') { throw "vcpkg.json has no valid builtin-baseline: '$baseline'" }
$head = gh api repos/microsoft/vcpkg/commits/master --jq .sha
if ($LASTEXITCODE -ne 0 -or $head -notmatch '^[0-9a-f]{40}$') { throw 'Cannot read the HEAD commit of microsoft/vcpkg.' }

[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$client = New-Object Net.WebClient

# Version as vcpkg writes it: "10.45", with "#n" for a port version. Cut out of
# the text: ConvertFrom-Json of PowerShell 5.1 is unreliable for files this big.
function Get-PortVersion([string]$Json, [string]$Port) {
    $pattern = '"' + [regex]::Escape($Port) + '":\s*\{\s*"baseline":\s*"([^"]+)",\s*"port-version":\s*(\d+)'
    $match = [regex]::Match($Json, $pattern)
    if (-not $match.Success) { throw "Port '$Port' not found in the vcpkg baseline." }
    if ([int]$match.Groups[2].Value -gt 0) { return $match.Groups[1].Value + '#' + $match.Groups[2].Value }
    return $match.Groups[1].Value
}

$raw = 'https://raw.githubusercontent.com/microsoft/vcpkg'
$old = $client.DownloadString("$raw/$baseline/versions/baseline.json")
$new = $client.DownloadString("$raw/$head/versions/baseline.json")

"AVTail:   $($manifest.version)"
"Baseline: $baseline"
"HEAD:     $head"
$updates = $false
foreach ($dependency in $manifest.dependencies) {
    $port = if ($dependency -is [string]) { $dependency } else { $dependency.name }
    $from = Get-PortVersion $old $port
    $to = Get-PortVersion $new $port
    if ($from -ne $to) {
        $updates = $true
        "  ${port}: $from -> $to  (UPDATE)"
    } else {
        "  ${port}: $from"
    }
}

$json = gh issue list --label dependencies --state open --limit 100 --json 'number,title,labels'
if ($LASTEXITCODE -ne 0) { throw 'Cannot read the GitHub issues.' }
# Assign first: PowerShell 5.1 passes a JSON array down the pipe as one object.
$all = $json | ConvertFrom-Json
$issues = @($all | Where-Object { $_.title -like 'Dependency update available*' })
"Open issues: $($issues.Count)"
foreach ($issue in $issues) {
    "  #$($issue.number) [$(($issue.labels | ForEach-Object { $_.name }) -join ', ')] $($issue.title)"
}
"UPDATES: $(if ($updates) { 'yes' } else { 'no' })"
