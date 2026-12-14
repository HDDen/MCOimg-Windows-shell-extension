// Quadratic/conic offset fitting and square caps adapted from SkStroke.cpp,
// SkGeometry.cpp and SkStrokerPriv.cpp. Copyright 2006 The Android Open Source
// Project. BSD-3-Clause; see third_party/skia/LICENSE and README.md.
#include "rendering/v4_quad_stroke.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace mcoimg {
namespace {
using Point = V4RasterPoint;
using Quad = std::array<Point, 3>;
struct Conic { Quad points; float weight; };
Point Add(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point Sub(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point Scale(Point a, float s) { return {a.x * s, a.y * s}; }
float Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
float Cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }
float DistanceSquared(Point a, Point b) { const auto v = Sub(a, b); return Dot(v, v); }
bool Same(Point a, Point b) { return a.x == b.x && a.y == b.y; }
bool Finite(Point a) { return std::isfinite(a.x) && std::isfinite(a.y); }
bool SetLength(Point& p, float length) {
    const double magnitude = std::sqrt(static_cast<double>(p.x) * p.x + static_cast<double>(p.y) * p.y);
    if (magnitude == 0 || !std::isfinite(magnitude)) return false;
    const double scale = length / magnitude;
    p = {static_cast<float>(p.x * scale), static_cast<float>(p.y * scale)};
    return Finite(p) && !Same(p, {0, 0});
}
Point UnitNormal(Point a, Point b) {
    auto v = Sub(b, a);
    if (!SetLength(v, 1)) throw DecodeError("Degenerate quadratic tangent");
    return {v.y, -v.x};
}
Point Evaluate(const Quad& q, float t) {
    const auto a = Add(Sub(q[2], Scale(q[1], 2)), q[0]);
    const auto b = Scale(Sub(q[1], q[0]), 2);
    return Add(Scale(Add(Scale(a, t), b), t), q[0]);
}
Point Tangent(const Quad& q, float t) {
    if ((t == 0 && Same(q[0], q[1])) || (t == 1 && Same(q[1], q[2]))) return Sub(q[2], q[0]);
    const auto b = Sub(q[1], q[0]), a = Sub(Sub(q[2], q[1]), b);
    const auto v = Add(Scale(a, t), b);
    return Add(v, v);
}
struct Ray { Point offset, tangent, curve; };
Ray Project(const Quad& q, float t, float radius, int side) {
    auto v = Tangent(q, t);
    if (Same(v, {0, 0})) v = Sub(q[2], q[0]);
    if (!SetLength(v, radius)) v = {radius, 0};
    const auto p = Evaluate(q, t);
    const float sign = static_cast<float>(side);
    return {{p.x + sign * v.y, p.y - sign * v.x}, v, p};
}
Ray Project(const Conic& conic, float t, float radius, int side) {
    const auto& q = conic.points;
    const float w = conic.weight;
    const auto weighted = Scale(q[1], w);
    const auto a = Add(Sub(q[2], Scale(weighted, 2)), q[0]);
    const auto b = Scale(Sub(weighted, q[0]), 2);
    const auto numerator = Add(Scale(Add(Scale(a, t), b), t), q[0]);
    const float denominator_b = 2 * (w - 1), denominator_a = -denominator_b;
    const float denominator = (denominator_a * t + denominator_b) * t + 1;
    const Point p{numerator.x / denominator, numerator.y / denominator};
    const auto p20 = Sub(q[2], q[0]), p10 = Sub(q[1], q[0]);
    const auto tc = Scale(p10, w), ta = Sub(Scale(p20, w), p20), tb = Sub(Sub(p20, tc), tc);
    auto v = Add(Scale(Add(Scale(ta, t), tb), t), tc);
    if ((t == 0 && Same(q[0], q[1])) || (t == 1 && Same(q[1], q[2])) || Same(v, {0, 0})) v = p20;
    if (!SetLength(v, radius)) v = {radius, 0};
    const float sign = static_cast<float>(side);
    return {{p.x + sign * v.y, p.y - sign * v.x}, v, p};
}
float TangentDistance(Point p, Point origin, Point tangent) {
    const auto v = Sub(p, origin);
    const float t = Dot(tangent, v) / Dot(tangent, tangent);
    return t >= 0 && t <= 1 ? DistanceSquared(Add(origin, Scale(tangent, t)), p) : DistanceSquared(p, origin);
}
bool Sharp(const Quad& q) {
    auto smaller = Sub(q[1], q[0]), larger = Sub(q[1], q[2]);
    const float smaller_length = Dot(smaller, smaller), larger_length = Dot(larger, larger);
    float target = larger_length;
    if (smaller_length > larger_length) { std::swap(smaller, larger); target = smaller_length; }
    return SetLength(smaller, target) && Dot(smaller, larger) > 0;
}
bool UnitDivide(double numerator, double denominator, float& root) {
    if (numerator < 0) { numerator = -numerator; denominator = -denominator; }
    if (denominator == 0 || numerator == 0 || numerator >= denominator) return false;
    root = static_cast<float>(numerator / denominator);
    return std::isfinite(root) && root > 0 && root < 1;
}
unsigned Roots(float a, float b, float c, std::array<float, 2>& roots) {
    if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c)) return 0;
    if (a == 0) return UnitDivide(-c, b, roots[0]) ? 1u : 0u;
    const double discriminant = static_cast<double>(b) * b - 4 * static_cast<double>(a) * c;
    if (discriminant < 0) return 0;
    const double square_root = std::sqrt(discriminant);
    const double q = b < 0 ? -(static_cast<double>(b) - square_root) * 0.5 : -(static_cast<double>(b) + square_root) * 0.5;
    unsigned count = 0;
    if (UnitDivide(q, a, roots[count])) ++count;
    if (UnitDivide(c, q, roots[count])) ++count;
    if (count == 2) {
        if (roots[0] > roots[1]) std::swap(roots[0], roots[1]);
        else if (roots[0] == roots[1]) --count;
    }
    return count;
}
bool CloseEnough(const Quad& stroke, const Ray& ray, float tolerance) {
    if (DistanceSquared(ray.offset, Evaluate(stroke, 0.5f)) <= tolerance * tolerance) return !Sharp(stroke);
    const auto p = ray.offset;
    if (p.x + tolerance < std::min({stroke[0].x, stroke[1].x, stroke[2].x}) ||
        p.x - tolerance > std::max({stroke[0].x, stroke[1].x, stroke[2].x}) ||
        p.y + tolerance < std::min({stroke[0].y, stroke[1].y, stroke[2].y}) ||
        p.y - tolerance > std::max({stroke[0].y, stroke[1].y, stroke[2].y})) return false;
    const auto v = Sub(ray.curve, ray.offset);
    const float c = Cross(v, Sub(stroke[0], ray.offset));
    float b = Cross(v, Sub(stroke[1], ray.offset)), a = Cross(v, Sub(stroke[2], ray.offset));
    a += c - 2 * b;
    b -= c;
    std::array<float, 2> roots;
    if (Roots(a, 2 * b, c, roots) != 1) return false;
    const float error = tolerance * (1 - std::abs(roots[0] - 0.5f) * 2);
    return DistanceSquared(ray.offset, Evaluate(stroke, roots[0])) <= error * error && !Sharp(stroke);
}
struct Range {
    Quad q;
    Point start_tangent, end_tangent;
    float start, middle, end;
    bool start_set = false, end_set = false;
    bool Init(float a, float b) {
        start = a; middle = (a + b) * 0.5f; end = b;
        start_set = end_set = false;
        return start < middle && middle < end;
    }
};
class Builder {
public:
    Builder(Point start, std::size_t& remaining) : current(start), remaining_(remaining), start_(start) {}
    void AddEdge(Point control, Point end, bool quadratic) {
        if (!remaining_) throw DecodeError("Expanded quadratic point budget exceeded");
        if (!Finite(current) || !Finite(control) || !Finite(end)) throw DecodeError("Invalid quadratic offset");
        edges.push_back({{{current, control, end}}, quadratic});
        --remaining_;
        current = end;
    }
    void Line(Point end) { AddEdge(current, end, false); }
    void SetLast(Point end) {
        if (edges.empty() || !Finite(end)) throw DecodeError("Invalid quadratic join endpoint");
        edges.back().points[2] = current = end;
    }
    void Close() { if (!Same(current, start_)) Line(start_); }
    void Reverse() {
        std::reverse(edges.begin(), edges.end());
        for (auto& edge : edges) std::swap(edge.points[0], edge.points[2]);
    }
    std::vector<V4CurveEdge> edges;
    Point current;
private:
    std::size_t& remaining_;
    Point start_;
};
void Join(Builder& raw_outer, Builder& raw_inner, Point before, Point pivot, Point after, float radius,
          bool previous_line, bool current_line) {
    const float dot = Dot(before, after);
    constexpr float epsilon = 1.f / 4096;
    if (dot >= 0 && std::abs(1 - dot) <= epsilon) return;
    Builder* outer = &raw_outer;
    Builder* inner = &raw_inner;
    bool bevel = dot < 0 && std::abs(1 + dot) <= epsilon;
    if (bevel) current_line = false;
    else {
        const bool ccw = !(before.x * after.y > before.y * after.x);
        if (ccw) { std::swap(outer, inner); before = Scale(before, -1); after = Scale(after, -1); }
        Point middle{};
        if (dot == 0) middle = Scale(Add(before, after), radius);
        else {
            const float sine = std::sqrt((1 + dot) / 2.f);
            bevel = sine < 0.25f;
            if (bevel) current_line = false;
            else {
                if (dot < 0) {
                    middle = {after.y - before.y, before.x - after.x};
                    if (ccw) middle = Scale(middle, -1);
                } else middle = Add(before, after);
                if (!SetLength(middle, radius / sine)) throw DecodeError("Invalid quadratic miter");
            }
        }
        if (!bevel) {
            if (previous_line) outer->SetLast(Add(pivot, middle));
            else outer->Line(Add(pivot, middle));
        }
    }
    after = Scale(after, radius);
    if (!current_line) outer->Line(Add(pivot, after));
    inner->Line(pivot);
    inner->Line(Sub(pivot, after));
}
enum class Fit { line, quad, split };
template<class Source> Fit Compare(const Source& source, Range& r, float radius, int side, float tolerance) {
    if (!r.start_set) {
        const auto ray = Project(source, r.start, radius, side);
        r.q[0] = ray.offset; r.start_tangent = ray.tangent; r.start_set = true;
    }
    if (!r.end_set) {
        const auto ray = Project(source, r.end, radius, side);
        r.q[2] = ray.offset; r.end_tangent = ray.tangent; r.end_set = true;
    }
    const float denominator = Cross(r.start_tangent, r.end_tangent);
    if (denominator == 0 || !std::isfinite(denominator)) return Fit::line;
    const auto ab = Sub(r.q[0], r.q[2]);
    float numerator = Cross(r.end_tangent, ab);
    const float other = Cross(r.start_tangent, ab);
    if ((numerator >= 0) == (other >= 0)) {
        const float distance = std::max(TangentDistance(r.q[0], r.q[2], r.end_tangent),
                                        TangentDistance(r.q[2], r.q[0], r.start_tangent));
        return distance <= tolerance * tolerance ? Fit::line : Fit::split;
    }
    numerator /= denominator;
    if (!(numerator > numerator - 1)) return Fit::line;
    r.q[1] = Add(r.q[0], Scale(r.start_tangent, numerator));
    return CloseEnough(r.q, Project(source, r.middle, radius, side), tolerance) ? Fit::quad : Fit::split;
}
template<class Source> void Offset(const Source& source, Range& r, float radius, int side, Builder& sink, unsigned& depth,
                                   float tolerance = 0.25f) {
    const auto fit = Compare(source, r, radius, side, tolerance);
    if (fit == Fit::quad) { sink.AddEdge(r.q[1], r.q[2], true); return; }
    if (fit == Fit::line) { sink.Line(r.q[2]); return; }
    if (!Finite(r.q[2])) throw DecodeError("Invalid quadratic projection");
    if (++depth > 16) { sink.Line(r.q[2]); return; }
    Range half;
    if (!half.Init(r.start, r.middle)) { sink.Line(r.q[2]); --depth; return; }
    half.q[0] = r.q[0]; half.start_tangent = r.start_tangent; half.start_set = true;
    Offset(source, half, radius, side, sink, depth, tolerance);
    if (!half.Init(r.middle, r.end)) { sink.Line(r.q[2]); --depth; return; }
    half.q[2] = r.q[2]; half.end_tangent = r.end_tangent; half.end_set = true;
    Offset(source, half, radius, side, sink, depth, tolerance);
    --depth;
}
void Cap(Builder& sink, Point pivot, Point normal, Point stop) {
    const Point parallel{-normal.y, normal.x};
    // Curve caps append three lines, preserving the curve's final point.
    sink.Line(Add(Add(pivot, normal), parallel));
    sink.Line(Add(Sub(pivot, normal), parallel));
    sink.Line(stop);
}
V4RasterRuns StrokeQuadratic(const std::array<V4RasterPoint, 3>& quad, unsigned width, Size canvas,
                             bool closed, V4WindingLimits limits) {
    if (width < 1 || width > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256 ||
        limits.points > 262144 || limits.events > 1048576)
        throw DecodeError("Invalid quadratic stroke dimensions/budget");
    for (const auto p : quad)
        if (!Finite(p) || std::abs(p.x) > 1024 || std::abs(p.y) > 1024) throw DecodeError("Invalid quadratic stroke coordinates");
    if (Same(quad[0], quad[2]) || Cross(Sub(quad[1], quad[0]), Sub(quad[2], quad[0])) == 0)
        throw DecodeError("Degenerate quadratic stroke");
    const float radius = static_cast<float>(width) * 0.5f;
    const auto first_unit = UnitNormal(quad[0], quad[1]), last_unit = UnitNormal(quad[1], quad[2]);
    const auto first = Scale(first_unit, radius), last = Scale(last_unit, radius);
    const auto first_outer = Add(quad[0], first);
    auto remaining = limits.points / 3;
    Builder outer(first_outer, remaining), inner(Sub(quad[0], first), remaining);
    Range range;
    range.Init(0, 1);
    unsigned depth = 0;
    Offset(quad, range, radius, 1, outer, depth);
    range.Init(0, 1); depth = 0;
    Offset(quad, range, radius, -1, inner, depth);
    if (closed) {
        // SkPath iteration emits the closing chord as a line before Close.
        const auto chord = UnitNormal(quad[2], quad[0]);
        Join(outer, inner, last_unit, quad[2], chord, radius, false, true);
        outer.Line(Add(quad[0], Scale(chord, radius)));
        inner.Line(Sub(quad[0], Scale(chord, radius)));
        // finishContour receives the final segment's line flag at closure.
        Join(outer, inner, chord, quad[0], first_unit, radius, true, true);
        outer.Close(); inner.Close();
        inner.Reverse();
        const std::array<std::vector<V4CurveEdge>, 2> contours{{std::move(outer.edges), std::move(inner.edges)}};
        return ScanV4CurveContours(contours, canvas, limits);
    }
    Cap(outer, quad[2], last, inner.current);
    while (!inner.edges.empty()) {
        const auto edge = inner.edges.back(); inner.edges.pop_back(); ++remaining;
        outer.AddEdge(edge.points[1], edge.points[0], edge.quadratic);
    }
    Cap(outer, quad[0], Scale(first, -1), first_outer);
    return ScanV4CurveContour(outer.edges, canvas, limits);
}
}
V4RasterRuns StrokeV4OpenQuadratic(const std::array<V4RasterPoint, 3>& quad, unsigned width, Size canvas,
                                  V4WindingLimits limits) {
    return StrokeQuadratic(quad, width, canvas, false, limits);
}
V4RasterRuns StrokeV4ClosedQuadratic(const std::array<V4RasterPoint, 3>& quad, unsigned width, Size canvas,
                                    V4WindingLimits limits) {
    return StrokeQuadratic(quad, width, canvas, true, limits);
}
V4RasterRuns StrokeV4Oval(const std::array<V4RasterPoint, 4>& endpoints,
                          const std::array<V4RasterPoint, 4>& controls, unsigned width, Size canvas,
                          V4OvalTransform transform, V4WindingLimits limits) {
    if (width < 1 || width > 256 || canvas.width < 1 || canvas.width > 256 || canvas.height < 1 || canvas.height > 256 ||
        limits.points > 262144 || limits.events > 1048576)
        throw DecodeError("Invalid oval stroke dimensions/budget");
    if (!std::isfinite(transform.cosine) || !std::isfinite(transform.sine) ||
        !std::isfinite(transform.x) || !std::isfinite(transform.y) ||
        std::abs(transform.x) > 1024 || std::abs(transform.y) > 1024 ||
        std::abs(transform.cosine) > 1 || std::abs(transform.sine) > 1 ||
        std::abs(transform.cosine * transform.cosine + transform.sine * transform.sine - 1) > 0.0001f)
        throw DecodeError("Invalid oval stroke placement");
    for (const auto& points : {endpoints, controls})
        for (const auto p : points)
            if (!Finite(p) || std::abs(p.x) > 1024 || std::abs(p.y) > 1024) throw DecodeError("Invalid oval stroke coordinates");
    for (unsigned i = 0; i < 4; ++i)
        if (Cross(Sub(controls[i], endpoints[i]), Sub(endpoints[(i + 1) % 4], endpoints[i])) == 0)
            throw DecodeError("Degenerate oval quarter");
    const float radius = static_cast<float>(width) * 0.5f;
    const auto first = UnitNormal(endpoints[0], controls[0]);
    auto previous = first;
    auto remaining = limits.points / 3;
    Builder outer(Add(endpoints[0], Scale(first, radius)), remaining);
    Builder inner(Sub(endpoints[0], Scale(first, radius)), remaining);
    constexpr float weight = 0.7071067811865475244f;
    const float resolution = std::sqrt(transform.cosine * transform.cosine + transform.sine * transform.sine);
    const float tolerance = 1.f / (resolution * 4);
    for (unsigned i = 0; i < 4; ++i) {
        const auto start = endpoints[i], control = controls[i], end = endpoints[(i + 1) % 4];
        const auto normal = UnitNormal(start, control);
        if (i) Join(outer, inner, previous, start, normal, radius, false, false);
        const Conic conic{{{start, control, end}}, weight};
        Range range;
        range.Init(0, 1);
        unsigned depth = 0;
        Offset(conic, range, radius, 1, outer, depth, tolerance);
        range.Init(0, 1); depth = 0;
        Offset(conic, range, radius, -1, inner, depth, tolerance);
        previous = UnitNormal(control, end);
    }
    Join(outer, inner, previous, endpoints[0], first, radius, false, false);
    outer.Close(); inner.Close(); inner.Reverse();
    std::array<std::vector<V4CurveEdge>, 2> contours{{std::move(outer.edges), std::move(inner.edges)}};
    // Skia offsets the local source path before applying its canvas matrix.
    for (auto& contour : contours) {
        for (auto& edge : contour) {
            for (auto& point : edge.points) {
                const auto p = point;
                point = {(p.x * transform.cosine + p.y * -transform.sine) + transform.x,
                         (p.x * transform.sine + p.y * transform.cosine) + transform.y};
            }
        }
    }
    return ScanV4CurveContours(contours, canvas, limits);
}
}
