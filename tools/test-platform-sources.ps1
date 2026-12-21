#Requires -Version 7.0
<#
.SYNOPSIS
从三个已固定提交的源码仓库构建预装包，使用本次安装的 SDK 执行工作台联调。
本机需在匹配的 MSVC 环境中运行，并设置 PLUGIN_RUNTIME_WORKBENCH_SDK 和 PLUGIN_RUNTIME_QT5152_ROOT。
默认使用当前构建。指定私有演练时下载已发布的角色 SDK，均不生成正式安装器验收报告。
.PARAMETER PluginRoot
三个插件仓库的父目录。仓库目录名与预装清单中的 GitHub 项目名一致。
.PARAMETER ExpectedCommits
键为角色、值为精确提交哈希的 JSON 对象。禁止使用分支或标签。
.PARAMETER ReleasedRoleSdk
私有升级演练中按角色锁选择 SDK。宿主始终使用当前构建。
.OUTPUTS
输出独立的测试证据目录，内含各仓 JUnit 报告、实际提交、包摘要和平台联调结果。
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PluginRoot,
    [Parameter(Mandatory)][string]$ExpectedCommits,
    [switch]$ReleasedRoleSdk
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'platform-release-verification.ps1')

<#
.SYNOPSIS
调用构建工具并检查退出状态。
.PARAMETER Command
构建或测试命令。
.PARAMETER Arguments
逐项传递给命令的参数。
.OUTPUTS
工具的控制台输出。失败时立即终止联调。
#>
function Invoke-SourceCheck([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed with code $LASTEXITCODE." }
}

$peers = (Resolve-Path -LiteralPath $PluginRoot).Path
$sdk = (Resolve-Path -LiteralPath $env:PLUGIN_RUNTIME_WORKBENCH_SDK).Path
$qt = (Resolve-Path -LiteralPath $env:PLUGIN_RUNTIME_QT5152_ROOT).Path
$metadata = Join-Path $sdk 'lib/cmake/PluginRuntime/WorkbenchHostReleaseContract.cmake'
$contract = Select-String -LiteralPath $metadata -Pattern '^set\(WorkbenchHost_BUNDLE_CONTRACT "([1-9][0-9]*)"\)$'
if ($contract.Count -ne 1) { throw 'The installed SDK must declare one Workbench contract.' }
$contract = $contract.Matches[0].Groups[1].Value
$expected = $ExpectedCommits | ConvertFrom-Json -AsHashtable
$defaults = (Get-Content -Raw -LiteralPath (Join-Path $root 'app/plugin_workbench/bundles/default-plugins.json') |
    ConvertFrom-Json).plugins
Invoke-SourceCheck cmake @('-P', (Join-Path $root 'tests/platform_update/generic_payload.cmake'))
if ($expected.Count -ne $defaults.Count) { throw 'Expected one commit per default plugin.' }
$checkout = @{}
foreach ($plugin in $defaults) {
    $role = $plugin.role
    $source = Join-Path $peers ($plugin.repository.Split('/')[-1])
    $head = git -C $source rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $head -cnotmatch '\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z' -or
        $expected[$role] -isnot [string] -or $expected[$role] -cne $head) {
        throw "Unexpected source revision for $role."
    }
    $changes = @(git -C $source status --porcelain --untracked-files=normal)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw "Use a clean plugin checkout for $role." }
    $checkout[$role] = $source
}
$parent = git -C $root rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Missing platform revision.' }
$result = Join-Path $root ('build/source-integration/' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$runtime = Join-Path $result 'runtime'
$assets = (New-Item -ItemType Directory -Path (Join-Path $result 'packages') -Force).FullName
$evidence = [ordered]@{ platformCommit = $parent; workbenchContract = $contract; plugins = @() }
$roleSdks = @{}
if ($ReleasedRoleSdk) {
    foreach ($group in 'service', 'desktop') {
        $pinned = & (Join-Path $PSScriptRoot 'install-extension-sdk.ps1') -Directory $result -Group $group
        foreach ($role in $pinned.Roles) { $roleSdks.Add($role, $pinned.Path) }
    }
    if (Compare-Object @($checkout.Keys) @($roleSdks.Keys) -CaseSensitive) { throw 'Role SDK lock mismatch.' }
}
$originalPath = $env:Path
Push-Location -LiteralPath $root
try {
    foreach ($plugin in $defaults) {
        $role = $plugin.role
        $inputSdk = if ($ReleasedRoleSdk) { $roleSdks[$role] } else { $sdk }
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $inputSdk
        $env:Path = "$qt/bin;$inputSdk/bin;$originalPath"
        $preset = if ($role -ceq 'desktop') { 'msvc-test-release' } else { 'msvc-release' }
        Push-Location -LiteralPath $checkout[$role]
        try {
            Invoke-SourceCheck cmake @('--preset', $preset, "-DWorkbenchHost_DIR=$inputSdk/lib/cmake/WorkbenchHost",
                "-DPluginRuntime_DIR=$inputSdk/lib/cmake/PluginRuntime")
            Invoke-SourceCheck cmake @('--build', '--preset', $preset)
            Invoke-SourceCheck ctest @('--preset', $preset, '--no-tests=error', '--output-on-failure',
                '--output-junit', (Join-Path $result "$role.xml"))
            $archive = Join-Path "build/$preset/bin/system/packages" $plugin.archive
            $checksum = (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash.ToLowerInvariant()
            Copy-Item -LiteralPath $archive -Destination $assets
            $evidence.plugins += @{ role = $role; commit = $expected[$role]; sha256 = $checksum }
        } finally { Pop-Location }
    }
    $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $sdk
    $evidence | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $result 'sources.json') -Encoding utf8
    $env:Path = "$qt/bin;$originalPath"
    Invoke-SourceCheck cmake @('--preset', 'ela-msvc-release', '-DPLUGIN_RUNTIME_INSTALL_SDK=ON',
        '-DPLUGIN_RUNTIME_INSTALL_RUNTIME=ON', '-DPLUGIN_RUNTIME_BUILD_EXAMPLES=OFF', '-DBUILD_TESTING=ON',
        "-DPLUGIN_RUNTIME_TEST_PLUGIN_ASSETS=$runtime")
    Invoke-SourceCheck cmake @('--build', '--preset', 'ela-msvc-release')
    Invoke-SourceCheck cmake @('--install', 'build/ela-msvc-release', '--component', 'PluginRuntimeRuntime', '--prefix', $runtime)
    Invoke-SourceCheck cmake @("-DBUNDLE_INPUT=$assets", "-DBUNDLE_DESTINATION=$runtime",
        "-DBUNDLE_WORKBENCH_CONTRACT=$contract", '-P', 'cmake/StageDefaultPlugins.cmake')
    Invoke-SourceCheck 'build/ela-msvc-release/bin/plugin_runtime_verify_installer_payload.exe' @($runtime)
    $required = @($platformReleaseRequiredTests) + 'sdk.installed_qt_consumer'
    $pattern = '^(' + (($required | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')$'
    $report = Join-Path $result 'platform.xml'
    Invoke-SourceCheck ctest @('--preset', 'ela-msvc-release', '-R', $pattern, '--no-tests=error', '--test-output-size-passed', '65536', '--output-junit', $report)
    $null = Get-PlatformRequiredTestResults $report $required
    Write-Output $result
} finally {
    $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $sdk
    $env:Path = $originalPath
    Pop-Location
}
