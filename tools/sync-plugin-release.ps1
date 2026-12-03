#Requires -Version 7.0
[CmdletBinding()]
param(
    [switch]$Setup,
    [switch]$BuildOnly,
    [string]$Branch,
    [string]$SdkRoot,
    [string]$QtRoot,
    [string]$VisualStudio,
    [string]$BuildDirectory = 'build/sync-release'
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'plugin-release-notes.ps1')
$git = Get-Command git -CommandType Application | Select-Object -First 1 -ExpandProperty Source

function Invoke-ReleaseGit([string[]]$Arguments) {
    & $git @Arguments
    if ($LASTEXITCODE -ne 0) { throw "git $($Arguments[0]) failed with exit code $LASTEXITCODE." }
}

function Confirm-Sdk([string]$Path) {
    $contract = Join-Path $Path 'lib/cmake/PluginRuntime/WorkbenchHostReleaseContract.cmake'
    if (!(Test-Path -LiteralPath $contract -PathType Leaf)) { throw 'Select an installed PluginRuntime Workbench SDK.' }
    $values = Get-Content -Raw -LiteralPath $contract
    $version = [regex]::Match($values, 'set\(WorkbenchHost_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"\)')
    $bundle = [regex]::Match($values, 'set\(WorkbenchHost_BUNDLE_CONTRACT "([1-9][0-9]*)"\)')
    if (!$version.Success -or !$bundle.Success) { throw 'The SDK does not declare its release version and contract.' }
    return @{ Version = $version.Groups[1].Value; Contract = $bundle.Groups[1].Value }
}

function Assert-ReleaseBranch([string]$Expected) {
    Invoke-ReleaseGit @('check-ref-format', "refs/heads/$Expected")
    $checkedOut = Invoke-ReleaseGit @('branch', '--show-current')
    if ($checkedOut -cne $Expected) { throw "Check out the configured release branch $Expected." }
}

function Build-Plugin {
    $env:PLUGIN_RUNTIME_WORKBENCH_SDK = $SdkRoot
    $env:PLUGIN_RUNTIME_WORKBENCH_VERSION = $sdk.Version
    $cmakeArgs = @('--preset', $preset, '-B', $build)
    if ($platform -ceq 'windows-x64') {
        $cmakeArgs += "-DWorkbenchHost_DIR=$(Join-Path $SdkRoot 'lib/cmake/WorkbenchHost')"
        $cmakeArgs += "-DPluginRuntime_DIR=$(Join-Path $SdkRoot 'lib/cmake/PluginRuntime')"
        $QtRoot = Invoke-ReleaseGit @('config', '--local', '--get', 'plugin_runtime.release.qt')
        $VisualStudio = Invoke-ReleaseGit @('config', '--local', '--get', 'plugin_runtime.release.vs')
        $compiler = Get-Content -Raw -LiteralPath (Join-Path $SdkRoot 'sdk-build.json') | ConvertFrom-Json
        if ($compiler.vcToolsVersion -cnotmatch '\A[0-9]+\.[0-9]+\.[0-9]+\z') { throw 'The SDK is missing its MSVC toolset declaration.' }
        $inherited = @{}
        $preserve = @('APPDATA', 'LOCALAPPDATA', 'USERPROFILE', 'HOMEPATH')
        foreach ($name in @('PATH') + $preserve) {
            $inherited[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
        }
        Import-Module (Join-Path $VisualStudio 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
        Enter-VsDevShell -VsInstallPath $VisualStudio -Arch amd64 -HostArch amd64 -SkipAutomaticLocation -DevCmdArguments "-vcvars_ver=$($compiler.vcToolsVersion)"
        foreach ($name in $preserve) {
            [Environment]::SetEnvironmentVariable($name, $inherited[$name], 'Process')
        }
        $env:PLUGIN_RUNTIME_QT5152_ROOT = $QtRoot
        $env:PATH = (Join-Path $QtRoot 'bin') + ';' + (Join-Path $SdkRoot 'bin') + ';' + $env:PATH + ';' + $inherited['PATH']
        $env:TMP = $env:TEMP = (New-Item -ItemType Directory -Force -Path (Join-Path $build 'tmp')).FullName
        $clDirectory = Split-Path -Parent (Get-Command cl.exe).Source
        if (Test-Path -LiteralPath (Join-Path $clDirectory '1033/clui.dll')) {
            $env:VSLANG = '1033'
            $cmakeArgs += '-DPLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX=Note: including file:'
        } elseif (Test-Path -LiteralPath (Join-Path $clDirectory '2052/clui.dll')) {
            $env:VSLANG = '2052'
            $cmakeArgs += '-DPLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX=注意: 包含文件:'
        }
    }

    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw 'Plugin configuration failed.' }
    & cmake --build $build --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Plugin build failed.' }
    if ($platform -ceq 'windows-x64') {
        & ctest --test-dir $build --output-on-failure --no-tests=error --parallel 2
        if ($LASTEXITCODE -ne 0) { throw 'Plugin tests failed.' }
    }
}

$root = Invoke-ReleaseGit @('rev-parse', '--show-toplevel')
Push-Location -LiteralPath $root
try {
    $descriptor = Get-Content -Raw -LiteralPath 'package.json' | ConvertFrom-Json
    $source = $descriptor.updateSource
    if ($source.repository -cnotmatch '\Ahttps://github\.com/([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)\z' -or
        $source.repositoryId -isnot [long] -or $source.repositoryId -lt 1) {
        throw 'package.json must declare a public GitHub updateSource and its numeric repositoryId.'
    }
    $repository = $Matches[1]
    $remote = Invoke-ReleaseGit @('remote', 'get-url', '--push', 'origin')
    if ($remote -cnotin @($source.repository, "$($source.repository).git")) {
        throw 'The origin push URL must match package.json updateSource.'
    }
    switch -CaseSensitive ($descriptor.kind) {
        { $_ -cin 'desktop', 'service' } {
            $versionFile = 'CMakeLists.txt'
            $versionPattern = '(?m)^project\([A-Za-z0-9_.+-]+ +VERSION +(?<version>[0-9]+\.[0-9]+\.[0-9]+)(?= |\))'
            $preset = if ($_ -ceq 'desktop') { 'msvc-test-release' } else { 'msvc-release' }
            $assetDirectory = 'bin/system/packages'
            $platform = 'windows-x64'
        }
        'language' {
            $versionFile = 'package.json'
            $versionPattern = '(?m)^ +"version" *: *"(?<version>[0-9]+\.[0-9]+\.[0-9]+)"'
            $preset = 'release'
            $assetDirectory = 'dist'
            $platform = 'any'
        }
        default { throw "No release build preset is defined for plugin kind $($descriptor.kind)." }
    }

    if ($Setup) {
        Assert-ReleaseBranch $Branch
        $SdkRoot = (Resolve-Path -LiteralPath $SdkRoot).Path
        $null = Confirm-Sdk $SdkRoot
        $BuildDirectory = [IO.Path]::GetFullPath($BuildDirectory, $root)
        $buildRoot = [IO.Path]::GetFullPath('build', $root) + [IO.Path]::DirectorySeparatorChar
        if (!$BuildDirectory.StartsWith($buildRoot, [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Use a build directory inside this repository''s build folder.'
        }
        $settings = [ordered]@{
            'plugin_runtime.release.branch' = $Branch
            'plugin_runtime.release.sdk' = $SdkRoot
            'plugin_runtime.release.build' = $BuildDirectory
            'plugin_runtime.release.syncScript' = $PSCommandPath
            'plugin_runtime.release.publisher' = Join-Path $PSScriptRoot 'publish-plugin-release.ps1'
            'alias.sync-release' = '!pwsh -NoLogo -NoProfile -File "$(git config --local --get plugin_runtime.release.syncScript)"'
        }
        if ($platform -ceq 'windows-x64') {
            $settings['plugin_runtime.release.qt'] = (Resolve-Path -LiteralPath $QtRoot).Path
            $settings['plugin_runtime.release.vs'] = (Resolve-Path -LiteralPath $VisualStudio).Path
        }
        $hookPath = Invoke-ReleaseGit @('rev-parse', '--path-format=absolute', '--git-path', 'hooks/plugin_runtime-publish')
        $hook = @'
#!/bin/sh
set -eu
publisher=$(git config --local --get plugin_runtime.release.publisher)
exec pwsh -NoLogo -NoProfile -File "$publisher" -Repository "$1" -RepositoryId "$2" -Branch "$3" -Commit "$4" -ManifestPath "$5"
'@
        $newline = [string][char]10
        $hook = ($hook -creplace '\r\n', $newline).TrimEnd()
        if ((Test-Path -LiteralPath $hookPath) -and
            ((Get-Content -Raw -LiteralPath $hookPath) -creplace '\r\n', $newline).TrimEnd() -cne $hook) {
            throw "A different plugin_runtime-publish hook is already installed at $hookPath."
        }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $hookPath) | Out-Null
        [IO.File]::WriteAllText($hookPath, $hook + $newline)
        foreach ($entry in $settings.GetEnumerator()) {
            Invoke-ReleaseGit @('config', '--local', $entry.Key, $entry.Value)
        }
        Write-Host "Configured git sync-release for origin/$Branch."
        return
    }

    $Branch = Invoke-ReleaseGit @('config', '--local', '--get', 'plugin_runtime.release.branch')
    Assert-ReleaseBranch $Branch
    $SdkRoot = Invoke-ReleaseGit @('config', '--local', '--get', 'plugin_runtime.release.sdk')
    $sdk = Confirm-Sdk $SdkRoot
    $build = Invoke-ReleaseGit @('config', '--local', '--get', 'plugin_runtime.release.build')
    if ($BuildOnly) {
        Build-Plugin
        return
    }
    $gitDir = Invoke-ReleaseGit @('rev-parse', '--path-format=absolute', '--git-common-dir')
    $lock = [IO.File]::Open((Join-Path $gitDir 'plugin_runtime-release.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    try {
        if (Invoke-ReleaseGit @('status', '--porcelain')) { throw 'Commit the changes intended for release before running git sync-release.' }
        $head = Invoke-ReleaseGit @('rev-parse', 'HEAD')
        $contents = Get-Content -Raw -LiteralPath $versionFile
        $declarations = [regex]::Matches($contents, $versionPattern)
        if ($declarations.Count -ne 1) { throw "Expected one version declaration in $versionFile." }
        $version = $declarations[0].Groups['version']
        $next = [version]$version.Value
        $tags = @{}
        foreach ($line in (Invoke-ReleaseGit @('ls-remote', '--tags', 'origin', 'refs/tags/v*'))) {
            if ($line -cmatch '\A([0-9a-f]{40}|[0-9a-f]{64})\s+refs/tags/v((?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2})(\^\{\})?\z') {
                if ($Matches[3] -or !$tags.ContainsKey($Matches[2])) { $tags[$Matches[2]] = $Matches[1] }
            }
        }
        $latest = $tags.Keys | ForEach-Object { [version]$_ } | Sort-Object -Descending | Select-Object -First 1
        if ($latest -and $next -le $latest -and $tags[$next.ToString()] -cne $head) {
            $next = [version]::new($latest.Major, $latest.Minor, $latest.Build + 1)
        }
        $notes = $null
        if ($tags[$next.ToString()] -cne $head) {
            if (!(Test-Path -LiteralPath 'CHANGELOG.md' -PathType Leaf)) {
                throw "Add CHANGELOG.md with a '## $next' release entry before syncing."
            }
            $changelog = [IO.File]::ReadAllText((Join-Path $root 'CHANGELOG.md'), [Text.UTF8Encoding]::new($false, $true))
            $notes = Get-PluginReleaseNotes $changelog $next.ToString()
        }
        if ($next.ToString() -cne $version.Value) {
            [IO.File]::WriteAllText((Join-Path $root $versionFile), $contents.Remove($version.Index, $version.Length).Insert($version.Index, $next.ToString()))
            Invoke-ReleaseGit @('add', '--', $versionFile)
            Invoke-ReleaseGit @('commit', '-m', "release: prepare v$next", '--', $versionFile)
            $head = Invoke-ReleaseGit @('rev-parse', 'HEAD')
        }

        # Visual Studio changes the process environment. Keep Git and credentials in the caller.
        & (Get-Process -Id $PID).Path -NoLogo -NoProfile -File $PSCommandPath -BuildOnly
        if ($LASTEXITCODE -ne 0) { throw 'The plugin build process failed.' }

        $manifest = Join-Path (Join-Path $build $assetDirectory) 'plugin-release.json'
        $release = Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json
        if ($release.version -cne $next.ToString() -or $release.workbenchVersion -cne $sdk.Version -or
            $release.workbenchContract -cne $sdk.Contract -or $release.platform -cne $platform) {
            throw 'The built release manifest does not match the source version and SDK.'
        }
        if ($notes -and (Read-PluginArchiveReleaseNotes (Join-Path (Split-Path $manifest) $release.asset.name) $release.version) -cne $notes) {
            throw 'Packaged release notes differ from the committed CHANGELOG.md entry.'
        }
        if ((Invoke-ReleaseGit @('rev-parse', 'HEAD')) -cne $head -or (Invoke-ReleaseGit @('status', '--porcelain'))) {
            throw 'Source changed during the release build.'
        }
        Invoke-ReleaseGit @('push', 'origin', "${head}:refs/heads/$Branch")
        Invoke-ReleaseGit @('hook', 'run', 'plugin_runtime-publish', '--', $repository, [string]$source.repositoryId, $Branch, $head, $manifest)
    } finally {
        $lock.Dispose()
    }
} finally {
    Pop-Location
}
