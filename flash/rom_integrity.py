#!/usr/bin/env python3
"""Read-only integrity probe for flash_full_16mb.bin (address-line / dump sanity).

Usage: python3 scripts/rom_integrity.py [flash_full_16mb.bin] [out.txt]
Checks, in plain text:
  A. 1 MiB region map (erased/zero fill, 3-JMP library banks)
  B. address-line mirror test: for each byte-address bit k (6..23), how often a
     random 64-byte chunk equals the chunk with bit k flipped (a stuck or
     shorted address line gives ~100%; a healthy dump gives a few percent)
  C. data-lane statistics (ones frequency per bit of each byte)
  D. both reset banks: vectors and the first instructions at each reset target
"""
import collections
import hashlib
import pathlib
import random
import sys

ROM = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "flash_full_16mb.bin")
OUT = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "artifacts/rom-probe/rom_integrity.txt")
d = ROM.read_bytes()
lines = []


def p(s=""):
    lines.append(s)
    print(s)


p("ROM %s size %d sha256 %s" % (ROM, len(d), hashlib.sha256(d).hexdigest()))
p()
p("== A. 1 MiB region map ==")
for r in range(len(d) // 0x100000):
    blk = d[r * 0x100000:(r + 1) * 0x100000]
    ff = blk.count(0xFF) / len(blk)
    z = blk.count(0x00) / len(blk)
    jt = sum(1 for b in range(0, len(blk), 0x2000)
             if blk[b] == 0x4C and blk[b + 3] == 0x4C and blk[b + 6] == 0x4C)
    p("  %06X-%06X  0xFF %5.1f%%  0x00 %5.1f%%  3-JMP banks %3d" %
      (r * 0x100000, (r + 1) * 0x100000 - 1, ff * 100, z * 100, jt))
p()
p("== B. address-line mirror test (equal-chunk fraction; healthy: low) ==")
random.seed(1)
for k in range(6, 24):
    eq = tot = tries = 0
    while tot < 400 and tries < 40000:
        tries += 1
        a = random.randrange(0, len(d), 64) & ~(1 << k)
        b = a | (1 << k)
        if b + 64 > len(d):
            continue
        x, y = d[a:a + 64], d[b:b + 64]
        if len(set(x)) < 4 or len(set(y)) < 4:
            continue
        tot += 1
        eq += (x == y)
    p("  byte bit %2d (flash A%-2d): %3d/%3d equal = %5.1f%%" %
      (k, k - 1, eq, tot, 100.0 * eq / tot if tot else float("nan")))
p()
p("== C. data-lane statistics (share of bytes with the bit set, every 7th byte) ==")
cnt = collections.Counter(d[::7])
n = sum(cnt.values())
p("  bit:  " + "  ".join("%5d" % b for b in range(8)))
p("  ones: " + "  ".join("%5.1f" % (100.0 * sum(c for v, c in cnt.items() if v >> b & 1) / n)
                          for b in range(8)))
p()


# minimal disassembler for section D
def build_ops():
    ops = {}
    c1 = ["ORA", "AND", "EOR", "ADC", "STA", "LDA", "CMP", "SBC"]
    m1 = ["izx", "zp", "imm", "abs", "izy", "zpx", "aby", "abx"]
    for a, nme in enumerate(c1):
        for b, m in enumerate(m1):
            if nme == "STA" and m == "imm":
                continue
            ops[(a << 5) | (b << 2) | 1] = (nme, m)
    for a, nme in enumerate(["ASL", "ROL", "LSR", "ROR"]):
        for b, m in ((1, "zp"), (2, "acc"), (3, "abs"), (5, "zpx"), (7, "abx")):
            ops[(a << 5) | (b << 2) | 2] = (nme, m)
    for b, m in ((1, "zp"), (3, "abs"), (5, "zpy")):
        ops[(4 << 5) | (b << 2) | 2] = ("STX", m)
    for b, m in ((0, "imm"), (1, "zp"), (3, "abs"), (5, "zpy"), (7, "aby")):
        ops[(5 << 5) | (b << 2) | 2] = ("LDX", m)
    for a, nme in ((6, "DEC"), (7, "INC")):
        for b, m in ((1, "zp"), (3, "abs"), (5, "zpx"), (7, "abx")):
            ops[(a << 5) | (b << 2) | 2] = (nme, m)
    ops.update({0x24: ("BIT", "zp"), 0x2C: ("BIT", "abs"), 0x4C: ("JMP", "abs"),
                0x6C: ("JMP", "ind"), 0x84: ("STY", "zp"), 0x94: ("STY", "zpx"),
                0x8C: ("STY", "abs"), 0xA0: ("LDY", "imm"), 0xA4: ("LDY", "zp"),
                0xB4: ("LDY", "zpx"), 0xAC: ("LDY", "abs"), 0xBC: ("LDY", "abx"),
                0xC0: ("CPY", "imm"), 0xC4: ("CPY", "zp"), 0xCC: ("CPY", "abs"),
                0xE0: ("CPX", "imm"), 0xE4: ("CPX", "zp"), 0xEC: ("CPX", "abs"),
                0x20: ("JSR", "abs"), 0x60: ("RTS", "imp"), 0x40: ("RTI", "imp"),
                0x00: ("BRK", "imp"), 0x7C: ("JMP", "iax")})
    for op, nme in ((0x10, "BPL"), (0x30, "BMI"), (0x50, "BVC"), (0x70, "BVS"),
                    (0x90, "BCC"), (0xB0, "BCS"), (0xD0, "BNE"), (0xF0, "BEQ")):
        ops[op] = (nme, "rel")
    for op, nme in ((0x08, "PHP"), (0x28, "PLP"), (0x48, "PHA"), (0x68, "PLA"),
                    (0x88, "DEY"), (0xA8, "TAY"), (0xC8, "INY"), (0xE8, "INX"),
                    (0x18, "CLC"), (0x38, "SEC"), (0x58, "CLI"), (0x78, "SEI"),
                    (0x98, "TYA"), (0xB8, "CLV"), (0xD8, "CLD"), (0xF8, "SED"),
                    (0x8A, "TXA"), (0x9A, "TXS"), (0xAA, "TAX"), (0xBA, "TSX"),
                    (0xCA, "DEX"), (0xEA, "NOP")):
        ops[op] = (nme, "imp")
    return ops


OPS = build_ops()
SIZE = {"imp": 1, "acc": 1, "imm": 2, "zp": 2, "zpx": 2, "zpy": 2, "izx": 2, "izy": 2,
        "rel": 2, "abs": 3, "abx": 3, "aby": 3, "ind": 3, "iax": 3}


def dis(phys, cpu, count):
    i, c = phys, cpu
    for _ in range(count):
        op = d[i]
        if op not in OPS:
            p("  $%04X  phys %06X  %02X        .byte $%02X (undocumented/65C02)" % (c, i, op, op))
            i += 1
            c += 1
            continue
        nme, m = OPS[op]
        sz = SIZE[m]
        a = d[i + 1:i + sz]
        if m == "rel":
            off = a[0] - 256 if a[0] > 127 else a[0]
            t = "%s $%04X" % (nme, (c + 2 + off) & 0xFFFF)
        elif m == "imm":
            t = "%s #$%02X" % (nme, a[0])
        elif sz == 3:
            t = "%s $%04X" % (nme, a[0] | (a[1] << 8))
        elif sz == 2:
            t = "%s $%02X" % (nme, a[0])
        else:
            t = nme
        p("  $%04X  phys %06X  %-9s %s" % (c, i, d[i:i + sz].hex(" ").upper(), t))
        i += sz
        c += sz


p("== D. both reset banks ==")
for name, base in (("XRESINIP=0 (phys $07E000 window)", 0x07E000),
                   ("XRESINIP=1 (phys $17E000 window)", 0x17E000)):
    nmi = d[base + 0x1FFA] | (d[base + 0x1FFB] << 8)
    rst = d[base + 0x1FFC] | (d[base + 0x1FFD] << 8)
    irq = d[base + 0x1FFE] | (d[base + 0x1FFF] << 8)
    p("%s: NMI $%04X RESET $%04X IRQ $%04X" % (name, nmi, rst, irq))
    p("  last 16 bytes: " + " ".join("%02X" % b for b in d[base + 0x1FF0:base + 0x2000]))
    if 0xE000 <= rst <= 0xFFFF:
        p("  first 20 instructions at the reset target:")
        dis(base + (rst - 0xE000), rst, 20)
    else:
        p("  reset target $%04X is outside the fixed window" % rst)
    valid = sum(1 for b in d[base:base + 0x2000] if b in OPS)
    p("  share of bytes that are documented-6502 opcodes in this 8 KiB: %.0f%%" % (100.0 * valid / 0x2000))
    p()

OUT.parent.mkdir(parents=True, exist_ok=True)
OUT.write_text("\n".join(lines) + "\n")
print("wrote", OUT)
