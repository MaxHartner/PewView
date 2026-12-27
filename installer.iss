[Setup]
AppId={{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}
AppName=PewView
AppVersion=2.1.0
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
; We stop running PewView processes ourselves in PrepareToInstall, so Restart
; Manager never tries (and hangs) to close the Slint Settings window.
CloseApplications=no
RestartApplications=no

[Files]
Source: "release\payload\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs restartreplace

[Icons]
Name: "{userprograms}\PewView\PewView Settings"; Filename: "{app}\PewView.Settings.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\PewView.NativeSetup.exe"; Parameters: "--register"; Flags: runhidden waituntilterminated
Filename: "{app}\PewView.Settings.exe"; Description: "Open PewView Settings"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\PewView.NativeSetup.exe"; Parameters: "--uninstall"; Flags: runhidden waituntilterminated; RunOnceId: "PewViewUnregister"

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  // Close running PewView processes before files are replaced.
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /T /IM PewView.Settings.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /T /IM PewView.Launcher.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /T /IM PewView.Diagnostics.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Sleep(300);
  Result := '';
end;

procedure RemoveLegacyFile(const RelativePath: String);
begin
  DeleteFile(ExpandConstant('{app}\') + RelativePath);
end;

procedure RemoveLegacyInstallFiles;
begin
  // Clean up .NET-era files left by old PewView releases.
  RemoveLegacyFile('PewView.Core.dll');
  RemoveLegacyFile('PewView.Core.pdb');
  RemoveLegacyFile('PewView.Shell.dll');
  RemoveLegacyFile('PewView.Shell.pdb');
  RemoveLegacyFile('PewView.Shell.comhost.dll');
  RemoveLegacyFile('PewView.Launcher.dll');
  RemoveLegacyFile('PewView.Launcher.pdb');
  RemoveLegacyFile('PewView.Launcher.deps.json');
  RemoveLegacyFile('PewView.Launcher.runtimeconfig.json');
  RemoveLegacyFile('PewView.Settings.dll');
  RemoveLegacyFile('PewView.Settings.pdb');
  RemoveLegacyFile('PewView.Settings.deps.json');
  RemoveLegacyFile('PewView.Settings.runtimeconfig.json');
  RemoveLegacyFile('PewView.Diagnostics.dll');
  RemoveLegacyFile('PewView.Diagnostics.pdb');
  RemoveLegacyFile('PewView.Diagnostics.deps.json');
  RemoveLegacyFile('PewView.Diagnostics.runtimeconfig.json');
  RemoveLegacyFile('PewView-Setup.exe');
  RemoveLegacyFile('Magick.NET-Q8-x64.dll');
  RemoveLegacyFile('Magick.NET.Core.dll');
  RemoveLegacyFile('Magick.Native-Q8-x64.dll');
  RemoveLegacyFile('PdfiumViewer.dll');
  RemoveLegacyFile('System.Drawing.Common.dll');
  RemoveLegacyFile('Microsoft.Win32.SystemEvents.dll');
  RemoveLegacyFile('Microsoft.Web.WebView2.Core.dll');
  RemoveLegacyFile('Microsoft.Web.WebView2.Core.xml');
  RemoveLegacyFile('Microsoft.Web.WebView2.WinForms.dll');
  RemoveLegacyFile('Microsoft.Web.WebView2.WinForms.xml');
  RemoveLegacyFile('Microsoft.Web.WebView2.Wpf.dll');
  RemoveLegacyFile('Microsoft.Web.WebView2.Wpf.xml');
  RemoveLegacyFile('pdfium.dll');
  DelTree(ExpandConstant('{app}\WebView2Native'), True, True, True);
  DelTree(ExpandConstant('{app}\nl'), True, True, True);
  DelTree(ExpandConstant('{app}\runtimes'), True, True, True);
  DelTree(ExpandConstant('{app}\versions'), True, True, True);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
    RemoveLegacyInstallFiles;
end;
