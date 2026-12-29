#include "machine_bus.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace cvt {
namespace {
bool a9_write_only_register(std::uint16_t address) noexcept {
    // A9 p.25-p.32: these registers are printed W only.  $410E/$410F,
    // $4112/$4113, $4117-$4119 and $411E are R/W or R, and $4035 prints
    // both R and W, so they are not here.
    return address == 0x4030 || address == 0x4031 ||
           (address >= 0x4100 && address <= 0x410B) ||
           address == 0x410D || address == 0x4110 || address == 0x4111 ||
           address == 0x4114 || address == 0x4115 || address == 0x4116 ||
           address == 0x411A || address == 0x411C || address == 0x411D ||
           address == 0x411F;
}

constexpr bool modeled_bank_register(std::uint16_t address) noexcept {
    // Fixed vt18-240/Python compatibility subset.  A9 also defines
    // SPI/RS232/CON/ADC/voice registers in $4112-$411F; those are not
    // modeled here and fall through to the open-bus latch.  $410E/$410F
    // and $412B/$412C are handled by the optional I/O models above.
    return (address >= 0x4100 && address <= 0x410B) ||
           address == 0x410D || address == 0x4110 || address == 0x4111 ||
           address == 0x4118 || address == 0x411C;
}
}

MachineBus::MachineBus(std::span<const std::uint8_t> flash, int xresinip)
    : board_(flash, xresinip) {
    // VT18-240 straps: XRESINIP selects the reset-vector bank (A9 p.5),
    // XF5OR6=0 (262 lines), XJOYSELB/XJOYSEL=0.  The reset latches follow
    // the strap: pages $3C-$3F for XRESINIP=0, $BC-$BF for XRESINIP=1.
    ppu_.attach_bus(this);
    // A9 documents the $2002 latch reset but does not specify clearing VSYN
    // on read.
    bank_registers_[0x00] = 0x00;
    bank_registers_[0x05] = 0x00;
    const std::uint8_t reset_page = xresinip ? 0xBC : 0x3C;
    bank_registers_[0x07] = reset_page;
    bank_registers_[0x08] = static_cast<std::uint8_t>(reset_page + 1);
    bank_registers_[0x09] = static_cast<std::uint8_t>(reset_page + 2);
    // $411C governs the opcode transform.  The stock image evidence shows
    // the reset strap selects the default: the X0 low block is swap45
    // scrambled, while the X1 stock boot block at $E1B0 is plain 65C02.
    scramble_enabled_ = xresinip == 0;
    reset_scramble_enabled_ = scramble_enabled_;
    bank_registers_[0x0A] = xresinip ? 0x80 : 0x00;
    bank_registers_[0x0B] = 0x00;
    bank_registers_[0x10] = 0x00;
    bank_registers_[0x11] = 0x00;
    bank_registers_[0x1C] = 0x00;
    reset_bank_registers_ = bank_registers_;
    update_context_ram_decode_();
    clock_irq_period_ = cpu_cycles_per_frame();
    begin_video_frame();
    ppu_.capture_scanline(0, bank_registers_[0x00],
                          bank_registers_[0x05], bank_registers_[0x06]);
}

void MachineBus::reset() {
    // Reset device/register state while preserving RAM, VRAM, OAM, palette,
    // host button masks and external pins.
    board_.program().reset();
    board_.flash().reset();
    bank_registers_ = reset_bank_registers_;
    update_context_ram_decode_();
    ppu_.reset_state();
    ppu_.begin_scanline_history_frame();
    ppu_dot_remainder_ = 0.0;
    scramble_mode_ = ScrambleMode::swap45;
    scramble_enabled_ = reset_scramble_enabled_;

    timer_latch_ = timer_count_ = 0;
    timer_running_ = timer_irq_enabled_ = false;
    deferred_irq_valid_ = false;
    ad12_first_edge_dot_ = 0;
    timer_hsync_source_ = false;
    irq_scanline_pending_ = irq_clock_pending_ = irq_pcm_pending_ = false;
    clock_irq_enabled_ = false;
    clock_irq_cycles_ = 0;
    clock_irq_period_ = cpu_cycles_per_frame();
    nmi_pending_ = false;

    pcm_registers_.fill(0);
    pcm_bank_registers_.fill(0);
    pcm_control_ = pcm_status_ = 0;
    pcm_active_ = false;
    pcm_fetches_ = pcm_program_bus_fetches_ = 0;
    pcm_dma_start_address_ = pcm_dma_address_ = 0;
    pcm_dma_total_bytes_ = pcm_dma_remaining_bytes_ = 0;
    pcm_dma_shift_register_ = pcm_dma_bits_remaining_ = 0;
    pcm_sample_period_seconds_ = 1.0 / 4200.0;
    pcm_next_sample_time_ = 0.0;
    sound_registers_[0x10] = sound_registers_[0x11] =
        sound_registers_[0x12] = sound_registers_[0x13] = 0;
    sound_registers_[0x15] = sound_registers_[0x17] = 0;

    input_.reset_scan();

    dma_source_page_ = dma_control_ = 0;
    pending_dma_cycles_ = 0;
    pending_flash_wait_cycles_ = 0;
    last_flash_read_valid_ = false;
    current_cpu_cycle_ = 0;
    open_bus_ = 0;
    audio_events_.clear();

    vram_journal_.clear();
    vram_journal_last_.clear();
    raster_events_.clear();
    raster_events_last_.clear();
    render_raster_index_ = 0;
    vram_last_frame_valid_ = false;
    rendering_vram_journal_ = false;
    render_journal_index_ = 0;
    vram_frame_end_last_ = ppu_.vram_data();
    vram_render_saved_ = ppu_.vram_data();
    begin_video_frame();
    ppu_.capture_scanline(0, bank_registers_[0x00],
                          bank_registers_[0x05], bank_registers_[0x06]);
    instruction_cpu_hz_ = cpu_clock_hz();
}

bool MachineBus::external_ram_available() const noexcept {
    if (sram_mode_ == SramMode::none) return false;
    if (sram_mode_ != SramMode::a9) return true;
    return (bank_registers_[0x0D] & 0x0F) != 0x0A;
}

std::uint16_t MachineBus::sram_index(std::uint16_t address) const noexcept {
    const auto offset = static_cast<std::uint16_t>(address - 0x6000);
    switch (sram_mode_) {
    case SramMode::none: return static_cast<std::uint16_t>(offset & 0x1FFF);
    case SramMode::size2k: return static_cast<std::uint16_t>(offset & 0x07FF);
    case SramMode::size4k: return static_cast<std::uint16_t>(offset & 0x0FFF);
    case SramMode::size8k:
    case SramMode::a9:
    default: return static_cast<std::uint16_t>(offset & 0x1FFF);
    }
}

void MachineBus::watch_ram_window(std::uint16_t address, std::uint8_t value,
                                  bool write) {
    if (!ram_window_watch_ || address < 0x0800 || address > 0x0FFF) return;
    // The shims legitimately live in $0A20-$0B7F (VRC), $0C00-$0FFF
    // (MMC1/MMC2/UxROM/CNROM/aperture/state) and the loader's own state
    // initialisation runs from the loader page.  Only a different PC is a
    // game access.
    if (cpu_pc_ >= 0x0A20 && cpu_pc_ <= 0x0BFF) return;
    if (cpu_pc_ >= 0x0C00 && cpu_pc_ <= 0x0FFF) return;
    if (cpu_pc_ >= 0xE000) return;
    ram_window_violations_.push_back(
        {current_cpu_cycle_, ppu_.frame(), cpu_pc_, address, value, write});
}

void MachineBus::watch_low_ranges(std::uint16_t address, std::uint8_t value) {
    if (!low_watch_enabled_ || low_watch_ranges_.empty()) return;
    if (cpu_pc_ < 0x8000) return;
    for (const auto& r : low_watch_ranges_) {
        if (address >= r.lo && address <= r.hi) {
            if (low_watch_violations_.size() < 64)
                low_watch_violations_.push_back(
                    {current_cpu_cycle_, ppu_.frame(), cpu_pc_, address,
                     value, true});
            return;
        }
    }
}

void MachineBus::watch_ext_ram(std::uint16_t address, std::uint8_t value,
                               bool write) {
    if (!ext_ram_watch_ || address < 0x6000 || address >= 0x8000) return;
    // The loader and the probe's copy routine live in the loader page; the
    // menu runs before the watch is armed.  A game PC is any other site.
    if (cpu_pc_ >= 0xE000) return;
    if (write) ++ext_ram_watch_writes_; else ++ext_ram_watch_reads_;
    ext_ram_accesses_.push_back(
        {current_cpu_cycle_, ppu_.frame(), cpu_pc_, address, value, write});
}

bool MachineBus::internal_chr_enabled() const noexcept {
    // A9 p.26: $4105.D5 IVRCH enables internal VRAM as character RAM.
    // A9 p.30: $2011.D3 EVRAMEN disables the internal VRAM when set.
    return (bank_registers_[0x05] & 0x20) != 0 &&
           (ppu_.extended_mode1() & 0x08) == 0;
}

bool MachineBus::cpu_rw_extension_active() const noexcept {
    if ((ppu_.extended_mode0() & 0x18) == 0) return false;
    return ppu_.scanline() >= 241 || (ppu_.mask() & 0x18) == 0;
}

std::uint16_t MachineBus::nametable_offset(std::uint16_t address) const noexcept {
    address &= 0x3FFF;
    const auto mode = bank_registers_[0x06];
    if (mode & 0x02)
        return static_cast<std::uint16_t>(((mode & 1) << 10) |
                                          (address & 0x03FF));
    if (mode & 0x01)
        return static_cast<std::uint16_t>((address & 0x03FF) |
                                          ((address & 0x0800) >> 1));
    return static_cast<std::uint16_t>(address & 0x07FF);
}

std::uint32_t MachineBus::video_rom_offset(std::uint16_t address,
        bool type34, std::uint8_t va34, bool cpu_access,
        VideoFetch fetch, std::uint8_t eva) const {
    address &= 0x1FFF;
    const bool inversion = (bank_registers_[0x05] & 0x80) != 0;
    const unsigned slot = (address >> 10) & 7;
    unsigned bank = 0;
    if ((slot < 4) != inversion) {
        const unsigned local_slot = slot & 3;
        bank = (ppu_.read_extended(static_cast<std::uint8_t>(
                    6 + (local_slot >> 1))) & 0xFE) | (local_slot & 1);
    } else {
        bank = ppu_.read_extended(static_cast<std::uint8_t>(
            2 + (slot < 4 ? slot : slot - 4)));
    }

    const auto selector = ppu_.read_extended(10) & 7;
    std::uint8_t mask = 0;
    switch (selector) {
    case 0: mask = 0x00; break;
    case 1: mask = 0x80; break;
    case 2: mask = 0xC0; break;
    case 4: mask = 0xE0; break;
    case 5: mask = 0xF0; break;
    case 6: mask = 0xF8; break;
    default: {
        std::ostringstream message;
        message << "VT18 $201A VB0S=" << selector
                << " is invalid per A9 Table A4";
        throw std::runtime_error(message.str());
    }
    }
    const auto rv = ppu_.read_extended(10) & 0xF8;
    bank = (rv & mask) | (bank & static_cast<unsigned>(~mask & 0xFF));

    const auto ext0 = ppu_.extended_mode0();
    const bool extension = cpu_access
        ? cpu_rw_extension_active()
        : (fetch == VideoFetch::sprite ? (ext0 & 0x08) != 0
                                      : (ext0 & 0x10) != 0);

    std::uint32_t physical =
        static_cast<std::uint32_t>(bank_registers_[0x00] & 0x0F) << 21;
    if (extension) {
        // A9 p.10 extension mode: VBANK becomes an 8 KiB unit and
        // EVA12:10 is inserted between VA10 and VA9. CPU video access takes
        // EVA from $2018.D2:D0 (VRWB); renderer fetches pass the class EVA.
        const auto ext_eva = cpu_access
            ? static_cast<std::uint8_t>(ppu_.read_extended(8) & 0x07) : eva;
        physical |= (bank << 13) | (static_cast<std::uint32_t>(ext_eva & 0x07) << 10) |
                    (address & 0x03FF);
    } else {
        physical |= static_cast<std::uint32_t>(
            ppu_.read_extended(8) & 0x70) << 14;
        physical |= (bank << 10) | (address & 0x03FF);
    }
    if (type34) {
        // A9 Tables A2/A3 Type 3/4: shift VA[24:4] left one bit, insert
        // VA34 at OA4.
        physical = (physical & 0x0F) |
            (static_cast<std::uint32_t>(va34 & 1) << 4) |
            ((physical >> 4) << 5);
    }
    return physical;
}

std::uint8_t MachineBus::ppu_vram_read(std::uint16_t address,
        bool type34, std::uint8_t va34, bool cpu_access,
        VideoFetch fetch, std::uint8_t eva) {
    const bool xrc = (address & 0x2000) != 0;
    const auto ad = static_cast<std::uint16_t>(address & 0x1FFF);
    if (!xrc) {
        if (internal_chr_enabled()) {
            return ppu_.internal_chr_byte(ad);
        }
        if (external_chr_ram_enabled()) {
            return board_.chr_ram_byte(static_cast<std::uint16_t>(ad & 0x1FFF));
        }
        const auto physical = video_rom_offset(ad, type34, va34, cpu_access,
                                                fetch, eva);
        if (physical >= board_.flash().size_bytes())
            throw std::out_of_range("VT18 video flash address exceeds image");
        note_flash_access(physical);
        record_video_flash_read(ad, physical, type34, va34, cpu_access,
                                fetch, eva);
        return board_.flash().read_array_byte(physical);
    }
    if (ad >= 0x1F00) {
        auto index = static_cast<std::uint8_t>(ad - 0x1F00);
        return ppu_.palette_byte(index);
    }
    return ppu_.vram_byte(nametable_offset(
        static_cast<std::uint16_t>(0x2000 | ad)));
}

void MachineBus::ppu_vram_write(std::uint16_t address, std::uint8_t value) {
    const bool xrc = (address & 0x2000) != 0;
    const auto ad = static_cast<std::uint16_t>(address & 0x1FFF);
    if (!xrc) {
        if (internal_chr_enabled()) {
            const auto old_value = ppu_.internal_chr_byte(ad);
            ppu_.set_internal_chr_byte(ad, value);
            record_raster(RasterKind::vram, ad, value, 0, 0, 0, old_value);
        } else if (external_chr_ram_enabled()) {
            // A9 p.39/p.41: with a nonzero VRWB the cartridge's writable
            // video RAM is selected; $2007 writes and pattern fetches both
            // use that 8 KiB CHR window.  VRWB=0 remains the read-only flash
            // path exercised by the shipped 240 image.
            board_.set_chr_ram_byte(static_cast<std::uint16_t>(ad & 0x1FFF), value);
            ++external_chr_writes_;
        }
        return;
    }
    if (ad >= 0x1F00) {
        auto index = static_cast<std::uint8_t>(ad - 0x1F00);
        ppu_.set_palette_byte(index, value);
        record_raster(RasterKind::palette, index, value);
    } else {
        const auto offset = nametable_offset(
            static_cast<std::uint16_t>(0x2000 | ad));
        // In the A9 shared-2KiB model a nametable write also lands in
        // internal character RAM, so it counts as a live CHR write.  The
        // custom 8 KiB CHR-RAM model keeps the two stores separate.
        // Journal every visible-time nametable write, including writes made
        // with rendering forced blank.  The frame-end baseline model must
        // unwind all of them before replaying at their line; otherwise a
        // forced-blank tilemap copy would be visible for the whole frame.
        if (vram_journal_active_ && ppu_.scanline() < 240) {
            const auto old_value = ppu_.vram_byte(offset);
            if (old_value != value)
                vram_journal_.push_back(
                    {ppu_.scanline(), ppu_.dot(), offset, old_value, value});
        }
        ppu_.set_vram_byte(offset, value);
    }
}

void MachineBus::legacy_mapper_write(std::uint16_t address,
                                    std::uint8_t value) {
    // vt18-240 compatibility inference: A9 documents FWEN/old-program mode
    // but not this NES-MMC3-shaped destination map. Keep it isolated here.
    const auto region = address & 0xE000;
    const bool odd = (address & 1) != 0;
    std::uint16_t destination = 0;
    std::uint8_t forwarded = value;

    if (region == 0x8000) {
        if (!odd) {
            destination = 0x4105;
            // T1 A9 p.26: $4105.D5 is IVRCH and has no MMC3 equivalent.
            // Default: keep the current D5 and take D4:D0 from the write.
            // Inference flip: take D5 from the write as well.
            if (aperture_d5_from_write_) {
                forwarded = static_cast<std::uint8_t>(
                    (bank_registers_[0x05] & 0xC0u) | (value & 0x3Fu));
            } else {
                forwarded = static_cast<std::uint8_t>(
                    (bank_registers_[0x05] & 0x20u) | (value & 0xDFu));
            }
        } else {
            const auto selector = bank_registers_[0x05] & 0x07;
            constexpr std::array<std::uint16_t, 8> destinations{
                0x2016, 0x2017, 0x2012, 0x2013,
                0x2014, 0x2015, 0x4107, 0x4108
            };
            destination = destinations[selector];
        }
    } else if (region == 0xA000) {
        if (odd) return; // MMC3 WRAM enable/protect has no VT18 mapping here.
        destination = 0x4106;
        // Compatibility inference: the shipped image and Python reference
        // forward legacy MMC3 $A000 D0 directly to $4106.D0.  A9 defines
        // $4106.D0 directly (0=horizontal, 1=vertical) but does not define
        // this legacy-mapper translation, so no inversion is applied here.
        // The opt-in flip selects the opposite polarity.
        forwarded = static_cast<std::uint8_t>((value & 0x01) ^
                                             (a000_invert_ ? 0x01 : 0x00));
    } else if (region == 0xC000) {
        destination = odd ? 0x4102 : 0x4101;
    } else {
        destination = odd ? 0x4104 : 0x4103;
    }
    aperture_forward_ = true;
    write(destination, forwarded);
    aperture_forward_ = false;
}

std::string MachineBus::raster_events_csv() const {
    std::ostringstream out;
    out << "line,dot,kind,address,value,aux,scroll_x,scroll_y\n";
    for (const auto& e : raster_events_last_) {
        out << e.line << ',' << e.dot << ',' << static_cast<int>(e.kind)
            << ',' << e.address << ',' << unsigned(e.value) << ','
            << unsigned(e.aux) << ',' << unsigned(e.scroll_x) << ','
            << unsigned(e.scroll_y) << '\n';
    }
    return out.str();
}

void MachineBus::note_model_warning(std::uint16_t address,
                                    std::uint8_t value,
                                    bool write) noexcept {
    ++model_warning_count_;
    if (model_warning_log_.size() >= kModelWarningLogMax) return;
    model_warning_log_.push_back({ppu_.frame(), ppu_.scanline(), ppu_.dot(),
                                  address, cpu_pc_, value, write});
}

void MachineBus::update_scramble_from_411c(std::uint8_t value) noexcept {
    // A9 p.32 defines D1 as PCMBEN and p.8 says the PCM high-address bank is
    // active while accessing PCM data.  A9 does not say that clearing PCMBEN
    // stops a transfer, so a $411C write never changes pcm_active_.
    //
    // Named vt18-240 compatibility model, not A9 behavior. A9 p.32 calls
    // D6 UNUSED; this mapping is retained only because the shipped image
    // evidence requires the secondary VT369/mapper-256 fetch transforms.
    //
    // Only values that at least one strict-240 title writes are modelled:
    //   $05  launcher/paged dispatch: swap45 OFF (240/240 titles)
    //   $07  launcher restore:        swap45 ON  (240/240 titles)
    //   $C5  game header:             cheertone ON (5 titles)
    // See research/evidence/followup/step2_411c_census.md.  Every other
    // value keeps the current mode and raises a one-shot warning counter
    // instead of inventing a transform (A9 gives no $411C fetch rule).
    //
    // A9 p.32 prints $411C as write-only.  $05/$07 are the stock menu
    // values and $C5 is the image-proven cheertone header.  $C5 is
    // non-stock but modelled, so it is counted informationally.  Any other
    // value is unproven: keep the current mode and warn once per value.
    if (value == 0xC5) {
        ++modelled_nonstock_411c_writes_;
    } else if (value != 0x05 && value != 0x07) {
        ++unproven_411c_writes_;
        if (!warned_411c_[value]) {
            warned_411c_[value] = true;
            ++unproven_411c_values_;
            note_model_warning(0x411C, value, true);
        }
    }
    switch (value) {
    case 0x05:
        scramble_mode_ = ScrambleMode::swap45;
        scramble_enabled_ = false;
        break;
    case 0x07:
    case 0x47:
        // $05/$07 differ only in D1; the stock menu uses that bit to switch
        // the swap45 transform around its unscrambled renderer.  A value
        // with D1 set (like the audio patch's $47) therefore selects the
        // transformed fetch on the real part.  cvt previously treated $47
        // as an unknown no-op, which masked a hardware boot hang.
        scramble_mode_ = ScrambleMode::swap45;
        scramble_enabled_ = true;
        break;
    case 0xC5:
        scramble_mode_ = ScrambleMode::cheertone;
        scramble_enabled_ = true;
        break;
    default:
        // Inference flip for the unproven values: keep the current mode
        // (default), force the swap45 transform on, or force it off.
        if (unknown_411c_mode_ == 1) {
            scramble_mode_ = ScrambleMode::swap45;
            scramble_enabled_ = true;
        } else if (unknown_411c_mode_ == 2) {
            scramble_mode_ = ScrambleMode::swap45;
            scramble_enabled_ = false;
        }
        break;
    }
}

std::uint8_t MachineBus::sample_ppu_register(std::uint8_t reg) {
    auto value = ppu_.read_register(reg);
    if (reg != 2 || instruction_cycles_ == 0 ||
        status_sample_start_)
        return value;
    // Absolute-mode $2002 reads sample the PPU on the instruction's final
    // bus cycle.  The instruction-level CPU core hands us the decoded length;
    // convert it to PPU dots with the same ratio used by tick().
    std::uint32_t dots;
    if (instruction_cpu_hz_ > 4500000.0) {
        constexpr double master = 21477270.0;
        const double ratio = (master / 4.0) / 5000000.0 / cpu_speed_scale_;
        const double total = ppu_dot_remainder_ + instruction_cycles_ * ratio;
        dots = static_cast<std::uint32_t>(total);
    } else {
        dots = static_cast<std::uint32_t>(instruction_cycles_ * 3.0 /
                                          cpu_speed_scale_);
    }
    if (ppu_.vblank_after_dots(dots))
        value |= 0x80;
    else
        value &= 0x7F;
    return value;
}

void MachineBus::graphics_dma() {
    const unsigned size_code = (dma_control_ >> 1) & 7;
    unsigned mode_length = 0;
    switch (size_code) {
    case 0: mode_length = 256; break;
    case 4: mode_length = 16; break;
    case 5: mode_length = 32; break;
    case 6: mode_length = 64; break;
    case 7: mode_length = 128; break;
    default: return;
    }
    const auto source = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(dma_source_page_) << 8) |
        (dma_control_ & 0xF0));
    unsigned length = mode_length;
    // A9 p45 stop-at-segment rule, fixed on for 16/64/128-byte transfers
    // (the image only ever uses the 256-byte OAM mode).
    if (mode_length == 16 || mode_length == 64 || mode_length == 128) {
        length = std::min(mode_length,
            mode_length - (source & (mode_length - 1)));
    }
    const bool video_target = (dma_control_ & 1) != 0;
    for (unsigned i = 0; i < length; ++i) {
        const auto source_address = static_cast<std::uint16_t>(source + i);
        const auto value = read(source_address);
        if (video_target) ppu_.write_register(7, value);
        else ppu_.write_register(4, value);
    }
}


MachineBus::FootprintBankState
MachineBus::footprint_program_bank_state() const noexcept {
    FootprintBankState s{};
    s[0] = bank_registers_[0x00];
    s[1] = bank_registers_[0x05];
    s[2] = bank_registers_[0x06];
    s[3] = bank_registers_[0x07];
    s[4] = bank_registers_[0x08];
    s[5] = bank_registers_[0x09];
    s[6] = bank_registers_[0x0A];
    s[7] = bank_registers_[0x0B];
    s[8] = bank_registers_[0x10];
    s[9] = bank_registers_[0x11];
    s[10] = bank_registers_[0x1C];
    return s;
}

MachineBus::FootprintVideoBankState
MachineBus::footprint_video_bank_state() const noexcept {
    FootprintVideoBankState s{};
    s[0] = bank_registers_[0x00];
    s[1] = bank_registers_[0x05];
    s[2] = bank_registers_[0x06];
    for (unsigned i = 0; i < 11; ++i)
        s[3 + i] = ppu_.read_extended(static_cast<std::uint8_t>(i));
    return s;
}

void MachineBus::record_footprint_read(std::uint16_t address) noexcept {
    if (!footprint_enabled_) return;
    if (address < 0x2000) {
        footprint_.ram_read[address] = true;
        if (!footprint_.ram_write[address])
            footprint_.ram_read_before_write[address] = true;
    } else if (address >= 0x2000 && address < 0x4200) {
        footprint_.register_read[address - 0x2000] = true;
    } else if (address >= 0x6000 && address < 0x8000) {
        const auto off = static_cast<std::uint16_t>(address - 0x6000);
        footprint_.ext_ram_read[off] = true;
        if (!footprint_.ext_ram_write[off])
            footprint_.ext_ram_read_before_write[off] = true;
    }
}

void MachineBus::record_footprint_write(std::uint16_t address,
                                        std::uint8_t value) noexcept {
    if (!footprint_enabled_) return;
    if (address < 0x2000) {
        footprint_.ram_write[address] = true;
    } else if (address >= 0x2000 && address < 0x4200) {
        const auto idx = static_cast<std::uint16_t>(address - 0x2000);
        footprint_.register_write[idx] = true;
        footprint_.register_write_values[address][value] = true;
    } else if (address >= 0x6000 && address < 0x8000) {
        footprint_.ext_ram_write[static_cast<std::uint16_t>(address - 0x6000)] = true;
    }
}

void MachineBus::record_program_flash_read(std::uint16_t cpu_address,
                                           std::uint32_t physical) noexcept {
    if (!footprint_enabled_) return;
    FootprintFlashReadKey key;
    key.bank = footprint_program_bank_state();
    key.cpu_address = cpu_address;
    key.physical = physical;
    auto& stat = footprint_.flash_reads[key];
    if (stat.count++ == 0) {
        stat.first_frame = ppu_.frame();
        stat.first_pc = cpu_pc_;
    }
}

void MachineBus::record_video_flash_read(std::uint16_t ppu_address,
                                         std::uint32_t physical, bool type34,
                                         std::uint8_t va34, bool cpu_access,
                                         VideoFetch fetch,
                                         std::uint8_t eva) noexcept {
    if (!footprint_enabled_) return;
    FootprintVideoReadKey key;
    key.bank = footprint_video_bank_state();
    key.ppu_address = ppu_address;
    key.physical = physical;
    key.flags = static_cast<std::uint8_t>(
        (type34 ? 1u : 0u) | ((va34 & 1u) << 1) |
        (cpu_access ? 4u : 0u) |
        ((static_cast<std::uint8_t>(fetch) & 3u) << 3) |
        ((eva & 7u) << 5));
    auto& stat = footprint_.video_flash_reads[key];
    if (stat.count++ == 0) {
        stat.first_frame = ppu_.frame();
        stat.first_pc = cpu_pc_;
    }
}

void MachineBus::record_flash_space_write(std::uint16_t address,
                                          std::uint8_t value) noexcept {
    if (!footprint_enabled_) return;
    FootprintFlashWriteKey key;
    key.address = address;
    key.value = value;
    key.bank = footprint_program_bank_state();
    key.fwen = (bank_registers_[0x0B] & 0x08) != 0;
    auto& stat = footprint_.flash_space_writes[key];
    if (stat.count++ == 0) {
        stat.first_frame = ppu_.frame();
        stat.first_pc = cpu_pc_;
    }
}

void MachineBus::note_bank_timing_change() noexcept {
    timing_risk_pending_ = true;
    timing_risk_change_cycle_ = current_cpu_cycle_;
    const double hz = cpu_clock_hz() * cpu_speed_scale_;
    timing_risk_cycle_ns_ = hz > 0.0 ? 1000000000.0 / hz : 555.0;
}

void MachineBus::note_flash_timing_risk() noexcept {
    if (!timing_risk_pending_) return;
    timing_risk_pending_ = false;
    const auto delta = current_cpu_cycle_ >= timing_risk_change_cycle_
        ? current_cpu_cycle_ - timing_risk_change_cycle_ : 0;
    const double elapsed_ns = static_cast<double>(delta) * timing_risk_cycle_ns_;
    if (elapsed_ns < board_.flash().timing().access_ns)
        ++flash_timing_risk_events_;
}

void MachineBus::begin_bank_switch_tracking(std::uint16_t address) noexcept {
    if (!footprint_enabled_) return;
    if (address < 0x4100 || address > 0x410B) {
        pending_bank_valid_ = false;
        return;
    }
    for (unsigned i = 0; i < 4; ++i)
        pending_bank_before_[i] = board_.program().physical_address_unbanked(
            static_cast<std::uint16_t>(0x8000u + i * 0x2000u));
    pending_bank_valid_ = true;
}

void MachineBus::finish_bank_switch_tracking(std::uint16_t address,
                                             std::uint8_t value) noexcept {
    if (!footprint_enabled_ || !pending_bank_valid_) return;
    pending_bank_valid_ = false;
    if (address < 0x4100 || address > 0x410B) return;
    std::uint8_t affected = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const auto after = board_.program().physical_address_unbanked(
            static_cast<std::uint16_t>(0x8000u + i * 0x2000u));
        if (after != pending_bank_before_[i]) affected |= (1u << i);
    }
    if (affected == 0) return;
    PendingBankSwitch pending;
    pending.reg = address;
    pending.value = value;
    pending.affected_mask = affected;
    pending.code_in_remapped_window =
        cpu_pc_ >= 0x8000 &&
        (affected & (1u << ((cpu_pc_ >> 13) & 3u))) != 0;
    pending.cycle = current_cpu_cycle_;
    pending.instruction = static_cast<std::uint32_t>(footprint_instruction_count_);
    pending.frame = ppu_.frame();
    pending.pc = cpu_pc_;
    pending_bank_switches_.push_back(pending);
}

void MachineBus::resolve_bank_switch_reads(std::uint16_t cpu_address) noexcept {
    if (!footprint_enabled_ || pending_bank_switches_.empty()) return;
    if (cpu_address < 0x8000) return;
    const auto window = static_cast<unsigned>((cpu_address >> 13) & 3u);
    const auto bit = static_cast<std::uint8_t>(1u << window);
    std::vector<PendingBankSwitch> remaining;
    remaining.reserve(pending_bank_switches_.size());
    for (const auto& pending : pending_bank_switches_) {
        if ((pending.affected_mask & bit) == 0) {
            remaining.push_back(pending);
            continue;
        }
        FootprintBankSwitchKey key;
        key.reg = pending.reg;
        key.value = pending.value;
        key.affected_mask = pending.affected_mask;
        key.code_in_remapped_window = pending.code_in_remapped_window;
        key.cycles = current_cpu_cycle_ >= pending.cycle
                         ? current_cpu_cycle_ - pending.cycle : 0;
        const auto instr = static_cast<std::uint32_t>(footprint_instruction_count_);
        key.instructions = instr >= pending.instruction
                               ? instr - pending.instruction : 0;
        auto& stat = footprint_.bank_switch_events[key];
        if (stat.count++ == 0) {
            stat.first_frame = pending.frame;
            stat.first_pc = pending.pc;
        }
    }
    pending_bank_switches_.swap(remaining);
}

void MachineBus::record_read(std::uint16_t address) noexcept {
    if (io_access_log_enabled_ && address >= 0x4000 && address < 0x4200) {
        const auto key = (static_cast<std::uint32_t>(address) << 9) | 0u;
        auto& stat = io_access_log_[key];
        if (stat.count++ == 0) {
            stat.first_frame = ppu_.frame();
            stat.first_pc = cpu_pc_;
            stat.first_value = open_bus_;
        }
    }
    if (address < 0x2000) {
        features_.cpu_ram_read_addresses[address] = true;
    } else if (address >= 0x2000 && address < 0x4000) {
        features_.ppu_read[address & 0x0007] = true;
    } else if (address >= 0x4000 && address < 0x4200) {
        features_.io_read[address - 0x4000] = true;
    } else if (address >= 0x6000 && address < 0x8000) {
        features_.ext_ram_read = true;
        features_.ext_ram_read_addresses[address - 0x6000] = true;
    }
}

void MachineBus::record_write(std::uint16_t address) noexcept {
    if (address < 0x2000) {
        features_.cpu_ram_write_addresses[address] = true;
    } else if (address >= 0x2000 && address < 0x4000) {
        features_.ppu_write[address & 0x0007] = true;
    } else if (address >= 0x4000 && address < 0x4200) {
        features_.io_write[address - 0x4000] = true;
    } else if (address >= 0x6000 && address < 0x8000) {
        features_.ext_ram_write = true;
        features_.ext_ram_write_addresses[address - 0x6000] = true;
    }
    if (address == 0xA131) features_.a131_write = true;
}

std::uint8_t MachineBus::read(std::uint16_t address) {
    record_read(address);
    record_footprint_read(address);
    watch_ram_window(address, 0, false);
    if (address >= 0x2000 && address < 0x4000 &&
        (address & 7u) == 2u && (ppu_.mask() & 0x18u) == 0)
        features_.status_read_with_display_off = true;
    if (address >= 0x1000 && address < 0x2000) {
        // A9 p.15 lists a $1000-$2000 mapping.  The old np_launch9 T1 RMS
        // decode is UNRELIABLE (Addendum 3); open bus is a legacy INFERENCE,
        // not hardware evidence.  Gate variants may mirror the low 4 KiB.
        if (!board_.low_ram_mirrors_1000()) return open_bus_;
        const auto mapped = static_cast<std::uint16_t>(address & 0x0FFF);
        if (!board_.ram_accessible(mapped)) {
            const auto decode = board_.ram_decode();
            if (decode == BoardMemory::RamDecode::open_upper_zero) return 0x00;
            if (decode == BoardMemory::RamDecode::open_upper_ff) return 0xFF;
            return open_bus_;
        }
        open_bus_ = board_.ram_byte(mapped);
        return open_bus_;
    }
    if (address < 0x2000) {
        if (!board_.ram_accessible(address)) {
            const auto decode = board_.ram_decode();
            if (decode == BoardMemory::RamDecode::open_upper_zero) return 0x00;
            if (decode == BoardMemory::RamDecode::open_upper_ff) return 0xFF;
            return open_bus_;
        }
        open_bus_ = board_.ram_byte(address);
        return open_bus_;
    }
    if (address >= 0x8000) {
        // Program/flash reads dominate operand traffic.  Keeping this before
        // the PPU/IO/legacy chains is behavior-equivalent for reads and
        // avoids the long dispatch for every operand.
        const auto physical = board_.program().physical_address(address);
        note_flash_access(physical);
        note_flash_timing_risk();
        resolve_bank_switch_reads(address);
        record_program_flash_read(address, physical);
        return board_.program().read(address);
    }
    if (address < 0x2010) {
        open_bus_ = sample_ppu_register(
            static_cast<std::uint8_t>(address & 7));
        return open_bus_;
    }
    if (address < 0x2020) {
        // Inference flip: A9 defines several of these as write-only, so the
        // alternative read model returns the open-bus latch for the block.
        if (ppu_read_open_bus_) return open_bus_;
        open_bus_ = ppu_.read_extended(static_cast<std::uint8_t>(address));
        return open_bus_;
    }
    if (address < 0x4000) {
        open_bus_ = sample_ppu_register(
            static_cast<std::uint8_t>(address & 7));
        return open_bus_;
    }
    if (address == 0x4016 || address == 0x4017) {
        open_bus_ = input_.read(address, open_bus_);
        return open_bus_;
    }
    if (address == 0x4015) {
        open_bus_ = static_cast<std::uint8_t>(
            (pcm_status_ & 0x10) | (xop1_status_ & 0x0F) |
            (irq_pcm_pending_ ? 0x80 : 0) |
            (irq_clock_pending_ ? 0x40 : 0) |
            (irq_scanline_pending_ ? 0x20 : 0));
        return open_bus_;
    }
    if (address == 0x4035) {
        open_bus_ = xop2_status_ & 0x0F;
        return open_bus_;
    }
    if (address == 0x4119) {
        open_bus_ = static_cast<std::uint8_t>(
            (open_bus_ & ~0x1C) | (xporn_ << 3) | (lvdout_ << 2));
        return open_bus_;
    }
    if (a9_write_only_register(address)) {
        // A9 prints these registers as write-only.  There is no read port;
        // return the last value driven on the bus and warn once per address.
        if (!warned_write_only_[address & 0xFF]) {
            warned_write_only_[address & 0xFF] = true;
            note_model_warning(address, open_bus_, false);
        }
        return open_bus_;
    }
    if (modeled_bank_register(address)) {
        open_bus_ = bank_registers_[address - 0x4100];
        return open_bus_;
    }
    if (address >= 0x4100 && address <= 0x411F) {
        // Diagnostic: unexercised $41xx register; returns the open-bus latch.
        note_model_warning(address, open_bus_, false);
        return open_bus_;
    }
    if (address >= 0x6000 && address < 0x8000) {
        watch_ext_ram(address, 0, false);
        if (ext_window_ != ExtWindow::a9) {
            std::uint8_t value = 0;
            switch (ext_window_) {
            case ExtWindow::ram8k:
                value = board_.external_ram_byte(static_cast<std::uint16_t>((address - 0x6000) & 0x1FFF));
                break;
            case ExtWindow::alias4k:
                value = board_.ram_byte(static_cast<std::uint16_t>((address - 0x6000) & 0x0FFF));
                break;
            case ExtWindow::open00:
                value = 0x00;
                break;
            case ExtWindow::openff:
                value = 0xFF;
                break;
            case ExtWindow::openbus:
                value = open_bus_;
                break;
            case ExtWindow::flash_alias:
                value = board_.program().raw_flash_byte(
                    static_cast<std::uint32_t>(address - 0x6000));
                break;
            case ExtWindow::a9:
                break;
            }
            if (ext_window_ != ExtWindow::openbus) open_bus_ = value;
            return value;
        }
        if (!external_ram_available()) {
            // A9 does not define this access; treat it as an unbacked bus:
            // reads return open bus, writes are ignored.  Counted for
            // diagnostics instead of aborting the machine.
            ++unbacked_sram_accesses_;
            note_model_warning(address, open_bus_, false);
            return open_bus_;
        }
        open_bus_ = board_.external_ram_byte(sram_index(address));
        return open_bus_;
    }
    return open_bus_;
}

void MachineBus::write(std::uint16_t address, std::uint8_t value) {
    if (std::getenv("CVT_LAUNCH_LOG") &&
        (address == 0x0200 || address == 0x0207 || address == 0x03DE ||
         address == 0x03E3 || address == 0x03DF || address == 0x03F0 ||
         address == 0x0066 || address == 0x0067 || address == 0x0051 ||
         address == 0x0061 || address == 0x04E4 || address == 0x0221 ||
         address == 0x0385 || address == 0x03D3 || address == 0x0032 ||
         address == 0x0033)) {
        std::fprintf(stderr, "LW %llu %04X %02X %04X\n",
                     static_cast<unsigned long long>(current_cpu_cycle_),
                     address, value, cpu_pc_);
    }
    record_write(address);
    record_footprint_write(address, value);
    watch_ram_window(address, value, true);
    if (address < 0x2000) watch_low_ranges(address, value);
    if (io_access_log_enabled_ && address >= 0x4000 && address < 0x4200) {
        const auto key = (static_cast<std::uint32_t>(address) << 9) |
                         (1u << 8) | value;
        auto& stat = io_access_log_[key];
        if (stat.count++ == 0) {
            stat.first_frame = ppu_.frame();
            stat.first_pc = cpu_pc_;
            stat.first_value = value;
        }
    }
    // Only the $2000-$200F PPU register block feeds the `$2000-$2007`
    // histogram; $2010-$201A are separate extended registers and must not
    // alias into $2000-$2007 through `address & 7`.
    if (address >= 0x2000 && address < 0x2010)
        ++features_.ppu_write_values[address & 7u][value];
    if (address >= 0x2010 && address <= 0x201A)
        ++features_.extended_write_values[address - 0x2010][value];
    if (address >= 0x4015 && address <= 0x4017)
        ++features_.apu_write_values[address - 0x4015][value];
    if (address >= 0x4100 && address <= 0x411F)
        ++features_.bank_write_values[address - 0x4100][value];
    if (address == 0x4030) ++features_.pcm_write_values[0][value];
    else if (address == 0x4031) ++features_.pcm_write_values[1][value];
    else if (address == 0x4035) ++features_.pcm_write_values[2][value];
    open_bus_ = value;
    if (register_log_enabled_ &&
        ((address >= 0x2000 && address <= 0x2007) ||
         (address >= 0x2010 && address <= 0x201A) ||
         (address >= 0x4000 && address <= 0x4017) ||
         (address >= 0x4100 && address <= 0x411F))) {
        register_log_.push_back(
            {ppu_.frame(), ppu_.scanline(), ppu_.dot(), address, value,
             current_cpu_cycle_,
             static_cast<std::uint8_t>(
                 (ppu_.video_latch() ? 1u : 0u) |
                 (ppu_.scroll_latch() ? 2u : 0u)),
             ppu_.scroll_x(), cpu_pc_,
             static_cast<std::uint8_t>(
                 (scramble_enabled_ ? 1u : 0u) |
                 ((static_cast<unsigned>(scramble_mode_) & 3u) << 1))});
    }
    if (audio_capture_enabled_ &&
        ((address >= 0x4000 && address <= 0x4017) ||
         (address >= 0x4020 && address <= 0x402F) ||
         address == 0x4030 || address == 0x4031 || address == 0x4035))
        audio_events_.push_back({current_cpu_cycle_,address,value,elapsed_seconds_});
    if (address >= 0x1000 && address < 0x2000) {
        // No store at $1000-$1FFF in the default model (see read path).
        if (!board_.low_ram_mirrors_1000()) return;
        const auto mapped = static_cast<std::uint16_t>(address & 0x0FFF);
        if (board_.ram_accessible(mapped))
            board_.set_ram_byte(mapped, value);
        return;
    }
    if (address < 0x2000) {
        if (board_.ram_accessible(address))
            board_.set_ram_byte(address, value);
        return;
    }
    if (address < 0x2010) {
        const auto reg = static_cast<std::uint8_t>(address & 7);
        if (reg == 7 && chr_upload_log_) {
            chr_upload_log_entries_.push_back(
                {current_cpu_cycle_, ppu_.frame(), ppu_.scanline(), ppu_.dot(),
                 cpu_pc_, ppu_.video_address(), value,
                 static_cast<std::uint16_t>((ram(1) << 8) | ram(0)),
                 static_cast<std::uint16_t>((ram(3) << 8) | ram(2)),
                 static_cast<std::uint16_t>((ram(4) << 8) | ram(5))});
        }
        const auto old_oam = ppu_.oam_address();
        ppu_.write_register(reg, value);
        if (reg == 0) record_raster(RasterKind::control, 0, value);
        else if (reg == 1) record_raster(RasterKind::mask, 0, value);
        else if (reg == 4) record_raster(RasterKind::oam, old_oam, value);
        else if (reg == 5)
            record_raster(RasterKind::scroll, ppu_.scroll_x(), ppu_.scroll_y(),
                static_cast<std::uint8_t>((ppu_.video_latch() ? 1 : 0) |
                                          (ppu_.scroll_latch() ? 2 : 0)));
        else if (reg == 6) {
            record_raster(RasterKind::video_address, ppu_.video_address(), 0,
                static_cast<std::uint8_t>((ppu_.video_latch() ? 1 : 0) |
                                          (ppu_.scroll_latch() ? 2 : 0)),
                ppu_.scroll_x(), ppu_.scroll_y());
        }
        return;
    }
    if (address < 0x2020) {
        ppu_.write_extended(static_cast<std::uint8_t>(address), value);
        record_raster(RasterKind::extended, address, value);
        return;
    }
    if (address < 0x4000) {
        ppu_.write_register(static_cast<std::uint8_t>(address & 7), value);
        return;
    }
    if (address == 0xA131) return; // fixed vt18-240 A131 model is no-op
    if (address == 0x4014) {
        dma_source_page_ = value;
        graphics_dma();
        return;
    }
    if (address == 0x4034) {
        dma_control_ = value;
        return;
    }
    if (address >= 0x4020 && address <= 0x402F) {
        xop2_registers_[address - 0x4020] = value;
        return;
    }
    if (address == 0x4035) {
        xop2_enable_ = value & 0x0F;
        for (unsigned channel=0; channel<4; ++channel) {
            const auto bit = static_cast<std::uint8_t>(1u << channel);
            if ((value & bit) == 0) {
                xop2_status_ &= static_cast<std::uint8_t>(~bit);
                xop2_continuous_mask_ &= static_cast<std::uint8_t>(~bit);
            } else if ((xop2_status_ & bit) == 0) {
                start_sound_channel(true, channel);
            }
        }
        return;
    }
    if (address == 0x4030) {
        pcm_control_ = value;
        return;
    }
    if (address == 0x4031) return; // write-only XOP2 DAC; event is captured above
    if (address >= 0x4125 && address <= 0x4128) {
        pcm_bank_registers_[address - 0x4125] = value;
        return;
    }
    if (address == 0x4016) {
        input_.write_4016(value);
        return;
    }
    if (address == 0x4017) {
        sound_registers_[0x17] = value;
        clock_irq_enabled_ = (value & 0x40) == 0;
        clock_irq_cycles_ = 0;
        if (!clock_irq_enabled_) irq_clock_pending_ = false;
        return;
    }
    if (address >= 0x4010 && address <= 0x4013) {
        pcm_registers_[address - 0x4010] = value;
        sound_registers_[address - 0x4000] = value;
        if (address == 0x4011) dws_output_level_ = value & 0x7F;
        if (address == 0x4010) {
            if ((value & 0x80) == 0) irq_pcm_pending_ = false;
            if (pcm_active_) {
                constexpr std::array<double,16> rates{
                    4200,4700,5300,5500,6200,7000,7900,8400,
                    9000,11000,13000,14000,17000,21000,25000,33000
                };
                pcm_sample_period_seconds_ = 1.0 / rates[value & 0x0F];
            }
        }
        return;
    }
    if (address == 0x4015) {
        sound_registers_[0x15] = value;
        xop1_enable_ = value & 0x1F;
        for (unsigned channel=0; channel<4; ++channel) {
            const auto bit = static_cast<std::uint8_t>(1u << channel);
            if ((value & bit) == 0) {
                xop1_status_ &= static_cast<std::uint8_t>(~bit);
                xop1_continuous_mask_ &= static_cast<std::uint8_t>(~bit);
            } else if ((xop1_status_ & bit) == 0) {
                start_sound_channel(false, channel);
            }
        }
        irq_pcm_pending_ = false;
        if (value & 0x10) {
            // VT02+ DMC-family behavior: an already-running transfer is not
            // restarted by unrelated $4015 channel-enable writes.
            if (!pcm_active_) start_pcm_dma();
        } else {
            pcm_active_ = false;
            pcm_dma_remaining_bytes_ = 0;
            pcm_dma_bits_remaining_ = 0;
            pcm_status_ &= 0xEF;
        }
        return;
    }
    if (address >= 0x4000 && address <= 0x4017) {
        sound_registers_[address - 0x4000] = value;
        return;
    }
    if (runtime_bank_lock_ && !aperture_forward_ &&
        address >= 0x4107 && address <= 0x410A) {
        blocked_bank_writes_.push_back(
            {current_cpu_cycle_, ppu_.frame(), cpu_pc_, address, value});
        return;
    }
    if (modeled_bank_register(address)) {
        if (footprint_enabled_ && address >= 0x4100 && address <= 0x410B)
            begin_bank_switch_tracking(address);
        bank_registers_[address - 0x4100] = value;
        update_context_ram_decode_();
        if (address == 0x410B && tsyn_precedence_ == 2 &&
            (value & 0x80) != 0)
            timer_hsync_source_ = true;
        if (address == 0x4100 || address == 0x4105 || address == 0x4106)
            record_raster(RasterKind::bank, address, value);
        board_.program().write_register(address, value);
        if (address == 0x4100 || (address >= 0x4105 && address <= 0x410B))
            note_bank_timing_change();
        if (footprint_enabled_ && address >= 0x4100 && address <= 0x410B)
            finish_bank_switch_tracking(address, value);
        if (bank_trace_enabled_ && address >= 0x4107 && address <= 0x410B) {
            bank_trace_.push_back({
                current_cpu_cycle_, ppu_.frame(), cpu_pc_, address, value,
                board_.program().physical_address_unbanked(0x8000),
                board_.program().physical_address_unbanked(0xA000),
                board_.program().physical_address_unbanked(0xC000),
                board_.program().physical_address_unbanked(0xE000)});
        }
        if (address == 0x4101) {
            // Hardware-evidence model: the game writes the full byte as the
            // preload; the source selector is $410B.D7. A9 prints D7 as
            // TSYNEN at both $4101 and $410B with no precedence rule.
            timer_latch_ = value;
            const bool from_4101 = (value & 0x80) != 0;
            const bool from_410b = (bank_registers_[0x0B] & 0x80) != 0;
            timer_hsync_source_ = tsyn_precedence_ == 1
                ? from_4101
                : (tsyn_precedence_ == 2 ? (from_4101 || from_410b)
                                         : from_410b);
        } else if (address == 0x4102) {
            timer_count_ = timer_latch_;
            timer_running_ = true;
        } else if (address == 0x4103) {
            timer_irq_enabled_ = false;
            irq_scanline_pending_ = false;
        } else if (address == 0x4104) {
            timer_irq_enabled_ = true;
        } else if (address == 0x411C) {
            update_scramble_from_411c(value);
            clock_irq_period_ = cpu_cycles_per_frame();

        }
        return;
    }
    if (address >= 0x6000 && address < 0x8000) {
        watch_low_ranges(address, value);
        watch_ext_ram(address, value, true);
        if (ext_window_ != ExtWindow::a9) {
            if (ext_window_ == ExtWindow::ram8k) {
                board_.set_external_ram_byte(static_cast<std::uint16_t>((address - 0x6000) & 0x1FFF), value);
            } else if (ext_window_ == ExtWindow::alias4k) {
                board_.set_ram_byte(static_cast<std::uint16_t>((address - 0x6000) & 0x0FFF), value);
            }
            return;
        }
        if (!external_ram_available()) {
            ++unbacked_sram_accesses_;
            return; // unbacked bus: ignore the write
        }
        board_.set_external_ram_byte(sram_index(address), value);
        return;
    }
    if (address >= 0x4100 && address <= 0x412F) {
        // Diagnostic: unexercised $41xx write.
        note_model_warning(address, value, true);
        return;
    }
    if (address >= 0x8000) {
        record_flash_space_write(address, value);
        // A9 p.27: FWEN=0 selects the old program method. Its precise
        // selector map is not in A9; this fixed profile uses the separately
        // labelled MMC3-inferred compatibility decoder.
        if ((bank_registers_[0x0B] & 0x08) == 0) {
            features_.legacy_mapper_write = true;
            if (strict_aperture_ && mapper_code_ != 0 && mapper_code_ != 4)
                aperture_violations_.push_back(
                    {current_cpu_cycle_, cpu_pc_, address, value});
            legacy_mapper_write(address, value);
        } else {
            // A9 p.27: FWEN=1 activates XRWB for $8000-$FFFF writes, so the
            // CPU write reaches the flash command register.  The CPU is
            // 8-bit here; in x16 mode this is modelled as a low-byte write
            // to the word address (INFERENCE; the stock never sets FWEN).
            const auto physical =
                board_.program().physical_address(address);
            const auto flash_addr =
                board_.flash().address_mode() == SpansionFlash::AddressMode::x16
                    ? (physical >> 1) : physical;
            board_.flash().write_cycle(flash_addr, value, current_cpu_cycle_);
            ++flash_device_write_cycles_;
        }
    }
}

std::uint8_t MachineBus::read_opcode(std::uint16_t address) {
    auto value = read(address);
    if (scramble_enabled_ && scramble_mode_ == ScrambleMode::swap45) {
        const auto bit4 = (value >> 4) & 1;
        const auto bit5 = (value >> 5) & 1;
        value = static_cast<std::uint8_t>(
            (value & 0xCF) | (bit4 << 5) | (bit5 << 4));
    } else if (scramble_enabled_) {
        const auto bit7 = (value >> 7) & 1;
        const auto bit6 = (value >> 6) & 1;
        const auto bit2 = (value >> 2) & 1;
        const auto bit1 = (value >> 1) & 1;
        value = static_cast<std::uint8_t>(
            (value & 0xF9) | (bit2 << 1) | (bit1 << 2));
        value = static_cast<std::uint8_t>(
            (value & 0x3F) | (bit6 << 7) | (bit7 << 6));
    }
    ++features_.opcode_counts[value];
    if (address < 0x2000) features_.opcode_fetch_from_ram = true;
    if (address >= 0x8000) features_.opcode_fetch_from_flash = true;
    return value;
}

std::uint8_t MachineBus::read_vector(std::uint16_t address, bool reset) {
    address &= 0xFFFF;
    if (reset) {
        const auto physical =
            board_.program().vector_physical_address(address, true);
        note_flash_access(physical);
        note_flash_timing_risk();
        record_program_flash_read(address, physical);
        return board_.program().read_vector(address, true);
    }
    // The vt18-240 board does not use the $411C.D0 IRQVS vector switch
    // (the 240-in-1 titles run with it ignored), so vectors always come from
    // program flash.
    const auto physical =
        board_.program().vector_physical_address(address, false);
    note_flash_access(physical);
    note_flash_timing_risk();
    resolve_bank_switch_reads(address);
    record_program_flash_read(address, physical);
    return board_.program().read_vector(address, false);
}

void MachineBus::note_flash_access(std::uint32_t byte_addr) noexcept {
    ++flash_read_count_;
    if (footprint_enabled_)
        footprint_.flash_read_pages_1k[(byte_addr >> 10) & 0x3FFFu] = true;
    if (last_flash_read_valid_) {
        const double latency =
            board_.flash().read_latency_ns_bytes(last_flash_read_byte_, byte_addr);
        const double hz = cpu_clock_hz() * cpu_speed_scale_;
        const double cycle_ns = hz > 0.0 ? 1000000000.0 / hz : 555.0;
        const auto wait = SpansionFlash::wait_cycles_for_latency(latency, cycle_ns);
        pending_flash_wait_cycles_ += wait;
        flash_wait_cycles_total_ += wait;
    }
    last_flash_read_valid_ = true;
    last_flash_read_byte_ = byte_addr;
}

std::uint64_t MachineBus::cpu_cycles_per_frame() const noexcept {
    const auto frame_dots = static_cast<std::uint64_t>(341) *
                            ppu_.total_scanlines();
    if (bank_registers_[0x1C] & 0x80) {
        constexpr double master_clock = 21477270.0;
        const double dots_per_cycle =
            (master_clock / 4.0) / 5000000.0 / cpu_speed_scale_;
        return std::max<std::uint64_t>(
            1, static_cast<std::uint64_t>(frame_dots / dots_per_cycle));
    }
    return std::max<std::uint64_t>(
        1, static_cast<std::uint64_t>(frame_dots / (3.0 / cpu_speed_scale_)));
}



double MachineBus::cpu_clock_hz() const noexcept {
    return (bank_registers_[0x1C] & 0x80) ? 5000000.0 : 1789772.5;
}

void MachineBus::start_sound_channel(bool xop2, unsigned channel) {
    constexpr std::array<double,32> sl120{
        72,2024,152,8,312,24,632,40,1272,56,472,72,104,88,112,104,
        88,120,184,136,376,152,760,168,1528,184,568,200,120,216,248,232
    };
    constexpr std::array<double,32> sl100{
        90,2530,190,10,390,30,790,50,1590,70,590,90,130,110,250,130,
        110,150,230,170,470,190,950,210,1910,230,710,250,150,270,310,290
    };
    const auto reg0 = xop2 ? xop2_registers_[channel*4]
                           : sound_registers_[channel*4];
    const auto reg3 = xop2 ? xop2_registers_[channel*4+3]
                           : sound_registers_[channel*4+3];
    bool continuous = false;
    double duration_seconds = 0.0;
    if (channel == 2) {
        // A9: 3EN=1 disables beat-length termination; 3EL is BCLK1 ticks.
        continuous = (reg0 & 0x80) != 0;
        if (!continuous) {
            const double bclk1 = (sound_registers_[0x17] & 0x80) ? 200.0 : 250.0;
            duration_seconds = static_cast<double>(reg0 & 0x7F) / bclk1;
        }
    } else {
        continuous = (reg0 & 0x20) != 0;
        if (!continuous) {
            const auto sl = static_cast<unsigned>((reg3 >> 3) & 0x1F);
            duration_seconds = ((sound_registers_[0x17] & 0x80) ? sl100[sl] : sl120[sl]) / 1000.0;
        }
    }
    const auto bit = static_cast<std::uint8_t>(1u << channel);
    if (xop2) {
        xop2_status_ |= bit;
        if (continuous)
            xop2_continuous_mask_ |= bit;
        else
            xop2_continuous_mask_ &= static_cast<std::uint8_t>(~bit);
        xop2_deadline_seconds_[channel] = elapsed_seconds_ + duration_seconds;
    } else {
        xop1_status_ |= bit;
        if (continuous)
            xop1_continuous_mask_ |= bit;
        else
            xop1_continuous_mask_ &= static_cast<std::uint8_t>(~bit);
        xop1_deadline_seconds_[channel] = elapsed_seconds_ + duration_seconds;
    }
}

void MachineBus::update_sound_status(double end_time_seconds) noexcept {
    // Continuous channels never expire.  Only active non-continuous channels
    // can change here, so skip the loop when there are none.
    const auto xop1_expirable = xop1_status_ &
        static_cast<std::uint8_t>(~xop1_continuous_mask_);
    const auto xop2_expirable = xop2_status_ &
        static_cast<std::uint8_t>(~xop2_continuous_mask_);
    if ((xop1_expirable | xop2_expirable) == 0) return;
    for (unsigned channel=0; channel<4; ++channel) {
        const auto bit = static_cast<std::uint8_t>(1u << channel);
        if ((xop1_expirable & bit) &&
            end_time_seconds >= xop1_deadline_seconds_[channel])
            xop1_status_ &= static_cast<std::uint8_t>(~bit);
        if ((xop2_expirable & bit) &&
            end_time_seconds >= xop2_deadline_seconds_[channel])
            xop2_status_ &= static_cast<std::uint8_t>(~bit);
    }
}

void MachineBus::start_pcm_dma() {
    constexpr std::array<std::uint32_t,16> rates{
        4200,4700,5300,5500,6200,7000,7900,8400,
        9000,11000,13000,14000,17000,21000,25000,33000
    };
    const auto rate = rates[pcm_registers_[0] & 0x0F];
    // A9 p.44-45 gives DL[11:4] and the two maximum lengths. The low
    // nibble is interpreted as 1 by default, or 16 when PCML is selected.
    const bool raw_pcm = (pcm_control_ & 0x10) != 0;
    const auto low_count = (raw_pcm && (pcm_control_ & 0x20)) ? 16u : 1u;
    pcm_dma_total_bytes_ = (static_cast<std::uint32_t>(pcm_registers_[3]) << 4) + low_count;
    pcm_dma_remaining_bytes_ = pcm_dma_total_bytes_;
    const auto a15 = static_cast<std::uint16_t>((pcm_control_ & 0x02) ? 0 : 1);
    const auto a14 = static_cast<std::uint16_t>((pcm_control_ & 0x01) ? 0 : 1);
    pcm_dma_start_address_ = static_cast<std::uint16_t>(
        (a15 << 15) | (a14 << 14) |
        (static_cast<std::uint16_t>(pcm_registers_[2]) << 6));
    pcm_dma_address_ = pcm_dma_start_address_;
    pcm_dma_shift_register_ = 0;
    pcm_dma_bits_remaining_ = 0;
    if (!raw_pcm && audio_capture_enabled_)
        audio_events_.push_back({current_cpu_cycle_,0x4011,dws_output_level_,elapsed_seconds_});
    pcm_sample_period_seconds_ = 1.0 / static_cast<double>(rate);
    pcm_next_sample_time_ = elapsed_seconds_ + pcm_sample_period_seconds_;
    pcm_active_ = true;
    pcm_status_ = static_cast<std::uint8_t>((pcm_status_ & 0xEF) | 0x10);
}

std::uint32_t MachineBus::pcm_flash_offset(std::uint16_t address) const {
    // Without PCMBEN, DWS/PCM uses the ordinary program-memory mapping for the
    // $8000-$FFFF window. The low window falls through to the external
    // address directly; this low-window case is a compatibility inference.
    std::uint32_t physical = address >= 0x8000
        ? board_.program().physical_address(address) : address;
    if (bank_registers_[0x1C] & 0x02) {
        // A9 p.8: $4125/$4126 replace A[19:12]/A[24:20] for PCM accesses.
        physical = (physical & 0x0FFFu) |
            (static_cast<std::uint32_t>(pcm_bank_registers_[0]) << 12) |
            (static_cast<std::uint32_t>(pcm_bank_registers_[1] & 0x1F) << 20);
    }
    // A9 p.8 explicitly adds the relative-bank contribution to the
    // program/PCM high-bank address. These fields overlap, so this is
    // arithmetic addition, not a bitwise OR.
    physical += static_cast<std::uint32_t>(pcm_bank_registers_[2]) << 13;
    physical += static_cast<std::uint32_t>(pcm_bank_registers_[3] & 0x07) << 21;
    return physical & 0x01FFFFFFu;
}

void MachineBus::tick(std::uint32_t cpu_cycles) {
    std::uint32_t dots = 0;
    if (instruction_cpu_hz_ > 4500000.0) {
        constexpr double master = 21477270.0;
        const double ratio = (master / 4.0) / 5000000.0 / cpu_speed_scale_;
        const double total = ppu_dot_remainder_ + cpu_cycles * ratio;
        dots = static_cast<std::uint32_t>(total);
        ppu_dot_remainder_ = total - dots;
    } else {
        const double total = ppu_dot_remainder_ +
                             cpu_cycles * 3.0 / cpu_speed_scale_;
        dots = static_cast<std::uint32_t>(total);
        ppu_dot_remainder_ = total - dots;
    }
    ppu_.tick(dots);
    // WP2: fire a deferred A12-edge scanline IRQ once the PPU has reached the
    // edge dot on the scheduled line (or has moved past it).
    if (deferred_irq_valid_) {
        const auto line = ppu_.scanline();
        const auto dot = ppu_.dot();
        if (line != deferred_irq_line_ ||
            static_cast<unsigned>(dot) >= deferred_irq_dot_) {
            irq_scanline_pending_ = true;
            deferred_irq_valid_ = false;
        }
    }
    const double end_time_seconds = elapsed_seconds_ + cpu_cycles / instruction_cpu_hz_;
    if (pcm_active_) {
        while (pcm_active_ && pcm_next_sample_time_ <= end_time_seconds) {
            const double event_time = pcm_next_sample_time_;
            const auto event_cycle = current_cpu_cycle_ + static_cast<std::uint64_t>(
                std::max(0.0,event_time-elapsed_seconds_) * instruction_cpu_hz_);
            if (pcm_control_ & 0x10) { // DP=1: one raw PCM byte per rate tick
                ++pcm_fetches_;
                if ((bank_registers_[0x1C] & 0x02) == 0)
                    ++pcm_program_bus_fetches_;
                const auto offset = pcm_flash_offset(pcm_dma_address_);
                if (offset >= board_.flash().size_bytes())
                    throw std::runtime_error("VT18 PCM DMA address outside flash image");
                note_flash_access(offset);
                const auto sample = board_.flash().read_array_byte(offset);
                pending_dma_cycles_ += 4; // VT02-family DMC byte-fetch stall inference
                if (audio_capture_enabled_) {
                    audio_events_.push_back({event_cycle,0x4031,sample,event_time});
                }
                pcm_dma_address_ = static_cast<std::uint16_t>(pcm_dma_address_ + 1);
                if (pcm_dma_remaining_bytes_ > 0) --pcm_dma_remaining_bytes_;
            } else { // DP=0: DWS one-bit delta samples, eight per fetched byte
                if (pcm_dma_bits_remaining_ == 0) {
                    ++pcm_fetches_;
                    if ((bank_registers_[0x1C] & 0x02) == 0)
                        ++pcm_program_bus_fetches_;
                    const auto offset = pcm_flash_offset(pcm_dma_address_);
                    if (offset >= board_.flash().size_bytes())
                        throw std::runtime_error("VT18 DWS DMA address outside flash image");
                    note_flash_access(offset);
                    pcm_dma_shift_register_ = board_.flash().read_array_byte(offset);
                    pcm_dma_address_ = static_cast<std::uint16_t>(pcm_dma_address_ + 1);
                    pcm_dma_bits_remaining_ = 8;
                    pending_dma_cycles_ += 4; // one inferred fetch stall per DWS byte
                }
                if (pcm_dma_shift_register_ & 1) {
                    if (dws_output_level_ <= 125) dws_output_level_ += 2;
                } else if (dws_output_level_ >= 2) {
                    dws_output_level_ -= 2;
                }
                pcm_dma_shift_register_ >>= 1;
                --pcm_dma_bits_remaining_;
                if (audio_capture_enabled_) {
                    audio_events_.push_back({event_cycle,0x4011,dws_output_level_,event_time});
                }
                if (pcm_dma_bits_remaining_ == 0 && pcm_dma_remaining_bytes_ > 0)
                    --pcm_dma_remaining_bytes_;
            }
            if (pcm_dma_remaining_bytes_ == 0) {
                if (pcm_registers_[0] & 0x40) {
                    pcm_dma_address_ = pcm_dma_start_address_;
                    pcm_dma_remaining_bytes_ = pcm_dma_total_bytes_;
                } else {
                    pcm_active_ = false;
                    pcm_status_ &= 0xEF;
                    if (pcm_registers_[0] & 0x80) {
                        irq_pcm_pending_ = true;
                        ++features_.pcm_irq_assertions;
                    }
                }
            }
            pcm_next_sample_time_ += pcm_sample_period_seconds_;
        }
    }
    if (clock_irq_enabled_) {
        clock_irq_cycles_ += cpu_cycles;
        while (clock_irq_cycles_ >= clock_irq_period_) {
            clock_irq_cycles_ -= clock_irq_period_;
            irq_clock_pending_ = true;
            ++features_.clock_irq_assertions;
        }
    }
    if (ppu_.take_nmi()) { nmi_pending_ = true; ++nmi_count_; }
    update_sound_status(end_time_seconds);
    elapsed_seconds_ = end_time_seconds;
    current_cpu_cycle_ += cpu_cycles;
    instruction_cpu_hz_ = cpu_clock_hz();
}

void MachineBus::record_raster(RasterKind kind, std::uint16_t address,
        std::uint8_t value, std::uint8_t aux,
        std::uint8_t scroll_x, std::uint8_t scroll_y,
        std::uint8_t old_value) noexcept {
    const auto line = ppu_.scanline();
    if (line >= 240) return;
    raster_events_.push_back(
        {line, ppu_.dot(), kind, address, value, aux, scroll_x, scroll_y,
         old_value});
}

void MachineBus::update_background_origin(const RasterEvent& event) noexcept {
    if (event.kind != RasterKind::video_address) {
        background_scroll_override_valid_ = false;
        return;
    }
    // A9 p.38: the completed $2006 address aliases the display origin fields
    // (HCOOR/VCOOR/VSCROL).  event.address is the full 16-bit $2006 value:
    // D14=VA34, D13=XRC, D12..D0=AD.  Do not drop XRC: it is the D5 alias
    // that supplies VSCROL2.
    const std::uint16_t raw = event.address;
    const unsigned ad = raw & 0x1FFFu;
    // A9 p.38 first row: AD4:0 = HCOOR5:1 and AD10 = HCOOR6.  The
    // second label row prints AD1:0 as VCOOR2:1, a duplicate of the
    // VCOOR2:1 already carried by AD6:5; the p.8 Table A1 layout and the
    // p.38 first row are the consistent reading (UNDETERMINED-BY-IMAGE).
    // Coarse Y: AD9:5=VCOOR5:1 and AD11=VCOOR6.
    const unsigned coarse_x = (ad & 0x1Fu) | (((ad >> 10) & 1u) << 5);
    const unsigned coarse_y = ((ad >> 5) & 0x1Fu) | (((ad >> 11) & 1u) << 5);
    // Fine X is not in the $2006 alias; it comes from the $2005 state
    // captured when this write completed.
    const unsigned fine_x = event.scroll_x & 7u;
    // Fine Y per A9 p.38: $2005 VSCROL3 is the high bit, $2006 D5/XRC is
    // VSCROL2, and $2006 D4/AD12 is VSCROL1.
    const unsigned fine_y =
        (event.scroll_y & 0x04u) |
        (((raw >> 13) & 1u) << 1) |
        ((raw >> 12) & 1u);
    background_scroll_override_x_ =
        static_cast<int>(coarse_x * 8u + fine_x);
    // The vertical page bit is carried separately: one page is 30 rows, so the
    // 240-line wrap toggles VCOOR6 instead of adding a 256-pixel offset.
    background_scroll_override_page_y_ = (coarse_y >> 5) & 1u;
    // Mid-line background register changes are latched for the next
    // scanline, matching FCEUX's split timing (Alien 3 status panel, Maniac
    // Mansion credits).  A completed $2006 write still redirects the rest of
    // the current line's fetch sequence, but its anchored vertical origin
    // starts on the following line, so anchor one line past the write.
    background_scroll_override_y_ =
        static_cast<int>((coarse_y & 0x1Fu) * 8u + fine_y);
    // A completed $2006 installs v immediately.  While rendering, the split
    // must not disturb the remainder of the current line, so anchor it one
    // line later.  If the write happens with rendering off and the following
    // scanline re-enables it, FCEUX has already completed that blanked line's
    // vertical advance before the next visible pixel, so the origin starts
    // one line earlier (Nightshade's blanked HUD split).  A VRAM-address
    // write that stays blank for several lines keeps the normal anchor.
    const bool rendering_active = (ppu_.mask() & 0x18) != 0;
    int anchor = static_cast<int>(event.line) + 1;
    if (!rendering_active && event.kind == RasterKind::video_address &&
        event.dot < 256) {
        // The write lands while the PPU is still emitting visible pixels, so
        // FCEUX installs v before the line is completed and the following
        // line's vertical advance is already included.
        for (const auto& next : raster_events_last_) {
            if (next.kind == RasterKind::mask &&
                next.line > event.line &&
                (next.value & 0x18) != 0) {
                if (next.line == static_cast<std::uint16_t>(event.line + 1)) {
                    // Single blanked line then re-enable: FCEUX has already
                    // completed that blanked line's vertical advance before
                    // the first visible pixel (Nightshade's HUD split).  The
                    // multi-line blank below keeps the normal anchor.
                    anchor = static_cast<int>(event.line) - 1;
                } else {
                    // Rendering stays blank for several lines after the
                    // $2006 write (Indiana Jones status split): the PPU
                    // does not advance the vertical origin while blank, so
                    // the new origin starts after the partial re-enable line.
                    anchor = static_cast<int>(next.line) + 1;
                }
                break;
            }
        }
    }
    background_scroll_override_anchor_ = anchor;
    background_scroll_override_valid_ = !(event.aux & 1);
    background_scroll_override_x_from_address_ = true;
}

void MachineBus::note_background_horizontal_change() noexcept {
    // FCEUX's B2005/B2000 only update t (TempAddr); the horizontal bits reach
    // v at the end of the line (Fixit2: TempAddr & 0x041f).  They therefore
    // never cancel a vertical origin forced by a completed $2006.  The next
    // line's scanline snapshot already carries the new horizontal scroll, so
    // simply fall back to it from the following line on.
    if (background_scroll_override_valid_)
        background_scroll_override_x_from_address_ = false;
}

void MachineBus::apply_raster_event(const RasterEvent& event) noexcept {
    switch (event.kind) {
    case RasterKind::control:
        ppu_.raster_set_control(event.value);
        note_background_horizontal_change();
        break;
    case RasterKind::mask:
        ppu_.raster_set_mask(event.value);
        break;
    case RasterKind::scroll:
        ppu_.raster_set_scroll(static_cast<std::uint8_t>(event.address),
            event.value, (event.aux & 1) != 0, (event.aux & 2) != 0);
        note_background_horizontal_change();
        break;
    case RasterKind::video_address:
        ppu_.raster_set_video_address(event.address,
            (event.aux & 1) != 0, (event.aux & 2) != 0);
        update_background_origin(event);
        break;
    case RasterKind::bank:
        if (event.address >= 0x4100 && event.address <= 0x411F)
            bank_registers_[event.address - 0x4100] = event.value;
        break;
    case RasterKind::palette:
        ppu_.set_palette_byte(static_cast<std::uint8_t>(event.address), event.value);
        break;
    case RasterKind::oam:
        ppu_.set_oam_byte(static_cast<std::uint8_t>(event.address), event.value);
        break;
    case RasterKind::vram:
        ppu_.set_internal_chr_byte(event.address, event.value);
        break;
    case RasterKind::extended:
        ppu_.write_extended(static_cast<std::uint8_t>(event.address), event.value);
        break;
    }
}

void MachineBus::apply_render_raster_line(std::uint16_t line) noexcept {
    while (render_raster_index_ < raster_events_last_.size()) {
        const auto& event = raster_events_last_[render_raster_index_];
        if (event.line >= line) break;
        // The scanline snapshot already carries register/US$2005 state.  Only
        // the renderer-local $2006 display origin must be reconstructed from
        // prior events; do not re-apply old scroll/control values over the
        // snapshot (a vblank write may be newer and is not journaled here).
        if (event.kind == RasterKind::vram) {
            apply_raster_event(event);
        } else if (event.kind == RasterKind::video_address) {
            update_background_origin(event);
        } else if (event.kind == RasterKind::scroll ||
                   event.kind == RasterKind::control) {
            note_background_horizontal_change();
        }
        ++render_raster_index_;
    }
}

void MachineBus::apply_render_raster_pixel(std::uint16_t line,
        unsigned x) noexcept {
    // Existing PPU timing convention: visible pixels x=0..255 correspond to
    // dots 0..255. A dot in horizontal blank is not replayed in the current
    // row; its state is captured by the next scanline snapshot.
    while (render_raster_index_ < raster_events_last_.size()) {
        const auto& event = raster_events_last_[render_raster_index_];
        if (event.line < line) {
            ++render_raster_index_;
            continue;
        }
        if (event.line != line || event.dot > x) break;
        // Background origin/scroll/control state is sampled per scanline by
        // the renderer's scanline snapshots.  A mid-line write cannot change
        // pixels that were already fetched, and the next line's snapshot
        // already carries the new state, so do not re-apply it here.  This
        // keeps a mid-frame split from taking effect one scanline early.
        switch (event.kind) {
        case RasterKind::scroll:
        case RasterKind::control:
            note_background_horizontal_change();
            break;
        case RasterKind::video_address:
            // The completed origin applies to the rest of this line's fetch
            // sequence, but its vertical anchor starts on the next line (see
            // update_background_origin).
            update_background_origin(event);
            break;
        case RasterKind::bank:
        case RasterKind::extended:
            // A9 profile only; the NES latch path consumed these above.
            apply_raster_event(event);
            break;
        case RasterKind::vram:
            apply_raster_event(event);
            break;
        default:
            apply_raster_event(event);
            break;
        }
        ++render_raster_index_;
    }
}

void MachineBus::reset_render_raster_sprite_line(std::uint16_t line) noexcept {
    // Each sprite must replay this scanline from its start. Do not carry the
    // previous sprite's cursor: sprite priority order is 63..0 while X is not
    // monotonic.
    render_sprite_raster_index_ = 0;
    while (render_sprite_raster_index_ < raster_events_last_.size() &&
           raster_events_last_[render_sprite_raster_index_].line < line)
        ++render_sprite_raster_index_;
}

void MachineBus::apply_render_raster_sprite_chr_line(
        std::uint16_t /*line*/) noexcept {
    // The fixed model replays CHR bank/window writes at their own dot; there
    // is no per-scanline mapper latch.
}

void MachineBus::apply_render_raster_sprite_pixel(std::uint16_t line,
        unsigned x) noexcept {
    while (render_sprite_raster_index_ < raster_events_last_.size()) {
        const auto& event = raster_events_last_[render_sprite_raster_index_];
        if (event.line < line) {
            ++render_sprite_raster_index_;
            continue;
        }
        if (event.line != line || event.dot > x) break;
        // Sprite pattern/OAM/bank state was sampled before the visible line;
        // only immediate output controls (mask, palette) may change during
        // the line.  Applying same-line bank/extended/OAM events at the
        // sprite's display X would make both halves of a line use different
        // CHR banks, which is the observed sprite-shuffling artifact.
        if (event.kind == RasterKind::mask ||
            event.kind == RasterKind::palette)
            apply_raster_event(event);
        ++render_sprite_raster_index_;
    }
}

void MachineBus::apply_render_vram_pixel(std::uint16_t line,
        unsigned x) noexcept {
    if (!rendering_vram_journal_) return;
    while (render_journal_index_ < vram_journal_last_.size()) {
        const auto& entry = vram_journal_last_[render_journal_index_];
        if (entry.line < line) {
            ++render_journal_index_;
            continue;
        }
        if (entry.line != line || entry.dot > x) break;
        ppu_.set_vram_byte(entry.offset, entry.value);
        ++render_journal_index_;
    }
}

void MachineBus::begin_video_frame() noexcept {
    vram_journal_.clear();
    raster_events_.clear();
    vram_journal_active_ = true;
}

void MachineBus::vram_journal_frame_end() noexcept {
    // Match the Python reference's completed-frame VRAM model: start from the
    // frame-end contents (so VBlank nametable/palette writes are visible in
    // this frame), then unwind visible-time writes to their old values and
    // replay them line by line below.
    vram_frame_end_last_ = ppu_.vram_data();
    vram_journal_last_ = std::move(vram_journal_);
    raster_events_last_ = std::move(raster_events_);
    raster_events_.clear();
    vram_last_frame_valid_ = true;
    vram_journal_active_ = false;
}

void MachineBus::begin_render_frame() noexcept {
    if (!vram_last_frame_valid_) {
        rendering_vram_journal_ = false;
        return;
    }
    vram_render_saved_ = ppu_.vram_data();
    ppu_.set_vram_data(vram_frame_end_last_);
    for (auto it = vram_journal_last_.rbegin();
         it != vram_journal_last_.rend(); ++it) {
        ppu_.set_vram_byte(it->offset, it->old_value);
    }
    render_journal_index_ = 0;
    render_raster_index_ = 0;
    rendering_vram_journal_ = true;
}

void MachineBus::apply_render_vram_line(std::uint16_t line) noexcept {
    if (!rendering_vram_journal_) return;
    while (render_journal_index_ < vram_journal_last_.size()) {
        const auto& entry = vram_journal_last_[render_journal_index_];
        if (entry.line >= line) break;
        ppu_.set_vram_byte(entry.offset, entry.value);
        ++render_journal_index_;
    }
}

void MachineBus::end_render_frame() noexcept {
    if (!rendering_vram_journal_) return;
    ppu_.set_vram_data(vram_render_saved_);
    rendering_vram_journal_ = false;
}

void MachineBus::apply_render_scanline_state(
        const Ppu::ScanlineState& state) noexcept {
    bank_registers_[0x00] = state.bank_4100;
    bank_registers_[0x05] = state.bank_4105;
    bank_registers_[0x06] = state.bank_4106;
    ppu_.apply_scanline_state(state);
}

void MachineBus::update_a9_status(std::uint16_t line) {
    // A9 pipeline status evaluation at each scanline boundary.  The OAM Y
    // is offset by one for status evaluation; the renderer's visible sprite
    // coordinate stays raw.
    if (line >= 240) return;
    const auto ctrl = ppu_.control();
    const auto mask = ppu_.mask();
    // A9 p.38 defines D6 as the priority indicator and does not gate it on
    // the display-enable bits.  IMAGE-PROVEN by CHINESE CHECKERS (id 248):
    // its raster-sync at $E1F0 waits for D6 while $2001 has display off.
    const bool display_off = (mask & 0x18) == 0;

    const unsigned height = (ctrl & 0x20) ? 16u : 8u;
    unsigned in_range = 0;
    for (unsigned i=0;i<64;++i) {
        const unsigned top = static_cast<unsigned>(
            ppu_.oam_byte(static_cast<std::uint8_t>(i*4))) + 1;
        if (top <= line && line < std::min(240u,top+height)) ++in_range;
    }
    if (in_range > 8) ppu_.set_status_flags(0x20);
    if (!display_off && !(mask & 0x10)) return;

    const unsigned sprite_top = static_cast<unsigned>(ppu_.oam_byte(0)) + 1;
    if (!(sprite_top <= line &&
          line < std::min(240u,sprite_top+height))) return;
    const auto tile = ppu_.oam_byte(1);
    const auto attr = ppu_.oam_byte(2);
    const unsigned x0 = ppu_.oam_byte(3);
    const unsigned row = line - sprite_top;
    constexpr unsigned vertical_flip_mask = 0x80;
    constexpr unsigned horizontal_flip_mask = 0x40;
    const unsigned source_row = (attr & vertical_flip_mask) ? height-1-row : row;
    const auto ext0 = ppu_.extended_mode0();
    const bool sprite16colors = (ext0 & 0x04) && !(ext0 & 0x01);
    const bool sprite16pixels = (ext0 & 0x05) == 0x05;
    const unsigned width = sprite16pixels ? 16u : 8u;
    const unsigned sprite_base = (ctrl & 0x08) ? 0x1000u : 0u;
    // A9 p21/p22/p39: V16BEN selects the sequential (0) vs
    // byte-interleaved (1) row-plane layout; must match the renderer's
    // pattern fetch so the hit test sees the background that is drawn.
    const bool v16ben = (ext0 & 0x40) != 0;

    auto sprite_opaque = [&](unsigned source_col) {
        if (sprite16colors) {
            unsigned pattern_base = sprite_base;
            unsigned pattern_tile = tile;
            if (height == 16) {
                pattern_base = (tile & 1) * 0x1000u;
                pattern_tile = (tile & 0xFE) + (source_row >> 3);
            }
            const unsigned address = pattern_base + pattern_tile*16u +
                (v16ben ? 2u*(source_row & 7) : (source_row & 7));
            const unsigned gap = v16ben ? 1u : 8u;
            const auto lo0 = ppu_vram_read(address,true,0);
            const auto hi0 = ppu_vram_read(address+gap,true,0);
            const auto lo1 = ppu_vram_read(address,true,1);
            const auto hi1 = ppu_vram_read(address+gap,true,1);
            const unsigned b = 7-source_col;
            return (((lo0|hi0|lo1|hi1) >> b) & 1) != 0;
        }
        if (sprite16pixels) {
            const unsigned tile_bytes = width*height/4;
            const unsigned plane_bytes = tile_bytes/2;
            const unsigned address = sprite_base + tile*tile_bytes +
                                     source_row*(width/8) + source_col/8;
            const unsigned b = 7-(source_col&7);
            const auto lo = ppu_vram_read(address);
            const auto hi = ppu_vram_read(address+plane_bytes);
            return ((lo >> b)&1) || ((hi >> b)&1);
        }
        unsigned pattern_base = sprite_base;
        unsigned pattern_tile = tile;
        if (height == 16) {
            pattern_base = (tile & 1) * 0x1000u;
            pattern_tile = (tile & 0xFE) + (source_row >> 3);
        }
        const unsigned address = pattern_base + pattern_tile*16u +
            (v16ben ? 2u*(source_row&7) : (source_row&7));
        const auto lo = ppu_vram_read(address);
        const auto hi = ppu_vram_read(address + (v16ben ? 1u : 8u));
        const unsigned b = 7-source_col;
        return ((lo >> b)&1) || ((hi >> b)&1);
    };

    auto background_opaque = [&](unsigned x) {
        if (!display_off &&
            (!(mask & 0x08) || (x < 8 && !(mask & 0x02)))) return false;
        const auto mode = bank_registers_[0x06];
        const bool one_page = (mode & 2) != 0;
        const bool hv_mode = (mode & 1) != 0;
        const unsigned sx = ppu_.scroll_x();
        const unsigned sy = ppu_.scroll_y();
        // A9 p.19/p.20: 32x30 tiles per page, so the vertical position wraps
        // after 240 lines and tile rows 30/31 (the attribute table) are never
        // addressable.  In vertical mode the wrap toggles the AD11 page bit.
        // This must match Renderer's background fetch or sprite-0 detection
        // is evaluated against a different background than the one drawn.
        const unsigned coarse0 = (sy >> 3) & 0x1Fu;
        const unsigned fine0 = sy & 7u;
        unsigned tile_y = coarse0, fine_y = fine0;
        int advance = static_cast<int>(line);
        if (coarse0 >= 30u) {
            const int first_pass = 256 - static_cast<int>(coarse0 * 8u + fine0);
            if (advance < first_pass) {
                tile_y = (coarse0 * 8u + fine0 + advance) / 8u;
                fine_y = (coarse0 * 8u + fine0 + advance) % 8u;
                advance = 0;
            } else {
                advance -= first_pass;
                tile_y = 0;
                fine_y = 0;
            }
        }
        unsigned wrap_toggle = 0;
        if (advance > 0) {
            const unsigned total = tile_y * 8u + fine_y + static_cast<unsigned>(advance);
            const unsigned wraps = total / 240u;
            tile_y = (total % 240u) / 8u;
            fine_y = (total % 240u) % 8u;
            wrap_toggle = wraps & 1u;
        }
        unsigned eff_x,table;
        if (one_page) {
            table = 0x2000u + (mode&1)*0x400u;
            eff_x = (x+sx)&0xFF;
        } else if (hv_mode) {
            eff_x = (x+sx)&0xFF;
            const unsigned page_y =
                static_cast<unsigned>(((ctrl>>1)&1) ^ wrap_toggle);
            table = 0x2000u + page_y*0x800u;
        } else {
            eff_x = (x+((ctrl&1)<<8)+sx)&0x1FF;
            table = 0x2000u + ((eff_x>>8)&1)*0x400u;
        }
        const unsigned tile_x = (eff_x&0xFF)>>3;
        const auto vector_addr = static_cast<std::uint16_t>(
            table+tile_y*32+tile_x);
        const auto bg_tile = ppu_vram_read(
            static_cast<std::uint16_t>(0x2000|vector_addr));
        const unsigned row = fine_y;
        const unsigned col = eff_x&7;
        const unsigned pattern_base = (ctrl&0x10)?0x1000u:0u;
        if (ext0 & 0x02) {
            // V16BEN selects the sequential (0) vs byte-interleaved (1)
            // row-plane layout (A9 p21/p22); must match the renderer.
            const unsigned address = pattern_base+bg_tile*16u+
                (v16ben ? 2u*row : row);
            const unsigned gap=v16ben ? 1u : 8u;
            const auto lo0=ppu_vram_read(address,true,0);
            const auto hi0=ppu_vram_read(address+gap,true,0);
            const auto lo1=ppu_vram_read(address,true,1);
            const auto hi1=ppu_vram_read(address+gap,true,1);
            const unsigned b=7-col;
            return (((lo0|hi0|lo1|hi1)>>b)&1)!=0;
        }
        const unsigned address=pattern_base+bg_tile*16u+
            (v16ben ? 2u*row : row);
        const auto lo=ppu_vram_read(address);
        const auto hi=ppu_vram_read(address+(v16ben?1u:8u));
        const unsigned b=7-col;
        return ((lo>>b)&1) || ((hi>>b)&1);
    };

    for (unsigned col=0;col<width;++col) {
        const unsigned x=x0+col;
        if (x>=256 || x==255) break;
        if (!display_off && x<8 && !(mask&0x04)) continue;
        const unsigned source_col=(attr&horizontal_flip_mask)?width-1-col:col;
        if (sprite_opaque(source_col) && background_opaque(x)) {
            ppu_.set_status_flags(0x40);
            return;
        }
    }
}

unsigned MachineBus::ad12_rise_edges_for_line(
    std::uint16_t scanline) noexcept {
    // INFERENCE: a visible line fetches 256 BG dots, eight 8-dot sprite
    // slots and two BG prefetch
    // tiles.  A12 rises only when the fetched pattern table changes from
    // the low table to $1000, and only after the low run held for at least
    // nine dots (the MMC3 filter).  The datasheet names the AD12 source but
    // does not print the fetch order or filter.
    if (scanline >= 240 || (ppu_.mask() & 0x18) == 0) return 0;
    const auto control = ppu_.control();
    const unsigned bg = (control & 0x10) ? 0x1000u : 0u;
    const unsigned d3 = (control & 0x08) ? 0x1000u : 0u;
    const bool big_sprites = (control & 0x20) != 0;
    if (!ad12_rise_state_valid_) {
        ad12_rise_state_ = bg;
        ad12_rise_state_valid_ = true;
    }
    unsigned edges = 0;
    ad12_first_edge_dot_ = 0;
    const auto segment = [&](unsigned start, unsigned end, unsigned level) {
        const unsigned duration = end - start;
        if (level == ad12_rise_state_) {
            if (level == 0) ad12_low_run_ += duration;
            return;
        }
        if (level == 0x1000 && ad12_low_run_ >= 9) {
            // WP2: the rise happens at the first dot of this segment.
            if (edges == 0) ad12_first_edge_dot_ = start;
            ++edges;
        }
        ad12_rise_state_ = level;
        ad12_low_run_ = (level == 0) ? duration : 0;
    };
    segment(1, 257, bg);
    if (big_sprites) {
        // Historical model: OAM slots 0-7, tile parity from each slot.
        for (unsigned slot = 0; slot < 8; ++slot) {
            const auto y = ppu_.oam_byte(static_cast<std::uint8_t>(slot * 4));
            const auto tile = (y >= 0xEF) ? 0xFF
                : ppu_.oam_byte(static_cast<std::uint8_t>(slot * 4 + 1));
            const unsigned start = 257 + slot * 8;
            segment(start, start + 8, (tile & 1) ? 0x1000u : 0u);
        }
    } else {
        for (unsigned slot = 0; slot < 8; ++slot) {
            const unsigned start = 257 + slot * 8;
            segment(start, start + 8, d3);
        }
    }
    segment(321, 341, bg);
    if (ad12_rise_state_ == 0) ++ad12_low_run_;
    return edges;
}

void MachineBus::tick_ppu_scanline(std::uint16_t scanline) noexcept {
    if (scanline == 0) {
        ppu_.begin_scanline_history_frame();
        begin_video_frame();
    }
    ppu_.capture_scanline(scanline, bank_registers_[0x00],
                          bank_registers_[0x05], bank_registers_[0x06]);
    if (!timer_running_) return;
    const int line = static_cast<int>(scanline) - scanline_offset_;
    if (line < 0 || line >= 240) return;
    // The fixed model advances its timer once per visible scanline.
    --timer_count_;
    if (timer_count_ < 0) {
        timer_count_ = timer_latch_;
        if (timer_irq_enabled_) {
            irq_scanline_pending_ = true;
            ++features_.scanline_irq_assertions;
        }
    }
}

} // namespace cvt
