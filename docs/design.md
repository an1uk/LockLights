# LockLights design

## Intent

Many keyboards and laptops have no lock-key LEDs. LockLights shows one tray
icon per lock key on Windows 10/11: green when the lock is on, grey when it is off.
The overriding goal is to be as light as possible: a tiny exe, ~2 MB of
memory and zero CPU while idle. It also has to be configurable and able to
start with Windows.

**Non-goals:** an installer, auto-update, cross-platform support, and Fn Lock
(which is hardware-only and invisible to Windows).

## Approaches considered

| Approach | Size / memory | Trade-off |
|---|---|---|
| **C + Win32 (chosen)** | ~95 KB exe, ~2 MB RAM, no runtime | More code, but nothing lighter is practical |
| C# NativeAOT | ~1.5 MB exe, ~5 MB RAM | Still needs the VS C++ linker to build |
| C# WinForms | 30-50 MB RAM + .NET runtime | Easiest to write; goes against "lightest" |

## Key decisions

- **Event driven, no polling.** The main thread sleeps in `GetMessage`.
- **Raw Input instead of a `WH_KEYBOARD_LL` hook.** Raw Input
  (`RIDEV_INPUTSINK`) is outside the input chain, so it cannot add typing
  latency and looks less like a keylogger to antivirus heuristics. On a key-down
  of a tracked VK, a 30 ms one-shot timer lets the toggle bit settle before
  it is read.
- **Reading state:** `GetKeyState(0)` (to sync this thread's key state)
  followed by `GetKeyboardState`. This is needed because this thread never
  receives legacy keyboard messages.
- **Re-sync triggers** for toggles Raw Input can miss (UIPI with an elevated
  foreground window, sleep, remote sessions): foreground-window changes
  (`SetWinEventHook`, out of context), `WM_POWERBROADCAST` resume, and
  `WM_WTSSESSION_CHANGE`.
- **Hidden top-level window, not message-only**, because only top-level
  windows receive the `TaskbarCreated` broadcast. That message arrives both
  when Explorer restarts and on DPI changes, so the handler always
  deletes and then re-adds the icons.
- **Tray icons use `uID`, not GUIDs.** GUID registrations are bound to the
  exe path and fail if the exe moves. Windows 11 remembers per-icon
  visibility by path + uID anyway.
- **Icons are rendered at runtime** at the taskbar's DPI. The label is drawn
  white-on-black for coverage (GDI ignores alpha), then composited with an
  anti-aliased rounded square. The font size is fitted against a capital
  "H", so a lowercase "a" stays visibly lowercase.
- **Off looks** (Unlit, the default / Outline / Flat) make "off" clearly
  unlit. Unlit is a dim, recessed lens with a low-contrast label. Outline
  is a ring plus label on a transparent background (the Windows idiom for
  inactive). Both derive their shades from the off colour and the taskbar
  theme.
- **Taskbar theme**: read from `SystemUsesLightTheme` (the taskbar and
  Start menu setting, not `AppsUseLightTheme`), defaulting to dark if
  absent. It is re-checked on `WM_SETTINGCHANGE` (`"ImmersiveColorSet"`)
  and the icons are rebuilt only when it actually changes. The Settings
  window itself stays light: Win32 dialogs have no supported dark mode.
- **The letter is the anchor**: every look shares one full-size square and
  one label area, so the letter is the same size in every style. Effects
  work around it: Glow is an inner bloom along the edge that spills into
  the rounded corners (an outer halo would need a margin that shrinks the
  letter, so it was dropped, along with the light-taskbar drop shadow it
  needed), and Outline's ring sits at the very edge. Each lock's on and
  off icons are rendered as a pair (`Icon_CreatePair`). If the two labels
  differ in width, both use the smaller fitted font, so the letter never
  changes size on a toggle.
- **Optical centring**: labels are centred on a 75/25 blend of the ink's
  weighted centre and its bounding-box centre, rounded once to whole
  pixels (for example, a "1" otherwise sits about 1 px right at 16 px).
- **On styles** (Flat / Lit / Glow) apply to the "on" icon. Every
  pixel comes from a signed distance to the rounded square, which gives
  the anti-aliased edge, the Glow bloom falloff and the LED shading from
  one number. Lit brightens by scaling the colour (keeping it saturated)
  rather than mixing with white, which looked pastel. Glow keeps a bright
  rim, because a dark rim reads as an outline rather than light. Styles
  are rendered once per rebuild, so there is no idle cost; animation was
  rejected for that reason.
- **About** is a TaskDialog with a hyperlink. comctl32 (for TaskDialog and
  the SysLink in Settings) is loaded with `LoadLibrary` on first use, so
  start-up does not pay for it.
- **Settings** live in an INI file written with the profile API, created
  with a UTF-16 BOM so non-ASCII labels survive. The location is
  `%APPDATA%\LockLights`, or next to the exe for portable mode.
- **Start with Windows** is the HKCU `Run` value. It is read live rather
  than stored, and it respects Task Manager's `StartupApproved` disable
  flag. The path is repaired if the exe moves.
- **Single instance** via a named mutex. A second launch opens Settings in
  the running instance.
- **Working set** is trimmed after start-up and after the Settings dialog
  closes.

## Measured (v1.0.0, Windows 11, LLVM-MinGW)

- Exe: 94 KB (about half of that is the multi-size app icon).
- Memory: working set ~1.7-2.5 MB, private ~2.5 MB.
- CPU: no measurable increase over 60 s idle.
