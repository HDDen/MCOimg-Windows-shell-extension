# MCOimg Windows Shell Extension

Standalone Windows 10/11 x64 thumbnails and preview for MCOimg **v3/v4**.
Shell version: **1.0.0**. MCOimg v0/v1/v2 are not supported.

The complete copy/paste CMake PATH and source build instructions are maintained
in [README.ru.md](README.ru.md). They cover configuration, Release compilation,
all CTest checks and packaging. CMake PATH setup needs no elevation.

Development needs CMake, MSVC with Windows SDK and Windows PowerShell 5.1.
The MSVC runtime is linked statically. Frozen tables, fixtures and Inter are
included; a normal native build requires no Flutter or application checkout.

Distribute the whole package/ directory. A target PC needs Windows PowerShell
5.1 but no compiler or CMake. In an administrator terminal inside the package,
use install.bat to install/update, status.bat to inspect registration and
uninstall.bat to unregister and remove all numbered versions. Inter is embedded;
emoji fallback uses Windows fonts. [Deployment details](docs/deployment.md).

For a clean build remove build/. build-before-move/ is obsolete. package/ can be
recreated if its previous distribution is not needed. docs/archive/ is optional
history. Keep source, assets, dependencies, generated tables and tests/fixtures/.

Source documentation:

- [Current user/build guide](README.ru.md)
- [Installation and diagnostics](docs/deployment.md)
- [Reference capture](docs/reference-integration.md)
- [Architecture](docs/architecture.md)
- [Archive purpose](docs/archive/README.md)
