; SoundCompas - Windows installer (Inno Setup 6: https://jrsoftware.org/isinfo.php)
; Build the binaries first (build-windows.bat), then:  iscc Installer\Windows\SoundCompas.iss
; Pass /DArch=ARM64 to package the ARM64 build.

#ifndef Arch
  #define Arch "x64"
#endif
#define AppVersion "1.0.0"
#define Src "..\..\dist\Windows-" + Arch

[Setup]
AppId={{6E0B5C1D-8850-4C0A-9A64-5C0DC0FFEE64}
AppName=SoundCompas
AppVersion={#AppVersion}
AppPublisher=SoundCompas Audio
DefaultDirName={autopf}\SoundCompas
DefaultGroupName=SoundCompas
OutputDir=..\..\dist
OutputBaseFilename=SoundCompas-{#AppVersion}-Windows-{#Arch}-Setup
SetupIconFile=..\..\Resources\Icon\SoundCompas.ico
UninstallDisplayIcon={app}\SoundCompas.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
MinVersion=10.0
LicenseFile=..\..\LICENSE
#if Arch == "ARM64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif

[Components]
Name: "vst3"; Description: "VST3 plug-in"; Types: full compact custom; Flags: fixed
Name: "app"; Description: "Standalone application"; Types: full custom

[Files]
Source: "{#Src}\SoundCompas.vst3\*"; DestDir: "{commoncf64}\VST3\SoundCompas.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Src}\SoundCompas.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "{#Src}\SoundFonts\*"; DestDir: "{app}\SoundFonts"; Components: app; Flags: recursesubdirs ignoreversion
Source: "{#Src}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Src}\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Src}\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Dirs]
Name: "{userappdata}\SoundCompas\SoundFonts"

[Icons]
Name: "{group}\SoundCompas"; Filename: "{app}\SoundCompas.exe"; Components: app
Name: "{group}\SoundFont folder"; Filename: "{userappdata}\SoundCompas\SoundFonts"
Name: "{autodesktop}\SoundCompas"; Filename: "{app}\SoundCompas.exe"; Components: app; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Components: app; Flags: unchecked

[Run]
Filename: "{app}\SoundCompas.exe"; Description: "Start SoundCompas"; Components: app; Flags: nowait postinstall skipifsilent
