#Requires -Version 7.0
param([Parameter(Mandatory)][string]$Destination)

$ErrorActionPreference = 'Stop'
$installer = Join-Path $env:RUNNER_TEMP 'vs-buildtools-17.14.26.exe'
$sha256 = '8ada47139771c3faa2cb9c1c62cf4d086eadc44875d18417e24f78506b99fa39'
$url = "https://download.visualstudio.microsoft.com/download/pr/8ded7f52-a29c-4020-aa42-b89467fbc1ef/$sha256/vs_BuildTools.exe"
Invoke-WebRequest -Uri $url -OutFile $installer -TimeoutSec 120
$signature = Get-AuthenticodeSignature -FilePath $installer
if ((Get-FileHash -LiteralPath $installer).Hash -ine $sha256 -or
    $signature.Status -ne 'Valid' -or $signature.SignerCertificate.GetNameInfo('SimpleName', $false) -cne 'Microsoft Corporation') {
    throw 'The fixed Microsoft Visual Studio 17.14.26 bootstrapper failed verification.'
}
$arguments = @('--quiet', '--wait', '--norestart', '--nocache', '--installPath', ('"{0}"' -f $Destination),
    '--add', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
    '--add', 'Microsoft.VisualStudio.Component.VC.Redist.14.Latest',
    '--add', 'Microsoft.VisualStudio.Component.Windows11SDK.26100')
$setup = Start-Process -FilePath $installer -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
if ($setup.ExitCode -notin 0, 3010) { throw "Fixed Build Tools installation failed: $($setup.ExitCode)." }
$compiler = Get-Item -LiteralPath (Join-Path $Destination 'VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64/cl.exe')
Write-Host "Fixed compiler $($compiler.FullName), file version $($compiler.VersionInfo.FileVersion)"
if ($compiler.VersionInfo.FileVersion -cne '19.44.35222.0') { throw 'The fixed toolchain does not match the release SDK compiler.' }
