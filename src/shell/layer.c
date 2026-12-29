/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void arrangelayer(Monitor *m, struct wl_list *list, struct wlr_box *usable_area, int exclusive);
static void commitlayersurfacenotify(struct wl_listener *listener, void *data);
static void destroylayersurfacenotify(struct wl_listener *listener, void *data);
static void unmaplayersurfacenotify(struct wl_listener *listener, void *data);

/* Map from ZWLR_LAYER_SHELL_* constants to Lyr* enum */
static const int layermap[] = { LyrBg, LyrBottom, LyrTop, LyrOverlay };

void
arrangelayer(Monitor *m, struct wl_list *list, struct wlr_box *usable_area, int exclusive)
{
	LayerSurface *l;
	struct wlr_box full_area = m->m;

	wl_list_for_each(l, list, link) {
		struct wlr_layer_surface_v1 *layer_surface = l->layer_surface;

		if (!layer_surface->initialized)
			continue;

		if (exclusive != (layer_surface->current.exclusive_zone > 0))
			continue;

		wlr_scene_layer_surface_v1_configure(l->scene_layer, &full_area, usable_area);
		wlr_scene_node_set_position(&l->popups->node, l->scene->node.x, l->scene->node.y);
	}
}

/* Whether it stays behind the workspaces. As in niri, only for wallpapers:
 * background surfaces that ignore exclusive zones */
int
inbackdrop(LayerSurface *l)
{
	struct wlr_layer_surface_v1 *s = l->layer_surface;
	const LayerRule *r;
	int backdrop = 0;

	if (s->current.layer != ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND
			|| s->current.exclusive_zone != -1)
		return 0;
	/* the last rule that matches and says something wins */
	for (r = layerrules; r < layerrules + nlayerrules; r++)
		if (r->backdrop >= 0 && (!r->ns || (s->namespace
				&& !regexec(r->ns, s->namespace, 0, NULL, 0))))
			backdrop = r->backdrop;
	return backdrop;
}

/* Puts the surface in the scene layer it belongs to */
void
placelayer(LayerSurface *l)
{
	struct wlr_scene_tree *tree = layers[inbackdrop(l) ? LyrBackdrop
			: layermap[l->layer_surface->current.layer]];

	if (tree != l->scene->node.parent)
		wlr_scene_node_reparent(&l->scene->node, tree);
}

void
arrangelayers(Monitor *m)
{
	int i;
	struct wlr_box usable_area = m->m;
	LayerSurface *l;
	uint32_t layers_above_shell[] = {
		ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
		ZWLR_LAYER_SHELL_V1_LAYER_TOP,
	};
	if (!m->wlr_output->enabled)
		return;

	/* Arrange exclusive surfaces from top->bottom */
	for (i = 3; i >= 0; i--)
		arrangelayer(m, &m->layers[i], &usable_area, 1);

	if (!wlr_box_equal(&usable_area, &m->w)) {
		m->w = usable_area;
		arrange(m);
	}

	/* Arrange non-exclusive surfaces from top->bottom */
	for (i = 3; i >= 0; i--)
		arrangelayer(m, &m->layers[i], &usable_area, 0);

	/* Find topmost keyboard interactive layer that has indicated it wants
	 * exclusive access to the keyboard, if such a layer exists */
	for (i = 0; i < (int)LENGTH(layers_above_shell); i++) {
		wl_list_for_each_reverse(l, &m->layers[layers_above_shell[i]], link) {
			if (locked ||
					l->layer_surface->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE ||
					!l->mapped)
				continue;
			focusclient(NULL, l, 0);
			return;
		}
	}
}

void
commitlayersurfacenotify(struct wl_listener *listener, void *data)
{
	LayerSurface *l = wl_container_of(listener, l, surface_commit);
	struct wlr_layer_surface_v1 *layer_surface = l->layer_surface;
	struct wlr_scene_tree *scene_layer = layers[layermap[layer_surface->current.layer]];
	struct wlr_layer_surface_v1_state old_state;

	if (l->layer_surface->initial_commit) {
		client_set_scale(layer_surface->surface, l->mon->wlr_output->scale);

		/* Temporarily set the layer's current state to pending
		 * so that we can easily arrange it */
		old_state = l->layer_surface->current;
		l->layer_surface->current = l->layer_surface->pending;
		arrangelayers(l->mon);
		l->layer_surface->current = old_state;
		return;
	}

	/* the cached blur of the wallpaper is out of date */
	if (l->mon->bgblur
			&& (layer_surface->surface->current.committed & WLR_SURFACE_STATE_BUFFER)
			&& (scene_layer == layers[LyrBg]
			|| l->scene->node.parent == layers[LyrBg]
			|| l->scene->node.parent == layers[LyrBackdrop]))
		wlr_scene_optimized_blur_mark_dirty(l->mon->bgblur);

	if (layer_surface->current.committed == 0 && l->mapped == layer_surface->surface->mapped) {
		decoratelayer(l);
		return;
	}
	l->mapped = layer_surface->surface->mapped;
	wlr_scene_node_set_enabled(&l->scene->node, l->mapped);

	placelayer(l);
	/* the popups are never in the backdrop, so they tell the layer changed */
	if (l->popups->node.parent != (layer_surface->current.layer
			< ZWLR_LAYER_SHELL_V1_LAYER_TOP ? layers[LyrTop] : scene_layer)) {
		wl_list_remove(&l->link);
		wl_list_insert(&l->mon->layers[layer_surface->current.layer], &l->link);
		wlr_scene_node_reparent(&l->popups->node, (layer_surface->current.layer
				< ZWLR_LAYER_SHELL_V1_LAYER_TOP ? layers[LyrTop] : scene_layer));
	}

	arrangelayers(l->mon);
	decoratelayer(l);
	redraw(l->mon); /* the overview shows a copy */
	/* A layer surface that no longer wants the keyboard gives it back */
	if (layer_surface->surface == seat->keyboard_state.focused_surface
			&& !layer_surface->current.keyboard_interactive)
		focusclient(focustop(selmon), NULL, 1);
	/* Give pointer focus to a surface mapped under the cursor without waiting
	 * for the cursor to move, once the scene graph has handled this commit */
	wl_event_loop_add_idle(event_loop, refocuspointer, NULL);
}

void
createlayersurface(struct wl_listener *listener, void *data)
{
	struct wlr_layer_surface_v1 *layer_surface = data;
	LayerSurface *l;
	struct wlr_surface *surface = layer_surface->surface;
	struct wlr_scene_tree *scene_layer = layers[layermap[layer_surface->pending.layer]];

	if (!layer_surface->output
			&& !(layer_surface->output = selmon ? selmon->wlr_output : NULL)) {
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}

	l = layer_surface->data = ecalloc(1, sizeof(*l));
	l->type = LayerShell;
	LISTEN(&surface->events.unmap, &l->unmap, unmaplayersurfacenotify);
	LISTEN(&layer_surface->events.destroy, &l->destroy, destroylayersurfacenotify);

	l->layer_surface = layer_surface;
	layerdeco(&l->deco, layer_surface->namespace);
	l->mon = layer_surface->output->data;
	l->scene_layer = wlr_scene_layer_surface_v1_create(scene_layer, layer_surface);
	/* after the scene graph's listener, which resets the opacity */
	LISTEN(&surface->events.commit, &l->surface_commit, commitlayersurfacenotify);
	l->scene = l->scene_layer->tree;
	l->popups = surface->data = wlr_scene_tree_create(layer_surface->current.layer
			< ZWLR_LAYER_SHELL_V1_LAYER_TOP ? layers[LyrTop] : scene_layer);
	l->scene->node.data = l->popups->node.data = l;

	wl_list_insert(&l->mon->layers[layer_surface->pending.layer],&l->link);
	wlr_surface_send_enter(surface, layer_surface->output);
}

void
destroylayersurfacenotify(struct wl_listener *listener, void *data)
{
	LayerSurface *l = wl_container_of(listener, l, destroy);

	wl_list_remove(&l->link);
	wl_list_remove(&l->destroy.link);
	wl_list_remove(&l->unmap.link);
	wl_list_remove(&l->surface_commit.link);
	wlr_scene_node_destroy(&l->scene->node);
	wlr_scene_node_destroy(&l->popups->node);
	/* The wl_surface can outlive its role, e.g. with an idle inhibitor */
	l->layer_surface->surface->data = NULL;
	free(l);
}

void
unmaplayersurfacenotify(struct wl_listener *listener, void *data)
{
	LayerSurface *l = wl_container_of(listener, l, unmap);
	struct wl_list *prev = l->link.prev;

	l->mapped = 0;
	wlr_scene_node_set_enabled(&l->scene->node, 0);
	/* Arrange the others without this surface: wlroots forgets its configures
	 * right after unmapping it, so it couldn't acknowledge one sent now */
	wl_list_remove(&l->link);
	if (l->layer_surface->output && (l->mon = l->layer_surface->output->data))
		arrangelayers(l->mon);
	wl_list_insert(prev, &l->link);
	if (l->layer_surface->output && l->mon && l->mon->bgblur)
		wlr_scene_optimized_blur_mark_dirty(l->mon->bgblur);
	if (l->layer_surface->surface == seat->keyboard_state.focused_surface)
		focusclient(focustop(selmon), NULL, 1);
	motionnotify(0, NULL, 0, 0, 0, 0);
}
