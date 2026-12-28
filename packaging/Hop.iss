; Installateur de Hop (Inno Setup 6). Compilé par packaging\build-release.ps1.
#ifndef SourceRoot
  #define SourceRoot AddBackslash(SourcePath) + ".."
#endif
#ifndef AppVersion
  #define AppVersion "1.3.1"
#endif
#ifndef ExePath
  #define ExePath SourceRoot + "\dist\Hop.exe"
#endif
#ifndef OutputDir
  #define OutputDir SourceRoot + "\dist"
#endif

[Setup]
AppId={{4C92CDA5-EB7A-42D4-A636-AC57B6A19AE1}
AppName=Hop
AppVersion={#AppVersion}
AppVerName=Hop {#AppVersion}
AppPublisher=Hop contributors
AppPublisherURL=https://github.com/Masafir/Hop
AppSupportURL=https://github.com/Masafir/Hop/issues
AppUpdatesURL=https://github.com/Masafir/Hop/releases
AppCopyright=Copyright (c) 2026 Hop contributors - MIT
DefaultDirName={localappdata}\Programs\Hop
DefaultGroupName=Hop
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible and not arm64
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
OutputDir={#OutputDir}
OutputBaseFilename=Hop-{#AppVersion}-Setup
SetupIconFile={#SourceRoot}\assets\hop.ico
UninstallDisplayIcon={app}\Hop.exe
LicenseFile={#SourceRoot}\LICENSE
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
VersionInfoVersion={#AppVersion}.0
VersionInfoDescription=Hop - Installation pour le compte utilisateur
CloseApplications=yes
RestartApplications=no
SetupMutex=Local\Hop.Setup
AppMutex=HopSingleInstance
DisableProgramGroupPage=yes
UninstallDisplayName=Hop

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[Tasks]
Name: "autostart"; Description: "Lancer Hop à l'ouverture de session (dans la zone de notification)"
Name: "desktopicon"; Description: "Créer un raccourci sur le bureau"; Flags: unchecked

[Files]
Source: "{#ExePath}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceRoot}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceRoot}\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceRoot}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\Hop"; Filename: "{app}\Hop.exe"
Name: "{userprograms}\Réglages de Hop"; Filename: "{app}\Hop.exe"; Parameters: "--settings"
Name: "{userdesktop}\Hop"; Filename: "{app}\Hop.exe"; Tasks: desktopicon; Check: Fresh

[Registry]
; Date de la dernière recherche de mise à jour, écrite par l'application.
Root: HKCU; Subkey: "Software\Masafir"; Flags: dontcreatekey uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Masafir\Updates"; Flags: dontcreatekey uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Masafir\Updates\Hop"; Flags: dontcreatekey uninsdeletekey
; Même valeur que l'option « Lancer avec Windows » de Hop : les deux restent synchronisées.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Hop"; ValueData: """{app}\Hop.exe"" --background"; Tasks: autostart; Check: Fresh
; À la désinstallation, l'entrée est retirée même si elle a été activée depuis Hop.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Hop"; Flags: uninsdeletevalue

; Les favoris (raccourcis.txt) et les réglages (reglages.txt) sont gardés.
[UninstallDelete]
Type: files; Name: "{localappdata}\Hop\programmes.txt"
Type: files; Name: "{localappdata}\Hop\usage.tsv"
Type: dirifempty; Name: "{localappdata}\Hop"

[Run]
Filename: "{app}\Hop.exe"; Description: "Lancer Hop"; Flags: nowait postinstall skipifsilent
Filename: "{app}\Hop.exe"; Flags: nowait skipifnotsilent; Check: Updating

[Code]
// Mise à jour lancée depuis l'application : elle se rouvre ensuite, et les choix faits depuis (raccourci, démarrage) sont gardés.
function Updating(): Boolean;
begin
  Result := ExpandConstant('{param:relaunch|0}') = '1';
end;

function Fresh(): Boolean;
begin
  Result := not Updating();
end;
