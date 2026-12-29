#include "board_memory.hpp"
#include "machine.hpp"
#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_profiles_and_t1() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::BoardMemory full(flash);
    assert(full.ram_index(0x0000) == 0x0000);
    assert(full.ram_index(0x0800) == 0x0800);
    assert(full.ram_index(0x0F18) == 0x0F18);

    // Hardware T1 sequence: $0000/$0800/$0FFF must stay distinct.
    full.set_ram_byte(0x0000, 0x5A);
    full.set_ram_byte(0x0800, 0xA5);
    full.set_ram_byte(0x0FFF, 0x3C);
    assert(full.ram_byte(0x0000) == 0x5A);
    assert(full.ram_byte(0x0800) == 0xA5);
    assert(full.ram_byte(0x0FFF) == 0x3C);

    cvt::BoardMemory::Profile p;
    p.ram_decode = cvt::BoardMemory::RamDecode::mirror_2k;
    cvt::BoardMemory mirror(flash, 0, p);
    mirror.set_ram_byte(0x0000, 0x5A);
    mirror.set_ram_byte(0x0800, 0xA5);
    assert(mirror.ram_byte(0x0000) == 0xA5); // T1 would fail
    // Regression: the 1dd2cd8b loader saved the slot at $08CE and then
    // cleared $0000-$07FF.  Under the upper-2K alias the clear wipes the
    // slot, dispatching slot 0 (Alien 3).  The low-RAM np9 slot survives.
    mirror.set_ram_byte(0x08CE, 0x09);
    for (std::uint16_t a = 0; a <= 0x07FF; ++a)
        mirror.set_ram_byte(a, 0);
    assert(mirror.ram_byte(0x08CE) == 0x00);
    mirror.set_ram_byte(0x03FE, 0x09);
    for (std::uint16_t a = 0; a <= 0x02FF; ++a)
        mirror.set_ram_byte(a, 0);
    for (std::uint16_t a = 0x0400; a <= 0x07FF; ++a)
        mirror.set_ram_byte(a, 0);
    assert(mirror.ram_byte(0x03FE) == 0x09);

    cvt::BoardMemory alias(flash, 0, p);
    alias.set_ram_decode(cvt::BoardMemory::RamDecode::page0f_alias_07);
    alias.set_ram_byte(0x0000, 0x5A);
    alias.set_ram_byte(0x0800, 0xA5);
    alias.set_ram_byte(0x0FFF, 0x3C);
    assert(alias.ram_byte(0x0000) == 0x5A);
    assert(alias.ram_byte(0x0800) == 0xA5);
    assert(alias.ram_byte(0x0FFF) == 0x3C); // T1 still passes
    // The d79 loader saves slot 9 in $0F18, then clears $0700-$07FF.
    alias.set_ram_byte(0x0F18, 0x09);
    for (std::uint16_t a = 0x0700; a <= 0x07FF; ++a)
        alias.set_ram_byte(a, 0);
    assert(alias.ram_byte(0x0F18) == 0x00); // all rows dispatch slot 0
    full.set_ram_byte(0x0F18, 0x09);
    for (std::uint16_t a = 0x0700; a <= 0x07FF; ++a)
        full.set_ram_byte(a, 0);
    assert(full.ram_byte(0x0F18) == 0x09); // np9/d79 default keeps slot
}

static void test_machine_bus_profile_and_flash_device() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xFF);
    // Put a reset vector in the reset bank and a byte in block 0.
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    flash[0x000123] = 0x5A;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05);
    assert(bus.flash_device().read_array_byte(0x000123) == 0x5A);
    assert(bus.program_memory().raw_flash_byte(0x000123) == 0x5A);

    bus.set_ram_page0f_alias_07(true);
    bus.write(0x0000, 0x5A);
    bus.write(0x0800, 0xA5);
    bus.write(0x0FFF, 0x3C);
    assert(bus.read(0x0000) == 0x5A);
    assert(bus.read(0x0800) == 0xA5);
    assert(bus.read(0x0FFF) == 0x3C);
    bus.write(0x0F18, 0x09);
    for (unsigned a = 0x0700; a <= 0x07FF; ++a) bus.write(a, 0);
    assert(bus.read(0x0F18) == 0x00);
    bus.set_ram_page0f_alias_07(false);
    bus.write(0x0F18, 0x09);
    assert(bus.read(0x0F18) == 0x09);
}

static void test_flash_program_visible_to_bus() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xFF);
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05);
    auto& dev = bus.flash_device();
    dev.set_address_mode(cvt::SpansionFlash::AddressMode::x8);
    std::uint64_t c = 0;
    dev.write_cycle(0xAAA, 0xAA, c); c += 2;
    dev.write_cycle(0x555, 0x55, c); c += 2;
    dev.write_cycle(0xAAA, 0xA0, c); c += 2;
    dev.write_cycle(0x000123, 0x42, c); // physical byte 0x123
    assert(dev.read_array_byte(0x000123) == 0x42);
    assert(bus.program_memory().raw_flash_byte(0x000123) == 0x42);
}

static void test_flash_timing_wait_states() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xEA);
    // Reset vector at physical $07FFFC -> CPU $8000.
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    // LDA #$42 (2 cycles) at CPU $8000 = physical $078000.
    flash[0x078000] = 0xA9;
    flash[0x078001] = 0x42;

    cvt::Machine machine(flash);
    machine.bus().write(0x411C, 0x05);
    machine.cpu().reset();
    // Stock timing: 100 ns fits in a 555 ns CPU cycle -> no wait states.
    assert(machine.step() == 2);
    assert(machine.bus().flash_wait_cycles_total() == 0);

    cvt::Machine slow(flash);
    slow.bus().write(0x411C, 0x05);
    slow.cpu().reset();
    auto timing = slow.bus().flash_device().timing();
    timing.access_ns = 2000.0;
    timing.page_access_ns = 2000.0;
    slow.bus().flash_device().set_timing(timing);
    const auto cycles = slow.step();
    assert(cycles > 2); // wait states injected from tACC/tPACC
    assert(slow.bus().flash_wait_cycles_total() > 0);
}

static void test_footprint_recorder() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xEA);
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    flash[0x078000] = 0xA9;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05);
    // Off by default: no footprint is accumulated.
    (void)bus.read(0x8000);
    assert(!bus.footprint_enabled());
    assert(!bus.footprint().ram_read[0x0000]);

    bus.set_footprint_enabled(true);
    bus.set_cpu_pc(0x8000);
    (void)bus.read(0x0001);       // read-before-write RAM
    bus.write(0x0800, 0x5A);      // page-8 write and later read
    assert(bus.read(0x0800) == 0x5A);
    (void)bus.read(0x1000);       // open-bus read still in RAM range
    bus.write(0x2012, 0x03);      // register write value
    bus.write(0x6000, 0x77);      // ext RAM write
    assert(bus.read(0x6000) == 0x77);
    bus.write(0x4100, 0x20);      // program bank switch affecting high-bank windows
    bus.set_cpu_pc(0x8001);
    (void)bus.read(0x8000);       // resolves the pending bank switch
    bus.write(0x8000, 0x00);      // flash-space write (FWEN=0)

    const auto& fp = bus.footprint();
    assert(fp.ram_read[0x0001]);
    assert(fp.ram_read_before_write[0x0001]);
    assert(fp.ram_write[0x0800] && fp.ram_read[0x0800]);
    assert(!fp.ram_read_before_write[0x0800]);
    assert(fp.ram_read[0x1000] && fp.ram_read_before_write[0x1000]);
    assert(fp.register_write[0x2012 - 0x2000]);
    assert(fp.register_write_values.at(0x2012)[0x03]);
    assert(fp.ext_ram_write[0] && fp.ext_ram_read[0]);
    assert(!fp.ext_ram_read_before_write[0]);
    assert(!fp.flash_reads.empty());
    assert(fp.video_flash_reads.empty()); // no video read yet
    assert(!fp.flash_space_writes.empty());
    assert(!fp.bank_switch_events.empty());
    bool any_page = false;
    for (const bool used : fp.flash_read_pages_1k) any_page = any_page || used;
    assert(any_page);
}

static void test_wp2_upper_ram_variants() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xFF);
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    cvt::MachineBus bus(flash);

    // mirror1k: A10/A11 ignored -> $0800/$0C00 alias $0000/$0400.
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::mirror_1k);
    bus.write(0x0000, 0x5A);
    bus.write(0x0800, 0xA5);
    assert(bus.read(0x0000) == 0xA5); // T1 would fail

    // stuck data bit 0 in upper 2 KiB.
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::stuck_bit0_upper);
    bus.write(0x0800, 0xA5);
    assert(bus.read(0x0800) == 0xA4);

    // open upper variants: writes lost, reads fixed/open-bus.
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::open_upper_zero);
    bus.write(0x0800, 0xA5);
    assert(bus.read(0x0800) == 0x00);
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::open_upper_ff);
    assert(bus.read(0x0800) == 0xFF);
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::open_upper_bus);
    bus.write(0x0800, 0x5A); // write updates latch, no storage
    bus.write(0x0000, 0x11);
    assert(bus.read(0x0000) == 0x11);
    assert(bus.read(0x0800) == 0x11); // open-bus latch, not stored 0x5A

    // partial: stock-touched pages 08/09/0A/0E/0F real; 0B-0D open bus.
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::stock_pages_only);
    bus.write(0x0000, 0x5A);
    bus.write(0x0800, 0xA5);
    bus.write(0x0FFF, 0x3C);
    assert(bus.read(0x0000) == 0x5A);
    assert(bus.read(0x0800) == 0xA5);
    assert(bus.read(0x0FFF) == 0x3C);
    bus.write(0x0B00, 0x77);
    assert(bus.read(0x0000) == 0x5A);
    assert(bus.read(0x0B00) == 0x5A); // open bus, write 0x77 was lost

    // $1000-$1FFF open by default, mirror variant for the prompt's V0 note.
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::full_4k);
    bus.set_low_ram_mirrors_1000(false);
    bus.write(0x0010, 0x11);
    (void)bus.read(0x0000); // move the open-bus latch
    assert(bus.read(0x1010) != 0x11);
    bus.set_low_ram_mirrors_1000(true);
    assert(bus.read(0x1010) == 0x11);
    bus.write(0x1010, 0x22);
    assert(bus.read(0x0010) == 0x22);
}


static void test_context_mirror2k_variant() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::MachineBus bus(flash);
    bus.set_ram_decode(cvt::BoardMemory::RamDecode::context_mirror_2k);
    // Menu/stub plate ($4100=$77, $4105-$410B=0): mirror2k aliases upper RAM.
    bus.write(0x4100, 0x77);
    bus.write(0x4105, 0x00);
    bus.write(0x4106, 0x00);
    bus.write(0x4107, 0x00);
    bus.write(0x4108, 0x00);
    bus.write(0x4109, 0x00);
    bus.write(0x410A, 0x00);
    bus.write(0x410B, 0x00);
    bus.write(0x0000, 0x5A);
    bus.write(0x0800, 0xA5);
    assert(bus.read(0x0000) == 0xA5); // T1 fails in menu/loader context
    // Launch-blob/probe register plate leaves the menu state: full4k.
    bus.write(0x4107, 0x3F);
    bus.write(0x0800, 0x3C);
    assert(bus.read(0x0000) == 0xA5); // distinct again
    assert(bus.read(0x0800) == 0x3C);
    // A lone $4100 change also leaves the menu plate.
    bus.write(0x4107, 0x00);
    bus.write(0x4100, 0x77);
    // Re-enter menu plate then leave via $4105.
    bus.write(0x4100, 0x70);
    bus.write(0x00CE, 0x11);
    bus.write(0x08CE, 0x22);
    assert(bus.read(0x00CE) == 0x11);
    bus.write(0x4100, 0x77);
    assert(bus.read(0x00CE) == 0x11); // menu plate re-entered
    assert(bus.read(0x08CE) == 0x11); // alias of $00CE
    bus.write(0x08CE, 0x22);
    assert(bus.read(0x00CE) == 0x22);
    bus.write(0x4105, 0x20); // leave menu plate: full4k
    bus.write(0x00CE, 0x33);
    assert(bus.read(0x00CE) == 0x33);
    bus.write(0x08CE, 0x44);
    assert(bus.read(0x08CE) == 0x44); // distinct again
    assert(bus.read(0x00CE) == 0x33);
}

static void test_flash_fwen_writes_and_timing_risk() {
    std::vector<std::uint8_t> flash(cvt::SpansionFlash::kSizeBytes, 0xEA);
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05);
    // FWEN=0 (default): $8000+ writes go to the legacy aperture decoder,
    // not to the flash command register.
    bus.write(0x8000, 0x12);
    assert(!bus.flash_device().in_unknown_state());
    assert(bus.flash_device_write_cycles() == 0);
    // FWEN=1: writes reach the flash command register (invalid sequence).
    bus.write(0x410B, 0x08);
    bus.write(0x8000, 0x12);
    assert(bus.flash_device().in_unknown_state());
    assert(bus.flash_device_write_cycles() == 1);
    bus.flash_device().reset();

    // Timing risk: slow tACC 2000 ns and a read in the same CPU cycle after
    // a bank switch is flagged; normal 100 ns at >=1 cycle is not.
    bus.set_cpu_cycle(0);
    auto timing = bus.flash_device().timing();
    timing.access_ns = 2000.0;
    timing.page_access_ns = 2000.0;
    bus.flash_device().set_timing(timing);
    bus.write(0x4100, 0x20);
    (void)bus.read(0x8000);
    assert(bus.flash_timing_risk_events() == 1);
    cvt::MachineBus normal(flash);
    normal.write(0x411C, 0x05);
    normal.set_cpu_cycle(0);
    normal.write(0x4100, 0x20);
    normal.set_cpu_cycle(4);
    (void)normal.read(0x8000);
    assert(normal.flash_timing_risk_events() == 0);
}

int main() {
    test_profiles_and_t1();
    test_machine_bus_profile_and_flash_device();
    test_flash_program_visible_to_bus();
    test_flash_timing_wait_states();
    test_footprint_recorder();
    test_wp2_upper_ram_variants();
    test_context_mirror2k_variant();
    test_flash_fwen_writes_and_timing_risk();
    std::cout << "board memory oracle tests passed\n";
}
