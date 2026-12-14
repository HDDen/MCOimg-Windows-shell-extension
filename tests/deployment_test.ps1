$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot '..\installer\deployment.psm1') -Force
function Assert($Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
function Reject([scriptblock]$Action) {
    $caught = $false
    try { & $Action | Out-Null } catch { $caught = $true }
    Assert $caught 'Expected deployment rejection did not occur.'
}
function New-Fixture {
    param([string]$Root)
    $hash = 'a' * 64
    $context = @{
        Events = [Collections.Generic.List[string]]::new()
        State = [pscustomobject]@{ Module = ''; Pending = $false; Managed = 0 }
        CopyFails = $false; RegisterFails = $false; KeepRegistered = $false
        CleanupReport = @(); CleanupFails = $false
    }
    $plan = New-McoVersionPlan $Root '1.0.0' $hash
    $operations = @{
        Query = { param($dll) $context.Events.Add('query'); return $context.State }.GetNewClosure()
        Copy = { param($binary,$license,$version) $context.Events.Add('copy'); if ($context.CopyFails) { throw 'synthetic copy failure' } }.GetNewClosure()
        Register = {
            param($dll,$mode)
            $context.Events.Add("register:$mode")
            if ($context.RegisterFails) { throw 'synthetic registry failure' }
            if ($mode -eq 'recover') { $context.State.Pending = $false; return }
            if ($mode -eq 'remove') {
                if (-not $context.KeepRegistered) { $context.State = [pscustomobject]@{ Module=''; Pending=$false; Managed=0 } }
                return
            }
            $context.State = [pscustomobject]@{ Module=$dll; Pending=$false; Managed=$(if ($mode -eq 'all') { 24 } else { 12 }) }
        }.GetNewClosure()
        Validate = {
            param($base,$dll) $context.Events.Add('validate')
            Assert-McoChildPath $base $dll | Out-Null
            if ($dll -ne $plan.Dll) { throw 'synthetic foreign layout' }
            return $plan
        }.GetNewClosure()
        Cleanup = {
            $context.Events.Add('cleanup')
            if ($context.CleanupFails) { throw 'Synthetic cleanup failure.' }
            return $context.CleanupReport
        }.GetNewClosure()
    }
    return @{ Context=$context; Plan=$plan; Ops=$operations; Source=[pscustomobject]@{ Path='C:\Synthetic Package\MCOimgShell.dll'; Hash=$hash; Debug=$false; Version='1.0.0' } }
}
function Run-Fixture($Fixture, [string]$Action, [string]$Mode = 'all') {
    Invoke-McoDeployment -Action $Action -Mode $Mode -Source $Fixture.Source -License 'C:\Synthetic Package\Inter-OFL.txt' -Root $Fixture.Plan.Root -Operations $Fixture.Ops
}
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('mcoimg-deploy-test-' + [guid]::NewGuid().ToString('N'))
try {
    $fixture = New-Fixture $testRoot
    Run-Fixture $fixture Install | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query,copy,register:all,query,cleanup') 'Install order differs.'
    $fixture.Context.Events.Clear(); Run-Fixture $fixture Uninstall | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query,validate,register:remove,query,cleanup') 'Uninstall order differs.'
    $fixture = New-Fixture $testRoot; $fixture.Context.CopyFails = $true
    Reject { Run-Fixture $fixture Install }
    Assert (-not $fixture.Context.Events.Contains('register:all')) 'Copy failure registered a DLL.'
    $fixture = New-Fixture $testRoot; $fixture.Context.RegisterFails = $true
    Reject { Run-Fixture $fixture Install }
    Assert (-not $fixture.Context.Events.Contains('cleanup')) 'Registration failure deleted recovery files.'
    $fixture = New-Fixture $testRoot; $fixture.Source.Debug = $true
    Reject { Run-Fixture $fixture Install }
    Assert (-not $fixture.Context.Events.Contains('copy')) 'Debug deployment copied files.'
    $fixture = New-Fixture $testRoot
    Run-Fixture $fixture Install 'mcoimg-only' | Out-Null
    Assert ($fixture.Context.State.Managed -eq 12) 'Image-only selector lost.'
    $fixture.Context.Events.Clear(); $fixture.Context.State.Pending = $true
    Run-Fixture $fixture Uninstall | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query,register:recover,query,validate,register:remove,query,cleanup') 'Recovery did not precede removal.'
    $fixture = New-Fixture $testRoot; Run-Fixture $fixture Install | Out-Null
    $fixture.Context.KeepRegistered = $true; $fixture.Context.Events.Clear()
    Reject { Run-Fixture $fixture Uninstall }
    Assert (-not $fixture.Context.Events.Contains('cleanup')) 'Active registration allowed file deletion.'
    $fixture = New-Fixture $testRoot; $fixture.Context.State.Module = 'C:\Synthetic Foreign\MCOimgShell.dll'; $fixture.Context.State.Managed = 24
    Reject { Run-Fixture $fixture Uninstall }
    Assert (-not $fixture.Context.Events.Contains('register:remove')) 'Foreign installation was passed to regsvr32.'
    $fixture = New-Fixture $testRoot; Run-Fixture $fixture Status | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query') 'Status performed mutation.'
    # All version reports are consumed, including retries after registration is gone.
    $fixture = New-Fixture $testRoot
    $fixture.Context.CleanupReport = @(
        [pscustomobject]@{Version='1.0.0';Result='Removed';Reason='Synthetic'},
        [pscustomobject]@{Version='1.0.1';Result='Removed';Reason='Synthetic'}
    )
    Run-Fixture $fixture Uninstall | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query,cleanup') 'Unregistered uninstall skipped all-version cleanup.'
    $fixture = New-Fixture $testRoot
    Run-Fixture $fixture Install | Out-Null
    $fixture.Context.CleanupReport = @([pscustomobject]@{Version='1.0.0';Result='Retained';Reason='Synthetic locked DLL'})
    Reject { Run-Fixture $fixture Uninstall }
    Assert ($fixture.Context.State.Managed -eq 0) 'Retained file incorrectly preserved registration.'
    $fixture.Context.Events.Clear(); $fixture.Context.CleanupReport = @()
    Run-Fixture $fixture Uninstall | Out-Null
    Assert (($fixture.Context.Events -join ',') -eq 'query,cleanup') 'Cleanup retry required an active registration.'
    $fixture = New-Fixture $testRoot; $fixture.Context.CleanupFails = $true
    Reject { Run-Fixture $fixture Uninstall }
    $fixture = New-Fixture $testRoot
    Run-Fixture $fixture Install | Out-Null
    $fixture.Context.Events.Clear(); $workflowContext = $fixture.Context
    $fixture.Ops.Refresh = { $workflowContext.Events.Add('refresh') }.GetNewClosure()
    Run-Fixture $fixture Uninstall | Out-Null
    Assert (($workflowContext.Events -join ',') -eq 'query,validate,register:remove,query,refresh,cleanup') 'Uninstall did not unregister before refresh and all-version cleanup.'
    $fixture = New-Fixture $testRoot; $workflowContext = $fixture.Context
    $fixture.Ops.Refresh = { $workflowContext.Events.Add('refresh'); throw 'Synthetic refresh failure' }.GetNewClosure()
    Invoke-McoDeployment -Action Uninstall -Mode all -Source $fixture.Source -License 'synthetic' -Root $fixture.Plan.Root -Operations $fixture.Ops 3>$null | Out-Null
    Assert (($workflowContext.Events -join ',') -eq 'query,refresh,cleanup') 'Refresh failure skipped uninstall cleanup.'
    $fixture = New-Fixture $testRoot
    $workflowContext = $fixture.Context
    $fixture.Ops.Refresh = { $workflowContext.Events.Add('refresh') }.GetNewClosure()
    $fixture.Ops.Cleanup = { $workflowContext.Events.Add('cleanup') }.GetNewClosure()
    Run-Fixture $fixture Install | Out-Null
    Assert (($workflowContext.Events -join ',') -eq 'query,copy,register:all,query,refresh,cleanup') 'Unified install workflow ordering differs.'
    $fixture = New-Fixture $testRoot; $workflowContext = $fixture.Context
    $fixture.Context.RegisterFails = $true
    $fixture.Ops.Refresh = { $workflowContext.Events.Add('refresh') }.GetNewClosure()
    $fixture.Ops.Cleanup = { $workflowContext.Events.Add('cleanup') }.GetNewClosure()
    Reject { Run-Fixture $fixture Install }
    Assert (-not $workflowContext.Events.Contains('refresh') -and -not $workflowContext.Events.Contains('cleanup')) 'Failed install stopped processes or cleaned files.'
    $fixture = New-Fixture $testRoot; $workflowContext = $fixture.Context
    $fixture.Ops.Refresh = { $workflowContext.Events.Add('refresh'); throw 'Synthetic shell refresh failure' }.GetNewClosure()
    $fixture.Ops.Cleanup = { $workflowContext.Events.Add('cleanup'); throw 'Synthetic cleanup failure' }.GetNewClosure()
    Invoke-McoDeployment -Action Install -Mode all -Source $fixture.Source -License 'synthetic' -Root $fixture.Plan.Root -Operations $fixture.Ops 3>$null | Out-Null
    Assert ($workflowContext.State.Module -eq $fixture.Plan.Dll -and $workflowContext.Events.Contains('cleanup')) 'Post-install failure rolled back installation or skipped cleanup.'
    Reject { New-McoVersionPlan $testRoot '..\escape' }
    Reject { New-McoVersionPlan $testRoot '1.0.99999' }
    Reject { New-McoVersionPlan $testRoot '01.0.0' }
    Reject { New-McoVersionPlan $testRoot ('a' * 64) }
    Assert ((Get-McoVersionName '1.0.0.0') -eq '1.0.0') 'Version normalization differs.'
    Reject { Assert-McoChildPath $testRoot ($testRoot + '-sibling\file.dll') }

    # File tests use a synthetic PE header; this is never loaded/executed.
    [IO.Directory]::CreateDirectory($testRoot) | Out-Null
    # Exercise the actual entry script's parameter binding in Windows PowerShell
    # from another working directory. The replacement module performs no I/O.
    $entryDir = Join-Path $testRoot 'entry package'
    [IO.Directory]::CreateDirectory($entryDir) | Out-Null
    $entryScript = Join-Path $entryDir 'manage.ps1'
    [IO.File]::Copy((Join-Path $PSScriptRoot '..\installer\manage.ps1'), $entryScript)
    $mockModule = @'
function Get-McoBinaryInfo {
    param([string]$Path)
    [pscustomobject]@{ Path=$Path; Hash=('a' * 64); Debug=$false }
}
function Invoke-McoDeployment {
    param($Action,$Mode,$Source,$License,$Root,$Operations)
    if ($Action -ne 'Status') { throw 'Only read-only entry tests are allowed.' }
    $Source.Path
}
Export-ModuleMember -Function Get-McoBinaryInfo,Invoke-McoDeployment
'@
    [IO.File]::WriteAllText((Join-Path $entryDir 'deployment.psm1'), $mockModule)
    $entryHost = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    # Match the BAT launchers when CTest started a 32-bit PowerShell host.
    $nativeEntryHost = Join-Path $env:SystemRoot 'Sysnative\WindowsPowerShell\v1.0\powershell.exe'
    if (Test-Path -LiteralPath $nativeEntryHost) { $entryHost = $nativeEntryHost }
    # Test the real synchronous process runner without invoking regsvr32.
    # LASTEXITCODE is deliberately unrelated to the requested child status.
    $deploymentModule = Get-Module deployment
    foreach ($expectedCode in @(0, 7)) {
        $actualCode = & $deploymentModule {
            param($hostPath, $childCode)
            Set-StrictMode -Version Latest
            $LASTEXITCODE = 99
            Invoke-McoProcess $hostPath @('-NoLogo', '-NoProfile', '-Command', ('"Start-Sleep -Milliseconds 100; exit ' + $childCode + '"'))
        } $entryHost $expectedCode
        Assert ($actualCode -eq $expectedCode) 'Process runner did not wait for the real child exit code.'
    }
    Push-Location $testRoot
    try {
        $entryOutput = & $entryHost -NoLogo -NoProfile -ExecutionPolicy Bypass -File $entryScript -Action Status
        Assert ($LASTEXITCODE -eq 0) 'Default DLL argument failed in Windows PowerShell.'
        Assert (($entryOutput -join '') -eq (Join-Path $entryDir 'MCOimgShell.dll')) 'Default DLL path did not use the script directory.'
        $explicitDll = Join-Path $testRoot 'explicit package\MCOimgShell.dll'
        $entryOutput = & $entryHost -NoLogo -NoProfile -ExecutionPolicy Bypass -File $entryScript -Action Status -SourceDll $explicitDll
        Assert ($LASTEXITCODE -eq 0) 'Explicit DLL argument failed in Windows PowerShell.'
        Assert (($entryOutput -join '') -eq $explicitDll) 'Explicit DLL argument was replaced.'
    } finally { Pop-Location }
    $sourceDir = Join-Path $testRoot 'source'; [IO.Directory]::CreateDirectory($sourceDir) | Out-Null
    $bytes = [byte[]]::new(512)
    $bytes[0]=0x4d; $bytes[1]=0x5a; $bytes[0x3c]=0x40
    $bytes[0x40]=0x50; $bytes[0x41]=0x45; $bytes[0x44]=0x64; $bytes[0x45]=0x86
    $bytes[0x54]=112; $bytes[0x57]=0x20; $bytes[0x58]=0x0b; $bytes[0x59]=0x02
    $sourceDll = Join-Path $sourceDir 'MCOimgShell.dll'; [IO.File]::WriteAllBytes($sourceDll, $bytes)
    $license = Join-Path $sourceDir 'Inter-OFL.txt'; [IO.File]::WriteAllText($license, 'Synthetic test license.')
    [IO.File]::WriteAllText((Join-Path $sourceDir 'Skia-LICENSE.txt'), 'Synthetic test notice.')
    Test-McoPe64 $sourceDll
    $binary = [pscustomobject]@{ Path=$sourceDll; Hash=(Get-FileHash -LiteralPath $sourceDll -Algorithm SHA256).Hash; Debug=$false; Version='1.0.0' }
    $root = Join-Path $testRoot 'installed'; $first = New-McoVersionPlan $root $binary.Version $binary.Hash
    Copy-McoVersion $binary $license $first
    Assert-McoInstalledModule $root $first.Dll | Out-Null
    Assert (Test-Path -LiteralPath $first.SkiaLicense) 'Adapted-code notice was not copied.'
    Assert ((Split-Path -Leaf $first.Directory) -eq '1.0.0' -and (Test-Path -LiteralPath $first.Manifest)) 'Version folder/manifest missing.'
    $locked = [IO.File]::Open($first.Dll, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        Copy-McoVersion $binary $license $first
        $bytes[511]=1; [IO.File]::WriteAllBytes($sourceDll, $bytes)
        $binary.Hash = (Get-FileHash -LiteralPath $sourceDll -Algorithm SHA256).Hash
        $collision = New-McoVersionPlan $root $binary.Version $binary.Hash
        Reject { Copy-McoVersion $binary $license $collision }
        $binary.Version = '1.0.1'
        $second = New-McoVersionPlan $root $binary.Version $binary.Hash
        Copy-McoVersion $binary $license $second
        Assert ($first.Dll -ne $second.Dll -and (Test-Path -LiteralPath $first.License)) 'Update overwrote a locked version or lost its license.'
    } finally { $locked.Dispose() }
    [IO.File]::WriteAllBytes($second.Dll, [byte[]]@(1,2,3))
    Reject { Copy-McoVersion $binary $license $second }
    Reject { Assert-McoInstalledModule $root $second.Dll }
    Assert ((Get-Item -LiteralPath $second.Dll).Length -eq 3) 'Changed destination DLL was overwritten.'
    $bytes[0x44]=0x4c; $bytes[0x45]=0x01; [IO.File]::WriteAllBytes($sourceDll, $bytes)
    Reject { Test-McoPe64 $sourceDll }
    'Deployment orchestration, locked-version copies, PE/path guards and failure retention passed. No native DLL or registry commands executed.'
} finally {
    $full = [IO.Path]::GetFullPath($testRoot)
    $parent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if ([IO.Path]::GetDirectoryName($full) -eq $parent -and [IO.Path]::GetFileName($full) -match '^mcoimg-deploy-test-[0-9a-f]{32}$' -and (Test-Path -LiteralPath $full)) {
        Assert-McoNoReparsePath $full
        Remove-Item -LiteralPath $full -Recurse -Force -ErrorAction Stop
    }
}
