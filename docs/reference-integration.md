# Application reference integration

The standalone native build uses the included frozen headers, corpus manifests,
wire bytes and RGBA references. Their contents were moved without regeneration.
Inter.ttf and its OFL notice are now local in assets/fonts/ and retain their
original bytes. CMake continues to pin the accepted font SHA-256.

Dart/Flutter reference exporters remain in the sibling meshcore-open repository,
under test/tools/ and tool/. They depend on that application's codecs/painters;
they are not required to compile, install or use this standalone extension.
Their output paths now point to ../MCOimg-Windows-shell-extension/. Keep the two
checkouts as siblings when using those exporters. MCOIMG_SHELL_ROOT in the two
desktop exporters still means the application checkout root.

The palette capture helper is here in tools/. Its --app-root argument selects
an application checkout (default: sibling meshcore-open). For intentional capture,
run from this standalone root:

```powershell
python tools/generate_palette_tables.py --app-root ../meshcore-open --write
```

The owner runs capture commands. Existing corpus overwrite guards remain enabled.
Do not rewrite frozen manifests merely to replace historical exporter hashes:
they document the original capture. Path-only exporter changes do not validate
new codec behavior or authorize replacing golden pixels. Historical development
notes contain old application-relative commands; consult the current README and
deployment guide for standalone native build commands.

## Desktop reference capture

These are development/reference operations, not prerequisites for native build,
installation or troubleshooting a user's file. Run from the standalone root.
The application checkout must remain a sibling named meshcore-open.

The flutter-test emoji corpus may contain test-font placeholder glyphs and is
not evidence of working system emoji. For actual desktop references use:

```powershell
Push-Location ../meshcore-open
try {
    flutter run -d windows --release -t tool/export_mcoimg_shell_emoji_desktop.dart --dart-define="MCOIMG_SHELL_ROOT=$($PWD.Path)"
    if ($LASTEXITCODE -ne 0) { throw 'Desktop emoji capture failed' }
} finally { Pop-Location }
```

The output is tests/fixtures/v4-emoji-desktop in this standalone project.
Inspect the emoji PNGs; host-font differences remain diagnostic, while existing
canonical Inter/composition references retain zero-tolerance comparisons.
For scaled desktop reference scenes:

```powershell
Push-Location ../meshcore-open
try {
    flutter run -d windows --release -t tool/export_mcoimg_shell_scaled_desktop.dart --dart-define="MCOIMG_SHELL_ROOT=$($PWD.Path)"
    if ($LASTEXITCODE -ne 0) { throw 'Scaled desktop capture failed' }
} finally { Pop-Location }
```

Output: tests/fixtures/v4-scaled-desktop. Keep existing corpus immutability
checks enabled; do not capture replacements from changed production code.
Current build/install commands are maintained in README.ru.md and deployment.md,
not the historical development notes.
