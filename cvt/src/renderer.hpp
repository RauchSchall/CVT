#pragma once

#include <cstdint>
#include <vector>

namespace cvt {
class MachineBus;

class Renderer final {
public:
    // Static-state renderer for the current machine snapshot. Mid-frame
    // register/VRAM history is a separate follow-up; this path does not mutate
    // emulation state.
    [[nodiscard]] static std::vector<std::uint8_t> render_frame(MachineBus& bus);
};

} // namespace cvt
