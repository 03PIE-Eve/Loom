#Requires -Version 7.0
<#
.SYNOPSIS
在隔离的 Windows x64 目录构建对照包和工作台，验收业务插件的迁移、原地换版、故障恢复和重开。
.DESCRIPTION
在插件的干净检出上运行。按工作流固定的提交准备 loom、contracts 和 release 目录。
release 接收本次发行候选或重新下载的正式包，直接作为原地换版目标。
插件的 tests/hot_update 提供旧版、已发行基线及消费方清单、故障夹具与验证场景。
.PARAMETER Project
包含 tests/hot_update/case.psd1 和 msvc-release 预设的插件仓库根。
.OUTPUTS
在 build/evidence 写入构建信息、角色锁和验收记录。不会发布插件或导出测试档案。
#>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Project)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows) { throw 'Windows is required.' }
$root = (Resolve-Path $Project).Path
$loom = (Resolve-Path "$PSScriptRoot/../..").Path
$env:LOOM_SCENARIO = Join-Path $root 'tests/hot_update'
$case = Import-PowerShellDataFile "$env:LOOM_SCENARIO/case.psd1"
$names = @($case.Samples.Name)
if ('old' -cnotin $names -or 'first' -cnotin $names -or
    @($names | Sort-Object -Unique).Count -ne $names.Count -or
    @($names | Where-Object { $_ -cnotmatch '^[a-z][a-z0-9_-]*$' -or $_ -in 'next','failed','restore' }).Count) {
    throw 'Expected unique historical samples old and first, with next, failed and restore reserved.'
}
$peers = @($names | Where-Object { $_ -notin 'old','first' })
if (!$peers.Count -or @($case.Waiting | Where-Object { $_ -and $_ -cnotin $peers }).Count) {
    throw 'Expected consumer packages for integrated and waiting modes.'
}
$evidence = (New-Item -ItemType Directory -Path "$root/build/evidence").FullName
$test = (New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ("swap-" + [guid]::NewGuid().ToString('N').Substring(0, 8)))).FullName
$samples = (New-Item -ItemType Directory -Path "$test/samples").FullName
$runtime = "$test/runtime"
$packages = "$test/roles"
$record = "$evidence/results.txt"
$archive = Join-Path "$root/release" $case.Asset
$digest = (Get-FileHash -LiteralPath $archive).Hash
if ($case.Manifest) {
    $manifest = Get-Content "$root/release/plugin-release.json" -Raw | ConvertFrom-Json
    if ($manifest.moduleId -cne $case.Module -or $manifest.version -cne $case.Version -or
        $manifest.asset.name -cne $case.Asset -or $manifest.workbenchContract -cne '9' -or
        $manifest.asset.sha256 -ine $digest -or @(Get-ChildItem "$root/release").Count -ne 2) {
        throw 'Candidate release mismatch'
    }
    Copy-Item "$root/release/plugin-release.json" $evidence
}
Copy-Item $archive "$samples/next.pluginpkg"
Copy-Item "$env:LOOM_SCENARIO/case.psd1" $evidence
$roleSdk = & "$loom/tools/install-extension-sdk.ps1" -Directory $test
$sdk = $roleSdk.Path
$vs = "$test/vs"
$qt = "$test/qt/5.15.2/msvc2019_64"
python -m pip install --disable-pip-version-check aqtinstall==3.3.0
python -m aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 --outputdir "$test/qt"
& "$sdk/share/PluginRuntime/workbench/tools/install-release-msvc.ps1" -Destination $vs
$toolset = (Get-Content "$sdk/sdk-build.json" -Raw | ConvertFrom-Json).vcToolsVersion
Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -Arch amd64 -HostArch amd64 -SkipAutomaticLocation -DevCmdArguments "-vcvars_ver=$toolset"
if ($env:VCToolsVersion -ne $toolset) { throw 'MSVC version mismatch' }
$env:PLUGIN_RUNTIME_WORKBENCH_SDK = $sdk
$env:PLUGIN_RUNTIME_QT5152_ROOT = $qt
$env:LOOM_TEST_CONTRACTS = "$test/sdk-contracts"
[Environment]::SetEnvironmentVariable($case.ContractsVariable, $env:LOOM_TEST_CONTRACTS)
$compilerPath = $env:Path
$env:Path = "$qt/bin;$sdk/bin;$compilerPath"
@{
    candidateSha256 = $digest
    project = (git -C $root rev-parse HEAD)
    loom = (git -C $loom rev-parse HEAD)
    contracts = (git -C "$root/contracts" rev-parse HEAD)
    sdk = $roleSdk.Version
    sdkSha256 = $roleSdk.Sha256
    msvc = $env:VCToolsVersion
    qt = (& "$qt/bin/qmake.exe" -query QT_VERSION)
} | ConvertTo-Json | Set-Content "$evidence/build.json" -Encoding utf8

Push-Location $root
try {
    cmake -S contracts -B build/contract-build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$sdk;$qt"
    cmake --install build/contract-build --prefix "$env:LOOM_TEST_CONTRACTS"
    cmake --preset msvc-release -DLOOM_UPDATE_TESTS=ON
    $faults = @('failed')
    if ($case.StateTransfer) { $faults += 'restore' }
    $targets = @($faults | ForEach-Object { "update_$($_)_package" })
    if ($case.TestTarget) { $targets += $case.TestTarget }
    cmake --build --preset msvc-release --parallel 3 --target @targets
    if ($case.TestTarget) {
        ctest --preset msvc-release --no-tests=error --output-junit "$evidence/offline.xml"
    }
    foreach ($name in $faults) {
        Copy-Item "build/msvc-release/tests/hot_update/update_$name.pluginpkg" "$samples/$name.pluginpkg"
    }
} finally { Pop-Location }

foreach ($item in $case.Samples) {
    $url = "https://github.com/03PIE-Eve/$($item.Repository)/releases/download/v$($item.Version)/$($item.Asset)"
    $file = "$samples/$($item.Name).pluginpkg"
    Invoke-WebRequest -Uri $url -OutFile $file -MaximumRetryCount 2 -TimeoutSec 90
    if ((Get-FileHash $file).Hash -ine $item.Sha256) { throw "Digest mismatch for $url" }
}
if ((Get-FileHash "$samples/next.pluginpkg").Hash -cne $digest) { throw 'Candidate bytes changed' }
Get-ChildItem "$samples/*.pluginpkg" | Sort-Object Name | ForEach-Object {
    (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant() + '  ' + $_.Name
} | Set-Content "$evidence/SHA256SUMS" -Encoding utf8

$versions = "$loom/tests/platform_update/default-versions.json"
$lock = & "$loom/tools/prepare-default-plugins.ps1" -Versions $versions -OutputDirectory $packages -WorkbenchContract 9
Copy-Item $lock "$evidence/roles.json"
$env:Path = "$qt/bin;$compilerPath"
Push-Location $loom
try {
    $include = "$PSScriptRoot/workbench.cmake".Replace('\', '/')
    cmake --preset ela-msvc-release -DBUILD_TESTING=ON -DPLUGIN_RUNTIME_INSTALL_RUNTIME=ON -DPLUGIN_RUNTIME_BUILD_EXAMPLES=OFF "-DCMAKE_PROJECT_PluginRuntime_INCLUDE=$include"
    cmake --build --preset ela-msvc-release --target update_probe plugin_runtime_workbench plugin_runtime_inspect
    cmake --install build/ela-msvc-release --component PluginRuntimeRuntime --prefix $runtime
    cmake "-DBUNDLE_INPUT=$packages" "-DBUNDLE_DESTINATION=$runtime" "-DBUNDLE_LOCK=$lock" '-DBUNDLE_WORKBENCH_CONTRACT=9' -P cmake/StageDefaultPlugins.cmake
    $probe = "$runtime/update_probe.exe"
    Copy-Item build/ela-msvc-release/bin/update_probe.exe $probe
} finally { Pop-Location }

$env:Path = "$runtime;$qt/bin;$compilerPath"
$modes = [ordered]@{ direct = @(); integrated = $peers }
if ($case.Waiting) { $modes.waiting = @($case.Waiting) }
# 每轮都从独立档案开始，覆盖异步激活与失败恢复的不同投递顺序。
foreach ($round in 1..3) {
    $outputLog = if ($round -eq 1) { $record } else { "$evidence/repeat-$round.txt" }
    foreach ($mode in $modes.Keys) {
        $consumers = $modes[$mode]
        $profileName = 'Swap-' + [guid]::NewGuid().ToString('N')
        foreach ($step in 'migrate','live','reopen') {
            Write-Host "UPDATE round=$round starting $mode $step"
            & $probe $samples $profileName $step $mode @consumers | Tee-Object -FilePath $outputLog -Append
            if ($LASTEXITCODE -ne 0) { throw "Failure at $mode $step" }
        }
    }
}
