#include "flash_device.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static std::uint64_t w(cvt::SpansionFlash& f, std::uint32_t addr,
                       std::uint16_t value, std::uint64_t cycle) {
    f.write_cycle(addr, value, cycle);
    return cycle + std::max<std::uint64_t>(1, f.minimum_write_cycles());
}

static std::uint64_t unlock_x16(cvt::SpansionFlash& f, std::uint64_t cycle) {
    cycle = w(f, 0x555, 0x00AA, cycle);
    cycle = w(f, 0x2AA, 0x0055, cycle);
    return cycle;
}

static void test_geometry_and_identification() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    assert(f.size_bytes() == 16u * 1024u * 1024u);
    assert(cvt::SpansionFlash::sector_count() == 128);
    assert(cvt::SpansionFlash::sector_size_bytes() == 128u * 1024u);
    assert(cvt::SpansionFlash::page_size_bytes() == 16);

    auto c = unlock_x16(f, 0);
    c = w(f, 0x555, 0x0090, c);
    assert(f.read_bus(0x00, c) == cvt::SpansionFlash::kManufacturerId);
    assert(f.read_bus(0x01, c) == cvt::SpansionFlash::kDeviceIdWord);
    assert(f.read_bus(0x0E, c) == cvt::SpansionFlash::kDeviceIdWord2);
    assert(f.read_bus(0x0F, c) == cvt::SpansionFlash::kDeviceIdWord3);
    c = w(f, 0x00, 0x00F0, c);
    assert(f.read_bus(0x00, c) == 0xFFFF); // reset restored array mode
}

static void test_cfi_x16_and_x8() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image, cvt::SpansionFlash::AddressMode::x16);
    auto c = w(f, 0x55, 0x0098, 0);
    assert(f.read_bus(0x10, c) == 0x0051); // Q
    assert(f.read_bus(0x11, c) == 0x0052); // R
    assert(f.read_bus(0x12, c) == 0x0059); // Y
    assert(f.read_bus(0x27, c) == 0x0018); // 128 Mbit
    assert(f.read_bus(0x2D, c) == 0x007F); // 128 sectors - 1
    assert(f.read_bus(0x2F, c) == 0x0000);
    assert(f.read_bus(0x30, c) == 0x0002);
    assert(f.read_bus(0x4C, c) == 0x0002); // 8-word page
    c = w(f, 0, 0x00F0, c);

    cvt::SpansionFlash f8(image, cvt::SpansionFlash::AddressMode::x8);
    c = w(f8, 0xAA, 0x98, 0);
    assert(f8.read_bus(0x20, c) == 0x51);
    assert(f8.read_bus(0x22, c) == 0x52);
    assert(f8.read_bus(0x24, c) == 0x59);
}

static void test_program_polling_and_and_semantics() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    auto c = unlock_x16(f, 0);
    c = w(f, 0x555, 0x00A0, c);
    f.write_cycle(0x1000, 0x12F4, c);
    const auto program_cycle = c;
    assert(f.is_busy(program_cycle));
    const auto poll1 = f.read_bus(0x1000, program_cycle + 1);
    const auto poll2 = f.read_bus(0x1000, program_cycle + 2);
    assert((poll1 & 0x80) == 0); // DQ7=0 -> polling gives 0
    assert(((poll1 ^ poll2) & 0x40) != 0); // DQ6 toggle
    assert(f.read_array_word(0x1000) == 0x12F4);
    const auto done = f.busy_until_cycle() + 1;
    assert(!f.is_busy(done));
    assert(f.read_bus(0x1000, done) == 0x12F4);
    // Programming can only clear bits: 0x12F4 & 0x00F0 = 0x00F0.
    auto c2 = unlock_x16(f, done);
    c2 = w(f, 0x555, 0x00A0, c2);
    f.write_cycle(0x1000, 0x00F0, c2);
    assert(f.read_array_word(0x1000) == 0x00F0);
}

static void test_sector_erase_and_isolated_neighbor() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xA5);
    cvt::SpansionFlash f(image);
    const std::uint32_t sector1_word = (cvt::SpansionFlash::kSectorSizeBytes / 2u);
    auto c = unlock_x16(f, 0);
    c = w(f, 0x555, 0x0080, c);
    c = w(f, 0x555, 0x00AA, c);
    c = w(f, 0x2AA, 0x0055, c);
    f.write_cycle(sector1_word, 0x0030, c);
    const auto erase_cycle = c;
    assert(f.is_busy(erase_cycle));
    const auto poll = f.read_bus(sector1_word, erase_cycle + 1);
    assert((poll & 0x80) == 0);
    assert((poll & 0x08) != 0);
    assert(f.read_array_byte(cvt::SpansionFlash::kSectorSizeBytes) == 0xFF);
    assert(f.read_array_byte(0) == 0xA5); // other sector untouched
    const auto done = f.busy_until_cycle() + 1;
    assert(!f.is_busy(done));
    auto c2 = unlock_x16(f, done);
    c2 = w(f, 0x555, 0x0090, c2);
    assert(f.read_bus(0x00, c2) == 0x0001);
}

static void test_x8_program_and_timing() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash::Timing timing;
    timing.bus_cycle_ns = 1000.0;
    timing.program_typ_us = 10.0; // 10 cycles
    cvt::SpansionFlash f(image, cvt::SpansionFlash::AddressMode::x8, timing);
    auto c = w(f, 0xAAA, 0xAA, 0);
    c = w(f, 0x555, 0x55, c);
    c = w(f, 0xAAA, 0xA0, c);
    f.write_cycle(0x20, 0x5A, c);
    const auto program_cycle = c;
    assert(f.is_busy(program_cycle + 9));
    assert(!f.is_busy(program_cycle + 10));
    assert(f.read_array_byte(0x20) == 0x5A);
    assert(f.read_latency_ns(0x00, 0x0F) == 35.0);
    assert(f.read_latency_ns(0x00, 0x10) == 100.0);
    assert(f.read_latency_ns_bytes(0x100, 0x10F) == 35.0);
    assert(f.read_latency_ns_bytes(0x100, 0x110) == 100.0);
}

static void test_datasheet_timing_fields_and_wait_cycles() {
    cvt::SpansionFlash::Timing t100;
    assert(t100.read_cycle_ns == 100.0);
    assert(t100.access_ns == 100.0);
    assert(t100.ce_access_ns == 100.0);
    assert(t100.page_access_ns == 35.0);
    assert(t100.oe_access_ns == 35.0);
    assert(t100.output_hold_ns == 0.0);
    assert(t100.output_disable_ns == 20.0);
    assert(t100.oe_hold_ns == 10.0);
    assert(t100.ce_hold_ns == 35.0);
    assert(t100.write_cycle_ns == 100.0);
    assert(t100.address_setup_ns == 0.0);
    assert(t100.address_hold_ns == 45.0);
    assert(t100.data_setup_ns == 45.0);
    assert(t100.data_hold_ns == 0.0);
    assert(t100.oe_high_toggle_ns == 20.0);
    assert(t100.read_recovery_ns == 0.0);
    assert(t100.ce_setup_ns == 0.0);
    assert(t100.ce_hold_write_ns == 0.0);
    assert(t100.write_pulse_ns == 35.0);
    assert(t100.write_pulse_high_ns == 30.0);
    assert(t100.program_typ_us == 60.0);
    assert(t100.accelerated_program_us == 54.0);
    assert(t100.sector_erase_typ_s == 1.0);
    assert(t100.chip_erase_typ_s == 128.0);
    assert(t100.reset_pulse_ms == 1.0);
    assert(t100.reset_ready_ms == 1.0);
    assert(t100.reset_high_ns == 50.0);
    assert(t100.vcc_setup_us == 50.0);

    const auto t80 = cvt::SpansionFlash::Timing::s29gl128n_80ns();
    assert(t80.access_ns == 80.0 && t80.page_access_ns == 25.0 &&
           t80.write_cycle_ns == 80.0);
    const auto t90 = cvt::SpansionFlash::Timing::s29gl128n_90ns();
    assert(t90.access_ns == 90.0 && t90.page_access_ns == 25.0 &&
           t90.write_cycle_ns == 90.0);
    assert(cvt::SpansionFlash::wait_cycles_for_latency(100.0, 555.0) == 0);
    assert(cvt::SpansionFlash::wait_cycles_for_latency(100.0, 200.0) == 0);
    assert(cvt::SpansionFlash::wait_cycles_for_latency(2000.0, 555.0) == 3);

    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    assert(f.timing_parameters_valid());
    assert(f.program_busy_cycles() == 109); // ceil(60us / 555ns)
    assert(f.sector_erase_busy_cycles() == 1801802); // ceil(1s / 555ns)
    // A write closer than tWC is rejected and counted.
    w(f, 0x555, 0x00AA, 0);
    const auto violations = f.write_timing_violations();
    f.write_cycle(0x2AA, 0x0055, 0); // same cycle: 0 < tWC
    assert(f.write_timing_violations() == violations + 1);
    assert(f.write_timing_violations() > 0);
    // RESET# pulse shorter than tRP is rejected.
    assert(!f.hardware_reset(1000, 500000.0));
    assert(f.reset_timing_violations() == 1);
    assert(f.hardware_reset(1000, 1000000.0));
    assert(f.is_busy(1000));
    assert(!f.is_busy(1000 + 1802)); // ceil(1ms / 555ns)
}


static void test_density_geometry_and_cfi() {
    std::vector<std::uint8_t> img256(32u * 1024u * 1024u, 0xFF);
    cvt::SpansionFlash f256(img256, cvt::SpansionFlash::AddressMode::x16,
                            cvt::SpansionFlash::Timing{},
                            cvt::SpansionFlash::Density::gl256n);
    assert(f256.size_bytes() == 32u * 1024u * 1024u);
    assert(f256.device_sectors() == 256);
    auto c = w(f256, 0x555, 0x00AA, 0);
    c = w(f256, 0x2AA, 0x0055, c);
    c = w(f256, 0x555, 0x0090, c);
    assert(f256.read_bus(0x01, c) == cvt::SpansionFlash::kDeviceIdWord);
    assert(f256.read_bus(0x0E, c) == 0x2222);
    c = w(f256, 0x00, 0x00F0, c);
    c = w(f256, 0x55, 0x0098, c);
    assert(f256.read_bus(0x27, c) == 0x0019);
    assert(f256.read_bus(0x2D, c) == 0x00FF);
    std::vector<std::uint8_t> img512(64u * 1024u * 1024u, 0xFF);
    cvt::SpansionFlash f512(img512, cvt::SpansionFlash::AddressMode::x16,
                            cvt::SpansionFlash::Timing{},
                            cvt::SpansionFlash::Density::gl512n);
    assert(f512.size_bytes() == 64u * 1024u * 1024u);
    assert(f512.device_sectors() == 512);
    auto c5 = w(f512, 0x55, 0x0098, 0);
    assert(f512.read_bus(0x27, c5) == 0x001A);
    assert(f512.read_bus(0x2D, c5) == 0x01FF);
}

static void test_write_buffer_program_and_abort() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    auto c = unlock_x16(f, 0);
    c = w(f, 0x1000, 0x0025, c);
    c = w(f, 0x1000, 0x0001, c);
    c = w(f, 0x1000, 0x1234, c);
    c = w(f, 0x1001, 0xABCD, c);
    c = w(f, 0x1000, 0x0029, c);
    assert(f.is_busy(c));
    const auto done = f.busy_until_cycle() + 1;
    assert(!f.is_busy(done));
    assert(f.read_array_word(0x1000) == 0x1234);
    assert(f.read_array_word(0x1001) == 0xABCD);
    auto c2 = unlock_x16(f, done);
    c2 = w(f, 0x2000, 0x0025, c2);
    c2 = w(f, 0x2000, 0x0000, c2);
    c2 = w(f, 0x2000, 0x1111, c2);
    c2 = w(f, 0x2000, 0x0000, c2);
    assert(f.write_buffer_abort());
    const auto abort_status = f.read_bus(0x2000, c2 + 1);
    assert((abort_status & 0x02) != 0);
    assert((abort_status & 0x20) == 0);
    c2 = w(f, 0x555, 0x00AA, c2);
    c2 = w(f, 0x2AA, 0x0055, c2);
    c2 = w(f, 0x555, 0x00F0, c2);
    assert(!f.write_buffer_abort());
}

static void test_invalid_sequence_and_reset() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    auto c = w(f, 0x1234, 0x0012, 0);
    assert(f.in_unknown_state());
    c = w(f, 0x555, 0x00AA, c);
    c = w(f, 0x555, 0x00F0, c);
    assert(!f.in_unknown_state());
    auto c2 = unlock_x16(f, c);
    c2 = w(f, 0x555, 0x0090, c2);
    assert(f.read_bus(0x00, c2) == cvt::SpansionFlash::kManufacturerId);
}

static void test_unlock_bypass_and_powerup_inhibit() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xFF);
    cvt::SpansionFlash f(image);
    f.power_up(true);
    auto c = w(f, 0x555, 0x00AA, 0);
    assert(!f.in_unknown_state());
    c = unlock_x16(f, c);
    c = w(f, 0x555, 0x0020, c);
    c = w(f, 0x0000, 0x00A0, c);
    c = w(f, 0x2000, 0x0055, c);
    const auto done = f.busy_until_cycle() + 1;
    assert(f.read_array_word(0x2000) == 0x0055);
    auto c2 = w(f, 0x0000, 0x0090, done);
    c2 = w(f, 0x0000, 0x0000, c2);
    assert(!f.in_unknown_state());
}

static void test_suspend_resume_and_dq5() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0xA5);
    cvt::SpansionFlash f(image);
    auto c = unlock_x16(f, 0);
    c = w(f, 0x555, 0x0080, c);
    c = w(f, 0x555, 0x00AA, c);
    c = w(f, 0x2AA, 0x0055, c);
    const std::uint32_t sector1_word =
        cvt::SpansionFlash::kSectorSizeBytes / 2u;
    f.write_cycle(sector1_word, 0x0030, c);
    const auto busy = c;
    assert(f.is_busy(busy));
    f.write_cycle(0x0000, 0x00B0, busy + 1);
    assert(f.suspended());
    assert(!f.is_busy(busy + 2));
    assert(f.read_bus(0x00, busy + 2) == 0xA5A5);
    assert((f.read_bus(sector1_word, busy + 2) & 0x80) != 0);
    f.write_cycle(0x0000, 0x0030, busy + 3);
    assert(f.is_busy(busy + 4));
    assert(f.read_array_byte(cvt::SpansionFlash::kSectorSizeBytes) == 0xFF);
    std::vector<std::uint8_t> zeros(cvt::SpansionFlash::kSizeBytes, 0x00);
    cvt::SpansionFlash fz(zeros);
    auto cz = unlock_x16(fz, 0);
    cz = w(fz, 0x555, 0x00A0, cz);
    fz.write_cycle(0x3000, 0x0001, cz);
    const auto poll = fz.read_bus(0x3000, cz + 1);
    assert((poll & 0x20) != 0);
    fz.reset();
    assert(!fz.dq5_latched());
    assert(fz.read_array_byte(0x6000) == 0x00);
}

static void test_pin_faults_and_weak_cells() {
    std::vector<std::uint8_t> image(cvt::SpansionFlash::kSizeBytes, 0x00);
    image[0x10] = 0x5B;
    image[0x11] = 0x23;
    cvt::SpansionFlash f(image);
    assert(f.read_array_byte(0x10) == 0x5B);
    cvt::SpansionFlash::PinFaults p;
    p.data_stuck_low = 0x0001;
    f.set_pin_faults(p);
    assert(f.read_array_byte(0x10) == 0x5A);
    p = {};
    p.data_stuck_high = 0x0001;
    f.set_pin_faults(p);
    image[0x20] = 0x20;
    assert(f.read_array_byte(0x20) == 0x21);
    p = {};
    p.data_open = 0x0001;
    f.set_pin_faults(p);
    assert(f.read_array_byte(0x11) == 0x22);
    p = {};
    p.address_open = 0x0001;
    f.set_pin_faults(p);
    assert(f.read_array_byte(0x11) == 0x5B);
    f.clear_pin_faults();
    f.add_weak_cell_flip(0x10, 0x03);
    assert(f.read_array_byte(0x10) == 0x58);
    f.clear_weak_cell_flips();
    assert(f.read_array_byte(0x10) == 0x5B);
}

int main() {
    test_geometry_and_identification();
    test_cfi_x16_and_x8();
    test_program_polling_and_and_semantics();
    test_sector_erase_and_isolated_neighbor();
    test_x8_program_and_timing();
    test_datasheet_timing_fields_and_wait_cycles();
    test_density_geometry_and_cfi();
    test_write_buffer_program_and_abort();
    test_invalid_sequence_and_reset();
    test_unlock_bypass_and_powerup_inhibit();
    test_suspend_resume_and_dq5();
    test_pin_faults_and_weak_cells();
    std::cout << "Spansion flash device tests passed\n";
}
