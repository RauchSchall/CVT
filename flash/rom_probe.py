#!/usr/bin/env python3
"""Read-only ROM probe: prints decisive bank/dispatch facts as plain text.

Usage:  python3 scripts/rom_probe.py [flash_full_16mb.bin] [out.txt]
Writes the same text to artifacts/rom-probe/rom_probe.txt by default.
Nothing is modified. Mappings compared:
  M1 = emu_mini --strap-program-banks: CPU $8000-$FFFF -> phys $178000-$17FFFF
  M2 = vt18.py bank_reset=xresinip-candidate: $8000/$A000 windows -> phys $200000
  M3 = earlier probe BASE=0,1,3,0x80: $8000-$BFFF -> phys $100000-$103FFF
"""
import hashlib
import pathlib
import sys

ROM = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "flash_full_16mb.bin")
OUT = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "artifacts/rom-probe/rom_probe.txt")
d = ROM.read_bytes()
lines = []


def p(s=""):
    lines.append(s)
    print(s)


# ---------------------------------------------------------------- disassembler
def build_ops():
    ops = {}
    c1 = ["ORA", "AND", "EOR", "ADC", "STA", "LDA", "CMP", "SBC"]
    m1 = ["izx", "zp", "imm", "abs", "izy", "zpx", "aby", "abx"]
    for a, n in enumerate(c1):
        for b, m in enumerate(m1):
            if n == "STA" and m == "imm":
                continue
            ops[(a << 5) | (b << 2) | 1] = (n, m)
    shifts = ["ASL", "ROL", "LSR", "ROR"]
    for a, n in enumerate(shifts):
        for b, m in ((1, "zp"), (2, "acc"), (3, "abs"), (5, "zpx"), (7, "abx")):
            ops[(a << 5) | (b << 2) | 2] = (n, m)
    for b, m in ((1, "zp"), (3, "abs"), (5, "zpy")):
        ops[(4 << 5) | (b << 2) | 2] = ("STX", m)
    for b, m in ((0, "imm"), (1, "zp"), (3, "abs"), (5, "zpy"), (7, "aby")):
        ops[(5 << 5) | (b << 2) | 2] = ("LDX", m)
    for a, n in ((6, "DEC"), (7, "INC")):
        for b, m in ((1, "zp"), (3, "abs"), (5, "zpx"), (7, "abx")):
            ops[(a << 5) | (b << 2) | 2] = (n, m)
    ops.update({
        0x24: ("BIT", "zp"), 0x2C: ("BIT", "abs"), 0x4C: ("JMP", "abs"),
        0x6C: ("JMP", "ind"), 0x84: ("STY", "zp"), 0x94: ("STY", "zpx"),
        0x8C: ("STY", "abs"), 0xA0: ("LDY", "imm"), 0xA4: ("LDY", "zp"),
        0xB4: ("LDY", "zpx"), 0xAC: ("LDY", "abs"), 0xBC: ("LDY", "abx"),
        0xC0: ("CPY", "imm"), 0xC4: ("CPY", "zp"), 0xCC: ("CPY", "abs"),
        0xE0: ("CPX", "imm"), 0xE4: ("CPX", "zp"), 0xEC: ("CPX", "abs"),
        0x20: ("JSR", "abs"), 0x60: ("RTS", "imp"), 0x40: ("RTI", "imp"),
        0x00: ("BRK", "imp"), 0x7C: ("JMP", "iax"),  # 65C02 JMP (abs,X) per A9 p.57
    })
    for op, n in ((0x10, "BPL"), (0x30, "BMI"), (0x50, "BVC"), (0x70, "BVS"),
                  (0x90, "BCC"), (0xB0, "BCS"), (0xD0, "BNE"), (0xF0, "BEQ")):
        ops[op] = (n, "rel")
    for op, n in ((0x08, "PHP"), (0x28, "PLP"), (0x48, "PHA"), (0x68, "PLA"),
                  (0x88, "DEY"), (0xA8, "TAY"), (0xC8, "INY"), (0xE8, "INX"),
                  (0x18, "CLC"), (0x38, "SEC"), (0x58, "CLI"), (0x78, "SEI"),
                  (0x98, "TYA"), (0xB8, "CLV"), (0xD8, "CLD"), (0xF8, "SED"),
                  (0x8A, "TXA"), (0x9A, "TXS"), (0xAA, "TAX"), (0xBA, "TSX"),
                  (0xCA, "DEX"), (0xEA, "NOP")):
        ops[op] = (n, "imp")
    return ops


OPS = build_ops()
SIZE = {"imp": 1, "acc": 1, "imm": 2, "zp": 2, "zpx": 2, "zpy": 2, "izx": 2,
        "izy": 2, "rel": 2, "abs": 3, "abx": 3, "aby": 3, "ind": 3, "iax": 3}


def dis_one(buf, i, cpu):
    op = buf[i]
    if op not in OPS:
        return 1, ".byte $%02X" % op
    n, m = OPS[op]
    size = SIZE[m]
    arg = buf[i + 1:i + size]
    if len(arg) < size - 1:
        return 1, ".byte $%02X" % op
    if m in ("imp", "acc"):
        t = n + (" A" if m == "acc" else "")
    elif m == "imm":
        t = "%s #$%02X" % (n, arg[0])
    elif m == "rel":
        off = arg[0] - 256 if arg[0] > 127 else arg[0]
        t = "%s $%04X" % (n, (cpu + 2 + off) & 0xFFFF)
    elif size == 2:
        f = {"zp": "$%02X", "zpx": "$%02X,X", "zpy": "$%02X,Y",
             "izx": "($%02X,X)", "izy": "($%02X),Y"}[m]
        t = n + " " + f % arg[0]
    else:
        v = arg[0] | (arg[1] << 8)
        f = {"abs": "$%04X", "abx": "$%04X,X", "aby": "$%04X,Y",
             "ind": "($%04X)", "iax": "($%04X,X)"}[m]
        t = n + " " + f % v
    return size, t


def dis(phys, cpu, count):
    i = phys
    c = cpu
    for _ in range(count):
        if i >= len(d):
            break
        sz, t = dis_one(d, i, c)
        p("  $%04X  phys %06X  %-9s %s" % (c, i, d[i:i + sz].hex(" ").upper(), t))
        i += sz
        c += sz


def hexrow(phys, n=16):
    return " ".join("%02X" % b for b in d[phys:phys + n])


# ---------------------------------------------------------------- mappings
def m1(cpu):
    return 0x178000 + (cpu - 0x8000) if 0x8000 <= cpu <= 0xFFFF else None


def m2(cpu):
    return 0x200000 + (cpu & 0x1FFF) if 0x8000 <= cpu <= 0xBFFF else None


def m3(cpu):
    return 0x100000 + (cpu - 0x8000) if 0x8000 <= cpu <= 0xBFFF else None


MAPS = (("M1 strap  $178000", m1), ("M2 vt18.py $200000", m2), ("M3 bank128 $100000", m3))

p("ROM %s  size %d  sha256 %s" % (ROM, len(d), hashlib.sha256(d).hexdigest()))
p("(emu_mini runs report rom_sha256 69981acb218a87f1d8586002c754dd29554bf6e454107af3784ac382a6853f08)")
p()

# ---------------------------------------------------------------- A: vectors
p("== A. vectors (NMI, RESET, IRQ) ==")
for name, base in (("XRESINIP=1 bank $17FFFA", 0x17FFFA), ("XRESINIP=0 bank $07FFFA", 0x07FFFA)):
    w = [d[base + 2 * i] | (d[base + 2 * i + 1] << 8) for i in range(3)]
    p("  %s: NMI $%04X RESET $%04X IRQ $%04X" % (name, w[0], w[1], w[2]))
p()

# ---------------------------------------------------------------- B: probe points
p("== B. bytes at probe CPU addresses under each mapping ==")
for cpu in (0x8000, 0x8015, 0x8210, 0x867F, 0x81C3, 0x8067, 0x83FD, 0x8244):
    p("CPU $%04X" % cpu)
    for label, f in MAPS:
        ph = f(cpu)
        p("  %-20s phys %s  %s" % (label, "%06X" % ph if ph is not None else "------",
                                   hexrow(ph, 12) if ph is not None else ""))
p()

# ---------------------------------------------------------------- C: library headers
p("== C. 3-JMP library header check (bytes 4C . . 4C . . 4C . .) ==")
for label, ph in (("$178000", 0x178000), ("$17A000", 0x17A000), ("$17C000", 0x17C000),
                  ("$17E000", 0x17E000), ("$200000", 0x200000), ("$100000", 0x100000)):
    ok = d[ph] == 0x4C and d[ph + 3] == 0x4C and d[ph + 6] == 0x4C
    p("  %s: %s  %s" % (label, "JMP-table" if ok else "other    ", hexrow(ph, 24)))
count = sum(1 for b in range(len(d) // 0x2000)
            if d[b * 0x2000] == 0x4C and d[b * 0x2000 + 3] == 0x4C and d[b * 0x2000 + 6] == 0x4C)
p("  banks (8 KiB) starting with three JMPs, whole image: %d" % count)
p()

# ---------------------------------------------------------------- D: disassembly under M1
p("== D. disassembly under M1 ($178000) ==")
for cpu, n, title in ((0x8210, 24, "$8210 (NMI handler JSR target)"),
                      (0x867F, 6, "$867F (RTS in the other model?)"),
                      (0x83FD, 24, "$83FD (menu loader entry)"),
                      (0x81C3, 24, "$81C3 (hook seen in bank-128 run)"),
                      (0x8067, 24, "$8067 (hook after stage handoff)")):
    p(title)
    dis(m1(cpu), cpu, n)
p()

# ---------------------------------------------------------------- E: dispatch hunt
p("== E. reads of $0436/$0437 in the menu block ($178000-$17FFFF) ==")
pats = ((b"\xAD\x37\x04", "LDA $0437"), (b"\xAE\x37\x04", "LDX $0437"),
        (b"\xAC\x37\x04", "LDY $0437"), (b"\xAD\x36\x04", "LDA $0436"),
        (b"\xAE\x36\x04", "LDX $0436"))
hits = []
blk = d[0x178000:0x180000]
for pat, name in pats:
    i = blk.find(pat)
    while i != -1:
        hits.append((i, name))
        i = blk.find(pat, i + 1)
hits.sort()
p("  %d hits" % len(hits))
tables = []
for off, name in hits[:14]:
    phys = 0x178000 + off
    cpu = 0x8000 + off
    p("  %s at CPU $%04X (phys %06X)" % (name, cpu, phys))
    dis(phys, cpu, 12)
    window = d[phys + 3:phys + 14]
    for j in range(len(window) - 2):
        if window[j] in (0xBD, 0xB9):
            tables.append(window[j + 1] | (window[j + 2] << 8))
            break
p()
p("  table candidates (operands of LDA abs,X / abs,Y after the loads): %s"
  % ", ".join("$%04X" % t for t in tables))
for t in sorted(set(tables)):
    if 0x8000 <= t <= 0xFFFF:
        ph = m1(t)
        words = [d[ph + 2 * k] | (d[ph + 2 * k + 1] << 8) for k in range(8)]
        p("  table at CPU $%04X (M1 phys %06X) words: %s"
          % (t, ph, " ".join("$%04X" % w for w in words)))
p()

# ---------------------------------------------------------------- F: bank register writes
p("== F. STA/STX/STY to $4100-$411C in the menu block ==")
regs = set(list(range(0x4100, 0x410C)) + [0x4110, 0x4111, 0x4118, 0x411C, 0x4017, 0x4016])
found = 0
for i in range(len(blk) - 2):
    if blk[i] in (0x8D, 0x8E, 0x8C) and blk[i + 2] in (0x40, 0x41):
        a = blk[i + 1] | (blk[i + 2] << 8)
        if a in regs:
            cpu = 0x8000 + i
            pre = blk[max(0, i - 2):i]
            p("  CPU $%04X: %s  (previous bytes %s)" % (cpu, dis_one(blk, i, cpu)[1],
                                                         pre.hex(" ").upper()))
            found += 1
            if found >= 60:
                break
p("  %d writes listed" % found)

# ---------------------------------------------------------------- G: boot path to first loader call
p()
p("== G. code that starts the first loader call (M1) ==")
for cpu, n, title in ((0x85F0, 16, "$85F0.. (before $8604 STA $0439)"),
                      (0x86A0, 22, "$86A0.. (before $86B9 STA $0435)"),
                      (0x83FD, 30, "$83FD.. loader entry"),
                      (0x84CD, 20, "$84CD.. upload helper")):
    p(title)
    dis(m1(cpu), cpu, n)
p("descriptor pointer table at $ABC8 and the first 8 descriptors (9 bytes each):")
base = m1(0xABC8)
for k in range(8):
    ptr = d[base + 2 * k] | (d[base + 2 * k + 1] << 8)
    ph = m1(ptr) if 0x8000 <= ptr <= 0xFFFF else None
    p("  [%d] ptr $%04X  %s" % (k, ptr, hexrow(ph, 9) if ph is not None else "-"))
p("source data at descriptor-0 source $AC41 (M1 phys %06X): %s" % (m1(0xAC41), hexrow(m1(0xAC41), 32)))
p()

OUT.parent.mkdir(parents=True, exist_ok=True)
OUT.write_text("\n".join(lines) + "\n")
print("\nwrote", OUT)
