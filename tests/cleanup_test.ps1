$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot '..\installer\deployment.psm1') -Force
function Assert($Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
function Reject([scriptblock]$Action) {
    $caught = $false
    try { & $Action | Out-Null } catch { $caught = $true }
    Assert $caught 'Expected cleanup rejection did not occur.'
}
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('mcoimg-cleanup-test-' + [guid]::NewGuid().ToString('N'))
$locked = $null
$sharedReader = $null
$junction = $null
try {
    [IO.Directory]::CreateDirectory($testRoot) | Out-Null
    $sourceDir = Join-Path $testRoot 'source'
    [IO.Directory]::CreateDirectory($sourceDir) | Out-Null
    $sourceDll = Join-Path $sourceDir 'MCOimgShell.dll'
    $license = Join-Path $sourceDir 'Inter-OFL.txt'
    [IO.File]::WriteAllText($license, 'Synthetic font notice.')
    [IO.File]::WriteAllText((Join-Path $sourceDir 'Skia-LICENSE.txt'), 'Synthetic adapted-code notice.')
    function New-Version([string]$Root, [byte]$Tag) {
        # Header-only fixture: never loaded as a DLL or passed to regsvr32.
        $bytes = [byte[]]::new(512)
        $bytes[0]=0x4d; $bytes[1]=0x5a; $bytes[0x3c]=0x40
        $bytes[0x40]=0x50; $bytes[0x41]=0x45; $bytes[0x44]=0x64; $bytes[0x45]=0x86
        $bytes[0x54]=112; $bytes[0x57]=0x20; $bytes[0x58]=0x0b; $bytes[0x59]=0x02; $bytes[511]=$Tag
        [IO.File]::WriteAllBytes($sourceDll, $bytes)
        $binary = [pscustomobject]@{ Path=$sourceDll; Hash=(Get-FileHash -LiteralPath $sourceDll -Algorithm SHA256).Hash; Debug=$false; Version=('1.0.' + $Tag) }
        $plan = New-McoVersionPlan $Root $binary.Version $binary.Hash
        Copy-McoVersion $binary $license $plan
        return $plan
    }
    $root = Join-Path $testRoot 'installed'
    $active = New-Version $root 1
    $obsolete = New-Version $root 2
    $busy = New-Version $root 3
    $referencedVersion = New-Version $root 4
    $damaged = New-Version $root 5
    $foreignFiles = New-Version $root 6
    $foreignDirectory = New-Version $root 7
    $bootstrap = New-Version $root 8
    $readOnly = New-Version $root 9
    $sharedBusy = New-Version $root 12
    $missingManifest = New-Version $root 13
    $damagedManifest = New-Version $root 14
    [IO.File]::Delete($missingManifest.Manifest)
    [IO.File]::WriteAllText($damagedManifest.Manifest, '{"schema":1,"version":"1.0.14","dllSha256":"invalid"}')
    [IO.File]::WriteAllBytes($damaged.Dll, [byte[]]@(1,2,3))
    [IO.File]::WriteAllText((Join-Path $foreignFiles.Directory 'keep.txt'), 'Synthetic unrelated file.')
    [IO.Directory]::CreateDirectory((Join-Path $foreignDirectory.Directory 'keep')) | Out-Null
    [IO.File]::SetAttributes($readOnly.Dll, [IO.FileAttributes]::ReadOnly)
    $locked = [IO.File]::Open($busy.Dll, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
    $sharedReader = [IO.File]::Open($sharedBusy.Dll, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
    $context = @{ State=[pscustomobject]@{Module=$active.Dll; Pending=$false; Managed=24}; References=@($referencedVersion.Dll) }
    $query = { $context.State }.GetNewClosure()
    $references = { param($dll) $context.References -contains $dll }.GetNewClosure()
    $context.State.Pending = $true
    Reject { Invoke-McoCleanup -Root $root -Query $query -Referenced $references }
    Assert (Test-Path -LiteralPath $obsolete.Dll) 'Pending transaction allowed deletion.'
    $context.State.Pending = $false
    $report = @(Invoke-McoCleanup -Root $root -Query $query -Referenced $references -ProtectedModules @($bootstrap.Dll))
    Assert (-not (Test-Path -LiteralPath $obsolete.Directory)) 'Free obsolete version was not removed.'
    Assert (@($report | Where-Object Result -eq 'Removed').Count -eq 1) 'Cleanup removed unexpected versions.'
    foreach ($kept in @($active,$busy,$sharedBusy,$referencedVersion,$damaged,$foreignFiles,$foreignDirectory,$bootstrap,$readOnly,$missingManifest,$damagedManifest)) {
        Assert ((Test-Path -LiteralPath $kept.Dll) -and (Test-Path -LiteralPath $kept.License) -and (Test-Path -LiteralPath $kept.SkiaLicense)) 'Protected DLL or its notices were removed.'
    }
    Assert ((Get-Item -LiteralPath $readOnly.Dll).IsReadOnly) 'Cleanup changed read-only attributes.'
    $locked.Dispose(); $locked = $null
    Invoke-McoCleanup -Root $root -Query $query -Referenced $references -ProtectedModules @($bootstrap.Dll) | Out-Null
    Assert (-not (Test-Path -LiteralPath $busy.Directory)) 'Released obsolete DLL did not become removable.'
    Assert (Test-Path -LiteralPath $sharedBusy.Dll) 'A shared reader allowed DLL deletion.'
    $sharedReader.Dispose(); $sharedReader = $null

    # Cleanup can finish a previous partial removal with only known notices left.
    $orphan = New-Version $root 10
    [IO.File]::Delete($orphan.Dll)
    Invoke-McoCleanup -Root $root -Query $query -Referenced $references -ProtectedModules @($bootstrap.Dll) | Out-Null
    Assert (-not (Test-Path -LiteralPath $orphan.Directory)) 'Known orphan notices were not cleaned.'
    Assert (Test-Path -LiteralPath (Join-Path $foreignFiles.Directory 'keep.txt')) 'Unrelated file disappeared.'

    # Recheck protects a version which becomes active after enumeration starts.
    $raceRoot = Join-Path $testRoot 'changed registration'
    $race = New-Version $raceRoot 11
    $raceContext = @{ Reads=0; Path=$race.Dll }
    $raceQuery = {
        $raceContext.Reads++
        [pscustomobject]@{Module=$(if ($raceContext.Reads -ge 2) { $raceContext.Path } else { '' }); Pending=$false; Managed=$(if ($raceContext.Reads -ge 2) {24} else {0})}
    }.GetNewClosure()
    Invoke-McoCleanup -Root $raceRoot -Query $raceQuery -Referenced { param($dll) $false } | Out-Null
    Assert (Test-Path -LiteralPath $race.Dll) 'A newly active version was removed.'
    $raceContext.Reads = 0
    $pendingQuery = {
        $raceContext.Reads++
        [pscustomobject]@{Module=''; Pending=($raceContext.Reads -ge 2); Managed=0}
    }.GetNewClosure()
    Invoke-McoCleanup -Root $raceRoot -Query $pendingQuery -Referenced { param($dll) $false } | Out-Null
    Assert (Test-Path -LiteralPath $race.Dll) 'A late pending transaction allowed deletion.'
    Reject { Invoke-McoCleanup -Root $raceRoot -Query { [pscustomobject]@{Module='';Pending=$false;Managed=24} } -Referenced { param($dll) $false } }
    Invoke-McoCleanup -Root $raceRoot -Query { [pscustomobject]@{Module='';Pending=$false;Managed=0} } -Referenced { param($dll) throw 'Synthetic reference lookup failure.' } | Out-Null
    Assert (Test-Path -LiteralPath $race.Dll) 'Reference lookup failure allowed deletion.'
    Invoke-McoCleanup -Root $raceRoot -Query { [pscustomobject]@{Module='';Pending=$false;Managed=0} } -Referenced { param($dll) $false } | Out-Null
    Assert (-not (Test-Path -LiteralPath $race.Directory)) 'Unregistered obsolete versions were not cleaned.'
    $allRoot = Join-Path $testRoot 'unregistered versions'
    $allFirst = New-Version $allRoot 20
    $allSecond = New-Version $allRoot 21
    $allReport = @(Invoke-McoCleanup -Root $allRoot -Query { [pscustomobject]@{Module='';Pending=$false;Managed=0} } -Referenced { param($dll) $false })
    Assert ($allReport.Count -eq 2 -and @($allReport | Where-Object Result -ne 'Removed').Count -eq 0) 'Unregistered cleanup did not remove every version.'
    Assert (-not (Test-Path -LiteralPath $allFirst.Directory) -and -not (Test-Path -LiteralPath $allSecond.Directory)) 'A version folder survived complete uninstall cleanup.'
    $unknown = Join-Path $root 'versions\not-a-version'
    [IO.Directory]::CreateDirectory($unknown) | Out-Null
    [IO.File]::WriteAllText((Join-Path $unknown 'keep.txt'), 'Synthetic unknown directory.')
    Invoke-McoCleanup -Root $root -Query $query -Referenced $references -ProtectedModules @($bootstrap.Dll) | Out-Null
    Assert (Test-Path -LiteralPath (Join-Path $unknown 'keep.txt')) 'Unknown directory was modified.'

    # A junction candidate must not lead cleanup outside versions. Both ends are
    # synthetic and remain under this freshly allocated test root.
    $outside = Join-Path $testRoot 'unrelated target'
    [IO.Directory]::CreateDirectory($outside) | Out-Null
    [IO.File]::WriteAllText((Join-Path $outside 'keep.txt'), 'Synthetic junction target.')
    $junction = Assert-McoChildPath $root (Join-Path $root ('versions\' + ('f' * 64)))
    New-Item -ItemType Junction -Path $junction -Target $outside -ErrorAction Stop | Out-Null
    Invoke-McoCleanup -Root $root -Query $query -Referenced $references -ProtectedModules @($bootstrap.Dll) | Out-Null
    Assert (Test-Path -LiteralPath (Join-Path $outside 'keep.txt')) 'Junction target was modified.'
    Assert (Test-Path -LiteralPath $junction) 'Junction was removed.'
    'Cleanup: active/referenced/locked/bootstrap/read-only/changed versions, unknown files, pending/racing registration and junctions preserved; free versions removed. No real registry or DLL execution.'
} finally {
    if ($locked) { $locked.Dispose() }
    if ($sharedReader) { $sharedReader.Dispose() }
    if ($junction -and (Test-Path -LiteralPath $junction)) {
        $checkedLink = Assert-McoChildPath $testRoot $junction
        [IO.Directory]::Delete($checkedLink, $false)
    }
    $full = [IO.Path]::GetFullPath($testRoot)
    $parent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if ([IO.Path]::GetDirectoryName($full) -eq $parent -and [IO.Path]::GetFileName($full) -match '^mcoimg-cleanup-test-[0-9a-f]{32}$' -and (Test-Path -LiteralPath $full)) {
        Assert-McoNoReparsePath $full
        Remove-Item -LiteralPath $full -Recurse -Force -ErrorAction Stop
    }
}
