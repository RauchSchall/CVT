#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_cpu5m_dot_ratio() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x80); // A9 p.32 D7 selects 5 MHz CPU
    bus.set_cpu_cycle(0); // latch the new mode for the next instruction
    bus.tick(100);
    assert(bus.ppu().scanline() == 0);
    assert(bus.ppu().dot() == 107);
    bus.write(0x411C, 0x00);
    bus.set_cpu_cycle(100); // return to the base clock at the next boundary
    bus.tick(10);
    assert(bus.ppu().dot() == 137); // normal 1.8 MHz path: 3 dots/cycle
}

static void test_fixed_ntsc_frame_length() {
    // XF5OR6 is strapped low: 262 lines and a clear strap-report bit.
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.tick((341u * 262u + 2u) / 3u);
    assert(bus.ppu().frame() == 1);
    assert(bus.ppu().scanline() == 0);
    assert((bus.read(0x4119) & 0x10) == 0);
}

static void test_clock_irq_4015_read_does_not_clear() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4017, 0x00); // enable the 60 Hz clock IRQ
    bus.tick(30000);
    assert((bus.read(0x4015) & 0x40) != 0);
    // A9 is silent; the fixed model keeps the flag through a $4015 read.
    assert((bus.read(0x4015) & 0x40) != 0);
    (void)bus.read(0x4015);
    assert((bus.read(0x4015) & 0x40) != 0);
}

int main() {
    test_cpu5m_dot_ratio();
    test_clock_irq_4015_read_does_not_clear();
    test_fixed_ntsc_frame_length();
    std::cout << "VT18 CPU clock/TV timing tests passed\n";
}
