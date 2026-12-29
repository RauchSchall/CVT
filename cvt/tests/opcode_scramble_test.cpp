#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static std::uint8_t swap45(std::uint8_t v) {
    const auto b4 = (v >> 4) & 1;
    const auto b5 = (v >> 5) & 1;
    return static_cast<std::uint8_t>((v & 0xCF) | (b4 << 5) | (b5 << 4));
}

static std::uint8_t cheertone(std::uint8_t v) {
    const auto b7 = (v >> 7) & 1;
    const auto b6 = (v >> 6) & 1;
    const auto b2 = (v >> 2) & 1;
    const auto b1 = (v >> 1) & 1;
    v = static_cast<std::uint8_t>((v & 0xF9) | (b2 << 1) | (b1 << 2));
    return static_cast<std::uint8_t>((v & 0x3F) | (b6 << 7) | (b7 << 6));
}

static void test_opcode_fetch_only_scramble_models() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x78000] = 0xA9;
    cvt::MachineBus bus(flash);
    assert(bus.read(0x8000) == 0xA9); // data reads are never transformed
    assert(bus.read_opcode(0x8000) == swap45(0xA9));

    bus.write(0x411C, 0x05); // inferred map: disable swap45
    assert(bus.read_opcode(0x8000) == 0xA9);

    bus.write(0x411C, 0xC5); // inferred D6 select: Cheertone, enabled
    assert(bus.read_opcode(0x8000) == cheertone(0xA9));
    assert(bus.read(0x8000) == 0xA9);

    bus.write(0x411C, 0x07); // inferred menu selector: swap45 enabled
    assert(bus.read_opcode(0x8000) == swap45(0xA9));
}

static void test_cheertone_header_switches_to_jmp() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x78000] = 0x8A; // TXA in plain mode, JMP abs after Cheertone
    flash[0x78001] = 0x14;
    flash[0x78002] = 0xFC;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05); // menu launcher disables its swap45 transform
    assert(bus.read_opcode(0x8000) == 0x8A);
    bus.write(0x411C, 0xC5); // affected title selects Cheertone
    assert(bus.read_opcode(0x8000) == 0x4C);
    assert(bus.read(0x8001) == 0x14);
    assert(bus.read(0x8002) == 0xFC);
}

static void test_unproven_411c_value_warns_once_and_keeps_mode() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x78000] = 0x8A;
    cvt::MachineBus bus(flash);
    // The strict-240 image only writes $05, $07 and $C5.  $87 was a
    // speculative duplicate of $07; it must keep the current mode and
    // raise the one-shot warning counter instead of enabling swap45.
    bus.write(0x411C, 0x05); // proven: swap45 off
    assert(!bus.scramble_enabled());
    assert(bus.read_opcode(0x8000) == 0x8A);
    const auto warnings_before = bus.model_warning_count();
    bus.write(0x411C, 0x87);
    assert(!bus.scramble_enabled());
    assert(bus.read_opcode(0x8000) == 0x8A);
    assert(bus.unproven_411c_values() == 1);
    assert(bus.unproven_411c_writes() == 1);
    assert(bus.model_warning_count() == warnings_before + 1);
    // Same unproven value again: counted as a write, but warned only once.
    bus.write(0x411C, 0x87);
    assert(bus.unproven_411c_values() == 1);
    assert(bus.unproven_411c_writes() == 2);
    assert(bus.model_warning_count() == warnings_before + 1);
    // A proven value still works after the warning.
    bus.write(0x411C, 0x07);
    assert(bus.scramble_enabled());
    assert(bus.read_opcode(0x8000) == swap45(0x8A));
}

static void test_411c_read_is_open_bus_and_warns_once() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05);
    bus.write(0x0010, 0x42);
    assert(bus.read(0x0010) == 0x42); // last bus value becomes the latch
    bus.set_cpu_pc(0xABCD);
    const auto warnings_before = bus.model_warning_count();
    assert(!bus.warned_411c_read());
    assert(bus.read(0x411C) == 0x42); // A9 p.32: write-only -> open bus
    assert(bus.warned_411c_read());
    assert(bus.model_warning_count() == warnings_before + 1);
    const auto& entry = bus.model_warning_log().back();
    assert(entry.address == 0x411C && !entry.write && entry.value == 0x42);
    assert(entry.pc == 0xABCD);
    assert(bus.read(0x411C) == 0x42);
    assert(bus.model_warning_count() == warnings_before + 1);
}

static void test_411c_nonstock_writes_warn_once() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_cpu_pc(0x1234);
    const auto warnings_before = bus.model_warning_count();
    assert(bus.unproven_411c_writes() == 0);

    bus.write(0x411C, 0x47); // custom PCMBEN patch
    assert(bus.unproven_411c_writes() == 1);
    assert(bus.unproven_411c_values() == 1);
    assert(bus.model_warning_count() == warnings_before + 1);
    const auto& entry = bus.model_warning_log().back();
    assert(entry.address == 0x411C && entry.write && entry.value == 0x47);
    assert(entry.pc == 0x1234);
    assert(entry.frame == bus.ppu().frame());

    bus.write(0x411C, 0x47); // same value: counted, warned once
    assert(bus.unproven_411c_writes() == 2);
    assert(bus.unproven_411c_values() == 1);
    assert(bus.model_warning_count() == warnings_before + 1);

    bus.write(0x411C, 0x05); // stock menu value: silent
    bus.write(0x411C, 0x07);
    assert(bus.unproven_411c_writes() == 2);
    assert(bus.model_warning_count() == warnings_before + 1);

    bus.write(0x411C, 0xC5); // image-proven header, modelled non-stock
    assert(bus.unproven_411c_writes() == 2);
    assert(bus.unproven_411c_values() == 1);
    assert(bus.modelled_nonstock_411c_writes() == 1);
    assert(bus.model_warning_count() == warnings_before + 1);
}

int main() {
    test_opcode_fetch_only_scramble_models();
    test_cheertone_header_switches_to_jmp();
    test_unproven_411c_value_warns_once_and_keeps_mode();
    test_411c_read_is_open_bus_and_warns_once();
    test_411c_nonstock_writes_warn_once();
    std::cout << "VT18 opcode-fetch transform tests passed\n";
}
