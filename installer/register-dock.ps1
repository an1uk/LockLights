# Registers the LockLights Command Palette Dock add-on so that Command
# Palette picks up a new version at once. Run by the installer (hidden):
#   powershell -NoProfile -ExecutionPolicy Bypass -File register-dock.ps1 -Manifest <path>\AppxManifest.xml
#
# Why each step is needed (all seen on a real update from 1.5.1 to 1.5.3):
#  1. Registering the same version from a different folder is silently
#     ignored: the old folder stays in use. So an add-on registered from
#     anywhere else (an older install location, a test build) is removed
#     first.
#  2. Command Palette keeps the add-on running, so a plain re-register is
#     deferred ("error 0x80073D02: ... apps need to be closed") and the old
#     version stays in use; -ForceApplicationShutdown closes it.
#  3. Even then, a Command Palette that was already running drops the
#     band until it restarts (the new add-on runs, but the Dock stays
#     empty), so it is restarted, but only if it is running and we know how
#     to start it again. Started that way it opens its main window, which
#     is hidden again (hidden, not closed: closing it quits Command
#     Palette), leaving it as it was: running, Dock showing.
# Never fails the install: every step carries on past errors.
param([Parameter(Mandatory)] [string]$Manifest)
$ErrorActionPreference = 'Continue'

# Hide the main window a freshly started Command Palette opens (the tall
# one; the Dock is a thin bar). Waits up to 15 s for it to appear.
function Hide-MainWindow {
    Add-Type -Namespace LockLights -Name Win -MemberDefinition @'
public delegate bool EnumProc(System.IntPtr h, System.IntPtr l);
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, System.IntPtr l);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);
[DllImport("user32.dll")] public static extern bool GetWindowRect(System.IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int cmd);
public struct RECT { public int Left, Top, Right, Bottom; }
'@
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 500
        $ids = @(Get-Process Microsoft.CmdPal.UI -ErrorAction SilentlyContinue | ForEach-Object Id)
        if (-not $ids) { continue }
        $script:main = [IntPtr]::Zero
        [LockLights.Win]::EnumWindows({
            param($h, $l)
            $procId = 0
            [void][LockLights.Win]::GetWindowThreadProcessId($h, [ref]$procId)
            if ($ids -contains $procId -and [LockLights.Win]::IsWindowVisible($h)) {
                $r = New-Object LockLights.Win+RECT
                [void][LockLights.Win]::GetWindowRect($h, [ref]$r)
                # Physical pixels at any scaling: the Dock is well under this.
                if ($r.Bottom - $r.Top -gt 150) { $script:main = $h; return $false }
            }
            return $true
        }, [IntPtr]::Zero) | Out-Null
        if ($script:main -ne [IntPtr]::Zero) {
            [void][LockLights.Win]::ShowWindow($script:main, 0)   # SW_HIDE
            return
        }
    }
}

$name   = 'an1uk.LockLightsDock'
$folder = Split-Path -Parent ([IO.Path]::GetFullPath($Manifest))

# 1. Registered somewhere else? Remove that registration.
foreach ($p in @(Get-AppxPackage $name)) {
    if ($p.InstallLocation -and ($p.InstallLocation.TrimEnd('\') -ne $folder.TrimEnd('\'))) {
        Remove-AppxPackage $p.PackageFullName
    }
}

# 2. Register, closing the running old version.
Add-AppxPackage -Register $Manifest -ForceUpdateFromAnyVersion -ForceApplicationShutdown

# 3. Restart Command Palette if it's running, so it lists the new version.
$ui = Get-Process Microsoft.CmdPal.UI -ErrorAction SilentlyContinue | Select-Object -First 1
if ($ui -and $ui.Path) {
    # Its folder is named after the package (Name_Version_Arch__Publisher):
    # look that name up rather than listing every package, which is slow.
    $folder = Split-Path (Split-Path $ui.Path -Parent) -Leaf
    $pkg = Get-AppxPackage -Name ($folder -split '_')[0] | Where-Object {
        $_.InstallLocation -and $ui.Path.StartsWith($_.InstallLocation.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)
    } | Select-Object -First 1
    $appId = $null
    if ($pkg) {
        $apps = @((Get-AppxPackageManifest $pkg).Package.Applications.Application)
        $app  = $apps | Where-Object { $_.Executable -like '*Microsoft.CmdPal.UI.exe' } | Select-Object -First 1
        if (-not $app) { $app = $apps | Select-Object -First 1 }
        if ($app) { $appId = $app.Id }
    }
    if ($appId) {
        Stop-Process -Id $ui.Id -Force
        Start-Sleep -Milliseconds 800
        Start-Process "shell:AppsFolder\$($pkg.PackageFamilyName)!$appId"
        Hide-MainWindow
    }
}
