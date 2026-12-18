#Requires -Version 7

<#
.SYNOPSIS
在独立 Windows 进程中监测一次工作台会话，保留每分钟的宿主快照和系统资源读数。
.PARAMETER Runtime
同批候选安装目录，或非正式测试的四仓联装目录。
.PARAMETER Probe
同一修订的 Release 工作台探针。复制到隔离副本，不修改原安装。
.PARAMETER Output
尚不存在的证据目录。每轮使用新目录，失败记录不可续接。
.PARAMETER Collect
仅在明确请求正式采集时启用。已发布版本的核验请使用 invoke-runtime-soak.ps1。
.PARAMETER Installer
正式采集时用于验证候选的安装器。
.PARAMETER Verification
同一候选的 verification.json，含三个预装角色的锁定摘要。
.PARAMETER Smoke
只演练三次实际停启，拒绝混作正式计量。
.PARAMETER Stress
五小时同进程强化测试，单独留证，不计入正式计量。
.OUTPUTS
离线复核器的统计结果。失败保留不完整记录并返回错误。
#>
[CmdletBinding(DefaultParameterSetName = 'Collect')]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Probe,
    [Parameter(Mandatory)][string]$Output,
    [Parameter(ParameterSetName='Collect')][switch]$Collect,
    [Parameter(Mandatory, ParameterSetName='Collect')][string]$Installer,
    [Parameter(Mandatory, ParameterSetName='Collect')][string]$Verification,
    [Parameter(Mandatory, ParameterSetName='Smoke')][switch]$Smoke,
    [Parameter(Mandatory, ParameterSetName='Stress')][switch]$Stress
)
$ErrorActionPreference = 'Stop'
if (!$Collect -and !$Smoke -and !$Stress) { throw 'Select -Smoke, -Stress or -Collect explicitly.' }
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64' -or
    ![Environment]::Is64BitProcess -or ![Environment]::UserInteractive -or (Get-Process -Id $PID).SessionId -eq 0) {
    throw 'An interactive Windows x64 desktop is required.'
}
$root = Split-Path -Parent $PSScriptRoot
$defaults = (Get-Content -Raw -LiteralPath "$root/app/plugin_workbench/bundles/default-plugins.json" | ConvertFrom-Json).plugins
$runtimePath = (Resolve-Path -LiteralPath $Runtime).Path
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ((Test-Path -LiteralPath $destination) -or
    $destination.StartsWith($runtimePath.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use a new output directory outside the installation.'
}
$python = (Get-Command python -CommandType Application | Select-Object -First 1).Source
if (!$python) { throw 'Python 3 is required for verification.' }
if ($Collect) {
    . "$PSScriptRoot/platform-release-verification.ps1"
    $commit = git -C $root rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Missing platform revision.' }
    $source = Get-Content -Raw -LiteralPath "$root/CMakeLists.txt"
    $version = [regex]::Match($source, '(?m)^project\(PluginRuntime VERSION ([0-9.]+)').Groups[1].Value
    $contract = [regex]::Match($source, '(?m)^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT ([0-9]+)\)').Groups[1].Value
    $candidate = Get-Item -LiteralPath $Installer
    $sha = (Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash.ToLowerInvariant()
    $null = Assert-PlatformReleaseVerification $Verification "v$version" $commit $contract $candidate.Length $sha $defaults
}
$null = New-Item -ItemType Directory -Path $destination
$app = Join-Path $destination 'runtime'
Copy-Item -LiteralPath $runtimePath -Destination $app -Recurse
$exe = Join-Path $app 'plugin_runtime_soak_probe.exe'
if (Test-Path -LiteralPath $exe) { throw 'Unexpected probe in the installation.' }
Copy-Item -LiteralPath $Probe -Destination $exe
$files = [ordered]@{ probe = $exe; workbench = "$app/workbench.exe" }
foreach ($item in $defaults) {
    $files[$item.role] = "$app/system/packages/$($item.archive)"
    $files[$item.moduleId] = "$app/system/$($item.role)/$($item.library)"
}
if ($Collect) {
    $files.installer = $candidate.FullName
    $files.verification = Join-Path $destination 'verification.json'
    Copy-Item -LiteralPath $Verification -Destination $files.verification
}

<#
.SYNOPSIS
重新读取安装器、探针、工作台及三个角色归档和实际动态库。
.OUTPUTS
以制品标识为键的 SHA-256 表，不记录用户目录。
#>
function Measure-SoakArtifacts {
    $digests = [ordered]@{}
    foreach ($entry in $files.GetEnumerator()) {
        $digests[$entry.Key] = (Get-FileHash -LiteralPath $entry.Value -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    return $digests
}

$initial = Measure-SoakArtifacts
if ($Collect) {
    $verified = Get-Content -Raw -LiteralPath $files.verification | ConvertFrom-Json
    if ($initial.installer -cne $verified.installer.sha256) { throw 'Installer changed.' }
    foreach ($pin in $verified.pluginLock.bundles) {
        if ($initial[$pin.role] -cne $pin.sha256) { throw 'Unverified role archive.' }
    }
}
$null = & $python "$PSScriptRoot/runtime_soak.py" $app --check-roles
if ($LASTEXITCODE -ne 0) { throw 'Installed role DLLs failed verification.' }
$process = [Diagnostics.Process]::new()
$info = $process.StartInfo
$info.FileName = $exe
$info.WorkingDirectory = $app
$info.UseShellExecute = $false
$info.RedirectStandardOutput = $true
$info.RedirectStandardInput = $true
$info.ArgumentList.Add($(if ($Smoke) { '--smoke' } elseif ($Stress) { '--stress' } else { '--collect' }))
$info.ArgumentList.Add((Join-Path $destination 'workspace'))
$info.Environment.Remove('GH_TOKEN') | Out-Null
$info.Environment.Remove('GITHUB_TOKEN') | Out-Null
$log = Join-Path $destination 'samples.jsonl'
$last = if ($Smoke) { 3 } elseif ($Stress) { 300 } else { 1500 }
$timer = [Diagnostics.Stopwatch]::StartNew()
if (!$process.Start()) { throw 'Workbench probe failed to start.' }
try {
    $id = $process.Id
    $started = $process.StartTime.ToUniversalTime().Ticks
    $run = [ordered]@{ version = 1; platform = 'windows-x64'; smoke = [bool]$Smoke; pid = $id
        started = $started; monitor = $PID; files = $initial }
    if ($Stress) { $run.stress = $true }
    $run | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 -LiteralPath "$destination/run.json"
    for ($tick = 0; $tick -le $last + 1; ++$tick) {
        $read = $process.StandardOutput.ReadLineAsync()
        if (!$read.Wait(100000) -or !$read.Result) { throw "Missing heartbeat or close receipt $tick." }
        $sample = $read.Result | ConvertFrom-Json -AsHashtable
        if ($sample.pid -ne $id) { throw 'Unexpected host PID.' }
        if ($tick -gt $last) { break }
        $process.Refresh()
        if ($process.HasExited -or $process.StartTime.ToUniversalTime().Ticks -ne $started -or $sample.tick -ne $tick) {
            throw "Process replaced or heartbeat out of order at $tick."
        }
        $row = [ordered]@{ pid = $process.Id; started = $started; elapsedMs = $timer.ElapsedMilliseconds
            wallMs = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds(); privateBytes = $process.PrivateMemorySize64
            handles = $process.HandleCount; threads = $process.Threads.Count; host = $sample
            files = Measure-SoakArtifacts }
        $row | ConvertTo-Json -Compress -Depth 10 | Add-Content -Encoding utf8 -LiteralPath $log
        if (($row.files | ConvertTo-Json -Compress) -cne ($initial | ConvertTo-Json -Compress)) {
            throw "Artifacts changed at $tick."
        }
        if ($tick % 10 -eq 0) {
            Write-Host "Soak pid=$id tick=$tick/$last privateBytes=$($row.privateBytes) handles=$($row.handles) threads=$($row.threads) objects=$($sample.objects)"
        }
        if ($tick -eq $last) { $process.StandardInput.WriteLine('finish') }
    }
    if (!$process.WaitForExit(60000) -or $process.ExitCode -ne 0 -or $process.StandardOutput.ReadToEnd().Length) {
        throw 'Unconfirmed workbench exit.'
    }
    $exit = [ordered]@{ pid = $id; started = $started; elapsedMs = $timer.ElapsedMilliseconds
        wallMs = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds(); exitCode = $process.ExitCode; host = $sample
        files = Measure-SoakArtifacts; samplesSha256 = (Get-FileHash -LiteralPath $log -Algorithm SHA256).Hash.ToLowerInvariant() }
    $exit | ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 -LiteralPath "$destination/exit.json"
} finally {
    if (!$process.HasExited) { $process.Kill(); $null = $process.WaitForExit(10000) }
    $process.Dispose()
}
$arguments = @("$PSScriptRoot/runtime_soak.py", $destination)
if ($Smoke) { $arguments += '--smoke' }
if ($Stress) { $arguments += '--stress' }
$review = & $python @arguments
if ($LASTEXITCODE -ne 0) { throw 'Soak evidence verification failed.' }
$review | Set-Content -LiteralPath "$destination/review.json" -Encoding utf8
$review
