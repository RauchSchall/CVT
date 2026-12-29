#include "program_memory.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

static std::vector<std::uint8_t> bank_tagged_flash() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u);
    for (std::size_t i = 0; i < flash.size(); ++i)
        flash[i] = static_cast<std::uint8_t>((i >> 13) & 0xFF);
    return flash;
}

static void test_reset_block_and_strap_vector() {
    auto flash = bank_tagged_flash();
    cvt::ProgramMemory pm(flash);
    assert(pm.physical_address(0x8000) == 0x078000);
    assert(pm.physical_address(0xA000) == 0x07A000);
    assert(pm.physical_address(0xC000) == 0x07C000);
    assert(pm.physical_address(0xE000) == 0x07E000);
    assert(pm.read(0x8000) == 0x3C);
    assert(pm.read(0xA000) == 0x3D);
    assert(pm.read(0xC000) == 0x3E);
    assert(pm.read(0xE000) == 0x3F);
    assert(pm.read_vector(0xFFFC, true) == 0x3F);
    assert(pm.read_vector(0xFFFD, true) == 0x3F);
    pm.write_register(0x4107, 0x12);
    assert(pm.read(0x8000) == 0x12);
    assert(pm.read_vector(0xFFFC, true) == 0x3F);
}

static void test_ps_page_composition() {
    auto flash = bank_tagged_flash();
    cvt::ProgramMemory pm(flash);
    pm.write_register(0x410B, 0x01);
    pm.write_register(0x410A, 0xA0);
    pm.write_register(0x4107, 0x15);
    assert(pm.physical_address(0x8000) == (0xB5u << 13));
    pm.write_register(0x410B, 0x07);
    pm.write_register(0x4107, 0x6B);
    assert(pm.physical_address(0x8000) == (0x6Bu << 13));
}

static void test_a9_extended_high_bank() {
    auto flash = bank_tagged_flash();
    cvt::ProgramMemory pm(flash);
    pm.write_register(0x410B, 0x00);
    pm.write_register(0x411C, 0x20);
    pm.write_register(0x4105, 0x00);
    pm.write_register(0x4110, 0x05);
    pm.write_register(0x4107, 0x00);
    assert(pm.physical_address(0x8000) == (5u << 21));
}

int main() {
    test_reset_block_and_strap_vector();
    test_ps_page_composition();
    test_a9_extended_high_bank();
    std::cout << "VT18 program memory tests passed\n";
}
