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

/* The radii of whole that are left on part, a piece of it: cut corners are square */
struct fx_corner_radii
fitcorners(int tl, int tr, int br, int bl, const struct wlr_box *whole,
		const struct wlr_box *part)
{
	int left = part->x == whole->x, top = part->y == whole->y;
	int right = part->x + part->width == whole->x + whole->width;
	int bottom = part->y + part->height == whole->y + whole->height;

	return corner_radii_new(top && left ? tl : 0, top && right ? tr : 0,
			bottom && right ? br : 0, bottom && left ? bl : 0);
}

int
cornerradius(Client *c)
{
	if (c->isfullscreen)
		return 0;
	if (c->deco.radius >= 0)
		return c->deco.radius;
	if (cornerfloatingonly && !c->isfloating)
		return 0;
	return cornerradiusopt;
}

/* Creates the shadow and blur of a window, or drops them when turned off */
void
effectnodes(Client *c)
{
	int wantshadow = c->deco.shadow >= 0 ? c->deco.shadow : shadows;
	/* rules can only take blur away: decoration {} turns it on */
	int wantblur = blur && c->deco.blur;

	if (wantshadow && !c->shadow) {
		c->shadow = wlr_scene_shadow_create(c->scene, 0, 0, 0, 1, shadowcolor);
	} else if (!wantshadow && c->shadow) {
		wlr_scene_node_destroy(&c->shadow->node);
		c->shadow = NULL;
	}
	if (wantblur && !c->blur) {
		c->blur = wlr_scene_blur_create(c->scene, 0, 0);
	} else if (!wantblur && c->blur) {
		wlr_scene_node_destroy(&c->blur->node);
		c->blur = NULL;
	}
	/* from the bottom: blur, shadow, content, border */
	if (c->shadow)
		wlr_scene_node_lower_to_bottom(&c->shadow->node);
	if (c->blur)
		wlr_scene_node_lower_to_bottom(&c->blur->node);
}

/* Sets the opacity, and rounds the buffers that reach the corners of the window */
static void
roundbuffer(struct wlr_scene_buffer *buffer, int sx, int sy, void *data)
{
	Client *c = data;
	int r = cornerradius(c), bw = (int)c->bw;
	struct wlr_box in = {bw, bw, c->current.width - 2 * bw,
		c->current.height - 2 * bw};
	struct wlr_box part = {sx, sy, buffer->dst_width, buffer->dst_height};

	struct fx_corner_radii corners = fitcorners(r, r, r, r, &in, &part);
	double alpha = 1;

	/* only touch corners to round them, or to square them again */
	if (!fx_corner_radii_is_empty(&corners)
			|| !fx_corner_radii_is_empty(&buffer->corners))
		wlr_scene_buffer_set_corner_radii(buffer, corners);
	if (!c->isfullscreen) {
		if (opacityon)
			alpha = c->isactive ? activeopacity : inactiveopacity;
		if (c->deco.opacity >= 0)
			alpha = c->deco.opacity;
		/* a held tiled window shows where it would land */
		if (c == dragged && !c->isfloating)
			alpha *= 0.75;
	}
	wlr_scene_buffer_set_opacity(buffer, (float)alpha);
}

void
roundclient(Client *c)
{
	if (!client_is_unmanaged(c) && !wlr_box_empty(&c->current))
		wlr_scene_node_for_each_buffer(&c->scene_surface->node, roundbuffer, c);
}

/* Draws the frame of a window: its border, shadow and blur, s times as big.
 * whole is where the window is and vis the part of it to show. The nodes are
 * placed relative to ox, oy. Real windows and their copies both come here */
void
drawframe(Client *c, struct wlr_scene_rect *border,
		struct wlr_scene_shadow *shadow, struct wlr_scene_blur *bl,
		const struct wlr_box *whole, const struct wlr_box *vis,
		int ox, int oy, double s, float alpha)
{
	int t = (int)lround(c->bw * s);
	int radius = (int)lround(cornerradius(c) * s);
	int outer = radius ? radius + t : 0;
	int sigma = MAX((int)lround(shadowsoftness * s), 1);
	int grow = sigma + (int)lround(shadowspread * s);
	int dx = (int)lround(shadowx * s), dy = (int)lround(shadowy * s);
	const float *shade = c->isactive ? shadowcolor : shadowinactive;
	struct wlr_box in = {whole->x + t, whole->y + t,
		whole->width - 2 * t, whole->height - 2 * t};
	struct fx_corner_radii corners = fitcorners(outer, outer, outer, outer,
			whole, vis);
	struct wlr_box inner;
	float color[4];
	int i, visible;

	wlr_scene_node_set_enabled(&border->node, t > 0);
	wlr_scene_node_set_position(&border->node, vis->x - ox, vis->y - oy);
	wlr_scene_rect_set_size(border, vis->width, vis->height);
	if (!fx_corner_radii_is_empty(&corners)
			|| !fx_corner_radii_is_empty(&border->corners))
		wlr_scene_rect_set_corner_radii(border, corners);
	wlr_scene_rect_set_clipped_region(border, (struct clipped_region){
			.area = {in.x - vis->x, in.y - vis->y, in.width, in.height},
			.corners = fitcorners(radius, radius, radius, radius, whole, vis)});

	if (shadow) {
		/* a shadow can't be cut, so with more outputs a window that is partly
		 * shown has none, unless it is being dragged */
		wlr_scene_node_set_enabled(&shadow->node, !c->isfullscreen
				&& (c->isfloating || !shadowfloatingonly
				|| c->deco.shadow == 1)
				&& (c == dragged || wlr_box_equal(vis, whole)
				|| (!wlr_box_empty(vis) && wl_list_length(&mons) == 1)));
		for (i = 0; i < 4; i++)
			color[i] = shade[i] * alpha; /* premultiplied */
		wlr_scene_node_set_position(&shadow->node,
				whole->x - ox + dx - grow, whole->y - oy + dy - grow);
		wlr_scene_shadow_set_size(shadow, whole->width + 2 * grow,
				whole->height + 2 * grow);
		wlr_scene_shadow_set_corner_radius(shadow,
				outer ? outer + grow - sigma : 0);
		wlr_scene_shadow_set_blur_sigma(shadow, (float)sigma);
		wlr_scene_shadow_set_color(shadow, color);
		/* an empty area cuts nothing out */
		wlr_scene_shadow_set_clipped_region(shadow, (struct clipped_region){
				.area = {grow - dx, grow - dy,
					shadowbehind ? 0 : whole->width,
					shadowbehind ? 0 : whole->height},
				.corners = corner_radii_all(outer)});
	}

	if (!bl)
		return;
	visible = wlr_box_intersection(&inner, &in, vis);
	wlr_scene_node_set_enabled(&bl->node, !c->isfullscreen && visible);
	if (!visible)
		return;
	wlr_scene_node_set_position(&bl->node, inner.x - ox, inner.y - oy);
	wlr_scene_blur_set_size(bl, inner.width, inner.height);
	wlr_scene_blur_set_corner_radii(bl,
			fitcorners(radius, radius, radius, radius, &in, &inner));
	wlr_scene_blur_set_alpha(bl, alpha);
	/* tiled windows use the cached blur, which is much cheaper */
	wlr_scene_blur_set_should_only_blur_bottom_layer(bl,
			!c->isfloating && c != dragged);
}

static void
layerbuffer(struct wlr_scene_buffer *buffer, int sx, int sy, void *data)
{
	LayerSurface *l = data;
	struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(buffer);

	if (l->deco.opacity >= 0)
		wlr_scene_buffer_set_opacity(buffer, l->deco.opacity);
	/* no blur where the surface is fully transparent */
	if (l->blur && ss && ss->surface == l->layer_surface->surface)
		wlr_scene_blur_set_transparency_mask_source(l->blur, buffer);
}

/* Applies the layer-rule of a layer surface */
void
decoratelayer(LayerSurface *l)
{
	int want = blur && l->deco.blur == 1;

	if (want && !l->blur) {
		l->blur = wlr_scene_blur_create(l->scene, 0, 0);
		wlr_scene_node_lower_to_bottom(&l->blur->node);
	} else if (!want && l->blur) {
		wlr_scene_node_destroy(&l->blur->node);
		l->blur = NULL;
	}
	if (l->blur)
		wlr_scene_blur_set_size(l->blur,
				l->layer_surface->surface->current.width,
				l->layer_surface->surface->current.height);
	wlr_scene_node_for_each_buffer(&l->scene->node, layerbuffer, l);
}

/* The visible part of a window at x, y. bounds is NULL to show all of it */
static void
cutclient(Client *c, int x, int y, const struct wlr_box *bounds)
{
	struct wlr_box clip, whole = {x, y, c->current.width, c->current.height};
	struct wlr_box vis = whole, inner, in = {
		x + (int)c->bw, y + (int)c->bw,
		c->current.width - 2 * (int)c->bw, c->current.height - 2 * (int)c->bw};
	int bw = (int)c->bw;

	if (bounds && !wlr_box_intersection(&vis, &whole, bounds))
		vis = (struct wlr_box){x, y, 0, 0};

	wlr_scene_node_set_position(&c->scene->node, x, y);
	wlr_scene_node_set_position(&c->scene_surface->node, bw, bw);
	drawframe(c, c->border, c->shadow, c->blur, &whole, &vis, x, y, 1, 1);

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
	roundclient(c);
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
	int moving = m->swiping || springactive(&m->wsview)
			|| springactive(&c->offy);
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

/* Shows all of a window at x, y */
void
holdclient(Client *c, int x, int y)
{
	wlr_scene_node_set_enabled(&c->scene->node, 1);
	cutclient(c, x, y, NULL);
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

	/* held by the pointer: it stays where the drag has it */
	if (c == dragged && c->scene->node.parent == layers[LyrOverlay]) {
		holdclient(c, c->scene->node.x, c->scene->node.y);
		return;
	}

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
