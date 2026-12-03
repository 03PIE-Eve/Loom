[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Versions,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][ValidatePattern('\A[1-9][0-9]{0,7}\z')][string]$WorkbenchContract
)

Add-Type -AssemblyName System.Net.Http

function Send-PluginRuntimeGitHubRequest($Client, [Uri]$Address, [string]$Accept, $Cancellation) {
    $request = [Net.Http.HttpRequestMessage]::new([Net.Http.HttpMethod]::Get, $Address)
    try {
        $request.Headers.Accept.ParseAdd($Accept)
        if ($Address.Host -ceq 'api.github.com') {
            $request.Headers.Add('X-GitHub-Api-Version', '2022-11-28')
            if ($env:GH_TOKEN) {
                $request.Headers.Authorization = [Net.Http.Headers.AuthenticationHeaderValue]::new('Bearer', $env:GH_TOKEN)
            }
        }
        return $Client.SendAsync($request, [Net.Http.HttpCompletionOption]::ResponseHeadersRead,
            $Cancellation).GetAwaiter().GetResult()
    } finally {
        $request.Dispose()
    }
}

function Get-PluginRuntimeGitHubResponse($Client, [Uri]$Address, [bool]$Metadata, $Cancellation) {
    $assetHosts = @('release-assets.githubusercontent.com', 'objects.githubusercontent.com',
        'github-releases.githubusercontent.com', 'github-production-release-asset-2e65be.s3.amazonaws.com')
    $accept = if ($Metadata) { 'application/vnd.github+json' } else { 'application/octet-stream' }
    for ($hop = 0; $hop -le 5; $hop++) {
        $hosts = if ($Metadata) { 'api.github.com' } elseif ($hop -eq 0) { 'github.com' } else { $assetHosts }
        if (-not $Address.IsAbsoluteUri -or $Address.Scheme -cne 'https' -or $Address.Port -ne 443 -or
            $Address.UserInfo -or $Address.OriginalString -match '\Ahttps://[^/?#]*@' -or $Address.Fragment -or
            $Address.AbsoluteUri.Length -gt 8192 -or $Address.IdnHost -cnotin $hosts) {
            throw 'GitHub returned a URL outside the approved HTTPS hosts.'
        }
        $response = Send-PluginRuntimeGitHubRequest $Client $Address $accept $Cancellation
        $status = [int]$response.StatusCode
        if ($status -eq 200) { return $response }
        try {
            if ($status -in 301,302,303,307,308) {
                if (-not $response.Headers.Location) { throw 'GitHub returned a redirect without a destination.' }
                $Address = [Uri]::new($Address, $response.Headers.Location)
                continue
            }
            $retry = if ($response.Headers.RetryAfter) { " Retry-After $($response.Headers.RetryAfter)." } else { '' }
            throw "GitHub returned HTTP $status.$retry"
        } finally {
            $response.Dispose()
        }
    }
    throw 'GitHub returned too many redirects.'
}

function Copy-PluginRuntimeGitHubBody($Client, [Uri]$Address, [bool]$Metadata, [long]$Limit,
                            [IO.Stream]$Destination, [long]$ExpectedSize = 0) {
    $deadline = [Threading.CancellationTokenSource]::new([TimeSpan]::FromMinutes(5))
    try {
        $response = Get-PluginRuntimeGitHubResponse $Client $Address $Metadata $deadline.Token
        try {
            $length = $response.Content.Headers.ContentLength
            if ($null -ne $length -and ($length -gt $Limit -or ($ExpectedSize -and $length -ne $ExpectedSize))) {
                throw 'The response Content-Length does not match the expected range.'
            }
            $bodyStream = $response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
            try {
                $buffer = [byte[]]::new(65536)
                [long]$received = 0
                while ($true) {
                    $read = $bodyStream.ReadAsync($buffer, 0, $buffer.Length, $deadline.Token)
                    $read.Wait($deadline.Token)
                    $count = $read.Result
                    if ($count -eq 0) { break }
                    $received += $count
                    if ($received -gt $Limit) { throw 'The GitHub response exceeded the allowed size.' }
                    $Destination.Write($buffer, 0, $count)
                }
                if ($ExpectedSize -and $received -ne $ExpectedSize) {
                    throw 'The downloaded byte count does not match the GitHub Release metadata.'
                }
            } finally {
                $bodyStream.Dispose()
            }
        } finally {
            $response.Dispose()
        }
    } finally {
        $deadline.Dispose()
    }
}

function Read-PluginRuntimeGitHubJson($Client, [string]$Address) {
    $memory = [IO.MemoryStream]::new()
    try {
        Copy-PluginRuntimeGitHubBody $Client $Address $true (4MB) $memory
        $utf8 = [Text.UTF8Encoding]::new($false, $true)
        return ConvertFrom-Json -InputObject ($utf8.GetString($memory.ToArray()))
    } finally {
        $memory.Dispose()
    }
}

function Get-PluginRuntimeGitHubAsset($Release, [string]$Repository, [string]$Tag, [string]$Name, [long]$Limit) {
    $entries = @($Release.assets | Where-Object { $_.name -ceq $Name })
    if ($entries.Count -ne 1) { throw "Release $Tag must contain exactly one asset named $Name." }
    $asset = $entries[0]
    $address = "https://github.com/$Repository/releases/download/$Tag/$([uri]::EscapeDataString($Name))"
    if ($asset.state -cne 'uploaded' -or $asset.browser_download_url -cne $address -or
        ($asset.size -isnot [int] -and $asset.size -isnot [long]) -or $asset.size -lt 1 -or $asset.size -gt $Limit -or
        $asset.digest -cnotmatch '\Asha256:[0-9A-Fa-f]{64}\z') {
        throw "GitHub returned invalid source, size, or SHA-256 metadata for $Name."
    }
    return @{ Url = $address; Size = [long]$asset.size; Sha256 = $asset.digest.Substring(7).ToLowerInvariant() }
}

function Save-PluginRuntimeGitHubAsset($Client, $Asset, [string]$Destination) {
    $file = [IO.File]::Open($Destination, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
    try {
        Copy-PluginRuntimeGitHubBody $Client $Asset.Url $false $Asset.Size $file $Asset.Size
    } finally {
        $file.Dispose()
    }
    if ((Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash.ToLowerInvariant() -cne $Asset.Sha256) {
        throw "SHA-256 verification failed for $([IO.Path]::GetFileName($Destination))."
    }
}

function Copy-PluginRuntimePinnedPlugin($Client, $Plugin, [string]$Version, [string]$Stage, [string]$HostContract) {
    $repository = $Plugin.repository.Substring('https://github.com/'.Length)
    $repo = Read-PluginRuntimeGitHubJson $Client "https://api.github.com/repos/$repository"
    if ($repo.full_name -ine $repository -or ($repo.id -isnot [int] -and $repo.id -isnot [long]) -or
        $repo.id -ne $Plugin.repositoryId -or
        $repo.private -isnot [bool] -or $repo.private -or $repo.visibility -cne 'public') {
        throw "The public repository does not match the configured identity for $($Plugin.role)."
    }
    $repository = $repo.full_name
    $tag = "v$Version"
    $release = Read-PluginRuntimeGitHubJson $Client "https://api.github.com/repos/$repository/releases/tags/$tag"
    if ($release.tag_name -cne $tag -or
        $release.draft -isnot [bool] -or $release.draft -or
        $release.prerelease -isnot [bool] -or $release.prerelease -or
        $release.immutable -isnot [bool] -or -not $release.immutable) {
        throw "$repository release $tag must be published, stable, and immutable."
    }
    $archive = Get-PluginRuntimeGitHubAsset $release $repository $tag $Plugin.archive 270532608
    $metadata = Get-PluginRuntimeGitHubAsset $release $repository $tag 'plugin-release.json' (16KB)
    $descriptorPath = Join-Path $Stage 'plugin-release.json'
    Save-PluginRuntimeGitHubAsset $Client $metadata $descriptorPath
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $descriptor = ConvertFrom-Json -InputObject ($utf8.GetString([IO.File]::ReadAllBytes($descriptorPath)))
    $expected = @{ moduleId = $Plugin.moduleId; version = $Version; workbenchContract = $HostContract; platform = 'windows-x64' }
    $contractError = "$repository release $tag does not match the required package and Workbench contract."
    if (($descriptor.schemaVersion -isnot [int] -and $descriptor.schemaVersion -isnot [long]) -or
        $descriptor.schemaVersion -ne 1 -or $descriptor.workbenchVersion -isnot [string] -or
        $descriptor.workbenchVersion.Length -gt 64 -or
        $descriptor.workbenchVersion -cnotmatch '\A(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}\z' -or
        $descriptor.asset.name -isnot [string] -or
        $descriptor.asset.name -cne $Plugin.archive -or $descriptor.asset.sha256 -isnot [string] -or
        $descriptor.asset.sha256 -cne $archive.Sha256) {
        throw $contractError
    }
    foreach ($key in $expected.Keys) {
        $field = $descriptor.$key
        if ($field -isnot [string] -or $field -cne $expected[$key]) { throw $contractError }
    }
    [IO.File]::Delete($descriptorPath)
    Save-PluginRuntimeGitHubAsset $Client $archive (Join-Path $Stage $Plugin.archive)
    return [ordered]@{ role = $Plugin.role; archive = $Plugin.archive; version = $Version; sha256 = $archive.Sha256 }
}

function Copy-PluginRuntimeDefaultPluginReleases([string]$VersionsPath, [string]$OutputPath, [string]$HostContract) {
    Set-StrictMode -Version Latest
    $ErrorActionPreference = 'Stop'
    $definitionPath = Join-Path $PSScriptRoot '../app/plugin_workbench/bundles/default-plugins.json'
    $definition = Get-Content -LiteralPath $definitionPath -Encoding UTF8 -Raw | ConvertFrom-Json
    $versionsJson = Get-Content -LiteralPath $VersionsPath -Encoding UTF8 -Raw
    $pins = $versionsJson | ConvertFrom-Json
    if ($definition.formatVersion -ne 1 -or $pins -isnot [PSCustomObject] -or
        -not $versionsJson.TrimStart().StartsWith('{', [StringComparison]::Ordinal)) {
        throw 'Expected the default plugin definition and a JSON object mapping every default role to a version.'
    }
    $plugins = @($definition.plugins)
    if (@($pins.PSObject.Properties).Count -ne $plugins.Count) {
        throw 'The version map must cover exactly the configured default plugin roles.'
    }
    foreach ($plugin in $plugins) {
        $pin = @($pins.PSObject.Properties | Where-Object { $_.Name -ceq $plugin.role })
        if ($pin.Count -ne 1 -or $pin[0].Value -isnot [string] -or $pin[0].Value.Length -gt 64 -or
            $pin[0].Value -cnotmatch '\A(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}\z') {
            throw "Expected a stable version for default plugin role $($plugin.role)."
        }
        if ($plugin.repository -cnotmatch '\Ahttps://github[.]com/[A-Za-z0-9-]+/[A-Za-z0-9_.-]+\z' -or
            ($plugin.repositoryId -isnot [int] -and $plugin.repositoryId -isnot [long]) -or
            $plugin.repositoryId -le 0 -or
            $plugin.archive -cnotmatch '\A[A-Za-z0-9][A-Za-z0-9._-]*[.]pluginpkg\z') {
            throw "The default plugin definition contains an invalid source or asset name for $($plugin.role)."
        }
    }

    $provider = $null
    $drive = $null
    $destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath(
        $OutputPath, [ref]$provider, [ref]$drive)
    if ($provider.Name -cne 'FileSystem' -or $destination -ceq [IO.Path]::GetPathRoot($destination)) {
        throw 'Choose a named output directory on the file system.'
    }
    $destination = $destination.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar)
    if (Test-Path -LiteralPath $destination) { throw 'Choose a new output directory for the release lock and archives.' }
    $parent = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination)).FullName
    $stage = Join-Path $parent ('.plugin_runtime-default-plugins-' + [Guid]::NewGuid().ToString('N'))
    if (Test-Path -LiteralPath $stage) { throw 'The temporary output directory already exists.' }
    $stage = (New-Item -ItemType Directory -Path $stage).FullName
    try {
        $handler = [Net.Http.HttpClientHandler]::new()
        $handler.AllowAutoRedirect = $false
        $handler.UseCookies = $false
        $handler.UseDefaultCredentials = $false
        $client = [Net.Http.HttpClient]::new($handler)
        try {
            $client.DefaultRequestHeaders.UserAgent.ParseAdd('PluginRuntime-Release-Preparation/1.0')
            $bundles = @(foreach ($plugin in $plugins) {
                $version = $pins.($plugin.role)
                try {
                    Copy-PluginRuntimePinnedPlugin $client $plugin $version $stage $HostContract
                } catch {
                    throw "Cannot acquire $($plugin.role) from $($plugin.repository) tag v${version}. $($_.Exception.Message)"
                }
            })
        } finally {
            $client.Dispose()
        }
        $lock = [ordered]@{ formatVersion = 2; bundles = $bundles } | ConvertTo-Json -Depth 5
        [IO.File]::WriteAllText((Join-Path $stage 'release-lock.json'), $lock + [Environment]::NewLine,
            [Text.UTF8Encoding]::new($false))
        [IO.Directory]::Move($stage, $destination)
    } finally {
        if (Test-Path -LiteralPath $stage) {
            $resolved = (Resolve-Path -LiteralPath $stage).ProviderPath
            $directory = Get-Item -LiteralPath $resolved -Force
            if ($resolved -ceq $stage -and $directory.Parent.FullName -ceq $parent -and
                $directory.Name -cmatch '\A[.]plugin_runtime-default-plugins-[a-f0-9]{32}\z' -and
                -not ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                Remove-Item -LiteralPath $directory.FullName -Recurse -Force
            }
        }
    }
    return Join-Path $destination 'release-lock.json'
}

if ($MyInvocation.InvocationName -ne '.') {
    Copy-PluginRuntimeDefaultPluginReleases $Versions $OutputDirectory $WorkbenchContract
}
