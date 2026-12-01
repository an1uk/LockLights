; LockLights installer (Inno Setup 6.3+).
; Per-user: no administrator prompt, installs to %LOCALAPPDATA%\Programs.
; One installer for x64 and ARM64 PCs; it installs the matching exe.
;   iscc /DAppVersion=1.0.0 installer\LockLights.iss   (after build.ps1 for both arches)

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

; The optional Command Palette Dock add-on is included only when it has been
; built (dock\build.ps1 puts its package layout in build\dock\<arch>).
#if FileExists(AddBackslash(SourcePath) + "..\build\dock\x64\AppxManifest.xml") && \
    FileExists(AddBackslash(SourcePath) + "..\build\dock\arm64\AppxManifest.xml")
  #define HasDock
#endif

[Setup]
AppId={{8C6B1D0E-3A57-4E8B-9F2C-5B1A7D4E2C11}
AppName=LockLights
AppVersion={#AppVersion}
AppVerName=LockLights {#AppVersion}
AppPublisher=LockLights contributors
AppPublisherURL=https://github.com/an1uk/LockLights
AppSupportURL=https://github.com/an1uk/LockLights/issues
AppUpdatesURL=https://github.com/an1uk/LockLights/releases
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\LockLights
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible or arm64
ArchitecturesInstallIn64BitMode=x64compatible or arm64
OutputDir=..\dist
OutputBaseFilename=LockLights-{#AppVersion}-setup
SetupIconFile=..\res\LockLights.ico
UninstallDisplayIcon={app}\LockLights.exe
UninstallDisplayName=LockLights
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Close a running copy when upgrading, and start it again afterwards.
CloseApplications=yes
RestartApplications=yes
; Pick the installer's language from Windows; ask only if there's no match.
ShowLanguageDialog=auto
LanguageDetectionMethod=uilanguage

#include "messages.iss"
#include "dock-messages.iss"

[Tasks]
Name: "autostart"; Description: "{cm:AutoStart}"
#ifdef HasDock
; Off by default: only for people who use PowerToys Command Palette.
Name: "dock"; Description: "{cm:DockTask}"; Flags: unchecked
#endif

[Files]
Source: "..\build\x64\LockLights.exe";   DestDir: "{app}"; Check: not IsArm64; Flags: ignoreversion
Source: "..\build\arm64\LockLights.exe"; DestDir: "{app}"; Check: IsArm64;     Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE";   DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
#ifdef HasDock
Source: "..\build\dock\x64\*";   DestDir: "{app}\Dock"; Check: not IsArm64; Tasks: dock; Flags: ignoreversion recursesubdirs
Source: "..\build\dock\arm64\*"; DestDir: "{app}\Dock"; Check: IsArm64;     Tasks: dock; Flags: ignoreversion recursesubdirs
Source: "register-dock.ps1"; DestDir: "{app}"; Tasks: dock; Flags: ignoreversion
#endif

[Icons]
Name: "{autoprograms}\LockLights"; Filename: "{app}\LockLights.exe"; Parameters: "--settings"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; \
    ValueName: "LockLights"; ValueData: """{app}\LockLights.exe"" --startup"; Tasks: autostart

[Run]
Filename: "{app}\LockLights.exe"; Description: "{cm:LaunchProgram,LockLights}"; Flags: nowait postinstall skipifsilent
; Silent installs are how LockLights updates itself: start it again afterwards.
; --startup does nothing if a copy is already running.
Filename: "{app}\LockLights.exe"; Parameters: "--startup"; Flags: nowait; Check: WizardSilent
#ifdef HasDock
; Register the Dock add-on with Windows (as the user, no admin) so Command
; Palette finds it, or unregister it if the option was turned off.
; register-dock.ps1 makes an update take effect at once: it replaces a
; registration from another folder, closes the running old add-on (else
; Windows defers the update) and restarts Command Palette if it's running
; (else it may not list the new version). See the script for details.
Filename: "powershell.exe"; Parameters: "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File ""{app}\register-dock.ps1"" -Manifest ""{app}\Dock\AppxManifest.xml"""; Flags: runhidden waituntilterminated; Tasks: dock
Filename: "powershell.exe"; Parameters: "-NoProfile -NonInteractive -Command ""Get-AppxPackage an1uk.LockLightsDock | Remove-AppxPackage"""; Flags: runhidden waituntilterminated; Tasks: not dock
#endif

[UninstallRun]
; Ask a running copy to close (waits up to 5 s) so its files can be removed.
Filename: "{app}\LockLights.exe"; Parameters: "--exit"; Flags: runhidden waituntilterminated; RunOnceId: "ExitLockLights"
; Remove the Dock add-on if it was ever registered (harmless if not).
Filename: "powershell.exe"; Parameters: "-NoProfile -NonInteractive -Command ""Get-AppxPackage an1uk.LockLightsDock | Remove-AppxPackage"""; Flags: runhidden waituntilterminated; RunOnceId: "RemoveLockLightsDock"

[Code]
#ifdef HasDock
const
  PowerToysUrl = 'https://learn.microsoft.com/windows/powertoys/install';

function PowerToysInstalled: Boolean;
begin
  { Per-user and machine-wide PowerToys installs. }
  Result := FileExists(ExpandConstant('{localappdata}\PowerToys\PowerToys.exe')) or
            FileExists(ExpandConstant('{commonpf64}\PowerToys\PowerToys.exe'));
end;

function DeveloperModeOn: Boolean;
var
  V: Cardinal;
begin
  Result := RegQueryDWordValue(HKLM64, 'SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock',
                               'AllowDevelopmentWithoutDevLicense', V) and (V = 1);
end;

function PreviousDockSelected: Boolean;
var
  Tasks: String;
begin
  { Inno records task names for earlier releases too. Files can still be
    present after the user deselects the add-on. }
  Result := RegQueryStringValue(HKCU,
    ExpandConstant('Software\Microsoft\Windows\CurrentVersion\Uninstall\{#SetupSetting("AppId")}_is1'),
    'Inno Setup: Selected Tasks', Tasks) and (Pos(',dock,', ',' + Tasks + ',') > 0);
end;

{ Command Palette keeps the add-on running from the Dock folder, which would
  stop its files being replaced: close it first (Command Palette starts it
  again once the new version is registered). }
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
begin
  Result := '';
  if WizardIsTaskSelected('dock') or DirExists(ExpandConstant('{app}\Dock')) then
    Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM LockLightsDock.exe', '', SW_HIDE,
         ewWaitUntilTerminated, Code);
end;

{ Explain the opt-in on an interactive first installation. Inno restores the
  tasks from earlier versions and calls this handler even during /SILENT. }
function NextButtonClick(CurPageID: Integer): Boolean;
var
  Code: Integer;
begin
  Result := True;
  if (CurPageID <> wpSelectTasks) or not WizardIsTaskSelected('dock') then Exit;

  if not DeveloperModeOn then
  begin
    { Keep a configured Dock during an update. Deselecting its task would
      also run the unregistration step. }
    if PreviousDockSelected then Exit;
    WizardSelectTasks('!dock');
    if WizardSilent then
      Log('Skipping new Dock add-on: Windows Developer Mode is off.')
    else begin
      MsgBox(CustomMessage('DockNeedsDevMode'), mbInformation, MB_OK);
      Result := False;
    end;
    Exit;
  end;

  if WizardSilent or (WizardForm.PrevAppDir <> '') then Exit;
  if MsgBox(CustomMessage('DockNote'), mbInformation, MB_OKCANCEL) <> IDOK then
  begin
    Result := False;   { back to the options }
    Exit;
  end;

  if not PowerToysInstalled then
    if MsgBox(CustomMessage('DockNoPowerToys'), mbConfirmation, MB_YESNO) = IDYES then
      ShellExec('open', PowerToysUrl, '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;
#endif

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    { "Start with Windows" may also have been set from the app itself. }
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'LockLights');
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run', 'LockLights');
  end;
end;
