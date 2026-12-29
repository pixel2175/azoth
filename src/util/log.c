/* See licenses/LICENSE for copyright and license details. */
/* The only output azoth produces: "time LEVEL target: message" on the stderr
 * it was started with. Everything else written to stdout or stderr, by
 * libraries and by the programs azoth starts, goes to /dev/null */
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wlr/util/log.h>

#include "util/log.h"

extern int log_level; /* from the config */

int log_verbose;
int checking;
static int logfd = STDERR_FILENO;

static void
emit(int level, const char *target, const char *fmt, va_list ap)
{
	static const char *names[] = {"ERROR", " WARN", " INFO", "DEBUG"};
	static const char *colors[] = {"\033[31m", "\033[33m", "\033[32m", "\033[34m"};
	char msg[2048], line[2304], stamp[32];
	struct timespec ts;
	struct tm tm;
	int n, color = logcolor();

	vsnprintf(msg, sizeof(msg), fmt, ap);
	msg[strcspn(msg, "\n")] = '\0';
	clock_gettime(CLOCK_REALTIME, &ts);
	gmtime_r(&ts.tv_sec, &tm);
	strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%S", &tm);
	n = snprintf(line, sizeof(line), "%s.%06ldZ %s%s%s %s: %s\n",
			stamp, ts.tv_nsec / 1000, color ? colors[level] : "",
			names[level], color ? "\033[0m" : "", target, msg);
	if (n >= (int)sizeof(line))
		n = sizeof(line) - 1;
	/* a single write keeps lines from different processes apart */
	if (write(logfd, line, n) < 0)
		return;
}

int
logcolor(void)
{
	return isatty(logfd) && !getenv("NO_COLOR");
}

void
lograw(const char *text, size_t len)
{
	if (!checking && log_level == WLR_SILENT)
		return;
	if (write(logfd, text, len) < 0)
		return;
}

void
logmsg(int level, const char *target, const char *fmt, ...)
{
	va_list ap;

	if ((!checking && log_level == WLR_SILENT) || (level == LogDebug && log_level < WLR_DEBUG))
		return;
	va_start(ap, fmt);
	emit(level, target, fmt, ap);
	va_end(ap);
}

/* wlroots hands over every message, filtering is up to us */
static void
wlrootslog(enum wlr_log_importance importance, const char *fmt, va_list ap)
{
	int level = importance == WLR_ERROR ? LogError
			: importance == WLR_INFO ? LogInfo : LogDebug;

	if ((int)importance > log_level)
		return;
	/* drop the "[file.c:123] " prefix and its arguments, except when debugging */
	if (log_level < WLR_DEBUG && !strncmp(fmt, "[%s:%d] ", 8)) {
		(void)va_arg(ap, const char *);
		(void)va_arg(ap, int);
		fmt += 8;
	}
	emit(level, "wlroots", fmt, ap);
}

/* assertion messages are hidden with the rest, so at least report the crash */
static void
crashed(int signo)
{
	static const char msg[] = "ERROR azoth: crashed, run \"azoth -d\" for details\n";

	if (write(logfd, msg, sizeof(msg) - 1) < 0) {
		/* nothing left to do */
	}
	raise(signo); /* SA_RESETHAND: dies the usual way this time */
}

void
log_init(int verbose)
{
	struct sigaction sa = {.sa_handler = crashed, .sa_flags = SA_RESETHAND | SA_NODEFER};
	struct stat out, err;
	int fd, null, hideout;

	log_verbose = verbose;
	/* a private copy, which the programs azoth starts don't inherit */
	if ((fd = fcntl(STDERR_FILENO, F_DUPFD_CLOEXEC, 3)) >= 0)
		logfd = fd;
	wlr_log_init(verbose ? WLR_DEBUG : log_level, wlrootslog);

	/* stdout carries the status lines: keep it only if it's piped somewhere
	 * other than the log */
	hideout = fstat(STDOUT_FILENO, &out) < 0 || !S_ISFIFO(out.st_mode)
			|| (!fstat(logfd, &err) && out.st_dev == err.st_dev
			&& out.st_ino == err.st_ino);
	if ((null = open("/dev/null", O_WRONLY)) >= 0) {
		if (hideout)
			dup2(null, STDOUT_FILENO);
		if (!verbose && fd >= 0)
			dup2(null, STDERR_FILENO);
		if (null > STDERR_FILENO)
			close(null);
	}

	if (!verbose) {
		sigemptyset(&sa.sa_mask);
		sigaction(SIGSEGV, &sa, NULL);
		sigaction(SIGABRT, &sa, NULL);
		sigaction(SIGBUS, &sa, NULL);
	}
}
