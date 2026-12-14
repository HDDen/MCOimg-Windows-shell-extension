#include "font_reference_cases.h"
#include "windows/memory_font.h"
#include "decoder/bit_reader.h"
#include "decoder/v4_document.h"
#include "font_audit_coverage.h"
#include <objbase.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Diagnostic only. It never writes/replaces fixtures, chooses a production
// backend, or relaxes a conformance test on the basis of its ranking.
namespace {
using namespace font_reference;
struct Stats {
    bool grid_fit, symmetric, over256;
    unsigned position, policy, exact = 0, errors = 0, max_delta = 0;
    std::uint64_t differences = 0, missing = 0, extra = 0, alpha_only = 0, absolute_error = 0;
};
float Position(float value, unsigned mode, bool y) {
    if (mode == 0) return value;
    if (mode == 3 || (mode == 1 && y)) return std::floor(value + 0.5f);
    return std::floor((value + 0.125f) * 4) / 4;
}
using AuditImages = std::array<std::vector<std::uint8_t>, 2 * font_audit::kCoveragePolicies>;
AuditImages Raster(const Case& item, const Stats& option, const mcoimg::NativeFont& font) {
    AuditImages images;
    for (auto& image : images) image.resize(kWidth * kHeight);
    std::array<std::array<std::uint8_t, 256>, font_audit::kCoveragePolicies> tables;
    for (unsigned policy = 0; policy < tables.size(); ++policy) tables[policy] = font_audit::Coverage(policy);
    float cursor = 0;
    for (const auto glyph : item.run.glyphs) {
        const auto x = Position((8.5f + cursor) + glyph.advance_offset, option.position, false);
        const auto y = Position((0.5f + item.strut.paint_baseline) - glyph.ascender_offset, option.position, true);
        const auto mask = font.RasterizeGlyph(glyph.glyph, static_cast<float>(item.font_size), x, y,
                                            {option.grid_fit, option.symmetric, mcoimg::kGlyphMaskLimit});
        for (unsigned row = 0; row < mask.height; ++row) {
            const int py = mask.top + static_cast<int>(row);
            if (py < 0 || py >= static_cast<int>(kHeight)) continue;
            for (unsigned column = 0; column < mask.width; ++column) {
                const int px = mask.left + static_cast<int>(column);
                if (px < 0 || px >= static_cast<int>(kWidth)) continue;
                const auto raw = mask.alpha[static_cast<std::size_t>(row) * mask.width + column];
                const auto pixel = static_cast<std::size_t>(py) * kWidth + static_cast<unsigned>(px);
                for (unsigned policy = 0; policy < tables.size(); ++policy) {
                    const unsigned alpha = tables[policy][raw];
                    auto& rounded = images[2 * policy][pixel];
                    auto& over = images[2 * policy + 1][pixel];
                    rounded = static_cast<std::uint8_t>(alpha + (rounded * (255 - alpha) + 127) / 255);
                    over = static_cast<std::uint8_t>(alpha + ((over * (256 - alpha)) >> 8));
                }
            }
        }
        cursor += glyph.advance;
    }
    return images;
}
void Compare(Stats& stats, const std::vector<std::uint8_t>& actual, const std::vector<std::uint8_t>& expected) {
    std::uint64_t differences = 0;
    for (std::size_t p = 0; p < expected.size(); ++p) {
        const auto delta = static_cast<unsigned>(std::abs(static_cast<int>(actual[p]) - expected[p]));
        if (delta) {
            ++differences;
            if (!actual[p]) ++stats.missing;
            else if (!expected[p]) ++stats.extra;
            else ++stats.alpha_only;
        }
        stats.absolute_error += delta;
        stats.max_delta = std::max(stats.max_delta, delta);
    }
    stats.differences += differences;
    if (!differences) ++stats.exact;
}
void Print(const Stats& row) {
    const char* positions[] = {"fractional", "quarter-x/integer-y", "quarter-xy", "integer"};
    std::cout << "grid=" << row.grid_fit << " symmetric=" << row.symmetric << " position=" << positions[row.position]
              << " coverage=" << font_audit::CoverageName(row.policy)
              << " blend=" << (row.over256 ? "over256" : "round255") << " exact=" << row.exact << "/46"
              << " differingPixels=" << row.differences << " missing=" << row.missing << " extra=" << row.extra
              << " alphaOnly=" << row.alpha_only << " absoluteError=" << row.absolute_error
              << " maxAlphaDelta=" << row.max_delta << " errors=" << row.errors << '\n';
}
void Bounds(const std::vector<std::uint8_t>& pixels) {
    unsigned left = kWidth, top = kHeight, right = 0, bottom = 0;
    for (unsigned y = 0; y < kHeight; ++y) for (unsigned x = 0; x < kWidth; ++x) {
        if (!pixels[y * kWidth + x]) continue;
        left = std::min(left, x); top = std::min(top, y);
        right = std::max(right, x + 1); bottom = std::max(bottom, y + 1);
    }
    if (!right) std::cout << "empty";
    else std::cout << '[' << left << ',' << top << ';' << right << ',' << bottom << ')';
}
}
int main() {
    const auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) { std::cerr << "COM initialization failed\n"; return 1; }
    int result = 0;
    try {
        for (unsigned policy = 0; policy < font_audit::kCoveragePolicies; ++policy) {
            const auto table = font_audit::Coverage(policy);
            Check(table.front() == 0 && table.back() == 255, "Coverage policy changed alpha endpoints");
            Check(std::is_sorted(table.begin(), table.end()), "Coverage policy is not monotone");
            if (!policy) for (unsigned i = 0; i < table.size(); ++i)
                Check(table[i] == i, "Raw coverage is not identity");
        }
        mcoimg::NativeFont font(Read(std::filesystem::u8path(MCOIMG_FONT_REFERENCE_FILE), mcoimg::kFontResourceLimit));
        const auto cases = Inputs(std::filesystem::u8path(MCOIMG_GLYPH_REFERENCE_DIR), font);
        unsigned baselines = 0, heights = 0;
        for (const auto& item : cases) {
            if (item.strut.baseline == item.expected_baseline) ++baselines;
            else if (baselines == item.font_size - 1)
                std::cout << std::setprecision(17) << "strut first difference: font-" << item.font_size << " expected=" << item.expected_baseline
                          << " actual=" << item.strut.baseline << '\n';
            if (item.strut.line_height == item.expected_height) ++heights;
        }
        std::cout << "DIAGNOSTIC ONLY: native strut baseline=" << baselines << "/46 height=" << heights << "/46\n";
        std::vector<Stats> results;
        for (const bool grid : {false, true}) for (const bool symmetric : {false, true}) for (unsigned position = 0; position < 4; ++position) {
            std::vector<Stats> variants;
            for (unsigned policy = 0; policy < font_audit::kCoveragePolicies; ++policy)
                for (const bool over : {false, true}) variants.push_back({grid, symmetric, over, position, policy});
            for (const auto& item : cases) {
                try {
                    const auto images = Raster(item, variants[0], font);
                    for (unsigned variant = 0; variant < variants.size(); ++variant)
                        Compare(variants[variant], images[variant], item.alpha);
                } catch (const mcoimg::DecodeError& error) {
                    if (!variants[0].errors)
                        std::cout << "candidate first error: grid=" << grid << " symmetric=" << symmetric
                                  << " position=" << position << " font-" << item.font_size << ": " << error.what() << '\n';
                    for (auto& variant : variants) ++variant.errors;
                }
            }
            results.insert(results.end(), variants.begin(), variants.end());
        }
        std::sort(results.begin(), results.end(), [](const Stats& a, const Stats& b) {
            if (a.errors != b.errors) return a.errors < b.errors;
            if (a.differences != b.differences) return a.differences < b.differences;
            if (a.absolute_error != b.absolute_error) return a.absolute_error < b.absolute_error;
            return a.exact > b.exact;
        });
        std::cout << "Top 8 of 160 source-motivated coverage candidates (zero tolerance):\n";
        for (std::size_t i = 0; i < 8; ++i) Print(results[i]);
        std::cout << "Best candidate for each coverage policy:\n";
        for (unsigned policy = 0; policy < font_audit::kCoveragePolicies; ++policy) {
            const auto best = std::find_if(results.begin(), results.end(), [policy](const Stats& row) { return row.policy == policy; });
            Check(best != results.end(), "Missing audit policy");
            Print(*best);
        }
        const auto& best = results.front();
        if (!best.errors) for (const unsigned size : {1u, 16u, 32u, 46u}) {
            const auto& item = cases[size - 1];
            const auto images = Raster(item, best, font);
            const auto& actual = images[2 * best.policy + static_cast<unsigned>(best.over256)];
            std::cout << "best font-" << size << " expectedBounds="; Bounds(item.alpha);
            std::cout << " actualBounds="; Bounds(actual);
            for (std::size_t pixel = 0; pixel < actual.size(); ++pixel) if (actual[pixel] != item.alpha[pixel]) {
                std::cout << " firstDiff=" << pixel % kWidth << ',' << pixel / kWidth
                          << " expectedAlpha=" << static_cast<unsigned>(item.alpha[pixel])
                          << " actualAlpha=" << static_cast<unsigned>(actual[pixel]);
                break;
            }
            std::cout << '\n';
        }
        std::cout << "Audit completed; exit success means report produced, not text conformance. No fixtures written. Full V4 text rendering remains pending.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    CoUninitialize(); return result;
}
