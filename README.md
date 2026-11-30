# LockLights

[![build](https://github.com/an1uk/LockLights/actions/workflows/build.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/build.yml)
[![CodeQL](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/an1uk/LockLights/badge)](https://scorecard.dev/viewer/?uri=github.com/an1uk/LockLights)

**Tiny keyboard lock indicators for the Windows notification area.**

Many keyboards and laptops have no Caps Lock or Num Lock lights, and many
laptops have no Num Lock or Scroll Lock key at all. LockLights puts one small
icon per lock key in the system tray, lit when the lock is on and unlit when
it is off. You can also have a click on an icon turn its lock on or off.

![Every icon look on dark and light taskbars](docs/images/looks.png)

| Lock | On | Off |
|---|---|---|
| Caps Lock | **A** | **a** |
| Num Lock | **1** | **1** |
| Scroll Lock *(optional)* | **S** | **S** |
| Insert *(optional)* | **I** | **I** |
| Kana *(optional)* | **K** | **K** |

Labels, colours and looks are all configurable.

## Why it is light

- **About 90 KB** single exe, with no runtime and no dependencies. Native
  builds for **x64 and ARM64**.
- **About 2 MB** of memory.
- **0% CPU when idle.** It doesn't poll: the app sleeps until Windows tells
  it a lock key was pressed.
- Written in plain C against the Win32 API.

## Install

Download from the [latest release](https://github.com/an1uk/LockLights/releases/latest):

- **`LockLights-<version>-setup.exe`**: the installer. It needs no
  administrator rights, works on x64 and ARM64 PCs, and can set LockLights to
  start with Windows.
- **`LockLights-<version>-portable-x64.zip`** or **`-arm64.zip`**: just the
  exe. Extract it anywhere and run it.

Or use a package manager:

```powershell
scoop bucket add locklights https://github.com/an1uk/LockLights
scoop install locklights
```

> Windows SmartScreen may warn that the app is unrecognised because it is
> not yet code-signed. Choose **More info > Run anyway**, verify the
> download (below), or build it yourself.

### Verify your download

Every release file is built by GitHub Actions from the tagged source code,
never on a developer's PC. Each release lists SHA-256 checksums
(`Get-FileHash <file>` in PowerShell) and carries signed build provenance,
which you can check with the GitHub CLI:

```powershell
gh attestation verify LockLights-1.0.0-setup.exe -R an1uk/LockLights
```

See [SECURITY.md](SECURITY.md) for more, including what LockLights does
(and doesn't do) with your keyboard.

### Keeping the icons visible (Windows 11)

Windows decides where tray icons go and starts new ones in the hidden
overflow (**^**) menu. To keep them on the taskbar, open **Settings >
Personalization > Taskbar > Other system tray icons** and switch on each
**LockLights** entry. You can also drag the icons out of the overflow menu
and arrange them side by side. Windows remembers their position.

## Using it

- **Click** an icon to open Settings, or, with **Click an icon to turn
  its lock on or off** enabled, to toggle that lock.
- **Right-click** any icon for **Settings...**, **Check for updates**,
  **About** and **Exit**.

### Settings

- **Indicators**: choose which locks to show, the label shown when each is
  on or off (1 to 4 characters; 1 or 2 are easiest to read), and **Hide
  when off** to show a lock's icon only while it is on.
- **Appearance**: the on, off and text colours, with **Presets** (green,
  blue, amber, or your Windows accent colour; blue and amber are easier to
  tell from grey for many colour-blind people). Then pick an **On style**:
  - **Lit**: shaded like a lit LED (the default)
  - **Glow**: lit, with light gathering along the edge
  - **Flat**: a solid square

  and an **Off style**:
  - **Unlit**: a dim, recessed LED (the default)
  - **Outline**: a hollow square, the clearest "inactive" look
  - **Flat**: a solid grey square
- **Behaviour**:
  - **Click an icon to turn its lock on or off** (off by default; when
    off, a click opens Settings)
  - **Show a pop-up when a lock changes**: a brief "Caps Lock On" pop-up
    near the bottom of the screen, skipped while a full-screen game or
    presentation is running
  - **Combine all indicators into one icon**: one tray icon with a cell
    for each lock; click a cell to toggle that lock
  - **Start with Windows**
  - **Check for updates automatically**: at most once a week, never on
    every start (see [Updates](#updates))
  - A link to Windows' **Toggle Keys** setting (Accessibility > Keyboard),
    which plays a sound when Caps, Num or Scroll Lock is pressed

The letter is always drawn at the same size in every look, on and off, so
it never changes size when a lock toggles.

The tray icons follow the taskbar's theme: light or dark, the accent colour
if you show it on the taskbar, and Windows high-contrast themes (where they
use the theme's own colours). The Settings and About windows follow your
Windows app mode (light or dark) and high-contrast themes. Everything
updates straight away when you change these.

### Updates

With **Check for updates automatically** on (the default), LockLights asks
GitHub at most once a week whether a newer version has been released. The
first check is a week after first use. When one exists, a Windows
notification appears:

- **Installed copies**: click the notification to update. LockLights
  downloads the new installer from this repository's GitHub releases,
  checks it against the release's published SHA-256 checksum (and refuses
  it if they differ), installs it and starts again.
- **Portable copies**: clicking the notification opens the release page.

You can also choose **Check for updates** from the tray icon's menu at any
time.

Settings are stored in `%APPDATA%\LockLights\LockLights.ini`.
**Portable mode:** if a `LockLights.ini` file exists next to the exe, that
file is used instead. "Start with Windows" uses the standard per-user `Run`
registry key, and nothing else is written to the registry.

### Command line

| Switch | Effect |
|---|---|
| `--settings` | Open Settings (in the copy that is already running, if any). |
| `--exit` | Close a running copy and wait for it to exit. |
| `--startup` | Start quietly; do nothing if a copy is already running. |

Running `LockLights.exe` again while it is running also opens Settings,
which helps if every icon is hidden.

## Limitations

- **Fn Lock** is handled inside the keyboard hardware and is invisible to
  Windows, so it can't be shown.
- **Insert** shows Windows' Insert toggle. Each application tracks its own
  overtype mode, so it may not match what a given app is doing.
- **Kana** is only meaningful with a Japanese keyboard layout.
- While the PC is locked, the Windows sign-in screen controls the lock keys.

## Build from source

You need [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw):

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
```

Then build:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1 -Arch x64     # or -Arch arm64
```

This produces `build\<arch>\LockLights.exe`. Other tools:

- `tools\render-preview.ps1` regenerates the image above from the renderer.
- `tools\make-icon.ps1` regenerates the app icon.
- `installer\LockLights.iss` is the Inno Setup installer script.

[docs/publishing.md](docs/publishing.md) explains releases, Scoop, winget
and code signing.

## How it works

- A hidden window receives keyboard events via **Raw Input**. Unlike a
  low-level keyboard hook, Raw Input doesn't sit in the system's input
  path, so it can't slow down typing.
- About 30 ms after a lock key press, the app reads the lock states and
  updates only what changed.
- To catch changes it couldn't see (an administrator window had focus,
  sleep, remote sessions), it also re-checks when the active window
  changes, on resume and on unlock.
- Icons are drawn at runtime at the taskbar's DPI, so they stay sharp at
  any display scaling. If Explorer restarts, the icons come back
  automatically.
- All text is in a resource string table, ready for translation.

See [docs/design.md](docs/design.md) for the design notes.

## Privacy

LockLights doesn't collect or send any data. Its only network connection
is the update check, if enabled: an HTTPS request to GitHub for the latest
release (GitHub sees your IP address and a `LockLights/<version>` user
agent), and, when you choose to install an update, the download of that
release's files. Turn off **Check for updates automatically** and it makes
no connections unless you choose **Check for updates**.

## Support

LockLights is free. If it's useful to you, you can
[buy me a coffee on Ko-fi](https://ko-fi.com/an1uk).

## License

[MIT](LICENSE)
