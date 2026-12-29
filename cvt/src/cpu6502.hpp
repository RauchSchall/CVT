#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace cvt {

class IllegalOpcode final : public std::runtime_error {
public:
    IllegalOpcode(std::uint8_t opcode, std::uint16_t pc);
    // WP5: include the last 16 opcode PCs so illegal-opcode hits are easy to
    // trace back to the caller.
    IllegalOpcode(std::uint8_t opcode, std::uint16_t pc,
                  const std::array<std::uint16_t,16>& recent);
    [[nodiscard]] std::uint8_t opcode() const noexcept { return opcode_; }
    [[nodiscard]] std::uint16_t pc() const noexcept { return pc_; }
private:
    std::uint8_t opcode_;
    std::uint16_t pc_;
};

enum class AddressMode : std::uint8_t {
    Implied, Accumulator, Immediate, ZeroPage, ZeroPageX, ZeroPageY,
    Absolute, AbsoluteX, AbsoluteY, IndexedIndirect, IndirectIndexed,
    ZeroPageIndirect, Relative, Indirect, AbsoluteIndexedIndirect
};

enum class Operation : std::uint8_t {
    Invalid, Nop, Brk, Ora, Asl, Php, Bpl, Clc, Jsr, And, Bit, Rol, Plp,
    Bmi, Sec, Rti, Eor, Lsr, Pha, Jmp, Bvc, Cli, Rts, Adc, Ror, Pla,
    Bvs, Sei, Sta, Sty, Stx, Dey, Txa, Bcc, Tya, Txs, Ldy, Lda, Ldx,
    Tay, Tax, Bcs, Clv, Tsx, Cpy, Dec, Iny, Cmp, Dex, Bne, Cld, Cpx,
    Sbc, Inc, Inx, Beq, Sed, Ina, BitZpX, Dea, StaZpIndirect, Phx
};

struct Instruction {
    Operation operation{Operation::Invalid};
    AddressMode mode{AddressMode::Implied};
    std::uint8_t cycles{0};
    bool page_cross_penalty{false};
};

[[nodiscard]] const std::array<Instruction, 256>& vt18_opcode_table() noexcept;

template<class Bus>
class Cpu6502 final {
public:
    using TraceCallback = void (*)(void*, std::uint16_t, std::uint8_t,
                                   std::uint8_t);
    // kind: 0 = NMI, 1 = IRQ, 2 = BRK.  Diagnostic only; null in normal mode.
    using InterruptCallback = void (*)(void*, std::uint16_t vector,
                                       std::uint16_t from_pc,
                                       std::uint8_t kind, bool i_before);

    explicit Cpu6502(Bus& bus) noexcept : bus_(bus) {}

    std::uint8_t a{0}, x{0}, y{0}, sp{0xFD};
    std::uint16_t pc{0};
    bool c{false}, z{false}, i{true}, d{false}, v{false}, n{false};
    bool halted{false}, nmi_pending{false}, irq_pending{false};
    bool page_cross{false}, branch_taken{false};

    void set_trace_callback(TraceCallback callback, void* context = nullptr) noexcept {
        trace_callback_ = callback;
        trace_context_ = context;
    }

    void set_interrupt_callback(InterruptCallback callback,
                                void* context = nullptr) noexcept {
        interrupt_callback_ = callback;
        interrupt_context_ = context;
    }

    void reset() {
        if constexpr (requires(Bus& b) { b.read_vector(std::uint16_t{}, true); }) {
            const auto lo = bus_.read_vector(0xFFFC, true);
            const auto hi = bus_.read_vector(0xFFFD, true);
            pc = static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
        } else if constexpr (requires(Bus& b) { b.read_vector(std::uint16_t{}); }) {
            const auto lo = bus_.read_vector(0xFFFC);
            const auto hi = bus_.read_vector(0xFFFD);
            pc = static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
        } else {
            pc = read16(0xFFFC);
        }
        sp = 0xFD;
        i = true;
        d = false;
        halted = false;
        nmi_pending = false;
        irq_pending = false;
        page_cross = false;
        branch_taken = false;
    }

    void nmi() noexcept { nmi_pending = true; }
    void irq() noexcept { irq_pending = true; }

    [[nodiscard]] std::uint8_t status() const noexcept {
        return static_cast<std::uint8_t>(0x20 | (c ? 1 : 0) | (z ? 2 : 0) |
            (i ? 4 : 0) | (d ? 8 : 0) | (v ? 0x40 : 0) | (n ? 0x80 : 0));
    }

    void set_status(std::uint8_t p) noexcept {
        c = (p & 0x01) != 0; z = (p & 0x02) != 0;
        i = (p & 0x04) != 0; d = (p & 0x08) != 0;
        v = (p & 0x40) != 0; n = (p & 0x80) != 0;
    }

    [[nodiscard]] static bool supports(std::uint8_t opcode) noexcept {
        return vt18_opcode_table()[opcode].operation != Operation::Invalid ||
               is_native_one_byte_nop(opcode);
    }

    std::uint32_t step() { return step_inner(); }

private:
    std::uint32_t step_inner() {
        if (halted) return 0;
        if (nmi_pending) {
            nmi_pending = false;
            interrupt_entry(0xFFFA, false, true);
            return 7;
        }
        bool irq_line = irq_pending;
        if constexpr (requires(Bus& b) { b.irq_line_level(); }) {
            irq_line = irq_line || bus_.irq_line_level();
        }
        if (irq_line && !i) {
            irq_pending = false;
            interrupt_entry(0xFFFE, false, false);
            return 7;
        }

        const std::uint16_t opcode_pc = pc;
        recent_pcs_[recent_pc_index_++ & 15u] = opcode_pc;
        const std::uint8_t opcode = fetch_opcode(opcode_pc);
        if constexpr (requires(Bus& b) { b.validate_opcode(opcode, opcode_pc); }) {
            bus_.validate_opcode(opcode, opcode_pc);
        }

        page_cross = false;
        branch_taken = false;

        if (is_native_one_byte_nop(opcode)) {
            pc = static_cast<std::uint16_t>(pc + 1);
            emit_trace(opcode_pc, opcode, 2);
            return collect_dma(2);
        }

        const Instruction ins = vt18_opcode_table()[opcode];
        if (ins.operation == Operation::Invalid) {
            std::array<std::uint16_t,16> history{};
            for (unsigned i = 0; i < 16; ++i)
                history[i] = recent_pcs_[(recent_pc_index_ - 16u + i) & 15u];
            throw IllegalOpcode(opcode, opcode_pc, history);
        }

        // Opcode fetch has consumed one byte. Operands are read unmodified.
        pc = static_cast<std::uint16_t>(pc + 1);
        std::uint32_t cycles = ins.cycles;
        if constexpr (requires(Bus& b) { b.set_instruction_cycles(0u); })
            bus_.set_instruction_cycles(ins.cycles);
        execute(ins, opcode, cycles);
        if constexpr (requires(Bus& b) { b.set_instruction_cycles(0u); })
            bus_.set_instruction_cycles(0u);

        // Documented cycle model: taken branches and page crosses cost their
        // extra cycle.
        if (is_branch(ins.operation)) {
            cycles = branch_taken ? (3u + (page_cross ? 1u : 0u)) : 2u;
        } else if (ins.page_cross_penalty && page_cross) {
            ++cycles;
        }

        emit_trace(opcode_pc, opcode, static_cast<std::uint8_t>(cycles));
        return collect_dma(cycles);
    }

    Bus& bus_;
    TraceCallback trace_callback_{nullptr};
    InterruptCallback interrupt_callback_{nullptr};
    std::array<std::uint16_t,16> recent_pcs_{};
    unsigned recent_pc_index_{0};
    void* trace_context_{nullptr};
    void* interrupt_context_{nullptr};

    [[nodiscard]] static constexpr bool is_native_one_byte_nop(std::uint8_t op) noexcept {
        // Firmware-observed reserved encodings. Their one-byte length is an
        // inference from continuation coherence, not a datasheet opcode rule.
        return op == 0x13 || op == 0x5F || op == 0x93 || op == 0xFB;
    }

    [[nodiscard]] static constexpr bool is_branch(Operation op) noexcept {
        return op == Operation::Bpl || op == Operation::Bmi ||
               op == Operation::Bvc || op == Operation::Bvs ||
               op == Operation::Bcc || op == Operation::Bcs ||
               op == Operation::Bne || op == Operation::Beq;
    }

    [[nodiscard]] std::uint8_t read(std::uint16_t address) {
        return static_cast<std::uint8_t>(bus_.read(address));
    }
    void write(std::uint16_t address, std::uint8_t value) {
        bus_.write(address, value);
    }
    [[nodiscard]] std::uint16_t read16(std::uint16_t address) {
        const auto lo = read(address);
        const auto hi = read(static_cast<std::uint16_t>(address + 1));
        return static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
    }
    [[nodiscard]] std::uint16_t read16_zp(std::uint8_t address) {
        const auto lo = read(address);
        const auto hi = read(static_cast<std::uint8_t>(address + 1));
        return static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
    }
    [[nodiscard]] std::uint8_t fetch_opcode(std::uint16_t address) {
        if constexpr (requires(Bus& b) { b.read_opcode(address); }) {
            return static_cast<std::uint8_t>(bus_.read_opcode(address));
        }
        return read(address);
    }
    void push(std::uint8_t value) {
        write(static_cast<std::uint16_t>(0x0100 | sp), value);
        sp = static_cast<std::uint8_t>(sp - 1);
    }
    [[nodiscard]] std::uint8_t pop() {
        sp = static_cast<std::uint8_t>(sp + 1);
        return read(static_cast<std::uint16_t>(0x0100 | sp));
    }
    void set_zn(std::uint8_t value) noexcept {
        z = value == 0;
        n = (value & 0x80) != 0;
    }
    [[nodiscard]] std::uint16_t resolve(AddressMode mode) {
        switch (mode) {
        case AddressMode::Immediate: {
            const auto address = pc; pc = static_cast<std::uint16_t>(pc + 1); return address;
        }
        case AddressMode::ZeroPage: {
            const auto address = read(pc); pc = static_cast<std::uint16_t>(pc + 1); return address;
        }
        case AddressMode::ZeroPageX: {
            const auto base = read(pc); pc = static_cast<std::uint16_t>(pc + 1);
            return static_cast<std::uint8_t>(base + x);
        }
        case AddressMode::ZeroPageY: {
            const auto base = read(pc); pc = static_cast<std::uint16_t>(pc + 1);
            return static_cast<std::uint8_t>(base + y);
        }
        case AddressMode::Absolute: {
            const auto address = read16(pc); pc = static_cast<std::uint16_t>(pc + 2); return address;
        }
        case AddressMode::AbsoluteX:
        case AddressMode::AbsoluteY: {
            const auto base = read16(pc); pc = static_cast<std::uint16_t>(pc + 2);
            const auto index = mode == AddressMode::AbsoluteX ? x : y;
            const auto address = static_cast<std::uint16_t>(base + index);
            page_cross = (base & 0xFF00) != (address & 0xFF00);
            return address;
        }
        case AddressMode::IndexedIndirect: {
            const auto zp = static_cast<std::uint8_t>(read(pc) + x);
            pc = static_cast<std::uint16_t>(pc + 1);
            return read16_zp(zp);
        }
        case AddressMode::IndirectIndexed: {
            const auto zp = read(pc); pc = static_cast<std::uint16_t>(pc + 1);
            const auto base = read16_zp(zp);
            const auto address = static_cast<std::uint16_t>(base + y);
            page_cross = (base & 0xFF00) != (address & 0xFF00);
            return address;
        }
        case AddressMode::ZeroPageIndirect: {
            const auto zp = read(pc); pc = static_cast<std::uint16_t>(pc + 1);
            return read16_zp(zp);
        }
        case AddressMode::Relative:
        case AddressMode::Implied:
        case AddressMode::Accumulator:
        case AddressMode::Indirect:
        case AddressMode::AbsoluteIndexedIndirect:
            break;
        }
        return 0;
    }

    void interrupt_entry(std::uint16_t vector, bool break_flag, bool nmi_entry) {
        if (interrupt_callback_)
            interrupt_callback_(interrupt_context_, vector, pc,
                                nmi_entry ? 0u : 1u, i);
        const auto old_sp = sp;
        const auto old_pc = pc;
        const auto old_i = i;
        const auto old_d = d;
        try {
            push(static_cast<std::uint8_t>(pc >> 8));
            push(static_cast<std::uint8_t>(pc));
            push(static_cast<std::uint8_t>((status() & ~0x10) | (break_flag ? 0x10 : 0)));
            i = true;
            const auto lo = vector_read(vector);
            const auto hi = vector_read(static_cast<std::uint16_t>(vector + 1));
            pc = static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
        } catch (...) {
            sp = old_sp; pc = old_pc; i = old_i; d = old_d;
            if (nmi_entry) nmi_pending = true;
            else irq_pending = true;
            throw;
        }
    }
    [[nodiscard]] std::uint8_t vector_read(std::uint16_t address) {
        if constexpr (requires(Bus& b) { b.read_vector(address); }) {
            return static_cast<std::uint8_t>(bus_.read_vector(address));
        }
        return read(address);
    }
    [[nodiscard]] std::uint32_t collect_dma(std::uint32_t cycles) {
        if constexpr (requires(Bus& b) { b.take_dma_stall(); }) {
            return cycles + static_cast<std::uint32_t>(bus_.take_dma_stall());
        }
        return cycles;
    }
    void emit_trace(std::uint16_t opcode_pc, std::uint8_t opcode,
                    std::uint8_t cycles) noexcept {
        if (trace_callback_) trace_callback_(trace_context_, opcode_pc, opcode, cycles);
    }

    void branch(bool condition) {
        const auto offset = read(pc);
        pc = static_cast<std::uint16_t>(pc + 1);
        branch_taken = condition;
        page_cross = false;
        if (condition) {
            const auto displacement = offset < 0x80
                ? static_cast<int>(offset) : static_cast<int>(offset) - 0x100;
            const auto target = static_cast<std::uint16_t>(pc + displacement);
            page_cross = (pc & 0xFF00) != (target & 0xFF00);
            pc = target;
        }
    }
    void jsr() {
        const auto target = read16(pc);
        const auto ret = static_cast<std::uint16_t>(pc + 1);
        push(static_cast<std::uint8_t>(ret >> 8));
        push(static_cast<std::uint8_t>(ret));
        pc = target;
    }
    void rts() {
        const auto lo = pop(); const auto hi = pop();
        pc = static_cast<std::uint16_t>((lo | (std::uint16_t(hi) << 8)) + 1);
    }
    void rti() {
        set_status(pop());
        const auto lo = pop(); const auto hi = pop();
        pc = static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
    }
    void brk() {
        if (interrupt_callback_)
            interrupt_callback_(interrupt_context_, 0xFFFEu, pc, 2u, i);
        pc = static_cast<std::uint16_t>(pc + 1);
        push(static_cast<std::uint8_t>(pc >> 8));
        push(static_cast<std::uint8_t>(pc));
        push(static_cast<std::uint8_t>(status() | 0x10));
        i = true;
        const auto lo = vector_read(0xFFFE);
        const auto hi = vector_read(0xFFFF);
        pc = static_cast<std::uint16_t>(lo | (std::uint16_t(hi) << 8));
    }

    void execute(const Instruction& ins, std::uint8_t opcode,
                 std::uint32_t& cycles) {
        const auto op = ins.operation;
        const auto mode = ins.mode;
        std::uint16_t address = 0;
        std::uint8_t value = 0;
        std::uint16_t result = 0;

        switch (op) {
        case Operation::Nop:
            if (mode == AddressMode::Immediate || mode == AddressMode::AbsoluteX) {
                (void)resolve(mode);
            }
            return;
        case Operation::Brk: brk(); return;
        case Operation::Jsr: jsr(); return;
        case Operation::Rts: rts(); return;
        case Operation::Rti: rti(); return;
        case Operation::Jmp:
            if (mode == AddressMode::Absolute) {
                pc = read16(pc);
            } else if (mode == AddressMode::AbsoluteIndexedIndirect) {
                const auto base = read16(pc);
                const auto pointer = static_cast<std::uint16_t>(base + x);
                pc = read16(pointer);
            } else {
                const auto pointer = read16(pc);
                // NMOS 6502 JMP (abs) page-wrap behavior.
                const auto high_address = static_cast<std::uint16_t>(
                    (pointer & 0xFF00) | ((pointer + 1) & 0x00FF));
                pc = static_cast<std::uint16_t>(
                    read(pointer) | (std::uint16_t(read(high_address)) << 8));
            }
            return;
        case Operation::Bpl: branch(!n); return;
        case Operation::Bmi: branch(n); return;
        case Operation::Bvc: branch(!v); return;
        case Operation::Bvs: branch(v); return;
        case Operation::Bcc: branch(!c); return;
        case Operation::Bcs: branch(c); return;
        case Operation::Bne: branch(!z); return;
        case Operation::Beq: branch(z); return;
        case Operation::Clc: c = false; return;
        case Operation::Sec: c = true; return;
        case Operation::Cli: i = false; return;
        case Operation::Sei: i = true; return;
        case Operation::Clv: v = false; return;
        case Operation::Cld: d = false; return;
        case Operation::Sed: d = true; return;
        case Operation::Php: push(static_cast<std::uint8_t>(status() | 0x30)); return;
        case Operation::Plp: set_status(pop()); return;
        case Operation::Pha: push(a); return;
        case Operation::Pla: a = pop(); set_zn(a); return;
        case Operation::Phx: push(x); return;
        case Operation::Ina: a = static_cast<std::uint8_t>(a + 1); set_zn(a); return;
        case Operation::Dea: a = static_cast<std::uint8_t>(a - 1); set_zn(a); return;
        case Operation::Dey: y = static_cast<std::uint8_t>(y - 1); set_zn(y); return;
        case Operation::Iny: y = static_cast<std::uint8_t>(y + 1); set_zn(y); return;
        case Operation::Dex: x = static_cast<std::uint8_t>(x - 1); set_zn(x); return;
        case Operation::Inx: x = static_cast<std::uint8_t>(x + 1); set_zn(x); return;
        case Operation::Txa: a = x; set_zn(a); return;
        case Operation::Tya: a = y; set_zn(a); return;
        case Operation::Tay: y = a; set_zn(y); return;
        case Operation::Tax: x = a; set_zn(x); return;
        case Operation::Tsx: x = sp; set_zn(x); return;
        case Operation::Txs: sp = x; return;
        case Operation::StaZpIndirect:
            address = resolve(AddressMode::ZeroPageIndirect);
            write(address, a);
            return;
        default: break;
        }

        // Accumulator shifts/rotates have no memory operand.
        if (mode == AddressMode::Accumulator) {
            switch (op) {
            case Operation::Asl:
                c = (a & 0x80) != 0; a = static_cast<std::uint8_t>(a << 1); set_zn(a); return;
            case Operation::Lsr:
                c = (a & 1) != 0; a = static_cast<std::uint8_t>(a >> 1); set_zn(a); return;
            case Operation::Rol: {
                const bool old_c = c; c = (a & 0x80) != 0;
                a = static_cast<std::uint8_t>((a << 1) | (old_c ? 1 : 0)); set_zn(a); return;
            }
            case Operation::Ror: {
                const bool old_c = c; c = (a & 1) != 0;
                a = static_cast<std::uint8_t>((a >> 1) | (old_c ? 0x80 : 0)); set_zn(a); return;
            }
            default: break;
            }
        }

        address = resolve(mode);
        switch (op) {
        case Operation::Ora: a = static_cast<std::uint8_t>(a | read(address)); set_zn(a); break;
        case Operation::And: a = static_cast<std::uint8_t>(a & read(address)); set_zn(a); break;
        case Operation::Eor: a = static_cast<std::uint8_t>(a ^ read(address)); set_zn(a); break;
        case Operation::Adc:
            value = read(address);
            result = static_cast<std::uint16_t>(a) + value + (c ? 1 : 0);
            v = ((~(a ^ value) & (a ^ result) & 0x80) != 0);
            c = result > 0xFF;
            a = static_cast<std::uint8_t>(result); set_zn(a); break;
        case Operation::Sbc:
            value = static_cast<std::uint8_t>(read(address) ^ 0xFF);
            result = static_cast<std::uint16_t>(a) + value + (c ? 1 : 0);
            v = ((~(a ^ value) & (a ^ result) & 0x80) != 0);
            c = result > 0xFF;
            a = static_cast<std::uint8_t>(result); set_zn(a); break;
        case Operation::Bit:
            value = read(address); z = (a & value) == 0;
            // T1 A9 p.58 note 1: BIT #imm sets only Z from A&M; N and V keep
            // their previous values.
            if (mode != AddressMode::Immediate) {
                n = (value & 0x80) != 0; v = (value & 0x40) != 0;
            }
            break;
        case Operation::BitZpX:
            value = read(address); z = (a & value) == 0;
            n = (value & 0x80) != 0; v = (value & 0x40) != 0; break;
        case Operation::Lda: a = read(address); set_zn(a); break;
        case Operation::Ldx: x = read(address); set_zn(x); break;
        case Operation::Ldy: y = read(address); set_zn(y); break;
        case Operation::Sta: write(address, a); break;
        case Operation::Stx: write(address, x); break;
        case Operation::Sty: write(address, y); break;
        case Operation::Cmp:
            value = read(address); result = static_cast<std::uint16_t>(a) - value;
            c = a >= value; set_zn(static_cast<std::uint8_t>(result)); break;
        case Operation::Cpx:
            value = read(address); result = static_cast<std::uint16_t>(x) - value;
            c = x >= value; set_zn(static_cast<std::uint8_t>(result)); break;
        case Operation::Cpy:
            value = read(address); result = static_cast<std::uint16_t>(y) - value;
            c = y >= value; set_zn(static_cast<std::uint8_t>(result)); break;
        case Operation::Asl:
            value = read(address); c = (value & 0x80) != 0;
            value = static_cast<std::uint8_t>(value << 1); write(address, value); set_zn(value); break;
        case Operation::Lsr:
            value = read(address); c = (value & 1) != 0;
            value = static_cast<std::uint8_t>(value >> 1); write(address, value); set_zn(value); break;
        case Operation::Rol: {
            value = read(address); const bool old_c = c; c = (value & 0x80) != 0;
            value = static_cast<std::uint8_t>((value << 1) | (old_c ? 1 : 0));
            write(address, value); set_zn(value); break;
        }
        case Operation::Ror: {
            value = read(address); const bool old_c = c; c = (value & 1) != 0;
            value = static_cast<std::uint8_t>((value >> 1) | (old_c ? 0x80 : 0));
            write(address, value); set_zn(value); break;
        }
        case Operation::Inc:
            value = static_cast<std::uint8_t>(read(address) + 1);
            write(address, value); set_zn(value); break;
        case Operation::Dec:
            value = static_cast<std::uint8_t>(read(address) - 1);
            write(address, value); set_zn(value); break;
        case Operation::StaZpIndirect: break;
        default:
            (void)opcode;
            throw std::logic_error("CVT opcode table has an unimplemented operation");
        }
        (void)cycles;
    }
};

} // namespace cvt
