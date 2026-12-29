/* See licenses/LICENSE for copyright and license details. */
/* niri's interactive move. The dragged window leaves the layout and a see
 * through copy of it follows the pointer, at the scale of the overview when
 * that is open. A tiled window stays tiled: an area is highlighted where it
 * will land, and it goes there when the button is released */
#include "core/azoth.h"
#include "window/client.h"

#define THRESHOLD 8     /* pixels before a press becomes a drag */
#define GHOST_ALPHA 0.75f
#define TICK_MS 16
#define EDGE 40         /* holding the window this near a side scrolls */
#define PAN 16          /* pixels per tick */
#define WSDELAY 30      /* ticks at the top or bottom before the next workspace */

Client *dragged;
uint32_t dragbutton;

static Client *pending;                 /* pressed, not moved far enough yet */
static double pressx, pressy;
static double fx, fy;                   /* grabbed point, as a share of the window */
static int fromoverview;
static int held;                        /* ticks spent at the top or bottom */
static struct wlr_scene_tree *tree;     /* the highlight and the copy */
static struct wlr_scene_rect *hint;     /* kept, so that it is only redrawn */
static struct wlr_scene_tree *copy;     /* only made for the overview */
static struct wl_event_source *timer;

/* Puts a held window back among the others */
static void
dropclient(Client *c)
{
	if (c->scene->node.parent == layers[LyrOverlay])
		wlr_scene_node_reparent(&c->scene->node,
				layers[c->isfloating ? LyrFloat : LyrTile]);
}

/* The workspace under the pointer, and where on it */
static Monitor *
pointedat(int *ws, int *newws, double *x, double *y, double *s)
{
	Monitor *m = xytomon(cursor->x, cursor->y);
	double ox, oy;
	int i, n;

	if (!m)
		return NULL;
	*ws = m->ws;
	*newws = 0;
	ox = m->m.x;
	oy = m->m.y;
	*s = 1;
	if (overview) {
		n = workspacecount(m);
		for (i = 0; i < n; i++) {
			wsorigin(m, i, &ox, &oy, s);
			*ws = i;
			/* above this one: between two, or before the first */
			if (cursor->y < oy) {
				*newws = 1;
				break;
			}
			if (cursor->y < oy + m->m.height * *s)
				break;
		}
	}
	*x = (cursor->x - ox) / *s + m->m.x;
	*y = (cursor->y - oy) / *s + m->m.y;
	return m;
}

/* Where the top left corner of a floating window goes, on the workspace */
static void
floatorigin(Monitor *m, double x, double y, double s, int *nx, int *ny)
{
	Client *c = dragged;

	*nx = (int)lround(x - fx * c->geom.width);
	*ny = (int)lround(y - fy * c->geom.height);
	if (s != 1)
		return;
	if (abs(m->w.x - *nx) < (int)snap)
		*nx = m->w.x;
	else if (abs(m->w.x + m->w.width - (*nx + c->geom.width)) < (int)snap)
		*nx = m->w.x + m->w.width - c->geom.width;
	if (abs(m->w.y - *ny) < (int)snap)
		*ny = m->w.y;
	else if (abs(m->w.y + m->w.height - (*ny + c->geom.height)) < (int)snap)
		*ny = m->w.y + m->w.height - c->geom.height;
}

static void
dragdraw(void)
{
	Client *c = dragged;
	Monitor *m;
	struct wlr_box box, part;
	Drop drop;
	double x, y, s, ox, oy, gx, gy;
	float color[4];
	int ws, newws, nx, ny, i, showhint = 0;

	if (copy) {
		wlr_scene_node_destroy(&copy->node);
		copy = NULL;
	}
	if (!(m = pointedat(&ws, &newws, &x, &y, &s)))
		return;
	ox = cursor->x - (x - m->m.x) * s;
	oy = cursor->y - (y - m->m.y) * s;

	if (inserthint && (newws || !c->isfloating)) {
		if (newws) {
			/* a bar across the gap the new workspace opens in */
			box = (struct wlr_box){(int)lround(ox), (int)lround(oy) - 16,
				(int)lround(m->m.width * s), 12};
		} else {
			scrolltarget(c, m, ws, x, y, &drop);
			box = (struct wlr_box){
				(int)lround(ox + (drop.hint.x - m->m.x) * s),
				(int)lround(oy + (drop.hint.y - m->m.y) * s),
				(int)lround(drop.hint.width * s),
				(int)lround(drop.hint.height * s)};
		}
		for (i = 0; i < 3; i++)
			color[i] = hintcolor[i] * hintcolor[3]; /* premultiplied */
		color[3] = hintcolor[3];
		if (wlr_box_intersection(&part, &box, &m->m)) {
			if (!hint)
				hint = wlr_scene_rect_create(tree, 0, 0, color);
			wlr_scene_rect_set_size(hint, part.width, part.height);
			wlr_scene_rect_set_color(hint, color);
			wlr_scene_node_set_position(&hint->node, part.x, part.y);
			showhint = 1;
		}
	}
	if (hint)
		wlr_scene_node_set_enabled(&hint->node, showhint);

	if (c->isfloating) {
		floatorigin(m, x, y, s, &nx, &ny);
		gx = ox + (nx - m->m.x) * s;
		gy = oy + (ny - m->m.y) * s;
	} else {
		gx = cursor->x - fx * c->geom.width * s;
		gy = cursor->y - fy * c->geom.height * s;
	}
	if (!overview) {
		/* move the window itself: nothing is rebuilt, and it keeps its effects */
		wlr_scene_node_reparent(&c->scene->node, layers[LyrOverlay]);
		wlr_scene_node_raise_to_top(&c->scene->node);
		holdclient(c, (int)lround(gx), (int)lround(gy));
	} else {
		dropclient(c);
		wlr_scene_node_set_enabled(&c->scene->node, 0);
		copy = wlr_scene_tree_create(tree);
		drawwindow(c, copy, gx, gy, c->current.width * s,
				c->current.height * s, s,
				c->isfloating ? 1 : GHOST_ALPHA, &sgeom);
	}
}

/* Scrolls the columns of the workspace under the pointer */
static void
pan(int pixels)
{
	Monitor *m;
	double x, y, s;
	int ws, newws;

	if (!(m = pointedat(&ws, &newws, &x, &y, &s)) || newws)
		return;
	/* scroll() keeps it within the columns */
	*scrolloffset(m, ws) += pixels;
	arrange(m);
}

void
dragpan(int dir)
{
	pan(dir * PAN * 8);
}

static int
tick(void *data)
{
	Monitor *m;

	if (!dragged)
		return 0;
	if ((m = xytomon(cursor->x, cursor->y))) {
		if (cursor->x < m->m.x + EDGE)
			pan(-PAN);
		else if (cursor->x >= m->m.x + m->m.width - EDGE)
			pan(PAN);

		if (overview && (cursor->y < m->m.y + EDGE
				|| cursor->y >= m->m.y + m->m.height - EDGE)) {
			if (++held >= WSDELAY) {
				int ws = m->ws + (cursor->y < m->m.y + EDGE ? -1 : 1);

				held = 0;
				if (ws < workspacecount(m))
					showworkspace(m, ws);
			}
		} else {
			held = 0;
		}
	}
	/* the hidden window gets no frame events from the scene graph */
	client_send_frame_done(dragged);
	dragdraw();
	wl_event_source_timer_update(timer, TICK_MS);
	return 0;
}

void
dragbegin(Client *c)
{
	double x = c->geom.x, y = c->geom.y, w = c->geom.width, h = c->geom.height;

	if (!c->mon || client_is_unmanaged(c))
		return;
	fromoverview = overview;
	if (overview) {
		double ox, oy, s;

		wsorigin(c->mon, c->ws, &ox, &oy, &s);
		x = ox + (x - c->mon->m.x) * s;
		y = oy + (y - c->mon->m.y) * s;
		w *= s;
		h *= s;
	}
	pending = grabc = c;
	cursor_mode = CurMove;
	pressx = cursor->x;
	pressy = cursor->y;
	fx = MIN(MAX((cursor->x - x) / MAX(w, 1), 0), 1);
	fy = MIN(MAX((cursor->y - y) / MAX(h, 1), 0), 1);
}

/* The window leaves its place */
static void
lift(void)
{
	Client *c = pending;

	pending = NULL;
	if (c->isfullscreen)
		setfullscreen(c, 0);
	dragged = c;
	held = 0;
	c->openstart = 0;
	springset(&c->offx, 0);
	springset(&c->offy, 0);
	wlr_seat_pointer_notify_clear_focus(seat);
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "all-scroll");
	focusclient(c, NULL, 1);
	placeclient(c);
	arrange(c->mon); /* the others close up */

	/* above windows and bars */
	tree = wlr_scene_tree_create(layers[LyrOverlay]);
	timer = wl_event_loop_add_timer(event_loop, tick, NULL);
	wl_event_source_timer_update(timer, TICK_MS);
}

void
dragmotion(void)
{
	if (pending) {
		if (hypot(cursor->x - pressx, cursor->y - pressy) < THRESHOLD)
			return;
		lift();
	}
	if (dragged && tree)
		dragdraw();
}

/* Ends the drag, leaving the window where the layout has it */
static void
dragstop(void)
{
	if (dragged)
		dropclient(dragged);
	if (tree)
		wlr_scene_node_destroy(&tree->node);
	if (timer)
		wl_event_source_remove(timer);
	tree = NULL;
	hint = NULL;
	copy = NULL;
	timer = NULL;
	pending = dragged = grabc = NULL;
	cursor_mode = CurNormal;
}

void
dragcancel(Client *c)
{
	Monitor *m;
	int lifted = dragged != NULL;

	if (!c || (c != pending && c != dragged))
		return;
	if (lifted)
		c->column = -1; /* next to the focused window again */
	dragstop();
	if (lifted)
		wl_list_for_each(m, &mons, link)
			arrange(m);
}

void
dragtogglefloating(void)
{
	Client *c = dragged;
	struct wlr_box box;

	if (!c) {
		if (!pending)
			return;
		lift();
		c = dragged;
	}
	if (!c->isfloating) {
		floatingbox(c, &box);
		c->isfloating = 1;
		client_set_tiled(c, WLR_EDGE_NONE);
		resize(c, box, 1);
	} else {
		c->floatbox = c->geom;
		c->floatbox.x -= c->mon->w.x;
		c->floatbox.y -= c->mon->w.y;
		c->isfloating = 0;
		client_set_tiled(c, WLR_EDGE_TOP | WLR_EDGE_BOTTOM | WLR_EDGE_LEFT
				| WLR_EDGE_RIGHT);
	}
	dragdraw();
}

void
dragrelease(void)
{
	Client *c = dragged, *w;
	Monitor *m, *old;
	Drop drop = {0};
	struct wlr_box box;
	double x, y, s;
	int ws, newws, nx, ny, gx, gy;

	if (!c) {
		/* never moved: a click, which the overview acts on */
		int click = pending && fromoverview && overview;

		dragstop();
		if (click)
			overviewclick();
		return;
	}
	if (!(m = pointedat(&ws, &newws, &x, &y, &s))) {
		dragcancel(c);
		return;
	}
	if (c->isfloating) {
		floatorigin(m, x, y, s, &nx, &ny);
		gx = nx;
		gy = ny;
	} else {
		if (newws)
			drop = (Drop){.m = m, .ws = ws, .newcol = 1};
		else
			scrolltarget(c, m, ws, x, y, &drop);
		/* where the copy is, to slide from there */
		gx = (int)lround(x - fx * c->geom.width);
		gy = (int)lround(y - fy * c->geom.height);
		nx = ny = 0;
	}
	if (newws)
		insertworkspace(m, ws);

	old = c->mon;
	selmon = m;
	/* setmon() sets the workspace itself. From here on c->ws is used, as
	 * tidying empty workspaces away may renumber them */
	if (old != m)
		setmon(c, m, ws);
	else
		c->ws = ws;
	if (c->isfloating)
		c->column = -1;
	else
		scrollinsert(c, &drop);

	/* a fullscreen window there would cover it */
	wl_list_for_each(w, &clients, link)
		if (w != c && w->mon == m && w->ws == c->ws && w->isfullscreen)
			setfullscreen(w, 0);

	c->current = (struct wlr_box){gx, gy, c->geom.width, c->geom.height};
	c->shown = 1;
	dragstop();

	if (c->isfloating) {
		box = (struct wlr_box){nx, ny, c->geom.width, c->geom.height};
		resize(c, box, 1);
	}
	focusclient(c, NULL, 1);
	if (c->ws != m->ws)
		showworkspace(m, c->ws);
	placeclient(c);
	arrange(m);
	if (old != m)
		arrange(old);
	focusclient(c, NULL, 1);
	wlr_seat_pointer_clear_focus(seat);
	motionnotify(0, NULL, 0, 0, 0, 0);
}
