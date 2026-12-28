/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void commitnotify(struct wl_listener *listener, void *data);
static void commitpopup(struct wl_listener *listener, void *data);
static void destroydecoration(struct wl_listener *listener, void *data);
static void destroypopup(struct wl_listener *listener, void *data);
static void maximizenotify(struct wl_listener *listener, void *data);
static void requestdecorationmode(struct wl_listener *listener, void *data);

void
capturerequest(struct wl_listener *listener, void *data)
{
	struct wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request *request = data;
	Client *view = request->toplevel_handle->data;

	if (!view->image_capture_source) {
		view->image_capture_source = wlr_ext_image_capture_source_v1_create_with_scene_node(
				&view->image_capture_scene->tree.node, event_loop, alloc, drw);
		if (!view->image_capture_source)
			return;
	}

	wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request_accept(
		request, view->image_capture_source);

	client_set_suspended(view, 0);
}

void
commitnotify(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, commit);

	if (c->surface.xdg->initial_commit) {
		/*
		 * Get the monitor this client will be rendered on
		 * Note that if the user set a rule in which the client is placed on
		 * a different monitor based on its title, this will likely select
		 * a wrong monitor.
		 */
		applyrules(c);
		if (c->mon) {
			client_set_scale(client_surface(c), c->mon->wlr_output->scale);
		}
		setmon(c, NULL, -1); /* Make sure to reapply rules in mapnotify() */

		wlr_xdg_toplevel_set_wm_capabilities(c->surface.xdg->toplevel,
				WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
		if (c->decoration)
			requestdecorationmode(&c->set_decoration_mode, c->decoration);
		wlr_xdg_toplevel_set_size(c->surface.xdg->toplevel, 0, 0);
		if (!c->isfloating)
			client_set_tiled(c, WLR_EDGE_TOP | WLR_EDGE_BOTTOM | WLR_EDGE_LEFT |
					WLR_EDGE_RIGHT);
		return;
	}

	/* The transaction showed this client before it had drawn at its new
	 * size, so what is under the cursor changes now: look again, once the
	 * scene graph has handled this commit */
	if (c->late_serial && c->surface.xdg->current.configure_serial >= c->late_serial) {
		c->late_serial = 0;
		wl_event_loop_add_idle(event_loop, refocuspointer, NULL);
	}

	transactioncommit(c, c->resize_serial && c->surface.xdg->current.configure_serial
			>= c->resize_serial);
	/* a floating window waiting for an ack keeps showing what it had */
	if (!c->resize_serial || !c->isfloating || c->isfullscreen)
		resize(c, c->geom, (c->isfloating && !c->isfullscreen));
	/* subsurfaces may have been added or resized */
	roundclient(c);
	redraw(c->mon);
}

void
commitpopup(struct wl_listener *listener, void *data)
{
	struct wlr_surface *surface = data;
	struct wlr_xdg_popup *popup = wlr_xdg_popup_try_from_wlr_surface(surface);
	Popup *p = wl_container_of(listener, p, commit);
	LayerSurface *l = NULL;
	Client *c = NULL;
	struct wlr_box box;
	int type = -1;

	if (!popup->base->initial_commit)
		return;

	type = toplevel_from_wlr_surface(popup->base->surface, &c, &l);
	if (!popup->parent || type < 0)
		return;
	/* The parent has no scene tree until it is mapped (a toplevel) or has
	 * made its initial commit (a popup) */
	if (!popup->parent->data || (l && !l->mon) || (c && !c->mon)) {
		wlr_xdg_popup_destroy(popup);
		return;
	}
	popup->base->surface->data = wlr_scene_xdg_surface_create(
			popup->parent->data, popup->base);
	box = type == LayerShell ? l->mon->m : c->mon->w;
	box.x -= (type == LayerShell ? l->scene->node.x : c->geom.x - c->surface.xdg->geometry.x);
	box.y -= (type == LayerShell ? l->scene->node.y : c->geom.y - c->surface.xdg->geometry.y);
	wlr_xdg_popup_unconstrain_from_box(popup, &box);
	destroypopup(&p->destroy, NULL);
}

void
createdecoration(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_toplevel_decoration_v1 *deco = data;
	Client *c = deco->toplevel->base->data;
	c->decoration = deco;

	LISTEN(&deco->events.request_mode, &c->set_decoration_mode, requestdecorationmode);
	LISTEN(&deco->events.destroy, &c->destroy_decoration, destroydecoration);

	requestdecorationmode(&c->set_decoration_mode, deco);
}

void
createnotify(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client creates a new toplevel (application window). */
	struct wlr_xdg_toplevel *toplevel = data;
	Client *c = NULL;

	/* Allocate a Client for this surface */
	c = toplevel->base->data = ecalloc(1, sizeof(*c));
	c->surface.xdg = toplevel->base;
	c->bw = borderpx;

	LISTEN(&toplevel->base->surface->events.commit, &c->commit, commitnotify);
	LISTEN(&toplevel->base->surface->events.map, &c->map, mapnotify);
	LISTEN(&toplevel->base->surface->events.unmap, &c->unmap, unmapnotify);
	LISTEN(&toplevel->events.destroy, &c->destroy, destroynotify);
	LISTEN(&toplevel->events.request_fullscreen, &c->fullscreen, fullscreennotify);
	LISTEN(&toplevel->events.request_maximize, &c->maximize, maximizenotify);
	LISTEN(&toplevel->events.request_move, &c->move, requestmove);
	LISTEN(&toplevel->events.set_title, &c->set_title, updatetitle);
}

void
createpopup(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client (either xdg-shell or layer-shell)
	 * creates a new popup. */
	struct wlr_xdg_popup *popup = data;
	Popup *p = ecalloc(1, sizeof(*p));
	LISTEN(&popup->base->surface->events.commit, &p->commit, commitpopup);
	LISTEN(&popup->events.destroy, &p->destroy, destroypopup);
}

void
destroydecoration(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, destroy_decoration);
	c->decoration = NULL;

	wl_list_remove(&c->destroy_decoration.link);
	wl_list_remove(&c->set_decoration_mode.link);
}

void
destroynotify(struct wl_listener *listener, void *data)
{
	/* Called when the xdg_toplevel is destroyed. */
	Client *c = wl_container_of(listener, c, destroy);
	wl_list_remove(&c->destroy.link);
	wl_list_remove(&c->set_title.link);
	wl_list_remove(&c->fullscreen.link);
	if (c->type != XDGShell) {
		wl_list_remove(&c->activate.link);
		wl_list_remove(&c->associate.link);
		wl_list_remove(&c->configure.link);
		wl_list_remove(&c->dissociate.link);
		wl_list_remove(&c->set_geometry.link);
		wl_list_remove(&c->set_hints.link);
	} else
	{
		wl_list_remove(&c->commit.link);
		wl_list_remove(&c->map.link);
		wl_list_remove(&c->unmap.link);
		wl_list_remove(&c->maximize.link);
		wl_list_remove(&c->move.link);
		if (c->decoration) {
			wl_list_remove(&c->set_decoration_mode.link);
			wl_list_remove(&c->destroy_decoration.link);
		}
	}
	free(c);
}

void
destroypopup(struct wl_listener *listener, void *data)
{
	Popup *p = wl_container_of(listener, p, destroy);
	wl_list_remove(&p->commit.link);
	wl_list_remove(&p->destroy.link);
	free(p);
}

void
fullscreennotify(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, fullscreen);
	setfullscreen(c, client_wants_fullscreen(c));
}

void
mapnotify(struct wl_listener *listener, void *data)
{
	/* Called when the surface is mapped, or ready to display on-screen. */
	Client *p = NULL;
	Client *w, *c = wl_container_of(listener, c, map);
	Monitor *m;
	FocusState before = focusstate();

	struct wlr_ext_foreign_toplevel_handle_v1_state foreign_toplevel_state = {
		.app_id = client_get_appid(c),
		.title = client_get_title(c),
	};

	/* Create scene tree for this client and its border */
	c->scene = client_surface(c)->data = wlr_scene_tree_create(layers[LyrTile]);
	/* Enabled later by a call to arrange() */
	wlr_scene_node_set_enabled(&c->scene->node, client_is_unmanaged(c));
	c->scene_surface = c->type == XDGShell
			? wlr_scene_xdg_surface_create(c->scene, c->surface.xdg)
			: wlr_scene_subsurface_tree_create(c->scene, client_surface(c));
	c->scene->node.data = c->scene_surface->node.data = c;

	client_get_geometry(c, &c->geom);

	/* Handle unmanaged clients first so we can return prior create borders */
	if (client_is_unmanaged(c)) {
		/* Unmanaged clients always are floating */
		wlr_scene_node_reparent(&c->scene->node, layers[LyrUnmanaged]);
		wlr_scene_node_set_position(&c->scene->node, c->geom.x, c->geom.y);
		if (client_wants_focus(c))
			focusclient(c, NULL, 1);
		goto unset_fullscreen;
	}

	c->border = wlr_scene_rect_create(c->scene, 0, 0,
			c->isurgent ? urgentcolor : bordercolor);
	c->border->node.data = c;
	/* sized by placeclient(). From the bottom: blur, shadow, content, border */
	c->shadow = wlr_scene_shadow_create(c->scene, 0, 0, 0, 1, shadowcolor);
	wlr_scene_node_lower_to_bottom(&c->shadow->node);
	c->blur = wlr_scene_blur_create(c->scene, 0, 0);
	wlr_scene_node_lower_to_bottom(&c->blur->node);

	/* Initialize client geometry with room for border */
	c->geom.width += 2 * c->bw;
	c->geom.height += 2 * c->bw;
	if (client_is_x11(c)) {
		int x = c->geom.x - (int)c->bw, y = c->geom.y - (int)c->bw;
		c->geom.x = c->geom.x < sgeom.x ? x : MAX(x, sgeom.x);
		c->geom.y = c->geom.y < sgeom.y ? y : MAX(y, sgeom.y);
		/* X11 clients set the fullscreen state before mapping, with no request */
		c->isfullscreen = client_wants_fullscreen(c);
	}

	/* Insert this client into client lists. */
	wl_list_insert(&clients, &c->link);
	wl_list_insert(&fstack, &c->flink);

	c->foreign_toplevel_handle = wlr_ext_foreign_toplevel_handle_v1_create(
			foreign_toplevel_list, &foreign_toplevel_state);
	c->foreign_toplevel_handle->data = c;
	c->image_capture_scene = wlr_scene_create();
	c->image_capture_scene->restack_xwayland_surfaces = 0;
	c->image_capture_tree = c->type == XDGShell
			? wlr_scene_xdg_surface_create(&c->image_capture_scene->tree, c->surface.xdg)
			: wlr_scene_subsurface_tree_create(&c->image_capture_scene->tree, client_surface(c));


	/* Set initial monitor, workspace, floating status, and focus:
	 * we always consider floating, clients that have parent and thus
	 * we set the same workspace and monitor as its parent.
	 * If there is no parent, apply rules */
	if ((p = client_get_parent(c))) {
		const Rule *r;

		c->isfloating = 1;
		for (r = rules; r < rules + nrules; r++)
			if (r->isfloating >= 0
					&& (!r->title || !regexec(r->title, client_get_title(c), 0, NULL, 0))
					&& (!r->id || !regexec(r->id, client_get_appid(c), 0, NULL, 0)))
				c->isfloating = r->isfloating;
		/* An unmanaged parent has no monitor */
		setmon(c, p->mon ? p->mon : selmon, p->mon ? p->ws : -1);
	} else {
		applyrules(c);
	}

unset_fullscreen:
	m = c->mon ? c->mon : xytomon(c->geom.x, c->geom.y);
	wl_list_for_each(w, &clients, link) {
		if (w != c && w != p && w->isfullscreen && m == w->mon && w->ws == c->ws) {
			setfullscreen(w, 0);
			/* setmon() focused w because focustop() prefers fullscreen clients */
			focusclient(focustop(selmon), NULL, 1);
		}
	}
	warpcursor(before);
}

void
maximizenotify(struct wl_listener *listener, void *data)
{
	/* This event is raised when a client would like to maximize itself,
	 * typically because the user clicked on the maximize button on
	 * client-side decorations. azoth doesn't support maximization, but
	 * to conform to xdg-shell protocol we still must send a configure.
	 * Since xdg-shell protocol v5 we should ignore request of unsupported
	 * capabilities, just schedule a empty configure when the client uses <5
	 * protocol version
	 * wlr_xdg_surface_schedule_configure() is used to send an empty reply. */
	Client *c = wl_container_of(listener, c, maximize);
	if (c->surface.xdg->initialized
			&& wl_resource_get_version(c->surface.xdg->toplevel->resource)
					< XDG_TOPLEVEL_WM_CAPABILITIES_SINCE_VERSION)
		wlr_xdg_surface_schedule_configure(c->surface.xdg);
}

void
requestdecorationmode(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_decoration_mode);
	if (c->surface.xdg->initialized)
		wlr_xdg_toplevel_decoration_v1_set_mode(c->decoration,
				WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

void
unmapnotify(struct wl_listener *listener, void *data)
{
	/* Called when the surface is unmapped, and should no longer be shown. */
	Client *c = wl_container_of(listener, c, unmap);
	struct wlr_scene_node *ghost, **slot;
	FocusState before = focusstate();
	if (c == grabc) {
		dragcancel(c);
		cursor_mode = CurNormal;
		grabc = NULL;
	}
	if (c == focused_client)
		focused_client = NULL;

	if (c->mirror) {
		wlr_scene_node_destroy(&c->mirror->node);
		c->mirror = NULL;
	}

	if (!client_is_unmanaged(c)) {
		int animate = animations && c->mon
				&& (VISIBLEON(c, c->mon) || overviewactive(c->mon))
				&& !wlr_box_empty(&c->current) && !anims[AnimClose].off;
		Monitor *m = c->mon;

		if (animate) {
			/* it is hidden while a copy of it is being animated */
			wlr_scene_node_set_enabled(&c->scene->node, 1);
			animclose(c);
		}
		/* Keep showing the client until the transaction rearranging the
		 * remaining ones is applied, to not show a gap */
		if (!animate && (ghost = snapshot(&c->scene->node, c->scene->node.parent, NULL))) {
			if ((slot = wl_array_add(&ghosts, sizeof(ghost))))
				*slot = ghost;
			else
				wlr_scene_node_destroy(ghost);
			transactionschedule();
		}
		wl_list_remove(&c->link);
		setmon(c, NULL, -1);
		wl_list_remove(&c->flink);
		redraw(m);
	} else if (client_wants_focus(c)) {
		focusclient(focustop(selmon), NULL, 1);
	}

	if (c->foreign_toplevel_handle) {
		wlr_ext_foreign_toplevel_handle_v1_destroy(c->foreign_toplevel_handle);
		c->foreign_toplevel_handle = NULL;
	}
	wlr_scene_node_destroy(&c->image_capture_scene->tree.node);
	c->image_capture_scene = NULL;
	c->image_capture_source = NULL;
	c->image_capture_tree = NULL;
	wlr_scene_node_destroy(&c->scene->node);
	client_surface(c)->data = NULL;
	c->snapshot = NULL;
	c->resize_serial = c->late_serial = 0;
	c->current = (struct wlr_box){0};
	c->shown = 0;
	c->openstart = 0;
	motionnotify(0, NULL, 0, 0, 0, 0);
	warpcursor(before);
}

void
updatetitle(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, set_title);
	if (c == focustop(c->mon))

	if (c->foreign_toplevel_handle) {
		struct wlr_ext_foreign_toplevel_handle_v1_state foreign_toplevel_state = {
			.app_id = client_get_appid(c),
			.title = client_get_title(c),
		};
		wlr_ext_foreign_toplevel_handle_v1_update_state(c->foreign_toplevel_handle,
				&foreign_toplevel_state);
	}
}
