#include "machine_bus.hpp"
#include "renderer.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_background_tile_and_palette_output() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80; // tile 0, row 0, leftmost pixel = plane 0 bit 7
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0x000,0); // nametable tile 0
    bus.ppu().set_vram_byte(0x3C0,0); // attribute set 0
    bus.ppu().set_palette_byte(0x00,0x0F);
    bus.ppu().set_palette_byte(0x01,0x21);
    bus.ppu().write_register(1,0x0A); // BG enable + left 8 pixels
    const auto frame=cvt::Renderer::render_frame(bus);
    assert(frame.size()==256u*240u*3u);
    // Reference palette entry $21 is (0x3C,0xBE,0xFF) (FCEUX default).
    assert(frame[0]==0x3C && frame[1]==0xBE && frame[2]==0xFF);
    // Pixel 1 is backdrop palette index $0F (black).
    assert(frame[3]==0 && frame[4]==0 && frame[5]==0);
}

static void test_sprite_overlay_and_priority() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80; // tile 0 row 0 left pixel
    cvt::MachineBus bus(flash);
    bus.ppu().set_palette_byte(0x00,0x0F);
    bus.ppu().set_palette_byte(0x11,0x21);
    bus.ppu().write_register(1,0x14); // sprites enabled
    bus.ppu().write_register(3,0); // OAM Y=0 -> visible scanline 1 (Y+1)
    bus.ppu().write_register(4,0);
    bus.ppu().write_register(4,0);
    bus.ppu().write_register(4,0);
    bus.ppu().write_register(4,10);
    const auto frame=cvt::Renderer::render_frame(bus);
    const auto off=(1u*256u+10u)*3u;
    assert(frame[off]==0x3C && frame[off+1]==0xBE && frame[off+2]==0xFF);
}


static void test_bg_pixel0_is_backdrop() {
    // A9 p.7 note 2: $3F00 is the transparent color and $3F04/$3F08/$3F0C
    // can be ignored.  A9 p.19: pattern bits 1,2 = (0,0) is transparent.
    // A BG pixel of 0 must therefore draw palette entry $3F00 regardless of
    // the attribute color set.
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0x000,0);   // tile 0
        bus.ppu().set_vram_byte(0x3C0,1);   // attribute color set 1
        bus.ppu().set_palette_byte(0x00,0x0F); // backdrop black
        bus.ppu().set_palette_byte(0x04,0x21); // $3F04 blue
        bus.ppu().write_register(1,0x0A);   // BG on, left 8 pixels
        const auto frame=cvt::Renderer::render_frame(bus);
        assert(frame[0]==0 && frame[1]==0 && frame[2]==0);
    }
    {
        // 16-colour BG: all four pattern planes zero is still transparent.
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        cvt::MachineBus bus(flash);
        bus.write(0x2010,0x02);             // A9 $2010.D1 16-colour BG
        bus.ppu().set_vram_byte(0x000,0);
        bus.ppu().set_vram_byte(0x3C0,1);
        bus.ppu().set_palette_byte(0x00,0x0F);
        bus.ppu().set_palette_byte(0x04,0x21);
        bus.ppu().write_register(1,0x0A);
        const auto frame=cvt::Renderer::render_frame(bus);
        assert(frame[0]==0 && frame[1]==0 && frame[2]==0);
    }
}

static bool sprite_pixel_visible(std::uint8_t attributes, unsigned x) {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0] = 0x80; // tile row 0, left pixel
    flash[7] = 0x80; // tile row 7, left pixel
    cvt::MachineBus bus(flash);
    bus.ppu().set_palette_byte(0x00, 0x0F);
    bus.ppu().set_palette_byte(0x11, 0x21);
    bus.ppu().write_register(1, 0x14); // sprites enabled
    bus.ppu().write_register(3, 0);    // OAMADDR
    bus.ppu().write_register(4, 0);    // Y (visible line is Y+1)
    bus.ppu().write_register(4, 0);    // tile
    bus.ppu().write_register(4, attributes);
    bus.ppu().write_register(4, 10);   // X
    const auto frame = cvt::Renderer::render_frame(bus);
    const auto offset = (1u * 256u + x) * 3u;
    return frame[offset] == 0x3C && frame[offset + 1] == 0xBE &&
           frame[offset + 2] == 0xFF;
}

static void test_sprite_priority_models() {
    // WP3 INFERENCE: lowest-index opaque sprite wins; a behind-BG sprite
    // over opaque BG hides every higher-index sprite at that pixel.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80;  // BG tile 0, rows 0-1, left pixel
    flash[1]=0x80;
    flash[16]=0x80; // sprite tile 1, row 0, left pixel
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().set_vram_byte(0x3C0,0);
    bus.ppu().set_palette_byte(0x00,0x0F);
    bus.ppu().set_palette_byte(0x01,0x21); // opaque BG pixel: blue
    bus.ppu().set_palette_byte(0x11,0x16);
    bus.ppu().set_palette_byte(0x15,0x2A); // sprite-1 palette: green
    bus.ppu().write_register(1,0x1E);      // BG + sprites, no left clip
    // Sprite 0: behind BG, palette 0 ($3F11).
    bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,1);
    bus.ppu().set_oam_byte(2,0x20); bus.ppu().set_oam_byte(3,0);
    // Sprite 1: in front, palette 1 ($3F15 = pixel 1), same pixel.
    bus.ppu().set_oam_byte(4,0); bus.ppu().set_oam_byte(5,1);
    bus.ppu().set_oam_byte(6,0x01); bus.ppu().set_oam_byte(7,0);
    const auto off=(1u*256u+0u)*3u;
    const auto first=cvt::Renderer::render_frame(bus);
    assert(first[off]==60 && first[off+1]==190 && first[off+2]==255);
}

static void test_a9_sprite_flip_bits() {
    // A9 p.23: D7 vertical, D6 horizontal.
    assert(sprite_pixel_visible(0x40, 17));
    assert(sprite_pixel_visible(0x80, 10));
}


static void test_a9_2001_bit_table_authoritative() {
    const auto px=[](unsigned x,unsigned y){return (y*256u+x)*3u;};
    // A9 p.37: D4 = SP EN, D3 = BK EN, D2 = SP INI, D1 = BK INI, D0 = B/W.
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0,0); bus.ppu().set_vram_byte(0x3C0,0);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
        bus.ppu().write_register(1,0x08); // background only, no left edge
        const auto f=cvt::Renderer::render_frame(bus);
        assert(f[0]==0 && f[px(8,0)]==0x3C);
    }
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().write_register(1,0x10); // sprites only
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,10);
        const auto f=cvt::Renderer::render_frame(bus);
        assert(f[px(10,1)]==0x3C);
    }
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0,0); bus.ppu().set_vram_byte(0x3C0,0);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
        bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().write_register(1,0x18); // both, no left edge
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,10);
        const auto f=cvt::Renderer::render_frame(bus);
        assert(f[px(8,0)]==0x3C && f[px(10,1)]==0x3C);
    }
    // Left-edge bits: D1 background, D2 sprite.
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0,0); bus.ppu().set_vram_byte(0x3C0,0);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
        bus.ppu().write_register(1,0x0A); // BG + D1 left
        assert(cvt::Renderer::render_frame(bus)[0]==0x3C);
    }
    {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0xFF; flash[8]=0;
        cvt::MachineBus bus(flash);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().write_register(1,0x14); // sprite + D2 left
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,0);
        assert(cvt::Renderer::render_frame(bus)[1u*256u*3u]==0x3C);
    }
}


static void test_a9_2010_background_extension_base() {
    for (bool ext : {false,true}) {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0x00;    // top bank transparent
        flash[0x400]=0xFF; // bottom bank opaque
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0,0); bus.ppu().set_vram_byte(0x3C0,0);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(1,0x21);
        bus.ppu().write_extended(6,0);   // top 2 KiB bank 0
        bus.ppu().write_extended(2,1);   // bottom 1 KiB bank 1
        bus.ppu().write_register(0,0x10); // BG pattern table $1000
        bus.ppu().write_register(1,0x12);
        bus.ppu().write_extended(0,ext?0x10:0x00);
        const auto f=cvt::Renderer::render_frame(bus);
        if (ext) assert(f[0]==0);
        else assert(f[0]==0x3C && f[1]==0xBE && f[2]==0xFF);
    }
}

static void test_a9_2010_sprite_extension_base() {
    for (bool ext : {false,true}) {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0x00;
        flash[0x400]=0xFF;
        cvt::MachineBus bus(flash);
        bus.ppu().set_palette_byte(0,0x0F); bus.ppu().set_palette_byte(0x11,0x21);
        bus.ppu().write_extended(2,1);
        bus.ppu().write_register(0,0x08); // sprite pattern table $1000
        bus.ppu().write_register(1,0x10);
        bus.ppu().write_extended(0,ext?0x08:0x00);
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,8);
        const auto f=cvt::Renderer::render_frame(bus);
        const auto at=(1u*256u+8u)*3u;
        if (ext) assert(f[at]==0);
        else assert(f[at]==0x3C && f[at+1]==0xBE && f[at+2]==0xFF);
    }
}

static std::vector<std::uint8_t> render_a9_sprite_mode(
        std::uint8_t ext0, std::uint8_t attr, bool wide_pattern) {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80;                 // 16-color/4-color first plane
    if (wide_pattern) flash[16]=0x00; // second 8-pixel half plane
    cvt::MachineBus bus(flash);
    bus.ppu().set_palette_byte(0,0x0F);
    for (int i=0x10;i<0x20;++i) bus.ppu().set_palette_byte(static_cast<std::uint8_t>(i),0x21);
    bus.ppu().write_register(0,0);
    bus.ppu().write_register(1,0x10);
    bus.ppu().write_extended(0,ext0);
    bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
    bus.ppu().set_oam_byte(2,attr); bus.ppu().set_oam_byte(3,8);
    return cvt::Renderer::render_frame(bus);
}

static void test_a9_2010_sprite_mode_gates() {
    const auto at=[](unsigned x){return (1u*256u+x)*3u;};
    // SP16EN=1, PIX16EN=0, SPOPEN=0: 8-pixel 16-colour.
    auto f=render_a9_sprite_mode(0x04,0,false);
    assert(f[at(8)]==0x3C && f[at(16)]==0);
    // SP16EN=1, PIX16EN=1: 16-pixel 4-colour regardless SPOPEN.
    f=render_a9_sprite_mode(0x05,0,true);
    assert(f[at(8)]==0x3C && f[at(24)]==0);
    // SPOPEN=1, SP16EN=1, PIX16EN=0, OAM D4=0: 8-pixel 16-colour.
    f=render_a9_sprite_mode(0x24,0,false);
    assert(f[at(8)]==0x3C && f[at(16)]==0);
    // SPOPEN=1, SP16EN=1, PIX16EN=0, OAM D4=1: 16-pixel 4-colour.
    f=render_a9_sprite_mode(0x24,0x10,true);
    assert(f[at(8)]==0x3C && f[at(24)]==0);
}

int main() {
    test_background_tile_and_palette_output();
    test_bg_pixel0_is_backdrop();
    test_sprite_priority_models();
    test_sprite_overlay_and_priority();
    test_a9_sprite_flip_bits();
    test_a9_2001_bit_table_authoritative();
    std::cout << "VT18 renderer tests passed\n";
}
