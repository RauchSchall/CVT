#include "input.hpp"

#include <stdexcept>

namespace cvt {
namespace {
constexpr std::array<std::uint8_t, 8> kSerialOrder{
    0x01, // A
    0x02, // B
    0x04, // Select
    0x08, // Start
    0x10, // Up
    0x20, // Down
    0x40, // Left
    0x80  // Right
};
}

void Input::set_controller(unsigned port, std::uint8_t mask) {
    if (port > 1) throw std::out_of_range("controller port must be 0 or 1");
    host_masks_[port] = mask;
}

void Input::set_peripheral_input(unsigned port, std::uint8_t value,
                                     std::uint8_t mask) {
    if (port > 1) throw std::out_of_range("peripheral port must be 0 or 1");
    constexpr std::array<std::uint8_t, 2> allowed_masks{0x06, 0x1E};
    if ((mask & static_cast<std::uint8_t>(~allowed_masks[port])) != 0)
        throw std::invalid_argument("peripheral input mask selects unused A9 bits");
    peripheral_values_[port] = static_cast<std::uint8_t>(
        (peripheral_values_[port] & ~mask) | (value & mask));
    peripheral_masks_[port] |= mask;
}


bool Input::pressed(unsigned port, unsigned button_bit) const noexcept {
    return (host_masks_[port] & (1u << button_bit)) != 0;
}

std::uint8_t Input::cpu_bit(unsigned port, unsigned button_bit) const {
    if (port > 1) throw std::out_of_range("controller port must be 0 or 1");
    if (button_bit >= 8) throw std::out_of_range("button bit must be 0-7");
    return pressed(port, button_bit) ? 1 : 0;
}

void Input::set_button(unsigned port, unsigned button_bit, bool pressed) {
    if (port > 1) throw std::out_of_range("controller port must be 0 or 1");
    if (button_bit >= 8) throw std::out_of_range("button bit must be 0-7");
    const auto mask = static_cast<std::uint8_t>(1u << button_bit);
    if (pressed) host_masks_[port] |= mask;
    else host_masks_[port] &= static_cast<std::uint8_t>(~mask);
}

std::uint8_t Input::serial_bit(unsigned port) noexcept {
    // NES-compatible parallel-load behavior: while the $4016 strobe (XQ0) is
    // high the shift register continuously reloads button 0; reads do not
    // advance it until the strobe goes low.
    if (controller_strobe_) return pressed(port, 0) ? 1 : 0;
    const auto index = serial_index_[port];
    if (index >= kSerialOrder.size()) return 1;
    ++serial_index_[port];
    return pressed(port, index) ? 1 : 0;
}

std::uint8_t Input::read(std::uint16_t address,
                         std::uint8_t open_bus) noexcept {
    const unsigned port = address == 0x4016 ? 0u : 1u;
    std::uint8_t value =
        static_cast<std::uint8_t>((open_bus & 0xF8) | serial_bit(port));
    value = static_cast<std::uint8_t>(
        (value & ~peripheral_masks_[port]) |
        (peripheral_values_[port] & peripheral_masks_[port]));
    return value;
}

void Input::write_4016(std::uint8_t value) noexcept {
    const auto old_xq0 = xq0_;
    xq0_ = value & 1;
    xq1_ = (value >> 1) & 1;
    xq2_ = (value >> 2) & 1;
    controller_strobe_ = xq0_ != 0;
    // Restart-on-high/falling-edge is the observed firmware scan contract,
    // not an A9-published shift-register edge rule.
    if (xq0_ || old_xq0) serial_index_.fill(0);
}

void Input::reset_scan() noexcept {
    serial_index_.fill(0);
    xq0_ = xq1_ = xq2_ = 0;
    controller_strobe_ = false;
}

} // namespace cvt
