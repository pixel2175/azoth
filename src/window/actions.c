/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

#define NUDGE 50 /* pixels a floating window moves per key press */

void
toggleoverview(const Arg *arg)
{
	overviewset(!overview);
}

void
setoverview(const Arg *arg)
{
	overviewset(arg->i);
}

void
killclient(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel)
		client_send_close(sel);
}

#define REPEAT_MS 150 /* closer presses than this are a held key */

/* Lays out again, at once if the previous step is still waiting for clients:
 * then it is done when that one has been shown */
static void
steplayout(Monitor *m)
{
	Client *c;

	wl_list_for_each(c, &clients, link) {
		if (c->resize_serial && VISIBLEON(c, m)) {
			m->rearrange = 1;
			return;
		}
	}
	arrange(m);
}

/* arg > 1.0 sets the width absolutely */
void
changewidth(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);
	static double last;
	float f;

	if (!sel || sel == dragged || sel->isfullscreen)
		return;
	if (animnow() - last < REPEAT_MS)
		selmon->snapuntil = animnow() + TRANSACTION_TIMEOUT + REPEAT_MS;
	last = animnow();
	if (sel->isfloating) {
		struct wlr_box box = sel->geom;

		f = arg->f < 1.0f ? arg->f + (float)box.width / selmon->w.width : arg->f - 1.0f;
		box.width = (int)roundf(selmon->w.width * MIN(MAX(f, 0.1f), 1.0f));
		resize(sel, box, 0);
		return;
	}
	if (!(c = focusedtile(selmon)))
		return;
	f = arg->f < 1.0f ? arg->f + columnwidth(c) : arg->f - 1.0f;
	c->iscolmaximized = 0;
	setcolumnwidth(c, MIN(MAX(f, 0.1f), 1.0f));
	steplayout(selmon);
}

void
togglefloating(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (dragged)
		dragtogglefloating();
	else if (sel && !sel->isfullscreen)
		floatwindow(sel, !sel->isfloating);
}

void
togglefullscreen(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel && sel != dragged)
		setfullscreen(sel, !sel->isfullscreen);
}

/* Puts the focused column first. If it already is, the second one */
void
zoom(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);

	if (!sel || !isscrolled(sel))
		return;
	if (sel->column == 0) {
		wl_list_for_each(c, &fstack, flink)
			if (VISIBLEON(c, selmon) && !c->isfloating && c != dragged && c->column == 1)
				break;
		if (&c->flink == &fstack)
			return;
		sel = c;
	}
	columntofront(sel);
	focusclient(sel, NULL, 1);
	arrange(selmon);
}

/* Focus the floating window used last if a tiled one is focused, and back */
void
switchfocusfloating(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);

	if (!sel)
		return;
	wl_list_for_each(c, &fstack, flink) {
		if (VISIBLEON(c, selmon) && !c->isfloating != !sel->isfloating) {
			focusclient(c, NULL, 1);
			return;
		}
	}
}

/* The functions below take a direction in arg->i: 1 is down/right, -1 up/left */

/* The visible window after or before c, without wrapping around */
static Client *
neighbor(Client *c, int dir, int tiledonly)
{
	struct wl_list *l;

	for (l = dir > 0 ? c->link.next : c->link.prev; l != &clients;
			l = dir > 0 ? l->next : l->prev) {
		Client *n = wl_container_of(l, n, link);
		if (VISIBLEON(n, selmon) && n != dragged
				&& (!tiledonly || (!n->isfloating && !n->isfullscreen))
				/* when scrolling, up and down stay in the column */
				&& (!isscrolled(c) || (!n->isfloating && n->column == c->column)))
			return n;
	}
	return NULL;
}

void
focuswindow(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);

	if (!sel || (sel->isfullscreen && !client_has_children(sel)))
		return;
	if ((c = neighbor(sel, arg->i, 0)))
		focusclient(c, NULL, 1);
}

void
focuswindoworworkspace(const Arg *arg)
{
	Client *sel = focustop(selmon);

	if (sel && !(sel->isfullscreen && !client_has_children(sel))
			&& neighbor(sel, arg->i, 0))
		focuswindow(arg);
	else
		focusworkspace(arg);
}

/* Focus the last used window of the column to the left (-1) or right (1) */
void
focuscolumn(const Arg *arg)
{
	Client *c, *t, *sel = focustop(selmon);

	if (!sel || (sel->isfullscreen && sel->isfloating) || !(t = focusedtile(selmon)))
		return;
	wl_list_for_each(c, &fstack, flink) {
		if (VISIBLEON(c, selmon) && !c->isfloating && c != dragged
				&& c->column == t->column + arg->i) {
			focusclient(c, NULL, 1);
			return;
		}
	}
}

/* Moves the focused window if it floats. Returns 0 if it doesn't */
static int
nudge(int dx, int dy)
{
	Client *sel = focustop(selmon);
	struct wlr_box box;

	if (!sel || sel == dragged || !sel->isfloating || sel->isfullscreen)
		return 0;
	box = sel->geom;
	box.x += dx * NUDGE;
	box.y += dy * NUDGE;
	resize(sel, box, 0);
	return 1;
}

/* Swap the focused window with its neighbor. Returns 0 if it has none */
static int
swapwindow(int dir)
{
	Client *c, *sel = focustop(selmon);

	if (!sel || sel == dragged || sel->isfloating || sel->isfullscreen
			|| !(c = neighbor(sel, dir, 1)))
		return 0;
	wl_list_remove(&sel->link);
	wl_list_insert(dir > 0 ? &c->link : c->link.prev, &sel->link);
	arrange(selmon);
	return 1;
}

void
movewindow(const Arg *arg)
{
	if (!nudge(0, arg->i))
		swapwindow(arg->i);
}

void
movewindoworworkspace(const Arg *arg)
{
	if (!nudge(0, arg->i) && !swapwindow(arg->i))
		movetoworkspace(arg);
}

void
movecolumnorfloating(const Arg *arg)
{
	if (!nudge(arg->i, 0))
		movecolumn(arg);
}
