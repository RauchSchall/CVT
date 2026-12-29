# VT18 hardware facts (authoritative — read this before touching memory)

Purpose: stop repeating wrong assumptions. This page cites the datasheet, not
inference. Source: `docs/VT18 Data Sheet RevisionA9 _ENG.pdf`
(an A10 copy also exists under
`research/evidence/menus/campaign5/lane_4/vendor_docs/`).

## RAM: there is NO external SRAM on this board

The VT18 has **two on-chip SRAMs, and nothing else**:

| memory | size | datasheet wording |
|---|---|---|
| internal **program** RAM | **4 KiB** | "a 4K Bytes SRAM as internal program memory … will be the zero page RAM, STACK and some memory of CPU" |
| internal **video** RAM | **2 KiB** | "the other 2K Bytes SRAM for Video RAM … stores pattern vectors for 2 pages of background" |

- Tile/background **patterns do not live in the 2 KiB video RAM** — it stores
  the pattern *vectors* (the two nametables/pages). The actual tile patterns
  come from **external video memory (flash)**, which is read-only here.
- `$6000–$7FFF` is the **`X67CSB` external-SRAM chip-select** area. The A9
  erratum (p.28) says: *"Must set bits D3~D0 of $410D as $A when using flash
  memory in 16-bit mode. **The external SRAM is not available as using the flash
  memory in 16-bit mode.**"* This board uses 16-bit flash mode, so
  `$6000–$7FFF` is **not backed by RAM**.

### Consequences (do not repeat the old mistake)

- Do **not** place shims, code, state, or save data at `$6000–$7FFF` and expect
  it to persist. There is no 8 KiB writable RAM there.
- **RETRACTED:** the earlier claim "ext SRAM `$6000–$7FFF` is real writable
  8 KiB RAM (HW-OBSERVED T2 class 4 / size 8K; np9 ran code at `$6100`)" is
  wrong. Those T2 reads were not independent RAM (they reviewed flash / open-bus
  / mirrored content). Do not cite that result again.
- On-chip program RAM: the datasheet gives 4 KiB at `$0000–$0FFF`; the board has
  been observed to mirror `$0800–$0FFF` onto `$0000–$07FF` (T1 FAIL), so treat
  the independently useful program RAM as ~2 KiB at `$0000–$07FF`.
- There is **no writable pattern (CHR) memory** on this board.
- The `cvt` model still gives `$6000–$7FFF` an 8 KiB backing store
  (`BoardMemory` `external_ram_present = true`). That is **optimistic and does
  not match hardware**, and it is the most likely reason cvt "passes" games the
  board garbles. Do not trust cvt results that depend on `$6000–$7FFF` storing.

## What this means for the CHR-RAM titles

The eight CHR-RAM titles — **Castlevania, Mega Man, Bionic Commando, Metal Gear,
Indiana Jones, Battle Chess, Metroid, Maniac Mansion** — upload their own tile
patterns into CHR RAM on the original cart. This board has **nowhere writable to
put those patterns** (no 8 KiB CHR RAM, no external SRAM, and the 2 KiB video
RAM is nametables). Therefore:

- Only **one static packed tile set** (a flash video-window snapshot) can be
  displayed per row. It cannot follow the title→gameplay→scene changes.
- This is a **hard T3 limit, not a tooling bug**. Packing a different snapshot
  only chooses *which* screen looks right (title vs gameplay).
- **"SRAM-as-video" is impossible: there is no SRAM.** Any plan that fills
  `$6000–$7FFF` from the CPU and reads it as video cannot work on this board.
- The boot/title screen of these titles garbling is the same limit: the game's
  title-screen CHR upload is discarded, so the display shows whatever static set
  was packed.

## Citations

- A9 General Description / "Internal RAM": "One 2K bytes RAM for VIDEO Memory,
  and one 4K bytes for Program RAM."
- A9 pin table: `X67CSB` = `Address 6000H~7FFFH … chip selector`.
- A9 p.28 erratum: external SRAM unavailable in 16-bit flash mode.
- A9 address map: `6000H` = "Extension RAM area" (external).
