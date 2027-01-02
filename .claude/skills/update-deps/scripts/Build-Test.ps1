<#
.SYNOPSIS
    Builds both release presets of AVTail, runs the smoke tests and checks the
    versions built in. Run it inside the repository.

.DESCRIPTION
    Builds both presets in parallel. Complete output: build\deps-<preset>.log.
    Last line "RESULT: OK" and exit code 0 only if everything passed.

.PARAMETER Expect
    Lines that must appear in "AVTailSmokeTests --build-info", without the
    leading dash, separated by commas, e.g. "toml++: 3.5.3,PCRE2: 10.50".

.PARAMETER BuildPreset
    Internal, with -Arch: configures and builds one preset in this process.
#>
[CmdletBinding(DefaultParameterSetName = 'All')]
param(
    [Parameter(Mandatory = $true, ParameterSetName = 'All')][string[]]$Expect,
    [Parameter(Mandatory = $true, ParameterSetName = 'One')][string]$BuildPreset,
    [Parameter(Mandatory = $true, ParameterSetName = 'One')][string]$Arch
)

# Native programs write to stderr without failing; exit codes decide.
$ErrorActionPreference = 'Continue'
# With "powershell -File" a list arrives as one string.
$Expect = @($Expect | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })

function Stop-Failed([string]$Message, [string]$Log) {
    if ($Log -and (Test-Path $Log)) { Get-Content $Log -Tail 40 }
    Write-Output "RESULT: FAILED - $Message"
    exit 1
}

$root = git rev-parse --show-toplevel
if ($LASTEXITCODE -ne 0) { Stop-Failed 'not inside a Git repository' }
Set-Location $root
$manifest = Get-Content vcpkg.json -Raw | ConvertFrom-Json
if (-not (Select-String -Path CMakeLists.txt -SimpleMatch "project(AVTail VERSION $($manifest.version) " -Quiet)) {
    Stop-Failed "CMakeLists.txt and vcpkg.json ($($manifest.version)) have different versions"
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { Stop-Failed 'vswhere.exe not found' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { Stop-Failed 'no Visual Studio with the C++ tools found' }
$devShell = Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll'

if ($BuildPreset) {
    # VsDevCmd.bat calls vswhere.exe by name.
    $env:PATH += ';' + (Split-Path $vswhere)
    Import-Module $devShell
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=$Arch -host_arch=x64" | Out-Null
    $env:VCPKG_ROOT = Join-Path $vs 'VC\vcpkg'
    cmake --preset $BuildPreset
    if ($LASTEXITCODE -ne 0) { 'STEP FAILED: configure'; exit 1 }
    cmake --build --preset $BuildPreset
    if ($LASTEXITCODE -ne 0) { 'STEP FAILED: build'; exit 1 }
    exit 0
}

New-Item -ItemType Directory -Force build | Out-Null

# Both presets build at the same time, each with half of the cores. One child
# process per preset: the x64 and x86 environments must not mix. cmd does the
# redirection - PowerShell 5.1 would turn stderr into errors.
$jobs = [Math]::Max(1, [int][Math]::Floor([Environment]::ProcessorCount / 2))
$env:CMAKE_BUILD_PARALLEL_LEVEL = $jobs
$env:VCPKG_MAX_CONCURRENCY = $jobs
$builds = foreach ($target in @(@('x64', 'release'), @('x86', 'x86-win7-release'))) {
    $arch, $preset = $target
    $log = "build\deps-$preset.log"
    $command = "/s /c `"powershell -NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -BuildPreset $preset -Arch $arch > `"$log`" 2>&1`""
    $process = Start-Process cmd.exe -ArgumentList $command -WorkingDirectory $root -NoNewWindow -PassThru
    $null = $process.Handle  # keeps ExitCode readable after the process has ended
    [pscustomobject]@{ Preset = $preset; Log = $log; Process = $process }
}
$builds | ForEach-Object { $_.Process.WaitForExit() }

# The smoke tests run one after the other, so that they cannot disturb each other.
foreach ($item in $builds) {
    $preset = $item.Preset
    $log = $item.Log
    $output = @(Get-Content $log)
    if ($item.Process.ExitCode -ne 0) { Stop-Failed "$preset does not build" $log }

    $bin = "build\$preset\bin"
    $tests = @(& "$bin\AVTailSmokeTests.exe" 2>&1 | ForEach-Object { "$_" })
    $code = $LASTEXITCODE
    $tests | Out-File $log -Append -Encoding default
    if ($code -ne 0) { Stop-Failed "$preset smoke tests, exit code $code" $log }

    $info = @(& "$bin\AVTailSmokeTests.exe" --build-info)
    foreach ($line in $Expect + "vcpkg baseline: ``$($manifest.'builtin-baseline')``") {
        if ($info -notcontains "- $line") { Stop-Failed "$preset build info lacks '$line': $($info -join ' ')" }
    }
    $version = (Get-Item "$bin\AVTail.exe").VersionInfo.FileVersion
    if (-not $version.StartsWith("$($manifest.version).")) { Stop-Failed "$preset AVTail.exe has version $version" }

    $warnings = @($output | Select-String -Pattern 'warning (C|LNK|RC)\d+').Count
    "${preset}: AVTail $version, $($tests[-1]), $warnings compiler warnings"
    $info
    $output | Select-String -SimpleMatch 'CheckWin7Imports:' | ForEach-Object { "  $($_.Line -replace '.*/bin/', '')" }
}
'RESULT: OK'
