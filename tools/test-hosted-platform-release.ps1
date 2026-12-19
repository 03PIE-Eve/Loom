#Requires -Version 7.0
<#
.SYNOPSIS
在一次性 Windows runner 上验证正式候选或独立的同源私有升级演练。
.PARAMETER PluginVersions
正式候选三角色的不可变版本。
.PARAMETER SourceRehearsal
只消费本次源码联装产物，在隔离工作树构建私有后继版本。无法产生发布验收报告。
#>
[CmdletBinding(DefaultParameterSetName='Release')]
param(
    [Parameter(Mandatory,ParameterSetName='Release')][string]$PluginVersions,
    [Parameter(Mandatory,ParameterSetName='Rehearsal')][switch]$SourceRehearsal
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'platform-release-verification.ps1')
Assert-PlatformReleaseSourceConfigured
if ($env:RUNNER_ENVIRONMENT -cne 'github-hosted' -or $env:RUNNER_OS -cne 'Windows' -or
    $env:GITHUB_EVENT_NAME -cne 'workflow_dispatch' -or $env:GITHUB_REPOSITORY_ID -cne [string]$officialPlatformRelease.repositoryId -or
    $env:GITHUB_REPOSITORY -ine $platformRepository) {
    throw 'Use the manual candidate workflow in the official repository on a fresh hosted Windows runner.'
}
if ((Get-Process -Id $PID).SessionId -eq 0 -or ![Environment]::UserInteractive) {
    throw 'The assigned runner has no interactive desktop. Use an isolated interactive Windows account for candidate verification.'
}
$headers = @{ Authorization = "Bearer $env:GH_TOKEN"; Accept = 'application/vnd.github+json' }
function Read-HostedEndpoint([string]$Endpoint) {
    $result = Invoke-RestMethod -Uri "https://api.github.com/repos/$platformRepository$Endpoint" -Headers $headers -TimeoutSec 45 -MaximumRedirection 0
    if ($Endpoint -match '[?]per_page=' -and $result -isnot [array]) { throw "Invalid release list $Endpoint." }
    return $result
}
function Save-ReleaseAsset($Release, $Asset, [string]$Path) {
    # Identity is already established by the SDK contract or installed product manifest. Use
    # the actual asset name only to verify its transport URL on this immutable official tag.
    $metadata = Get-PluginRuntimeGitHubAsset $Release $platformRepository $Release.tag_name $Asset.name (512MB)
    $handler = [Net.Http.HttpClientHandler]::new()
    $handler.AllowAutoRedirect = $false
    $handler.UseCookies = $false
    $client = [Net.Http.HttpClient]::new($handler)
    try {
        $client.DefaultRequestHeaders.UserAgent.ParseAdd('Workbench-Release-Verification/1')
        Save-PluginRuntimeGitHubAsset $client $metadata $Path
    } finally { $client.Dispose() }
}
function Invoke-BuildTool([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE) { throw "$Tool failed with exit code $LASTEXITCODE." }
}
function Install-HostedSdk([string]$Version, [string]$Contract, [string]$Destination) {
    if ($Version.Length -gt 64 -or $Version -cnotmatch '\A(?:0|[1-9][0-9]*)(?:[.](?:0|[1-9][0-9]*)){2}\z') {
        throw 'Expected a stable Workbench SDK version.'
    }
    $tag = "sdk-v$Version"
    $release = Read-HostedEndpoint "/releases/tags/$tag"
    $assets = @($release.assets | Where-Object name -ceq "Workbench-SDK-$Version-windows-x64.zip")
    if ($release.tag_name -cne $tag -or $release.draft -ne $false -or $release.prerelease -ne $false -or
        $release.immutable -ne $true -or $assets.Count -ne 1) { throw "Missing immutable Workbench SDK $tag." }
    $zip = "$Destination.zip"
    Save-ReleaseAsset $release $assets[0] $zip
    Expand-Archive -LiteralPath $zip -DestinationPath $Destination
    # ZIP timestamps carry the publisher's local wall time. Preserve a stable Ninja baseline.
    $extractedAt = [DateTime]::UtcNow
    foreach ($file in Get-ChildItem -LiteralPath $Destination -File -Recurse) {
        if ($file.LastWriteTimeUtc -gt $extractedAt) { $file.LastWriteTimeUtc = $extractedAt }
    }
    $cmake = Join-Path $Destination 'lib/cmake/PluginRuntime'
    $declaration = [IO.File]::ReadAllText((Join-Path $cmake 'WorkbenchHostReleaseContract.cmake'))
    $sdkVersion = [regex]::Matches($declaration, '(?m)^set\(WorkbenchHost_VERSION "([^"\r\n]+)"\)\r?$')
    $sdkContract = [regex]::Matches($declaration, '(?m)^set\(WorkbenchHost_BUNDLE_CONTRACT "([^"\r\n]+)"\)\r?$')
    if ($sdkVersion.Count -ne 1 -or $sdkVersion[0].Groups[1].Value -cne $Version -or
        $sdkContract.Count -ne 1 -or $sdkContract[0].Groups[1].Value -cne $Contract) {
        throw "Workbench SDK $tag does not declare the required version and bundle contract."
    }
    $toolset = (Get-Content -Raw -LiteralPath (Join-Path $Destination 'sdk-build.json') | ConvertFrom-Json).vcToolsVersion
    $sdkConfig = [IO.File]::ReadAllText((Join-Path $cmake 'PluginRuntimeConfig.cmake'))
    $compiler = [regex]::Matches($sdkConfig, '(?m)^set\(PluginRuntime_SDK_COMPILER_VERSION "([0-9]+(?:\.[0-9]+){3})"\)\r?$')
    if ($toolset -cnotmatch '\A14\.44\.\d+\z' -or $compiler.Count -ne 1) {
        throw "Workbench SDK $tag does not identify the supported MSVC toolset and exact compiler."
    }
    return [pscustomobject]@{ Path = $Destination; Toolset = $toolset; Compiler = $compiler[0].Groups[1].Value }
}
function Read-LogQuerySdkVersion([string]$PackagePath, [string]$Contract) {
    $package = [IO.Compression.ZipFile]::OpenRead($PackagePath)
    try {
        $members = @($package.Entries | Where-Object FullName -ceq 'package.json')
        if ($members.Count -ne 1 -or $members[0].Length -lt 1 -or $members[0].Length -gt 64KB) {
            throw 'The pinned Runtime Logs archive must contain one bounded package descriptor.'
        }
        $reader = [IO.StreamReader]::new($members[0].Open(), [Text.UTF8Encoding]::new($false, $true))
        try { $metadata = $reader.ReadToEnd() | ConvertFrom-Json }
        finally { $reader.Dispose() }
        $version = $metadata.workbench.version
        if (($metadata.formatVersion -isnot [int] -and $metadata.formatVersion -isnot [long]) -or
            $metadata.formatVersion -ne 2 -or $metadata.kind -cne 'service' -or
            $metadata.workbench.contract -isnot [string] -or $metadata.workbench.contract -cne $Contract -or
            $version -isnot [string] -or $version.Length -gt 64 -or
            $version -cnotmatch '\A(?:0|[1-9][0-9]*)(?:[.](?:0|[1-9][0-9]*)){2}\z') {
            throw 'The pinned Runtime Logs archive must identify a Workbench SDK for this bundle contract.'
        }
        return $version
    } finally { $package.Dispose() }
}
$work = (New-Item -ItemType Directory -Path (Join-Path $root 'build/hosted-candidate')).FullName
$source = [IO.File]::ReadAllText((Join-Path $root 'CMakeLists.txt'))
$version = [regex]::Match($source, '(?m)^project\(PluginRuntime VERSION ([0-9]+\.[0-9]+\.[0-9]+) ').Groups[1].Value
$contract = [regex]::Match($source, '(?m)^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([1-9][0-9]*)\)\r?$').Groups[1].Value
if (!$version -or !$contract) { throw 'Missing candidate version or contract.' }
$versionsFile = Join-Path $work 'versions.json'
if (!$SourceRehearsal) { [IO.File]::WriteAllText($versionsFile,$PluginVersions) }
$packages = Join-Path $work 'official-plugins'
. (Join-Path $PSScriptRoot 'prepare-default-plugins.ps1') -Versions $versionsFile -OutputDirectory $packages -WorkbenchContract $contract
$baseline = Get-PlatformBaseline ${function:Read-HostedEndpoint}
if ($SourceRehearsal) {
    if (!$baseline) { throw 'Source rehearsal requires an immutable official baseline.' }
} else {
    Assert-PlatformReleaseBaseline $baseline $baseline "v$version"
}
$candidate = @{}
if ($baseline) {
    $previousRelease = Read-HostedEndpoint "/releases/tags/$($baseline.tag)"
    $assets = @($previousRelease.assets | Where-Object { $_.size -eq $baseline.size -and $_.digest -ceq "sha256:$($baseline.sha256)" })
    if ($assets.Count -ne 1 -or $previousRelease.immutable -ne $true -or $previousRelease.prerelease -ne $false -or
        $previousRelease.draft -ne $false -or $previousRelease.tag_name -cne $baseline.tag) { throw 'Missing immutable official baseline.' }
    $candidate.PreviousInstaller = Join-Path $work 'baseline-setup.exe'
    Save-ReleaseAsset $previousRelease $assets[0] $candidate.PreviousInstaller
}

if ($SourceRehearsal) {
    . (Join-Path $PSScriptRoot 'private-upgrade-installer.ps1')
    . (Join-Path $PSScriptRoot 'invoke-platform-installer-smoke.ps1')
    $run = (New-Item -ItemType Directory -Path (Join-Path $root 'build/private-upgrade')).FullName
    $records = @(Get-Item -Path (Join-Path $root 'build/source-integration/*/sources.json'))
    if ($records.Count -ne 1) { throw 'Expected one source integration directory.' }
    $sources = Get-Content -LiteralPath $records[0].FullName -Raw | ConvertFrom-Json
    if ($sources.platformCommit -cne $env:GITHUB_SHA -or $sources.workbenchContract -cne $contract) {
        throw 'Source integration does not match the checkout.'
    }
    $inputs = $records[0].DirectoryName
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = Join-Path $inputs 'packages'
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = Join-Path $inputs 'runtime/system/packages/profile.json'
    $query = Join-Path $root 'build/peers/Loom-Runtime-Logs/build/msvc-release/bin/plugin_runtime_log_query.exe'
    if (!(Test-Path -LiteralPath $query -PathType Leaf)) { throw 'Missing matching log query tool.' }
    $private = New-PrivateUpgradeInstaller $root $run $env:GITHUB_SHA $version
    Assert-PlatformReleaseBaseline $baseline $baseline "v$($private.Version)"
    $candidate.PreviousInstallerSha256 = $baseline.sha256
    $candidate.Installer = $private.Installer
    $candidate.InstallerSha256 = $private.InstallerSha256
    $candidate.WorkbenchSha256 = $private.WorkbenchSha256
    $candidate.LogQuery = $query
    $candidate.ReleaseLock = $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK
    [ordered]@{
        purpose = 'private-source-rehearsal'
        commit = $env:GITHUB_SHA
        baseline = $baseline.tag
        baselineSha256 = $baseline.sha256
        privateVersion = $private.Version
        privateSha256 = $private.InstallerSha256
        workbenchSha256 = $private.WorkbenchSha256
        roles = $sources.plugins
    } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'inputs.json')
} else {
    # 隔离诊断仅测已经发行的 2.2.4 工具链和插件。升级演练使用下一补丁号，禁止交付该分支。
    if ($version -cne '2.2.5' -or $baseline.tag -cne 'v2.2.4') { throw 'Unexpected diagnostic input.' }
    $candidateSdk = Install-HostedSdk '2.2.4' $contract (Join-Path $work 'sdk')
    $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $candidateSdk.Path
    $toolset = $candidateSdk.Toolset
    $vs = (Get-Item -LiteralPath $env:CANDIDATE_VS_ROOT -ErrorAction Stop).FullName
    Import-Module (Join-Path $vs 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -Arch amd64 -HostArch amd64 -SkipAutomaticLocation -DevCmdArguments "-vcvars_ver=$toolset"
    $compiler = Get-Item -LiteralPath (Get-Command cl.exe -CommandType Application | Select-Object -First 1).Source
    $expectedCompiler = Join-Path $vs "VC/Tools/MSVC/$toolset/bin/Hostx64/x64/cl.exe"
    Write-Host "Selected $($compiler.FullName), file version $($compiler.VersionInfo.FileVersion), official PluginRuntime SDK $($candidateSdk.Compiler)."
    if ($env:VCToolsVersion -ne $toolset -or $compiler.FullName -ine [IO.Path]::GetFullPath($expectedCompiler) -or
        $compiler.VersionInfo.FileVersion -cne $candidateSdk.Compiler) {
        throw 'The selected compiler must be the fixed installation and match the published SDK.'
    }
    $env:Path = "$env:PLUGIN_RUNTIME_QT5152_ROOT/bin;$env:PLUGIN_RUNTIME_WORKBENCH_SDK/bin;$env:Path"
    $releaseLock = Copy-PluginRuntimeDefaultPluginReleases $versionsFile $packages $contract

    $locked = Get-Content -Raw -LiteralPath $releaseLock | ConvertFrom-Json
    $logs = @($locked.bundles | Where-Object role -ceq 'runtime-logs')
    if ($logs.Count -ne 1) { throw 'The release lock must name the pinned Runtime Logs package.' }
    $logsVersion = Read-LogQuerySdkVersion (Join-Path $packages $logs[0].archive) $contract
    $logsSdk = $candidateSdk
    if ($logsVersion -cne $version) {
        $logsSdk = Install-HostedSdk $logsVersion $contract (Join-Path $work 'logs-sdk')
        if ($logsSdk.Toolset -cne $candidateSdk.Toolset -or $logsSdk.Compiler -cne $candidateSdk.Compiler) {
            throw 'The Runtime Logs SDK must use the same fixed toolset and compiler as the candidate.'
        }
    }

    $logsRepo = Join-Path $root 'build/candidate-log-query'
    Push-Location -LiteralPath $logsRepo
    try {
        $logsTag = 'v' + $logs[0].version
        $exactTag = git describe --tags --exact-match HEAD
        if ($LASTEXITCODE -or $exactTag -cne $logsTag) { throw 'The log query checkout must match the immutable Run Logs release.' }
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $logsSdk.Path
        Invoke-BuildTool cmake @('--preset','msvc-release')
        Invoke-BuildTool cmake @('--build','--preset','msvc-release','--target','plugin_runtime_log_query')
    } finally {
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $candidateSdk.Path
        Pop-Location
    }
    $query = Join-Path $logsRepo 'build/msvc-release/bin/plugin_runtime_log_query.exe'
    # 只运行隔离诊断。按提交取得 UI 及其契约，未发布的重建包只能在本次作业使用。
    function Get-ProbeSources([string]$Project, [string]$Revision) {
        $path = Join-Path $work $Project
        Invoke-BuildTool git @('init','--quiet',$path)
        Invoke-BuildTool git @('-C',$path,'fetch','--quiet','--depth=1','--no-tags',"https://github.com/03PIE-Eve/$Project.git",$Revision)
        Invoke-BuildTool git @('-C',$path,'checkout','--quiet','--detach','FETCH_HEAD')
        $sha = git -C $path rev-parse HEAD
        if ($LASTEXITCODE -ne 0 -or $sha -cne $Revision) { throw "Unexpected UI trial source $Project" }
    }
    $previousToken = $env:GH_TOKEN
    try {
        $env:GH_TOKEN = ''
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $logsSdk.Path
        if ($logsVersion -cne '2.2.0') { throw 'Unexpected UI SDK version' }
        Get-ProbeSources 'Loom-AI-Contracts' '3f30adb71339e13ea187e347de3cace7087556d8'
        Get-ProbeSources 'Loom-AI-UI' '24fd43c77bc73dc08892f9e98e07acbbcf441592'
        $env:LOOM_AI_CONTRACTS = Join-Path $work 'ai'
        $aiSrc = Join-Path $work 'Loom-AI-Contracts'
        $aiBin = Join-Path $work 'ai-build'
        Invoke-BuildTool cmake @('-S',$aiSrc,'-B',$aiBin,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release',"-DCMAKE_PREFIX_PATH=$($logsSdk.Path);$env:PLUGIN_RUNTIME_QT5152_ROOT")
        Invoke-BuildTool cmake @('--install',$aiBin,'--prefix',$env:LOOM_AI_CONTRACTS)
        Push-Location -LiteralPath (Join-Path $work 'Loom-AI-UI')
        try {
            Invoke-BuildTool cmake @('--preset','msvc-release','-DBUILD_TESTING=OFF')
            Invoke-BuildTool cmake @('--build','--preset','msvc-release','--parallel','3')
            $probeUiArchive = (Get-Item 'build/msvc-release/loom_ai_ui.pluginpkg').FullName
            $probeUiRelease = Get-Content -LiteralPath 'build/msvc-release/plugin-release.json' -Raw | ConvertFrom-Json
            $digest = (Get-FileHash -LiteralPath $probeUiArchive).Hash.ToLowerInvariant()
            if ($probeUiRelease.workbenchVersion -cne '2.2.0' -or $probeUiRelease.workbenchContract -cne '9' -or
                $probeUiRelease.version -cne '0.14.3' -or $probeUiRelease.asset.sha256 -cne $digest) {
                throw 'Unexpected trial UI archive'
            }
            Write-Host "TRIAL UI source=24fd43c77bc73dc08892f9e98e07acbbcf441592 version=0.14.3 sha256=$digest"
        } finally { Pop-Location }
    } finally {
        $env:GH_TOKEN = $previousToken
        $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $candidateSdk.Path
    }


}

# GitHub runs Windows jobs as administrators with UAC disabled. Give the desktop worker a real
# standard account and read access to the checkout, installer, release lock and query binary.
$userName = 'WbSmoke' + [guid]::NewGuid().ToString('N').Substring(0,8)
$password = ConvertTo-SecureString ('L!' + [guid]::NewGuid().ToString('N') + 'a9') -AsPlainText -Force
$user = New-LocalUser -Name $userName -Password $password -AccountNeverExpires
try {
    if (!(Get-LocalGroupMember -SID 'S-1-5-32-545' | Where-Object { $_.Sid -eq $user.Sid })) {
        Add-LocalGroupMember -SID 'S-1-5-32-545' -Member $user
    }
    Start-Service seclogon
    $acl = Get-Acl -LiteralPath $root
    $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new($user.Sid, 'ReadAndExecute', 'ContainerInherit,ObjectInherit', 'None', 'Allow'))
    Set-Acl -LiteralPath $root -AclObject $acl
    $credential = [pscredential]::new("$env:COMPUTERNAME\$userName",$password)
    if ($SourceRehearsal) {
        $fresh = $candidate.Clone()
        $fresh.Remove('PreviousInstaller')
        $fresh.Remove('PreviousInstallerSha256')
        $fresh.DefaultInstallLocation = $true
        $fresh.VerifyConfigurationRemoval = $true
        Invoke-CandidateSmoke $fresh $run 'fresh-install' $credential
        Invoke-CandidateSmoke $candidate $run 'managed-upgrade' $credential
    } else {
        $candidate.LogQuery = $query
        $candidate.ReleaseLock = $releaseLock
        $candidate.SmokeCredential = $credential
        $candidate.VerifyConfigurationRemoval = $true
        & (Join-Path $PSScriptRoot 'test-platform-release-candidate.ps1') @candidate
    }
} finally { Remove-LocalUser -SID $user.Sid }
