#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_dma_256_from_banked_flash_to_oam() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    constexpr std::size_t bank3c = 0x3Cu * 0x2000u;
    for (std::size_t i = 0; i < 256; ++i)
        flash[bank3c + i] = static_cast<std::uint8_t>(i ^ 0xA5);
    cvt::MachineBus bus(flash);
    bus.write(0x4034, 0x00); // 256 bytes, OAM target, offset $00
    bus.write(0x4014, 0x80); // source $8000
    bus.write(0x2003, 0x00);
    assert(bus.read(0x2004) == 0xA5);
    bus.write(0x2003, 0xFF);
    assert(bus.read(0x2004) == static_cast<std::uint8_t>(0xFF ^ 0xA5));
}

static void test_dma_block_stop_64_byte_mode() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    for (unsigned i = 0; i < 16; ++i)
        bus.write(static_cast<std::uint16_t>(0x0030 + i),
                  static_cast<std::uint8_t>(0x40 + i));
    bus.write(0x4034, 0x3C); // 64-byte mode, source offset $30, OAM target
    bus.write(0x4014, 0x00); // only 16 bytes remain before the $40 boundary
    bus.write(0x2003, 0x00);
    assert(bus.read(0x2004) == 0x40);
    bus.write(0x2003, 0x0F);
    assert(bus.read(0x2004) == 0x4F);
    bus.write(0x2003, 0x10);
    assert(bus.read(0x2004) == 0x00);
}

static void test_native_oam_dma_has_no_cpu_stall() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);

    // U10 is IMAGE-PROVEN: charging the conventional 513-cycle $4014 stall
    // changes captured frames on 68 of the 240 titles, while 0 leaves every
    // title unchanged (research/evidence/frozen_model/U10_OAM_DMA.json).
    bus.write(0x4014, 0x80);
    assert(bus.take_dma_stall() == 0);

    // The transfer itself is unchanged.
    bus.write(0x2003, 0x00);
    assert(bus.read(0x2004) == 0x00);
}

int main() {
    test_dma_256_from_banked_flash_to_oam();
    test_dma_block_stop_64_byte_mode();
    test_native_oam_dma_has_no_cpu_stall();
    std::cout << "VT18 DMA tests passed\n";
}
