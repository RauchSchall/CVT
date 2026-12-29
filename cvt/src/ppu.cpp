#include "ppu.hpp"
#include "machine_bus.hpp"

namespace cvt {

std::uint8_t Ppu::read_register(std::uint8_t reg) {
    switch (reg & 7) {
    case 2: {
        const auto value = static_cast<std::uint8_t>(status_ & 0xE0);
        vblank_latch_ = false;
        video_latch_ = false;
        scroll_latch_ = false;
        return value;
    }
    case 4:
        return oam_[oam_address_];
    case 7: {
        // NES/FCEUX $2007 semantics: palette addresses are returned
        // immediately (not through the read buffer); the buffer is filled
        // from the mirrored nametable address below $3F00.
        if ((video_address_ & 0x3F00) == 0x3F00) {
            const auto value = read_video_memory(video_address_);
            read_buffer_ = read_video_memory(
                static_cast<std::uint16_t>(video_address_ - 0x1000));
            increment_video_address();
            return value;
        }
        const auto value = read_buffer_;
        read_buffer_ = read_video_memory(video_address_);
        increment_video_address();
        return value;
    }
    default:
        return 0;
    }
}

void Ppu::write_register(std::uint8_t reg, std::uint8_t value) {
    switch (reg & 7) {
    case 0: {
        const bool old_enabled = (control_ & 0x80) != 0;
        control_ = value;
        const bool new_enabled = (control_ & 0x80) != 0;
        if (new_enabled && !old_enabled) {
            if (nmi_retrigger_mode_ == 0 && vblank_latch_)
                nmi_pending_ = true;
            else if (nmi_retrigger_mode_ == 2 && (status_ & 0x80))
                nmi_pending_ = true;
        }
        break;
    }
    case 1:
        mask_ = value;
        break;
    case 3:
        oam_address_ = value;
        break;
    case 4:
        oam_[oam_address_++] = value;
        break;
    case 5:
        if (!scroll_latch_) {
            scroll_x_ = value;
            scroll_latch_ = true;
        } else {
            scroll_y_ = value;
            scroll_latch_ = false;
        }
        video_latch_ = scroll_latch_;
        break;
    case 6: {
        const bool first = !scroll_latch_;
        if (first) {
            video_address_ = static_cast<std::uint16_t>(
                (video_address_ & 0x00FF) |
                (static_cast<std::uint16_t>(value & 0x7F) << 8));
            video_latch_ = true;
            scroll_latch_ = true;
        } else {
            video_address_ = static_cast<std::uint16_t>(
                (video_address_ & 0xFF00) | value);
            video_latch_ = false;
            scroll_latch_ = false;
        }
        break;
    }
    case 7:
        write_video_memory(value);
        increment_video_address();
        break;
    default:
        break;
    }
}

std::uint8_t Ppu::read_extended(std::uint8_t address) const noexcept {
    return extended_[address & 0x0F];
}

void Ppu::write_extended(std::uint8_t address, std::uint8_t value) noexcept {
    extended_[address & 0x0F] = value;
}

std::uint8_t Ppu::read_video_memory(std::uint16_t address) {
    if (bus_) return bus_->ppu_vram_read(address, false, 0, true);
    const auto ad = static_cast<std::uint16_t>(address & 0x1FFF);
    if (ad >= 0x1F00) return palette_[(ad - 0x1F00) & 0x00FF];
    if ((address & 0x2000) == 0)
        return 0;
    return vram_[ad & 0x07FF];
}

void Ppu::write_video_memory(std::uint8_t value) {
    // A9 p.39 documents the buffered read (first read unknown, next read
    // returns the previous address's data) and does not make writes update
    // the read buffer; standard NES/FCEUX behaviour keeps the buffer from
    // the last $2007 read across writes (several titles copy VRAM through
    // $2007 reads interleaved with destination writes).
    if (bus_) {
        bus_->ppu_vram_write(video_address_, value);
        return;
    }
    const auto ad = static_cast<std::uint16_t>(video_address_ & 0x1FFF);
    if ((video_address_ & 0x2000) != 0) {
        if (ad >= 0x1F00)
            palette_[(ad - 0x1F00) & 0x00FF] = value;
        else
            vram_[ad & 0x07FF] = value;
    }
}

void Ppu::increment_video_address() noexcept {
    const std::uint16_t increment =
        (control_ & 0x04) ? 32 : 1;
    const auto controls = static_cast<std::uint16_t>(video_address_ & 0x6000);
    video_address_ = static_cast<std::uint16_t>(
        controls | ((video_address_ + increment) & 0x1FFF));
}

void Ppu::tick(std::uint32_t dots) {
    const auto total = static_cast<std::uint32_t>(dot_) + dots;
    const auto lines = total / 341;
    dot_ = static_cast<std::uint16_t>(total % 341);
    if (lines == 0) return;
    const auto crossed = [this, lines](std::uint16_t target) {
        std::uint32_t distance = (target + total_scanlines_ - scanline_) %
                                total_scanlines_;
        if (distance == 0) distance = total_scanlines_;
        return lines >= distance;
    };
    if (crossed(241)) {
        status_ |= 0x80;
        vblank_latch_ = true;
        const bool enabled = (control_ & 0x80) != 0;
        if (enabled) nmi_pending_ = true;
    }
    if (sprite0_line_ >= 0 && crossed(static_cast<std::uint16_t>(sprite0_line_))) {
        if ((mask_ & 0x18) != 0) {
            status_ |= 0x40;
            sprite0_set_ = true;
        }
    }
    if (crossed(static_cast<std::uint16_t>(total_scanlines_ - 1))) {
        // A9 p.38 clears VSYN entering pre-render. D5/D6, including
        // sprite-0 hit, clear at the same point. Scanline 0 is after it.
        vblank_latch_ = false;
        // A9 live VBlank: pre-render clears D7, D5 and D6.
        status_ &= 0x1F;
        sprite0_set_ = false;
    }
    const auto first = scanline_;
    const auto end = static_cast<std::uint32_t>(scanline_) + lines;
    if (end / total_scanlines_ && bus_)
        bus_->vram_journal_frame_end();
    frame_ += end / total_scanlines_;
    for (std::uint32_t step = 1; step <= lines; ++step) {
        const auto line = static_cast<std::uint16_t>(
            (first + step) % total_scanlines_);
        if (bus_) {
            bus_->tick_ppu_scanline(line);
            bus_->update_a9_status(line);
        }
    }
    scanline_ = static_cast<std::uint16_t>(end % total_scanlines_);
}

bool Ppu::vblank_after_dots(std::uint32_t dots) const noexcept {
    const auto total = static_cast<std::uint32_t>(scanline_) * 341u +
                       dot_ + dots;
    const auto line = (total / 341u) % total_scanlines_;
    return line >= 241u && line < total_scanlines_ - 1u;
}

bool Ppu::take_nmi() noexcept {
    const bool pending = nmi_pending_;
    nmi_pending_ = false;
    return pending;
}

void Ppu::begin_scanline_history_frame() noexcept {
    if (current_valid_count_ == total_scanlines_) {
        last_history_ = current_history_;
        last_valid_ = current_valid_;
        last_valid_count_ = current_valid_count_;
        last_history_static_ = current_history_static_;
    }
    current_valid_.fill(false);
    current_valid_count_ = 0;
    current_history_static_ = true;
    have_previous_state_ = false;
}

Ppu::ScanlineState Ppu::snapshot_scanline_state(
        std::uint8_t bank_4100, std::uint8_t bank_4105,
        std::uint8_t bank_4106) const noexcept {
    ScanlineState state;
    state.control = control_;
    state.mask = mask_;
    state.scroll_x = scroll_x_;
    state.scroll_y = scroll_y_;
    state.video_address = video_address_;
    state.scroll_latch = scroll_latch_;
    state.video_latch = video_latch_;
    state.bank_4100 = bank_4100;
    state.bank_4105 = bank_4105;
    state.bank_4106 = bank_4106;
    state.palette = palette_;
    state.oam = oam_;
    state.extended = extended_;
    return state;
}

void Ppu::capture_scanline(std::uint16_t line, std::uint8_t bank_4100,
        std::uint8_t bank_4105, std::uint8_t bank_4106) noexcept {
    if (line >= total_scanlines_) return;
    const auto state = snapshot_scanline_state(bank_4100, bank_4105, bank_4106);
    if (have_previous_state_ && !(state == previous_state_))
        current_history_static_ = false;
    previous_state_ = state;
    have_previous_state_ = true;
    if (!current_valid_[line]) ++current_valid_count_;
    current_history_[line] = state;
    current_valid_[line] = true;
}

const Ppu::ScanlineState* Ppu::scanline_state_for_render(
        std::uint16_t line) const noexcept {
    if (line >= total_scanlines_) return nullptr;
    if (last_valid_count_ == total_scanlines_ && last_valid_[line])
        return &last_history_[line];
    if (current_valid_count_ == total_scanlines_ && current_valid_[line])
        return &current_history_[line];
    return nullptr;
}

bool Ppu::has_scanline_history() const noexcept {
    return last_valid_count_ == total_scanlines_ ||
           current_valid_count_ == total_scanlines_;
}

bool Ppu::scanline_history_static() const noexcept {
    if (last_valid_count_ == total_scanlines_) return last_history_static_;
    if (current_valid_count_ == total_scanlines_) return current_history_static_;
    return true;
}

void Ppu::apply_scanline_state(const ScanlineState& state) noexcept {
    control_ = state.control;
    mask_ = state.mask;
    scroll_x_ = state.scroll_x;
    scroll_y_ = state.scroll_y;
    video_address_ = state.video_address;
    scroll_latch_ = state.scroll_latch;
    video_latch_ = state.video_latch;
    palette_ = state.palette;
    oam_ = state.oam;
    extended_ = state.extended;
}

void Ppu::reset_state() noexcept {
    control_ = mask_ = status_ = 0;
    vblank_latch_ = false;
    video_address_ = 0;
    read_buffer_ = scroll_x_ = scroll_y_ = oam_address_ = 0;
    video_latch_ = scroll_latch_ = nmi_pending_ = false;
    scanline_ = dot_ = 0;
    frame_ = 0;
    extended_.fill(0);
    current_valid_.fill(false);
    last_valid_.fill(false);
    current_valid_count_ = last_valid_count_ = 0;
    current_history_static_ = last_history_static_ = true;
    have_previous_state_ = false;
}

} // namespace cvt
