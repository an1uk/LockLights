; LockLights installer (Inno Setup 6.3+).
; Per-user: no administrator prompt, installs to %LOCALAPPDATA%\Programs.
; One installer for x64 and ARM64 PCs; it installs the matching exe.
;   iscc /DAppVersion=1.0.0 installer\LockLights.iss   (after build.ps1 for both arches)

#ifndef AppVersion
  #define AppVersion "0.0.0"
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

[Tasks]
Name: "autostart"; Description: "{cm:AutoStart}"

[Files]
Source: "..\build\x64\LockLights.exe";   DestDir: "{app}"; Check: not IsArm64; Flags: ignoreversion
Source: "..\build\arm64\LockLights.exe"; DestDir: "{app}"; Check: IsArm64;     Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE";   DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\LockLights"; Filename: "{app}\LockLights.exe"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; \
    ValueName: "LockLights"; ValueData: """{app}\LockLights.exe"""; Tasks: autostart

[Run]
Filename: "{app}\LockLights.exe"; Description: "{cm:LaunchProgram,LockLights}"; Flags: nowait postinstall skipifsilent
; Silent installs are how LockLights updates itself: start it again afterwards.
; --startup does nothing if a copy is already running.
Filename: "{app}\LockLights.exe"; Parameters: "--startup"; Flags: nowait; Check: WizardSilent

[UninstallRun]
; Ask a running copy to close (waits up to 5 s) so its files can be removed.
Filename: "{app}\LockLights.exe"; Parameters: "--exit"; Flags: runhidden waituntilterminated; RunOnceId: "ExitLockLights"

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    { "Start with Windows" may also have been set from the app itself. }
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'LockLights');
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run', 'LockLights');
  end;
end;
