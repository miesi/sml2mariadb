#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "log.h"

int log_verbose;

void log_msg(int level, const char *fmt, ...)
{
	static const char *name[] = { "ERROR", "WARN", "INFO", "DEBUG" };
	/* journald reads the "<N>" prefix as the syslog priority */
	static const int prio[] = { 3, 4, 6, 7 };
	va_list ap;

	if (level == LOG_DEBUG && !log_verbose)
		return;
	if (isatty(2))
		fprintf(stderr, "%s ", name[level]);
	else
		fprintf(stderr, "<%d>%s ", prio[level], name[level]);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}
