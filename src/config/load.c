/* See licenses/LICENSE for copyright and license details. */
#include <errno.h>

#include "core/azoth.h"
#include "parse.h"

/* config.kdl itself, for its binds */
static const unsigned char defaultkdl[] = {
#include "defaults.h"
};

static Node *tree, *defaulttree;

/* Frees the current config and goes back to the built-in defaults */
static void
resetconfig(void)
{
	resetsettings();
	resetbinds();
	freetree(tree);
	freetree(defaulttree);
	tree = defaulttree = NULL;
}

/* the binds used without a binds section: those of the shipped config */
static void
defaultbinds(void)
{
	size_t i;

	defaulttree = parse((const char *)defaultkdl, sizeof(defaultkdl));
	for (i = 0; i < defaulttree->nkids; i++)
		if (!strcmp(defaulttree->kids[i]->name, "binds"))
			readbinds(defaulttree->kids[i], 0);
}

/* Reads the config over the built-in defaults, dies on any problem */
static void
applyconfig(const char *text, size_t len)
{
	static const char *sections[] = {"cursor", "settings", "input", "layout", "overview",
		"animations", "gestures", "binds", "output", "window-rule", "layer-rule",
		"startup"};
	size_t i, j, nkids;
	int hasbinds = 0;
	Node **kids;

	cfgtext = text;
	cfgsize = len;
	if (text)
		tree = parse(text, len);
	kids = tree ? tree->kids : NULL;
	nkids = tree ? tree->nkids : 0;
	/* in this order: bindings need mod-key, outputs need layout */
	for (i = 0; i < nkids; i++) {
		const Node *n = kids[i];

		for (j = 0; j < LENGTH(sections) && !IS(sections[j]); j++)
			;
		if (j == LENGTH(sections))
			BADCONFIG("unsupported section", n->name);
		if (IS("gestures"))
			readgestures(n);
		else if (j < 6)
			readsection(n);
		hasbinds |= IS("binds");
	}
	/* a binds section replaces the built-in bindings, all of them */
	if (!hasbinds)
		defaultbinds();

	for (i = 0; i < nkids; i++) {
		const Node *n = kids[i];

		if (IS("binds"))
			readbinds(n, 0);
		if (IS("overview"))
			for (j = 0; j < n->nkids; j++)
				if (!strcmp(n->kids[j]->name, "binds"))
					readbinds(n->kids[j], 1);
		if (IS("startup"))
			readstartup(n);
		readrules(n);
	}
}

static char custom[PATH_MAX];

void
setconfig(const char *file)
{
	char cwd[PATH_MAX];

	if (access(file, R_OK))
		die("%s:", file);
	/* absolute, so that the watcher finds its directory */
	if (*file == '/')
		snprintf(custom, sizeof(custom), "%s", file);
	else if (!getcwd(cwd, sizeof(cwd)) || snprintf(custom, sizeof(custom),
			"%s/%s", cwd, file) >= (int)sizeof(custom))
		die("%s: path too long", file);
}

/* The user's config ($XDG_CONFIG_HOME or ~/.config), then the system's */
void
configpaths(char paths[2][PATH_MAX])
{
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");

	if (*custom) {
		snprintf(paths[0], PATH_MAX, "%s", custom);
		snprintf(paths[1], PATH_MAX, "%s", custom);
		return;
	}
	if (xdg && *xdg)
		snprintf(paths[0], PATH_MAX, "%s/azoth/config.kdl", xdg);
	else
		snprintf(paths[0], PATH_MAX, "%s/.config/azoth/config.kdl", home ? home : "");
	snprintf(paths[1], PATH_MAX, "%s", SYSCONFDIR "/azoth/config.kdl");
}

/* Reads the first config that exists into *text, which stays NULL if there is
 * none. Returns 0 if one exists but can't be read */
static int
readconfig(char **text, size_t *len)
{
	static char paths[2][PATH_MAX];
	size_t got, size = 0;
	FILE *f = NULL;
	int i;

	*text = NULL;
	*len = 0;
	configpaths(paths);
	for (i = 0; i < 2 && !f; i++) {
		cfgpath = paths[i];
		if (!(f = fopen(cfgpath, "r")) && errno != ENOENT)
			goto fail;
	}
	if (!f)
		return 1;
	do {
		size += 4096;
		if (!(*text = realloc(*text, size)))
			die("realloc:");
		got = fread(*text + *len, 1, size - *len, f);
		*len += got;
	} while (*len == size);
	if (ferror(f))
		goto fail;
	fclose(f);
	return 1;
fail:
	logmsg(LogError, "azoth.config", "%s: %s", cfgpath, strerror(errno));
	if (f)
		fclose(f);
	free(*text);
	*text = NULL;
	return 0;
}

/* The keymap is only compiled once the keyboard is set up: try it now */
static void
checkkeymap(void)
{
	struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *keymap = context ? xkb_keymap_new_from_names(context,
			&xkb_rules, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;

	if (!keymap)
		configdie("%s: invalid xkb settings", cfgpath);
	xkb_keymap_unref(keymap);
	xkb_context_unref(context);
}

/* Tries the config in a child process, so that a bad one leaves nothing
 * half applied here */
static int
configok(const char *text, size_t len)
{
	sigset_t chld, before;
	int status;
	pid_t pid;

	/* or the SIGCHLD handler would take the exit status */
	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	sigprocmask(SIG_BLOCK, &chld, &before);
	if ((pid = fork()) == 0) {
		inchild = 1;
		resetconfig();
		applyconfig(text, len);
		checkkeymap();
		_exit(0);
	}
	if (pid < 0) {
		logmsg(LogError, "azoth.config", "fork: %s", strerror(errno));
		status = -1;
	} else {
		while (waitpid(pid, &status, 0) < 0) {
			if (errno != EINTR) {
				status = -1;
				break;
			}
		}
	}
	sigprocmask(SIG_SETMASK, &before, NULL);
	return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int
checkconfig(void)
{
	char *text;
	size_t len;
	int ok;

	checking = 1;
	ok = readconfig(&text, &len) && configok(text, len);
	if (ok && text)
		logmsg(LogInfo, "azoth.config", "%s: no problems found", cfgpath);
	else if (ok)
		logmsg(LogInfo, "azoth.config", "no config file, using the defaults");
	free(text);
	return ok;
}

/* Loads the config, at startup and again whenever it changes. Returns 1 if a
 * new one is in effect. A bad one keeps the previous (at startup, defaults) */
int
loadconfig(void)
{
	static char *last; /* what was tried last, to skip saves with no change */
	static size_t lastlen;
	static int loaded;
	char *text;
	size_t len;
	int ok = readconfig(&text, &len);

	if (ok && loaded && !text == !last
			&& (!text || (len == lastlen && !memcmp(text, last, len)))) {
		free(text);
		return 0;
	}
	ok = ok && configok(text, len);
	if (ok) {
		resetconfig();
		applyconfig(text, len);
		if (text)
			logmsg(LogInfo, "azoth.config", "loaded config from %s", cfgpath);
		else
			logmsg(LogInfo, "azoth.config", "no config file, using the defaults");
	} else if (loaded) {
		logmsg(LogWarn, "azoth.config", "keeping the previous configuration");
	} else {
		logmsg(LogWarn, "azoth.config", "config not loaded, using the defaults");
		resetconfig();
		defaultbinds();
	}
	free(last);
	last = text;
	lastlen = len;
	if (ok || !loaded)
		addfallback();
	if (log_verbose)
		log_level = WLR_DEBUG;
	ok = ok || !loaded;
	loaded = 1;
	return ok;
}

