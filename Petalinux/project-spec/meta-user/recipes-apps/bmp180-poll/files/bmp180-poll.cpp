/******************************************************************************
 * bmp180_linux.c
 *
 * Linux userspace port of BMP_Read.cpp (Xilinx XIic baremetal example).
 * Talks to a Bosch BMP180 through the kernel i2c-dev interface, so it works
 * with the xiic-i2c driver (or any other I2C adapter) without touching
 * registers or interrupts.
 *
 * Build:   gcc -O2 -Wall -o bmp180 bmp180_linux.c -lm
 * Needs:   CONFIG_I2C_CHARDEV (/dev/i2c-N must exist)
 *
 * Usage:   bmp180 [-b bus] [-a addr] [-o oss] [-p sea_level_pa]
 *                 [-i period_ms] [-n count] [-h]
 *
 * Example: bmp180 -b 3            (your xiic-i2c a0000000.i2c adapter)
 *          bmp180 -b 3 -n 1       (single measurement)
 *
 * Same algorithm as the baremetal code: datasheet integer compensation,
 * temp first (for B5), then pressure, then barometric altitude.
 ******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <math.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

/* BMP180 registers */
#define BMP180_ADDRESS        0x77
#define BMP180_REG_CALIB      0xAA
#define BMP180_CALIB_BYTES    22
#define BMP180_REG_CHIP_ID    0xD0
#define BMP180_REG_SOFT_RST   0xE0
#define BMP180_REG_CTRL_MEAS  0xF4
#define BMP180_REG_OUT_MSB    0xF6

#define BMP180_CHIP_ID_VALUE  0x55
#define BMP180_SOFT_RST_VALUE 0xB6
#define BMP180_CMD_TEMP       0x2E
#define BMP180_CMD_PRESSURE   0x34   /* | (OSS << 6) */

#define TEMP_WAIT_US          5000   /* max 4.5 ms */

typedef struct {
	int16_t  AC1, AC2, AC3;
	uint16_t AC4, AC5, AC6;
	int16_t  B1, B2;
	int16_t  MB, MC, MD;
} Bmp180Calib;

typedef struct {
	int  fd;
	int  oss;
	uint8_t addr;
} Bmp180;

/* Max pressure conversion time per OSS 0..3: 4.5/7.5/13.5/25.5 ms, rounded up */
static const unsigned press_wait_us[4] = { 5000, 8000, 14000, 26000 };

/* ------------------------------------------------------------------------- */
/* Low-level register access                                                 */
/* ------------------------------------------------------------------------- */

/* Write one byte to a register: START, addr+W, reg, value, STOP. */
static int bmp_write_reg(const Bmp180 *d, uint8_t reg, uint8_t val)
{
	uint8_t buf[2] = { reg, val };
	struct i2c_msg msg = { .addr = d->addr, .flags = 0,
			       .len = 2, .buf = buf };
	struct i2c_rdwr_ioctl_data xfer = { .msgs = &msg, .nmsgs = 1 };

	if (ioctl(d->fd, I2C_RDWR, &xfer) < 0) {
		perror("write reg");
		return -1;
	}
	return 0;
}

/* Read len bytes starting at reg:
 * START, addr+W, reg, REPEATED START, addr+R, data..., NACK, STOP.
 * (The baremetal code does STOP + START; the BMP180 accepts both.)
 * Both messages go in a single ioctl so nothing can interleave. */
static int bmp_read_reg(const Bmp180 *d, uint8_t reg, uint8_t *out, uint16_t len)
{
	struct i2c_msg msgs[2] = {
		{ .addr = d->addr, .flags = 0,        .len = 1,   .buf = &reg },
		{ .addr = d->addr, .flags = I2C_M_RD, .len = len, .buf = out  },
	};
	struct i2c_rdwr_ioctl_data xfer = { .msgs = msgs, .nmsgs = 2 };

	if (ioctl(d->fd, I2C_RDWR, &xfer) < 0) {
		perror("read reg");
		return -1;
	}
	return 0;
}

/* ------------------------------------------------------------------------- */
/* Sensor operations                                                         */
/* ------------------------------------------------------------------------- */

static int bmp_read_calibration(const Bmp180 *d, Bmp180Calib *c)
{
	uint8_t  b[BMP180_CALIB_BYTES];
	uint16_t w[11];
	int i;

	if (bmp_read_reg(d, BMP180_REG_CALIB, b, sizeof(b)))
		return -1;

	for (i = 0; i < 11; i++) {
		w[i] = ((uint16_t)b[2 * i] << 8) | b[2 * i + 1];
		if (w[i] == 0x0000 || w[i] == 0xFFFF) {
			fprintf(stderr, "calibration word %d invalid (0x%04x)\n",
				i, w[i]);
			return -1;
		}
	}

	c->AC1 = (int16_t)w[0];  c->AC2 = (int16_t)w[1];  c->AC3 = (int16_t)w[2];
	c->AC4 = w[3];           c->AC5 = w[4];           c->AC6 = w[5];
	c->B1  = (int16_t)w[6];  c->B2  = (int16_t)w[7];
	c->MB  = (int16_t)w[8];  c->MC  = (int16_t)w[9];  c->MD = (int16_t)w[10];
	return 0;
}

static int bmp_read_raw_temp(const Bmp180 *d, int32_t *ut)
{
	uint8_t b[2];

	if (bmp_write_reg(d, BMP180_REG_CTRL_MEAS, BMP180_CMD_TEMP))
		return -1;
	usleep(TEMP_WAIT_US);
	if (bmp_read_reg(d, BMP180_REG_OUT_MSB, b, 2))
		return -1;

	*ut = ((int32_t)b[0] << 8) | b[1];
	return 0;
}

static int bmp_read_raw_pressure(const Bmp180 *d, int32_t *up)
{
	uint8_t b[3];

	if (bmp_write_reg(d, BMP180_REG_CTRL_MEAS,
			  BMP180_CMD_PRESSURE | (d->oss << 6)))
		return -1;
	usleep(press_wait_us[d->oss]);
	if (bmp_read_reg(d, BMP180_REG_OUT_MSB, b, 3))
		return -1;

	*up = (((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2])
	      >> (8 - d->oss);
	return 0;
}

/* Datasheet integer algorithm. Returns 0.1 degC, hands back B5. */
static int32_t bmp_calc_temp(const Bmp180Calib *c, int32_t ut, int32_t *b5)
{
	int32_t x1 = (int32_t)((((int64_t)(ut - c->AC6)) * c->AC5) >> 15);
	int32_t x2 = ((int32_t)c->MC * 2048) / (x1 + c->MD);

	*b5 = x1 + x2;
	return (*b5 + 8) >> 4;
}

/* Datasheet integer algorithm. Returns Pa. */
static int32_t bmp_calc_pressure(const Bmp180Calib *c, int32_t up, int32_t b5,
				 int oss)
{
	int32_t  b3, b6, x1, x2, x3, p;
	uint32_t b4, b7;

	b6 = b5 - 4000;
	x1 = ((int32_t)c->B2 * ((b6 * b6) >> 12)) >> 11;
	x2 = ((int32_t)c->AC2 * b6) >> 11;
	x3 = x1 + x2;
	b3 = ((((int32_t)c->AC1 * 4 + x3) << oss) + 2) >> 2;

	x1 = ((int32_t)c->AC3 * b6) >> 13;
	x2 = ((int32_t)c->B1 * ((b6 * b6) >> 12)) >> 16;
	x3 = ((x1 + x2) + 2) >> 2;
	b4 = ((uint32_t)c->AC4 * (uint32_t)(x3 + 32768)) >> 15;

	b7 = ((uint32_t)up - (uint32_t)b3) * (uint32_t)(50000 >> oss);
	if (b7 < 0x80000000U)
		p = (int32_t)((b7 * 2) / b4);
	else
		p = (int32_t)((b7 / b4) * 2);

	x1 = (p >> 8) * (p >> 8);
	x1 = (x1 * 3038) >> 16;
	x2 = (-7357 * p) >> 16;
	return p + ((x1 + x2 + 3791) >> 4);
}

/* Barometric altitude in metres: 44330 * (1 - (p/p0)^(1/5.255)) */
static double bmp_calc_altitude(int32_t pressure_pa, double sea_level_pa)
{
	return 44330.0 * (1.0 - pow((double)pressure_pa / sea_level_pa,
				    1.0 / 5.255));
}

/* ------------------------------------------------------------------------- */

static void usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [-b bus] [-a addr] [-o oss] [-p sea_level_pa]\n"
		"          [-i period_ms] [-n count] [-h]\n"
		"  -b  I2C bus number          (default 3 -> /dev/i2c-3)\n"
		"  -a  7-bit slave address     (default 0x77)\n"
		"  -o  oversampling 0..3       (default 3)\n"
		"  -p  sea-level pressure, Pa  (default 101325)\n"
		"  -i  loop period in ms       (default 250)\n"
		"  -n  number of samples, 0 = forever (default 0)\n",
		prog);
}

int main(int argc, char **argv)
{
	int bus = 3, oss = 3, opt;
	long period_ms = 250, count = 0, n = 0;
	double sea_level = 101325.0;
	uint8_t addr = BMP180_ADDRESS;
	char path[32];
	unsigned long funcs;
	uint8_t id;
	Bmp180 dev;
	Bmp180Calib cal;

	while ((opt = getopt(argc, argv, "b:a:o:p:i:n:h")) != -1) {
		switch (opt) {
		case 'b': bus = atoi(optarg); break;
		case 'a': addr = (uint8_t)strtoul(optarg, NULL, 0); break;
		case 'o': oss = atoi(optarg); break;
		case 'p': sea_level = atof(optarg); break;
		case 'i': period_ms = atol(optarg); break;
		case 'n': count = atol(optarg); break;
		default:  usage(argv[0]); return opt == 'h' ? 0 : 1;
		}
	}
	if (oss < 0 || oss > 3 || sea_level <= 0.0) {
		usage(argv[0]);
		return 1;
	}

	snprintf(path, sizeof(path), "/dev/i2c-%d", bus);
	dev.fd = open(path, O_RDWR);
	if (dev.fd < 0) {
		fprintf(stderr, "open %s: %s\n", path, strerror(errno));
		return 1;
	}
	dev.oss  = oss;
	dev.addr = addr;

	if (ioctl(dev.fd, I2C_FUNCS, &funcs) < 0 || !(funcs & I2C_FUNC_I2C)) {
		fprintf(stderr, "%s does not support plain I2C transfers\n", path);
		return 1;
	}

	/* Chip ID: same check as `i2cget -y 3 0x77 0xd0` -> 0x55 */
	if (bmp_read_reg(&dev, BMP180_REG_CHIP_ID, &id, 1)) {
		fprintf(stderr, "BMP180: I2C transfer failed (no ACK?)\n");
		return 1;
	}
	printf("BMP180 chip ID = 0x%02x (expected 0x%02x)\n",
	       id, BMP180_CHIP_ID_VALUE);
	if (id != BMP180_CHIP_ID_VALUE)
		return 1;

	if (bmp_read_calibration(&dev, &cal)) {
		fprintf(stderr, "BMP180: calibration read failed\n");
		return 1;
	}
	printf("AC1=%d AC2=%d AC3=%d AC4=%u AC5=%u AC6=%u\n",
	       cal.AC1, cal.AC2, cal.AC3, cal.AC4, cal.AC5, cal.AC6);
	printf("B1=%d B2=%d MB=%d MC=%d MD=%d\n",
	       cal.B1, cal.B2, cal.MB, cal.MC, cal.MD);
	printf("Starting measurement loop (%ld ms period, OSS=%d)\n",
	       period_ms, oss);

	for (;;) {
		struct timespec t0, t1;
		int32_t ut, up, b5, t, p;
		long elapsed_us, sleep_us;

		clock_gettime(CLOCK_MONOTONIC, &t0);

		/* Temperature first: B5 is needed by the pressure maths. */
		if (bmp_read_raw_temp(&dev, &ut)) {
			fprintf(stderr, "BMP180: temperature read failed\n");
			return 1;
		}
		t = bmp_calc_temp(&cal, ut, &b5);            /* 0.1 degC */

		if (bmp_read_raw_pressure(&dev, &up)) {
			fprintf(stderr, "BMP180: pressure read failed\n");
			return 1;
		}
		p = bmp_calc_pressure(&cal, up, b5, oss);    /* Pa */

		printf("UT=%d UP=%d | T=%.1f C  P=%.2f hPa  Alt=%.1f m\n",
		       ut, up, t / 10.0, p / 100.0,
		       bmp_calc_altitude(p, sea_level));
		fflush(stdout);

		if (count && ++n >= count)
			break;

		/* Sleep whatever is left of the period (measured, not guessed). */
		clock_gettime(CLOCK_MONOTONIC, &t1);
		elapsed_us = (t1.tv_sec - t0.tv_sec) * 1000000L +
			     (t1.tv_nsec - t0.tv_nsec) / 1000L;
		sleep_us = period_ms * 1000L - elapsed_us;
		if (sleep_us > 0)
			usleep(sleep_us);
	}

	close(dev.fd);
	return 0;
}