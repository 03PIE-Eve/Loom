#requires -Version 7.2

<#
.SYNOPSIS
在 Windows x64 的 MSVC 开发终端中检验独立 SDK 消费流程。
.DESCRIPTION
核对指定发布包的摘要，解压到新的含空格路径。构建并运行随包示例与独立消费者，
检查实际 Core DLL、服务失效及恢复，并验证静态 CRT 配置应被拒绝。
.PARAMETER SdkZip
Workbench SDK 2.2.0 的 Windows x64 发布包路径。
.PARAMETER Evidence
新建或空的结果目录。已有记录将保留，重复使用非空目录会停止执行。
.OUTPUTS
在结果目录生成 run.log 和 result.json。全部检查符合预期时进程返回 0，否则返回非零。
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $SdkZip,
    [Parameter(Mandatory)] [string] $Evidence
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Evidence = [IO.Path]::GetFullPath($Evidence, $PWD.Path)
[void][IO.Directory]::CreateDirectory($Evidence)
if (Get-ChildItem -Force -LiteralPath $Evidence) { throw 'Use a fresh evidence directory' }
$log = Join-Path $Evidence 'run.log'
$root = Join-Path ([IO.Path]::GetTempPath()) ("SDK trial " + [guid]::NewGuid().ToString('N').Substring(0, 12))
$record = [ordered]@{
    startUtc = [datetime]::UtcNow.ToString('o')
    status = 'FAIL'
    os = [Environment]::OSVersion.VersionString
    powershell = $PSVersionTable.PSVersion.ToString()
    sha256 = [ordered]@{}
    steps = @()
}

<#
.SYNOPSIS
计算指定文件的 SHA-256 摘要。
.PARAMETER File
待检查文件的路径，按字面值读取。
.OUTPUTS
以小写十六进制表示摘要的字符串。
#>
function Get-Digest([string]$File) {
    return (Get-FileHash -Algorithm SHA256 -LiteralPath $File).Hash.ToLowerInvariant()
}

<#
.SYNOPSIS
替换工作目录和用户目录前缀，将诊断写入日志和控制台。
.PARAMETER Line
需要记录的文本，可包含多行命令输出。
.OUTPUTS
不返回管道对象。追加写入 run.log 并显示文本。
#>
function Write-Log([string]$Line) {
    $line = $line.Replace($root, '<temp>/SDK trial').Replace($root.Replace('\','/'), '<temp>/SDK trial')
    if ($env:USERPROFILE) {
        $line = $line.Replace($env:USERPROFILE, '<user>').Replace($env:USERPROFILE.Replace('\','/'), '<user>')
    }
    Add-Content -LiteralPath $log -Value $line -Encoding utf8
    Write-Host $line
}

<#
.SYNOPSIS
在独立临时目录执行一项验收命令，限时等待并核对输出及退出码。
.PARAMETER Name
用于日志和结果文件的步骤名称。
.PARAMETER Program
可执行程序的名称或路径。
.PARAMETER Arguments
依次传递给程序的独立参数，保留路径内的空格。
.PARAMETER Expect
需要逐项匹配的区分大小写的正则表达式。
.PARAMETER MustReject
指定后要求程序以非零状态结束，仍需核对预期诊断。
.OUTPUTS
不返回管道对象。更新步骤记录并写入日志，超时或检查失败时抛出异常。
#>
function Invoke-Step {
    param([string]$Name, [string]$Program, [string[]]$Arguments = @(),
          [string[]]$Expect = @(), [switch]$MustReject)
    $p = [Diagnostics.Process]::new()
    try {
        $p.StartInfo.FileName = (Get-Command -Name $Program -CommandType Application | Select-Object -First 1).Source
        $p.StartInfo.WorkingDirectory = $root
        $p.StartInfo.UseShellExecute = $false
        $p.StartInfo.RedirectStandardOutput = $true
        $p.StartInfo.RedirectStandardError = $true
        foreach ($arg in $Arguments) { $p.StartInfo.ArgumentList.Add($arg) }
        Write-Log "[$Name] $Program $($Arguments -join ' ')"
        [void]$p.Start()
        $stdout = $p.StandardOutput.ReadToEndAsync()
        $stderr = $p.StandardError.ReadToEndAsync()
        $timedOut = -not $p.WaitForExit(180000)
        if ($timedOut) { $p.Kill($true); $p.WaitForExit() }
        $output = ($stdout.Result + [Environment]::NewLine + $stderr.Result).Trim()
        Write-Log $output
        Write-Log "[$Name] exit=$($p.ExitCode)"
        $record.steps += [ordered]@{
            step = $Name
            exit = $p.ExitCode
            rejectionExpected = [bool]$MustReject
            timedOut = $timedOut
        }
        if ($timedOut) { throw "$Name timed out" }
        if (($p.ExitCode -ne 0) -ne [bool]$MustReject) { throw "$Name unexpected exit" }
        foreach ($pattern in $Expect) {
            if ($output -cnotmatch $pattern) { throw "$Name missing expected output $pattern" }
        }
    } finally { $p.Dispose() }
}

try {
    $SdkZip = (Resolve-Path -LiteralPath $SdkZip).Path
    $record.sha256.zip = Get-Digest $SdkZip
    Write-Log "SDK SHA256 $($record.sha256.zip)"
    if ($record.sha256.zip -ne '59c174a202c4ec1e306b1c67969e3ac45f1f540639e7dd9b87a7a75d7e7bb57a') {
        throw 'Unexpected SDK ZIP digest, stopped before extraction'
    }
    if (!$IsWindows -or ![Environment]::Is64BitProcess) { throw 'Use x64 PowerShell on Windows' }
    if (Test-Path -LiteralPath $root) { throw 'Working directory already exists' }
    $prefix = Join-Path $root 'Published SDK'
    $consumer = Join-Path $root 'Independent app'
    $examples = Join-Path $prefix 'share/PluginRuntime/examples/runtime'
    $demoBuild = Join-Path $root 'Examples build'
    $appBuild = Join-Path $root 'Consumer build'
    $negative = Join-Path $root 'Static CRT'
    [void][IO.Directory]::CreateDirectory($consumer)
    $record.sha256.script = Get-Digest $PSCommandPath
    foreach ($file in 'CMakeLists.txt','dependency.cpp') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $consumer
        $record.sha256[$file] = Get-Digest (Join-Path $consumer $file)
    }
    Expand-Archive -LiteralPath $SdkZip -DestinationPath $prefix
    $record.sha256.core = Get-Digest "$prefix/bin/plugin_runtime_core.dll"
    $record.sha256.guide = Get-Digest "$prefix/share/PluginRuntime/docs/sdk-consumer.md"
    $record.toolsDirectory = (Get-Content -Raw -LiteralPath "$prefix/sdk-build.json" | ConvertFrom-Json).vcToolsVersion
    $config = Get-Content -Raw -LiteralPath "$prefix/lib/cmake/PluginRuntime/PluginRuntimeConfig.cmake"
    if ($config -notmatch 'set\(PluginRuntime_SDK_COMPILER_VERSION "([\d.]+)"\)') { throw 'No compiler version' }
    $record.compilerRequired = $Matches[1]
    Write-Log "SDK tools $($record.toolsDirectory) compiler $($record.compilerRequired) Core SHA256 $($record.sha256.core)"
    Invoke-Step 'cmake.version' 'cmake.exe' @('--version')
    Invoke-Step 'ninja.version' 'ninja.exe' @('--version')
    Set-Content -LiteralPath "$root/x64.cpp" -Encoding ascii -Value @'
#if !defined(_M_X64) || defined(_M_ARM64EC)
#error Use an x64 MSVC target
#endif
static_assert(sizeof(void*) == 8, "not x64");
'@
    Invoke-Step 'cl.x64' 'cl.exe' @('/Bv','/MD','/c','x64.cpp')

    $options = @('-G','Ninja','-DCMAKE_BUILD_TYPE=Release',"-DPluginRuntime_DIR=$prefix/lib/cmake/PluginRuntime",
        '-DCMAKE_DISABLE_FIND_PACKAGE_Qt5=ON','-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF',
        '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF')
    foreach ($job in @(
        @{ name='examples'; source=$examples; build=$demoBuild },
        @{ name='external'; source=$consumer; build=$appBuild }
    )) {
        $build = $job.build
        $name = $job.name
        Invoke-Step "$name.configure" 'cmake.exe' (@('-S',$job.source,'-B',$build) + $options)
        Invoke-Step "$name.build" 'cmake.exe' @('--build',$build)
        $record.sha256["$name.core"] = Get-Digest "$build/plugin_runtime_core.dll"
        if ($record.sha256["$name.core"] -ne $record.sha256.core) { throw "$name Core digest mismatch" }
        if ($name -eq 'examples') {
            Invoke-Step 'editor' "$build/composition_demo.exe" -Expect @(
                'Editor epoch [1-9][0-9]*: exporter off/on/off/on, draft preserved')
            Invoke-Step 'trace' "$build/trace_config_demo.exe" -Expect @(
                'Trace epoch [1-9][0-9]*: 512 -> 4 -> 8, retained 9\.\.12, listener closed')
        } else {
            Invoke-Step 'dependency' "$build/dependency.exe" -Expect @(
                'Core loaded from executable directory','wrong-major Pending service\.missing',
                'fahrenheit=32','withdrawn Pending service\.missing','fahrenheit=68',
                'Old output rejected during absence and after recovery','Stop quiescent errors=0 finish=ok')
        }
    }
    Invoke-Step 'reject-static' 'cmake.exe' (@('-S',$consumer,'-B',$negative) + $options +
        @('-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded')) -MustReject -Expect @('requires\s+MultiThreadedDLL')
    $record.status = 'PASS'
    Write-Log 'PASS'
} catch {
    Write-Log "FAIL $($_.Exception.Message)"
} finally {
    $record.endUtc = [datetime]::UtcNow.ToString('o')
    $record | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 -LiteralPath "$Evidence/result.json"
}
if ($record.status -ne 'PASS') { exit 1 }
exit 0
