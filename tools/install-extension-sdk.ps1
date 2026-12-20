#Requires -Version 7.0
<#
.SYNOPSIS
为隔离的单包检查和私有升级演练准备固定的角色 SDK。只在核对压缩包摘要后解压。
.PARAMETER Directory
本轮新建的专用目录。目标子目录不得已存在。
.OUTPUTS
返回 SDK 根目录、原始归档、产品版本和预期摘要，不修改宿主的 SDK 路径。
#>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference = 'Stop'
$version = '2.2.0'
$sha256 = '59c174a202c4ec1e306b1c67969e3ac45f1f540639e7dd9b87a7a75d7e7bb57a'
$sdk = Join-Path $Directory 'role-sdk'
$archive = Join-Path $Directory 'role-sdk.zip'
if ((Test-Path -LiteralPath $sdk) -or (Test-Path -LiteralPath $archive)) { throw 'Use a fresh SDK directory.' }
$url = "https://github.com/03PIE-Eve/Loom/releases/download/sdk-v$version/Workbench-SDK-$version-windows-x64.zip"
Invoke-WebRequest -Uri $url -OutFile $archive -MaximumRetryCount 2 -TimeoutSec 90
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ine $sha256) {
    throw 'Unexpected Workbench SDK digest.'
}
[IO.Compression.ZipFile]::ExtractToDirectory($archive, $sdk)
[pscustomobject]@{ Path = $sdk; Archive = $archive; Version = $version; Sha256 = $sha256 }
