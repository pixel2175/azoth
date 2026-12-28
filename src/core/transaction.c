/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void transactionapply(void);
static void transactioncheck(void *data);

static int transaction_waiting;

struct wlr_scene_node *
snapshot(struct wlr_scene_node *node, struct wlr_scene_tree *parent, void *data)
{
	/* Copy the visible part of a scene graph subtree, keeping references to
	 * the buffers so that they can be shown after the client changes them */
	struct wlr_scene_node *child, *copy;
	struct wlr_scene_tree *tree;
	struct wlr_scene_rect *srect, *rect;
	struct wlr_scene_shadow *sshadow, *shadow;
	struct wlr_scene_blur *sblur, *bl;
	struct wlr_scene_buffer *src, *buffer;

	if (!node->enabled)
		return NULL;

	switch (node->type) {
	case WLR_SCENE_NODE_TREE:
		tree = wlr_scene_tree_create(parent);
		wl_list_for_each(child, &wlr_scene_tree_from_node(node)->children, link)
			snapshot(child, tree, data);
		copy = &tree->node;
		break;
	case WLR_SCENE_NODE_RECT:
		srect = wlr_scene_rect_from_node(node);
		rect = wlr_scene_rect_create(parent, srect->width, srect->height, srect->color);
		wlr_scene_rect_set_corner_radii(rect, srect->corners);
		wlr_scene_rect_set_clipped_region(rect, srect->clipped_region);
		copy = &rect->node;
		break;
	case WLR_SCENE_NODE_SHADOW:
		sshadow = wlr_scene_shadow_from_node(node);
		shadow = wlr_scene_shadow_create(parent, sshadow->width, sshadow->height,
				sshadow->corner_radius, sshadow->blur_sigma, sshadow->color);
		wlr_scene_shadow_set_clipped_region(shadow, sshadow->clipped_region);
		copy = &shadow->node;
		break;
	case WLR_SCENE_NODE_BLUR:
		sblur = wlr_scene_blur_from_node(node);
		bl = wlr_scene_blur_create(parent, sblur->width, sblur->height);
		wlr_scene_blur_set_corner_radii(bl, sblur->corners);
		wlr_scene_blur_set_should_only_blur_bottom_layer(bl,
				sblur->should_only_blur_bottom_layer);
		wlr_scene_blur_set_alpha(bl, sblur->alpha);
		copy = &bl->node;
		break;
	case WLR_SCENE_NODE_BUFFER:
		src = wlr_scene_buffer_from_node(node);
		buffer = wlr_scene_buffer_create(parent, NULL);
		wlr_scene_buffer_set_dest_size(buffer, src->dst_width, src->dst_height);
		wlr_scene_buffer_set_opaque_region(buffer, &src->opaque_region);
		wlr_scene_buffer_set_opacity(buffer, src->opacity);
		wlr_scene_buffer_set_filter_mode(buffer, src->filter_mode);
		wlr_scene_buffer_set_transfer_function(buffer, src->transfer_function);
		wlr_scene_buffer_set_primaries(buffer, src->primaries);
		wlr_scene_buffer_set_color_encoding(buffer, src->color_encoding);
		wlr_scene_buffer_set_color_range(buffer, src->color_range);
		wlr_scene_buffer_set_source_box(buffer, &src->src_box);
		wlr_scene_buffer_set_transform(buffer, src->transform);
		wlr_scene_buffer_set_corner_radii(buffer, src->corners);
		wlr_scene_buffer_set_buffer(buffer, src->buffer);
		copy = &buffer->node;
		break;
	default:
		return NULL;
	}

	copy->data = data;
	wlr_scene_node_set_position(copy, node->x, node->y);
	if (node->parent == parent)
		wlr_scene_node_place_above(copy, node);
	return copy;
}

void
transactionapply(void)
{
	struct wlr_scene_node **ghost;
	Client *c, *p;
	Monitor *m;

	wl_event_source_timer_update(transaction_timer, 0);
	transaction_waiting = 0;

	wl_array_for_each(ghost, &ghosts)
		wlr_scene_node_destroy(*ghost);
	ghosts.size = 0;

	wl_list_for_each(c, &clients, link) {
		if (c->resize_serial)
			c->late_serial = c->resize_serial;
		c->resize_serial = 0;
		if (!c->mon)
			continue;
		applygeom(c);
		if (!c->shown && VISIBLEON(c, c->mon) && !wlr_box_empty(&c->current)) {
			c->shown = 1;
			animstart(c);
		}
		placeclient(c);
	}

	wl_list_for_each(m, &mons, link) {
		/* floating windows may have been moved above it */
		if ((c = focustop(m)) && c->isfullscreen)
			wlr_scene_node_raise_to_top(&c->scene->node);
		if (m->wlr_output->enabled)
			wlr_scene_node_set_enabled(&m->fullscreen_bg->node,
					!overviewactive(m) && !springactive(&m->wsview)
					&& !m->swiping
					&& (c = focustop(m)) && !animresizing(c) && (c->isfullscreen
					|| ((p = client_get_parent(c)) && p->isfullscreen)));
	}

	/* the steps of a held key that came in meanwhile */
	wl_list_for_each(m, &mons, link) {
		if (m->rearrange) {
			m->rearrange = 0;
			arrange(m);
		}
	}

	motionnotify(0, NULL, 0, 0, 0, 0);
	checkidleinhibitor(NULL);
}

void
transactioncheck(void *data)
{
	Client *c;

	transaction_idle = NULL;

	/* Hidden clients don't have to redraw before the layout is shown */
	wl_list_for_each(c, &clients, link) {
		if (c->resize_serial && VISIBLEON(c, c->mon) && c->mon->wlr_output->enabled) {
			if (!transaction_waiting) {
				/* Don't restart the timer on updates of the pending
				 * layout, so the delay is bounded */
				wl_event_source_timer_update(transaction_timer, TRANSACTION_TIMEOUT);
				transaction_waiting = 1;
			}
			return;
		}
	}

	transactionapply();
}

void
transactioncommit(Client *c, int ready)
{
	if (c->resize_serial && ready) {
		c->resize_serial = 0;
		transactionschedule();
	} else if (c->snapshot) {
		/* This buffer is not shown, let the client draw again */
		client_send_frame_done(c);
	}
}

void
transactionschedule(void)
{
	if (!transaction_idle)
		transaction_idle = wl_event_loop_add_idle(event_loop, transactioncheck, NULL);
}

int
transactiontimeout(void *data)
{
	transactionapply();
	return 0;
}
