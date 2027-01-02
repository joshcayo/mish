; Inno Setup script for the mish Player Windows installer.
; Built by .github/workflows/windows.yml after the app is bundled into release\MishPlayer.

#define MyAppName "mish Player"
#define MyAppVersion "0.4-qt-win"
#define MyAppPublisher "joshcayo/raind4sher"
#define MyAppExeName "mish.exe"
#define BuildDate GetDateTimeString('yyyy-mm-dd-hhnnampm', '', '')
#define DoubleAmp(Value) StringChange(Value, "&", "&&")
#define EscapeConstArgument(Value) StringChange(StringChange(StringChange(Value, "%", "%25"), ",", "%2c"), "}", "%7d")
; Repo root, resolved from this script's folder (installer\).
#define RepoRoot AddBackslash(SourcePath) + "..\"

[Setup]
AppId={{8D49B91C-23AC-46A1-B8B7-FAC2B92929D6}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\mishPlayer
UninstallDisplayIcon={app}\{#MyAppExeName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
LicenseFile={#RepoRoot}LICENSE.txt
InfoBeforeFile={#RepoRoot}LICENSE.txt
InfoAfterFile={#RepoRoot}README.md
OutputDir={#RepoRoot}release\installer
OutputBaseFilename={#StringChange(MyAppName, " ", "")}-{#MyAppVersion}-{#BuildDate}
SetupIconFile={#RepoRoot}src\mishicon.ico
Password=iloveallmyfriendsv04
Encryption=yes
SolidCompression=yes
WizardStyle=modern dark windows11

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#RepoRoot}release\MishPlayer\*"; DestDir: "{app}"; Excludes: "mish_config.txt,mish_discord.log"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#DoubleAmp(MyAppName)}}"; Flags: nowait postinstall skipifsilent
