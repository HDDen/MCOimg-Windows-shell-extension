// Portions adapted from Skia's SkGeometry.cpp, SkEdge.cpp, SkFDot6.h and
// SkEdgeClipper.cpp. Copyright 2006, 2009 The Android Open Source Project.
// Copyright (c) 2011 Google Inc. BSD-3-Clause; see third_party/skia/LICENSE.
#include "rendering/v4_dot_scan.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mcoimg {
namespace {
struct Point { float x, y; };
using Quad = std::array<Point, 3>;
struct Conic { Quad p; float weight; };

// Explicit floor division avoids relying on signed right shifts in C++17.
std::int64_t Down(std::int64_t value, unsigned bits) {
    const auto divisor = std::int64_t{1} << bits;
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}
Point Mix(Point a, Point b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
std::array<Quad, 2> Chop(Quad p, float t) {
    const auto a = Mix(p[0], p[1], t), b = Mix(p[1], p[2], t), m = Mix(a, b, t);
    return {{Quad{p[0], a, m}, Quad{m, b, p[2]}}};
}
bool UnitDivide(double numerator, double denominator, float& result) {
    if (numerator < 0) { numerator = -numerator; denominator = -denominator; }
    if (denominator == 0 || numerator == 0 || numerator >= denominator) return false;
    result = static_cast<float>(numerator / denominator);
    return result > 0 && result < 1;
}
bool Crossing(float c0, float c1, float c2, float target, float& t) {
    const float a = c0 - c1 - c1 + c2, b = 2 * (c1 - c0), c = c0 - target;
    if (a == 0) return UnitDivide(-c, b, t);
    const double discriminant = static_cast<double>(b) * b - 4 * static_cast<double>(a) * c;
    if (discriminant < 0) return false;
    const double root = std::sqrt(discriminant);
    const double q = b < 0 ? -(static_cast<double>(b) - root) * 0.5 : -(static_cast<double>(b) + root) * 0.5;
    float first = 0, second = 0;
    const bool has_first = UnitDivide(q, a, first), has_second = UnitDivide(c, q, second);
    if (!has_first && !has_second) return false;
    t = has_first && has_second ? std::min(first, second) : has_first ? first : second;
    return true;
}
struct QuadPieces { std::array<Quad, 2> curves; unsigned count; };
QuadPieces MonotonicPieces(Quad p, bool x_axis) {
    auto coordinate = [x_axis](Point& point) -> float& { return x_axis ? point.x : point.y; };
    const float a = coordinate(p[0]), b = coordinate(p[1]), c = coordinate(p[2]);
    const float ab = a - b;
    float bc = b - c;
    if (ab < 0) bc = -bc;
    if (ab == 0 || bc < 0) {
        // Even a nearly flat endpoint must follow the extrema path before
        // fixed-point setup: a tiny control-point overshoot can change a pixel.
        const float denominator = a - b - b + c;
        float t = 0;
        if (UnitDivide(ab, denominator, t)) {
            auto parts = Chop(p, t);
            coordinate(parts[0][1]) = coordinate(parts[0][2]);
            coordinate(parts[1][1]) = coordinate(parts[0][2]);
            return {parts, 2};
        }
        coordinate(p[1]) = std::abs(a - b) < std::abs(b - c) ? a : c;
    }
    return {{p, p}, 1};
}
class Scan {
public:
    explicit Scan(Size size, V4RasterEvents* events = nullptr, std::size_t* remaining = nullptr)
        : size_(size), events_(events), remaining_(remaining) {
        rows.fill({static_cast<int>(size.width), 0});
    }
    void Segment(std::int64_t ax, std::int64_t ay, std::int64_t bx, std::int64_t by, int winding = 1) {
        // Inputs are 16.16. Quantize to 26.6 before slope setup.
        const auto x0 = Down(ax, 10), x1 = Down(bx, 10);
        const auto y0 = Down(ay, 10), y1 = Down(by, 10);
        const auto top = Down(y0 + 32, 6), bottom = Down(y1 + 32, 6);
        if (top == bottom) return;
        if (top > bottom) throw DecodeError("Nonmonotonic dot edge");
        const auto slope = ((x1 - x0) * 65536) / (y1 - y0);
        const auto dy = top * 64 + 32 - y0;
        auto x = (x0 + Down(slope * dy, 16)) * 1024;
        for (auto y = top; y < bottom; ++y, x += slope) {
            if (y < 0 || y >= size_.height) continue;
            if (events_) {
                if (!*remaining_) throw DecodeError("Curve intersection budget exceeded");
                --*remaining_;
                (*events_)[static_cast<std::size_t>(y)].push_back({x, winding});
                continue;
            }
            const auto boundary = static_cast<int>(Down(x + 32768, 16));
            auto& row = rows[static_cast<std::size_t>(y)];
            row.first = std::min(row.first, boundary);
            row.second = std::max(row.second, boundary);
        }
    }
    void Vertical(float x, float y0, float y1, int winding = 1) {
        if (y0 > y1) std::swap(y0, y1);
        Segment(static_cast<int>(x * 64) * 1024LL, static_cast<int>(y0 * 64) * 1024LL,
                static_cast<int>(x * 64) * 1024LL, static_cast<int>(y1 * 64) * 1024LL, winding);
    }
    void Quadratic(Quad p, int winding = 0) {
        if (!winding) winding = p[0].y > p[2].y ? -1 : 1;
        if (p[0].y > p[2].y) std::swap(p[0], p[2]);
        const auto x0 = static_cast<int>(p[0].x * 64), y0 = static_cast<int>(p[0].y * 64);
        const auto x1 = static_cast<int>(p[1].x * 64), y1 = static_cast<int>(p[1].y * 64);
        const auto x2 = static_cast<int>(p[2].x * 64), y2 = static_cast<int>(p[2].y * 64);
        if (Down(y0 + 32, 6) == Down(y2 + 32, 6)) return;
        if (y0 > y1 || y1 > y2) throw DecodeError("Nonmonotonic dot quadratic");
        const auto dx = std::abs(Down(2 * x1 - x0 - x2, 2));
        const auto dy = std::abs(Down(2 * y1 - y0 - y2, 2));
        auto distance = (std::max(dx, dy) + std::min(dx, dy) / 2 + 4) / 8;
        unsigned bits = 0;
        for (; distance; distance /= 2) ++bits;
        const unsigned shift = std::clamp(bits / 2, 1u, 6u);
        const auto ax = (x0 - 2 * x1 + x2) * 512LL, ay = (y0 - 2 * y1 + y2) * 512LL;
        auto vx = (x1 - x0) * 1024LL + Down(ax, shift);
        auto vy = (y1 - y0) * 1024LL + Down(ay, shift);
        const auto ddx = Down(ax, shift - 1), ddy = Down(ay, shift - 1);
        std::int64_t x = x0 * 1024LL, y = y0 * 1024LL;
        for (unsigned step = 1; step <= (1u << shift); ++step) {
            const auto next_x = step == (1u << shift) ? x2 * 1024LL : x + Down(vx, shift - 1);
            const auto next_y = step == (1u << shift) ? y2 * 1024LL : y + Down(vy, shift - 1);
            Segment(x, y, next_x, next_y, winding);
            x = next_x; y = next_y; vx += ddx; vy += ddy;
        }
    }
    void Clipped(Quad p) {
        const int winding = p[0].y > p[2].y ? -1 : 1;
        if (p[0].y > p[2].y) std::swap(p[0], p[2]);
        const float bottom = static_cast<float>(size_.height), right = static_cast<float>(size_.width);
        if (p[2].y <= 0 || p[0].y >= bottom) return;
        float t = 0;
        if (p[0].y < 0) {
            if (Crossing(p[0].y, p[1].y, p[2].y, 0, t)) {
                p = Chop(p, t)[1]; p[0].y = 0; p[1].y = std::max(p[1].y, 0.f);
            } else { for (auto& point : p) point.y = std::max(point.y, 0.f); }
        }
        if (p[2].y > bottom) {
            if (Crossing(p[0].y, p[1].y, p[2].y, bottom, t)) {
                p = Chop(p, t)[0]; p[2].y = bottom; p[1].y = std::min(p[1].y, bottom);
            } else { for (auto& point : p) point.y = std::min(point.y, bottom); }
        }
        if (p[0].x > p[2].x) std::swap(p[0], p[2]);
        if (p[2].x <= 0) { Vertical(0, p[0].y, p[2].y, winding); return; }
        if (p[0].x >= right) { Vertical(right, p[0].y, p[2].y, winding); return; }
        if (p[0].x < 0) {
            if (!Crossing(p[0].x, p[1].x, p[2].x, 0, t)) { Vertical(0, p[0].y, p[2].y, winding); return; }
            const auto parts = Chop(p, t);
            Vertical(0, p[0].y, parts[0][2].y, winding);
            p = parts[1]; p[0].x = 0; p[1].x = std::max(p[1].x, 0.f);
        }
        if (p[2].x > right) {
            if (Crossing(p[0].x, p[1].x, p[2].x, right, t)) {
                auto parts = Chop(p, t);
                parts[0][1].x = std::min(parts[0][1].x, right); parts[0][2].x = right;
                Quadratic(parts[0], winding); Vertical(right, parts[0][2].y, parts[1][2].y, winding);
                return;
            }
            p[1].x = std::min(p[1].x, right); p[2].x = std::min(p[2].x, right);
        }
        Quadratic(p, winding);
    }
    void ConicParts(Conic conic, unsigned level, bool clip, bool preserve_dot_order = true) {
        if (!level) {
            const auto y_parts = MonotonicPieces(conic.p, false);
            for (unsigned y_index = 0; y_index < y_parts.count; ++y_index) {
                if (!clip) { Quadratic(y_parts.curves[y_index]); continue; }
                const auto x_parts = MonotonicPieces(y_parts.curves[y_index], true);
                for (unsigned x_index = 0; x_index < x_parts.count; ++x_index)
                    Clipped(x_parts.curves[x_index]);
            }
            return;
        }
        const float scale = 1.f / (1.f + conic.weight);
        const float ws = conic.weight * scale;
        const auto p = conic.p;
        Point a{p[0].x * scale + p[1].x * ws, p[0].y * scale + p[1].y * ws};
        Point b{p[1].x * ws + p[2].x * scale, p[1].y * ws + p[2].y * scale};
        Point middle{0.5f * (p[0].x * scale) + p[1].x * ws + 0.5f * (p[2].x * scale),
                     0.5f * (p[0].y * scale) + p[1].y * ws + 0.5f * (p[2].y * scale)};
        if (preserve_dot_order) {
            // Preserve the accepted circle subdivision arithmetic unchanged.
            middle.y = std::clamp(middle.y, std::min(p[0].y, p[2].y), std::max(p[0].y, p[2].y));
            a.y = std::clamp(a.y, std::min(p[0].y, middle.y), std::max(p[0].y, middle.y));
            b.y = std::clamp(b.y, std::min(middle.y, p[2].y), std::max(middle.y, p[2].y));
        } else if ((p[0].y - p[1].y) * (p[2].y - p[1].y) <= 0) {
            // A rotated quarter-conic need not be monotonic. Only repair
            // subdivision roundoff when the original control lies between ends.
            if ((p[0].y - middle.y) * (p[2].y - middle.y) > 0)
                middle.y = std::abs(middle.y - p[0].y) < std::abs(middle.y - p[2].y) ? p[0].y : p[2].y;
            if ((p[0].y - a.y) * (middle.y - a.y) > 0) a.y = p[0].y;
            if ((middle.y - b.y) * (p[2].y - b.y) > 0) b.y = p[2].y;
        }
        const float weight = std::sqrt(0.5f + conic.weight * 0.5f);
        ConicParts({Quad{p[0], a, middle}, weight}, level - 1, clip, preserve_dot_order);
        ConicParts({Quad{middle, b, p[2]}, weight}, level - 1, clip, preserve_dot_order);
    }
    DotRows rows;
private:
    Size size_;
    V4RasterEvents* events_;
    std::size_t* remaining_;
};
}
namespace {
V4RasterRuns CurveContours(const std::array<const std::vector<V4CurveEdge>*, 2>& contours, Size canvas, V4WindingLimits limits) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256 ||
        limits.points > 262144 || limits.events > 1048576)
        throw DecodeError("Invalid curve contour dimensions/budget");
    auto same = [](V4RasterPoint a, V4RasterPoint b) { return a.x == b.x && a.y == b.y; };
    std::size_t count = 0;
    float left = 4096, right = -4096, top = 4096, bottom = -4096;
    for (const auto contour : contours) {
        if (!contour) continue;
        const auto& edges = *contour;
        if (edges.size() > limits.points / 3 - count) throw DecodeError("Curve contour point budget exceeded");
        count += edges.size();
        for (std::size_t i = 0; i < edges.size(); ++i) {
            const auto& edge = edges[i];
            if (!same(edge.points[2], edges[(i + 1) % edges.size()].points[0]))
                throw DecodeError("Disconnected curve contour");
            for (const auto p : edge.points) {
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::abs(p.x) > 4096 || std::abs(p.y) > 4096)
                    throw DecodeError("Invalid curve contour coordinates");
                left = std::min(left, p.x); right = std::max(right, p.x);
                top = std::min(top, p.y); bottom = std::max(bottom, p.y);
            }
        }
    }
    if (!count) return {};
    constexpr double bias = 0.5 + 1.5 / 64;
    const bool clip = std::ceil(static_cast<double>(left) - bias) < 0 ||
        std::ceil(static_cast<double>(top) - bias) < 0 ||
        std::floor(static_cast<double>(right) + bias) > canvas.width ||
        std::floor(static_cast<double>(bottom) + bias) > canvas.height;
    V4RasterEvents events;
    auto remaining = limits.events;
    Scan scan(canvas, &events, &remaining);
    for (const auto contour : contours) {
        if (!contour) continue;
        for (const auto& edge : *contour) {
            if (!edge.quadratic) {
                AppendV4LineEvents(edge.points[0], edge.points[2], canvas, clip, events, remaining);
                continue;
            }
            const Quad quad{{Point{edge.points[0].x, edge.points[0].y}, Point{edge.points[1].x, edge.points[1].y},
                             Point{edge.points[2].x, edge.points[2].y}}};
            scan.ConicParts({quad, 1.f}, 0, clip);
        }
    }
    return ResolveV4Winding(events, canvas);
}
}
V4RasterRuns ScanV4CurveContour(const std::vector<V4CurveEdge>& edges, Size canvas, V4WindingLimits limits) {
    return CurveContours({{&edges, nullptr}}, canvas, limits);
}
V4RasterRuns ScanV4CurveContours(const std::array<std::vector<V4CurveEdge>, 2>& contours, Size canvas, V4WindingLimits limits) {
    return CurveContours({{&contours[0], &contours[1]}}, canvas, limits);
}
DotRows ScanV4Dot(V4Point origin, unsigned diameter, Size canvas) {
    if (diameter < 1 || diameter > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid dot scan dimensions");
    if (origin.x < -32 || origin.x > 287 || origin.y < -32 || origin.y > 287)
        throw DecodeError("Invalid dot scan origin");
    const float x = static_cast<float>(origin.x) + 0.5f, y = static_cast<float>(origin.y) + 0.5f;
    const float radius = static_cast<float>(diameter) * 0.5f;
    Scan scan(canvas);
    const bool clip = x - radius < 0 || y - radius < 0 || x + radius > canvas.width || y + radius > canvas.height;
    constexpr float weight = 0.7071067811865475244f;
    const float k = (weight - 1.f) / (4.f * (2.f + (weight - 1.f)));
    const float error_x = k * radius;
    float error = std::sqrt(error_x * error_x + error_x * error_x);
    unsigned level = 0;
    while (level < 5 && error > 0.25f) { error *= 0.25f; ++level; }
    const std::array<Point, 4> endpoints{{{x + radius, y}, {x, y + radius}, {x - radius, y}, {x, y - radius}}};
    const std::array<Point, 4> controls{{{x + radius, y + radius}, {x - radius, y + radius},
                                       {x - radius, y - radius}, {x + radius, y - radius}}};
    for (unsigned i = 0; i < 4; ++i)
        scan.ConicParts({Quad{endpoints[i], controls[i], endpoints[(i + 1) % 4]}, weight}, level, clip);
    for (auto& row : scan.rows) {
        row.first = std::clamp(row.first, 0, static_cast<int>(canvas.width));
        row.second = std::clamp(row.second, 0, static_cast<int>(canvas.width));
        if (row.first >= row.second) row = {0, 0};
    }
    return scan.rows;
}
DotRows ScanV4OvalFill(const std::array<V4RasterPoint, 4>& endpoints,
                     const std::array<V4RasterPoint, 4>& controls, Size canvas) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid oval fill dimensions");
    float left = endpoints[0].x, right = left, top = endpoints[0].y, bottom = top;
    for (const auto& points : {endpoints, controls}) {
        for (const auto p : points) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::abs(p.x) > 1024 || std::abs(p.y) > 1024)
                throw DecodeError("Invalid oval fill coordinates");
            left = std::min(left, p.x); right = std::max(right, p.x);
            top = std::min(top, p.y); bottom = std::max(bottom, p.y);
        }
    }
    constexpr double bias = 0.5 + 1.5 / 64;
    const bool clip = std::ceil(static_cast<double>(left) - bias) < 0 ||
        std::ceil(static_cast<double>(top) - bias) < 0 ||
        std::floor(static_cast<double>(right) + bias) > canvas.width ||
        std::floor(static_cast<double>(bottom) + bias) > canvas.height;
    constexpr float weight = 0.7071067811865475244f;
    constexpr float k = (weight - 1.f) / (4.f * (2.f + (weight - 1.f)));
    Scan scan(canvas);
    for (unsigned i = 0; i < 4; ++i) {
        const auto start = endpoints[i], control = controls[i], end = endpoints[(i + 1) % 4];
        const float ex = k * (start.x - 2 * control.x + end.x);
        const float ey = k * (start.y - 2 * control.y + end.y);
        float error = std::sqrt(ex * ex + ey * ey);
        unsigned level = 0;
        while (level < 5 && error > 0.25f) { error *= 0.25f; ++level; }
        scan.ConicParts({Quad{Point{start.x, start.y}, Point{control.x, control.y}, Point{end.x, end.y}}, weight},
                        level, clip, false);
    }
    for (auto& row : scan.rows) {
        row.first = std::clamp(row.first, 0, static_cast<int>(canvas.width));
        row.second = std::clamp(row.second, 0, static_cast<int>(canvas.width));
        if (row.first >= row.second) row = {0, 0};
    }
    return scan.rows;
}
DotRows ScanV4QuadraticFill(const std::array<V4RasterPoint, 3>& points, Size canvas) {
    if (canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256)
        throw DecodeError("Invalid quadratic fill dimensions");
    Quad curve;
    float left = points[0].x, right = left, top = points[0].y, bottom = top;
    for (unsigned i = 0; i < 3; ++i) {
        const auto p = points[i];
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::abs(p.x) > 1024 || std::abs(p.y) > 1024)
            throw DecodeError("Invalid quadratic fill coordinates");
        curve[i] = {p.x, p.y};
        left = std::min(left, p.x); right = std::max(right, p.x);
        top = std::min(top, p.y); bottom = std::max(bottom, p.y);
    }
    constexpr double bias = 0.5 + 1.5 / 64;
    const bool clip = std::ceil(static_cast<double>(left) - bias) < 0 ||
        std::ceil(static_cast<double>(top) - bias) < 0 ||
        std::floor(static_cast<double>(right) + bias) > canvas.width ||
        std::floor(static_cast<double>(bottom) + bias) > canvas.height;
    Scan scan(canvas);
    scan.ConicParts({curve, 1.f}, 0, clip);
    const auto chord = ScanV4ClosingEdge(points[2], points[0], canvas, clip);
    for (unsigned y = 0; y < canvas.height; ++y) {
        auto& row = scan.rows[y];
        row.first = std::clamp(std::min(row.first, chord[y].first), 0, static_cast<int>(canvas.width));
        row.second = std::clamp(std::max(row.second, chord[y].second), 0, static_cast<int>(canvas.width));
        if (row.first >= row.second) row = {0, 0};
    }
    return scan.rows;
}
}
