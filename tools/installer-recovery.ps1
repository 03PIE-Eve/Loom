<#
.SYNOPSIS
安装演练的只读摘要、工作区夹具及备份核验。仅对本轮隔离目录操作。
.OUTPUTS
供安装验收和离线测试点源加载的函数。
#>

# 工作台安装检查与长稳预检共同要求的本地运行库路径。
$recoveryRuntimeDlls = @(
    'plugin_runtime_core.dll', 'plugin_runtime_qt.dll', 'plugin_runtime_ui.dll',
    'Qt5Core.dll', 'Qt5Gui.dll', 'Qt5Widgets.dll', 'platforms/qwindows.dll', 'msvcp140.dll', 'vcruntime140.dll'
)

<#
.SYNOPSIS
拒绝目录和重定向，按原始字节读取文件标识。
.PARAMETER Path
预期存在的普通文件。
.OUTPUTS
小写 SHA-256。
#>
function Get-RecoveryDigest([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction Stop
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw '验收文件不是常规文件。'
    }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant()
}

<#
.SYNOPSIS
每次安装前核验实际制品，包括失败后用于恢复的上一版。
.PARAMETER Path
待执行文件。
.PARAMETER Expected
调用方固定的 SHA-256。
.OUTPUTS
无。摘要不符时禁止执行。
#>
function Assert-InstallerDigest([string]$Path, [string]$Expected) {
    if ((Get-RecoveryDigest $Path) -ine $Expected) { throw '安装器摘要不符。' }
}

<#
.SYNOPSIS
摘要覆盖相对文件名和原始内容。拒绝从工作区、配置目录或备份沿链接越界。
.PARAMETER Directory
当前用户验收目录。
.OUTPUTS
树摘要，不输出路径、草稿或配置正文。
#>
function Get-RecoveryTreeDigest([string]$Directory) {
    $root = Get-Item -LiteralPath $Directory -Force -ErrorAction Stop
    if (!$root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw '无效的备份根目录。'
    }
    $rows = foreach ($item in Get-ChildItem -LiteralPath $root.FullName -Force -Recurse -ErrorAction Stop) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw '备份不接受重定向。' }
        $relative = $item.FullName.Substring($root.FullName.Length + 1).Replace('\', '/')
        $value = if ($item.PSIsContainer) { 'directory' } else { Get-RecoveryDigest $item.FullName }
        "$value $relative"
    }
    $bytes = [Text.Encoding]::UTF8.GetBytes((($rows | Sort-Object -CaseSensitive) -join "`n"))
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant() }
    finally { $sha.Dispose() }
}

<#
.SYNOPSIS
复制整棵目录并检查前后摘要，损坏的来源和已有目的地均不覆盖。
.PARAMETER Source
本次创建的配置或工作区目录。
.PARAMETER Destination
全新备份或恢复目录。
.PARAMETER Expected
源目录在备份时固定的摘要。
.OUTPUTS
无。复制不完整或来源变化时终止验收。
#>
function Copy-RecoveryTree([string]$Source, [string]$Destination, [string]$Expected) {
    if ((Test-Path -LiteralPath $Destination) -or (Get-RecoveryTreeDigest $Source) -cne $Expected) {
        throw '备份已变化或恢复目标非空。'
    }
    Copy-Item -LiteralPath $Source -Destination $Destination -Recurse -Force -ErrorAction Stop
    if ((Get-RecoveryTreeDigest $Destination) -cne $Expected) { throw '备份复制后摘要不一致。' }
}

<#
.SYNOPSIS
只替换本次空白首启生成的配置，保留一份独立持久化草稿及两条启停选择。
.PARAMETER Directory
本轮工作区。
.OUTPUTS
已保存配置和草稿的独立摘要。
#>
function New-RecoveryWorkspace([string]$Directory) {
    $session = Join-Path $Directory 'session.yaml'
    $draft = Join-Path $Directory 'recovery.draft'
    $empty = Get-Content -LiteralPath $session -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($empty.formatVersion -ne 1 -or $empty.plugins -isnot [array] -or $empty.plugins.Count -ne 0 -or
        (Test-Path -LiteralPath $draft)) { throw '首次启动未生成空工作区。' }
    # 使用 Loader 的有序 JSON 编码，避免下一次正常关闭只因规范化格式触发保存。
    $text = '{"formatVersion":1,"modules":{"test.notes":{"manifest":"module.json"}},"plugins":[' +
        '{"config":{"saved":7},"disabled":false,"id":"active","module":"test.notes","plugin":"test.document"},' +
        '{"config":{"saved":9},"disabled":true,"id":"paused","module":"test.notes","plugin":"test.document"}]}'
    [IO.File]::WriteAllText($session, $text)
    [IO.File]::WriteAllText($draft, "unsaved-$([guid]::NewGuid().ToString('N'))")
    return [ordered]@{ session = Get-RecoveryDigest $session; draft = Get-RecoveryDigest $draft }
}

<#
.SYNOPSIS
比较配置与草稿原文，复核离线检查器对两项启用状态的判定。
.PARAMETER Directory
当前工作区。
.PARAMETER Expected
升级前保存的文件摘要。
.PARAMETER Inspection
可选的已安装检查器输出。
.OUTPUTS
无。文件丢失、启停状态变化或摘要不同均终止验收。
#>
function Assert-RecoveryWorkspace([string]$Directory, $Expected, $Inspection) {
    if ((Get-RecoveryDigest (Join-Path $Directory 'session.yaml')) -cne $Expected.session -or
        (Get-RecoveryDigest (Join-Path $Directory 'recovery.draft')) -cne $Expected.draft) {
        throw '工作区或草稿摘要已改变。'
    }
    if ($null -eq $Inspection) { return }
    $entries = $Inspection.workspace.entries
    if ($Inspection.workspace.status -cne 'read' -or $entries.Count -ne 2) { throw '未能读回工作区声明。' }
    foreach ($name in 'active', 'paused') {
        $row = @($entries | Where-Object path -ceq $name)
        if ($row.Count -ne 1 -or $row[0].pluginId -cne 'test.document' -or $row[0].module -cne 'test.notes' -or
            $row[0].disabled -isnot [bool] -or $row[0].disabled -ne ($name -ceq 'paused')) {
            throw '工作区插件声明或启用状态发生变化。'
        }
    }
}

<#
.SYNOPSIS
为候选报告取得已完成恢复演练的摘要，排除中途退出、版本错配和缺少终态的记录。
.PARAMETER Path
本次安装验收生成的 recovery.json。
.PARAMETER Candidate
被验收的候选安装器摘要，首发时也可以是两个阶段之间的基线。
.PARAMETER Baseline
上一正式安装器摘要。首次安装时留空。
.PARAMETER Rehearsal
首发私有后继版本的演练，要求上一版等于被验收的首发安装器。
.OUTPUTS
经过核验的 recovery.json 文件摘要。
#>
function Get-VerifiedRecoveryDigest([string]$Path, [string]$Candidate, [string]$Baseline, [switch]$Rehearsal) {
    $digest = Get-RecoveryDigest $Path
    $report = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json -ErrorAction Stop
    if ($Rehearsal) { $Baseline = $Candidate }
    if ($report.formatVersion -ne 1 -or $report.installerSha256 -cnotmatch '\A[0-9a-f]{64}\z' -or
        (!$Rehearsal -and $report.installerSha256 -ine $Candidate) -or
        ($Baseline -and ($report.previousInstallerSha256 -ine $Baseline -or $report.installerSha256 -ieq $Baseline)) -or
        (!$Baseline -and $null -ne $report.previousInstallerSha256)) { throw '恢复演练使用了错误的安装器。' }
    $required = @{ candidate='opened'; damagedCandidate='rejected'; repair='restored'; uninstall='preserved'; final='uninstalled' }
    $hashes = @($report.data.session, $report.data.draft, $report.candidate.host, $report.candidate.system)
    if ($Baseline) {
        $required += @{ backup='verified'; upgrade='preserved'; directDowngrade='blocked'; rollback='reopened' }
        $hashes += @($report.incompatible, $report.baseline.host, $report.baseline.system,
                    $report.baseline.workspace, $report.baseline.profile)
    } else { $required.cleanReinstall = 'reopened' }
    foreach ($hash in $hashes) {
        if ($hash -isnot [string] -or $hash -cnotmatch '\A[0-9a-f]{64}\z') { throw '恢复演练缺少工作区或制品摘要。' }
    }
    foreach ($phase in $required.Keys) {
        if ($report.steps.$phase -cne $required[$phase]) { throw "恢复演练缺少终态 $phase。" }
    }
    if ((Get-RecoveryDigest $Path) -cne $digest) { throw '核验期间回执已变化。' }
    return $digest
}
