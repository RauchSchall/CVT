#pragma once

// Spansion S29GLxxxN MirrorBit flash device model.
// Datasheet: docs/S29GL512N.PDF (S29GL512N/256N/128N family, May 2004).
// S29GL128N = 128 Mbit, 16 MiB, 128 uniform 128 KiB sectors,
// 8-word/16-byte page read buffer, x8/x16 command interface.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <unordered_map>

namespace cvt {

class SpansionFlash {
public:
    enum class AddressMode : std::uint8_t { x8, x16 };
    enum class Density : std::uint32_t {
        gl128n = 16u * 1024u * 1024u,
        gl256n = 32u * 1024u * 1024u,
        gl512n = 64u * 1024u * 1024u,
    };

    struct PinFaults {
        std::uint32_t address_stuck_low{0};
        std::uint32_t address_stuck_high{0};
        std::uint32_t address_open{0};
        std::uint16_t data_stuck_low{0};
        std::uint16_t data_stuck_high{0};
        std::uint16_t data_open{0};
    };

    struct Timing {
        // AC Characteristics, S29GL128N (docs/S29GL512N.PDF pp.88/90/92/95):
        // defaults are the 100 ns / VIO 1.65-1.95 V ordering option ("10").
        double read_cycle_ns{100.0};      // tRC min
        double access_ns{100.0};          // tACC max (random read)
        double ce_access_ns{100.0};       // tCE max
        double page_access_ns{35.0};      // tPACC max (same 8-word/16-byte page)
        double oe_access_ns{35.0};        // tOE max
        double output_hold_ns{0.0};       // tOH min
        double output_disable_ns{20.0};   // tDF max
        double oe_hold_ns{10.0};          // tOEH min (toggle/Data# polling)
        double ce_hold_ns{35.0};          // tCEH min
        double write_cycle_ns{100.0};     // tWC min
        double address_setup_ns{0.0};     // tAS min
        double address_hold_ns{45.0};     // tAH min
        double data_setup_ns{45.0};       // tDS min
        double data_hold_ns{0.0};         // tDH min
        double oe_high_toggle_ns{20.0};   // tOEPH min
        double read_recovery_ns{0.0};     // tGHWL min
        double ce_setup_ns{0.0};          // tCS min
        double ce_hold_write_ns{0.0};     // tCH min
        double write_pulse_ns{35.0};      // tWP min
        double write_pulse_high_ns{30.0}; // tWPH min
        double program_typ_us{60.0};      // tWHWH1 per word (Typ)
        double accelerated_program_us{54.0}; // ACC=VHH per word (Typ)
        double sector_erase_typ_s{1.0};   // tWHWH2 (Typ)
        double chip_erase_typ_s{128.0};   // S29GL128N chip erase Typ
        double reset_pulse_ms{1.0};       // tRP min
        double reset_ready_ms{1.0};       // tReady max
        double reset_high_ns{50.0};       // tRH min
        double vcc_setup_us{50.0};        // tVCS min
        double bus_cycle_ns{555.0};       // VT18 1.8 MHz CPU cycle

        static constexpr Timing s29gl128n_80ns() noexcept {
            Timing t; t.read_cycle_ns = 80.0; t.access_ns = 80.0;
            t.ce_access_ns = 80.0; t.page_access_ns = 25.0;
            t.oe_access_ns = 25.0; t.write_cycle_ns = 80.0; return t;
        }
        static constexpr Timing s29gl128n_90ns() noexcept {
            Timing t; t.read_cycle_ns = 90.0; t.access_ns = 90.0;
            t.ce_access_ns = 90.0; t.page_access_ns = 25.0;
            t.oe_access_ns = 25.0; t.write_cycle_ns = 90.0; return t;
        }
        static constexpr Timing s29gl128n_100ns() noexcept { return Timing{}; }
    };

    static constexpr std::uint32_t kSizeBytes = 16u * 1024u * 1024u;
    static constexpr std::uint32_t kSectorSizeBytes = 128u * 1024u;
    static constexpr std::uint32_t kSectors = kSizeBytes / kSectorSizeBytes;
    static constexpr std::uint32_t kPageSizeBytes = 16u;
    static constexpr std::uint32_t kWbPageSizeBytes = 32u;
    static constexpr std::uint32_t kWbMaxBytes = 32u;
    static constexpr std::uint16_t kManufacturerId = 0x0001u;
    static constexpr std::uint16_t kDeviceIdWord = 0x227Eu;
    static constexpr std::uint16_t kDeviceIdWord2 = 0x2221u;
    static constexpr std::uint16_t kDeviceIdWord3 = 0x2201u;

    explicit SpansionFlash(std::span<const std::uint8_t> image,
                           AddressMode mode = AddressMode::x16,
                           Density density = Density::gl128n)
        : SpansionFlash(image, mode, Timing{}, density) {}

    SpansionFlash(std::span<const std::uint8_t> image,
                  AddressMode mode, Timing timing,
                  Density density = Density::gl128n)
        : base_(image), addr_mode_(mode), timing_(timing), density_(density) {
        if (base_.size() < size_bytes())
            throw std::invalid_argument("flash image is smaller than selected density");
    }

    [[nodiscard]] std::uint32_t size_bytes() const noexcept {
        return static_cast<std::uint32_t>(density_);
    }
    [[nodiscard]] Density density() const noexcept { return density_; }
    [[nodiscard]] std::uint32_t device_sectors() const noexcept {
        return size_bytes() / kSectorSizeBytes;
    }
    [[nodiscard]] static constexpr std::uint32_t sector_count() noexcept { return kSectors; }
    [[nodiscard]] static constexpr std::uint32_t sector_size_bytes() noexcept { return kSectorSizeBytes; }
    [[nodiscard]] static constexpr std::uint32_t page_size_bytes() noexcept { return kPageSizeBytes; }
    [[nodiscard]] AddressMode address_mode() const noexcept { return addr_mode_; }
    [[nodiscard]] const Timing& timing() const noexcept { return timing_; }
    void set_timing(Timing t) noexcept { timing_ = t; }
    void set_address_mode(AddressMode m) noexcept { addr_mode_ = m; }

    // Pin-level fault layer (off by default).  The explicit path is:
    // address-generation byte address -> A22:A0 pin faults -> array cell
    // (with optional weak-cell flips) -> DQ15:DQ0 pin faults.
    void set_pin_faults(PinFaults faults) const noexcept {
        pin_faults_ = faults;
        last_address_bus_ = 0;
        last_data_bus_ = 0;
    }
    [[nodiscard]] PinFaults pin_faults() const noexcept { return pin_faults_; }
    void clear_pin_faults() const noexcept {
        pin_faults_ = PinFaults{};
        last_address_bus_ = 0;
        last_data_bus_ = 0;
    }
    [[nodiscard]] bool pin_faults_active() const noexcept {
        const auto& f = pin_faults_;
        return f.address_stuck_low || f.address_stuck_high ||
               f.address_open || f.data_stuck_low || f.data_stuck_high ||
               f.data_open || !weak_cell_flips_.empty();
    }
    void add_weak_cell_flip(std::uint32_t byte_address,
                            std::uint8_t xor_mask) const {
        if (xor_mask) weak_cell_flips_[byte_address] ^= xor_mask;
    }
    void clear_weak_cell_flips() const noexcept { weak_cell_flips_.clear(); }

    [[nodiscard]] std::uint8_t read_array_byte(std::uint32_t byte_addr) const {
        const auto a = apply_address_pins(byte_addr);
        auto value = raw_array_byte(a);
        const auto it = weak_cell_flips_.find(a);
        if (it != weak_cell_flips_.end()) value ^= it->second;
        return static_cast<std::uint8_t>(apply_data_pins(value) & 0xFFu);
    }

    [[nodiscard]] std::uint16_t read_array_word(std::uint32_t word_addr) const {
        const auto a = apply_address_pins(word_addr * 2u);
        auto lo = raw_array_byte(a);
        auto hi = raw_array_byte(a + 1u);
        if (auto it = weak_cell_flips_.find(a); it != weak_cell_flips_.end())
            lo ^= it->second;
        if (auto it = weak_cell_flips_.find(a + 1u); it != weak_cell_flips_.end())
            hi ^= it->second;
        return apply_data_pins(static_cast<std::uint16_t>(
            lo | (static_cast<std::uint16_t>(hi) << 8)));
    }

    [[nodiscard]] double read_latency_ns(std::uint32_t prev_bus_addr,
                                         std::uint32_t bus_addr) const noexcept {
        constexpr std::uint32_t page_mask = kPageSizeBytes - 1u;
        if ((prev_bus_addr & ~page_mask) == (bus_addr & ~page_mask))
            return timing_.page_access_ns;
        return timing_.access_ns;
    }

    [[nodiscard]] double read_latency_ns_bytes(std::uint32_t prev_byte,
                                               std::uint32_t byte_addr) const noexcept {
        constexpr std::uint32_t page_mask = kPageSizeBytes - 1u;
        if ((prev_byte & ~page_mask) == (byte_addr & ~page_mask))
            return timing_.page_access_ns;
        return timing_.access_ns;
    }

    [[nodiscard]] static std::uint64_t wait_cycles_for_latency(
        double latency_ns, double cpu_cycle_ns) noexcept {
        if (cpu_cycle_ns <= 0.0 || latency_ns <= cpu_cycle_ns) return 0;
        return static_cast<std::uint64_t>(
            std::ceil((latency_ns - cpu_cycle_ns) / cpu_cycle_ns));
    }

    [[nodiscard]] std::uint64_t minimum_write_cycles() const noexcept {
        return cycles_for_ns(timing_.write_cycle_ns);
    }
    [[nodiscard]] std::uint64_t program_busy_cycles() const noexcept {
        return cycles_for_ns(timing_.program_typ_us * 1000.0);
    }
    [[nodiscard]] std::uint64_t sector_erase_busy_cycles() const noexcept {
        return cycles_for_ns(timing_.sector_erase_typ_s * 1000000000.0);
    }
    [[nodiscard]] std::uint64_t chip_erase_busy_cycles() const noexcept {
        return cycles_for_ns(timing_.chip_erase_typ_s * 1000000000.0);
    }
    [[nodiscard]] bool timing_parameters_valid() const noexcept {
        return timing_.write_pulse_ns + timing_.write_pulse_high_ns
                   <= timing_.write_cycle_ns + 1e-9 &&
               timing_.address_setup_ns + timing_.address_hold_ns <=
                   timing_.write_cycle_ns + 1e-9 &&
               timing_.data_setup_ns + timing_.data_hold_ns <=
                   timing_.write_cycle_ns + 1e-9;
    }
    [[nodiscard]] std::uint64_t write_timing_violations() const noexcept {
        return write_timing_violations_;
    }
    [[nodiscard]] std::uint64_t reset_timing_violations() const noexcept {
        return reset_timing_violations_;
    }
    [[nodiscard]] std::uint64_t last_write_cycle() const noexcept {
        return last_write_cycle_;
    }

    [[nodiscard]] std::uint16_t read_bus(std::uint32_t bus_addr,
                                         std::uint64_t cycle = 0) {
        if (busy_until_ && busy_until_ <= cycle) {
            busy_until_ = 0;
            erasing_ = false;
            programming_ = false;
        }
        last_read_bus_addr_ = bus_addr;
        if (erase_suspended_ || program_suspended_) {
            if (erase_suspended_ &&
                byte_of(bus_addr) / kSectorSizeBytes == suspended_sector_)
                return apply_data_pins(static_cast<std::uint16_t>(0x0080u));
            // Reads from other sectors return array data while suspended.
            return apply_data_pins(addr_mode_ == AddressMode::x16
                ? raw_array_word(bus_addr) : raw_array_byte(bus_addr));
        }
        if (busy_until_ > cycle) return busy_read(cycle);
        if (wb_abort_) return abort_read();
        if (dq5_latched_) return apply_data_pins(static_cast<std::uint16_t>(
            (poll_data_ & 0x80u ? 0u : 0x80u) | 0x20u));
        if (bus_mode_ == BusMode::autoselect)
            return apply_data_pins(autoselect_read(bus_addr));
        if (bus_mode_ == BusMode::cfi)
            return apply_data_pins(cfi_read(bus_addr));
        return addr_mode_ == AddressMode::x16 ? read_array_word(bus_addr)
                                             : read_array_byte(bus_addr);
    }

    void write_cycle(std::uint32_t bus_addr, std::uint16_t value,
                     std::uint64_t cycle) {
        bus_addr = apply_address_pins(bus_addr);
        value = apply_data_pins(value);
        const auto lo = static_cast<std::uint8_t>(value & 0xFFu);
        if (ignore_next_write_) {
            ignore_next_write_ = false;
            return;
        }
        if (busy_until_ > cycle) {
            if (bus_mode_ == BusMode::array && !unknown_state_ &&
                (erasing_ || programming_)) {
                if (lo == 0xB0) {
                    suspended_remaining_ = busy_until_ - cycle;
                    busy_until_ = 0;
                    if (erasing_) erase_suspended_ = true;
                    else program_suspended_ = true;
                    suspended_sector_ = erasing_
                        ? static_cast<std::uint32_t>(erase_sector_)
                        : 0;
                }
            }
            return;
        }
        if (erase_suspended_ || program_suspended_) {
            if (lo == 0x30) {
                busy_until_ = cycle + suspended_remaining_;
                suspended_remaining_ = 0;
                erase_suspended_ = false;
                program_suspended_ = false;
                return;
            }
            if (lo == 0xF0) {
                bus_mode_ = BusMode::array;
                phase_ = Phase::idle;
                unlock_bypass_ = false;
                return;
            }
            return;
        }
        if (has_write_cycle_ &&
            cycle - last_write_cycle_ < minimum_write_cycles()) {
            ++write_timing_violations_;
            return;
        }
        has_write_cycle_ = true;
        last_write_cycle_ = cycle;
        if (unknown_state_) {
            if (lo == 0xF0) reset();
            return;
        }
        if (wb_abort_) {
            const auto a1 = unlock_a1();
            const auto a2 = unlock_a2();
            if (phase_ == Phase::idle) {
                if (bus_addr == a1 && lo == 0xAA) phase_ = Phase::abort_unlock1;
            } else if (phase_ == Phase::abort_unlock1) {
                if (bus_addr == a2 && lo == 0x55) phase_ = Phase::abort_unlock2;
                else if (lo == 0xF0) reset();
            } else if (phase_ == Phase::abort_unlock2) {
                if (bus_addr == a1 && lo == 0xF0) {
                    wb_abort_ = false;
                    dq1_ = false;
                    phase_ = Phase::idle;
                }
            }
            return;
        }
        if (bus_mode_ != BusMode::array) {
            if (lo == 0xF0) reset();
            return;
        }
        if (unlock_bypass_) {
            if (phase_ == Phase::bypass_program) {
                apply_program(bus_addr, value, cycle);
                phase_ = Phase::idle;
            } else if (phase_ == Phase::bypass_reset) {
                if (lo == 0x00) {
                    unlock_bypass_ = false;
                    bus_mode_ = BusMode::array;
                }
                phase_ = Phase::idle;
            } else if (phase_ == Phase::bypass_erase_confirm) {
                if (lo == 0x30) {
                    erase_sector_ = byte_of(bus_addr) / kSectorSizeBytes;
                    start_erase_sector(erase_sector_, cycle);
                } else if (lo == 0x10) {
                    start_chip_erase(cycle);
                } else {
                    set_unknown();
                }
                phase_ = Phase::idle;
            } else if (lo == 0xA0) {
                phase_ = Phase::bypass_program;
            } else if (lo == 0x90) {
                phase_ = Phase::bypass_reset;
            } else if (lo == 0x80) {
                phase_ = Phase::bypass_erase_confirm;
            } else if (lo == 0xF0) {
                reset();
            } else {
                set_unknown();
            }
            return;
        }
        const auto a1 = unlock_a1();
        const auto a2 = unlock_a2();
        switch (phase_) {
        case Phase::idle:
            if (lo == 0xF0) { reset(); return; }
            if (bus_addr == a1 && lo == 0xAA) { phase_ = Phase::unlock1; return; }
            if (bus_addr == cfi_query_addr() && lo == 0x98) {
                bus_mode_ = BusMode::cfi;
                return;
            }
            set_unknown();
            return;
        case Phase::unlock1:
            if (lo == 0xF0) { reset(); return; }
            phase_ = (bus_addr == a2 && lo == 0x55) ? Phase::unlock2 : Phase::idle;
            if (phase_ == Phase::idle) set_unknown();
            return;
        case Phase::unlock2:
            if (lo == 0xF0) { reset(); return; }
            if (lo == 0x25) {
                wb_sector_ = static_cast<std::uint8_t>(
                    byte_of(bus_addr) / kSectorSizeBytes);
                wb_data_.clear();
                wb_page_valid_ = false;
                wb_abort_ = false;
                phase_ = Phase::wb_count;
                return;
            }
            if (bus_addr != a1) { set_unknown(); return; }
            switch (lo) {
            case 0x90: bus_mode_ = BusMode::autoselect; phase_ = Phase::idle; return;
            case 0x98: bus_mode_ = BusMode::cfi; phase_ = Phase::idle; return;
            case 0xA0: phase_ = Phase::program; return;
            case 0x80: phase_ = Phase::erase_unlock1; return;
            case 0x20: unlock_bypass_ = true; phase_ = Phase::idle; return;
            default: set_unknown(); return;
            }
        case Phase::program:
            apply_program(bus_addr, value, cycle);
            phase_ = Phase::idle;
            return;
        case Phase::erase_unlock1:
            if (lo == 0xF0) { reset(); return; }
            phase_ = (bus_addr == a1 && lo == 0xAA) ? Phase::erase_unlock2 : Phase::idle;
            if (phase_ == Phase::idle) set_unknown();
            return;
        case Phase::erase_unlock2:
            if (lo == 0xF0) { reset(); return; }
            phase_ = (bus_addr == a2 && lo == 0x55) ? Phase::erase_confirm : Phase::idle;
            if (phase_ == Phase::idle) set_unknown();
            return;
        case Phase::erase_confirm:
            if (lo == 0x30) {
                erase_sector_ = byte_of(bus_addr) / kSectorSizeBytes;
                start_erase_sector(erase_sector_, cycle);
            } else if (lo == 0x10) {
                start_chip_erase(cycle);
            } else if (lo != 0xF0) {
                set_unknown();
                return;
            }
            phase_ = Phase::idle;
            return;
        case Phase::wb_count: {
            const auto max_count = addr_mode_ == AddressMode::x16 ? 16u : 32u;
            if (byte_of(bus_addr) / kSectorSizeBytes != wb_sector_ ||
                lo >= max_count) {
                start_write_buffer_abort();
                return;
            }
            wb_remaining_ = static_cast<std::uint8_t>(lo + 1u);
            phase_ = Phase::wb_load;
            return;
        }
        case Phase::wb_load: {
            if (byte_of(bus_addr) / kSectorSizeBytes != wb_sector_) {
                start_write_buffer_abort();
                return;
            }
            const auto page = byte_of(bus_addr) / kWbPageSizeBytes;
            if (!wb_page_valid_) {
                wb_page_ = page;
                wb_page_valid_ = true;
            } else if (page != wb_page_) {
                start_write_buffer_abort();
                return;
            }
            wb_data_[bus_addr] = value;
            wb_last_addr_ = bus_addr;
            wb_last_data_ = value;
            if (--wb_remaining_ == 0) phase_ = Phase::wb_confirm;
            return;
        }
        case Phase::wb_confirm:
            if (lo == 0x29 &&
                byte_of(bus_addr) / kSectorSizeBytes == wb_sector_) {
                commit_write_buffer(cycle);
            } else {
                start_write_buffer_abort();
            }
            return;
        case Phase::bypass_program:
        case Phase::bypass_reset:
        case Phase::bypass_erase_confirm:
        case Phase::abort_unlock1:
        case Phase::abort_unlock2:
            phase_ = Phase::idle;
            return;
        }
    }

    void reset() noexcept {
        bus_mode_ = BusMode::array;
        phase_ = Phase::idle;
        unlock_bypass_ = false;
        busy_until_ = 0;
        toggle_ = 0;
        erasing_ = false;
        programming_ = false;
        erase_suspended_ = false;
        program_suspended_ = false;
        suspended_remaining_ = 0;
        suspended_sector_ = 0;
        dq5_latched_ = false;
        dq1_ = false;
        wb_abort_ = false;
        wb_data_.clear();
        wb_remaining_ = 0;
        wb_page_valid_ = false;
        unknown_state_ = false;
        ignore_next_write_ = false;
    }

    // Power-up / RESET# pin behavior (S29GL512N.PDF pp.18, 53).  Optional
    // write-inhibit argument models WE#=CE#=VIL during power-up: the first
    // write edge is not accepted; the device is in array-read mode.
    void power_up(bool write_inhibited_on_power_up = false) noexcept {
        reset();
        if (write_inhibited_on_power_up) ignore_next_write_ = true;
    }

    [[nodiscard]] bool in_unknown_state() const noexcept { return unknown_state_; }
    [[nodiscard]] bool dq5_latched() const noexcept { return dq5_latched_; }
    [[nodiscard]] bool write_buffer_abort() const noexcept { return wb_abort_; }
    [[nodiscard]] bool suspended() const noexcept {
        return erase_suspended_ || program_suspended_;
    }

    // RESET# pin: pulse low for >= tRP, then tReady to read mode.
    bool hardware_reset(std::uint64_t cycle, double pulse_ns) noexcept {
        if (pulse_ns + 1e-9 < timing_.reset_pulse_ms * 1000000.0) {
            ++reset_timing_violations_;
            return false;
        }
        reset();
        const double ready_ns = timing_.reset_ready_ms * 1000000.0;
        busy_until_ = cycle + cycles_for_ns(ready_ns);
        return true;
    }

    [[nodiscard]] bool is_busy(std::uint64_t cycle) const noexcept {
        return busy_until_ > cycle && !erase_suspended_ && !program_suspended_;
    }
    [[nodiscard]] std::uint64_t busy_until_cycle() const noexcept { return busy_until_; }

    [[nodiscard]] static constexpr std::uint16_t cfi_word(std::uint32_t index) noexcept {
        switch (index) {
        case 0x10: return 0x0051; // 'Q'
        case 0x11: return 0x0052; // 'R'
        case 0x12: return 0x0059; // 'Y'
        case 0x13: return 0x0002;
        case 0x15: return 0x0040;
        case 0x1B: return 0x0027; // VCC min 2.7 V
        case 0x1C: return 0x0036; // VCC max 3.6 V
        case 0x1F: return 0x0007; // single word program typ 2^7 us
        case 0x20: return 0x0007; // min buffer write typ 2^7 us
        case 0x21: return 0x000A; // sector erase typ 2^10 ms
        case 0x23: return 0x0001; // max word write = 2^1 * typ
        case 0x24: return 0x0005;
        case 0x25: return 0x0004;
        case 0x27: return 0x0018; // 128 Mbit (S29GL128N)
        case 0x28: return 0x0002; // x8/x16 interface
        case 0x2A: return 0x0005; // 32-byte write buffer
        case 0x2C: return 0x0001; // one erase block region
        case 0x2D: return 0x007F; // 128 uniform sectors
        case 0x30: return 0x0002; // 128 Mbit region size field
        case 0x40: return 0x0050; // 'P'
        case 0x41: return 0x0052; // 'R'
        case 0x42: return 0x0049; // 'I'
        case 0x43: return 0x0031; // '1'
        case 0x44: return 0x0033; // '3'
        case 0x45: return 0x0010; // address-sensitive unlock
        case 0x46: return 0x0002; // erase suspend read/write
        case 0x47: return 0x0001; // sector protect
        case 0x49: return 0x0008; // Advanced Sector Protection
        case 0x4C: return 0x0002; // 8-word page mode
        default: return 0x0000;
        }
    }

    [[nodiscard]] static constexpr std::uint8_t cfi_byte(std::uint32_t byte_index) noexcept {
        const auto word = cfi_word(byte_index / 2u);
        return (byte_index & 1u) ? static_cast<std::uint8_t>(word >> 8)
                                 : static_cast<std::uint8_t>(word & 0xFF);
    }

private:
    enum class BusMode : std::uint8_t { array, autoselect, cfi };
    enum class Phase : std::uint8_t {
        idle, unlock1, unlock2, program,
        erase_unlock1, erase_unlock2, erase_confirm,
        bypass_program, bypass_reset, bypass_erase_confirm,
        wb_count, wb_load, wb_confirm,
        abort_unlock1, abort_unlock2
    };

    [[nodiscard]] std::uint8_t raw_array_byte(std::uint32_t byte_addr) const {
        if (byte_addr >= size_bytes()) return 0xFF;
        const auto sector = byte_addr / kSectorSizeBytes;
        const auto it = programmed_.find(byte_addr);
        if (it != programmed_.end()) return it->second;
        return erased_[sector] ? 0xFF : base_[byte_addr];
    }
    [[nodiscard]] std::uint16_t raw_array_word(std::uint32_t word_addr) const {
        return static_cast<std::uint16_t>(
            raw_array_byte(word_addr * 2u) |
            (static_cast<std::uint16_t>(raw_array_byte(word_addr * 2u + 1u)) << 8));
    }
    void set_unknown() noexcept {
        unknown_state_ = true;
        phase_ = Phase::idle;
    }
    [[nodiscard]] std::uint32_t apply_address_pins(std::uint32_t addr) const noexcept {
        const auto& f = pin_faults_;
        if (!(f.address_stuck_low || f.address_stuck_high || f.address_open)) {
            last_address_bus_ = addr;
            return addr;
        }
        constexpr std::uint32_t mask23 = 0x007FFFFFu;
        std::uint32_t v = addr & mask23;
        const auto open = f.address_open & mask23;
        v = (v & ~open) | (last_address_bus_ & open);
        v = (v & ~f.address_stuck_low) | f.address_stuck_high;
        last_address_bus_ = v & mask23;
        return v;
    }
    [[nodiscard]] std::uint16_t apply_data_pins(std::uint16_t value) const noexcept {
        const auto& f = pin_faults_;
        if (!(f.data_stuck_low || f.data_stuck_high || f.data_open)) {
            last_data_bus_ = value;
            return value;
        }
        auto v = value;
        v = (v & ~f.data_open) | (last_data_bus_ & f.data_open);
        v = (v & ~f.data_stuck_low) | f.data_stuck_high;
        last_data_bus_ = v;
        return v;
    }

    [[nodiscard]] std::uint32_t byte_of(std::uint32_t bus_addr) const noexcept {
        return addr_mode_ == AddressMode::x16 ? bus_addr * 2u : bus_addr;
    }
    [[nodiscard]] constexpr std::uint32_t unlock_a1() const noexcept {
        return addr_mode_ == AddressMode::x16 ? 0x555u : 0xAAAu;
    }
    [[nodiscard]] constexpr std::uint32_t unlock_a2() const noexcept {
        return addr_mode_ == AddressMode::x16 ? 0x2AAu : 0x555u;
    }
    [[nodiscard]] constexpr std::uint32_t cfi_query_addr() const noexcept {
        return addr_mode_ == AddressMode::x16 ? 0x55u : 0xAAu;
    }
    [[nodiscard]] std::uint64_t cycles_for_ns(double ns) const noexcept {
        const auto cycles = std::ceil(ns / timing_.bus_cycle_ns);
        return cycles < 1.0 ? 1u : static_cast<std::uint64_t>(cycles);
    }

    [[nodiscard]] std::uint16_t device_id_cycle2() const noexcept {
        switch (density_) {
        case Density::gl256n: return 0x2222u;
        case Density::gl512n: return 0x2223u;
        case Density::gl128n:
        default: return kDeviceIdWord2;
        }
    }
    [[nodiscard]] std::uint16_t autoselect_read(std::uint32_t bus_addr) const noexcept {
        const auto low = bus_addr & 0xFFu;
        if (addr_mode_ == AddressMode::x16) {
            switch (low) {
            case 0x00: return kManufacturerId;
            case 0x01: return kDeviceIdWord;
            case 0x0E: return device_id_cycle2();
            case 0x0F: return kDeviceIdWord3;
            case 0x02: return 0x0000; // sector unprotected
            default: return 0x0000;
            }
        }
        switch (low) {
        case 0x00: return 0x01;
        case 0x02: return 0x7E;
        case 0x1C: return static_cast<std::uint8_t>(device_id_cycle2() & 0xFFu);
        case 0x1E: return 0x01;
        case 0x04: return 0x00;
        default: return 0x00;
        }
    }

    [[nodiscard]] std::uint16_t cfi_read(std::uint32_t bus_addr) const noexcept {
        const auto index = addr_mode_ == AddressMode::x16 ? bus_addr : bus_addr / 2u;
        if (index > 0x7Fu) return 0;
        std::uint16_t word = cfi_word(index);
        if (index == 0x27) {
            word = density_ == Density::gl512n ? 0x001Au
                 : (density_ == Density::gl256n ? 0x0019u : 0x0018u);
        } else if (index == 0x2D) {
            word = static_cast<std::uint16_t>(device_sectors() - 1u);
        } else if (index == 0x2E) {
            word = density_ == Density::gl512n ? 0x0001u : 0x0000u;
        }
        if (addr_mode_ == AddressMode::x16) return word;
        return static_cast<std::uint8_t>((bus_addr & 1u) ? (word >> 8) : (word & 0xFF));
    }

    [[nodiscard]] std::uint16_t busy_read(std::uint64_t cycle) noexcept {
        (void)cycle;
        toggle_ ^= 0x40;
        std::uint8_t status = toggle_;
        if (erasing_) {
            status &= static_cast<std::uint8_t>(~0x80); // DQ7 = 0 during erase
            status |= 0x08;                              // DQ3 erase timer
        } else {
            status |= (poll_data_ & 0x80) ? 0x00 : 0x80;
            status |= 0x08;
        }
        if (dq5_latched_) status |= 0x20;
        if (dq1_) status |= 0x02;
        return status;
    }
    [[nodiscard]] std::uint16_t abort_read() noexcept {
        toggle_ ^= 0x40;
        std::uint8_t status = toggle_;
        status |= (wb_last_data_ & 0x80u) ? 0x00u : 0x80u;
        status |= 0x02; // DQ1 = write-to-buffer abort
        status &= static_cast<std::uint8_t>(~0x20u); // DQ5 = 0
        return status;
    }
    void start_write_buffer_abort() noexcept {
        wb_abort_ = true;
        dq1_ = true;
        phase_ = Phase::idle;
        wb_data_.clear();
        wb_remaining_ = 0;
    }
    void commit_write_buffer(std::uint64_t cycle) {
        bool failed = false;
        for (const auto& [addr, word] : wb_data_) {
            const auto byte_addr = byte_of(addr);
            if (addr_mode_ == AddressMode::x16) {
                const auto old0 = raw_array_byte(byte_addr);
                const auto old1 = raw_array_byte(byte_addr + 1u);
                const auto new0 = static_cast<std::uint8_t>(old0 & (word & 0xFF));
                const auto new1 = static_cast<std::uint8_t>(old1 & (word >> 8));
                if ((static_cast<std::uint8_t>(~old0) & (word & 0xFF)) != 0 ||
                    (static_cast<std::uint8_t>(~old1) & (word >> 8)) != 0)
                    failed = true;
                programmed_[byte_addr] = new0;
                programmed_[byte_addr + 1u] = new1;
            } else {
                const auto old = raw_array_byte(byte_addr);
                const auto next = static_cast<std::uint8_t>(old & (word & 0xFF));
                if ((static_cast<std::uint8_t>(~old) & (word & 0xFF)) != 0)
                    failed = true;
                programmed_[byte_addr] = next;
            }
        }
        if (failed) dq5_latched_ = true;
        poll_data_ = wb_last_data_;
        erasing_ = false;
        programming_ = true;
        busy_until_ = cycle + program_busy_cycles();
        phase_ = Phase::idle;
        wb_data_.clear();
        wb_remaining_ = 0;
        wb_page_valid_ = false;
    }

    void apply_program(std::uint32_t bus_addr, std::uint16_t value,
                       std::uint64_t cycle) {
        const auto byte_addr = byte_of(bus_addr);
        bool failed = false;
        if (addr_mode_ == AddressMode::x16) {
            const auto old0 = raw_array_byte(byte_addr);
            const auto old1 = raw_array_byte(byte_addr + 1u);
            const auto new0 = static_cast<std::uint8_t>(old0 & (value & 0xFF));
            const auto new1 = static_cast<std::uint8_t>(old1 & (value >> 8));
            if ((static_cast<std::uint8_t>(~old0) & (value & 0xFF)) != 0 ||
                (static_cast<std::uint8_t>(~old1) & (value >> 8)) != 0)
                failed = true;
            programmed_[byte_addr] = new0;
            programmed_[byte_addr + 1u] = new1;
        } else {
            const auto old = raw_array_byte(byte_addr);
            const auto next = static_cast<std::uint8_t>(old & (value & 0xFF));
            if ((static_cast<std::uint8_t>(~old) & (value & 0xFF)) != 0)
                failed = true;
            programmed_[byte_addr] = next;
        }
        if (failed) dq5_latched_ = true;
        poll_data_ = value;
        erasing_ = false;
        programming_ = true;
        busy_until_ = cycle + program_busy_cycles();
    }

    void start_erase_sector(std::uint32_t sector, std::uint64_t cycle) {
        if (sector >= device_sectors()) return;
        erased_[sector] = true;
        const auto lo = sector * kSectorSizeBytes;
        const auto hi = lo + kSectorSizeBytes;
        for (auto it = programmed_.begin(); it != programmed_.end();) {
            if (it->first >= lo && it->first < hi) it = programmed_.erase(it);
            else ++it;
        }
        erasing_ = true;
        programming_ = false;
        erase_sector_ = sector;
        busy_until_ = cycle + sector_erase_busy_cycles();
    }

    void start_chip_erase(std::uint64_t cycle) {
        for (std::uint32_t s = 0; s < device_sectors(); ++s) erased_[s] = true;
        programmed_.clear();
        erasing_ = true;
        programming_ = false;
        erase_sector_ = 0;
        busy_until_ = cycle + chip_erase_busy_cycles();
    }

    std::span<const std::uint8_t> base_;
    AddressMode addr_mode_;
    Timing timing_;
    Density density_{Density::gl128n};
    mutable PinFaults pin_faults_{};
    mutable std::uint32_t last_address_bus_{0};
    mutable std::uint16_t last_data_bus_{0};
    mutable std::unordered_map<std::uint32_t, std::uint8_t> weak_cell_flips_{};
    BusMode bus_mode_{BusMode::array};
    Phase phase_{Phase::idle};
    bool unlock_bypass_{false};
    bool erasing_{false};
    std::uint16_t poll_data_{0};
    std::uint8_t toggle_{0};
    std::uint64_t busy_until_{0};
    bool has_write_cycle_{false};
    std::uint64_t last_write_cycle_{0};
    std::uint64_t write_timing_violations_{0};
    std::uint64_t reset_timing_violations_{0};
    std::uint32_t last_read_bus_addr_{0};
    std::array<bool, kSectors> erased_{};
    std::unordered_map<std::uint32_t, std::uint8_t> programmed_{};
    bool programming_{false};
    bool erase_suspended_{false};
    bool program_suspended_{false};
    std::uint64_t suspended_remaining_{0};
    std::uint32_t erase_sector_{0};
    std::uint32_t suspended_sector_{0};
    bool dq5_latched_{false};
    bool dq1_{false};
    bool wb_abort_{false};
    bool wb_page_valid_{false};
    std::uint32_t wb_page_{0};
    std::uint32_t wb_sector_{0};
    std::uint8_t wb_remaining_{0};
    std::uint32_t wb_last_addr_{0};
    std::uint16_t wb_last_data_{0};
    std::unordered_map<std::uint32_t, std::uint16_t> wb_data_{};
    bool unknown_state_{false};
    bool ignore_next_write_{false};
};

} // namespace cvt
