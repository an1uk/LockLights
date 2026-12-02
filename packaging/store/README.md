# LockLights Microsoft Store edition

The Store edition builds the native app for x64 and ARM64 and uses standard tray indicators. Users can opt into a running-app taskbar button that restores Settings and shows lock states in its window title. Microsoft handles updates and signs the package after certification. The existing Inno Setup installer and portable ZIPs are built separately.

## Build

Use the project's LLVM-MinGW toolchain and a Microsoft-signed `MakeAppx.exe` from the Windows SDK. Reserve **LockLights** in Partner Center, then use the exact package name, publisher, and publisher display name from its product identity page.

```powershell
pwsh -File packaging/store/build.ps1 -PackageName 'PACKAGE_NAME_FROM_PARTNER_CENTER' `
  -Publisher 'CN=PUBLISHER_FROM_PARTNER_CENTER' -PublisherDisplayName 'PUBLISHER_DISPLAY_NAME' `
  -MakeAppx 'C:\Path\To\Windows SDK\makeappx.exe'
```

The output is `build/store/LockLights-<version>.0.msixbundle`. For a local build use `LockLights.LocalTest` and `CN=LockLights Local Test` as a distinct identity. Use a test VM for package registration, then a [private Store audience](https://learn.microsoft.com/windows/apps/publish/publish-your-app/msix/visibility-options) to test Microsoft's signed build.

The Start menu entry opens Settings. After the first launch, users can enable **LockLights** in Windows **Settings > Apps > Startup**. Automatic launch stays quiet. With the taskbar button enabled, Settings starts minimised. The Windows taskbar label preference controls whether its title is visible beside the icon. Before switching editions, close the current copy and turn off its startup entry. The two editions use separate settings files and share a single running instance per Windows session.

## Draft Store listing

**Name** — LockLights

**Short description** — See which keyboard locks are on in the Windows notification area.

**Description**

LockLights adds small, configurable indicators for Caps Lock, Num Lock, Scroll Lock, Insert, and Kana. Choose the keys and colours you want to see, give them short labels, or combine them into one icon. Double-click an indicator to open Settings, or enable click-to-toggle. Optional pop-ups tell you when a lock changes. LockLights follows Windows light, dark, and high-contrast settings.

Open LockLights from Start to configure it. Windows lets you choose which icons to show in the visible tray. You can also enable automatic launch in Windows Startup settings.

**Privacy summary** — LockLights uses keyboard lock state locally to keep its indicators up to date. The Store edition collects no analytics and sends no personal data.

Capture a screenshot from the packaged edition after installing it privately. Show Settings and the standard tray icons with a clean test profile.

## Verify the private build

- Install fresh and launch from Start. Check the tray icons, Settings, light and dark mode, and that settings survive restart.
- Enable startup in Windows and sign out and back in. Check that the tray starts quietly and Windows can turn automatic launch off.
- Update to the next private build, verify settings persist, and check that uninstall removes the app and its startup task.
- Check native x64 and ARM64 where each device is available. Try a PC with the GitHub edition installed and confirm that a second launch focuses the running copy without creating duplicate indicators.
