#Requires -Version 7.0
<#
.SYNOPSIS
在隔离的 Windows 档案中跨进程核验单包、组合与历史迁移。仅下载固定发行包，不启动模型服务。
.DESCRIPTION
先准备 ela-msvc-release 的 MSVC 和 Qt 环境。使用已编译 SDK 的构建树，在全新的目录内
部署同一份工作台和预装角色。每一步均正常关闭宿主。失败保留诊断，未通过时返回错误。
.PARAMETER ManagerCommit
可选的扩展管理器完整提交号。预先检出到 build/peers/Loom-Workspace-Extensions。
使用该角色声明的 SDK 编译，并在本轮独立目录内替代默认管理器，额外断言重启预告。
.PARAMETER DesktopCommit
可选的桌面完整提交号。预先检出到 build/peers/Loom-Desktop-Ela。使用同一份 SDK 构建、
测试并替换隔离目录中的桌面。完整验收后再重复偏好关闭、外部编辑和文件占用检查。
.OUTPUTS
打印每次启动的安装版本、驻留版本、缺包和下次生效状态。
#>
[CmdletBinding()]
param(
    [ValidatePattern('^(?:[0-9a-f]{40})?$')][string]$ManagerCommit = '',
    [ValidatePattern('^(?:[0-9a-f]{40})?$')][string]$DesktopCommit = ''
)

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
@{ 'runtime-logs' = '2.2.0'; 'workspace-extensions' = '2.2.1'; desktop = '2.2.8' } |
    ConvertTo-Json | Set-Content -LiteralPath $versions -Encoding utf8
$lock = & (Join-Path $root 'tools/prepare-default-plugins.ps1') -Versions $versions -OutputDirectory $packages -WorkbenchContract 9
$pins = [ordered]@{ 'workspace-extensions' = $ManagerCommit; desktop = $DesktopCommit }
if ($ManagerCommit -or $DesktopCommit) {
    # 角色在声明的 SDK 上构建。正式清单保持只读，候选摘要仅属于本次隔离测试。
    $defaults = (Get-Content -Raw -LiteralPath (Join-Path $root 'app/plugin_workbench/bundles/default-plugins.json') |
        ConvertFrom-Json).plugins
    $sdk = (Resolve-Path -LiteralPath $env:PLUGIN_RUNTIME_WORKBENCH_SDK).Path
    $metadata = Join-Path $sdk 'lib/cmake/PluginRuntime/WorkbenchHostReleaseContract.cmake'
    $declaration = Select-String -LiteralPath $metadata -Pattern '^set\(WorkbenchHost_VERSION "([0-9.]+)"\)$'
    if ($declaration.Count -ne 1) { throw 'The candidate must use the installed Workbench SDK.' }
    $version = $declaration.Matches[0].Groups[1].Value
    $candidate = Join-Path $test 'candidate'
    Copy-Item -LiteralPath $packages -Destination $candidate -Recurse
    $packages = $candidate
    $lock = Join-Path $candidate 'release-lock.json'
    $catalog = Get-Content -LiteralPath $lock -Raw | ConvertFrom-Json
    $oldSdk = $env:PLUGIN_RUNTIME_WORKBENCH_SDK
    $originalPath = $env:Path
    try {
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $sdk
        $env:Path = "$env:PLUGIN_RUNTIME_QT5152_ROOT/bin;$sdk/bin;$originalPath"
        foreach ($key in $pins.Keys) {
            $commit = $pins[$key]
            if (!$commit) { continue }
            $plugin = @($defaults | Where-Object { $_.role -ceq $key })
            $roles = @($catalog.bundles | Where-Object { $_.role -ceq $key })
            if ($roles.Count -ne 1 -or $plugin.Count -ne 1 -or $roles[0].archive -cne $plugin[0].archive) {
                throw "Expected one matching role for $key."
            }
            $role = $roles[0]
            $source = Join-Path $root "build/peers/$($plugin[0].repository.Split('/')[-1])"
            if ((git -C $source rev-parse HEAD) -cne $commit -or (git -C $source status --porcelain)) {
                throw "Expected a clean checkout of $key at $commit."
            }
            $preset = if ($key -ceq 'desktop') { 'msvc-test-release' } else { 'msvc-release' }
            Push-Location -LiteralPath $source
            try {
                cmake --preset $preset "-DWorkbenchHost_DIR=$sdk/lib/cmake/WorkbenchHost" "-DPluginRuntime_DIR=$sdk/lib/cmake/PluginRuntime"
                cmake --build --preset $preset
                ctest --preset $preset --no-tests=error --output-on-failure --output-junit (Join-Path $test "$key.xml")
                if ($key -ceq 'desktop') {
                    # 文件夹与卡片布局共用偏好文件。每项重复 10 次，首个失败直接阻断验收。
                    $cases = '^ui\.optimization_(roundtrip|user_settings_file|transient_settings_lock|locked)$'
                    $result = Join-Path $test 'desktop-settings-repeat.xml'
                    ctest --preset $preset -R $cases --repeat until-fail:10 --no-tests=error --output-on-failure --output-junit $result
                    $report = [xml](Get-Content -LiteralPath $result -Raw)
                    if (@($report.testsuite.testcase).Count -ne 4) { throw 'Incomplete Windows settings coverage.' }
                }
            } finally { Pop-Location }
            $package = Join-Path $source "build/$preset/bin/system/packages/$($role.archive)"
            Copy-Item -LiteralPath $package -Destination (Join-Path $candidate $role.archive) -Force
            # 校验源码声明、包内模块版本与运行中的桌面三者一致，禁止沿用正式角色的锁版本。
            $project = Select-String -LiteralPath (Join-Path $source 'CMakeLists.txt') -Pattern '^project\(\w+ VERSION (\d+\.\d+\.\d+) '
            if ($project.Count -ne 1) { throw "Missing unambiguous project version for $key." }
            $role.version = $project.Matches[0].Groups[1].Value
            $role.sha256 = (Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash.ToLowerInvariant()
            Write-Host "SINGLE candidate $key $($role.version) $commit $($role.sha256) SDK $version"
        }
    } finally {
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $oldSdk
        $env:Path = $originalPath
    }
    $catalog | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $lock -Encoding utf8
}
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
    $desktop = @((Get-Content -LiteralPath $lock -Raw | ConvertFrom-Json).bundles | Where-Object role -CEQ 'desktop')
    if ($desktop.Count -ne 1 -or !$desktop[0].version) { throw 'Missing desktop version.' }
    $mode = if ($ManagerCommit -and $DesktopCommit) { 'integrated' } elseif ($ManagerCommit) { 'candidate' } else { 'published' }
    foreach ($step in 'install','update','keep','forget','clear','language','translate','remove-language','empty') {
        Write-Host "SINGLE starting $step"
        & $probe $samples $profileName $step $mode $desktop[0].version
        if ($LASTEXITCODE -ne 0) { throw "Single package check failed at $step." }
    }

    # 使用已发布的同契约 SDK 写入历史档案和构建真实 DLL，避免由被测代码合成旧格式。
    $archive = Join-Path $test 'previous.zip'
    $previous = Join-Path $test 'previous'
    $archiveName = 'Workbench-SDK-2.2.6-windows-x64.zip'
    Invoke-WebRequest -Uri "https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.6/$archiveName" `
        -OutFile $archive -MaximumRetryCount 2 -TimeoutSec 90
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ine 'f983b6eb5d8d020c9bf3dcf1e322caf49283f0377a6a1ae2cfbe2833c00c903b') {
        throw 'Previous Workbench SDK digest mismatch.'
    }
    [IO.Compression.ZipFile]::ExtractToDirectory($archive, $previous)
    $build = Join-Path $test 'migration'
    cmake -S tests/platform_update/migration -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release `
        "-DCMAKE_PREFIX_PATH=$previous;$env:PLUGIN_RUNTIME_QT5152_ROOT"
    cmake --build $build
    $fixture = New-Item -ItemType Directory -Path (Join-Path $samples 'suite')
    foreach ($name in 'entry','member') {
        Copy-Item -LiteralPath (Join-Path $build "$name.pluginpkg") -Destination $fixture.FullName
    }
    $seed = Join-Path $build 'previous_profile.exe'
    foreach ($suffix in '', '-config') {
        $migration = 'Single-' + [guid]::NewGuid().ToString('N')
        foreach ($phase in 'seed','migration','readback') {
            $step = "$phase$suffix"
            Write-Host "SINGLE starting $step"
            if ($phase -ceq 'migration') {
                & $probe $samples $migration $step $mode $desktop[0].version
            } else {
                $originalPath = $env:Path
                try {
                    $env:Path = "$previous/bin;$env:PLUGIN_RUNTIME_QT5152_ROOT/bin;$originalPath"
                    & $seed $samples $migration $step
                } finally { $env:Path = $originalPath }
            }
            if ($LASTEXITCODE -ne 0) { throw "Previous-version migration failed at $step." }
        }
    }
    # 两个角色同时指定时，通过真实菜单操作。每项记录实际确认界面与读回结果。
    $fresh = 'Single-' + [guid]::NewGuid().ToString('N')
    foreach ($step in 'suite-install','suite-disable','suite-remove','suite-empty') {
        Write-Host "SINGLE starting $step"
        & $probe $samples $fresh $step $mode $desktop[0].version
        if ($LASTEXITCODE -ne 0) { throw "Suite check failed at $step." }
    }
    if ($mode -ceq 'integrated' -and @(Get-ChildItem -Path "$samples/evidence/*.png" -File).Count -ne 6) {
        throw 'Expected three pairs of review and completion captures.'
    }
} finally { Pop-Location }
