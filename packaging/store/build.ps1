# Build the same native app as a Store MSIX bundle. Use the package identity
# shown in Partner Center for submission, or a separate identity for testing.
param(
    [Parameter(Mandatory)] [string]$PackageName,
    [Parameter(Mandatory)] [string]$Publisher,
    [Parameter(Mandatory)] [string]$PublisherDisplayName,
    [string]$MakeAppx = 'makeappx.exe'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$tool = (Get-Command $MakeAppx -CommandType Application).Source
$signature = Get-AuthenticodeSignature -FilePath $tool
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
    throw 'MakeAppx must have a valid Microsoft signature. Use the Windows SDK tool.'
}
$appVersion = (Select-String -LiteralPath (Join-Path $root 'src\resource.h') -Pattern '^#define APP_VERSION\s+"(\d+\.\d+\.\d+)"').Matches[0].Groups[1].Value
$version = "$appVersion.0"
$out = Join-Path $root 'build\store'
$stage = Join-Path $out ([guid]::NewGuid().ToString('N'))
$packages = Join-Path $stage 'packages'
New-Item -ItemType Directory -Path $packages -Force | Out-Null

Add-Type -AssemblyName System.Drawing
$assetSizes = @{ StoreLogo = 50; Square44x44Logo = 44; Square150x150Logo = 150 }
$icon = [Drawing.Icon]::new((Join-Path $root 'res\LockLights.ico'), 256, 256)
try {
    $source = $icon.ToBitmap()
    try {
        foreach ($arch in 'x64', 'arm64') {
            & (Join-Path $root 'build.ps1') -Arch $arch -Store -Werror
            $layout = Join-Path $stage $arch
            $assets = Join-Path $layout 'Assets'
            New-Item -ItemType Directory -Path $assets -Force | Out-Null
            $bin = Join-Path $out "bin\$arch"
            foreach ($exe in 'LockLights.exe', 'LockLightsLaunch.exe') {
                Copy-Item -LiteralPath (Join-Path $bin $exe) -Destination $layout
            }
            Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $layout 'LICENSE.txt')
            [xml]$manifest = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'AppxManifest.xml') -Raw
            $manifest.Package.Identity.Name = $PackageName
            $manifest.Package.Identity.Publisher = $Publisher
            $manifest.Package.Identity.ProcessorArchitecture = $arch
            $manifest.Package.Identity.Version = $version
            $manifest.Package.Properties.PublisherDisplayName = $PublisherDisplayName
            $manifest.Save((Join-Path $layout 'AppxManifest.xml'))
            foreach ($asset in $assetSizes.Keys) {
                $size = $assetSizes[$asset]
                $bitmap = [Drawing.Bitmap]::new($size, $size)
                $graphics = [Drawing.Graphics]::FromImage($bitmap)
                try {
                    $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                    $graphics.DrawImage($source, 0, 0, $size, $size)
                    $bitmap.Save((Join-Path $assets "$asset.png"), [Drawing.Imaging.ImageFormat]::Png)
                } finally {
                    $graphics.Dispose()
                    $bitmap.Dispose()
                }
            }
            & $tool pack /d $layout /p (Join-Path $packages "LockLights-$version-$arch.msix") /o
            if ($LASTEXITCODE) { throw "MakeAppx pack failed for $arch" }
        }
    } finally { $source.Dispose() }
} finally { $icon.Dispose() }

$bundle = Join-Path $out "LockLights-$version.msixbundle"
& $tool bundle /d $packages /p $bundle /bv $version /o
if ($LASTEXITCODE) { throw 'MakeAppx bundle failed' }
Write-Host "Built $bundle"
