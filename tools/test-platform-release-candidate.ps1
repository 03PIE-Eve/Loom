<#
.SYNOPSIS
在隔离目录构建并验证当前提交的 Windows 安装候选。
.PARAMETER ReleaseLock
已锁定预装包版本和摘要的 JSON 文件。
.PARAMETER LogQuery
匹配日志插件的查询工具路径。
.PARAMETER PreviousInstaller
已有正式版时必须提供通过摘要校验的基线安装器。
.PARAMETER SmokeCredential
可选的隔离桌面测试账号。
.PARAMETER VerifyConfigurationRemoval
在安装器测试中验证显式清理配置的边界。
.OUTPUTS
通过全部检查后输出验证报告路径。
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ReleaseLock,
    [Parameter(Mandatory)][string]$LogQuery,
    [string]$PreviousInstaller,
    [pscredential]$SmokeCredential,
    [switch]$VerifyConfigurationRemoval
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'platform-release-verification.ps1')
. (Join-Path $PSScriptRoot 'invoke-platform-installer-smoke.ps1')
. (Join-Path $PSScriptRoot 'installer-recovery.ps1')
Assert-PlatformReleaseSourceConfigured

. (Join-Path $PSScriptRoot 'private-upgrade-installer.ps1')

<#
.SYNOPSIS
确认候选验证前后使用同一份干净源码。
.PARAMETER ExpectedCommit
候选提交的完整哈希。
.OUTPUTS
无。提交变化或存在未提交改动时抛出异常。
#>
function Assert-ReleaseCheckout([string]$ExpectedCommit) {
    $current = git -C $root rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $current -cne $ExpectedCommit) { throw 'The release checkout changed.' }
    $changes = @(git -C $root status --porcelain --untracked-files=normal)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'Use a clean, committed checkout for release verification.' }
}

$commit = git -C $root rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Could not read the release commit.' }
Assert-ReleaseCheckout $commit
$source = Get-Content -LiteralPath (Join-Path $root 'CMakeLists.txt') -Raw -Encoding UTF8
$version = [regex]::Match($source, '(?m)^project\(PluginRuntime VERSION ([0-9]+\.[0-9]+\.[0-9]+)(?=[ )])').Groups[1].Value
$contract = [regex]::Match($source, '(?m)^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([1-9][0-9]*)\)\r?$').Groups[1].Value
if (!$version -or !$contract) { throw 'Could not read the PluginRuntime version and Workbench bundle contract.' }
$tag = "v$version"
$headers = @{ Accept = 'application/vnd.github+json' }
$token = if ($env:GH_TOKEN) { $env:GH_TOKEN } else { $env:GITHUB_TOKEN }
if ($token) { $headers.Authorization = "Bearer $token" }
$official = Get-PlatformBaseline {
    param($endpoint)
    $result = Invoke-RestMethod -Uri "https://api.github.com/repos/$platformRepository$endpoint" -Headers $headers -TimeoutSec 45 -MaximumRedirection 0
    if ($endpoint -match '[?]per_page=' -and $result -isnot [array]) { throw "Invalid GitHub release list: $endpoint" }
    return $result
}
Assert-PlatformReleaseBaseline $official $official $tag
$previous = $null
if ($official) {
    if (!$PreviousInstaller) { throw "Provide the official $($official.tag) installer for managed upgrade verification." }
    $previous = Get-Item -LiteralPath $PreviousInstaller
    if ($previous.Length -ne $official.size -or
        (Get-FileHash -LiteralPath $previous.FullName -Algorithm SHA256).Hash -ine $official.sha256) {
        throw "The installer does not match the official $($official.tag) baseline."
    }
} elseif ($PreviousInstaller) {
    throw 'The first installation requires an account without a previous installer.'
}
$query = Get-Item -LiteralPath $LogQuery
$querySha256 = (Get-FileHash -LiteralPath $query.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
$lock = Get-Item -LiteralPath $ReleaseLock
$assets = $lock.DirectoryName

$run = Join-Path $root "build/release-candidate-$version-$([guid]::NewGuid().ToString('N').Substring(0, 12))"
$build = Join-Path $run 'build'
$runtime = Join-Path $run 'runtime'
$testXml = Join-Path $run 'ctest.xml'
$lockSnapshot = Join-Path $run 'release-lock.json'
$null = New-Item -ItemType Directory -Path $run
Copy-Item -LiteralPath $lock.FullName -Destination $lockSnapshot
$pluginLock = Get-Content -LiteralPath $lockSnapshot -Raw -Encoding UTF8 | ConvertFrom-Json
Write-Host "Release candidate evidence: $run"

<#
.SYNOPSIS
仅在首次发行时构建本地后继版本，演练安装器升级。
.PARAMETER Parameters
当前安装器的冒烟测试参数。
.OUTPUTS
升级测试结果保存在隔离的证据目录中。
#>
function Invoke-FirstUpgradeRehearsal([hashtable]$Parameters) {
    $variant = New-PrivateUpgradeInstaller $root $run $commit $version
    $rehearsal = $Parameters.Clone()
    $rehearsal.PreviousInstaller = $Parameters.Installer
    $rehearsal.PreviousInstallerSha256 = $Parameters.InstallerSha256
    $rehearsal.Installer = $variant.Installer
    $rehearsal.InstallerSha256 = $variant.InstallerSha256
    $rehearsal.WorkbenchSha256 = $variant.WorkbenchSha256
    Invoke-CandidateSmoke $rehearsal $run 'rehearsal-evidence' $SmokeCredential
}

$savedAssets = $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS
$savedLock = $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK
$savedPath = $env:Path
try {
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = $assets
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = $lockSnapshot
    $configure = @('--preset', 'ela-installer-msvc-release', '-S', $root, '-B', $build,
        '-DBUILD_TESTING=ON', "-DPLUGIN_RUNTIME_TEST_PLUGIN_ASSETS=$runtime")
    if ($env:PLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX) {
        $configure += "-DPLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX=$env:PLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX"
    }
    $null = New-Item -ItemType Directory -Path $build
    $priorSource = Join-Path $build 'workbench-222.cpp'
    Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/03PIE-Eve/Loom/v2.2.2/app/plugin_workbench/workbench.cpp' -OutFile $priorSource -MaximumRetryCount 2
    if ((Get-FileHash -LiteralPath $priorSource).Hash -ine 'd9d6ac86fab62ed08d9a4e6332f36b034c99dbfd2dbcd5831dc1ef69fbac254f') { throw 'Old host source mismatch' }
    Invoke-ReleaseCommand cmake $configure
    Invoke-ReleaseCommand cmake @('--build', $build, '--target',
        'plugin_runtime_windows_installer', 'plugin_runtime_lifecycle_model_tests', 'plugin_runtime_platform_bundle_probe', 'plugin_runtime_platform_handoff_tests',
        'plugin_runtime_host_continuity_tests', 'plugin_runtime_host_lifecycle_tests',
        'plugin_runtime_package_companion_tests', 'plugin_runtime_mk_lifecycle', 'plugin_runtime_install_journal_tests',
        'plugin_runtime_desktop_selection_restart_tests', 'plugin_runtime_config_store_qt_tests',
        'plugin_runtime_desktop_extension_tests', 'plugin_runtime_host_workspace_tests',
        'workbench_uninstall_data_tests', 'plugin_runtime_platform_product_plugins_tests', 'plugin_runtime_linked_probe', 'plugin_runtime_previous_probe')
    Invoke-ReleaseCommand cmake @('--install', $build, '--config', 'Release', '--component', 'PluginRuntimeRuntime', '--prefix', $runtime)
    Invoke-ReleaseCommand cmake @("-DBUNDLE_INPUT=$assets", "-DBUNDLE_DESTINATION=$runtime",
        "-DBUNDLE_LOCK=$lockSnapshot", "-DBUNDLE_WORKBENCH_CONTRACT=$contract",
        '-P', (Join-Path $root 'cmake/StageDefaultPlugins.cmake'))

    $inputsDir = (New-Item -ItemType Directory -Path (Join-Path $run 'packages')).FullName
    $inputsMap = @{
        UI = @('0.14.2','4c832af9e1d107742c953659659f07ad727f4a3aa89288955bb036604b931e36')
        Session = @('0.14.0','0ff258b796d7d70771a59c3abaf6b5676139294ef9e9754e58ad9f39f4d7914b')
        Compaction = @('0.6.0','ed3f0471e13719f806078193f5ad922e2e63cda52a971aa6c30c38c3384cb2b8')
        LLM = @('1.6.0','aa4f6d583aad523fab9383eb3b8708261f6c4f9218f82b7c2a99c670ff6caeb7')
    }
    foreach ($key in $inputsMap.Keys) {
        $archive = "loom_ai_$($key.ToLowerInvariant()).pluginpkg"
        $url = "https://github.com/03PIE-Eve/Loom-AI-$key/releases/download/v$($inputsMap[$key][0])/$archive"
        $file = Join-Path $inputsDir $archive
        Invoke-WebRequest -Uri $url -OutFile $file -MaximumRetryCount 2
        if ((Get-FileHash -LiteralPath $file).Hash -ine $inputsMap[$key][1]) { throw "Mismatched $key archive" }
    }
    $probe = Join-Path $runtime 'plugin_runtime_linked_probe.exe'
    Copy-Item -LiteralPath (Join-Path $build 'bin/plugin_runtime_linked_probe.exe') -Destination $probe
    $prior = Join-Path $runtime 'plugin_runtime_previous_probe.exe'
    Copy-Item -LiteralPath (Join-Path $build 'bin/plugin_runtime_previous_probe.exe') -Destination $prior
    $archive = Join-Path $inputsDir 'new-desktop.pluginpkg'
    Invoke-WebRequest -Uri 'https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.3/plugin_runtime_desktop.pluginpkg' -OutFile $archive -MaximumRetryCount 2
    if ((Get-FileHash -LiteralPath $archive).Hash -ine 'd73b2f18cf80ecda5d341c60b12cf80e4af91a46652dfb4cb4113cf34ce966af') { throw 'Desktop mismatch' }
    $oldUI = (New-Item -ItemType Directory -Path (Join-Path $run 'legacy')).FullName
    Copy-Item -Path (Join-Path $inputsDir '*.pluginpkg') -Destination $oldUI
    $archive = Join-Path $oldUI 'loom_ai_ui.pluginpkg'
    Invoke-WebRequest -Uri 'https://github.com/03PIE-Eve/Loom-AI-UI/releases/download/v0.14.1/loom_ai_ui.pluginpkg' -OutFile $archive -MaximumRetryCount 2
    if ((Get-FileHash -LiteralPath $archive).Hash -ine '87e29268200c3a23854093d77ed71bc06302bb976f9e30d39b1dfbf0aba6474d') { throw 'Previous UI mismatch' }
    $scenarios = @('clean,control,affected,continued,continued','clean,upgrade,continued','pair,affected,continued','pair,upgrade,continued')
    $errorsSeen = 0
    $oldToken = $env:GH_TOKEN
    try {
        $env:GH_TOKEN = ''
        foreach ($scenario in $scenarios) {
            $profile = "Linked-$([guid]::NewGuid().ToString('N'))"
            foreach ($op in $scenario.Split(',')) {
                Write-Host "LINKED TEST $scenario step=$op"
                $env:QT_LOGGING_RULES = 'qt.qpa.gl=true'
                $program = if ($op -in @('clean','pair','control','affected')) { $prior } else { $probe }
                $packages = if ($scenario.StartsWith('pair,')) { $oldUI } else { $inputsDir }
                & $program $packages $profile $op
                $exitStatus = $LASTEXITCODE
                $env:QT_LOGGING_RULES = ''
                if ($exitStatus -ne 0) {
                    Write-Host "LINKED EXIT $exitStatus"
                    ++$errorsSeen
                    break
                }
            }
        }
    } finally { $env:GH_TOKEN = $oldToken }
    Remove-Item -LiteralPath $probe,$prior
    if ($errorsSeen) { throw "Failed $errorsSeen installation cases." }

    $pattern = '^(' + (($platformReleaseRequiredTests | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')$'
    $env:Path = "$(Join-Path $env:PLUGIN_RUNTIME_QT5152_ROOT 'bin');$savedPath"
    Invoke-ReleaseCommand python @((Join-Path $root 'tools/check_lifecycle_model.py'),
        (Join-Path $build 'bin/plugin_runtime_lifecycle_model_tests.exe'), '--profile', 'candidate',
        '--output', (Join-Path $run 'lifecycle'))
    Invoke-ReleaseCommand ctest @('--test-dir', $build, '-R', $pattern, '--no-tests=error',
        '--output-on-failure', '--output-junit', $testXml)
    $tests = @(Get-PlatformRequiredTestResults $testXml)

    $dist = Join-Path $build 'dist'
    $manifestPath = Join-Path $dist 'platform-release.json'
    $manifest = Get-Content -LiteralPath $manifestPath -Encoding UTF8 -Raw | ConvertFrom-Json
    Assert-PlatformManifest $manifest $tag
    $built = @(Get-ChildItem -LiteralPath $dist -File | Where-Object { $_.Length -eq $manifest.asset.size -and
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -ieq $manifest.asset.sha256 })
    if ($built.Count -ne 1) { throw 'Expected exactly one local installer matching the release manifest.' }
    $installer = $built[0].FullName
    $installerSha256 = $manifest.asset.sha256
    $workbench = Join-Path $runtime 'workbench.exe'
    $smoke = @{
        Installer = $installer
        InstallerSha256 = $installerSha256
        LogQuery = $query.FullName
        ReleaseLock = $lockSnapshot
        WorkbenchSha256 = (Get-FileHash -LiteralPath $workbench -Algorithm SHA256).Hash
    }
    $smoke.DefaultInstallLocation = $true
    if ($VerifyConfigurationRemoval) { $smoke.VerifyConfigurationRemoval = $true }
    Invoke-CandidateSmoke $smoke $run 'fresh-install' $SmokeCredential
    $smoke.Remove('VerifyConfigurationRemoval')
    $smoke.Remove('DefaultInstallLocation')
    $rehearsalResult = $null
    if ($previous) {
        $baselinePath = Join-Path $run 'baseline-setup.exe'
        Copy-Item -LiteralPath $previous.FullName -Destination $baselinePath
        if ((Get-FileHash -LiteralPath $baselinePath -Algorithm SHA256).Hash -ine $official.sha256) { throw 'Baseline copy changed.' }
        $smoke.PreviousInstaller = $baselinePath
        $smoke.PreviousInstallerSha256 = $official.sha256
        Invoke-CandidateSmoke $smoke $run 'managed-upgrade' $SmokeCredential
        $installationMode = 'managed-upgrade'
    } else {
        Invoke-FirstUpgradeRehearsal $smoke
        $installationMode = 'first-install'
        $rehearsalResult = 'passed'
    }
    if ((Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash -ine $installerSha256 -or
        ($previous -and (Get-FileHash -LiteralPath $previous.FullName -Algorithm SHA256).Hash -ine $official.sha256) -or
        (Get-FileHash -LiteralPath $query.FullName -Algorithm SHA256).Hash -ine $querySha256) {
        throw 'An installer or the log query program changed during verification.'
    }
    Assert-ReleaseCheckout $commit

    $receipt = if ($SmokeCredential) { 'evidence/recovery.json' } else { 'recovery.json' }
    $fresh = Get-VerifiedRecoveryDigest (Join-Path $run "fresh-install/$receipt") $installerSha256
    $upgrade = if ($previous) {
        Get-VerifiedRecoveryDigest (Join-Path $run "managed-upgrade/$receipt") $installerSha256 $official.sha256
    } else {
        Get-VerifiedRecoveryDigest (Join-Path $run "rehearsal-evidence/$receipt") $installerSha256 -Rehearsal
    }
    $report = [ordered]@{
        formatVersion = 3
        commit = $commit
        tag = $tag
        workbenchContract = $contract
        installer = @{ size = $manifest.asset.size; sha256 = $installerSha256 }
        installationMode = $installationMode
        previousInstaller = $official
        managedUpgradeRehearsal = $rehearsalResult
        pluginLock = $pluginLock
        logQuerySha256 = $querySha256
        tests = @($tests)
        installerSmoke = 'passed'
        recovery = @{ fresh = $fresh; upgrade = $upgrade }
    }
    $pending = Join-Path $run 'verification.tmp'
    [IO.File]::WriteAllText($pending, ($report | ConvertTo-Json -Depth 8) + [Environment]::NewLine)
    $defaults = Get-Content -LiteralPath (Join-Path $root 'app/plugin_workbench/bundles/default-plugins.json') -Raw -Encoding UTF8 |
        ConvertFrom-Json
    $verification = @{
        ReportPath = $pending
        Tag = $tag
        Commit = $commit
        Contract = $contract
        InstallerSize = $manifest.asset.size
        InstallerSha256 = $installerSha256
        DefaultPlugins = $defaults.plugins
    }
    $null = Assert-PlatformReleaseVerification @verification
    $reportPath = Join-Path $run 'verification.json'
    [IO.File]::Move($pending, $reportPath)
    Write-Host "Verified installer: $installer"
    Write-Host "SHA-256: $installerSha256"
    Write-Output $reportPath
} finally {
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = $savedAssets
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = $savedLock
    $env:Path = $savedPath
}
