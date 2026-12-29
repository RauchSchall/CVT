#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

#define GPIO_BASE_OFFSET  0
#define GPIO_PAGE_SIZE    0x1000
#define GPIOMEM_PATH      "/dev/gpiomem"

#define GPIO_FSEL0  0x00
#define GPIO_FSEL1  0x04
#define GPIO_FSEL2  0x08
#define GPIO_FSEL3  0x0C
#define GPIO_SET0   0x1C
#define GPIO_CLR0   0x28
#define GPIO_LEVEL0 0x34
#define GPIO_GPPUD  0x3C
#define GPIO_GPPUDCLK0 0x78

/* BCM GPIO assignments from KiCad schematic (RPi_GPIO symbol) */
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

/* MCP23017 I2C */
#define I2C_BUS_PATH  "/dev/i2c-1"
#define MCP23017_ADDR 0x20

/* MCP23017 registers */
#define REG_IODIRB  0x01
#define REG_IODIRA  0x00
#define REG_GPIOA   0x12
#define REG_GPIOB   0x13
#define REG_OLATA   0x14
#define REG_OLATB   0x15
#define REG_INTCAPB 0x22
#define REG_INTCAPA 0x21
#define REG_GPPUA   0x0C
#define REG_GPPUB   0x0D
#define REG_PUWB    0x0E
#define REG_PUWA    0x0F
#define REG_IPOLB   0x04
#define REG_IPOLA   0x05

/* Flash: S29GL128N10TFI010 = 128Mbit = 16MByte, 16-bit wide */
#define FLASH_SIZE_BYTES   (16 * 1024 * 1024)
#define FLASH_SIZE_WORDS   (FLASH_SIZE_BYTES / 2)

/*
 * Read timing for the S29GL128N10 (100 ns speed grade, VIO = VCC = 3 V),
 * datasheet section 15.1 "Read-Only Operations":
 *   tRC  >= 100 ns   read cycle time
 *   tACC <= 100 ns   address to output delay
 *   tOE  <=  25 ns   /OE low to output delay
 *   tDF  <=  20 ns   /OE high to output high-Z
 *   tOH  >=   0 ns   output hold from address / /OE change
 * /CE is hard-wired low on the hat, so after the last address line has
 * settled the data is valid within tACC, and within tOE after /OE falls.
 * The Pi DQ pins are inputs the whole time, so there is no bus contention to
 * wait out either.
 *
 * Nothing else needs waiting for.  The I2C write() to the MCP23017 is
 * synchronous: it returns after the whole transfer (including STOP) is done,
 * which is after the expander has latched the new address.  The previous
 * version slept 270 us (a full I2C register write at 100 kHz) after every
 * control edge and every I2C write, about 2000 times longer than the flash
 * needs, and rewrote both expander ports for every single word.
 *
 * ACCESS_NS_DEFAULT is the delay between the last address write and sampling
 * DQ: 3x the datasheet maximum, which costs well under a second for a full
 * dump because the run time is dominated by the I2C address updates.  It can
 * be changed with --access-ns N (not below tACC).
 *
 * Verified on the actual GB flash hat: a full 16 MB dump at the default
 * --access-ns 300 matches the written image byte-for-byte.
 */
#define FLASH_TACC_NS       100
#define FLASH_TOE_NS        25
#define ACCESS_NS_DEFAULT   300

static volatile uint32_t *gpio_regs;
static int i2c_fd;

static unsigned access_ns = ACCESS_NS_DEFAULT;
static uint64_t addr_stable_ns;                 /* when the last address line was written */
static int mcp_cache_a = -1, mcp_cache_b = -1;  /* last values written to OLATA / OLATB */

static uint64_t now_us(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static uint64_t now_ns(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/* Busy-wait until at least 'ns' nanoseconds have passed since 't0'. */
static void wait_since(uint64_t t0, unsigned ns)
{
	while (now_ns() - t0 < ns)
		;
}

static void gpio_set_func(int pin, uint32_t func)
{
	volatile uint32_t *fsel;
	int offset;

	if (pin < 0 || pin > 27) {
		fprintf(stderr, "Invalid BCM GPIO pin %d\n", pin);
		exit(EXIT_FAILURE);
	}
	if (pin < 10) {
		fsel = &gpio_regs[GPIO_FSEL0 / 4];
		offset = pin * 3;
	} else if (pin < 20) {
		fsel = &gpio_regs[GPIO_FSEL1 / 4];
		offset = (pin - 10) * 3;
	} else if (pin < 30) {
		fsel = &gpio_regs[GPIO_FSEL2 / 4];
		offset = (pin - 20) * 3;
	} else {
		fsel = &gpio_regs[GPIO_FSEL3 / 4];
		offset = (pin - 28) * 3;
	}

	uint32_t val = *fsel;
	val &= ~(7 << offset);
	val |= (func & 7) << offset;
	*fsel = val;
}

static void gpio_set_output(int pin)
{
	gpio_set_func(pin, 1);
}

static void gpio_set_input(int pin)
{
	gpio_set_func(pin, 0);
}

static void gpio_write(int pin, int val)
{
	uint32_t mask = 1u << pin;
	/* SET/CLR registers are write-one-to-set/clear; never pulse the opposite level. */
	if (val)
		gpio_regs[GPIO_SET0 / 4] = mask;
	else
		gpio_regs[GPIO_CLR0 / 4] = mask;
}

/* Flash control signals (/OE, /WE); see the timing note above. */
static void gpio_write_control(int pin, int val)
{
	gpio_write(pin, val);
}

static int mcp23017_write_reg(uint8_t reg, uint8_t value)
{
	uint8_t buf[2] = { reg, value };
	ssize_t n;
	do {
		n = write(i2c_fd, buf, sizeof(buf));
	} while (n < 0 && errno == EINTR);
	if (n != (ssize_t)sizeof(buf)) {
		if (n >= 0) errno = EIO;
		fprintf(stderr, "MCP23017 register 0x%02X write failed: %s\n", reg, strerror(errno));
		return -1;
	}
	return 0;
}

static int mcp23017_init(void)
{

	/* Set output latches before enabling outputs, avoiding address-line glitches. */
	if (mcp23017_write_reg(REG_OLATB, 0x00) < 0 ||
	    mcp23017_write_reg(REG_OLATA, 0x00) < 0 ||
	    mcp23017_write_reg(REG_IODIRB, 0x00) < 0 ||
	    mcp23017_write_reg(REG_IODIRA, 0x00) < 0 ||
	    mcp23017_write_reg(REG_PUWB, 0x00) < 0 ||
	    mcp23017_write_reg(REG_PUWA, 0x00) < 0) return -1;
	return 0;
}

static int mcp23017_set_addr(uint32_t addr)
{
	/* KiCad maps GPA to A6-A13 and GPB to A14-A21.  A0-A5 and A22 are Pi GPIOs,
	 * so during a sequential dump GPA changes only every 64 words and GPB every
	 * 16384 words: write a port only when its value actually changes.
	 */
	int a_val = (int)((addr >> 6) & 0xFF);
	int b_val = (int)((addr >> 14) & 0xFF);
	if (a_val != mcp_cache_a) {
		if (mcp23017_write_reg(REG_OLATA, (uint8_t)a_val) < 0) return -1;
		mcp_cache_a = a_val;
	}
	if (b_val != mcp_cache_b) {
		if (mcp23017_write_reg(REG_OLATB, (uint8_t)b_val) < 0) return -1;
		mcp_cache_b = b_val;
	}
	return 0;
}

static void set_address(uint32_t addr)
{
	static const int a_pins[6] = {
		GPIO_A0, GPIO_A1, GPIO_A2, GPIO_A3, GPIO_A4, GPIO_A5
	};
	uint32_t set = 0, clr = 0;
	int i;

	/* One SET and one CLR write cover all seven GPIO address lines. */
	for (i = 0; i < 6; i++) {
		if ((addr >> i) & 1)
			set |= 1u << a_pins[i];
		else
			clr |= 1u << a_pins[i];
	}
	if ((addr >> 22) & 1)
		set |= 1u << GPIO_A22;
	else
		clr |= 1u << GPIO_A22;
	if (set)
		gpio_regs[GPIO_SET0 / 4] = set;
	if (clr)
		gpio_regs[GPIO_CLR0 / 4] = clr;
	if (mcp23017_set_addr(addr) < 0) {
		fprintf(stderr, "Cannot set flash address 0x%06X; aborting.\n", addr);
		exit(EXIT_FAILURE);
	}
	addr_stable_ns = now_ns();
}

static uint16_t read_word(uint32_t addr)
{
	static const int dq_pins[16] = {
		GPIO_DQ0, GPIO_DQ1, GPIO_DQ2,  GPIO_DQ3,  GPIO_DQ4,  GPIO_DQ5,  GPIO_DQ6,  GPIO_DQ7,
		GPIO_DQ8, GPIO_DQ9, GPIO_DQ10, GPIO_DQ11, GPIO_DQ12, GPIO_DQ13, GPIO_DQ14, GPIO_DQ15
	};
	uint16_t data = 0;
	uint32_t lev;
	uint64_t t_oe;
	int i;

	/* Keep flash outputs disabled while the address lines are updated
	 * (/OE is high from the previous read, or from init). */
	set_address(addr);
	gpio_write_control(GPIO_OE_N, 0);
	t_oe = now_ns();
	/* Data is valid tOE after /OE low and tACC after the last address change. */
	wait_since(t_oe, 4 * FLASH_TOE_NS);
	wait_since(addr_stable_ns, access_ns);
	lev = gpio_regs[GPIO_LEVEL0 / 4];       /* one read samples all 16 DQ pins */
	gpio_write_control(GPIO_OE_N, 1);

	for (i = 0; i < 16; i++)
		data |= (uint16_t)(((lev >> dq_pins[i]) & 1u) << i);
	return data;
}

/* Previous reset/ID routines were invalid: they pulsed /WE without command data
 * and read addresses 0x90-0x92 without entering ID mode. Do not issue those
 * unsafe operations. Start with the flash power-cycled in read-array mode.
 */

static int init_gpio(void)
{
	int mem_fd;
	void *mem;

	int data_pins[] = {
		GPIO_DQ0, GPIO_DQ1, GPIO_DQ2, GPIO_DQ3,
		GPIO_DQ4, GPIO_DQ5, GPIO_DQ6, GPIO_DQ7,
		GPIO_DQ8, GPIO_DQ9, GPIO_DQ10, GPIO_DQ11,
		GPIO_DQ12, GPIO_DQ13, GPIO_DQ14, GPIO_DQ15
	};
	int addr_pins[] = {
		GPIO_A0, GPIO_A1, GPIO_A2, GPIO_A3, GPIO_A4, GPIO_A5, GPIO_A22
	};
	int i;

	mem_fd = open(GPIOMEM_PATH, O_RDWR | O_SYNC);
	if (mem_fd < 0) {
		fprintf(stderr, "Failed to open %s: %s\n", GPIOMEM_PATH, strerror(errno));
		fprintf(stderr, "Try running with sudo\n");
		return -1;
	}

	mem = mmap(NULL, GPIO_PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, 0);
	if (mem == MAP_FAILED) {
		fprintf(stderr, "mmap failed: %s\n", strerror(errno));
		close(mem_fd);
		return -1;
	}

	gpio_regs = (volatile uint32_t *)((uint8_t *)mem + GPIO_BASE_OFFSET);

	/*
	 * Preload safe output levels before changing pin modes. In particular,
	 * /OE and /WE must be high before becoming outputs so initialization
	 * cannot briefly enable the flash outputs or accidentally start a write.
	 */
	gpio_write_control(GPIO_OE_N, 1);
	gpio_write_control(GPIO_WE_N, 1);
	for (i = 0; i < 7; i++)
		gpio_write(addr_pins[i], 0);

	for (i = 0; i < 16; i++)
		gpio_set_input(data_pins[i]);

	for (i = 0; i < 7; i++)
		gpio_set_output(addr_pins[i]);

	gpio_set_output(GPIO_OE_N);
	gpio_set_output(GPIO_WE_N);

	/* The mapping remains valid after mmap; the file descriptor is not needed. */
	close(mem_fd);
	return 0;
}

static int init_i2c(void)
{
	int ret;

	i2c_fd = open(I2C_BUS_PATH, O_RDWR);
	if (i2c_fd < 0) {
		fprintf(stderr, "Failed to open %s: %s\n", I2C_BUS_PATH, strerror(errno));
		fprintf(stderr, "Make sure i2c is enabled: sudo raspi-config -> Interface Options -> I2C\n");
		return -1;
	}

	ret = ioctl(i2c_fd, I2C_SLAVE, MCP23017_ADDR);
	if (ret < 0) {
		fprintf(stderr, "I2C_SLAVE ioctl failed for addr 0x%02X: %s\n", MCP23017_ADDR, strerror(errno));
		fprintf(stderr, "Is the MCP23017 present? Try: sudo i2cdetect -y 0\n");
		close(i2c_fd);
		return -1;
	}

	if (mcp23017_init() < 0) {
		close(i2c_fd);
		i2c_fd = -1;
		return -1;
	}
	return 0;
}

static int dump_flash(const char *outfile, uint32_t start_word, uint32_t num_words)
{
	FILE *fp;
	uint32_t i;
	uint64_t t0, t1;
	double elapsed;

	fp = fopen(outfile, "wb");
	if (!fp) {
		fprintf(stderr, "Cannot open %s for writing: %s\n", outfile, strerror(errno));
		return -1;
	}

	fprintf(stderr, "Dumping %u words (%.1f MB) starting at word 0x%06X...\n",
		num_words, (double)num_words * 2 / (1024 * 1024), start_word);
	fprintf(stderr, "Read access delay: %u ns after the last address change (flash tACC max %d ns)\n",
		access_ns, FLASH_TACC_NS);

	t0 = now_us();
	uint64_t last_report = t0;

	for (i = 0; i < num_words; i++) {
		uint32_t addr = start_word + i;
		uint16_t w = read_word(addr);
		/* Explicit little-endian output: two bytes per 16-bit flash word. */
		uint8_t bytes[2] = { (uint8_t)(w & 0xFF), (uint8_t)(w >> 8) };
		if (fwrite(bytes, 1, sizeof(bytes), fp) != sizeof(bytes)) {
			if (errno == 0) errno = EIO;
			fprintf(stderr, "\nWrite failed at word 0x%06X: %s\n", addr, strerror(errno));
			fclose(fp);
			return -1;
		}

		/* The clock is not free: look at it every 4096 words only. */
		if ((i & 0xFFF) == 0xFFF && (t1 = now_us()) - last_report > 500000) {
			double pct = (double)(i + 1) / num_words * 100.0;
			double rate = (double)(i + 1) * 2 / (t1 - t0) * 1000000.0 / (1024 * 1024);
			fprintf(stderr, "\r  %6.1f%%  %8.2f MB/s  word 0x%06X", pct, rate, addr);
			fflush(stderr);
			last_report = t1;
		}
	}

	if (fclose(fp) != 0) {
		fprintf(stderr, "Close/flush failed for %s: %s\n", outfile, strerror(errno));
		return -1;
	}
	t1 = now_us();
	elapsed = (t1 - t0) / 1000000.0;
	fprintf(stderr, "\r  100.0%%  done in %.1fs (%.2f MB/s)\n",
		elapsed, elapsed > 0.0 ? ((double)num_words * 2 / (1024.0 * 1024.0)) / elapsed : 0.0);
	fprintf(stderr, "Wrote %s (%llu bytes)\n", outfile, (unsigned long long)num_words * 2);
	return 0;
}

int main(int argc, char *argv[])
{
	const char *outfile = "flash_dump.bin";
	uint32_t start_word = 0;
	uint32_t num_words = FLASH_SIZE_WORDS;
	int ret;

	/* Optional "--access-ns N" anywhere on the command line; strip it before
	 * the positional parsing below. */
	{
		int r, w = 1;

		for (r = 1; r < argc; r++) {
			if (strcmp(argv[r], "--access-ns") == 0) {
				char *endp;
				unsigned long v;

				if (r + 1 >= argc) {
					fprintf(stderr, "--access-ns needs a value (nanoseconds)\n");
					return 2;
				}
				errno = 0;
				v = strtoul(argv[++r], &endp, 0);
				if (errno || endp == argv[r] || *endp != '\0' ||
				    v < FLASH_TACC_NS || v > 1000000UL) {
					fprintf(stderr, "Invalid --access-ns '%s' (minimum %d = the flash's tACC, maximum 1000000).\n",
						argv[r], FLASH_TACC_NS);
					return 2;
				}
				access_ns = (unsigned)v;
			} else {
				argv[w++] = argv[r];
			}
		}
		argc = w;
	}

	if (argc > 1 && strcmp(argv[1], "--id") == 0) {
		fprintf(stderr, "--id disabled: the old implementation did not issue a valid flash ID command.\n");
		fprintf(stderr, "It cannot identify the chip safely; use a datasheet-defined command sequence with a controlled data bus.\n");
		return 2;
	}

	if (argc > 1 && strcmp(argv[1], "-o") == 0 && argc > 2) {
		outfile = argv[2];
		argc -= 2;
		argv += 2;
	}

	if (argc > 1 && argv[1][0] != '-') {
		char *endp;
		unsigned long parsed;
		errno = 0;
		parsed = strtoul(argv[1], &endp, 0);
		if (errno || endp == argv[1] || *endp != '\0' || parsed >= FLASH_SIZE_WORDS) {
			fprintf(stderr, "Invalid start word '%s' (valid: 0..0x%06X).\n", argv[1], FLASH_SIZE_WORDS - 1);
			return 2;
		}
		start_word = (uint32_t)parsed;
		if (argc > 2 && argv[2][0] != '-') {
			errno = 0;
			parsed = strtoul(argv[2], &endp, 0);
			if (errno || endp == argv[2] || *endp != '\0' || parsed == 0 || parsed > FLASH_SIZE_WORDS) {
				fprintf(stderr, "Invalid word count '%s'.\n", argv[2]);
				return 2;
			}
			num_words = (uint32_t)parsed;
			if (num_words > FLASH_SIZE_WORDS - start_word)
				num_words = FLASH_SIZE_WORDS - start_word;
		}
	}

	if (num_words > FLASH_SIZE_WORDS - start_word)
		num_words = FLASH_SIZE_WORDS - start_word;

	printf("gb_dump - S29GL128N10TFI010 flash dumper\n");
	printf("=========================================\n");
	printf("Output:     %s\n", outfile);
	printf("Range:      word 0x%06X - 0x%06X (%u words, %.1f MB)\n\n",
		start_word, start_word + num_words - 1, num_words,
		(double)num_words * 2 / (1024 * 1024));

	ret = init_gpio();
	if (ret) return 1;

	ret = init_i2c();
	if (ret) return 1;

	printf("Preparing flash read...\n");
	fprintf(stderr, "NOTE: flash is assumed to be in read-array mode. Power-cycle the board before dumping; no valid reset/ID command is implemented.\n");

	ret = dump_flash(outfile, start_word, num_words);
	if (ret < 0) {
		close(i2c_fd);
		munmap((void *)((uint8_t *)gpio_regs - GPIO_BASE_OFFSET), GPIO_PAGE_SIZE);
		return 1;
	}

	close(i2c_fd);
	munmap((void *)((uint8_t *)gpio_regs - GPIO_BASE_OFFSET), GPIO_PAGE_SIZE);
	return 0;
}
