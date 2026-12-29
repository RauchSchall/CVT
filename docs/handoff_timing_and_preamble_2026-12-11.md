# Hand-off timing, RAM state, and using stock code as the preamble (2026-12-11)

Labels: FACT (measured or read in source), INFERENCE, HYPOTHESIS.

## 1. How to test register/timing issues without a flash

- **Register contract** (already built): `tools/preflash_check.py` /
  `tools/hw_contract_check.py` diff the image's launch writes against the stock
  stub's decode. It catches omissions (`$4139`, `$413F`) but not timing or RAM
  state.
- **Dwell metric** (this document, measured): cycles between the last bank
  write (`$4100`) and `JMP ($FFFC)`. Stock **2661**, np_launch3/4 **19**.
- **RAM-state diff** (this document): what the stock clears/initialises before
  the jump that the custom hand-off does not.
- **Sensitivity sweep** (proposed, not run): force each modelled `$2010-$201F`
  / `$4100-$41FF` register at the hand-off to `$00/$FF/$A5/$5A` and compare
  stock vs custom frames.
- Each flash result goes into `research/evidence/hw_observations.json` so the
  predictions get calibrated instead of tuned.

## 2. "NOPs as waits" in the stock ROM — no, it is a 256-byte clear (FACT)

The stock's copied stub has **no wait NOPs**. Its dwell is dominated by

```
$EA83  LDA #$00 / TAX
$EA86  STA $0300,X ; INX ; BNE          ; 256 iterations = 2564 cycles
$EA8C  LDA #$05 / STA $411C             ; transform off, last write
$EA91  JMP ($FFFC)
```

so the 2661 cycles are **96 % a `$0300-$03FF` clear**, not padding. It is
therefore a **functional RAM contract, not a delay**: the game is entered with
CPU page 3 zeroed.

The custom hand-off cannot copy that clear, because **the custom launch blob
itself lives at `$0300-$03B3`** and its descriptor at `$03F0-$03FD`. Every
custom title therefore starts with page 3 full of our launch code — a concrete,
checkable difference from the stock hand-off. HYPOTHESIS: this is a better
candidate for the black screen than the dwell itself, since games commonly use
`$0300-$03FF` for OAM shadows and scratch and some rely on it being clear.

## 3. Two experiments, both withdrawn, and what they proved

**3a. Move `$411C=$05` to the end (stock tail order).** Broke the launch
completely (black at every capture). Cause: our blob is stored **raw** and runs
from RAM, so with the transform still ON (`$07`) the trailing instructions and
the delay loop were fetched swap45-decoded. The stock can order it last because
its stub is stored **pre-swapped** (opcodes), which is why
`transform_stub_decode.txt` lists `raw 99 -> a9`. FACT. Consequence: our launch
blob must keep `$411C=$05` **early**; tail-order parity with the stock is not
reachable while the blob is raw.

**3b. Drop `$4101-$4104 = 0` to pay for a delay loop.** Broke **Alien 3**
(MMC3): 0/9 captures matched, while Batman (non-MMC3) stayed 9/9. Cause: those
writes clear the MMC3 scanline timer/latch; leaving the menu's timer state set
breaks MMC3 titles. FACT (Batman vs Alien 3 is the control). Consequence: the
timer clear is **required**, so there is no blob budget for any dwell at all
(184 of 187 bytes already used).

## 4. "Use snippets of stock code as the preambles" — yes, and it is the strong move

FACT: the stock launch stub is **relocatable RAM code** (`$E9A4-$EA93`, copied
to `$0208`, run with the transform off) and it consumes a 12-byte descriptor at
`$0200-$0207`. It is not wired to the stock menu except through that
descriptor.

INFERENCE: the cleanest next experiment is therefore **not** to keep imitating
the stub in our own blob, but to

1. have our loader write the 12-byte descriptor the stub expects,
2. copy the stock stub itself to `$0208` (identical bytes, from the stock
   image), and
3. `JMP $0208`,

so the entire register plate, `$4139`/`$413F`, `$2018`/`$201A`, the page-3
clear, `$411C=$05` and `JMP ($FFFC)` are executed by **stock code, byte for
byte**, on our games.

Blocker to design around (FACT): the stub clears `$0300-$03FF`, and our launch
blob lives exactly there. Our code must move out of page 3 (e.g. to
`$0400-$04FF`, which the loader currently clears anyway) before this is safe.

This is a single, stock-derived change with no invented semantics, and it
subsumes every remaining hand-off difference we have found (register writes,
tail order, page-3 state, dwell).

## What is still unmeasured

- Whether page-3 contents or the 2661-cycle dwell actually matter on silicon —
  only a flash decides.
- The sensitivity sweep and the 235-title traced contract from the earlier
  plan are still not run.

## 5. The build this points at: hand off through the stock stub itself

Would relocating our code out of page 3 and zeroing it, or copying stock code as
the preamble, raise the odds? **Yes, materially — and the second subsumes the
first.** The stock stub is already present in every custom image (physical
`0x07E9A4`, untouched by the noplayer build), so nothing has to be invented:

1. loader writes the 12-byte descriptor at `$0200-$0207` that the stub expects,
2. loader copies the **stock stub bytes** (`0x07E9A4-0x07EA93`) to `$0208`,
3. `JMP $0208`.

Then the entire hand-off — the four window pages, `$4100`, `$4139`, `$413F`,
`$2018`, `$201A`, the `$0300-$03FF` clear, `$411C=$05`, `JMP ($FFFC)`, and the
2661-cycle dwell — is executed by the code that provably runs on silicon, from
RAM, with the pre-swapped encoding it expects. It removes every divergence
listed in sections 1-3 at once, including the encoding trap in 3a.

Feasibility (FACT, measured in `custom_rom/np_launch4.bin`):
- the loader page holds 30 `JMP $0300`, 30 config-write and 1 config-read
  references, and one `STA $0300,X` copy destination — all byte-pattern
  patchable;
- dropping our 187-byte blob frees space for the 240-byte stock stub copy loop;
- the stub's page-3 clear is harmless once our code no longer lives at `$0300`.

Only remaining derivation (INFERENCE, from
`research/evidence/menu_recovery/transform_stub_decode.txt`): the 12-byte
descriptor layout, i.e. how `$0200/$0202/$0204-$0207` encode ps, the block/sub
selection and the four consecutive absolute pages the stub computes. That is a
decode, not a guess.

Risk: a loader bug breaks every title. Mitigation: build it as `np_launch6` and
gate it in cvt first; the gate faults loudly on a broken loader (as it did on
the two withdrawn experiments above).

### 5.1 Descriptor layout, derived from the stub decode (INFERENCE)

Roles read straight out of `transform_stub_decode.txt`:

| descriptor byte | role in the stub | instruction |
|---|---|---|
| `$0200` | value written to `$410B` (page size, plain) | `E9A9 LDA $0200 / STA $410B` |
| `$0202` | OR'd into `$201A` | `E9B2 LDA $0202 / STA $0311`, `EA7D ORA $0311` |
| `$0204` | base 8 KiB page for the four windows (`$4107-$410A`), with `$0205` carrying the upper bits via `LSR $0205 / ROR $0204` | `E9DC`, `E9F3`, `EA0B` |
| `$0205` | upper page bits; also `($0205 << 4)` into `$0312`, which ORs into the `$4100` value | `E9E2`, `EA2E` |
| `$0206` | CHR/video sub-block: `<<2` OR'd into `$201A`, and shifted twice more for the `$2018` `Y<<4` | `EA4F`, `EA74`, `EA7A` |
| `$0207` | counts: `/2` feeds the `$4100` high bits (`Y`), `/2` again feeds `$2018` (`Y<<4`) | `EA1B`, `EA48` |
| `$4100` | `(Y \| $0312) & $77` | `EA32-EA34` |
| `$4139` | `((V & $80) >> 4) \| 1`, `V` = the `$4100` value | `EA37-EA40` |

Two consequences for our titles (INFERENCE):
- the stub writes the four windows as **consecutive absolute pages** starting at
  `$0204`, with `ps >= 5` writing `$4107 = $4109` and `$4108 = $410A` -- so the
  descriptor must carry our per-game `prg_block`/page pair in *that* encoding,
  not our loader's relative one;
- `$4139` is `$01` for every game in this build (bit 7 of `$4100` is always
  clear), matching what `patch_launch.py --stock-4139` already writes.

## 6. Exhaustive store census of the stock stub (FACT)

Every store instruction in the copied stub (`$E9A4-$EA93`, swap45-decoded,
all store opcodes, not just `STA abs`):

```
$E9A5 STA $A000     <- a legacy mapper write *before* the bank setup; we never do this
$E9AC STA $410B     $E9AF STA $0310   $E9B5 STA $0311
$E9C7 STA $0205     $E9D9 STA $0207   $E9E9 STA $0312
$E9F6 STX $4107     $E9FA STX $4108   $E9FE STX $4109   $EA02 STX $410A
$EA0E STX $4107     $EA11 STX $4109   $EA15 STX $4108   $EA18 STX $410A
$EA2A STA $0207     $EA34 STA $4100   $EA40 STA $4139   $EA45 STA $413F
$EA5C STA $0206     $EA64 STA $0207   $EA6F STA $2018   $EA80 STA $201A
$EA86 STA $0300,X (x256)             $EA8E STA $411C
```

So the complete register plate is exactly
`$4100,$4107-$410B,$411C,$4139,$413F,$2018,$201A` plus one **`STA $A000`**
whose value is the caller's (the stub starts with `PLA / STA $A000`).

**Correction to `worker7.md`:** its step 9 claims the stub also sets
`$412C`, `$1028`, `$102A`. They are not in the stub bytes; the census above
and the JSON decode agree. Either they belong to a different code path or the
note is wrong. Everything else in worker7 checks out against the bytes.

## 7. What now separates our image from the stock at game entry

| item | stock | np_launch6 | feasible? |
|---|---|---|---|
| register plate `$4100,$4107-$410B,$411C,$4139,$413F,$2018,$201A` | ✓ | ✓ same values | done |
| `STA $A000` (legacy mapper write before the plate) | ✓ | ✗ | yes, 5 bytes |
| `$0300-$03FF` clear / dwell | ✓ | ✓ | done |
| descriptor bytes 8 and 10-11 (`$0144`, two pushed bytes) | ✓ | ✗ | yes |
| **game payload block** | **block 0 only** (every stock title: Fairy's Treasure `$4100=$03`, vector page `0x17FFFC`) | **blocks 1-7** | **no** — 30 raw titles need ~11 MB; block 0 is 2 MB and the stock fits 240 titles there only because it strips/compresses them |

The one difference left that the stock never exercises on silicon is therefore
the *game block*. Making ours match means a compressed payload and a
decompressor in the cart — a redesign, not a patch. Everything else is a
handful of bytes, all now known.
