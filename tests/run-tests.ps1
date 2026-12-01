# Builds and runs the parser and Windows settings tests.
#   powershell -ExecutionPolicy Bypass -File tests/run-tests.ps1
# -StoreWindow also tests the Store executable on a private desktop.
param([switch]$StoreWindow, [switch]$TaskbarWindow)
$ErrorActionPreference = 'Stop'
$cc = Get-Command x86_64-w64-mingw32-clang, x86_64-w64-mingw32-gcc, gcc -ErrorAction SilentlyContinue |
      Select-Object -First 1 -ExpandProperty Source
if (-not $cc) {
    $pkg = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
    $cc = Get-ChildItem $pkg -Recurse -Filter x86_64-w64-mingw32-clang.exe -ErrorAction SilentlyContinue |
          Select-Object -First 1 -ExpandProperty FullName
}
if (-not $cc) { throw 'MinGW-w64 compiler not found' }

$root = Split-Path $PSScriptRoot
$out  = Join-Path $root 'build\tests'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'test_parse.exe'
& $cc -std=c11 -Wall -Wextra -Werror -I (Join-Path $root 'src') (Join-Path $root 'src\parse.c') `
      (Join-Path $PSScriptRoot 'test_parse.c') -o $exe
if ($LASTEXITCODE) { throw 'test build failed' }
& $exe
if ($LASTEXITCODE) { throw 'tests failed' }

$fixtures = Join-Path $out ("settings-" + [guid]::NewGuid().ToString('N'))
$roaming = Join-Path $fixtures 'Roaming'
$portable = Join-Path $fixtures 'portable'
New-Item -ItemType Directory -Path $roaming, $portable -Force | Out-Null
$settingsExe = Join-Path $fixtures 'test_settings.exe'
& $cc -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 `
      -I (Join-Path $root 'src') (Join-Path $root 'src\settings.c') (Join-Path $root 'src\locks.c') `
      (Join-Path $PSScriptRoot 'test_settings.c') -o $settingsExe -luser32 -ladvapi32 -lshell32
if ($LASTEXITCODE) { throw 'settings test build failed' }

$savedAppData = $env:APPDATA
try {
    $env:APPDATA = $roaming
    & $settingsExe (Join-Path $roaming 'LockLights\LockLights.ini')
    if ($LASTEXITCODE) { throw 'installed settings tests failed' }
    $portableExe = Join-Path $portable 'test_settings.exe'
    $portableIni = Join-Path $portable 'LockLights.ini'
    Copy-Item -LiteralPath $settingsExe -Destination $portableExe
    New-Item -ItemType File -Path $portableIni | Out-Null
    & $portableExe $portableIni
    if ($LASTEXITCODE) { throw 'portable settings tests failed' }
} finally {
    $env:APPDATA = $savedAppData
}

if ($StoreWindow) {
    $windowBin = Join-Path $fixtures 'window-bin'
    & (Join-Path $root 'build.ps1') -Arch x64 -Store -Werror -Define @('LOCKLIGHTS_WINDOW_TEST', 'LOCKLIGHTS_TEST_TEXT_SCALE=200') -OutputDirectory $windowBin
    $windowTest = Join-Path $fixtures 'test_store_window.exe'
    & $cc -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 `
          -I (Join-Path $root 'src') (Join-Path $PSScriptRoot 'test_store_window.c') `
          -o $windowTest -loleacc -loleaut32 -lole32 -luuid -luser32
    if ($LASTEXITCODE) { throw 'Store window test build failed' }
    & $windowTest (Join-Path $windowBin 'LockLights.exe') $fixtures
    if ($LASTEXITCODE) { throw 'Store window tests failed' }
}

if ($TaskbarWindow) {
    $bandBin = Join-Path $fixtures 'band-bin'
    & (Join-Path $root 'build.ps1') -Arch x64 -Werror -Define LOCKLIGHTS_WINDOW_TEST -OutputDirectory $bandBin
    $bandTest = Join-Path $fixtures 'test_taskbar_window.exe'
    & $cc -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE `
          (Join-Path $PSScriptRoot 'test_taskbar_window.c') -o $bandTest -luser32
    if ($LASTEXITCODE) { throw 'Taskbar window test build failed' }
    & $bandTest (Join-Path $bandBin 'LockLights.exe') $fixtures
    if ($LASTEXITCODE) { throw 'Taskbar window tests failed' }
}
