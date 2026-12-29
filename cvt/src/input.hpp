#pragma once

#include <array>
#include <cstdint>

namespace cvt {

// Host-facing joystick state. A9 p.5/p.6/p.47 supplies the pin assignments
// and D0 read ports; serial button ordering is the shipped-firmware contract.
class Input final {
public:
    void set_controller(unsigned port, std::uint8_t mask);
    [[nodiscard]] std::uint8_t host_mask(unsigned port) const {
        return host_masks_[port];
    }
    [[nodiscard]] std::uint8_t cpu_bit(unsigned port,
                                       unsigned button_bit) const;
    void set_button(unsigned port, unsigned button_bit, bool pressed);
    void set_peripheral_input(unsigned port, std::uint8_t value,
                              std::uint8_t mask);
    [[nodiscard]] std::uint8_t read(std::uint16_t address,
                                    std::uint8_t open_bus) noexcept;
    void write_4016(std::uint8_t value) noexcept;
    void reset_scan() noexcept;
    // Fixed board wiring: serial shift registers, pressed = 1.
    [[nodiscard]] static constexpr std::uint8_t pressed_level() noexcept {
        return 1;
    }
    [[nodiscard]] std::uint8_t xq_outputs() const noexcept {
        return static_cast<std::uint8_t>(xq0_ | (xq1_ << 1) | (xq2_ << 2));
    }

private:
    [[nodiscard]] std::uint8_t serial_bit(unsigned port) noexcept;
    [[nodiscard]] bool pressed(unsigned port, unsigned button_bit) const noexcept;
    std::array<std::uint8_t, 2> host_masks_{};
    std::array<std::uint8_t, 2> peripheral_values_{}, peripheral_masks_{};
    std::array<std::uint8_t, 2> serial_index_{};
    std::uint8_t xq0_{0}, xq1_{0}, xq2_{0};
    bool controller_strobe_{false};
};

} // namespace cvt
