# Builds and runs the parser and Windows settings tests.
#   powershell -ExecutionPolicy Bypass -File tests/run-tests.ps1
# -StoreWindow also tests the Store executable on a private desktop.
param([switch]$StoreWindow, [switch]$TaskbarWindow, [switch]$Coverage)
$ErrorActionPreference = 'Stop'
$compilerNames = @('x86_64-w64-mingw32-clang')
if (!$Coverage) { $compilerNames += 'x86_64-w64-mingw32-gcc', 'gcc' }
$cc = Get-Command $compilerNames -ErrorAction SilentlyContinue |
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
$fixtures = Join-Path $out ("settings-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixtures | Out-Null
function Get-CoverageFlags([string]$suite) {
    if ($Coverage) {
        '-fcoverage-mapping'
        "-fprofile-instr-generate=$(Join-Path $fixtures "$suite-%m-%p.profraw")"
    }
}
if ($Coverage) {
    $StoreWindow = $TaskbarWindow = $true
}
$instrument = @(Get-CoverageFlags 'unit')
$exe = Join-Path $fixtures 'test_parse.exe'
& $cc @instrument -std=c11 -Wall -Wextra -Werror -I (Join-Path $root 'src') (Join-Path $root 'src\parse.c') `
      (Join-Path $PSScriptRoot 'test_parse.c') -o $exe
if ($LASTEXITCODE) { throw 'test build failed' }
& $exe
if ($LASTEXITCODE) { throw 'tests failed' }

$langExe = Join-Path $fixtures 'test_lang.exe'
& $cc @instrument -std=c11 -Wall -Wextra -Werror -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DLOCKLIGHTS_LANG_TEST `
      -I (Join-Path $root 'src') (Join-Path $root 'src\lang.c') (Join-Path $PSScriptRoot 'test_lang.c') -o $langExe -luser32 -lgdi32
if ($LASTEXITCODE) { throw 'language test build failed' }
& $langExe
if ($LASTEXITCODE) { throw 'language tests failed' }

# Every translation is compiled in, and its LANGUAGE line is the id
# src/lang.c gives it (a mismatch would quietly show English).
$langSource = Get-Content (Join-Path $root 'src\lang.c') -Raw -Encoding UTF8
$rcSource = Get-Content (Join-Path $root 'src\LockLights.rc') -Raw -Encoding UTF8
$table = @{}
foreach ($m in [regex]::Matches($langSource, '\{ L"([^"]+)",.*MAKELANGID\((LANG_\w+),\s*(SUBLANG_\w+)\)')) {
    $table[$m.Groups[1].Value] = "$($m.Groups[2].Value),$($m.Groups[3].Value)"
}
$files = Get-ChildItem (Join-Path $root 'src\lang') -Filter *.rc
foreach ($file in $files) {
    $code = $file.BaseName
    $line = Select-String -LiteralPath $file.FullName -Pattern '^LANGUAGE\s+(LANG_\w+),\s*(SUBLANG_\w+)' | Select-Object -First 1
    if (-not $line) { throw "$($file.Name) has no LANGUAGE line" }
    $declared = "$($line.Matches[0].Groups[1].Value),$($line.Matches[0].Groups[2].Value)"
    if ($table[$code] -ne $declared) { throw "$($file.Name) is $declared but src/lang.c says $($table[$code])" }
    if (-not $rcSource.Contains("#include `"lang/$code.rc`"")) { throw "$($file.Name) is not included in LockLights.rc" }
}
if ($files.Count -ne $table.Count) { throw "src/lang has $($files.Count) translations but src/lang.c lists $($table.Count)" }
Write-Host "language files match src/lang.c ($($files.Count))"

$roaming = Join-Path $fixtures 'Roaming'
$portable = Join-Path $fixtures 'portable'
New-Item -ItemType Directory -Path $roaming, $portable -Force | Out-Null
$settingsExe = Join-Path $fixtures 'test_settings.exe'
& $cc @instrument -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DLOCKLIGHTS_SETTINGS_TEST `
      -I (Join-Path $root 'src') (Join-Path $root 'src\settings.c') (Join-Path $root 'src\locks.c') `
      (Join-Path $PSScriptRoot 'test_settings.c') -o $settingsExe -luser32 -ladvapi32 -lshell32 -lole32 -luuid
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
    $coverageProfilePath = if ($Coverage) { Join-Path $fixtures 'store-%m-%p.profraw' }
    & (Join-Path $root 'build.ps1') -CoverageProfile $coverageProfilePath -Arch x64 -Store -Werror -Define @('LOCKLIGHTS_WINDOW_TEST', 'LOCKLIGHTS_FEEDBACK_TEST', 'LOCKLIGHTS_TEST_TEXT_SCALE=200') -OutputDirectory $windowBin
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
    $coverageProfilePath = if ($Coverage) { Join-Path $fixtures 'desktop-%m-%p.profraw' }
    & (Join-Path $root 'build.ps1') -CoverageProfile $coverageProfilePath -Arch x64 -Werror -Define LOCKLIGHTS_WINDOW_TEST -OutputDirectory $bandBin
    $bandTest = Join-Path $fixtures 'test_taskbar_window.exe'
    & $cc -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE `
          (Join-Path $PSScriptRoot 'test_taskbar_window.c') -o $bandTest -luser32
    if ($LASTEXITCODE) { throw 'Taskbar window test build failed' }
    & $bandTest (Join-Path $bandBin 'LockLights.exe') $fixtures
    if ($LASTEXITCODE) { throw 'Taskbar window tests failed' }
}

if ($Coverage) {
    $profdata = Join-Path (Split-Path $cc) 'llvm-profdata.exe'
    $cov = Join-Path (Split-Path $cc) 'llvm-cov.exe'
    $sources = @(Get-ChildItem (Join-Path $root 'src') -Filter '*.c' | ForEach-Object FullName)
    # Conditional compilation produces different control flow in each edition.
    # Match profiles to the exact binaries that produced their counters.
    $suites = [ordered]@{
        unit = @($exe, '-object', $settingsExe)
        desktop = @(Join-Path $bandBin 'LockLights.exe')
        store = @(Join-Path $windowBin 'LockLights.exe')
    }
    $report = foreach ($suite in $suites.Keys) {
        $raw = @(Get-ChildItem -LiteralPath $fixtures -Filter "$suite-*.profraw" | ForEach-Object FullName)
        if (!$raw.Count) { throw "No LLVM profiles produced for $suite" }
        $merged = Join-Path $fixtures "$suite.profdata"
        & $profdata merge -sparse @raw -o $merged
        if ($LASTEXITCODE) { throw "Profile merge failed for $suite" }
        $objects = $suites[$suite]
        "Suite: $suite"
        & $cov report @objects "-instr-profile=$merged" -sources @sources
        if ($LASTEXITCODE) { throw "Coverage report failed for $suite" }
    }
    $report
    $report | Set-Content -LiteralPath (Join-Path $out 'native-coverage.txt') -Encoding utf8
}
