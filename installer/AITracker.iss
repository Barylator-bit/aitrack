; Instalator AITrackera (Inno Setup 6). Budowany w GitHub Actions:
;   ISCC.exe /DAppVersion=v2.104 /DNumVersion=2.104 /DSourceDir=..\dist\AITracker /DOutputDir=..\dist /DVCRedist=..\dist\vc_redist.x64.exe installer\AITracker.iss
;
; Instalacja dla bieżącego użytkownika (bez uprawnień administratora) do
; %LOCALAPPDATA%\Programs\AITracker - AITracker zapisuje prefs.ini i log.txt obok exe,
; więc folder musi być zapisywalny. Aktualizacja instalatorem zachowuje ustawienia.
; Biblioteki Visual C++ 2015-2022 x64 są doinstalowywane tylko, gdy ich brakuje (wtedy Windows zapyta o zgodę administratora).

#ifndef AppVersion
  #define AppVersion "v2.dev"
#endif
#ifndef NumVersion
  #define NumVersion "2.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\AITracker"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
#ifndef VCRedist
  #define VCRedist "..\dist\vc_redist.x64.exe"
#endif

[Setup]
; Stały identyfikator - dzięki niemu nowa wersja instaluje się na miejsce starej. Nie zmieniać.
AppId={{95731286-02B9-4F7F-9097-95E73F511F65}
AppName=AITracker
AppVersion={#AppVersion}
AppVerName=AITracker {#AppVersion}
VersionInfoVersion={#NumVersion}
AppPublisher=Barylator-bit
AppPublisherURL=https://github.com/Barylator-bit/aitrack
AppSupportURL=https://github.com/Barylator-bit/aitrack/issues
AppUpdatesURL=https://github.com/Barylator-bit/aitrack/releases
DefaultDirName={localappdata}\Programs\AITracker
DefaultGroupName=AITracker
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
SetupIconFile=..\Client\res\logo_256px.ico
UninstallDisplayIcon={app}\AITracker.exe
UninstallDisplayName=AITracker
OutputDir={#OutputDir}
OutputBaseFilename=AITracker-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "polish"; MessagesFile: "compiler:Languages\Polish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#VCRedist}"; DestDir: "{tmp}"; DestName: "vc_redist.x64.exe"; Flags: deleteafterinstall; Check: VCRedistNeeded

[Icons]
Name: "{group}\AITracker"; Filename: "{app}\AITracker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:UninstallProgram,AITracker}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\AITracker"; Filename: "{app}\AITracker.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
; Biblioteki VC++ (shellexec = Windows sam zapyta o zgodę administratora)
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /passive /norestart"; StatusMsg: "Installing Microsoft Visual C++ Runtime..."; Flags: shellexec waituntilterminated; Check: VCRedistNeeded
Filename: "{app}\AITracker.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,AITracker}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Deinstalacja usuwa też pliki utworzone przez program (prefs.ini z kalibracją, log.txt).
Type: filesandordirs; Name: "{app}"

[Code]
// true = brak bibliotek Visual C++ 2015-2022 x64 w systemie
function VCRedistNeeded: Boolean;
var
  Installed: Cardinal;
begin
  Result := True;
  if RegQueryDWordValue(HKLM64, 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'Installed', Installed) then
    if Installed = 1 then
      Result := False;
end;
