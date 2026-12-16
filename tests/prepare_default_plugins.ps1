<#
.SYNOPSIS
在临时目录模拟 GitHub 响应，验证固定版本下载、清单原始字节、组装与失败清理。
.OUTPUTS
全部通过时输出完成提示，失败时抛出断言错误。
#>

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).ProviderPath
$parent = (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName
$fixture = Join-Path $parent ('plugin_runtime-pinned-plugins-' + [Guid]::NewGuid().ToString('N'))
$fixture = (New-Item -ItemType Directory -Path $fixture).FullName
$script:utf8 = [Text.UTF8Encoding]::new($false)
$script:routes = @{}
$script:requested = [Collections.Generic.List[string]]::new()

<#
.SYNOPSIS
核对实际结果，在首个失败处停止。
.PARAMETER Condition
测试条件。
.PARAMETER Message
失败说明。
.OUTPUTS
无。
#>
function Assert-PluginRuntimeFixture([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

<#
.SYNOPSIS
为清单独立计算摘要。
.PARAMETER Bytes
待验证的归档或文件内容。
.OUTPUTS
小写十六进制 SHA-256。
#>
function Get-PluginRuntimeFixtureDigest([byte[]]$Bytes) {
    $hash = [Security.Cryptography.SHA256]::Create()
    try {
        return [BitConverter]::ToString($hash.ComputeHash($Bytes)).Replace('-', '').ToLowerInvariant()
    } finally {
        $hash.Dispose()
    }
}

<#
.SYNOPSIS
在内存中注册 JSON 响应。
.PARAMETER Address
模拟请求地址。
.PARAMETER Value
响应对象。
.OUTPUTS
无。
#>
function Set-PluginRuntimeFixtureJson([string]$Address, $Value) {
    $script:routes[$Address] = @{ Body = $script:utf8.GetBytes(($Value | ConvertTo-Json -Depth 8 -Compress)) }
}

<#
.SYNOPSIS
模拟发布附件以及重定向下载。
.PARAMETER Repository
仓库全名。
.PARAMETER Tag
发行标签。
.PARAMETER Name
附件文件名。
.PARAMETER Bytes
原始附件内容。
.OUTPUTS
带大小和摘要的附件描述。
#>
function New-PluginRuntimeFixtureAsset([string]$Repository, [string]$Tag, [string]$Name, [byte[]]$Bytes) {
    $address = "https://github.com/$Repository/releases/download/$Tag/$Name"
    $cdn = "https://release-assets.githubusercontent.com/$Repository/$Name"
    $script:routes[$address] = @{ Redirect = $cdn }
    $script:routes[$cdn] = @{ Body = $Bytes }
    return @{ name = $Name; state = 'uploaded'; browser_download_url = $address; size = $Bytes.Length
        digest = 'sha256:' + (Get-PluginRuntimeFixtureDigest $Bytes) }
}

<#
.SYNOPSIS
生成具有固定成员时间戳的插件归档，供换版测试使用。
.PARAMETER Plugin
预装角色定义。
.PARAMETER Version
测试版本。
.PARAMETER Directory
写入目录，默认使用临时根。
.OUTPUTS
写入的完整 ZIP 字节。
#>
function New-PluginRuntimeFixtureArchive($Plugin, [string]$Version, [string]$Directory = $fixture) {
    $path = Join-Path $Directory $Plugin.archive
    $library = $script:utf8.GetBytes("Fixture library $($Plugin.moduleId) $Version")
    $module = @{ moduleId = $Plugin.moduleId; moduleVersion = $Version; plugins = @($Plugin.pluginId)
        library = $Plugin.library; sha256 = Get-PluginRuntimeFixtureDigest $library; platform = 'windows-x64' }
    $members = @{
        'package.json' = $script:utf8.GetBytes('{}')
        'module.json' = $script:utf8.GetBytes(($module | ConvertTo-Json -Depth 4))
        'messages.en.json' = $script:utf8.GetBytes((@{ fixture = $Version } | ConvertTo-Json -Compress))
    }
    $members[$Plugin.library] = $library
    $zip = [IO.Compression.ZipFile]::Open($path, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($member in $members.GetEnumerator()) {
            $entry = $zip.CreateEntry($member.Key)
            $entry.LastWriteTime = [DateTimeOffset]::new(2000, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
            $stream = $entry.Open()
            try { $stream.Write($member.Value, 0, $member.Value.Length) } finally { $stream.Dispose() }
        }
    } finally {
        $zip.Dispose()
    }
    return ,([IO.File]::ReadAllBytes($path))
}

<#
.SYNOPSIS
验证下载失败时保留错误原因且不发布目标或遗留暂存目录。
.PARAMETER Name
本次测试的输出子目录。
.PARAMETER Message
错误应包含的文字。
.OUTPUTS
无。
#>
function Expect-PluginRuntimeFixtureFailure([string]$Name, [string]$Message) {
    $output = Join-Path $fixture $Name
    $failure = $null
    try {
        Copy-PluginRuntimeDefaultPluginReleases $versionsPath $output $contract | Out-Null
    } catch {
        $failure = $_.Exception.Message
    }
    Assert-PluginRuntimeFixture ($failure -like "*$Message*") "Expected $Message. Actual diagnostic: $failure"
    Assert-PluginRuntimeFixture (-not (Test-Path -LiteralPath $output)) 'An unsuccessful acquisition published a destination.'
    $remaining = @(Get-ChildItem -LiteralPath $fixture -Directory -Force -Filter '.plugin_runtime-default-plugins-*')
    Assert-PluginRuntimeFixture ($remaining.Count -eq 0) 'An unsuccessful acquisition leaked its staging directory.'
}

try {
    $version = '0.3.5'
    $workbenchVersion = '0.3.1'
    $contract = '1'
    $tag = "v$version"
    $versionsPath = Join-Path $fixture 'versions.json'
    . (Join-Path $repoRoot 'tools/prepare-default-plugins.ps1') -Versions $versionsPath `
        -OutputDirectory (Join-Path $fixture 'downloads') -WorkbenchContract $contract

    <#
    .SYNOPSIS
    只响应已登记的测试请求，不访问网络。
    .PARAMETER Client
    保留调用方的客户端参数。
    .PARAMETER Address
    本次请求的地址。
    .PARAMETER Accept
    保留调用方的响应类型参数。
    .PARAMETER Cancellation
    保留调用方的取消令牌。
    .OUTPUTS
    模拟的 HTTP 响应，由调用方释放。
    #>
    function Send-PluginRuntimeGitHubRequest($Client, [Uri]$Address, [string]$Accept, $Cancellation) {
        $uri = $Address.AbsoluteUri
        $script:requested.Add($uri)
        if (-not $script:routes.ContainsKey($uri)) { throw "Unexpected fixture request: $uri" }
        $route = $script:routes[$uri]
        if ($route.ContainsKey('Redirect')) {
            $response = [Net.Http.HttpResponseMessage]::new([Net.HttpStatusCode]::Found)
            $response.Headers.Location = [Uri]$route.Redirect
        } elseif ($route.ContainsKey('Status')) {
            $response = [Net.Http.HttpResponseMessage]::new($route.Status)
        } else {
            $response = [Net.Http.HttpResponseMessage]::new([Net.HttpStatusCode]::OK)
            $response.Content = [Net.Http.ByteArrayContent]::new([byte[]]$route.Body)
        }
        return $response
    }

    $definitions = Get-Content -LiteralPath (Join-Path $repoRoot 'app/plugin_workbench/bundles/default-plugins.json') `
        -Encoding UTF8 -Raw | ConvertFrom-Json
    $pins = [ordered]@{}
    foreach ($plugin in $definitions.plugins) {
        $pins[$plugin.role] = $version
        $repository = $plugin.repository.Substring('https://github.com/'.Length)
        $api = "https://api.github.com/repos/$repository"
        Set-PluginRuntimeFixtureJson $api @{ full_name = $repository; id = $plugin.repositoryId; private = $false; visibility = 'public' }
        $archive = New-PluginRuntimeFixtureAsset $repository $tag $plugin.archive (New-PluginRuntimeFixtureArchive $plugin $version)
        $descriptor = @{ schemaVersion = 1; moduleId = $plugin.moduleId; version = $version
            workbenchVersion = $workbenchVersion; workbenchContract = $contract; platform = 'windows-x64'
            asset = @{ name = $plugin.archive; sha256 = $archive.digest.Substring(7) } }
        $bytes = $script:utf8.GetBytes(($descriptor | ConvertTo-Json -Depth 4 -Compress))
        $metadata = New-PluginRuntimeFixtureAsset $repository $tag 'plugin-release.json' $bytes
        Set-PluginRuntimeFixtureJson "$api/releases/tags/$tag" @{ tag_name = $tag; draft = $false
            prerelease = $false; immutable = $true; assets = @($archive, $metadata) }
    }
    [IO.File]::WriteAllText($versionsPath, ($pins | ConvertTo-Json), $script:utf8)
    $downloads = Join-Path $fixture 'downloads'
    $output = $downloads + [IO.Path]::DirectorySeparatorChar
    $lockPath = Copy-PluginRuntimeDefaultPluginReleases $versionsPath $output $contract
    $lock = Get-Content -LiteralPath $lockPath -Encoding UTF8 -Raw | ConvertFrom-Json
    Assert-PluginRuntimeFixture ($lock.formatVersion -eq 2 -and $lock.bundles.Count -eq $definitions.plugins.Count) `
        'The lock should cover every default role.'
    Assert-PluginRuntimeFixture (@(Get-ChildItem -LiteralPath $downloads -Force).Count -eq $definitions.plugins.Count + 1) `
        'The output should contain only the pinned packages and the lock.'
    for ($index = 0; $index -lt $lock.bundles.Count; $index++) {
        $entry = $lock.bundles[$index]
        $plugin = $definitions.plugins[$index]
        $actual = (Get-FileHash -LiteralPath (Join-Path $downloads $plugin.archive) -Algorithm SHA256).Hash.ToLowerInvariant()
        Assert-PluginRuntimeFixture ($entry.role -ceq $plugin.role -and $entry.archive -ceq $plugin.archive -and
            $entry.version -ceq $version -and $entry.sha256 -ceq $actual) 'The lock entry is inconsistent.'
    }

    $runtime = Join-Path $fixture 'runtime'
    $stageScript = Join-Path $repoRoot 'cmake/StageDefaultPlugins.cmake'
    $profilePath = Join-Path $runtime 'system/packages/profile.json'
    & cmake "-DBUNDLE_INPUT=$downloads" "-DBUNDLE_LOCK=$lockPath" "-DBUNDLE_DESTINATION=$runtime" `
        -P $stageScript
    Assert-PluginRuntimeFixture ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $profilePath)) `
        'StageDefaultPlugins should consume the acquired artifacts and version lock.'
    & cmake "-Druntime=$runtime" -P (Join-Path $PSScriptRoot 'platform_update/generic_payload.cmake')
    Assert-PluginRuntimeFixture ($LASTEXITCODE -eq 0) 'Staging must preserve the base manifests and package set.'

    $updatedDownloads = Join-Path $fixture 'updated-downloads'
    [void][IO.Directory]::CreateDirectory($updatedDownloads)
    $changedPlugin = $definitions.plugins[0]
    $updatedVersion = '0.3.6'
    [void](New-PluginRuntimeFixtureArchive $changedPlugin $updatedVersion $updatedDownloads)
    foreach ($plugin in $definitions.plugins) {
        if ($plugin.role -cne $changedPlugin.role) {
            [IO.File]::Copy((Join-Path $downloads $plugin.archive), (Join-Path $updatedDownloads $plugin.archive))
        }
    }
    $startup = Join-Path $runtime 'system/startup'
    [void][IO.Directory]::CreateDirectory($startup)
    $startupMessages = Join-Path $startup 'messages.en.json'
    [IO.File]::WriteAllText($startupMessages, '{}', $script:utf8)
    & cmake "-DBUNDLE_INPUT=$updatedDownloads" "-DBUNDLE_DESTINATION=$runtime" -P $stageScript
    Assert-PluginRuntimeFixture ($LASTEXITCODE -eq 0) 'The runtime should accept another assembled version.'
    $restagedProfile = Get-Content -LiteralPath $profilePath -Encoding UTF8 -Raw | ConvertFrom-Json
    $changedBundle = $restagedProfile.bundles | Where-Object role -CEQ $changedPlugin.role
    $roleDirectory = Join-Path $runtime "system/$($changedPlugin.role)"
    $manifest = Get-Content -LiteralPath (Join-Path $roleDirectory 'module.json') -Encoding UTF8 -Raw | ConvertFrom-Json
    $messages = Get-Content -LiteralPath (Join-Path $roleDirectory 'messages.en.json') -Encoding UTF8 -Raw | ConvertFrom-Json
    $libraryHash = (Get-FileHash -LiteralPath (Join-Path $roleDirectory $changedPlugin.library)).Hash.ToLowerInvariant()
    $archiveHash = (Get-FileHash -LiteralPath (Join-Path $runtime "system/packages/$($changedPlugin.archive)")).Hash.ToLowerInvariant()
    $expectedArchiveHash = (Get-FileHash -LiteralPath (Join-Path $updatedDownloads $changedPlugin.archive)).Hash.ToLowerInvariant()
    Assert-PluginRuntimeFixture ($changedBundle.version -ceq $updatedVersion -and $manifest.moduleVersion -ceq $updatedVersion -and
        $messages.fixture -ceq $updatedVersion -and $libraryHash -ceq $manifest.sha256 -and
        $archiveHash -ceq $expectedArchiveHash -and $changedBundle.sha256 -ceq $expectedArchiveHash) `
        'Restaging must replace the deployed archive, manifest, library, and messages even when ZIP timestamps match.'
    Assert-PluginRuntimeFixture ([IO.File]::ReadAllText($startupMessages) -ceq '{}') `
        'Restaging must preserve the separately installed launcher messages.'

    $wrongLock = Join-Path $fixture 'wrong-format-lock.json'
    $wrongRuntime = Join-Path $fixture 'wrong-format-runtime'
    [IO.File]::WriteAllText($wrongLock, (@{ formatVersion = 1; bundles = $lock.bundles } | ConvertTo-Json -Depth 6), $script:utf8)
    $previousErrorAction = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        $wrongFormatResult = & cmake "-DBUNDLE_INPUT=$downloads" "-DBUNDLE_LOCK=$wrongLock" "-DBUNDLE_DESTINATION=$wrongRuntime" `
            -P (Join-Path $repoRoot 'cmake/StageDefaultPlugins.cmake') 2>&1
        $wrongFormatCode = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previousErrorAction
    }
    Assert-PluginRuntimeFixture ($wrongFormatCode -ne 0 -and (($wrongFormatResult | Out-String) -match 'version 2') -and
        -not (Test-Path -LiteralPath $wrongRuntime)) 'An unsupported release lock format must leave the runtime untouched.'

    $plugin = $definitions.plugins[1]
    $repository = $plugin.repository.Substring('https://github.com/'.Length)
    $assetCdn = "https://release-assets.githubusercontent.com/$repository/$($plugin.archive)"
    $archiveBytes = $script:routes[$assetCdn].Body
    $corrupt = [byte[]]$archiveBytes.Clone()
    $corrupt[0] = $corrupt[0] -bxor 1
    $script:routes[$assetCdn].Body = $corrupt
    Expect-PluginRuntimeFixtureFailure 'corrupt' 'SHA-256 verification failed'
    $script:routes[$assetCdn].Body = $archiveBytes

    $descriptorAddress = "https://github.com/$repository/releases/download/$tag/plugin-release.json"
    $allowedRedirect = $script:routes[$descriptorAddress].Redirect
    $script:routes[$descriptorAddress].Redirect = 'https://release-assets.githubusercontent.com.other.invalid/file'
    Expect-PluginRuntimeFixtureFailure 'redirect' 'outside the approved HTTPS hosts'
    Assert-PluginRuntimeFixture (-not ($script:requested -like '*.other.invalid/*')) 'The off-site redirect must not be requested.'
    $script:routes[$descriptorAddress].Redirect = $allowedRedirect

    $releaseAddress = "https://api.github.com/repos/$repository/releases/tags/$tag"
    $releaseJson = $script:routes[$releaseAddress].Body
    $script:routes[$releaseAddress] = @{ Status = [Net.HttpStatusCode]::NotFound }
    Expect-PluginRuntimeFixtureFailure 'missing' "$($plugin.role) from $($plugin.repository) tag $tag. GitHub returned HTTP 404."
    $script:routes[$releaseAddress] = @{ Body = $releaseJson }
    $mutable = $script:utf8.GetString($releaseJson) | ConvertFrom-Json
    $mutable.immutable = $false
    Set-PluginRuntimeFixtureJson $releaseAddress $mutable
    Expect-PluginRuntimeFixtureFailure 'mutable' 'must be published, stable, and immutable'
    $script:routes[$releaseAddress].Body = $releaseJson

    $descriptorCdn = "https://release-assets.githubusercontent.com/$repository/plugin-release.json"
    $compatibleBytes = $script:routes[$descriptorCdn].Body
    $incompatible = $script:utf8.GetString($compatibleBytes) | ConvertFrom-Json
    $incompatible.workbenchContract = '2'
    $bytes = $script:utf8.GetBytes(($incompatible | ConvertTo-Json -Depth 4 -Compress))
    $incompatibleAsset = New-PluginRuntimeFixtureAsset $repository $tag 'plugin-release.json' $bytes
    $release = $script:utf8.GetString($releaseJson) | ConvertFrom-Json
    $release.assets = @($release.assets[0], $incompatibleAsset)
    Set-PluginRuntimeFixtureJson $releaseAddress $release
    Expect-PluginRuntimeFixtureFailure 'contract' 'does not match the required package and Workbench contract'
    $script:routes[$releaseAddress].Body = $releaseJson
    $script:routes[$descriptorCdn].Body = $compatibleBytes

    Set-PluginRuntimeFixtureJson "https://api.github.com/repos/$repository" `
        @{ full_name = $repository; id = $plugin.repositoryId + 1; private = $false; visibility = 'public' }
    Expect-PluginRuntimeFixtureFailure 'identity' 'does not match the configured identity'

    $packageJson = Join-Path $fixture 'language-package.json'
    $translation = Join-Path $fixture 'l10n.fixture.json'
    [IO.File]::WriteAllText($translation, '{"test":"message"}', $script:utf8)
    $language = @{
        formatVersion = 1; kind = 'language'; moduleId = 'org.pluginruntime.test.language'
        version = '1.0.0'; locale = 'de'; name = 'Fixture'; publisher = 'Fixture'
        translations = @(@{ id = 'org.pluginruntime.desktop'; path = 'l10n.fixture.json' })
    }
    [IO.File]::WriteAllText($packageJson, ($language | ConvertTo-Json -Depth 4), $script:utf8)
    $writer = Join-Path $repoRoot 'cmake/WriteExtensionPackage.cmake'
    $first = Join-Path $fixture 'first.pluginpkg'
    $second = Join-Path $fixture 'second.pluginpkg'
    $firstWrite = & cmake "-DPACKAGE_JSON=$packageJson" "-DOUTPUT=$first" -P $writer 2>&1
    Assert-PluginRuntimeFixture ($LASTEXITCODE -eq 0) "The first package write failed ($LASTEXITCODE). $firstWrite"
    Start-Sleep -Milliseconds 2200
    [IO.File]::SetLastWriteTimeUtc($translation, [DateTime]::UtcNow.AddDays(-1))
    $secondWrite = & cmake "-DPACKAGE_JSON=$packageJson" "-DOUTPUT=$second" -P $writer 2>&1
    Assert-PluginRuntimeFixture ($LASTEXITCODE -eq 0) "The second package write failed ($LASTEXITCODE). $secondWrite"
    Assert-PluginRuntimeFixture ((Get-FileHash -LiteralPath $first).Hash -ceq (Get-FileHash -LiteralPath $second).Hash) `
        'Identical package inputs must produce identical bytes across build times.'

    Write-Output 'Default plugin acquisition and reproducible archive fixtures passed.'
} finally {
    $resolved = (Resolve-Path -LiteralPath $fixture).ProviderPath
    $directory = Get-Item -LiteralPath $resolved -Force
    if ($resolved -ceq $fixture -and $directory.Parent.FullName -ceq $parent -and
        $directory.Name -cmatch '\Aplugin_runtime-pinned-plugins-[a-f0-9]{32}\z' -and
        -not ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $directory.FullName -Recurse -Force
    }
}
