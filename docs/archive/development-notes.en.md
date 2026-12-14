# MCOimg Windows Shell Extension

Planned component versions: Shell Extension **1.0.0**, Decoder Core **1.0.0**.
Supported file-format targets: **MCOimg v3 and v4**. Component and format
versions are independent.

**Development stage: native decoding/rendering, thumbnails and asynchronous
preview providers passed owner verification. The owner also confirmed isolated
registration, deployment and thumbnail tests pass. System-wide registration,
original-value backups, rollback/recovery and BAT/PowerShell deployment are
prepared. Release build/package verification and live Explorer acceptance remain.
Install only the verified Release package.**

The previously installed DLL rejected documents containing emoji. A separate
Windows fallback path for emoji layers is now prepared; existing Inter rendering
is retained. The owner confirmed the Release build, 1590 existing goldens, 18
emoji scenes and successful direct/file-stream/DLL-thumbnail decoding of the
reported file. Updating the installed DLL and live Explorer verification of
that file remain. Exact emoji pixel parity with Flutter is not established;
see [verification and update](docs/deployment.md).

A separate v4 display composition up to 512 pixels is prepared for scaled Shell
thumbnails/previews. Text/vectors are redrawn, raster layers retain nearest
sampling, and exact 1:1 views keep the canonical result. The owner confirmed
all eight focused checks pass. Installed-DLL update and live visual acceptance
remain; existing immutable corpora are unchanged.

The requested implementation is a single C++17/MSVC DLL, `MCOimgShell.dll`,
with isolated stream-based thumbnail and preview handlers. There will be four
COM classes: each handler type has a `.bin` variant (500-byte limit) and a
`.mcoimg` variant (1,048,576-byte limit). Limits include their boundary values.
No CI workflow is included. Both Shell consumers use the same decoder directly.
No WIC codec is registered; WIC bitmap surfaces serve only as the software
Direct2D target for fallback emoji painting.

## Registration verification (isolated)

`install.bat` installs or updates numbered builds (starting at `1.0.0`), offers
a same-user/session Explorer and prevhost restart, then cleans obsolete unlocked
versions. `uninstall.bat` unregisters and removes all numbered versions, including
retries after registration is gone. Hash-named test installations require the
one-off removal command supplied separately.
See [cleanup verification and usage](docs/deployment.md#уборка-старых-версий).

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug --target registration_test thumbnail_provider_test
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug -R "^(registration|deployment|thumbnail_provider)$" --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

These tests never register handlers in the active Shell. They inject registry
read/write failures in memory, then exercise the Windows store only beneath a
fresh private HKCU test subtree, which is removed afterward. No administrator
rights are required. The DLL test checks export presence and rejects an invalid
selector before registry access.

The `deployment` PowerShell test uses injected registration operations and
temporary synthetic files, never regsvr32 or active Shell associations. The
owner confirmed these focused tests pass; the agent did not run them.
See [packaging and deployment](docs/deployment.md)
for the Release package and BAT commands after test acceptance.

The prepared production registration is system-wide (HKLM, 64-bit view), so real
installation will require administrator rights. It supports both extensions or
`mcoimg-only`, keeps original value bytes/types across updates, restores only
still-owned values and protects newer installs from an older DLL's unregister.
It changes handler slots/classes, not double-click defaults, open commands or
file icons. `.bin` refusal does not guarantee fallback to its previous handler;
use `mcoimg-only` when that conflicts with other BIN uses. Keep the recovery
journal; do not remove it manually. Installation commands follow test acceptance.

## Preview DLL verification (no registration)

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug --target preview_provider_test thumbnail_provider_test
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug -R "^(preview_provider|thumbnail_provider)$" --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

The preview test uses a hidden host and the real DLL, without registry changes.
It checks frozen raster/text pixels, centering and nearest scaling, transparency
over host colors, resizing/DPI invalidation, site/keyboard interfaces, file limits,
reuse after Unload and cancellation during a controlled blocked read. A cancelled
worker may finish its already-running operation; Unload never joins it. The DLL
stays pinned until callbacks return, and old results cannot update a replacement
preview. This check also reruns thumbnail activation after the factory changes.
Explorer installation and live focus/host validation follow these tests.

## Thumbnail DLL verification (no registration)

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug --target bitmap_test thumbnail_provider_test
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug -R "^(bitmap|thumbnail_provider)$" --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

Building the test also builds `build/Debug/MCOimgShell.dll` and copies the
readable Inter license beside it. The test loads the DLL directly and exercises
its real COM exports; it never registers a class, changes associations or restarts
Explorer. It checks both file limits, COM/stream lifetime, cached repeat requests,
frozen text/composition pixels and GDI cleanup. The bitmap test covers premultiplied
BGRA, transparency, top-down rows and nearest scaling. These are development
artifacts: preview and transactional installation are still pending.

## Unified loader verification

The next focused check uses the accepted references and embeds the same pinned
Inter and SIL OFL in the Windows test executable. No reference export is needed:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug --target image_decoder_test windows_image_loader_test
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug -R "^(image_decoder|windows_image_loader)$" --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

`DecodeImage` accepts binary v3/v4 only, checks the selected size limit and uses
the native version decoder. The Windows loader reads through the bounded source,
loads font bytes from its caller-supplied module only for v4 text, and translates
failures to HRESULT with an empty image. It uses no installed font or font file
at runtime. The tests compare the embedded resource with its source and all
74 seed documents, including the text seed. The portable check covers 73 seeds
and verifies that text requires a platform renderer. COM thumbnail/preview
handlers remain the next implementation work.

## Text and geometry integration baseline

Before changing native composition, capture the unchanged Dart renderer:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_composition_test.dart --dart-define=MCOIMG_SHELL_V4_COMPOSITION=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'Composition reference capture failed' }
```

This checks semantic wire round trips and freezes 144 scenes in
`tests/fixtures/v4-composition`: text before/after geometry, nested groups,
interleaved transparent raster layers, panel fills, empty text, clipping,
controls, four palettes, two backgrounds and three alignments. It checks hashes
of accepted text references and their Dart/font sources. Existing output is
verified, never overwritten. The owner validates this capture before native
integration; no C++ build is needed for this step.

After the accepted capture, verify native integration without rerunning the
exporters:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug --target v4_text_render_test v4_render_test font_profiles_test font_text_edges_test
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug -R "^(v4_text_render|v4_render|font_profiles|font_text_edges)$" --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
```

Text integration preserves drawing order on one premultiplied surface, including
groups and interleaved raster layers. Shaping/layout precedes output allocation;
unsupported scripts/font fallback and exceeded limits reject the entire document.
The portable `RenderV4` entry still rejects text without a supplied text adapter.

## First checkpoint: preserve the reference

From the **parent Flutter repository**, run:

```powershell
flutter test test/helpers/mcoimg_v3_codec_test.dart test/helpers/mcoimg_v3_decode_reference_test.dart test/helpers/mcoimg_v4_codec_test.dart test/helpers/mcoimg_v4_text_test.dart
flutter test test/tools/export_mcoimg_shell_reference_test.dart --dart-define=MCOIMG_SHELL_EXPORT=true --reporter expanded
```

The exporter uses the existing codecs, not the future native port. It creates
`tests/fixtures/reference/manifest.json`, exact input `.bin` files and expected
straight-RGBA byte files, and pins source SHA-256 digests. It refuses to overwrite
an existing reference directory. Flutter is needed only for development-time
reference capture; the installed DLL must not depend on it.

This checkpoint is required by the parent repository's codec-porting rules.
Native decoder implementation follows owner validation, so expected pixels
cannot silently be regenerated from a changed decoder.

## Native support tests

In a Visual Studio x64 developer PowerShell with CMake available:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
cmake --build mcoimg-windows/build --config Debug
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

These commands build the native decoder/rendering libraries and tests. On
Windows they also build the experimental thumbnail DLL; MSVC uses the static
runtime. No test registers it in the Shell.

Stream ingestion checks size before seeking, reading or allocating a payload.
It accepts both inclusive size limits, assembles short reads including `S_FALSE`,
rejects zero-progress/truncated reads and rechecks size after reading. Failures
return no partial payload. It cannot detect content rewritten in place without
a size change; all resulting bytes still require full decoder validation.

Three v3 roundtrip cases check restored pixels and dimensions rather than demand
one winning compression algorithm. Separate decoder regression coverage uses
unchanged wire examples in `docs/mcoimg-js/tests/v3-js-decoder-fixtures.json`,
verified by `mcoimg_v3_decode_reference_test.dart`. Those expected values are not
generated from the implementation under test.

The captured seed corpus contains 74 fixtures; keep it unchanged after successful
capture. To rerun only seed validation without attempting another export:

```powershell
flutter test test/tools/export_mcoimg_shell_reference_test.dart --plain-name "Shell v4 seed documents encode with local vector palette references"
```

Native bit-reader tests cover cross-byte fields, 32-bit reads, truncated inputs,
35-bit varuints, v3/v4 canonicality differences, compact-integer boundaries,
padding and bit-limited substreams. These are prerequisites for image decoding;
the library renders v3 and parses v4 documents; native v4 rendering remains pending.

## V3 decoder checkpoint

`mcoimg_decoder` is independent of Windows and accepts portable `0x13` BIN files.
The current implementation handles all eight containers: block, compactBlock, boundsBlock,
compactBoundsBlock, regions, compactRegionsStream, solidBackground and solidRects;
raw global/local, both RLE forms, both sparse forms, bi-color mask, row repeat,
LZ pixels, quadtree, legacy/adaptive/direct bitplanes; classic/compact/direct row
delta; all 16 fixed and dynamic palette profiles. Dynamic profiles retain their
canonical index mappings. Global512 accepts bitmap, ordered single-bank and
ordered multi-bank local palettes. Solid colors include the contextual high bits.
All four scan orders and transparent pixels are included where the wire permits.
Other format versions throw `UnsupportedDecode`; malformed fields are rejected.

`v3_decoder_test` compares all RGBA bytes of 39 captured references, rejects every
truncated prefix of those examples, checks trailing data and nonce independence,
and includes literal invalid wires and the 256x256 boundary. It also checks all
adaptive plane modes and zero-bit compact geometry on a 1x1 canvas. The owner
reported the 36-case decoder, row-operation test and four support tests pass; the expanded
decoder test has not yet been run. It requires the captured `tests/fixtures/reference`.
`v3_rows_test` separately uses literal wires for all classic and compact row ops,
cyclic left/right predictors, virtual/explicit bases, residuals and invalid bounds.
No paired encoder creates its inputs or expected scalars. All 16 block algorithm
families now have a native implementation. Regions
support individual/common/hybrid headers, delta geometry, shared local palettes,
and last-region-wins paint order; literal wire cases cover these choices and
invalid headers/geometry. `v3_palette_test` compares all colors in the 16 separate
Dart-validated profile references and checks dynamic direct codecs, transparency,
solid high bits and invalid bank descriptors. With the matrix audit below, native
tests now number ten, including the v4 wire and base-command checkpoints below.
Complete wire-combination coverage and v4 rendering remain pending. Do not register
the library in Shell; providers and the distributable DLL are still unimplemented.

## Capture remaining palette tables before integration

The next checkpoint prepares canonical constants for all 16 profiles, Global512
and every dynamic profile-to-global mapping. The generator accepts literal Dart
tables only, checks wire enum order, cardinalities and dynamic/master equivalence,
and rejects sources differing from the original captured manifest. It never runs
the new native decoder to obtain expected colors.

Run from the parent repository:

```powershell
python -m unittest discover -s mcoimg-windows/tools -p test_generate_palette_tables.py
if ($LASTEXITCODE -ne 0) { throw 'Palette tool tests failed' }
python mcoimg-windows/tools/generate_palette_tables.py --write
if ($LASTEXITCODE -ne 0) { throw 'Palette capture failed' }
flutter test test/tools/mcoimg_shell_palette_reference_test.dart --dart-define=MCOIMG_SHELL_PALETTES=true --reporter expanded
```

This writes `src/decoder/generated/palette_tables.h` and captures 16 separate
immutable rawGlobal examples in `tests/fixtures/palettes`; it never overwrites the
74-case original corpus. Examples enumerate every color of each profile, with
expected RGBA from canonical constants. They use `.mcoimg`: the 512-color example
exceeds the `.bin` Shell size limit. Existing differing palette fixtures are
rejected, not replaced. Rerunning against identical inputs is supported.

The Dart test checks source/file hashes, every pixel/profile mapping and all RGBA
bytes using the unchanged Dart decoder. It is opt-in and does not export files.
The owner reported generation and Dart validation pass. Native builds now require
the generated header, and the palette test requires this corpus. Preserve both
as reviewable source/reference artifacts; do not generate them during installation.
The agent has not run these commands or generated any tables/fixtures.

## V3 combination audit before v4

The seven-test suite, including all 39 seed v3 images and all 16 profile examples,
passed in the owner's environment. To audit combinations without changing the
native implementation, capture the extra matrix from the unchanged Dart decoder:

```powershell
flutter test test/tools/export_mcoimg_shell_v3_matrix_test.dart --dart-define=MCOIMG_SHELL_V3_MATRIX=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V3 matrix reference failed' }
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The opt-in Dart test assembles wire fields independently of either encoder and
checks dimensions, palette, transparency and expected pixel references against
Dart before writing anything. Sources must match the approved seed hashes.
It captures `tests/fixtures/v3-matrix/cases.bin` and `manifest.json`; the former
is a test-record archive, not an MCOimg file. Existing differing output is rejected.
The original seed and palette corpora are untouched. `v3_matrix_test` then compares
native RGBA for every archived case and rejects a truncated copy of each input.

Scope: 2x2 canvases, two colors, all profiles, algorithm families and valid scans,
block/bounds/regions, all compact-region flag combinations, common/hybrid header
overrides, transparency and implicit white. Direct codecs use permitted profiles;
invalid scan/shared-palette combinations are excluded. Solids use earlier tests.
This is not exhaustive: other dimensions, larger local palettes, alternate plane,
predictor/mask bodies and malformed-input branches still need coverage review.
The matrix archive is bounded by the native test reader and never enters the DLL.
The agent has not run capture, builds or tests.

## First v4 checkpoint: preamble and transport

The owner reported all eight earlier native tests pass, including the 47,168-case
v3 matrix. `v4_wire` now parses document mode, profile, canonical dimensions,
background, default stroke and overscan coordinates. Dimensions are shared with
v3 through `canvas_size`; existing v3 comparisons remain regression coverage.
The new native test checks preambles of all 35 frozen v4 seeds, not their figures
or RGBA. Reserved modes are rejected. The command parser and renderer are pending.

Transport parsing is separate: the future command parser must first consume END
and checked byte padding, then pass only the remaining bytes to `ReadV4Transport`.
The helper does not guess the tail offset or accept a header as a complete file.
It reads canonical lengths, strict UTF-8 and little-endian uint32 timestamps,
discards an initial UTF-8 BOM as Dart does, and rejects unknown flags/trailing data.

```powershell
flutter test test/helpers/mcoimg_v4_shell_transport_test.dart
if ($LASTEXITCODE -ne 0) { throw 'V4 transport baseline failed' }
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

This adds a ninth native test. No fixture regeneration is needed. The focused
Dart test checks the same literal tail edge cases against the unchanged codec,
including malformed UTF-8 and BOM-only/embedded-NUL targets. Neither test nor
build has been run by the agent. There is still no v4 rasterizer or Shell DLL.

## Base v4 document commands

The owner reported the nine-test wire checkpoint passes. `ParseV4Document` now
supports base vector style commands, dots, lines, three-point/axis-aligned areas,
absolute/delta paths, waves and long/short repeat-last commands. It reconstructs
profile-reference styles and paint-order figures, consumes END/zero byte padding,
then parses the exact transport tail. It does not render pixels.
Unknown commands fail explicitly as unsupported;
they are never skipped to return a partial image.

Safety budgets default to 262,144 commands, 65,536 figures and 262,144 total points.
Callers may lower but not raise these limits. Paths and repeated-path copies are
checked before allocation/expansion. Coordinates, area controls, required dot
stroke and wave/style widths are validated. These resource caps are intentional
limits; this does not assert acceptance of every syntactically valid huge stream.

Capture the separate structure corpus and run all native tests:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_commands_test.dart --dart-define=MCOIMG_SHELL_V4_COMMANDS=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 command reference failed' }
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The opt-in capture uses independent literal-field programs for every profile,
checks original seed source hashes and records normalized Dart document snapshots
in `tests/fixtures/v4-commands`. It preserves all earlier corpora and rejects
differing existing output. Native `v4_document_test` compares figure kinds,
control points, style/colors, repeats, canonical length, nonce and transport,
and checks reduced budgets/malformed inputs. This is the tenth test.
Structure parity is not RGBA parity. Native rendering remains pending.
The agent has not run capture, builds or tests.

The owner reported all ten native tests and the extended Dart baseline pass.
`v4_extended` now parses commands 0–12: delta/axis lines, delta areas/waves,
orthogonal/bounds paths, depth ellipses, history repeats, dot runs, style masks
and color repeat runs. Expanded figures enter history in paint order; the final
color-run style is inherited by later commands. All expansion counts and total
copied points are checked before allocations. The eleventh native test compares
the frozen 1360-case corpus and checks malformed geometry, counts, history,
styles, cumulative translations and exact/reduced resource budgets.

Run the native checks; the accepted Dart corpus does not need regenerating:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

This prepares `tests/fixtures/v4-extended`: 85 field programs across 16 profiles
(1360 structural cases), with handwritten geometry/style assertions independent
of decoding. It covers all delta widths, orthogonal/bounds paths, history
distances 2–8, dot runs, style masks, color-run expansion and inherited final
style. It checks canonical source hashes and refuses differing existing output.
Earlier corpora remain unchanged. Groups/raster/text and rendering are excluded.
The baseline exporter remains available with `MCOIMG_SHELL_V4_EXTENDED=true`;
do not overwrite the accepted corpus. Builds and tests have not been run by the agent.

The owner reported all eleven native tests and the Dart group baseline pass.
Groups are now explicit tree nodes with local style/history, declared immediate
child counts after expansion, recursive translation and the reference's
conditional style propagation. Native `v4_groups` compares the accepted 192-case
corpus; no reference regeneration is needed:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The separate immutable `tests/fixtures/v4-groups` corpus has 192 structural
examples. Handwritten expectations
cover nested local styles/history, expanded child counts, recursive translation
and conditional style propagation when repeating a group. The snapshot adds
`G:fill:stroke:width:childCount` and `E` around child records; groups remain explicit
rather than flattened. Existing corpus files/exporters are unchanged.
The twelfth native test also checks premature END, history isolation, expanded
child overrun, huge counts, exact/reduced tree budgets and depth 32 versus 33.
Figure budgets count all containers and descendants; point budgets include all
copied leaf geometry. Nested commands share the document command counter.
`group_depth` defaults to 32 and may be lowered (0 disables groups), not raised;
this is an intentional resource limit rather than a wire-format restriction.
No build/test/capture was run by the agent. Pixel rendering remains pending.

The owner reported all twelve native tests and the Dart raster baseline pass.
Mixed/raster parsing is now implemented. Run the native suite, including the
thirteenth test `v4_raster`; reference regeneration is not needed:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

This compares malformed mixed/layer cases and the accepted 400 structural examples in
`tests/fixtures/v4-raster`. It covers all profiles/colors and every v3 header high
nibble (scan, transparency, implicit white), layer origins at overscan boundaries,
paint order and vector-only repeat history across layers. Raster extents may
exceed the canvas; the origin must remain in the allowed coordinate range.
Mixed documents require a layer; vector documents and groups forbid layers.
The immutable archive adds `R:x:y:width:height:transparentRef:pixels` records with
profile references, retaining transparent pixel identities rather than inferring
them from RGBA. Handwritten assertions and the unchanged v3/v4 Dart codecs verify
the inputs. All-color layers reuse hash-checked frozen palette fixtures.
Existing corpora/exporters are unchanged. `DecodeV3Pixels` exposes profile IDs
and transparency from the existing v3 decode path; `DecodeV3` retains the RGBA
interface and is checked by all earlier frozen v3 comparisons. Layers are stored
in paint order; repeat history stores stable indices to vectors/groups only.
`raster_pixels` caps aggregate decoded layer pixels at 1,048,576, optionally
lowered to zero. Each raster origin consumes one point and each layer one figure.
V3 dimensions are checked against the remaining pixel budget before decoded
plane allocation. Tests cover exact/exceeded aggregate caps, nested/vector
layers, missing repeat history, malformed lengths, padding and input truncation.
No build/test/capture was run by the agent. Rendering remains ahead.

The owner reported all thirteen native tests pass. Before implementing text,
capture the separate v4/MCOtxt baseline:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_text_test.dart --dart-define=MCOIMG_SHELL_V4_TEXT=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 text reference failed' }
```

This checks damage versus unsupported streams and prepares 464 structural cases
in `tests/fixtures/v4-text` (29 programs, 16 profiles, canvas 20x10). It covers
all text masks, sticky alignment/font size versus per-figure width, local group
state, repeats that leave text state unchanged, and mixed-layer history.
Seven explicit language-pair samples use the unchanged MCOtxt encoder; the
manifest records whether each selected compressed or RAW_UTF8. Literal RAW_UTF8
samples also cover Unicode, combining marks, BOM, NUL/CRLF, empty text and
escaped model generations 7/262 (valid without tables in RAW_UTF8 mode).
Snapshots add `X:fill:stroke:strokeWidth:x:y:areaWidth:fontSize:align:utf8Hex`.
Null area width is `-1`, alignment follows left/center/right indices. Source
hashes include every MCOtxt Dart model/helper and are pinned to the original seed.
Earlier corpora/exporters are unchanged. The owner validated this baseline
before the text port. Complete MCOtxt token/error branch coverage
and glyph rendering remain separate work; structural equality is not pixel
equality. The agent has not run capture or tests.

The standalone native `DecodeMCOtxt` now supports generation-0 models, prediction,
primary/extension/punctuation tokens, SHIFT/case mode, language controls and
strict UTF-8/RAW_UTF8. It returns UTF-8 with a decoded-byte cap of 1 MiB, optionally
lowered. Foreign codec versions/model generations remain distinct from damaged
streams; RAW_UTF8 accepts model generations without tables.

First export the canonical static C++ tables, then run all native tests:

```powershell
flutter test test/tools/export_mcoimg_shell_mcotxt_tables_test.dart --dart-define=MCOIMG_SHELL_MCT_TABLES=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'MCOtxt table export failed' }
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The exporter writes `src/decoder/generated/mcotxt_tables.h` from unchanged Dart
models after checking seed hashes. Differing existing tables are not overwritten.
No runtime Dart or model generator is used by C++. Native test fourteen, `mcotxt`,
compares 272 single-text strings extracted from the accepted 464-case v4 archive,
plus literal malformed/unsupported/byte-budget cases. It does not invoke the
native v4 TEXT parser. Full token/error coverage and glyph rendering remain
pending. The agent has not run export,
builds or tests. Existing image corpus files/exporters are unchanged.

The owner reported all fourteen native tests pass. TEXT is now integrated into
v4 parsing with explicit width, inherited alignment/font size, local group state
and normal repeat history. Native test fifteen, `v4_text`, compares all 464 frozen
structures and tests malformed/unsupported fields, empty text, byte-based limits,
group copies, color runs and the exact/exceeded 1 MiB aggregate text boundary.
`text_bytes` defaults to 1048576 and may only be lowered. Every stored text copy,
including descendants of copied groups, counts toward this budget; strings are
checked before repeat allocation. Glyph rendering is not implemented.

The accepted tables and corpora need no regeneration:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The agent has not run this build or tests.

The owner reported all fifteen native tests and the pixel baseline pass.
`RenderV4` now renders backgrounds and root raster layers into straight RGBA.
It clips layers to the canvas, preserves paint order and skips transparent refs
without erasing earlier content. Canonical palette colors are opaque. Complete
preflight checks dimensions, palette/raster references, placement and resource
caps before allocating output. Dots and supported groups are now included;
other vector/text content explicitly rejects the whole document.

Run all native tests; pixel reference regeneration is not needed:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

The accepted exporter first rechecks the 34 original non-text v4 seed images,
then prepares `tests/fixtures/v4-render`: 2368 straight-RGBA cases at native canvas size, no
AA/grid/selection, with hidden RGB zeroed for transparent pixels. Of these,
2224 reuse the accepted base/extended/group/raster wire corpora; 144 independently
check transparent/solid backgrounds, skipped transparent pixels, layer ordering
and clipping at negative/positive origins across all profiles. Source hashes and
input corpus hashes are checked. Existing outputs are immutable; no older corpus
is overwritten. Glyph rendering is excluded. Capture performs sequential image readbacks and
may take longer than the structure-only exporters; the opt-in test has a ten-minute
timeout. Native test sixteen, `v4_render`, now compares 2064 supported background/
raster/dot/line/rectangle/group cases (including all 144 compositor cases), checks nearest scaling
and explicitly rejects the remaining 304 cases. It also checks malformed
dimensions/references, transparent RGB and a 256x256 background. The native
renderer is a separate portable library; remaining vector/glyph rendering and the DLL
remain ahead. The agent has not run this build or tests.

The owner reported all sixteen native tests pass. Before implementing dots/lines,
capture exact aliased coverage for every allowed stroke width:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_strokes_test.dart --dart-define=MCOIMG_SHELL_V4_STROKES=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 stroke reference failed' }
```

The immutable `tests/fixtures/v4-strokes` corpus contains 3840 mono cases on a
256x256 canvas: widths 1–256, four dot anchors (center, origin and both overscan
corners), horizontal/vertical/diagonal/half-slope lines in both directions and
zero-length lines. Dart pixel coverage is recorded as one solid black interval
per row, after asserting binary alpha, black color and no holes. This preserves
the normalized RGBA mask in roughly 4 MiB instead of almost 1 GiB of raw RGBA.
It freezes actual circle/square-cap boundary rounding rather than assuming a
shared geometric pixel-center rule. Other slopes/coordinates, paths/joins,
curves and glyphs remain outside this matrix. The owner validated this capture.
Accepted corpora/exporters remain unchanged. Do not regenerate this baseline
for the native implementation.

The owner validated all seventeen tests after quadratic extrema preprocessing
was added: all 1024 dot masks match exactly. The discarded translated-kernel
approach is not pixel-compatible. Do not regenerate the accepted corpus.
The exporter retains its rejection guard as a diagnostic; do not run it for builds.
The native candidate now subdivides circle conics, clips monotonic quadratics
and scans fixed-point edges in device coordinates (`v4_dot_scan.cpp`). The old
header is unused and is no longer a CMake prerequisite. Floating-point contraction
is disabled for this library. Adapted Skia routines and redistribution notices
are documented in `third_party/skia/`. Y extrema preprocessing and X extrema
preprocessing before clipping preserve the validated dot masks.

The owner validated horizontal, vertical and zero-length square-cap lines in
all seventeen native tests. Their axis-aligned rectangle coverage uses exact
half-pixel rounding and clips before paint-work accounting. A valid line without
a stroke color is invisible and consumes no paint visits.
The next candidate adds oblique lines using a positive-width square-cap contour,
float normalization, geometric edge clipping and fixed-point scan conversion.
Axis lines keep their validated path. The owner confirmed all seventeen native
tests pass, including all 3840 exact stroke masks and 1584 broader RGBA cases.

Run the unchanged frozen comparison against native rendering:

```powershell
cmake -S mcoimg-windows -B mcoimg-windows/build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
cmake --build mcoimg-windows/build --config Debug
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --test-dir mcoimg-windows/build -C Debug --output-on-failure
```

There are nineteen native tests. `v4_strokes` compares all 1024 frozen dot
masks and all 2816 line masks with zero tolerance, including 1536 oblique cases.
On mismatch it reports total failing masks/pixels and the first sixteen cases.
Supported groups
preserve paint order; preflight caps total paint visits at 16777216 before output
allocation. No Dart/Flutter runtime is needed by native rendering. Other vector
primitives, glyphs and Shell integration remain ahead. The agent has not
run the build or tests.

The owner validated the independent rectangle baseline; its capture command is
retained for reproducibility, not needed for the native build:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_rectangles_test.dart --dart-define=MCOIMG_SHELL_V4_RECTANGLES=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 rectangle reference failed' }
```

This opt-in capture prepares 1516 immutable cases in `tests/fixtures/v4-rectangles`:
twelve geometries (axis/reversed/diamond/skew/thin/overscan/derived-corner/collinear),
four fill/stroke states, every width 1–256 for axis/diamond strokes, nine selected
widths elsewhere, transparent/white/black backgrounds. Literal wire fields are
decoded by unchanged pinned Dart sources; no native output supplies expected
values. Assertions independently check geometry/style, invisible figures and
axis fill/stroke ordering. Binary-alpha white/black/transparent pixels are
stored as lossless row runs, including holes. Existing data cannot be overwritten.
The owner confirmed this capture passes. Existing corpora/exporters are unchanged.

The owner validated the rectangle fill/axis-stroke subset in all eighteen tests.
Native rendering now includes non-axis closed miter strokes, including collinear input.
It constructs directed outer/inner contours, keeps the stroker's inner pivot
detours, uses the default miter limit 4 and fills by nonzero winding after edge
clipping. The accepted axis path is retained. Fill paints first, then stroke;
collinear fill and absent colors are no-ops.
`v4_rectangles`, test eighteen, now compares all 1516 masks with zero tolerance.
RGBA regression also checks literal axis/rotated holes, reverse winding, exact
paint budgets and malformed manual models. The owner confirmed all eighteen
native tests pass, including all 1516 rectangle masks and 1680 broader RGBA cases;
no reference regeneration is needed. The agent has not run build or tests.

The owner validated the independent path baseline; capture is retained for
reproducibility and is not required again for the native build:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_paths_test.dart --dart-define=MCOIMG_SHELL_V4_PATHS=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 path reference failed' }
```

This opt-in capture prepares 3072 immutable cases in `tests/fixtures/v4-paths`.
It covers open/closed paths, miter/bevel joins, implicit fill closure, winding
holes, self-crossings, duplicate/coincident vertices, retraces, overscan and
two-point/65-point paths. Elbow/acute strokes use every width 1–256; other
geometry uses nine selected widths and four fill/stroke states with transparent/
white/black backgrounds. Literal wire fields are decoded by unchanged pinned
Dart sources; no native output supplies expected pixels. Independent assertions
check invisible/degenerate fills, fill-before-stroke and nonzero winding holes.
Lossless row runs retain all colors and holes. The owner confirmed capture passes.
Existing corpora/exporters remain unchanged.

The owner validated the path-fill subset in all nineteen native tests. Fill
closes open contours implicitly and preserves concavity, self-crossings, holes,
retraces and duplicate vertices with nonzero winding. Native rendering also includes
open square-cap and closed miter strokes, with default miter limit 4 and bevel
fallback. Adjacent duplicates are skipped; all-coincident paths retain a square
cap even when marked closed. Fill paints first, then stroke; absent colors are
no-ops. The accepted rectangle stroker remains on its original entry point.
`v4_paths`, test nineteen, now compares all 3072 masks with zero tolerance.
Path input and expanded stroke contours are capped at 262144 points; winding
allocation is separately capped at 1048576 intersections, with checks before
append. Open inner contours transfer into the outer contour within the expanded
point budget. Rectangle callers retain their smaller scanner defaults. Manual
tests cover closure, degenerate fills, literal square caps, reversal, coincident
vertices, geometry validation and exact paint/point/intersection limits.
The owner confirmed all nineteen tests pass, including all 3072 path masks and
2064 broader RGBA cases. No reference regeneration is needed. The agent has not
run the build or tests.

Before the native ellipse/wave port, capture both independent curve baselines:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_curves_test.dart --dart-define=MCOIMG_SHELL_V4_CURVES=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 curve references failed' }
```

One opt-in test prepares 1516 ellipse masks in `tests/fixtures/v4-ellipses` and
3552 quadratic wave masks in `tests/fixtures/v4-waves`. Ellipses cover circles,
shifted/reversed/rotated/slanted axes, thin-axis line fallback and overscan;
circle/axis strokes use every width 1–256. Waves cover six endpoint geometries,
signed depths 1/7/64/256, open/closed stroke, nine widths and coincident endpoints.
Four fill/stroke states combine with transparent/white/black backgrounds.
Literal wire fields and unchanged source-pinned Dart pixels supply expectations.
Independent assertions check geometry/style, invisible/degenerate curves,
signed wave fill direction and fill/stroke ordering. Lossless row runs retain
holes and color order. Both captures and existing-output comparisons must pass
before staging; newly published directories roll back on rename failure.
The owner validated both captures. Keep these corpora and exporters unchanged.
Wave fills and no-paint/coincident waves passed owner validation.
The twentieth native test, `v4_waves`, reads all 3552 records. Its initial 2072
fill/no-paint/coincident masks passed exact comparison before the stroke port.
Wave paint visits are checked before output allocation, including an exact
8074/8073 boundary from a frozen filled-wave mask. All twenty tests passed.

Ellipse fills also passed owner validation, including rotation, reversed
axes and overscan. Ellipses with semi-minor axis below 0.5 use the existing
square-cap line renderer; their fill is empty. The twenty-first test,
`v4_ellipses`, reads all 1516 frozen records, compares 308 supported masks
exactly and rejects 1208 deferred curved-stroke cases. Manual cases include group drawing,
no-paint validation and the 12835/12834 paint-work boundary from a frozen
circle fill. All twenty-one tests passed before the next checkpoint below.

Open-wave strokes passed owner validation with adaptive quadratic offset
fitting, nonzero-winding scan conversion and square caps. The wave comparison
now covers 2812 exact masks and rejects 740 deferred closed-wave strokes.
That checkpoint compared 2144 broader RGBA cases in all 21 tests. Point/intersection
budgets apply before append, recursion is bounded, and fill/stroke visits are
counted separately before image allocation.

Closed-wave strokes passed owner validation: the implicit closing chord,
miter/bevel joins at limit 4, and two contours resolved together by nonzero
winding. It compares all 3552 wave masks and 2224 broader RGBA cases, retaining
the existing 21 tests. Checks
include opposite/same-direction contour overlap, shared point/event budgets,
interior holes and frozen stroke/fill work boundaries.

Ellipse strokes passed owner validation using rational conic evaluation,
adaptive offset fitting in local coordinates and subsequent canvas rotation.
The scanner resolves both contours together, including reversed inner contours
at very large widths. All 1516 ellipse masks and all 2368 broader RGBA cases
are now compared exactly in the existing 21 tests. Text glyphs remain deferred.
Tests retain fill/no-paint/fallback behavior, fill-before-stroke color order,
circle work boundaries 404/403 and 13239/13238, frozen wide-stroke center behavior
and bounded point/event allocation. All 21 native tests passed.

Before native glyph rendering, capture the independent text baseline:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_glyphs_test.dart --dart-define=MCOIMG_SHELL_V4_GLYPHS=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'V4 glyph references failed' }
```

This opt-in test prepares `tests/fixtures/v4-glyphs`: 947 literal-wire cases,
including font sizes 1–256, alignment/wrapping, Latin/Cyrillic/accents/combining
marks/ligatures, whitespace, fill/stroke/background, clipping and all profiles.
The 15 system-font fallback diagnostics are explicitly named; their pixels are
host-dependent, not a normative cross-platform font contract. The bundled Inter,
Dart sources and exporter are hashed. Exact RGBA row runs preserve fractional
glyph alpha; `layout.json` also freezes line metrics. Existing output must match
or the test refuses it; new output publishes only after all checks, through a
staging-directory rename. A failed stage is retained for inspection. Ten-minute
timeout. The owner validated this capture; preserve it unchanged.

The next native checkpoint adds `mcoimg_windows_font` on Windows. It loads
the application font from immutable memory through an isolated DirectWrite
factory/custom loader, without installing fonts or searching by system family
name. Font bytes are bounded at 4 MiB (lowerable); stream fragment reads reject
overflow, out-of-range and null outputs. COM lifetime cleanup unregisters the
factory-local loader after releasing its face/file.

The twenty-second Windows test, `memory_font`, pins the accepted Inter SHA-256
and size, checks design metrics and five independently inspected cmap/hmtx
glyph/advance records, malformed font rejection and repeated creation/destruction.
The test reads the parent repository font; runtime loading uses owned memory.
`RenderV4` still rejects text, and this test does not claim glyph pixel/layout
parity. The 947 glyph fixtures and all accepted exporters remain unchanged.
The owner confirmed all 22 native tests pass.
When font bytes are embedded in a future DLL, include `assets/fonts/Inter-OFL.txt`
in its distribution. No font or license file was copied/generated at this step.

The next checkpoint adds printable-ASCII, single-script shaping with explicit
OpenType kerning/ligatures, plus bounded grayscale glyph masks through
DirectWrite2. The twenty-third Windows test, `font_primitives`, compares 46
single-line widths from the frozen Dart layout (raw hmtx summation differs),
and checks empty/unsupported runs, resource limits, fractional coverage, empty
space glyphs and integer translation invariance. Masks are raw coverage, with
no color/gamma policy yet. Wrapping, strut placement, script itemization, fallback
and RGBA composition remain unfinished; `RenderV4` still rejects text. Passing
this primitive test does not establish the 947-case pixel/layout match. The owner
confirmed all 23 tests pass. Strut regression cases now check the independently
frozen size-1 and size-16 baselines and invalid sizes.

After the configure/build/CTest commands above, run the new diagnostic:

```powershell
.\mcoimg-windows\build\Debug\font_pixel_audit.exe
if ($LASTEXITCODE -ne 0) { throw 'Font audit could not produce its report' }
```

Share its output to guide the next rendering step. It reads the unchanged glyph
corpus, compares native strut placement with frozen layout, and ranks 160
combinations of grid fitting, rendering mode, position rounding, coverage and alpha
composition on 46 single-line examples. It renders from native baselines, never
from expected positions. It writes no files and does not select a production
backend. Exit success means a report was produced, not conformance; this tool is
deliberately outside CTest. Wrapping, other scripts and fallback remain pending.
Do not regenerate the accepted references. The agent has not run this checkpoint.
Reported baselines use rounded line height minus descent; drawing uses the
separately rounded internal ascent-based baseline before the canvas origin,
following SkParagraph's distinct metric and text-blob paths.
The owner confirmed native strut metrics/heights match all 46 records. The
initial 32 raw-coverage candidates matched no complete case. The expanded
diagnostic therefore separates missing/extra coverage from alpha-only changes,
reports absolute alpha error and selected bounding boxes/first differences,
and checks five source-defined coverage policies: raw, contrast-only, sRGB,
sRGB with contrast and Skia's fixed-gamma build policy. Policies apply per glyph
before overlap composition. The report includes the best candidate per policy;
none is selected automatically or fitted to individual expected pixels. Current
Skia source defaults were diagnostic hypotheses. The owner confirmed exactly
46/46 full-case matches with grid fitting enabled, symmetric natural mode,
quarter-X/integer-Y positions, sRGB contrast coverage and rounded /255 blending.
This establishes that subset on the owner's reference environment, not all text.

`RenderBlackLatinLine` now fixes that policy in a separate Windows helper. It
renders one fitting printable-ASCII line, left aligned, opaque black on transparent;
text requiring wrapping or another script explicitly rejects. It accepts lowered
canvas/glyph-work limits (65536 and 4194304 pixels), clips to the canvas, and
never reads fixtures or selects a mode at runtime. The `font_line` CTest checks
all RGBA bytes of the 46 unchanged cases, frozen layout metrics, translation,
negative-origin clipping, empty text and rejection/budget invariants. The corpus
reader is shared with the diagnostic, not the rendering implementation.
Reconfigure/build/run CTest using the commands above: there are now 24 Windows
tests. This new checkpoint has not been run by the agent. `RenderV4` still rejects
text until wrapping, scripts, colors and the remaining frozen cases are handled.

The owner confirmed the 24-test checkpoint passes. `ShapeLtr` and
`RenderBlackLtrLine` now prepare Latin/Cyrillic single-line text, including
diacritics, inherited combining marks and mixed runs. DirectWrite script ranges
are shaped separately with one global glyph budget and globally rebased clusters.
The existing ASCII-only entry retains its input restrictions. Controls, RTL
scripts, supplementary text and font fallback explicitly reject; wrapping and
colors remain unfinished. The new Windows `font_ltr` test compares 28 existing
RGBA/layout records: seven Latin/Russian/Ukrainian/Belarusian, combining-mark
and ligature strings at sizes 3, 8, 16 and 31, plus cluster/budget/rejection cases.
Expected pixels and layouts were not regenerated. Reconfigure/build/run CTest
above: there are now 25 tests. The agent has not run this checkpoint.

The owner confirmed the 25-test checkpoint passes. `TextLineLayout` now provides
an optional width (1..canvas width) and left/center/right alignment. A fitting
line is shifted before glyph position quantization; explicit width is independent
of the origin and output is clipped to the canvas. Default width still follows
the format's origin-dependent rule. Wrapping and aligned trailing whitespace
explicitly reject until paragraph layout is implemented.

Windows CTest 26, `font_layout`, uses the same bounded reference driver with an
explicit 258-case selection: 186 fitting Latin/Cyrillic width/alignment records,
48 empty-text records, and 24 overscan/clipping records. It compares all RGBA
bytes, widths, baselines and alignment with unchanged frozen data, and checks
invalid widths/alignment and unsupported wrapping. The existing 28-case LTR
selection remains a separate test. Reconfigure/build/run CTest above: there are
now 26 tests. The agent has not run this checkpoint; `RenderV4` still rejects text.

The owner confirmed all 26 tests pass. `RenderBlackLtrParagraph` now prepares
explicit LF-separated lines, retaining internal and trailing blank lines. It
returns paragraph height and per-line widths, alignment and baselines alongside
RGBA, and shares the existing glyph painter with single-line rendering. Canvas
allocation happens once; glyph count and mask-work budgets cover the whole
paragraph. Text is limited to 4096 UTF-16 units, at most 64 lines, and the existing
4096-coordinate glyph-analysis bound (budgets may be lowered). Empty input retains
one strut of height with no line metrics or painted glyphs. Soft wrapping, CR/control
normalization and aligned trailing whitespace still explicitly reject.

Windows CTest 27, `font_paragraph`, compares 36 unchanged multiline records
(`A\nB\n\nC`, four sizes, three alignments, three widths), including lines clipped
below the canvas. It checks every RGBA byte and line metric, plus empty/trailing
blank lines, shared resource boundaries and unsupported inputs. Reconfigure/build/
run CTest above: there are now 27 tests. The agent has not run this checkpoint;
full-document text integration is still pending.

The owner confirmed all 27 tests pass. `RenderBlackWordParagraph` adds automatic
wrapping between ASCII letter/digit words separated by one space, while retaining
explicit LF breaks. It shapes each hard-break span once and slices its glyphs
without reshaping words. A soft break drops the separating space from painting
and line width. Source-motivated boundary rounding is isolated in `font_words.cpp`.
The earlier hard-break and single-line entries retain their restrictions.

This checkpoint explicitly rejects overlong words (cluster breaking is next),
non-ASCII words, punctuation and leading/trailing/repeated spaces. Windows CTest
28 (`font_words`) compares 30 unchanged sample-7 records at fitting word widths,
including center/right alignment and multiline RGBA/layout. Additional checks
cover shared budgets, hard/soft break equivalence and unsupported inputs.
Reconfigure/build/run CTest above: there are now 28 tests. The agent has not run
this checkpoint; no frozen data or full-document text behavior was changed.

The owner confirmed all 28 tests pass. `RenderBlackClusterParagraph` prepares
overlong-word splitting at original shaping-cluster boundaries, extending wrapping
to Latin/Cyrillic letters and combining marks. Ligatures/combining clusters remain
indivisible, original glyph placements are retained, and normal words still move
as a unit. The former ASCII word entry keeps rejecting overlong words. A single
cluster wider than the line, punctuation and nonstandard spaces still reject.

Windows CTest 29 (`font_clusters`) compares 539 unchanged RGBA/layout records:
dense font sizes 1..251 and layout samples 0..7 at all four sizes, all alignments,
and default/37/240 widths. It also checks combining-cluster/ligature atomicity,
line budgets and preserved restrictions. Reconfigure/build/run CTest above:
there are now 29 tests. The agent has not run this checkpoint; references and
full-document text integration remain unchanged.

Owner diagnostics identified `layout-6-f16-a0-w37` as a row-count mismatch:
the native planner borrowed preceding row space for the start of `office`.
The prepared correction starts splitting an overlong word on a fresh row and
adds a synthetic regression where two prefix clusters would fit the old row.
The unchanged 539-case test still verifies the rule across the full selection;
owner execution is pending. Rebuild `font_clusters_test` and run CTest with
`-R "^font_clusters$" --output-on-failure` for this focused check.

The owner confirmed the corrected cluster-wrap test passes. The next checkpoint
keeps oversized clusters indivisible and preserves natural advance, even beyond
the configured text width. Such a cluster terminates the current same-word
fragment. If it is the first cluster of a new word, a pending row and its separator
are retained. Painting clips at the output canvas, not the paragraph width; no
glyph is squeezed or discarded. Previous word-start behavior remains for ordinary
clusters, and shared resource budgets are unchanged.

Windows CTest 30 (`font_overflow`) compares 640 unchanged RGBA/layout records:
all 256 dense font sizes and samples 0..7 at all four sizes, all alignments and
default/1/37/240 widths. Synthetic cases check oversized combining/ligature
atomicity, pending-row separators, exact glyph preservation and line budgets.
The earlier 539-case selection remains a separate regression test. Reconfigure/
build/run CTest above: there are now 30 tests. The agent has not run this checkpoint.

The owner confirmed all 30 tests pass. Advanced cluster paragraphs now accept
leading, repeated and trailing ASCII spaces. Leading spaces keep their advances;
trailing spaces and separators at soft breaks are trimmed. When initial spaces
fill a row before the first word, that zero-width blank row is preserved. A
whitespace-only paragraph has one strut row with no visible glyphs. All spaces
still count toward the shaping budget. Strict ASCII-word and single-line entries
keep their existing restrictions; nonbreaking spaces and control normalization
remain unsupported in advanced wrapping.

Windows CTest 31 (`font_spaces`) retains the 640-case corpus selection and adds
all 48 unchanged sample-9 width/alignment records. It compares all RGBA and line
metrics, including leading blank rows. Synthetic cases check trailing-space
alignment, whitespace-only painting, shaping budgets, trimming and line limits.
Reconfigure/build/run CTest above: there are now 31 tests. The agent has not run
this checkpoint or regenerated any references.

See [architecture and remaining work](docs/architecture.md) and
[Russian instructions](README.ru.md). No build, test, reference export,
registration, installation or registry edit has been performed by the agent.
