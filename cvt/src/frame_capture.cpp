#include "frame_capture.hpp"

#include <fstream>
#include <stdexcept>

namespace cvt {
namespace {

void put_u16(std::ofstream& out, std::uint32_t value) {
    const char bytes[2] = {static_cast<char>(value & 0xFF),
                           static_cast<char>((value >> 8) & 0xFF)};
    out.write(bytes, 2);
}

void put_u32(std::ofstream& out, std::uint32_t value) {
    const char bytes[4] = {static_cast<char>(value & 0xFF),
                           static_cast<char>((value >> 8) & 0xFF),
                           static_cast<char>((value >> 16) & 0xFF),
                           static_cast<char>((value >> 24) & 0xFF)};
    out.write(bytes, 4);
}

} // namespace

bool should_write_final_frame(bool capture_enabled, bool selective_capture,
                              bool already_captured) noexcept {
    return capture_enabled && !selective_capture && !already_captured;
}

void write_bmp24(const std::string& path,
                 std::span<const std::uint8_t> rgb,
                 std::uint32_t width,
                 std::uint32_t height) {
    if (width == 0 || height == 0)
        throw std::runtime_error("frame capture: empty image");
    const std::uint64_t expected =
        static_cast<std::uint64_t>(width) * height * 3;
    if (rgb.size() != expected)
        throw std::runtime_error("frame capture: RGB buffer size mismatch");

    const std::uint32_t row_stride = (width * 3 + 3) & ~3u;
    const std::uint32_t image_size = row_stride * height;
    const std::uint32_t file_size = 54 + image_size;
    if (file_size < 54)
        throw std::runtime_error("frame capture: image is too large");

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("frame capture: cannot open " + path);

    out.write("BM", 2);
    put_u32(out, file_size);
    put_u32(out, 0);
    put_u32(out, 54);
    put_u32(out, 40);
    put_u32(out, width);
    put_u32(out, height);
    put_u16(out, 1);
    put_u16(out, 24);
    put_u32(out, 0);
    put_u32(out, image_size);
    put_u32(out, 2835);
    put_u32(out, 2835);
    put_u32(out, 0);
    put_u32(out, 0);

    const std::uint8_t zero[3] = {0, 0, 0};
    for (std::uint32_t y = height; y-- > 0;) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * width + x) * 3;
            const char bgr[3] = {
                static_cast<char>(rgb[index + 2]),
                static_cast<char>(rgb[index + 1]),
                static_cast<char>(rgb[index + 0])};
            out.write(bgr, 3);
        }
        const std::uint32_t padding = row_stride - width * 3;
        if (padding != 0)
            out.write(reinterpret_cast<const char*>(zero), padding);
    }
    if (!out)
        throw std::runtime_error("frame capture: write failed for " + path);
}

} // namespace cvt
