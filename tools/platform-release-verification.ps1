<#
.SYNOPSIS
为候选验收与正式发布共用一份必测清单及制品验证规则。
.OUTPUTS
通过点源加载导入变量和验证函数。
#>

$platformReleaseRequiredTests = @(
    'host.continuity'
    'host.continuity_direct'
    'host.continuity_cycles'
    'host.lifecycle'
    'host.live_update'
    'extensions.package_companions'
    'mk_a.simple'
    'mk_a.dynamic'
    'mk_a.failed_activation'
    'platform.configuration_cleanup'
    'platform.configured_default_plugins'
    'platform.generic_payload'
    'platform.host_workspace'
    'platform.host_suite'
    'platform.install_journal'
    'platform.desktop_selection_restart'
    'p3.store_qt_interrupted_save'
    'platform.release_verification_report'
    'platform.desktop_extensions'
    'platform.desktop_lifecycle'
    'platform.offline_inspection_staged'
    'platform.staged_bundles'
    'platform.workspace_recovery'
    'platform.bundled_trial_startup'
    'platform.bundled_confirmed_logs_recovery'
    'platform.bundled_update_state'
    'platform.update_handoff'
)

<#
.SYNOPSIS
核对独立源码联调与正式安装候选共用的 CTest 结果。某项缺失、重复或被跳过均视作失败。
.PARAMETER TestXml
本次 CTest 生成的 JUnit 报告路径。
.PARAMETER Required
本次必须通过的用例名称，默认使用完整平台验收清单。
.OUTPUTS
逐项输出已核验的测试名和状态。
#>
function Get-PlatformRequiredTestResults([string]$TestXml, [string[]]$Required = $platformReleaseRequiredTests) {
    [xml]$results = Get-Content -LiteralPath $TestXml -Raw
    $cases = $results.SelectNodes('//testcase')
    foreach ($name in $Required) {
        $matchingCases = @($cases | Where-Object { $_.GetAttribute('name') -ceq $name })
        if ($matchingCases.Count -ne 1 -or $matchingCases[0].GetAttribute('status') -cne 'run' -or
            $matchingCases[0].SelectSingleNode('failure|error|skipped')) {
            throw "Required release test did not pass: $name"
        }
        @{ name = $name; status = 'passed' }
    }
}

<#
.SYNOPSIS
检查规范的小写 SHA-256 摘要。
.PARAMETER Value
待验证值。
.OUTPUTS
布尔值。
#>
function Test-PlatformReleaseDigest($Value) {
    return $Value -is [string] -and $Value -cmatch '\A[0-9a-f]{64}\z'
}

$officialPlatformRelease = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot '../app/plugin_workbench/bundles/platform-release.json') | ConvertFrom-Json
$platformRepository = ([uri]$officialPlatformRelease.repository).AbsolutePath.Trim('/')
$platformManifestType = 'application/vnd.plugin-runtime.platform-release+json'
$platformProductId = $officialPlatformRelease.productId
$platformVersionPattern = '(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}'
$platformInitialReleaseTag = 'v1.0.0'

<#
.SYNOPSIS
要求正式发行来源包含已验证的仓库身份。
.OUTPUTS
无。缺少身份时抛出异常。
#>
function Assert-PlatformReleaseSourceConfigured {
    $id = $officialPlatformRelease.repositoryId
    if ($officialPlatformRelease.formatVersion -ne 2 -or
        ($id -isnot [int] -and $id -isnot [long]) -or $id -le 0) {
        throw 'Configure the official platform release source with its verified GitHub repository ID.'
    }
}

<#
.SYNOPSIS
重试前同时核实草稿、独立附件列表和详情，仅允许未完成且无摘要的原附件。
.PARAMETER Draft
待重试的未发布草稿。
.PARAMETER ReleaseId
目标发行编号。
.PARAMETER Tag
预期版本标签。
.PARAMETER Commit
预期提交。
.PARAMETER Listed
另行读取的完整附件列表。
.PARAMETER Asset
待重试附件的最新详情。
.PARAMETER RetryId
要重试的附件编号。
.PARAMETER ExpectedNames
本次允许上传的文件名。
.OUTPUTS
无。条件不满足时拒绝重试。
#>
function Assert-PlatformUploadRetry($Draft, [long]$ReleaseId, [string]$Tag, [string]$Commit,
        [object[]]$Listed, $Asset, [long]$RetryId, [string[]]$ExpectedNames) {
    if ($ReleaseId -le 0 -or $Draft.id -ne $ReleaseId -or $Draft.draft -ne $true -or $Draft.prerelease -ne $false -or
        $Draft.immutable -eq $true -or $Draft.published_at -or $Draft.tag_name -cne $Tag -or $Draft.target_commitish -cne $Commit) {
        throw 'The upload retry requires the same unpublished draft, tag and commit.'
    }
    $members = @($Listed | Where-Object { $_.id -eq $RetryId -or $_.name -ceq $Asset.name })
    if ($RetryId -le 0 -or $members.Count -ne 1 -or $members[0].id -ne $RetryId -or $Asset.id -ne $RetryId -or
        $Asset.name -cnotin $ExpectedNames -or $Asset.name -cne $members[0].name -or
        $members[0].state -cne 'starter' -or $Asset.state -cne 'starter' -or
        $null -ne $members[0].digest -or $null -ne $Asset.digest) {
        throw 'Only the specified digestless starter of this draft can be retried.'
    }
}
<#
.SYNOPSIS
校验下载大小为正整数且未超出发行上限。
.PARAMETER Size
附件字节数。
.OUTPUTS
布尔值。
#>
function Test-PlatformAssetSize($Size) {
    return ($Size -is [int] -or $Size -is [long]) -and $Size -gt 0 -and $Size -le 512MB
}

<#
.SYNOPSIS
核对发行清单的产品、版本、安装平台和摘要。
.PARAMETER Manifest
已解析的公开清单。
.PARAMETER Tag
期望的发行标签。
.OUTPUTS
无。清单不匹配时抛出异常。
#>
function Assert-PlatformManifest($Manifest, [string]$Tag) {
    if ($Manifest.schemaVersion -isnot [long] -and $Manifest.schemaVersion -isnot [int] -or
        $Manifest.schemaVersion -ne 1 -or $Manifest.productId -cne $platformProductId -or
        $Manifest.version -isnot [string] -or $Manifest.version -cnotmatch "\A$platformVersionPattern\z" -or
        "v$($Manifest.version)" -cne $Tag -or $Manifest.kind -cne 'installer' -or $Manifest.platform -cne 'windows-x64' -or
        !(Test-PlatformAssetSize $Manifest.asset.size) -or !(Test-PlatformReleaseDigest $Manifest.asset.sha256)) {
        throw "Invalid Windows installer manifest for $Tag."
    }
}

<#
.SYNOPSIS
无凭据地获取公开附件，校验跳转目标、大小和散列后解析。
.PARAMETER Release
包含标签的发行对象。
.PARAMETER Asset
已选中的清单附件。
.OUTPUTS
解析后的清单对象。
#>
function Read-PublishedManifest($Release, $Asset) {
    if (!(Test-PlatformAssetSize $Asset.size) -or $Asset.size -gt 64KB -or
        $Asset.digest -cnotmatch '\Asha256:[0-9a-f]{64}\z') { throw 'Invalid published manifest metadata.' }
    $url = [uri]$Asset.browser_download_url
    $prefix = "/$platformRepository/releases/download/$($Release.tag_name)/"
    if ($url.Scheme -ne 'https' -or $url.Host -ne 'github.com' -or !$url.IsDefaultPort -or $url.UserInfo -or
        $url.Query -or $url.Fragment -or !$url.AbsolutePath.StartsWith($prefix, [StringComparison]::Ordinal) -or
        $url.AbsolutePath.Substring($prefix.Length) -notmatch '^[^/]+$') { throw 'Untrusted published manifest URL.' }
    Add-Type -AssemblyName System.Net.Http
    $handler = [Net.Http.HttpClientHandler]::new()
    $handler.AllowAutoRedirect = $false
    $client = [Net.Http.HttpClient]::new($handler)
    $client.DefaultRequestHeaders.UserAgent.ParseAdd('Workbench-Release-Verification/1')
    $client.MaxResponseContentBufferSize = 65536
    try {
        for ($hop = 0; $hop -lt 4; $hop++) {
            $response = $client.GetAsync($url).GetAwaiter().GetResult()
            try {
                if ([int]$response.StatusCode -in 301,302,303,307,308) {
                    $url = [uri]::new($url, $response.Headers.Location)
                    if ($url.Scheme -ne 'https' -or !$url.IsDefaultPort -or $url.UserInfo -or
                        $url.Host -notin 'github.com','release-assets.githubusercontent.com','objects.githubusercontent.com') {
                        throw 'Untrusted published manifest redirect.'
                    }
                    continue
                }
                $null = $response.EnsureSuccessStatusCode()
                $bytes = $response.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
                $hasher = [Security.Cryptography.SHA256]::Create()
                try { $hash = [BitConverter]::ToString($hasher.ComputeHash($bytes)).Replace('-','').ToLowerInvariant() }
                finally { $hasher.Dispose() }
                if ($bytes.Length -ne $Asset.size -or "sha256:$hash" -cne $Asset.digest) { throw 'Published manifest content changed.' }
                return ([Text.UTF8Encoding]::new($false,$true).GetString($bytes) | ConvertFrom-Json -ErrorAction Stop)
            } finally { $response.Dispose() }
        }
        throw 'Too many published manifest redirects.'
    } finally { $client.Dispose() }
}

<#
.SYNOPSIS
查找最新的正式安装器。查询不完整或存在歧义时拒绝推断为首次发行。
.PARAMETER ReadEndpoint
按相对路径读取仓库元数据的回调。
.PARAMETER ReadManifest
取得已验证清单的回调，测试时可替换。
.OUTPUTS
正式安装器的标签、大小和摘要。尚无发行时返回空值。
#>
function Get-PlatformBaseline([scriptblock]$ReadEndpoint, [scriptblock]$ReadManifest = ${function:Read-PublishedManifest}) {
    Assert-PlatformReleaseSourceConfigured
    $repo = & $ReadEndpoint ''
    if ($repo.id -ne $officialPlatformRelease.repositoryId -or $repo.full_name -cne $platformRepository) { throw 'Unexpected platform repository.' }
    $latest = $null
    for ($page = 1; ; $page++) {
        $batch = @(& $ReadEndpoint "/releases?per_page=100&page=$page")
        foreach ($release in $batch) {
            if ($release.draft -isnot [bool] -or $release.prerelease -isnot [bool] -or
                $release.immutable -isnot [bool] -or $release.tag_name -isnot [string]) { throw 'Invalid GitHub release list.' }
            if ($release.draft -ne $false -or $release.prerelease -ne $false -or $release.immutable -ne $true -or
                $release.tag_name -cnotmatch "\Av$platformVersionPattern\z") { continue }
            if ($release.id -notmatch '^[1-9][0-9]*$') { throw 'Missing published release ID.' }
            $all = @(for ($n = 1; ; $n++) {
                $parts = @(& $ReadEndpoint "/releases/$($release.id)/assets?per_page=100&page=$n")
                $parts
                if ($parts.Count -lt 100) { break }
            })
            $descriptors = @($all | Where-Object content_type -ceq $platformManifestType)
            foreach ($entry in $all) {
                if ($entry.content_type -isnot [string] -or $entry.state -isnot [string]) { throw 'Invalid GitHub asset list.' }
            }
            if (!$descriptors.Count) { continue }
            if ($descriptors.Count -ne 1 -or $descriptors[0].state -cne 'uploaded') { throw 'Ambiguous published platform manifest.' }
            $manifest = & $ReadManifest $release $descriptors[0]
            if ($manifest.productId -isnot [string] -or !$manifest.productId) { throw 'Missing manifest product ID.' }
            if ($manifest.productId -cne $platformProductId) { continue }
            Assert-PlatformManifest $manifest $release.tag_name
            $installers = @($all | Where-Object { $_.state -ceq 'uploaded' -and $_.content_type -cne $platformManifestType -and
                $_.size -eq $manifest.asset.size -and $_.digest -ceq "sha256:$($manifest.asset.sha256)" })
            if ($installers.Count -ne 1) { throw "Missing or ambiguous published installer on $($release.tag_name)." }
            if (!$latest -or [version]$manifest.version -gt [version]$latest.tag.Substring(1)) {
                $latest = @{ tag = $release.tag_name; size = $manifest.asset.size; sha256 = $manifest.asset.sha256 }
            }
        }
        if ($batch.Count -lt 100) { return $latest }
    }
}

<#
.SYNOPSIS
验证上一安装器和发布时查询到的正式基线一致。
.PARAMETER Verified
候选验收时使用的基线。
.PARAMETER Official
发行渠道的当前基线。
.PARAMETER Tag
候选标签。
.OUTPUTS
无。基线变化或版本未递增时抛出异常。
#>
function Assert-PlatformReleaseBaseline($Verified, $Official, [string]$Tag) {
    if ($null -eq $Official) {
        if ($Tag -cne $platformInitialReleaseTag) { throw 'Only the first release may verify an installation without a published baseline.' }
        if ($null -ne $Verified) { throw 'The verified previous installer differs from the official platform baseline.' }
        return
    }
    if ($null -eq $Verified -or $Verified.tag -cne $Official.tag -or
        $Verified.size -ne $Official.size -or $Verified.sha256 -cne $Official.sha256 -or
        [version]$Verified.tag.Substring(1) -ge [version]$Tag.Substring(1)) {
        throw 'The verified previous installer differs from the official platform baseline.'
    }
}

<#
.SYNOPSIS
验证候选报告绑定的安装器、插件锁和每一项必测场景。
.PARAMETER ReportPath
候选验收报告路径。
.PARAMETER Tag
候选版本标签。
.PARAMETER Commit
已验证的源码提交。
.PARAMETER Contract
工作台契约号。
.PARAMETER InstallerSize
安装器字节数。
.PARAMETER InstallerSha256
安装器摘要。
.PARAMETER DefaultPlugins
按角色顺序排列的预装插件定义。
.OUTPUTS
报告中的上一安装器记录。首次安装时返回空值。
#>
function Assert-PlatformReleaseVerification([string]$ReportPath, [string]$Tag, [string]$Commit,
    [string]$Contract, [long]$InstallerSize, [string]$InstallerSha256, [object[]]$DefaultPlugins) {
    $report = Get-Content -LiteralPath $ReportPath -Raw -Encoding UTF8 -ErrorAction Stop |
        ConvertFrom-Json -ErrorAction Stop
    if ($report -isnot [pscustomobject] -or ($report.formatVersion -isnot [int] -and $report.formatVersion -isnot [long]) -or
        $report.formatVersion -ne 3 -or
        $Commit -cne $report.commit -or $Tag -cne $report.tag -or $report.workbenchContract -isnot [string] -or
        $Contract -cne $report.workbenchContract -or !(Test-PlatformAssetSize $report.installer.size) -or $InstallerSize -ne $report.installer.size -or
        $InstallerSha256 -cne $report.installer.sha256) {
        throw 'The verification report does not identify this release commit, contract and installer.'
    }
    $previous = $report.previousInstaller
    if (!(Test-PlatformReleaseDigest $report.logQuerySha256)) { throw 'The verification report must identify the log query tool.' }
    if ($report.installationMode -ceq 'first-install') {
        if ($Tag -cne $platformInitialReleaseTag -or !$report.PSObject.Properties['previousInstaller'] -or
            $null -ne $previous -or $report.managedUpgradeRehearsal -cne 'passed') {
            throw 'The first installation report requires an explicit null previous installer and a passing managed upgrade rehearsal.'
        }
    } elseif ($report.installationMode -ceq 'managed-upgrade') {
        if ($Tag -ceq $platformInitialReleaseTag -or $previous.tag -isnot [string] -or
            $previous.tag -cnotmatch "\Av$platformVersionPattern\z" -or
            [version]($previous.tag.Substring(1)) -ge [version]($Tag.Substring(1)) -or
            !(Test-PlatformAssetSize $previous.size) -or !(Test-PlatformReleaseDigest $previous.sha256) -or
            $InstallerSha256 -ceq $previous.sha256 -or $null -ne $report.managedUpgradeRehearsal) {
            throw 'The verification report must identify the previous installer used in the upgrade.'
        }
    } else {
        throw 'The verification report must identify the installation mode.'
    }
    $lock = $report.pluginLock
    if (($lock.formatVersion -isnot [int] -and $lock.formatVersion -isnot [long]) -or
        $lock.formatVersion -ne 2 -or $lock.bundles -isnot [array] -or
        $lock.bundles.Count -ne $DefaultPlugins.Count) {
        throw 'The verification report must contain the v2 lock for the complete default plugin set.'
    }
    # 装配时按预装角色顺序消费锁定记录。
    for ($i = 0; $i -lt $DefaultPlugins.Count; $i++) {
        $record = $lock.bundles[$i]
        $plugin = $DefaultPlugins[$i]
        if ($plugin.role -cne $record.role -or $plugin.archive -cne $record.archive -or
            $record.version -isnot [string] -or $record.version -cnotmatch "\A$platformVersionPattern\z" -or
            !(Test-PlatformReleaseDigest $record.sha256)) {
            throw "The verification report has an invalid lock record for $($plugin.role)."
        }
    }
    if (!(Test-PlatformReleaseDigest $report.recovery.fresh) -or !(Test-PlatformReleaseDigest $report.recovery.upgrade) -or
        $report.recovery.fresh -ceq $report.recovery.upgrade) {
        throw 'Expected distinct fresh and upgrade recovery evidence digests.'
    }
    if ($report.tests -isnot [array] -or $report.tests.Count -ne $platformReleaseRequiredTests.Count -or
        'passed' -cne $report.installerSmoke) {
        throw 'The verification report must include passing CTest and installer smoke results.'
    }
    foreach ($name in $platformReleaseRequiredTests) {
        $runs = @($report.tests | Where-Object { $name -ceq $_.name })
        if ($runs.Count -ne 1 -or 'passed' -cne $runs[0].status) {
            throw "The verification report must contain one passing result for $name."
        }
    }
    return $previous
}
