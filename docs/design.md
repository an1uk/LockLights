# LockLights design

## Intent

Many keyboards and laptops have no lock-key LEDs. LockLights shows one tray
icon per lock key on Windows 10/11: green when the lock is on, grey when it is off.
The overriding goal is to be as light as possible: a tiny exe, ~2 MB of
memory and zero CPU while idle. It also has to be configurable and able to
start with Windows.

**Non-goals:** auto-update, cross-platform support, and Fn Lock (which is
hardware-only and invisible to Windows).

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
- **Off looks** (Unlit, the default / Outline / Flat / Struck through)
  make "off" clearly unlit. Unlit is a dim, recessed lens with a
  low-contrast label. Outline is a ring plus label on a transparent
  background (the Windows idiom for inactive). Both derive their shades
  from the off colour and the taskbar theme. Struck through is the flat
  square with a corner-to-corner slash and a thin gap either side; a
  horizontal strike was tried first but merges into letters at tray sizes
  (it turns "1" into a cross).
- **Taskbar colour** decides the shading. It comes from
  `SystemUsesLightTheme` (the taskbar and Start menu setting, not
  `AppsUseLightTheme`), defaulting to dark if absent. If "Show accent
  colour on Start and taskbar" (`ColorPrevalence`) is on, the accent's
  menu shade (`AccentColorMenu`) is used. In high contrast it is the
  system window colour. "Dark" is then judged from the colour's
  luminance. It is re-checked on `WM_SETTINGCHANGE`, `WM_SYSCOLORCHANGE`
  and `WM_DWMCOLORIZATIONCOLORCHANGED`, and the icons are rebuilt only
  when the colour, the high-contrast state or the icon size changed. The
  Settings and About windows follow the app theme separately (see
  **Dialog theming**).
- **High contrast** overrides the chosen looks: "on" is a flat square in
  the theme's highlight colours, and "off" is an outline in its text
  colour.
- **Clicks** on the tray icons and the taskbar band: a double click opens
  Settings, and a single click toggles the lock under it only when click
  to toggle is on and the lock isn't held by Keep (the menu follows the
  same rule). Anything else does nothing, so a stray click never opens a
  window. A single click waits `GetDoubleClickTime()` (`TIMER_CLICK`)
  before acting, and a second click in that time cancels it. With
  `NOTIFYICON_VERSION_4` a tray double click arrives as two `NIN_SELECT`s
  (one per button-up) and a `WM_LBUTTONDBLCLK`; whichever reveals the
  double first opens Settings and the other is skipped once. The band's
  class has `CS_DBLCLKS` and drops the button-up that ends a double
  click. Enter or Space on a focused tray icon (`NIN_KEYSELECT`) is
  deliberate, so it acts at once: it toggles, or opens the menu on a
  combined icon, or opens Settings when there's nothing to toggle.
- **Toggling** sends the lock's key with `SendInput`. Num Lock and
  Insert are flagged as extended keys, and a 300 ms debounce stops Enter
  on a focused tray icon (which Windows reports twice) from toggling
  straight back.
- **Keep on/off** (Caps, Num and Scroll Lock only) checks the state on
  every refresh, which already follows each lock key press, focus change,
  unlock and resume, so it costs nothing while idle. A lock found in the
  wrong state triggers a correction attempt. Indicators show the state Windows
  last reported. Settings also shows the desired state until Windows confirms it. Insert
  and Kana are excluded: their key press also reaches the focused app
  (overtype mode, the IME). If something keeps undoing the correction
  (another program or a keyboard driver), it pauses after 10 corrections
  in 2 seconds rather than fight forever; a person can't press that fast.
- **Per-lock colour** overrides the shared "on" colour for one lock
  (`OnColor` in its INI section; absent means the shared colour). High
  contrast still uses the theme's colours for every lock.
- **Hide when off** sets `NIS_HIDDEN` rather than deleting the icon, so it
  keeps its tray position.
- **Combined icon** paints one cell per visible lock into a single icon
  (1 to 2 in a row, otherwise a near-square grid). The renderer paints
  cells as rounded rectangles into a shared bitmap; all cells share one
  font fitted to every on and off label. Clicks are mapped to a cell
  using `Shell_NotifyIconGetRect`.
- **Pop-up** (`osd.c`) is a layered, click-through, never-activated window
  created on demand and destroyed after fading, so it costs nothing while
  hidden. It shows the band's format, large: the indicator (`Icon_CreateDot`
  or the tray icon) and the lock's text label in bold, coloured like the
  band's (always the label, even with labels off on the taskbar). Its
  window text stays the full sentence ("Caps Lock On") for screen readers. `SHQueryUserNotificationState` skips it during full-screen
  games and presentations.
  Pop-ups stack: `osd.c` keeps one slot per lock (window, state, size,
  current and target y, alpha, age), so locks changed in quick succession
  each get one, and a lock that changes again updates its own pop-up.
  `Refresh` shows one for every shown lock that changed, in table order.
  The newest sits at the chosen position (the anchor); `Layout` places the
  older ones beside it on the same monitor, 8 DIP apart, upwards (downwards
  for Top), re-sizing any that came from another monitor's DPI and closing
  the oldest that no longer fit the work area. Each has its own hold timer
  (`SPI_GETMESSAGEDURATION`), then fades out and the rest close the gap.
  Motion is subtle: a 180 ms ease-out slide, a 120 ms fade in with a 6 DIP
  rise (a drop for Top), a 160 ms fade out, stepped by a 16 ms timer per
  window only while it moves. When older pop-ups slide aside for a new
  one, its fade-in waits 90 ms so they are mostly clear first; otherwise
  the old pop-up, still at full opacity, seems to pass over the new one. A change of position or work area (a Test
  pop-up with an unapplied position, a moved taskbar) puts the pop-ups
  already up straight in their new places rather than sliding them across
  the screen. `Layout` alone sets the stacking order, newest on top, so
  pop-ups that cross mid-slide never swap. A reused pop-up re-reads its
  DPI. The test build runs animations ten times slower while a test
  forces them, so its timing checks do not depend on the runner. `AnimationsOn` re-reads `SPI_GETCLIENTAREAANIMATION` and high
  contrast at every step; when either rules motion out, pop-ups appear,
  move and disappear at once.
- **Fallback**: if Raw Input cannot be registered, a 1 s timer re-reads the
  states. This is the only polling, and it only exists in that case.
- **Shutdown**: `--exit` posts `WM_CLOSE` to the running copy and waits for
  it, which the uninstaller uses. Restart Manager's
  `WM_ENDSESSION`/`ENDSESSION_CLOSEAPP` is honoured, and
  `RegisterApplicationRestart` lets the installer restart the app after an
  upgrade.
- **Dialog theming** (`theme.c`): the Settings and About windows follow
  `AppsUseLightTheme`, and high contrast always wins (then nothing is
  recoloured). Dark mode uses `DWMWA_USE_IMMERSIVE_DARK_MODE` for the
  title bar, the `DarkMode_Explorer` / `DarkMode_CFD` visual-style
  classes for buttons, combo boxes and edits, and `WM_CTLCOLOR*` for the
  rest. Checkboxes are custom drawn in dark mode, because a themed
  checkbox ignores the requested text colour. Sections use bold headings
  rather than group boxes, whose captions can't be recoloured. Popup
  menus use uxtheme's undocumented `SetPreferredAppMode` (ordinal 135),
  which is best effort: if it's missing, menus just stay light. The About
  window is a normal dialog (a Task Dialog can't be themed) with SysLink
  links to GitHub and Ko-fi.
- **Updates** (`update.c`): with the option on (the default), a 6-hourly
  timer checks whether a week has passed since the last check, so the app
  never checks on every start, and the first check is a week after first
  run. The check is one WinHTTP request on a worker thread to the GitHub
  API's latest release. If it's newer, a tray notification offers it.
  Clicking it makes an installed copy (detected by `unins000.exe` beside
  the exe) download the installer and `SHA256SUMS.txt`, verify the
  SHA-256 with BCrypt, run the installer with `/SILENT` and exit. The
  installer's silent-mode `[Run]` entry starts it again with `--startup`,
  which does nothing if a copy is already running. Portable copies open
  the release page instead.
- **Network-facing parsing** (the release tag, version comparison and
  `SHA256SUMS.txt`) lives in `src/parse.c`. It's plain C with no Windows
  headers, so it is unit-tested on every build (`tests/`) and fuzzed on
  Linux by ClusterFuzzLite (`fuzz/`, `.clusterfuzzlite/`,
  `.github/workflows/fuzz.yml`) with ASan and UBSan.
- **Languages**: every UI string, including all dialog labels (which are
  set at runtime, not taken from the dialog templates), lives in
  per-language `STRINGTABLE`s in `src/lang/<code>.rc`, compiled as UTF-8
  (`windres -c 65001`). `App_Str` looks up the chosen language's block
  directly with `FindResourceEx`, falls back to English for anything a
  translation leaves out, and caches the result. "Automatic" walks the
  user's preferred UI languages (`GetUserPreferredUILanguages`) and takes
  the first we have, matching by exact language and then by primary
  language (Chinese picks Simplified or Traditional by region; Croatian,
  Serbian and Bosnian share a primary language, so Croatian goes to
  Croatian and the rest to Serbian Latin). The installer uses Inno Setup's own translations (26
  languages, the rest in
  English) with LockLights' few installer strings in
  `installer/messages.iss`.
- **Right-to-left languages** (Arabic, Hebrew) mirror Settings, About and
  the pop-up. Dialogs get `WS_EX_LAYOUTRTL` patched into a copy of their
  template (the process default layout doesn't reach template dialogs),
  and their controls inherit it. Mirrored DCs would also flip bitmaps, so
  owner-drawn previews use `LAYOUT_BITMAPORIENTATIONPRESERVED` and the
  About icon opts out of mirroring. Text LockLights draws itself, tray
  tips and notifications are wrapped in Unicode right-to-left embedding
  marks, because `DT_RTLREADING` only works with an Arabic or Hebrew font.
  Menus use `TPM_LAYOUTRTL` and open from the anchor's right edge.
  Switching direction in Settings reopens the window, since mirroring is
  fixed when a window is created.
- **Settings layout**: a list of pages down the left, like Windows 11
  Settings, and one page at a time on the right, separated by a 1 px
  theme-coloured divider. The pages are **Indicators** (the per-lock grid
  and the Windows tray-icon setting), **Appearance** (colours, styles,
  one combined icon and the preview), **Taskbar and Dock** (the band,
  the indicator style, text labels and the label boxes; "Taskbar and
  labels" in the Store build, with its taskbar button instead of the
  band), **Pop-up and sound** (pop-up, speech and Windows' Toggle Keys
  sound) and **General** (click-to-toggle with a "Double-click an
  indicator to open Settings." hint, start-up, updates, language and the
  current state). The bottom bar is on every page.
  - One dialog template holds every page, and every control stays a
    direct child of the dialog, so all `GetDlgItem` lookups, colour and
    custom-draw messages and the window tests work unchanged. `dialog.c`
    lists each page's control ids (`PAGES`) and `ShowPage` shows one
    page's controls and hides the rest in a single `DeferWindowPos` pass
    (never `WM_SETREDRAW`, which would make a quiet Store window visible).
    Hidden and enabled are independent: enable logic and Load/Read/Apply
    work on hidden controls. In test builds, a self-check sets a window
    property only when every control is on exactly one page.
  - The page list is an owner-drawn `LISTBOX` with `LBS_HASSTRINGS`, so
    screen readers read its items ("Settings pages", "Appearance, 2 of
    5") and type-ahead works. The selected page gets a soft fill, an
    accent marker at its leading edge and semibold text, so selection
    never relies on colour alone; high contrast uses the system highlight.
    `WM_CTLCOLORLISTBOX` gives the list the window background (combo
    drop-downs keep the edit colours). Item height follows the
    text-scaled dialog font.
  - Keyboard: Up/Down (and type-ahead) in the list change page, Tab goes
    from the list into the page, then the bottom bar, then back to the
    list. Ctrl+Tab / Ctrl+Shift+Tab (or Ctrl+PgDn / Ctrl+PgUp) step
    through the pages, caught before `IsDialogMessage`, which would treat
    Ctrl+Tab as Tab, and left alone while a drop-down list is open.
    Mnemonics are matched in `Dialog_HandleMessage` against the page on
    show only: the dialog manager also matches hidden controls, so
    "&Presets" would answer Alt+P on the Pop-up page.
  - The current page is kept for the life of the process: it survives the
    window being rebuilt for a reading-direction change, a language change
    and the Store window being minimised. A new process starts on the
    first page. Page titles are translated and contain no `&`.
  - The Taskbar page's label boxes are always enabled, even with text
    labels off, because the pop-up always shows the labels. An empty box
    shows the standard label as greyed cue text and means "use the
    default". The Store build has no text-labels switch: it has no band,
    and the Dock add-on comes only with the GitHub installer.
  - Checkboxes are `BS_MULTILINE` so long translations wrap instead of
    clipping, and the dark-mode checkbox drawing wraps them too. The
    window is 460 x 226 dialog units, about half the area of the old
    two-column layout, so large text needs scroll bars far less often;
    changing page scrolls back to the top. The strings add about 80 KB to the
  exe but no memory, since only the chosen language's pages are read.
  Changing the language takes effect immediately, including in the open
  Settings window.
- **Preview**: Settings shows the icons on both a light and a dark taskbar
  strip, with the user's own marked, so the looks can be judged in both
  modes whatever theme the window uses (one strip in high contrast).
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
- **Taskbar band** (`band.c`, experimental, off by default): indicators
  with optional bold text labels ("CAPS") drawn on the taskbar beside the
  notification area, on the main taskbar, all taskbars, or one chosen
  screen's.
  - Indicator style (`IndicatorStyle`): `Dot`, a plain round light
    (`Icon_PaintDot`: filled in the lock's colour when on, lifted or
    darkened only as far as a 3:1 contrast with the taskbar like the
    labels below, so a lit dot never fades into an accent-coloured
    taskbar; a grey ring with
    a faint fill when off, so the states differ in shape too), or `Icon`,
    the tray icon (`Icon_PaintIndicator`).
  - Labels (`TextLabels`, per lock `Label`, at most 8 characters, empty
    or nothing visible (only spaces or zero-width marks) = strings 378-382) are coloured per lock: the lock's colour when on,
    lifted or darkened only as far as a 3:1 contrast with the taskbar
    (`Icon_LegibleColor`), a grey suited to the taskbar when off
    (`Icon_DimColor`), and `COLOR_HIGHLIGHT`/`COLOR_GRAYTEXT` in high
    contrast. The window text keeps the full state ("Caps On") for screen
    readers.
  - Windows 11 dropped toolbars/deskbands, so each band is a layered
    (`UpdateLayeredWindow`, per-pixel alpha) child window of one of
    Explorer's taskbar windows (`Shell_TrayWnd`, `Shell_SecondaryTrayWnd`).
    Unsupported but widely used; if it fails, the band hides and the tray
    indicators come back.
  - Where it goes: beside an anchor (the notification area, or a secondary
    taskbar's clock), on the side facing the middle of the taskbar, so a
    right-to-left (mirrored) taskbar works too; it never covers app
    buttons. The anchor and buttons come from windows where they exist
    (the main taskbar's legacy `TrayNotifyWnd` and `MSTaskSwWClass`;
    Windows 10's `ClockButton` and `MSTaskListWClass`), otherwise from UI
    Automation: Windows 11's XAML taskbars have no inner windows but report
    tray items (AutomationId `SystemTrayIcon` / `NotifyItemIcon`, class
    `SystemTray.*`) and buttons with their screen rectangles. Those are
    language-neutral IDs, never displayed names. With no clock at all, the
    far end of the taskbar is used.
  - UI Automation runs on a short-lived worker thread (MTA, one cached
    `FindAll` round trip per taskbar), so neither LockLights nor Explorer
    can stall on it; memory is trimmed afterwards. (Windows keeps
    UIAutomationCore loaded once used, so it costs some address space but
    little working set; with the main taskbar only it is never loaded.)
    It runs only when a taskbar changes: Explorer window events, plus the
    shell hook (`HSHELL_WINDOWCREATED` etc.), since buttons come and go on
    XAML taskbars without any window moving.
  - Which screen: Settings stores the monitor's device path (display
    configuration API) and model name; the path is matched first, then a
    model name only one connected monitor has. If that screen isn't
    connected or has no taskbar, the band falls back to the main taskbar
    and Settings shows the choice as "(not connected)" so it isn't lost.
    Laptop panels, which often have no name, show as "Built-in display".
  - The image is composed by hand: each indicator via the icon renderer,
    text drawn white-on-black and used as coverage, coloured per label
    (a colour per column across the lock's whole slot, since labels never
    share one, so glyph overhang never composes as black), a soft rounded
    hover highlight under the pointer, then premultiplied. Alpha is at least 1
    everywhere so clicks between letters land on it.
  - Sizes come from each taskbar's DPI, height and the Windows text size:
    one row of labels, else indicators only, else hidden. A label is the
    same text on and off (only its colour changes), so nothing moves on a
    toggle. The capitals, not the font's line box, are centred on the light.
  - It re-places itself on Explorer's own window events (location, show,
    hide, destroy; coalesced by a 60 ms timer), on lock and setting
    changes, display changes, and after Explorer restarts (TaskbarCreated).
    No window, hook or thread exists while the option is off.
  - While any band shows, the tray holds one plain app icon (id 101) for
    Settings and the menu; `App_BandShown` swaps the icons whenever bands
    appear or hide.
  - Measured on Windows 11 at 125%: LockLights' private working set stays
    about 76 KB with the band on the main taskbar; with bands on three
    taskbars (two via UI Automation) the working set is about 300 KB.
- **Command Palette Dock add-on** (`dock/`, optional): a PowerToys
  Command Palette extension (C#, from Microsoft's extension template,
  Native AOT in releases) that provides one Dock band via
  `ICommandProvider3.GetDockBands()`: a `WrappedDockItem` holding a
  `ListItem` per shown lock (title the lock's text label, subtitle the
  full state, icon a dot in the lock's colour, drawn as a small
  hand-written PNG).
  - LockLights itself has no setting for it and pays nothing when it's
    absent: the add-on creates the named event `Local\LockLights.Changed`
    and sleeps on it; LockLights opens and sets it (`OpenEventW`, which
    fails harmlessly if nobody created it) when a lock or setting changes
    and when it starts or exits. The add-on then reads the toggle bits
    (`GetKeyState(0)` + `GetKeyboardState`) and LockLights' INI.
  - Clicking a band button posts the registered message
    `LockLights.Toggle` (wParam = lock index) to LockLights' window, so
    toggling and "Keep on/off" stay in one place. Like a click, it does
    nothing to a lock that Keep holds.
  - Text is in LockLights' language, read from LockLights.exe's own string
    tables (LoadLibraryEx as data only, then FindResourceEx on
    RT_STRING), so translations live in one place (src/lang). LockLights
    publishes the resource language it uses as the window property
    LockLights.Lang, so "Automatic" resolves identically; missing strings
    fall back to English. IDs 350-352 exist only for the add-on.
  - Each button's title is the lock's text label: `[<Lock>] Label` from the
    INI, cut and tidied exactly as LockLights does, else strings 378-382
    ("CAPS"); with `TextLabels=0` (read with `GetPrivateProfileInt`, as
    LockLights reads it) it is empty
    (a `ListItem` subclass keeps it empty; the toolkit would otherwise
    show the command's name), so only the dot shows. The dot carries the
    state; the subtitle has the full state ("Caps Off") for screen
    readers, though the compact Dock hides it. The Dock always uses dots,
    whatever `IndicatorStyle` says.
  - `dock/build.ps1` assembles the package layout in `build/dock/<arch>`
    (exe, assets, `AppxManifest.xml`) without the MSIX tooling or a
    Windows SDK install: cswinrt reads Windows metadata from the
    `Microsoft.Windows.SDK.Contracts` NuGet package. The installer bundles
    it as an unticked task, registers it (per user, no admin), and
    unregisters it when the task is turned off or LockLights is
    uninstalled. Unsigned, it needs developer mode.
  - Updating is fiddly because Command Palette keeps the add-on running,
    and each problem below was seen on a real update:
    - its exe is locked, so the installer's `PrepareToInstall` ends it
      (`taskkill`) before copying files;
    - a plain `Add-AppxPackage -Register` is deferred (0x80073D02, "apps
      need to be closed") and the old version stays in use, hence
      `-ForceApplicationShutdown`;
    - registering the same version from a different folder is silently
      ignored, so a registration from elsewhere is removed first;
    - a Command Palette that was already running shows an empty Dock band
      until it restarts, so it is restarted (relaunched by its package's
      app ID) and the main window it opens is hidden again; closing that
      window would quit Command Palette.
    `installer/register-dock.ps1` does the last three; it never fails the
    install.
  - Measured on Windows 11 (self-contained .NET build): about 10 MB
    private working set for the add-on while Command Palette runs it.
- **Resource use**:
  - The working set is trimmed after start-up, after Settings or About
    closes, after an update check and after icons are rebuilt.
  - DLLs needed only now and then (WinHTTP and BCrypt for updates,
    comdlg32 for the colour picker, dwmapi and uxtheme for dialog
    theming) are delay-loaded (`-Xlink=-delayload:`), so a normal start
    maps five fewer DLLs.
  - The process asks for efficiency mode (EcoQoS, via
    `ProcessPowerThrottling`), so Windows runs its few microseconds of
    work per key press on efficient cores at low clock speed. Low memory
    priority makes its pages the first reclaimed under memory pressure.
  - What remains is mostly Windows' own DLLs: Shell_NotifyIcon needs
    shell32, which brings in combase and friends.
- **Exit log** (`src/exitlog.c`): `LockLights.log`, beside the INI.
  - Why: a tray app that vanishes leaves nothing behind when it closed
    itself or was closed by something else. Windows logs crashes and
    hangs, but not a WM_CLOSE from another program, Restart Manager,
    an Exit click or Task Manager. Each line has the local time, the
    process ID, the version and one reason, so a missing LockLights can
    be explained.
  - What it records:
    - start-up, with how LockLights was started;
    - the first reason for closing: the Exit menu, `--exit`, a bare
      WM_CLOSE, Restart Manager (`ENDSESSION_CLOSEAPP`), sign-out or
      shutdown, an update, or a message loop that failed or ended with
      no request;
    - Explorer re-creating the taskbar;
    - crashes, through an unhandled-exception filter: the exception
      code and module+offset. It then hands over to the previous filter,
      so Windows Error Reporting still sees the crash.
  - `--exit` posts the registered message `LockLights.Exit`, then
    WM_CLOSE for copies older than 1.8.1. A window that has already
    closed drops the second message, so a bare WM_CLOSE in the log means
    another program sent it. Termination from outside (Task Manager,
    `taskkill /F`) can't be logged; a "Started" line without a reason
    before the next one points to that.
  - Robustness: lines are ASCII, and each line opens, appends to and
    closes the file, so nothing waits in a buffer if the process dies.
    Over 64 KB at start-up, the log moves to `LockLights.log.old`.
    Nothing typed is ever written.

## Releases

Built only in CI (`.github/workflows/build.yml`) with a pinned,
checksum-verified LLVM-MinGW. The build uses `-Werror` for x64 and ARM64,
runs a smoke test and a renderer test, then produces an Inno Setup
installer (per-user, both architectures) and portable zips. It writes
SHA-256 checksums, attests build provenance and publishes the release.
CodeQL and OpenSSF Scorecard run separately, and Dependabot keeps the
pinned actions current. See [publishing.md](publishing.md).

## Measured (v1.0.0, Windows 11, LLVM-MinGW)

- Exe: about 180 KB (x64) and 178 KB (ARM64), of which about 80 KB is the
  22 languages' text.
- Memory: working set about 0.6-2.5 MB, private about 1.7-2.5 MB.
- CPU: no measurable increase over 60 s idle.
