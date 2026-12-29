#pragma once

#include <array>
#include <cstdint>

namespace cvt {
class MachineBus;

class Ppu final {
public:
    struct ScanlineState {
        std::uint8_t control{0}, mask{0}, scroll_x{0}, scroll_y{0};
        std::uint16_t video_address{0};
        bool scroll_latch{false}, video_latch{false};
        std::uint8_t bank_4100{0}, bank_4105{0}, bank_4106{0};
        std::array<std::uint8_t, 0x0100> palette{};
        std::array<std::uint8_t, 0x0100> oam{};
        std::array<std::uint8_t, 0x0010> extended{};
        bool operator==(const ScanlineState&) const = default;
    };

    // One fixed VT18 video model: shared $2005/$2006 command latch, A9-D2
    // +32 increment, live NMI polarity and 262-line NTSC timing.
    Ppu() noexcept = default;
    void attach_bus(MachineBus* bus) noexcept { bus_ = bus; }

    [[nodiscard]] std::uint8_t read_register(std::uint8_t reg);
    void write_register(std::uint8_t reg, std::uint8_t value);
    [[nodiscard]] std::uint8_t extended_mode0() const noexcept {
        return extended_[0];
    }
    [[nodiscard]] std::uint8_t extended_mode1() const noexcept {
        return extended_[1];
    }
    [[nodiscard]] std::uint8_t read_extended(std::uint8_t address) const noexcept;
    void write_extended(std::uint8_t address, std::uint8_t value) noexcept;
    void tick(std::uint32_t dots);
    [[nodiscard]] bool take_nmi() noexcept;
    void reset_state() noexcept;

    void begin_scanline_history_frame() noexcept;
    void capture_scanline(std::uint16_t line, std::uint8_t bank_4100,
                          std::uint8_t bank_4105,
                          std::uint8_t bank_4106) noexcept;
    [[nodiscard]] const ScanlineState* scanline_state_for_render(
        std::uint16_t line) const noexcept;
    [[nodiscard]] bool has_scanline_history() const noexcept;
    [[nodiscard]] bool scanline_history_static() const noexcept;
    [[nodiscard]] ScanlineState snapshot_scanline_state(
        std::uint8_t bank_4100, std::uint8_t bank_4105,
        std::uint8_t bank_4106) const noexcept;
    void apply_scanline_state(const ScanlineState& state) noexcept;

    [[nodiscard]] std::uint64_t frame() const noexcept { return frame_; }
    [[nodiscard]] std::uint16_t scanline() const noexcept { return scanline_; }
    [[nodiscard]] std::uint16_t dot() const noexcept { return dot_; }
    [[nodiscard]] std::uint16_t video_address() const noexcept { return video_address_; }
    [[nodiscard]] bool video_latch() const noexcept { return video_latch_; }
    [[nodiscard]] bool scroll_latch() const noexcept { return scroll_latch_; }
    [[nodiscard]] std::uint16_t total_scanlines() const noexcept { return total_scanlines_; }
    [[nodiscard]] std::uint8_t status() const noexcept { return status_; }
    // A9 p.38 keeps D7 live.  A CPU read of $2002 samples the PPU on the
    // final bus cycle of the instruction, so a read whose last cycle is
    // inside VSYN sees D7 set even when the instruction started just before
    // scanline 241.  This is a pure query: it does not advance the PPU.
    [[nodiscard]] bool vblank_after_dots(std::uint32_t dots) const noexcept;
    void set_sprite0_hit() noexcept { status_ |= 0x40; }
    // Gate-only alternative models (defaults reproduce the frozen model).
    // retrigger: 0 = latch-gated (image-proven default), 1 = never,
    // 2 = whenever $2000.D7 is enabled while VSYN is visible.
    void set_nmi_retrigger_mode(int mode) noexcept { nmi_retrigger_mode_ = mode; }
    // sprite0_line < 0 keeps the frozen model (D6 never set).  A non-negative
    // line sets D6 on that scanline while rendering is enabled.
    void set_sprite0_line(int line) noexcept { sprite0_line_ = line; }
    [[nodiscard]] std::uint8_t control() const noexcept { return control_; }
    [[nodiscard]] std::uint8_t mask() const noexcept { return mask_; }
    [[nodiscard]] std::uint8_t scroll_x() const noexcept { return scroll_x_; }
    [[nodiscard]] std::uint8_t scroll_y() const noexcept { return scroll_y_; }
    [[nodiscard]] std::uint8_t oam_byte(std::uint8_t offset) const noexcept { return oam_[offset]; }
    void set_oam_byte(std::uint8_t offset, std::uint8_t value) noexcept { oam_[offset] = value; }
    [[nodiscard]] std::uint8_t oam_address() const noexcept { return oam_address_; }
    void raster_set_control(std::uint8_t value) noexcept { control_ = value; }
    void raster_set_mask(std::uint8_t value) noexcept { mask_ = value; }
    void raster_set_scroll(std::uint8_t x, std::uint8_t y,
                           bool video_latch, bool scroll_latch) noexcept {
        scroll_x_ = x; scroll_y_ = y;
        video_latch_ = video_latch; scroll_latch_ = scroll_latch;
    }
    void raster_set_video_address(std::uint16_t value, bool video_latch,
                                  bool scroll_latch) noexcept {
        video_address_ = value;
        video_latch_ = video_latch; scroll_latch_ = scroll_latch;
    }
    void set_status_flags(std::uint8_t flags) noexcept { status_ |= static_cast<std::uint8_t>(flags & 0x60); }
    [[nodiscard]] std::uint8_t vram_byte(std::uint16_t offset) const noexcept { return vram_[offset & 0x3FFF]; }
    void set_vram_byte(std::uint16_t offset, std::uint8_t value) noexcept { vram_[offset & 0x3FFF] = value; }
    [[nodiscard]] const std::array<std::uint8_t,0x4000>& vram_data() const noexcept { return vram_; }
    void set_vram_data(const std::array<std::uint8_t,0x4000>& data) noexcept { vram_ = data; }
    // A9 p.4/p.23/p.26: the internal video RAM is 2 KiB and IVRCH makes
    // it vector and character RAM both.  Character addresses therefore
    // alias the shared 2 KiB window; there is no separate 8 KiB CHR store.
    [[nodiscard]] std::uint8_t internal_chr_byte(std::uint16_t address) const noexcept {
        return vram_[address & 0x07FF];
    }
    void set_internal_chr_byte(std::uint16_t address, std::uint8_t value) noexcept {
        vram_[address & 0x07FF] = value;
    }
    [[nodiscard]] std::uint8_t palette_byte(std::uint8_t offset) const noexcept { return palette_[offset]; }
    void set_palette_byte(std::uint8_t offset, std::uint8_t value) noexcept { palette_[offset] = value; }

private:
    [[nodiscard]] std::uint8_t read_video_memory(std::uint16_t address);
    void write_video_memory(std::uint8_t value);
    void increment_video_address() noexcept;

    MachineBus* bus_{nullptr};
    std::array<std::uint8_t, 0x4000> vram_{};
    std::array<std::uint8_t, 0x0100> palette_{};
    std::array<std::uint8_t, 0x0100> oam_{};
    std::array<std::uint8_t, 0x0010> extended_{};
    std::array<ScanlineState, 312> current_history_{}, last_history_{};
    std::array<bool, 312> current_valid_{}, last_valid_{};
    std::uint16_t current_valid_count_{0}, last_valid_count_{0};
    bool current_history_static_{true}, last_history_static_{true};
    bool have_previous_state_{false};
    ScanlineState previous_state_{};
    std::uint8_t control_{0}, mask_{0}, status_{0};
    std::uint16_t video_address_{0};
    std::uint8_t read_buffer_{0}, scroll_x_{0}, scroll_y_{0}, oam_address_{0};
    bool video_latch_{false}, scroll_latch_{false}, nmi_pending_{false};
    // Internal NMI-request latch: set at VSYN start, cleared by a $2002
    // read and at pre-render.  Distinct from the live D7 blanking bit
    // (A9 p.38 keeps D7 live and does not define the NMI retrigger).
    // IMAGE-PROVEN: BOAT RACE (id 13) reads $2002 at $D1C9 before restoring
    // NMI at $D1DD.  Without the latch's read-clear, re-enabling NMI inside
    // VSYN retriggers and nests the handler until the stack overwrites
    // $01D2; with it, one NMI per frame.  See docs/FROZEN_MODEL.md.
    bool vblank_latch_{false};
    int nmi_retrigger_mode_{0};
    int sprite0_line_{-1};
    bool sprite0_set_{false};
    std::uint16_t scanline_{0}, dot_{0}, total_scanlines_{262};
    std::uint64_t frame_{0};
};

} // namespace cvt
