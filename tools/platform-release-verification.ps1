# Shared by the candidate verification runner and the platform installer publisher.
$platformReleaseRequiredTests = @(
    'platform.offline_inspection_staged'
    'platform.staged_bundles'
    'platform.workspace_recovery'
    'platform.bundled_trial_startup'
    'platform.bundled_confirmed_logs_recovery'
    'platform.bundled_update_state'
    'platform.update_handoff'
)

function Test-PlatformReleaseDigest($Value) {
    return $Value -is [string] -and $Value -cmatch '\A[0-9a-f]{64}\z'
}

$officialPlatformRelease = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $PSScriptRoot '../app/plugin_workbench/bundles/platform-release.json') | ConvertFrom-Json
$platformRepository = ([uri]$officialPlatformRelease.repository).AbsolutePath.Trim('/')
$platformManifestType = 'application/vnd.plugin-runtime.platform-release+json'
$platformProductId = $officialPlatformRelease.productId
$platformVersionPattern = '(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}'
$platformInitialReleaseTag = 'v1.0.0'

function Assert-PlatformReleaseSourceConfigured {
    $id = $officialPlatformRelease.repositoryId
    if ($officialPlatformRelease.formatVersion -ne 2 -or
        ($id -isnot [int] -and $id -isnot [long]) -or $id -le 0) {
        throw 'Configure the official platform release source with its verified GitHub repository ID.'
    }
}

# GitHub can keep a starter out of the release's embedded assets array. Check membership
# in the separately fetched list as well as the latest asset detail before any deletion.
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
function Test-PlatformAssetSize($Size) {
    return ($Size -is [int] -or $Size -is [long]) -and $Size -gt 0 -and $Size -le 512MB
}

function Assert-PlatformManifest($Manifest, [string]$Tag) {
    if ($Manifest.schemaVersion -isnot [long] -and $Manifest.schemaVersion -isnot [int] -or
        $Manifest.schemaVersion -ne 1 -or $Manifest.productId -cne $platformProductId -or
        $Manifest.version -isnot [string] -or $Manifest.version -cnotmatch "\A$platformVersionPattern\z" -or
        "v$($Manifest.version)" -cne $Tag -or $Manifest.kind -cne 'installer' -or $Manifest.platform -cne 'windows-x64' -or
        !(Test-PlatformAssetSize $Manifest.asset.size) -or !(Test-PlatformReleaseDigest $Manifest.asset.sha256)) {
        throw "Invalid Windows installer manifest for $Tag."
    }
}

# Release assets are public. Never forward credentials to the signed storage redirect.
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

# A failed or incomplete query cannot authorize the first-release path. Ignore unrelated releases,
# but if an official release advertises this protocol, require an unambiguous and valid asset set.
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
    # StageDefaultPlugins consumes lock records in the order of the platform default roles.
    for ($i = 0; $i -lt $DefaultPlugins.Count; $i++) {
        $record = $lock.bundles[$i]
        $plugin = $DefaultPlugins[$i]
        if ($plugin.role -cne $record.role -or $plugin.archive -cne $record.archive -or
            $record.version -isnot [string] -or $record.version -cnotmatch "\A$platformVersionPattern\z" -or
            !(Test-PlatformReleaseDigest $record.sha256)) {
            throw "The verification report has an invalid lock record for $($plugin.role)."
        }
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
