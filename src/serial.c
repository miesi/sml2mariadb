#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#ifdef __linux__
#include <sys/timex.h>
#endif
#include "log.h"
#include "serial.h"

static speed_t speed(int baud)
{
	switch (baud) {
	case 2400: return B2400;
	case 4800: return B4800;
	case 19200: return B19200;
	case 38400: return B38400;
	case 57600: return B57600;
	case 115200: return B115200;
	default: return B9600;
	}
}

int serial_open(const char *device, int baud)
{
	struct termios t;
	int fd, bits;

	fd = open(device, O_RDWR | O_NOCTTY | O_NONBLOCK);
	if (fd < 0) {
		log_msg(LOG_DEBUG, "open %s: %s", device, strerror(errno));
		return -1;
	}
	if (tcgetattr(fd, &t) != 0) {
		log_msg(LOG_WARN, "%s is not a serial device: %s", device, strerror(errno));
		close(fd);
		return -1;
	}
	cfmakeraw(&t);
	t.c_cflag &= ~(CSTOPB | PARENB | CRTSCTS);
	t.c_cflag |= CS8 | CLOCAL | CREAD;
	t.c_iflag &= ~(IXON | IXOFF | IXANY);
	cfsetispeed(&t, speed(baud));
	cfsetospeed(&t, speed(baud));
	if (tcsetattr(fd, TCSANOW, &t) != 0) {
		log_msg(LOG_WARN, "tcsetattr %s: %s", device, strerror(errno));
		close(fd);
		return -1;
	}
	/* Some IR heads get power from RTS. */
	if (ioctl(fd, TIOCMGET, &bits) == 0) {
		bits |= TIOCM_RTS;
		ioctl(fd, TIOCMSET, &bits);
	}
	tcflush(fd, TCIFLUSH);
	return fd;
}

int clock_synced(void)
{
#ifdef __linux__
	struct timex tx;

	memset(&tx, 0, sizeof(tx));
	return ntp_adjtime(&tx) != TIME_ERROR;
#else
	return 1;
#endif
}

long long now_realtime_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_REALTIME, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

long long now_monotonic_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
