#pragma once

#include <cstdint>

namespace cvt {
struct AudioEvent {
    std::uint64_t cycle{0};
    std::uint16_t address{0};
    std::uint8_t value{0};
    // Absolute emulated time; negative means legacy cycle-only timestamp.
    double time_seconds{-1.0};
};
} // namespace cvt
