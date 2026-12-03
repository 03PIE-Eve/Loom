# Invoked by the candidate runner with a loaded, disposable standard-user profile on the Windows desktop.
param([Parameter(Mandatory)][string]$ParameterFile, [Parameter(Mandatory)][string]$ExpectedSid)
$ErrorActionPreference = 'Stop'
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$session = (Get-Process -Id $PID).SessionId
if ($identity.User.Value -cne $ExpectedSid -or $session -eq 0 -or ![Environment]::UserInteractive) {
    throw 'The smoke worker needs the requested standard account in an interactive Windows session.'
}
$env:GH_TOKEN = $null
$env:GITHUB_TOKEN = $null
Write-Output "Desktop test user SID $ExpectedSid in interactive session $session."
$parameters = Import-Clixml -LiteralPath $ParameterFile
try {
    & (Join-Path $PSScriptRoot 'test-windows-installer.ps1') @parameters
} catch {
    [Console]::Error.WriteLine($_.ScriptStackTrace)
    throw
}
