#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_ppu_status_and_nmi_timing() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x2000, 0x80); // vt18-240 vendor active-high NMI enable
    bus.tick(27394);         // 241*341 dots, at 3 dots per CPU cycle
    assert(bus.ppu().scanline() == 241);
    assert(bus.take_nmi());
    assert((bus.read(0x2002) & 0x80) != 0);
    // A9 specifies the command-latch reset but no VSYN clear side effect.
    assert((bus.read(0x2002) & 0x80) != 0);
}

static void test_ppu_live_vblank_semantics() {
    cvt::Ppu live;
    live.set_status_flags(0x60);
    live.tick(241u * 341u);
    assert((live.status() & 0x80) != 0);
    live.tick(20u * 341u); // enter pre-render line 261
    assert((live.status() & 0x80) == 0);
    assert((live.status() & 0x60) == 0);
}

static void test_2002_read_samples_instruction_final_cycle() {
    // TACTFUL MONKEY (id 128) waits for the live D7 bit with LDA $2002/BPL
    // while its NMI handler runs past pre-render.  On real 6502 timing the
    // read happens on the instruction's final bus cycle: a 4-cycle absolute
    // load that starts 12 dots before scanline 241 sees D7 already set.
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.tick(27390); // scanline 240, dot 330 (12 dots before VSYN)
    assert(bus.ppu().scanline() == 240);
    assert((bus.read(0x2002) & 0x80) == 0);
    bus.set_instruction_cycles(4);
    assert((bus.read(0x2002) & 0x80) != 0);
    bus.set_instruction_cycles(0);

    cvt::MachineBus near_prerender(flash);
    near_prerender.tick(29663); // scanline 260, dot 329
    assert(near_prerender.ppu().scanline() == 260);
    assert((near_prerender.read(0x2002) & 0x80) != 0);
    near_prerender.set_instruction_cycles(4);
    assert((near_prerender.read(0x2002) & 0x80) == 0);
}

static void test_ppu_oam_and_internal_vram_data_port() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x2003, 0x20);
    bus.write(0x2004, 0xA5);
    bus.write(0x2003, 0x20);
    assert(bus.read(0x2004) == 0xA5);

    // $2006 first byte D5=XRC=1 selects internal VRAM; then AD low byte.
    bus.write(0x2006, 0x20);
    bus.write(0x2006, 0x03);
    bus.write(0x2007, 0x5A);
    bus.write(0x2006, 0x20);
    bus.write(0x2006, 0x03);
    (void)bus.read(0x2007);          // documented delayed-read dummy
    assert(bus.read(0x2007) == 0x5A); // previous address's data
}

static void test_ppu_extended_registers_and_frame_counter() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x2012, 0x67);
    assert(bus.read(0x2012) == 0x67);
    bus.tick(341u * 262u / 3u + 1u);
    assert(bus.ppu().frame() == 1);
}


static void test_ppu_a9_increment_and_shared_scroll_latch() {
    cvt::Ppu a9;
    a9.write_register(0, 0x04); // A9 D2 selects +32 increment
    a9.write_register(6, 0x20);
    a9.write_register(6, 0x00);
    a9.write_register(7, 0xA5);
    assert(a9.video_address() == 0x2020);

    // $2005 and $2006 share one first/second command latch.
    cvt::Ppu shared_latch;
    shared_latch.write_register(5, 0x12);
    shared_latch.write_register(6, 0x34);
    assert(shared_latch.video_address() == 0x0034);
}

int main() {
    test_ppu_status_and_nmi_timing();
    test_ppu_live_vblank_semantics();
    test_2002_read_samples_instruction_final_cycle();
    test_ppu_oam_and_internal_vram_data_port();
    test_ppu_extended_registers_and_frame_counter();
    test_ppu_a9_increment_and_shared_scroll_latch();
    std::cout << "VT18 PPU register/timing tests passed\n";
}
