# Builds the optional Command Palette Dock add-on into build\dock\<arch>\:
# the package layout Windows registers (AppxManifest.xml, the exe, Assets).
#   powershell -ExecutionPolicy Bypass -File dock\build.ps1 [-Arch x64|arm64]
# Needs the .NET 10 SDK. Uses Native AOT (smallest memory use) when the
# Visual Studio C++ linker is installed, as on GitHub's build machines;
# otherwise a self-contained, trimmed .NET build that behaves the same.
param(
    [ValidateSet('x64', 'arm64')] [string]$Arch = 'x64',
    [ValidateSet('auto', 'on', 'off')] [string]$Aot = 'auto'
)
$ErrorActionPreference = 'Stop'

$root    = Split-Path $PSScriptRoot -Parent
$project = Join-Path $PSScriptRoot 'LockLightsDock\LockLightsDock.csproj'
$out     = Join-Path $root "build\dock\$Arch"
$publish = Join-Path $root "build\dock-publish\$Arch"

if ($Aot -eq 'auto') {
    # Native AOT links with MSVC's link.exe (Visual Studio C++ tools).
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $hasVc = (Test-Path $vswhere) -and
             (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath)
    $Aot = if ($hasVc) { 'on' } else { 'off' }
}
$aotFlag = if ($Aot -eq 'on') { 'true' } else { 'false' }
Write-Host "Dock add-on ($Arch), Native AOT: $Aot"

$dotnet = (Get-Command dotnet -ErrorAction SilentlyContinue).Source
if (-not $dotnet) { $dotnet = "$env:ProgramFiles\dotnet\dotnet.exe" }
if (Test-Path $publish) { Remove-Item -Recurse -Force $publish }
& $dotnet publish $project -c Release -r "win-$Arch" -p:Platform=$Arch `
    -p:PublishAot=$aotFlag -o $publish --nologo
if ($LASTEXITCODE) { throw 'dotnet publish failed' }

if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null
# The exe and anything it needs; no debug symbols.
Get-ChildItem $publish -File | Where-Object Extension -ne '.pdb' | Copy-Item -Destination $out
Copy-Item (Join-Path $PSScriptRoot 'LockLightsDock\Assets') $out -Recurse
New-Item -ItemType Directory -Force (Join-Path $out 'Public') | Out-Null

# Package.appxmanifest with the build-time tokens filled in.
$version = (Select-String -Path (Join-Path $root 'src\resource.h') -Pattern '#define APP_VERSION\s+"([^"]+)"').Matches[0].Groups[1].Value
$manifest = Get-Content (Join-Path $PSScriptRoot 'LockLightsDock\Package.appxmanifest') -Raw
$manifest = $manifest.Replace('$targetnametoken$', 'LockLightsDock').Replace('$targetentrypoint$', 'Windows.FullTrustApplication')
$manifest = $manifest -replace 'Version="\d+\.\d+\.\d+\.\d+" />', "Version=`"$version.0`" ProcessorArchitecture=`"$Arch`" />"
[IO.File]::WriteAllText((Join-Path $out 'AppxManifest.xml'), $manifest, (New-Object System.Text.UTF8Encoding $false))

$size = (Get-ChildItem $out -Recurse -File | Measure-Object Length -Sum).Sum
Write-Host ("Built {0} ({1:N0} KB)" -f $out, ($size / 1KB))
