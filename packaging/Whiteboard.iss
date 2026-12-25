#ifndef PayloadDir
  #define PayloadDir "..\dist\Whiteboard"
#endif
#ifndef ReleaseDir
  #define ReleaseDir "..\dist"
#endif

[Setup]
AppId={{3B8517A7-B453-4FEF-818C-4D290CE664A5}
AppName=Whiteboard
AppVersion=0.5.1
AppPublisher=julyextra
AppPublisherURL=https://github.com/julyextra/whiteboard
AppSupportURL=https://github.com/julyextra/whiteboard/issues
AppUpdatesURL=https://github.com/julyextra/whiteboard/releases
DefaultDirName={localappdata}\Programs\Whiteboard
DefaultGroupName=Whiteboard
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#ReleaseDir}
OutputBaseFilename=Whiteboard-Setup-x64
SetupIconFile=..\source\branding\whiteboard.ico
UninstallDisplayIcon={app}\WHITEBOARD.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#PayloadDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Whiteboard"; Filename: "{app}\WHITEBOARD.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\Whiteboard"; Filename: "{app}\WHITEBOARD.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\WHITEBOARD.exe"; Description: "{cm:LaunchProgram,Whiteboard}"; Flags: nowait postinstall skipifsilent
