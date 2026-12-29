#include "program_memory.hpp"

#include <sstream>
#include <string>

namespace cvt {
namespace {
constexpr std::uint16_t kRegFirst = 0x4100;
constexpr std::uint16_t kRegLast = 0x411F;
}

ProgramMemory::ProgramMemory(std::span<const std::uint8_t> flash,
                             int xresinip,
                             const SpansionFlash* flash_device)
    : flash_(flash), flash_device_(flash_device), xresinip_(xresinip ? 1 : 0) {
    if (flash.empty()) {
        throw std::invalid_argument("program flash image is empty");
    }

    reset();
}

void ProgramMemory::reset() {
    registers_.fill(0);
    initialized_.fill(false);
    // VT18-240 reset-block profile. A9 specifies the reset-vector strap
    // address and bank decoder, but does not publish these bank-latch values.
    // XRESINIP selects the reset-vector bank (A9 p.5): 0 -> $07FFFC with the
    // reset block at pages $3C-$3F, 1 -> $17FFFC at pages $BC-$BF.  The
    // reset-block values are a coherent inference; see docs/FROZEN_MODEL.md.
    set_register(0x4100, 0x00);
    set_register(0x4105, 0x00);
    const std::uint8_t reset_page = xresinip_ ? 0xBC : 0x3C;
    set_register(0x4107, reset_page);
    set_register(0x4108, static_cast<std::uint8_t>(reset_page + 1));
    set_register(0x4109, static_cast<std::uint8_t>(reset_page + 2));
    set_register(0x410A, xresinip_ ? 0x80 : 0x00);
    set_register(0x410B, 0x00);
    set_register(0x4110, 0x00);
    set_register(0x4111, 0x00);
    set_register(0x411C, 0x00);
    refresh_page_offsets();
}

bool ProgramMemory::has_register(std::uint16_t address) const noexcept {
    return address >= kRegFirst && address <= kRegLast;
}

void ProgramMemory::set_register(std::uint16_t address, std::uint8_t value) {
    const auto index = static_cast<std::size_t>(address - kRegFirst);
    registers_[index] = value;
    initialized_[index] = true;
}

std::uint8_t ProgramMemory::reg(std::uint16_t address) const {
    if (!has_register(address)) {
        throw std::out_of_range("not a VT18 bank register");
    }
    const auto index = static_cast<std::size_t>(address - kRegFirst);
    if (!initialized_[index]) {
        std::ostringstream message;
        message << "VT18 program-bank register $" << std::hex << address
                << " is uninitialized";
        throw std::runtime_error(message.str());
    }
    return registers_[index];
}

std::uint8_t ProgramMemory::register_value(std::uint16_t address) const {
    return reg(address);
}

void ProgramMemory::write_register(std::uint16_t address,
                                   std::uint8_t value) {
    if (!has_register(address)) {
        throw std::out_of_range("not a VT18 register address");
    }
    set_register(address, value);
    refresh_page_offsets();
}

void ProgramMemory::refresh_page_offsets() {
    // A9 Tables B1-B4 depend only on the program-bank registers.  Cache the
    // four 8 KiB window bases; every bank-register write refreshes them.
    for (unsigned i = 0; i < 4; ++i) {
        page_offsets_[i] = physical_address_uncached(
            static_cast<std::uint16_t>(0x8000u + i * 0x2000u));
    }
}

std::uint32_t ProgramMemory::physical_address(
    std::uint16_t address) const {
    if (address < 0x8000) {
        throw std::out_of_range("program ROM is mapped only at $8000-$FFFF");
    }
    return page_offsets_[(address >> 13) & 0x03] + (address & 0x1FFF);
}

std::uint32_t ProgramMemory::physical_address_uncached(
    std::uint16_t address) const {
    if (address < 0x8000) {
        throw std::out_of_range("program ROM is mapped only at $8000-$FFFF");
    }

    const unsigned ps = reg(0x410B) & 0x07;
    const bool pq2en = (reg(0x410B) & 0x40) != 0;
    const unsigned a13 = (address >> 13) & 0x03;

    unsigned select = 3;
    unsigned tpa = 0xFF;
    if (address < 0xE000) {
        std::uint16_t page_source = 0;
        if (a13 == 1) {
            select = 1;
            page_source = 0x4108;
        } else {
            bool need_comr6 = ps != 6;
            if (!need_comr6) {
                need_comr6 = (reg(0x411C) & 0x20) != 0;
            }
            const unsigned comr6 = need_comr6
                ? ((reg(0x4105) >> 6) & 1) : 0;
            select = (comr6 << 2) | a13;

            constexpr std::array<std::uint16_t, 8> pq2_sources{
                0x4107, 0x4108, 0x4109, 0,
                0x4109, 0x4108, 0x4107, 0
            };
            constexpr std::array<std::uint16_t, 8> normal_sources{
                0x4107, 0x4108, 0, 0, 0, 0x4108, 0x4107, 0
            };
            page_source = pq2en ? pq2_sources[select]
                                : normal_sources[select];
        }

        if (select == 3 || select == 7) {
            tpa = 0xFF;
        } else if (page_source == 0) {
            tpa = 0xFE;
        } else if (ps == 6) {
            tpa = 0;
        } else {
            tpa = reg(page_source);
        }
    }

    unsigned page = 0;
    if (ps == 7) {
        page = tpa;
    } else {
        const auto bank_low_bits = 6u - ps;
        const auto tpa_mask = (1u << bank_low_bits) - 1u;
        const auto pq_mask = (0xFFu << bank_low_bits) & 0xFFu;
        page = (reg(0x410A) & pq_mask) | (tpa & tpa_mask);
    }

    unsigned high_bank = 0;
    if (address >= 0xE000) {
        high_bank = (reg(0x4100) >> 4) & 0x0F;
    } else {
        const bool ext_free = (ps != 6 && !pq2en &&
                               (select == 2 || select == 4));
        if (ext_free || !(reg(0x411C) & 0x20)) {
            high_bank = (reg(0x4100) >> 4) & 0x0F;
        } else if (pq2en && select == 2) {
            // A9 Table B4 mixed source: PA24:22=PQ63:61 and PA21=PQ70.
            high_bank = ((((reg(0x4111) & 0x0E) >> 1) << 1) |
                         ((reg(0x4100) >> 4) & 1));
        } else {
            constexpr std::array<std::uint16_t, 8> pq2_sources{
                0x4110, 0x4110, 0x4111, 0x4100,
                0x4111, 0x4110, 0x4110, 0x4100
            };
            constexpr std::array<unsigned, 8> pq2_shifts{
                0, 4, 0, 4, 0, 4, 0, 4
            };
            constexpr std::array<std::uint16_t, 8> normal_sources{
                0x4110, 0x4110, 0x4100, 0x4100,
                0x4100, 0x4110, 0x4110, 0x4100
            };
            constexpr std::array<unsigned, 8> normal_shifts{
                0, 4, 4, 4, 4, 4, 0, 4
            };
            const auto source = pq2en ? pq2_sources[select]
                                      : normal_sources[select];
            const auto shift = pq2en ? pq2_shifts[select]
                                     : normal_shifts[select];
            high_bank = (reg(source) >> shift) & 0x0F;
        }
    }

    return (high_bank << 21) | (page << 13) | (address & 0x1FFF);
}

std::uint8_t ProgramMemory::flash_byte(std::uint32_t physical,
                                       std::uint16_t cpu_address) const {
    if (physical >= flash_.size()) {
        std::ostringstream message;
        message << "physical flash address $" << std::hex << physical
                << " for CPU $" << cpu_address << " exceeds image size $"
                << flash_.size();
        throw std::out_of_range(message.str());
    }
    if (flash_device_) return flash_device_->read_array_byte(physical);
    return flash_[physical];
}

std::uint8_t ProgramMemory::read(std::uint16_t address) const {
    return flash_byte(physical_address(address), address);
}

std::uint8_t ProgramMemory::read_vector(std::uint16_t address,
                                        bool reset) const {
    address &= 0xFFFF;
    // XRESINIP selects the reset-vector bank (A9 p.5): 0 -> $07FFFC,
    // 1 -> $17FFFC.  NMI/IRQ vectors are read through the live bank map.
    if (reset && (address == 0xFFFC || address == 0xFFFD)) {
        const std::uint32_t base = xresinip_ ? 0x17FFFCu : 0x07FFFCu;
        return flash_byte(base + (address - 0xFFFCu), address);
    }
    return read(address);
}

} // namespace cvt
