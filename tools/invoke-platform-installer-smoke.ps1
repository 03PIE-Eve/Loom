function Invoke-CandidateSmoke([hashtable]$Parameters, [string]$Run, [string]$Phase, [pscredential]$SmokeCredential) {
    $evidence = Join-Path $run $Phase
    $scriptPath = Join-Path $PSScriptRoot 'test-windows-installer.ps1'
    if (!$SmokeCredential) {
        & $scriptPath @Parameters -EvidenceDirectory $evidence
        return
    }
    # Only the desktop tests run as the disposable standard user. The tested binaries stay read-only.
    $sid = ([Security.Principal.NTAccount]$SmokeCredential.UserName).Translate([Security.Principal.SecurityIdentifier])
    $out = New-Item -ItemType Directory -Path $evidence
    $acl = Get-Acl -LiteralPath $out.FullName
    $rule = [Security.AccessControl.FileSystemAccessRule]::new($sid, 'Modify', 'ContainerInherit,ObjectInherit', 'None', 'Allow')
    $acl.AddAccessRule($rule)
    Set-Acl -LiteralPath $out.FullName -AclObject $acl
    $Parameters.EvidenceDirectory = Join-Path $out.FullName 'evidence'
    $inputPath = Join-Path $run "$Phase-input.xml"
    $Parameters | Export-Clixml -LiteralPath $inputPath
    $launcher = Join-Path $PSScriptRoot 'start-candidate-smoke.ps1'
    $argsList = @('-NoLogo','-NoProfile','-NonInteractive','-File',('"{0}"' -f $launcher),
        ('"{0}"' -f $inputPath), $sid.Value)
    $log = Join-Path $run "$Phase-user-output.txt"
    $errors = Join-Path $run "$Phase-user-errors.txt"
    $child = Start-Process -FilePath (Get-Process -Id $PID).Path -ArgumentList $argsList -Credential $SmokeCredential `
        -LoadUserProfile -UseNewEnvironment -WindowStyle Hidden -WorkingDirectory $out.FullName -PassThru -RedirectStandardOutput $log -RedirectStandardError $errors
    try {
        if (!$child.WaitForExit(900000)) { throw "Desktop smoke timed out. See $errors." }
        Get-Content -LiteralPath $log
        if ($child.ExitCode -ne 0) { throw "Desktop smoke failed: $(Get-Content -LiteralPath $errors -Raw)" }
    } finally { $child.Dispose(); $Parameters.Remove('EvidenceDirectory') }
}
