#include "decoder/image_decoder.h"
#include "rendering/v4_renderer.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
std::vector<std::uint8_t> Read(const std::filesystem::path& path) {
    const auto size = std::filesystem::file_size(path);
    Check(size > 0 && size <= mcoimg::kImageInputLimit, "Invalid seed fixture size");
    std::ifstream file(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    Check(file.gcount() == static_cast<std::streamsize>(size) && file.peek() == std::char_traits<char>::eof(), "Cannot read immutable seed");
    return bytes;
}
template<class Error, class Action> void Reject(Action action) {
    bool rejected = false;
    try { action(); } catch (const Error&) { rejected = true; }
    Check(rejected, "Unexpected decoder error classification");
}
}
int main() {
    try {
        using mcoimg::InputKind;
        unsigned matched = 0, text = 0;
        const auto root = std::filesystem::u8path(MCOIMG_REFERENCE_DIR);
        for (const auto& entry : std::filesystem::directory_iterator(root)) {
            if (entry.path().extension() != ".bin") continue;
            const auto bytes = Read(entry.path());
            if (entry.path().filename() == "0071-v4-mono-vector-71.bin") {
                Reject<mcoimg::UnsupportedDecode>([&] { mcoimg::DecodeImage(bytes, InputKind::image); });
                ++text; continue;
            }
            auto path = entry.path(); path.replace_extension(".rgba");
            const auto expected = Read(path);
            const auto image = mcoimg::DecodeImage(bytes, InputKind::image);
            Check(image.rgba == expected && image.format_version == (bytes[0] & 15u), "Unified decoder differs from unchanged seed");
            ++matched;
        }
        Check(matched == 73 && text == 1, "Incomplete unified seed coverage");
        const std::vector<std::uint8_t> v3{0x13, 0, 0, 0, 0xc1}, v4{0x14, 0, 0, 0, 0};
        unsigned calls = 0;
        const mcoimg::V4ImageRenderer renderer = [&](const mcoimg::V4Document& document) {
            ++calls; return mcoimg::RenderV4(document);
        };
        Check(mcoimg::DecodeImage(v3, InputKind::bin, renderer).format_version == 3 && calls == 0, "V3 invoked V4 renderer");
        Check(mcoimg::DecodeImage(v4, InputKind::bin, renderer).format_version == 4 && calls == 1, "V4 dispatch failed");
        calls = 0;
        Reject<mcoimg::DecodeError>([&] { mcoimg::DecodeImage({}, InputKind::bin, renderer); });
        Reject<mcoimg::DecodeError>([&] { mcoimg::DecodeImage({0x14}, InputKind::bin, renderer); });
        Reject<mcoimg::UnknownImageFormat>([&] { mcoimg::DecodeImage({0x15, 0}, InputKind::bin, renderer); });
        Reject<mcoimg::UnknownImageFormat>([&] { mcoimg::DecodeImage({'1', '4', '0', '0'}, InputKind::bin, renderer); });
        Reject<std::invalid_argument>([&] { mcoimg::DecodeImage(v4, static_cast<InputKind>(99), renderer); });
        for (const auto kind : {InputKind::bin, InputKind::image}) {
            const auto limit = kind == InputKind::bin ? mcoimg::kBinInputLimit : mcoimg::kImageInputLimit;
            std::vector<std::uint8_t> exact(static_cast<std::size_t>(limit), 0x7f);
            Reject<mcoimg::UnknownImageFormat>([&] { mcoimg::DecodeImage(exact, kind, renderer); });
            exact.push_back(0x7f);
            Reject<mcoimg::ImageTooLarge>([&] { mcoimg::DecodeImage(exact, kind, renderer); });
        }
        Check(calls == 0, "Invalid/oversize input reached the renderer");
        Reject<mcoimg::DecodeError>([&] { mcoimg::DecodeImage(v4, InputKind::bin, [](const auto&) {
            return mcoimg::Image{1, 1, 3, std::vector<std::uint8_t>(4)};
        }); });
        Reject<mcoimg::DecodeError>([&] { mcoimg::DecodeImage(v4, InputKind::bin, [](const auto&) {
            return mcoimg::Image{1, 1, 4, std::vector<std::uint8_t>(3)};
        }); });
        Check(mcoimg::DecodeImage(v4, InputKind::bin).rgba == std::vector<std::uint8_t>({255, 255, 255, 255}), "Failure contaminated a later decode");
        std::cout << "73 frozen non-text seeds match; dispatch, bounds and callback invariants passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
