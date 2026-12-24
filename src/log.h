#ifndef LOG_H
#define LOG_H

enum { LOG_ERROR, LOG_WARN, LOG_INFO, LOG_DEBUG };

extern int log_verbose;

/* Write one message to stderr. DEBUG messages need log_verbose. */
void log_msg(int level, const char *fmt, ...)
#ifdef __GNUC__
	__attribute__((format(printf, 2, 3)))
#endif
	;

#endif
