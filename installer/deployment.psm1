Set-StrictMode -Version Latest

function Assert-McoChildPath {
    param([string]$Root, [string]$Path)
    $base = [IO.Path]::GetFullPath($Root).TrimEnd('\')
    $full = [IO.Path]::GetFullPath($Path)
    if (-not $full.StartsWith($base + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Path escapes the MCOimg installation directory.'
    }
    return $full
}

function Assert-McoNoReparsePath {
    param([string]$Path)
    $current = [IO.Path]::GetFullPath($Path)
    while ($current) {
        if (Test-Path -LiteralPath $current) {
            $item = Get-Item -LiteralPath $current -Force -ErrorAction Stop
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Reparse points are not supported in deployment paths.' }
        }
        $parent = [IO.Path]::GetDirectoryName($current.TrimEnd('\'))
        if ($parent -eq $current) { break }
        $current = $parent
    }
}

function Get-McoVersionName {
    param([string]$Version)
    if ($Version -notmatch '^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})(\.(0|[1-9][0-9]{0,4}))?$') { throw 'Invalid build version.' }
    foreach ($part in $Version.Split('.')) { if ([int]$part -gt 65535) { throw 'Build version component exceeds 65535.' } }
    if ($Version.EndsWith('.0') -and $Version.Split('.').Count -eq 4) { return $Version.Substring(0,$Version.Length-2) }
    return $Version
}
function New-McoVersionPlan {
    param([string]$Root, [string]$Version, [string]$Hash = '')
    $name = Get-McoVersionName $Version
    if ($Hash -and $Hash -notmatch '^[0-9a-fA-F]{64}$') { throw 'Invalid DLL SHA-256.' }
    $rootPath = [IO.Path]::GetFullPath($Root).TrimEnd('\')
    $directory = Assert-McoChildPath $rootPath (Join-Path $rootPath ('versions\' + $name))
    [pscustomobject]@{
        Root = $rootPath; Hash = $Hash.ToLowerInvariant(); Version = $name; Directory = $directory
        Dll = (Assert-McoChildPath $rootPath (Join-Path $directory 'MCOimgShell.dll'))
        License = (Assert-McoChildPath $rootPath (Join-Path $directory 'Inter-OFL.txt'))
        SkiaLicense = (Assert-McoChildPath $rootPath (Join-Path $directory 'Skia-LICENSE.txt'))
        Manifest = (Assert-McoChildPath $rootPath (Join-Path $directory 'version.json'))
    }
}

function Test-McoPe64 {
    param([string]$Path)
    $stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    $reader = [IO.BinaryReader]::new($stream)
    try {
        if ($stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5a4d) { throw 'Not a Windows DLL.' }
        $stream.Position = 0x3c; $offset = $reader.ReadInt32()
        if ($offset -lt 64 -or $offset -gt $stream.Length - 26) { throw 'Invalid PE offset.' }
        $stream.Position = $offset
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) { throw 'An x64 DLL is required.' }
        $stream.Position = $offset + 20; $optionalSize = $reader.ReadUInt16(); $flags = $reader.ReadUInt16()
        if ($optionalSize -lt 112 -or $offset + 24 + $optionalSize -gt $stream.Length -or ($flags -band 0x2000) -eq 0) { throw 'Invalid PE DLL header.' }
        if ($reader.ReadUInt16() -ne 0x20b) { throw 'A PE32+ DLL is required.' }
    } finally { $reader.Dispose() }
}

function Get-McoBinaryInfo {
    param([string]$Path)
    $full = [IO.Path]::GetFullPath($Path)
    Assert-McoNoReparsePath $full
    Test-McoPe64 $full
    $version = [Diagnostics.FileVersionInfo]::GetVersionInfo($full)
    if ($version.OriginalFilename -ne 'MCOimgShell.dll' -or $version.FileDescription -ne 'MCOimg Windows Shell Extension') { throw 'This is not an MCOimg Shell DLL.' }
    $build = '{0}.{1}.{2}' -f $version.FileMajorPart,$version.FileMinorPart,$version.FileBuildPart
    if ($version.FilePrivatePart) { $build += '.' + $version.FilePrivatePart }
    [pscustomobject]@{ Path = $full; Hash = (Get-FileHash -LiteralPath $full -Algorithm SHA256 -ErrorAction Stop).Hash.ToLowerInvariant(); Debug = $version.IsDebug; Version = (Get-McoVersionName $build) }
}

function Get-McoRegistrationStatus {
    param([string]$BootstrapDll)
    if (-not ('McoimgShell.Deployment.Native' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
namespace McoimgShell.Deployment {
    public sealed class Status { public string Module; public bool Pending; public uint Managed; }
    public static class Native {
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
        [DllImport("kernel32.dll", CharSet=CharSet.Ansi, ExactSpelling=true, SetLastError=true)]
        static extern IntPtr GetProcAddress(IntPtr module, string name);
        [DllImport("kernel32.dll")] static extern bool FreeLibrary(IntPtr module);
        [UnmanagedFunctionPointer(CallingConvention.StdCall, CharSet=CharSet.Unicode)]
        delegate int Info([Out] StringBuilder path, uint capacity, out uint required, out int pending, out uint managed);
        public static Status Query(string path) {
            IntPtr module = LoadLibraryExW(path, IntPtr.Zero, 0x100 | 0x800);
            if (module == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error());
            try {
                IntPtr entry = GetProcAddress(module, "MCOimgRegistrationInfo");
                if (entry == IntPtr.Zero) throw new InvalidOperationException("Registration query export missing.");
                Info query = (Info)Marshal.GetDelegateForFunctionPointer(entry, typeof(Info));
                for (int attempt=0; attempt<3; ++attempt) {
                    uint required, managed; int pending;
                    int hr = query(null, 0, out required, out pending, out managed);
                    if (hr != unchecked((int)0x8007007a)) Marshal.ThrowExceptionForHR(hr);
                    if (required == 0 || required > 32769) throw new InvalidOperationException("Invalid module path length.");
                    StringBuilder text = new StringBuilder((int)required);
                    hr = query(text, required, out required, out pending, out managed);
                    if (hr == unchecked((int)0x8007007a)) continue;
                    Marshal.ThrowExceptionForHR(hr);
                    return new Status { Module=text.ToString(), Pending=pending!=0, Managed=managed };
                }
                throw new InvalidOperationException("Registration changed; retry the operation.");
            } finally { FreeLibrary(module); }
        }
    }
}
'@
    }
    return [McoimgShell.Deployment.Native]::Query([IO.Path]::GetFullPath($BootstrapDll))
}

function Copy-McoVersion {
    param($Source, [string]$License, $Plan)
    if ($Source.Debug) { throw 'Install a Release DLL, not a Debug build.' }
    if ($Plan.Version -ne (Get-McoVersionName $Source.Version) -or $Plan.Hash -ne $Source.Hash) { throw 'Invalid version copy plan.' }
    if (Test-Path -LiteralPath $Plan.Dll) {
        Assert-McoNoReparsePath $Plan.Dll
        if ((Get-FileHash -LiteralPath $Plan.Dll -Algorithm SHA256 -ErrorAction Stop).Hash -ne $Source.Hash) {
            throw 'This build version already contains a different DLL. Increase the project VERSION in CMakeLists.txt.'
        }
    }
    $manifestText = ConvertTo-Json -Compress ([ordered]@{schema=1;version=$Plan.Version;dllSha256=$Plan.Hash})
    if (Test-Path -LiteralPath $Plan.Manifest) {
        $existing = Read-McoVersionManifest $Plan
        if ($existing.dllSha256 -ne $Plan.Hash) { throw 'Build manifest differs; increase the build version.' }
    }
    $licensePath = [IO.Path]::GetFullPath($License)
    Assert-McoNoReparsePath $licensePath
    $licenseItem = Get-Item -LiteralPath $licensePath -Force -ErrorAction Stop
    if ($licenseItem.PSIsContainer -or $licenseItem.Length -le 0 -or $licenseItem.Length -gt 65536) { throw 'Invalid Inter-OFL.txt.' }
    $licenseHash = (Get-FileHash -LiteralPath $licensePath -Algorithm SHA256 -ErrorAction Stop).Hash
    $skiaPath = Join-Path ([IO.Path]::GetDirectoryName($Source.Path)) 'Skia-LICENSE.txt'
    Assert-McoNoReparsePath $skiaPath
    $skiaItem = Get-Item -LiteralPath $skiaPath -Force -ErrorAction Stop
    if ($skiaItem.PSIsContainer -or $skiaItem.Length -le 0 -or $skiaItem.Length -gt 65536) { throw 'Invalid Skia-LICENSE.txt.' }
    $skiaHash = (Get-FileHash -LiteralPath $skiaPath -Algorithm SHA256 -ErrorAction Stop).Hash
    Assert-McoNoReparsePath $Plan.Directory
    [IO.Directory]::CreateDirectory($Plan.Directory) | Out-Null
    Assert-McoNoReparsePath $Plan.Directory
    foreach ($entry in @(@($Source.Path, $Plan.Dll, $Source.Hash), @($licensePath, $Plan.License, $licenseHash), @($skiaPath, $Plan.SkiaLicense, $skiaHash))) {
        $destination = Assert-McoChildPath $Plan.Root $entry[1]
        Assert-McoNoReparsePath $destination
        if (Test-Path -LiteralPath $destination) {
            if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256 -ErrorAction Stop).Hash -ne $entry[2]) { throw 'Existing version files differ; nothing was overwritten.' }
            continue
        }
        $temporary = Assert-McoChildPath $Plan.Root (Join-Path $Plan.Directory ('MCOimgShell.' + [guid]::NewGuid().ToString('N') + '.tmp'))
        try {
            [IO.File]::Copy($entry[0], $temporary, $false)
            if ((Get-FileHash -LiteralPath $temporary -Algorithm SHA256 -ErrorAction Stop).Hash -ne $entry[2]) { throw 'Source changed while copying.' }
            [IO.File]::Move($temporary, $destination)
        } finally {
            if (Test-Path -LiteralPath $temporary) { Assert-McoNoReparsePath $temporary; Remove-Item -LiteralPath $temporary -Force -ErrorAction Stop }
        }
    }
    if (-not (Test-Path -LiteralPath $Plan.Manifest)) {
        $temporary = Assert-McoChildPath $Plan.Root (Join-Path $Plan.Directory ('manifest.' + [guid]::NewGuid().ToString('N') + '.tmp'))
        try {
            [IO.File]::WriteAllText($temporary, $manifestText, [Text.UTF8Encoding]::new($false))
            [IO.File]::Move($temporary, $Plan.Manifest)
        } finally { if (Test-Path -LiteralPath $temporary) { Assert-McoNoReparsePath $temporary; [IO.File]::Delete($temporary) } }
    }
}

function Read-McoVersionManifest {
    param($Plan)
    Assert-McoNoReparsePath $Plan.Manifest
    $item = Get-Item -LiteralPath $Plan.Manifest -Force -ErrorAction Stop
    if ($item.PSIsContainer -or $item.Length -le 0 -or $item.Length -gt 4096) { throw 'Invalid version manifest size.' }
    $data = [IO.File]::ReadAllText($Plan.Manifest) | ConvertFrom-Json -ErrorAction Stop
    if ($data.schema -ne 1 -or $data.version -isnot [string] -or $data.dllSha256 -isnot [string] -or
        $data.version -ne $Plan.Version -or $data.dllSha256 -notmatch '^[0-9a-fA-F]{64}$') { throw 'Invalid version manifest.' }
    return $data
}

function Assert-McoInstalledModule {
    param([string]$Root, [string]$Path)
    $full = Assert-McoChildPath $Root $Path
    $name = [IO.Path]::GetFileName([IO.Path]::GetDirectoryName($full))
    $plan = New-McoVersionPlan $Root $name
    if (-not $full.Equals($plan.Dll, [StringComparison]::OrdinalIgnoreCase)) { throw 'Registration is outside the managed layout; use regsvr32 with the registered DLL.' }
    Assert-McoNoReparsePath $full
    $plan.Hash = (Read-McoVersionManifest $plan).dllSha256.ToLowerInvariant()
    if ((Get-FileHash -LiteralPath $full -Algorithm SHA256 -ErrorAction Stop).Hash -ne $plan.Hash) { throw 'Installed DLL hash differs; no registration command was run.' }
    Test-McoPe64 $full
    return $plan
}

function Invoke-McoProcess {
    param([string]$Executable, [string[]]$Arguments)
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $Executable
    $start.Arguments = $Arguments -join ' '
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $process = [Diagnostics.Process]::new()
    try {
        $process.StartInfo = $start
        if (-not $process.Start()) { throw 'Registration process did not start.' }
        $process.WaitForExit()
        return $process.ExitCode
    } finally { $process.Dispose() }
}

function Invoke-McoRegsvr {
    param([string]$Path, [ValidateSet('all','mcoimg-only','recover','remove')][string]$Operation)
    $exe = Join-Path $env:SystemRoot 'System32\regsvr32.exe'
    if ($Path.Contains('"')) { throw 'Invalid DLL path.' }
    $quotedPath = '"' + $Path + '"'
    $arguments = if ($Operation -eq 'remove') { @('/s', '/u', $quotedPath) }
                 else { @('/s', '/n', "/i:$Operation", $quotedPath) }
    $code = Invoke-McoProcess $exe $arguments
    if ($code -ne 0) { throw "regsvr32 failed (exit $code). Copied files were retained for recovery/retry." }
}

function Test-McoModuleReferenced {
    param([string]$Path, [switch]$IncludeLoadedUsers)
    $hives = @([Microsoft.Win32.RegistryHive]::LocalMachine, [Microsoft.Win32.RegistryHive]::CurrentUser)
    if ($IncludeLoadedUsers) { $hives += [Microsoft.Win32.RegistryHive]::Users }
    foreach ($hive in $hives) {
        $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($hive, [Microsoft.Win32.RegistryView]::Registry64)
        try {
            $prefixes = @('Software\Classes')
            if ($hive -eq [Microsoft.Win32.RegistryHive]::Users) {
                $prefixes = @(foreach ($userHive in $base.GetSubKeyNames()) {
                    if ($userHive.EndsWith('_Classes', [StringComparison]::OrdinalIgnoreCase)) { $userHive }
                    else { $userHive + '\Software\Classes' }
                })
            }
            foreach ($prefix in $prefixes) {
            foreach ($suffix in @('A1','A2','A3','A4')) {
                $key = $base.OpenSubKey("$prefix\CLSID\{9D7C10${suffix}-535F-4AB4-8C72-C06A9B7D4531}\InprocServer32")
                if (-not $key) { continue }
                try {
                    $value = $key.GetValue('', $null, [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
                    if ($value -is [string]) {
                        try {
                            $expanded = [Environment]::ExpandEnvironmentVariables($value)
                            if (-not [IO.Path]::IsPathRooted($expanded)) { return $true }
                            if ([IO.Path]::GetFullPath($expanded).Equals($Path, [StringComparison]::OrdinalIgnoreCase)) { return $true }
                        }
                        catch { return $true } # Preserve files when a reference cannot be safely interpreted.
                    } elseif ($null -ne $value) { return $true }
                } finally { $key.Dispose() }
            }
            }
        } finally { $base.Dispose() }
    }
    return $false
}

function Invoke-McoCleanup {
    param([string]$Root, [scriptblock]$Query, [string[]]$ProtectedModules = @(),
          [scriptblock]$Referenced = { param($dll) Test-McoModuleReferenced $dll -IncludeLoadedUsers })
    if (-not $Query) { throw 'Registration query is required for cleanup.' }
    $state = & $Query
    if ($state.Pending) { throw 'Registration recovery is pending; cleanup made no changes.' }
    if ($state.Managed -ne 0 -and [string]::IsNullOrWhiteSpace($state.Module)) { throw 'Invalid active registration; cleanup stopped.' }
    Assert-McoNoReparsePath $Root
    $versions = Assert-McoChildPath $Root (Join-Path $Root 'versions')
    Assert-McoNoReparsePath $versions
    if (-not (Test-Path -LiteralPath $versions)) { return }
    foreach ($directory in @(Get-ChildItem -LiteralPath $versions -Force -ErrorAction Stop)) {
        $result = 'Retained'; $reason = ''
        try {
            if (-not $directory.PSIsContainer) { throw 'Not a managed version directory.' }
            $plan = New-McoVersionPlan $Root $directory.Name
            if (-not $directory.FullName.Equals($plan.Directory, [StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected version path.' }
            Assert-McoNoReparsePath $plan.Directory
            $entries = @(Get-ChildItem -LiteralPath $plan.Directory -Force -ErrorAction Stop)
            foreach ($entry in $entries) {
                $known = @('MCOimgShell.dll','Inter-OFL.txt','Skia-LICENSE.txt','version.json')
                if ($entry.PSIsContainer -or $entry.Name -notin $known) { throw 'Unexpected files or subdirectories; the whole version was retained.' }
                Assert-McoNoReparsePath $entry.FullName
            }
            $plan.Hash = (Read-McoVersionManifest $plan).dllSha256.ToLowerInvariant()
            if (Test-Path -LiteralPath $plan.Dll) { $plan = Assert-McoInstalledModule $Root $plan.Dll }
            # Recheck the journal and references immediately before any deletion.
            $state = & $Query
            if ($state.Pending) { throw 'Registration changed to a pending transaction.' }
            if ($state.Managed -ne 0 -and [string]::IsNullOrWhiteSpace($state.Module)) { throw 'Invalid active registration.' }
            if ($state.Module -and $state.Module.Equals($plan.Dll, [StringComparison]::OrdinalIgnoreCase)) { throw 'Active version.' }
            foreach ($protected in $ProtectedModules) {
                if ([IO.Path]::GetFullPath($protected).Equals($plan.Dll, [StringComparison]::OrdinalIgnoreCase)) { throw 'Cleanup bootstrap version.' }
            }
            if (& $Referenced $plan.Dll) { throw 'A CLSID reference uses this version or could not be safely interpreted.' }
            if (Test-Path -LiteralPath $plan.Dll) {
                # Delete the DLL first. A sharing/image-section failure must
                # leave its license files beside it. No force/ACL changes.
                Assert-McoInstalledModule $Root $plan.Dll | Out-Null
                # Exclude existing/new readers and writers, while allowing our
                # own DeleteFile request. Hash this same held file identity.
                $lease = [IO.File]::Open($plan.Dll, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Delete)
                try {
                    $sha = [Security.Cryptography.SHA256]::Create()
                    try { $heldHash = [BitConverter]::ToString($sha.ComputeHash($lease)).Replace('-','') }
                    finally { $sha.Dispose() }
                    if ($heldHash -ne $plan.Hash) { throw 'DLL changed before removal; version retained.' }
                    [IO.File]::Delete((Assert-McoChildPath $Root $plan.Dll))
                } finally { $lease.Dispose() }
            }
            $notices = @($plan.License, $plan.SkiaLicense, $plan.Manifest)
            foreach ($notice in $notices) {
                Assert-McoNoReparsePath $notice
                if (Test-Path -LiteralPath $notice) { [IO.File]::Delete((Assert-McoChildPath $Root $notice)) }
            }
            [IO.Directory]::Delete((Assert-McoChildPath $Root $plan.Directory), $false)
            $result = 'Removed'; $reason = 'Obsolete version removed.'
        } catch { $reason = $_.Exception.Message }
        [pscustomobject]@{ Version=$directory.Name; Result=$result; Reason=$reason }
    }
}

function Invoke-McoLockedCleanup {
    param([string]$Root, [string]$BootstrapDll)
    $mutex = [Threading.Mutex]::new($false, 'Global\MCOimgShell.Registration.1')
    $held = $false
    try {
        try { $held = $mutex.WaitOne(10000) }
        catch [Threading.AbandonedMutexException] { $held = $true }
        if (-not $held) { throw 'Registration is busy; cleanup made no changes.' }
        $query = { Get-McoRegistrationStatus $BootstrapDll }.GetNewClosure()
        Invoke-McoCleanup -Root $Root -Query $query -ProtectedModules @($BootstrapDll)
    } finally { if ($held) { $mutex.ReleaseMutex() }; $mutex.Dispose() }
}
function Invoke-McoDeployment {
    param([ValidateSet('Install','Uninstall','Status')][string]$Action, [string]$Mode, $Source,
          [string]$License, [string]$Root, [hashtable]$Operations)
    $state = & $Operations.Query $Source.Path
    if ($Action -eq 'Status') { return $state }
    if ($Action -eq 'Install') {
        if ($Mode -notin @('all','mcoimg-only') -or $Source.Debug) { throw 'Select a supported mode and Release DLL.' }
        $plan = New-McoVersionPlan $Root $Source.Version $Source.Hash
        & $Operations.Copy $Source $License $plan
        & $Operations.Register $plan.Dll $Mode
        $after = & $Operations.Query $Source.Path
        $expectedManaged = if ($Mode -eq 'all') { 24 } else { 12 }
        if ($after.Pending -or $after.Managed -ne $expectedManaged -or -not $after.Module.Equals($plan.Dll, [StringComparison]::OrdinalIgnoreCase)) { throw 'Registration changed after installation; inspect status and retry.' }
        if ($Operations.ContainsKey('Refresh')) {
            try { & $Operations.Refresh | ForEach-Object { Write-Host $_ } }
            catch { Write-Warning ('Installation succeeded, but shell refresh failed: ' + $_.Exception.Message + '. If the desktop is missing, start explorer.exe from Task Manager without administrator rights.') }
        }
        if ($Operations.ContainsKey('Cleanup')) {
            try { & $Operations.Cleanup | ForEach-Object { Write-Host ($_.Version + ': ' + $_.Result + ' - ' + $_.Reason) } }
            catch { Write-Warning ('Installation succeeded; repeat install.bat to retry cleanup: ' + $_.Exception.Message) }
        }
        return $after
    }
    if ($state.Pending) { & $Operations.Register $Source.Path 'recover'; $state = & $Operations.Query $Source.Path }
    if ($state.Pending) { throw 'Recovery is still pending; files were retained.' }
    if ($state.Managed -ne 0) {
        $installed = & $Operations.Validate $Root $state.Module
        & $Operations.Register $installed.Dll 'remove'
        $after = & $Operations.Query $Source.Path
        if ($after.Pending -or $after.Managed -ne 0) { throw 'Registration is still active; files were retained.' }
    }
    # Retry cleanup even when a previous uninstall already removed registration.
    if ($Operations.ContainsKey('Refresh')) {
        try { & $Operations.Refresh | ForEach-Object { Write-Host $_ } }
        catch { Write-Warning ('Registration removed, but shell refresh failed: ' + $_.Exception.Message + '. If the desktop is missing, start explorer.exe from Task Manager without administrator rights.') }
    }
    if (-not $Operations.ContainsKey('Cleanup')) { throw 'Uninstall cleanup operation is required.' }
    $report = @(& $Operations.Cleanup)
    foreach ($entry in $report) { Write-Host ($entry.Version + ': ' + $entry.Result + ' - ' + $entry.Reason) }
    if (@($report | Where-Object Result -ne 'Removed').Count) {
        throw 'Registration removed, but some version folders remain. Close loaded hosts or resolve the reported problem, then repeat uninstall.bat.'
    }
    return 'Registration removed; all managed version folders removed.'
}

Export-ModuleMember -Function Assert-McoChildPath,Assert-McoNoReparsePath,Get-McoVersionName,New-McoVersionPlan,Test-McoPe64,Get-McoBinaryInfo,Get-McoRegistrationStatus,Copy-McoVersion,Assert-McoInstalledModule,Invoke-McoRegsvr,Invoke-McoCleanup,Invoke-McoLockedCleanup,Invoke-McoDeployment
