# Changelog

## 1.0.0 — unreleased, work in progress

- Extracted the standalone project from the application repository. Included the
  embedded font/license and preserved all generated headers and frozen fixtures.
  Archived the old build directory; fresh CMake builds use only local inputs.
  Application reference exporters remain in the application checkout with
  updated sibling-project output paths. Relocation build/tests await the owner.

- Fixed shell refresh error propagation for interactive PowerShell Continue
  callers: failed .NET calls cannot print success and still dispose the session.
  Expanded duplicate-token launch access, added a hidden read-only launch
  preflight before stopping hosts and desktop-window confirmation after restart.
  Added ambient-Continue regressions. Owner tests/live verification pending.

- Uninstall now unregisters, offers shell refresh and removes all numbered
  versions, including cleanup retries with an empty journal. Any retained
  version fails uninstall with a report. Removed the standalone cleanup.bat
  and hash-directory compatibility. Added all-version uninstall regressions.

- Unified install/update/cleanup in install.bat. Build directories now use the
  DLL version, initially 1.0.0; CMake generates matching resource metadata.
  SHA-256 remains in version.json; conflicting DLLs with the same version are
  rejected. Install/uninstall support numbered manifests only; the deployment
  guide requires separate removal of hash-named test installations.
  After explicit consent, restart same-user/session Explorer and prevhost using
  a prepared normal-user shell token; restore Explorer even after stop errors.
  Added isolated workflow/version/session regressions. Owner execution pending.

- Prepared a manual cleanup.bat action for obsolete SHA-256 version directories.
  It serializes against installer/native registration, protects active/bootstrap/
  referenced DLLs, validates paths/hash/PE, excludes reparse/unknown content and
  retains locked/read-only files with notices. Deletion is non-recursive and
  never forces process termination or changes ACLs. Added isolated synthetic
  cleanup tests and package inclusion. Owner tests/execution remain pending.

- The owner confirmed the corrected display_render test passes, completing all
  eight focused checks for the 512-pixel display path. Installed-DLL update and
  visual verification in Explorer remain pending.

- Owner passed seven focused scaling/bitmap/COM/loader/canonical/emoji tests.
  Corrected display_render to use the exact output dimensions already supplied
  by its frozen records, matching the Shell path instead of fitting twice.
  Production rendering and reference files are unchanged; focused rerun pending.

- Owner captured the 21-case scaled desktop reference. Prepared a separate
  bounded 512-pixel v4 display composer with real glyph/vector drawing, nearest
  raster cells, ordered groups/layers and cached Shell integration. Canonical
  decode and exact 1:1 views remain unchanged. Added direct and COM detail tests,
  strict raster/reference comparisons and a two-stage fit rounding regression.
  Non-raster scaled pixel comparisons are diagnostic, not exact conformance.
  Build/tests and live Explorer verification await owner execution.

- Prepared a separate desktop reference capture for display composition at a
  512-pixel maximum side, preserving nearest-neighbor raster layers and final
  reductions. Covers tiny text, emoji, geometry, raster, interleaving and groups
  in 21 output records. Native display scaling remains unchanged; owner capture
  is pending. Existing immutable corpora are untouched.

- Owner verification passed for the corrected emoji test (18 scenes), with the
  1590-document Inter corpus preserved. The reported emoji document now renders
  through the direct decoder, real file stream and DLL thumbnail factory, all
  with successful HRESULTs. Installed-DLL update and live preview remain pending.

- Owner Release build and the 1590-document Inter corpus passed. The emoji test
  reached its final drawing-order assertion; corrected its rectangle fixture to
  use first/opposite/adjacent corner order and added a coverage precondition.
  Rendering code and frozen references are unchanged; focused rerun is pending.

- The desktop reference contains actual color emoji. Prepared a separate
  emoji-layer path using a private Inter collection, Windows font fallback and
  software Direct2D/WIC color-glyph painting. Existing Inter shaping/rasterization
  remains unchanged. Added 18-scene functional/resource regressions and diagnostic
  pixel comparisons; exact emoji pixel parity is not claimed. Owner build,
  tests and reinstallation are pending. Existing corpora were not regenerated.

- The owner passed the emoji test capture, but PNG inspection found missing-font
  placeholders under flutter_tester's --use-test-fonts mode. Added a separate
  ordinary Windows Flutter capture with a color-emoji guard, preserving the
  diagnostic corpus. Native rendering is unchanged; desktop capture awaits owner.

- Owner diagnostics on a small three-layer v4 file identified the existing
  emoji/system-font fallback rejection in native LTR shaping. Added a separate
  immutable Dart capture for 18 synthetic emoji/link/Inter scenes with PNGs for
  visual verification, and scalar/glyph diagnostics in image_probe. Native emoji
  rendering remains unimplemented; no existing baselines or codecs changed.

- Added a read-only image_probe diagnostic for individual files: raw parsing/
  rendering, embedded font acquisition, file-stream loading and direct thumbnail
  factory calls from the selected DLL. No codecs, frozen corpora or Shell
  registrations changed. Owner build/execution is pending.

- Wait explicitly for regsvr32 through System.Diagnostics.Process and read its
  ExitCode instead of relying on LASTEXITCODE for a GUI executable. Added real
  harmless child-process checks for success/failure, independent of shell status.
  Owner execution is pending; registration may already have completed before
  the old script reported its missing-LASTEXITCODE error.

- Resolve the default package DLL path in the entry script body, after parameter
  binding, instead of evaluating PSScriptRoot in a Windows PowerShell parameter
  default. Added subprocess coverage for omitted/explicit DLL paths from another
  directory with a substituted read-only module. Its child host follows the BAT
  launchers' Sysnative selection when CTest starts 32-bit PowerShell. Owner
  execution is pending.

- The owner confirmed isolated registration, deployment and thumbnail tests pass.
  Documented Release packaging and live Explorer acceptance, including modes,
  removal and the distinction between reinstalling and updating another DLL.
  Release and live Explorer acceptance remain unconfirmed.

- Prepared BAT/PowerShell install, status and uninstall commands, a read-only
  native registration query, explicit pending-transaction recovery and CMake
  Release packaging. DLLs use SHA-256 version directories with Inter/Skia notices;
  locked versions remain intact. Added isolated deployment regressions for order,
  failures, paths and locked-file updates. Script syntax was inspected; execution,
  Release packaging and live Explorer acceptance remain owner-run.

- The owner confirmed preview/thumbnail tests pass. Prepared system-wide 64-bit
  registration through DllRegisterServer, DllUnregisterServer and DllInstall
  (`all`/`mcoimg-only`), with exact original-value backups, update ownership,
  stale-DLL protection and a flushed write-ahead recovery journal. Added fault
  injection and a private HKCU store test; active Shell associations are untouched
  by tests. Owner execution is pending; there are 46 tests. Installer/update
  packaging and live Explorer validation remain.

- The owner confirmed bitmap and thumbnail DLL tests pass. Prepared two preview
  COM classes in the same DLL, with marshaled background reads/decoding, cancellable
  generations, a centered nearest-neighbor child view, host visuals/site/keyboard
  support and reusable Unload. Worker callbacks hold a real module pin until
  return. Hidden-window regressions cover frozen pixels, resizing, background/DPI,
  file limits, blocked reads, stale results and cleanup. Owner execution is pending;
  there are 45 native tests. Registration/installation are still absent.

- Corrected thumbnail test assumptions about GetObject's normalized positive
  DIBSECTION height. Orientation is checked through GDI logical coordinates,
  with an independent bottom-up control and frozen raw BGRA checks retained.
  Production bitmap creation and all accepted reference data are unchanged.

- The owner confirmed unified decoder/resource/stream tests pass. Prepared the
  experimental static-CRT Shell DLL with two thumbnail COM classes, real class
  factories/unload accounting, stream-only initialization and bounded native
  image caching. Added top-down premultiplied BGRA DIB conversion and direct DLL
  tests for frozen pixels, reference/GDI lifetime, size limits and repeat calls.
  The full suite has 44 tests; these additions await owner execution. No registry
  entry points, preview handler or installer are exposed yet.

- The owner confirmed the corrected legacy render test passes. Prepared unified
  binary v3/v4 dispatch and bounded Windows/IStream loading with lazy embedded
  Inter, bundled OFL and HRESULT exception containment. Two new tests compare
  existing seeds and exercise inclusive limits, stream faults, resource bytes,
  lazy font acquisition and empty failure output. Owner validation is pending;
  the full native suite has 42 tests. No codec or frozen corpus changed.

- The owner confirmed full-document text rendering (1590 records) and both
  existing text suites pass. Corrected the old `v4_render` synthetic fixture:
  a missing TEXT payload is malformed, while valid TEXT without a platform
  adapter is unsupported. Both classifications now have distinct checks;
  production rendering and frozen corpora are unchanged by this correction.

- The owner validated the 144-scene composition capture. Prepared Windows text
  integration into ordered RenderV4 drawing, sharing a premultiplied surface
  with geometry/raster and preparing bounded text plans before output allocation.
  New `v4_text_render` compares 1590 immutable full documents and resource/error
  regressions. Native validation is pending; the full suite now has 40 tests.

- Corrected the composition capture's expected input text for the existing
  MCOtxt CRLF/CR-to-LF canonicalization. Decoded text is still checked verbatim;
  a regression distinguishes both conversions from TAB/LF preservation. No
  production codec or accepted literal-CR reference was changed.

- The owner confirmed the focused primary and supplemental text tests pass
  (932 and 514 records). Prepared a 144-case unchanged-Dart composition capture
  before connecting text with geometry, groups and raster layers in RenderV4.
  Existing baselines and native rendering are unchanged; capture is pending.

- Prepared fixes for the 29 combined-corpus failures: system ICU boundaries,
  pinned-Skia long-word lookahead/row sharing, and standalone CR glyph/advance
  preservation. Added distinguishing regressions; both corpora remain unchanged.
  Owner verification is pending.

- Enabled OpenType `calt` explicitly for contextual punctuation and its kerning.
  Added the frozen Cyrillic-colon regression; no reference pixels or metrics
  were changed. Owner verification is pending.

- The owner confirmed 258 supplemental overlap records pass. Prepared Unicode
  soft-boundary analysis for punctuation/NBSP and a combined 514-case
  supplemental test (`font_text_edges`; full suite: 39 tests). Shaping clusters stay atomic;
  the 932-case primary corpus is unchanged. Owner validation is pending.

- The owner confirmed 222 supplemental transparency records pass. Prepared
  ordered text scenes on one premultiplied surface, with one final straight
  conversion and shared layer/glyph/line/mask/fill limits. CTest 38
  (`font_overlap`) compares 258 unchanged supplemental records; owner execution
  is pending. Punctuation, extra controls and RenderV4 integration remain.

- The owner confirmed capture of 514 supplemental Dart records. Prepared
  premultiplied color glyph painting and final straight-RGBA conversion.
  CTest 37 (`font_transparency`) compares 222 immutable color/scale records;
  previous 932-case coverage remains. Owner execution is pending.

- The owner confirmed all 932 primary text records pass. Prepared a separate
  514-case unchanged-Dart capture for transparent color, ordered overlapping
  text, punctuation/nonbreaking spaces and additional control boundaries.
  Existing references and native rendering are unchanged at this checkpoint.

- The owner confirmed 916 text records pass. Prepared opaque color glyphs
  with source-derived canonical A8 luminance coverage and per-glyph blending.
  CTest 36 (`font_profiles`) compares all 932 primary records; transparent
  color compositing, broader text input and RenderV4 integration remain pending.

- The owner confirmed `font_hard_breaks` passes 880 unchanged records. Prepared
  text-panel fills, optional black glyphs and opaque document backgrounds with
  bounded pixel work. CTest 35 (`font_panels`) compares all RGBA channels in
  916 unchanged records; color glyphs and RenderV4 integration remain pending.

- The owner confirmed `font_clipping` passes 832 unchanged records. Prepared
  forced-break state across hard spans: trim subsequent whitespace after an
  oversized cluster, preserve natural hard-break blank rows, and keep skipped
  spaces inside shared shaping budgets. CTest 34 (`font_hard_breaks`) compares
  880 unchanged RGBA/layout records; owner validation pending.

- The owner confirmed `font_controls` passes all 736 unchanged RGBA/layout
  records after correcting nominal NUL glyph lookup. Prepared CTest 33
  (`font_clipping`): 832 unchanged cases including all empty-text and clipping
  cases. No production renderer or frozen corpus changed at this checkpoint.

- The owner confirmed all 31 tests pass, including 688 unchanged text records.
  Prepared CRLF/CR and TAB normalization on a rendering copy, and explicit NUL
  nominal control-glyph shaping under shared budgets. Corrected NUL lookup
  to use Inter's cmap instead of incorrectly substituting `.notdef`.
  CTest 32 compares 736 unchanged
  RGBA/layout records; owner validation pending.
- The owner confirmed corrected cluster wrapping passes. Prepared oversized
  cluster overflow with natural advances and canvas-only clipping. CTest 30
  compares 640 unchanged RGBA/layout cases, including all font sizes and
  one-pixel text widths. Owner validation pending; references are unchanged.
- Owner diagnostics located the cluster-wrap failure in `layout-6-f16-a0-w37`:
  a partial `office` was appended to the preceding row. Overlong-word splitting
  now starts on a fresh row; added an independent synthetic regression where
  two prefix clusters would fit the old row. All 539 frozen cases and zero
  tolerance remain required. Owner validation is pending.
- Owner validation found a paragraph-dimension mismatch in the cluster-wrap
  checkpoint. Improved the failing test's bounded diagnostics with the exact
  fixture name, expected/native dimensions, line widths and original shaping
  data. The renderer and zero-tolerance assertions are unchanged; investigation
  awaits the owner-run focused failure output.
- The owner confirmed all 28 ASCII word-wrap tests pass. Prepared indivisible
  cluster splitting for overlong Latin/Cyrillic words, with CTest 29 comparing
  539 unchanged RGBA/layout records. Owner validation pending; clusters wider
  than the line and broader whitespace/line-break rules remain unfinished.
- The owner confirmed all 27 hard-break tests pass. Prepared ASCII word wrapping
  using original shaped glyph ranges, with CTest 28 comparing 30 unchanged
  multiline RGBA/layout records and shared budgets. Owner validation pending;
  overlong-word splitting and broader line breaking remain unfinished.
- The owner confirmed all 26 width/alignment tests pass. Prepared explicit-LF
  paragraphs with blank lines, exact baseline arithmetic and shared resource
  budgets. CTest 27 compares 36 unchanged multiline RGBA/layout references.
  Owner validation pending; automatic wrapping/full text integration remain ahead.
- The owner confirmed all 25 Latin/Cyrillic tests pass. Prepared explicit line
  width and left/center/right alignment, with CTest 26 comparing 258 unchanged
  RGBA/layout cases including empty strings and overscan clipping. Owner
  validation pending; paragraph wrapping and full text integration remain ahead.
- The owner confirmed all 24 fixed-policy line tests pass. Prepared bounded
  Latin/Cyrillic itemization, combining marks and mixed runs with global glyph
  budgets, plus CTest 25 comparing 28 unchanged full-RGBA/layout references.
  Owner validation pending; wrapping/color text remain unfinished.
- Owner audit matched all 46 single-line RGBA cases exactly with one policy.
  Added a fixed-policy black-on-transparent Latin line renderer and Windows
  CTest 24 for unchanged RGBA/layout goldens, clipping and resource rejection.
  No full-document text integration yet; owner execution pending.
- Owner diagnostics confirm 46/46 strut metrics/heights, but no exact raw-coverage
  glyph case. Expanded the read-only audit with five Skia coverage policies,
  separate shape-support/alpha counters and representative pixel/bounds reports.
  Production primitives and frozen references are unchanged; execution pending.
- Corrected native strut metric baselines to use rounded line height minus
  descent and separated rounded text-blob placement from reported metrics.
  The frozen size-16 regression and zero tolerance remain unchanged; owner
  validation is pending.
- The owner confirmed all 23 native tests pass. Prepared native strut placement,
  frozen-baseline regressions and a read-only 46-case glyph pixel audit ranking
  32 source-motivated rendering combinations. Owner execution is pending;
  full text rendering remains unfinished and accepted references are unchanged.
- The owner confirmed in-memory Inter loading passes all 22 tests. Prepared
  single-run Latin shaping and bounded DirectWrite grayscale masks, with a
  twenty-third test checking 46 frozen line widths and primitive invariants.
  Full text layout/RGBA parity remains unimplemented; owner validation pending.
- The owner validated all 947 glyph/layout references. Added an isolated
  in-memory DirectWrite font resource and twenty-second Windows test for bounded
  stream lifetime, pinned Inter metrics/glyphs, malformed data and resource
  limits. Native glyph pixels/layout remain unimplemented; owner validation pending.
- The owner confirmed ellipse strokes pass all 21 tests. Prepared a separate
  947-case glyph/layout capture gate, with full RGBA coverage, pinned Inter,
  all font sizes and explicit host-fallback diagnostics. Native text code is
  unchanged; owner capture validation is pending.
  Palette assertions distinguish local/Global512 indices from wire profile refs,
  with a non-exporting regression covering all 16 profiles and optional colors.
- The owner confirmed closed-wave strokes pass all 21 tests. Added an ellipse
  conic-stroke candidate with local offset fitting before canvas rotation,
  shared winding and wide inward-offset preservation. Exact comparison covers
  all 1516 ellipse masks and all 2368 broader RGBA cases; owner validation pending.
- The owner confirmed open-wave strokes pass all 21 tests. Added a closed-wave
  candidate with implicit chord, miter/bevel joins and shared winding across
  two contours. Exact comparison covers all 3552 wave masks and 2224 broader
  RGBA cases; owner validation is pending.
- The owner confirmed ellipse fills pass all 21 tests. Added an open-wave
  quadratic stroke candidate with adaptive offset fitting, directed winding,
  square caps and bounded contour/intersection allocation. Exact wave masks
  increase to 2812 and broader RGBA cases to 2144; owner validation is pending.
- The owner confirmed wave fills pass all twenty tests. Added an ellipse-fill
  candidate with device-space conics, rotation, thin-axis line fallback and
  preallocation work checks. Test twenty-one compares 308 exact masks and
  rejects 1208 deferred curved strokes; owner validation is pending.
- The owner validated both curve baselines. Added a wave-fill candidate using
  quadratic scan conversion and chord closure, with empty/coincident semantics
  and preallocation work checks. The twentieth test compares 2072 exact masks
  and rejects 1480 deferred wave strokes; owner native validation is pending.
- The owner confirmed all 3072 path masks and nineteen native tests pass.
  Prepared separate 1516-case ellipse and 3552-case quadratic wave baselines;
  native curve rendering awaits owner validation of capture.
- The owner validated the path-fill subset in all nineteen native tests.
  Added open/closed polyline stroke candidates with square caps, miter/bevel
  joins, duplicate/zero-length handling and expanded point budgets. Strict
  comparison now covers all 3072 path masks and 2064 broader RGBA cases,
  pending owner execution.
- The owner validated the 3072-case path baseline. Added nonzero-winding path
  fills, explicit winding allocation limits and a nineteenth test comparing
  548 exact masks; path strokes remain explicitly unsupported pending their port.
  The new native subset awaits owner execution.
- The owner confirmed all 1516 rectangle masks and eighteen native tests pass.
  Prepared a separate 3072-case open/closed path baseline; native path rendering
  awaits owner validation of capture.
- The owner validated the rectangle fill/axis-stroke subset in all eighteen tests.
  Added a closed non-axis miter-stroke candidate and bounded nonzero winding
  scan conversion; strict comparison now covers all 1516 rectangle masks and
  1680 broader RGBA cases, pending owner execution.
- The owner validated the 1516-case rectangle baseline. Added arbitrary-orientation
  rectangle fills and axis-aligned strokes with a new eighteenth test comparing
  890 exact masks; 626 non-axis stroke cases remain explicitly unsupported.
  The new native subset awaits owner execution.
- The owner confirmed all 3840 exact stroke masks and seventeen native tests pass.
  Prepared a separate 1516-case rectangle coverage baseline; the native rectangle
  port awaits owner validation of capture.
- Owner validation passed the axis-line/no-stroke checkpoint. Added an oblique
  square-cap line candidate with geometric edge clipping; strict comparison now
  covers all 3840 frozen stroke masks and 1584 broader RGBA cases, pending validation.
- Preserved Dart's no-op behavior for valid lines with cleared stroke color,
  including oblique lines; expanded fixed RGBA acceptance to 1296 cases.
- The owner confirmed all 1024 exact dot masks and seventeen native tests pass.
  Added horizontal/vertical/zero-length square-cap line rendering with 1280
  frozen mask comparisons and 1248 broader RGBA cases; this next subset is pending validation.
- Added missing quadratic extrema splitting/flattening before dot edge setup
  and clipping after owner validation isolated one differing pixel in 1024 masks.
  The revision awaits strict golden validation.
- Replaced translated dot kernels with a device-coordinate conic/quadratic
  scan-conversion candidate; removed the kernel-export build prerequisite.
  Strict golden acceptance is pending. Added bounded aggregate mismatch output.
- Owner validation found a dot coverage mismatch in test seventeen. Added
  pre-publication validation of generated kernels against all 1024 frozen dot
  masks; the translation-based rasterizer still requires revision.
- The owner validated exact aliased dot/line coverage for widths 1–256, overscan
  and reverse directions, stored as compact lossless row spans.
- Added native dots and supported groups using static Dart coverage kernels,
  a 16777216 paint-visit cap and a seventeenth native test for 1024 fixed dot masks.
  Expanded RGBA comparisons to 1056 cases; lines remain explicitly unsupported.
- Prepared a separate non-text v4 RGBA baseline, rechecking original seed pixels
  and independently asserting background/transparency/order/clipping behavior;
  the owner validated it.
- Added portable v4 background/raster composition and a sixteenth native test
  for 464 fixed RGBA cases, scaling, clipping and explicit vector rejection.
- Prepared a v4/MCOtxt text baseline for masks, sticky/group/repeat state,
  seven language samples and literal RAW_UTF8 streams; the owner validated it.
- Added standalone generation-0 MCOtxt decoding with static Dart-table export,
  strict UTF-8 and byte limits, plus a fourteenth native test comparing 272
  accepted strings; the owner confirmed all fourteen tests pass.
- Integrated v4 TEXT state, groups and repeats with aggregate UTF-8 copy limits;
  added a fifteenth test comparing all 464 text structures and boundary errors.
- Prepared a mixed/raster baseline with profile-reference pixels, all v3 header
  high nibbles and raster-excluded repeat history; the owner validated 400 cases.
- Added mixed/raster decoding via the existing v3 algorithm path, preserved
  profile/transparent IDs, separate index-based repeat history, aggregate pixel
  budgets and a thirteenth native corpus/regression test.
- Prepared a separate group baseline with recursive style/translation and local
  history/count assertions; the owner validated all 192 cases before the port.
- Added native group trees/scopes, recursive conditional restyling and full-tree
  copy budgets, depth cap 32 and a twelfth native corpus/regression test.
- Prepared a separate immutable baseline for v4 extensions 0–12, with independent
  geometry/style expectations; the owner validated all 1360 cases before the port.
- Ported extensions 0–12 with bounded path/run expansion, history repeats and
  persistent color-run style; added native corpus and malformed/limit checks.
- Reference-capture checkpoint and native scaling foundation.
- Bounded stream ingestion, Windows IStream adapter and portable/COM regression tests.
- Fixed-wire v3 regression coverage independent of encoder winner selection.
- Corrected v4 reference seed styles/background to use local palette slots;
  raster pixels retain profile colors. Added a seed validation test without file export.
- Seed validation compares resolved figure/background colors across palette
  reconstruction, allowing the decoder's default white/black entries.
- Checked native LSB-first reader with explicit v3/v4 integer and padding
  semantics, literal-wire regression tests and bounded substreams.
- Recorded the 74-case seed coverage and remaining decoder coverage gaps.
- Initial native v3 subset: 11 algorithms, block/compactBlock/solidBackground,
  four fixed palettes, all scans and transparency; 20 fixed RGBA comparisons
  plus malformed-input checks. Remaining families explicitly unsupported.
- Expanded to 13 algorithms and six containers: adaptive/direct bitplanes,
  boundsBlock/compactBoundsBlock and solidRects. Prepared 31 fixed RGBA
  comparisons and literal adaptive-plane/geometry regression checks.
- Added the three row-delta families (16 block algorithm families in total for
  supported profiles), 34 fixed RGBA comparisons and an independent literal-wire
  row-operation test. Regions and remaining profiles are still pending.
- Added both region containers, common/hybrid headers, signed delta geometry,
  shared local palettes and paint-order regression cases. All eight container
  families are prepared for supported profiles, with 36 fixed RGBA comparisons.
- Prepared a literal-only canonical palette-table generator, immutable 16-profile
  rawGlobal baseline capture and Dart verification before native integration.
- Connected all 16 validated palettes, large local palette prefixes, bank bitmap
  and ordered-bank descriptors, dynamic direct codecs and solid contextual high
  bits. Prepared all 39 seed v3 RGBA comparisons and a 16-profile native test;
  exhaustive wire-combination audit and v4 remain pending.
- Prepared a separate Dart-validated v3 combination matrix and eighth native
  test for exact RGBA/truncation checks, preserving all earlier reference data.
- Prepared v4 preamble, overscan coordinates and strict transport metadata,
  shared dimension parsing and a ninth native test over 35 frozen v4 headers.
  V4 command parsing and rendering remain unimplemented.
- Prepared base v4 vector document parsing, styles, paths/waves/repeats and
  explicit resource budgets, with a separate Dart structure capture and tenth
  native test. Extended/mixed/text commands and rendering remain pending.
- Decoder, COM integration and distributable DLL are pending validation gates.
