[CmdletBinding()]
param(
    [ValidateSet('Install','Uninstall','Status')][string]$Action = 'Status',
    [ValidateSet('all','mcoimg-only')][string]$Mode = 'all',
    [string]$SourceDll,
    [switch]$NoShellRestart
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$deploymentLock = $null
try {
    if ([string]::IsNullOrWhiteSpace($SourceDll)) { $SourceDll = Join-Path $PSScriptRoot 'MCOimgShell.dll' }
    if (-not [Environment]::Is64BitProcess) { throw 'Run this script in 64-bit Windows PowerShell.' }
    Import-Module (Join-Path $PSScriptRoot 'deployment.psm1') -Force
    $source = Get-McoBinaryInfo $SourceDll
    if ($Action -eq 'Install' -and $source.Debug) { throw 'Install a Release DLL, not a Debug build.' }
    $root = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'MCOimgShell'
    if ($Action -ne 'Status') {
        $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
        try { $admin = ([Security.Principal.WindowsPrincipal]::new($identity)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) }
        finally { $identity.Dispose() }
        if (-not $admin) { throw 'Run install.bat or uninstall.bat as administrator.' }
        Assert-McoNoReparsePath $root
        [IO.Directory]::CreateDirectory($root) | Out-Null
        Assert-McoNoReparsePath $root
        $lockPath = Assert-McoChildPath $root (Join-Path $root '.deployment.lock')
        Assert-McoNoReparsePath $lockPath
        $deploymentLock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    }
    $operations = @{
        Query = { param($dll) Get-McoRegistrationStatus $dll }
        Copy = { param($binary,$license,$plan) Copy-McoVersion $binary $license $plan }
        Register = { param($dll,$operation) Invoke-McoRegsvr $dll $operation }
        Validate = { param($base,$dll) Assert-McoInstalledModule $base $dll }
    }
    if ($Action -in @('Install','Uninstall')) {
        Import-Module (Join-Path $PSScriptRoot 'shell_session.psm1') -Force
        $operations.Refresh = { Invoke-McoShellRefresh -Skip:$NoShellRestart }.GetNewClosure()
        $operations.Cleanup = { Invoke-McoLockedCleanup -Root $root -BootstrapDll $source.Path }.GetNewClosure()
    }
    $result = Invoke-McoDeployment -Action $Action -Mode $Mode -Source $source -License (Join-Path ([IO.Path]::GetDirectoryName($source.Path)) 'Inter-OFL.txt') -Root $root -Operations $operations
    if ($Action -eq 'Install') { $result | Format-List Module,Pending,Managed }
    else { $result }
} catch { Write-Error -ErrorRecord $_ -ErrorAction Continue; exit 1 }
finally {
    if ($deploymentLock) { $deploymentLock.Dispose() }
}
