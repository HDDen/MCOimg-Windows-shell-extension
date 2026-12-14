// Line-only closed miter stroking adapted from SkStroke.cpp/SkStrokerPriv.cpp.
// Copyright 2006 The Android Open Source Project; BSD-3-Clause.
// See third_party/skia/LICENSE and README.md.
#include "rendering/v4_miter.h"
#include "decoder/bit_reader.h"
#include <algorithm>
#include <cmath>

namespace mcoimg {
namespace {
using Point = V4RasterPoint;
using Contour = std::vector<Point>;
Point Add(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point Subtract(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point Scale(Point a, float scale) { return {a.x * scale, a.y * scale}; }
Point Negate(Point a) { return {-a.x, -a.y}; }
Point SetLength(Point a, float length) {
    const double magnitude = std::sqrt(static_cast<double>(a.x) * a.x + static_cast<double>(a.y) * a.y);
    if (!magnitude) return {0, 0};
    const double scale = length / magnitude;
    return {static_cast<float>(a.x * scale), static_cast<float>(a.y * scale)};
}
Point UnitNormal(Point a, Point b) {
    const auto unit = SetLength(Subtract(b, a), 1);
    return {unit.y, -unit.x};
}
void Append(Contour& contour, Point point, std::size_t* remaining) {
    if (remaining) {
        if (!*remaining) throw DecodeError("Expanded stroke point budget exceeded");
        --*remaining;
    }
    contour.push_back(point);
}
void Join(Contour& raw_outer, Contour& raw_inner, Point before, Point pivot, Point after, float radius,
          std::size_t* remaining = nullptr) {
    const float dot = before.x * after.x + before.y * after.y;
    constexpr float epsilon = 1.f / 4096;
    if (dot >= 0 && std::abs(1.f - dot) <= epsilon) return;
    Contour* outer = &raw_outer;
    Contour* inner = &raw_inner;
    bool bevel = dot < 0 && std::abs(1.f + dot) <= epsilon;
    if (!bevel) {
        const bool ccw = !(before.x * after.y > before.y * after.x);
        if (ccw) { std::swap(outer, inner); before = Negate(before); after = Negate(after); }
        Point middle{};
        if (dot == 0) {
            middle = Scale(Add(before, after), radius);
        } else {
            const float sine = std::sqrt((1.f + dot) / 2.f);
            bevel = sine < 0.25f; // Default SkPaint miter limit is 4.
            if (!bevel) {
                if (dot < 0) {
                    middle = {after.y - before.y, before.x - after.x};
                    if (ccw) middle = Negate(middle);
                } else middle = Add(before, after);
                middle = SetLength(middle, radius / sine);
            }
        }
        if (!bevel) outer->back() = Add(pivot, middle);
    }
    after = Scale(after, radius);
    if (bevel) Append(*outer, Add(pivot, after), remaining);
    // Keep the pivot detour used by Skia to avoid inner-edge leakage when
    // the stroke radius is larger than a source segment.
    Append(*inner, pivot, remaining);
    Append(*inner, Subtract(pivot, after), remaining);
}
bool Same(Point a, Point b) { return a.x == b.x && a.y == b.y; }
void Cap(Contour& outer, Point pivot, Point normal, std::size_t& remaining) {
    const Point parallel{-normal.y, normal.x};
    outer.back() = Add(Add(pivot, normal), parallel);
    Append(outer, Add(Subtract(pivot, normal), parallel), &remaining);
}
}
V4RasterRuns StrokeV4ClosedQuad(const std::array<V4RasterPoint, 4>& corners, unsigned width, Size canvas) {
    if (width < 1 || width > 256) throw DecodeError("Invalid closed stroke width");
    for (const auto point : corners)
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 1024 || std::abs(point.y) > 1024)
            throw DecodeError("Invalid closed stroke coordinates");
    const float radius = static_cast<float>(width) * 0.5f;
    std::array<Point, 4> normals;
    for (unsigned i = 0; i < 4; ++i) {
        normals[i] = UnitNormal(corners[i], corners[(i + 1) % 4]);
        if (normals[i].x == 0 && normals[i].y == 0) throw DecodeError("Duplicate closed stroke corners");
    }
    Contour outer{Add(corners[0], Scale(normals[0], radius))};
    Contour inner{Subtract(corners[0], Scale(normals[0], radius))};
    for (unsigned i = 0; i < 4; ++i) {
        if (i) Join(outer, inner, normals[i - 1], corners[i], normals[i], radius);
        const auto offset = Scale(normals[i], radius);
        outer.push_back(Add(corners[(i + 1) % 4], offset));
        inner.push_back(Subtract(corners[(i + 1) % 4], offset));
    }
    Join(outer, inner, normals[3], corners[0], normals[0], radius);
    std::reverse(inner.begin(), inner.end());
    return ScanV4WindingContours({outer, inner}, canvas);
}
V4RasterRuns StrokeV4Polyline(const std::vector<V4RasterPoint>& points, bool closed, unsigned width, Size canvas,
                             V4WindingLimits limits) {
    if (width < 1 || width > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid polyline stroke dimensions");
    if (points.size() < (closed ? 3u : 2u) || points.size() > 262144 || limits.points > 262144 || limits.events > 1048576)
        throw DecodeError("Invalid polyline stroke resource limits");
    Contour vertices;
    vertices.reserve(points.size());
    for (const auto point : points) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 1024 || std::abs(point.y) > 1024)
            throw DecodeError("Invalid polyline stroke coordinates");
        if (vertices.empty() || !Same(vertices.back(), point)) vertices.push_back(point);
    }
    // At identity scale, the source integer vertices are either equal or at
    // least one pixel apart. Only adjacent duplicates need the teeny-line skip.
    if (vertices.size() == 1) {
        // SkStroke leaves an empty closed contour for done() to cap as a
        // zero-length line, instead of closing its empty outer/inner paths.
        closed = false;
        vertices.push_back(vertices.front());
    } else if (closed && !Same(vertices.front(), vertices.back())) {
        vertices.push_back(vertices.front());
    }
    const float radius = static_cast<float>(width) * 0.5f;
    auto first = UnitNormal(vertices[0], vertices[1]);
    if (first.x == 0 && first.y == 0) first = {1, 0};
    auto previous = first;
    auto remaining = limits.points;
    Contour outer, inner;
    Append(outer, Add(vertices[0], Scale(first, radius)), &remaining);
    Append(inner, Subtract(vertices[0], Scale(first, radius)), &remaining);
    for (std::size_t i = 1; i < vertices.size(); ++i) {
        auto normal = UnitNormal(vertices[i - 1], vertices[i]);
        if (normal.x == 0 && normal.y == 0) normal = {1, 0};
        if (i > 1) Join(outer, inner, previous, vertices[i - 1], normal, radius, &remaining);
        const auto offset = Scale(normal, radius);
        Append(outer, Add(vertices[i], offset), &remaining);
        Append(inner, Subtract(vertices[i], offset), &remaining);
        previous = normal;
    }
    if (closed) {
        Join(outer, inner, previous, vertices[0], first, radius, &remaining);
        std::reverse(inner.begin(), inner.end());
    } else {
        Cap(outer, vertices.back(), Scale(previous, radius), remaining);
        // ReversePathTo skips the inner endpoint already extended by the cap.
        inner.pop_back(); ++remaining;
        while (!inner.empty()) {
            const auto point = inner.back(); inner.pop_back(); ++remaining;
            Append(outer, point, &remaining);
        }
        Cap(outer, vertices[0], Negate(Scale(first, radius)), remaining);
    }
    std::array<Contour, 2> contours{{std::move(outer), std::move(inner)}};
    return ScanV4WindingContours(contours, canvas, limits);
}
}
