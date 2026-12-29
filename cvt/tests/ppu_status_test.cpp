#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_a9_sprite_overflow_and_zero_hit() {
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80; // sprite 0 row 0, x=0
    flash[1]=0x80; // background tile 0 row 1, x=0
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0); // BG nametable uses tile 0
    bus.ppu().write_register(1,0x1E); // background and sprites enabled
    for (unsigned i=0;i<64;++i)
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4),0xFF);
    for (unsigned i=0;i<9;++i) {
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4),0);
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4+1),0);
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4+2),0);
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4+3),0);
    }
    bus.tick(114); // cross scanline 1
    assert((bus.ppu().status() & 0x60) == 0x60);
    // Advance one scanline at a time to pre-render; A9 flags clear there.
    for (unsigned i=0;i<260;++i) bus.tick(114);
    assert((bus.ppu().status() & 0x60) == 0);
}


static void test_sprite_zero_requires_a9_sprite_enable() {
    for (int mask : {0x0E,0x1E}) {
        std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
        flash[0]=0x80; // sprite 0 row 0
        flash[1]=0x80; // background tile row 1
        cvt::MachineBus bus(flash);
        bus.ppu().set_vram_byte(0,0);
        bus.ppu().write_register(1,static_cast<std::uint8_t>(mask));
        for (unsigned i=0;i<64;++i)
            bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4),0xFF);
        bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
        bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,0);
        bus.tick(114);
        if (mask==0x0E) assert((bus.ppu().status() & 0x40)==0);
        else assert((bus.ppu().status() & 0x40)!=0);
    }
}


static void test_a9_priority_indicator_with_display_off() {
    // A9 p.38 calls D6 the priority indicator and does not gate it on the
    // $2001 display-enable bits.  IMAGE-PROVEN by CHINESE CHECKERS (id 248):
    // its raster sync at $E1F0 waits for $2002.D6 while $2001 has display
    // off; computing the hit with display off is the only full-set change
    // and turns that title from blank into its board.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    flash[0]=0x80; // sprite 0 row 0
    flash[1]=0x80; // background tile row 1
    cvt::MachineBus bus(flash);
    bus.ppu().set_vram_byte(0,0);
    bus.ppu().write_register(1,0x00); // display and sprites disabled
    for (unsigned i=0;i<64;++i)
        bus.ppu().set_oam_byte(static_cast<std::uint8_t>(i*4),0xFF);
    bus.ppu().set_oam_byte(0,0); bus.ppu().set_oam_byte(1,0);
    bus.ppu().set_oam_byte(2,0); bus.ppu().set_oam_byte(3,0);
    bus.tick(114); // cross scanline 1
    assert((bus.ppu().status() & 0x40) != 0);
}

static void test_vblank_latch_and_nmi_retrigger() {
    // A9 p.38 keeps D7 live; the NMI request latch is separate and a $2002
    // read acknowledges it.  IMAGE-PROVEN by BOAT RACE (id 13): the title
    // reads $2002 at $D1C9 before restoring NMI at $D1DD.  Without the
    // read-clear the re-enable retriggers inside VSYN and nests the handler.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.ppu().write_register(0,0x80);          // firmware polarity: D7=1 enables
    for (unsigned i=0;i<242;++i) bus.tick(114); // cross line 241
    assert((bus.ppu().status() & 0x80) != 0);
    assert(bus.take_nmi());                    // VSYN-start NMI
    const auto acknowledged = bus.ppu().read_register(2);
    assert((acknowledged & 0x80) != 0);        // live D7 stays set
    assert((bus.ppu().status() & 0x80) != 0);
    bus.ppu().write_register(0,0x00);          // disable
    bus.ppu().write_register(0,0x80);          // re-enable inside VSYN
    assert(!bus.ppu().take_nmi());             // no retrigger after ack

    // Without the $2002 acknowledgement, the same re-enable does retrigger
    // (this is the NES-lineage behaviour the other titles rely on).
    cvt::MachineBus other(flash);
    other.ppu().write_register(0,0x80);
    for (unsigned i=0;i<242;++i) other.tick(114);
    (void)other.take_nmi();
    other.ppu().write_register(0,0x00);
    other.ppu().write_register(0,0x80);
    assert(other.ppu().take_nmi());
}

int main() {
    test_a9_sprite_overflow_and_zero_hit();
    test_sprite_zero_requires_a9_sprite_enable();
    test_a9_priority_indicator_with_display_off();
    test_vblank_latch_and_nmi_retrigger();
    std::cout << "VT18 PPU status-flag tests passed\n";
}
