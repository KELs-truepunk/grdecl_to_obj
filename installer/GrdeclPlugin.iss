; Inno Setup 6 script: beautiful installer for the GRDECL Ocean plugin.
;
; Build on Windows (VM), from the repository root:
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\GrdeclPlugin.iss
;
; Prerequisites in the repository root (compiled on the VM):
;   GrdeclPlugin.pip   -- produced by apps\petrel_plugin\package.cmd
;
; Output:
;   artifacts\GRDECL-Petrel2018-1.0.0-setup.exe

#define MyAppName "GRDECL Plugin for Petrel 2018"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "GRDECL project"
#define MyAppURL "https://github.com/KELs-truepunk/grdecl_to_obj"
#define PipName "GrdeclPlugin.pip"

[Setup]
AppId={{B79E7B9B-4C2D-4A9A-9E6F-2D5C8A1B3F11}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\GRDECL Petrel 2018
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesInstallIn64BitMode=x64
WizardStyle=modern
WizardImageFile=Resources\wizard.bmp
WizardSmallImageFile=Resources\wizard-small.bmp
OutputDir=..\artifacts
OutputBaseFilename=GRDECL-Petrel2018-{#MyAppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
UninstallDisplayIcon={app}\wizard-small.bmp
MinVersion=10.0

[Languages]
Name: english; MessagesFile: "compiler:Default.isl"

[Messages]
FinishedHeadingLabel=Setup completed
FinishedLabel=The GRDECL plugin is registered in Petrel 2018.%nStart Petrel, then open View -> Window -> GRDECL.

[Files]
Source: ..\{#PipName}; DestDir: {app}; Flags: ignoreversion
Source: ..\apps\petrel_plugin\install_plugin.ps1; DestDir: {app}; Flags: ignoreversion
Source: ..\apps\petrel_plugin\uninstall_plugin.ps1; DestDir: {app}; Flags: ignoreversion
Source: README.txt; DestDir: {app}; Flags: ignoreversion
Source: Resources\wizard-small.bmp; DestDir: {app}; Flags: ignoreversion

[Run]
; PetrelHome.txt is written in CurStepChanged(ssPostInstall).
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\install_plugin.ps1"" -PipPath ""{app}\{#PipName}"" -PetrelHome ""{code:PetrelHome}"""; Flags: runminimized; StatusMsg: "Registering the plugin in Petrel..."; RunOnceId: GrdeclInstall

[UninstallRun]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\uninstall_plugin.ps1"" -PetrelHome ""{code:GetPetrelHome}"""; Flags: runminimized; RunOnceId: GrdeclUninstall

[Code]
var
  PetrelPage: TInputDirWizardPage;

procedure InitializeWizard;
begin
  PetrelPage := CreateInputDirPage(
    wpSelectDir,
    'Petrel 2018 location',
    'Where is Petrel installed?',
    'Select the folder that contains Petrel.exe (usually Program Files\Schlumberger\Petrel 2018).',
    False, '');
  PetrelPage.Add('');
  PetrelPage.Values[0] := ExpandConstant('{pf}\Schlumberger\Petrel 2018');
end;

function PetrelHome(): String;
begin
  Result := PetrelPage.Values[0];
end;

function GetPetrelHome(): String;
var
  S: AnsiString;
  ConfigPath: String;
begin
  ConfigPath := ExpandConstant('{app}\PetrelHome.txt');
  if FileExists(ConfigPath) and LoadStringFromFile(ConfigPath, S) then
    Result := string(S)
  else
    Result := ExpandConstant('{pf}\Schlumberger\Petrel 2018');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = wpReady then
  begin
    if not FileExists(AddBackslash(PetrelPage.Values[0]) + 'Petrel.exe') then
    begin
      MsgBox('Petrel.exe was not found in:' + #13#10 + PetrelPage.Values[0] + #13#10 +
             'Select the correct Petrel 2018 folder.', mbError, MB_OK);
      Result := False;
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
    SaveStringToFile(ExpandConstant('{app}\PetrelHome.txt'), PetrelPage.Values[0], False);
end;
