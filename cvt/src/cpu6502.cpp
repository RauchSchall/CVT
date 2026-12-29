#include "cpu6502.hpp"

#include <array>
#include <sstream>

namespace cvt {

IllegalOpcode::IllegalOpcode(std::uint8_t opcode, std::uint16_t pc)
    : std::runtime_error([&] {
          std::ostringstream message;
          message << "unsupported VT18 opcode $" << std::hex
                  << static_cast<unsigned>(opcode) << " at CPU $"
                  << static_cast<unsigned>(pc);
          return message.str();
      }()),
      opcode_(opcode), pc_(pc) {}

IllegalOpcode::IllegalOpcode(std::uint8_t opcode, std::uint16_t pc,
                             const std::array<std::uint16_t,16>& recent)
    : std::runtime_error([&] {
          std::ostringstream message;
          message << "unsupported VT18 opcode $" << std::hex
                  << static_cast<unsigned>(opcode) << " at CPU $"
                  << static_cast<unsigned>(pc) << "; last PCs:";
          for (auto p : recent) message << ' ' << std::hex << p;
          return message.str();
      }()),
      opcode_(opcode), pc_(pc) {}

const std::array<Instruction, 256>& vt18_opcode_table() noexcept {
    using M = AddressMode;
    using O = Operation;
    static constexpr auto table = [] {
        std::array<Instruction, 256> t{};
#define CVT_I(code, op, mode, cyc, penalty) t[code] = Instruction{O::op, M::mode, cyc, penalty}
        CVT_I(0x00, Brk, Implied, 7, false);
        CVT_I(0x01, Ora, IndexedIndirect, 6, false);
        CVT_I(0x05, Ora, ZeroPage, 3, false);
        CVT_I(0x06, Asl, ZeroPage, 5, false);
        CVT_I(0x08, Php, Implied, 3, false);
        CVT_I(0x09, Ora, Immediate, 2, false);
        CVT_I(0x0A, Asl, Accumulator, 2, false);
        CVT_I(0x0D, Ora, Absolute, 4, false);
        CVT_I(0x0E, Asl, Absolute, 6, false);
        CVT_I(0x10, Bpl, Relative, 2, false);
        CVT_I(0x11, Ora, IndirectIndexed, 5, true);
        CVT_I(0x15, Ora, ZeroPageX, 4, false);
        CVT_I(0x16, Asl, ZeroPageX, 6, false);
        CVT_I(0x18, Clc, Implied, 2, false);
        CVT_I(0x19, Ora, AbsoluteY, 4, true);
        CVT_I(0x1A, Ina, Implied, 2, false); // observed VT18 firmware extension
        CVT_I(0x1D, Ora, AbsoluteX, 4, true);
        CVT_I(0x1E, Asl, AbsoluteX, 7, false);
        CVT_I(0x20, Jsr, Absolute, 6, false);
        CVT_I(0x21, And, IndexedIndirect, 6, false);
        CVT_I(0x24, Bit, ZeroPage, 3, false);
        CVT_I(0x25, And, ZeroPage, 3, false);
        CVT_I(0x26, Rol, ZeroPage, 5, false);
        CVT_I(0x28, Plp, Implied, 4, false);
        CVT_I(0x29, And, Immediate, 2, false);
        CVT_I(0x2A, Rol, Accumulator, 2, false);
        CVT_I(0x2C, Bit, Absolute, 4, false);
        CVT_I(0x89, Bit, Immediate, 2, false); // A9 p.58 note 1: BIT #imm
        CVT_I(0x2D, And, Absolute, 4, false);
        CVT_I(0x2E, Rol, Absolute, 6, false);
        CVT_I(0x30, Bmi, Relative, 2, false);
        CVT_I(0x31, And, IndirectIndexed, 5, true);
        CVT_I(0x34, BitZpX, ZeroPageX, 4, false); // observed VT18 firmware extension
        CVT_I(0x35, And, ZeroPageX, 4, false);
        CVT_I(0x36, Rol, ZeroPageX, 6, false);
        CVT_I(0x38, Sec, Implied, 2, false);
        CVT_I(0x39, And, AbsoluteY, 4, true);
        CVT_I(0x3A, Dea, Implied, 2, false); // observed VT18 firmware extension
        CVT_I(0x3D, And, AbsoluteX, 4, true);
        CVT_I(0x3E, Rol, AbsoluteX, 7, false);
        CVT_I(0x40, Rti, Implied, 6, false);
        CVT_I(0x41, Eor, IndexedIndirect, 6, false);
        CVT_I(0x45, Eor, ZeroPage, 3, false);
        CVT_I(0x46, Lsr, ZeroPage, 5, false);
        CVT_I(0x48, Pha, Implied, 3, false);
        CVT_I(0x49, Eor, Immediate, 2, false);
        CVT_I(0x4A, Lsr, Accumulator, 2, false);
        CVT_I(0x4C, Jmp, Absolute, 3, false);
        CVT_I(0x4D, Eor, Absolute, 4, false);
        CVT_I(0x4E, Lsr, Absolute, 6, false);
        CVT_I(0x50, Bvc, Relative, 2, false);
        CVT_I(0x51, Eor, IndirectIndexed, 5, true);
        CVT_I(0x55, Eor, ZeroPageX, 4, false);
        CVT_I(0x56, Lsr, ZeroPageX, 6, false);
        CVT_I(0x58, Cli, Implied, 2, false);
        CVT_I(0x59, Eor, AbsoluteY, 4, true);
        CVT_I(0x5D, Eor, AbsoluteX, 4, true);
        CVT_I(0x5E, Lsr, AbsoluteX, 7, false);
        CVT_I(0x60, Rts, Implied, 6, false);
        CVT_I(0x61, Adc, IndexedIndirect, 6, false);
        CVT_I(0x65, Adc, ZeroPage, 3, false);
        CVT_I(0x66, Ror, ZeroPage, 5, false);
        CVT_I(0x68, Pla, Implied, 4, false);
        CVT_I(0x69, Adc, Immediate, 2, false);
        CVT_I(0x6A, Ror, Accumulator, 2, false);
        CVT_I(0x6C, Jmp, Indirect, 5, false);
        CVT_I(0x6D, Adc, Absolute, 4, false);
        CVT_I(0x6E, Ror, Absolute, 6, false);
        CVT_I(0x70, Bvs, Relative, 2, false);
        CVT_I(0x71, Adc, IndirectIndexed, 5, true);
        CVT_I(0x75, Adc, ZeroPageX, 4, false);
        CVT_I(0x76, Ror, ZeroPageX, 6, false);
        CVT_I(0x78, Sei, Implied, 2, false);
        CVT_I(0x79, Adc, AbsoluteY, 4, true);
        CVT_I(0x7C, Jmp, AbsoluteIndexedIndirect, 6, false); // A9 p.57: JMP (Oper,X)
        CVT_I(0x7D, Adc, AbsoluteX, 4, true);
        CVT_I(0x7E, Ror, AbsoluteX, 7, false);
        CVT_I(0x81, Sta, IndexedIndirect, 6, false);
        CVT_I(0x84, Sty, ZeroPage, 3, false);
        CVT_I(0x85, Sta, ZeroPage, 3, false);
        CVT_I(0x86, Stx, ZeroPage, 3, false);
        CVT_I(0x88, Dey, Implied, 2, false);
        CVT_I(0x8A, Txa, Implied, 2, false);
        CVT_I(0x8C, Sty, Absolute, 4, false);
        CVT_I(0x8D, Sta, Absolute, 4, false);
        CVT_I(0x8E, Stx, Absolute, 4, false);
        CVT_I(0x90, Bcc, Relative, 2, false);
        CVT_I(0x91, Sta, IndirectIndexed, 6, false);
        CVT_I(0x92, StaZpIndirect, ZeroPageIndirect, 5, false); // observed VT18 extension
        CVT_I(0x94, Sty, ZeroPageX, 4, false);
        CVT_I(0x95, Sta, ZeroPageX, 4, false);
        CVT_I(0x96, Stx, ZeroPageY, 4, false);
        CVT_I(0x98, Tya, Implied, 2, false);
        CVT_I(0x99, Sta, AbsoluteY, 5, false);
        CVT_I(0x9A, Txs, Implied, 2, false);
        CVT_I(0x9D, Sta, AbsoluteX, 5, false);
        CVT_I(0xA0, Ldy, Immediate, 2, false);
        CVT_I(0xA1, Lda, IndexedIndirect, 6, false);
        CVT_I(0xA2, Ldx, Immediate, 2, false);
        CVT_I(0xA4, Ldy, ZeroPage, 3, false);
        CVT_I(0xA5, Lda, ZeroPage, 3, false);
        CVT_I(0xA6, Ldx, ZeroPage, 3, false);
        CVT_I(0xA8, Tay, Implied, 2, false);
        CVT_I(0xA9, Lda, Immediate, 2, false);
        CVT_I(0xAA, Tax, Implied, 2, false);
        CVT_I(0xAC, Ldy, Absolute, 4, false);
        CVT_I(0xAD, Lda, Absolute, 4, false);
        CVT_I(0xAE, Ldx, Absolute, 4, false);
        CVT_I(0xB0, Bcs, Relative, 2, false);
        CVT_I(0xB1, Lda, IndirectIndexed, 5, true);
        CVT_I(0xB4, Ldy, ZeroPageX, 4, false);
        CVT_I(0xB5, Lda, ZeroPageX, 4, false);
        CVT_I(0xB6, Ldx, ZeroPageY, 4, false);
        CVT_I(0xB8, Clv, Implied, 2, false);
        CVT_I(0xB9, Lda, AbsoluteY, 4, true);
        CVT_I(0xBA, Tsx, Implied, 2, false);
        CVT_I(0xBC, Ldy, AbsoluteX, 4, true);
        CVT_I(0xBD, Lda, AbsoluteX, 4, true);
        CVT_I(0xBE, Ldx, AbsoluteY, 4, true);
        CVT_I(0xC0, Cpy, Immediate, 2, false);
        CVT_I(0xC1, Cmp, IndexedIndirect, 6, false);
        CVT_I(0xC4, Cpy, ZeroPage, 3, false);
        CVT_I(0xC5, Cmp, ZeroPage, 3, false);
        CVT_I(0xC6, Dec, ZeroPage, 5, false);
        CVT_I(0xC8, Iny, Implied, 2, false);
        CVT_I(0xC9, Cmp, Immediate, 2, false);
        CVT_I(0xCA, Dex, Implied, 2, false);
        CVT_I(0xCC, Cpy, Absolute, 4, false);
        CVT_I(0xCD, Cmp, Absolute, 4, false);
        CVT_I(0xCE, Dec, Absolute, 6, false);
        CVT_I(0xD0, Bne, Relative, 2, false);
        CVT_I(0xD1, Cmp, IndirectIndexed, 5, true);
        CVT_I(0xD5, Cmp, ZeroPageX, 4, false);
        CVT_I(0xD6, Dec, ZeroPageX, 6, false);
        CVT_I(0xD8, Cld, Implied, 2, false);
        CVT_I(0xDA, Phx, Implied, 3, false);
        CVT_I(0xD9, Cmp, AbsoluteY, 4, true);
        CVT_I(0xDD, Cmp, AbsoluteX, 4, true);
        CVT_I(0xDE, Dec, AbsoluteX, 7, false);
        CVT_I(0xE0, Cpx, Immediate, 2, false);
        CVT_I(0xE1, Sbc, IndexedIndirect, 6, false);
        CVT_I(0xE2, Nop, Immediate, 2, false); // observed two-byte NOP inference
        CVT_I(0xE4, Cpx, ZeroPage, 3, false);
        CVT_I(0xE5, Sbc, ZeroPage, 3, false);
        CVT_I(0xE6, Inc, ZeroPage, 5, false);
        CVT_I(0xE8, Inx, Implied, 2, false);
        CVT_I(0xE9, Sbc, Immediate, 2, false);
        CVT_I(0xEA, Nop, Implied, 2, false);
        CVT_I(0xEC, Cpx, Absolute, 4, false);
        CVT_I(0xED, Sbc, Absolute, 4, false);
        CVT_I(0xEE, Inc, Absolute, 6, false);
        CVT_I(0xF0, Beq, Relative, 2, false);
        CVT_I(0xF1, Sbc, IndirectIndexed, 5, true);
        CVT_I(0xF5, Sbc, ZeroPageX, 4, false);
        CVT_I(0xF6, Inc, ZeroPageX, 6, false);
        CVT_I(0xF8, Sed, Implied, 2, false);
        CVT_I(0xF9, Sbc, AbsoluteY, 4, true);
        CVT_I(0xFD, Sbc, AbsoluteX, 4, true);
        CVT_I(0xFE, Inc, AbsoluteX, 7, false);
#undef CVT_I
        return t;
    }();
    return table;
}

} // namespace cvt
