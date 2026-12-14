#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidatePattern('\A[A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9][A-Za-z0-9._-]{0,99}\z')]
    [string]$Repository,
    [Parameter(Mandatory, Position = 1)]
    [ValidateRange(1, [long]::MaxValue)]
    [long]$RepositoryId,
    [Parameter(Mandatory, Position = 2)]
    [ValidatePattern('\A[A-Za-z0-9][A-Za-z0-9._/-]*\z')]
    [string]$Branch,
    [Parameter(Mandatory, Position = 3)]
    [ValidatePattern('\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z')]
    [string]$Commit,
    [Parameter(Mandatory, Position = 4)]
    [string]$ManifestPath
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. (Join-Path $PSScriptRoot 'plugin-release-notes.ps1')

function Get-GitHubCredential {
    if ($env:GH_TOKEN) { return $env:GH_TOKEN }
    if ($env:GITHUB_TOKEN) { return $env:GITHUB_TOKEN }

    $savedPrompt = $env:GIT_TERMINAL_PROMPT
    $savedInteractive = $env:GCM_INTERACTIVE
    try {
        $env:GIT_TERMINAL_PROMPT = '0'
        $env:GCM_INTERACTIVE = 'never'
        $request = @('protocol=https', 'host=github.com', "path=$Repository.git", '', '') -join [Environment]::NewLine
        $credential = @($request | git credential fill)
        if ($LASTEXITCODE -ne 0) { throw 'Git Credential Manager could not supply a GitHub credential.' }
        $password = @($credential | Where-Object { $_.StartsWith('password=', [StringComparison]::Ordinal) })
        if ($password.Count -ne 1 -or $password[0].Length -le 9) {
            throw 'Git Credential Manager returned no GitHub token.'
        }
        return $password[0].Substring(9)
    } finally {
        $env:GIT_TERMINAL_PROMPT = $savedPrompt
        $env:GCM_INTERACTIVE = $savedInteractive
    }
}

function Read-PackageJson($Archive, [string]$Name) {
    $entries = @($Archive.Entries | Where-Object { $_.FullName -ceq $Name })
    if ($entries.Count -ne 1 -or $entries[0].Length -lt 1 -or $entries[0].Length -gt 64KB) {
        throw "The package must contain one bounded $Name member."
    }
    $reader = [IO.StreamReader]::new($entries[0].Open(), [Text.UTF8Encoding]::new($false, $true))
    try {
        return $reader.ReadToEnd() | ConvertFrom-Json
    } finally {
        $reader.Dispose()
    }
}

function Read-GitHub([string]$Path, [switch]$AllowMissing) {
    for ($attempt = 1; $attempt -le 3; $attempt++) {
        try {
            $result = Invoke-RestMethod -Uri "$api$Path" @requestOptions -Method Get -SkipHttpErrorCheck -StatusCodeVariable status
            if ($status -eq 404 -and $AllowMissing) { return }
            if ($status -lt 200 -or $status -ge 300) { throw "GitHub GET $Path returned HTTP $status." }
            return $result
        } catch [System.Net.Http.HttpRequestException], [System.IO.IOException] {
            if ($attempt -eq 3) { throw }
            Start-Sleep -Seconds 2
        }
    }
}

function Assert-PushedCommit {
    $reference = Read-GitHub "/git/ref/heads/$branchPath"
    if ($reference.ref -cne "refs/heads/$Branch" -or $reference.object.type -cne 'commit' -or
        $reference.object.sha -cne $Commit) {
        throw "GitHub branch $Branch does not point to the commit intended for this package."
    }
}

function Find-Release {
    $release = Read-GitHub "/releases/tags/$tag" -AllowMissing
    if ($release) { return $release }

    # An unpublished draft generally has no public tag lookup yet.
    for ($page = 1; ; $page++) {
        $batch = @(Read-GitHub "/releases?per_page=100&page=$page")
        $matching = @($batch | Where-Object { $_.tag_name -ceq $tag })
        if ($matching.Count -gt 1) { throw "More than one GitHub Release uses $tag." }
        if ($matching.Count -eq 1) { return $matching[0] }
        if ($batch.Count -lt 100) { return }
    }
}

function Assert-TagCommit($Reference) {
    $target = $Reference.object
    if ($target.type -ceq 'tag') {
        if ($target.sha -cnotmatch '\A(?:[0-9a-f]{40}|[0-9a-f]{64})\z') { throw 'GitHub returned an invalid tag object.' }
        $target = (Read-GitHub "/git/tags/$($target.sha)").object
    }
    if ($Reference.ref -cne "refs/tags/$tag" -or $target.type -cne 'commit' -or $target.sha -cne $Commit) {
        throw "GitHub tag $tag does not identify commit $Commit."
    }
}

function Assert-ReleaseAssets($Release, [switch]$Complete, [switch]$Published) {
    $names = @($Release.assets | ForEach-Object { $_.name })
    if (($Complete -and $names.Count -ne $assets.Count) -or @($names | Select-Object -Unique).Count -ne $names.Count) {
        throw "GitHub Release $tag has an unexpected asset set."
    }
    foreach ($asset in $Release.assets) {
        $local = $assets[$asset.name]
        if (!$local -or $asset.name -cne $local.Name -or $asset.state -cne 'uploaded' -or
            $asset.size -ne $local.Size -or $asset.digest -ine $local.Digest) {
            throw "GitHub asset $($asset.name) differs from the verified local package or manifest."
        }
        if ($Published -and $asset.browser_download_url -cne "https://github.com/$Repository/releases/download/$tag/$($asset.name)") {
            throw "GitHub returned an unexpected public URL for $($asset.name)."
        }
    }
}

function Assert-Draft($Release) {
    if ($Release.id -le 0 -or $Release.draft -ne $true -or $Release.prerelease -ne $false -or
        $Release.tag_name -cne $tag -or $Release.target_commitish -cne $Commit) {
        throw "GitHub draft $tag does not match the expected commit and release type."
    }
}

function Assert-PublishedRelease($Release) {
    if ($Release.draft -ne $false -or $Release.prerelease -ne $false -or $Release.immutable -ne $true -or
        $Release.tag_name -cne $tag -or $Release.html_url -cne "https://github.com/$Repository/releases/tag/$tag") {
        throw "GitHub Release $tag must be published, stable, and immutable."
    }
    Assert-ReleaseAssets $Release -Complete -Published
    Assert-TagCommit (Read-GitHub "/git/ref/tags/$tag")
}

$versionPattern = '\A(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}\z'
$manifestFile = Get-Item -LiteralPath $ManifestPath
if ($manifestFile.Name -cne 'plugin-release.json' -or $manifestFile.PSIsContainer -or
    ($manifestFile.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    $manifestFile.Length -lt 1 -or $manifestFile.Length -gt 16KB) {
    throw 'Expected the generated plugin-release.json manifest within the update service size limit.'
}
$manifest = Get-Content -LiteralPath $manifestFile.FullName -Raw | ConvertFrom-Json
if ($manifest.schemaVersion -ne 1 -or $manifest.version -isnot [string] -or $manifest.version.Length -gt 64 -or
    $manifest.version -cnotmatch $versionPattern -or $manifest.workbenchVersion -isnot [string] -or
    $manifest.workbenchVersion -cnotmatch $versionPattern -or $manifest.workbenchContract -isnot [string] -or
    $manifest.workbenchContract -cnotmatch '\A[1-9][0-9]{0,7}\z' -or
    $manifest.moduleId -isnot [string] -or $manifest.moduleId.Length -gt 128 -or
    $manifest.moduleId -cnotmatch '\A[A-Za-z][A-Za-z0-9_-]*(?:\.[A-Za-z0-9_-]+)*\z' -or
    $manifest.platform -cnotin 'windows-x64', 'any' -or
    $manifest.asset.name -cnotmatch '\A[A-Za-z0-9][A-Za-z0-9._-]{0,120}\.pluginpkg\z' -or
    $manifest.asset.sha256 -cnotmatch '\A[0-9a-f]{64}\z') {
    throw 'The release manifest does not declare a supported package, stable version, or Workbench contract.'
}
$archiveFile = Get-Item -LiteralPath (Join-Path $manifestFile.DirectoryName $manifest.asset.name)
if ($archiveFile.PSIsContainer -or ($archiveFile.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    $archiveFile.Length -lt 1 -or $archiveFile.Length -gt 258MB) {
    throw 'Expected a regular .pluginpkg archive within the update service size limit.'
}
$archive = [IO.Compression.ZipFile]::OpenRead($archiveFile.FullName)
try {
    $package = Read-PackageJson $archive 'package.json'
    $expectedFormat = if ($package.kind -ceq 'language') { 1 } else { 2 }
    if (($package.formatVersion -isnot [int] -and $package.formatVersion -isnot [long]) -or
        $package.formatVersion -ne $expectedFormat -or
        $package.kind -cnotin 'business', 'desktop', 'desktop-layout', 'service', 'language') {
        throw 'Expected formatVersion 2 for a native extension or 1 for a language pack.'
    }
    $source = $package.updateSource
    if ($source.repository -cne "https://github.com/$Repository" -or $source.repositoryId -ne $RepositoryId) {
        throw 'The package update source does not match the repository authorized for publication.'
    }
    if ($package.kind -ceq 'language') {
        if ($manifest.platform -cne 'any' -or $package.moduleId -cne $manifest.moduleId -or
            $package.version -cne $manifest.version) {
            throw 'The language package does not match the release manifest.'
        }
    } else {
        $module = Read-PackageJson $archive 'module.json'
        if ($manifest.platform -cne 'windows-x64' -or $module.platform -cne $manifest.platform -or
            $module.moduleId -cne $manifest.moduleId -or $module.moduleVersion -cne $manifest.version -or
            $package.workbench.version -cne $manifest.workbenchVersion -or
            $package.workbench.contract -isnot [string] -or $package.workbench.contract -cne $manifest.workbenchContract) {
            throw 'The native package does not match the release manifest.'
        }
    }
} finally {
    $archive.Dispose()
}

$assets = [ordered]@{}
foreach ($file in @($archiveFile, $manifestFile)) {
    $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $assets[$file.Name] = @{ Name = $file.Name; Path = $file.FullName; Size = $file.Length; Digest = "sha256:$hash" }
}
if ($assets[$archiveFile.Name].Digest -cne "sha256:$($manifest.asset.sha256)") {
    throw 'The archive SHA-256 does not match the generated release manifest.'
}

git check-ref-format "refs/heads/$Branch"
if ($LASTEXITCODE -ne 0) { throw 'The publication branch is not a valid Git reference.' }
$branchPath = ($Branch.Split('/') | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/'
$tag = "v$($manifest.version)"
$api = "https://api.github.com/repos/$Repository"
$requestOptions = @{
    Authentication = 'Bearer'
    Token = ConvertTo-SecureString (Get-GitHubCredential) -AsPlainText -Force
    Headers = @{ Accept = 'application/vnd.github+json'; 'X-GitHub-Api-Version' = '2022-11-28' }
    TimeoutSec = 45
    MaximumRedirection = 0
}
$repo = Read-GitHub ''
if ($repo.id -ne $RepositoryId -or $repo.full_name -cne $Repository -or $repo.private -ne $false -or
    $repo.visibility -cne 'public' -or $repo.permissions.push -ne $true) {
    throw 'GitHub repository identity, visibility, or publication permission does not match the configured source.'
}
if ((Read-GitHub '/immutable-releases').enabled -ne $true) {
    throw "Enable immutable Releases for $Repository before publishing."
}
Assert-PushedCommit
$release = Find-Release
if ($release -and $release.draft -eq $false) {
    Assert-PublishedRelease $release
    Write-Output "Already published $($release.html_url) at $Commit."
    return
}

$existingTag = Read-GitHub "/git/ref/tags/$tag" -AllowMissing
if ($existingTag) { Assert-TagCommit $existingTag }
$notes = Read-PluginArchiveReleaseNotes $archiveFile.FullName $manifest.version
$body = "$notes`n`nBuild of commit $Commit for Workbench $($manifest.workbenchVersion) and contract $($manifest.workbenchContract)."
if (!$release) {
    $draft = @{
        tag_name = $tag
        target_commitish = $Commit
        name = "$($package.name) $tag"
        body = $body
        draft = $true
        prerelease = $false
        make_latest = 'true'
    } | ConvertTo-Json -Compress
    $release = Invoke-RestMethod -Uri "$api/releases" @requestOptions -Method Post -ContentType 'application/json' -Body $draft
}
Assert-Draft $release
Assert-ReleaseAssets $release
$releaseId = [long]$release.id
$uploadedNames = @($release.assets | ForEach-Object { $_.name })
foreach ($asset in $assets.Values) {
    if ($uploadedNames -ccontains $asset.Name) { continue }
    $escaped = [Uri]::EscapeDataString($asset.Name)
    $upload = "https://uploads.github.com/repos/$Repository/releases/$releaseId/assets?name=$escaped"
    $verified = Invoke-RestMethod -Uri $upload @requestOptions -Method Post -ContentType 'application/octet-stream' -InFile $asset.Path
    if ($verified.name -cne $asset.Name -or $verified.state -cne 'uploaded' -or
        $verified.size -ne $asset.Size -or $verified.digest -ine $asset.Digest) {
        throw "GitHub reported a size or SHA-256 mismatch for $($asset.Name)."
    }
}

Assert-PushedCommit
$release = Read-GitHub "/releases/$releaseId"
if ($release.draft -eq $true) {
    Assert-Draft $release
    Assert-ReleaseAssets $release -Complete
    $publication = @{ draft = $false; make_latest = 'true'; body = $body } | ConvertTo-Json -Compress
    $release = Invoke-RestMethod -Uri "$api/releases/$releaseId" @requestOptions -Method Patch -ContentType 'application/json' -Body $publication
}
Assert-PublishedRelease $release
Write-Output "Published $($release.html_url) at $Commit."
