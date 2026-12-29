#include "machine_bus.hpp"
#include "renderer.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <vector>

static void test_scanline_bank_history() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0x0000]=0x80;       // bank 0, tile row 0
    flash[0x0802]=0x80;       // bank 2, tile row 2
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().set_vram_byte(0x3C0,0);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.tick(114);            // line 1 captures bank 0
    bus.write(0x2016,0x02);   // switch background pattern bank to 2
    bus.tick(114);            // line 2 captures bank 2
    bus.tick(114u*260u);      // complete frame and begin next frame
    assert(bus.ppu().frame()==1);
    assert(bus.has_scanline_history());
    assert(!bus.scanline_history_static());
    const auto frame=cvt::Renderer::render_frame(bus);
    assert(frame[0]==0x3C && frame[1]==0xBE && frame[2]==0xFF);
    const auto line2=(2u*256u)*3u;
    assert(frame[line2]==0x3C && frame[line2+1]==0xBE && frame[line2+2]==0xFF);
}

static void test_vram_journal_visibility_from_next_scanline() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80;           // tile 0 row 0 is opaque at x=0
    flash[17]=0x00;          // tile 1 row 1 is transparent
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0); // baseline nametable tile 0
    bus.ppu().set_vram_byte(0x3C0,0);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu_vram_write(0x2000,1); // visible-line write at line 0
    bus.ppu().tick(341u*262u);          // complete frame
    const auto frame=cvt::Renderer::render_frame(bus);
    assert(frame[0]==0x3C && frame[1]==0xBE && frame[2]==0xFF);
    const auto line1=256u*3u;
    assert(frame[line1]==0 && frame[line1+1]==0 && frame[line1+2]==0);
    assert(bus.ppu_vram_read(0x2000)==1); // rendering restored live VRAM
}


static void test_mid_scanline_register_event() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0xFF;
    flash[8]=0x00;
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().set_vram_byte(0x3C0,0);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu().tick(100);      // line 0, dot 100
    bus.write(0x2001,0x00);   // mid-line forced blank
    bus.ppu().tick(341u*262u);
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto at=[&](unsigned x){return x*3u;};
    assert(frame[at(50)]==0x3C && frame[at(50)+1]==0xBE && frame[at(50)+2]==0xFF);
    assert(frame[at(150)]==0 && frame[at(150)+1]==0 && frame[at(150)+2]==0);
}


static void test_a9_sprite_vertical_flip_order() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0xFF;   // tile 0 row 0 lo opaque
    flash[8]=0x00;
    cvt::MachineBus bus(flash);
    bus.ppu().set_oam_byte(0,0);
    bus.ppu().set_oam_byte(1,0);
    bus.ppu().set_oam_byte(2,0x80);
    bus.ppu().set_oam_byte(3,8);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(0x11,0x21);
    bus.ppu().write_register(1,0x10);
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto at=[&](unsigned x,unsigned y){return (y*256u+x)*3u;};
    assert(frame[at(8,1)]==0 && frame[at(8,1)+1]==0 && frame[at(8,1)+2]==0);
    assert(frame[at(8,8)]==0x3C && frame[at(8,8)+1]==0xBE && frame[at(8,8)+2]==0xFF);
}


static void test_mid_scanline_chr_bank_event_background() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0xFF;        // bank 0 tile 0 row 0 opaque
    flash[0x800]=0x00;    // bank 2 tile 0 row 0 transparent
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().set_vram_byte(0x3C0,0);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu().tick(100);
    bus.write(0x2016,2); // background bank 0 -> 2 at dot 100
    bus.ppu().tick(341u*262u);
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto at=[&](unsigned x){return x*3u;};
    assert(frame[at(50)]==0x3C && frame[at(50)+1]==0xBE && frame[at(50)+2]==0xFF);
    assert(frame[at(150)]==0 && frame[at(150)+1]==0 && frame[at(150)+2]==0);
}

// The custom-image handshake selects the stock-NES mapper CHR latch: the
// mapper's window is sampled once per scanline, so a bank/window write made
// while a line is displayed applies to that whole line, while an HBlank write
// waits for the next line.  Background slots 0/1 come from extended(6) as an
// even bank pair, so slot 0 is bank 0 (flash $0000) or bank 2 (flash $0800).
// Stock-NES sprite-0 hit ($2002.D6), opt-in from the custom handshake: set
// on the scanlines where OAM sprite 0 has an opaque pixel, cleared by a $2002
// read and at the pre-render line.
// The custom image uses $2010-$2017 as mapper CHR-bank registers, so their
// A9 display-mode bits must not be interpreted there.
// A visible-period CHR burst owns the whole scanline, including its HBlank
// tail; a burst whose first write is in HBlank waits for the next line.
static void test_v16ben0_16pixel_sprite_uses_half_planes() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    // 16x8 4-colour (Type 3/4) character at sprite pattern base $1000,
    // tile 0.  INFERENCE (NESdev VT02+ layout): the left half uses planes
    // 0/1 (va34=0) and the right half planes 2/3 (va34=1); within a half
    // the planes are at row and row+8.  The column half must not shift the
    // byte offset.
    for (unsigned r=0;r<8;++r) {
        flash[0x00+r]=0xFF; // left  half plane 0 -> pixel 1
        flash[0x08+r]=0x00; // left  half plane 1
        flash[0x10+r]=0x00; // right half plane 0
        flash[0x18+r]=0xFF; // right half plane 1 -> pixel 2
    }
    cvt::MachineBus bus(flash);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(0x11,0x21); // pixel 1 -> 3C BE FF
    bus.ppu().set_palette_byte(0x12,0x16); // pixel 2 -> DB 28 00
    bus.ppu().write_register(0,0x08);      // sprite pattern base $1000
    bus.ppu().write_register(1,0x10);      // sprites on, background off
    bus.write(0x2010,0x05);                // 16-pixel sprite, V16BEN=0
    bus.ppu().set_oam_byte(0,0);           // top = 1
    bus.ppu().set_oam_byte(1,0);           // tile 0
    bus.ppu().set_oam_byte(2,0);           // attr 0 (palette 0, no flips)
    bus.ppu().set_oam_byte(3,8);           // x = 8
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto at=[&](unsigned x,unsigned y){return (y*256u+x)*3u;};
    for (unsigned x=8;x<16;++x) {
        assert(frame[at(x,1)]==0x3C && frame[at(x,1)+1]==0xBE &&
               frame[at(x,1)+2]==0xFF);
    }
    for (unsigned x=16;x<24;++x) {
        assert(frame[at(x,1)]==0xDB && frame[at(x,1)+1]==0x28 &&
               frame[at(x,1)+2]==0x00);
    }
}

static void test_mid_scanline_chr_bank_event_sprite() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0xFF;
    flash[0x800]=0x00;
    cvt::MachineBus bus(flash);
    bus.ppu().set_oam_byte(0,0);
    bus.ppu().set_oam_byte(1,0);
    bus.ppu().set_oam_byte(2,0);
    bus.ppu().set_oam_byte(3,8);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(0x11,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x14);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu().tick(12);
    bus.write(0x2016,2);
    bus.ppu().tick(341u*262u);
    bus.begin_render_raster();
    bus.reset_render_raster_sprite_line(0);
    bus.apply_render_raster_sprite_pixel(0,12);
    assert(bus.ppu().read_extended(6) == 2);
}


static void test_sprite_pattern_uses_line_snapshot() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0xFF;      // bank 0 tile 0 row 0 opaque
    flash[0x800]=0x00;  // bank 2 tile 0 row 0 transparent
    cvt::MachineBus bus(flash);
    for (unsigned i=0;i<64;++i)
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4),0xFF);
    bus.ppu().set_oam_byte(0,0);
    bus.ppu().set_oam_byte(1,0);
    bus.ppu().set_oam_byte(2,0);
    bus.ppu().set_oam_byte(3,8);    // sprite 0, left
    bus.ppu().set_oam_byte(252,0);
    bus.ppu().set_oam_byte(253,0);
    bus.ppu().set_oam_byte(254,0);
    bus.ppu().set_oam_byte(255,40); // sprite 63, right
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(0x11,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x10); // sprites only
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu().tick(341+20); // line 1, dot 20
    bus.write(0x2016,2);    // bank 2 at dot 20
    bus.ppu().tick(341u*262u-(341+20));
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto at=[&](unsigned x,unsigned y){return (y*256u+x)*3u;};
    // Both sprites use the bank active when the line was sampled; a bank
    // write during the visible line must not affect either sprite fetch.
    assert(frame[at(8,1)]==0x3C && frame[at(8,1)+1]==0xBE && frame[at(8,1)+2]==0xFF);
    assert(frame[at(40,1)]==0x3C && frame[at(40,1)+1]==0xBE && frame[at(40,1)+2]==0xFF);
}


static void test_sprite_mask_events_are_pixel_effective() {
    // Sprite enable at line 1 dot 7: pixel x=8 must use the replayed mask.
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,8);
        bus.ppu().write_register(0,0);
        bus.ppu().write_register(1,0x00); // both layers disabled at line start
        bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
            bus.bank_register(0x4105),bus.bank_register(0x4106));
        bus.ppu().tick(341+7);             // line 1, dot 7
        bus.write(0x2001,0x10);           // enable sprites for x>=7
        bus.ppu().tick(341u*262u);
        const auto f=cvt::Renderer::render_frame(bus);
        assert(f[(1u*256u+8u)*3u]==0x3C);
    }
    // Sprite left-edge unclip at line 1 dot 1 for a sprite at x=0.
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,0);
        bus.ppu().write_register(0,0);
        bus.ppu().write_register(1,0x10); // sprites enabled, left clipped
        bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
            bus.bank_register(0x4105),bus.bank_register(0x4106));
        bus.ppu().tick(341+1);             // line 1, dot 1
        bus.write(0x2001,0x14);           // unclip the left edge for x>=1
        bus.ppu().tick(341u*262u);
        const auto f=cvt::Renderer::render_frame(bus);
        assert(f[(1u*256u+0u)*3u]==0);
        assert(f[(1u*256u+1u)*3u]==0x3C);
    }
}

static void set_bg_tile_row(std::vector<std::uint8_t>& flash,
                            unsigned tile, unsigned row,
                            std::uint8_t lo, std::uint8_t hi = 0) {
    flash[tile*16u + row] = lo;
    flash[tile*16u + 8u + row] = hi;
}

static void test_background_2006_redirect_at_tile_boundary() {
    // A completed $2006 write redirects the remaining tile fetches of the
    // current line and becomes the anchored display origin for later lines.
    // Row 0 is opaque, row 23 is transparent, so the redirect is visible as a
    // transparent pixel at x=64.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,2,1,0xFF); // opaque row-0 tile
    set_bg_tile_row(flash,2,0,0xFF); // and its fine row 0 for the anchor test
    set_bg_tile_row(flash,1,1,0x00); // transparent row-23 tile
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(7,2);        // row 0, col 7 opaque
    bus.ppu().set_vram_byte(8,2);        // row 0, col 8 opaque
    bus.ppu().set_vram_byte(23*32+8,1);  // row 23, col 8 transparent
    bus.ppu().set_vram_byte(24*32+8,2);  // row 24, col 8 opaque (old anchor)
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+61);             // line 1, dot 61
    bus.write(0x2006,0x22);
    bus.write(0x2006,0xE0);              // $22E0: coarse Y=23, X=0
    bus.ppu().tick(341u*262u);
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(1u*256u+63u)*3u]==0x3C);   // pre-write tile stays latched
    assert(f[(1u*256u+64u)*3u]==0);      // next fetch uses row 23
    assert(f[(2u*256u+64u)*3u]==0);      // anchored origin continues on line 2
}

static void test_background_2005_scroll_changes_address_sequence() {
    // A mid-line $2005 write changes the background address sequence from the
    // following scanline (the scanline snapshot latches it).  The current
    // line keeps the origin it started with.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,0,1,0xFF); // opaque default
    set_bg_tile_row(flash,1,1,0x00); // transparent target
    cvt::MachineBus bus(flash);
    for (unsigned x=0;x<32;++x) bus.ppu().set_vram_byte(x,0);
    bus.ppu().set_vram_byte(7,0);   // pre-write tile at x=56..63
    bus.ppu().set_vram_byte(12,1);  // post-write tile at x=64..71
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+61);          // line 1, dot 61
    bus.write(0x2005,32);           // scroll X = 32, first $2005 byte
    bus.ppu().tick(341u*262u);
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(1u*256u+63u)*3u]==0x3C);   // current line keeps old scroll
    assert(f[(1u*256u+64u)*3u]==0x3C);
    assert(f[(2u*256u+64u)*3u]==0);      // following line uses scroll X=32
}

static void test_background_2000_nametable_change() {
    // A mid-line $2000 write switches the background page from the following
    // scanline; the current line keeps the page it started with.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,0,1,0xFF);
    set_bg_tile_row(flash,1,1,0x00);
    set_bg_tile_row(flash,2,1,0xFF);
    set_bg_tile_row(flash,2,2,0xFF); // page 1 tile row 2 on the next line
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(7,0);        // page 0, col 7 opaque
    bus.ppu().set_vram_byte(8,1);        // page 0, col 8 transparent
    bus.ppu().set_vram_byte(0x400+8,2);  // page 1, col 8 opaque
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+61);          // line 1, dot 61
    bus.write(0x2000,1);            // horizontal page 1
    bus.ppu().tick(341u*262u);
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(1u*256u+63u)*3u]==0x3C);   // current line stays on page 0
    assert(f[(1u*256u+64u)*3u]==0);      // page 0 col 8 is transparent
    assert(f[(2u*256u+64u)*3u]==0x3C);   // following line uses page 1
}

// A9 p.19/p.20: a background page is 32x30 patterns (960 bytes) with the
// attribute table at 0x3C0-0x3FF, so the vertical position wraps every 240
// lines, not every 256.  In vertical-scrolling mode the wrap toggles the AD11
// page bit.  Treating Y as a linear 9-bit value sampled tile rows 30/31 (the
// attribute bytes) for 16 lines and delayed the page flip to line 17, which
// displaced SMB3's world map by 16 scanlines and made the player marker sit
// above its tile.
static void test_vertical_page_wraps_every_30_rows() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    set_bg_tile_row(flash, 1, 7, 0xFF, 0x00); // colour 1, fine row 7
    set_bg_tile_row(flash, 2, 0, 0x00, 0xFF); // colour 2, fine row 0
    cvt::MachineBus bus(flash);
    for (unsigned i = 0; i < 32; ++i) {
        bus.ppu().set_vram_byte(29u * 32u + i, 1);      // page 0, row 29
        bus.ppu().set_vram_byte(0x400u + i, 2);         // page 1, row 0
        bus.ppu().set_vram_byte(0x3C0u + i, 0);         // attributes
    }
    bus.ppu().set_palette_byte(0, 0x0F);
    bus.ppu().set_palette_byte(1, 0x21);
    bus.ppu().set_palette_byte(2, 0x16);
    bus.write(0x4106, 1);            // vertical scrolling: pages $2000/$2800
    bus.ppu().write_register(0, 0x00); // background table 0, base page 0
    bus.ppu().write_register(1, 0x0A);
    bus.ppu().write_register(5, 0);    // $2005 X
    bus.ppu().write_register(5, 239);  // $2005 Y -> coarse 29, fine 7
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105),
                               bus.bank_register(0x4106));
    bus.ppu().tick(341u * 262u);
    bus.ppu().tick(341u * 262u);
    const auto frame = cvt::Renderer::render_frame(bus);
    // Line 0 is the last line of page 0 row 29: colour 1.
    assert(frame[0] == 0x3C && frame[1] == 0xBE && frame[2] == 0xFF);
    // Line 1 has wrapped 30 rows: page 1 row 0, colour 2.  The old linear-Y
    // model read page 0 row 30 here, i.e. the attribute table.
    const auto p1 = (1u * 256u) * 3u;
    assert(frame[p1] == 0xDB && frame[p1 + 1] == 0x28 && frame[p1 + 2] == 0x00);
}

static void test_horizontal_mode_wraps_rows_at_240() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    for (unsigned row = 4; row < 8; ++row)
        set_bg_tile_row(flash, 1, row, 0xFF, 0x00); // colour 1, rows 4..7
    set_bg_tile_row(flash, 2, 0, 0x00, 0xFF);       // colour 2, fine row 0
    cvt::MachineBus bus(flash);
    for (unsigned i = 0; i < 32; ++i) {
        bus.ppu().set_vram_byte(0u * 32u + i, 2);       // row 0
        bus.ppu().set_vram_byte(29u * 32u + i, 1);      // row 29
        bus.ppu().set_vram_byte(0x3C0u + i, 0);
    }
    bus.ppu().set_palette_byte(0, 0x0F);
    bus.ppu().set_palette_byte(1, 0x21);
    bus.ppu().set_palette_byte(2, 0x16);
    bus.write(0x4106, 0);            // horizontal scrolling
    bus.ppu().write_register(0, 0x00);
    bus.ppu().write_register(1, 0x0A);
    bus.ppu().write_register(5, 0);
    bus.ppu().write_register(5, 236); // coarse 29, fine 4
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105),
                               bus.bank_register(0x4106));
    bus.ppu().tick(341u * 262u);
    bus.ppu().tick(341u * 262u);
    const auto frame = cvt::Renderer::render_frame(bus);
    // Lines 0..3 finish row 29 (colour 1).
    assert(frame[0] == 0x3C);
    assert(frame[(3u * 256u) * 3u] == 0x3C);
    // Line 4 wraps to row 0 (colour 2); the old model read row 30 attributes.
    const auto p4 = (4u * 256u) * 3u;
    assert(frame[p4] == 0xDB && frame[p4 + 1] == 0x28 && frame[p4 + 2] == 0x00);
}

static void test_background_midtile_bank_not_retroactive() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,0,1,0xFF); // opaque bank 0
    set_bg_tile_row(flash,1,1,0x00); // transparent bank 2
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0); bus.ppu().set_vram_byte(3,1);
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+4);           // line 1, dot 4: inside the first tile
    bus.write(0x2016,2);            // switch background pattern bank
    bus.ppu().tick(341u*262u);
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(1u*256u+5u)*3u]==0x3C); // latched bank 0 for x<8
    assert(f[(1u*256u+8u)*3u]==0);    // next tile uses bank 2
}


static void test_background_2006_hblank_anchors_next_line() {
    // A completed $2006 write in line 0 horizontal blank becomes the origin
    // for line 1.  With row 0 opaque and row 1 transparent, line 8 must still
    // be in row 0 if the origin is anchored to line 1 rather than line 0.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,0,7,0xFF); // row 0 pattern row 7 opaque
    set_bg_tile_row(flash,0,0,0x00); // row 1 pattern row 0 transparent
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);   // row 0, col 0
    bus.ppu().set_vram_byte(32,0);  // row 1, col 0
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);     // warm-up frame 1
    bus.ppu().tick(341u*262u);     // warm-up frame 2; target frame starts
    bus.ppu().tick(300);           // target line 0, horizontal blank
    bus.write(0x2006,0x00);
    bus.write(0x2006,0x00);        // $0000: coarse Y=0, X=0, XRC=0, AD12=0
    bus.ppu().tick(41u + 341u*8u); // target line 8, dot 0
    bus.ppu().tick(341u*262u - (41u + 341u*8u));
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(8u*256u+0u)*3u]==0x3C);
}


static void test_background_2006_fine_y_alias_bits() {
    // A9 p.38: VSCROL2 comes from $2006 D5/XRC and VSCROL1 from D4/AD12.
    // VSCROL3 comes from the $2005 vertical byte captured at completion.
    for (unsigned xrc = 0; xrc < 2; ++xrc) {
        for (unsigned ad12 = 0; ad12 < 2; ++ad12) {
            const unsigned fine_y = 4u | (xrc << 1) | ad12;
            std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
            set_bg_tile_row(flash,0,fine_y,0xFF);
            cvt::MachineBus bus(flash);
            bus.ppu().set_vram_byte(8,0); // row 0, col 8
            bus.ppu().set_palette_byte(0,0x0F);
            bus.ppu().set_palette_byte(1,0x21);
            bus.ppu().write_register(0,0);
            bus.ppu().write_register(1,0x0A);
            bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
                bus.bank_register(0x4105),bus.bank_register(0x4106));
            bus.ppu().tick(341u*262u);
            bus.ppu().tick(341u*262u);
            bus.ppu().tick(341+61);
            bus.write(0x2005,0); // fine/coarse X = 0
            bus.write(0x2005,4); // VSCROL3 = 1
            bus.write(0x2006,static_cast<std::uint8_t>((xrc<<5)|(ad12<<4)));
            bus.write(0x2006,0x00);
            bus.ppu().tick(341u*262u);
            const auto f=cvt::Renderer::render_frame(bus);
            assert(f[(1u*256u+64u)*3u]==0x3C);
        }
    }
}

static void test_background_2006_prior_line_uses_captured_scroll() {
    // The $2006 event on line 0 HBlank must retain the $2005 VSCROL3 value
    // from its completion time even though a later $2005 write leaves the
    // live PPU scroll at VSCROL3=0 when prior-line replay runs.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);
    bus.ppu().tick(341u*262u);
    bus.ppu().tick(300);              // target line 0 HBlank
    bus.write(0x2005,0);
    bus.write(0x2005,4);              // captured VSCROL3 = 1
    bus.write(0x2006,0x00);           // XRC=0, AD12=0
    bus.write(0x2006,0x00);
    bus.ppu().tick(341u - 300u + 100u); // line 1, dot 100
    bus.write(0x2005,0);
    bus.write(0x2005,0);              // later live scroll VSCROL3 = 0
    bus.ppu().tick(341u*262u - (341u - 300u + 100u));
    bus.begin_render_raster();
    bus.apply_render_raster_line(1);
    assert(bus.has_background_scroll_override());
    // coarse Y=0, fine Y=4 (VSCROL3).  The origin position is stored as
    // coarse*8+fine and the anchor line separately, so the 30-row wrap can be
    // applied from the anchor without encoding the page as a pixel offset.
    assert(bus.background_scroll_override_y()==4);
    assert(bus.background_scroll_override_anchor()==1);
}


static void test_background_2005_vertical_ignored_mid_frame() {
    // FCEUX installs only TempAddr & 0x041f (horizontal bits) while rendering,
    // so a mid-frame $2005 Y write moves the next frame, not the current one.
    // Row 0 is opaque for every fine row and row 2 is transparent; a vertical
    // write of Y=16 must not make line 2 sample row 2.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    for (unsigned row=0;row<8;++row)
        set_bg_tile_row(flash,1,row,0xFF); // row 0 tile fully opaque
    set_bg_tile_row(flash,2,0,0x00);       // row 2 tile transparent
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(8,1);          // nametable row 0, col 8
    bus.ppu().set_vram_byte(2*32+8,2);     // nametable row 2, col 8
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+61);      // line 1, visible dot 61
    bus.write(0x2005,0);         // X = 0
    bus.write(0x2005,16);        // Y = 16 (coarse row 2)
    bus.ppu().tick(341u*262u - (341u+61u));
    const auto f=cvt::Renderer::render_frame(bus);
    // Line 2 continues the frame-start origin (row 0 fine 2), not row 2.
    assert(f[(2u*256u+64u)*3u]==0x3C);
}

static void test_background_2006_vertical_survives_2005() {
    // A completed $2006 forces the full origin.  FCEUX's later $2005 write
    // only re-installs the horizontal bits; the vertical origin (coarse row 5
    // here) must keep advancing instead of reverting to the live scroll.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    for (unsigned row=0;row<8;++row)
        set_bg_tile_row(flash,1,row,0xFF); // row 0 tile fully opaque
    set_bg_tile_row(flash,2,0,0x00);       // row 5 tile transparent
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(8,1);          // nametable row 0, col 8
    bus.ppu().set_vram_byte(5*32+8,2);     // nametable row 5, col 8
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+61);      // line 1, visible dot 61
    bus.write(0x2006,0x00);
    bus.write(0x2006,0xA0);      // coarse Y=5, X=0
    bus.write(0x2005,0);         // later horizontal-only writes
    bus.write(0x2005,0);
    bus.ppu().tick(341u*262u - (341u+61u));
    const auto f=cvt::Renderer::render_frame(bus);
    // Line 2 is row 5 fine 0 (transparent), proving the $2006 vertical origin
    // was not discarded by the $2005 write.
    assert(f[(2u*256u+64u)*3u]==0);
}

static void test_background_2006_blanked_split_advances_on_enable() {
    // A $2006 completed during visible pixels with rendering off, followed by
    // a mask enable on the next scanline, is already one line advanced before
    // the first visible pixel (Nightshade's blanked HUD split).
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    set_bg_tile_row(flash,1,0,0x00);       // row 0 pattern row 0 transparent
    set_bg_tile_row(flash,1,2,0xFF);       // row 0 pattern row 2 opaque
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(8,1);          // nametable row 0, col 8
    bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*262u);   // warm-up frame 1
    bus.ppu().tick(341u*262u);   // warm-up frame 2; target frame starts
    bus.ppu().tick(341+50);      // line 1, visible dot 50
    bus.write(0x2001,0x00);      // rendering off for the split
    bus.ppu().tick(50);          // line 1, dot 100
    bus.write(0x2006,0x00);
    bus.write(0x2006,0x00);      // origin row 0, X=0
    bus.ppu().tick(341u+7u - 100u); // line 2, dot 7
    bus.write(0x2001,0x0A);      // enable on the following scanline
    bus.ppu().tick(341u*262u - (341u+7u));
    const auto f=cvt::Renderer::render_frame(bus);
    // Origin advanced two lines by line 2 -> pattern row 2 (opaque).
    assert(f[(2u*256u+64u)*3u]==0x3C);
}

static void test_vblank_nametable_write_is_in_completed_frame() {
    // The completed-frame render uses the frame-end VRAM as its baseline and
    // unwinds only visible-time writes.  A VBlank nametable write therefore
    // appears in the frame whose VBlank just ended, matching the Python
    // reference's frame-end model.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[16]=0xFF; // tile 1 row 0 opaque
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0, bus.bank_register(0x4100),
                               bus.bank_register(0x4105), bus.bank_register(0x4106));
    bus.ppu().tick(341u*240u);        // frame VBlank begins
    bus.ppu_vram_write(0x2000,1);     // tile 0 -> tile 1
    bus.ppu().tick(341u*22u);         // finish the frame and start the next
    const auto frame=cvt::Renderer::render_frame(bus);
    assert(frame[0]==0x3C && frame[1]==0xBE && frame[2]==0xFF);
}


static void test_forced_blank_nametable_write_is_line_timed() {
    // A tilemap copy made while rendering is disabled must still be replayed
    // at its write line, not exposed for the whole completed frame.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[16]=0xFF; flash[18]=0xFF; // tile 1 rows 0/2 opaque
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0); // tile 0 transparent
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().capture_scanline(0,bus.bank_register(0x4100),
        bus.bank_register(0x4105),bus.bank_register(0x4106));
    bus.ppu().tick(341u*100u);       // line 100
    bus.ppu().write_register(1,0x00); // forced blank
    bus.ppu_vram_write(0x2000 | 512,1); // line 130 tile row -> tile 1
    bus.ppu().tick(341u*20u);         // line 120
    bus.ppu().write_register(1,0x0A);
    bus.ppu().tick(341u*142u);        // finish frame
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[(50u*256u+0u)*3u]==0);   // before the copy
    assert(f[(130u*256u+0u)*3u]==0x3C); // after the copy
}


static void test_background_fetch_uses_effective_tile_boundary() {
    // With a static fine-X phase, the next tile is latched at the effective
    // boundary (x + origin_x) & 7 == 0, not at screen x % 8.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[16]=0xFF; // tile 1 row 0 opaque
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0); // tile 0 transparent
    bus.ppu().set_vram_byte(1,1); // tile 1 at effective column 8
    bus.ppu().set_palette_byte(0,0x0F);
    bus.ppu().set_palette_byte(1,0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x0A);
    bus.ppu().write_register(5,6); // fine X = 6
    bus.ppu().write_register(5,0); // fine Y = 0
    const auto f=cvt::Renderer::render_frame(bus);
    assert(f[1u*3u]==0);       // eff_x=7 -> tile 0
    assert(f[2u*3u]==0x3C);    // eff_x=8 -> tile 1
}


int main() {
    test_scanline_bank_history();
    test_vram_journal_visibility_from_next_scanline();
    test_vblank_nametable_write_is_in_completed_frame();
    test_forced_blank_nametable_write_is_line_timed();
    test_mid_scanline_register_event();
    test_a9_sprite_vertical_flip_order();
    test_v16ben0_16pixel_sprite_uses_half_planes();
    test_mid_scanline_chr_bank_event_background();
    test_mid_scanline_chr_bank_event_sprite();
    test_sprite_mask_events_are_pixel_effective();
    test_background_2006_redirect_at_tile_boundary();
    test_background_2005_scroll_changes_address_sequence();
    test_background_2000_nametable_change();
    test_vertical_page_wraps_every_30_rows();
    test_horizontal_mode_wraps_rows_at_240();
    test_background_midtile_bank_not_retroactive();
    test_background_2006_hblank_anchors_next_line();
    test_background_2005_vertical_ignored_mid_frame();
    test_background_2006_vertical_survives_2005();
    test_background_2006_blanked_split_advances_on_enable();
    test_background_fetch_uses_effective_tile_boundary();
    test_background_2006_fine_y_alias_bits();
    test_background_2006_prior_line_uses_captured_scroll();
    std::cout << "VT18 temporal renderer tests passed\n";
}
