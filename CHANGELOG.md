# Changelog

All notable changes to LockLights. Versions follow
[Semantic Versioning](https://semver.org). Downloads, checksums and build
provenance for each version are on the
[releases page](https://github.com/an1uk/LockLights/releases).

## Unreleased

- **About LockLights** invites you to report a bug or suggest an improvement. The new link opens the project's GitHub issue form, in every language. The project link above it now reads **LockLights on GitHub**, worded like the other links. A link whose translation needs a second line now gets one, rather than being cut off.
- **15 new languages**: Bulgarian, Catalan, Croatian, Estonian, Indonesian, Latvian, Lithuanian, Portuguese (Portugal), Romanian, Serbian (Latin), Slovak, Slovenian, Thai, Vietnamese and Welsh, for 39 in all. As before, they are machine translations and corrections are welcome. **Automatic** picks them from your Windows language list; Serbian Cyrillic and Bosnian use Serbian (Latin). The installer adds Bulgarian, Catalan, Portuguese (Portugal), Slovak and Slovenian, for 26 languages.

## 1.8.1

- LockLights keeps a short log, `LockLights.log`, beside its settings (`%APPDATA%\LockLights`, or next to the exe in portable mode). It notes when LockLights starts and why it closes: the Exit menu, the uninstaller, a close request from another program, an installer or update, signing out or shutting down, or a crash with its error code and location. It also notes when Explorer re-creates the taskbar. The log holds times and reasons only, never keys or typed text, stays on your PC and is kept under about 64 KB. If LockLights ever disappears, the log's last line says why.
- `LockLights.exe --exit` now tells the running copy it is LockLights asking, so the log can tell it apart from other programs.
- Settings are found through Windows' own record of the AppData folders rather than the `APPDATA` and `LOCALAPPDATA` environment variables, so they follow folder redirection and another program's environment can't point LockLights elsewhere.

## 1.8.0

- Pop-ups stack. When several locks change in quick succession, each gets its own pop-up instead of the newest hiding the others. The newest always appears in the chosen position and earlier ones move aside (upwards, or downwards for the top position). A lock that changes again updates its own pop-up, so there is never more than one per lock. Each pop-up stays for the usual time, then fades out, and the others close the gap. Oldest pop-ups close if the stack would no longer fit on the screen.
- Pop-ups slide and fade subtly. With Windows' "Animation effects" off, or high contrast on, they appear, move and disappear instantly. The setting is read each time, so changing it needs no restart.

## 1.7.0

- Taskbar indicators show one row of bold text labels (**CAPS**, **NUM**, **SCRL**, **INS**, **KANA**) beside a round light. A label takes the lock's colour while the lock is on and turns grey while it is off. A lit light and its label are lightened or darkened only as far as needed to stand out from the taskbar, for example an accent-coloured one. The taskbar keeps the same width when a lock changes. The On and Off words and the two-line layout are gone. Screen readers still hear each lock's full state.
- New settings: text labels on or off, the indicator style (**Dot**, a plain light, or **Icon**, the tray-style icon) and each lock's own label (up to 8 characters; empty uses the translated default).
- The pop-up uses the same format: the indicator and the lock's label, coloured by its state. Screen readers and speech still say "Caps Lock On".
- The PowerToys Command Palette Dock shows each lock's label, or only its light when labels are off. The On or Off state moves to the item's subtitle.
- A single click on a tray icon or a taskbar indicator no longer opens Settings. It toggles the lock when click-to-toggle is on and otherwise does nothing. Double-click to open Settings. A lock held by **Keep** is no longer toggled by a click (or from the Dock) only to be put back.
- Settings is organised into pages listed down the left, like Windows 11 Settings: **Indicators**, **Appearance**, **Taskbar and Dock**, **Pop-up and sound** and **General**. The window is about half the size. Ctrl+Tab moves between pages, and Settings reopens on the page you last used. The **Taskbar and Dock** page holds the new text-label options, and **General** reminds you that a double-click opens Settings.

## 1.6.1

- Updates remember the PowerToys Command Palette Dock choice and skip its introductory prompt. The installer still explains the add-on when you first install LockLights and select it.
- Settings now offers a voice test, explains how to apply spoken lock changes and points to Windows speech or sound settings when a voice or output is unavailable.

## 1.6.0

- The experimental GitHub taskbar indicators recover when Explorer restarts or a display reconnects. When the taskbar is crowded, the notification area shows the lock states.
- Settings shows the running edition, where its indicators are available and the outstanding request when Windows cannot restore a held key.
- The tray menu and Settings support keyboard navigation, named controls for screen readers and larger Windows text. Open **Keep (?)** for help or **Tray icon settings in Windows** to choose which icons appear.
- Pop-ups can follow the active window. **Test pop-up** previews placement and appearance while you edit.
- Enable spoken state changes separately for each lock. Speech starts disabled.
- The Windows build workflow records time to first tray registration and one minute of idle CPU and memory use.

## 1.5.5

- LockLights sets up its tray indicators before optional startup work.
  If Explorer is still starting, it retries tray and taskbar registration.
- Settings keep the previous configuration if a save fails and explain
  the error so you can try again.
- LockLights updates existing tray icons in place during settings changes,
  taskbar display changes and shell recovery. Windows manages which icons
  appear in the visible tray.
- The Windows setup installer’s Start menu shortcut opens Settings on the
  first click.

## 1.5.4

- Installer: updating the Command Palette Dock add-on now takes effect at
  once. Before, Windows put the update off while Command Palette was
  running the add-on, so the old version stayed in use, and Command
  Palette could show an empty band until it was restarted. The installer
  now closes the add-on, registers the new one and restarts Command
  Palette in the background.
- Command Palette Dock: each button shows its state ("Caps Off"), since
  the Dock hides the On/Off line underneath.

## 1.5.3

- **Taskbar indicators on more screens**: a new **Show on** setting puts
  them on the main taskbar, all taskbars, or one chosen screen's taskbar.
  They find each taskbar's clock with Windows' accessibility interface, so
  they also work with right-to-left layouts, a hidden clock and different
  scaling per screen. If the chosen screen is disconnected, they use the
  main taskbar until it's back.
- Taskbar indicators highlight softly under the mouse pointer.
- **Struck through**: a new off look with a slash across the icon.
- Settings: hovering over **Keep** explains what it does.
- The Command Palette Dock add-on now uses LockLights' language (it reads
  LockLights' own translations), with short names and On/Off.

## 1.5.2

- **Indicators on the taskbar (experimental, off by default)**: wide "Caps
  On" indicators drawn on the taskbar next to the notification area,
  sized from the taskbar (two lines, one line or icons only). While shown,
  the tray keeps one LockLights icon for Settings instead of the indicator
  icons.

- **Pop-up position**: show the pop-up at the top, a third of the way down,
  in the centre, two thirds of the way down or at the bottom of the screen (Settings > Behaviour, under
  the pop-up option).

- The Command Palette Dock add-on uses short names ("Caps", "Num").

## 1.5.1

- **PowerToys Command Palette Dock add-on** (optional, off by default): an
  installer option adds a LockLights band to the Command Palette Dock, with
  wide indicators you can click to toggle. The installer explains who it's
  for and offers the PowerToys download page if PowerToys isn't installed.
- winget: `winget install locklights` works as a short alias (moniker).

## 1.5.0

- **Keep a lock on or off**: a new Keep column in Settings holds Caps, Num
  or Scroll Lock in one state and switches it straight back if anything
  changes it.
- **Per-lock colours**: a new Colour column gives each lock its own "on"
  colour, or keeps the shared Appearance colour.
- **Arabic and Hebrew**, with mirrored right-to-left windows, menus and
  pop-up. The installer is now in 21 languages.
- **Lighter still**: update and colour-picker DLLs load only when needed,
  memory is handed back after one-off work, and LockLights runs in
  Windows' efficiency mode with low memory priority.

## 1.4.4

- The parsers for update-check data (release tag, version numbers,
  checksum file) moved to portable code with unit tests, and are now
  continuously fuzzed. Version parsing is stricter and overflow-safe.
- Each release now includes its signed build provenance as a file
  (`.intoto.jsonl`) for offline verification.

## 1.4.3

- Ko-fi support link updated in the About window.

## 1.4.2

- The About window is restyled to match Settings, with a "Links" section
  and dividers. Settings gains a divider above its buttons.

## 1.4.1

- Clearer spacing between the labels in Settings > Appearance.

## 1.4.0

- Settings has a more compact two-column layout with a divider.
- The installer is available in 19 languages, chosen from Windows.
- Automatic language now follows Windows' preferred-languages list.

## 1.3.0

- 22 languages, with a Language option in Settings.
- The Settings preview shows the icons on both light and dark taskbars.
- Portable mode keeps non-English labels intact.

## 1.2.0

- Settings and About follow Windows' light/dark mode and high-contrast
  themes.
- New About window with links to GitHub and Ko-fi.
- Optional update checks (at most weekly) with one-click, checksum-verified
  installs.
- Click-to-toggle is now off by default.

## 1.1.0

- Link to Windows' Toggle Keys setting (a sound when a lock key is
  pressed).

## 1.0.0

- First release: tray indicators for Caps, Num and Scroll Lock, Insert and
  Kana; Lit, Glow, Flat, Unlit and Outline looks; click-to-toggle, hide when
  off, combined icon and on-screen pop-up options; follows the taskbar
  theme and accent colour; x64 and ARM64 builds; installer and portable
  downloads.
