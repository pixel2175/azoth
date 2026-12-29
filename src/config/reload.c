/* See licenses/LICENSE for copyright and license details. */
/* Watches the config files, and applies changes to the running compositor */
#define _XOPEN_SOURCE 700 /* realpath */
#include <errno.h>
#include <sys/inotify.h>

#include "core/azoth.h"
#include "window/client.h"

#define SETTLE_MS 100 /* editors save in several steps */
#define MAXWATCHES 8

static int watchfd = -1;
static struct wl_event_source *watchsource, *settletimer;
/* a file name expected in a watched directory */
static struct {
	int wd;
	char name[NAME_MAX + 1];
} watches[MAXWATCHES];
static int nwatches;

static int
watch(const char *file)
{
	char dir[PATH_MAX];
	char *slash;
	int wd;

	snprintf(dir, sizeof(dir), "%s", file);
	if (nwatches == MAXWATCHES || !(slash = strrchr(dir, '/')) || slash == dir)
		return 0;
	*slash = '\0';
	wd = inotify_add_watch(watchfd, dir, IN_CLOSE_WRITE | IN_CREATE | IN_DELETE
			| IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF);
	if (wd < 0)
		return 0;
	watches[nwatches].wd = wd;
	snprintf(watches[nwatches++].name, sizeof(watches[0].name), "%s", slash + 1);
	return 1;
}

static int
changed(int fd, uint32_t mask, void *data)
{
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	const struct inotify_event *ev;
	ssize_t len;
	char *p;
	int i, hit = 0;

	while ((len = read(fd, buf, sizeof(buf))) > 0) {
		for (p = buf; p < buf + len; p += sizeof(*ev) + ev->len) {
			ev = (const struct inotify_event *)p;
			if (ev->mask & (IN_DELETE_SELF | IN_MOVE_SELF | IN_Q_OVERFLOW))
				hit = 1;
			for (i = 0; ev->len && i < nwatches; i++)
				hit |= watches[i].wd == ev->wd && !strcmp(watches[i].name, ev->name);
		}
	}
	if (hit)
		wl_event_source_timer_update(settletimer, SETTLE_MS);
	return 0;
}

static void
stopwatching(void)
{
	if (watchsource)
		wl_event_source_remove(watchsource);
	if (watchfd >= 0)
		close(watchfd);
	watchsource = NULL;
	watchfd = -1;
	nwatches = 0;
}

/* Starts over each time: directories and symlinks may have changed */
static void
startwatching(void)
{
	char paths[2][PATH_MAX], real[PATH_MAX];
	char *slash;
	int i;

	stopwatching();
	if ((watchfd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC)) < 0) {
		logmsg(LogWarn, "azoth.config", "no hot-reload: %s", strerror(errno));
		return;
	}
	configpaths(paths);
	for (i = 0; i < 2; i++) {
		/* without the directory, wait for it to appear */
		if (!watch(paths[i]) && (slash = strrchr(paths[i], '/'))) {
			*slash = '\0';
			watch(paths[i]);
			*slash = '/';
		}
		/* a symlinked config changes in the directory it points to */
		if (realpath(paths[i], real) && strcmp(real, paths[i]))
			watch(real);
	}
	watchsource = wl_event_loop_add_fd(event_loop, watchfd, WL_EVENT_READABLE,
			changed, NULL);
}

static int
differs(const char *a, const char *b)
{
	return strcmp(a ? a : "", b ? b : "");
}

static char *
dupstr(const char *s)
{
	char *p = s ? strdup(s) : NULL;

	if (s && !p)
		die("strdup:");
	return p;
}

static void
applyoutput(Monitor *m, const MonitorRule *old, const MonitorRule *new)
{
	struct wlr_output_state state;

	/* only what changed in the file, to keep what was changed at runtime */
	if (old->colwidth != new->colwidth)
		m->colwidth = new->colwidth;

	if (old->scale != new->scale || old->rr != new->rr) {
		wlr_output_state_init(&state);
		wlr_output_state_set_scale(&state, new->scale);
		wlr_output_state_set_transform(&state, new->rr);
		if (!wlr_output_commit_state(m->wlr_output, &state))
			logmsg(LogWarn, "azoth.config", "%s: couldn't set scale or transform",
					m->wlr_output->name);
		wlr_output_state_finish(&state);
	}
	if (m->wlr_output->enabled && (old->x != new->x || old->y != new->y)) {
		if (new->x == -1 && new->y == -1)
			wlr_output_layout_add_auto(output_layout, m->wlr_output);
		else
			wlr_output_layout_add(output_layout, m->wlr_output, new->x, new->y);
	}
}

/* the backdrop rules may have changed */
static void
applylayers(Monitor *m)
{
	LayerSurface *l;
	size_t i;

	for (i = 0; i < LENGTH(m->layers); i++)
		wl_list_for_each(l, &m->layers[i], link) {
			float old = l->deco.opacity;

			placelayer(l);
			layerdeco(&l->deco, l->layer_surface->namespace);
			/* the rule is gone: undo what it set */
			if (old >= 0 && l->deco.opacity < 0)
				l->deco.opacity = 1;
			decoratelayer(l);
		}
}

static void
applywindows(void)
{
	Client *c;

	wl_list_for_each(c, &clients, link) {
		windowdeco(&c->deco, client_get_appid(c), client_get_title(c));
		effectnodes(c);
		client_set_border_color(c, c->isurgent ? urgentcolor
				: c == focused_client ? focuscolor : bordercolor);
		if (c->isfullscreen || c->bw == borderpx)
			continue;
		/* floating windows keep the size of their content */
		if (c->isfloating) {
			c->geom.width += 2 * ((int)borderpx - (int)c->bw);
			c->geom.height += 2 * ((int)borderpx - (int)c->bw);
		}
		c->bw = borderpx;
		resize(c, c->geom, 0);
	}
}

static int
reload(void *data)
{
	struct xkb_rule_names old;
	MonitorRule *oldrules;
	Monitor *m;
	int i = 0, newkeymap, hadxwayland = !no_xwayland;

	startwatching();

	/* remember what the new config is compared against */
	oldrules = ecalloc(wl_list_length(&mons) + 1, sizeof(*oldrules));
	wl_list_for_each(m, &mons, link)
		oldrules[i++] = *monrulefor(m->wlr_output->name);
	old = (struct xkb_rule_names){dupstr(xkb_rules.rules), dupstr(xkb_rules.model),
		dupstr(xkb_rules.layout), dupstr(xkb_rules.variant),
		dupstr(xkb_rules.options)};

	if (loadconfig()) {
		newkeymap = differs(old.rules, xkb_rules.rules)
				|| differs(old.model, xkb_rules.model)
				|| differs(old.layout, xkb_rules.layout)
				|| differs(old.variant, xkb_rules.variant)
				|| differs(old.options, xkb_rules.options);
		applykeyboards(newkeymap);
		applypointers();
		applycursor();
		xwaylandcursor();
		motionnotify(0, NULL, 0, 0, 0, 0); /* the surface's own cursor */

		wlr_scene_rect_set_color(root_bg, rootcolor);
		wlr_scene_rect_set_color(backdrop_bg, overview_backdrop);
		applyblur();
		i = 0;
		wl_list_for_each(m, &mons, link) {
			wlr_scene_rect_set_color(m->fullscreen_bg, fullscreen_bg);
			monitorblur(m);
			if (m->bgblur)
				wlr_scene_optimized_blur_mark_dirty(m->bgblur);
			applyoutput(m, &oldrules[i++], monrulefor(m->wlr_output->name));
			applylayers(m);
		}
		applywindows();
		updatemons(NULL, NULL); /* arranges and redraws every output */
		checkidleinhibitor(NULL);

		if (hadxwayland == no_xwayland)
			logmsg(LogWarn, "azoth.config", "no-xwayland takes effect after a restart");
		logmsg(LogInfo, "azoth.config", "configuration reloaded");
	}

	free((char *)old.rules);
	free((char *)old.model);
	free((char *)old.layout);
	free((char *)old.variant);
	free((char *)old.options);
	free(oldrules);
	return 0;
}

void
watchconfig(void)
{
	settletimer = wl_event_loop_add_timer(event_loop, reload, NULL);
	startwatching();
}

void
unwatchconfig(void)
{
	stopwatching();
	if (settletimer)
		wl_event_source_remove(settletimer);
	settletimer = NULL;
}
