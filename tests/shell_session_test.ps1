$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot '..\installer\shell_session.psm1') -Force
function Assert($Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
function Reject([scriptblock]$Action) {
    $caught = $false
    try { & $Action | Out-Null } catch { $caught = $true }
    Assert $caught 'Expected shell refresh failure did not occur.'
}
function New-Fixture {
    $context = @{ Events=[Collections.Generic.List[string]]::new(); Consent=$true; PrepareFails=$false; StopFails=$false; RestartFails=$false }
    $operations = @{
        Confirm = { $context.Events.Add('confirm'); return $context.Consent }.GetNewClosure()
        Prepare = { $context.Events.Add('prepare'); if ($context.PrepareFails) { throw 'Synthetic preparation failure' }; return [pscustomobject]@{Tag='synthetic token'} }.GetNewClosure()
        Stop = { param($session) $context.Events.Add('stop'); if ($context.StopFails) { throw 'Synthetic stop failure' } }.GetNewClosure()
        Restart = { param($session) $context.Events.Add('restart'); if ($context.RestartFails) { throw 'Synthetic restart failure' } }.GetNewClosure()
        Dispose = { param($session) $context.Events.Add('dispose') }.GetNewClosure()
    }
    return @{Context=$context;Ops=$operations}
}
$fixture = New-Fixture
Invoke-McoShellRefresh -Skip -Operations $fixture.Ops | Out-Null
Assert ($fixture.Context.Events.Count -eq 0) 'Skip performed shell operations.'
$fixture = New-Fixture; $fixture.Context.Consent = $false
Invoke-McoShellRefresh -Operations $fixture.Ops | Out-Null
Assert (($fixture.Context.Events -join ',') -eq 'confirm') 'Declined restart prepared/stopped a process.'
$fixture = New-Fixture
Invoke-McoShellRefresh -Operations $fixture.Ops | Out-Null
Assert (($fixture.Context.Events -join ',') -eq 'confirm,prepare,stop,restart,dispose') 'Shell restart ordering differs.'
$fixture = New-Fixture; $fixture.Context.PrepareFails = $true
Reject { Invoke-McoShellRefresh -Operations $fixture.Ops }
Assert (($fixture.Context.Events -join ',') -eq 'confirm,prepare') 'Failed token preparation stopped processes.'
$fixture = New-Fixture; $fixture.Context.StopFails = $true
Reject { Invoke-McoShellRefresh -Operations $fixture.Ops }
Assert (($fixture.Context.Events -join ',') -eq 'confirm,prepare,stop,restart,dispose') 'Stop failure skipped Explorer restoration/token disposal.'
$fixture = New-Fixture; $fixture.Context.RestartFails = $true
Reject { Invoke-McoShellRefresh -Operations $fixture.Ops }
Assert (($fixture.Context.Events -join ',') -eq 'confirm,prepare,stop,restart,dispose') 'Restart failure leaked prepared session.'
# Reproduce an interactive caller with Continue and a module-local .NET method
# failure. Plain throw tests do not catch PowerShell's non-terminating behavior.
$savedPreference = $ErrorActionPreference
try {
    $ErrorActionPreference = 'Continue'
    $shellModule = Get-Module shell_session
    foreach ($stage in @('Prepare','Stop','Restart')) {
        $fixture = New-Fixture
        $fixture.Ops[$stage] = & $shellModule { { param($session) [int]::Parse('synthetic invalid integer') } }
        $caught = $false; $output = @()
        try { $output = @(Invoke-McoShellRefresh -Operations $fixture.Ops 2>$null) }
        catch { $caught = $true }
        Assert $caught ('A .NET ' + $stage + ' failure was swallowed under Continue.')
        Assert ($output -notcontains 'Explorer and preview hosts refreshed.') 'A failed .NET operation reported success.'
        if ($stage -eq 'Prepare') {
            Assert (-not $fixture.Context.Events.Contains('stop')) 'Failed .NET preparation stopped processes.'
        } else {
            Assert ($fixture.Context.Events.Contains('dispose')) 'Failed .NET operation leaked the prepared session.'
            if ($stage -eq 'Stop') { Assert ($fixture.Context.Events.Contains('restart')) 'Failed .NET stop skipped restoration.' }
        }
    }
    $fixture = New-Fixture
    $fixture.Ops.Restart = & $shellModule { { param($session) Write-Error 'Synthetic non-terminating restart error.' } }
    $caught = $false
    try { Invoke-McoShellRefresh -Operations $fixture.Ops 2>$null | Out-Null } catch { $caught = $true }
    Assert $caught 'Non-terminating restart error was reported as success.'
    Assert ($fixture.Context.Events.Contains('dispose')) 'Non-terminating restart error skipped disposal.'
} finally { $ErrorActionPreference = $savedPreference }
Assert (-not ('McoimgShell.Deployment.ShellSession' -as [type])) 'Test unexpectedly loaded the native process helper.'
Add-Type -Path (Join-Path $PSScriptRoot '..\installer\shell_session.cs')
Assert ([bool]('McoimgShell.Deployment.ShellSession' -as [type])) 'Native process helper did not compile.'
'Consent, preparation-before-stop, restoration and disposal checks passed with mocks. No real process, token or registration operations ran.'
