#Requires -Version 7

<#
.SYNOPSIS
默认只核对指定发行标签的安装副本与验收凭据。显式选定演练、强化或正式采集才构建并启动探针。
.PARAMETER Tag
已核实的工作台正式发行标签，如 v2.2.9。须与本地标签提交、源码版本及验收报告一致。
.PARAMETER Runtime
本机隔离安装根目录，须含 workbench.exe 和完整 system 目录。
.PARAMETER Installer
与候选报告对应的正式安装器。脚本只读，不执行安装或卸载。
.PARAMETER Verification
候选 verification.json。其同级 fresh-install/evidence/recovery.json 绑定安装后的宿主与系统目录。
.PARAMETER Output
安装目录以外的新目录。保存 summary.json、构建日志、原始 evidence 和主线复核报告。
.PARAMETER Rehearse
只执行三轮冒烟，核对发行版探针、采集和主线复核流程。
.PARAMETER Stress
预热 1 小时后执行 4 小时资源趋势复验，正式计量为零。
.PARAMETER Collect
在隔离实机用普通测试账号预热 1 小时、连续计量 24 小时。不可与 Rehearse 共用。
.OUTPUTS
本轮结果目录。失败以非零退出并保留失败阶段和已生成的记录。
#>
[CmdletBinding(DefaultParameterSetName='Preflight', PositionalBinding=$false)]
param(
    [Parameter(Mandatory)][ValidateLength(6, 65)][string]$Tag,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][string]$Verification,
    [Parameter(Mandatory)][string]$Output,
    [Parameter(ParameterSetName='Rehearse')][switch]$Rehearse,
    [Parameter(ParameterSetName='Stress')][switch]$Stress,
    [Parameter(ParameterSetName='Collect')][switch]$Collect
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. "$PSScriptRoot/platform-release-verification.ps1"
. "$PSScriptRoot/installer-recovery.ps1"
. "$PSScriptRoot/private-upgrade-installer.ps1"

$runtimePath = (Resolve-Path -LiteralPath $Runtime).Path
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$separator = [IO.Path]::DirectorySeparatorChar
if ((Test-Path -LiteralPath $destination) -or
    $destination.StartsWith($runtimePath.TrimEnd($separator) + $separator, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use a new output directory outside the installation.'
}
$null = New-Item -ItemType Directory -Path $destination
$summaryPath = Join-Path $destination 'summary.json'
$mode = if ($Collect) { 'formal' } elseif ($Stress) { 'stress' } elseif ($Rehearse) { 'smoke' } else { 'preflight' }
$summary = [ordered]@{
    mode = $mode; stage = 'preflight'; status = 'running'; startedUtc = [DateTimeOffset]::UtcNow
    tag = $Tag; contract = '9'; powershell = $PSVersionTable.PSVersion.ToString()
}
try {
    # 只用显式选定的发行标签解析受验提交，报告中的字符串不能选择要执行的源码。
    if ($Tag -cnotmatch "\Av$platformVersionPattern\z") { throw 'Expected a stable workbench release tag.' }
    $summary.commit = Invoke-ReleaseCommand git @('-C', $root, 'rev-parse', '--verify', "refs/tags/$($summary.tag)^{commit}")
    $source = Invoke-ReleaseCommand git @('-C', $root, 'show', "$($summary.commit):CMakeLists.txt")
    $version = @($source | Select-String -CaseSensitive '^project\(PluginRuntime VERSION ([0-9.]+) ')
    $contract = @($source | Select-String -CaseSensitive '^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([0-9]+)\)$')
    if ($version.Count -ne 1 -or $version[0].Matches[0].Groups[1].Value -cne $Tag.Substring(1) -or
        $contract.Count -ne 1 -or $contract[0].Matches[0].Groups[1].Value -cne $summary.contract) {
        throw 'Release source version or contract mismatch.'
    }
    $summary.reviewer = Get-RecoveryDigest "$PSScriptRoot/runtime_soak.py"
    $summary.python = Invoke-ReleaseCommand python @('--version')
    $defaults = ((Invoke-ReleaseCommand git @('-C', $root, 'show',
        "$($summary.commit):app/plugin_workbench/bundles/default-plugins.json")) -join [Environment]::NewLine |
        ConvertFrom-Json).plugins
    $files = [ordered]@{ installer = Get-RecoveryDigest $Installer; verification = Get-RecoveryDigest $Verification }
    $null = Assert-PlatformReleaseVerification $Verification $summary.tag $summary.commit $summary.contract `
        (Get-Item -LiteralPath $Installer).Length $files.installer $defaults
    $report = Get-Content -Raw -LiteralPath $Verification | ConvertFrom-Json
    $recovery = Join-Path (Split-Path -Parent (Resolve-Path -LiteralPath $Verification).Path) 'fresh-install/evidence/recovery.json'
    $summary.recovery = Get-VerifiedRecoveryDigest $recovery $files.installer
    if ($summary.recovery -cne $report.recovery.fresh) { throw 'Fresh installation receipt mismatch.' }
    $candidate = (Get-Content -Raw -LiteralPath $recovery | ConvertFrom-Json).candidate
    $files.workbench = Get-RecoveryDigest "$runtimePath/workbench.exe"
    $summary.system = Get-RecoveryTreeDigest "$runtimePath/system"
    if ($files.workbench -cne $candidate.host -or $summary.system -cne $candidate.system) {
        throw 'Installed workbench or system tree differs from the verified candidate.'
    }
    foreach ($item in $defaults) {
        $files[$item.role] = Get-RecoveryDigest "$runtimePath/system/packages/$($item.archive)"
        $files[$item.moduleId] = Get-RecoveryDigest "$runtimePath/system/$($item.role)/$($item.library)"
    }
    foreach ($pin in $report.pluginLock.bundles) {
        if ($files[$pin.role] -cne $pin.sha256) { throw "Role archive mismatch: $($pin.role)" }
    }
    $null = Invoke-ReleaseCommand python @("$PSScriptRoot/runtime_soak.py", $runtimePath, '--check-roles')
    # 独立记录安装目录的运行库，避免开发终端从 PATH 补入缺失的依赖。
    $summary.libraries = [ordered]@{}
    foreach ($library in $recoveryRuntimeDlls) {
        $path = Join-Path $runtimePath $library
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing installed library: $library" }
        $summary.libraries[$library] = Get-RecoveryDigest $path
    }
    $summary.files = $files
    if ($mode -ne 'preflight') {
        $summary.stage = 'build'
        if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64' -or
            ![Environment]::Is64BitProcess -or ![Environment]::UserInteractive -or (Get-Process -Id $PID).SessionId -eq 0) {
            throw 'An interactive Windows x64 desktop is required.'
        }
        if ($Collect -and ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
            [Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Use a standard test account for collection.' }
        $summary.compiler = (Get-Item -LiteralPath (Get-Command cl.exe -CommandType Application | Select-Object -First 1).Source).VersionInfo.FileVersion
        $summary.qt = Invoke-ReleaseCommand "$env:PLUGIN_RUNTIME_QT5152_ROOT/bin/qmake.exe" @('-query', 'QT_VERSION')
        $summary.cmake = (Invoke-ReleaseCommand cmake @('--version'))[0]
        $summary.ninja = Invoke-ReleaseCommand ninja @('--version')
        if ($summary.compiler -cne '19.44.35222.0' -or $summary.qt -cne '5.15.2') { throw 'Unexpected release toolchain.' }

        # 以发行提交构建全新探针，并在同一工作树中调用原采集器。主线只负责前后复核。
        $checkout = Join-Path ([IO.Path]::GetTempPath()) ('loom-' + [guid]::NewGuid().ToString('N'))
        $build = Join-Path $checkout 'build/ela-msvc-release'
        $log = Join-Path $destination 'build.log'
        Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'add', '--detach', $checkout, $summary.commit) | Out-File -LiteralPath $log
        try {
            Invoke-ReleaseCommand cmake @('--preset', 'ela-msvc-release', '-S', $checkout) | Out-File -Append -LiteralPath $log
            Invoke-ReleaseCommand cmake @('--build', $build, '--target', 'plugin_runtime_soak_probe') | Out-File -Append -LiteralPath $log
            if (Invoke-ReleaseCommand git @('-C', $checkout, 'status', '--porcelain')) { throw 'Release checkout changed.' }
            $probe = Join-Path $build 'bin/plugin_runtime_soak_probe.exe'
            $files.probe = Get-RecoveryDigest $probe
            $summary.stage = 'capture'
            $summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $summaryPath
            $evidence = Join-Path $destination 'evidence'
            $options = @{ Runtime = $runtimePath; Probe = $probe; Output = $evidence }
            $review = @("$PSScriptRoot/runtime_soak.py", $evidence, '--report', "$destination/review.json")
            if ($Collect) {
                $options.Collect = $true
                $options.Installer = $Installer
                $options.Verification = $Verification
            } elseif ($Stress) {
                $options.Stress = $true
                $review += '--stress'
            } else {
                $options.Smoke = $true
                $review += '--smoke'
            }
            # 采集器完成退出确认后会自行复核。保留其失败，并用当前工具生成完整诊断。
            $collectorError = $null
            try {
                & "$checkout/tools/start-runtime-soak.ps1" @options | Out-File -LiteralPath "$destination/collector.log"
            } catch {
                if (!(Test-Path -LiteralPath "$evidence/exit.json" -PathType Leaf)) { throw }
                $collectorError = $_
            }
            $summary.stage = 'review'
            $run = Get-Content -Raw -LiteralPath "$evidence/run.json" | ConvertFrom-Json -AsHashtable
            foreach ($key in $run.files.Keys) {
                if ($run.files[$key] -cne $files[$key]) { throw "Captured file changed since preflight: $key" }
            }
            foreach ($library in $recoveryRuntimeDlls) {
                if ((Get-RecoveryDigest "$evidence/runtime/$library") -cne $summary.libraries[$library]) {
                    throw "Installed library changed during the run: $library"
                }
            }
            if ((Get-RecoveryTreeDigest "$evidence/runtime/system") -cne $summary.system -or
                (Get-RecoveryDigest "$PSScriptRoot/runtime_soak.py") -cne $summary.reviewer) { throw 'System or reviewer changed.' }
            $null = Invoke-ReleaseCommand python $review
            if ($collectorError) { throw $collectorError }
        } finally {
            Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'remove', $checkout) | Out-Host
        }
    }
    $summary.status = 'passed'
    Write-Output $destination
} catch {
    $summary.error = $_.Exception.Message
    throw
} finally {
    if ($summary.status -ne 'passed') { $summary.status = 'failed' }
    $summary.finishedUtc = [DateTimeOffset]::UtcNow
    $summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $summaryPath
}
