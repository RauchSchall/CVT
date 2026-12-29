#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace cvt {

// A final frame is synthesized only for unselected, non-selective capture.
// Selective --capture-frames/--capture-every runs must not add extra images.
[[nodiscard]] bool should_write_final_frame(bool capture_enabled,
                                            bool selective_capture,
                                            bool already_captured) noexcept;

// Write a top-down RGB24 frame as a 24-bit bottom-up BMP.  No external image
// library is required; width/height are normally 256x240.
void write_bmp24(const std::string& path,
                 std::span<const std::uint8_t> rgb,
                 std::uint32_t width,
                 std::uint32_t height);

} // namespace cvt
