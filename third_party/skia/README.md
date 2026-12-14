# Adapted rasterization routines

`src/rendering/v4_dot_scan.cpp` adapts the scalar circle-conic subdivision,
monotonic quadratic clipping and fixed-point quadratic edge setup described in
Skia's `src/core/SkGeometry.cpp`, `SkEdge.cpp`, `SkEdgeClipper.cpp` and `SkFDot6.h`.
No Skia library, GPU backend or Flutter runtime is linked.

The ellipse extension also follows `SkGeometry.cpp`'s conditional Y-order
repair for subdivided nonmonotonic conics and `SkMatrix.cpp`/`SkScalar.h`'s
float rotation, sine/cosine zero snapping and affine mapping. The old circle
entry keeps its previously accepted arithmetic. Flutter's Canvas rotation
recording is consulted for its float radians-to-degrees boundary; no Flutter
runtime or source is bundled.

`src/rendering/v4_line.cpp` adapts square-cap contour construction from
`SkStroke.cpp`/`SkStrokerPriv.cpp`, point normalization from `SkPoint.cpp`,
edge clipping from `SkLineClipper.cpp` and fixed-point setup from `SkEdge.cpp`.
It retains contour arithmetic order, positive-width non-AA stroke geometry
and conservative bounds when choosing geometric clipping.

`src/rendering/v4_miter.cpp` adapts the line-only closed contour and miter join
rules from `SkStroke.cpp`/`SkStrokerPriv.cpp`, including inner pivot detours and
the default miter limit 4. The winding-event mode in `v4_line.cpp` preserves
directed clipped edges and uses nonzero winding intervals; it shares the
already validated convex edge setup without changing its default mode.

The polyline extension follows SkStroke's adjacent-duplicate handling and
SquareCapper's endpoint arithmetic for open paths. Empty closed contours use
the same zero-length square-cap behavior as SkStroke::strokePath's ZERO_LENGTH
branch. Expanded point budgets are checked before append, and open inner
contours are transferred in reverse order before the start cap is applied.

`v4_quad_stroke.cpp` follows the quadratic-only offset fitting path in
`SkStroke.cpp`: tangent intersection, midpoint/ray error checks, unit quadratic
roots, bounded subdivision and square caps with curve endpoint preservation.
Its point evaluation follows `SkGeometry.cpp`/`SkGeometry.h`. Directed quadratic
events reuse the previously adapted edge walker; line/curve events share a
nonzero-winding resolver. Closed waves follow SkPath iteration's implicit
closing line and SkStroke's closure flags. Joins preserve preceding line/curve
endpoint behavior, default miter limit 4, bevel fallback and inner pivot detours
from `SkStrokerPriv.cpp`; both contours share one winding fill.

The conic extension follows `SkGeometry.cpp`/`SkGeometry.h` rational point and
tangent evaluation and SkStroke's conic-to-offset-quadratic fitting. It shares
the accepted range subdivision and error tests, with rotation resolution scale
from `SkMatrix.cpp`. `SkDraw.cpp`/`SkPathUtils.cpp` establish the local-stroke then
canvas-transform ordering. Existing wave arithmetic retains its original
identity-scale tolerance; both ellipse contours are mapped after offset fitting.

Sources consulted on 2026-12-12:

- https://raw.githubusercontent.com/google/skia/main/src/core/SkGeometry.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkGeometry.h
- https://raw.githubusercontent.com/google/skia/main/src/core/SkPath.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkEdge.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkEdgeClipper.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkFDot6.h
- https://raw.githubusercontent.com/google/skia/main/src/core/SkStroke.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkStrokerPriv.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkPoint.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkLineClipper.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkMatrix.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkDraw.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkPathUtils.cpp
- https://raw.githubusercontent.com/google/skia/main/include/core/SkScalar.h
- https://raw.githubusercontent.com/google/skia/main/modules/skparagraph/src/ParagraphImpl.cpp
- https://raw.githubusercontent.com/google/skia/main/modules/skparagraph/src/Run.h
- https://raw.githubusercontent.com/google/skia/main/modules/skparagraph/src/TextLine.cpp
- https://raw.githubusercontent.com/google/skia/main/modules/skparagraph/src/TextLine.h
- https://raw.githubusercontent.com/google/skia/main/modules/skparagraph/src/TextWrapper.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkGlyph.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkGlyphRunPainter.cpp
- https://raw.githubusercontent.com/google/skia/main/src/ports/SkScalerContext_win_dw.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkConvertPixels.cpp
- https://raw.githubusercontent.com/google/skia/main/src/opts/SkRasterPipeline_opts.h
- https://raw.githubusercontent.com/google/skia/main/src/core/SkColorData.h
- https://raw.githubusercontent.com/google/skia/main/src/core/SkMaskGamma.cpp
- https://raw.githubusercontent.com/google/skia/main/src/core/SkScalerContext.h
- https://raw.githubusercontent.com/google/skia/main/src/core/SkScalerContext.cpp
- https://raw.githubusercontent.com/google/skia/main/include/core/SkTypes.h
- https://raw.githubusercontent.com/google/skia/main/BUILD.gn
- https://raw.githubusercontent.com/flutter/engine/main/lib/ui/painting/canvas.cc

These are source references, not a claim that the owner's Flutter binary uses
the same Skia revision. Acceptance requires byte-exact comparison against the
previously frozen Dart RGBA corpus. Preserve `LICENSE` in binary distribution
materials when the Shell package is implemented.


The installed Flutter SDK DEPS points to Skia
`8df24be66531469e576a806749a0202ae26b8d08`. Word lookahead and stretch positions
were checked against that revision, rather than assuming current mainline:

- https://raw.githubusercontent.com/google/skia/8df24be66531469e576a806749a0202ae26b8d08/modules/skparagraph/src/TextWrapper.cpp
- https://raw.githubusercontent.com/google/skia/8df24be66531469e576a806749a0202ae26b8d08/modules/skparagraph/src/TextWrapper.h
- https://raw.githubusercontent.com/google/skia/8df24be66531469e576a806749a0202ae26b8d08/modules/skparagraph/src/Run.cpp

Unicode boundaries use the system Windows ICU C API, loaded dynamically from
System32 with no shipped ICU binary. Platform API availability is documented at
https://learn.microsoft.com/en-us/windows/win32/intl/international-components-for-unicode--icu-
The frozen owner RGBA/layout corpora remain the conformance authority.
