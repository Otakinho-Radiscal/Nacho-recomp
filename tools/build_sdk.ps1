<#
build_sdk.ps1 - builds the ReXGlue SDK that the port is made for, with the
port's patches (patches/rexglue-sdk).

    .\tools\build_sdk.ps1          lean: the Release configuration only, without the unit
                                   tests, the Tracy profiler or the .pdb files. Enough to
                                   build and play the port (the win-amd64-release preset).
    .\tools\build_sdk.ps1 -Full    also Debug and RelWithDebInfo, with Tracy and the .pdb
                                   files, to debug or profile the port. About three times
                                   the build time and ten times the size.

Other switches:
    -Ref <tag>          the SDK release to build (default v0.13.0)
    -Dir <path>         where the SDK lives (default rexglue-sdk next to the port)
    -Prune              delete the SDK's build folder once it is installed; what the
                        port uses stays in out/install, but the next SDK build starts over
    -CMakeArgs <args>   more options for the SDK's configure step

On Windows, run . .\dev-shell.ps1 first.
#>
[CmdletBinding()]
param(
    [switch]$Full,
    [switch]$Prune,
    [string]$Ref = 'v0.13.0',
    [string]$Dir,
    [string[]]$CMakeArgs = @()
)

$ErrorActionPreference = 'Stop'
$started = Get-Date
$root = Split-Path -Parent $PSScriptRoot
if (-not $Dir) { $Dir = Join-Path $root 'rexglue-sdk' }
$Dir = [System.IO.Path]::GetFullPath($Dir)
# Windows PowerShell 5.1 has no $IsLinux; there it is $null, so Windows.
$preset = if ($IsLinux) { 'linux-amd64' } else { 'win-amd64' }
$build = Join-Path $Dir "out/build/$preset"
$install = Join-Path $Dir "out/install/$preset"

# Runs a native command and stops when it fails.
function Invoke-Native([string]$What, [scriptblock]$Command) {
    Write-Host "==> $What" -ForegroundColor Cyan
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}

# Whether a git command succeeds, without its messages. Windows PowerShell 5.1
# turns a redirected stderr into errors, which 'Stop' would throw.
function Test-Git([string[]]$GitArgs) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & git @GitArgs 2>&1 | Out-Null
        return $LASTEXITCODE -eq 0
    } finally {
        $ErrorActionPreference = $old
    }
}

# A git command's output, or $null when it fails.
function Get-Git([string[]]$GitArgs) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $out = & git @GitArgs 2>$null
        if ($LASTEXITCODE -ne 0) { return $null }
        return "$out".Trim()
    } finally {
        $ErrorActionPreference = $old
    }
}

function Get-Size([string]$Path) {
    if (-not (Test-Path $Path)) { return 0 }
    $sum = (Get-ChildItem $Path -Recurse -File -Force | Measure-Object Length -Sum).Sum
    if ($sum) { return $sum } else { return 0 }
}

foreach ($tool in 'git', 'cmake', 'ninja') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "$tool was not found. On Windows, run . .\dev-shell.ps1 first."
    }
}

# On Windows, a Windows cmake (Visual Studio's, or the one CI installs): the
# cmake of MSYS2, devkitPro, Cygwin or Git for Windows names the system
# "MSYS", and the SDK's win-* presets turn off ("Could not use disabled preset").
if (-not $IsLinux) {
    $cmake = (Get-Command cmake).Source
    if ($cmake -match 'msys|cygwin|mingw|devkitPro|Git\\usr\\bin') {
        throw "This window's cmake is $cmake, which turns off the SDK's win-* presets. Run . .\dev-shell.ps1 first, in this window."
    }
}

# 1) The SDK's source, only the commit of the release (the full history is
#    over a gigabyte).
if (-not (Test-Path (Join-Path $Dir 'CMakeLists.txt'))) {
    Invoke-Native "Downloading the ReXGlue SDK $Ref" {
        # As the repository has it, LF, which the patches are made against.
        git -c core.autocrlf=false clone --recursive --depth 1 --shallow-submodules --branch $Ref `
            https://github.com/rexglue/rexglue-sdk.git $Dir
    }
} else {
    $head = Get-Git @('-C', $Dir, 'rev-parse', 'HEAD')
    $wanted = Get-Git @('-C', $Dir, 'rev-parse', "$Ref^{commit}")
    if (-not $wanted -or $head -ne $wanted) {
        Write-Warning "$Dir is not at $Ref; building it as it is."
    }
}

# 2) The port's patches, each once.
$patches = Get-ChildItem (Join-Path $root 'patches/rexglue-sdk') -Filter '*.patch' | Sort-Object Name
foreach ($patch in $patches) {
    if (Test-Git @('-C', $Dir, 'apply', '--reverse', '--check', $patch.FullName)) {
        Write-Host "    $($patch.Name): already applied"
        continue
    }
    if (-not (Test-Git @('-C', $Dir, 'apply', '--check', $patch.FullName))) {
        throw "$($patch.Name) does not apply to $Dir. Is it at $Ref?"
    }
    Invoke-Native "Applying $($patch.Name)" { git -C $Dir apply $patch.FullName }
}

# 3) Configure. The unit tests are for the SDK's own work, never needed here.
$options = @('-DREXGLUE_BUILD_TESTS=OFF')
if ($Full) {
    $options += '-DCMAKE_CONFIGURATION_TYPES=Debug;Release;RelWithDebInfo',
                '-DCMAKE_DEFAULT_BUILD_TYPE=Debug',
                '-DREXGLUE_ENABLE_TRACY=ON'
    $configs = @('Debug', 'Release', 'RelWithDebInfo')
} else {
    # Tracy only works outside Release, so the lean build doesn't need it.
    $options += '-DCMAKE_CONFIGURATION_TYPES=Release',
                '-DCMAKE_DEFAULT_BUILD_TYPE=Release',
                '-DREXGLUE_ENABLE_TRACY=OFF'
    $configs = @('Release')
}
$options += $CMakeArgs
$kind = if ($Full) { 'full' } else { 'lean' }

Push-Location $Dir
try {
    Invoke-Native "Configuring ($kind)" { cmake --preset $preset @options }
} finally {
    Pop-Location
}

# 4) Build, then install into a clean folder, so a lean build doesn't keep
#    what an earlier full one left there.
foreach ($config in $configs) {
    Invoke-Native "Building $config" { cmake --build $build --config $config --parallel }
}
if (Test-Path $install) { Remove-Item -Recurse -Force $install }
foreach ($config in $configs) {
    Invoke-Native "Installing $config" { cmake --install $build --config $config }
}
if (-not $Full) {
    Get-ChildItem $install -Recurse -Filter '*.pdb' | Remove-Item -Force
}

if ($Prune) {
    Write-Host "==> Deleting $build" -ForegroundColor Cyan
    Remove-Item -Recurse -Force $build
}

$minutes = ((Get-Date) - $started).TotalMinutes
$megabytes = (Get-Size $install) / 1MB
Write-Host ''
Write-Host ('ReXGlue SDK ({0}) installed in {1} ({2:N0} MB, {3:N1} min).' -f $kind, $install, $megabytes, $minutes) -ForegroundColor Green
Write-Host "If CMake doesn't find it, configure the port with -Drexglue_DIR=$(Join-Path $install 'lib/cmake/rexglue')"
if (-not $Full) {
    Write-Host 'Lean SDK: build the port with the release preset (cmake --build --preset win-amd64-release).'
}
