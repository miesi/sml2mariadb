#ifndef SERIAL_H
#define SERIAL_H

/* Open a serial device: raw, 8N1, no flow control, non-blocking. Return fd or -1. */
int serial_open(const char *device, int baud);

/* Return 1 if the system clock is synchronized (NTP), 0 if not. */
int clock_synced(void);

/* Time in milliseconds: CLOCK_REALTIME and CLOCK_MONOTONIC. */
long long now_realtime_ms(void);
long long now_monotonic_ms(void);

#endif
