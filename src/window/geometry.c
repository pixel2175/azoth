/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void applybounds(Client *c, struct wlr_box *bbox);

void
applybounds(Client *c, struct wlr_box *bbox)
{
	/* set minimum client size to 1 */
	c->geom.width = MAX(1 + 2 * (int)c->bw, c->geom.width);
	c->geom.height = MAX(1 + 2 * (int)c->bw, c->geom.height);

	if (!c->isfullscreen) {
		struct wlr_box min = {0}, max = {0};
		client_get_size_hints(c, &max, &min);
		c->geom.width = MAX(min.width + 2 * (int)c->bw, c->geom.width);
		c->geom.height = MAX(min.height + 2 * (int)c->bw, c->geom.height);
		/* Some clients set their max size to INT_MAX, which does not violate the
		 * protocol but it's unnecessary, as they can set their max size to zero. */
		if (max.width > 0 && 2 * (int)c->bw <= INT_MAX - max.width) /* Checks for overflow */
			c->geom.width = MIN(max.width + 2 * (int)c->bw, c->geom.width);
		if (max.height > 0 && 2 * (int)c->bw <= INT_MAX - max.height) /* Checks for overflow */
			c->geom.height = MIN(max.height + 2 * (int)c->bw, c->geom.height);
	}

	/* columns may be scrolled out of the output */
	if (isscrolled(c) || (c->isfullscreen && !c->isfloating))
		return;

	if (c->geom.x >= bbox->x + bbox->width)
		c->geom.x = bbox->x + bbox->width - c->geom.width;
	if (c->geom.y >= bbox->y + bbox->height)
		c->geom.y = bbox->y + bbox->height - c->geom.height;
	if (c->geom.x + c->geom.width <= bbox->x)
		c->geom.x = bbox->x;
	if (c->geom.y + c->geom.height <= bbox->y)
		c->geom.y = bbox->y;
}

/* Animates one side of a move or resize, from where it is shown now */
static void
retarget(Client *c, Spring *s, int delta, int kind)
{
	if (!delta)
		return;
	springset(s, springvalue(s) + delta);
	springto(s, 0, kind, c->mon);
}

void
applygeom(Client *c)
{
	Client *t, *p = client_get_parent(c);
	struct wlr_box box;
	int width, height, overfs = 0;

	/* floating windows share the layer of a tiled fullscreen one, to get above it */
	wl_list_for_each(t, &clients, link)
		overfs |= c->isfloating && t->isfullscreen && !t->isfloating
				&& t->mon == c->mon && t->ws == c->ws;

	if (c != dragged || c->scene->node.parent != layers[LyrOverlay])
		wlr_scene_node_reparent(&c->scene->node, layers[c->isfullscreen
			|| (p && p->isfullscreen) || overfs ? LyrFS
			: c->isfloating ? LyrFloat
			: LyrTile]);


	box = c->geom;
	/* a floating border goes around what is drawn, so that it never gets
	 * ahead of the client while being resized */
	if (c->isfloating && !c->isfullscreen) {
		client_get_drawn_size(c, &width, &height);
		if (width > 0 && height > 0) {
			box.width = width + 2 * (int)c->bw;
			box.height = height + 2 * (int)c->bw;
		}
	}

	/* animate from what is shown now, unless the pointer is dragging it */
	if (c->mon && animnow() < c->mon->snapuntil) {
		/* a key is held: an animation would be restarted on every step,
		 * stretching the content back and forth */
		springset(&c->offx, 0);
		springset(&c->offy, 0);
		springset(&c->offw, 0);
		springset(&c->offh, 0);
	} else if (c->shown && c != grabc && !wlr_box_empty(&c->current)) {
		retarget(c, &c->offx, c->current.x - box.x, AnimMove);
		retarget(c, &c->offy, c->current.y - box.y, AnimMove);
		retarget(c, &c->offw, c->current.width - box.width, AnimResize);
		retarget(c, &c->offh, c->current.height - box.height, AnimResize);
	}

	c->current = box;
	if (c->snapshot) {
		wlr_scene_node_destroy(c->snapshot);
		c->snapshot = NULL;
		wlr_scene_node_set_enabled(&c->scene_surface->node, 1);
	}

	placeclient(c);
	redraw(c->mon);
}

void
applyrules(Client *c)
{
	/* rule matching */
	const char *appid, *title;
	int ws = 0;
	const Rule *r;
	Monitor *mon = selmon, *m;

	appid = client_get_appid(c);
	title = client_get_title(c);

	/* before the rules, so that open-floating false wins */
	c->isfloating |= client_is_float_type(c);

	for (r = rules; r < rules + nrules; r++) {
		if ((!r->title || !regexec(r->title, title, 0, NULL, 0))
				&& (!r->id || !regexec(r->id, appid, 0, NULL, 0))) {
			if (r->isfloating >= 0)
				c->isfloating = r->isfloating;
			if (r->ws)
				ws = r->ws;
			wl_list_for_each(m, &mons, link) {
				if (r->output && !strcasecmp(r->output, m->wlr_output->name))
					mon = m;
			}
		}
	}

	setmon(c, mon, ws && mon ? MIN(ws, workspacecount(mon)) - 1 : -1);
}

void
resize(Client *c, struct wlr_box geo, int interact)
{
	struct wlr_box *bbox;
	uint32_t serial;

	if (!c->mon || !client_surface(c)->mapped)
		return;

	bbox = interact ? &sgeom : &c->mon->w;

	client_set_bounds(c, geo.width, geo.height);
	c->geom = geo;
	applybounds(c, bbox);

	if ((serial = client_set_size(c, c->geom.width - 2 * c->bw,
			c->geom.height - 2 * c->bw)))
		c->resize_serial = serial;

	if (interact || (!c->resize_serial && wlr_box_equal(&c->geom, &c->current))) {
		c->resize_serial = 0;
		applygeom(c);
		return;
	}

	/* Until the transaction is applied, keep showing the current content
	 * instead of buffers with the new size at the old position. */
	if (c->resize_serial) {
		if (!c->snapshot && c->scene->node.enabled
				&& (c->snapshot = snapshot(&c->scene_surface->node, c->scene, c)))
			wlr_scene_node_set_enabled(&c->scene_surface->node, 0);
		/* The scene graph doesn't send frame done events to hidden
		 * surfaces, but the client may be waiting for one to redraw */
		client_send_frame_done(c);
	}
	transactionschedule();
}

void
setfloating(Client *c, int floating)
{
	c->isfloating = floating;
	if (!c->mon || !client_surface(c)->mapped)
		return;
	arrange(c->mon);
}

/* The geometry a window takes when it starts floating: the one it had the last
 * time, else its width and part of the height in the middle of the output */
void
floatingbox(Client *c, struct wlr_box *box)
{
	struct wlr_box *w = &c->mon->w;

	if (!wlr_box_empty(&c->floatbox)) {
		*box = c->floatbox;
		box->x += w->x;
		box->y += w->y;
		return;
	}
	box->width = MIN(c->geom.width, w->width);
	box->height = MIN(c->geom.height, w->height * 3 / 5);
	box->x = w->x + (w->width - box->width) / 2;
	box->y = w->y + (w->height - box->height) / 2;
}

/* setfloating() for the user: also remembers and restores the geometry */
void
floatwindow(Client *c, int floating)
{
	struct wlr_box box;
	uint32_t serial;

	if (!c->mon || !c->isfloating == !floating)
		return;
	if (floating) {
		floatingbox(c, &box);
	} else {
		c->floatbox = c->geom;
		c->floatbox.x -= c->mon->w.x;
		c->floatbox.y -= c->mon->w.y;
	}
	if ((serial = client_set_tiled(c, floating ? WLR_EDGE_NONE : WLR_EDGE_TOP
			| WLR_EDGE_BOTTOM | WLR_EDGE_LEFT | WLR_EDGE_RIGHT)))
		c->resize_serial = serial;
	setfloating(c, floating);
	if (floating) {
		resize(c, box, 0);
		wlr_scene_node_raise_to_top(&c->scene->node);
	}
}

void
setfullscreen(Client *c, int fullscreen)
{
	int wasfullscreen = c->isfullscreen;
	uint32_t serial;

	c->isfullscreen = fullscreen;
	if (!c->mon || !client_surface(c)->mapped)
		return;
	c->bw = fullscreen ? 0 : borderpx;
	/* only a change is worth waiting for */
	if ((serial = client_set_fullscreen(c, fullscreen)) && wasfullscreen != fullscreen)
		c->resize_serial = serial;

	if (fullscreen) {
		/* Keep the geometry saved when the client became fullscreen */
		if (!wasfullscreen)
			c->prev = c->geom;
		resize(c, c->mon->m, 0);
	} else if (wasfullscreen) {
		/* restore previous size instead of arrange for floating windows since
		 * client positions are set by the user and cannot be recalculated */
		resize(c, c->prev, 0);
	}
	arrange(c->mon);
}

void
setmon(Client *c, Monitor *m, int ws)
{
	Monitor *oldmon = c->mon;

	if (oldmon == m)
		return;
	c->mon = m;
	c->column = -1;
	/* coordinates on another output are no place to slide from */
	springset(&c->offx, 0);
	springset(&c->offy, 0);
	springset(&c->offw, 0);
	springset(&c->offh, 0);
	c->openstart = 0;
	if (c->mirror) {
		wlr_scene_node_destroy(&c->mirror->node);
		c->mirror = NULL;
	}
	if (!c->isfullscreen || wlr_box_empty(&c->prev))
		c->prev = c->geom;

	/* Scene graph sends surface leave/enter events on move and resize */
	if (oldmon)
		arrange(oldmon);
	if (m) {
		c->shown = 0; /* it opens there */
		c->current = (struct wlr_box){0};
		c->ws = ws >= 0 ? ws : m->ws;
		/* new floating windows open in the middle, X11 ones choose themselves */
		if (!oldmon && c->isfloating && !c->isfullscreen && !client_is_x11(c)) {
			c->geom.x = m->w.x + (m->w.width - c->geom.width) / 2;
			c->geom.y = m->w.y + (m->w.height - c->geom.height) / 2;
		}
		/* Make sure window actually overlaps with the monitor */
		resize(c, c->geom, 0);
		setfullscreen(c, c->isfullscreen); /* This will call arrange(c->mon) */
		setfloating(c, c->isfloating);
	}
	focusclient(focustop(selmon), NULL, 1);
}
