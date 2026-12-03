#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateLength(6, 69)]
    [ValidatePattern('\A(?:sdk-)?v(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}\z')]
    [string]$Tag,
    [Parameter(Mandatory)]
    [ValidatePattern('\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z')]
    [string]$Commit,
    [Parameter(Mandatory)]
    [string[]]$Path,
    [ValidatePattern('\A[A-Za-z0-9][A-Za-z0-9._/-]*\z')]
    [string]$Branch = 'main',
    [switch]$ValidateOnly,
    [switch]$ApiNoProxy,
    [switch]$UploadNoProxy,
    [ValidateRange(1, [long]::MaxValue)][long]$RetryUploadId,
    [string]$ManifestPath,
    [string]$VerificationReport
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'plugin-release-notes.ps1')
. (Join-Path $PSScriptRoot 'platform-release-verification.ps1')
$repository = $platformRepository
$repositoryId = $officialPlatformRelease.repositoryId
$repositoryUrl = $officialPlatformRelease.repository
$api = "https://api.github.com/repos/$repository"
Assert-PlatformReleaseSourceConfigured

function Read-CommitFile([string]$Name) {
    $lines = @(git -C $root show "${Commit}:$Name")
    if ($LASTEXITCODE -ne 0 -or !$lines.Count) { throw "Commit $Commit is missing $Name." }
    return $lines -join "`n"
}

function Read-SdkEntry($Archive, [string]$Name) {
    $entry = $Archive.GetEntry($Name)
    if (!$entry -or $entry.Length -lt 1 -or $entry.Length -gt 64KB) {
        throw "The SDK ZIP is missing a bounded $Name member."
    }
    $reader = [IO.StreamReader]::new($entry.Open(), [Text.UTF8Encoding]::new($false, $true))
    try { return $reader.ReadToEnd() }
    finally { $reader.Dispose() }
}

function Assert-SdkArchive([string]$ArchivePath, [string]$Version, [string]$Contract) {
    $archive = [IO.Compression.ZipFile]::OpenRead($ArchivePath)
    try {
        $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        foreach ($entry in $archive.Entries) {
            $name = ($entry.FullName -creplace '\\', '/').TrimEnd('/')
            if (!$name -or $name -match '[:\x00-\x1f]|(?:^|/)\.{1,2}(?:/|$)|^/|//' -or
                !$names.Add($name) -or (($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000) {
                throw 'The SDK ZIP contains an unsafe or duplicate entry.'
            }
        }
        $settings = Read-SdkEntry $archive 'lib/cmake/PluginRuntime/WorkbenchHostReleaseContract.cmake'
        $versionEntry = [regex]::Matches($settings, '(?m)^set\(WorkbenchHost_VERSION "([^"\r\n]+)"\)\r?$')
        $contractEntry = [regex]::Matches($settings, '(?m)^set\(WorkbenchHost_BUNDLE_CONTRACT "([^"\r\n]+)"\)\r?$')
        if ($versionEntry.Count -ne 1 -or $versionEntry[0].Groups[1].Value -cne $Version -or
            $contractEntry.Count -ne 1 -or $contractEntry[0].Groups[1].Value -cne $Contract) {
            throw 'The SDK ZIP version or bundle contract differs from the release commit.'
        }
        $compiler = Read-SdkEntry $archive 'sdk-build.json' | ConvertFrom-Json
        if ($compiler.vcToolsVersion -isnot [string] -or $compiler.vcToolsVersion -cnotmatch '\A[0-9]+\.[0-9]+\.[0-9]+\z') {
            throw 'The SDK ZIP must declare the exact MSVC toolset used for its build.'
        }
        if (!$archive.GetEntry('lib/cmake/PluginRuntime/PluginRuntimeConfig.cmake') -or !$archive.GetEntry('lib/cmake/WorkbenchHost/WorkbenchHostConfig.cmake')) {
            throw 'The SDK ZIP must contain the PluginRuntime and WorkbenchHost CMake packages.'
        }
        if (!$archive.GetEntry('share/PluginRuntime/workbench/tools/install-release-msvc.ps1')) {
            throw 'The SDK ZIP must contain the matching release toolchain installer.'
        }
    } finally {
        $archive.Dispose()
    }
}

function Get-GitHubCredential {
    if ($env:GH_TOKEN) { return $env:GH_TOKEN }
    if ($env:GITHUB_TOKEN) { return $env:GITHUB_TOKEN }
    $savedPrompt = $env:GIT_TERMINAL_PROMPT
    $savedInteractive = $env:GCM_INTERACTIVE
    try {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'Never'
        $request = @('protocol=https', 'host=github.com', "path=$repository.git", '', '') -join [Environment]::NewLine
        $credential = @($request | git -C $root credential fill)
        if ($LASTEXITCODE -ne 0) { throw 'Git Credential Manager could not supply a GitHub credential.' }
        $password = @($credential | Where-Object { $_.StartsWith('password=', [StringComparison]::Ordinal) })
        if ($password.Count -ne 1 -or $password[0].Length -le 9) { throw 'Git Credential Manager returned no GitHub token.' }
        return $password[0].Substring(9)
    } finally {
        $env:GIT_TERMINAL_PROMPT = $savedPrompt
        $env:GCM_INTERACTIVE = $savedInteractive
    }
}

function Read-GitHub([string]$Endpoint, [switch]$AllowMissing) {
    for ($attempt = 1; ; $attempt++) {
        try {
            $reply = Invoke-RestMethod -Uri "$api$Endpoint" @options -Method Get -SkipHttpErrorCheck -StatusCodeVariable status
            if ($status -eq 404 -and $AllowMissing) { return }
            if ($status -lt 200 -or $status -ge 300) { throw "GitHub GET $Endpoint returned HTTP $status." }
            if ($Endpoint -match '[?]per_page=' -and $reply -isnot [array]) { throw "Expected an array for $Endpoint." }
            return $reply
        } catch [System.Net.Http.HttpRequestException], [System.IO.IOException] {
            if ($attempt -ge 3) { throw }
            Start-Sleep -Seconds 2
        }
    }
}

function Assert-PushedCommit {
    $ref = Read-GitHub "/git/ref/heads/$branchPath"
    if ($ref.ref -cne "refs/heads/$Branch" -or $ref.object.type -cne 'commit' -or $ref.object.sha -cne $Commit) {
        throw "GitHub branch $Branch does not point at release commit $Commit."
    }
}

function Assert-TagCommit($Reference) {
    $target = $Reference.object
    if ($target.type -ceq 'tag' -and $target.sha -cmatch '\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z') {
        $target = (Read-GitHub "/git/tags/$($target.sha)").object
    }
    if ($Reference.ref -cne "refs/tags/$Tag" -or $target.type -cne 'commit' -or $target.sha -cne $Commit) {
        throw "GitHub tag $Tag does not point at release commit $Commit."
    }
}

function Find-Release {
    $release = Read-GitHub "/releases/tags/$Tag" -AllowMissing
    if ($release) { return $release }
    # An unpublished draft does not necessarily have a public tag lookup yet.
    for ($page = 1; ; $page++) {
        $batch = @(Read-GitHub "/releases?per_page=100&page=$page")
        $matches = @($batch | Where-Object { $_.tag_name -ceq $Tag })
        if ($matches.Count -gt 1) { throw "More than one GitHub Release uses $Tag." }
        if ($matches.Count -eq 1) { return $matches[0] }
        if ($batch.Count -lt 100) { return }
    }
}

function Assert-Assets($Release, [switch]$Complete, [switch]$Published) {
    $names = @($Release.assets | ForEach-Object { $_.name })
    if (($Complete -and $names.Count -ne $assets.Count) -or @($names | Select-Object -Unique).Count -ne $names.Count) {
        throw "GitHub Release $Tag has an unexpected asset set."
    }
    foreach ($remoteAsset in $Release.assets) {
        $local = $assets[$remoteAsset.name]
        if (!$local -or $remoteAsset.name -cne $local.Name -or $remoteAsset.state -cne 'uploaded' -or
            $remoteAsset.size -ne $local.Size -or $remoteAsset.digest -ine $local.Digest -or $remoteAsset.content_type -cne $local.MediaType) {
            throw "GitHub asset $($remoteAsset.name) differs from the verified local file."
        }
        if ($Published -and $remoteAsset.browser_download_url -cne "$repositoryUrl/releases/download/$Tag/$([uri]::EscapeDataString($local.Name))") {
            throw "GitHub returned an unexpected public URL for $($local.Name)."
        }
    }
}

function Assert-Draft($Release) {
    if ($Release.id -le 0 -or $Release.draft -ne $true -or $Release.prerelease -ne $false -or
        $Release.tag_name -cne $Tag -or $Release.target_commitish -cne $Commit) {
        throw "GitHub draft $Tag does not match the expected commit and release type."
    }
}

function Assert-PublishedRelease($Release) {
    if ($Release.draft -ne $false -or $Release.prerelease -ne $false -or $Release.immutable -ne $true -or
        $Release.tag_name -cne $Tag -or $Release.html_url -cne "$repositoryUrl/releases/tag/$Tag") {
        throw "GitHub Release $Tag must be published, stable, and immutable."
    }
    if (([string]$Release.body -creplace "\r\n?", "`n").Trim() -cne $notes) {
        throw "GitHub Release $Tag notes differ from CHANGELOG.md at $Commit."
    }
    Assert-Assets $Release -Complete -Published
    Assert-TagCommit (Read-GitHub "/git/ref/tags/$Tag")
}

$isSdk = $Tag.StartsWith('sdk-', [StringComparison]::Ordinal)
$version = $Tag.Substring($(if ($isSdk) { 5 } else { 1 }))
$source = Read-CommitFile 'CMakeLists.txt'
$sourceVersion = [regex]::Matches($source, '(?m)^project\(PluginRuntime VERSION ([0-9]+\.[0-9]+\.[0-9]+)(?=[ )])')
$sourceContract = [regex]::Matches($source, '(?m)^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([1-9][0-9]*)\)$')
if ($sourceVersion.Count -ne 1 -or $sourceVersion[0].Groups[1].Value -cne $version -or $sourceContract.Count -ne 1) {
    throw 'The release tag must match the platform version and bundle contract in the release commit.'
}
$notes = Get-PluginReleaseNotes (Read-CommitFile 'CHANGELOG.md') $version

if ($isSdk) {
    $archiveName = "Workbench-SDK-$version-windows-x64.zip"
    $expected = @($archiveName)
} else {
    $distribution = Read-CommitFile 'packaging/distribution.json' | ConvertFrom-Json
    if ($distribution.githubOAuthClientId -isnot [string] -or [string]::IsNullOrWhiteSpace($distribution.githubOAuthClientId)) {
        throw 'Configure the official GitHub OAuth App public Client ID before publishing the platform installer.'
    }
    $releaseSource = Read-CommitFile 'app/plugin_workbench/bundles/platform-release.json' | ConvertFrom-Json
    if ($releaseSource.formatVersion -ne 2 -or $releaseSource.repository -cne $repositoryUrl -or $releaseSource.repositoryId -ne $repositoryId -or
        $releaseSource.productId -cne $platformProductId) {
        throw 'The release source does not identify the official platform repository and product.'
    }
    if (!$ManifestPath) { throw 'Provide the candidate manifest using -ManifestPath.' }
    $manifestFile = Get-Item -LiteralPath $ManifestPath
    if ($manifestFile.PSIsContainer -or $manifestFile.Length -lt 1 -or $manifestFile.Length -gt 64KB) { throw 'Invalid candidate manifest file.' }
    $manifest = Get-Content -LiteralPath $manifestFile.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    Assert-PlatformManifest $manifest $Tag
    $Path += $manifestFile.FullName
}

$assets = [ordered]@{}
foreach ($filePath in $Path) {
    $file = Get-Item -LiteralPath $filePath
    if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $file.Length -lt 1 -or $file.Length -gt 512MB -or ($isSdk -and $file.Name -cnotin $expected) -or $assets.Contains($file.Name)) {
        throw 'Expected a regular release file from the exact SDK or installer asset set.'
    }
    $type = if (!$isSdk -and $file.FullName -eq $manifestFile.FullName) { $platformManifestType } else { 'application/octet-stream' }
    $assets[$file.Name] = @{ MediaType = $type; Name = $file.Name; Path = $file.FullName; Size = $file.Length
        Digest = 'sha256:' + (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
}


if ($isSdk) {
    if ($assets.Count -ne 1) { throw 'Expected one SDK archive.' }
    Assert-SdkArchive $assets[$archiveName].Path $version $sourceContract[0].Groups[1].Value
} else {
    $installers = @($assets.Values | Where-Object { $_.MediaType -cne $platformManifestType -and
        $_.Size -eq $manifest.asset.size -and $_.Digest -ceq "sha256:$($manifest.asset.sha256)" })
    if ($installers.Count -ne 1) { throw 'Expected one installer matching the candidate manifest size and SHA-256.' }
    $installer = $installers[0].Name
    $checksum = "$installer.sha256"
    if ($assets.Count -ne 3 -or !$assets.Contains($checksum) -or $assets[$checksum].MediaType -ceq $platformManifestType) {
        throw 'Expected the installer, its checksum and the platform manifest.'
    }
    if ($assets[$checksum].Size -gt 1KB) { throw 'The installer checksum must be a single bounded SHA-256 line.' }
    $line = [IO.File]::ReadAllText($assets[$checksum].Path, [Text.UTF8Encoding]::new($false, $true)).TrimEnd("`r", "`n")
    $hash = $assets[$installer].Digest.Substring('sha256:'.Length)
    if ($line -ine "$hash  $installer" -or !$line.EndsWith("  $installer", [StringComparison]::Ordinal)) {
        throw 'The installer SHA-256 sidecar does not match the exact installer bytes and filename.'
    }
    $binary = [IO.File]::OpenRead($assets[$installer].Path)
    try {
        if ($binary.ReadByte() -ne 0x4D -or $binary.ReadByte() -ne 0x5A) { throw 'The installer is not a Windows executable.' }
    } finally {
        $binary.Dispose()
    }
    if ($VerificationReport) {
        $defaultPlugins = Read-CommitFile 'app/plugin_workbench/bundles/default-plugins.json' | ConvertFrom-Json
        $previousInstaller = Assert-PlatformReleaseVerification -ReportPath $VerificationReport -Tag $Tag -Commit $Commit `
            -Contract $sourceContract[0].Groups[1].Value -InstallerSize $installers[0].Size -InstallerSha256 $hash `
            -DefaultPlugins $defaultPlugins.plugins
    }
}
if ($ValidateOnly) {
    Write-Output "Validated $Tag assets and changelog for $Commit."
    return
}

$remote = git -C $root remote get-url --push origin
if ($LASTEXITCODE -ne 0 -or $remote -cnotin @($repositoryUrl, "$repositoryUrl.git")) {
    throw 'The platform origin must point at the official PluginRuntime GitHub repository.'
}
git check-ref-format "refs/heads/$Branch"
if ($LASTEXITCODE -ne 0) { throw 'The release branch is not a valid Git reference.' }
$branchPath = ($Branch.Split('/') | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/'
$options = @{
    Authentication = 'Bearer'
    Token = ConvertTo-SecureString (Get-GitHubCredential) -AsPlainText -Force
    Headers = @{ Accept = 'application/vnd.github+json'; 'X-GitHub-Api-Version' = '2022-11-28' }
    TimeoutSec = 60
    MaximumRedirection = 0
}
if ($ApiNoProxy) { $options.NoProxy = $true }
$repo = Read-GitHub ''
if ($repo.id -ne $repositoryId -or $repo.full_name -cne $repository -or $repo.private -ne $false -or
    $repo.visibility -cne 'public' -or $repo.permissions.push -ne $true) {
    throw 'The GitHub repository identity, visibility, or publication permission does not match the release source.'
}
if ((Read-GitHub '/immutable-releases').enabled -ne $true) { throw 'Enable immutable Releases before publishing.' }

Assert-PushedCommit
$release = Find-Release
if ($release -and $release.draft -eq $false) {
    Assert-PublishedRelease $release
    Write-Output "Already published $($release.html_url) at $Commit."
    return
}
if (!$isSdk) {
    if (!$VerificationReport) {
        throw 'Provide -VerificationReport from the successful candidate run before publishing a platform installer.'
    }
    Assert-PlatformReleaseBaseline $previousInstaller (Get-PlatformBaseline ${function:Read-GitHub}) $Tag
}

$existingTag = Read-GitHub "/git/ref/tags/$Tag" -AllowMissing
if ($existingTag) { Assert-TagCommit $existingTag }
$latest = if ($isSdk) { 'false' } else { 'true' }
$title = if ($isSdk) { "Workbench SDK $version" } else {
    $branding = Read-CommitFile 'app/shell/resources/loom/brand.json' | ConvertFrom-Json
    "$($branding.name) $Tag"
}
if (!$release) {
    $draft = @{ tag_name = $Tag; target_commitish = $Commit; name = $title; body = $notes; draft = $true
        prerelease = $false; make_latest = $latest } | ConvertTo-Json -Compress
    $release = Invoke-RestMethod -Uri "$api/releases" @options -Method Post -ContentType 'application/json' -Body $draft
}
Assert-Draft $release
$releaseId = [long]$release.id
$listEndpoint = "/releases/$releaseId/assets?per_page=100"
$release.assets = @(Read-GitHub $listEndpoint)
$starters = @($release.assets | Where-Object state -ceq 'starter')
if ($starters.Count) {
    if ($starters.Count -ne 1 -or $RetryUploadId -ne $starters[0].id) {
        throw "Draft contains starter asset(s): $($starters.id -join ', '). After the interrupted uploader has stopped, retry with -RetryUploadId <asset ID>."
    }
    $other = $release.PSObject.Copy()
    $other.assets = @($release.assets | Where-Object id -ne $RetryUploadId)
    Assert-Assets $other
    $currentDraft = Read-GitHub "/releases/$releaseId"
    $listed = @(Read-GitHub $listEndpoint)
    $currentAsset = Read-GitHub "/releases/assets/$RetryUploadId"
    Assert-PlatformUploadRetry $currentDraft $releaseId $Tag $Commit $listed $currentAsset $RetryUploadId @($assets.Keys)
    $null = Invoke-RestMethod -Uri "$api/releases/assets/$RetryUploadId" @options -Method Delete
    $release.assets = @(Read-GitHub $listEndpoint)
}
Assert-Assets $release
$remoteNames = @($release.assets | ForEach-Object { $_.name })
$uploadOptions = $options.Clone()
$uploadOptions.TimeoutSec = 600
if ($UploadNoProxy) { $uploadOptions.NoProxy = $true }
foreach ($asset in $assets.Values) {
    if ($remoteNames -ccontains $asset.Name) { continue }
    $name = [Uri]::EscapeDataString($asset.Name)
    $upload = "https://uploads.github.com/repos/$repository/releases/$releaseId/assets?name=$name"
    $verified = Invoke-RestMethod -Uri $upload @uploadOptions -Method Post -ContentType $asset.MediaType -InFile $asset.Path
    if ($verified.name -cne $asset.Name -or $verified.state -cne 'uploaded' -or
        $verified.size -ne $asset.Size -or $verified.digest -ine $asset.Digest -or $verified.content_type -cne $asset.MediaType) {
        throw "GitHub reported a size or SHA-256 mismatch for $($asset.Name)."
    }
}

Assert-PushedCommit
$release = Read-GitHub "/releases/$releaseId"
if ($release.draft -eq $true) {
    Assert-Draft $release
    $release.assets = @(Read-GitHub $listEndpoint)
    Assert-Assets $release -Complete
    if (!$isSdk) {
        # Another platform release can become the upgrade baseline while this installer uploads.
        Assert-PlatformReleaseBaseline $previousInstaller (Get-PlatformBaseline ${function:Read-GitHub}) $Tag
    }
    $publication = @{ draft = $false; make_latest = $latest; body = $notes } | ConvertTo-Json -Compress
    $release = Invoke-RestMethod -Uri "$api/releases/$releaseId" @options -Method Patch -ContentType 'application/json' -Body $publication
}
Assert-PublishedRelease $release
Write-Output "Published $($release.html_url) at $Commit."
