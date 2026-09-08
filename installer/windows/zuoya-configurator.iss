; Inno Setup script — installs the Zuoya Keyboard Configurator on
; Windows. Built in CI (.gitlab-ci.yml, job release-build:windows) via
; `iscc`, but it can also be built locally:
;
;   iscc installer\windows\zuoya-configurator.iss ^
;        /DAppVersion=1.0.0 ^
;        /DSourceDir=build\app\Release
;
; SourceDir must contain zuoya-configurator.exe + everything
; windeployqt placed alongside it (Qt DLLs, platform plugins,
; resources/qml, etc.) — see release-build:windows in .gitlab-ci.yml
; for the full build path.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\build\app\Release"
#endif

[Setup]
AppId={{B6E2B5D2-6E9B-4C7F-9C2A-6E6D6F7A9B10}
AppName=Zuoya Keyboard Configurator
AppVersion={#AppVersion}
AppPublisher=Zuoya Keyboard Configurator project
DefaultDirName={autopf}\ZuoyaConfigurator
DefaultGroupName=Zuoya Keyboard Configurator
UninstallDisplayIcon={app}\zuoya-configurator.exe
OutputDir=Output
OutputBaseFilename=zuoya-configurator-{#AppVersion}-windows-x64
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
; No digital signature — there's no code-signing certificate (see
; README.md in this folder); SmartScreen will show an "unknown
; publisher" warning on first launch, this is expected, not an
; installer bug.

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Zuoya Keyboard Configurator"; Filename: "{app}\zuoya-configurator.exe"
Name: "{autodesktop}\Zuoya Keyboard Configurator"; Filename: "{app}\zuoya-configurator.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"

[Run]
Filename: "{app}\zuoya-configurator.exe"; Description: "Launch Zuoya Keyboard Configurator"; Flags: nowait postinstall skipifsilent
