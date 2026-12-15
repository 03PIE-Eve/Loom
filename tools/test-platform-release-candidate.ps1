[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ReleaseLock,
    [Parameter(Mandatory)][string]$LogQuery,
    [string]$PreviousInstaller,
    [pscredential]$SmokeCredential,
    [switch]$VerifyConfigurationRemoval
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'platform-release-verification.ps1')
. (Join-Path $PSScriptRoot 'invoke-platform-installer-smoke.ps1')
Assert-PlatformReleaseSourceConfigured

function Invoke-ReleaseCommand([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command exited with code ${LASTEXITCODE}: $($Arguments -join ' ')" }
}

function Assert-ReleaseCheckout([string]$ExpectedCommit) {
    $current = git -C $root rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $current -cne $ExpectedCommit) { throw 'The release checkout changed.' }
    $changes = @(git -C $root status --porcelain --untracked-files=normal)
    if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'Use a clean, committed checkout for release verification.' }
}

$commit = git -C $root rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Could not read the release commit.' }
Assert-ReleaseCheckout $commit
$source = Get-Content -LiteralPath (Join-Path $root 'CMakeLists.txt') -Raw -Encoding UTF8
$version = [regex]::Match($source, '(?m)^project\(PluginRuntime VERSION ([0-9]+\.[0-9]+\.[0-9]+)(?=[ )])').Groups[1].Value
$contract = [regex]::Match($source, '(?m)^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([1-9][0-9]*)\)\r?$').Groups[1].Value
if (!$version -or !$contract) { throw 'Could not read the PluginRuntime version and Workbench bundle contract.' }
$tag = "v$version"
$headers = @{ Accept = 'application/vnd.github+json' }
$token = if ($env:GH_TOKEN) { $env:GH_TOKEN } else { $env:GITHUB_TOKEN }
if ($token) { $headers.Authorization = "Bearer $token" }
$official = Get-PlatformBaseline {
    param($endpoint)
    $result = Invoke-RestMethod -Uri "https://api.github.com/repos/$platformRepository$endpoint" -Headers $headers -TimeoutSec 45 -MaximumRedirection 0
    if ($endpoint -match '[?]per_page=' -and $result -isnot [array]) { throw "Invalid GitHub release list: $endpoint" }
    return $result
}
Assert-PlatformReleaseBaseline $official $official $tag
$previous = $null
if ($official) {
    if (!$PreviousInstaller) { throw "Provide the official $($official.tag) installer for managed upgrade verification." }
    $previous = Get-Item -LiteralPath $PreviousInstaller
    if ($previous.Length -ne $official.size -or
        (Get-FileHash -LiteralPath $previous.FullName -Algorithm SHA256).Hash -ine $official.sha256) {
        throw "The installer does not match the official $($official.tag) baseline."
    }
} elseif ($PreviousInstaller) {
    throw 'The first installation requires an account without a previous installer.'
}
$query = Get-Item -LiteralPath $LogQuery
$querySha256 = (Get-FileHash -LiteralPath $query.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
$lock = Get-Item -LiteralPath $ReleaseLock
$assets = $lock.DirectoryName

$run = Join-Path $root "build/release-candidate-$version-$([guid]::NewGuid().ToString('N').Substring(0, 12))"
$build = Join-Path $run 'build'
$runtime = Join-Path $run 'runtime'
$testXml = Join-Path $run 'ctest.xml'
$lockSnapshot = Join-Path $run 'release-lock.json'
$null = New-Item -ItemType Directory -Path $run
Copy-Item -LiteralPath $lock.FullName -Destination $lockSnapshot
$pluginLock = Get-Content -LiteralPath $lockSnapshot -Raw -Encoding UTF8 | ConvertFrom-Json
Write-Host "Release candidate evidence: $run"

function Invoke-FirstUpgradeRehearsal([hashtable]$Parameters) {
    $releaseVersion = [version]$version
    $nextVersion = "$($releaseVersion.Major).$($releaseVersion.Minor).$($releaseVersion.Build + 1)"
    $checkout = Join-Path $run 'r-src'
    $variantBuild = Join-Path $run 'r-build'
    Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'add', '--detach', $checkout, $commit)
    $cmakeFile = Join-Path $checkout 'CMakeLists.txt'
    $before = [IO.File]::ReadAllText($cmakeFile)
    try {
        $after = $before.Replace("project(PluginRuntime VERSION $version ", "project(PluginRuntime VERSION $nextVersion ")
        if ($after -ceq $before) { throw 'Rehearsal version did not change.' }
        [IO.File]::WriteAllText($cmakeFile, $after)
        Invoke-ReleaseCommand cmake @('--preset', 'ela-installer-msvc-release', '-S', $checkout, '-B', $variantBuild)
        Invoke-ReleaseCommand cmake @('--build', $variantBuild, '--target', 'plugin_runtime_windows_installer')
    } finally {
        Invoke-ReleaseCommand git @('-C', $checkout, 'restore', '--worktree', '--', 'CMakeLists.txt')
        Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'remove', $checkout)
    }
    $variantDist = Join-Path $variantBuild 'dist'
    $next = Get-Content -LiteralPath (Join-Path $variantDist 'platform-release.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    Assert-PlatformManifest $next "v$nextVersion"
    $setup = @(Get-ChildItem -LiteralPath $variantDist -File | Where-Object { $_.Length -eq $next.asset.size -and
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -ieq $next.asset.sha256 })
    if ($setup.Count -ne 1) { throw 'Missing private next-version rehearsal installer.' }
    $rehearsal = $Parameters.Clone()
    $rehearsal.PreviousInstaller = $Parameters.Installer
    $rehearsal.Installer = $setup[0].FullName
    $rehearsal.WorkbenchSha256 = (Get-FileHash -LiteralPath (Join-Path $variantBuild 'bin/workbench.exe') -Algorithm SHA256).Hash
    Invoke-CandidateSmoke $rehearsal $run 'rehearsal-evidence' $SmokeCredential
}

$savedAssets = $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS
$savedLock = $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK
$savedPath = $env:Path
try {
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = $assets
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = $lockSnapshot
    $configure = @('--preset', 'ela-installer-msvc-release', '-S', $root, '-B', $build,
        '-DBUILD_TESTING=ON', "-DPLUGIN_RUNTIME_TEST_PLUGIN_ASSETS=$runtime")
    if ($env:PLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX) {
        $configure += "-DPLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX=$env:PLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX"
    }
    Invoke-ReleaseCommand cmake $configure
    Invoke-ReleaseCommand cmake @('--build', $build, '--target',
        'plugin_runtime_windows_installer', 'plugin_runtime_platform_bundle_probe', 'plugin_runtime_platform_handoff_tests')
    Invoke-ReleaseCommand cmake @('--install', $build, '--config', 'Release', '--component', 'PluginRuntimeRuntime', '--prefix', $runtime)
    Invoke-ReleaseCommand cmake @("-DBUNDLE_INPUT=$assets", "-DBUNDLE_DESTINATION=$runtime",
        "-DBUNDLE_LOCK=$lockSnapshot", "-DBUNDLE_WORKBENCH_CONTRACT=$contract",
        '-P', (Join-Path $root 'cmake/StageDefaultPlugins.cmake'))

    $pattern = '^(' + (($platformReleaseRequiredTests | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')$'
    $env:Path = "$(Join-Path $env:PLUGIN_RUNTIME_QT5152_ROOT 'bin');$savedPath"
    Invoke-ReleaseCommand ctest @('--test-dir', $build, '-R', $pattern, '--no-tests=error',
        '--output-on-failure', '--output-junit', $testXml)
    [xml]$results = Get-Content -LiteralPath $testXml -Raw
    $cases = $results.SelectNodes('//testcase')
    $tests = foreach ($name in $platformReleaseRequiredTests) {
        $matchingCases = @($cases | Where-Object { $_.GetAttribute('name') -ceq $name })
        if ($matchingCases.Count -ne 1 -or $matchingCases[0].GetAttribute('status') -cne 'run' -or
            $matchingCases[0].SelectSingleNode('failure|error|skipped')) {
            throw "Required release test did not pass: $name"
        }
        @{ name = $name; status = 'passed' }
    }

    $dist = Join-Path $build 'dist'
    $manifestPath = Join-Path $dist 'platform-release.json'
    $manifest = Get-Content -LiteralPath $manifestPath -Encoding UTF8 -Raw | ConvertFrom-Json
    Assert-PlatformManifest $manifest $tag
    $built = @(Get-ChildItem -LiteralPath $dist -File | Where-Object { $_.Length -eq $manifest.asset.size -and
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -ieq $manifest.asset.sha256 })
    if ($built.Count -ne 1) { throw 'Expected exactly one local installer matching the release manifest.' }
    $installer = $built[0].FullName
    $installerSha256 = $manifest.asset.sha256
    $workbench = Join-Path $runtime 'workbench.exe'
    $smoke = @{
        Installer = $installer
        LogQuery = $query.FullName
        ReleaseLock = $lockSnapshot
        WorkbenchSha256 = (Get-FileHash -LiteralPath $workbench -Algorithm SHA256).Hash
    }
    $smoke.DefaultInstallLocation = $true
    if ($VerifyConfigurationRemoval) { $smoke.VerifyConfigurationRemoval = $true }
    Invoke-CandidateSmoke $smoke $run 'fresh-install' $SmokeCredential
    $smoke.Remove('VerifyConfigurationRemoval')
    $smoke.Remove('DefaultInstallLocation')
    $rehearsalResult = $null
    if ($previous) {
        $baselinePath = Join-Path $run 'baseline-setup.exe'
        Copy-Item -LiteralPath $previous.FullName -Destination $baselinePath
        if ((Get-FileHash -LiteralPath $baselinePath -Algorithm SHA256).Hash -ine $official.sha256) { throw 'Baseline copy changed.' }
        $smoke.PreviousInstaller = $baselinePath
        Invoke-CandidateSmoke $smoke $run 'managed-upgrade' $SmokeCredential
        $installationMode = 'managed-upgrade'
    } else {
        Invoke-FirstUpgradeRehearsal $smoke
        $installationMode = 'first-install'
        $rehearsalResult = 'passed'
    }
    if ((Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash -ine $installerSha256 -or
        ($previous -and (Get-FileHash -LiteralPath $previous.FullName -Algorithm SHA256).Hash -ine $official.sha256) -or
        (Get-FileHash -LiteralPath $query.FullName -Algorithm SHA256).Hash -ine $querySha256) {
        throw 'An installer or the log query program changed during verification.'
    }
    Assert-ReleaseCheckout $commit

    $report = [ordered]@{
        formatVersion = 3
        commit = $commit
        tag = $tag
        workbenchContract = $contract
        installer = @{ size = $manifest.asset.size; sha256 = $installerSha256 }
        installationMode = $installationMode
        previousInstaller = $official
        managedUpgradeRehearsal = $rehearsalResult
        pluginLock = $pluginLock
        logQuerySha256 = $querySha256
        tests = @($tests)
        installerSmoke = 'passed'
    }
    $pending = Join-Path $run 'verification.tmp'
    [IO.File]::WriteAllText($pending, ($report | ConvertTo-Json -Depth 8) + [Environment]::NewLine)
    $defaults = Get-Content -LiteralPath (Join-Path $root 'app/plugin_workbench/bundles/default-plugins.json') -Raw -Encoding UTF8 |
        ConvertFrom-Json
    $verification = @{
        ReportPath = $pending
        Tag = $tag
        Commit = $commit
        Contract = $contract
        InstallerSize = $manifest.asset.size
        InstallerSha256 = $installerSha256
        DefaultPlugins = $defaults.plugins
    }
    $null = Assert-PlatformReleaseVerification @verification
    $reportPath = Join-Path $run 'verification.json'
    [IO.File]::Move($pending, $reportPath)
    Write-Host "Verified installer: $installer"
    Write-Host "SHA-256: $installerSha256"
    Write-Output $reportPath
} finally {
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS = $savedAssets
    $env:PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK = $savedLock
    $env:Path = $savedPath
}
