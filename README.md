# LockLights

[![build](https://github.com/an1uk/LockLights/actions/workflows/build.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/build.yml)
[![CodeQL](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml)
[![SonarQube Cloud quality gate](https://sonarcloud.io/api/project_badges/measure?project=an1uk_LockLights&metric=alert_status)](https://sonarcloud.io/summary/overall?id=an1uk_LockLights&branch=main)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/an1uk/LockLights/badge)](https://scorecard.dev/viewer/?uri=github.com/an1uk/LockLights)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/17341/badge)](https://www.bestpractices.dev/projects/17341)
[![OpenSSF Baseline Level 1](https://www.bestpractices.dev/projects/17341/baseline)](https://www.bestpractices.dev/en/projects/17341/baseline-1)

[OpenSSF security baseline self-assessment](docs/security-baseline.md) · [How LockLights is maintained](GOVERNANCE.md)

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/V7G62BKPFF)

**Tiny keyboard lock indicators for the Windows system tray.** One icon per
lock key: lit when on, unlit when off. Made for keyboards and laptops
without lock lights.

![LockLights indicators beside the notification area on dark and light Windows taskbars, in three styles: round dots with CAPS, NUM and SCRL labels (the default), tray-style icons with labels, and lights only. Caps Lock is off and grey; Num Lock is on in green and Scroll Lock is on in amber.](docs/images/taskbar.png)

*The optional [indicators on the taskbar](#indicators-on-the-taskbar). The tray icon looks are shown under [Features](#features).*

## Features

- **Caps, Num, Scroll Lock, Insert and Kana**: choose which to show,
  with your own 1-4 character labels (default `A`/`a` for Caps, `1` for Num)
- **Looks**: Lit, Glow or Flat when on; Unlit, Outline, Flat or Struck
  through when off;
  custom colours with presets (including colour-blind-friendly blue and
  amber, and your Windows accent colour), and a different colour per lock
  if you like
- **Click an icon to toggle its lock** (optional), which is handy on
  laptops with no Num or Scroll Lock key. A stray click never opens a
  window: with this off a single click does nothing, and a **double click**
  opens Settings
- **Keep a lock on or off.** LockLights asks Windows to restore your choice when the lock changes. Settings shows the observed state and any outstanding request.
- **Hide when off** per lock, or **combine all locks into one icon**
- **Optional pop-up.** It shows the lock's indicator and bold label (**CAPS**), coloured by its state. Choose a position on the screen containing the pointer or the active window. **Test pop-up** previews the current choices without toggling a key or taking focus. Locks changed in quick succession each get a pop-up: the newest is always in the same place and earlier ones move aside (up, or down for the top position), one per lock. They slide and fade subtly, or appear and disappear instantly when Windows' animation effects are off or high contrast is on.

  <img src="docs/images/popup-dark.png" alt="The change pop-up in dark mode: a green light and the bold green label CAPS on a dark rounded panel, shown when Caps Lock turns on"> <img src="docs/images/popup-light.png" alt="The same change pop-up in light mode: a green light and the bold green label CAPS on a light rounded panel">

- **Spoken changes.** Under **Speak changes to these locks**, select keys and press **Apply** or **OK**. **Test voice** reads a current lock state immediately. Speech is off by default and uses a Windows text-to-speech voice and your sound output. Narrator and Toggle Keys can both stay off. If speech is unavailable, Settings links to the relevant Windows settings.
- **Follows Windows**: light/dark mode, accent-coloured taskbar,
  high-contrast themes and display scaling
- **39 languages**, picked automatically from your Windows language list,
  or chosen in Settings; Arabic and Hebrew get mirrored, right-to-left
  windows
- **Updates**: checks at most weekly (optional); one click installs a
  verified update
- **Low resource use.** A single native executable runs in Windows efficiency
  mode on x64 and ARM64. It listens for key changes and releases unused
  working-set pages after startup.

![The Caps Lock tray icon in every look on dark and light taskbars: Flat, Lit and Glow when on; Flat, Unlit, Outline and Struck through when off](docs/images/looks.png)

## Install

Download from the [latest release](https://github.com/an1uk/LockLights/releases/latest):

- **`LockLights-<version>-setup.exe`**: installer for x64 and ARM64, in 26
  languages picked from Windows. It needs no admin rights and can start
  LockLights with Windows.
- **`LockLights-<version>-portable-<x64|arm64>.zip`**: just the exe.
  Settings go next to it if you create an empty `LockLights.ini` there.

Or with [Scoop](https://scoop.sh):
`scoop bucket add locklights https://github.com/an1uk/LockLights` then
`scoop install locklights`.

Every release is built by GitHub Actions from the tagged source and
carries SHA-256 checksums and signed build provenance:
`gh attestation verify <file> -R an1uk/LockLights`. Until the exe is
code-signed, SmartScreen may warn; choose **More info > Run anyway**.
Installing with Scoop (or winget, once it's listed there) usually avoids
that prompt, because the files aren't marked as downloaded by a browser.

In LockLights Settings, open **Tray icon settings in Windows**. On Windows 11,
expand **Other system tray icons** and turn on the LockLights icons you want.
On Windows 10, use **Notification area → Select which icons appear on the taskbar**.
Windows also lets you drag icons out of the **^** menu.

## Indicators on the taskbar

Settings identifies the running edition and shows where its indicators are currently available.

The GitHub installer and portable editions offer **Show indicators on the taskbar
(experimental)** on the **Taskbar and Dock** page of Settings, along with
the text-label options below. Each indicator is a round light (or, if you
prefer, the tray-style icon) with a bold text label such as **CAPS** beside the
notification area. A label takes the lock's colour while the lock is on and turns
grey while it is off.

- **Show on** picks the main taskbar, all taskbars or one display. If the selected
  display disconnects, LockLights uses the main taskbar until it reconnects.
- Turn text labels off to show only the lights, or type your own label for each
  lock (up to 8 characters; leave it empty for the default).
- The indicators drop their labels, then hide, when the taskbar has no room for them.
  When every selected taskbar has room, the tray shows one LockLights menu icon.
  When a taskbar is crowded or Explorer is still starting, the tray shows lock states.
- This feature is off by default. Changes to Explorer can affect where it works.

![Screenshot of the indicators on a light Windows taskbar: grey dots and grey labels for CAPS and SCRL, which are off, and an amber dot and amber label for NUM, which is on](docs/images/taskbar-band.png)

The Store edition offers **Show lock states on a taskbar button**. Turn it
on to keep Settings among your running apps. Its title shows the selected
states. Windows controls whether taskbar labels are visible and how much
text fits. Activate the button to read all five states in Settings. Closing
Settings minimises it while this option is on. **Exit** in the tray menu
quits LockLights.

## PowerToys Command Palette Dock (optional)

If you use the [PowerToys](https://learn.microsoft.com/windows/powertoys/install)
Command Palette Dock, the installer can also add a **LockLights band** to it:
each lock's light and text label (or only the light when labels are off), which you
can click to toggle, in the same language as LockLights. Tick
**Add LockLights to the PowerToys Command Palette Dock** when installing
(it's off by default), then add the band in Command Palette's
**Settings > Dock**.

![The LockLights band in the PowerToys Command Palette Dock: a hollow dot with the label CAPS, which is off, and a filled green dot with the label NUM, which is on](docs/images/dock.png)

- Only worth it if you use the Dock: LockLights works fully without it.
- The add-on is a separate process that Command Palette runs, using a few
  MB of memory while it's running. With the option off, nothing is
  installed and LockLights uses no extra memory.
- Until the add-on is code-signed, Windows accepts it only with
  **developer mode** on (Settings > System > For developers).

## Using it

Double-click a tray icon or a taskbar indicator to open **Settings**, or
right-click one for **Settings**, **Check for updates**, **About** and
**Exit**. A single click toggles the lock under it when click-to-toggle is
on (a lock held by **Keep** stays as it is), and otherwise does nothing.
The Windows setup installer also adds **LockLights** to Start.
Open it from Start to show Settings. Settings has a list of pages on the
left: **Indicators**, **Appearance**, **Taskbar and Dock** (text labels and
their wording), **Pop-up and sound** and **General**. Use the arrow keys in
the list, or Ctrl+Tab from anywhere in the window, to change page.
**General** has **Current state**, which gives each lock’s
actual state in words. On the **Indicators** page, **Keep (?)** opens help
with a click or with Tab and Enter, and **Not held** lets the key change
normally. **Pop-up and sound** links to Windows’ Toggle Keys sound setting.

![LockLights Settings in light mode on the Taskbar and Dock page: the page list on the left, Show indicators on the taskbar ticked with Show on set to Main taskbar and Indicator set to Dot, and Show text labels ticked with empty boxes that show the standard labels CAPS, NUM, SCRL, INS and KANA](docs/images/settings-light.png)

[Dark mode Settings screenshot (Indicators page)](docs/images/settings-dark.png)

Use **Win+B** to enter the notification area and the arrow keys to find
LockLights. Open its menu with **Shift+F10**. Each selected lock has a
named entry with its state. When click-to-toggle is enabled, choosing an
unrestricted lock toggles it. Keyboard activation of a combined icon
offers this menu. Otherwise the icon opens Settings.

Command line: `--settings` opens Settings, `--exit` closes a running copy,
and `--startup` starts quietly unless already running. Running the exe
again also opens Settings, which helps if every icon is hidden.

## Code signing policy

Current Windows releases are unsigned. The SignPath Foundation declined
LockLights' application for its open-source signing programme.

- Committers and reviewers: [an1uk](https://github.com/an1uk)
- Approvers: [an1uk](https://github.com/an1uk)
- Privacy: this program does not send any information to other networked
  systems unless the user or the person installing it asks it to; the one
  exception is the optional update check, described under [Privacy](#privacy).

## Privacy

No data is collected. The only network use is the optional update check:
one HTTPS request to GitHub at most once a week, plus the download when you
choose to install an update, which is installed only if its SHA-256
matches the published checksum. See [SECURITY.md](SECURITY.md).

LockLights keeps a small log, `LockLights.log`, beside its settings. It
records when LockLights starts and why it closes (including a crash's
error code), never keys or typed text. It stays on your PC and is kept
under about 64 KB.

## Languages

English, العربية, Български, Català, Čeština, Cymraeg, Dansk, Deutsch,
Ελληνικά, Español, Eesti, Suomi, Français, עברית, Hrvatski, Magyar,
Bahasa Indonesia, Italiano, 日本語, 한국어, Lietuvių, Latviešu, Norsk bokmål, Nederlands,
Polski, Português (Brasil), Português (Portugal), Română, Русский,
Slovenčina, Slovenščina, Srpski (latinica), Svenska, ไทย, Türkçe, Українська,
Tiếng Việt, 简体中文 and 繁體中文.

The installer is in 26 of them; in the rest it shows English, and
LockLights itself still runs in your language.

The translations are machine-made, so corrections are very welcome. Each
language is one small file in [src/lang](src/lang), with instructions at the
top of [en.rc](src/lang/en.rc).

## Feedback and contributing

Report bugs or ask for features in
[GitHub Issues](https://github.com/an1uk/LockLights/issues); see
[CONTRIBUTING.md](CONTRIBUTING.md) for how to contribute and
[CHANGELOG.md](CHANGELOG.md) for what changed in each version.
If LockLights closes unexpectedly, the last lines of `LockLights.log`
(in `%APPDATA%\LockLights`, or beside the exe in portable mode) say why;
please include them in your report.

## Limitations

- **Fn Lock** is handled inside the keyboard and is invisible to Windows.
- **Insert** shows Windows' toggle; apps track their own overtype mode.
- On the sign-in and lock screen, Windows controls the lock keys.

## Build

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
powershell -ExecutionPolicy Bypass -File build.ps1 -Arch x64   # or arm64
```

`tests\run-tests.ps1` runs the unit tests. More in
[docs/design.md](docs/design.md) (how it works) and
[docs/publishing.md](docs/publishing.md) (releases, Scoop, winget, signing).

### Measuring startup and idle use

With this build running after a normal Windows sign-in, run the following from the repository in PowerShell.

```powershell
.\tools\measure-resources.ps1 -ProcessId (Get-Process LockLights).Id -SignIn
```

`SessionLogonToProcessMs` includes the time Windows took to launch LockLights. This measures automatic startup only if Windows launched that process at sign-in. `ProcessToFirstTrayMs` ends when Explorer accepts the first icon, including any retries. Windows controls when the icon appears on screen. A blank value means no registration was observed. The probe also reports elapsed CPU time and samples private bytes and working set for one minute. CI records the same app measurements in the **build** workflow summary.

## Support

LockLights is free and [MIT licensed](LICENSE). If you find it useful, you
can buy me a coffee:

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/V7G62BKPFF)
