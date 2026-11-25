; Установщик плагина overlay.uz для OBS 32 и 33 на Windows x64 (Inno Setup 6).
; Ставит плагин в %ProgramData%\obs-studio\plugins\overlay-uz\: OBS 33 и новее — в новом виде
; (overlay-uz.dll рядом с data\), OBS 32 или ненайденному OBS — в старом (bin\64bit\ и data\).
; Заметки:
; - Версию OBS берёт из версии файла obs64.exe; сам OBS ищет по реестру: запись его установщика
;   (HKLM\SOFTWARE\OBS Studio), затем Steam (приложение 1905180, потом SteamPath).
; - Две копии OBS не грузит: перед установкой уходят DLL другого вида и ручная копия в
;   <OBS>\obs-plugins\64bit\ с её data; удаление убирает оба вида.
; - Ничего секретного внутри нет; config.json с токеном устройства лежит в настройках OBS и остаётся.
; Подробно: книга overlay.uz о плагине «Установщик и выпуск»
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
UninstallDisplayName={#MyAppName}

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"

[CustomMessages]
en.NoObs=OBS Studio was not found, so the plugin is installed in the old format, which OBS 32 and 33 both load.
ru.NoObs=OBS Studio не найден, поэтому плагин установлен в старом виде: его грузят и OBS 32, и OBS 33.

[Files]
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.dll"; DestDir: "{app}"; Check: IsNewFormat; Flags: ignoreversion
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.pdb"; DestDir: "{app}"; Check: IsNewFormat; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.dll"; DestDir: "{app}\bin\64bit"; Check: IsOldFormat; Flags: ignoreversion
Source: "{#SourceDir}\bin\64bit\{#MyAppId}.pdb"; DestDir: "{app}\bin\64bit"; Check: IsOldFormat; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SourceDir}\data\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: files; Name: "{app}\{#MyAppId}.dll"
Type: files; Name: "{app}\{#MyAppId}.pdb"
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\data"
Type: dirifempty; Name: "{app}"

[Code]
var
  ObsFolder: String;
  ObsMajor: Integer;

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
var
  VersionHigh, VersionLow: Cardinal;
begin
  ObsFolder := FindObs();
  ObsMajor := 0;
  if (ObsFolder <> '') and GetVersionNumbers(AddBackslash(ObsFolder) + 'bin\64bit\obs64.exe', VersionHigh, VersionLow) then
    ObsMajor := VersionHigh shr 16;

  Result := True;
end;

function IsNewFormat(): Boolean;
begin
  Result := ObsMajor >= 33;
end;

function IsOldFormat(): Boolean;
begin
  Result := not IsNewFormat();
end;

procedure RemoveOtherCopies();
var
  App: String;
begin
  App := ExpandConstant('{app}');
  DeleteFile(App + '\{#MyAppId}.dll');
  DeleteFile(App + '\{#MyAppId}.pdb');
  DelTree(App + '\bin', True, True, True);

  if ObsFolder <> '' then
  begin
    DeleteFile(AddBackslash(ObsFolder) + 'obs-plugins\64bit\{#MyAppId}.dll');
    DeleteFile(AddBackslash(ObsFolder) + 'obs-plugins\64bit\{#MyAppId}.pdb');
    DelTree(AddBackslash(ObsFolder) + 'data\obs-plugins\{#MyAppId}', True, True, True);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
    RemoveOtherCopies();
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (ObsFolder = '') then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + CustomMessage('NoObs');
end;
