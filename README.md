# MCOimg Windows Shell Extension

Thumbnails and preview for MCOimg **v3/v4** on Windows 10/11 x64.
Extension version: **1.0.0**. Formats v0/v1/v2 are not supported.

## Ready-to-distribute package

Distribute the entire `package/` directory. The recipient does not need CMake,
MSVC, Flutter or the application sources. Windows PowerShell 5.1 is required.
Inter is embedded in the DLL; emoji use Windows system fonts.

In an administrator terminal inside the extracted package:

```powershell
.\install.bat
if ($LASTEXITCODE -ne 0) { throw 'Installation failed' }
```

The same command updates an installed version. `status.bat` shows its status;
`uninstall.bat` unregisters the extension and removes all numbered versions.
Installation modes, Explorer/prevhost restart, cleanup and errors are covered in
[deployment.md](docs/deployment.md).

## Build prerequisites

You need CMake, MSVC with the Windows SDK, and Windows PowerShell 5.1. The MSVC
runtime is linked statically. Flutter and the application repository are not
required: the tables, font and reference fixtures are already included.

### Add CMake to PATH

Skip this block if CMake is already available. Otherwise, set `$cmakeBin` to the
installed CMake directory and run the commands. The example uses the CMake bundled
with Visual Studio Tools. This block does not install CMake: it adds the existing
tool to PATH for the current shell and to the user PATH for future shells.
Administrator rights are not required.

```powershell
$cmakeBin = 'D:\Program Files\VisualStudioTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
if (-not (Test-Path -LiteralPath "$cmakeBin\cmake.exe" -PathType Leaf)) {
    throw 'CMake was not found at this path'
}

# PATH for the current PowerShell session
if ($cmakeBin -notin ($env:Path -split ';')) { $env:Path = "$cmakeBin;$env:Path" }

# User PATH for future sessions
$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
if ($cmakeBin -notin ($userPath -split ';')) {
    [Environment]::SetEnvironmentVariable('Path', "$cmakeBin;$userPath", 'User')
}
cmake --version
ctest --version
```

If the path check fails, locate the installed `cmake.exe` or add the CMake
component through the Visual Studio Installer. Then repeat the block with the
correct path. Both `--version` commands should print the tool versions.

## Compile, test and package

Run this block from the project root. To verify a clean build, delete `build`
first.

```powershell
cd V:\_temporary-git\MCOimg-Windows-shell-extension
Get-Command cmake,ctest -ErrorAction Stop | Out-Null

# Configure the build
cmake -S . -B build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }

# Compile the DLL and tests from source
cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

# Run all checks
ctest --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }

# Assemble the distribution package
cmake --install build --config Release --prefix package
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
```

The result is `package/MCOimgShell.dll` and its accompanying files.
`cmake --install` only populates the package directory; registration requires a
separate run of `install.bat`. Before releasing a changed DLL, increase VERSION in
`CMakeLists.txt`: the installer rejects a different DLL with an already installed
version number. If only scripts or documentation changed, verify the relevant
scripts and repeat packaging. Those changes do not require rebuilding the DLL.

## What can be deleted before building

- `build/` — delete for a clean build; CMake will recreate it.
- `build-before-move/` — the previous build with old paths; no longer needed.
- `package/` — can be deleted if the previous distribution is not needed; packaging recreates it.
- `docs/archive/` — optional development history; build, tests and installation do not use it.

Keep `src`, `assets`, `tests`, `third_party`, `installer`, `tools`, the current
guides and the files at the project root. Frozen tables in `src` and reference
fixtures in `tests/fixtures` are working inputs. Do not delete or regenerate them
before a normal build; they are separate from the archived notes.

## Source project documentation

- [deployment.md](docs/deployment.md) — installation, updates, status, removal and package diagnostics.
- [reference-integration.md](docs/reference-integration.md) — Dart exporters and reference fixtures, separate from normal builds.
- [architecture.md](docs/architecture.md) — decoder and renderer design, compatibility limitations.
- [archive/README.md](docs/archive/README.md) — the purpose of historical notes; not current instructions.
