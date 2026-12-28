/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"
#include <wlr/util/transform.h>

void
redraw(Monitor *m)
{
	if (!m || !m->wlr_output->enabled || (!overviewactive(m) && !m->animating))
		return;
	m->dirty = 1;
	wlr_output_schedule_frame(m->wlr_output);
}

/* The visible part of a window at x, y. bounds is NULL to show all of it */
static void
cutclient(Client *c, int x, int y, const struct wlr_box *bounds)
{
	struct wlr_box clip, whole = {x, y, c->current.width, c->current.height};
	struct wlr_box vis = whole, inner, in = {
		x + (int)c->bw, y + (int)c->bw,
		c->current.width - 2 * (int)c->bw, c->current.height - 2 * (int)c->bw};
	int i, bw = (int)c->bw;
	int sides[4][4] = {
		{x, y, whole.width, bw},
		{x, y + whole.height - bw, whole.width, bw},
		{x, y + bw, bw, whole.height - 2 * bw},
		{x + whole.width - bw, y + bw, bw, whole.height - 2 * bw},
	};

	if (bounds && !wlr_box_intersection(&vis, &whole, bounds))
		vis = (struct wlr_box){0};

	wlr_scene_node_set_position(&c->scene->node, x, y);
	wlr_scene_node_set_position(&c->scene_surface->node, bw, bw);
	for (i = 0; i < 4; i++) {
		struct wlr_box side = {sides[i][0], sides[i][1], sides[i][2], sides[i][3]}, part;

		if (!wlr_box_intersection(&part, &side, &vis))
			part = (struct wlr_box){side.x, side.y, 0, 0};
		wlr_scene_node_set_position(&c->border[i]->node, part.x - x, part.y - y);
		wlr_scene_rect_set_size(c->border[i], part.width, part.height);
	}

	client_get_clip(c, &clip);
	wlr_scene_subsurface_tree_set_clip(&c->image_capture_tree->node, &clip);
	if (c->snapshot)
		return;
	if (!wlr_box_intersection(&inner, &in, &vis)) {
		/* an empty clip box would disable clipping */
		wlr_scene_node_set_enabled(&c->scene_surface->node, 0);
		return;
	}
	wlr_scene_node_set_enabled(&c->scene_surface->node, 1);
	clip.x += inner.x - in.x;
	clip.y += inner.y - in.y;
	clip.width = inner.width;
	clip.height = inner.height;
	wlr_scene_subsurface_tree_set_clip(&c->scene_surface->node, &clip);
}

/* Where a window is on the normal screen right now, animations included.
 * Returns 0 if it is on a workspace that can't be seen */
int
shownbox(Client *c, struct wlr_box *box, int *clipped)
{
	Monitor *m = c->mon;
	struct wlr_box part;
	double view = springvalue(&m->wsview);
	double offy = springvalue(&c->offy);
	/* between workspaces, on its own or with all of them */
	int moving = springactive(&m->wsview) || springactive(&c->offy);
	double away = c->ws - view;
	int visible;

	*box = (struct wlr_box){
		.x = c->current.x + (int)lround(springvalue(&c->offx)),
		.y = c->current.y + (int)lround(offy + away * m->m.height),
		.width = MAX(c->current.width + (int)lround(springvalue(&c->offw)),
				1 + 2 * (int)c->bw),
		.height = MAX(c->current.height + (int)lround(springvalue(&c->offh)),
				1 + 2 * (int)c->bw),
	};
	visible = moving ? fabs(away + offy / m->m.height) < 1 : VISIBLEON(c, m);
	*clipped = moving || isscrolled(c)
			|| (c->isfullscreen && !c->isfloating);
	if (visible && *clipped)
		visible = wlr_box_intersection(&part, box, &m->m);
	return visible;
}

/* A copy is drawn in place of the window while its size changes */
int
mirrored(Client *c)
{
	return c->openstart || animresizing(c);
}

/* Puts a window where it is shown now, animations included */
void
placeclient(Client *c)
{
	Monitor *m = c->mon;
	struct wlr_box box;
	int visible, clipped;

	if (!m || client_is_unmanaged(c) || !c->scene || wlr_box_empty(&c->current))
		return;

	/* copies are made from the whole window */
	if (c == dragged || overviewactive(m) || mirrored(c)) {
		cutclient(c, c->current.x, c->current.y, NULL);
		wlr_scene_node_set_enabled(&c->scene->node, 0);
		return;
	}

	visible = shownbox(c, &box, &clipped);
	if (m->wlr_output->enabled)
		wlr_scene_node_set_enabled(&c->scene->node, visible && c->shown);
	cutclient(c, box.x, box.y, clipped ? &m->m : NULL);
}
