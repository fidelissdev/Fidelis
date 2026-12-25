[Setup]
AppName=FidelisOptmizer
AppVersion=1.0
DefaultDirName={autopf}\FidelisOptmizer
DefaultGroupName=FidelisOptmizer
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
AppMutex=FidelisOptmizer
SetupIconFile=app.ico
UninstallDisplayIcon={app}\FidelisOptmizer.exe
OutputDir=.
OutputBaseFilename=FidelisOptmizer_Setup
Compression=lzma2
SolidCompression=yes

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na área de trabalho"

[Files]
Source: "FidelisOptmizer.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\FidelisOptmizer"; Filename: "{app}\FidelisOptmizer.exe"
Name: "{autodesktop}\FidelisOptmizer"; Filename: "{app}\FidelisOptmizer.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\FidelisOptmizer"; Flags: dontcreatekey uninsdeletekey

[Run]
Filename: "{app}\FidelisOptmizer.exe"; Description: "Abrir o FidelisOptmizer"; Flags: nowait postinstall skipifsilent shellexec
