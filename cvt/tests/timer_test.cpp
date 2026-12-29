#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

static void test_scanline_timer_start_enable_and_ack() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4101, 1); // preload
    bus.write(0x4102, 0); // start counter, IRQ still disabled
    bus.tick(228);        // two scanlines: underflow/reload, no IRQ yet
    assert(!bus.irq_line_level());
    bus.write(0x4104, 0); // enable scanline IRQ output
    bus.tick(341 / 3 + 1); // one more scanline, count reaches 0
    assert(!bus.irq_line_level());
    bus.tick(341 / 3 + 1); // next scanline underflows
    assert(bus.irq_line_level());
    assert((bus.read(0x4015) & 0x20) != 0);
    bus.write(0x4103, 0); // disable/acknowledge scanline IRQ only
    assert(!bus.irq_line_level());
    assert((bus.read(0x4015) & 0x20) == 0);
    // Counter keeps running while output is disabled.
    bus.tick(341 / 3 + 1);
    bus.tick(341 / 3 + 1);
    assert(!bus.irq_line_level());
}



static void test_timer_preload_uses_full_written_byte() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4101, 0xA9); // shipped software writes 169 as the preload
    bus.write(0x4102, 0);
    bus.write(0x4104, 0);
    for (std::uint16_t line = 0; line < 169; ++line)
        bus.tick_ppu_scanline(line);
    assert(!bus.irq_line_level()); // 169-count has not underflowed
    bus.tick_ppu_scanline(169);
    assert(bus.irq_line_level());
}

static void test_timer_stops_at_vblank_like_python_reference() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4101,0);
    bus.write(0x4102,0);
    bus.write(0x4104,0);
    bus.write(0x410B,0x80);
    bus.tick_ppu_scanline(239);
    assert(bus.irq_line_level());
    bus.write(0x4103,0);
    bus.tick_ppu_scanline(240);
    assert(!bus.irq_line_level());
}

static void test_irq_sources_latch_and_ack_independently() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);

    // Raise PCM end IRQ and the frame clock IRQ together.
    bus.write(0x4030, 0x18); // raw PCM mode
    bus.write(0x4010, 0x80); // PCM end IRQ enabled
    bus.write(0x4013, 0x01);
    bus.write(0x4015, 0x10);
    bus.write(0x4017, 0x00); // frame clock IRQ enabled
    bus.tick(30000);
    assert((bus.read(0x4015) & 0xC0) == 0xC0);

    // Raise scanline IRQ without disturbing the other two sources.
    bus.write(0x4101, 0);
    bus.write(0x4102, 0);
    bus.write(0x4104, 0);
    bus.write(0x410B, 0x80); // HSYNC source
    bus.tick_ppu_scanline(1);
    assert((bus.read(0x4015) & 0xE0) == 0xE0);
    assert(bus.irq_line_level());

    // Each acknowledge clears only its own pending source.
    bus.write(0x4015, 0x00);
    assert((bus.read(0x4015) & 0xE0) == 0x60);
    assert(bus.irq_line_level());

    bus.write(0x4017, 0x40);
    assert((bus.read(0x4015) & 0xE0) == 0x20);
    assert(bus.irq_line_level());

    bus.write(0x4103, 0);
    assert((bus.read(0x4015) & 0xE0) == 0x00);
    assert(!bus.irq_line_level());
}

int main() {
    test_scanline_timer_start_enable_and_ack();
    test_timer_stops_at_vblank_like_python_reference();
    test_timer_preload_uses_full_written_byte();
    test_irq_sources_latch_and_ack_independently();
    std::cout << "VT18 scanline timer tests passed\n";
}
