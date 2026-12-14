Set-StrictMode -Version Latest
function Invoke-McoShellRefresh {
    [CmdletBinding()]
    param([switch]$Skip, [hashtable]$Operations)
    # Module scope must enforce this even when called from an interactive shell
    # whose preference is Continue. A failed .NET invocation cannot mean success.
    $ErrorActionPreference = 'Stop'
    if ($Skip) { return 'Shell restart skipped.' }
    if (-not $Operations) {
        $Operations = @{
            Confirm = {
                if ([Console]::IsInputRedirected) { return $false }
                (Read-Host 'Close Explorer windows and previews in this session, then restart Explorer? File operations may be interrupted. [y/N]') -match '^(y|yes)$'
            }
            Prepare = {
                if (-not ('McoimgShell.Deployment.ShellSession' -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot 'shell_session.cs') }
                [McoimgShell.Deployment.ShellSession]::Capture()
            }
            Stop = {
                param($session)
                foreach ($process in @(Get-Process -Name prevhost,explorer -ErrorAction SilentlyContinue | Where-Object SessionId -eq $session.SessionId)) {
                    try { $session.Stop([uint32]$process.Id, $process.ProcessName) }
                    finally { $process.Dispose() }
                }
            }
            Restart = { param($session) $session.RestoreExplorer() }
            Dispose = { param($session) $session.Dispose() }
        }
    }
    if (-not (& $Operations.Confirm)) { return 'Shell restart declined; open hosts may keep the previous DLL.' }
    $session = & $Operations.Prepare
    try { & $Operations.Stop $session }
    finally {
        try { & $Operations.Restart $session }
        finally { & $Operations.Dispose $session }
    }
    return 'Explorer and preview hosts refreshed.'
}
Export-ModuleMember -Function Invoke-McoShellRefresh
