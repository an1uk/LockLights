# Builds and runs the unit tests (tests/test_parse.c).
#   powershell -ExecutionPolicy Bypass -File tests/run-tests.ps1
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
