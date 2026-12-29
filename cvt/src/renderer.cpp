#include "renderer.hpp"
#include "machine_bus.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace cvt {
namespace {

struct Rgb { std::uint8_t r, g, b; };

// A9 p.19/p.20: one background page is 32x30 patterns - the low 960 bytes are
// tile indices and 0x3C0-0x3FF holds the attribute bits.  The vertical
// position therefore advances 30 rows per page in the normal case, and the
// page bit (AD11 / VCOOR6) toggles on the row-29 -> row-0 wrap.  Coarse rows
// 30/31 are only reachable when a game writes them directly (Metal Gear sets
// the $2005 vertical byte to 248, i.e. coarse 31); the hardware keeps those
// rows, wraps 30 -> 31 and 31 -> 0 without a toggle, then resumes 30-row
// cycles.  A plain 256-pixel mask sampled the attribute bytes and delayed the
// 30-row wrap by 16 lines (SMB3 world map, Chessmaster, Maniac Mansion), while
// a plain 240-pixel modulo breaks the coarse-30/31 case (Metal Gear).
struct VerticalWrap {
    unsigned tile_row;   // 0..31
    unsigned fine_row;   // 0..7
    unsigned toggles;    // page-bit parity from completed 30-row wraps
};

VerticalWrap vertical_rows(int coarse, int fine, int advance) noexcept {
    unsigned row = static_cast<unsigned>(coarse) & 0x1Fu;
    unsigned f = static_cast<unsigned>(fine) & 7u;
    if (advance < 0) advance = 0;
    int position = static_cast<int>(row) * 8 + static_cast<int>(f);
    if (row >= 30u) {
        const int first_pass = 256 - position;
        if (advance < first_pass)
            return {static_cast<unsigned>(position + advance) / 8u,
                    static_cast<unsigned>(position + advance) % 8u, 0u};
        advance -= first_pass;
        position = 0;
    }
    const int linear = position + advance;
    const unsigned wraps = static_cast<unsigned>(linear / 240);
    const unsigned within = static_cast<unsigned>(linear % 240);
    return {within / 8u, within % 8u, wraps & 1u};
}

// FCEUX 2.6.5's default rendered NES palette, captured from this host
// (FCEUX.pal with the emulator's default brightness).  The VT18 image and
// every custom title share this one table; matching it to the FCEUX
// references keeps rendered-frame brightness identical instead of using an
// independently dimmed approximation.
constexpr std::array<Rgb, 64> kNesStdPalette{{
    {0x75,0x75,0x75},{0x24,0x18,0x8E},{0x00,0x00,0xAA},{0x45,0x00,0x9E},
    {0x8E,0x00,0x75},{0xAA,0x00,0x10},{0xA6,0x00,0x00},{0x7D,0x08,0x00},
    {0x41,0x2C,0x00},{0x00,0x45,0x00},{0x00,0x51,0x00},{0x00,0x3C,0x14},
    {0x18,0x3C,0x5D},{0x00,0x00,0x00},{0x00,0x00,0x00},{0x00,0x00,0x00},
    {0xBE,0xBE,0xBE},{0x00,0x71,0xEF},{0x20,0x38,0xEF},{0x82,0x00,0xF3},
    {0xBE,0x00,0xBE},{0xE7,0x00,0x59},{0xDB,0x28,0x00},{0xCB,0x4D,0x0C},
    {0x8A,0x71,0x00},{0x00,0x96,0x00},{0x00,0xAA,0x00},{0x00,0x92,0x38},
    {0x00,0x82,0x8A},{0x00,0x00,0x00},{0x00,0x00,0x00},{0x00,0x00,0x00},
    {0xFF,0xFF,0xFF},{0x3C,0xBE,0xFF},{0x5D,0x96,0xFF},{0xCF,0x8A,0xFF},
    {0xF7,0x79,0xFF},{0xFF,0x75,0xB6},{0xFF,0x75,0x61},{0xFF,0x9A,0x38},
    {0xF3,0xBE,0x3C},{0x82,0xD3,0x10},{0x4D,0xDF,0x49},{0x59,0xFB,0x9A},
    {0x00,0xEB,0xDB},{0x79,0x79,0x79},{0x00,0x00,0x00},{0x00,0x00,0x00},
    {0xFF,0xFF,0xFF},{0xAA,0xE7,0xFF},{0xC7,0xD7,0xFF},{0xD7,0xCB,0xFF},
    {0xFF,0xC7,0xFF},{0xFF,0xC7,0xDB},{0xFF,0xBE,0xB2},{0xFF,0xDB,0xAA},
    {0xFF,0xE7,0xA2},{0xE3,0xFF,0xA2},{0xAA,0xF3,0xBE},{0xB2,0xFF,0xCF},
    {0x9E,0xFF,0xF3},{0xC7,0xC7,0xC7},{0x00,0x00,0x00},{0x00,0x00,0x00}
}};

inline unsigned bit(std::uint8_t value, unsigned index) {
    return (value >> index) & 1;
}

Rgb vt_color(const Ppu& ppu, unsigned index) {
    index &= 0x7F;
    const auto low = ppu.palette_byte(static_cast<std::uint8_t>(index)) & 0x3F;
    const auto high = ppu.palette_byte(static_cast<std::uint8_t>(index + 0x80)) & 0x3F;
    unsigned phase = low & 0x0F;
    int luminance = ((low >> 4) & 3) | ((high & 3) << 2);
    int saturation = (high >> 2) & 0x0F;
    double phase_offset = -11.0;
    if (luminance < ((saturation + 1) >> 1) ||
        luminance > 15 - (saturation >> 1)) {
        constexpr std::array<int,16> alt_phase{
            13,7,8,9,10,11,12,1,2,3,4,5,6,0,14,15
        };
        constexpr std::array<int,16> alt_offset{
            -5,-5,-5,-5,-5,-5,-5,-5,-5,-5,-5,-5,0,-5,-5,-5
        };
        phase_offset += alt_offset[phase];
        phase = static_cast<unsigned>(alt_phase[phase]);
        saturation = 16 - saturation;
        luminance = (luminance - 8) & 0x0F;
    }
    double y = (luminance - 4) / 9.625;
    double c = saturation / 18.975;
    const double angle = ((static_cast<double>(phase) - 2.0) * 30.0 +
                          phase_offset) * 3.14159265358979323846 / 180.0;
    if (phase == 0 || phase > 12) c = 0.0;
    if (phase == 0) y += saturation / 18.975;
    if (phase == 13) y -= saturation / 18.975;
    if (phase >= 14) y = 0.0;
    const double v = std::sin(angle) * c * 1.05;
    const double u = std::cos(angle) * c * 1.05;
    const auto clamp_byte=[](double x) {
        return static_cast<std::uint8_t>(
            static_cast<int>(std::clamp(x,0.0,1.0)*255.0));
    };
    Rgb color{clamp_byte(y+1.14*v),
              clamp_byte(y-0.5807*v-0.3940*u),
              clamp_byte(y+2.0290*u)};
    if (ppu.mask() & 1) {
        const auto gray=static_cast<std::uint8_t>(
            0.299*color.r+0.587*color.g+0.114*color.b);
        color={gray,gray,gray};
    }
    return color;
}

Rgb color_for(const Ppu& ppu, unsigned palette_index) {
    palette_index &= 0x7F;
    if (ppu.extended_mode0() & 0x80)
        return vt_color(ppu, palette_index);
    auto value = ppu.palette_byte(static_cast<std::uint8_t>(palette_index)) & 0x3F;
    if (ppu.mask() & 1) value &= 0x30;
    return kNesStdPalette[value];
}

void put_pixel(std::vector<std::uint8_t>& frame, unsigned x, unsigned y,
               Rgb color) {
    const auto offset = (y * 256 + x) * 3;
    frame[offset] = color.r;
    frame[offset+1] = color.g;
    frame[offset+2] = color.b;
}

unsigned a9_bg_index(std::uint8_t lo0, std::uint8_t hi0,
                     std::uint8_t lo1, std::uint8_t hi1,
                     unsigned color_set, unsigned b) {
    return (bit(hi1,b)<<6) | (bit(hi0,b)<<5) | (color_set<<2) |
           (bit(lo1,b)<<1) | bit(lo0,b);
}

unsigned a9_sprite_index(std::uint8_t lo0, std::uint8_t hi0,
                         std::uint8_t lo1, std::uint8_t hi1,
                         std::uint8_t attr, unsigned b) {
    return 0x10 | ((attr&3)<<2) | (bit(hi1,b)<<6) | (bit(hi0,b)<<5) |
           (bit(lo1,b)<<1) | bit(lo0,b);
}

// Render-scoped CHR/VRAM byte cache.
// The renderer is offline: bank/ext/scroll state is constant within one
// scanline, so an address/mode/va34 key is sufficient. The cache is cleared
// at every scanline boundary.
struct RenderByteCache {
    std::array<std::uint8_t, 0x10000> value{};
    std::array<std::uint32_t, 0x10000> stamp{};
    std::uint32_t generation{1};

    void next_line() noexcept {
        if (++generation == 0) {
            stamp.fill(0);
            generation = 1;
        }
    }

    std::uint8_t read(MachineBus& bus, std::uint16_t address,
                      bool mode16, std::uint8_t va34) {
        const unsigned key = static_cast<unsigned>(address & 0x3FFF) |
                             (mode16 ? 0x4000u : 0u) |
                             (static_cast<unsigned>(va34 & 1u) << 15);
        if (stamp[key] == generation) return value[key];
        const auto byte = bus.ppu_vram_read(address, mode16, va34);
        stamp[key] = generation;
        value[key] = byte;
        return byte;
    }
};

} // namespace

std::vector<std::uint8_t> Renderer::render_frame(MachineBus& bus) {
    auto& ppu = bus.ppu();
    std::vector<std::uint8_t> frame(256u*240u*3u);
    std::array<bool,256u*240u> bg_opaque{};
    const auto live_state = ppu.snapshot_scanline_state(
        bus.bank_register(0x4100), bus.bank_register(0x4105),
        bus.bank_register(0x4106));
    const bool use_history = bus.has_scanline_history();
    const bool raster_events = bus.has_raster_events();

    // Background fetches use visible-time VRAM writes, becoming visible on
    // the following scanline. Palette/OAM/register state is scanline-snapshotted;
    // a raster-event frame additionally replays writes at their dot position.
    bus.begin_render_frame();
    bus.begin_render_raster();
    {
        const Ppu::ScanlineState* origin =
            use_history ? bus.scanline_state_for_render(0) : nullptr;
        const int base_y = origin ? origin->scroll_y : ppu.scroll_y();
        // A9 p.37: $2000.D2 (V W SEQ) selects the background page bit -
        // HCOOR6 (D0) for the horizontal update sequence, VCOOR6 (D1) for
        // vertical.  Image evidence: the $201A VB0S selector-1 titles
        // (F22, VANGUARD, FRONTLINE GALLOP) keep the complete map on page 0
        // and leave page 1 blanked, so they need HCOOR6; the VB0S 4/5/6
        // titles keep their content on page 1 and must keep VCOOR6.
        const unsigned control = origin ? origin->control : ppu.control();
        const bool vb0s_selector1 = (ppu.read_extended(10) & 0x07) == 1;
        const unsigned base_page_y =
            (vb0s_selector1 && (control & 0x04) == 0)
                ? static_cast<unsigned>(control & 0x01)
                : static_cast<unsigned>((control >> 1) & 0x01);
        bus.set_background_frame_origin(base_y, base_page_y);
    }
    // Keep the large line cache off the thread-local storage block.  A
    // ~320 KiB thread_local object makes SDL_CreateThread fail with
    // "Couldn't create audio thread" before any audio device is opened.
    static thread_local std::unique_ptr<RenderByteCache> byte_cache =
        std::make_unique<RenderByteCache>();
    const auto vread = [&](std::uint16_t address, bool type34 = false,
                           std::uint8_t va34 = 0,
                           MachineBus::VideoFetch fetch =
                               MachineBus::VideoFetch::background,
                           std::uint8_t eva = 0) -> std::uint8_t {
        if (raster_events)
            return bus.ppu_vram_read(address, type34, va34, false, fetch, eva);
        // The byte cache is only used for ordinary Type 1 reads; Type 2/3/4
        // addressing and non-background fetch classes need the real path.
        if (type34 || fetch != MachineBus::VideoFetch::background)
            return bus.ppu_vram_read(address, type34, va34, false, fetch, eva);
        return byte_cache->read(bus, address, type34, va34);
    };
    struct BgLatch {
        bool valid{false}, mode16{false};
        unsigned fetch_x{0}, fetch_col{0}, row{0};
        std::uint8_t tile{0}, attr{0}, color_set{0};
        std::uint8_t lo0{0}, hi0{0}, lo1{0}, hi1{0};
    };
    BgLatch bg_latch;
    for (unsigned y=0;y<240;++y) {
        bg_latch.valid = false;
        const Ppu::ScanlineState* line_state =
            use_history ? bus.scanline_state_for_render(y) : nullptr;
        if (line_state) bus.apply_render_scanline_state(*line_state);
        bus.apply_render_vram_line(static_cast<std::uint16_t>(y));
        bus.apply_render_raster_line(static_cast<std::uint16_t>(y));
        byte_cache->next_line();

        auto mask=ppu.mask();
        const auto backdrop=color_for(ppu,0);
        if (!raster_events) {
            for (unsigned x=0;x<256;++x) put_pixel(frame,x,y,backdrop);
            if (!(mask&0x08)) continue;
        }
        for (unsigned x=0;x<256;++x) {
            if (raster_events) {
                bus.apply_render_raster_pixel(static_cast<std::uint16_t>(y), x);
                mask=ppu.mask();
                if (!(mask&0x08)) {
                    bg_latch.valid=false;
                    put_pixel(frame,x,y,color_for(ppu,0));
                    continue;
                }
            }
            if (x<8 && !(mask&0x02)) {
                if (raster_events) put_pixel(frame,x,y,color_for(ppu,0));
                continue;
            }
            // A9 background fetch pipeline.  The display origin comes from
            // the current PPU state ($2000 pages, $2005 fine/coarse
            // coordinates, $4106 one-page/HV mode) or from a completed $2006
            // origin write.  Nametable, attribute and pattern bytes are
            // fetched once per 8-pixel tile and held in the latch; pixels in
            // that tile decode the latched bytes.  Raster writes are applied
            // before the tile-boundary fetch, so they cannot retroactively
            // change bytes already latched for the current tile.
            int boundary_origin_x;
            if (bus.has_background_scroll_override() &&
                bus.background_scroll_override_x_from_address()) {
                boundary_origin_x = bus.background_scroll_override_x();
            } else {
                boundary_origin_x = ppu.scroll_x();
                if ((bus.bank_register(0x4106) & 2) == 0)
                    boundary_origin_x +=
                        static_cast<int>((ppu.control() & 0x01) << 8);
            }
            const bool tile_boundary =
                (((x + static_cast<unsigned>(boundary_origin_x)) & 7u) == 0);
            if (tile_boundary || !bg_latch.valid) {
                const auto ctrl=ppu.control();
                const auto ext0=ppu.extended_mode0();
                const auto ext1=ppu.extended_mode1();
                const auto mode=bus.bank_register(0x4106);
                const bool bg16=(ext0&0x02)!=0;
                const unsigned pattern_base=
                    (ext0&0x10)?0u:((ctrl&0x10)?0x1000u:0u);
                const bool one_page=(mode&2)!=0;
                const bool hv_mode=(mode&1)!=0;
                int origin_x=0;                 // linear; a tile row is 256 px
                int start_y=0;                  // frame-start origin row*8+fine
                int anchor_y=0;                 // line at which the origin applies
                unsigned page_y_base=0;         // VCOOR6 ($2000.D1 / $2006.AD11)
                if (bus.has_background_scroll_override()) {
                    if (bus.background_scroll_override_x_from_address()) {
                        origin_x=bus.background_scroll_override_x();
                    } else {
                        // A later $2005/$2000 only re-installs the horizontal
                        // bits; the $2006 vertical origin keeps advancing.
                        origin_x=ppu.scroll_x();
                        if (!one_page)
                            origin_x += static_cast<int>((ctrl & 0x01) << 8);
                    }
                    start_y=bus.background_scroll_override_y();
                    anchor_y=bus.background_scroll_override_anchor();
                    page_y_base=static_cast<unsigned>(
                        bus.background_scroll_override_page_y());
                } else {
                    origin_x=ppu.scroll_x();
                    // Mid-frame $2005 vertical writes do not move the current
                    // frame: FCEUX only installs TempAddr & 0x041f while
                    // rendering, so the vertical origin stays at the
                    // frame-start scroll and advances one line at a time.
                    start_y=bus.background_frame_base_y();
                    if (!one_page) {
                        origin_x += static_cast<int>((ctrl & 0x01) << 8);
                        page_y_base=bus.background_frame_base_page_y();
                    }
                }
                const auto vy=vertical_rows(start_y>>3, start_y&7,
                                            static_cast<int>(y)-anchor_y);
                const unsigned tile_y=vy.tile_row;
                unsigned eff_x=0,page=0,table=0;
                if (one_page) {
                    page=mode&1; table=0x2000+page*0x400;
                    eff_x=(x+origin_x)&0xFF;
                } else if (hv_mode) {
                    eff_x=(x+origin_x)&0xFF;
                    page=(page_y_base ^ vy.toggles)&1; table=0x2000+page*0x800;
                } else {
                    eff_x=(x+origin_x)&0x1FF;
                    page=(eff_x>>8)&1; table=0x2000+page*0x400;
                }
                const unsigned tile_x=(eff_x&0xFF)>>3;
                const unsigned vector_addr=table+tile_y*32+tile_x;
                bg_latch.fetch_x=x;
                bg_latch.fetch_col=eff_x&7u;
                bg_latch.row=vy.fine_row;
                bg_latch.mode16=bg16;
                bg_latch.tile=vread(
                    static_cast<std::uint16_t>(0x2000|vector_addr));
                const auto attr_addr=static_cast<std::uint16_t>(
                    0x2000 | (table & 0x0C00u) | 0x03C0u |
                    ((tile_y>>2)*8u) | (tile_x>>2));
                bg_latch.attr=vread(attr_addr);
                const unsigned shift=((tile_y&2u)<<1)|(tile_x&2u);
                bg_latch.color_set=(bg_latch.attr>>shift)&3u;
                const unsigned bg_eva =
                    (((ext1 & 0x01) ? (mode & 0x01)
                                    : ((ppu.read_extended(8) >> 3) & 0x01)) << 2) |
                    bg_latch.color_set;
                // A9 p21/p22 ($2010 D6 V16BEN): the two row-plane groups of
                // a character are stored either sequentially (V16BEN=0, the
                // 8-byte groups are contiguous) or byte-interleaved
                // (V16BEN=1, even/odd bytes within each 16-byte half).
                const bool v16ben=(ext0 & 0x40) != 0;
                const unsigned row_off=
                    v16ben ? 2u*bg_latch.row : bg_latch.row;
                const unsigned plane_gap=v16ben ? 1u : 8u;
                if (bg16) {
                    const unsigned a=pattern_base+bg_latch.tile*16u+row_off;
                    bg_latch.lo0=vread(a,true,0,MachineBus::VideoFetch::background,bg_eva);
                    bg_latch.hi0=vread(a+plane_gap,true,0,MachineBus::VideoFetch::background,bg_eva);
                    bg_latch.lo1=vread(a,true,1,MachineBus::VideoFetch::background,bg_eva);
                    bg_latch.hi1=vread(a+plane_gap,true,1,MachineBus::VideoFetch::background,bg_eva);
                } else {
                    const unsigned a=pattern_base+bg_latch.tile*16u+row_off;
                    bg_latch.lo0=vread(a,false,0,MachineBus::VideoFetch::background,bg_eva);
                    bg_latch.hi0=vread(a+plane_gap,false,0,MachineBus::VideoFetch::background,bg_eva);
                    bg_latch.lo1=bg_latch.hi1=0;
                }
                bg_latch.valid=true;
            }
            const unsigned col=
                (bg_latch.fetch_col + (x - bg_latch.fetch_x)) & 7u;
            unsigned pixel=0,palette_index=0;
            if (bg_latch.mode16) {
                palette_index=a9_bg_index(bg_latch.lo0,bg_latch.hi0,
                                           bg_latch.lo1,bg_latch.hi1,
                                           bg_latch.color_set,7u-col);
                pixel=((bg_latch.lo0|bg_latch.hi0|bg_latch.lo1|bg_latch.hi1)>>(7u-col))&1u;
            } else {
                const unsigned b=7u-col;
                pixel=bit(bg_latch.lo0,b)|(bit(bg_latch.hi0,b)<<1);
                palette_index=(bg_latch.color_set<<2)|pixel;
            }
            // A9 p.7 note 2 / p.19: pattern pixel 0 is transparent and
            // always draws $3F00, independent of the attribute color set.
            if (pixel==0) // A9 p.7/p.19: BG pixel 0 is transparent ($3F00)
                palette_index=0;
            bg_opaque[y*256+x]=(pixel!=0);
            put_pixel(frame,x,y,color_for(ppu,palette_index));
        }
    }
    bus.end_render_frame();
    bus.apply_render_scanline_state(live_state);

    // Sprite evaluation is per scanline, so OAM and bank-register changes
    // captured during the frame are honored. Sprite pattern reads use the
    // completed frame's VRAM contents, matching the reference renderer.
    for (unsigned y=0;y<240;++y) {
        const Ppu::ScanlineState* line_state =
            use_history ? bus.scanline_state_for_render(y) : nullptr;
        if (line_state) bus.apply_render_scanline_state(*line_state);
        byte_cache->next_line();
        const auto line_ctrl=ppu.control();
        const auto line_mask=ppu.mask();
        if (!raster_events && !(line_mask&0x10)) continue;
        const unsigned line_height=(line_ctrl&0x20)?16:8;
        std::array<bool,64> active{};
        unsigned active_count=0;
        for (unsigned s=0;s<64;++s) {
            // Python renderer uses the VT18 visible sprite coordinate Y+1.
            const unsigned top=static_cast<unsigned>(ppu.oam_byte(s*4)) + 1;
            if (top<=y && y<std::min(240u,top+line_height)) {
                if (active_count<8) active[s]=true;
                ++active_count;
            }
        }
        // WP3: the default paints sprites 63..0 (later = lower index wins),
        // which lets a higher-index sprite show through where a lower-index
        // behind-BG sprite should hide it.  "first-opaque" walks 0..63 and
        // claims each pixel once.
        constexpr bool first_opaque = true; // lowest opaque sprite wins
        std::array<bool,256> sprite_claimed{};
        for (unsigned iter=0;iter<64;++iter) {
            const unsigned sprite = first_opaque ? iter : 63u - iter;
            if (!active[sprite]) continue;
            // Restore the scanline snapshot and replay independently for this
            // sprite. OAM priority is 63..0 while sprite X is not monotonic.
            if (line_state) bus.apply_render_scanline_state(*line_state);
            if (raster_events) {
                bus.reset_render_raster_sprite_line(
                    static_cast<std::uint16_t>(y));
                bus.apply_render_raster_sprite_chr_line(
                    static_cast<std::uint16_t>(y));
            }
            const auto ctrl=ppu.control();
            auto mask=ppu.mask();
            const auto ext0=ppu.extended_mode0();
            if (!raster_events && !(mask&0x10)) continue;
            const unsigned base=sprite*4;
            const auto sy_oam=ppu.oam_byte(base);
            const auto tile=ppu.oam_byte(base+1);
            const auto attr=ppu.oam_byte(base+2);
            const auto sx_oam=ppu.oam_byte(base+3);
            bool sprite16colors=false, sprite16pixels=false;
            if (ext0 & 0x04) {
                if (ext0 & 0x01) {
                    sprite16pixels = true;
                } else if (!(ext0 & 0x20)) {
                    sprite16colors = true;
                } else if (attr & 0x10) {
                    sprite16pixels = true;
                } else {
                    sprite16colors = true;
                }
            }
            const unsigned height=(ctrl&0x20)?16:8;
            const unsigned width=sprite16pixels?16:8;
            // A9 p21/p22/p39: V16BEN selects the sequential (0) vs
            // byte-interleaved (1) row-plane layout for all character
            // data, 4-colour and 16-colour alike.
            const bool v16ben=(ext0 & 0x40) != 0;
            const unsigned row=y-(static_cast<unsigned>(sy_oam) + 1);
            constexpr unsigned vertical_flip_mask = 0x80;
            constexpr unsigned horizontal_flip_mask = 0x40;
            const unsigned source_row=(attr&vertical_flip_mask)?height-1-row:row;
            unsigned pattern_base_sprite=0,pattern_tile=tile;
            unsigned pattern_address=0;
            const bool sprite_ext=(ext0 & 0x08) != 0;
            const std::uint8_t sprite_eva =
                static_cast<std::uint8_t>((attr >> 2) & 0x07);
            // A9 p12 Table A3 Types 3/4 route OA4 from VA34, so 16-colour
            // and 16-pixel characters are split into va34=0/1 planes.
            // A 16x8 char is 32 bytes and a 16x16 char is 64 bytes
            // (A9 p50 note 4 gives the sizes, not the plane split).
            const bool sprite_type34 = sprite16colors || sprite16pixels;
            if (sprite16pixels) {
                pattern_base_sprite=sprite_ext?0u:((ctrl&0x08)?0x1000u:0u);
                // The Type 3/4 (16-bit) addressing doubles the character
                // address, so the stride in the unshifted address space is
                // half the physical size: width*height/8.  A9 p50 note 4
                // gives the 32/64-byte character sizes; the shift itself is
                // Table A3.
                const unsigned tile_bytes=width*height/8;
                pattern_address=pattern_base_sprite+tile*tile_bytes+
                                source_row*(width/8);
            } else if (height==16) {
                pattern_base_sprite=sprite_ext?0u:static_cast<unsigned>((tile&1)*0x1000);
                pattern_tile=(tile&0xFE)+source_row/8;
            } else {
                pattern_base_sprite=sprite_ext?0u:((ctrl&0x08)?0x1000u:0u);
            }
            for (unsigned col=0;col<width;++col) {
                const unsigned x=static_cast<unsigned>(sx_oam)+col;
                if (x>=256) continue;
                if (raster_events) {
                    bus.apply_render_raster_sprite_pixel(
                        static_cast<std::uint16_t>(y), x);
                    mask = ppu.mask();
                }
                if (!(mask&0x10) || (x<8 && !(mask&0x04))) continue;
                const unsigned source_col=(attr&horizontal_flip_mask)?width-1-col:col;
                unsigned pixel=0,palette_index=0;
                if (sprite16colors) {
                    const unsigned a=pattern_base_sprite+
                        pattern_tile*16+
                        (v16ben?2u*(source_row&7):(source_row&7));
                    const auto gap=v16ben?1u:8u;
                    const auto lo0=vread(a,true,0,MachineBus::VideoFetch::sprite,sprite_eva);
                    const auto hi0=vread(a+gap,true,0,MachineBus::VideoFetch::sprite,sprite_eva);
                    const auto lo1=vread(a,true,1,MachineBus::VideoFetch::sprite,sprite_eva);
                    const auto hi1=vread(a+gap,true,1,MachineBus::VideoFetch::sprite,sprite_eva);
                    const unsigned b=7-source_col;
                    pixel=((lo0|hi0|lo1|hi1)>>b)&1;
                    palette_index=a9_sprite_index(lo0,hi0,lo1,hi1,attr,b);
                } else if (sprite16pixels) {
                    // 16-pixel (16x8 / 16x16) 4-colour sprites use the
                    // Type 3/4 16-bit address split.  INFERENCE (NESdev
                    // VT02+ layout): with V16BEN=0 the left 8-pixel half
                    // uses planes 0/1 (va34=0) and the right half planes
                    // 2/3 (va34=1); within a half the two bit planes are
                    // at row and row+8.  The column half must not be added
                    // to the byte offset.  V16BEN=1 keeps the earlier
                    // byte-interleaved variant (A9 p21/p22): the half
                    // selects the next byte and va34 splits the planes.
                    const unsigned b=7-(source_col&7);
                    unsigned a=0, va=0, gap=0;
                    if (v16ben) {
                        a=pattern_address+(source_col>>3);
                        va=0;
                        gap=0;
                    } else {
                        a=pattern_base_sprite+
                          tile*(width*height/8)+source_row;
                        va=(source_col>>3)&1u;
                        gap=8;
                    }
                    const auto lo=vread(a,sprite_type34,va,
                                        MachineBus::VideoFetch::sprite,sprite_eva);
                    const auto hi=vread(a+gap,sprite_type34,
                                        v16ben?1u:va,
                                        MachineBus::VideoFetch::sprite,sprite_eva);
                    pixel=bit(lo,b)|(bit(hi,b)<<1);
                    palette_index=0x10+((attr&3)<<2)+pixel;
                } else {
                    const unsigned a=pattern_base_sprite+
                        pattern_tile*16+
                        (v16ben?2u*(source_row&7):(source_row&7));
                    const auto lo=vread(a,false,0,MachineBus::VideoFetch::sprite,sprite_eva);
                    const auto hi=vread(a+(v16ben?1u:8u),false,0,
                                        MachineBus::VideoFetch::sprite,sprite_eva);
                    const unsigned b=7-source_col;
                    pixel=bit(lo,b)|(bit(hi,b)<<1);
                    palette_index=0x10+((attr&3)<<2)+pixel;
                }
                if (!pixel) continue;
                if (first_opaque) {
                    if (sprite_claimed[x]) continue;
                    sprite_claimed[x] = true;
                    if ((attr&0x20) && bg_opaque[y*256+x]) continue;
                } else if ((attr&0x20) && bg_opaque[y*256+x]) {
                    continue;
                }
                put_pixel(frame,x,y,color_for(ppu,palette_index));
            }
        }
    }
    bus.apply_render_scanline_state(live_state);
    return frame;
}

} // namespace cvt
