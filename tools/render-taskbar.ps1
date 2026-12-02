# Builds and runs tools/render-taskbar.c, writing a PNG of the taskbar indicators.
#   powershell -ExecutionPolicy Bypass -File tools/render-taskbar.ps1 [-Out docs/images/taskbar.png]
param([string]$Out = (Join-Path $PSScriptRoot '..\docs\images\taskbar.png'))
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
$tmp  = Join-Path $root 'build\tools'
New-Item -ItemType Directory -Force $tmp | Out-Null
$exe = Join-Path $tmp 'render-taskbar.exe'
$bmp = Join-Path $tmp 'taskbar.bmp'

& $cc -std=c11 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 `
      -I (Join-Path $root 'src') (Join-Path $PSScriptRoot 'render-taskbar.c') (Join-Path $root 'src\icons.c') `
      -o $exe -lgdi32 -luser32
if ($LASTEXITCODE) { throw 'render-taskbar build failed' }
& $exe $bmp
if ($LASTEXITCODE) { throw 'render-taskbar failed' }

Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
$img = [System.Drawing.Image]::FromFile($bmp)
$img.Save([IO.Path]::GetFullPath($Out), [System.Drawing.Imaging.ImageFormat]::Png)
$img.Dispose()
Write-Host "Wrote $Out"
