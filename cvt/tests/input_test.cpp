#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void strobe(cvt::MachineBus& bus) {
    bus.write(0x4016, 1);
    bus.write(0x4016, 0);
}

static void test_serial_controller_order_and_independent_ports() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_controller(0, 0x03); // A+B
    bus.set_controller(1, 0x10); // Up
    strobe(bus);

    assert((bus.read(0x4016) & 1) == 1); // A
    assert((bus.read(0x4016) & 1) == 1); // B
    assert((bus.read(0x4016) & 1) == 0); // Select
    assert((bus.read(0x4016) & 1) == 0); // Start
    assert((bus.read(0x4016) & 1) == 0); // Up
    assert((bus.read(0x4016) & 1) == 0); // Down
    assert((bus.read(0x4016) & 1) == 0); // Left
    assert((bus.read(0x4016) & 1) == 0); // Right
    assert((bus.read(0x4016) & 1) == 1); // idle after 8 bits

    assert((bus.read(0x4017) & 1) == 0); // A on second port
    assert((bus.read(0x4017) & 1) == 0); // B
    assert((bus.read(0x4017) & 1) == 0); // Select
    assert((bus.read(0x4017) & 1) == 0); // Start
    assert((bus.read(0x4017) & 1) == 1); // Up
}

static void test_controller_rescan_and_host_button_update() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_button(0, 7, true); // Right
    strobe(bus);
    for (int i = 0; i < 7; ++i) (void)bus.read(0x4016);
    assert((bus.read(0x4016) & 1) == 1);
    strobe(bus);
    assert((bus.read(0x4016) & 1) == 0); // A after a fresh strobe
}



static void test_a9_4016_xq_output_pins() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4016, 0xFD); // D2:D0 = 101; D7:D3 are unused
    assert(bus.xq_outputs() == 0x05);
    bus.write(0x4016, 0xFA); // D2:D0 = 010
    assert(bus.xq_outputs() == 0x02);
}

static void test_a9_peripheral_data_bits() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_peripheral_input(0, 0x06, 0x06); // $4016 D1 floppy, D2 microphone
    bus.set_peripheral_input(1, 0x14, 0x1E); // $4017 D1-D4 floppy data
    bus.write(0x4016, 1);
    bus.write(0x4016, 0);
    assert((bus.read(0x4016) & 0x07) == 0x06);
    assert((bus.read(0x4017) & 0x1F) == 0x14);
}

int main() {
    test_serial_controller_order_and_independent_ports();
    test_controller_rescan_and_host_button_update();
    test_a9_4016_xq_output_pins();
    test_a9_peripheral_data_bits();
    std::cout << "VT18 input tests passed\n";
}
