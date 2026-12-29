#include "machine_bus.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static void test_mmc3_inferred_program_bank_forwarding() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    constexpr std::size_t bank20 = 0x20u * 0x2000u;
    flash[bank20] = 0x6D;
    cvt::MachineBus bus(flash);

    // $8000 even selects program-bank register 6; $8001 odd writes it.
    bus.write(0xA131, 0x01); // fixed profile A131 write is a no-op
    assert(bus.bank_register(0x4106) == 0x00);
    bus.write(0x4105, 0x20); // IVRCH already set
    bus.write(0x8000, 0x26); // D5 comes from $4105, not the MMC3 value
    bus.write(0x8001, 0x20);
    assert(bus.read(0x8000) == 0x6D);
    assert(bus.bank_register(0x4107) == 0x20);
    assert((bus.bank_register(0x4105) & 0x20) != 0);
}

static void test_mmc3_inferred_chr_and_mirroring_forwarding() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x1000] = 0x7A;
    cvt::MachineBus bus(flash);

    // Selector 0 maps the odd data write to $2016 (A9 video bank 0).
    bus.write(0x8000, 0x00);
    bus.write(0x8001, 0x04);
    assert(bus.ppu_vram_read(0x0000) == 0x7A);

    // Compatibility inference: the shipped image and Python reference
    // forward legacy MMC3 $A000 D0 directly to $4106.D0 (no inversion).
    // A9 defines $4106.D0 directly (0=horizontal, 1=vertical) but does not
    // define this legacy translation.
    bus.write(0xA000, 0x00);
    assert(bus.bank_register(0x4106) == 0x00);
    bus.ppu().set_vram_byte(0x000, 0x33);
    assert(bus.ppu_vram_read(0x2800) == 0x33); // horizontal mirror of page 0
    bus.write(0xA000, 0x01);
    assert(bus.bank_register(0x4106) == 0x01);
    bus.ppu().set_vram_byte(0x400, 0x44);
    assert(bus.ppu_vram_read(0x2800) == 0x44); // vertical bottom page
}

static void test_fwen_disables_old_mapper_forwarding() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x4105, 0x00);
    bus.write(0x410B, 0x08); // A9 FWEN=1: old program method inactive
    bus.write(0x8000, 0x06);
    assert(bus.bank_register(0x4105) == 0x00);
}


static void test_mmc3_8000_keeps_4105_ivrch() {
    // T1 A9 p.26: $4105.D5 is IVRCH; MMC3 has no bit 5.
    std::vector<std::uint8_t> flash(16u*1024u*1024u,0);
    cvt::MachineBus bus(flash);
    bus.write(0x4105,0x20);   // IVRCH=1
    bus.write(0x8000,0x06);   // MMC3 value without bit 5
    assert((bus.bank_register(0x4105) & 0x20) != 0); // D5 preserved
    assert((bus.bank_register(0x4105) & 0x1F) == 0x06);
    bus.write(0x4105,0x00);
    bus.write(0x8000,0x26);   // stray bit 5 must not enable IVRCH
    assert((bus.bank_register(0x4105) & 0x20) == 0);
    assert((bus.bank_register(0x4105) & 0x1F) == 0x06);
}

int main() {
    test_mmc3_inferred_program_bank_forwarding();
    test_mmc3_inferred_chr_and_mirroring_forwarding();
    test_fwen_disables_old_mapper_forwarding();
    test_mmc3_8000_keeps_4105_ivrch();
    std::cout << "VT18 legacy mapper tests passed\n";
}
