; AM Console - Windows installer (Inno Setup). Built by GitHub Actions (.github/workflows/build.yml).
#define AppName "AM Console"
#define AppVersion "1.0.0"

[Setup]
AppId={{5F2B7D14-9C3E-4A68-B1D7-2E8A6C40F395}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Onder Yigit Turk
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=Output
OutputBaseFilename=AM-Console-{#AppVersion}-Windows-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName={#AppName}
UninstallFilesDir={commonpf64}\AM Console
Compression=lzma2
SolidCompression=yes

[Files]
Source: "build\AMConsole_artefacts\Release\VST3\AM Console.vst3\*"; DestDir: "{commoncf64}\VST3\AM Console.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
