<#
.SYNOPSIS
离线检验候选报告、JUnit 结果以及模拟的 GitHub 元数据，测试不需要凭据。
.OUTPUTS
验证完成消息，意外放行或拒绝时抛出异常。
#>
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../tools/platform-release-verification.ps1')
. (Join-Path $PSScriptRoot '../tools/installer-recovery.ps1')

$defaults = (Get-Content -LiteralPath (Join-Path $PSScriptRoot '../app/plugin_workbench/bundles/default-plugins.json') `
    -Raw -Encoding UTF8 | ConvertFrom-Json).plugins
$reportPath = [IO.Path]::GetTempFileName()
$expected = @{
    ReportPath = $reportPath
    Tag = 'v1.0.2'
    Commit = 'a' * 64
    Contract = '6'
    InstallerSize = 17
    InstallerSha256 = 'a' * 64
    DefaultPlugins = $defaults
}
$fixture = @{
    formatVersion = 3
    tag = $expected.Tag
    commit = $expected.Commit
    workbenchContract = $expected.Contract
    installer = @{ size = $expected.InstallerSize; sha256 = $expected.InstallerSha256 }
    installationMode = 'managed-upgrade'
    previousInstaller = @{ tag = 'v1.0.1'; size = 32; sha256 = 'b' * 64 }
    managedUpgradeRehearsal = $null
    pluginLock = @{ formatVersion = 2; bundles = @($defaults | ForEach-Object {
        @{ role = $_.role; archive = $_.archive; version = '1.0.0'; sha256 = 'c' * 64 }
    }) }
    tests = @($platformReleaseRequiredTests | ForEach-Object { @{ name = $_; status = 'passed' } })
    logQuerySha256 = 'd' * 64
    installerSmoke = 'passed'
    recovery = @{ fresh = '1' * 64; upgrade = '2' * 64 }
}
$validJson = $fixture | ConvertTo-Json -Depth 8

<#
.SYNOPSIS
验证报告字段的单次修改会触发指定拒绝原因。
.PARAMETER Case
用于诊断的用例名称。
.PARAMETER Change
修改报告对象的脚本块。
.PARAMETER ExpectedError
预期错误内容。
.PARAMETER Json
初始报告文本。
.PARAMETER Arguments
核验报告时的预期安装器信息。
.OUTPUTS
无。错误原因不符时终止测试。
#>
function Assert-Refused([string]$Case, [scriptblock]$Change, [string]$ExpectedError,
                        [string]$Json = $validJson, [hashtable]$Arguments = $expected) {
    $sample = $Json | ConvertFrom-Json
    & $Change $sample
    [IO.File]::WriteAllText($reportPath, ($sample | ConvertTo-Json -Depth 8))
    try {
        Assert-PlatformReleaseVerification @Arguments
    } catch {
        if ($_.Exception.Message -notlike "*$ExpectedError*") { throw }
        return
    }
    throw "Unexpectedly accepted report case: $Case"
}

<#
.SYNOPSIS
要求传入操作抛出包含预期文本的异常。
.PARAMETER Action
待验证的操作。
.PARAMETER Message
预期的错误内容。
.OUTPUTS
无。意外成功或错误内容不符时终止测试。
#>
function Assert-Rejected([scriptblock]$Action, [string]$Message) {
    try { $null = & $Action }
    catch {
        if ($_.Exception.Message -notlike "*$Message*") { throw }
        return
    }
    throw "Expected rejection: $Message"
}

<#
.SYNOPSIS
只使用随机临时目录核对安装和回退的摘要、损坏保护、启停声明与终态判据。
.OUTPUTS
无。损坏数据被接收、已有数据被改写或证据不完整时失败。
#>
function Test-RecoveryEvidence {
    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('loom-upgrade-' + [guid]::NewGuid().ToString('N'))
    $null = New-Item -ItemType Directory -Path $temporary
    try {
        $workspace = (New-Item -ItemType Directory -Path (Join-Path $temporary 'workspace')).FullName
        $session = Join-Path $workspace 'session.yaml'
        [IO.File]::WriteAllText($session, '{"formatVersion":1,"plugins":[]}')
        $data = New-RecoveryWorkspace $workspace
        $inspection = @{ workspace = @{ status='read'; entries = @(
            [pscustomobject]@{ path='active'; pluginId='test.document'; module='test.notes'; disabled=$false }
            [pscustomobject]@{ path='paused'; pluginId='test.document'; module='test.notes'; disabled=$true }
        ) } }
        Assert-RecoveryWorkspace $workspace $data $inspection
        $inspection.workspace.entries[1].disabled = $false
        Assert-Rejected { Assert-RecoveryWorkspace $workspace $data $inspection } '启用状态'
        $snapshot = Get-RecoveryTreeDigest $workspace
        $backup = Join-Path $temporary 'backup'
        Copy-RecoveryTree $workspace $backup $snapshot
        $restored = Join-Path $temporary 'restored'
        Copy-RecoveryTree $backup $restored $snapshot
        Assert-RecoveryWorkspace $restored $data
        $draft = Join-Path $restored 'recovery.draft'
        [IO.File]::WriteAllText($draft, 'new text')
        Assert-Rejected { Assert-RecoveryWorkspace $restored $data } '草稿'
        Assert-Rejected { Copy-RecoveryTree $backup $restored $snapshot } '目标非空'
        if ([IO.File]::ReadAllText($draft) -cne 'new text') { throw '备份覆盖了新工作区。' }
        [IO.File]::WriteAllText((Join-Path $backup 'session.yaml'), 'damaged')
        $refused = Join-Path $temporary 'refused'
        Assert-Rejected { Copy-RecoveryTree $backup $refused $snapshot } '备份已变化'
        if (Test-Path -LiteralPath $refused) { throw '损坏的备份形成半提交工作区。' }
        Assert-InstallerDigest $session $data.session
        Assert-Rejected { Assert-InstallerDigest $session $data.draft } '安装器摘要'
        $path = Join-Path $temporary 'recovery.json'
        $proof = @{
            formatVersion=1; installerSha256='a'*64; previousInstallerSha256='b'*64; data=$data
            baseline=@{host='c'*64; system='d'*64; workspace=$snapshot; profile='e'*64}
            candidate=@{host='f'*64; system='1'*64}; incompatible='9'*64
            steps=@{backup='verified'; upgrade='preserved'; candidate='opened'; damagedCandidate='rejected'
                repair='restored'; uninstall='preserved'; directDowngrade='blocked'; rollback='reopened'; final='uninstalled'}
        }
        [IO.File]::WriteAllText($path, ($proof | ConvertTo-Json -Depth 5))
        $null = Get-VerifiedRecoveryDigest $path ('a'*64) ('b'*64)
        $null = Get-VerifiedRecoveryDigest $path ('b'*64) -Rehearsal
        Assert-Rejected { Get-VerifiedRecoveryDigest $path ('b'*64) ('a'*64) } '错误的安装器'
        $proof.steps.Remove('rollback')
        [IO.File]::WriteAllText($path, ($proof | ConvertTo-Json -Depth 5))
        Assert-Rejected { Get-VerifiedRecoveryDigest $path ('a'*64) ('b'*64) } '终态'
        $proof.previousInstallerSha256 = $null
        $proof.steps.cleanReinstall = 'reopened'
        [IO.File]::WriteAllText($path, ($proof | ConvertTo-Json -Depth 5))
        $null = Get-VerifiedRecoveryDigest $path ('a'*64)
    } finally {
        Remove-Item -LiteralPath $temporary -Recurse -Force
    }
}
try {
    Test-RecoveryEvidence
    $item = '<testcase name="host.continuity" status="run"/>'
    [IO.File]::WriteAllText($reportPath, "<testsuite>$item</testsuite>")
    $validated = @(Get-PlatformRequiredTestResults $reportPath @('host.continuity'))
    if ($validated.Count -ne 1 -or $validated[0].status -cne 'passed') { throw 'Expected a passing test.' }
    Assert-Rejected { Get-PlatformRequiredTestResults $reportPath } 'Required release test'
    foreach ($bad in @("$item$item", '<testcase name="host.continuity" status="notrun"/>',
        '<testcase name="host.continuity" status="run"><skipped/></testcase>',
        '<testcase name="host.continuity" status="run"><failure/></testcase>')) {
        [IO.File]::WriteAllText($reportPath, "<testsuite>$bad</testsuite>")
        Assert-Rejected { Get-PlatformRequiredTestResults $reportPath @('host.continuity') } 'Required release test'
    }

    [IO.File]::WriteAllText($reportPath, $validJson)
    $verified = Assert-PlatformReleaseVerification @expected
    $officialPlatformRelease.repositoryId = 0
    Assert-Rejected { Get-PlatformBaseline { throw 'Unexpected GitHub request without a bound repository.' } } 'verified GitHub repository ID'
    $officialPlatformRelease.repositoryId = 9914251
    $repo = @{ id = $officialPlatformRelease.repositoryId; full_name = $platformRepository }
    $stable = @{ id = 4; tag_name = 'v1.0.1'; draft = $false; prerelease = $false; immutable = $true }
    $other = $stable.Clone()
    $other.id = 3
    $other.tag_name = 'v1.0.0'
    $descriptor = @{ name = 'any-index.bin'; content_type = $platformManifestType; state = 'uploaded' }
    $payload = @{ name = 'arbitrary-download'; content_type = 'application/octet-stream'; state = 'uploaded'; size = 32; digest = 'sha256:' + ('b' * 64) }
    $manifest = @{ schemaVersion = 1; productId = $platformProductId; kind = 'installer'; platform = 'windows-x64'
        version = '1.0.1'; asset = @{ size = 32; sha256 = 'b' * 64 } }
    $releases = @($other, $stable)
    $attachments = @($descriptor, $payload)
    $read = { param($endpoint)
        switch ($endpoint) {
            '' { return $repo }
            '/releases?per_page=100&page=1' { return $releases }
            '/releases/4/assets?per_page=100&page=1' { return $attachments }
            '/releases/3/assets?per_page=100&page=1' { return @($payload) }
            default { throw "Unexpected endpoint $endpoint." }
        }
    }
    $readBody = { param($release,$asset) if ($asset.name -cne $descriptor.name) { throw 'Wrong descriptor.' }; return $manifest }
    $official = Get-PlatformBaseline $read $readBody
    Assert-PlatformReleaseBaseline $verified $official $expected.Tag
    $payload.name = 'Workbench-v1.0.1.exe'
    $manifest.productId = 'dfa2e19e-ceed-4b0b-9f46-13c59d196dcb'
    if (Get-PlatformBaseline $read $readBody) { throw 'Installer name changed the product identity.' }
    $manifest.productId = $platformProductId
    $manifest.platform = 'linux-x64'
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'Invalid Windows'
    $manifest.platform = 'windows-x64'
    $attachments += $payload.Clone()
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'ambiguous published installer'
    $attachments = @($descriptor,$payload)
    $payload.size++
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'published installer'
    $payload.size--
    $payload.digest = 'sha256:' + ('a' * 64)
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'published installer'
    $payload.digest = 'sha256:' + ('b' * 64)
    $attachments += $descriptor.Clone()
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'Ambiguous published platform manifest'
    $attachments = @($descriptor,$payload)
    $before = $verified.tag
    $verified.tag = 'v1.0.0'
    Assert-Rejected { Assert-PlatformReleaseBaseline $verified $official $expected.Tag } 'official platform baseline'
    $verified.tag = $before

    $releases = @($other)
    Assert-PlatformReleaseBaseline $null (Get-PlatformBaseline $read $readBody) $platformInitialReleaseTag
    Assert-Rejected { Assert-PlatformReleaseBaseline $null $official $platformInitialReleaseTag } 'official platform baseline'
    Assert-Rejected { Assert-PlatformReleaseBaseline $null $null $expected.Tag } 'first release'
    Assert-Rejected { Assert-PlatformReleaseBaseline $verified $null $platformInitialReleaseTag } 'official platform baseline'
    $repo.id = 1
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'Unexpected platform repository'
    $repo.id = $officialPlatformRelease.repositoryId
    $draft = $stable.Clone()
    $draft.draft = $true
    $releases = @(1..100 | ForEach-Object { $draft })
    Assert-Rejected { Get-PlatformBaseline $read $readBody } 'page=2'
    $pageTwo = { param($endpoint)
        if ($endpoint -ceq '/releases?per_page=100&page=2') { return $stable }
        & $read $endpoint
    }
    Assert-PlatformReleaseBaseline $verified (Get-PlatformBaseline $pageTwo $readBody) $expected.Tag
    Assert-Refused 'other commit' { param($r) $r.commit = '1' * 64 } 'release commit'
    Assert-Refused 'other tag' { param($r) $r.tag = 'v1.0.3' } 'release commit'
    Assert-Refused 'other contract' { param($r) $r.workbenchContract = '5' } 'release commit'
    Assert-Refused 'repacked installer' { param($r) $r.installer.sha256 = 'c' * 64 } 'release commit'
    Assert-Refused 'same baseline version' { param($r) $r.previousInstaller.tag = $r.tag } 'previous installer'
    Assert-Refused 'same baseline bytes' { param($r) $r.previousInstaller.sha256 = $r.installer.sha256 } 'previous installer'
    Assert-Refused 'query digest missing' { param($r) $r.logQuerySha256 = '' } 'log query'
    Assert-Refused 'missing lock record' { param($r) $r.pluginLock.bundles = @() } 'complete default plugin set'
    Assert-Refused 'wrong lock archive' { param($r) $r.pluginLock.bundles[0].archive = 'other.pluginpkg' } 'lock record'
    Assert-Refused 'missing required test' { param($r) $r.tests = @($r.tests[0]) } 'CTest'
    Assert-Refused 'test counted twice' { param($r) $r.tests[1] = $r.tests[0] } 'one passing result'
    Assert-Refused 'test failed' { param($r) $r.tests[0].status = 'failed' } 'one passing result'
    Assert-Refused 'missing recovery' { param($r) $r.PSObject.Properties.Remove('recovery') } 'recovery evidence'
    Assert-Refused 'reused recovery' { param($r) $r.recovery.upgrade = $r.recovery.fresh } 'recovery evidence'
    Assert-Refused 'installer smoke failed' { param($r) $r.installerSmoke = 'failed' } 'installer smoke'
    Assert-Refused 'missing installation mode' { param($r) $r.installationMode = $null } 'installation mode'
    Assert-Refused 'missing baseline for upgrade' { param($r) $r.previousInstaller = $null } 'previous installer'
    $initial = $validJson | ConvertFrom-Json
    $initial.tag = $platformInitialReleaseTag
    $initial.installationMode = 'first-install'
    $initial.previousInstaller = $null
    $initial.managedUpgradeRehearsal = 'passed'
    $initialJson = $initial | ConvertTo-Json -Depth 8
    $firstExpected = $expected.Clone()
    $firstExpected.Tag = $initial.tag
    [IO.File]::WriteAllText($reportPath, $initialJson)
    $firstBaseline = Assert-PlatformReleaseVerification @firstExpected
    Assert-PlatformReleaseBaseline $firstBaseline $null $firstExpected.Tag
    Assert-Refused 'missing rehearsal' { param($r) $r.managedUpgradeRehearsal = $null } 'managed upgrade rehearsal' $initialJson $firstExpected
    Assert-Refused 'missing explicit null baseline' { param($r) $r.PSObject.Properties.Remove('previousInstaller') } 'null previous installer' $initialJson $firstExpected
    Assert-Refused 'baseline in first installation' { param($r) $r.previousInstaller = $verified } 'null previous installer' $initialJson $firstExpected
    $draft = @{id=77; draft=$true; immutable=$false; prerelease=$false; published_at=$null; tag_name='sdk-v1.0.0'; target_commitish=$expected.Commit}
    $starter = @{id=99; name='accepted.zip'; state='starter'; digest=$null; size=6551851}
    $retry = { param($d,$list,$detail,$id)
        Assert-PlatformUploadRetry $d 77 'sdk-v1.0.0' $expected.Commit $list $detail $id @('accepted.zip')
    }
    & $retry $draft @($starter) $starter 99
    Assert-Rejected { & $retry $draft @() $starter 99 } 'specified digestless starter'
    Assert-Rejected { & $retry $draft @($starter,$starter) $starter 99 } 'specified digestless starter'
    Assert-Rejected { & $retry $draft @($starter) $starter 100 } 'specified digestless starter'
    foreach ($field in 'state','digest','name') {
        $changed = $starter.Clone()
        $changed[$field] = @{state='uploaded'; digest='sha256:'+('a'*64); name='someone-else.zip'}[$field]
        Assert-Rejected { & $retry $draft @($starter) $changed 99 } 'specified digestless starter'
        Assert-Rejected { & $retry $draft @($changed) $changed 99 } 'specified digestless starter'
    }
    foreach ($field in 'id','tag_name','target_commitish','immutable','draft','published_at') {
        $changed = $draft.Clone()
        $changed[$field] = @{id=78; tag_name='other'; target_commitish='other'; immutable=$true; draft=$false; published_at='now'}[$field]
        Assert-Rejected { & $retry $changed @($starter) $starter 99 } 'same unpublished draft'
    }
    Write-Output 'Platform release verification report tests passed.'
} finally {
    Remove-Item -LiteralPath $reportPath -Force
}
