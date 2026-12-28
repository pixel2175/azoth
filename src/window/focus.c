/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"
#include "../input/ime.h"

void
focusclient(Client *c, LayerSurface *l, int lift)
{
	struct wlr_surface *surface, *old = seat->keyboard_state.focused_surface;
	int unused_lx, unused_ly, old_client_type;
	Client *old_c = NULL;
	LayerSurface *old_l = NULL;

	if (locked)
		return;

	/* Raise client in stacking order if requested */
	if (c && lift)
		wlr_scene_node_raise_to_top(&c->scene->node);

	if (c && client_surface(c) == old)
		return;

	if ((old_client_type = toplevel_from_wlr_surface(old, &old_c, &old_l)) == XDGShell) {
		struct wlr_xdg_popup *popup, *tmp;
		wl_list_for_each_safe(popup, tmp, &old_c->surface.xdg->popups, link)
			wlr_xdg_popup_destroy(popup);
	}

	/* Put the new client atop the focus stack and select its monitor */
	if (c && !client_is_unmanaged(c)) {
		wl_list_remove(&c->flink);
		wl_list_insert(&fstack, &c->flink);
		selmon = c->mon;
		c->isurgent = 0;
		/* bring its column into view, unless only the pointer is over it */
		if (lift && c->mon)
			arrange(c->mon);

		/* Don't change border color if there is an exclusive focus or we are
		 * handling a drag operation */
		if (!(old_l && old_l->layer_surface->current.keyboard_interactive == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
				&& !seat->drag)
			client_set_border_color(c, focuscolor);
	}

	/* If an overlay is focused, don't focus or activate the client,
	 * but only update its position in fstack to render its border with focuscolor
	 * and focus it after the overlay is closed. */
	if (!l && old && (!c || client_surface(c) != old)
			&& old_client_type == LayerShell && wlr_scene_node_coords(
				&old_l->scene->node, &unused_lx, &unused_ly)
			&& old_l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP
			&& old_l->layer_surface->current.keyboard_interactive == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
		return;

	if (focused_client && focused_client != c && !(c && client_is_unmanaged(c))) {
		struct wlr_surface *s = client_surface(focused_client);
		if (c)
			client_set_border_color(focused_client, bordercolor);
		if (s && s->mapped)
			client_activate_surface(s, 0);
		focused_client = NULL;
	}

	if (!c && !l) {
		/* With no client, all we have left is to clear focus */
		input_method_relay_set_focus(input_method_relay, NULL);
		wlr_seat_keyboard_notify_clear_focus(seat);
		return;
	}

	surface = c ? client_surface(c) : l->layer_surface->surface;
	input_method_relay_set_focus(input_method_relay, surface);
	client_notify_enter(surface, wlr_seat_get_keyboard(seat));

	redraw(selmon);
	if (l)
		return;

	client_activate_surface(surface, 1);
	motionnotify(0, NULL, 0, 0, 0, 0);

	if (!client_is_unmanaged(c))
		focused_client = c;
}

void
focusstack(const Arg *arg)
{
	/* Focus the next or previous client (in tiling order) on selmon */
	Client *sel = focustop(selmon);
	if (!sel || (sel->isfullscreen && !client_has_children(sel)))
		return;
	focusclient(columnstep(sel, arg->i), NULL, 1);
}
/* We probably should change the name of this: it sounds like it
 * will focus the topmost client of this mon, when actually will
 * only return that client */
Client *
focustop(Monitor *m)
{
	Client *c, *fs = NULL;

	wl_list_for_each(c, &fstack, flink) {
		/* a tiled one only while its column is focused */
		if (VISIBLEON(c, m) && c->isfullscreen
				&& (c->isfloating || c == focusedtile(m))) {
			fs = c;
			break;
		}
	}

	/* A fullscreen client's children are shown above it */
	wl_list_for_each(c, &fstack, flink)
		if (VISIBLEON(c, m) && (!fs || c == fs || client_get_parent(c) == fs
				|| (c->isfloating && !fs->isfloating)))
			return c;
	return NULL;
}

void
urgent(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_activation_v1_request_activate_event *event = data;
	Client *c = NULL;
	toplevel_from_wlr_surface(event->surface, &c, NULL);
	if (!c || c == focustop(selmon))
		return;

	c->isurgent = 1;

	if (client_surface(c)->mapped)
		client_set_border_color(c, urgentcolor);
}
