#pragma once

#include "flash_device.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace cvt {

class ProgramMemory final {
public:
    // xresinip: strap-select reset-vector bank (A9 p.5).  0 -> $07FFFC,
    // 1 -> $17FFFC.  The reset latches follow the same strap.
    explicit ProgramMemory(std::span<const std::uint8_t> flash,
                           int xresinip = 0,
                           const SpansionFlash* flash_device = nullptr);
    [[nodiscard]] std::uint8_t read(std::uint16_t cpu_address) const;
    [[nodiscard]] std::uint8_t read_vector(std::uint16_t cpu_address,
                                           bool reset = false) const;
    void write_register(std::uint16_t address, std::uint8_t value);
    void reset();
    [[nodiscard]] std::uint32_t physical_address(std::uint16_t cpu_address) const;
    // Step 0 diagnostic: compute the unbanked physical address without
    // disturbing the cached window map.
    [[nodiscard]] std::uint32_t physical_address_unbanked(
        std::uint16_t cpu_address) const {
        return physical_address_uncached(cpu_address);
    }
    [[nodiscard]] std::uint32_t vector_physical_address(
        std::uint16_t address, bool reset = false) const {
        address &= 0xFFFF;
        if (reset && (address == 0xFFFC || address == 0xFFFD)) {
            const std::uint32_t base = xresinip_ ? 0x17FFFCu : 0x07FFFCu;
            return base + (address - 0xFFFCu);
        }
        return physical_address(address);
    }
    [[nodiscard]] std::uint8_t register_value(std::uint16_t address) const;
    // Unbanked ROM view used only by the Python legacy PPU-status model.
    [[nodiscard]] std::uint8_t raw_flash_byte(std::uint32_t offset) const noexcept {
        if (flash_device_) return flash_device_->read_array_byte(offset);
        return flash_.empty() ? 0 : flash_[offset % flash_.size()];
    }

private:
    void set_register(std::uint16_t address, std::uint8_t value);
    void refresh_page_offsets();
    [[nodiscard]] std::uint32_t physical_address_uncached(
        std::uint16_t cpu_address) const;
    [[nodiscard]] bool has_register(std::uint16_t address) const noexcept;
    [[nodiscard]] std::uint8_t reg(std::uint16_t address) const;
    [[nodiscard]] std::uint8_t flash_byte(std::uint32_t address,
                                          std::uint16_t cpu_address) const;
    std::span<const std::uint8_t> flash_;
    const SpansionFlash* flash_device_{nullptr};
    int xresinip_{0};
    std::array<std::uint32_t, 4> page_offsets_{};
    std::array<std::uint8_t, 0x20> registers_{};
    std::array<bool, 0x20> initialized_{};
};

} // namespace cvt
