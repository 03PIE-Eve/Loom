<#
.SYNOPSIS
在交互式 Windows x64 桌面验证当前用户安装、覆盖安装、运行日志和卸载。
.DESCRIPTION
从普通 PowerShell 运行。已安装相同 AppId 时终止，避免覆盖已有安装。
验证在临时目录下创建独立安装和工作区；输出目录保留安装日志和工作区以便复查。
.PARAMETER Installer
待验证的 Windows 工作台安装程序。
.PARAMETER InstallerSha256
候选清单中的安装器摘要。独立运行未指定时固定首次读到的字节。
.PARAMETER PreviousInstallerSha256
上版正式安装器或私有演练基线的摘要。
.PARAMETER LogQuery
独立构建的 Run Logs 查询工具。
.PARAMETER PreviousInstaller
可选的同一发行版基线安装程序，用已有工作区和日志验证升级。
.PARAMETER DefaultInstallLocation
使用当前用户的默认程序目录。目录必须尚不存在，验收结束后由脚本清理。
.PARAMETER ReleaseLock
可选的 v2 发布锁，与已安装的 workbench-inspect 返回的默认插件包比对。
.PARAMETER WorkbenchSha256
可选的候选工作台程序摘要，在每次启动候选版之前与已安装程序比对。
.PARAMETER EvidenceDirectory
本次验收新建的目录，保存安装日志、模块证据与工作区。省略时使用临时目录。
.PARAMETER DistributionFile
安装器构建时使用的发行身份文件，默认使用仓库内的正式配置。
.PARAMETER VerifyConfigurationRemoval
在隔离账户中补充实装验证取消卸载和明确删除配置。
#>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Installer,
      [Parameter(Mandatory)][string]$LogQuery,
      [string]$PreviousInstaller,
      [ValidatePattern('\A[0-9a-fA-F]{64}\z')][string]$InstallerSha256,
      [ValidatePattern('\A[0-9a-fA-F]{64}\z')][string]$PreviousInstallerSha256,
      [switch]$DefaultInstallLocation,
      [string]$ReleaseLock,
      [ValidatePattern('\A[0-9a-fA-F]{64}\z')][string]$WorkbenchSha256,
      [string]$EvidenceDirectory,
      [string]$DistributionFile = (Join-Path $PSScriptRoot '../packaging/distribution.json'),
      [switch]$VerifyConfigurationRemoval)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'installer-recovery.ps1')
if (-not [Environment]::Is64BitProcess) { throw '请使用 64 位 PowerShell 运行桌面验收。' }
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw '请在普通权限的 PowerShell 中验证当前用户安装。'
}
$setup = (Get-Item -LiteralPath $Installer).FullName
$query = (Get-Item -LiteralPath $LogQuery).FullName
if (!$InstallerSha256) { $InstallerSha256 = Get-RecoveryDigest $setup }
Assert-InstallerDigest $setup $InstallerSha256
if ($PreviousInstaller) {
    $PreviousInstaller = (Get-Item -LiteralPath $PreviousInstaller).FullName
    if (!$PreviousInstallerSha256) { $PreviousInstallerSha256 = Get-RecoveryDigest $PreviousInstaller }
    Assert-InstallerDigest $PreviousInstaller $PreviousInstallerSha256
    if ($PreviousInstallerSha256 -ieq $InstallerSha256) { throw '升级须使用两份不同的安装器。' }
} elseif ($PreviousInstallerSha256) { throw '缺少基线安装器。' }
$recovery = [ordered]@{
    formatVersion = 1
    installerSha256 = $InstallerSha256.ToLowerInvariant()
    previousInstallerSha256 = if ($PreviousInstaller) { $PreviousInstallerSha256.ToLowerInvariant() } else { $null }
    steps = [ordered]@{}
}
$defaultRoles = 'runtime-logs', 'workspace-extensions', 'desktop'
if ($ReleaseLock) {
    $pins = Get-Content -LiteralPath $ReleaseLock -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($pins.formatVersion -ne 2 -or $pins.bundles.Count -ne $defaultRoles.Count) {
        throw '候选验收需要包含三个默认角色的 v2 发布锁。'
    }
}
$distribution = Get-Content -LiteralPath $DistributionFile -Encoding UTF8 -Raw | ConvertFrom-Json
$appId = [guid]::ParseExact($distribution.windowsAppId, 'D').ToString('B')
if ($distribution.dataDirectory -cnotmatch '\A[A-Za-z0-9_-][A-Za-z0-9_.-]*\z' -or $distribution.dataDirectory.EndsWith('.')) {
    throw '测试发行版配置目录必须是独立的目录名称。'
}
$uninstallKey = "Software\Microsoft\Windows\CurrentVersion\Uninstall\${appId}_is1"
$suffix = [Guid]::NewGuid().ToString('N')
$evidence = if ($EvidenceDirectory) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($EvidenceDirectory) }
            else { Join-Path ([IO.Path]::GetTempPath()) "Workbench-install-$suffix" }
$localData = [Environment]::GetFolderPath('LocalApplicationData', 'Create')
$profilePath = Join-Path $localData $distribution.dataDirectory
$app = if ($DefaultInstallLocation) { Join-Path $localData "Programs/$($distribution.dataDirectory)" }
       else { Join-Path $evidence '应用 安装' }
$workspace = Join-Path $evidence '工作区 数据'
$sessionFile = Join-Path $workspace 'session.yaml'
$group = "Workbench-Smoke-$suffix"
# A freshly loaded profile has not run Explorer to create its shell folders.
$groupDir = Join-Path ([Environment]::GetFolderPath('Programs', 'Create')) $group

# 同时检查两种安装范围与两种注册表视图。注册表句柄只在读取期间持有。
function Get-Registration {
    foreach ($hive in 'CurrentUser', 'LocalMachine') {
        foreach ($view in 'Registry64', 'Registry32') {
            $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($hive, $view)
            try {
                $entry = $base.OpenSubKey($uninstallKey)
                if ($entry) {
                    try {
                        [pscustomobject]@{ Hive=$hive; Location=([string]$entry.GetValue('InstallLocation')).TrimEnd('\') }
                    } finally { $entry.Dispose() }
                }
            } finally { $base.Dispose() }
        }
    }
}

# 已正常退出时只释放句柄。失败时也要等待本轮进程退出，安装器可能另有临时子进程。
function Close-SmokeProcess([Diagnostics.Process]$Process) {
    try {
        if (-not $Process.HasExited) {
            $result = & "$env:SystemRoot\System32\taskkill.exe" /PID $Process.Id /T /F 2>&1
            if ($LASTEXITCODE -ne 0) { throw ($result -join ' ') }
            if (-not $Process.WaitForExit(5000)) { throw "进程 $($Process.Id) 仍在运行。" }
        }
    } catch {
        $script:uninstallNeeded = $false
        Write-Warning "未能确认本轮进程 $($Process.Id) 及子进程均已结束，请检查 $evidence 后手动清理安装。$($_.Exception.Message)" -WarningAction Continue
    } finally { $Process.Dispose() }
}

function Invoke-SmokeProcess([string]$Exe, [string[]]$Options, [int]$ExpectedExit = 0,
                             [int]$TimeoutMilliseconds = 120000, [string]$OutputFile) {
    $start = @{ FilePath=$Exe; ArgumentList=$Options; WorkingDirectory=$evidence; WindowStyle='Hidden'; PassThru=$true }
    if ($OutputFile) { $start.RedirectStandardOutput = $OutputFile }
    $process = Start-Process @start
    try {
        $null = $process.Handle # Windows PowerShell 需要在进程退出前持有句柄才能读取退出码。
        if (-not $process.WaitForExit($TimeoutMilliseconds)) { throw "验收进程未按时结束：$Exe，详见 $evidence" }
        if ($process.ExitCode -ne $ExpectedExit) { throw "$Exe 退出码 $($process.ExitCode)，预期 $ExpectedExit，详见 $evidence" }
    } finally { Close-SmokeProcess $process }
}

function Get-OwnedInstallation {
    $entries = @(Get-Registration)
    if (-not $entries.Count -or @($entries | Where-Object { $_.Hive -ne 'CurrentUser' -or $_.Location -ne $app }).Count) {
        throw "注册表未指向本次当前用户安装：$app"
    }
}

<#
.SYNOPSIS
每次启动安装器前复核预先登记的摘要和用途，并检查安装归属。
.PARAMETER Exe
本轮候选或上版安装器。
.PARAMETER Phase
安装日志名。
.PARAMETER FirstInstall
建立当前用户安装。
.PARAMETER ManagedUpdate
使用托管升级路径。
.PARAMETER ExpectedExit
预期安装器退出码。
.OUTPUTS
无。未登记或被改动的安装器禁止执行。
#>
function Install-Release([string]$Exe, [string]$Phase, [switch]$FirstInstall, [switch]$ManagedUpdate, [int]$ExpectedExit = 0) {
    if ($Exe -eq $setup) { Assert-InstallerDigest $Exe $InstallerSha256 }
    elseif ($PreviousInstaller -and $Exe -eq $PreviousInstaller) { Assert-InstallerDigest $Exe $PreviousInstallerSha256 }
    else { throw '未登记的安装器。' }
    $log = Join-Path $evidence "$Phase.log"
    $options = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/NOCLOSEAPPLICATIONS', '/TASKS=!desktopicon',
        ('/LOG="{0}"' -f $log))
    if ($FirstInstall) {
        $options += "/GROUP=$group"
        if (!$DefaultInstallLocation) { $options += ('/DIR="{0}"' -f $app) }
    }
    if ($ManagedUpdate) { $options += '/WORKBENCH-MANAGED-UPDATE', ('/DIR="{0}"' -f $app) }
    Invoke-SmokeProcess $Exe $options $ExpectedExit
    Get-OwnedInstallation
}

function Get-TestUninstaller {
    Get-OwnedInstallation
    $uninstaller = @(Get-ChildItem -LiteralPath $app -Filter 'unins*.exe' -File)
    if ($uninstaller.Count -ne 1) { throw '测试安装目录中缺少唯一的卸载器。' }
    $uninstaller[0].FullName
}

function Wait-UninstallCloneExit {
    $deadline = [Diagnostics.Stopwatch]::StartNew()
    do {
        if (!(Get-ChildItem -LiteralPath $app -Filter 'unins*.exe' -File -ErrorAction SilentlyContinue)) { return }
        Start-Sleep -Milliseconds 120
    } while ($deadline.Elapsed.TotalSeconds -lt 10)
    throw "卸载器的临时克隆尚未清除上一轮程序。记录：$evidence"
}

<#
.SYNOPSIS
静默卸载本轮安装，每个阶段单独留存日志。
.PARAMETER Phase
日志名。
.OUTPUTS
无。卸载残留时终止。
#>
function Uninstall-TestProduct([string]$Phase = 'uninstall') {
    Invoke-SmokeProcess (Get-TestUninstaller) @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
        ('/LOG="{0}"' -f (Join-Path $evidence "$Phase.log")))
    if (@(Get-Registration).Count) { throw '卸载后仍有注册记录。' }
    Wait-UninstallCloneExit
}

function Enable-UninstallAutomation {
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    if ('LoomInstallerSmokeButtons' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class LoomInstallerSmokeButtons {
    [DllImport("user32.dll")]
    private static extern IntPtr GetAncestor(IntPtr child, uint flags);

    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);

    [DllImport("user32.dll")]
    private static extern bool PostMessage(IntPtr window, uint message, IntPtr command, IntPtr control);

    public static bool Click(int controlHandle, int dialogHandle, int processId) {
        var control = new IntPtr(controlHandle);
        var dialog = new IntPtr(dialogHandle);
        uint owner;
        const uint rootWindow = 2;
        const uint buttonClick = 0x00f5;
        if (control == IntPtr.Zero || dialog == IntPtr.Zero || GetAncestor(control, rootWindow) != dialog ||
            GetWindowThreadProcessId(control, out owner) == 0 || owner != (uint)processId) return false;
        return PostMessage(control, buttonClick, IntPtr.Zero, IntPtr.Zero);
    }
}
'@
}

# 每次只查找本次启动的卸载进程及其临时克隆窗口。
function Invoke-UninstallButton([Collections.Generic.HashSet[int]]$ProcessTree, [string[]]$Names) {
    $automationRoot = [System.Windows.Automation.AutomationElement]::RootElement
    $deadline = [Diagnostics.Stopwatch]::StartNew()
    $labels = [Collections.Generic.HashSet[string]]::new()
    do {
        $snapshot = Get-CimInstance Win32_Process -Property ProcessId,ParentProcessId
        do {
            $count = $ProcessTree.Count
            foreach ($entry in $snapshot) {
                if ($ProcessTree.Contains([int]$entry.ParentProcessId)) { [void]$ProcessTree.Add([int]$entry.ProcessId) }
            }
        } while ($ProcessTree.Count -ne $count)
        foreach ($processId in $ProcessTree) {
            $owner = [System.Windows.Automation.PropertyCondition]::new(
                [System.Windows.Automation.AutomationElement]::ProcessIdProperty, $processId)
            foreach ($window in $automationRoot.FindAll([System.Windows.Automation.TreeScope]::Children, $owner)) {
                foreach ($control in $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,
                        [System.Windows.Automation.Condition]::TrueCondition)) {
                    try {
                        $role = $control.Current.ControlType
                        if ($role -ne [System.Windows.Automation.ControlType]::Button -and
                            $role -ne [System.Windows.Automation.ControlType]::Pane) { continue }
                        $caption = $control.Current.Name.Replace('&','') -replace '\s*[(（][A-Za-z][)）]$',''
                        [void]$labels.Add($caption)
                        if (!$control.Current.IsEnabled -or $caption -notin $Names) { continue }
                        $invoke = $null
                        if ($control.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$invoke)) {
                            $invoke.Invoke()
                            return
                        }
                        # Inno 的样式任务对话框把命令按钮暴露为 Pane。
                        if ([LoomInstallerSmokeButtons]::Click($control.Current.NativeWindowHandle,
                            $window.Current.NativeWindowHandle, $processId)) { return }
                    } catch [System.Windows.Automation.ElementNotAvailableException] { continue }
                }
            }
        }
        Start-Sleep -Milliseconds 120
    } while ($deadline.Elapsed.TotalSeconds -lt 25)
    throw "在本轮卸载器窗口中找不到 $($Names -join ' / ')。检测到的按钮：$($labels -join ' / ')。记录：$evidence"
}

function Invoke-InteractiveUninstall([ValidateSet('Cancel','Keep','Delete')][string]$Choice) {
    $options = @('/NORESTART', ('/LOG="{0}"' -f (Join-Path $evidence "uninstall-configuration-$Choice.log")))
    $process = Start-Process -FilePath (Get-TestUninstaller) -ArgumentList $options -WorkingDirectory $evidence -WindowStyle Normal -PassThru
    try {
        $null = $process.Handle
        $tree = [Collections.Generic.HashSet[int]]::new()
        [void]$tree.Add($process.Id)
        Invoke-UninstallButton $tree @('Yes','是','是(Y)','Yes (Y)')
        if ($Choice -eq 'Cancel') {
            Invoke-UninstallButton $tree @('Cancel','取消')
            if (!$process.WaitForExit(30000) -or $process.ExitCode -eq 0) { throw '取消卸载没有按预期结束。' }
            Get-OwnedInstallation
        } else {
            $labels = if ($Choice -eq 'Delete') { @('Uninstall and delete configuration','卸载并删除配置') }
                      else { @('Uninstall and keep configuration','卸载并保留配置') }
            Invoke-UninstallButton $tree $labels
            Invoke-UninstallButton $tree @('OK','确定')
            if (!$process.WaitForExit(30000) -or $process.ExitCode -ne 0 -or @(Get-Registration).Count) {
                throw "选择 $Choice 后卸载未完成。"
            }
            Wait-UninstallCloneExit
        }
    } finally { Close-SmokeProcess $process }
}

<#
.SYNOPSIS
按阶段保留进度。缺少终态或遇到异常时不能签发通过回执。
.PARAMETER Phase
已核验的操作。
.PARAMETER Outcome
现场检测到的结果。
.OUTPUTS
重新写入本轮隔离目录中的 recovery.json。
#>
function Write-RecoveryStep([string]$Phase, [string]$Outcome) {
    $registered = @(Get-Registration).Count -gt 0
    if ($registered -ne ($Phase -notin 'uninstall','final')) { throw "安装登记状态与阶段不符 $Phase。" }
    $recovery.steps.Add($Phase, $Outcome)
    [IO.File]::WriteAllText((Join-Path $evidence 'recovery.json'), ($recovery | ConvertTo-Json -Depth 6))
}

<#
.SYNOPSIS
在启动前独立读取已安装的三角色和工作区。诊断时仍保留原始检查报告。
.PARAMETER Phase
离线检查的报告名称。
.PARAMETER Target
待读工作区。
.PARAMETER ExpectedExit
预期的检查器退出状态。
.OUTPUTS
检查器的结构化报告。
#>
function Read-InstalledState([string]$Phase, [string]$Target = $workspace, [int]$ExpectedExit = 0) {
    $inspector = Join-Path $app 'workbench-inspect.exe'
    $output = Join-Path $evidence "$Phase.json"
    $options = @('--workspace', ('"{0}"' -f $Target), '--json')
    Invoke-SmokeProcess $inspector $options -ExpectedExit $ExpectedExit -TimeoutMilliseconds 30000 -OutputFile $output
    return Get-Content -Raw -LiteralPath $output -Encoding UTF8 | ConvertFrom-Json
}

<#
.SYNOPSIS
将离线检查器验证过的包与锁中的三角色逐一核对。
.PARAMETER Report
已安装检查器的结果。
.OUTPUTS
无。拒绝错误契约、版本或散列。
#>
function Assert-InstalledPackages($Report) {
    if ($report.installerPackages.Count -ne $defaultRoles.Count) { throw "已安装插件包数量与发布锁不一致。" }
    foreach ($role in $defaultRoles) {
        $pin = @($pins.bundles | Where-Object role -ceq $role)
        $package = @($report.installerPackages | Where-Object role -ceq $role)
        if ($pin.Count -ne 1 -or $package.Count -ne 1 -or -not $package[0].archiveVerified -or
            -not $package[0].contractCompatible -or [IO.Path]::GetFileName($package[0].source) -cne $pin[0].archive -or
            $package[0].version -cne $pin[0].version -or $package[0].sha256 -cne $pin[0].sha256) {
            throw "已安装的 $role 包与发布锁或工作台契约不一致。"
        }
    }
}

function Assert-DefaultModules([hashtable]$Loaded, [string]$Phase) {
    $defaultsPath = Join-Path $app 'system/packages/default-plugins.json'
    $defaults = Get-Content -Raw -Encoding UTF8 -LiteralPath $defaultsPath | ConvertFrom-Json
    $observed = foreach ($role in $defaultRoles) {
        $slot = @($defaults.plugins | Where-Object role -ceq $role)
        if ($slot.Count -ne 1) { throw "默认插件清单缺少唯一的 $role 角色。" }
        $library = $slot[0].library
        if (-not $library -or [IO.Path]::GetFileName($library) -cne $library) { throw "$role DLL 文件名无效。" }
        $directory = Join-Path $app "system/$role"
        $manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $directory 'module.json') | ConvertFrom-Json
        $expected = [IO.Path]::GetFullPath((Join-Path $directory $library))
        if ($manifest.moduleId -cne $slot[0].moduleId -or $manifest.library -cne $library -or
            $Loaded[$library] -ne $expected -or (Get-FileHash -LiteralPath $expected -Algorithm SHA256).Hash -ne $manifest.sha256) {
            throw "$role 实际加载的 DLL 与安装清单不一致。预期 $expected，实际 $($Loaded[$library])"
        }
        [pscustomobject]@{ role=$role; path=$Loaded[$library]; sha256=$manifest.sha256 }
    }
    $observed | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $evidence "modules-$Phase.json") -Encoding UTF8
}

function Read-BrandName {
    $branding = Get-Content -LiteralPath (Join-Path $app 'system/branding/brand.json') -Encoding UTF8 -Raw | ConvertFrom-Json
    return $branding.name
}

<#
.SYNOPSIS
从本轮安装位置启动，确认实际加载路径、角色及干净退出。
.PARAMETER Executable
待启动宿主。
.PARAMETER BrandName
预期主窗口标题前缀。
.PARAMETER ModuleEvidencePhase
模块快照名称。
.PARAMETER ExpectedWorkbench
该阶段配套的宿主摘要，默认使用候选构建。
.OUTPUTS
无。出现挂起、错误版本或异常退出立即终止。
#>
function Start-Workbench([string]$Executable, [string]$BrandName, [string]$ModuleEvidencePhase,
                         [string]$ExpectedWorkbench = $WorkbenchSha256) {
    if ($ExpectedWorkbench -and (Get-RecoveryDigest $Executable) -ine $ExpectedWorkbench) {
        throw "安装后的工作台程序与候选构建不一致：$Executable"
    }
    # 旧版本不识别前台模式参数，当前候选的关窗测试须明确请求完整退出。
    $launchArguments = @('--workspace', ('"{0}"' -f $workspace))
    $messages = Join-Path $app 'system/startup/messages.en.json'
    if ($ModuleEvidencePhase -notin 'baseline', 'rollback' -or ((Test-Path -LiteralPath $messages) -and
        (Select-String -LiteralPath $messages -SimpleMatch '"startup.exitOnClose"' -Quiet))) {
        $launchArguments += '--exit-on-close'
    }
    $process = Start-Process -FilePath $Executable -ArgumentList $launchArguments `
        -WorkingDirectory $evidence -WindowStyle Normal -PassThru
    try {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        do {
            $process.Refresh()
            if ($process.HasExited -or $clock.Elapsed.TotalSeconds -gt 30) { throw '工作台未能显示可响应的主窗口。' }
            if ($process.MainWindowHandle -ne 0 -and $process.MainWindowTitle.StartsWith($BrandName) -and $process.Responding) { break }
            Start-Sleep -Milliseconds 100
        } while ($true)
        if ($ModuleEvidencePhase) {
            # 核验实际加载的 DLL，避免开发环境中的 Qt 或 VC 运行库掩盖安装缺漏。
            $loaded = @{}
            foreach ($module in $process.Modules) { $loaded[$module.ModuleName] = $module.FileName }
            Assert-DefaultModules $loaded $ModuleEvidencePhase
            if ($loaded.ContainsKey('ElaWidgetTools.dll') -or (Test-Path -LiteralPath (Join-Path $app 'ElaWidgetTools.dll'))) {
                throw '桌面组件应由默认桌面插件包交付，发现独立 ElaWidgetTools DLL。'
            }
            foreach ($library in $recoveryRuntimeDlls) {
                $dll = Split-Path -Leaf $library
                if (-not $loaded[$dll] -or -not $loaded[$dll].StartsWith(($app + '\'), [StringComparison]::OrdinalIgnoreCase)) {
                    throw "未从安装目录加载 $dll ($($loaded[$dll]))"
                }
            }
        }
        if (-not $process.HasExited) {
            if (-not $process.CloseMainWindow() -or -not $process.WaitForExit(30000)) {
                throw "工作台未能正常退出，进程 $($process.Id)。"
            }
        }
        if ($process.ExitCode -ne 0) { throw "工作台退出码 $($process.ExitCode)。" }
    } finally { Close-SmokeProcess $process }
}

function Read-Log([string[]]$Options) {
    $previousPath = $env:Path
    try {
        $env:Path = "$app;$previousPath"
        $output = @(& $query --workspace $workspace @Options)
        if ($LASTEXITCODE -ne 0) { throw "归档 CLI 退出码 $LASTEXITCODE。" }
        $output
    } finally { $env:Path = $previousPath }
}

$lock = [Threading.Mutex]::new($false, "Local\Workbench-Installer-Smoke-$appId")
$held = $false
$uninstallNeeded = $false
$environment = @{}
$ownedProfile = $false
try {
    try { $held = $lock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $held = $true }
    if (-not $held -or @(Get-Registration).Count) { throw '已有相同 AppId 的安装或验收正在进行。' }
    if (Test-Path -LiteralPath $profilePath) { throw '已有用户数据，请使用隔离的普通 Windows 账户。' }
    if ((Test-Path -LiteralPath $evidence) -or (Test-Path -LiteralPath $groupDir) -or (Test-Path -LiteralPath $app)) {
        throw '测试目录发生冲突。'
    }
    $null = New-Item -ItemType Directory -Path $evidence
    $null = New-Item -ItemType Directory -Path $workspace
    $null = New-Item -ItemType Directory -Path $profilePath -ErrorAction Stop
    $ownedProfile = $true
    Write-Host "验收工作目录：$evidence"
    foreach ($name in 'Path','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORMTHEME') {
        $environment[$name] = [Environment]::GetEnvironmentVariable($name)
        [Environment]::SetEnvironmentVariable($name, $null)
    }
    $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'windows'
    $uninstallNeeded = $true
    if ($PreviousInstaller) {
        Install-Release $PreviousInstaller 'compatible-baseline' -FirstInstall
        $prior = Get-RecoveryDigest (Join-Path $app 'workbench.exe')
        Start-Workbench (Join-Path $app 'workbench.exe') (Read-BrandName) 'baseline' $prior
        $recovery.data = New-RecoveryWorkspace $workspace
        Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'baseline-packages')
        $recovery.baseline = [ordered]@{
            host = $prior
            system = Get-RecoveryTreeDigest (Join-Path $app 'system')
            workspace = Get-RecoveryTreeDigest $workspace
            profile = Get-RecoveryTreeDigest $profilePath
        }
        $workspaceBackup = Join-Path $evidence 'backup-workspace'
        $profileBackup = Join-Path $evidence 'backup-profile'
        Copy-RecoveryTree $workspace $workspaceBackup $recovery.baseline.workspace
        Copy-RecoveryTree $profilePath $profileBackup $recovery.baseline.profile
        Write-RecoveryStep 'backup' 'verified'
        Install-Release $setup 'managed-upgrade' -ManagedUpdate
        if ((Get-RecoveryTreeDigest $workspace) -cne $recovery.baseline.workspace -or
            (Get-RecoveryTreeDigest $profilePath) -cne $recovery.baseline.profile) { throw '升级更改了用户数据。' }
        Write-RecoveryStep 'upgrade' 'preserved'
    } else {
        Install-Release $setup 'install' -FirstInstall
    }
    $brandName = Read-BrandName
    $shortcut = Get-ChildItem -LiteralPath $groupDir -Filter '*.lnk' -File | Where-Object BaseName -ceq $brandName
    if (-not $shortcut) { throw '缺少开始菜单快捷方式。' }
    # Windows Shell 以 Unicode 返回目标路径，可在任意系统区域设置下验证中文安装目录。
    $shell = New-Object -ComObject Shell.Application
    $link = $shell.Namespace($groupDir).ParseName($shortcut.Name)
    $exe = $link.ExtendedProperty('System.Link.TargetParsingPath')
    if (-not [string]::Equals($exe, (Join-Path $app 'workbench.exe'), [StringComparison]::OrdinalIgnoreCase)) {
        throw "快捷方式目标错误：$exe"
    }
    $state = Read-InstalledState 'installed-packages'
    if ($ReleaseLock) { Assert-InstalledPackages $state }
    $recovery.candidate = [ordered]@{
        host = Get-RecoveryDigest $exe
        system = Get-RecoveryTreeDigest (Join-Path $app 'system')
    }
    Start-Workbench $exe $brandName -ModuleEvidencePhase 'installed'
    if (!$PreviousInstaller) { $recovery.data = New-RecoveryWorkspace $workspace }
    Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'opened')
    Write-RecoveryStep 'candidate' 'opened'
    # 只破坏本轮隔离安装中的已验证归档。检测后由安装器修复，不启动损坏的候选。
    $desktop = @($state.installerPackages | Where-Object role -ceq 'desktop')
    if ($desktop.Count -ne 1 -or !$desktop[0].archiveVerified) { throw '无法确定待验证的桌面归档。' }
    $archive = Join-Path $app "system/packages/$([IO.Path]::GetFileName($desktop[0].source))"
    if ((Get-RecoveryDigest $archive) -ine $desktop[0].sha256) { throw '桌面归档在检查后被改写。' }
    [IO.File]::Move($archive, (Join-Path $evidence 'before-damage.pluginpkg'))
    [IO.File]::WriteAllText($archive, 'incomplete')
    $damaged = Read-InstalledState 'damaged-package' $workspace 1
    $rejected = @($damaged.installerPackages | Where-Object { $_.role -ceq 'desktop' -and $_.archiveVerified -eq $false })
    if ($rejected.Count -ne 1 -or $damaged.diagnostics.subject -cnotcontains 'installerPackage') {
        throw '检查器未拒绝损坏的候选归档。'
    }
    Assert-RecoveryWorkspace $workspace $recovery.data $damaged
    Write-RecoveryStep 'damagedCandidate' 'rejected'
    # 模拟用户手工放进应用目录的文件，用于核验升级和卸载的文件所有权。
    $userFile = Join-Path $app '用户备注.txt'
    Set-Content -LiteralPath $userFile -Value $suffix -Encoding UTF8
    $userHash = (Get-FileHash -LiteralPath $userFile).Hash
    Install-Release $setup 'reinstall'
    if ((Get-RecoveryTreeDigest (Join-Path $app 'system')) -cne $recovery.candidate.system) {
        throw '覆盖安装未完整恢复候选制品。'
    }
    Start-Workbench $exe $brandName -ModuleEvidencePhase 'reinstalled'
    Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'repaired-packages')
    Write-RecoveryStep 'repair' 'restored'
    $runs = @(Read-Log @())
    $expectedRuns = if ($PreviousInstaller) { 3 } else { 2 }
    if ($runs.Count -ne $expectedRuns) { throw "预期保留 $expectedRuns 次独立运行的归档，实际 $($runs.Count) 次。" }
    $runs | Set-Content -LiteralPath (Join-Path $evidence 'runs.tsv') -Encoding UTF8
    foreach ($run in $runs) {
        $runId = ($run -split "`t")[0]
        $sources = @(Read-Log @('--run', $runId, '--sources'))
        $events = @(Read-Log @('--run', $runId, '--source', 'platform'))
        if (-not ($sources -match "^platform`t") -or -not ($events -match 'code=WORKBENCH_CLEANUP_COMPLETE')) {
            throw "日志查询工具无法读回平台来源及关闭事件：$runId"
        }
    }
    $savedWorkspace = Get-RecoveryTreeDigest $workspace
    if ($VerifyConfigurationRemoval) {
        $preferences = Join-Path $profilePath 'preferences/settings.json'
        $llmFixtureProfile = Join-Path $profilePath ('loom-ai/' + ('a' * 64))
        $modelPreferences = Join-Path $llmFixtureProfile 'history/models.ini'
        $historyLocation = Join-Path $llmFixtureProfile 'history-location.ini'
        $sessionProfile = Join-Path $profilePath ('loom-ai-session/' + ('b' * 64))
        $pluginPreferences = @($modelPreferences, $historyLocation,
                               (Join-Path $profilePath 'loom-ai-model.json'), (Join-Path $profilePath 'loom-ai-ui.json'),
                               (Join-Path $profilePath 'loom-ai-session.json'), (Join-Path $sessionProfile 'history-location.ini'))
        foreach ($file in ($pluginPreferences + $preferences)) {
            if (Test-Path -LiteralPath $file) { continue }
            $null = [IO.Directory]::CreateDirectory((Split-Path $file -Parent))
            Set-Content -LiteralPath $file -Value $suffix -Encoding UTF8
        }
    }
    $savedProfile = Get-RecoveryTreeDigest $profilePath
    Uninstall-TestProduct
    $uninstallNeeded = $false
    if ((Get-RecoveryTreeDigest $workspace) -cne $savedWorkspace -or
        (Get-RecoveryTreeDigest $profilePath) -cne $savedProfile) { throw '静默卸载更改了用户数据。' }
    # Inno 从临时副本执行卸载，启动进程退出后仍可能短暂停留着卸载器自身。
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do {
        $remaining = @(Get-ChildItem -LiteralPath $app -Force)
        $clean = $remaining.Count -eq 1 -and $remaining[0].FullName -eq $userFile -and -not (Test-Path -LiteralPath $groupDir)
        if ($clean) { break }
        Start-Sleep -Milliseconds 200
    } while ($clock.Elapsed.TotalSeconds -lt 10)
    if (-not $clean -or (Get-FileHash -LiteralPath $userFile).Hash -ne $userHash) {
        throw '卸载后的文件或快捷方式与预期不符，应只剩用户备注。'
    }
    Assert-RecoveryWorkspace $workspace $recovery.data
    Write-RecoveryStep 'uninstall' 'preserved'
    $uninstallNeeded = $true
    if ($PreviousInstaller) {
        # 候选数据单独保留。先验明备份及整套旧程序，再允许旧程序打开恢复后的工作区。
        $saved = Join-Path $evidence 'candidate-workspace'
        $candidateProfile = Join-Path $evidence 'candidate-profile'
        Move-Item -LiteralPath $workspace -Destination $saved
        Move-Item -LiteralPath $profilePath -Destination $candidateProfile
        Copy-RecoveryTree $profileBackup $profilePath $recovery.baseline.profile
        Install-Release $PreviousInstaller 'rollback-install' -FirstInstall
        if ((Get-RecoveryDigest $exe) -cne $prior -or
            (Get-RecoveryTreeDigest (Join-Path $app 'system')) -cne $recovery.baseline.system) {
            throw '回退后的宿主或配套插件与备份不符。'
        }
        $unsupported = (New-Item -ItemType Directory -Path (Join-Path $evidence 'future-data')).FullName
        [IO.File]::WriteAllText((Join-Path $unsupported 'session.yaml'), '{"formatVersion":999999,"plugins":[]}')
        $recovery.incompatible = Get-RecoveryTreeDigest $unsupported
        $blocked = Read-InstalledState 'incompatible-workspace' $unsupported 1
        if ($blocked.workspace.status -cne 'invalid' -or $blocked.diagnostics.subject -cnotcontains 'workspace' -or
            (Get-RecoveryTreeDigest $unsupported) -cne $recovery.incompatible) { throw '旧版误接受或改写了不可降级的数据。' }
        Write-RecoveryStep 'directDowngrade' 'blocked'
        Copy-RecoveryTree $workspaceBackup $workspace $recovery.baseline.workspace
        Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'restored-packages')
        Start-Workbench $exe (Read-BrandName) 'rollback' $prior
        Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'restored-workspace')
        Assert-RecoveryWorkspace $saved $recovery.data
        Write-RecoveryStep 'rollback' 'reopened'
    } else {
        Install-Release $setup 'configuration-uninstall-install' -FirstInstall
        if ((Get-RecoveryTreeDigest (Join-Path $app 'system')) -cne $recovery.candidate.system) {
            throw '卸载后重装的角色与候选不一致。'
        }
        Start-Workbench $exe $brandName -ModuleEvidencePhase 'restored'
        Assert-RecoveryWorkspace $workspace $recovery.data (Read-InstalledState 'restored-workspace')
        Write-RecoveryStep 'cleanReinstall' 'reopened'
    }
    if ($VerifyConfigurationRemoval) {
        if ($PreviousInstaller) {
            # 合并调用时只由候选卸载器执行配置选择，保留已经重开的旧版现场。
            Uninstall-TestProduct 'rollback-uninstall'
            Move-Item -LiteralPath $workspace -Destination (Join-Path $evidence 'rollback-workspace')
            Move-Item -LiteralPath $profilePath -Destination (Join-Path $evidence 'rollback-profile')
            Copy-RecoveryTree $saved $workspace $savedWorkspace
            Copy-RecoveryTree $candidateProfile $profilePath $savedProfile
            Install-Release $setup 'configuration-uninstall-install' -FirstInstall
        }
        $platformHashes = @(Get-FileHash -LiteralPath @($preferences, $sessionFile))
        $pluginHashes = @(Get-FileHash -LiteralPath $pluginPreferences)
        $catalog = Join-Path $profilePath 'extensions/extensions.json'
        $configurationHashes = $platformHashes + $pluginHashes
        if (Test-Path -LiteralPath $catalog) {
            $configurationHashes += Get-FileHash -LiteralPath $catalog
        }
        Enable-UninstallAutomation
        $externalConfig = Join-Path $evidence 'unregistered/session.yaml'
        $null = [IO.Directory]::CreateDirectory((Split-Path $externalConfig -Parent))
        $null = [IO.Directory]::CreateDirectory((Join-Path $sessionProfile 'history'))
        $preserved = @((Join-Path $profilePath 'preferences/user-note.txt'), (Join-Path $llmFixtureProfile 'history/history.sqlite3'),
                       (Join-Path $sessionProfile 'history/history.sqlite3'), (Join-Path $profilePath 'loom-ai-session/history-locations.json'),
                       (Join-Path $workspace 'user-export.md'), $externalConfig)
        foreach ($file in $preserved) { Set-Content -LiteralPath $file -Value $suffix -Encoding UTF8 }
        $preservedHashes = @(Get-FileHash -LiteralPath ($preserved + (Join-Path $workspace 'recovery.draft'))) + $pluginHashes
        Invoke-InteractiveUninstall 'Cancel'
        foreach ($file in $configurationHashes) {
            if ((Get-FileHash -LiteralPath $file.Path).Hash -ne $file.Hash) { throw "取消卸载更改了配置：$($file.Path)" }
        }
        Invoke-InteractiveUninstall 'Keep'
        $uninstallNeeded = $false
        foreach ($file in $configurationHashes) {
            if ((Get-FileHash -LiteralPath $file.Path).Hash -ne $file.Hash) { throw "保留配置选项更改了配置：$($file.Path)" }
        }
        $uninstallNeeded = $true
        Install-Release $setup 'configuration-delete-install' -FirstInstall
        Invoke-InteractiveUninstall 'Delete'
        $uninstallNeeded = $false
        foreach ($file in $platformHashes) {
            if (Test-Path -LiteralPath $file.Path) { throw "明确删除配置后仍存在：$($file.Path)" }
        }
        if (Test-Path -LiteralPath $catalog) {
            $reset = Get-Content -Raw -LiteralPath $catalog -Encoding UTF8 | ConvertFrom-Json
            if ($reset.formatVersion -ne 1 -or @($reset.extensions).Count -or
                @($reset.releases.PSObject.Properties).Count -or $reset.PSObject.Properties['selectedLanguage']) {
                throw '删除配置后仍有扩展安装记录、发布历史或语言选择。'
            }
        }
        foreach ($file in $preservedHashes) {
            if ((Get-FileHash -LiteralPath $file.Path).Hash -ne $file.Hash) { throw "删除配置更改了其他文件：$($file.Path)" }
        }
    } else {
        Uninstall-TestProduct 'restored-uninstall'
        $uninstallNeeded = $false
        Assert-RecoveryWorkspace $workspace $recovery.data
    }
    if ((Get-RecoveryDigest $userFile) -ine $userHash -or @(Get-Registration).Count) {
        throw '最终卸载破坏了用户文件或遗留注册记录。'
    }
    if ($DefaultInstallLocation) {
        Move-Item -LiteralPath $userFile -Destination (Join-Path $evidence '保留的用户备注.txt')
        [IO.Directory]::Delete($app)
    }
    Write-RecoveryStep 'final' 'uninstalled'
    $null = Get-VerifiedRecoveryDigest (Join-Path $evidence 'recovery.json') $InstallerSha256 $PreviousInstallerSha256
    Write-Output "通过安装、修复、回退或重装、日志查询和卸载验证。记录：$evidence"
} finally {
    try {
        # 只对随机目录中、注册表确认属于本次调用的安装执行失败清理。
        if ($uninstallNeeded -and @(Get-Registration | Where-Object Location -eq $app).Count) { Uninstall-TestProduct }
    } catch {
        Write-Warning "失败后的卸载清理未完成，详见 $evidence。$($_.Exception.Message)" -WarningAction Continue
    } finally {
        try {
            # Move only the profile created by this run, so the next smoke starts clean.
            if ($ownedProfile) {
                $source = (Get-Item -LiteralPath $profilePath -Force).FullName
                $destination = [IO.Path]::GetFullPath((Join-Path $evidence (Split-Path $source -Leaf)))
                if ((Split-Path $source -Parent) -ne $localData -or (Split-Path $source -Leaf) -ne $distribution.dataDirectory -or
                    (Split-Path $destination -Parent) -ne [IO.Path]::GetFullPath($evidence) -or
                    ((Get-Item -LiteralPath $source -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                    throw '测试用户数据目录不属于本次验收。'
                }
                Move-Item -LiteralPath $source -Destination $destination -ErrorAction Stop
            }
        } finally {
            foreach ($name in $environment.Keys) { [Environment]::SetEnvironmentVariable($name, $environment[$name]) }
            if ($held) { $lock.ReleaseMutex() }
            $lock.Dispose()
        }
    }
}
