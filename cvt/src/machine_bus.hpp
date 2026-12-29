#pragma once

#include "audio_event.hpp"
#include "input.hpp"
#include "board_memory.hpp"
#include "ppu.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace cvt {

class MachineBus final {
public:
    enum class VideoFetch : std::uint8_t { background, sprite, cpu };
    explicit MachineBus(std::span<const std::uint8_t> flash,
                        int xresinip = 0);
    [[nodiscard]] std::uint8_t read(std::uint16_t address);
    void write(std::uint16_t address, std::uint8_t value);
    [[nodiscard]] std::uint8_t read_opcode(std::uint16_t address);
    [[nodiscard]] std::uint8_t read_vector(std::uint16_t address, bool reset = false);
    [[nodiscard]] std::uint8_t xq_outputs() const noexcept {
        return input_.xq_outputs();
    }
    [[nodiscard]] bool irq_line_level() const noexcept {
        return irq_scanline_pending_ || irq_clock_pending_ || irq_pcm_pending_;
    }
    [[nodiscard]] std::uint32_t take_dma_stall() noexcept {
        const auto cycles = pending_dma_cycles_;
        pending_dma_cycles_ = 0;
        return cycles;
    }
    // Spansion flash read-timing wait states accumulated by the current
    // instruction (0 on the stock 1.8/5 MHz VT18 clocks when tACC fits in
    // one CPU cycle; non-zero for slow flash timing profiles or faster buses).
    [[nodiscard]] std::uint64_t take_flash_wait_cycles() noexcept {
        const auto cycles = pending_flash_wait_cycles_;
        pending_flash_wait_cycles_ = 0;
        return cycles;
    }
    [[nodiscard]] std::uint64_t flash_read_count() const noexcept {
        return flash_read_count_;
    }
    [[nodiscard]] std::uint64_t flash_wait_cycles_total() const noexcept {
        return flash_wait_cycles_total_;
    }
    [[nodiscard]] std::uint64_t flash_device_write_cycles() const noexcept {
        return flash_device_write_cycles_;
    }
    [[nodiscard]] std::uint64_t flash_timing_risk_events() const noexcept {
        return flash_timing_risk_events_;
    }
    void set_cpu_pc(std::uint16_t pc) noexcept {
        cpu_pc_ = pc;
        if (footprint_enabled_) ++footprint_instruction_count_;
    }
    void set_cpu_cycle(std::uint64_t cycle) noexcept {
        current_cpu_cycle_ = cycle;
        instruction_cpu_hz_ = cpu_clock_hz();
    }
    // Instruction-level CPU core: an absolute-mode $2002 read happens on the
    // final bus cycle, so the bus needs the decoded instruction length to
    // sample the PPU at that point (A9 p.38 keeps D7 live; the cycle order is
    // 6502-lineage and is IMAGE-PROVEN by TACTFUL MONKEY, id 128).
    void set_instruction_cycles(std::uint32_t cycles) noexcept {
        instruction_cycles_ = cycles;
    }
    [[nodiscard]] double elapsed_seconds() const noexcept { return elapsed_seconds_; }
    void set_audio_capture_enabled(bool enabled) noexcept {
        audio_capture_enabled_ = enabled;
        if (!enabled) audio_events_.clear();
    }
    // Diagnostic-only bus write log (off by default); used by the headless
    // rendering harness to attribute mid-frame splits.
    struct RegisterLogEntry {
        std::uint64_t frame;
        std::uint16_t line, dot, address;
        std::uint8_t value;
        std::uint64_t cpu_cycle;
        // Latched $2005/$2006 sequence state *before* the write (bit0
        // video, bit1 scroll) and the retained $2005 horizontal byte.
        // Diagnostic only: lets an offline pass tell a completed $2006
        // write from an incomplete one and compare AD1:0 with HCOOR2:1.
        std::uint8_t aux{0};
        std::uint8_t scroll_x{0};
        std::uint16_t pc{0};
        // Pre-write opcode-fetch transform state: bit0 enabled, bits 1:2
        // mode (0 swap45, 1 cheertone).
        std::uint8_t scramble{0};
    };
    void set_register_log_enabled(bool enabled) noexcept {
        register_log_enabled_ = enabled;
        if (!enabled) register_log_.clear();
    }
    [[nodiscard]] const std::vector<RegisterLogEntry>&
    register_log() const noexcept { return register_log_; }
    // Step 0 diagnostic: after every $4107-$410B write, record the physical
    // address cvt computes for each 8 KiB window.
    struct BankTraceEntry {
        std::uint64_t cycle;
        std::uint64_t frame;
        std::uint16_t pc;
        std::uint16_t address;
        std::uint8_t value;
        std::uint32_t p8000, pa000, pc000, pe000;
    };
    void set_bank_trace_enabled(bool enabled) noexcept {
        bank_trace_enabled_ = enabled;
        if (!enabled) bank_trace_.clear();
    }
    [[nodiscard]] const std::vector<BankTraceEntry>&
    bank_trace() const noexcept { return bank_trace_; }
    [[nodiscard]] std::vector<AudioEvent> take_audio_events() noexcept {
        auto events = std::move(audio_events_);
        audio_events_.clear();
        return events;
    }
    // Diagnostic-only per-address/kind/value access statistics for
    // $4000-$41FF.  Enabled by the survey envelope mode; off by default.
    struct IoAccessStat {
        std::uint64_t count{0};
        std::uint64_t first_frame{0};
        std::uint16_t first_pc{0};
        std::uint8_t first_value{0};
    };
    void set_io_access_log_enabled(bool enabled) noexcept {
        io_access_log_enabled_ = enabled;
        if (!enabled) io_access_log_.clear();
    }
    [[nodiscard]] const std::map<std::uint32_t, IoAccessStat>&
    io_access_log() const noexcept { return io_access_log_; }
    void tick(std::uint32_t cpu_cycles);
    void reset();
    void tick_ppu_scanline(std::uint16_t scanline) noexcept;
    void update_a9_status(std::uint16_t scanline);
    void vram_journal_frame_end() noexcept;
    void begin_render_frame() noexcept;
    void apply_render_vram_line(std::uint16_t line) noexcept;
    void end_render_frame() noexcept;
    void apply_render_scanline_state(const Ppu::ScanlineState& state) noexcept;
    [[nodiscard]] const Ppu::ScanlineState* scanline_state_for_render(std::uint16_t line) const noexcept {
        return ppu_.scanline_state_for_render(line);
    }
    [[nodiscard]] bool has_scanline_history() const noexcept { return ppu_.has_scanline_history(); }
    [[nodiscard]] bool scanline_history_static() const noexcept { return ppu_.scanline_history_static(); }
    [[nodiscard]] bool take_nmi() noexcept {
        const bool pending = nmi_pending_;
        nmi_pending_ = false;
        return pending;
    }
    [[nodiscard]] Ppu& ppu() noexcept { return ppu_; }
    [[nodiscard]] const Ppu& ppu() const noexcept { return ppu_; }
    void set_controller(unsigned port, std::uint8_t mask) { input_.set_controller(port, mask); }
    [[nodiscard]] static constexpr std::uint8_t input_pressed_level() noexcept {
        return 1;
    }
    std::uint16_t cpu_pc_{0};
    void set_peripheral_input(unsigned port, std::uint8_t value,
                              std::uint8_t mask) {
        input_.set_peripheral_input(port, value, mask);
    }
    void set_button(unsigned port, unsigned button_bit, bool pressed) { input_.set_button(port, button_bit, pressed); }
    // Gate-only conservative model: if the board's program RAM is 2 KiB, the
    // upper half mirrors.  Default off, so behaviour is unchanged unless a
    // gating run asks for it (docs/np_launch6_blackscreen_research Z4).
    void set_ram_2k(bool on) noexcept {
        ram_2k_ = on;
        update_ram_decode_();
    }
    // Oracle/gate profile: only $0F00-$0FFF aliases $0700-$07FF.  T1 does
    // not test this pair; it reproduces the hardware all-Alien failure of the
    // d79 slot-in-$0F18 loader without breaking T1.
    void set_ram_page0f_alias_07(bool on) noexcept {
        ram_page0f_alias_07_ = on;
        update_ram_decode_();
    }
    [[nodiscard]] bool ram_page0f_alias_07() const noexcept {
        return ram_page0f_alias_07_;
    }
    void set_ram_decode(BoardMemory::RamDecode d) noexcept {
        board_.set_ram_decode(d);
        update_context_ram_decode_();
    }
    [[nodiscard]] BoardMemory::RamDecode ram_decode() const noexcept {
        return board_.ram_decode();
    }
    void set_low_ram_mirrors_1000(bool on) noexcept {
        board_.set_low_ram_mirrors_1000(on);
    }
    [[nodiscard]] bool low_ram_mirrors_1000() const noexcept {
        return board_.low_ram_mirrors_1000();
    }
    // Gate-only alternative to the final-cycle $2002.D7 sample.
    void set_status_sample_start(bool on) noexcept { status_sample_start_ = on; }
    // G2: NES-style $0800-$0FFF mirror onto $0000-$07FF.
    void set_ram_mirror_0800(bool on) noexcept {
        ram_mirror_0800_ = on;
        update_ram_decode_();
    }
    // G4: no external writable CHR window (VRWB ignored).
    void set_no_external_chr_ram(bool on) noexcept { no_external_chr_ram_ = on; }
    // G3: after the launch hand-off, ignore direct $4107-$410A writes.
    void set_runtime_bank_lock(bool on) noexcept { runtime_bank_lock_ = on; }
    // Inference flips (opt-in; default behaviour is unchanged).
    enum class SramMode { a9, none, size2k, size4k, size8k };
    void set_sram_mode(SramMode mode) noexcept { sram_mode_ = mode; }
    // Extension-window models for the A9 "Extension RAM area" $6000-$7FFF.
    // a9 keeps the existing behaviour; the others are opt-in gate models.
    enum class ExtWindow { a9, ram8k, alias4k, open00, openff, openbus,
                           flash_alias };
    void set_ext_window(ExtWindow mode) noexcept { ext_window_ = mode; }
    void set_aperture_d5_from_write(bool on) noexcept {
        aperture_d5_from_write_ = on;
    }
    void set_a000_invert(bool on) noexcept { a000_invert_ = on; }
    // Alternative read model: the PPU's $2010-$201F block has no read port.
    void set_ppu_read_open_bus(bool on) noexcept { ppu_read_open_bus_ = on; }
    // 0 = $410B.D7 (current), 1 = $4101.D7, 2 = either.
    void set_tsyn_precedence(int mode) noexcept { tsyn_precedence_ = mode; }
    // Unproven $411C values: 0 = keep current mode, 1 = transform on,
    // 2 = transform off.
    void set_411c_unknown(int mode) noexcept { unknown_411c_mode_ = mode; }
    // Timing sweeps: scale the PPU dots per CPU cycle (1.0 = stock) and
    // shift the visible scanline window used by the line timer.
    void set_cpu_speed_scale(double scale) noexcept {
        cpu_speed_scale_ = scale > 0.0 ? scale : 1.0;
        clock_irq_period_ = cpu_cycles_per_frame();
    }
    void set_scanline_offset(int offset) noexcept { scanline_offset_ = offset; }
    // Prove game code never touches the shim RAM window $0800-$0FFF.
    void set_ram_window_watch(bool on) noexcept { ram_window_watch_ = on; }
    struct RamWindowViolation {
        std::uint64_t cycle;
        std::uint64_t frame;
        std::uint16_t pc;
        std::uint16_t address;
        std::uint8_t value;
        bool write;
    };
    [[nodiscard]] const std::vector<RamWindowViolation>&
    ram_window_violations() const noexcept { return ram_window_violations_; }
    // Low-RAM protected-range watch (game-PC writes only; shim/ROM code below
    // $8000 is excluded, and survey arms it at the first game opcode after
    // handoff).  Used by the Addendum 3 long randomized-input proof for
    // titles whose shim stays in low RAM.
    struct LowWatchRange { std::uint16_t lo, hi; };
    void add_low_watch_range(std::uint16_t lo, std::uint16_t hi) noexcept {
        low_watch_ranges_.push_back({lo, hi});
    }
    void set_low_watch(bool on) noexcept { low_watch_enabled_ = on; }
    [[nodiscard]] const std::vector<RamWindowViolation>&
    low_watch_violations() const noexcept { return low_watch_violations_; }
    // CHR-RAM fallback study: every CPU $2007 write, with the PPU address
    // before the write.  Off by default.
    struct ChrUploadEntry {
        std::uint64_t cycle;
        std::uint64_t frame;
        std::uint16_t line, dot, pc;
        std::uint16_t ppu_address;
        std::uint8_t value;
        std::uint16_t src, dst, len;  // upload params ($00-$05) at write time
    };
    void set_chr_upload_log(bool on) noexcept { chr_upload_log_ = on; }
    [[nodiscard]] const std::vector<ChrUploadEntry>&
    chr_upload_log() const noexcept { return chr_upload_log_entries_; }
    // External-SRAM use: game-code reads/writes in $6000-$7FFF.  The board
    // has no external SRAM (authoritative), so any hit is a title that needs
    // a patch or removal.
    struct ExtRamAccess {
        std::uint64_t cycle;
        std::uint64_t frame;
        std::uint16_t pc;
        std::uint16_t address;
        std::uint8_t value;
        bool write;
    };
    void set_ext_ram_watch(bool on) noexcept { ext_ram_watch_ = on; }
    [[nodiscard]] const std::vector<ExtRamAccess>&
    ext_ram_accesses() const noexcept { return ext_ram_accesses_; }
    [[nodiscard]] unsigned long long ext_ram_watch_reads() const noexcept {
        return ext_ram_watch_reads_;
    }
    [[nodiscard]] unsigned long long ext_ram_watch_writes() const noexcept {
        return ext_ram_watch_writes_;
    }
    // G1: strict aperture.  Non-MMC3/NROM raw $8000+ writes are violations.
    void set_mapper_code(int mapper) noexcept { mapper_code_ = mapper; }
    void set_strict_aperture(bool on) noexcept { strict_aperture_ = on; }
    struct ApertureViolation {
        std::uint64_t cycle;
        std::uint16_t pc;
        std::uint16_t address;
        std::uint8_t value;
    };
    struct BlockedBankWrite {
        std::uint64_t cycle;
        std::uint64_t frame;
        std::uint16_t pc;
        std::uint16_t address;
        std::uint8_t value;
    };
    [[nodiscard]] const std::vector<BlockedBankWrite>&
    blocked_bank_writes() const noexcept { return blocked_bank_writes_; }
    [[nodiscard]] const std::vector<ApertureViolation>&
    aperture_violations() const noexcept { return aperture_violations_; }
    [[nodiscard]] std::uint16_t ram_index(std::uint16_t address) const noexcept {
        return board_.ram_index(address);
    }
    [[nodiscard]] std::uint8_t ram(std::uint16_t address) const noexcept {
        return board_.ram_byte(address);
    }
    // Test harness only: seed power-on RAM before calling Machine::reset().
    void set_ram_byte_for_harness(std::uint16_t address,
                                  std::uint8_t value) noexcept {
        board_.set_ram_byte(address, value);
    }
    void set_external_ram_byte_for_harness(std::uint16_t address,
                                           std::uint8_t value) noexcept {
        board_.set_external_ram_byte(address, value);
    }
    [[nodiscard]] std::uint8_t external_ram_byte(std::uint16_t address) const noexcept {
        return board_.external_ram_byte(static_cast<std::uint16_t>(address & 0x1FFF));
    }
    [[nodiscard]] unsigned long long unbacked_sram_accesses() const noexcept {
        return unbacked_sram_accesses_;
    }
    // Diagnostic only: external video-memory writes (XRC=0, IVRCH off).
    // The fixed 240 image uses read-only video flash; the custom cartridge
    // uses the datasheet's writable video RAM path for CHR-RAM titles.
    [[nodiscard]] unsigned long long external_chr_write_count() const noexcept {
        return external_chr_writes_;
    }
    // Diagnostic only: counts accesses to modelled-board features that this
    // image does not exercise (currently the A9 $41xx register block beyond
    // the modelled subset).  It never changes behaviour.
    [[nodiscard]] unsigned long long model_warning_count() const noexcept {
        return model_warning_count_;
    }
    // Diagnostic state for the $411C opcode-fetch transform model.
    [[nodiscard]] bool scramble_enabled() const noexcept {
        return scramble_enabled_;
    }
    [[nodiscard]] std::uint8_t scramble_mode_code() const noexcept {
        return static_cast<std::uint8_t>(scramble_mode_);
    }
    // $411C values outside {$05,$07,$C5} are unproven.  $C5 is modelled
    // (image-proven cheertone header) but non-stock, so it has its own
    // informational counter.
    [[nodiscard]] unsigned long long unproven_411c_values() const noexcept {
        return unproven_411c_values_;
    }
    [[nodiscard]] unsigned long long unproven_411c_writes() const noexcept {
        return unproven_411c_writes_;
    }
    [[nodiscard]] unsigned long long modelled_nonstock_411c_writes() const noexcept {
        return modelled_nonstock_411c_writes_;
    }
    [[nodiscard]] bool warned_411c_read() const noexcept {
        return warned_write_only_[0x1C];
    }
    // Diagnostic record of the first N unmodelled-register accesses.  The
    // count above stays authoritative; this ring only names the sites.
    struct ModelWarning {
        std::uint64_t frame;
        std::uint16_t line, dot, address, pc;
        std::uint8_t value;
        bool write;
    };
    static constexpr std::size_t kModelWarningLogMax = 64;
    [[nodiscard]] const std::vector<ModelWarning>& model_warning_log()
        const noexcept {
        return model_warning_log_;
    }
    // Diagnostic-only record of which hardware features this run touched.
    // It is cumulative across reset and never changes behaviour.  The 240
    // image defines the exercised set; a custom ROM can be compared against
    // it with tools/bench/feature_coverage.py.
    struct FeatureSet {
        std::array<bool, 8> ppu_read{}, ppu_write{};
        std::array<bool, 0x200> io_read{}, io_write{}; // $4000-$41FF
        std::array<std::array<std::uint32_t, 0x100>, 8> ppu_write_values{};
        std::array<std::array<std::uint32_t, 0x100>, 11> extended_write_values{};
        std::array<std::array<std::uint32_t, 0x100>, 3> apu_write_values{};
        std::array<std::array<std::uint32_t, 0x100>, 3> pcm_write_values{};
        std::array<std::array<std::uint32_t, 0x100>, 0x20> bank_write_values{};
        std::array<bool, 0x2000> cpu_ram_read_addresses{}, cpu_ram_write_addresses{};
        std::array<bool, 0x2000> ext_ram_read_addresses{}, ext_ram_write_addresses{};
        std::array<std::uint64_t, 0x100> opcode_counts{};
        std::uint64_t scanline_irq_assertions{0}, clock_irq_assertions{0};
        std::uint64_t pcm_irq_assertions{0};
        bool opcode_fetch_from_ram{false}, opcode_fetch_from_flash{false};
        bool status_read_with_display_off{false};
        bool ext_ram_read{false}, ext_ram_write{false};
        bool legacy_mapper_write{false}, a131_write{false};
    };
    [[nodiscard]] const FeatureSet& features() const noexcept {
        return features_;
    }
    // WP1 footprint recorder (diagnostic only; off by default, never changes
    // execution).  It records exact address bitmaps, register values, flash
    // mappings/writes and bank-switch latency for one image/row.
    using FootprintBankState = std::array<std::uint8_t, 11>;
    using FootprintVideoBankState = std::array<std::uint8_t, 14>;
    struct FootprintFlashReadKey {
        FootprintBankState bank{};
        std::uint16_t cpu_address{0};
        std::uint32_t physical{0};
        bool operator<(const FootprintFlashReadKey& o) const noexcept {
            return std::tie(bank, cpu_address, physical) <
                   std::tie(o.bank, o.cpu_address, o.physical);
        }
    };
    struct FootprintVideoReadKey {
        FootprintVideoBankState bank{};
        std::uint16_t ppu_address{0};
        std::uint32_t physical{0};
        std::uint8_t flags{0};
        bool operator<(const FootprintVideoReadKey& o) const noexcept {
            return std::tie(bank, ppu_address, physical, flags) <
                   std::tie(o.bank, o.ppu_address, o.physical, o.flags);
        }
    };
    struct FootprintFlashWriteKey {
        std::uint16_t address{0};
        std::uint8_t value{0};
        FootprintBankState bank{};
        bool fwen{false};
        bool operator<(const FootprintFlashWriteKey& o) const noexcept {
            return std::tie(address, value, bank, fwen) <
                   std::tie(o.address, o.value, o.bank, o.fwen);
        }
    };
    struct FootprintBankSwitchKey {
        std::uint16_t reg{0};
        std::uint8_t value{0};
        std::uint8_t affected_mask{0};
        bool code_in_remapped_window{false};
        std::uint64_t cycles{0};
        std::uint32_t instructions{0};
        bool operator<(const FootprintBankSwitchKey& o) const noexcept {
            return std::tie(reg, value, affected_mask,
                            code_in_remapped_window, cycles, instructions) <
                   std::tie(o.reg, o.value, o.affected_mask,
                            o.code_in_remapped_window, o.cycles, o.instructions);
        }
    };
    struct FootprintStat {
        std::uint64_t count{0};
        std::uint64_t first_frame{0};
        std::uint16_t first_pc{0};
    };
    struct Footprint {
        std::array<bool, 0x2000> ram_read{};
        std::array<bool, 0x2000> ram_write{};
        std::array<bool, 0x2000> ram_read_before_write{};
        std::array<bool, 0x2000> ext_ram_read{};
        std::array<bool, 0x2000> ext_ram_write{};
        std::array<bool, 0x2000> ext_ram_read_before_write{};
        std::array<bool, 0x2200> register_read{};
        std::array<bool, 0x2200> register_write{};
        std::map<std::uint16_t, std::array<bool, 0x100>> register_write_values{};
        std::map<FootprintFlashReadKey, FootprintStat> flash_reads{};
        std::map<FootprintVideoReadKey, FootprintStat> video_flash_reads{};
        std::map<FootprintFlashWriteKey, FootprintStat> flash_space_writes{};
        std::map<FootprintBankSwitchKey, FootprintStat> bank_switch_events{};
        std::array<bool, 16384> flash_read_pages_1k{};
        std::uint64_t unresolved_bank_switches{0};
    };
    void set_footprint_enabled(bool on) noexcept {
        footprint_enabled_ = on;
        if (!on) footprint_ = Footprint{};
    }
    [[nodiscard]] bool footprint_enabled() const noexcept {
        return footprint_enabled_;
    }
    [[nodiscard]] const Footprint& footprint() const noexcept {
        return footprint_;
    }
    [[nodiscard]] std::size_t footprint_unresolved_bank_switches() const noexcept {
        return pending_bank_switches_.size();
    }
    [[nodiscard]] const ProgramMemory& program_memory() const noexcept {
        return board_.program();
    }
    [[nodiscard]] const SpansionFlash& flash_device() const noexcept {
        return board_.flash();
    }
    [[nodiscard]] SpansionFlash& flash_device() noexcept { return board_.flash(); }
    [[nodiscard]] const BoardMemory& board_memory() const noexcept { return board_; }
    [[nodiscard]] BoardMemory& board_memory() noexcept { return board_; }
    [[nodiscard]] std::uint8_t bank_register(std::uint16_t address) const noexcept {
        return (address >= 0x4100 && address <= 0x411F) ? bank_registers_[address - 0x4100] : 0;
    }
    // Read-only shadows of the write-only DWS/PCM registers.  These exist for
    // the launch-audio regression test; they do not change bus behavior.
    [[nodiscard]] std::uint8_t pcm_control_register() const noexcept {
        return pcm_control_;
    }
    [[nodiscard]] bool pcm_dma_active() const noexcept { return pcm_active_; }
    [[nodiscard]] unsigned long long pcm_fetches() const noexcept {
        return pcm_fetches_;
    }
    [[nodiscard]] unsigned long long pcm_program_bus_fetches() const noexcept {
        return pcm_program_bus_fetches_;
    }
    [[nodiscard]] std::uint8_t sound_register(std::uint16_t address) const noexcept {
        return (address >= 0x4000 && address < 0x4018)
            ? sound_registers_[address - 0x4000] : 0;
    }
    // Frozen renderer rules: lowest-index opaque sprite wins; background
    // pattern pixel 0 is transparent and selects $3F00 (A9 p.7/p.19).
    [[nodiscard]] bool has_raster_events() const noexcept { return !raster_events_last_.empty(); }
    [[nodiscard]] unsigned long nmi_count() const noexcept { return nmi_count_; }
    // Debug/analysis dump of the last frame's visible-time journal.
    [[nodiscard]] std::string raster_events_csv() const;
    [[nodiscard]] bool has_vram_events() const noexcept { return !vram_journal_last_.empty(); }
    void begin_render_raster() noexcept {
        render_raster_index_ = 0;
        render_sprite_raster_index_ = 0;
        background_scroll_override_valid_ = false;
        background_scroll_override_x_from_address_ = false;
    }
    [[nodiscard]] bool has_background_scroll_override() const noexcept {
        return background_scroll_override_valid_;
    }
    [[nodiscard]] int background_scroll_override_x() const noexcept {
        return background_scroll_override_x_;
    }
    // True when the horizontal origin still comes from the completed $2006
    // address.  A later $2005/$2000 write only updates t's horizontal bits;
    // FCEUX installs them at the following line (Fixit2) while the vertical
    // origin forced by $2006 stays put.  Until that happens the renderer must
    // keep using the $2006 horizontal origin.
    [[nodiscard]] bool background_scroll_override_x_from_address() const noexcept {
        return background_scroll_override_x_from_address_;
    }
    // Frame-start $2005 vertical origin and $2000 vertical page bit.  A
    // mid-frame $2005 vertical write does not move the current frame; FCEUX
    // only copies the horizontal bits (TempAddr & 0x041f) during rendering.
    void set_background_frame_origin(int y, unsigned page_y) noexcept {
        background_frame_base_y_ = y;
        background_frame_base_page_y_ = page_y;
    }
    [[nodiscard]] int background_frame_base_y() const noexcept {
        return background_frame_base_y_;
    }
    [[nodiscard]] unsigned background_frame_base_page_y() const noexcept {
        return background_frame_base_page_y_;
    }
    // VCOOR6 page bit carried separately so the 240-line wrap can toggle it.
    [[nodiscard]] unsigned background_scroll_override_page_y() const noexcept {
        return background_scroll_override_page_y_;
    }
    // Frame-origin vertical position (coarse*8+fine, 0..255).
    [[nodiscard]] int background_scroll_override_y() const noexcept {
        return background_scroll_override_y_;
    }
    // Line at which the completed $2006 origin starts to apply.
    [[nodiscard]] int background_scroll_override_anchor() const noexcept {
        return background_scroll_override_anchor_;
    }
    void apply_render_raster_line(std::uint16_t line) noexcept;
    void apply_render_raster_pixel(std::uint16_t line, unsigned x) noexcept;
    void reset_render_raster_sprite_line(std::uint16_t line) noexcept;
    void apply_render_raster_sprite_chr_line(std::uint16_t line) noexcept;
    void apply_render_raster_sprite_pixel(std::uint16_t line, unsigned x) noexcept;
    void apply_render_vram_pixel(std::uint16_t line, unsigned x) noexcept;
    [[nodiscard]] std::uint8_t ppu_vram_read(std::uint16_t address,
        bool type34 = false, std::uint8_t va34 = 0, bool cpu_access = false,
        VideoFetch fetch = VideoFetch::background, std::uint8_t eva = 0);
    void ppu_vram_write(std::uint16_t address, std::uint8_t value);

private:
    enum class ScrambleMode : std::uint8_t { swap45, cheertone };
    struct VramJournalEntry {
        std::uint16_t line{0}, dot{0}, offset{0};
        std::uint8_t old_value{0}, value{0};
    };
    enum class RasterKind : std::uint8_t { control, mask, scroll, bank, palette, oam, vram, extended, video_address };
    struct RasterEvent {
        std::uint16_t line{0}, dot{0};
        RasterKind kind{};
        std::uint16_t address{0};
        std::uint8_t value{0}, aux{0};
        // $2005 scroll state captured when a $2006 write completes.  Prior-
        // line replay must use these values, not whatever the live PPU
        // scroll happens to contain later.
        std::uint8_t scroll_x{0}, scroll_y{0};
        std::uint8_t old_value{0};
    };
    void record_raster(RasterKind kind, std::uint16_t address,
        std::uint8_t value, std::uint8_t aux = 0,
        std::uint8_t scroll_x = 0, std::uint8_t scroll_y = 0,
        std::uint8_t old_value = 0) noexcept;
    void apply_raster_event(const RasterEvent& event) noexcept;
    void update_background_origin(const RasterEvent& event) noexcept;
    void note_background_horizontal_change() noexcept;
    void note_flash_access(std::uint32_t byte_addr) noexcept;
    [[nodiscard]] FootprintBankState footprint_program_bank_state() const noexcept;
    [[nodiscard]] FootprintVideoBankState footprint_video_bank_state() const noexcept;
    void record_footprint_read(std::uint16_t address) noexcept;
    void record_footprint_write(std::uint16_t address, std::uint8_t value) noexcept;
    void record_program_flash_read(std::uint16_t cpu_address,
                                   std::uint32_t physical) noexcept;
    void record_video_flash_read(std::uint16_t ppu_address,
                                 std::uint32_t physical, bool type34,
                                 std::uint8_t va34, bool cpu_access,
                                 VideoFetch fetch, std::uint8_t eva) noexcept;
    void record_flash_space_write(std::uint16_t address,
                                  std::uint8_t value) noexcept;
    void note_bank_timing_change() noexcept;
    void note_flash_timing_risk() noexcept;
    void begin_bank_switch_tracking(std::uint16_t address) noexcept;
    void finish_bank_switch_tracking(std::uint16_t address,
                                     std::uint8_t value) noexcept;
    void resolve_bank_switch_reads(std::uint16_t cpu_address) noexcept;
    void update_context_ram_decode_() noexcept {
        const bool menu_plate =
            bank_registers_[0x00] == 0x77 &&
            bank_registers_[0x05] == 0x00 &&
            bank_registers_[0x06] == 0x00 &&
            bank_registers_[0x07] == 0x00 &&
            bank_registers_[0x08] == 0x00 &&
            bank_registers_[0x09] == 0x00 &&
            bank_registers_[0x0A] == 0x00 &&
            bank_registers_[0x0B] == 0x00;
        board_.set_context_full4k(!menu_plate);
    }
    void update_ram_decode_() noexcept {
        if (ram_page0f_alias_07_)
            board_.set_ram_decode(BoardMemory::RamDecode::page0f_alias_07);
        else if (ram_mirror_0800_ || ram_2k_)
            board_.set_ram_decode(BoardMemory::RamDecode::mirror_2k);
        else
            board_.set_ram_decode(BoardMemory::RamDecode::full_4k);
    }
    [[nodiscard]] bool external_ram_available() const noexcept;
    [[nodiscard]] std::uint16_t sram_index(std::uint16_t address) const noexcept;
    void watch_ram_window(std::uint16_t address, std::uint8_t value,
                          bool write);
    void watch_low_ranges(std::uint16_t address, std::uint8_t value);
    void watch_ext_ram(std::uint16_t address, std::uint8_t value,
                       bool write);
    [[nodiscard]] bool internal_chr_enabled() const noexcept;
    [[nodiscard]] bool external_chr_ram_enabled() const noexcept {
        // A9 p.41: VRWB selects the video bank used for video-data access.
        // Bank 0 is the normal flash path in the shipped image.  In the
        // extension address modes VRWB is the EVA bank (A9 Table A5), so the
        // writable CHR window applies only to the non-extended Type 1 path.
        if (no_external_chr_ram_) return false;
        return (ppu_.read_extended(8) & 0x07) != 0 &&
               (ppu_.extended_mode0() & 0x18) == 0;
    }
    [[nodiscard]] bool cpu_rw_extension_active() const noexcept;
    [[nodiscard]] std::uint16_t nametable_offset(std::uint16_t address) const noexcept;
    [[nodiscard]] std::uint32_t video_rom_offset(std::uint16_t address,
        bool type34, std::uint8_t va34, bool cpu_access,
        VideoFetch fetch, std::uint8_t eva) const;
    void graphics_dma();
    void record_read(std::uint16_t address) noexcept;
    void record_write(std::uint16_t address) noexcept;
    [[nodiscard]] std::uint8_t sample_ppu_register(std::uint8_t reg);
    void legacy_mapper_write(std::uint16_t address, std::uint8_t value);
    void update_scramble_from_411c(std::uint8_t value) noexcept;
    void note_model_warning(std::uint16_t address, std::uint8_t value,
                            bool write) noexcept;
    [[nodiscard]] unsigned ad12_rise_edges_for_line(
        std::uint16_t scanline) noexcept;
    void start_pcm_dma();
    void start_sound_channel(bool xop2, unsigned channel);
    void update_sound_status(double end_time_seconds) noexcept;
    [[nodiscard]] double cpu_clock_hz() const noexcept;
    [[nodiscard]] std::uint32_t pcm_flash_offset(std::uint16_t address) const;
    void begin_video_frame() noexcept;
    [[nodiscard]] std::uint64_t cpu_cycles_per_frame() const noexcept;

    BoardMemory board_;
    // A9 p.41: $2018.D2:D0 is the "Video bank when accessing video data".
    // The shipped 240 image always leaves it zero and uses the flash video
    // path.  A cartridge can set a nonzero bank to select its writable video
    // RAM; this array is that 8 KiB CHR window.
    Input input_{};
    Ppu ppu_{};
    std::uint64_t flash_device_write_cycles_{0};
    std::uint64_t flash_timing_risk_events_{0};
    bool timing_risk_pending_{false};
    std::uint64_t timing_risk_change_cycle_{0};
    double timing_risk_cycle_ns_{555.0};
    bool footprint_enabled_{false};
    Footprint footprint_{};
    std::uint64_t footprint_instruction_count_{0};
    struct PendingBankSwitch {
        std::uint16_t reg{0};
        std::uint8_t value{0};
        std::uint8_t affected_mask{0};
        bool code_in_remapped_window{false};
        std::uint64_t cycle{0};
        std::uint32_t instruction{0};
        std::uint64_t frame{0};
        std::uint16_t pc{0};
    };
    std::vector<PendingBankSwitch> pending_bank_switches_{};
    std::array<std::uint32_t, 4> pending_bank_before_{};
    bool pending_bank_valid_{false};
    bool ram_2k_{false};
    bool status_sample_start_{false};
    bool ram_mirror_0800_{false};
    bool ram_page0f_alias_07_{false};
    bool no_external_chr_ram_{false};
    bool runtime_bank_lock_{false};
    bool aperture_d5_from_write_{false};
    bool a000_invert_{false};
    bool ppu_read_open_bus_{false};
    int tsyn_precedence_{0};
    int unknown_411c_mode_{0};
    double cpu_speed_scale_{1.0};
    int scanline_offset_{0};
    bool ram_window_watch_{false};
    std::vector<RamWindowViolation> ram_window_violations_{};
    std::vector<LowWatchRange> low_watch_ranges_{};
    std::vector<RamWindowViolation> low_watch_violations_{};
    bool low_watch_enabled_{false};
    bool chr_upload_log_{false};
    std::vector<ChrUploadEntry> chr_upload_log_entries_{};
    bool ext_ram_watch_{false};
    std::vector<ExtRamAccess> ext_ram_accesses_{};
    unsigned long long ext_ram_watch_reads_{0}, ext_ram_watch_writes_{0};
    SramMode sram_mode_{SramMode::a9};
    ExtWindow ext_window_{ExtWindow::a9};
    bool aperture_forward_{false};
    bool strict_aperture_{false};
    int mapper_code_{-1};
    std::vector<ApertureViolation> aperture_violations_{};
    std::vector<BlockedBankWrite> blocked_bank_writes_{};
    bool bank_trace_enabled_{false};
    std::vector<BankTraceEntry> bank_trace_{};
    unsigned long long unbacked_sram_accesses_{0};
    unsigned long long external_chr_writes_{0};
    unsigned long long model_warning_count_{0};
    FeatureSet features_{};
    std::array<std::uint8_t, 0x20> bank_registers_{}, reset_bank_registers_{};
    std::array<std::uint8_t, 0x18> sound_registers_{};
    std::array<std::uint8_t, 4> pcm_registers_{};
    std::array<std::uint8_t, 4> pcm_bank_registers_{}; // $4125-$4128
    std::array<std::uint8_t, 0x10> xop2_registers_{}; // $4020-$402F
    std::uint8_t pcm_control_{0}, pcm_status_{0}, xop1_enable_{0}, xop2_enable_{0};
    std::uint8_t xop1_status_{0}, xop2_status_{0};
    std::array<double,4> xop1_deadline_seconds_{}, xop2_deadline_seconds_{};
    std::uint8_t xop1_continuous_mask_{0}, xop2_continuous_mask_{0};
    std::uint16_t pcm_dma_start_address_{0}, pcm_dma_address_{0};
    std::uint32_t pcm_dma_total_bytes_{0}, pcm_dma_remaining_bytes_{0};
    std::uint8_t pcm_dma_shift_register_{0}, pcm_dma_bits_remaining_{0};
    std::uint8_t dws_output_level_{64};
    double pcm_sample_period_seconds_{1.0/4200.0}, pcm_next_sample_time_{0.0};
    std::uint64_t clock_irq_cycles_{0}, clock_irq_period_{29780};
    bool pcm_active_{false}, irq_pcm_pending_{false}, irq_clock_pending_{false};
    unsigned long long pcm_fetches_{0}, pcm_program_bus_fetches_{0};
    bool clock_irq_enabled_{false}, audio_capture_enabled_{false};
    std::vector<AudioEvent> audio_events_{};
    std::uint64_t current_cpu_cycle_{0};
    double elapsed_seconds_{0.0}, instruction_cpu_hz_{1789772.5};
    std::uint32_t instruction_cycles_{0};
    std::array<std::uint8_t, 0x4000> vram_frame_end_last_{}, vram_render_saved_{};
    std::vector<VramJournalEntry> vram_journal_{}, vram_journal_last_;
    std::vector<RasterEvent> raster_events_{}, raster_events_last_;
    std::size_t render_journal_index_{0}, render_raster_index_{0}, render_sprite_raster_index_{0};
    int background_scroll_override_x_{0}, background_scroll_override_y_{0};
    unsigned background_scroll_override_page_y_{0};
    int background_scroll_override_anchor_{0};
    bool background_scroll_override_valid_{false};
    bool background_scroll_override_x_from_address_{false};
    int background_frame_base_y_{0};
    unsigned background_frame_base_page_y_{0};
    bool register_log_enabled_{false};
    std::vector<RegisterLogEntry> register_log_{};
    std::uint8_t open_bus_{0};
    std::uint8_t xporn_{0}, lvdout_{1};
    std::uint8_t dma_source_page_{0}, dma_control_{0};
    std::uint32_t pending_dma_cycles_{0};
    std::uint64_t pending_flash_wait_cycles_{0};
    std::uint64_t flash_read_count_{0};
    std::uint64_t flash_wait_cycles_total_{0};
    bool last_flash_read_valid_{false};
    std::uint32_t last_flash_read_byte_{0};
    std::int32_t timer_latch_{0}, timer_count_{0};
    double ppu_dot_remainder_{0.0};
    bool timer_running_{false}, timer_irq_enabled_{false}, irq_scanline_pending_{false};
    bool timer_hsync_source_{false};
    // Custom-image MMC3 IRQ model ($0F7D=$A5): stock NES MMC3 titles count
    // PPU A12 rising edges instead of one event per visible scanline.
    bool mmc3_legacy_active_{false};
    bool mmc3_reload_{false};
    bool ad12_rise_state_valid_{false};
    unsigned ad12_rise_state_{0};
    unsigned ad12_low_run_{0};
    unsigned ad12_first_edge_dot_{0};
    bool deferred_irq_valid_{false};
    std::uint16_t deferred_irq_line_{0};
    std::uint16_t deferred_irq_dot_{0};
    bool nmi_pending_{false};
    unsigned long nmi_count_{0};
    // WP3: INFERENCE from the NES sprite-priority rule (A9 p.23 only defines
    // the behind-background bit).  It is byte-identical on all 235 original
    // titles at the sampled frames, so the default is the NES rule.
    // A9 p.7 note 2 / p.19: BG pattern pixel 0 is transparent and draws
    // $3F00.  The legacy value is a differential switch, not a chip model.
    bool vram_journal_active_{false}, vram_last_frame_valid_{false}, rendering_vram_journal_{false};
    ScrambleMode scramble_mode_{ScrambleMode::swap45};
    bool scramble_enabled_{false}, reset_scramble_enabled_{false};
    std::array<bool, 256> warned_411c_{};
    std::array<bool, 256> warned_write_only_{};
    unsigned long long unproven_411c_values_{0}, unproven_411c_writes_{0};
    unsigned long long modelled_nonstock_411c_writes_{0};
    std::vector<ModelWarning> model_warning_log_{};
    std::map<std::uint32_t, IoAccessStat> io_access_log_{};
    bool io_access_log_enabled_{false};
};

} // namespace cvt
