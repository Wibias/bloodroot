#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{6E2B2B4B-3D77-4E27-9A54-2E7E1C0C5A11}
AppName=Bloodroot
AppVersion={#AppVersion}
AppVerName=Bloodroot {#AppVersion}
AppPublisher=Bloodroot
AppPublisherURL=https://github.com/Wibias/bloodroot
AppSupportURL=https://github.com/Wibias/bloodroot
DefaultDirName={autopf}\Bloodroot
DefaultGroupName=Bloodroot
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
SetupIconFile=AppIcon.ico
OutputDir=..\dist
OutputBaseFilename=Bloodroot-Setup-{#AppVersion}
SolidCompression=yes
Compression=lzma2/ultra64
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
UninstallDisplayIcon={app}\bloodroot.exe
UninstallDisplayName=Bloodroot {#AppVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "..\dist\bloodroot.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Bloodroot"; Filename: "{app}\bloodroot.exe"
Name: "{group}\Uninstall Bloodroot"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Bloodroot"; Filename: "{app}\bloodroot.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\bloodroot.exe"; Description: "{cm:LaunchProgram,Bloodroot}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\bloodroot.exe"; Parameters: "explorer-column disable"; Flags: runhidden waituntilterminated; RunOnceId: "DisableExplorerColumn"

[UninstallDelete]
Type: filesandordirs; Name: "{localappdata}\Bloodroot\ExplorerColumn"
Type: filesandordirs; Name: "{localappdata}\Bloodroot\symbols\Windows.Storage.pdb"
