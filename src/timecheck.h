#ifndef TIMECHECK_H
#define TIMECHECK_H

/* Build time in seconds. The Makefile sets it from SOURCE_DATE_EPOCH or the time of make. */
#ifndef SML2MARIADB_BUILD_EPOCH
#error "SML2MARIADB_BUILD_EPOCH is not set, use the Makefile"
#endif

/*
 * Return 1 if the time stamp (ms) is at or after the build time (s).
 * A Raspberry Pi without NTP starts at 1970: such time stamps are not plausible.
 */
static inline int time_plausible(long long ts_ms, long long build_epoch_s)
{
	return ts_ms >= build_epoch_s * 1000;
}

#endif
