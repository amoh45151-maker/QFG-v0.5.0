; QFG — Frame Generation | Windows x64 Installer Script (Inno Setup 6)
#ifndef QfgExePath
  #define QfgExePath "..\releases\QFG.exe"
#endif

[Setup]
AppId={{8D6B5E2A-4F31-4B89-9E71-0F3C8A4B91D0}
AppName=QFG — Frame Generation
AppVersion=0.3.0
SetupIconFile=..\assets\qfg.ico
AppPublisher=QFG Project
DefaultDirName={autopf}\QFG
DefaultGroupName=QFG — Frame Generation
AllowNoIcons=yes
LicenseFile=..\LICENSE
OutputDir=..\releases
OutputBaseFilename=QFG-Setup
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
UninstallDisplayName=QFG — Frame Generation
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#QfgExePath}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\shaders\*.hlsl"; DestDir: "{app}\shaders"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\KNOWN_ISSUES.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\QFG — Frame Generation"; Filename: "{app}\QFG.exe"
Name: "{group}\QFG (Safe Mode)"; Filename: "{app}\QFG.exe"; Parameters: "--safe-mode"
Name: "{group}\Uninstall QFG"; Filename: "{uninstallexe}"
Name: "{autodesktop}\QFG — Frame Generation"; Filename: "{app}\QFG.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\QFG.exe"; Description: "Launch QFG — Frame Generation"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\shaders"
; User configuration in %APPDATA%\QFG is intentionally preserved on upgrade/uninstall
