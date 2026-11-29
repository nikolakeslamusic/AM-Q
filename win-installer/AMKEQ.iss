; AM-Q - Windows installer (Inno Setup). Built by GitHub Actions (.github/workflows/build.yml).
#define AppName "AM-Q"
#define AppVersion "1.0.1"

[Setup]
AppId={{8C1A3E52-4B7D-4E8F-9A61-3C5D7E9F1A2B}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=AM-Q
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=Output
OutputBaseFilename=AM-Q-{#AppVersion}-Windows-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName={#AppName}
Compression=lzma2
SolidCompression=yes

[InstallDelete]
; old name (1.0.0)
Type: filesandordirs; Name: "{commoncf64}\VST3\AMK EQ.vst3"

[Files]
Source: "..\build\StructQ_artefacts\Release\VST3\AM-Q.vst3\*"; DestDir: "{commoncf64}\VST3\AM-Q.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
