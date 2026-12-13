; nacho-recomp's installer, for Inno Setup 6.
;
; It installs the same files as the release's zip: the launcher, the port's
; source, the ReXGlue SDK already built and an embedded Python. The release
; workflow (.github/workflows/release.yml) builds it from the folder it packs:
;
;   ISCC.exe /DAppVersion=0.1.0 /DSource=<that folder> launcher\installer\nacho-recomp.iss
;
; It installs for the user alone, without asking for an administrator: the
; game's files, the profiles, the saves and the build all go into the same
; folder later, so it has to be one the user can write to (Program Files
; isn't). Uninstalling takes away what it installed and leaves those.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef Source
  #error Pass the folder with the release's files: /DSource=<folder>
#endif

[Setup]
AppId={{AD11DB0C-A62F-4C8A-A008-2507818ACD14}
AppName=nacho-recomp
AppVersion={#AppVersion}
AppVerName=nacho-recomp {#AppVersion}
AppPublisher=nacho-recomp
AppPublisherURL=https://github.com/Otakinho-Radiscal/Nacho-recomp
AppSupportURL=https://github.com/Otakinho-Radiscal/Nacho-recomp/issues
DefaultDirName={autopf}\nacho-recomp
DefaultGroupName=nacho-recomp
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; The game, its build and the generated code take well under 1 GB more;
; 2 GB leaves room to spare.
ExtraDiskSpaceRequired=2147483648
LicenseFile={#Source}\LICENSE
OutputBaseFilename=nacho-recomp-{#AppVersion}-setup
UninstallDisplayIcon={app}\nacho-launcher.exe
UninstallDisplayName=nacho-recomp
; The files' times as they are (UTC), not as local times: read as local time
; in another time zone, they could be in the future, and Ninja would think
; the source always changed.
TimeStampsInUTC=yes
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Messages]
english.SelectDirBrowseLabel=The game's files, the profiles, the saves and the build go into this folder too: pick one on a drive with about 2 GB free, outside Program Files.%n%nTo continue, click Next. To pick another folder, click Browse.
brazilianportuguese.SelectDirBrowseLabel=Os arquivos do jogo, os perfis, os saves e a compilação também ficam nesta pasta: escolha uma num disco com uns 2 GB livres, fora de Arquivos de Programas.%n%nPara continuar, clique em Avançar. Para escolher outra pasta, clique em Procurar.
english.UninstalledAll=%1 was removed. The game's files, the profiles and the saves are still in its folder: delete the folder to remove them too.
brazilianportuguese.UninstalledAll=O %1 foi removido. Os arquivos do jogo, os perfis e os saves continuam na pasta dele: apague a pasta para tirá-los também.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\nacho-recomp"; Filename: "{app}\nacho-launcher.exe"
Name: "{autodesktop}\nacho-recomp"; Filename: "{app}\nacho-launcher.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\nacho-launcher.exe"; Description: "{cm:LaunchProgram,nacho-recomp}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; What the launcher adds next to what was installed, and nothing of the
; player's: Python's caches, the packages it added to its Python (PyAV,
; cryptography) and the logs of its commands.
Type: filesandordirs; Name: "{app}\launcher\python"
Type: filesandordirs; Name: "{app}\launcher\py\__pycache__"
Type: filesandordirs; Name: "{app}\tools\__pycache__"
Type: filesandordirs; Name: "{app}\logs"
