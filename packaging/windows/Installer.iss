; Runtime payload and version are supplied by the Windows release build.
#ifndef AppVersion
  #error AppVersion is required.
#endif
#ifndef PayloadDir
  #error PayloadDir is required.
#endif
#if Ver < EncodeVer(6, 6, 0)
  #error Inno Setup 6.6 or later is required for the dynamic wizard style.
#endif
#define Workbench "workbench.exe"

[Setup]
AppId={{{#DistributionAppId}}
AppName={#DisplayName}
AppVersion={#AppVersion}
AppPublisher={#Publisher}
VersionInfoVersion={#AppVersion}
VersionInfoDescription={#DisplayName} Setup
MinVersion=10.0
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\{#DataDirectory}
DefaultGroupName={#DisplayName}
AllowNoIcons=yes
DisableWelcomePage=no
WizardStyle=modern dynamic windows11
SetupIconFile={#BrandDir}\app.ico
WizardImageFile={#BrandDir}\welcome.png
WizardImageFileDynamicDark={#BrandDir}\welcome-dark.png
WizardSmallImageFile={#BrandDir}\app-icon.png
WizardSmallImageFileDynamicDark={#BrandDir}\app-icon.png
Compression=lzma2
SolidCompression=yes
OutputBaseFilename={#InstallerName}-{#AppVersion}-windows-x64-setup
UninstallDisplayIcon={app}\{#Workbench}
AppMutex=Local\Workbench.Running.{#DistributionAppId}
RestartApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "zhCN"; MessagesFile: "inno-zh-CN\ChineseSimplified.isl"

[Messages]
en.WelcomeLabel1=Install {#DisplayName}
en.WelcomeLabel2=This will install {#DisplayName} {#AppVersion} for your Windows account.%n%nThe installer includes the workbench and the default extension packages.
zhCN.WelcomeLabel1=安装 {#DisplayName}
zhCN.WelcomeLabel2=即将为当前 Windows 账户安装 {#DisplayName} {#AppVersion}。%n%n安装内容包括工作台和默认插件包。

[CustomMessages]
en.ManagedDirectory=The registered installation directory is required for an update.
zhCN.ManagedDirectory=更新必须使用已登记的安装目录。
en.OccupiedDirectory=Another distribution is installed in this directory. Select a separate folder.
zhCN.OccupiedDirectory=此目录已有其他发行版，请选择独立的目录。
en.UninstallDataTitle=Keep or delete {#DisplayName} configuration?
zhCN.UninstallDataTitle=保留还是删除 {#DisplayName} 配置？
en.UninstallDataScope=Deleting configuration removes this distribution's Loom preferences, extension instances and enabled states in registered workspaces, and model preferences in this Loom profile. Conversation history, original files, exported copies, and external plugin data are kept.
zhCN.UninstallDataScope=删除配置会清除当前发行版的 Loom 应用偏好、已登记工作区的插件实例及启用状态，以及本机 Loom 配置目录中的模型偏好。会话历史、原始文件、已导出的副本和插件的外部数据会保留。
en.UninstallKeepData=Uninstall and keep configuration
zhCN.UninstallKeepData=卸载并保留配置
en.UninstallDeleteData=Uninstall and delete configuration
zhCN.UninstallDeleteData=卸载并删除配置
en.UninstallDataCancel=Cancel
zhCN.UninstallDataCancel=取消
en.UninstallDataFailed={#DisplayName} could not finish removing its configuration. The installation is still registered. Close any running {#DisplayName} windows and retry the uninstall.
zhCN.UninstallDataFailed={#DisplayName} 未完成配置清理。安装登记仍保留。请关闭正在运行的 {#DisplayName} 窗口后重试卸载。

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Each private runtime file is tracked in the uninstall log. When a future
; release retires a DLL, use its exact relative name in [InstallDelete].
Source: "{#PayloadDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
; MIT translation, upstream tag 6.5.0+ (1ace6a485174288c7416d0979cc2db1f0990f95a).
; https://github.com/kira-96/Inno-Setup-Chinese-Simplified-Translation
Source: "inno-zh-CN\LICENSE.txt"; DestDir: "{app}\licenses\inno-zh-CN"; Flags: ignoreversion

[Icons]
Name: "{group}\{#DisplayName}"; Filename: "{app}\{#Workbench}"; WorkingDir: "{app}"
Name: "{userdesktop}\{#DisplayName}"; Filename: "{app}\{#Workbench}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#Workbench}"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,{#DisplayName}}"; Flags: postinstall nowait skipifsilent; Check: OfferLaunch

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#Copy(SetupSetting("AppId"), 2)}_is1';

var
  DeleteLocalConfiguration: Boolean;

function IsRegisteredInstallation(const Folder: String): Boolean;
var Previous: String;
begin
  Result := RegQueryStringValue(HKCU64, UninstallKey, 'InstallLocation', Previous) and
    (CompareText(AddBackslash(Folder), AddBackslash(Previous)) = 0);
end;

function IsManagedUpdate: Boolean;
var I: Integer;
begin
  Result := True;
  for I := 1 to ParamCount do
    if CompareText(ParamStr(I), '/WORKBENCH-MANAGED-UPDATE') = 0 then Exit;
  Result := False;
end;

function OfferLaunch: Boolean;
begin
  Result := not IsManagedUpdate;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var Folder: String;
    RegisteredHere: Boolean;
begin
  Result := '';
  Folder := AddBackslash(ExpandConstant('{app}'));
  RegisteredHere := IsRegisteredInstallation(Folder);
  if IsManagedUpdate and not RegisteredHere then
    Result := CustomMessage('ManagedDirectory')
  else if not RegisteredHere and FileExists(Folder + 'system\startup\platform-release.json') then
    Result := CustomMessage('OccupiedDirectory');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var Choice, ExitCode: Integer;
    Folder: String;
begin
  if CurUninstallStep = usAppMutexCheck then begin
    if UninstallSilent or IsManagedUpdate then Exit;
    Choice := TaskDialogMsgBox(CustomMessage('UninstallDataTitle'), CustomMessage('UninstallDataScope'),
      mbConfirmation, MB_YESNOCANCEL, [CustomMessage('UninstallKeepData'), CustomMessage('UninstallDeleteData'),
      CustomMessage('UninstallDataCancel')], 0);
    if (Choice <> IDYES) and (Choice <> IDNO) then Abort;
    DeleteLocalConfiguration := Choice = IDNO;
  end;

  if (CurUninstallStep = usUninstall) and DeleteLocalConfiguration then begin
    Folder := ExpandConstant('{app}');
    if not IsRegisteredInstallation(Folder) then
      RaiseException(CustomMessage('UninstallDataFailed'));
    if not Exec(AddBackslash(Folder) + '{#Workbench}', '--uninstall-local-data', Folder,
        SW_HIDE, ewWaitUntilTerminated, ExitCode) or (ExitCode <> 0) then begin
      Log('Workbench configuration cleanup failed with code ' + IntToStr(ExitCode));
      RaiseException(CustomMessage('UninstallDataFailed'));
    end;
    Log('Workbench configuration cleanup completed before removing installation files.');
  end;
end;
