<#
.SYNOPSIS
    Checks that the PodClass Windows 11 development toolchain is installed.

.DESCRIPTION
    Prints one line per tool with its version and an OK / FAIL / WARN status.
    Exits with code 0 when every required tool is present and new enough,
    and with code 1 otherwise, so it can be used in scripts and CI.

    Works in Windows PowerShell 5.1 and PowerShell 7+.
    This file is plain ASCII on purpose (no byte-order-mark problems in 5.1).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\verify-env.ps1
#>

[CmdletBinding()]
param()

Set-StrictMode -Version Latest
# 'Continue', not 'Stop': in Windows PowerShell 5.1, a native tool writing to
# stderr (cl.exe prints its banner there) would otherwise abort the script.
$ErrorActionPreference = 'Continue'

# Minimum versions (see docs/setup/windows-11.md).
$MinCMake = [version]'4.0'
$MinNode  = [version]'22.0'
$MinGit   = [version]'2.40'

$script:Failures = 0
$script:Warnings = 0

function Write-Status {
    param(
        [ValidateSet('OK', 'FAIL', 'WARN')] [string] $Status,
        [string] $Name,
        [string] $Detail
    )
    $color = @{ OK = 'Green'; FAIL = 'Red'; WARN = 'Yellow' }[$Status]
    Write-Host ('[{0,-4}] ' -f $Status) -ForegroundColor $color -NoNewline
    Write-Host ('{0,-14} {1}' -f $Name, $Detail)
    if ($Status -eq 'FAIL') { $script:Failures++ }
    if ($Status -eq 'WARN') { $script:Warnings++ }
}

# Returns the first "1.2.3"-style version found in a string, or $null.
function Get-VersionFromText {
    param([string] $Text)
    if ($Text -match '(\d+\.\d+(\.\d+)?)') { return [version]$Matches[1] }
    return $null
}

# Runs "<command> <args>" and returns its first output line, or $null if missing.
function Get-ToolOutput {
    param([string] $Command, [string[]] $Arguments)
    if (-not (Get-Command $Command -ErrorAction SilentlyContinue)) { return $null }
    try {
        $out = & $Command @Arguments 2>&1 | Select-Object -First 1
        return [string]$out
    } catch {
        return $null
    }
}

function Test-VersionedTool {
    param(
        [string]  $Name,
        [string]  $Command,
        [string[]] $Arguments,
        [version] $Minimum,
        [string]  $Hint
    )
    $out = Get-ToolOutput -Command $Command -Arguments $Arguments
    if (-not $out) {
        Write-Status FAIL $Name "not found on PATH. $Hint"
        return
    }
    $ver = Get-VersionFromText $out
    if ($null -eq $ver) {
        Write-Status WARN $Name "found, but could not read version from: $out"
    } elseif ($Minimum -and $ver -lt $Minimum) {
        Write-Status FAIL $Name "$ver is older than required $Minimum. $Hint"
    } else {
        Write-Status OK $Name "$ver"
    }
}

Write-Host ''
Write-Host 'PodClass environment check' -ForegroundColor Cyan
Write-Host ('PowerShell {0} on {1}' -f $PSVersionTable.PSVersion, [Environment]::OSVersion.VersionString)
Write-Host ''

# --- 1. MSVC (Visual Studio Build Tools, C++ workload) ----------------------
# vswhere.exe ships with the Visual Studio Installer and finds every VS / Build Tools install.
$vsPath = $null
$vswhere = $null
if (${env:ProgramFiles(x86)}) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
}
if ($vswhere -and (Test-Path $vswhere)) {
    $vsPath = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath
}
if ($vsPath) {
    $vsVer = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property catalog_productDisplayVersion
    Write-Status OK 'MSVC (VS)' "C++ tools installed: $vsPath (version $vsVer)"
} else {
    Write-Status FAIL 'MSVC (VS)' 'Visual Studio / Build Tools with the C++ workload not found. See docs/setup/windows-11.md step 1.'
}

# cl.exe is only on PATH inside a Developer PowerShell / Developer Command Prompt.
if (Get-Command cl.exe -ErrorAction SilentlyContinue) {
    $clBanner = (& cl.exe 2>&1 | Select-Object -First 1) -join ''
    $clVer = Get-VersionFromText $clBanner
    Write-Status OK 'cl.exe' "$clVer (this shell is a Developer shell)"
} else {
    Write-Status WARN 'cl.exe' 'not on PATH in this shell. Normal outside "Developer PowerShell for VS"; open that shell to build.'
}

# --- 2. CMake, Ninja, Git ----------------------------------------------------
Test-VersionedTool -Name 'CMake' -Command 'cmake' -Arguments @('--version') `
    -Minimum $MinCMake -Hint 'Install: winget install --id Kitware.CMake -e'
Test-VersionedTool -Name 'Ninja' -Command 'ninja' -Arguments @('--version') `
    -Minimum $null -Hint 'Install: winget install --id Ninja-build.Ninja -e'
Test-VersionedTool -Name 'Git' -Command 'git' -Arguments @('--version') `
    -Minimum $MinGit -Hint 'Install: winget install --id Git.Git -e'

# --- 3. vcpkg ------------------------------------------------------------------
if (-not $env:VCPKG_ROOT) {
    Write-Status FAIL 'VCPKG_ROOT' 'environment variable is not set. See docs/setup/windows-11.md step 4.'
} elseif (-not (Test-Path (Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'))) {
    Write-Status FAIL 'VCPKG_ROOT' "$env:VCPKG_ROOT does not contain scripts\buildsystems\vcpkg.cmake"
} else {
    Write-Status OK 'VCPKG_ROOT' $env:VCPKG_ROOT
}

$vcpkgExe = $null
if (Get-Command vcpkg -ErrorAction SilentlyContinue) {
    $vcpkgExe = 'vcpkg'
} elseif ($env:VCPKG_ROOT -and (Test-Path (Join-Path $env:VCPKG_ROOT 'vcpkg.exe'))) {
    $vcpkgExe = Join-Path $env:VCPKG_ROOT 'vcpkg.exe'
}
if ($vcpkgExe) {
    $vcpkgOut = [string](& $vcpkgExe version 2>&1 | Select-Object -First 1)
    Write-Status OK 'vcpkg' $vcpkgOut.Trim()
    if (-not (Get-Command vcpkg -ErrorAction SilentlyContinue)) {
        Write-Status WARN 'vcpkg PATH' 'vcpkg.exe works but is not on PATH; add %VCPKG_ROOT% to PATH.'
    }
} else {
    Write-Status FAIL 'vcpkg' 'not found. Clone and bootstrap it (docs/setup/windows-11.md step 4).'
}

# --- 4. Node.js and npm ----------------------------------------------------------
Test-VersionedTool -Name 'Node.js' -Command 'node' -Arguments @('--version') `
    -Minimum $MinNode -Hint 'Install: winget install --id OpenJS.NodeJS.LTS -e'
# On Windows npm is a .cmd shim; calling 'npm.cmd' avoids the npm.ps1 shim, which
# is blocked when the execution policy is Restricted.
$npmCommand = 'npm'
if ([Environment]::OSVersion.Platform -eq 'Win32NT') { $npmCommand = 'npm.cmd' }
Test-VersionedTool -Name 'npm' -Command $npmCommand -Arguments @('--version') `
    -Minimum $null -Hint 'npm ships with Node.js; reinstall Node.js LTS.'

# --- 5. Optional: VS Code ----------------------------------------------------------
if (Get-Command code -ErrorAction SilentlyContinue) {
    Write-Status OK 'VS Code' ((& code --version 2>&1 | Select-Object -First 1) -join '')
} else {
    Write-Status WARN 'VS Code' 'not on PATH (optional). Install: winget install --id Microsoft.VisualStudioCode -e'
}

# --- Summary ------------------------------------------------------------------------
Write-Host ''
if ($script:Failures -eq 0) {
    Write-Host ("All required tools found. Warnings: {0}." -f $script:Warnings) -ForegroundColor Green
    exit 0
} else {
    Write-Host ("{0} required tool(s) missing or too old. Warnings: {1}. Fix the FAIL lines above and run again." -f $script:Failures, $script:Warnings) -ForegroundColor Red
    exit 1
}
