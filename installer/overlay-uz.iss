; Установщик плагина overlay.uz для OBS 32 и 33 на Windows x64 (Inno Setup 6).
; Ставит плагин в %ProgramData%\obs-studio\plugins\overlay-uz\ в обоих видах с одной data\:
; overlay-uz.dll в корне (OBS 33 и новее) и bin\64bit\overlay-uz.dll (OBS 32).
; Заметки:
; - Две копии не грузятся: OBS 32 корневую DLL не видит, OBS 33 берёт новый вид и пропускает старый.
; - Перед установкой уходит ручная копия в <OBS>\obs-plugins\64bit\ с её data (папку OBS ищет по
;   реестру: запись его установщика, затем Steam); не ушла — установщик её называет и
;   останавливается: две копии загрузил бы OBS 32. Пока OBS открыт (мьютекс OBSStudioCore), он ждёт.
; - Ничего секретного внутри нет: модуль, data и лицензии; config.json с токеном устройства лежит в
;   настройках OBS и при удалении остаётся. Удаление убирает оба вида.
; Сборка: iscc /DMyAppVersion=<версия> /DSourceDir=<release\RelWithDebInfo\overlay-uz> /DOutputDir=<папка>

#ifndef MyAppVersion
  #error MyAppVersion is required
#endif
#ifndef SourceDir
  #error SourceDir is required
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

#define MyAppName "overlay.uz for OBS"
#define MyAppId "overlay-uz"

[Setup]
AppId={{6F1C2B7E-3A4D-4E8B-9C2A-0D5E7F81A9B4}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher=overlay.uz
AppPublisherURL=https://overlay.uz
DefaultDirName={commonappdata}\obs-studio\plugins\{#MyAppId}
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#OutputDir}
OutputBaseFilename={#MyAppId}-{#MyAppVersion}-windows-x64-installer
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
AppMutex=OBSStudioCore
LicenseFile={#SourceDir}\LICENSE
UninstallDisplayName={#MyAppName}

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.pdb"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.pdb"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SourceDir}\data\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Messages]
en.SetupAppRunningError=OBS Studio is open. Close OBS, then press OK to continue, or Cancel to exit.
ru.SetupAppRunningError=OBS Studio открыт. Закройте OBS и нажмите «OK», чтобы продолжить, или «Отмена», чтобы выйти.

[CustomMessages]
en.CopyStays=An older copy of the plugin in the OBS folder could not be removed:%n%n%1%n%nClose OBS, delete this file by hand or run the installer as an administrator, then try again.
ru.CopyStays=Не удалось убрать старую копию плагина из папки OBS:%n%n%1%n%nЗакройте OBS, удалите этот файл вручную или запустите установщик от имени администратора и попробуйте снова.

[UninstallDelete]
Type: files; Name: "{app}\{#MyAppId}.dll"
Type: files; Name: "{app}\{#MyAppId}.pdb"
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\data"
Type: dirifempty; Name: "{app}"

[Code]
var
  ObsFolder: String;

function IsObsDir(Dir: String): Boolean;
begin
  Result := (Dir <> '') and FileExists(AddBackslash(Dir) + 'bin\64bit\obs64.exe');
end;

function SteamDir(): String;
var
  SteamPath: String;
begin
  Result := '';
  if RegQueryStringValue(HKLM64, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 1905180', 'InstallLocation', Result) and IsObsDir(Result) then
    exit;

  Result := '';
  if RegQueryStringValue(HKCU, 'Software\Valve\Steam', 'SteamPath', SteamPath) then
  begin
    StringChangeEx(SteamPath, '/', '\', True);
    Result := AddBackslash(SteamPath) + 'steamapps\common\OBS Studio';
    if not IsObsDir(Result) then
      Result := '';
  end;
end;

function FindObs(): String;
begin
  if RegQueryStringValue(HKLM64, 'SOFTWARE\OBS Studio', '', Result) and IsObsDir(Result) then
    exit;

  Result := SteamDir();
end;

function InitializeSetup(): Boolean;
begin
  ObsFolder := FindObs();
  Result := True;
end;

function RemovedOrGone(Path: String): Boolean;
begin
  Result := (not FileExists(Path)) or DeleteFile(Path);
end;

function RemoveManualCopy(): String;
var
  Dll: String;
  Pdb: String;
begin
  Result := '';
  if ObsFolder = '' then
    exit;

  Dll := AddBackslash(ObsFolder) + 'obs-plugins\64bit\{#MyAppId}.dll';
  Pdb := AddBackslash(ObsFolder) + 'obs-plugins\64bit\{#MyAppId}.pdb';

  if not RemovedOrGone(Dll) then
  begin
    Result := FmtMessage(CustomMessage('CopyStays'), [Dll]);
    exit;
  end;

  RemovedOrGone(Pdb);
  DelTree(AddBackslash(ObsFolder) + 'data\obs-plugins\{#MyAppId}', True, True, True);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := RemoveManualCopy();
end;
