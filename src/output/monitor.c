/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void cleanupmon(struct wl_listener *listener, void *data);
static void closemon(Monitor *m);
static Monitor *dirtomon(enum wlr_direction dir);
static void rendermon(struct wl_listener *listener, void *data);
static void requestmonstate(struct wl_listener *listener, void *data);

void
arrange(Monitor *m)
{
	Client *c;
	int i, n, shownws;

	if (!m->wlr_output->enabled)
		return;

	tidyworkspaces(m);
	/* the overview shows every workspace, so each needs its layout */
	if (overviewactive(m)) {
		shownws = m->ws;
		n = workspacecount(m);
		for (i = 0; i < n; i++) {
			if (i == shownws)
				continue;
			m->ws = i;
			updatecolumns(m);
			scroll(m);
		}
		m->ws = shownws;
	}
	updatecolumns(m);

	wl_list_for_each(c, &clients, link) {
		if (c->mon == m)
			client_set_suspended(c, !VISIBLEON(c, m) && !overviewactive(m)
					&& (!c->image_capture_source
					|| wl_list_empty(&c->image_capture_source->resources)));
	}

	scroll(m);

	redraw(m);
	transactionschedule();
}

void
cleanupmon(struct wl_listener *listener, void *data)
{
	Monitor *m = wl_container_of(listener, m, destroy);
	LayerSurface *l, *tmp;
	struct wlr_virtual_pointer_v1 *pointer;
	size_t i;

	/* wlr_cursor doesn't forget the output of the devices mapped to it */
	wl_list_for_each(pointer, &virtual_pointer_mgr->virtual_pointers, link) {
		if (pointer->pointer.base.data == m->wlr_output)
			wlr_cursor_map_input_to_output(cursor, &pointer->pointer.base, NULL);
	}

	/* Destroy the scene output first: a client that the layer surfaces
	 * destroyed below uncover would be sent wl_surface.enter for it */
	wlr_scene_output_destroy(m->scene_output);

	/* m->layers[i] are intentionally not unlinked */
	for (i = 0; i < LENGTH(m->layers); i++) {
		wl_list_for_each_safe(l, tmp, &m->layers[i], link)
			wlr_layer_surface_v1_destroy(l->layer_surface);
	}

	wl_list_remove(&m->destroy.link);
	wl_list_remove(&m->frame.link);
	wl_list_remove(&m->link);
	wl_list_remove(&m->request_state.link);
	if (m->lock_surface)
		destroylocksurface(&m->destroy_lock_surface, NULL);
	m->wlr_output->data = NULL;
	wlr_output_layout_remove(output_layout, m->wlr_output);

	animcleanup(m);
	closemon(m);
	wlr_scene_node_destroy(&m->ovtree->node);
	wlr_scene_node_destroy(&m->fullscreen_bg->node);
	if (m->bgblur)
		wlr_scene_node_destroy(&m->bgblur->node);
	free(m->scroll);
	free(m);
}

void
closemon(Monitor *m)
{
	/* update selmon if needed and
	 * move closed monitor's clients to the focused one */
	Client *c;
	Monitor *o;
	if (m == selmon || wl_list_empty(&mons)) {
		selmon = NULL;
		wl_list_for_each(o, &mons, link) {
			/* don't switch to disabled mons */
			if (o->wlr_output->enabled) {
				selmon = o;
				break;
			}
		}
	}

	holdworkspaces = 1;
	wl_list_for_each(c, &clients, link) {
		if (c->mon == m)
			setmon(c, selmon, c->ws);
	}
	holdworkspaces = 0;
	if (selmon)
		arrange(selmon);
	focusclient(focustop(selmon), NULL, 1);
}

void
createmon(struct wl_listener *listener, void *data)
{
	/* This event is raised by the backend when a new output (aka a display or
	 * monitor) becomes available. */
	struct wlr_output *wlr_output = data;
	const MonitorRule *r;
	size_t i;
	struct wlr_output_state state;
	Monitor *m;

	if (!wlr_output_init_render(wlr_output, alloc, drw))
		return;

	m = wlr_output->data = ecalloc(1, sizeof(*m));
	m->wlr_output = wlr_output;

	for (i = 0; i < LENGTH(m->layers); i++)
		wl_list_init(&m->layers[i]);

	wlr_output_state_init(&state);
	/* Initialize monitor state using configured rules */
	m->prevws = -1;
	for (r = monrules; r < monrules + nmonrules; r++) {
		if (!r->name || !strcasecmp(wlr_output->name, r->name)) {
			m->m.x = r->x;
			m->m.y = r->y;
			m->colwidth = r->colwidth;
			wlr_output_state_set_scale(&state, r->scale);
			wlr_output_state_set_transform(&state, r->rr);
			break;
		}
	}

	/* The mode is a tuple of (width, height, refresh rate), and each
	 * monitor supports only a specific set of modes. We just pick the
	 * monitor's preferred mode; a more sophisticated compositor would let
	 * the user configure it. */
	/* Set up event listeners */
	LISTEN(&wlr_output->events.frame, &m->frame, rendermon);
	LISTEN(&wlr_output->events.destroy, &m->destroy, cleanupmon);
	LISTEN(&wlr_output->events.request_state, &m->request_state, requestmonstate);

	/* Some monitors disconnect when they are turned off and reconnect shortly
	 * after, so keep outputs that were turned off disabled. */
	if (!monoff(wlr_output)) {
		if (!(state.committed & WLR_OUTPUT_STATE_MODE))
			wlr_output_state_set_mode(&state, wlr_output_preferred_mode(wlr_output));
		wlr_output_state_set_enabled(&state, 1);
	}
	wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);

	wl_list_insert(&mons, &m->link);
	logmsg(LogInfo, "azoth.output", "%s connected", wlr_output->name);

	/* The xdg-protocol specifies:
	 *
	 * If the fullscreened surface is not opaque, the compositor must make
	 * sure that other screen content not part of the same surface tree (made
	 * up of subsurfaces, popups or similarly coupled surfaces) are not
	 * visible below the fullscreened surface.
	 *
	 */
	/* updatemons() will resize and set correct position */
	m->fullscreen_bg = wlr_scene_rect_create(layers[LyrFS], 0, 0, fullscreen_bg);
	wlr_scene_node_set_enabled(&m->fullscreen_bg->node, 0);

	monitorblur(m);

	/* Adds this to the output layout in the order it was configured.
	 *
	 * The output layout utility automatically adds a wl_output global to the
	 * display, which Wayland clients can see to find out information about the
	 * output (such as DPI, scale factor, manufacturer, etc).
	 */
	m->scene_output = wlr_scene_output_create(scene, wlr_output);
	/* below the top layer, so that bars stay usable */
	m->ovtree = wlr_scene_tree_create(layers[LyrTop]);
	wlr_scene_node_lower_to_bottom(&m->ovtree->node);
	springset(&m->zoom, overview);

	if (!wlr_output->enabled) {
		updatemons(NULL, NULL);
		return;
	}

	if (m->m.x == -1 && m->m.y == -1)
		wlr_output_layout_add_auto(output_layout, wlr_output);
	else
		wlr_output_layout_add(output_layout, wlr_output, m->m.x, m->m.y);
}

Monitor *
dirtomon(enum wlr_direction dir)
{
	struct wlr_output *next;
	if (!wlr_output_layout_get(output_layout, selmon->wlr_output))
		return selmon;
	if ((next = wlr_output_layout_adjacent_output(output_layout,
			dir, selmon->wlr_output, selmon->m.x, selmon->m.y)))
		return next->data;
	if ((next = wlr_output_layout_farthest_output(output_layout,
			dir ^ (WLR_DIRECTION_LEFT | WLR_DIRECTION_RIGHT |
					WLR_DIRECTION_UP | WLR_DIRECTION_DOWN),
			selmon->wlr_output, selmon->m.x, selmon->m.y)))
		return next->data;
	return selmon;
}

void
focusmon(const Arg *arg)
{
	int i = 0, nmons = wl_list_length(&mons);
	if (!selmon)
		return;
	if (nmons) {
		do /* don't switch to disabled mons */
			selmon = dirtomon(arg->i);
		while (!selmon->wlr_output->enabled && i++ < nmons);
	}
	focusclient(focustop(selmon), NULL, 1);
}

void
rendermon(struct wl_listener *listener, void *data)
{
	/* This function is called every time an output is ready to display a frame,
	 * generally at the output's refresh rate (e.g. 60Hz). */
	Monitor *m = wl_container_of(listener, m, frame);
	struct timespec now;
	Client *c;

	if (!m->wlr_output->enabled)
		return;
	/* wlroots resets the opacity on every commit, so set it again */
	wl_list_for_each(c, &clients, link)
		if (c->mon == m && client_surface(c)->mapped && (c->mirror
				|| c->scene->node.enabled || overviewactive(m)))
			roundclient(c);
	animtick(m);
	/* hidden windows get no frame events from the scene graph */
	wl_list_for_each(c, &clients, link)
		if (c->mon == m && (overviewactive(m) || c->mirror))
			client_send_frame_done(c);

	if (!wlr_scene_output_needs_frame(m->scene_output)) {
		return;
	}

	wlr_scene_output_commit(m->scene_output, NULL);
	clock_gettime(CLOCK_MONOTONIC, &now);
	wlr_scene_output_send_frame_done(m->scene_output, &now);
}

void
requestmonstate(struct wl_listener *listener, void *data)
{
	struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(event->output, event->state);
	updatemons(NULL, NULL);
}

void
tagmon(const Arg *arg)
{
	Client *sel = focustop(selmon);
	if (sel && sel != dragged)
		setmon(sel, dirtomon(arg->i & ~FOLLOW), -1);
	if (sel && sel != dragged && arg->i & FOLLOW) {
		focusmon(&(Arg){.i = arg->i & ~FOLLOW});
		wlr_cursor_warp_closest(cursor, NULL, sel->geom.x + sel->geom.width / 2.0,
				sel->geom.y + sel->geom.height / 2.0);
		motionnotify(0, NULL, 0, 0, 0, 0);
	}
}

void
updatemons(struct wl_listener *listener, void *data)
{
	/*
	 * Called whenever the output layout changes: adding or removing a
	 * monitor, changing an output's mode or position, etc. This is where
	 * the change officially happens and we update geometry, window
	 * positions, focus, and the stored configuration in wlroots'
	 * output-manager implementation.
	 */
	struct wlr_output_configuration_v1 *config
			= wlr_output_configuration_v1_create();
	Client *c;
	LayerSurface *l, *tmp;
	struct wlr_output_configuration_head_v1 *config_head;
	Monitor *m;
	struct wlr_box old;
	size_t i;

	/* First remove from the layout the disabled monitors */
	wl_list_for_each(m, &mons, link) {
		if (m->wlr_output->enabled)
			continue;
		config_head = wlr_output_configuration_head_v1_create(config, m->wlr_output);
		config_head->state.enabled = 0;
		if (m->asleep)
			continue;

		/* Remove this output from the layout to avoid cursor enter inside it */
		wlr_output_layout_remove(output_layout, m->wlr_output);
		/* Its layer surfaces would stay where they are in the layout */
		for (i = 0; i < LENGTH(m->layers); i++) {
			wl_list_for_each_safe(l, tmp, &m->layers[i], link)
				wlr_layer_surface_v1_destroy(l->layer_surface);
		}
		closemon(m);
		m->m = m->w = (struct wlr_box){0};
	}
	/* Insert outputs that need to */
	wl_list_for_each(m, &mons, link) {
		if (m->wlr_output->enabled
				&& !wlr_output_layout_get(output_layout, m->wlr_output))
			wlr_output_layout_add_auto(output_layout, m->wlr_output);
	}

	/* Now that we update the output layout we can get its box */
	wlr_output_layout_get_box(output_layout, NULL, &sgeom);

	wlr_scene_node_set_position(&root_bg->node, sgeom.x, sgeom.y);
	wlr_scene_rect_set_size(root_bg, sgeom.width, sgeom.height);
	wlr_scene_node_set_position(&backdrop_bg->node, sgeom.x, sgeom.y);
	wlr_scene_rect_set_size(backdrop_bg, sgeom.width, sgeom.height);

	/* Make sure the clients are hidden when azoth is locked */
	wlr_scene_node_set_position(&locked_bg->node, sgeom.x, sgeom.y);
	wlr_scene_rect_set_size(locked_bg, sgeom.width, sgeom.height);

	wl_list_for_each(m, &mons, link) {
		if (!m->wlr_output->enabled)
			continue;
		config_head = wlr_output_configuration_head_v1_create(config, m->wlr_output);

		/* Get the effective monitor geometry to use for surfaces */
		old = m->m;
		wlr_output_layout_get_box(output_layout, m->wlr_output, &m->m);
		m->w = m->m;
		wlr_scene_output_set_position(m->scene_output, m->m.x, m->m.y);

		wlr_scene_node_set_position(&m->fullscreen_bg->node, m->m.x, m->m.y);
		wlr_scene_rect_set_size(m->fullscreen_bg, m->m.width, m->m.height);
		if (m->bgblur) {
			wlr_scene_node_set_position(&m->bgblur->node, m->m.x, m->m.y);
			wlr_scene_optimized_blur_set_size(m->bgblur, m->m.width, m->m.height);
		}

		if (m->lock_surface) {
			struct wlr_scene_tree *scene_tree = m->lock_surface->surface->data;
			wlr_scene_node_set_position(&scene_tree->node, m->m.x, m->m.y);
			wlr_session_lock_surface_v1_configure(m->lock_surface, m->m.width, m->m.height);
		}

		/* Calculate the effective monitor geometry to use for clients */
		arrangelayers(m);
		/* Don't move clients to the left output when plugging monitors */
		arrange(m);
		/* make sure fullscreen clients have the right size, and that
		 * floating clients move with their monitor */
		wl_list_for_each(c, &clients, link) {
			if (c->mon != m)
				continue;
			if (c->isfullscreen)
				resize(c, m->m, 0);
			else if (c->isfloating && !wlr_box_empty(&old)
					&& (m->m.x != old.x || m->m.y != old.y))
				resize(c, (struct wlr_box){.x = c->geom.x + m->m.x - old.x,
						.y = c->geom.y + m->m.y - old.y,
						.width = c->geom.width, .height = c->geom.height}, 0);
		}

		/* Try to re-set the gamma LUT when updating monitors,
		 * it's only really needed when enabling a disabled output, but meh. */
		m->gamma_lut_changed = 1;

		config_head->state.x = m->m.x;
		config_head->state.y = m->m.y;

		if (!selmon) {
			selmon = m;
		}
	}

	if (selmon && selmon->wlr_output->enabled) {
		wl_list_for_each(c, &clients, link) {
			if (!c->mon && client_surface(c)->mapped)
				setmon(c, selmon, c->ws);
		}
		focusclient(focustop(selmon), NULL, 1);
		if (selmon->lock_surface) {
			client_notify_enter(selmon->lock_surface->surface,
					wlr_seat_get_keyboard(seat));
			client_activate_surface(selmon->lock_surface->surface, 1);
		}
	}

	/* FIXME: figure out why the cursor image is at 0,0 after turning all
	 * the monitors on.
	 * Move the cursor image where it used to be. It does not generate a
	 * wl_pointer.motion event for the clients, it's only the image what it's
	 * at the wrong position after all. */
	wlr_cursor_move(cursor, NULL, 0, 0);

	wlr_output_manager_v1_set_configuration(output_mgr, config);
}

Monitor *
xytomon(double x, double y)
{
	struct wlr_output *o = wlr_output_layout_output_at(output_layout, x, y);
	return o ? o->data : NULL;
}
