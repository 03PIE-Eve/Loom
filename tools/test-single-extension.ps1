#Requires -Version 7.0
<#
.SYNOPSIS
在隔离的 Windows 档案中跨进程核验单个正式扩展。仅下载固定发行包，不启动模型服务。
.DESCRIPTION
先准备 ela-msvc-release 的 MSVC 和 Qt 环境。使用已编译 SDK 的构建树，在全新的目录内
部署同一份工作台和预装角色。每一步均正常关闭宿主。失败保留诊断，未通过时返回错误。
.OUTPUTS
打印每次启动的安装版本、驻留版本、缺包和下次生效状态。
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows) { throw 'This test requires the Windows release toolchain.' }
$root = Split-Path -Parent $PSScriptRoot
$profileName = 'Single-' + [guid]::NewGuid().ToString('N')
$test = (New-Item -ItemType Directory -Path (Join-Path $root "build/single-extension/$profileName") -Force).FullName
$runtime = Join-Path $test 'runtime'
$packages = Join-Path $test 'roles'
$versions = Join-Path $test 'versions.json'
$samples = (New-Item -ItemType Directory -Path (Join-Path $test 'samples')).FullName
@{ 'runtime-logs' = '2.2.0'; 'workspace-extensions' = '2.2.0'; desktop = '2.2.7' } |
    ConvertTo-Json | Set-Content -LiteralPath $versions -Encoding utf8
$lock = & (Join-Path $root 'tools/prepare-default-plugins.ps1') -Versions $versions -OutputDirectory $packages -WorkbenchContract 9
$inputs = @(
    @('ui-old', 'Loom-AI-UI', '0.14.2', 'loom_ai_ui', '4c832af9e1d107742c953659659f07ad727f4a3aa89288955bb036604b931e36'),
    @('ui-next', 'Loom-AI-UI', '0.14.3', 'loom_ai_ui', '752d68b3a23aa6b492ec0d3919cd89f8bb5459c414713b4e3a9ac009eac1bbb1'),
    @('language-old', 'Loom-Language-zh-CN', '1.0.0', 'community.pluginruntime.language.zh-cn-1.0.0', '968e158fc4c379bc316db736d30fd607577cf16b730b451a73880820661a2c2e'),
    @('language-next', 'Loom-Language-zh-CN', '1.0.3', 'community.pluginruntime.language.zh-cn-1.0.3', '3e17ae0c4ac76a31b51d92eab9a65345603accdef8683e3383d4176d801b6958')
)
foreach ($item in $inputs) {
    $url = "https://github.com/03PIE-Eve/$($item[1])/releases/download/v$($item[2])/$($item[3]).pluginpkg"
    $file = Join-Path $samples "$($item[0]).pluginpkg"
    Invoke-WebRequest -Uri $url -OutFile $file -MaximumRetryCount 2 -TimeoutSec 90
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ine $item[4]) { throw "Digest mismatch for $url" }
    Write-Host "SINGLE verified $url $($item[4])"
}
'not an archive' | Set-Content -LiteralPath (Join-Path $samples 'bad.pluginpkg')
Push-Location $root
try {
    cmake --preset ela-msvc-release -DBUILD_TESTING=ON -DPLUGIN_RUNTIME_INSTALL_RUNTIME=ON
    cmake --build --preset ela-msvc-release --target plugin_runtime_single_extension plugin_runtime_workbench plugin_runtime_inspect
    cmake --install build/ela-msvc-release --component PluginRuntimeRuntime --prefix $runtime
    cmake "-DBUNDLE_INPUT=$packages" "-DBUNDLE_DESTINATION=$runtime" "-DBUNDLE_LOCK=$lock" '-DBUNDLE_WORKBENCH_CONTRACT=9' -P cmake/StageDefaultPlugins.cmake
    $probe = Join-Path $runtime 'plugin_runtime_single_extension.exe'
    Copy-Item -LiteralPath build/ela-msvc-release/bin/plugin_runtime_single_extension.exe -Destination $probe
    foreach ($step in 'install','update','keep','forget','clear','language','translate','remove-language','empty') {
        Write-Host "SINGLE starting $step"
        & $probe $samples $profileName $step
        if ($LASTEXITCODE -ne 0) { throw "Single package check failed at $step." }
    }
} finally { Pop-Location }
