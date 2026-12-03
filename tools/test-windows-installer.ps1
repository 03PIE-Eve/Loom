<#
.SYNOPSIS
在交互式 Windows x64 桌面验证当前用户安装、覆盖安装、运行日志和卸载。
.DESCRIPTION
从普通 PowerShell 运行。已安装相同 AppId 时终止，避免覆盖已有安装。
验证在临时目录下创建独立安装和工作区；输出目录保留安装日志和工作区以便复查。
.PARAMETER Installer
待验证的 Windows 工作台安装程序。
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
#>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Installer,
      [Parameter(Mandatory)][string]$LogQuery,
      [string]$PreviousInstaller,
      [switch]$DefaultInstallLocation,
      [string]$ReleaseLock,
      [ValidatePattern('\A[0-9a-fA-F]{64}\z')][string]$WorkbenchSha256,
      [string]$EvidenceDirectory)

$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw '请使用 64 位 PowerShell 运行桌面验收。' }
$principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
if ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw '请在普通权限的 PowerShell 中验证当前用户安装。'
}
$setup = (Get-Item -LiteralPath $Installer).FullName
$query = (Get-Item -LiteralPath $LogQuery).FullName
if ($PreviousInstaller) { $PreviousInstaller = (Get-Item -LiteralPath $PreviousInstaller).FullName }
$defaultRoles = 'runtime-logs', 'workspace-extensions', 'desktop'
if ($ReleaseLock) {
    $pins = Get-Content -LiteralPath $ReleaseLock -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($pins.formatVersion -ne 2 -or $pins.bundles.Count -ne $defaultRoles.Count) {
        throw '候选验收需要包含三个默认角色的 v2 发布锁。'
    }
}
$distribution = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../packaging/distribution.json') -Encoding UTF8 -Raw | ConvertFrom-Json
$appId = [guid]::ParseExact($distribution.windowsAppId, 'D').ToString('B')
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

function Install-Release([string]$Exe, [string]$Phase, [switch]$FirstInstall, [switch]$ManagedUpdate, [int]$ExpectedExit = 0) {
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

function Uninstall-TestProduct {
    Get-OwnedInstallation
    $uninstaller = @(Get-ChildItem -LiteralPath $app -Filter 'unins*.exe' -File)
    if ($uninstaller.Count -ne 1) { throw '测试安装目录中缺少唯一的卸载器。' }
    Invoke-SmokeProcess $uninstaller[0].FullName @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
        ('/LOG="{0}"' -f (Join-Path $evidence 'uninstall.log')))
    if (@(Get-Registration).Count) { throw '卸载后仍有注册记录。' }
}

function Assert-InstalledPackages {
    $inspector = Join-Path $app 'workbench-inspect.exe'
    $output = Join-Path $evidence 'installed-packages.json'
    $options = @('--workspace', ('"{0}"' -f $workspace), '--json')
    Invoke-SmokeProcess $inspector $options -TimeoutMilliseconds 30000 -OutputFile $output
    $report = Get-Content -Raw -LiteralPath $output -Encoding UTF8 | ConvertFrom-Json
    if ($report.installerPackages.Count -ne $defaultRoles.Count) { throw "已安装插件包数量与发布锁不一致。详见 $output" }
    foreach ($role in $defaultRoles) {
        $pin = @($pins.bundles | Where-Object role -ceq $role)
        $package = @($report.installerPackages | Where-Object role -ceq $role)
        if ($pin.Count -ne 1 -or $package.Count -ne 1 -or -not $package[0].archiveVerified -or
            -not $package[0].contractCompatible -or [IO.Path]::GetFileName($package[0].source) -cne $pin[0].archive -or
            $package[0].version -cne $pin[0].version -or $package[0].sha256 -cne $pin[0].sha256) {
            throw "已安装的 $role 包与发布锁或工作台契约不一致。详见 $output"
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

function Start-Workbench([string]$Executable, [string]$BrandName, [string]$ModuleEvidencePhase) {
    if ($ModuleEvidencePhase -and $WorkbenchSha256 -and
        (Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash -ine $WorkbenchSha256) {
        throw "安装后的工作台程序与候选构建不一致：$Executable"
    }
    $process = Start-Process -FilePath $Executable -ArgumentList @('--workspace', ('"{0}"' -f $workspace)) `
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
            foreach ($dll in 'plugin_runtime_core.dll','plugin_runtime_qt.dll','plugin_runtime_ui.dll',
                    'Qt5Core.dll','Qt5Gui.dll','Qt5Widgets.dll','qwindows.dll','msvcp140.dll','vcruntime140.dll') {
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
        Start-Workbench (Join-Path $app 'workbench.exe') (Read-BrandName)
        $baseline = @(Get-ChildItem -LiteralPath $workspace -Recurse -Force -File | Get-FileHash)
        Install-Release $setup 'managed-upgrade' -ManagedUpdate
        foreach ($file in $baseline) {
            if ((Get-FileHash -LiteralPath $file.Path).Hash -ne $file.Hash) { throw "升级更改了工作区文件 $($file.Path)" }
        }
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
    if ($ReleaseLock) { Assert-InstalledPackages }
    Start-Workbench $exe $brandName -ModuleEvidencePhase 'installed'
    $configuration = Get-Content -LiteralPath $sessionFile -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($configuration.formatVersion -ne 1 -or $configuration.plugins.Count -ne 0) { throw '首次启动未生成空工作区。' }
    $firstHash = (Get-FileHash -LiteralPath $sessionFile).Hash
    # 模拟用户手工放进应用目录的文件，用于核验升级和卸载的文件所有权。
    $userFile = Join-Path $app '用户备注.txt'
    Set-Content -LiteralPath $userFile -Value $suffix -Encoding UTF8
    $userHash = (Get-FileHash -LiteralPath $userFile).Hash
    Install-Release $setup 'reinstall'
    Start-Workbench $exe $brandName -ModuleEvidencePhase 'reinstalled'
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
    $hashes = @(Get-ChildItem -LiteralPath $workspace -Recurse -File | Get-FileHash)
    Uninstall-TestProduct
    $uninstallNeeded = $false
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
    if ((Get-FileHash -LiteralPath $sessionFile).Hash -ne $firstHash) { throw '覆盖安装后工作区配置发生变化。' }
    foreach ($file in @($hashes)) {
        if ((Get-FileHash -LiteralPath $file.Path).Hash -ne $file.Hash) { throw "卸载更改了工作区文件：$($file.Path)" }
    }
    if ($DefaultInstallLocation) {
        Move-Item -LiteralPath $userFile -Destination (Join-Path $evidence '保留的用户备注.txt')
        [IO.Directory]::Delete($app)
    }
    Write-Output "通过安装、覆盖、$expectedRuns 次本机桌面启动、日志查询和卸载验证。记录：$evidence"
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
