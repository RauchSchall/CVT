/*
 * gb_test - walk the MCP23017 outputs of the GB flash hat one at a time so
 *           every expander-driven address line can be measured.
 *
 * Build:  gcc -O2 -Wall -Wextra -o gb_test gb_test.c
 * Usage:  sudo ./gb_test [--hold-ms N]      (see --help)
 *
 * The MCP23017 drives the upper address lines of the S29GL128N
 * (gb_flash.kicad_sch):
 *   GPA0-GPA7 -> A6-A13    (MCP23017 DIP pins 21-28)
 *   GPB0-GPB7 -> A14-A21   (MCP23017 DIP pins 1-8)
 * A0-A5 and A22, DQ, /WE and /OE are Pi GPIOs and are not touched here.
 *
 * All 16 latches are cleared first.  Then, for each pin in order, that one
 * pin is raised, the program prints which MCP23017 pin and which flash
 * address line it is, and waits for the space bar.  Space lowers the pin
 * again and raises the next one, so exactly one output is high at any time.
 * 'q' (or Ctrl-C) stops early.  On every exit path the outputs are driven
 * low and then switched to inputs, so nothing is left driving the bus.
 *
 * Every write is read back from the OLAT register, which catches a missing
 * or misbehaving expander right away instead of silently stepping through
 * pins that never change.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

/* MCP23017 on I2C, same wiring and register set as gb_write.c / gb_dump.c. */
#define I2C_BUS_PATH   "/dev/i2c-1"
#define MCP23017_ADDR  0x20

#define REG_IODIRA     0x00
#define REG_IODIRB     0x01
#define REG_OLATA      0x14
#define REG_OLATB      0x15

#define NUM_PINS       16

struct mcp_pin {
	const char *port;   /* expander port name, GPA / GPB           */
	int bit;            /* bit within that port                    */
	int chip_pin;       /* physical MCP23017 DIP pin               */
	int flash_a;        /* flash address line driven by this output */
};

/* Order: A6..A13 (GPA0..7), then A14..A21 (GPB0..7). */
static const struct mcp_pin pin_tab[NUM_PINS] = {
	{ "GPA", 0, 21,  6 }, { "GPA", 1, 22,  7 },
	{ "GPA", 2, 23,  8 }, { "GPA", 3, 24,  9 },
	{ "GPA", 4, 25, 10 }, { "GPA", 5, 26, 11 },
	{ "GPA", 6, 27, 12 }, { "GPA", 7, 28, 13 },
	{ "GPB", 0,  1, 14 }, { "GPB", 1,  2, 15 },
	{ "GPB", 2,  3, 16 }, { "GPB", 3,  4, 17 },
	{ "GPB", 4,  5, 18 }, { "GPB", 5,  6, 19 },
	{ "GPB", 6,  7, 20 }, { "GPB", 7,  8, 21 },
};

static int i2c_fd = -1;
static uint8_t latch[2];                  /* last value written to OLATA/OLATB */
static int mcp_ready;

static struct termios saved_tio;
static int tty_raw;

static unsigned hold_ms;                  /* 0 = wait for the space bar */
static volatile sig_atomic_t g_abort;

/* ------------------------------------------------------------------ */
/* Utilities                                                          */
/* ------------------------------------------------------------------ */

static void sleep_ms(unsigned ms)
{
	struct timespec req;

	req.tv_sec = ms / 1000u;
	req.tv_nsec = (long)(ms % 1000u) * 1000000L;
	while (nanosleep(&req, &req) < 0 && errno == EINTR && !g_abort)
		;
}

static void on_signal(int sig)
{
	(void)sig;
	g_abort = 1;
}

static void tty_set_raw(void)
{
	struct termios t;

	if (!isatty(STDIN_FILENO))
		return;
	if (tcgetattr(STDIN_FILENO, &saved_tio) < 0)
		return;
	t = saved_tio;
	t.c_lflag &= ~(ICANON | ECHO);
	t.c_cc[VMIN] = 1;
	t.c_cc[VTIME] = 0;
	if (tcsetattr(STDIN_FILENO, TCSANOW, &t) == 0)
		tty_raw = 1;
}

static void tty_restore(void)
{
	if (tty_raw)
		tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
	tty_raw = 0;
}

/* ------------------------------------------------------------------ */
/* MCP23017                                                           */
/* ------------------------------------------------------------------ */

static int mcp_write_reg(uint8_t reg, uint8_t val)
{
	uint8_t buf[2] = { reg, val };
	ssize_t n;

	do {
		n = write(i2c_fd, buf, sizeof(buf));
	} while (n < 0 && errno == EINTR);
	if (n != (ssize_t)sizeof(buf)) {
		if (n >= 0)
			errno = EIO;
		fprintf(stderr, "MCP23017 register 0x%02X write failed: %s\n",
			reg, strerror(errno));
		return -1;
	}
	return 0;
}

static int mcp_read_reg(uint8_t reg, uint8_t *val)
{
	uint8_t b;
	ssize_t n;

	do {
		n = write(i2c_fd, &reg, 1);
	} while (n < 0 && errno == EINTR);
	if (n != 1) {
		if (n >= 0)
			errno = EIO;
		return -1;
	}
	do {
		n = read(i2c_fd, &b, 1);
	} while (n < 0 && errno == EINTR);
	if (n != 1)
		return -1;
	*val = b;
	return 0;
}

/*
 * Safe init order: clear the latches, then enable the outputs, exactly as
 * gb_write.c does, so the address lines cannot glitch while switching from
 * inputs to outputs.
 */
static int mcp_init(void)
{
	if (mcp_write_reg(REG_OLATB, 0x00) < 0 ||
	    mcp_write_reg(REG_OLATA, 0x00) < 0 ||
	    mcp_write_reg(REG_IODIRB, 0x00) < 0 ||
	    mcp_write_reg(REG_IODIRA, 0x00) < 0)
		return -1;
	latch[0] = 0;
	latch[1] = 0;
	mcp_ready = 1;
	return 0;
}

/* Write one port's latch and verify it reads back. */
static int mcp_set_latch(int port, uint8_t val)
{
	uint8_t reg = port ? REG_OLATB : REG_OLATA;
	uint8_t got;

	if (latch[port] == val)
		return 0;
	if (mcp_write_reg(reg, val) < 0)
		return -1;
	if (mcp_read_reg(reg, &got) < 0) {
		fprintf(stderr, "MCP23017 register 0x%02X read-back failed: %s\n",
			reg, strerror(errno));
		return -1;
	}
	if (got != val) {
		fprintf(stderr, "MCP23017 0x%02X read back 0x%02X, wrote 0x%02X\n",
			reg, got, val);
		return -1;
	}
	latch[port] = val;
	return 0;
}

static void mcp_all_low(void)
{
	if (!mcp_ready)
		return;
	(void)mcp_set_latch(0, 0x00);
	(void)mcp_set_latch(1, 0x00);
}

/* Drive everything low, then release the pins (high-Z). */
static void mcp_release(void)
{
	if (!mcp_ready)
		return;
	mcp_all_low();
	(void)mcp_write_reg(REG_IODIRB, 0xFF);
	(void)mcp_write_reg(REG_IODIRA, 0xFF);
	mcp_ready = 0;
}

static void cleanup(void)
{
	tty_restore();
	mcp_release();
	if (i2c_fd >= 0)
		close(i2c_fd);
	i2c_fd = -1;
}

static void die(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	cleanup();
	exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Stepping                                                           */
/* ------------------------------------------------------------------ */

/*
 * Wait for one step.  Returns 1 for "next", 0 for "stop".
 * In a terminal the keys take effect immediately (raw mode); when stdin is
 * a pipe, one space character is one step, so it can be scripted.
 */
static int wait_for_step(void)
{
	unsigned char c;

	for (;;) {
		ssize_t n;

		if (g_abort)
			return 0;
		n = read(STDIN_FILENO, &c, 1);
		if (n == 0)
			return 0;               /* EOF */
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return 0;
		}
		if (c == ' ')
			return 1;
		if (c == 'q' || c == 'Q' || c == 0x1B)
			return 0;
	}
}

static void raise_pin(int n)
{
	const struct mcp_pin *p = &pin_tab[n];
	int port = n / 8;
	uint8_t val = (uint8_t)(1u << p->bit);

	if (mcp_set_latch(port, val) < 0)
		die("Failed to raise %s%d (flash A%d)", p->port, p->bit, p->flash_a);
}

static void lower_pin(int n)
{
	const struct mcp_pin *p = &pin_tab[n];
	int port = n / 8;

	if (mcp_set_latch(port, 0x00) < 0)
		die("Failed to lower %s%d (flash A%d)", p->port, p->bit, p->flash_a);
}

static void usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [options]\n"
		"  Raises one MCP23017 output at a time and waits for the space bar\n"
		"  before moving on, so each flash address line A6-A21 can be measured.\n\n"
		"  --hold-ms N   advance automatically after N milliseconds instead of\n"
		"                waiting for a key (useful for a scope or logic analyzer)\n"
		"  -h, --help    show this help\n\n"
		"  Keys: space = next pin, q or Esc = stop.\n",
		prog);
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
	struct sigaction sa;
	unsigned long v;
	int i;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
			usage(argv[0]);
			return 0;
		} else if (!strcmp(a, "--hold-ms") && i + 1 < argc) {
			if (parse_ul(argv[++i], 600000, &v) < 0) {
				fprintf(stderr, "Invalid --hold-ms value '%s' (0..600000)\n",
					argv[i]);
				return 2;
			}
			hold_ms = (unsigned)v;
		} else if (a[0] == '-' && a[1] != '\0') {
			fprintf(stderr, "Unknown option '%s'\n", a);
			usage(argv[0]);
			return 2;
		} else {
			fprintf(stderr, "Unexpected argument '%s'\n", a);
			usage(argv[0]);
			return 2;
		}
	}

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);

	i2c_fd = open(I2C_BUS_PATH, O_RDWR);
	if (i2c_fd < 0) {
		fprintf(stderr, "Failed to open %s: %s\n"
			"Make sure i2c is enabled: sudo raspi-config -> Interface Options -> I2C\n",
			I2C_BUS_PATH, strerror(errno));
		return 1;
	}
	if (ioctl(i2c_fd, I2C_SLAVE, MCP23017_ADDR) < 0) {
		fprintf(stderr, "I2C_SLAVE ioctl failed for addr 0x%02X: %s\n"
			"Is the MCP23017 present? Try: sudo i2cdetect -y 1\n",
			MCP23017_ADDR, strerror(errno));
		cleanup();
		return 1;
	}
	if (mcp_init() < 0) {
		cleanup();
		return 1;
	}

	tty_set_raw();

	printf("gb_test - MCP23017 output walker\n");
	printf("All outputs low. One pin is raised at a time:\n");
	printf("  GPA0-GPA7 = flash A6-A13   (MCP23017 pins 21-28)\n");
	printf("  GPB0-GPB7 = flash A14-A21  (MCP23017 pins 1-8)\n");
	if (hold_ms)
		printf("Auto-advance: %u ms per pin\n", hold_ms);
	else
		printf("Press space for the next pin, q or Esc to stop.\n");
	printf("\n");

	for (i = 0; i < NUM_PINS && !g_abort; i++) {
		const struct mcp_pin *p = &pin_tab[i];

		raise_pin(i);
		printf("[%2d/%d] %s%d (MCP23017 pin %2d, flash A%d) HIGH - measure",
		       i + 1, NUM_PINS, p->port, p->bit, p->chip_pin, p->flash_a);
		if (hold_ms) {
			printf(" for %u ms\n", hold_ms);
			fflush(stdout);
			sleep_ms(hold_ms);
		} else {
			printf("\n        press space for the next pin (q quits): ");
			fflush(stdout);
			if (!wait_for_step()) {
				printf("\n");
				break;
			}
			printf("\n");
		}
		lower_pin(i);
	}

	if (g_abort)
		printf("\nInterrupted.\n");
	else if (i >= NUM_PINS)
		printf("\nAll %d MCP23017 outputs tested.\n", NUM_PINS);
	else
		printf("\nStopped.\n");
	printf("Outputs low; pins released (inputs).\n");

	cleanup();
	return g_abort ? 1 : 0;
}
