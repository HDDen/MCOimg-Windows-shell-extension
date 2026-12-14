> Project location: this standalone repository. Build/install commands are in
> README.md and docs/deployment.md. Historical application-relative paths below
> describe original captures; current exporter integration is documented in
> docs/reference-integration.md. Frozen bytes/hashes were not regenerated.

# Architecture and implementation checkpoints

Current native scope: decoding/rendering, bounded streams, thumbnails and
asynchronous previews passed owner verification. System-wide registration,
original-value backups and rollback/recovery are prepared for isolated tests.
Installation/update packaging and live Explorer validation remain unfinished.

## Reference findings

- Portable files carry `subtypeVersion | body`, with `0x13` for v3 and `0x14`
  for v4. Do not invent a signature or accept text/Base91 as a binary file.
- v3 has eight containers, sixteen block algorithm IDs, four scan orders and
  sixteen palette profiles. Dynamic profiles require the exact Global512 table
  **and** profile mappings. Port decoder branches, not encoder search logic.
- v4 is a vector command stream (LSB-first), with groups/repeats, style changes,
  MCOtxt text and embedded v3 raster layers. Mixed mode must contain raster
  content. Modes 2 and 3 remain unsupported, as in the reference.
- The current source and the released reference documents are the inputs.
  Hashes captured in the fixture manifest pin the exact inspected revision.
- Text glyph outlines are explicitly non-normative in v4: the format contains
  no font. The baseline separately marks text-rendering cases. Exact text
  layout/glyph parity across native and Flutter renderers must be investigated;
  it must not be reported as achieved merely because document parsing matches.
- Initial reference rendering uses native canvas dimensions, no grid/selection,
  nearest raster samples and `antiAlias: false`. Text uses the bundled Inter
  font. This is a declared reproducible pixel-art test profile, not a claim that
  Flutter's default antialiased UI output is identical.

## Sequence and acceptance gates

1. Owner validates existing Dart codec tests and captures the reference corpus.
2. Audit corpus coverage against every v3 decode branch and every v4 command
   form. The initial exporter is a seed corpus, **not complete opcode coverage**.
   Add hand-built wire cases from existing command tests, malformed cases and
   explicit coverage metadata before declaring decoder parity.
3. Implement independent C++17 decoder with checked bit/byte readers, bounded
   allocation, command/recursion/expansion budgets and explicit failure results.
   Compare dimensions, format, all RGBA bytes and decoded v4 document structure.
4. Implement and test bounded `IStream` ingestion: `Stat(STATFLAG_NONAME)` first,
   reject empty/unknown/oversize length before allocation/read; bound every read,
   handle short reads and restat changes. Counting fake streams prove the two
   inclusive size limits and zero reads for oversize inputs.
5. Add shared premultiplied BGRA bitmap conversion, Thumbnail Provider,
   Preview Handler and class factory in one DLL. No runtime interpreters.
6. Add transactional registration, backup/conditional restore and install/update
   scripts. Preserve default open associations and other software's changes.
   Do not register from a build/temp folder; shell restart requires explicit consent.
7. Owner runs native tests and manual Windows 10/11 x64 Explorer checks.
   Package DLL/scripts/readmes only after all gates pass. No CI workflow.

Keep the independent decoder Windows-free. COM catches all exceptions at ABI
boundaries. `.bin` and `.mcoimg` classes share implementation but select different
limits; no dependency on stream file names and no opt-out from process isolation.
The `.bin` handler can replace another provider and Windows does not guarantee
fallback to that provider when MCOimg decoding declines the stream.

WIC is deferred. A future adapter can expose the same checked decoder and RGBA
output without replacing the thumbnail/preview implementations.

## Prepared stream ingestion

`input/bounded_stream` supplies the common read policy; `windows/istream_source`
adapts `IStream` without retaining a reference beyond a synchronous call.
Size rejection precedes seeking, payload allocation and reading. Short reads
are assembled with bounded requests; zero progress, errors and a changed final
size reject the entire payload. Same-size in-place rewrites cannot be detected
by this policy; the future decoder must validate every resulting byte sequence.
Portable and counting COM tests are prepared, not executed. This does not yet
complete the thumbnail/preview COM-handler checkpoint.

## Native decoder foundation and seed coverage

The owner captured 74 reference fixtures and confirmed the corrected v4 seed
validation test passes. The seed contains 39 v3 cases (all 16 algorithm families
and all eight containers, but only four palette profiles), and 35 v4 cases
(16 profiles in vector and mixed modes, one text case, two dimension boundaries).
This is not coverage of all wire forms, profile/scan combinations or malformed
inputs. Keep `coverageComplete: false`; do not overwrite the captured corpus.

`decoder/bit_reader` implements bounded LSB-first access without Windows or COM.
It preserves separate v3/v4 compact/varuint rules, including v3's permissive
legacy varuint form and v4's rejection of nonminimal escapes. Five-byte varuints
can hold 35 bits in the Dart reference; the native reader uses 64-bit results,
and callers must validate those values before allocation or expansion.
V3 finalization rejects whole trailing bytes; v4 substreams have an explicit
bit limit and zero padding, while byte finalization leaves transport-tail bytes
for their own parser. Tests use literal wire bytes, not a paired writer.

Bit primitives alone do not decode images. A first v3 decoding subset is now
prepared in `decoder/v3_decoder`, expanded to 39 fixed RGBA comparisons,
truncated-prefix and invalid-wire checks. It covers all eight containers, 16 block
algorithm families and all 16 profiles. `decoder/v3_planes` preserves all
seven adaptive plane forms; direct grayscale/dynamic planes share that implementation.
`decoder/v3_rows` implements classic and compact row operations, cyclic shifted
predictors, virtual bases and grayscale residuals. Literal wires check each
row operation independently of the three high-level row-delta golden examples.
Bounds inherit their outer background into the cropped block, and solidRects
paint up to 64 checked rectangles in order. Regions allow up to 32 rectangles,
individual/common/hybrid block headers, checked signed delta geometry and shared
local palettes. Shared sparse palettes may contain the background, but segments
cannot select it. Shared rawGlobal/direct codecs remain invalid as in Dart.
All profiles and local palette descriptor forms are now ported. V4 decoding, complete wire
coverage and the DLL remain pending; native tests are owner-run. The owner
reported all four support tests, the 36-case decoder and the row-operation test
pass. The owner also confirmed the expanded 39-case decoder and 16-profile native
test pass, with all seven tests successful after the signedness-warning fix.

## Additional palette baseline gate

`tools/generate_palette_tables.py` prepares all fixed colors, Global512 and the
seven explicit dynamic index maps as a generated C++ header. Its literal-only
parser refuses executable Dart expressions, changed wire profile IDs, incorrect
cardinalities, missing white/black and changes against the seed manifest hashes.
It also prepares 16 independent rawGlobal wires enumerating every profile color,
with expected RGBA sourced from canonical constants rather than the native port.
The separate immutable palette corpus uses `.mcoimg` because the 512-color case
exceeds the `.bin` handler's 500-byte limit. The original seed is never rewritten.

Before integrating the header, the owner runs the tool tests, capture and
`test/tools/mcoimg_shell_palette_reference_test.dart` against the unchanged Dart
decoder, as required by the parent AGENTS.md baseline rule. This checks every
color/profile mapping and all pixels. Neither generation nor validation was run
by the agent. The owner reported this baseline gate passes. Native code now uses
the generated tables; CMake gives an explicit prerequisite error if the header
is missing. `v3_palette_test` checks every RGBA byte of the 16 profile examples,
dynamic direct-codec semantics, contextual color high bits and bank descriptor
errors. Native pixels use profile references internally, mapped through the
canonical color table at final RGBA conversion; this is equivalent to Dart's
global-index pixels for dynamic profiles, not an external indexed-image API.

## Prepared v3 combination matrix

`test/tools/export_mcoimg_shell_v3_matrix_test.dart` independently assembles small
wire examples, validates every expected pixel/reference with the unchanged Dart
decoder pinned by the original seed, then captures a separate immutable archive.
The native `v3_matrix_test` reads that bounded test-only archive, compares exact
RGBA and rejects a truncated copy of each input. Neither side calls an encoder.
Cases cover all profiles, algorithm families and permitted scans on 2x2 images,
normal/compact blocks and bounds, normal regions and every compact-region flag
combination, hybrid header overrides, shared palettes, transparency and implicit
white. Invalid combinations (master direct codecs, non-horizontal quadtree,
shared rawGlobal/direct headers, compact scan-independent blocks with scan bits)
are excluded by the fixture contract, not silently changed by an encoder.
Solid containers remain covered by earlier fixtures/literal tests.

The archive uses its own test-only record framing (magic `MCOV3A01`, little-endian
count and length-bounded name/input/dimensions/RGBA records); it does not change
any MCOimg wire format. It is not shipped with the DLL. CTest now includes eight
tests; the new capture and matrix test have not been executed by the agent.
`coverageComplete` remains false: palette cardinalities, geometry, alternative
body forms and malformed branches are not an exhaustive Cartesian product.

## V4 wire foundation

The owner confirmed the eight-test suite passes, including all 47,168 archived
v3 matrix cases. A shared `canvas_size` parser now implements the identical v3/v4
dimension grammar. `v4_wire` adds partial preamble parsing (mode/profile/background,
default stroke, coordinate/scalar widths), overscan coordinate validation and
separate transport-tail parsing. Color references use canonical profile IDs.
Tail names follow Dart's strict UTF-8/BOM rules, retain spaces and embedded NUL,
and may become empty after discarding a BOM even though encoded length was nonzero.
Unknown flags, invalid lengths/nonminimal varuints and trailing bytes are rejected.

The ninth native test reads only headers from the 35 frozen v4 seeds and tests
literal transport/coordinate edge cases. A focused Dart test checks those tail
semantics with a literal empty-document wire, requiring no generated fixture.
These tests have not been run by the agent. There is no complete `DecodeV4` yet:
commands, repeat/group expansion, raster layers, MCOtxt and rendering remain ahead.
The header parser deliberately leaves the bit reader at the first opcode;
the future command parser owns END, byte padding and the exact transport boundary.

## Base v4 model/parser checkpoint

The owner reported the ninth wire test passes. `v4_document` now reconstructs base
vector figures/styles, including history of repeat-last results, absolute
and delta paths, axis-aligned and three-point areas, waves and cleared colors.
Colors remain canonical profile references, independent of Dart's reconstructed
local palette indices. END/padding defines the transport offset exactly.
There is no rasterizer. Future rendering work must retain these parser cases.

`export_mcoimg_shell_v4_commands_test.dart` prepares independent field programs
for all profiles and records normalized structures from the unchanged, seed-pinned
Dart codec in a separate immutable archive (`MCOV4C01` test-only framing).
`v4_document_test` compares every normalized field and checks literal malformed
inputs, canonical/tail separation and lowered command/figure/point budgets.
This adds a tenth native test; the new capture and test are unexecuted by the agent.

Hard budgets are 262144 commands (including END), 65536 figures and 262144 total
control points. Callers may only lower them. Point/path counts are checked before
reserve and repeat copies; the input remains capped at 1 MiB. Budget rejection
is an intentional resource limit, not a claim that the wire forbids larger scenes.

## Extended v4 command checkpoint

The owner confirmed the ten-test native checkpoint. The separate opt-in exporter
`test/tools/export_mcoimg_shell_v4_extended_test.dart` prepares 1360 cases for
extended commands 0–12 (85 independent wire programs, all 16 profiles). It checks
handwritten geometry/style expectations, including expanded-history indexing and
the persistent style after a color repeat run, against the unchanged Dart codec.
The `MCOV4E01` archive uses the base-command record layout and snapshot schema;
its manifest pins input and source hashes. Existing corpora/exporters are unchanged.
The owner validated capture before the C++ port. `v4_extended` now handles
extensions 0–12 in a separate decoder helper. The parent parser validates and
appends expanded figures in paint order, preserving history indexing and sticky
color-run style. Figure/point budgets include every expanded copy and are checked
before reserve/copy, including large compact counts with no per-copy wire data.
Local bounds are checked before conversion to canvas coordinates; ellipse depth
uses the reference's integral-point tolerance of 1e-9.
The eleventh native test uses the same bounded corpus reader/snapshot comparison
as base commands, plus malformed/history/style/count/coordinate cases and
exact/reduced geometry budgets. The agent has not run the build or these tests.
Native rendering remains ahead; structural parity
does not establish pixel parity or complete wire coverage.

## Group command checkpoint

The owner confirmed the eleven-test extended-command checkpoint. The unchanged
Dart group behavior is captured separately by
`test/tools/export_mcoimg_shell_v4_groups_test.dart`: 12 handwritten field
programs across 16 profiles, plus malformed group cases. The `MCOV4G01` archive
retains the earlier record framing but adds nested `G:fill:stroke:width:count`
and `E` snapshot records. It preserves tree structure and paint order.

The critical contract is `MCOImageV4Group.withStyle`: an equal group style
preserves child styles; a changed group style calls `withStyle` on each child,
which can stop propagation again at an equal nested-group style. Translation
always reaches child geometry. Group histories start empty and remain local;
the declared child count measures expanded immediate children, not opcodes or
recursive leaves. Local style changes do not escape the group.

These expectations are asserted independently of decoded snapshots. Source
hashes are pinned to the original seed and existing corpora/exporters remain
unchanged. The owner validated this baseline before the native group port.
`V4Figure` now retains group children; the scope parser shares one command
counter but isolates each scope's style/history. Budgets count complete stored
trees (containers and descendants) and every copied point. Remaining budgets
are passed into child scopes with one node reserved for the group container;
declared counts are checked before entering a group. Repeat preflight counts the
entire source tree before copying. Shared figure helpers implement translation,
conditional restyling and recursive validation.

`group_depth` is limited to 32, optionally lowered to zero; group parsing and
subsequent tree traversal/copy stay bounded. This is a deliberate resource cap,
not a claim that the format forbids greater depth. Native `v4_groups` is the
twelfth test: exact structure comparison plus malformed/local-history/count,
shared-command and expanded-node/point/depth budget checks. The agent has not
run the build or these tests. Pixel rendering remains pending.

## Mixed/raster command checkpoint

The owner confirmed the twelve-test group checkpoint. The separate exporter
`test/tools/export_mcoimg_shell_v4_raster_test.dart` prepares 400 cases for mixed
documents against unchanged Dart v3/v4 code. It independently assembles rawGlobal
bounds bodies for all v3 high-header nibbles (scans/transparency/implicit white)
and reuses the hash-checked all-color palette corpus. Origin overscan, layer
extent beyond the canvas and ordering are explicit expectations.

Raster figures are excluded from repeat history: long/short repeat, repeat-back
and color runs must refer to earlier vectors/groups across intervening layers.
Mixed documents require a raster layer. Raster is invalid in vector documents
and inside groups; a group's local repeat history remains isolated.
`MCOV4R01` retains corpus framing and adds
`R:x:y:width:height:transparentRef:commaSeparatedProfileRefs` snapshot records.
Keeping color IDs is deliberate: RGBA alone cannot recover transparent pixel
identities or distinguish equal-color entries in a profile. No composited RGBA
claim is made. Malformed tests cover length/canonicality, nested/vector layers,
missing history, v3 trailing bytes/padding, missing layers and invalid origins.

Source hashes remain pinned to the original seed. The owner validated this
baseline before the native raster port; corpora/exporters remain unchanged.
`DecodeV3Pixels` factors the existing v3 algorithm path into a profile-reference
result used by both v3 RGBA conversion and embedded layers. It checks dimensions
against a per-call pixel budget before decoding planes. The v4 layer adapter
reconstructs the header using its document profile, validates byte length before
reading, and retains the original transparent reference. The scope parser only
allows root layers in mixed mode and requires at least one layer before END.
History now uses stable scene indices excluding raster, avoiding figure copies
and pointer invalidation when the paint-order vector grows.

`raster_pixels` defaults to 1048576 aggregate pixels across all layers and may
only be lowered. Pixel budget is distinct from point budget (one origin per
layer) and figure budget (one layer node). Native `v4_raster` is the thirteenth
test, comparing all 400 structures and checking malformed wire/history/mode
cases, exact/exceeded pixel caps and rejection immediately after oversized v3
dimensions even without a tag. All earlier v3 corpus tests remain in the suite
to protect the factored RGBA path. No build/tests were run by the agent;
native rendering remains ahead.

## Text baseline gate

The owner confirmed all thirteen native tests. The next separate immutable
archive is `MCOV4T01`, prepared by
`test/tools/export_mcoimg_shell_v4_text_test.dart`: 464 cases for text parameters,
MSB-first MCOtxt inside LSB-first v4, local group state and repeats. Alignment
and font size are sticky; optional width resets per figure. Repeating a text
figure does not update sticky text state. Group text state is inherited on entry
and discarded on exit. Raster remains excluded from repeat history.

The snapshot adds `X:fill:stroke:strokeWidth:x:y:areaWidth:fontSize:align:utf8Hex`;
null width is -1. Handwritten geometry/parameter/text expectations are checked
against unchanged Dart. Seven language-pair inputs use the unchanged generation-0
encoder; literal RAW_UTF8 inputs independently cover Unicode/empty/NUL/CRLF/BOM
and escaped generations. RAW_UTF8 reports but does not resolve its generation's
models; compressed streams still require available models. The manifest records
selected modes and hashes all MCOtxt source/model files against the frozen seed.
Damage, foreign version and unavailable generation have separate assertions.

The owner validated this baseline before the C++ text port. Complete MCOtxt
token/control/error branch coverage and rendering are not claimed. Glyph shapes
remain non-normative; these snapshots freeze strings and layout parameters, not
font rasterization. No old corpus changes occur at this gate;
the agent has not run capture or tests.

## Standalone MCOtxt decoder checkpoint

`DecodeMCOtxt` reads MSB-first exact-length streams independently of the v4 parser.
It handles generation-0 predictions and language/case/control tokens plus strict
UTF-8. RAW_UTF8 bypasses model lookup and strips an initial BOM as Dart does;
UTF8_RUN applies the same strict decoding per run. Output is capped at 1048576
UTF-8 bytes before append, optionally lowered. Table-dependent foreign generations
and foreign codec versions raise `UnsupportedDecode`; malformed fields, shifts,
controls, UTF-8 and limits raise `DecodeError`.

`export_mcoimg_shell_mcotxt_tables_test.dart` prepares the static C++ model views
from the unchanged Dart model objects, after hashing every MCOtxt source against
the seed. Generation and language coverage are asserted; no training, third-party
runtime or dynamic table generation is introduced. CMake requires the resulting
`generated/mcotxt_tables.h` and prints the owner export command if absent.
Differing existing generated tables are refused.

Native `mcotxt` is test fourteen. It independently extracts the 272 single-text
language/RAW inputs from the accepted v4 text archive and compares UTF-8 strings,
exact/lowered output budgets, plus literal damaged/unsupported cases. It leaves
the remaining token/error branch audit to further coverage. Neither decoding
strings nor comparing structures proves
glyph rasterization parity. The agent has not run table export, builds or tests.

The owner confirmed the fourteen-test standalone checkpoint. `ReadV4Text` now
bridges the exact MSB-first MCOtxt bit span from the v4 stream and retains UTF-8,
optional width, font size and alignment in `V4Figure`. `V4TextState` is passed
by value into group scopes and updated only by new TEXT commands, so repeat
commands do not change sticky layout state. Width is never inherited.
Unknown second-tier commands retain `UnsupportedDecode`; damaged dimensions,
alignment and MCOtxt remain errors, foreign versions/models remain unsupported.

`V4Resources` includes UTF-8 byte cost recursively through group trees. The
`text_bytes` cap is 1048576 across all stored strings/copies, optionally lowered.
Remaining budgets flow into nested scopes and MCOtxt decoding; all repeat forms
preflight the entire copied string/tree byte cost before allocation. Empty
strings can pass with zero byte budget. Native `v4_text` is test fifteen: all
464 frozen structures plus literal error/state/copy-budget cases, including exact
and exceeded aggregate MiB. No corpus/table regeneration is required. The agent
has not run this build or tests; glyph/vector rendering remains ahead.

## V4 raster compositor checkpoint

The owner confirmed the fifteen-test parser checkpoint. Before native rendering,
`export_mcoimg_shell_v4_render_test.dart` rechecks the original 34 non-text seed
RGBA outputs and captures a separate `MCOV4P01` archive: 2224 accepted wire cases
from base/extended/group/raster corpora plus 144 independently asserted compositor
cases across all profiles. Each record contains name/input lengths, input bytes,
u16 width/height, u32 RGBA length and straight RGBA pixels. Its manifest pins
source/input archive hashes and the resulting binary hash.

Rendering uses the unchanged Dart painter at canvas resolution with AA/grid/
selection off, default canvas viewport and normalized transparent RGB. The
compositor cases freeze empty/solid backgrounds, transparent pixels skipping
existing content, order-sensitive overlapping layers and negative/positive
origin clipping. All glyph cases are explicitly excluded and rejected if found
in a source corpus. Pixel capture is sequential with image/picture disposal;
its opt-in timeout is ten minutes. Existing corpus files/exporters remain
unchanged. The owner validated this baseline before the native rendering port.
The agent has not run capture or tests. This is a fixed corpus,
not an exhaustive vector boundary or text rasterization proof.

`mcoimg_rendering` is a separate portable library. Its initial `RenderV4` subset
preflights the entire parsed document, then fills the optional background and
composites root raster layers in paint order. Canonical profile colors are
opaque; transparent raster references skip the destination. Integer clipping
limits writes to the canvas while preserving valid overscan origins and raster
extents beyond it. Output is native-size straight RGBA with zero hidden RGB.
Existing nearest scaling applies after rendering. Unsupported vector/text
figures reject the document before allocating output, including documents with raster
content followed by unsupported figures; no partial image is returned.

`v4_render` is test sixteen: now 2064 supported fixed RGBA comparisons, including
all 144 independently asserted compositor cases, explicit unsupported rejection
of 304 cases, nearest scaling and malformed manual model/buffer checks.
Canvas dimensions 1 and 256 and transparent RGB are checked. Renderer limits
mirror parser caps (65536 nodes, 1048576 raster pixels); color references and
placement are checked even for manually constructed models. The agent has not
run this build or tests. Vector/glyph rasterization and Shell integration remain.

## Dot/line coverage baseline gate

The owner confirmed the sixteen-test compositor checkpoint. Circle fill and
square-cap stroke rasterization have different aliased boundary rounding in the
reference, so a generic pixel-center distance test is not assumed equivalent.
`export_mcoimg_shell_v4_strokes_test.dart` prepares `MCOV4L01` with 3840 cases:
15 shapes/anchors times widths 1–256 on a 256x256 canvas. Inputs use independent
literal v4 fields and the unchanged Dart renderer pinned to the original seed.

Each record contains u16 name length/name, u32 input length/input, u16 width/
height, then u16 left/right-exclusive per row. Empty rows are 0/0. Export asserts
black-only binary-alpha foreground and no internal coverage holes before using
this compact representation; transparent RGB is implicitly normalized to zero.
The result is a lossless RGBA mask rather than a newly computed expected shape.
Axes, diagonals and half-slope lines are recorded in both directions, including
zero-length and boundary/overscan dot cases. Other geometry is not claimed.
The owner validated capture before the native dot port. Existing corpora/exporters
remain unchanged; the opt-in timeout is ten minutes.

## Native dots — unresolved coverage mismatch

The attempted aliased dot coverage uses static row-span kernels for diameters 1–256. The owner
runs `export_mcoimg_shell_dot_kernels_test.dart` to capture unclipped dots from
the pinned, unchanged Dart painter in an expanded integer-aligned viewport.
The generated C++ header has no runtime Flutter dependency. C++ translates,
clips and colors the spans. Owner validation disproved the assumption that this
preserves coverage: `dot-center-w18` differs at (120,124). Read-only comparison
finds differences in 288 of the 1024 frozen dot masks, across all four anchors.
The exporter now checks the entire frozen dot corpus before writing the header
and rejects this approach. It remains diagnostic only; builds no longer depend
on generated dot kernels.

The replacement candidate in `v4_dot_scan.cpp` constructs quarter-circle conics
at their actual device coordinates, subdivides them with a 0.25 conic-to-quad
tolerance, clips monotonic quadratics and uses 26.6 edge setup plus 16.16 slope
walking. It computes boundary rounding before clipping spans into the canvas.
Conic depth and quadratic steps are bounded; fixed-size row storage avoids a
per-dot image allocation. Signed floor shifts are explicit C++17 arithmetic.
Floating-point contraction/fast-math are disabled. The scalar algorithms are
adapted from Skia; source and BSD notices are in `third_party/skia/`.
The consulted Skia source is not confirmed as the owner's exact engine revision;
strict frozen-corpus validation remains the acceptance criterion.

The owner validated 1023 of 1024 dot masks with the first scan-conversion
candidate; only pixel (2,106) in `dot-center-w256` differed. The revised candidate
adds the missing quadratic extrema preprocessing: split/flatten Y before edge
setup, and additionally split/flatten X before geometric clipping. Nearly flat
endpoint overshoots use the same path instead of assuming conic subdivisions
are already monotonic in both axes. The owner confirmed all seventeen native
tests pass after that revision, including all 1024 exact dot masks.

Axis-aligned and zero-length square-cap lines now use integer rectangle coverage
at p+0.5 pixel centers. Half-pixel rectangle edges round upward, then clip to the
canvas before budgeting or drawing. Manual model validation requires exactly
two valid points and valid style fields. An absent stroke is a valid no-op,
including oblique geometry, after model validation; it consumes zero paint
visits. The owner validated this subset in all seventeen tests, including 1280
frozen line masks.

Oblique lines now have a separate candidate in `v4_line.cpp`. It normalizes the
direction with double intermediates rounded to float, builds the square-cap
stroke contour in the stroker's addition order and retains the initial uncapped
outer point. Conservative integer bounds choose whether geometric clipping is
needed. Each edge clips in Y, then produces up to three X-clipped segments;
outside segments become vertical fill boundaries rather than being discarded.
The convex row intervals use 26.6 setup and 16.16 slope walking. Fixed storage,
five contour edges and bounded canvas dimensions constrain work. The validated
axis implementation remains separate. The owner confirmed all seventeen native
tests pass, including all 3840 stroke masks and 1584 broader RGBA cases.

`v4_strokes`, test seventeen, compares all 1024 independently captured, clipped
dot masks and all 2816 line masks from the previously accepted corpus, including
1536 oblique cases. The wider RGBA corpus also covers supported dot/line/group paint
order and palette combinations. Groups recurse through the same complete
preflight and preserve drawing order. Remaining ellipse/path/curve/text primitives
stay unsupported, so a partially rendered document cannot escape.

Before allocating output, preflight counts background visits, clipped dot/line pixels
and clipped raster samples against a lowerable 16777216 paint-work cap. This
bounds many overlapping large dots as well as output size. Parser-style node,
point and depth caps also apply to manually constructed models.

## Rectangle baseline gate

Before changing native rectangle rendering, the owner runs
`export_mcoimg_shell_v4_rectangles_test.dart`. It prepares 1516 cases from literal
wire fields and the unchanged, source-pinned Dart painter. The geometry matrix
includes both winding directions, rotated/skewed/thin/overscan/derived-corner
and collinear rectangles; fill-only, stroke-only, fill-then-stroke and no-paint
states are combined with transparent/white/black backgrounds. Axis and diamond
strokes cover all widths 1–256; other states use nine boundary widths.

The `MCOV4Q01` corpus stores u16 name length/name, u32 input length/input and
u16 width/height, followed by each row's u16 run count and runs of u16 length/
u8 color tag (0 transparent with zero RGB, 1 opaque white, 2 opaque black).
Unlike one-span stroke masks, runs preserve stroke holes and fill/stroke order.
Export rejects fractional alpha or unexpected colors, independently checks
decoded geometry/style and selected literal pixels, and refuses overwrites.
The owner validated capture before the native subset was added.

## Native rectangle subset

`v4_rectangle.cpp` reconstructs corners in painter order: first, third, second,
first+second-third, at p+0.5. Filled nondegenerate parallelograms use the same
bounded convex edge scanner as lines through `v4_polygon.h`; collinear fill is
empty. The shared scanner's previous five-point line contour is unchanged.
Axis strokes round outer/inner rectangle bounds with the accepted half-pixel
rule. Clipped inner intervals are subtracted from outer intervals; a collapsed
inner rectangle leaves a solid outer region. Fill and stroke remain separate,
ordered passes and both count toward the paint budget. No-paint figures are
valid no-ops. The owner confirmed all eighteen native tests pass for this subset.

`v4_miter.cpp` constructs closed, line-only stroke contours
in painter order. Each miter join follows default limit 4, swaps outer/inner
sides according to winding and retains inner pivot detours for thick/short
segments. The final inner contour is reversed. Collinear paths retain their
closed-stroke geometry rather than being treated as an open square-cap line.

`ScanV4WindingContours` reuses directed clipping/26.6 edge setup and records signed
16.16 intersections. Each row is sorted by X, filled with nonzero winding and
merged into disjoint intervals; holes and overlap are preserved. The event mode
is separate from the validated convex min/max mode. The rectangle default limits
are 64 contour points and 16384 intersection events; coordinates are limited to
+/-2048 and canvas dimensions to 256. Both fill
and stroke passes count actual clipped paint visits before output allocation.

`v4_rectangles`, test eighteen, now compares all 1516 masks. The broader RGBA
corpus now has 1680 supported cases. Literal manual tests cover axis/rotated
stroke holes, reverse winding, fill/stroke order, exact work limits and malformed
geometry. The owner confirmed all eighteen tests pass, including all 1516
rectangle masks and 1680 broader RGBA cases; no golden changed.

## Path baseline gate

Before changing native path rendering, the owner runs
`export_mcoimg_shell_v4_paths_test.dart`. It prepares 3072 cases from literal
absolute-path wire fields and the unchanged source-pinned Dart painter. Twelve
geometries combine open/closed strokes, four fill/stroke states, overscan,
concave/self-crossing/nested/retraced/duplicate/coincident paths. Elbow and acute
strokes cover widths 1–256; other states use nine boundary widths. Additional
two-point paths and 65-point zigzags cover the basic-line boundary and a contour
larger than the existing rectangle-specific scanner budget.

The `MCOV4J01` corpus uses the rectangle corpus's lossless row-run record layout
with white/black/transparent tags. Export independently checks decoded vertices,
closure/style, implicit fill closure, empty degenerate fill, fill/stroke ordering
and opposite-versus-same-winding nested fills. Existing corpora/exporters remain
unchanged. The owner validated capture before the native fill subset.

## Native paths

`v4_path.cpp` fills the source vertices at p+0.5 with one implicitly closed
nonzero-winding contour, regardless of the stroke's open/closed flag. It handles
concavity, crossings, retraces, coincident vertices and holes without a convex
approximation. Missing fill/stroke is a no-op after model validation. The owner
confirmed the fill subset passes all nineteen native tests. Existing shape,
point, palette, coordinate and paint-work limits remain in force.

The winding scanner accepts explicit limits capped at 262144 points and 1048576
intersection events. Path fills select those ceilings; rectangle callers retain
the previous 64-point default and a 16384-event cap. The intersection limit is
checked before vector append, bounding temporary storage independently of paint
visits. Callers may lower both ceilings. Exact boundary/error cases are prepared
in `v4_render_test.cpp` and the 65-point frozen fixture exercises the expanded
path scope.

The stroke candidate uses the polyline entry point in `v4_miter.cpp`, retaining
the validated closed-quad entry point for rectangles. Adjacent duplicate integer
vertices are removed; open paths get square caps, closed paths get reversed
inner/outer miter contours with default limit 4. All-coincident closed paths use
SkStroke's zero-length cap behavior. Open inner vertices transfer in reverse
order, omitting the endpoint already extended by the end cap. Both cap arithmetic
and join arithmetic retain the source order.

Expanded contours have a 262144-point ceiling checked before each append. When
transferring open inner points, each source point is removed before adding its
destination so the same budget covers the final contour. The winding-event cap
remains 1048576. Fill/stroke paint visits are counted separately even where the
passes overlap. Manual tests cover literal/reversed caps, coincident open/closed
paths and exact expanded-point/intersection boundaries.

`v4_paths`, test nineteen, compiles the existing bounded row-run comparison
runner in path mode: all 3072 masks must match byte-for-byte. Rectangle mode
still compares all 1516 masks. The broader RGBA corpus now has 2064 supported
cases. The owner confirmed all nineteen native tests pass, including all 3072
path masks and 2064 broader RGBA cases; no golden changed.

## Curve baseline gate

Before changing native ellipse/wave rendering, the owner runs
`export_mcoimg_shell_v4_curves_test.dart`. It prepares two independent corpora
from literal wire fields and unchanged, source-pinned Dart pixels:

- `MCOV4O01`, 1516 ellipse cases: twelve geometries, four fill/stroke states,
  circles, axis/slanted/rotated/reversed/shifted placement, thin-axis fallback,
  overscan and every width 1–256 for circle/axis strokes.
- `MCOV4W01`, 3552 quadratic wave cases: six endpoint geometries, signed depths
  1/7/64/256, open/closed strokes, nine widths, coincident endpoints, overscan,
  four fill/stroke states and three backgrounds.

Both use the rectangle/path lossless row-run record layout and transparent/
white/black tags. Independent assertions check decoded control points/style,
ellipse line fallback, no-paint/coincident wave cases, signed wave fill direction
and fill/stroke order. Both captures and comparisons with any existing output
must complete before either directory is staged. Only newly published
directories participate in rollback if a later rename fails. Existing output
is never overwritten. The shared opt-in timeout is ten minutes; the owner
validated both captures before the native changes below.

`v4_wave.cpp` constructs the control point in Dart's double-precision order,
then converts to path floats. Fill always closes the chord; a coincident wave
returns before either fill or stroke, unlike zero-length line square caps.
`ScanV4QuadraticFill` reuses the established monotonic quadratic clipping and
fixed-point edge walker. The chord uses the established straight-edge scanner;
their bounds describe the convex region between a single quadratic and its
chord. Three bounded control points, fixed-size rows and bounded subdivisions
avoid unbounded contour allocation. Existing dot and polygon entry points are
unchanged. Complete model/depth/style validation precedes no-op handling.
The renderer counts clipped fill visits before output allocation; invalid
depths are rejected before signed negation. Nondegenerate wave strokes remain
explicitly unsupported, even with no fill. Glyphs are still deferred.

`v4_waves` reuses the row-run fixture reader for all 3552 wave records: 2072
supported masks must match exactly, 1480 deferred stroke cases must reject.
Manual tests retain closed/open fill equivalence, signed fill direction,
coincident stroked no-op, invalid coordinates/depth/geometry, and the 8074/8073
paint-work boundary read from the frozen horizontal fill. The earlier 2064 RGBA
cases and all previous tests remain enabled. The owner confirmed all twenty
tests pass; no accepted fixture/exporter has been changed.

`v4_ellipse.cpp` measures axes/center in double precision, then follows the
Canvas float-degree rotation and scalar matrix path before scanning four
device-coordinate quarter-conics. It does not translate or stretch frozen dot
masks. The conic scanner uses per-quarter approximation levels (tolerance 0.25,
maximum five subdivisions), Y-extrema splitting and established clipped
quadratic edge walking. Rotated quarters need not be monotonic: subdivision
only repairs Y ordering when the original control lies between endpoints.
The previous circle entry retains its accepted arithmetic and default mode.
At most 128 quadratics, bounded extrema/clip splits and fixed 256-row storage
are needed for one oval. Input points, references, style and duplicate area
controls are validated before no-op handling and before output allocation.
Semi-minor axes below 0.5 follow Dart's line fallback, including square caps;
fill contributes no visits. Other ellipse strokes explicitly reject.

`v4_ellipses`, test twenty-one, reuses the bounded row-run reader: 308 exact
fill/no-paint/fallback masks and 1208 deferred stroke rejections from all 1516
accepted ellipse records. Its independent subset classifier uses the third
point's distance to the diameter line. Manual checks cover group drawing,
empty fill fallback, square caps, malformed/invisible geometry, references,
and the 12835/12834 paint-work boundary from the frozen circle fill. Existing
2064 broader RGBA cases retain their counts at that checkpoint. The owner
confirmed all 21 tests pass; existing corpora/exporters remain unchanged.

`v4_quad_stroke.cpp` adds the open quadratic stroke candidate. Both offset sides
use tangent intersections and adaptive quadratic fitting, with the scalar
0.25-pixel approximation criterion and recursion limit 16. Each side preserves
the builder's actual current point; square caps append three lines for a curve,
rather than extending its last point as for a line. The inner side transfers
in reverse before the start cap, preserving control points. A shared point
budget checks every append on both sides and refunds moved edges; the final
contour counts three point slots per edge, including lines. Rendering uses
the nonzero winding rule for overlap/cusps, not convex row bounds.

The existing quadratic scan walker has an optional directed-event sink. Its
default convex/circle behavior stays unchanged; clipped monotonic pieces retain
their original Y direction even after X sorting. The line and quadratic walkers
share signed 16.16 intersection events and one winding resolver. The contour
must be explicitly connected and closed, has at most 262144 point slots and
1048576 intersections, and checks finite coordinates before fixed conversion.
All limits may only be lowered. Wave fill still uses the accepted convex entry;
its visits and subsequent stroke visits are charged separately before output
allocation. Coincident waves remain empty. Closed-wave strokes and ellipse
strokes remain explicit unsupported results.

The 21-test suite now compares 2812 wave masks (740 deferred closed strokes),
308 ellipse masks (1208 deferred strokes), and 2144 broader RGBA cases. Manual
checks include the frozen open-wave stroke work boundary 237/236 and combined
fill/stroke boundary 8311/8310, directed contour reversal, literal square coverage,
quadratic-vs-accepted-convex fill, disconnected input and point/event exhaustion.
The owner confirmed this open-wave checkpoint passes all 21 tests; no exporter
or accepted fixture changed.

The closed-wave candidate adds the implicit chord emitted by SkPath iteration
before Close. Its joins preserve the curve-to-line and final line flags used
by SkStroke, including miter limit 4, bevel fallback and inner pivot detours.
Setting the last point only occurs for a preceding line; curve endpoints are
preserved. Both contours explicitly close, then the inner contour reverses.
`ScanV4CurveContours` resolves both together in one signed winding event set;
it does not subtract separately rasterized masks. Aggregate point slots and
intersections share the same lowered-only budgets across both contours. The
single-contour entry uses this common implementation without copying contours.
Open wave fitting/caps are unchanged.

The current 21-test suite compares every one of the 3552 frozen wave records,
plus 2224 broader RGBA cases; 144 broader ellipse-stroke cases remain deferred.
Manual tests check stroke-only holes and the closing chord, the frozen closed
stroke work boundary 428/427, combined fill/stroke boundary 8502/8501, cancellation
of oppositely directed contours and retention of same-direction overlaps, plus
aggregate point/event exhaustion. The owner confirmed all 21 tests pass.

The ellipse-stroke candidate extends the accepted offset fitter with rational
quarter-conic point/tangent evaluation. Range subdivision, tangent intersection,
midpoint/ray checks and bounded 16-level recursion share the quadratic code;
the existing wave entry retains its 0.25 tolerance. Ellipse fitting uses the
float canvas rotation's resolution scale. Four local conic quarters are offset
before canvas mapping, matching SkDraw's fill-path-before-transform ordering.
Curve joins retain the original endpoints; both contours close and the inner
reverses before mapping and shared winding resolution. Large inward offsets
are preserved rather than replaced by an assumed solid fill. The accepted
ellipse fill geometry/mapping and thin-axis line fallback remain in use.

All 1516 frozen ellipse masks and 2368 broader RGBA cases now require exact
matching, with no deferred non-text primitives in those corpora. The existing
21 tests retain all previous matrices. Manual checks cover fill-before-stroke
colors, interior holes, work boundaries 404/403 for the frozen thin circle stroke
and 13239/13238 for combined painting, plus the frozen width-128/256 center
behavior. Shared point/event exhaustion, invalid placement and nonfinite conic
controls must reject before rasterization. The owner confirmed all 21 tests
pass; no accepted fixture/exporter changed. Glyphs remain unsupported.

`export_mcoimg_shell_v4_glyphs_test.dart` prepares the next immutable gate,
before native text changes. Literal v4 TEXT fields wrap literal RAW_UTF8 MCOtxt
generation 7; independent checks verify decoded text, coordinates, style,
font size, alignment, width/default width, background and line-box size. The
style/background assertions convert local indices through Global512 back to
wire profile refs for dynamic palettes; they must not compare those spaces
directly. A non-exporting regression checks all 16 profiles and optional colors.
The
existing renderer loads the bundled Inter font. Hash checks compare font,
codec/model/palette/painter and MCOtxt sources to the original seed. Empty or
no-paint cases must preserve their backgrounds. Fractional glyph alpha must
occur and is retained; transparent RGB alone is normalized to zero.

`MCOV4Y01` contains 947 cases at 256x128. Records start with u16 name/name,
u32 input length/input, u16 width/height; each row has u16 run count, then
u16 run length/u32 RGBA values (little endian R,G,B,A bytes). All font sizes
1–256 are covered; remaining cases exercise layout, wrapping, whitespace,
colors/background, clipping and all 16 profiles. Fifteen named fallback cases
are diagnostics because system fallback fonts are host-dependent and text
glyphs are not normative in the wire format. Host OS and Dart runtime metadata
describe the capture environment; they do not prove fallback/font portability.
`layout.json` freezes the text painter width/height and complete line metrics.
The binary/layout hashes and source hashes live in `manifest.json`. Total
binary size is capped at 96 MiB. All cases/checks finish before staging;
existing output must match exactly, and new output publishes through a directory
rename. Failure leaves accepted files intact and retains staging for inspection.
Timeout is ten minutes. The owner validated this capture; no accepted
exporter/corpus has changed.

### Native font resource checkpoint

`windows/memory_font.cpp` adds an application-owned resource, not a document
font field. `NativeFont` owns immutable font bytes, an isolated IDWriteFactory,
custom IDWriteFontFileLoader and stream, and its file/face references. It accepts
one TrueType face, no font simulations, and does not install/register a system
font or search the system collection by name. The factory-local loader key is
validated before returning the shared immutable stream. Reference counts are
atomic; fragments borrow stable storage. Reads reject null outputs, offsets
past EOF, size/offset overflow and oversize resource budgets. Resource size is
nonempty and at most 4 MiB; callers may lower the limit. State cleanup releases
face/file before unregistering the loader; partial initialization uses the same
cleanup path. No COM pointer escapes the font wrapper.

The Windows-only static target links the OS DirectWrite library. Test twenty-two
pins Inter's accepted SHA-256 at configure time and 876576-byte size at read time.
Expected design values are independently inspected in the font: units 2048,
ascent 1984, descent 494, cap height 1490, line gap 0 and 2933 glyphs. Five
cmap/hmtx mappings cover Latin, digits and Cyrillic. Tests exercise repeated
factory/loader creation, malformed data, budget exhaustion, stream lifetime,
fragment bounds/overflow and COM interface contracts. This establishes font
identity/metrics only; shaping, wrapping, strut placement and glyph rasterization
still need the 947-case audit. `RenderV4` continues to reject text. The existing
21 tests and all frozen data remain enabled/unchanged. Owner validation of the
font checkpoint passed all 22 tests, as confirmed by the owner.

The accepted font is variable (`opsz` 14–32, default 14; `wght` 100–900,
default 400). Native shaping/rasterization must preserve the intended defaults;
loading a similarly named system font is insufficient. Future binary embedding
must ship the existing Inter SIL OFL notice; this checkpoint neither copies
the font nor changes its bytes.

### Native text primitives checkpoint

`font_shape.cpp` uses the isolated factory's text analyzer for script analysis,
glyph mapping and OpenType placement. The first entry accepts one printable
ASCII run, at most 4096 UTF-16 units and 16384 glyphs, with an explicit lowered
glyph budget. Empty input returns no buffers; unsupported characters/scripts
reject rather than losing text or substituting a system font. Kerning and
standard/contextual ligatures are enabled explicitly. Cluster indices, missing
glyphs and nonfinite placements are validated. Wide-character storage is owned
for the duration of synchronous analysis; no UTF-16/wchar aliasing is required.
Complex itemization, bidi, locale-sensitive shaping and fallback are deferred.

`font_raster.cpp` returns raw grayscale masks from IDWriteFactory2, natural
measurement, selectable natural/symmetric mode and explicit grid fit. Finite
size/position, glyph ID, bounds and a lowered-only 262144-pixel mask budget are
checked before coverage allocation. Blank glyphs return empty storage. Colors,
gamma correction, subpixel positioning policy and RGBA composition are not
implemented by this primitive. The full V4 renderer still rejects text.

`font_primitives` (Windows test 23) compares the 46 single-line font-1..font-46
widths from the accepted Dart layout: 5.38916015625 times font size. Independent
inspection of raw hmtx sums gives 11141 units instead of the shaped 11037;
ignoring GPOS kerning cannot pass. It also checks a single design advance,
empty runs, unsupported input classification, bounds/exhaustion, fractional
glyph coverage, blank space, and one-pixel translation invariance. No complete
glyph RGBA golden comparison is claimed. The owner confirmed all 23 tests pass;
all accepted sources, fixtures and exporters remain unchanged.

The next step adds `NativeFont::TextStrut`, using Inter design metrics and the
application's forced, even half-leading strut parameters. Arithmetic preserves
the float operation order from SkParagraph; two literal frozen baselines provide
regression checks. This is placement infrastructure, not full paragraph layout.
Reported metrics follow `TextLine::getMetrics`: rounded line height minus
strut descent. Text-blob placement follows `buildTextBlob`: the separately
rounded internal ascent-based baseline, before the canvas origin is applied.
Keeping these values distinct avoids treating a reported metric as a drawing
coordinate and preserves float rounding differences.

`font_pixel_audit` is a Windows executable, deliberately not a CTest test. Its
bounded readers validate the accepted RGBA corpus and extract trusted layout
records. It compares all 46 dense single-line native baselines/heights, then
ranks 160 candidates: two grid-fit states, two DirectWrite natural rendering
modes, four position rounding policies, five coverage policies and two alpha
composition rules. Baselines used for drawing are computed natively; expected layout is
comparison-only. Black-on-transparent input is checked before alpha comparison.
It prints exact-case counts, differing-pixel counts, maximum alpha differences
and decoding errors, with zero tolerance. Exit 0 means the diagnostic report
completed; it does not establish conformance or choose a production renderer.
No corpus, exporter, golden or production text drawing is modified. Owner
execution is pending; wrapping, itemization, fallback and color/gamma policy
still require investigation before full text support.

The owner confirmed 46/46 native strut baseline/height matches. None of the
initial raw-coverage candidates matched a full case. The expanded audit now
counts missing pixels, extra pixels, alpha-only mismatches and absolute alpha
error, and prints bounding boxes/first differences for four representative sizes.
`font_audit_coverage.h` specializes SkMaskGamma's LUT formula for black on white:
raw, contrast-only, sRGB with/without default contrast, and the fixed-gamma build
policy. Contrast 0.5 is quantized to 128/255; fixed gamma 1.4 to 89/64, following
SkScalerContextRec storage. Alpha endpoints and monotonicity are checked.
Coverage is transformed before each glyph is composited, not after the string.
These are source-defined diagnostic policies, not optimized parameters or a
production choice. The actual engine gamma/contrast configuration remains
unestablished. Accepted references and all production primitives are unchanged.

### Fixed-policy Latin line checkpoint

The owner reported exact full-case matches for all 46 dense single-line examples
with grid fit enabled, natural symmetric masks, quarter-X/integer-Y positioning,
sRGB contrast correction and rounded /255 source-over alpha. Other audited modes
do not match that corpus. This is subset evidence, not proof for all 947 records.

`windows/font_line.cpp` implements that policy without depending on test code,
goldens or runtime ranking. It shapes printable ASCII, rejects wrapping, uses
the native strut/text-blob baseline, and paints opaque black on transparent.
The SkMaskGamma-derived black-source LUT is applied before glyph overlaps.
Straight RGBA always retains zero RGB, including transparent pixels. Canvas sides
are bounded to 256, origins to the format's 16-cell overscan, canvas allocation to
65536 pixels and accumulated glyph-mask work to 4194304 pixels. Limits are
lowerable, masks remain individually bounded by the existing primitive budget,
and errors discard the local image rather than returning partially drawn output.

`font_line` is Windows CTest 24. It reads the unchanged corpus through the bounded
reader extracted from the diagnostic, while rendering receives only text, size,
canvas and origin. It checks full RGBA with zero tolerance, the 46 layout records,
integer translation, clipping from negative coordinates, empty text, invalid
inputs, unsupported scripts/wrapping and lowered resource limits. The diagnostic
retains its independent coverage-policy implementation. The fixed renderer does
not replace `RenderV4`'s text rejection yet. Owner execution is pending; no exporter
or accepted reference was modified and the agent has not run builds/tests.

### Latin/Cyrillic itemization checkpoint

The owner confirmed the fixed-policy line checkpoint passes all 24 tests.
`NativeFont::ShapeLtr` now prepares bounded LTR text from the Latin/Cyrillic
ranges, inherited combining marks and selected punctuation. Script analysis
partitions text into contiguous DirectWrite script/shape ranges. Each is shaped
with the existing kerning/ligature policy, but remaining glyph capacity is shared
across the entire string and local clusters are rebased to global glyph indices.
The original `ShapeLatin` and line-rendering entry retain their ASCII validation.
Controls, RTL scripts, supplementary characters and glyph-zero fallback reject.
This does not implement full Unicode bidi, paragraph itemization or wrapping.

`RenderBlackLtrLine` shares the owner-validated positioning, coverage, clipping
and allocation limits with the ASCII entry. Windows CTest 25 (`font_ltr`) consumes
28 unchanged records from the existing 947-case corpus: layout samples 0..6,
font sizes 3/8/16/31, left alignment and default width. These independently frozen
records contain Russian, Ukrainian, Belarusian, Latin accents, combining marks,
mixed Latin/Cyrillic and ligatures. Full RGBA, shaped widths and native line
metrics must match exactly. Additional cases check inherited-mark clusters,
global glyph budgets, unsupported controls/scripts and the retained ASCII gate.
The agent has only inspected code/data; owner execution is pending. No fixture,
exporter or full-document text rejection has been changed.

### Single-line width/alignment checkpoint

The owner confirmed all 25 tests pass. `TextLineLayout` extends the LTR entry with
optional width and alignment 0/1/2. Validation follows the v4 model: width must
be 1..canvas width, alignment less than 3. Default width remains origin-dependent.
For a fitting line the float residual width is shifted in full for right alignment
or halved for center alignment, following `TextLine::format`, before quarter-X
glyph positioning. The fixed ASCII entry keeps default width/left alignment.
No expected width or alignment is passed into production rendering from fixtures.
Glyph work and allocation limits are retained. Empty strings paint no coverage
and consume no glyph budget; explicit widths may extend beyond the canvas from
overscan origins and are clipped at composition. Lines requiring wrapping and
aligned trailing whitespace remain explicitly unsupported.

`font_layout` is Windows CTest 26. It compiles the existing bounded LTR driver with
a separate explicit selection, retaining `font_ltr`'s 28-case coverage. The 258
unchanged records comprise 186 fitting width/alignment cases for samples 0..6,
48 empty cases at all widths/alignments, and 24 fitting clipping cases at negative,
zero and far-edge origins. Empty records correctly expect no line-metrics rows
while preserving paragraph height. Nonempty cases compare shaped widths, native
baseline and alignment exactly, then all RGBA bytes. Invalid width/alignment,
wrapping and trailing-space restrictions are also checked. The agent has not run
builds/tests or changed any accepted fixture/exporter. Owner execution is pending.

### Explicit hard-break paragraph checkpoint

The owner confirmed all 26 tests pass. `RenderBlackLtrParagraph` preflights
LF-separated runs, preserves blank and trailing lines, aligns each independently,
then paints them into one local RGBA allocation using the existing shared painter.
It returns height and width/left/baseline metrics for each line. Native strut now
also retains adjusted descent: reported baseline arithmetic is `(top + rounded
height) - descent`, rather than adding the rounded first-line metric. Painting
continues to use the separately rounded text-blob baseline. Empty input has strut
height but zero line metrics. No fixture data enters rendering.

The complete text is bounded to 4096 UTF-16 units, line count to 64 and total
glyph count to 16384; line/glyph caps may be lowered. The existing canvas and
glyph-mask budgets apply to the entire paragraph, not each line. Glyph-analysis
coordinates retain their absolute 4096 bound; excessive paragraph height rejects
before output allocation. Soft wrapping, CR/control text and aligned trailing
whitespace remain unsupported. Errors do not return a partially painted image.

`font_paragraph` is Windows CTest 27, sharing the bounded corpus driver with an
explicit 36-record selection: layout sample 8, sizes 3/8/16/31, all alignments,
widths default/37/240. Four line metrics and all RGBA bytes must match the unchanged
Dart references exactly. The largest font also exercises clipping below the
canvas. Synthetic cases cover empty paragraphs, trailing blank lines, exact
shared glyph-mask budget versus one pixel less, glyph count across different
lines, line-count limits and unsupported controls/wrapping. The previous single-
line cases remain regression checks after extracting the common painter. Owner
execution is pending; no exporter or golden has changed and the agent has not
run builds/tests. Full-document text rendering remains unconnected.

### ASCII word-wrap checkpoint

The owner confirmed all 27 tests pass. `RenderBlackWordParagraph` reuses paragraph
preflight and painting, adding a separate bounded `font_words.cpp` planner.
Each hard-break span is shaped once with the global glyph budget. Word ranges
come from the original cluster map and retain those glyphs, advances and offsets;
spaces inside a line remain, while soft-break separators are discarded. Rows are
copied once into painting plans with unchanged shared mask-work and line budgets.
The near-boundary fit rule follows the non-rounding-hack branch in SkParagraph's
`LineBreakerWithLittleRounding`, restricted to supported canvas widths <=256.
Negative residual width does not shift centered/right lines.

Scope is deliberately ASCII letters/digits separated by one internal space.
Overlong words, other scripts/punctuation and nonstandard spaces explicitly
reject; no approximate cluster splitting or general Unicode line breaking is
claimed. Existing hard-break and single-line behavior is preserved. CTest 28
(`font_words`) compares 30 unchanged sample-7 records: all alignments, all four
sizes at default/240 widths, and sizes 3/8 at width 37. It checks full RGBA and
every line metric; synthetic cases compare a word break with the equivalent LF
rendering and exercise shared mask/glyph/line budgets. Accepted data/exporters
are unchanged. Owner execution is pending and the agent has not run builds/tests.

### Overlong-word cluster checkpoint

The owner confirmed all 28 tests pass. `RenderBlackClusterParagraph` enables a
separate mode of the same word planner, retaining the original strict ASCII entry.
The new mode accepts Latin/Cyrillic letters and inherited combining marks, with
one internal ASCII space between words. Original cluster-map boundaries determine
indivisible glyph ranges. Normal words still wrap as a unit; an overlong word is
split greedily by clusters starting on a fresh row when earlier words occupy the
current row. The original advances/offsets and global budgets are preserved;
glyph ranges are copied once, not reshaped after a break.

A single cluster wider than the line is explicitly unsupported, as are punctuation
and nonstandard whitespace. This checkpoint does not approximate those cases.
Windows CTest 29 (`font_clusters`) selects 539 unchanged records: font-1..font-251,
and samples 0..7 at sizes 3/8/16/31, all alignments and default/37/240 widths. Full
RGBA and every native line metric must match exactly. Synthetic tests enforce
atomic combining/ligature clusters, overflow rejection, line budgets and retained
spacing restrictions. All prior tests remain regression checks after sharing
the planner. The agent has not run builds/tests; owner execution is pending.

### Oversized-cluster checkpoint

The owner confirmed the corrected `font_clusters` test passes. The planner now
accepts a cluster wider than the text width without splitting, scaling or clipping
its advance. It terminates the pending same-word fragment, including that cluster.
When a new word starts with an oversized cluster, an already pending row and the
word separator are retained before termination. This separate overflow branch
preserves the ordinary overlong-word fresh-row regression. Center/right shifts
remain zero for a row wider than its text box. Pixels clip only at the canvas.

These rules follow the previously frozen engine behavior, including the 396-wide
row in `font-256`; current Skia mainline is not assumed to be the owner's engine
revision. `font_overflow` is Windows CTest 30. Its explicit 640-case selection
contains font-1..font-256 and samples 0..7 at all four sizes, all alignments and
widths default/1/37/240. All RGBA bytes, paragraph dimensions and line metrics
must match with zero tolerance. The existing 539-case regression remains intact.
Synthetic checks cover overflow after a pending row and separator, combining and
ligature atomicity, no glyph loss, line-budget boundaries and canvas-only clipping.
Negative cluster advances remain unsupported; all shared resource bounds remain.
The agent has not run builds/tests or changed any accepted fixture/exporter.
Owner execution is pending; whitespace/control handling and full text integration
remain unfinished.

### ASCII-space paragraph checkpoint

The owner confirmed all 30 tests pass. Advanced cluster wrapping now tokenizes
runs of ASCII spaces without changing the shaped glyph data. Leading spaces are
included in first-row positions and widths; trailing spaces and separators at
soft breaks are excluded from painting and trimmed width. A wrapped leading-
space-only row is retained with zero width and no glyphs. Repeated internal
spaces retain their original summed advance when both words share the row.
The oversized-first-cluster branch still retains a pending row and its separator.
Whitespace-only nonempty input yields one blank strut row; truly empty input
keeps its existing zero-metric-row contract. Shaping still counts every space,
so trimming does not bypass the global glyph budget. Blank rows count toward
the line budget and paragraph height, but require no glyph-mask work.

The strict ASCII-word and single-line APIs keep rejecting the previously
unsupported spacing patterns. Nonbreaking spaces, tabs, CR/control normalization
and general punctuation rules are still outside advanced wrapping. CTest 31
(`font_spaces`) adds all 48 unchanged sample-9 records to the 640-case selection.
All 688 RGBA/layout records must match exactly. Synthetic cases cover centered
trailing-space trimming, whitespace-only zero-mask painting, shaping budgets,
a leading blank row followed by soft-wrapped words, and its line-budget boundary.
No fixture/exporter has changed. Owner execution is pending and the agent has
not run builds/tests.

## Official Windows references

- https://learn.microsoft.com/en-us/windows/win32/shell/building-thumbnail-providers
- https://learn.microsoft.com/en-us/windows/win32/shell/building-preview-handlers
- https://learn.microsoft.com/en-us/windows/win32/shell/how-to-register-a-preview-handler
- https://learn.microsoft.com/en-us/windows/win32/api/objidl/nf-objidl-istream-stat

Visual Studio Build Tools were detected during read-only environment inspection.
Use a developer shell to expose the compiler/CMake tools. No toolchain was
installed and no compiler or build was run.


### Paragraph control characters

The owner validated ASCII-space handling in all 31 native tests. The advanced
cluster paragraph API now makes a bounded rendering copy only when CR or TAB
is present: CRLF becomes LF and TAB becomes one ASCII space; standalone CR is retained.
The original text and wire bytes remain untouched. The original 4096-unit
limit is checked before normalization. Strict hard-break and word APIs retain
their previous control restrictions.

Explicit NUL is retained as its own shaping cluster using the nominal cmap
mapping and design advance from the supplied font. The pinned Inter maps
U+0000 to glyph 1, an empty glyph advancing 1200/2048 em; glyph 0 is a different
visible `.notdef` advancing 1344/2048 em. No glyph ID or advance is hardcoded
in production. Missing nominal mappings still reject as unsupported fallback.
Non-NUL spans use the existing shaping path. NUL counts against the shared
glyph budget and uses the existing mask/paint limits. It is not a terminator
or whitespace delimiter. The NUL-only regression requires its natural width
and a fully transparent image even with a zero mask-pixel budget.

CTest 32 (`font_controls`) adds all 48 unchanged sample-11 records, including
one-pixel widths and all alignments, to the accepted 688-record selection.
All 736 RGBA/layout records must match with zero tolerance. Synthetic checks
cover standalone CR, preserved blank hard lines, source preservation, NUL
advance and budgets, pre-normalization length, and rejection of other controls.
Owner validation is pending; no frozen references or Dart codecs were changed.
Full text composition in `RenderV4` remains unfinished.


### Empty text and complete clipping coverage

The owner confirmed the corrected nominal NUL path passes `font_controls`
(736 unchanged records). Test 33 (`font_clipping`) retains that complete
selection and adds all 48 empty-text records and all 48 clipping records.
Unlike the earlier single-line checkpoint, it includes wrapped text at width
48 and default one-pixel widths when origins reach the right canvas boundary.
Paragraph width is derived from each actual origin, not assumed to be 248.
All 832 RGBA/layout records must match exactly; no references were regenerated.

Empty input retains strut height and transparent output with no line metrics,
without requiring glyph, line or mask-pixel budgets. Off-canvas nonempty text
retains logical layout and existing resource checks. Additional regression
checks compare integer-translated clipping pixels, fully off-canvas output,
and rejection immediately outside supported origin limits. This checkpoint
only extends verification of the existing renderer; owner execution is pending.


### Hard breaks after forced cluster overflow

The owner validated 832 unchanged records in `font_clipping`. Test 34
(`font_hard_breaks`) retains that selection and adds all 48 sample-8 records,
including the previously excluded one-pixel widths: 880 exact RGBA/layout
comparisons. These cover `A\nB\n\nC` with three rows when every letter
forces overflow, and four rows when the letters fit.

The word planner now marks rows terminated by an oversized cluster explicitly;
it does not infer a forced break merely from a rounded row width. The paragraph
planner carries this soft-break trimming state across LF spans. Following
ASCII spaces and LF-only spans do not create rows until non-whitespace resumes.
The next span is still shaped in full, so skipped spaces count against the
shared glyph budget; only their placement is trimmed. Normal hard breaks,
leading blank rows and trailing blank rows without forced overflow remain.
Strict hard-break/word entry points retain their previous behavior.

This follows the `TextWrapper::trimStartSpaces` soft-break path in the Skia
source listed in the provenance guide; exactness is determined by the frozen
owner corpus, not by assuming a matching engine revision. Synthetic cases
cover forced and natural trailing breaks, whitespace across multiple spans,
leading blank rows and exact shared line/glyph budgets. Owner execution is
pending. No wire codec, Dart renderer or frozen corpus changed.


### Text panel fills and opaque backgrounds

The owner validated 880 unchanged records in `font_hard_breaks`. Test 35
(`font_panels`) retains that complete selection and adds all 36 style/background
records, comparing all four RGBA channels rather than alpha alone: 916 cases.
The canonical TEXT painter uses fill for the paragraph rectangle and stroke
for glyph color. Missing stroke suppresses glyph painting; missing fill leaves
the paragraph rectangle untouched. Layout remains available independently.

`RenderBlackTextPanel` shares the cluster paragraph planner. It accepts opaque
ARGB fill/background colors and an explicit black-glyph presence flag. It first
paints the document background, then the clipped paragraph rectangle, then
black glyphs using the previously validated mask policy and per-glyph rounded
source-over blending. The non-AA rectangle starts at origin + 1 in integer
pixels, matching rounding of the canonical origin + 0.5. Empty text retains
strut height for rectangle layout. Color glyph rendering is not implemented
by this black-text API; the new frozen style cases use monochrome colors.

Panel filling has a separate lowerable pixel-work limit, at most twice the
maximum canvas area. Clipped background and rectangle work is checked before
output allocation. Fill-only text still uses shaping/layout budgets but needs
no glyph mask budget. Nonopaque fill/background input rejects. Existing black
text on transparent retains its alpha-only blending path. Additional checks
cover exact rectangle boundaries, suppressed glyphs, and panel budget edges.
Owner execution is pending; no frozen reference or Dart painter changed.


### Palette-profile glyph colors on opaque destinations

The owner validated 916 unchanged records in `font_panels`. Test 36
(`font_profiles`) retains that complete selection and adds all 16 profile
records: 932 primary records. The remaining 15 host-fallback diagnostics are
not promoted into portable font requirements. Profile records resolve fill 0
and stroke 1 through each canonical profile; dynamic profile remapping is
checked by the existing parser/reference capture. This selection validates
these foreground samples, not every possible palette color or text string.

`RenderColorTextPanel` uses the shared paragraph layout and opaque panel paints.
Coverage follows the source A8 path: canonicalize paint channels to three bits,
compute weighted luminance with coefficients 54/183/19, and select one of eight
sRGB/quantized-contrast correcting tables. Tables are calculated from the
source formulas, not from captured pixels. Black uses the existing unchanged
black table and blending path. The tables are immutable and bounded to 2048
bytes of entries; no host font or runtime backend selection is introduced.

Color glyphs blend per glyph onto opaque destination pixels with rounded
source-over channel arithmetic. A nonzero colored mask touching a transparent
or translucent destination rejects the whole operation as unsupported; no
partially painted result is returned. Transparent color composition requires
additional immutable reference coverage before expansion. Nonopaque source
colors reject. `RenderBlackTextPanel` retains its black-only contract.
Additional checks cover canonical luminance equivalence, coverage endpoints,
monotonicity, channel order, alpha and explicit unsupported/error boundaries.
Owner validation is pending. Wire bytes, Dart codecs/painter and frozen files
remain unchanged. General punctuation, transparent colors and full RenderV4
text composition are still pending.


### Supplemental text capture before expanding native support

The owner confirmed `font_profiles` passes all 932 primary records. The next
acceptance gate is independent of native code:
`test/tools/export_mcoimg_shell_v4_text_edges_test.dart`. Its descriptor test
checks literal RAW_UTF8 generation-7 TEXT wire data against unchanged Dart,
including profile refs, text/control preservation, coordinates and layer order.
The opt-in test captures straight RGBA and per-figure layout in a new
`tests/fixtures/v4-text-edges` directory, using the existing bundled Inter.

The fixed corpus has 514 records: 186 foreground samples across all profiles
on clear/white/black backgrounds, 36 size/alignment cases, 36 ordered overlap
cases, 216 punctuation/nonbreaking-space cases, and 40 control/break cases.
The binary schema is `MCOV4E01`, with the same bounded row-RLE record layout
as the primary glyph corpus; layout records have a figures array in wire order.
Glyph AA remains intact, geometry AA/grid are disabled, zero-alpha RGB is zero.
No host fallback is added to the portable requirements.

The capture verifies the original glyph bundle hashes and all its pinned source
hashes first. It writes the new bundle through a staging directory only after
all cases and invariant checks pass. Existing bundles are never overwritten:
a later invocation verifies stored hashes and source identity without rendering
or writing. A changed source, partial destination or mismatched hash fails.
It does not regenerate the 932-case corpus or any other accepted fixtures.

Run from the repository root before implementing the expanded native paths:

```powershell
flutter test test/tools/export_mcoimg_shell_v4_text_edges_test.dart --dart-define=MCOIMG_SHELL_V4_TEXT_EDGES=true --reporter expanded
if ($LASTEXITCODE -ne 0) { throw 'Text edge reference capture failed' }
```

The owner confirmed this capture passes. It establishes Dart references only;
it does not establish native conformance for these additional cases.


### Single-layer color text over transparency

The owner confirmed the supplemental capture passes. Its cases and layout hashes
were checked against the manifest before native changes. Test 37
(`font_transparency`) selects all 186 color and 36 scale/alignment records from
that unchanged 514-case corpus: 222 exact straight-RGBA/layout comparisons.
All palette profiles, clear/white/black destinations and fractional color alpha
are required. The existing 932-record primary tests remain in the native suite.

Private paragraph working images now keep premultiplied RGB while painting
color glyphs. The same per-glyph rounded source-over formula used for the
accepted opaque path applies to transparent destinations; source alpha is still
restricted to opaque paint through the glyph mask. Before returning a colored
paragraph, a bounded final pass converts premultiplied pixels to straight RGBA.
It follows the source float order for load_8888, unpremul and store_8888, using
nearest-even output quantization without changing the floating-point environment.
Zero-alpha RGB is normalized to zero and opaque RGB is retained. The conversion
validates dimensions/buffer shape and rejects components exceeding alpha.

Additional regression cases retain the black-only API restriction, reject
nonopaque paint, check straight red output, and exercise a literal frozen tan
pixel plus independent clear/opaque/malformed-buffer invariants. Test failures
print the case and first RGBA component or line metric difference; tolerances
remain zero. Owner execution is pending. Ordered multiple-text composition,
punctuation/nonbreaking-space rules and the supplemental control records are
not included in this checkpoint. RenderV4 text composition remains unfinished.


### Ordered text scenes on one premultiplied surface

The owner confirmed `font_transparency` passes 222 supplemental records. Test 38
(`font_overlap`) selects those 222 records plus all 36 ordered-overlap cases
from the same immutable corpus: 258 exact RGBA/layout comparisons. It exercises
the scene entry for both one- and two-layer documents, including reversed color
order, equal colors, black/white combinations and integer-shifted origins over
clear/white/black backgrounds. Per-figure metrics remain independently checked.

`RenderColorTextScene` paints glyphs directly onto one private premultiplied
working image, in supplied layer order. It does not compose separately exported
straight-RGBA paragraph images, which would add rounding boundaries. Final
straight conversion occurs once after all color layers. Black glyphs attenuate
existing RGB even without their own fill/background. The shared paragraph
planner and glyph painter still serve the original single-paragraph APIs.

The scene background is painted once; per-layer document backgrounds reject.
Paragraph fills remain ordered layer operations. Scene limits are shared across
all layers: at most 64 layers, 64 lines, 16384 shaped glyphs, the existing
lowerable mask-pixel budget and the lowerable panel-fill budget. The canvas
remains bounded to 256x256. Repeated fills count each time, including over an
already opaque surface; skipped spaces still consume shaping budget. Failures
throw without returning a partially painted scene.

Synthetic checks cover background-only scenes with zero glyph/line budgets,
paint-order sensitivity, exact shared mask and fill budgets, one-below-budget
failures, shared glyph/line exhaustion, excessive layers and invalid backgrounds.
The original transparency test continues to exercise the single-paragraph path;
the new target exercises the scene path. Owner execution is pending. No Dart
source, wire format or frozen reference changed. Punctuation, supplemental
control records and full RenderV4 text composition remain unfinished.


### Unicode soft wrapping and the complete supplemental corpus

`font_text_edges` (39 tests in the full native suite) selects all 514 immutable supplemental records in
one scene-path check: colors, scale/alignment, overlap, punctuation, nonbreaking
spaces and controls. The 932-record primary test remains `font_profiles`.
The owner validated the preceding 258-record overlap selection; this combined
extension still awaits owner execution.

The Windows ICU C API supplies UTF-16 line boundaries for punctuation and NBSP
runs, matching Skia's Unicode mechanism instead of DirectWrite's differing
reverse-solidus rules. The system library is resolved from System32 at runtime
(combined `icu.dll`, then the older `icuin.dll` API); no ICU binary is bundled or
installed. The iterator is closed before releasing the library. If the service
is absent, requested Unicode wrapping reports unsupported rather than preventing
the module from loading. Candidate token boundaries are accepted only between
distinct shaped clusters. No glyphs are reshaped, split or discarded at soft boundaries. NBSP
retains its glyph advance; ordinary ASCII spaces retain the already validated
trimming rules. Graphic ASCII, guillemets and the covered Unicode punctuation
are admitted by the bounded LTR path; unsupported scripts/fallback still reject.
Simple letter/space text retains its existing token boundaries without invoking
Unicode boundary analysis. Input and returned boundary counts remain bounded
by the 4096-unit text limit. Script analysis no longer allocates an unused
line-break buffer.

System ICU boundary analysis is an implementation mechanism, not proof of
SkParagraph compatibility: both corpora must still match with zero RGBA/layout
tolerance. Regressions cover hyphen opportunities, NBSP preservation, total
shaped advances, and refusal to split an atomic cluster even when a supplied
boundary map allows internal breaks. The strict ASCII-word API keeps its prior
restrictions. Shaping explicitly enables `kern`, `liga`, `clig` and `calt`.
Contextual punctuation alternates can change both outlines and neighboring
kerning; they must not be emulated by adjusting a glyph advance after shaping.
A regression uses the frozen Cyrillic-capitals/colon case to require its font
substitution and original advance. No Dart source, wire format or accepted
reference changed.

Focused verification builds `font_profiles_test` and `font_text_edges_test` and
runs `ctest -R "^(font_profiles|font_text_edges)$"`; together these cover all
932 primary and all 514 supplemental records. Full RenderV4 text composition
remains the next integration step after this gate passes.


The supplemental native driver now attempts every selected case before failing
conformance. Paragraph-size failures include the case, expected/native heights,
line widths, UTF-16, Unicode boundary positions and shaped glyph data. Detailed
reports are limited to the first failing case per sample/width group (at most
32 groups), followed by bounded failure counts. Malformed corpus records still
stop immediately. Any mismatching case keeps the test failed; zero tolerance,
reference files and production rendering are unchanged by this diagnostic work.


The 29 failures in the combined report identified shared wrapping/control rules.
The installed SDK's DEPS references Skia revision
`8df24be66531469e576a806749a0202ae26b8d08`; its TextWrapper lookahead stops before
a cluster carrying a soft break. The bounded planner retains that distinction:
if the remaining lookahead is overlong and more than one glyph fits, it can
consume spare room on the current row. A short lookahead starts fresh. This
preserves the accepted final-word case while allowing leading spaces and split
fragments to share a row with following text. Synthetic cases distinguish the
two paths; atomic shaping clusters remain indivisible.

CRLF alone normalizes to LF. A standalone CR stays as its literal control glyph
and natural advance, and acts as trimmable whitespace at soft boundaries. In
the pinned Inter this is glyph zero with advance 1344/2048 em; it is visibly
painted when internal to a fitting line. The unchanged `A\rB` reference at
size 16 has one line of width 32.0078125 when it fits and two lines when it does
not. CR is treated as space only in a boundary-analysis copy, not in shaping or
painting. Strict line/hard-paragraph entry points retain their CR restriction.
The owner confirmed both focused tests pass: 932 primary and 514 supplemental
records, without replacing their immutable corpora.

### Composition capture before RenderV4 integration

`test/tools/export_mcoimg_shell_v4_composition_test.dart` prepares 144 unchanged
Dart scenes (four palette profiles, two backgrounds, three alignments and six
ordered scenes). It combines text with rectangles/lines, nested groups and
top-level transparent raster layers, including geometry after text, text after
geometry, panel fills, empty text, controls and clipped origins. Descriptor
checks compare decoded semantic colors, resolved text widths, figure order,
group contents and raster pixels against the constructed input documents.
Expected input text accounts for the existing MCOtxt encoder's CRLF/CR-to-LF
canonicalization; decoded text is compared verbatim. A separate regression
checks both newline conversions and retention of TAB/LF without modifying the
input model. Literal RAW control fixtures in `v4-text-edges` remain unchanged
and continue to cover standalone CR arriving on the wire.

The opt-in `MCOIMG_SHELL_V4_COMPOSITION=true` capture verifies both accepted
text corpora and their pinned sources before rendering. It writes one new
`tests/fixtures/v4-composition` bundle with `MCOV4C01` row-RLE records, identical
in structure to the earlier pixel corpora, and a source/binary hash manifest.
An existing bundle is verified rather than overwritten. The owner validated
capture before native integration. Its binary SHA-256 is
`af05f2ce0aa93914f319e493b8108a5a7410f572639f54ef3a0de7bb5eec6672`;
the Windows test configuration verifies this digest.

### Native full-document text composition

`RenderV4WithText` in `windows/v4_text_renderer.cpp` supplies the portable
`RenderV4` with a platform text adapter. The caller supplies the isolated font;
there is no font discovery or fallback. Core rendering still rejects a text
document without an adapter. Existing non-text paths and wire parsing are
unchanged.

Paragraph preparation now returns reusable shaped runs, line metrics, clipped
panel bounds and resource costs, without allocating an output image. The
adapter prepares all visible paints during the core's complete document
preflight and retains plans keyed to figure addresses. It enforces shared
limits: 64 text figures, 64 lines, 16384 glyphs, 4096 UTF-16 units per figure,
4 MiB glyph-mask work and 131072 background/panel pixel visits. Callers may
lower the limits. Text with neither fill nor stroke consumes only the figure
limit and skips shaping/painting, matching the Dart painter.

Text paints directly onto the core's private premultiplied surface, in command
order with all non-text figures, nested groups and top-level raster layers.
Opaque geometry replaces covered pixels; glyphs source-over existing pixels.
Panel pixel costs join the core's total pixel-work preflight; glyph masks
consume its remaining budget while painting. Mask-budget errors abort without
returning a partial image. One final straight-RGBA conversion follows all
commands when colored glyphs were present. Existing paragraph/scene APIs reuse
the same preparation and painting functions.

`v4_text_render` compares all 144 composition scenes, 932 primary text documents
and 514 supplemental documents through the actual full-document entry point,
with zero pixel tolerance. The 15 previously marked host-fallback diagnostics
remain excluded. Regressions cover aggregate line/glyph/layer limits, invalid
UTF-8, unsupported RTL, empty fill-only panels with exact pixel budgets,
unpainted text, failure isolation and the portable adapter requirement. Owner
execution confirmed all 1590 documents and both existing text suites pass.
The legacy `v4_render` synthetic rejection case has been split: a missing TEXT
payload is malformed, while a valid TEXT figure without an adapter is unsupported.
The focused legacy retest is pending; there are 40 tests in the native suite.

### Unified input, Windows resources and HRESULT boundary

The owner confirmed the corrected legacy render test passes. The portable
`mcoimg_image_decoder` library exposes `DecodeImage`: size/type checks precede
version inspection, and only portable binary prefixes 0x13/0x14 are accepted.
It dispatches to the existing native decoders without changing their wire or
pixel behavior. A v4 renderer callback supplies platform text; the default
portable renderer rejects text. Callback dimensions, version and RGBA length
must match the parsed document before an image can escape.

`LoadWindowsImage` accepts either the existing bounded ByteStream or IStream
adapter. It admits inclusive 500-byte BIN and 1-MiB image limits, refuses an
unknown/oversize stream size before payload reading, and preserves short-read,
rewind and final-size validation. It returns straight native-size RGBA. Scaling
remains a separate operation for the future thumbnail/preview consumers.

Only a parsed v4 document containing TEXT requests a font. Inter comes from the
explicitly supplied DLL/EXE module's RCDATA resource 101; resource 102 contains
the original SIL OFL. Resource size is checked before copying into owned font
memory, and each synchronous decode owns its isolated font without a global
cache/registration or filesystem font lookup. The module must stay loaded
through the call. CMake pins the font SHA-256 even with tests disabled and
prepares one resource script for the eventual DLL; the Windows loader test
links that script directly into its EXE. The eventual installer must also
ship the readable font license.

The nonthrowing Windows boundary returns an empty image for every error:

| Failure | HRESULT |
|---|---|
| Empty or malformed image/resource | WINCODEC_ERR_BADIMAGE |
| Unknown binary subtype/version | WINCODEC_ERR_UNKNOWNIMAGEFORMAT |
| Unsupported rendering/font provider | WINCODEC_ERR_UNSUPPORTEDOPERATION |
| Oversize input | HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE) |
| Missing size / failed seek | STG_E_INVALIDFUNCTION / STG_E_SEEKERROR |
| Failed or invalid read | STG_E_READFAULT |
| Truncated or resized source | ERROR_HANDLE_EOF / ERROR_FILE_INVALID through HRESULT_FROM_WIN32 |
| Allocation failure / invalid argument | E_OUTOFMEMORY / E_INVALIDARG |
| Other standard / nonstandard exception | E_FAIL / E_UNEXPECTED |

`image_decoder` compares 73 accepted non-text seeds and the portable text
rejection. `windows_image_loader` compares all 74 seeds, exact embedded font
and license bytes, actual COM memory-stream loading, inclusive size boundaries,
all bounded-reader failure classes, lazy font acquisition, exception mapping
and retry isolation. The owner confirmed both tests pass before thumbnail work.

### Experimental thumbnail COM DLL

`MCOimgShell` now builds a single static-CRT DLL with embedded Inter/OFL and
1.0.0 version metadata. A readable OFL is copied beside it. There are two
thumbnail classes with one implementation parameterized by `InputKind`:

| Class | CLSID | Input cap |
|---|---|---|
| Thumbnail BIN | {9D7C10A1-535F-4AB4-8C72-C06A9B7D4531} | 500 bytes |
| Thumbnail image | {9D7C10A2-535F-4AB4-8C72-C06A9B7D4531} | 1048576 bytes |

The provider implements `IThumbnailProvider` and `IInitializeWithStream`, with
one canonical IUnknown identity and atomic reference counts. Initialize retains
the stream without I/O, accepts read/read-write access but never writes, and
rejects successful reinitialization with ERROR_ALREADY_INITIALIZED. GetThumbnail
validates output pointers and a 1..4096 side before I/O, decodes once into a
bounded native-size in-memory image plus an optional v4 display composition
up to 512 pixels per side, then creates a fresh caller-owned bitmap
per request. It retains the source until destruction. A per-instance SRW lock
serializes initialization, decoding and repeat requests. Failures clear outputs.

`CreateBgraBitmap` uses accepted nearest fitting/scaling and a top-down 32-bit
DIB section. Straight RGBA becomes premultiplied BGRA with rounded /255 channel
products, zero RGB at alpha zero, and WTSAT_RGB only when every output pixel is
opaque. Successful ownership transfers to the Shell/caller; scoped handles
delete intermediate bitmaps on failure. There is no custom disk cache.

The DLL exports only DllGetClassObject and DllCanUnloadNow. Factories, instances
and explicit server locks prevent premature unload; unbalanced server unlocks
are rejected. Aggregation and unrelated interfaces/classes are rejected with
cleared outputs. DllMain only records the module handle; it does not initialize
COM, fonts or GDI. Static-CRT thread notifications remain enabled.

`bitmap` tests literal premultiplied channels, orientation, transparency, nearest
sizing and invalid outputs. `thumbnail_provider` loads the actual built DLL by
absolute path, calls its exports without registration, verifies class/COM/GDI
lifetime and limits, short stream reads, immutable cached requests, the original
text seed and three frozen glyph/color compositions. The GDI repeat loop checks
for increasing handle counts. No test touches registry associations, Explorer
or a thumbnail disk cache. Both additions await owner execution; there are 44
native tests. Preview, registration and installation remain unfinished.

The COM contracts follow Microsoft's
[GetThumbnail](https://learn.microsoft.com/en-us/windows/win32/api/thumbcache/nf-thumbcache-ithumbnailprovider-getthumbnail),
[Initialize](https://learn.microsoft.com/en-us/windows/win32/api/propsys/nf-propsys-iinitializewithstream-initialize)
and [stream-based thumbnail provider guidance](https://learn.microsoft.com/en-us/windows/win32/shell/building-thumbnail-providers).
Future registration must retain default process isolation.

GetObject normalizes DIBSECTION's reported height sign, so tests do not infer
orientation from that metadata. Raw bytes still match exact premultiplied BGRA;
logical top/bottom coordinates are additionally checked through a selected GDI
memory DC. A deliberate bottom-up DIB with the same literal storage rows must
appear reversed, proving that the test can detect an orientation regression.
See archived Microsoft [Q186586](https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/186/586.HTM).

### Asynchronous preview providers

The owner confirmed both thumbnail/bitmap tests pass. The same DLL now prepares
two preview classes with one implementation parameterized by the input limit:

| Class | CLSID | Input cap |
|---|---|---|
| Preview BIN | {9D7C10A3-535F-4AB4-8C72-C06A9B7D4531} | 500 bytes |
| Preview image | {9D7C10A4-535F-4AB4-8C72-C06A9B7D4531} | 1048576 bytes |

The interfaces are IPreviewHandler, IInitializeWithStream, IOleWindow,
IObjectWithSite and IPreviewHandlerVisuals, sharing one IUnknown. UI methods
belong to the creating apartment/thread and reject direct calls from another
thread. Future registration must select Apartment threading. Initialize stores
the source without I/O. Unload destroys the child, releases item resources and
permits reinitialization with a fresh SetWindow, as required by the preview
contract. Site identity and IPreviewHandlerFrame keyboard forwarding are kept
separate from the current item; no unnecessary accelerator table is created.

DoPreview creates a standard child STATIC with a scoped subclass and schedules
a Windows threadpool callback. IStream crosses apartments through COM marshaling;
the callback initializes MTA and owns decoding/font work. Sources with their own
STA marshaler may still execute stream calls in their originating apartment;
the handler never uses a raw cross-apartment interface pointer. A cancellation
adapter checks before each bounded stream operation. An in-progress stream call
or native decode is not forcibly interrupted. Unload cancels delivery and never
waits/joins. Each job has a unique message ticket; old HWND messages cannot
replace a new job's result. Unused marshal packets are released on the originating
apartment. A real loader reference is released by FreeLibraryWhenCallbackReturns
after callback return; COM object counts also cover queued/running tasks and
window contexts. No code performs worker/font/GDI initialization in DllMain.

Painting uses the same fitting and bitmap conversion as thumbnails. V4 display
views use a continuous aspect fit; legacy raster views prefer integer enlargement.
The view
composites straight RGBA over the host/system background using integer rounded
/255 products. For scaled v4 views it uses a cached display composition up to
512 pixels, with real glyph/vector drawing and nearest-sampled raster cells.
The exact logical-size image remains authoritative for 1:1 views; v3 retains
its original raster path. ResizeNearestTo honors the fit already rounded from
logical dimensions, preventing a second aspect fit from losing another pixel.
The cached DIB has its actual sampled dimensions and is drawn at 1:1 for reductions;
larger views stretch the cached 512-pixel surface through GDI, retaining the
detail limit without allocating a 4096-square CPU resize on every paint. Fonts and geometry are never
rendered inside WM_PAINT. Display work is bounded separately to 64 Mi pixels,
with 65536 nodes, 262144 control points, existing text budgets and at most one
512-square additional RGBA cache per object. Canonical decode budgets and wire
canvas dimensions remain unchanged.
The fitted image is centered; fitting bounds cap at 4096 per side, while actual
client coordinates determine centering. Rect dimensions are checked in 64-bit
arithmetic before window APIs. Zero-area views remain valid until resized.
Visual background changes rebuild the composite; system-color and DPI messages
invalidate GDI caches. Supplied fonts/text colors affect status labels, not the
decoded image. GetDpiForWindow is dynamically resolved with a 96-DPI fallback.
No controls or conversion/editor functions are added. Window-context shared
ownership protects callbacks if host reentry destroys the child during cleanup.

The `preview_provider` test loads the real DLL into a hidden test host. It checks
required interfaces/identity, sites/keys, invalid and overflowing rectangles,
foreign-thread rejection, frozen raster/composition pixels, nearest centering,
resize/downscale, host backgrounds and DPI invalidation. An agile event-controlled
stream proves that Unload returns during a blocked background read, reuse shows
only the new item, and workers/windows release DLL/GDI/USER resources. External
parent destruction and repeat error previews are covered. A watchdog releases
the controlled read on failure; CTest additionally limits the test to 60 seconds.
These additions await owner execution; there are 45 tests. Thumbnail tests rerun
because the shared class factory changed. Live Explorer focus/host behavior and
transactional installation remain pending.

References: Microsoft [building preview handlers](https://learn.microsoft.com/en-us/windows/win32/shell/building-preview-handlers),
[Unload/reinitialization](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ipreviewhandler-unload)
and [keyboard forwarding](https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ipreviewhandler-translateaccelerator).

### Registration, ownership and recovery

The owner confirmed asynchronous preview tests pass. Production registration is
prepared in the 64-bit HKLM view, requiring administrator rights. It sets only
the four component CLSIDs/InprocServer32/Apartment entries, their Approved list
values, preview entries in PreviewHandlers and the extension's two shellex slots.
Preview classes reference the standard native prevhost AppID
{6D2B5079-2F0B-48DD-AB7F-97CEC514D30B}. No extension ProgID/default, UserChoice,
open command, file icon or other program's values are changed. Per-user HKCU
overrides remain intact and can take precedence over machine registration.

DllRegisterServer selects both extensions. DllInstall accepts `all`,
`mcoimg-only` (empty means all), or the install-only `recover` selector;
the latter only rolls back an unfinished transaction. Disabling BIN restores its prior values without
removing image handlers. DllUnregisterServer removes the active installation.
The active module path prevents an old DLL's unregister from removing a newer
installation. Regsvr32 mode changes will use `/n /i:...` to avoid its default
DllRegisterServer call. Release installation commands in
[deployment.md](deployment.md) follow successful isolated and Release tests.

The model stores exact original types/raw bytes, distinguishing missing values
from present empty REG_NONE. Repeated registration/update preserves the first
backups. If a managed value no longer equals the last installed bytes/type, a
normal update preserves that third-party replacement. Uninstall/mode removal
restores only still-owned values. An explicit later BIN enable captures the
then-current BIN predecessors. Untracked own values without a journal are
rejected rather than inventing a backup. Orphan/corrupt state requires inspection;
the code never guesses by deleting registry trees.

The private HKLM `Software\MCOimg\ShellExtension` RegistrationJournal value is
a bounded versioned binary envelope. Before touching targets, it records a
complete undo journal and before/after changes. Journal writes are flushed.
Commit replaces it with the stable active state; uninstall removes the value.
In-process failures roll back in reverse order, including a failure reported
after a write/flush already persisted. If rollback cannot finish, the pending
journal remains for the next authorized registration/unregistration retry.
Recovery compares current values with each intended after-value and preserves
intervening third-party replacements. Corrupt/oversize/nested journals and paths
outside the fixed target allowlist are rejected. Journal size caps at 4 MiB,
individual native target reads at 1 MiB, and record counts at 128.

A bounded named mutex serializes this component's installers across sessions.
Optimistic reads before writes and before commit detect observed concurrent
changes; unrelated installers do not participate in this mutex, so this is not
an OS-wide atomic registry transaction. Production never recursively deletes
keys: empty containers may remain, preserving unrelated values/subkeys. A
successful operation calls SHChangeNotify(SHCNE_ASSOCCHANGED). The native DLL
does not purge caches or terminate Explorer; the package wrapper offers a restart
after registration as described below. Windows does not guarantee chaining
to the prior BIN handler after a rejected file; `mcoimg-only` avoids that slot.

`registration` injects failures at every read/write boundary, before and after
persistence, verifies rollback for install/uninstall and pending recovery after
persistent failure, and checks updates, stale DLLs, mode changes, foreign
replacements and corrupt/orphan state. Its native store round trip runs only
beneath a fresh HKCU test subtree and removes it afterward. It never uses the
production HKLM adapter or sends association notifications. Thumbnail tests
check new export presence and invalid selectors without valid registration
calls. Owner execution is pending; there are 46 native tests. A further
PowerShell deployment test is registered when Windows PowerShell is found.
Release installation and live Explorer acceptance remain.

### Deployment package

`installer/` supplies thin BAT wrappers and a Windows PowerShell 5.1 helper.
The wrappers choose the 64-bit host, without auto-elevation or changing the
machine execution policy. The install/remove helper requires an administrator
token and serializes its operations with a file lock in the installation root.
Status is read-only and requires no administrator token.

`MCOimgRegistrationInfo` exposes the validated native journal's module path,
pending flag and managed-value count through a bounded caller-owned buffer.
PowerShell loads only its explicitly selected x64 package DLL, resolves this
export, queries it and releases the module. It does not duplicate the journal
format or maintain an independent manifest. This reports journal state, not
whether the Shell selects the machine handler over per-user overrides.

Release DLLs are copied to `%ProgramFiles%\MCOimgShell\versions\<version>\`
with Inter-OFL.txt, Skia-LICENSE.txt and a version.json integrity manifest.
CMake project VERSION generates the DLL resource, initially 1.0.0. A changed
DLL must have a new version; conflicting same-version bytes are rejected.
Copies use temporary files, hash checks and non-overwriting moves. Unsupported
PE architecture, Debug metadata and reparse paths are rejected. Successful native
registration is re-queried before optional shell refresh and cleanup; native
registration failure retains files for recovery. Original registration backups
survive updates; no unregister gap is introduced.

The install wrapper then offers an explicit y/N restart of Explorer and prevhost.
Before stopping anything, the C# helper validates the desktop shell user/session
and medium integrity, duplicates its token with launch/adjustment handle rights,
prepares its environment, and validates a hidden fixed `cmd.exe /d /c exit 0`
launch before stopping hosts. No token groups or privileges are enabled. Each
process is checked on a held process handle; only the same user/session and the
two allowed names are accepted. Explorer restoration runs in finally using the
prepared normal-user token and waits up to ten seconds for the desktop shell
window. Module-local Stop error preference propagates .NET invocation failures,
even with an interactive Continue caller; a failed refresh cannot report success.
Refresh/cleanup errors are warnings after a committed
installation. Redirected input and -NoShellRestart skip the prompt and refresh.
The helper uses [DuplicateTokenEx](https://learn.microsoft.com/en-us/windows/win32/api/securitybaseapi/nf-securitybaseapi-duplicatetokenex)
and [CreateProcessWithTokenW](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-createprocesswithtokenw).

Uninstall queries the authoritative active path, performs pending recovery,
validates the managed path/hash and unregisters that exact DLL before attempting
file deletion. Cleanup protects active/bootstrap/referenced modules, validates
numbered manifests, and never recursively removes a directory. Hash-named
test installations are deliberately unsupported; remove the previous test
installation separately before installing numbered builds. Locked/read-only DLLs retain their notices. Reparse and unknown
content is retained. Cleanup runs after installation and uninstall. Uninstall retries cleanup even
with an empty journal, attempts every version, and fails if any folder remains.
It offers the same shell refresh after unregistering. No separate cleanup BAT
is shipped. No thumbnail cache purge occurs. Direct manual installations outside
this layout require manual unregister with their matching DLL.

`deployment` substitutes registration/refresh/cleanup operations and exercises
version collisions, copies, path/hash/PE guards, operation order and failure
retention. `cleanup` uses synthetic DLLs and injected registry lookups.
`shell_session` checks consent and failure restoration with injected operations,
then compiles the helper without invoking its native methods. Agent validation
is limited to static inspection; owner execution and live acceptance are pending.

Registration references: Microsoft [Shell extension registration](https://learn.microsoft.com/en-us/windows/win32/shell/reg-shell-exts)
and [preview handler registration](https://learn.microsoft.com/en-us/windows/win32/shell/how-to-register-a-preview-handler).
