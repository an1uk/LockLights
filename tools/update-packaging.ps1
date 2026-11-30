# Writes the Scoop and winget manifests for a published release, using the
# checksums from its SHA256SUMS.txt. Run after the release workflow finishes:
#   powershell -ExecutionPolicy Bypass -File tools/update-packaging.ps1 -Version 1.0.0
# Then commit bucket/ and packaging/, and submit winget with:
#   wingetcreate submit packaging/winget/<version>
param([Parameter(Mandatory)] [string]$Version)
$ErrorActionPreference = 'Stop'

$repo = 'an1uk/LockLights'
$base = "https://github.com/$repo/releases/download/v$Version"
$root = Split-Path $PSScriptRoot

$sums = @{}
$raw = (Invoke-WebRequest "$base/SHA256SUMS.txt" -UseBasicParsing).Content
# GitHub serves release files as application/octet-stream, so this can be bytes.
if ($raw -is [byte[]]) { $raw = [Text.Encoding]::ASCII.GetString($raw) }
$raw -split "`n" | ForEach-Object {
    if ($_ -match '^([0-9a-f]{64})\s+(\S+)') { $sums[$Matches[2]] = $Matches[1] }
}
$setup = "LockLights-$Version-setup.exe"
$zipX  = "LockLights-$Version-portable-x64.zip"
$zipA  = "LockLights-$Version-portable-arm64.zip"
foreach ($f in $setup, $zipX, $zipA) { if (-not $sums[$f]) { throw "No checksum for $f in SHA256SUMS.txt" } }

$utf8 = New-Object System.Text.UTF8Encoding $false

# ---- Scoop (this repository doubles as a bucket) ------------------------
$scoop = [ordered]@{
    version      = $Version
    description  = 'Tiny keyboard lock indicators (Caps, Num, Scroll Lock) for the Windows system tray.'
    homepage     = "https://github.com/$repo"
    license      = 'MIT'
    architecture = [ordered]@{
        '64bit' = [ordered]@{ url = "$base/$zipX"; hash = $sums[$zipX] }
        arm64   = [ordered]@{ url = "$base/$zipA"; hash = $sums[$zipA] }
    }
    bin       = 'LockLights.exe'
    shortcuts = @(, @('LockLights.exe', 'LockLights'))
    checkver  = 'github'
    autoupdate = [ordered]@{
        architecture = [ordered]@{
            '64bit' = [ordered]@{ url = "https://github.com/$repo/releases/download/v`$version/LockLights-`$version-portable-x64.zip" }
            arm64   = [ordered]@{ url = "https://github.com/$repo/releases/download/v`$version/LockLights-`$version-portable-arm64.zip" }
        }
        hash = [ordered]@{ url = '$baseurl/SHA256SUMS.txt' }
    }
}
New-Item -ItemType Directory -Force "$root\bucket" | Out-Null
[IO.File]::WriteAllText("$root\bucket\locklights.json", ($scoop | ConvertTo-Json -Depth 6), $utf8)

# ---- winget -------------------------------------------------------------
$id  = 'an1uk.LockLights'
$dir = "$root\packaging\winget\$Version"
New-Item -ItemType Directory -Force $dir | Out-Null
$hash = $sums[$setup].ToUpper()
$date = (Get-Date).ToString('yyyy-MM-dd')

[IO.File]::WriteAllText("$dir\$id.yaml", @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.version.1.9.0.schema.json
PackageIdentifier: $id
PackageVersion: $Version
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.9.0
"@, $utf8)

[IO.File]::WriteAllText("$dir\$id.installer.yaml", @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.installer.1.9.0.schema.json
PackageIdentifier: $id
PackageVersion: $Version
InstallerType: inno
Scope: user
InstallModes:
- interactive
- silent
- silentWithProgress
UpgradeBehavior: install
ReleaseDate: $date
Installers:
- Architecture: x64
  InstallerUrl: $base/$setup
  InstallerSha256: $hash
- Architecture: arm64
  InstallerUrl: $base/$setup
  InstallerSha256: $hash
ManifestType: installer
ManifestVersion: 1.9.0
"@, $utf8)

[IO.File]::WriteAllText("$dir\$id.locale.en-US.yaml", @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.defaultLocale.1.9.0.schema.json
PackageIdentifier: $id
PackageVersion: $Version
PackageLocale: en-US
Publisher: an1uk
PublisherUrl: https://github.com/an1uk
PublisherSupportUrl: https://github.com/$repo/issues
PackageName: LockLights
PackageUrl: https://github.com/$repo
License: MIT
LicenseUrl: https://github.com/$repo/blob/main/LICENSE
ShortDescription: Tiny keyboard lock indicators (Caps, Num, Scroll Lock) for the Windows system tray.
Description: LockLights shows one small tray icon per lock key (Caps, Num, Scroll Lock, Insert, Kana), lit when on and unlit when off, and can hold a lock on or off or toggle it with a click. In 24 languages, including right-to-left Arabic and Hebrew; about 200 KB, under 100 KB of private memory and no CPU while idle.
Moniker: locklights
Tags:
- caps-lock
- num-lock
- scroll-lock
- system-tray
- keyboard
- indicator
ReleaseNotesUrl: https://github.com/$repo/releases/tag/v$Version
ManifestType: defaultLocale
ManifestVersion: 1.9.0
"@, $utf8)

Write-Host "Wrote bucket\locklights.json and packaging\winget\$Version\"
