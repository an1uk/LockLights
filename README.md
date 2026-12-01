# LockLights

[![build](https://github.com/an1uk/LockLights/actions/workflows/build.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/build.yml)
[![CodeQL](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml/badge.svg)](https://github.com/an1uk/LockLights/actions/workflows/codeql.yml)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/an1uk/LockLights/badge)](https://scorecard.dev/viewer/?uri=github.com/an1uk/LockLights)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/17341/badge)](https://www.bestpractices.dev/projects/17341)

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/V7G62BKPFF)

**Tiny keyboard lock indicators for the Windows system tray.** One icon per
lock key: lit when on, unlit when off. Made for keyboards and laptops
without lock lights.

![Every icon look on dark and light taskbars](docs/images/looks.png)

## Features

- **Caps, Num, Scroll Lock, Insert and Kana**: choose which to show,
  with your own 1-4 character labels (default `A`/`a` for Caps, `1` for Num)
- **Looks**: Lit, Glow or Flat when on; Unlit, Outline, Flat or Struck
  through when off;
  custom colours with presets (including colour-blind-friendly blue and
  amber, and your Windows accent colour), and a different colour per lock
  if you like
- **Click an icon to toggle its lock** (optional), which is handy on
  laptops with no Num or Scroll Lock key
- **Keep a lock on or off**: for example Num Lock always on or Caps Lock
  always off; LockLights switches it straight back if it changes
- **Hide when off** per lock, or **combine all locks into one icon**
- **Optional pop-up** ("Caps Lock On") when a lock changes, at the top, a third or two thirds down, the centre or the bottom of the screen
- **Follows Windows**: light/dark mode, accent-coloured taskbar,
  high-contrast themes and display scaling
- **24 languages**, picked automatically from your Windows language list,
  or chosen in Settings; Arabic and Hebrew get mirrored, right-to-left
  windows
- **Updates**: checks at most weekly (optional); one click installs a
  verified update
- **Light**: ~200 KB single exe, under 100 KB of private memory once
  started, **0% CPU when idle** (nothing polls), runs in Windows'
  efficiency mode, native x64 and ARM64 builds, written in C

## Install

Download from the [latest release](https://github.com/an1uk/LockLights/releases/latest):

- **`LockLights-<version>-setup.exe`**: installer for x64 and ARM64, in 21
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

**Windows 11 hides new tray icons.** To keep them on the taskbar, open
**Settings > Personalization > Taskbar > Other system tray icons** and switch
on LockLights, or drag the icons out of the **^** menu.

## Indicators on the taskbar (experimental)

**Settings > Behaviour > Show indicators on the taskbar** draws the
indicators with words ("Caps On") on the taskbar itself, just left of
the notification area. While it's showing, the tray holds a single
LockLights icon for Settings and the menu (right-clicking the indicators
works too).

- **Show on** picks the main taskbar, all taskbars, or one screen's (if
  that screen is disconnected, the main taskbar is used until it's back).
- It sizes itself from the taskbar: two lines on standard taskbars, one
  line on small ones, icons only if space is short, and it hides (bringing
  back the tray indicators) rather than cover app buttons.
- **Experimental:** Windows 11 has no supported way to add to the taskbar,
  so a Windows update could stop it showing; the tray indicators then come
  back on their own. Off by default, and uses no
  memory while off. On secondary screens it reads the taskbar's layout
  through Windows' accessibility interface, briefly, only when it changes.

## PowerToys Command Palette Dock (optional)

If you use the [PowerToys](https://learn.microsoft.com/windows/powertoys/install)
Command Palette Dock, the installer can also add a **LockLights band** to it:
wide "Caps / On" style indicators that you can click to toggle, in the same language as LockLights. Tick
**Add LockLights to the PowerToys Command Palette Dock** when installing
(it's off by default), then add the band in Command Palette's
**Settings > Dock**.

- Only worth it if you use the Dock: LockLights works fully without it.
- The add-on is a separate process that Command Palette runs, using a few
  MB of memory while it's running. With the option off, nothing is
  installed and LockLights uses no extra memory.
- Until the add-on is code-signed, Windows accepts it only with
  **developer mode** on (Settings > System > For developers).

## Using it

Right-click an icon for **Settings**, **Check for updates**, **About** and
**Exit**. The Windows setup installer also adds **LockLights** to Start.
Open it from Start to show Settings. Settings has a live preview on light
and dark taskbars, and a link to Windows' own option to beep when a lock
key is pressed.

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

## Languages

English, العربية, Čeština, Dansk, Deutsch, Ελληνικά, Español, Suomi,
Français, עברית, Magyar, Italiano, 日本語, 한국어, Norsk bokmål, Nederlands, Polski,
Português (Brasil), Русский, Svenska, Türkçe, Українська, 简体中文 and
繁體中文.

The translations are machine-made, so corrections are very welcome. Each
language is one small file in [src/lang](src/lang), with instructions at the
top of [en.rc](src/lang/en.rc).

## Feedback and contributing

Report bugs or ask for features in
[GitHub Issues](https://github.com/an1uk/LockLights/issues); see
[CONTRIBUTING.md](CONTRIBUTING.md) for how to contribute and
[CHANGELOG.md](CHANGELOG.md) for what changed in each version.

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

## Support

LockLights is free and [MIT licensed](LICENSE). If you find it useful, you
can buy me a coffee:

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/V7G62BKPFF)
