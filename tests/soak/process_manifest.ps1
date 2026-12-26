<#
.SYNOPSIS
核对工作台与资源探针链接后的应用清单，避免测试进程和受验宿主使用不同的堆策略。
.PARAMETER ManifestTool
构建当前程序使用的 Windows SDK 清单工具。
.PARAMETER Executable
待核对的本机程序路径。只提取资源，不启动程序。
.OUTPUTS
成功无输出，缺少清单、堆策略或启动权限异常时抛错。
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ManifestTool,
    [Parameter(Mandatory)][string]$Executable
)

$ErrorActionPreference = 'Stop'
$manifest = [IO.Path]::GetTempFileName()
try {
    & $ManifestTool -nologo "-inputresource:$Executable;#1" "-out:$manifest"
    if ($LASTEXITCODE) { throw "Cannot read the application manifest from $Executable." }
    [xml]$xml = Get-Content -Raw -LiteralPath $manifest -Encoding UTF8
    $ns = [Xml.XmlNamespaceManager]::new($xml.NameTable)
    $ns.AddNamespace('asm', 'urn:schemas-microsoft-com:asm.v1')
    $ns.AddNamespace('v3', 'urn:schemas-microsoft-com:asm.v3')
    $ns.AddNamespace('win', 'http://schemas.microsoft.com/SMI/2020/WindowsSettings')
    $heap = $xml.SelectNodes('/asm:assembly/v3:application/v3:windowsSettings/win:heapType', $ns)
    if ($heap.Count -ne 1 -or $heap[0].InnerText -cne 'SegmentHeap') {
        throw "Missing or ambiguous SegmentHeap declaration in $Executable."
    }
    $level = $xml.SelectNodes('//v3:requestedExecutionLevel', $ns)
    if ($level.Count -ne 1 -or $level[0].level -cne 'asInvoker' -or $level[0].uiAccess -cne 'false') {
        throw "Unexpected execution privileges in $Executable."
    }
} finally {
    Remove-Item -LiteralPath $manifest -Force
}
