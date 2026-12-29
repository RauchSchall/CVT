#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_a9_video_bank_table_c2_and_a3() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x0800] = 0x62;
    flash[0x1000] = 0x73;
    flash[0x201000] = 0x84;
    cvt::MachineBus bus(flash);

    // A9 Table C2, COMR7=0: $0000-$03FF uses $2016 even bank.
    bus.write(0x2016, 0x02);
    assert(bus.ppu_vram_read(0x0000) == 0x62);

    // COMR7=1 swaps $2016/$2017 with $2012-$2015.
    bus.write(0x4105, 0x80);
    bus.write(0x2012, 0x04);
    assert(bus.ppu_vram_read(0x0000) == 0x73);

    // A9 Table A3/A4: $4100.D0 selects video bank 2 (2 MiB blocks).
    bus.write(0x4100, 0x01);
    assert(bus.ppu_vram_read(0x0000) == 0x84);
}

static void test_a9_nametable_horizontal_vertical_mapping() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0x000, 0x11);
    bus.ppu().set_vram_byte(0x400, 0x22);

    bus.write(0x4106, 0x00); // horizontal: AD11 ignored
    assert(bus.ppu_vram_read(0x2800) == 0x11);
    bus.write(0x4106, 0x01); // vertical: AD11 -> SRAM A10
    assert(bus.ppu_vram_read(0x2800) == 0x22);
}

static void test_a9_cpu_rw_extension_uses_vrwb_bank() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x0800] = 0x5A; // normal background bank 2, VA10=0
    flash[0x4400] = 0xA5; // CPU-R/W bank 2, EVA=1
    cvt::MachineBus bus(flash);
    bus.ppu().write_extended(0,0x08); // BKEXTEN; display is off
    bus.ppu().write_extended(6,0x02); // VRWB/VA bank 2
    bus.ppu().write_extended(8,0x01); // EVA=1
    assert(bus.ppu_vram_read(0x0000,false,0,false)==0x5A);
    assert(bus.ppu_vram_read(0x0000,false,0,true)==0xA5);
}


static void test_a9_vrwb_selects_writable_chr_window() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x0100] = 0x11; // VRWB=0 flash content
    cvt::MachineBus bus(flash);

    // A9 p.41: $2018.D2:D0 is the video bank for video-data access.  In
    // Type 1 addressing a nonzero bank selects the cartridge's writable CHR
    // window; bank 0 stays on the shipped image's read-only flash path.
    bus.write(0x2018, 0x01);
    assert(bus.ppu_vram_read(0x0100, false, 0, true) == 0x00);
    bus.ppu_vram_write(0x0100, 0x5A);
    assert(bus.ppu_vram_read(0x0100, false, 0, true) == 0x5A);
    assert(bus.external_chr_write_count() == 1);

    bus.write(0x2018, 0x00);
    assert(bus.ppu_vram_read(0x0100, false, 0, true) == 0x11);
}

static void test_a9_character_type_1_2_addresses() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0x0000]=0x11;
    flash[0x5400]=0x22;
    flash[0x4C00]=0x33;
    cvt::MachineBus bus(flash);
    // Type 1 background: normal $2016 bank 0 -> physical 0.
    assert(bus.ppu_vram_read(0,false,0,false,
        cvt::MachineBus::VideoFetch::background,0)==0x11);
    // Type 2 background: BKEXTEN, VBANK=2, EVA=5 -> 0x5400.
    bus.ppu().write_extended(0,0x10);
    bus.ppu().write_extended(6,2);
    // $2011.D0=0 selects BKPAGE; set it for the EVA12 value.
    bus.ppu().write_extended(1,0);
    bus.ppu().write_extended(8,0x08);
    assert(bus.ppu_vram_read(0,false,0,false,
        cvt::MachineBus::VideoFetch::background,5)==0x22);
    // Type 2 sprite: SPEXTEN, VBANK=2, SPEVA=3 -> 0x4C00.
    bus.write(0x2010,0x08);
    bus.write(0x2016,2);
    assert(bus.ppu_vram_read(0,false,0,false,
        cvt::MachineBus::VideoFetch::sprite,3)==0x33);
}

static void test_a9_character_type_3_4_addresses() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0x0020]=0x44; // Type 3 BG: VA 0x10 -> physical 0x20
    flash[0xA800]=0x55; // Type 4 BG: VBANK=2,EVA=5, shifted -> 0xA800
    flash[0x9800]=0x66; // Type 4 sprite: VBANK=2,EVA=3, shifted -> 0x9800
    flash[0x0000]=0x77; // 16x8 lo
    flash[0x0010]=0x88; // 16x8 hi/VA34
    cvt::MachineBus bus(flash);
    bus.ppu().write_extended(0,0x02); // BK16EN, no extension
    bus.ppu().write_extended(6,0);
    assert(bus.ppu_vram_read(0x10,true,0,false,
        cvt::MachineBus::VideoFetch::background,0)==0x44);

    bus.ppu().write_extended(0,0x12); // BKEXTEN|BK16EN
    bus.ppu().write_extended(6,2);
    bus.ppu().write_extended(1,0);
    bus.ppu().write_extended(8,0x08);
    assert(bus.ppu_vram_read(0,true,0,false,
        cvt::MachineBus::VideoFetch::background,5)==0x55);

    bus.ppu().write_extended(0,0x0C); // SPEXTEN|SP16EN
    bus.ppu().write_extended(6,2);
    assert(bus.ppu_vram_read(0,true,0,false,
        cvt::MachineBus::VideoFetch::sprite,3)==0x66);

    // 16x8 2bpp Type 3/4 layout: VA34 selects the hi plane at +0x10.
    bus.ppu().write_extended(0,0x05); // SP16EN|PIX16EN, no extension
    bus.ppu().write_extended(6,0);
    assert(bus.ppu_vram_read(0,true,0,false,
        cvt::MachineBus::VideoFetch::sprite,0)==0x77);
    assert(bus.ppu_vram_read(0,true,1,false,
        cvt::MachineBus::VideoFetch::sprite,0)==0x88);
}

int main() {
    test_a9_video_bank_table_c2_and_a3();
    test_a9_nametable_horizontal_vertical_mapping();
    test_a9_cpu_rw_extension_uses_vrwb_bank();
    test_a9_vrwb_selects_writable_chr_window();
    test_a9_character_type_1_2_addresses();
    test_a9_character_type_3_4_addresses();
    std::cout << "VT18 video-memory bank tests passed\n";
}
