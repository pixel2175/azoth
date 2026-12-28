/* See licenses/LICENSE for copyright and license details. */
#ifndef AZOTH_LOG_H
#define AZOTH_LOG_H

enum { LogError, LogWarn, LogInfo, LogDebug };

/* set by -d: debug logs, and the output of everything else is not hidden */
#include <stddef.h>

extern int log_verbose;
/* set by -C: every message is shown, whatever log-level says */
extern int checking;
int logcolor(void);                        /* whether to use colors */
void lograw(const char *text, size_t len); /* text as it is, to the log */

/* hides all other output and takes over the wlroots log */
void log_init(int verbose);
void logmsg(int level, const char *target, const char *fmt, ...)
		__attribute__((format(printf, 3, 4)));

#endif
