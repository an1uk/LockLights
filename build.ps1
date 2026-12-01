# Builds build\<arch>\LockLights.exe with LLVM-MinGW (or another MinGW-w64).
#   powershell -ExecutionPolicy Bypass -File build.ps1 [-Arch x64|arm64] [-Werror] [-Debug] [-Store] [-Define NAME=VALUE,...]
# -Define is for test builds only (e.g. LOCKLIGHTS_BAND_TWO_LINE_DIP=30).
param(
    [ValidateSet('x64', 'arm64')] [string]$Arch = 'x64',
    [switch]$Werror,
    [switch]$Debug,
    [switch]$Store,
    [string[]]$Define = @(),
    [string]$OutputDirectory,
    [string]$CoverageProfile
)
$ErrorActionPreference = 'Stop'

$triple = @{ x64 = 'x86_64-w64-mingw32'; arm64 = 'aarch64-w64-mingw32' }[$Arch]

function Find-Tool([string[]]$names) {
    foreach ($n in $names) {
        $c = Get-Command $n -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($c) { return $c.Source }
    }
    # winget installs LLVM-MinGW here; new shells get it on PATH, old ones may not.
    $pkg = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
    if (Test-Path $pkg) {
        foreach ($n in $names) {
            $hit = Get-ChildItem $pkg -Recurse -Filter "$n.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($hit) { return $hit.FullName }
        }
    }
    return $null
}

$ccNames = @("$triple-clang")
if (!$CoverageProfile) {
    $ccNames += "$triple-gcc"
    if ($Arch -eq 'x64') { $ccNames += 'gcc' }
}
$cc      = Find-Tool $ccNames
$windres = Find-Tool @("$triple-windres") + $(if ($Arch -eq 'x64') { @('windres') } else { @() })
if (-not $cc -or -not $windres) {
    throw "No $Arch MinGW-w64 toolchain found. Install LLVM-MinGW with: winget install MartinStorsjo.LLVM-MinGW.UCRT"
}

$root = $PSScriptRoot
$src  = Join-Path $root 'src'
$out  = Join-Path $root $(if ($Store) { "build\store\bin\$Arch" } else { "build\$Arch" })
if ($OutputDirectory) { $out = [IO.Path]::GetFullPath($OutputDirectory) }
$editionFlags = @()
if ($Store) { $editionFlags += '-DLOCKLIGHTS_STORE' }
New-Item -ItemType Directory -Force $out | Out-Null

Write-Host "Compiler ($Arch): $cc"

# Resources (run from src so relative paths in the .rc resolve).
$resObj = Join-Path $out 'LockLights.res.o'
Push-Location $src
try {
    # -c 65001: the translations in lang\*.rc are UTF-8.
    & $windres -c 65001 -I . -I ..\res -O coff -i LockLights.rc -o $resObj @editionFlags
    if ($LASTEXITCODE) { throw "windres failed" }
} finally { Pop-Location }

$cflags = @('-std=c11', '-Wall', '-Wextra', '-municode', '-mwindows',
            '-DUNICODE', '-D_UNICODE', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00')
if ($Werror) { $cflags += '-Werror' }
$cflags += $editionFlags
foreach ($d in $Define) { $cflags += "-D$d" }
if ($CoverageProfile) {
    $cflags += '-O0', '-fcoverage-mapping', "-fprofile-instr-generate=$CoverageProfile"
}
elseif ($Debug) { $cflags += '-g', '-O0' }
else         { $cflags += '-Os', '-s', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections' }

$sources = Get-ChildItem $src -Filter *.c | ForEach-Object FullName
$libs    = '-luser32', '-lgdi32', '-lshell32', '-lcomdlg32', '-ladvapi32', '-lwtsapi32',
           '-luxtheme', '-ldwmapi', '-lwinhttp', '-lbcrypt', '-lole32', '-loleaut32', '-luuid', '-lsapi'
# DLLs needed only now and then (update checks, the colour picker, the
# Settings window's theming, COM for finding secondary taskbars' clocks)
# load on first use instead of at start-up.
$libs   += 'winhttp.dll', 'bcrypt.dll', 'comdlg32.dll', 'dwmapi.dll', 'uxtheme.dll',
            'ole32.dll', 'oleaut32.dll' |
            ForEach-Object { "-Wl,-Xlink=-delayload:$_" }
$exe     = Join-Path $out 'LockLights.exe'

& $cc @cflags @sources $resObj -static -o $exe @libs
if ($LASTEXITCODE) { throw "compile failed" }

if ($Store) {
    $launcher = Join-Path $out 'LockLightsLaunch.exe'
    & $cc @cflags (Join-Path $root 'packaging\store\launch.c') -static -o $launcher
    if ($LASTEXITCODE) { throw 'Store launcher compile failed' }
}

$size = (Get-Item $exe).Length
Write-Host ("Built {0} ({1:N0} bytes)" -f $exe, $size)
