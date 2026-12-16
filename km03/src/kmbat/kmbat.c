/*
 * kmbat : lit la jauge de batterie CW2015 de km03 (I2C bus 1, adresse 0x62, sans pilote noyau)
 * et écrit une ligne JSON : {"volt":<mV>,"pct":<%>,"reste":<min>,"mode":<registre MODE>}.
 * Lecture seule : aucun registre n'est écrit.
 *   VCELL 0x02-0x03 (14 bits, 305 µV par pas), SOC 0x04 (%) + 0x05 (1/256 %),
 *   RRT_ALERT 0x06-0x07 (13 bits, minutes restantes estimées), MODE 0x0A.
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

static int lire(int fd, unsigned char reg, unsigned char *buf, int n)
{
	struct i2c_msg m[2] = {
		{ .addr = 0x62, .flags = 0, .len = 1, .buf = &reg },
		{ .addr = 0x62, .flags = I2C_M_RD, .len = n, .buf = buf },
	};
	struct i2c_rdwr_ioctl_data d = { .msgs = m, .nmsgs = 2 };
	return ioctl(fd, I2C_RDWR, &d) == 2 ? 0 : -1;
}

int main(int argc, char **argv)
{
	const char *bus = argc > 1 ? argv[1] : "/dev/i2c-1";
	unsigned char r[12];
	int fd = open(bus, O_RDWR);
	if (fd < 0 || lire(fd, 0x00, r, sizeof r) < 0) {
		perror("kmbat");
		return 1;
	}
	int vcell = ((r[2] << 8) | r[3]) & 0x3fff;
	int mv = (int)(vcell * 305L / 1000);
	int soc = r[4] * 100 + r[5] * 100 / 256;       /* centièmes de % */
	int reste = ((r[6] << 8) | r[7]) & 0x1fff;
	printf("{\"volt\":%d,\"pct\":%d.%02d,\"reste\":%d,\"mode\":%d,\"version\":%d}\n",
	       mv, soc / 100, soc % 100, reste, r[10], r[0]);
	close(fd);
	return 0;
}
