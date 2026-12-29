#include "cpu6502.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>

struct TestBus {
    std::array<std::uint8_t, 65536> memory{};
    std::uint32_t dma_stall{0};
    bool irq_line{false};

    std::uint8_t read(std::uint16_t a) { return memory[a]; }
    void write(std::uint16_t a, std::uint8_t v) { memory[a] = v; }
    std::uint8_t read_opcode(std::uint16_t a) { return memory[a]; }
    std::uint8_t read_vector(std::uint16_t a, bool = false) { return memory[a]; }
    bool irq_line_level() const { return irq_line; }
    std::uint32_t take_dma_stall() {
        const auto n = dma_stall; dma_stall = 0; return n;
    }
};

static void test_load_store_flags_and_page_cross() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0xA9; b.memory[0x8001] = 0x80; // LDA #$80
    b.memory[0x8002] = 0xBD; b.memory[0x8003] = 0xFF; b.memory[0x8004] = 0x20; // LDA $20FF,X
    b.memory[0x2100] = 0x00;
    cvt::Cpu6502<TestBus> cpu(b);
    cpu.reset();
    assert(cpu.step() == 2 && cpu.a == 0x80 && cpu.n && !cpu.z);
    cpu.x = 1;
    assert(cpu.step() == 5 && cpu.a == 0x00 && cpu.z && !cpu.n);
}

static void test_zero_page_wrap_and_indirect_indexed() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0xA1; b.memory[0x8001] = 0xFF; // LDA ($FF,X)
    b.memory[0x00FF] = 0x34; b.memory[0x0000] = 0x12;
    b.memory[0x1234] = 0x5A;
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.x = 0;
    assert(cpu.step() == 6 && cpu.a == 0x5A);
}

static void test_branch_timing_and_wrap() {
    TestBus b;
    b.memory[0xFFFC] = 0xFE; b.memory[0xFFFD] = 0x80;
    b.memory[0x80FE] = 0xD0; b.memory[0x80FF] = 0xFE; // BNE -2
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.z = false;
    assert(cpu.step() == 4 && cpu.pc == 0x80FE);
    cpu.z = true;
    assert(cpu.step() == 2 && cpu.pc == 0x8100);
}

static void test_stack_jsr_rts_and_status() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x20; b.memory[0x8001] = 0x10; b.memory[0x8002] = 0x80;
    b.memory[0x8010] = 0x48; // PHA
    b.memory[0x8011] = 0x68; // PLA
    b.memory[0x8012] = 0x60; // RTS
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.a = 0xA5;
    assert(cpu.step() == 6 && cpu.pc == 0x8010 && cpu.sp == 0xFB);
    assert(cpu.step() == 3 && b.memory[0x01FB] == 0xA5);
    assert(cpu.step() == 4 && cpu.a == 0xA5 && cpu.sp == 0xFB);
    assert(cpu.step() == 6 && cpu.pc == 0x8003 && cpu.sp == 0xFD);
}

static void test_nmi_irq_and_brk_vectors() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0xFFFA] = 0x00; b.memory[0xFFFB] = 0x90;
    b.memory[0xFFFE] = 0x00; b.memory[0xFFFF] = 0xA0;
    b.memory[0x8000] = 0xEA;
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.nmi();
    assert(cpu.step() == 7 && cpu.pc == 0x9000 && cpu.sp == 0xFA);
    cpu.pc = 0x8123; cpu.i = false; cpu.irq();
    assert(cpu.step() == 7 && cpu.pc == 0xA000 && cpu.sp == 0xF7);
    cpu.pc = 0x8000; cpu.sp = 0xFD;
    b.memory[0x8000] = 0x00;
    assert(cpu.step() == 7 && cpu.pc == 0xA000 && cpu.sp == 0xFA);
    assert(b.memory[0x01FB] & 0x10);
}

static void test_firmware_extensions_and_reserved_nops() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x1A; // INA
    b.memory[0x8001] = 0x34; b.memory[0x8002] = 0x10; // BIT $10,X
    b.memory[0x8003] = 0x92; b.memory[0x8004] = 0x20; // STA ($20)
    b.memory[0x8005] = 0x13; // inferred one-byte NOP
    b.memory[0x8006] = 0xE2; b.memory[0x8007] = 0x44; // inferred two-byte NOP
    b.memory[0x0010] = 0x40; b.memory[0x0020] = 0x00; b.memory[0x0021] = 0x30;
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.a = 0xFF;
    assert(cpu.step() == 2 && cpu.a == 0 && cpu.z);
    cpu.x = 0; cpu.a = 0xFF;
    assert(cpu.step() == 4 && !cpu.z && !cpu.n && cpu.v);
    cpu.a = 0x77;
    assert(cpu.step() == 5 && b.memory[0x3000] == 0x77);
    assert(cpu.step() == 2 && cpu.pc == 0x8006);
    assert(cpu.step() == 2 && cpu.pc == 0x8008);
    assert(cvt::Cpu6502<TestBus>::supports(0x13));
    assert(!cvt::Cpu6502<TestBus>::supports(0x02));
}

static void test_jmp_indirect_page_wrap_and_dma_stall() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x6C; b.memory[0x8001] = 0xFF; b.memory[0x8002] = 0x12;
    b.memory[0x12FF] = 0x34; b.memory[0x1200] = 0x56; b.memory[0x1300] = 0x99;
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    b.dma_stall = 513;
    assert(cpu.step() == 518 && cpu.pc == 0x5634);
}


static void test_jmp_absolute_indexed_indirect_a9() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x7C; // JMP ($1234,X), A9 p.58, six cycles
    b.memory[0x8001] = 0x34; b.memory[0x8002] = 0x12;
    b.memory[0x1235] = 0x78; b.memory[0x1236] = 0x56;
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.x = 1;
    assert(cpu.step() == 6 && cpu.pc == 0x5678);
    assert(cvt::Cpu6502<TestBus>::supports(0x7C));
}

static void test_accumulator_shifts_and_rotates() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x0A; // ASL A
    b.memory[0x8001] = 0x2A; // ROL A
    b.memory[0x8002] = 0x4A; // LSR A
    b.memory[0x8003] = 0x6A; // ROR A
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    cpu.a = 0x81;
    assert(cpu.step() == 2 && cpu.a == 0x02 && cpu.c);
    assert(cpu.step() == 2 && cpu.a == 0x05 && !cpu.c);
    assert(cpu.step() == 2 && cpu.a == 0x02 && cpu.c);
    assert(cpu.step() == 2 && cpu.a == 0x81 && !cpu.c);
}



static void test_documented_cycle_model() {
    {
        TestBus b;
        b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
        b.memory[0x8000] = 0xD0; b.memory[0x8001] = 0x00; // BNE taken
        cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
        cpu.z = false;
        assert(cpu.step() == 3);
    }
    {
        TestBus b;
        b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
        b.memory[0x8000] = 0xBD; // LDA $20FF,X
        b.memory[0x8001] = 0xFF; b.memory[0x8002] = 0x20;
        b.memory[0x2100] = 0x42;
        cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
        cpu.x = 1;
        assert(cpu.step() == 5 && cpu.a == 0x42);
    }
}

static void test_immediate_irq_latency_override() {
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0xFFFE] = 0x00; b.memory[0xFFFF] = 0x90;
    b.memory[0x8000] = 0x58; // CLI
    cvt::Cpu6502<TestBus> cpu(b); cpu.reset();
    // The fixed vt18-240menu profile defaults to immediate I updates.
    assert(cpu.step() == 2 && !cpu.i);
    cpu.irq_pending = true;
    assert(cpu.step() == 7 && cpu.pc == 0x9000);
}

static void test_bit_immediate_preserves_n_and_v() {
    // T1 A9 p.58 note 1: BIT #imm sets Z from A&M and leaves N and V alone.
    TestBus b;
    b.memory[0xFFFC] = 0x00; b.memory[0xFFFD] = 0x80;
    b.memory[0x8000] = 0x89; b.memory[0x8001] = 0x40; // BIT #$40
    cvt::Cpu6502<TestBus> cpu(b);
    cpu.reset();
    cpu.a = 0x00; cpu.n = true; cpu.v = false;
    assert(cpu.step() == 2 && cpu.z && cpu.n && !cpu.v);
    cpu.pc = 0x8000;
    cpu.n = false; cpu.v = true;
    assert(cpu.step() == 2 && cpu.z && !cpu.n && cpu.v);
    cpu.pc = 0x8000;
    cpu.a = 0x40;
    assert(cpu.step() == 2 && !cpu.z && !cpu.n && cpu.v);
}

static void test_all_documented_firmware_opcodes_are_present() {
    // Exact inventory cardinality: A9 detail table (documented + $7C),
    // six firmware extensions, and four inferred one-byte NOP encodings.
    unsigned count = 0;
    for (unsigned op = 0; op < 256; ++op)
        if (cvt::Cpu6502<TestBus>::supports(static_cast<std::uint8_t>(op))) ++count;
    assert(count == 163); // includes the A9 p.58 note 1 BIT #imm ($89)
}

int main() {
    test_load_store_flags_and_page_cross();
    test_zero_page_wrap_and_indirect_indexed();
    test_branch_timing_and_wrap();
    test_stack_jsr_rts_and_status();
    test_nmi_irq_and_brk_vectors();
    test_firmware_extensions_and_reserved_nops();
    test_jmp_indirect_page_wrap_and_dma_stall();
    test_jmp_absolute_indexed_indirect_a9();
    test_accumulator_shifts_and_rotates();
    test_documented_cycle_model();
    test_immediate_irq_latency_override();
    test_bit_immediate_preserves_n_and_v();
    test_all_documented_firmware_opcodes_are_present();
    std::cout << "CVT CPU tests passed\n";
}
