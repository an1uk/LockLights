# Builds build/LockLights.exe with a MinGW-w64 toolchain (LLVM-MinGW or GCC).
#   powershell -ExecutionPolicy Bypass -File build.ps1 [-Debug]
param([switch]$Debug)
$ErrorActionPreference = 'Stop'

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

$cc      = Find-Tool 'x86_64-w64-mingw32-clang', 'x86_64-w64-mingw32-gcc', 'gcc'
$windres = Find-Tool 'x86_64-w64-mingw32-windres', 'windres'
if (-not $cc -or -not $windres) {
    throw "MinGW-w64 toolchain not found. Install one with: winget install MartinStorsjo.LLVM-MinGW.UCRT"
}

$root = $PSScriptRoot
$src  = Join-Path $root 'src'
$out  = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null

Write-Host "Compiler: $cc"

# Resources (run from src so relative paths in the .rc resolve).
$resObj = Join-Path $out 'LockLights.res.o'
Push-Location $src
try {
    & $windres -I . -I ..\res -O coff -i LockLights.rc -o $resObj
    if ($LASTEXITCODE) { throw "windres failed" }
} finally { Pop-Location }

$cflags = @('-std=c11', '-Wall', '-Wextra', '-municode', '-mwindows',
            '-DUNICODE', '-D_UNICODE', '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00')
if ($Debug) { $cflags += '-g', '-O0' }
else        { $cflags += '-Os', '-s', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections' }

$sources = Get-ChildItem $src -Filter *.c | ForEach-Object FullName
$libs    = '-luser32', '-lgdi32', '-lshell32', '-lcomdlg32', '-ladvapi32', '-lwtsapi32'
$exe     = Join-Path $out 'LockLights.exe'

& $cc @cflags @sources $resObj -static -o $exe @libs
if ($LASTEXITCODE) { throw "compile failed" }

$size = (Get-Item $exe).Length
Write-Host ("Built {0} ({1:N0} bytes)" -f $exe, $size)
