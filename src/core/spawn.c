/* See licenses/LICENSE for copyright and license details. */
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>

#include "core/azoth.h"

/* the process groups of everything started, to stop them on exit */
static pid_t *groups;
static size_t ngroups;

static int
alive(pid_t group)
{
	/* a child just forked may not lead its group yet */
	return !kill(-group, 0) || !kill(group, 0) || errno == EPERM;
}

void
trackgroup(pid_t pid)
{
	pid_t *grown;
	size_t i, n = 0;

	for (i = 0; i < ngroups; i++)
		if (alive(groups[i]))
			groups[n++] = groups[i];
	ngroups = n;
	if (!(grown = realloc(groups, (ngroups + 1) * sizeof(*groups))))
		die("realloc:");
	groups = grown;
	groups[ngroups++] = pid;
}

/* SIGTERM, then SIGKILL for whatever is still there a second later */
void
killspawned(void)
{
	const struct timespec step = {.tv_nsec = 20 * 1000 * 1000};
	size_t i;
	int tries, left = 1;

	for (i = 0; i < ngroups; i++)
		kill(-groups[i], SIGTERM);
	for (tries = 0; left && tries < 50; tries++) {
		while (waitpid(-1, NULL, WNOHANG) > 0);
		for (left = 0, i = 0; i < ngroups; i++)
			left |= alive(groups[i]);
		if (left)
			nanosleep(&step, NULL);
	}
	for (i = 0; left && i < ngroups; i++)
		kill(-groups[i], SIGKILL);
	free(groups);
	groups = NULL;
	ngroups = 0;
}

void
spawn(const Arg *arg)
{
	char *const *argv = (char *const *)arg->v;
	pid_t pid;

	logmsg(LogInfo, "azoth.spawn", "starting %s", argv[0]);
	if ((pid = fork()) < 0) {
		logmsg(LogError, "azoth.spawn", "fork: %s", strerror(errno));
	} else if (pid == 0) {
		dup2(STDERR_FILENO, STDOUT_FILENO);
		setsid();
		execvp(argv[0], argv);
		logmsg(LogError, "azoth.spawn", "couldn't run %s: %s", argv[0], strerror(errno));
		_exit(127);
	} else {
		trackgroup(pid);
	}
}
