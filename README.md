# LockLights

**Tiny keyboard lock indicators for the Windows notification area.**

Many keyboards and laptops have no Caps Lock or Num Lock lights. LockLights
puts one small icon per lock key in the system tray: **green when the lock
is on, grey when it is off**.

| Lock | On | Off |
|---|---|---|
| Caps Lock | green **A** | grey **a** |
| Num Lock | green **1** | grey **1** |
| Scroll Lock *(optional)* | green **S** | grey **S** |
| Insert *(optional)* | green **I** | grey **I** |
| Kana *(optional)* | green **K** | grey **K** |

Labels and colours are all configurable.

## Why it is light

- **~95 KB** single exe, no installer, no runtime, no dependencies.
- **~2 MB** of memory.
- **0% CPU when idle.** It does not poll. The app sleeps until Windows
  tells it a lock key was pressed.
- Written in plain C against the Win32 API.

## Install

1. Download `LockLights.zip` from the
   [latest release](https://github.com/an1uk/LockLights/releases/latest)
   and extract `LockLights.exe` anywhere you like.
2. Run it. Right-click an icon and choose **Settings...** to tick
   **Start with Windows**.

> Windows SmartScreen may warn that the app is unrecognised because the
> exe is not code-signed. Choose **More info > Run anyway**, or build it
> yourself from source (below).

### Keeping the icons visible (Windows 11)

Windows decides where tray icons go and starts new ones in the hidden
overflow (**^**) menu. To keep them on the taskbar:

**Settings > Personalization > Taskbar > Other system tray icons**, then
switch on each **LockLights** entry. You can also drag the icons out of
the overflow menu and arrange them side by side. Windows remembers their
position.

## Settings

Right-click any LockLights icon and choose **Settings...**, or double-click
an icon. You can:

- choose which locks to show
- set the label shown when each lock is on or off (1-4 characters; 1-2
  are easiest to read at tray size)
- pick the on, off and text colours
- choose an **On style**:
  - **Lit**: shaded like a lit LED, with a bright centre and a deeper rim
    (the default)
  - **Flat**: a solid square
  - **Glow**: lit, with a soft halo around a slightly smaller square.
    On a light taskbar it uses a soft shadow instead, because a light
    halo would be invisible.
- choose an **Off style**:
  - **Unlit**: a dim, recessed LED with a muted label (the default)
  - **Outline**: a hollow square and label, the clearest "inactive" look
  - **Flat**: a solid grey square
- **Keep the label the same size when on and off** (on by default). Glow
  and Outline need a little room for their effect, which shrinks the
  letter. With this option the other icon of the pair uses the same
  smaller letter, so the label does not change size when a lock toggles.
- turn **Start with Windows** on or off

LockLights follows the Windows taskbar theme (light or dark): Unlit,
Outline and Glow adjust their shades so they suit the taskbar, and they
update as soon as you switch themes. The preview in Settings is drawn on
your taskbar's colour.

The settings window also has an **About LockLights** link, which shows
the version and a link to this page.

Running `LockLights.exe` again while it is already running also opens
Settings. That helps if you have hidden the icons. **Exit** is on the
right-click menu.

Settings are stored in `%APPDATA%\LockLights\LockLights.ini`.
**Portable mode:** if a `LockLights.ini` file exists next to the exe,
that file is used instead, so nothing is written elsewhere. "Start with
Windows" uses the standard per-user `Run` registry key, and nothing else
is written to the registry.

## Limitations

- **Fn Lock** is handled inside the keyboard hardware and is invisible to
  Windows, so it cannot be shown.
- **Insert** shows Windows' Insert toggle. Each application tracks its own
  overtype mode, so it may not match what a given app is doing.
- **Kana** is only meaningful with a Japanese keyboard layout.

## Build from source

You need a MinGW-w64 toolchain. The easiest is LLVM-MinGW:

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
```

Then build:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

This produces `build\LockLights.exe`. GCC from MSYS2 or the MinGW-w64
builds works too. `tools\make-icon.ps1` regenerates the app icon in
`res\`.

## How it works

- A hidden window receives keyboard events via **Raw Input**. Unlike a
  low-level keyboard hook, Raw Input does not sit in the system's input
  path, so it cannot slow down typing. LockLights only looks at which
  lock key went down and never records anything typed.
- About 30 ms after a lock key press, the app reads the lock states and
  updates only the icons that changed.
- To catch changes it could not see (for example while an administrator
  window had focus, or across sleep and remote sessions), it also
  re-checks when the active window changes, on resume and on unlock.
- Icons are drawn at runtime at the taskbar's DPI, so they stay sharp at
  any display scaling.
- If Explorer restarts, the icons are added back automatically.

See [docs/design.md](docs/design.md) for the full design notes.

## License

[MIT](LICENSE)
