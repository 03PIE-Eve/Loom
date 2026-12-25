#Requires -Version 7

<#
.SYNOPSIS
离线复验一键入口。临时仓库和文件只用于预检，不启动探针或执行安装器。
.OUTPUTS
通过消息。意外放行、误报通过或改写现有输出时失败。
#>
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
. "$root/tools/platform-release-verification.ps1"
. "$root/tools/installer-recovery.ps1"
. "$root/tools/private-upgrade-installer.ps1"

<#
.SYNOPSIS
要求预检拒绝指定的异常并记录失败，已有目录不得覆盖。
.PARAMETER Case
本次使用的独立输出目录名。
.PARAMETER ErrorText
预期错误片段。
.OUTPUTS
无。误报成功或缺少失败回执时抛错。
#>
function Assert-SoakRejected([string]$Case, [string]$ErrorText) {
    $out = Join-Path $tmp $Case
    try {
        & $entry @params -Output $out
    } catch {
        if (!$_.Exception.Message.Contains($ErrorText)) { throw }
        $receipt = Get-Content -Raw -LiteralPath "$out/summary.json" | ConvertFrom-Json
        $expected = if ($Case -eq 'success') { 'passed' } else { 'failed' }
        if ($receipt.status -cne $expected -or (Test-Path -LiteralPath "$out/evidence")) { throw }
        return
    }
    throw "Preflight unexpectedly accepted $Case."
}

$tmp = Join-Path ([IO.Path]::GetTempPath()) ('soak test ' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $tmp
try {
    $repo = "$tmp/source"
    Invoke-ReleaseCommand git @('init', '-q', $repo)
    $null = New-Item -ItemType Directory -Path "$repo/app/plugin_workbench"
    Copy-Item -LiteralPath "$root/app/plugin_workbench/bundles" -Destination "$repo/app/plugin_workbench" -Recurse
    Set-Content -LiteralPath "$repo/CMakeLists.txt" -Value @(
        'project(PluginRuntime VERSION 2.2.9 LANGUAGES C CXX)', 'set(PLUGIN_RUNTIME_BUNDLE_CONTRACT 9)')
    Invoke-ReleaseCommand git @('-C', $repo, 'add', 'CMakeLists.txt', 'app/plugin_workbench/bundles/default-plugins.json')
    Invoke-ReleaseCommand git @('-C', $repo, '-c', 'user.name=fixture', '-c', 'user.email=test@example.invalid',
        'commit', '-q', '--no-gpg-sign', '-m', 'fixture')
    Invoke-ReleaseCommand git @('-C', $repo, 'tag', 'v2.2.9')
    Invoke-ReleaseCommand git @('-C', $repo, 'tag', 'v2.2.10')
    $commit = Invoke-ReleaseCommand git @('-C', $repo, 'rev-parse', 'HEAD')
    $entry = "$repo/tools/invoke-runtime-soak.ps1"
    $runtime = "$tmp/installed"
    $recovery = "$tmp/fresh-install/evidence/recovery.json"
    $params = @{ Tag = 'v2.2.9'; Runtime = $runtime; Installer = "$tmp/installer.exe"; Verification = "$tmp/verification.json" }
    $null = New-Item -ItemType Directory -Path "$repo/tools","$runtime/system/packages",(Split-Path $recovery)
    foreach ($name in 'invoke-runtime-soak.ps1','installer-recovery.ps1','platform-release-verification.ps1',
                      'private-upgrade-installer.ps1','runtime_soak.py','runtime_baseline.py') {
        Copy-Item -LiteralPath "$root/tools/$name" -Destination "$repo/tools"
    }
    $null = New-Item -ItemType Directory -Path "$runtime/platforms"
    foreach ($library in $recoveryRuntimeDlls) { Set-Content -LiteralPath "$runtime/$library" -Value $library }
    Set-Content -LiteralPath $params.Installer -Value 'installer'
    Set-Content -LiteralPath "$runtime/workbench.exe" -Value 'workbench'
    $defaults = (Get-Content -Raw -LiteralPath "$repo/app/plugin_workbench/bundles/default-plugins.json" | ConvertFrom-Json).plugins
    $bundles = foreach ($item in $defaults) {
        $null = New-Item -ItemType Directory -Path "$runtime/system/$($item.role)"
        $dll = "$runtime/system/$($item.role)/$($item.library)"
        Set-Content -LiteralPath $dll -Value $item.role
        $package = "$runtime/system/packages/$($item.archive)"
        $zip = [IO.Compression.ZipFile]::Open($package, 'Create')
        try { $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $dll, $item.library) }
        finally { $zip.Dispose() }
        @{ role = $item.role; archive = $item.archive; version = '2.2.0'; sha256 = Get-RecoveryDigest $package }
    }
    $fresh = @{
        formatVersion = 1; installerSha256 = Get-RecoveryDigest $params.Installer; previousInstallerSha256 = $null
        candidate = @{ host = Get-RecoveryDigest "$runtime/workbench.exe"; system = Get-RecoveryTreeDigest "$runtime/system" }
        steps = @{ candidate='opened'; damagedCandidate='rejected'; repair='restored'; uninstall='preserved'; cleanReinstall='reopened'; final='uninstalled' }
        data = @{ session = '1'*64; draft = '2'*64 }
    }
    $fresh | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $recovery
    $report = @{
        formatVersion = 3; tag = $params.Tag; commit = $commit; workbenchContract = '9'
        installer = @{ sha256 = $fresh.installerSha256; size = (Get-Item -LiteralPath $params.Installer).Length }
        installationMode = 'managed-upgrade'; previousInstaller = @{ tag='v2.2.8'; size=1; sha256='3'*64 }
        installerSmoke = 'passed'; logQuerySha256 = '4'*64; pluginLock = @{ formatVersion = 2; bundles = $bundles }
        recovery = @{ fresh = Get-RecoveryDigest $recovery; upgrade = '5'*64 }
        tests = @($platformReleaseRequiredTests | ForEach-Object { @{ name = $_; status = 'passed' } })
    }
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    $null = & $entry @params -Output "$tmp/success"
    $summary = Get-Content -Raw -LiteralPath "$tmp/success/summary.json" | ConvertFrom-Json
    if ($summary.tag -cne $params.Tag -or $summary.mode -cne 'preflight' -or $summary.status -cne 'passed' -or $summary.commit -cne $commit -or
        $summary.files.workbench -cne $fresh.candidate.host -or $summary.files.($item.moduleId) -cne (Get-RecoveryDigest $dll) -or
        (Test-Path -LiteralPath "$tmp/success/evidence")) { throw 'Unexpected preflight result.' }
    Assert-SoakRejected 'success' 'new output directory'
    $params.Tag = 'v2.2.9^{}'
    Assert-SoakRejected 'ref-expression' 'stable workbench release tag'
    $params.Tag = 'v2.2.10'
    Assert-SoakRejected 'mismatched-tag' 'source version or contract mismatch'
    $params.Tag = 'v2.2.9'
    $report.commit = '0' * $commit.Length
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    Assert-SoakRejected 'wrong-commit' 'verification report does not identify'
    $report.commit = $commit
    $report.tag = 'v2.2.8'
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    Assert-SoakRejected 'old-tag' 'verification report does not identify'
    $report.tag = $params.Tag
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    try {
        $null = & $entry @params -Output "$tmp/mixed" -Stress -Collect
        throw 'Stress and formal modes must be exclusive.'
    } catch [System.Management.Automation.ParameterBindingException] {
        if (Test-Path "$tmp/mixed") { throw }
    }
    $null = & $entry @params -Output "$tmp/disabled" -Collect:$false
    if ((Get-Content -Raw "$tmp/disabled/summary.json" | ConvertFrom-Json).mode -cne 'preflight') {
        throw 'Disabled collection must only preflight.'
    }
    try {
        $null = & $entry @params -Output "$tmp/conflicting" -Rehearse -Collect:$false
        throw 'Accepted conflicting switches.'
    } catch [System.Management.Automation.ParameterBindingException] {
        if (Test-Path "$tmp/conflicting") { throw }
    }
    if ($summary.libraries.'plugin_runtime_core.dll' -cne (Get-RecoveryDigest "$runtime/plugin_runtime_core.dll")) {
        throw 'Missing Core digest.'
    }
    Remove-Item -LiteralPath "$runtime/plugin_runtime_core.dll"
    Assert-SoakRejected 'missing' 'Missing installed library: plugin_runtime_core.dll'
    Set-Content -LiteralPath "$runtime/plugin_runtime_core.dll" -Value 'plugin_runtime_core.dll'
    $report.workbenchContract = '8'
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    Assert-SoakRejected 'contract' 'verification report does not identify'
    $report.workbenchContract = '9'
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    Set-Content -LiteralPath "$runtime/workbench.exe" -Value 'other'
    Assert-SoakRejected 'host' 'Installed workbench'
    Set-Content -LiteralPath "$runtime/workbench.exe" -Value 'workbench'
    Set-Content -LiteralPath $dll -Value 'other'
    Assert-SoakRejected 'system' 'system tree'
    $fresh.candidate.system = Get-RecoveryTreeDigest "$runtime/system"
    $fresh | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $recovery
    Assert-SoakRejected 'receipt' 'installation receipt mismatch'
    $report.recovery.fresh = Get-RecoveryDigest $recovery
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $params.Verification
    Assert-SoakRejected 'dll' 'python exited with code 1'
    Set-Content -LiteralPath $params.Installer -Value 'other'
    Assert-SoakRejected 'installer' 'verification report does not identify'
    Write-Output 'Soak preflight and refusal cases passed.'
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force
}
