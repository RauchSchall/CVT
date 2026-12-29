/*
 * gb_write - program an image into the S29GL128N parallel flash on the
 *            Raspberry Pi hat.  Companion to gb_dump.c: same BCM GPIO and
 *            MCP23017 assignments, same little-endian 16-bit word layout.
 *
 * Build:  gcc -O2 -Wall -Wextra -o gb_write gb_write.c
 * Usage:  sudo ./gb_write [options] image.bin      (see --help)
 *
 * Hardware facts taken from gb_flash.kicad_sch:
 *   - x16 word mode (BYTE# high), CE# tied low, RESET# and WP#/ACC tied
 *     high, RY/BY# not connected.  Completion of program/erase is therefore
 *     detected with DQ7 Data# polling, not with RY/BY#.
 *   - A0-A5 and A22 are Pi GPIOs, A6-A13 are MCP23017 GPA0-7, A14-A21 are
 *     MCP23017 GPB0-7.  DQ0-DQ15, /WE and /OE are Pi GPIOs.
 *
 * Method (datasheet S29GL-N, section 9, x16 command table):
 *   - The image is placed at word address -s (default 0).  Every 64 Kword
 *     sector touched by the image is read first and merged with the new
 *     data, so words of a partially covered sector that lie outside the
 *     image are preserved.  A sector is erased only if a bit has to go
 *     from 0 to 1; sectors that already match are left alone.
 *   - Words are written with the Unlock Bypass program command
 *     (2 bus cycles per word), erase uses the 6-cycle sector erase
 *     sequence, and the device is identified with the autoselect sequence
 *     before anything is changed.
 *   - Each sector is read back and compared after it has been written.
 *   - Bus timing follows the datasheet (S29GL128N10, sections 15.1 and 15.3,
 *     see the timing note below), but the defaults are deliberately
 *     conservative for the real GB flash hat: 5 us steps on writes and 5 us
 *     from the last address change to sampling DQ.  The bare datasheet
 *     minimums produced intermittent false DQ7 polling failures on the board;
 *     the conservative defaults completed a full 16 MB write with every
 *     sector verified.  The faster timings remain available with
 *     --edge-ns/--access-ns.  Nothing is slept: the I2C write() to the
 *     expander already waits for the transfer.  Total time is set by the
 *     flash's own word program time (typ. 60 us), not by the Pi.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

#define GPIO_PAGE_SIZE  0x1000
#define GPIOMEM_PATH    "/dev/gpiomem"

#define GPIO_SET0       0x1C
#define GPIO_CLR0       0x28
#define GPIO_LEVEL0     0x34

/* BCM GPIO assignments from the KiCad schematic (same as gb_dump.c) */
#define GPIO_DQ0   4
#define GPIO_DQ1   17
#define GPIO_DQ2   27
#define GPIO_DQ3   22
#define GPIO_DQ4   5
#define GPIO_DQ5   6
#define GPIO_DQ6   13
#define GPIO_DQ7   19
#define GPIO_DQ8   26
#define GPIO_DQ9   18
#define GPIO_DQ10  23
#define GPIO_DQ11  24
#define GPIO_DQ12  25
#define GPIO_DQ13  12
#define GPIO_DQ14  16
#define GPIO_DQ15  20
#define GPIO_WE_N  21
#define GPIO_OE_N  7
#define GPIO_A0    8
#define GPIO_A1    9
#define GPIO_A2    10
#define GPIO_A3    11
#define GPIO_A4    14
#define GPIO_A5    15
#define GPIO_A22   1

/* MCP23017 on I2C: GPA = A6..A13, GPB = A14..A21 */
#define I2C_BUS_PATH   "/dev/i2c-1"
#define MCP23017_ADDR  0x20
#define REG_IODIRA     0x00
#define REG_IODIRB     0x01
#define REG_OLATA      0x14
#define REG_OLATB      0x15

/* S29GL128N: 128 Mbit = 8 Mword x16, 128 sectors of 64 Kword */
#define FLASH_SIZE_WORDS  (8u * 1024u * 1024u)
#define SECTOR_WORDS      0x10000u
#define NUM_SECTORS       (FLASH_SIZE_WORDS / SECTOR_WORDS)

/*
 * Bus timing, S29GL128N10 (100 ns speed grade, VIO = VCC = 3 V), datasheet
 * sections 15.1 (read) and 15.3 (erase/program), worst-case values:
 *   read:   tRC >= 100, tACC <= 100, tOE <= 25 (35 for data# polling),
 *           tDF <= 20, tOH >= 0, tOEH >= 10 (polling) ns
 *   write:  tWC >= 100, tAS >= 0, tAH >= 45, tDS >= 45, tDH >= 0,
 *           tWP >= 35, tWPH >= 30, tGHWL >= 0, tCS >= 0 ns
 * /CE is hard-wired low, so only /WE and /OE are toggled.
 *
 * Write cycle (see bus_write): /OE high, wait EDGE (covers tDF), drive DQ,
 * set the address, wait EDGE (tAS, tDS), /WE low, wait EDGE (tWP; the address
 * is then still held for >= 2*EDGE after /WE fell: tAH), /WE high, wait EDGE
 * (tWPH, tDH).  Every wait is therefore >= EDGE_NS_MIN, which is above all of
 * the minimums listed above, and a whole cycle takes >= 3 * EDGE (tWC).
 *
 * Read cycle (see bus_read): /OE high, set the address, /OE low, then sample
 * once ACCESS_NS have passed since the last address write (tACC) and 4 * tOE
 * since /OE fell.
 *
 * The I2C write() to the MCP23017 returns after the transfer (including STOP),
 * which is after the expander has latched the address, so no extra settle
 * delay is needed (--settle-us can still add one).  The previous version slept
 * 270 us after every expander write and used 1 us steps.
 */
#define FLASH_TACC_NS      100u
#define FLASH_TOE_POLL_NS   35u
#define FLASH_TDF_NS        20u
#define FLASH_TWP_NS        35u
#define FLASH_TWPH_NS       30u
#define FLASH_TDS_NS        45u
#define FLASH_TAH_NS        45u

#define SETTLE_US_DEFAULT    0u
/*
 * Conservative defaults for the real GB flash hat.  With the datasheet
 * minimums this board produced intermittent false DQ7 polling failures;
 * 5 us steps completed a full 16 MB write with all 128 sectors verified.
 * The faster timings remain available with --edge-ns/--access-ns.
 */
#define EDGE_NS_DEFAULT   5000u
#define EDGE_NS_MIN        100u
#define ACCESS_NS_DEFAULT 5000u
#define ACCESS_NS_MIN      FLASH_TACC_NS

/* The smallest user-selectable step must still cover every write-side minimum. */
_Static_assert(EDGE_NS_MIN >= FLASH_TDF_NS && EDGE_NS_MIN >= FLASH_TWP_NS &&
	       EDGE_NS_MIN >= FLASH_TWPH_NS && EDGE_NS_MIN >= FLASH_TDS_NS &&
	       EDGE_NS_MIN >= FLASH_TAH_NS && 3 * EDGE_NS_MIN >= 100u,
	       "EDGE_NS_MIN is below a datasheet write-timing minimum");

#define WE_BIT  (1u << GPIO_WE_N)
#define OE_BIT  (1u << GPIO_OE_N)

#define PROGRAM_TIMEOUT_NS  5000000ULL       /* word program: typ 60 us   */
#define ERASE_TIMEOUT_NS    10000000000ULL   /* sector erase: max 3.5 s   */

static unsigned settle_us = SETTLE_US_DEFAULT;
static unsigned edge_ns   = EDGE_NS_DEFAULT;
static unsigned access_ns = ACCESS_NS_DEFAULT;
static uint64_t addr_stable_ns;         /* when the last address line was written */

static volatile sig_atomic_t g_abort;
static int in_bypass;
static int hw_ready;

/* Pi pin tables */
static const int dq_pin[16] = {
	GPIO_DQ0, GPIO_DQ1, GPIO_DQ2,  GPIO_DQ3,  GPIO_DQ4,  GPIO_DQ5,  GPIO_DQ6,  GPIO_DQ7,
	GPIO_DQ8, GPIO_DQ9, GPIO_DQ10, GPIO_DQ11, GPIO_DQ12, GPIO_DQ13, GPIO_DQ14, GPIO_DQ15
};
static const int addr_lo_pin[6] = {
	GPIO_A0, GPIO_A1, GPIO_A2, GPIO_A3, GPIO_A4, GPIO_A5
};

static uint32_t dq_mask_all;
static uint32_t addr_gpio_mask;
static uint32_t dq_lo_tab[256], dq_hi_tab[256];
static uint32_t dq_fsel_clr[3], dq_fsel_out[3];
static int dq_is_out = -1;
static int mcp_a = -1, mcp_b = -1;

/*
 * Hardware access layer.  The real implementation is at the end of the
 * file; a host-side flash model can replace it by defining
 * GB_WRITE_TEST_BACKEND and supplying these functions.
 */
static void     hw_set(uint32_t mask);               /* GPSET0 */
static void     hw_clr(uint32_t mask);               /* GPCLR0 */
static uint32_t hw_lev(void);                        /* GPLEV0 */
static uint32_t hw_fsel_get(int reg);                /* GPFSEL0..2 */
static void     hw_fsel_put(int reg, uint32_t val);
static int      hw_mcp_write(uint8_t reg, uint8_t val);
static int      hw_open(void);
static void     hw_close(void);

/* ------------------------------------------------------------------ */
/* Utilities                                                          */
/* ------------------------------------------------------------------ */

static uint64_t now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void spin_ns(uint32_t ns)
{
	uint64_t end = now_ns() + ns;

	while (now_ns() < end)
		;
}

/* Busy-wait until at least 'ns' nanoseconds have passed since 't0'. */
static void wait_since(uint64_t t0, unsigned ns)
{
	while (now_ns() - t0 < ns)
		;
}

static void sleep_us(unsigned us)
{
	struct timespec req;

	req.tv_sec = us / 1000000u;
	req.tv_nsec = (long)(us % 1000000u) * 1000L;
	while (nanosleep(&req, &req) < 0 && errno == EINTR)
		;
}

static void on_signal(int sig)
{
	(void)sig;
	g_abort = 1;
}

static void dq_direction(int out);

/* Leave the bus idle: /WE and /OE high, DQ released. */
static void bus_safe_state(void)
{
	if (!hw_ready)
		return;
	hw_set(WE_BIT | OE_BIT);
	dq_direction(0);
}

static void die(const char *fmt, ...)
{
	va_list ap;

	bus_safe_state();
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(EXIT_FAILURE);
}

static void init_tables(void)
{
	int i, b;

	for (i = 0; i < 256; i++) {
		for (b = 0; b < 8; b++) {
			if ((i >> b) & 1) {
				dq_lo_tab[i] |= 1u << dq_pin[b];
				dq_hi_tab[i] |= 1u << dq_pin[b + 8];
			}
		}
	}
	for (i = 0; i < 16; i++) {
		int p = dq_pin[i];

		dq_mask_all |= 1u << p;
		dq_fsel_clr[p / 10] |= 7u << ((p % 10) * 3);
		dq_fsel_out[p / 10] |= 1u << ((p % 10) * 3);
	}
	for (i = 0; i < 6; i++)
		addr_gpio_mask |= 1u << addr_lo_pin[i];
	addr_gpio_mask |= 1u << GPIO_A22;
}

/* ------------------------------------------------------------------ */
/* GPIO / MCP23017 level                                              */
/* ------------------------------------------------------------------ */

static void dq_direction(int out)
{
	int r;

	if (dq_is_out == out)
		return;
	for (r = 0; r < 3; r++) {
		uint32_t v = hw_fsel_get(r) & ~dq_fsel_clr[r];

		if (out)
			v |= dq_fsel_out[r];
		hw_fsel_put(r, v);
	}
	dq_is_out = out;
}

static void drive_data(uint16_t data)
{
	uint32_t set = dq_lo_tab[data & 0xFF] | dq_hi_tab[data >> 8];

	hw_set(set);
	hw_clr(dq_mask_all & ~set);
}

static uint16_t sample_data(uint32_t lev)
{
	uint16_t d = 0;
	int i;

	for (i = 0; i < 16; i++)
		if ((lev >> dq_pin[i]) & 1)
			d |= (uint16_t)(1u << i);
	return d;
}

static int mcp_write_reg(uint8_t reg, uint8_t val)
{
	if (hw_mcp_write(reg, val) < 0)
		return -1;
	if (settle_us)
		sleep_us(settle_us);
	return 0;
}

static int mcp_init(void)
{
	/* Latches first, then enable the outputs (as in gb_dump.c). */
	if (mcp_write_reg(REG_OLATB, 0x00) < 0 ||
	    mcp_write_reg(REG_OLATA, 0x00) < 0 ||
	    mcp_write_reg(REG_IODIRB, 0x00) < 0 ||
	    mcp_write_reg(REG_IODIRA, 0x00) < 0)
		return -1;
	mcp_a = 0;
	mcp_b = 0;
	return 0;
}

/*
 * Present a word address.  Only call with /WE and /OE high.  The expander
 * is only written when its half of the address really changes, so
 * sequential accesses cost one I2C write per 64 words.
 */
static void set_address(uint32_t addr)
{
	uint32_t set = 0;
	int a = (int)((addr >> 6) & 0xFF);
	int b = (int)((addr >> 14) & 0xFF);
	int i;

	for (i = 0; i < 6; i++)
		if ((addr >> i) & 1)
			set |= 1u << addr_lo_pin[i];
	if ((addr >> 22) & 1)
		set |= 1u << GPIO_A22;
	hw_set(set);
	hw_clr(addr_gpio_mask & ~set);

	if (b != mcp_b) {
		if (mcp_write_reg(REG_OLATB, (uint8_t)b) < 0)
			die("MCP23017 write failed while setting address 0x%06X", addr);
		mcp_b = b;
	}
	if (a != mcp_a) {
		if (mcp_write_reg(REG_OLATA, (uint8_t)a) < 0)
			die("MCP23017 write failed while setting address 0x%06X", addr);
		mcp_a = a;
	}
	addr_stable_ns = now_ns();
}

/* ------------------------------------------------------------------ */
/* Bus cycles                                                         */
/* ------------------------------------------------------------------ */

static void edge_delay(void)
{
	spin_ns(edge_ns);
}

/* One write cycle: /OE high, drive DQ, pulse /WE (CE# is hard-wired low). */
static void bus_write(uint32_t addr, uint16_t data)
{
	hw_set(OE_BIT);                 /* flash outputs off ...           */
	if (dq_is_out != 1)
		edge_delay();           /* ... for at least tDF before we drive DQ */
	drive_data(data);               /* preload levels, then enable outputs */
	dq_direction(1);
	set_address(addr);
	edge_delay();
	hw_clr(WE_BIT);                 /* address latched on falling edge */
	edge_delay();
	hw_set(WE_BIT);                 /* data latched on rising edge     */
	edge_delay();
}

/* One read cycle: release DQ first, then let the flash drive it. */
static uint16_t bus_read(uint32_t addr)
{
	uint32_t lev;
	uint64_t t_oe;

	hw_set(OE_BIT);
	dq_direction(0);
	set_address(addr);
	hw_clr(OE_BIT);
	t_oe = now_ns();
	wait_since(t_oe, 4 * FLASH_TOE_POLL_NS);    /* tOE (data# polling: 35 ns) */
	wait_since(addr_stable_ns, access_ns);      /* tACC */
	lev = hw_lev();
	hw_set(OE_BIT);
	return sample_data(lev);
}

/* ------------------------------------------------------------------ */
/* Flash commands                                                     */
/* ------------------------------------------------------------------ */

/* Command addresses only decode A10..A0; keep the upper bits of 'base'. */
static uint32_t cmd_addr(uint32_t base, uint32_t a)
{
	return (base & ~0x7FFu) | a;
}

static void flash_reset(void)
{
	bus_write(0, 0xF0);
	sleep_us(1000);
}

static void unlock_bypass_enter(uint32_t base)
{
	bus_write(cmd_addr(base, 0x555), 0xAA);
	bus_write(cmd_addr(base, 0x2AA), 0x55);
	bus_write(cmd_addr(base, 0x555), 0x20);
	in_bypass = 1;
}

static void unlock_bypass_exit(void)
{
	if (!in_bypass)
		return;
	bus_write(0, 0x90);
	bus_write(0, 0x00);
	in_bypass = 0;
	sleep_us(100);
}

/* Autoselect: manufacturer 0x0001, device 0x227E / 0x2221 / 0x2201 (GL128N). */
static int flash_check_id(int verbose)
{
	uint16_t man, d1, d2, d3;

	bus_write(0x555, 0xAA);
	bus_write(0x2AA, 0x55);
	bus_write(0x555, 0x90);
	man = bus_read(0x00);
	d1  = bus_read(0x01);
	d2  = bus_read(0x0E);
	d3  = bus_read(0x0F);
	flash_reset();

	if (verbose)
		fprintf(stderr, "Flash ID: manufacturer 0x%04X, device 0x%04X 0x%04X 0x%04X\n",
			man, d1, d2, d3);
	if (man != 0x0001 || d1 != 0x227E || d2 != 0x2221 || d3 != 0x2201) {
		fprintf(stderr, "Unexpected flash ID (want 0x0001, 0x227E 0x2221 0x2201 for S29GL128N).\n");
		return -1;
	}
	return 0;
}

/*
 * Data# polling for a word program: DQ7 reads the complement of the
 * programmed bit until the embedded algorithm finishes.  DQ5 = 1 means the
 * internal time limit was exceeded; DQ7 must be rechecked in that case.
 */
static int wait_program(uint32_t addr, uint16_t data)
{
	uint64_t deadline = now_ns() + PROGRAM_TIMEOUT_NS;
	int i;

	for (;;) {
		uint16_t s = bus_read(addr);

		if (((s ^ data) & 0x80) == 0)
			break;
		if (s & 0x20) {
			s = bus_read(addr);
			if (((s ^ data) & 0x80) == 0)
				break;
			return -1;
		}
		if (now_ns() > deadline)
			return -1;
	}
	/* DQ0-DQ6 may lag DQ7: wait for the true word on successive reads. */
	for (i = 0; i < 4; i++)
		if (bus_read(addr) == data)
			return 0;
	return -1;
}

/* Unlock-bypass program: cycle 1 = A0h, cycle 2 = data at the word address. */
static int program_word(uint32_t addr, uint16_t data)
{
	bus_write(addr, 0xA0);
	bus_write(addr, data);
	return wait_program(addr, data);
}

/* Sector erase (6 cycles), then poll DQ7 until it reads 1. */
static int erase_sector(uint32_t sector)
{
	uint32_t base = sector * SECTOR_WORDS;
	uint64_t deadline;

	bus_write(cmd_addr(base, 0x555), 0xAA);
	bus_write(cmd_addr(base, 0x2AA), 0x55);
	bus_write(cmd_addr(base, 0x555), 0x80);
	bus_write(cmd_addr(base, 0x555), 0xAA);
	bus_write(cmd_addr(base, 0x2AA), 0x55);
	bus_write(base, 0x30);

	deadline = now_ns() + ERASE_TIMEOUT_NS;
	for (;;) {
		uint16_t s = bus_read(base);

		if (s & 0x80)
			return 0;
		if (s & 0x20) {
			s = bus_read(base);
			return (s & 0x80) ? 0 : -1;
		}
		if (now_ns() > deadline)
			return -1;
		sleep_us(1000);
	}
}

/* ------------------------------------------------------------------ */
/* Sector handling                                                    */
/* ------------------------------------------------------------------ */

static int do_erase = 1, do_verify = 1, dry_run;

static uint16_t old_buf[SECTOR_WORDS];
static uint16_t new_buf[SECTOR_WORDS];
static uint16_t chk_buf[SECTOR_WORDS];

struct stats {
	unsigned unchanged, erased, programmed;
	uint64_t words;
};

static int read_sector(uint32_t sector, uint16_t *buf)
{
	uint32_t base = sector * SECTOR_WORDS;
	uint32_t i;

	for (i = 0; i < SECTOR_WORDS; i++) {
		if ((i & 0x3FF) == 0 && g_abort)
			return -1;
		buf[i] = bus_read(base + i);
	}
	return 0;
}

/*
 * Leave the chip in read-array mode after an error or interruption.  After a
 * failed program/erase (DQ5 = 1 or timeout) the chip stays in that state until
 * it is reset, so send F0 first; the bypass exit sequence (90, 00) follows if
 * the chip may still be in unlock bypass, then a final reset.  After a mere
 * abort between words the chip is idle in unlock bypass, so F0 is not sent.
 */
static void recover(int chip_failed)
{
	if (chip_failed) {
		bus_write(0, 0xF0);
		sleep_us(100);
	}
	unlock_bypass_exit();
	flash_reset();
}

static int process_sector(uint32_t s, const uint16_t *img, uint32_t start,
			  uint32_t nwords, struct stats *st)
{
	uint32_t base = s * SECTOR_WORDS;
	uint32_t end = start + nwords;
	uint32_t lo = start > base ? start : base;
	uint32_t hi = end < base + SECTOR_WORDS ? end : base + SECTOR_WORDS;
	uint32_t i, ndiff = 0, nprog = 0, bad = 0;
	int need_erase = 0, erased = 0;

	if (read_sector(s, old_buf) < 0)
		return -1;
	memcpy(new_buf, old_buf, sizeof(new_buf));
	for (i = lo; i < hi; i++)
		new_buf[i - base] = img[i - start];

	for (i = 0; i < SECTOR_WORDS; i++) {
		if (new_buf[i] != old_buf[i])
			ndiff++;
		if (new_buf[i] & ~old_buf[i])   /* a bit must go 0 -> 1 */
			need_erase = 1;
	}

	if (ndiff == 0) {
		printf("sector %3u @ 0x%06X: unchanged\n", s, base);
		st->unchanged++;
		return 0;
	}
	if (dry_run) {
		printf("sector %3u @ 0x%06X: would %sprogram %u words\n",
		       s, base, need_erase ? "erase and " : "", ndiff);
		return 0;
	}
	if (need_erase && !do_erase) {
		fprintf(stderr, "sector %u @ 0x%06X needs an erase but --no-erase was given\n", s, base);
		return -1;
	}

	if (need_erase) {
		if (erase_sector(s) < 0) {
			recover(1);
			fprintf(stderr, "sector %u @ 0x%06X: erase failed or timed out "
				"(sector protected?)\n", s, base);
			return -1;
		}
		if (read_sector(s, chk_buf) < 0) {
			recover(0);
			return -1;
		}
		for (i = 0; i < SECTOR_WORDS; i++) {
			if (chk_buf[i] != 0xFFFF) {
				fprintf(stderr, "sector %u: not blank after erase at 0x%06X (read 0x%04X)\n",
					s, base + i, chk_buf[i]);
				recover(0);
				return -1;
			}
		}
		erased = 1;
		st->erased++;
	}

	unlock_bypass_enter(base);
	for (i = 0; i < SECTOR_WORDS; i++) {
		uint16_t cur = erased ? 0xFFFF : old_buf[i];

		if (new_buf[i] == cur)
			continue;
		if (g_abort) {
			recover(0);
			fprintf(stderr, "interrupted in sector %u\n", s);
			return -1;
		}
		if (program_word(base + i, new_buf[i]) < 0) {
			recover(1);
			fprintf(stderr, "sector %u: programming failed at word 0x%06X (data 0x%04X)\n",
				s, base + i, new_buf[i]);
			return -1;
		}
		nprog++;
	}
	unlock_bypass_exit();
	flash_reset();

	if (do_verify) {
		if (read_sector(s, chk_buf) < 0)
			return -1;
		for (i = 0; i < SECTOR_WORDS; i++) {
			if (chk_buf[i] != new_buf[i]) {
				if (bad < 8)
					fprintf(stderr, "verify: word 0x%06X wrote 0x%04X read 0x%04X\n",
						base + i, new_buf[i], chk_buf[i]);
				bad++;
			}
		}
		if (bad) {
			fprintf(stderr, "sector %u: %u words failed verification\n", s, bad);
			return -1;
		}
	}

	printf("sector %3u @ 0x%06X: %s%u words programmed%s\n", s, base,
	       erased ? "erased, " : "", nprog, do_verify ? ", verified" : "");
	st->programmed++;
	st->words += nprog;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Image and command line                                             */
/* ------------------------------------------------------------------ */

/* Raw binary, little endian words (the layout gb_dump writes). */
static uint16_t *load_image(const char *path, uint32_t *nwords)
{
	FILE *fp = fopen(path, "rb");
	uint8_t *bytes;
	uint16_t *w;
	long size;
	size_t n, i;

	if (!fp) {
		fprintf(stderr, "Cannot open %s: %s\n", path, strerror(errno));
		return NULL;
	}
	if (fseek(fp, 0, SEEK_END) != 0 || (size = ftell(fp)) < 0 || fseek(fp, 0, SEEK_SET) != 0) {
		fprintf(stderr, "Cannot determine size of %s\n", path);
		fclose(fp);
		return NULL;
	}
	if (size == 0 || (unsigned long)size > FLASH_SIZE_WORDS * 2ul) {
		fprintf(stderr, "%s: size %ld bytes is empty or larger than the 16 MB flash\n", path, size);
		fclose(fp);
		return NULL;
	}
	n = ((size_t)size + 1) / 2;
	bytes = malloc(n * 2);
	w = malloc(n * sizeof(*w));
	if (!bytes || !w) {
		fprintf(stderr, "Out of memory\n");
		free(bytes);
		free(w);
		fclose(fp);
		return NULL;
	}
	memset(bytes, 0xFF, n * 2);         /* odd-sized file: pad with erased value */
	if (fread(bytes, 1, (size_t)size, fp) != (size_t)size) {
		fprintf(stderr, "Read error on %s\n", path);
		free(bytes);
		free(w);
		fclose(fp);
		return NULL;
	}
	fclose(fp);
	for (i = 0; i < n; i++)
		w[i] = (uint16_t)(bytes[2 * i] | (bytes[2 * i + 1] << 8));
	free(bytes);
	*nwords = (uint32_t)n;
	return w;
}

static void usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [options] image.bin\n"
		"  Writes a raw image (little-endian 16-bit words, as written by gb_dump)\n"
		"  into the S29GL128N flash.  Sectors touched by the image are merged with\n"
		"  their current contents, erased only when needed, programmed and verified.\n\n"
		"  -s WORD         first flash word address to write (default 0)\n"
		"  -y, --yes       do not ask for confirmation\n"
		"  --dry-run       read and compare only; change nothing\n"
		"  --no-erase      never erase; fail if a sector would need it\n"
		"  --no-verify     skip the read-back after each sector\n"
		"  --no-id-check   do not insist on the S29GL128N autoselect ID\n"
		"  --id            read and print the flash ID, then exit\n"
		"  --settle-us N   extra delay after each MCP23017 write (default %u; the I2C\n"
		"                  write() already waits for the transfer)\n"
		"  --edge-ns N     /WE and /OE step width in write cycles (default %u, minimum %u)\n"
		"  --access-ns N   read: delay from the last address change to sampling DQ\n"
		"                  (default %u, minimum %u = the flash's tACC)\n",
		prog, SETTLE_US_DEFAULT, EDGE_NS_DEFAULT, EDGE_NS_MIN,
		ACCESS_NS_DEFAULT, ACCESS_NS_MIN);
}

static int parse_ul(const char *s, unsigned long max, unsigned long *out)
{
	char *endp;
	unsigned long v;

	errno = 0;
	v = strtoul(s, &endp, 0);
	if (errno || endp == s || *endp != '\0' || v > max)
		return -1;
	*out = v;
	return 0;
}

int main(int argc, char *argv[])
{
	const char *image = NULL;
	uint32_t start = 0, nwords = 0;
	unsigned long v;
	int yes = 0, id_check = 1, id_only = 0, i;
	uint16_t *img = NULL;
	struct sigaction sa;
	struct stats st;
	uint64_t t0;
	int rc = 1;
	uint32_t s, first, last;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
			usage(argv[0]);
			return 0;
		} else if (!strcmp(a, "-y") || !strcmp(a, "--yes")) {
			yes = 1;
		} else if (!strcmp(a, "--dry-run")) {
			dry_run = 1;
		} else if (!strcmp(a, "--no-erase")) {
			do_erase = 0;
		} else if (!strcmp(a, "--no-verify")) {
			do_verify = 0;
		} else if (!strcmp(a, "--no-id-check")) {
			id_check = 0;
		} else if (!strcmp(a, "--id")) {
			id_only = 1;
		} else if (!strcmp(a, "-s") && i + 1 < argc) {
			if (parse_ul(argv[++i], FLASH_SIZE_WORDS - 1, &v) < 0) {
				fprintf(stderr, "Invalid start word '%s' (valid: 0..0x%06X)\n",
					argv[i], FLASH_SIZE_WORDS - 1);
				return 2;
			}
			start = (uint32_t)v;
		} else if (!strcmp(a, "--settle-us") && i + 1 < argc) {
			if (parse_ul(argv[++i], 1000000, &v) < 0) {
				fprintf(stderr, "Invalid --settle-us value '%s'\n", argv[i]);
				return 2;
			}
			settle_us = (unsigned)v;
		} else if (!strcmp(a, "--edge-ns") && i + 1 < argc) {
			if (parse_ul(argv[++i], 1000000, &v) < 0 || v < EDGE_NS_MIN) {
				fprintf(stderr, "Invalid --edge-ns value '%s' (minimum %u)\n", argv[i], EDGE_NS_MIN);
				return 2;
			}
			edge_ns = (unsigned)v;
		} else if (!strcmp(a, "--access-ns") && i + 1 < argc) {
			if (parse_ul(argv[++i], 1000000, &v) < 0 || v < ACCESS_NS_MIN) {
				fprintf(stderr, "Invalid --access-ns value '%s' (minimum %u)\n", argv[i], ACCESS_NS_MIN);
				return 2;
			}
			access_ns = (unsigned)v;
		} else if (a[0] == '-' && a[1] != '\0') {
			if (i + 1 >= argc && (!strcmp(a, "-s") || !strcmp(a, "--settle-us") ||
					      !strcmp(a, "--edge-ns") || !strcmp(a, "--access-ns")))
				fprintf(stderr, "Option '%s' needs a value\n", a);
			else
				fprintf(stderr, "Unknown option '%s'\n", a);
			usage(argv[0]);
			return 2;
		} else if (!image) {
			image = a;
		} else {
			usage(argv[0]);
			return 2;
		}
	}
	if (!image && !id_only) {
		usage(argv[0]);
		return 2;
	}

	if (image) {
		img = load_image(image, &nwords);
		if (!img)
			return 1;
		if (nwords > FLASH_SIZE_WORDS - start) {
			fprintf(stderr, "Image (%u words) does not fit at word 0x%06X (flash has %u words)\n",
				nwords, start, FLASH_SIZE_WORDS);
			free(img);
			return 2;
		}
	}

	init_tables();
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	if (hw_open() < 0 || mcp_init() < 0) {
		hw_close();
		free(img);
		return 1;
	}
	hw_ready = 1;

	flash_reset();                      /* read-array mode; harmless if already there */
	if (id_only || id_check) {
		int idrc = flash_check_id(1);

		if (id_only) {
			rc = idrc < 0 ? 1 : 0;
			goto out;
		}
		if (idrc < 0) {
			fprintf(stderr, "Refusing to continue (use --no-id-check to override).\n");
			goto out;
		}
	}

	first = start / SECTOR_WORDS;
	last = (start + nwords - 1) / SECTOR_WORDS;
	printf("gb_write - S29GL128N flash writer\n");
	printf("Image:   %s (%u words, %u bytes)\n", image, nwords, nwords * 2);
	printf("Range:   word 0x%06X - 0x%06X, sectors %u-%u\n", start, start + nwords - 1, first, last);
	if (dry_run)
		printf("Mode:    dry run, nothing will be changed\n");
	else if (!yes) {
		char line[16];

		printf("Sectors that differ will be erased and reprogrammed. Type 'yes' to continue: ");
		fflush(stdout);
		if (!fgets(line, sizeof(line), stdin) || strncmp(line, "yes", 3) != 0) {
			fprintf(stderr, "Aborted.\n");
			goto out;
		}
	}

	memset(&st, 0, sizeof(st));
	t0 = now_ns();
	for (s = first; s <= last; s++) {
		if (g_abort) {
			fprintf(stderr, "Interrupted.\n");
			goto out;
		}
		if (process_sector(s, img, start, nwords, &st) < 0) {
			fprintf(stderr, "FAILED. The flash may be partially written; fix the cause and rerun (finished sectors are skipped).\n");
			goto out;
		}
	}
	printf("Done in %.1f s: %u sectors unchanged, %u erased, %u programmed (%llu words)\n",
	       (now_ns() - t0) / 1e9, st.unchanged, st.erased, st.programmed,
	       (unsigned long long)st.words);
	rc = 0;

out:
	bus_safe_state();
	hw_close();
	free(img);
	return rc;
}

/*
 * Bring the Pi pins to a safe idle state: /WE and /OE high and the address
 * pins low *before* any of them becomes an output, DQ as inputs.  Shared by
 * the real backend and the host-side test model.
 */
static void pin_to_output(int p)
{
	uint32_t v = hw_fsel_get(p / 10) & ~(7u << ((p % 10) * 3));

	hw_fsel_put(p / 10, v | (1u << ((p % 10) * 3)));
}

static void pins_init(void)
{
	int i;

	hw_set(WE_BIT | OE_BIT);
	hw_clr(addr_gpio_mask);
	dq_direction(0);
	for (i = 0; i < 6; i++)
		pin_to_output(addr_lo_pin[i]);
	pin_to_output(GPIO_A22);
	pin_to_output(GPIO_WE_N);
	pin_to_output(GPIO_OE_N);
	hw_ready = 1;
}

/* ------------------------------------------------------------------ */
/* Real hardware backend (BCM2835 /dev/gpiomem + Linux i2c-dev)        */
/* ------------------------------------------------------------------ */

#ifndef GB_WRITE_TEST_BACKEND

static volatile uint32_t *gpio_regs;
static int i2c_fd = -1;

static void hw_set(uint32_t mask)  { gpio_regs[GPIO_SET0 / 4] = mask; }
static void hw_clr(uint32_t mask)  { gpio_regs[GPIO_CLR0 / 4] = mask; }
static uint32_t hw_lev(void)       { return gpio_regs[GPIO_LEVEL0 / 4]; }
static uint32_t hw_fsel_get(int r) { return gpio_regs[r]; }
static void hw_fsel_put(int r, uint32_t v) { gpio_regs[r] = v; }

static int hw_mcp_write(uint8_t reg, uint8_t val)
{
	uint8_t buf[2] = { reg, val };
	ssize_t n;

	do {
		n = write(i2c_fd, buf, sizeof(buf));
	} while (n < 0 && errno == EINTR);
	if (n != (ssize_t)sizeof(buf)) {
		if (n >= 0)
			errno = EIO;
		fprintf(stderr, "MCP23017 register 0x%02X write failed: %s\n", reg, strerror(errno));
		return -1;
	}
	return 0;
}

static int hw_open(void)
{
	int mem_fd;
	void *mem;

	mem_fd = open(GPIOMEM_PATH, O_RDWR | O_SYNC);
	if (mem_fd < 0) {
		fprintf(stderr, "Failed to open %s: %s\nTry running with sudo\n", GPIOMEM_PATH, strerror(errno));
		return -1;
	}
	mem = mmap(NULL, GPIO_PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, 0);
	close(mem_fd);
	if (mem == MAP_FAILED) {
		fprintf(stderr, "mmap failed: %s\n", strerror(errno));
		return -1;
	}
	gpio_regs = (volatile uint32_t *)mem;

	pins_init();

	i2c_fd = open(I2C_BUS_PATH, O_RDWR);
	if (i2c_fd < 0) {
		fprintf(stderr, "Failed to open %s: %s\n"
			"Make sure i2c is enabled: sudo raspi-config -> Interface Options -> I2C\n",
			I2C_BUS_PATH, strerror(errno));
		return -1;
	}
	if (ioctl(i2c_fd, I2C_SLAVE, MCP23017_ADDR) < 0) {
		fprintf(stderr, "I2C_SLAVE ioctl failed for addr 0x%02X: %s\n"
			"Is the MCP23017 present? Try: sudo i2cdetect -y 1\n",
			MCP23017_ADDR, strerror(errno));
		return -1;
	}
	return 0;
}

static void hw_close(void)
{
	if (i2c_fd >= 0)
		close(i2c_fd);
	i2c_fd = -1;
	if (gpio_regs)
		munmap((void *)gpio_regs, GPIO_PAGE_SIZE);
	gpio_regs = NULL;
	hw_ready = 0;
}

#endif /* GB_WRITE_TEST_BACKEND */
