#pragma once

// VT18 board memory interface model.
//
// Separates the board-level memory decode from the CPU/PPU register logic:
//   * Spansion S29GL128N flash device (docs/S29GL512N.PDF)
//   * A9 program bank mapping (ProgramMemory)
//   * 4 KiB internal program RAM with explicit decode profiles
//   * extension SRAM window $6000-$7FFF (8 KiB storage)
//   * cartridge writable CHR window (8 KiB)
//
// The default profile is the frozen vt18-240/A9 behaviour.  Alternative
// decode profiles are gate/oracle models only; they let cvt test candidate
// board-level memory faults against hardware observations instead of
// guessing one rule in MachineBus.

#include "flash_device.hpp"
#include "program_memory.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace cvt {

class BoardMemory {
public:
    enum class RamDecode : std::uint8_t {
        full_4k,           // current default: A9 4 KiB distinct RAM
        mirror_2k,         // V-nes (G2): $0800-$0FFF mirrors $0000-$07FF
        mirror_1k,         // V-1k: A10/A11 ignored, 1 KiB mirror
        open_upper_bus,    // V-open: $0800-$0FFF reads open bus, writes lost
        open_upper_zero,   // V-open: $0800-$0FFF reads 0x00, writes lost
        open_upper_ff,     // V-open: $0800-$0FFF reads 0xFF, writes lost
        stock_pages_only,  // V-partial: only stock-touched pages real
        stuck_bit0_upper,  // V-open: data bit 0 stuck at 0 in upper 2 KiB
        page0f_alias_07,   // $0F00-$0FFF aliases $0700-$07FF
        context_mirror_2k, // context gate: mirror2k while stock-menu register
                           // plate holds; full4k after a launch/probe plate
    };

    struct Profile {
        RamDecode ram_decode{RamDecode::full_4k};
        bool external_ram_present{true};
        std::uint16_t external_ram_mask{0x1FFF};
        bool external_chr_present{true};
        bool low_ram_mirrors_1000{false};
    };

    explicit BoardMemory(std::span<const std::uint8_t> flash,
                         int xresinip = 0)
        : BoardMemory(flash, xresinip, Profile{}) {}

    BoardMemory(std::span<const std::uint8_t> flash, int xresinip,
                Profile profile)
        : flash_(flash, SpansionFlash::AddressMode::x16),
          program_(flash, xresinip, &flash_),
          profile_(profile) {}

    [[nodiscard]] SpansionFlash& flash() noexcept { return flash_; }
    [[nodiscard]] const SpansionFlash& flash() const noexcept { return flash_; }
    [[nodiscard]] ProgramMemory& program() noexcept { return program_; }
    [[nodiscard]] const ProgramMemory& program() const noexcept { return program_; }
    [[nodiscard]] const Profile& profile() const noexcept { return profile_; }
    void set_ram_decode(RamDecode d) noexcept { profile_.ram_decode = d; }
    [[nodiscard]] RamDecode ram_decode() const noexcept { return profile_.ram_decode; }

    [[nodiscard]] static constexpr std::string_view ram_decode_name(
        RamDecode d) noexcept {
        switch (d) {
        case RamDecode::full_4k: return "full4k";
        case RamDecode::mirror_2k: return "mirror2k";
        case RamDecode::mirror_1k: return "mirror1k";
        case RamDecode::open_upper_bus: return "open-upper-bus";
        case RamDecode::open_upper_zero: return "open-upper-zero";
        case RamDecode::open_upper_ff: return "open-upper-ff";
        case RamDecode::stock_pages_only: return "stock-pages-only";
        case RamDecode::stuck_bit0_upper: return "stuck-bit0-upper";
        case RamDecode::page0f_alias_07: return "page0f-alias07";
        case RamDecode::context_mirror_2k: return "context-mirror2k";
        }
        return "unknown";
    }

    [[nodiscard]] static constexpr bool parse_ram_decode(
        std::string_view name, RamDecode& out) noexcept {
        for (const auto d : {RamDecode::full_4k, RamDecode::mirror_2k,
                             RamDecode::mirror_1k, RamDecode::open_upper_bus,
                             RamDecode::open_upper_zero,
                             RamDecode::open_upper_ff,
                             RamDecode::stock_pages_only,
                             RamDecode::stuck_bit0_upper,
                             RamDecode::page0f_alias_07,
                             RamDecode::context_mirror_2k}) {
            if (ram_decode_name(d) == name) {
                out = d;
                return true;
            }
        }
        return false;
    }
    void set_low_ram_mirrors_1000(bool on) noexcept {
        profile_.low_ram_mirrors_1000 = on;
    }
    [[nodiscard]] bool low_ram_mirrors_1000() const noexcept {
        return profile_.low_ram_mirrors_1000;
    }
    void set_context_full4k(bool on) noexcept { context_full_4k_ = on; }
    [[nodiscard]] bool context_full4k() const noexcept { return context_full_4k_; }
    [[nodiscard]] RamDecode effective_ram_decode() const noexcept {
        if (profile_.ram_decode == RamDecode::context_mirror_2k)
            return context_full_4k_ ? RamDecode::full_4k : RamDecode::mirror_2k;
        return profile_.ram_decode;
    }

    [[nodiscard]] bool ram_accessible(std::uint16_t address) const noexcept {
        const auto a = static_cast<std::uint16_t>(address & 0x0FFF);
        switch (profile_.ram_decode) {
        case RamDecode::open_upper_bus:
        case RamDecode::open_upper_zero:
        case RamDecode::open_upper_ff:
            return a < 0x0800;
        case RamDecode::stock_pages_only: {
            if (a < 0x0800) return true;
            const auto page = static_cast<unsigned>(a >> 8);
            return page == 0x08 || page == 0x09 || page == 0x0A ||
                   page == 0x0E || page == 0x0F;
        }
        default:
            return true;
        }
    }

    [[nodiscard]] std::uint16_t ram_index(std::uint16_t address) const noexcept {
        const auto a = static_cast<std::uint16_t>(address & 0x0FFF);
        switch (effective_ram_decode()) {
        case RamDecode::full_4k: return a;
        case RamDecode::mirror_2k: return static_cast<std::uint16_t>(a & 0x07FF);
        case RamDecode::mirror_1k: return static_cast<std::uint16_t>(a & 0x03FF);
        case RamDecode::page0f_alias_07:
            if (a >= 0x0F00) return static_cast<std::uint16_t>(a - 0x0800);
            return a;
        default:
            return a;
        }
    }

    [[nodiscard]] std::uint8_t ram_byte(std::uint16_t address) const noexcept {
        const auto a = static_cast<std::uint16_t>(address & 0x0FFF);
        auto value = ram_[ram_index(address)];
        if (effective_ram_decode() == RamDecode::stuck_bit0_upper &&
            a >= 0x0800 && a < 0x1000)
            value &= static_cast<std::uint8_t>(0xFE);
        return value;
    }
    void set_ram_byte(std::uint16_t address, std::uint8_t value) noexcept {
        const auto a = static_cast<std::uint16_t>(address & 0x0FFF);
        if (effective_ram_decode() == RamDecode::stuck_bit0_upper &&
            a >= 0x0800 && a < 0x1000)
            value &= static_cast<std::uint8_t>(0xFE);
        ram_[ram_index(address)] = value;
    }
    [[nodiscard]] std::uint8_t ram_raw(std::uint16_t index) const noexcept {
        return ram_[index & 0x0FFF];
    }
    void set_ram_raw(std::uint16_t index, std::uint8_t value) noexcept {
        ram_[index & 0x0FFF] = value;
    }
    [[nodiscard]] std::uint8_t external_ram_byte(std::uint16_t index) const noexcept {
        return external_ram_[index & profile_.external_ram_mask & 0x1FFF];
    }
    void set_external_ram_byte(std::uint16_t index, std::uint8_t value) noexcept {
        external_ram_[index & profile_.external_ram_mask & 0x1FFF] = value;
    }
    [[nodiscard]] std::uint8_t chr_ram_byte(std::uint16_t index) const noexcept {
        return chr_ram_[index & 0x1FFF];
    }
    void set_chr_ram_byte(std::uint16_t index, std::uint8_t value) noexcept {
        chr_ram_[index & 0x1FFF] = value;
    }

    void reset_program_state() { program_.reset(); }

private:
    SpansionFlash flash_;
    ProgramMemory program_;
    Profile profile_;
    bool context_full_4k_{true};
    std::array<std::uint8_t, 0x1000> ram_{};
    std::array<std::uint8_t, 0x2000> external_ram_{};
    std::array<std::uint8_t, 0x2000> chr_ram_{};
};

} // namespace cvt
