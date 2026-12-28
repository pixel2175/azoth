/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"
#include <wlr/util/transform.h>

#define WSGAP 0.1 /* space between workspaces, in output heights */

/* Draws a scaled copy of a scene graph node at x, y (layout coordinates of the
 * node's parent origin after scaling), cut to clip. The node itself may be
 * disabled, its disabled children are left out */
static void
clonechild(struct wlr_scene_node *node, struct wlr_scene_tree *dst,
		double x, double y, double nx, double ny, double sx, double sy,
		float alpha, const struct wlr_box *clip)
{
	struct wlr_scene_node *child;
	struct wlr_scene_rect *rect;
	struct wlr_scene_buffer *src, *buffer;
	struct wlr_scene_surface *ss;
	struct wlr_buffer *wb;
	struct wlr_box box, part;
	struct wlr_fbox crop, full;
	float color[4];
	int w, h, i, bw, bh;

	if (node->type == WLR_SCENE_NODE_TREE) {
		wl_list_for_each(child, &wlr_scene_tree_from_node(node)->children, link)
			if (child->enabled)
				clonechild(child, dst, x, y, nx + child->x, ny + child->y,
						sx, sy, alpha, clip);
		return;
	}

	if (node->type == WLR_SCENE_NODE_RECT) {
		rect = wlr_scene_rect_from_node(node);
		w = rect->width;
		h = rect->height;
		src = NULL;
		wb = NULL;
	} else {
		src = wlr_scene_buffer_from_node(node);
		wb = src->buffer;
		if ((ss = wlr_scene_surface_try_from_buffer(src)) && ss->surface->buffer)
			wb = &ss->surface->buffer->base;
		if (!wb)
			return;
		w = src->dst_width;
		h = src->dst_height;
		if (!w || !h) {
			w = wb->width;
			h = wb->height;
		}
		rect = NULL;
	}

	/* round the edges, not the sizes, so that neighbors stay joined */
	box.x = (int)lround(x + nx * sx);
	box.y = (int)lround(y + ny * sy);
	box.width = (int)lround(x + (nx + w) * sx) - box.x;
	box.height = (int)lround(y + (ny + h) * sy) - box.y;
	if (wlr_box_empty(&box) || !wlr_box_intersection(&part, &box, clip))
		return;

	if (rect) {
		for (i = 0; i < 4; i++)
			color[i] = rect->color[i] * alpha; /* premultiplied */
		rect = wlr_scene_rect_create(dst, part.width, part.height, color);
		wlr_scene_node_set_position(&rect->node, part.x, part.y);
		return;
	}

	/* crop the source the same way, in the orientation shown on screen */
	bw = wb->width;
	bh = wb->height;
	if (src->transform & WL_OUTPUT_TRANSFORM_90) {
		bw = wb->height;
		bh = wb->width;
	}
	full = src->src_box;
	if (wlr_fbox_empty(&full))
		full = (struct wlr_fbox){0, 0, wb->width, wb->height};
	wlr_fbox_transform(&full, &full, src->transform, wb->width, wb->height);
	crop.x = full.x + full.width * (part.x - box.x) / box.width;
	crop.y = full.y + full.height * (part.y - box.y) / box.height;
	crop.width = full.width * part.width / box.width;
	crop.height = full.height * part.height / box.height;
	wlr_fbox_transform(&crop, &crop, wlr_output_transform_invert(src->transform), bw, bh);

	buffer = wlr_scene_buffer_create(dst, wb);
	wlr_scene_buffer_set_source_box(buffer, &crop);
	wlr_scene_buffer_set_dest_size(buffer, part.width, part.height);
	wlr_scene_buffer_set_transform(buffer, src->transform);
	wlr_scene_buffer_set_opacity(buffer, src->opacity * alpha);
	wlr_scene_node_set_position(&buffer->node, part.x, part.y);
}

void
clonenode(struct wlr_scene_node *node, struct wlr_scene_tree *dst,
		double x, double y, double scale, float alpha, const struct wlr_box *clip)
{
	clonechild(node, dst, x, y, 0, 0, scale, scale, alpha, clip);
}

/* Draws a window stretched to w by h at x, y, its border s times as thick */
static void
drawwindow(Client *c, struct wlr_scene_tree *tree, double x, double y,
		double w, double h, double s, float alpha, const struct wlr_box *clip)
{
	struct wlr_scene_node *content = c->snapshot ? c->snapshot : &c->scene_surface->node;
	int iw = c->current.width - 2 * (int)c->bw;
	int ih = c->current.height - 2 * (int)c->bw;
	double bw = c->bw * s;
	struct wlr_box part, sides[4];
	struct wlr_scene_rect *rect;
	float color[4];
	int i, j, x1, y1, x2, y2, t;

	if (iw <= 0 || ih <= 0)
		return;
	clonechild(content, tree, x + bw, y + bw, 0, 0,
			MAX(w - 2 * bw, 0) / iw, MAX(h - 2 * bw, 0) / ih, alpha, clip);

	x1 = (int)lround(x);
	y1 = (int)lround(y);
	x2 = (int)lround(x + w);
	y2 = (int)lround(y + h);
	t = (int)lround(bw);
	sides[0] = (struct wlr_box){x1, y1, x2 - x1, t};
	sides[1] = (struct wlr_box){x1, y2 - t, x2 - x1, t};
	sides[2] = (struct wlr_box){x1, y1 + t, t, y2 - y1 - 2 * t};
	sides[3] = (struct wlr_box){x2 - t, y1 + t, t, y2 - y1 - 2 * t};
	for (i = 0; i < 4; i++) {
		if (!wlr_box_intersection(&part, &sides[i], clip))
			continue;
		for (j = 0; j < 4; j++)
			color[j] = c->border[i]->color[j] * alpha; /* premultiplied */
		rect = wlr_scene_rect_create(tree, part.width, part.height, color);
		wlr_scene_node_set_position(&rect->node, part.x, part.y);
	}
}

/* The transform from a point on workspace ws to the screen */
void
wsorigin(Monitor *m, int ws, double *x, double *y, double *scale)
{
	double p = springvalue(&m->zoom);
	double s = 1 - p * (1 - overview_zoom);
	double step = m->m.height * (1 + WSGAP * p);

	*scale = s;
	*x = m->m.x + m->m.width / 2.0 * (1 - s);
	*y = m->m.y + m->m.height / 2.0 * (1 - s)
			+ (ws - springvalue(&m->wsview)) * step * s;
}

/* Where a window is in the overview */
struct wlr_box
overviewbox(Client *c)
{
	double x, y, s;
	Monitor *m = c->mon;

	wsorigin(m, c->ws, &x, &y, &s);
	return (struct wlr_box){
		.x = (int)lround(x + (c->current.x - m->m.x + springvalue(&c->offx)) * s),
		.y = (int)lround(y + (c->current.y - m->m.y + springvalue(&c->offy)) * s),
		.width = (int)lround((c->current.width + springvalue(&c->offw)) * s),
		.height = (int)lround((c->current.height + springvalue(&c->offh)) * s),
	};
}

int
level(Client *c)
{
	return c->isfullscreen ? 2 : c->isfloating ? 1 : 0;
}

static void
drawclient(Client *c, struct wlr_scene_tree *tree)
{
	struct wlr_box box = overviewbox(c);
	double x, y, z, p = openprogress(c), grow = 0.7 + 0.3 * p;

	wsorigin(c->mon, c->ws, &x, &y, &z);
	drawwindow(c, tree, box.x + box.width * (1 - grow) / 2,
			box.y + box.height * (1 - grow) / 2,
			box.width * grow, box.height * grow, z * grow,
			(float)MIN(MAX(p, 0), 1), &c->mon->m);
}

void
overviewdraw(Monitor *m)
{
	Client *c;
	LayerSurface *l;
	struct wlr_scene_node *node, *tmp;
	struct wlr_box ws, part;
	struct wlr_scene_rect *rect;
	double x, y, s;
	int i, n, lvl;

	m->dirty = 0;
	wl_list_for_each_safe(node, tmp, &m->ovtree->children, link)
		wlr_scene_node_destroy(node);

	/* opening and resizing animations, in the layer of the window */
	wl_list_for_each(c, &clients, link) {
		struct wlr_box box;
		double p, z;
		int clipped;

		if (c->mon != m)
			continue;
		if (c->mirror) {
			wlr_scene_node_destroy(&c->mirror->node);
			c->mirror = NULL;
		}
		if (!mirrored(c) || !c->shown || c == dragged || overviewactive(m)
				|| wlr_box_empty(&c->current) || !shownbox(c, &box, &clipped))
			continue;
		c->mirror = wlr_scene_tree_create(c->scene->node.parent);
		wlr_scene_node_place_above(&c->mirror->node, &c->scene->node);
		p = openprogress(c);
		z = 0.7 + 0.3 * p;
		drawwindow(c, c->mirror, box.x + box.width * (1 - z) / 2,
				box.y + box.height * (1 - z) / 2,
				box.width * z, box.height * z, z, (float)MIN(MAX(p, 0), 1), &m->m);
	}

	if (!overviewactive(m))
		return;

	rect = wlr_scene_rect_create(m->ovtree, m->m.width, m->m.height, overview_backdrop);
	wlr_scene_node_set_position(&rect->node, m->m.x, m->m.y);

	/* wallpapers that stay still behind all of them */
	wl_list_for_each(l, &m->layers[0], link)
		if (l->mapped && inbackdrop(l))
			clonenode(&l->scene->node, m->ovtree,
					l->scene->node.x, l->scene->node.y, 1, 1, &m->m);

	n = workspacecount(m);
	for (i = 0; i < n; i++) {
		wsorigin(m, i, &x, &y, &s);
		ws = (struct wlr_box){(int)lround(x), (int)lround(y),
			(int)lround(m->m.width * s), (int)lround(m->m.height * s)};
		if (ws.y >= m->m.y + m->m.height || ws.y + ws.height <= m->m.y)
			continue;
		if (wlr_box_intersection(&part, &ws, &m->m)) {
			rect = wlr_scene_rect_create(m->ovtree, part.width, part.height, rootcolor);
			wlr_scene_node_set_position(&rect->node, part.x, part.y);
		}
		/* wallpapers: background and bottom layer surfaces */
		for (lvl = 0; lvl < 2 && wlr_box_intersection(&part, &ws, &m->m); lvl++)
			wl_list_for_each(l, &m->layers[lvl], link)
				if (l->mapped && !inbackdrop(l))
					clonenode(&l->scene->node, m->ovtree,
							x + (l->scene->node.x - m->m.x) * s,
							y + (l->scene->node.y - m->m.y) * s, s, 1, &part);
		for (lvl = 0; lvl < 3; lvl++) {
			/* least recently focused first */
			wl_list_for_each_reverse(c, &fstack, flink)
				if (c->mon == m && c->ws == i && level(c) == lvl && c != dragged
						&& !wlr_box_empty(&c->current))
					drawclient(c, m->ovtree);
		}
		animdrawclosing(m, i, m->ovtree);
	}
}
