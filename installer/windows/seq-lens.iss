; ==============================================================================
; SEQ Lens — Windows x64 Inno Setup 6 Installer Script (MIT Open Source)
; Copyright (c) 2026 Daz Corp
;
; Builds SEQ-Lens-DazCorp-Windows-x64-Setup.exe with custom Daz Corp branding:
;   - SetupIconFile        : installer/windows/daz-corp.ico (Explorer & taskbar)
;   - WizardImageFile      : installer/windows/wizard-sidebar.bmp (164x314)
;   - WizardSmallImageFile : installer/windows/wizard-small.bmp (55x55)
;
; Installs the 64-bit VST3 bundle into C:\Program Files\Common Files\VST3\
; and optionally the Standalone Windows executable + Start Menu / Desktop icons.
; ==============================================================================

#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif

#define MyAppName      "SEQ Lens"
#define MyAppPublisher "Daz Corp"
#define MyAppURL       "https://dazcorp.audio"
#define MyAppExeName   "SEQ Lens.exe"

[Setup]
AppId={{8D6E4A21-9C4B-4F7D-B2C1-5F8E7A20D42C}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppPublisher}\{#MyAppName}
DefaultGroupName={#MyAppPublisher}\{#MyAppName}
AllowNoIcons=yes
LicenseFile=..\..\LICENSE
OutputBaseFilename=SEQ-Lens-DazCorp-Windows-x64-Setup
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
DisableProgramGroupPage=auto

; Daz Corp Installer Visual Branding
WizardStyle=modern
WizardImageFile=wizard-sidebar.bmp
WizardSmallImageFile=wizard-small.bmp
WizardImageStretch=yes
SetupIconFile=daz-corp.ico
UninstallDisplayIcon={app}\daz-corp.ico
UninstallDisplayName={#MyAppName} ({#MyAppPublisher})

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Components]
Name: "vst3"; Description: "VST3 Plugin (64-bit) — installs to Common Files\VST3"; Types: full compact custom
Name: "standalone"; Description: "Standalone Application (SEQ Lens.exe)"; Types: full custom

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Components: standalone; Flags: unchecked

[Files]
; Store Daz Corp icon and MIT license in the application folder for Uninstall/Apps & Features branding
Source: "daz-corp.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

; 64-bit VST3 Plugin Bundle -> C:\Program Files\Common Files\VST3\SEQ Lens.vst3
Source: "..\..\build-win\SEQLens_artefacts\Release\VST3\SEQ Lens.vst3\*"; DestDir: "{commoncf64}\VST3\SEQ Lens.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

; Standalone Windows Application -> C:\Program Files\Daz Corp\SEQ Lens\SEQ Lens.exe
Source: "..\..\build-win\SEQLens_artefacts\Release\Standalone\{#MyAppExeName}"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\daz-corp.ico"; Components: standalone
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"; IconFilename: "{app}\daz-corp.ico"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\daz-corp.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Components: standalone; Flags: nowait postinstall skipifsilent
