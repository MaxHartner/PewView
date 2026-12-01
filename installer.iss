[Setup]
AppId={{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}
AppName=PewView
AppVersion=2.0.0
AppPublisher=MaxHartner
AppPublisherURL=https://github.com/MaxHartner/PewView
DefaultDirName={localappdata}\PewView
DefaultGroupName=PewView
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
OutputDir=release\installer
OutputBaseFilename=PewView-Setup
SetupIconFile=assets\pewview.ico
UninstallDisplayIcon={app}\PewView.Settings.exe
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "release\payload\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\PewView\PewView Settings"; Filename: "{app}\PewView.Settings.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\PewView.NativeSetup.exe"; Parameters: "--register"; Flags: runhidden waituntilterminated
Filename: "{app}\PewView.Settings.exe"; Description: "Open PewView Settings"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\PewView.NativeSetup.exe"; Parameters: "--uninstall"; Flags: runhidden waituntilterminated; RunOnceId: "PewViewUnregister"
