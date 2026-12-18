<#
.SYNOPSIS
运行候选构建命令，非零退出码使本次验证失败。
.PARAMETER Command
外部命令名。
.PARAMETER Arguments
按实参传递的字符串序列。
.OUTPUTS
外部命令的标准输出。
#>
function Invoke-ReleaseCommand([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command exited with code ${LASTEXITCODE}: $($Arguments -join ' ')" }
}

<#
.SYNOPSIS
只在独立工作树递增产品补丁号，用锁定三角色构建演练安装器。不写发布报告或修改原检出。
.PARAMETER Root
当前源码仓库根目录。
.PARAMETER Run
新建的隔离演练目录。
.PARAMETER Commit
待验证的已提交版本。
.PARAMETER Version
源码中的原始产品版本。
.OUTPUTS
临时安装器路径、版本和已核对的摘要。
#>
function New-PrivateUpgradeInstaller([string]$Root, [string]$Run, [string]$Commit, [string]$Version) {
    $releaseVersion = [version]$version
    $nextVersion = "$($releaseVersion.Major).$($releaseVersion.Minor).$($releaseVersion.Build + 1)"
    $checkout = Join-Path $run 'r-src'
    $variantBuild = Join-Path $run 'r-build'
    Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'add', '--detach', $checkout, $commit) | Out-Host
    $cmakeFile = Join-Path $checkout 'CMakeLists.txt'
    $before = [IO.File]::ReadAllText($cmakeFile)
    try {
        $after = $before.Replace("project(PluginRuntime VERSION $version ", "project(PluginRuntime VERSION $nextVersion ")
        if ($after -ceq $before) { throw 'Rehearsal version did not change.' }
        [IO.File]::WriteAllText($cmakeFile, $after)
        Invoke-ReleaseCommand cmake @('--preset', 'ela-installer-msvc-release', '-S', $checkout, '-B', $variantBuild) | Out-Host
        Invoke-ReleaseCommand cmake @('--build', $variantBuild, '--target', 'plugin_runtime_windows_installer') | Out-Host
    } finally {
        Invoke-ReleaseCommand git @('-C', $checkout, 'restore', '--worktree', '--', 'CMakeLists.txt') | Out-Host
        Invoke-ReleaseCommand git @('-C', $root, 'worktree', 'remove', $checkout) | Out-Host
    }
    $variantDist = Join-Path $variantBuild 'dist'
    $next = Get-Content -LiteralPath (Join-Path $variantDist 'platform-release.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    Assert-PlatformManifest $next "v$nextVersion"
    $setup = @(Get-ChildItem -LiteralPath $variantDist -File | Where-Object { $_.Length -eq $next.asset.size -and
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -ieq $next.asset.sha256 })
    if ($setup.Count -ne 1) { throw 'Missing private next-version rehearsal installer.' }
    return @{
        Version = $nextVersion
        Installer = $setup[0].FullName
        InstallerSha256 = $next.asset.sha256
        WorkbenchSha256 = (Get-FileHash -LiteralPath (Join-Path $variantBuild 'bin/workbench.exe') -Algorithm SHA256).Hash
    }
}
