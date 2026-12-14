; Inno Setup 6 script: per-user installer for the standalone Qt6/VTK viewer.
;
; Build on Windows (VM), from the repository root, after deploying the runtime:
;   scripts\deploy_viewer_windows.cmd
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\GrdeclViewer.iss
;
; Prerequisite in the repository root:
;   artifacts\GRDECL-Viewer\   -- produced by scripts\deploy_viewer_windows.cmd
;
; Output:
;   artifacts\GRDECL-Viewer-1.0.0-setup.exe
;
; The installer is per-user (no administrator rights) and does not require
; Petrel or a system-wide Qt installation.

#define MyAppName "GRDECL Viewer"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "GRDECL project"
#define MyAppURL "https://github.com/KELs-truepunk/grdecl_to_obj"
#define MyAppExeName "grdecl_viewer.exe"

[Setup]
AppId={{3F1C2A64-8D7E-4B5A-9C21-6E0B7D4A5F92}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\GRDECL Viewer
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
WizardImageFile=Resources\wizard.bmp
WizardSmallImageFile=Resources\wizard-small.bmp
OutputDir=..\artifacts
OutputBaseFilename=GRDECL-Viewer-{#MyAppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
UninstallDisplayIcon={app}\{#MyAppExeName}
MinVersion=10.0
AllowNoIcons=yes
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
english.AssociateFiles=Associate .GRDECL files with GRDECL Viewer
russian.AssociateFiles=Связать файлы .GRDECL с GRDECL Viewer
english.FileAssociations=File associations
russian.FileAssociations=Связь файлов

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "associate"; Description: "{cm:AssociateFiles}"; GroupDescription: "{cm:FileAssociations}"; Flags: checkedonce

[Files]
Source: "..\artifacts\GRDECL-Viewer\*"; DestDir: "{app}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; Ассоциация .GRDECL только для текущего пользователя: установщик per-user.
Root: HKCU; Subkey: "Software\Classes\.GRDECL"; ValueType: string; \
    ValueName: ""; ValueData: "GRDECL.Viewer"; Flags: uninsdeletevalue; \
    Tasks: associate
Root: HKCU; Subkey: "Software\Classes\GRDECL.Viewer"; ValueType: string; \
    ValueName: ""; ValueData: "GRDECL deck"; Flags: uninsdeletekey; \
    Tasks: associate
Root: HKCU; Subkey: "Software\Classes\GRDECL.Viewer\DefaultIcon"; \
    ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; \
    Tasks: associate
Root: HKCU; Subkey: "Software\Classes\GRDECL.Viewer\shell\open\command"; \
    ValueType: string; ValueName: ""; \
    ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: associate

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; \
    Flags: nowait postinstall skipifsilent
