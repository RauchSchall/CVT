#include "cpu6502.hpp"
#include "machine_bus.hpp"
#include "machine.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <utility>
#include <iostream>
#include <vector>

static void test_cpu_executes_from_a9_banked_flash() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    constexpr std::size_t bank3c = 0x3Cu * 0x2000u;
    // LDA #$42; STA $10; JMP $8003
    const std::uint8_t program[] = {0xA9, 0x42, 0x85, 0x10, 0x4C, 0x03, 0x80};
    for (std::size_t i = 0; i < sizeof(program); ++i)
        flash[bank3c + i] = program[i];
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;

    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x05); // disable the named opcode-fetch transform
    cvt::Cpu6502<cvt::MachineBus> cpu(bus);
    cpu.reset();
    assert(cpu.pc == 0x8000);
    assert(cpu.step() == 2 && cpu.a == 0x42);
    assert(cpu.step() == 3 && bus.ram(0x10) == 0x42);
    assert(cpu.step() == 3 && cpu.pc == 0x8003);
}

static void test_machine_wrapper_runs_frame() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    constexpr std::size_t bank3c = 0x3Cu * 0x2000u;
    flash[bank3c + 0] = 0x4C; // JMP $8000
    flash[bank3c + 1] = 0x00;
    flash[bank3c + 2] = 0x80;
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    cvt::Machine machine(flash);
    (void)machine.run_frames(1);
    assert(machine.bus().ppu().frame() == 1);
    assert(machine.cpu().pc == 0x8000);
}

static void test_irqvs_vector_switch_is_ignored() {
    // The vt18-240 board ignores $411C.D0: vectors always come from program
    // flash even when the RAM copy is populated.  IMAGE-PROVEN by the
    // 240-in-1 image, whose titles run with this bit set and never expect a
    // RAM-vector redirect.
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0x07FFFA] = 0x34; // NMI
    flash[0x07FFFB] = 0x12;
    flash[0x07FFFC] = 0x56; // reset
    flash[0x07FFFD] = 0x78;
    flash[0x07FFFE] = 0x9A; // IRQ/BRK
    flash[0x07FFFF] = 0xBC;

    cvt::MachineBus bus(flash);
    bus.write(0x0FFA, 0xAA);
    bus.write(0x0FFB, 0xBB);
    bus.write(0x0FFC, 0xCC);
    bus.write(0x0FFD, 0xDD);
    bus.write(0x0FFE, 0xEE);
    bus.write(0x0FFF, 0xFF);
    bus.write(0x411C, 0x01); // IRQVS set, but ignored
    assert(bus.read_vector(0xFFFA) == 0x34);
    assert(bus.read_vector(0xFFFB) == 0x12);
    assert(bus.read_vector(0xFFFE) == 0x9A);
    assert(bus.read_vector(0xFFFF) == 0xBC);
    assert(bus.read_vector(0xFFFC, true) == 0x56);
    assert(bus.read_vector(0xFFFD, true) == 0x78);
}

static void test_cpu_uses_flash_vectors_with_irqvs_set() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    flash[0x07FFFA] = 0x00; // NMI -> $9000
    flash[0x07FFFB] = 0x90;
    flash[0x07FFFC] = 0x00;
    flash[0x07FFFD] = 0x80;
    flash[0x07FFFE] = 0x00; // IRQ -> $A000
    flash[0x07FFFF] = 0xA0;
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x01);
    bus.write(0x0FFA, 0x00); // RAM copies that must be ignored
    bus.write(0x0FFB, 0xB0);
    bus.write(0x0FFE, 0x00);
    bus.write(0x0FFF, 0xC0);

    cvt::Cpu6502<cvt::MachineBus> cpu(bus);
    cpu.reset();
    cpu.nmi_pending = true;
    assert(cpu.step() == 7);
    assert(cpu.pc == 0x9000);

    cpu.i = false;
    cpu.irq_pending = true;
    assert(cpu.step() == 7);
    assert(cpu.pc == 0xA000);
}

static void test_xrestb_reset_vector_and_live_domains() {
    // XRESINIP is strapped low: the reset vector is the $07FFFC alias and
    // the reset bank page is $3C.
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    flash[0x07FFFC] = 0x48; flash[0x07FFFD] = 0xF9;
    flash[0x17FFFC] = 0xB0; flash[0x17FFFD] = 0xE1;
    cvt::Machine machine(flash);
    for (unsigned repeat = 0; repeat < 3; ++repeat) {
        auto& bus = machine.bus();
        bus.write(0x4100, 0x30);
        bus.write(0x4105, 0xFF);
        bus.write(0x4107, 0x11);
        bus.write(0x4108, 0x22);
        bus.write(0x4109, 0x33);
        bus.write(0x410A, 0x00);
        bus.write(0x410B, 0x85);
        bus.write(0x4110, 0x09);
        bus.write(0x4111, 0x0A);
        bus.write(0x411C, 0x81);
        bus.write(0x4101, 0);
        bus.write(0x4102, 0);
        bus.write(0x4104, 1);
        bus.tick_ppu_scanline(1);
        bus.write(0x4014, 0x02); // OAM DMA must not queue a CPU stall
        machine.cpu().i = false;
        machine.cpu().d = true;
        machine.cpu().irq_pending = true;
        machine.cpu().nmi_pending = true;
        machine.cpu().halted = true;

        machine.reset();

        assert(machine.cpu().pc == 0xF948);
        assert(machine.cpu().sp == 0xFD && machine.cpu().i && !machine.cpu().d);
        assert(!machine.cpu().irq_pending && !machine.cpu().nmi_pending &&
               !machine.cpu().halted);
        assert(!bus.irq_line_level());
        assert(bus.take_dma_stall() == 0);
        assert(bus.bank_register(0x4100) == 0);
        assert(bus.bank_register(0x4105) == 0);
        assert(bus.bank_register(0x4107) == 0x3C);
        assert(bus.bank_register(0x410B) == 0);
        assert(bus.bank_register(0x411C) == 0);
        assert(bus.read_vector(0xFFFC, true) == flash[0x07FFFC]);
        assert(bus.read_vector(0xFFFD, true) == flash[0x07FFFD]);
        assert(machine.total_cycles() == 0);
    }
}

static void test_xrestb_reset_preserves_memory_and_host_inputs() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    flash[0x07FFFC] = 0x00; flash[0x07FFFD] = 0x80;
    cvt::MachineBus bus(flash);
    bus.write(0x0010, 0x5A);
    bus.write(0x6000, 0x66);
    bus.ppu().set_vram_byte(0x2000, 0x77);
    bus.ppu().set_oam_byte(0, 0x33);
    bus.ppu().set_palette_byte(0, 0x22);
    bus.set_controller(0, 0x01);
    bus.write(0x4107, 0x55);
    bus.write(0x2000, 0x80);
    bus.write(0x4101, 0);
    bus.write(0x4102, 0);
    bus.write(0x4104, 0);
    bus.tick_ppu_scanline(1);
    assert((bus.read(0x4015) & 0x20) != 0);

    bus.write(0x4100, 1);
    bus.reset();

    assert(bus.ram(0x10) == 0x5A);
    assert(bus.read(0x6000) == 0x66);
    assert(bus.ppu().vram_byte(0x2000) == 0x77);
    assert(bus.ppu().oam_byte(0) == 0x33);
    assert(bus.ppu().palette_byte(0) == 0x22);
    assert(bus.bank_register(0x4100) == 0x00);
    assert(bus.bank_register(0x4107) == 0x3C);
    assert(bus.ppu().control() == 0 && bus.ppu().frame() == 0);
    assert((bus.read(0x4015) & 0xE0) == 0);
    // NES pressed=1 polarity (the fixed board wiring) survives reset.
    assert((bus.read(0x4016) & 1) == 1);
}

static void test_machine_reset_restarts_cpu_and_cycle_counter() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0xEA);
    flash[0x07FFFC] = 0x00; flash[0x07FFFD] = 0x80;
    cvt::Machine machine(flash);
    assert(machine.cpu().pc == 0x8000);
    machine.bus().write(0x411C, 0x05); // menu launcher disables swap45
    assert(machine.step() == 2);
    assert(machine.total_cycles() == 2 && machine.cpu().pc == 0x8001);
    machine.cpu().halted = true;
    machine.reset();
    assert(machine.cpu().pc == 0x8000 && !machine.cpu().halted);
    assert(machine.total_cycles() == 0);
}

static void test_external_sram_16bit_mode_gate() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x6000, 0x5A);
    assert(bus.read(0x6000) == 0x5A);
    bus.write(0x410D, 0x0A);
    // WP5: unbacked $6000-$7FFF reads return open bus and writes are ignored
    // instead of aborting the machine (A9 does not define this access).
    const auto before = bus.unbacked_sram_accesses();
    (void)bus.read(0x6000); // open-bus latch, not SRAM
    bus.write(0x6000, 0x77);
    assert(bus.unbacked_sram_accesses() == before + 2);
    bus.write(0x410D, 0x00);
    assert(bus.read(0x6000) == 0x5A); // the ignored write never landed
}

static void test_rom_reads_do_not_update_the_open_bus_latch() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    flash[0] = 0x41;
    cvt::MachineBus bus(flash);
    bus.write(0x413F, 0x1F);       // open-bus latch
    (void)bus.read(0x8000);        // ROM fetch must not replace the latch
    assert(bus.read(0x4139) == 0x1F);
}

static void test_a9_write_only_registers_read_open_bus() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    for (const std::uint16_t address : {std::uint16_t(0x4030),
                                        std::uint16_t(0x4031),
                                        std::uint16_t(0x4106),
                                        std::uint16_t(0x4107),
                                        std::uint16_t(0x4110)}) {
        cvt::MachineBus bus(flash);
        bus.write(address, 0x42);
        const auto before = bus.model_warning_count();
        assert(bus.read(address) == 0x42); // open-bus latch, not the shadow
        assert(bus.model_warning_count() == before + 1);
        assert(bus.read(address) == 0x42);
        assert(bus.model_warning_count() == before + 1);
    }
}

static void test_clear_pcmben_does_not_stop_pcm_dma() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x411C, 0x07);
    bus.write(0x4030, 0x18); // PCM + DA2 + OP2L
    bus.write(0x4012, 0x00);
    bus.write(0x4013, 0x01);
    bus.write(0x4015, 0x10);
    assert(bus.pcm_dma_active());
    bus.write(0x411C, 0x05); // PCMBEN clear
    assert(bus.pcm_dma_active()); // A9: bank enable only, not a stop
}

static void test_unmodeled_410f_is_not_a_bank_register() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.write(0x410F, 0xFF);       // unmodeled I/O port latch
    assert(bus.bank_register(0x410F) == 0);
    bus.write(0x4110, 0x42);       // modeled HBANK source
    assert(bus.bank_register(0x4110) == 0x42);
    assert(bus.bank_register(0x4110) == 0x42);
}


static void test_a9_internal_chr_still_aliases_nametable() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
        bus.write(0x4105, 0x20); // IVRCH
    bus.write(0x2006, 0x20);
    bus.write(0x2006, 0x00);
    bus.write(0x2007, 0xAB);
    assert(bus.ppu_vram_read(0) == 0xAB); // A9 shared 2 KiB internal VRAM
    assert(bus.ppu_vram_read(0x2000) == 0xAB);
}


static void test_4016_strobe_high_holds_first_bit() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_controller(0, 0x01); // A
    bus.write(0x4016, 1);
    assert((bus.read(0x4016) & 1) == 1); // active-high default: A pressed=1
    assert((bus.read(0x4016) & 1) == 1); // no shift while strobe high
    bus.write(0x4016, 0);
    assert((bus.read(0x4016) & 1) == 1); // A
    assert((bus.read(0x4016) & 1) == 0); // B
}

static void test_feature_recorder_is_diagnostic_only() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    assert(!bus.features().ppu_read[2]);
    (void)bus.read(0x2002);
    assert(bus.features().ppu_read[2]);
    bus.write(0x2000, 0x80);
    assert(bus.features().ppu_write[0]);
    bus.write(0x4014, 0x02); // OAM DMA source page
    assert(bus.features().io_write[0x14]);
    (void)bus.read(0x4016);
    assert(bus.features().io_read[0x16]);
    bus.write(0xA131, 0x01);
    assert(bus.features().a131_write);
    (void)bus.read(0x6000);
    assert(bus.features().ext_ram_read);
    bus.write(0x6000, 0xAA);
    assert(bus.features().ext_ram_write);
    bus.write(0x8000, 0x01); // FWEN=0 legacy mapper path
    assert(bus.features().legacy_mapper_write);
    (void)bus.read(0x3FFA); // $2002 mirror
    assert(bus.features().ppu_read[2]);
    // Recording must not alter the bus value.
    assert((bus.read(0x2002) & 0x1F) == 0);
}

static void test_register_log_keeps_cpu_and_ppu_timing() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    bus.set_register_log_enabled(true);
    bus.set_cpu_cycle(1234);
    bus.write(0x2006, 0x2B);
    const auto& writes = bus.register_log();
    assert(writes.size() == 1);
    assert(writes[0].address == 0x2006);
    assert(writes[0].value == 0x2B);
    assert(writes[0].cpu_cycle == 1234);
    assert(writes[0].frame == 0 && writes[0].line == 0 && writes[0].dot == 0);

    // Register writes remain visible in vblank with their actual position.
    bus.ppu().tick(241u * 341u);
    bus.set_cpu_cycle(1235);
    bus.write(0x2006, 0x60);
    assert(writes.size() == 2);
    assert(writes[1].cpu_cycle == 1235);
    assert(writes[1].line == 241);
}

static void test_a9_2006_low_byte_sets_coarse_x_low_bits() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    // A9 p.38 first row: $2006 second byte AD4:0 = HCOOR5:1, so AD1:0
    // set coarse-X bits 1:0.  The second label row's VCOOR2:1 is a
    // duplicate of the VCOOR2:1 already carried by AD6:5; the p.8
    // Table A1 layout and the p.38 first row are the consistent reading
    // (UNDETERMINED-BY-IMAGE).  The retained $2005 horizontal byte has
    // HCOOR2:1=2, which must NOT override the $2006 AD1:0 value.
    bus.write(0x2005, 0x15); // HCOOR2:1=2, HSCROL3:1=5
    bus.write(0x2005, 0x04); // VSCROL3=1
    bus.write(0x2006, 0x2B);
    bus.write(0x2006, 0x63); // AD1:0=3 -> coarse X bits 1:0 = 3
    bus.ppu().tick(341u * 262u);
    bus.begin_render_raster();
    bus.apply_render_raster_line(1);

    assert(bus.background_scroll_override_x() == 29); // 3*8 + fine X 5
    assert(bus.background_scroll_override_y() == 222); // VCOOR 27*8 + fine Y 6
    assert(bus.background_scroll_override_page_y() == 1); // VCOOR6
}

static void test_a9_2006_xrc_and_ad12_form_fine_y() {
    std::vector<std::uint8_t> flash(16u * 1024u * 1024u, 0);
    cvt::MachineBus bus(flash);
    for (unsigned xrc = 0; xrc < 2; ++xrc) {
        for (unsigned ad12 = 0; ad12 < 2; ++ad12) {
            (void)bus.read(0x2002); // reset shared $2005/$2006 write sequence
            bus.write(0x2005, 0);   // VCOOR5:1 and VSCROL3 = 0
            bus.write(0x2005, 0);
            const auto high = static_cast<std::uint8_t>(
                (xrc << 5) | (ad12 << 4));
            bus.write(0x2006, high);
            bus.write(0x2006, 0);
            bus.ppu().tick(341u * 262u);
            bus.begin_render_raster();
            bus.apply_render_raster_line(1);
            assert(bus.background_scroll_override_y() ==
                   static_cast<int>((xrc << 1) | ad12));
        }
    }
}

int main() {
    test_cpu_executes_from_a9_banked_flash();
    test_4016_strobe_high_holds_first_bit();
    test_a9_internal_chr_still_aliases_nametable();
    test_machine_wrapper_runs_frame();
    test_irqvs_vector_switch_is_ignored();
    test_cpu_uses_flash_vectors_with_irqvs_set();
    test_external_sram_16bit_mode_gate();
    test_xrestb_reset_vector_and_live_domains();
    test_xrestb_reset_preserves_memory_and_host_inputs();
    test_machine_reset_restarts_cpu_and_cycle_counter();
    test_rom_reads_do_not_update_the_open_bus_latch();
    test_unmodeled_410f_is_not_a_bank_register();
    test_feature_recorder_is_diagnostic_only();
    test_register_log_keeps_cpu_and_ppu_timing();
    test_a9_2006_low_byte_sets_coarse_x_low_bits();
    test_a9_2006_xrc_and_ad12_form_fine_y();
    test_a9_write_only_registers_read_open_bus();
    test_clear_pcmben_does_not_stop_pcm_dma();
    std::cout << "VT18 machine bus tests passed\n";
}
