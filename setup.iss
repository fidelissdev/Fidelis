[Setup]
AppId=FidelisOptmizer
AppName=FidelisOptimizer
AppVersion=1.1
DefaultDirName={autopf}\FidelisOptimizer
DefaultGroupName=FidelisOptimizer
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
AppMutex=FidelisOptimizer
SetupIconFile=app.ico
UninstallDisplayIcon={app}\FidelisOptimizer.exe
OutputDir=.
OutputBaseFilename=FidelisOptimizer_Setup
Compression=lzma2
SolidCompression=yes

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na área de trabalho"

[Files]
Source: "FidelisOptimizer.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\FidelisOptimizer"; Filename: "{app}\FidelisOptimizer.exe"
Name: "{autodesktop}\FidelisOptimizer"; Filename: "{app}\FidelisOptimizer.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\FidelisOptmizer"; Flags: dontcreatekey uninsdeletekey

[Run]
Filename: "{app}\FidelisOptimizer.exe"; Description: "Abrir o FidelisOptimizer"; Flags: nowait postinstall skipifsilent shellexec

[InstallDelete]
Type: files; Name: "{app}\FidelisOptmizer.exe"
Type: files; Name: "{group}\FidelisOptmizer.lnk"
Type: files; Name: "{autodesktop}\FidelisOptmizer.lnk"

[UninstallRun]
Filename: "schtasks.exe"; Parameters: "/delete /f /tn FidelisOptimizer"; Flags: runhidden; RunOnceId: "task"
