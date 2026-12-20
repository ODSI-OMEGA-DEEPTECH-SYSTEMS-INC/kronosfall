; KRONOSFALL Windows Installer (Inno Setup 6)
; Build via: ISCC.exe /DMyAppVersion=1.1.0 /DStageDir=... /DOutputDir=... packaging\windows\kronosfall.iss

#ifndef MyAppVersion
  #define MyAppVersion "1.1.0"
#endif
#ifndef StageDir
  #define StageDir "..\..\dist\stage"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{8D6B2A1E-5C4F-4E9B-B712-9A0C3E4F1D88}
AppName=KRONOSFALL
AppVersion={#MyAppVersion}
AppPublisher=ODSI - Omega Deeptech Systems Inc.
AppPublisherURL=https://github.com/ODSI-OMEGA-DEEPTECH-SYSTEMS-INC/kronosfall
DefaultDirName={localappdata}\Programs\Kronosfall
DefaultGroupName=KRONOSFALL
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir={#OutputDir}
OutputBaseFilename=Kronosfall-Setup-{#MyAppVersion}
SetupIconFile={#StageDir}\resources\kronosfall.ico
UninstallDisplayIcon={app}\darknet.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile={#StageDir}\LICENSE

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\darknet.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\content\*"; DestDir: "{app}\content"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\resources\*"; DestDir: "{app}\resources"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\KRONOSFALL"; Filename: "{app}\darknet.exe"; WorkingDir: "{app}"; IconFilename: "{app}\resources\kronosfall.ico"
Name: "{group}\{cm:UninstallProgram,KRONOSFALL}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\KRONOSFALL"; Filename: "{app}\darknet.exe"; WorkingDir: "{app}"; IconFilename: "{app}\resources\kronosfall.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\darknet.exe"; Description: "{cm:LaunchProgram,KRONOSFALL}"; Flags: nowait postinstall skipifsilent
