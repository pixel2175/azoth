/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static int overviewbutton(uint32_t button);
static void runaxis(const Bind *a, const struct wlr_pointer_axis_event *event);
static void pointerfocus(Client *c, LayerSurface *l, struct wlr_surface *surface, double sx, double sy, uint32_t time);


void
axisnotify(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits an axis event,
	 * for example when you move the scroll wheel. */
	struct wlr_pointer_axis_event *event = data;
	const Bind *a;
	unsigned int adir;
	struct wlr_keyboard *keyboard;
	uint32_t mods;
	int inoverview;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	/* sideways scrolling moves the columns under a dragged window */
	if (!locked && dragged && event->orientation == WL_POINTER_AXIS_HORIZONTAL_SCROLL) {
		dragpan(event->delta > 0 ? 1 : -1);
		return;
	}

	inoverview = !locked && overview && !overviewonbar();
	if (event->delta) {
		if (event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL)
			adir = event->delta > 0 ? AxisDown : AxisUp;
		else
			adir = event->delta > 0 ? AxisRight : AxisLeft;
		keyboard = wlr_seat_get_keyboard(seat);
		mods = keyboard ? wlr_keyboard_get_modifiers(keyboard) : 0;

		a = findbind(BindWheel, mods, adir, inoverview);
		if (a && locked && !a->allowlocked)
			a = NULL;
		if (!a && inoverview)
			a = overviewaxis(adir, mods);
		if (a) {
			runaxis(a, event);
			return;
		}
	}
	/* the end of a touchpad scroll has no motion */
	if (inoverview)
		return;

	/* Notify the client with pointer focus of the axis event. */
	wlr_seat_pointer_notify_axis(seat,
			event->time_msec, event->orientation, event->delta,
			event->delta_discrete, event->source, event->relative_direction);
}

/* One step per wheel notch (120), or per 50 units of touchpad motion */
void
runaxis(const Bind *a, const struct wlr_pointer_axis_event *event)
{
	static double sum, ran;
	static uint32_t last;
	static unsigned int dir;
	static int done;
	FocusState before;

	/* a new scroll after a pause or a turn */
	if (event->time_msec - last > 150 || dir != a->code) {
		sum = 0;
		done = 0;
	}
	last = event->time_msec;
	dir = a->code;

	sum += event->delta_discrete ? event->delta_discrete / 120.0 : event->delta / 50.0;
	if (fabs(sum) < 1)
		return;
	sum = 0;
	if ((a->norepeat && done) || (a->cooldown && animnow() - ran < a->cooldown))
		return;
	done = 1;
	ran = animnow();
	before = focusstate();
	a->func(&a->arg);
	warpcursor(before);
}

/* a held button bind, repeated like a held key */
static struct wl_event_source *buttontimer;
static uint32_t heldbutton, heldmods;

static int
buttonrepeat(void *data)
{
	const Bind *b = findbind(BindButton, heldmods, heldbutton,
			overview && !overviewonbar());
	FocusState before;

	if (!b || b->norepeat || b->func == moveresize || locked || repeat_rate <= 0
			|| (session && !session->active))
		return 0;
	wl_event_source_timer_update(buttontimer, 1000 / repeat_rate);
	before = focusstate();
	b->func(&b->arg);
	warpcursor(before);
	return 0;
}

static void
holdbutton(const Bind *b, uint32_t button, uint32_t mods)
{
	if (b->norepeat || b->func == moveresize || repeat_rate <= 0)
		return;
	if (!buttontimer)
		buttontimer = wl_event_loop_add_timer(event_loop, buttonrepeat, NULL);
	heldbutton = button;
	heldmods = mods;
	wl_event_source_timer_update(buttontimer, repeat_delay);
}

/* Runs the bind of a button pressed in the overview, on the window under the
 * pointer. Returns 0 if there is none */
int
overviewbutton(uint32_t button)
{
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);
	uint32_t mods = keyboard ? wlr_keyboard_get_modifiers(keyboard) : 0;
	const Bind *found = findbind(BindButton, mods, button, 1);
	Client *c;

	/* moving is what the overview does on its own */
	if (!found || found->func == moveresize)
		return 0;
	if ((c = overviewhit())) {
		Arg ws = {.i = c->ws + 1};

		selmon = c->mon;
		viewworkspace(&ws);
		focusclient(c, NULL, 1);
	}
	holdbutton(found, button, mods);
	found->func(&found->arg);
	return 1;
}

void
buttonpress(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_button_event *event = data;
	struct wlr_keyboard *keyboard;
	uint32_t mods;
	Client *c = NULL;
	LayerSurface *l = NULL;
	const Bind *b;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	switch (event->state) {
	case WL_POINTER_BUTTON_STATE_PRESSED:
		if (!locked && cursor_mode == CurMove) {
			if (event->button == BTN_RIGHT && dragbutton != BTN_RIGHT)
				dragtogglefloating();
			return;
		}
		dragbutton = event->button;
		cursor_mode = CurPressed;
		selmon = xytomon(cursor->x, cursor->y);
		if (locked)
			break;
		if (overview && !overviewonbar()) {
			cursor_mode = CurNormal;
			if (overviewbutton(event->button))
				return;
			/* a window is clicked or dragged, told apart on release */
			if (event->button == BTN_LEFT) {
				if ((c = overviewhit()))
					dragbegin(c);
				else
					overviewclick();
			}
			return;
		}

		/* Change focus if the button was _pressed_ over a client
		   or a layer surface with on-demand keyboard interactivity */
		xytonode(cursor->x, cursor->y, NULL, &c, &l, NULL, NULL);
		if (c && (!client_is_unmanaged(c) || client_wants_focus(c))) {
			focusclient(c, NULL, 1);
		} else if (l && l->layer_surface->current.keyboard_interactive) {
			focusclient(NULL, l, 0);
		}

		keyboard = wlr_seat_get_keyboard(seat);
		mods = keyboard ? wlr_keyboard_get_modifiers(keyboard) : 0;
		if ((b = findbind(BindButton, mods, event->button, 0))) {
			holdbutton(b, event->button, mods);
			b->func(&b->arg);
			return;
		}
		break;
	case WL_POINTER_BUTTON_STATE_RELEASED:
		if (buttontimer && event->button == heldbutton)
			wl_event_source_timer_update(buttontimer, 0);
		if (!locked && cursor_mode == CurMove) {
			if (event->button != dragbutton)
				return;
			wlr_seat_pointer_notify_button(seat, event->time_msec, event->button, event->state);
			dragrelease();
			return;
		}
		/* If you released any buttons, we exit interactive resize mode. */
		if (!locked && cursor_mode == CurResize) {
			cursor_mode = CurNormal;
			wlr_seat_pointer_notify_button(seat, event->time_msec, event->button, event->state);
			/* Update the cursor */
			wlr_seat_pointer_clear_focus(seat);
			motionnotify(0, NULL, 0, 0, 0, 0);
			/* Drop the window off on its new monitor */
			selmon = xytomon(cursor->x, cursor->y);
			setmon(grabc, selmon, 0);
			grabc = NULL;
			return;
		}
		cursor_mode = CurNormal;
		break;
	}
	/* If the event wasn't handled by the compositor, notify the client with
	 * pointer focus that a button press has occurred */
	wlr_seat_pointer_notify_button(seat,
			event->time_msec, event->button, event->state);
}

void
cursorframe(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits a frame
	 * event. Frame events are sent after regular pointer events to group
	 * multiple events together. For instance, two axis events may happen at the
	 * same time, in which case a frame event won't be sent in between. */
	/* Notify the client with pointer focus of the frame event. */
	wlr_seat_pointer_notify_frame(seat);
}

void
motionabsolute(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits an _absolute_
	 * motion event, from 0..1 on each axis. This happens, for example, when
	 * wlroots is running under a Wayland window rather than KMS+DRM, and you
	 * move the mouse over the window. You could enter the window from any edge,
	 * so we have to warp the mouse there. Also, some hardware emits these events. */
	struct wlr_pointer_motion_absolute_event *event = data;
	double lx, ly, dx, dy;

	if (!event->time_msec) /* this is 0 with virtual pointers */
		wlr_cursor_warp_absolute(cursor, &event->pointer->base, event->x, event->y);

	wlr_cursor_absolute_to_layout_coords(cursor, &event->pointer->base, event->x, event->y, &lx, &ly);
	dx = lx - cursor->x;
	dy = ly - cursor->y;
	motionnotify(event->time_msec, &event->pointer->base, dx, dy, dx, dy);
}

void
motionnotify(uint32_t time, struct wlr_input_device *device, double dx, double dy,
		double dx_unaccel, double dy_unaccel)
{
	double sx = 0, sy = 0, sx_confined, sy_confined;
	Client *c = NULL, *w = NULL;
	LayerSurface *l = NULL, *focusedl = NULL;
	struct wlr_surface *surface = NULL;

	/* time is 0 in internal calls meant to restore pointer focus. */
	if (time) {
		wlr_relative_pointer_manager_v1_send_relative_motion(
				relative_pointer_mgr, seat, (uint64_t)time * 1000,
				dx, dy, dx_unaccel, dy_unaccel);

		/* Only the constraint of the surface with the pointer is active */
		cursorconstrain(wlr_pointer_constraints_v1_constraint_for_surface(
				pointer_constraints, seat->pointer_state.focused_surface, seat));

		if (active_constraint && cursor_mode != CurResize && cursor_mode != CurMove) {
			toplevel_from_wlr_surface(active_constraint->surface, &c, NULL);
			if (c && active_constraint->surface == seat->pointer_state.focused_surface) {
				sx = cursor->x - c->geom.x - c->bw;
				sy = cursor->y - c->geom.y - c->bw;
				if (wlr_region_confine(&active_constraint->region, sx, sy,
						sx + dx, sy + dy, &sx_confined, &sy_confined)) {
					dx = sx_confined - sx;
					dy = sy_confined - sy;
				}

				if (active_constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED)
					return;
			}
		}

		wlr_cursor_move(cursor, device, dx, dy);
		wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

		/* Update selmon (even while dragging a window) */
		if (sloppyfocus)
			selmon = xytomon(cursor->x, cursor->y);
	}

	/* Update drag icon's position */
	wlr_scene_node_set_position(&drag_icon->node, (int)round(cursor->x), (int)round(cursor->y));

	if (time && hotcorners && !locked && !seat->drag
			&& (cursor_mode == CurNormal || cursor_mode == CurMove))
		hotcorner();

	/* If we are dragging a window, handle and return */
	if (cursor_mode == CurMove) {
		dragmotion();
		return;
	}
	if (overview && !locked && !overviewonbar()) {
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
		wlr_seat_pointer_notify_clear_focus(seat);
		return;
	}

	if (cursor_mode == CurResize) {
		resize(grabc, (struct wlr_box){.x = grabc->geom.x, .y = grabc->geom.y,
			.width = (int)round(cursor->x) - grabc->geom.x, .height = (int)round(cursor->y) - grabc->geom.y}, 1);
		return;
	}

	/* Find the client under the pointer and send the event along. */
	xytonode(cursor->x, cursor->y, &surface, &c, &l, &sx, &sy);

	if (cursor_mode == CurPressed && !seat->drag
			&& surface != seat->pointer_state.focused_surface
			&& toplevel_from_wlr_surface(seat->pointer_state.focused_surface, &w, &focusedl) >= 0) {
		c = w;
		surface = seat->pointer_state.focused_surface;
		sx = cursor->x - (focusedl ? focusedl->scene->node.x : w->geom.x);
		sy = cursor->y - (focusedl ? focusedl->scene->node.y : w->geom.y);
	}

	/* If there's no client surface under the cursor, set the cursor image to a
	 * default. This is what makes the cursor image appear when you move it
	 * off of a client or over its border. */
	if (!surface && !seat->drag)
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");

	pointerfocus(c, l, surface, sx, sy, time);

	/* The pointer may be on another surface now (moved or warped there) */
	cursorconstrain(wlr_pointer_constraints_v1_constraint_for_surface(
			pointer_constraints, seat->pointer_state.focused_surface, seat));
}

void
motionrelative(struct wl_listener *listener, void *data)
{
	/* This event is forwarded by the cursor when a pointer emits a _relative_
	 * pointer motion event (i.e. a delta) */
	struct wlr_pointer_motion_event *event = data;
	/* The cursor doesn't move unless we tell it to. The cursor automatically
	 * handles constraining the motion to the output layout, as well as any
	 * special configuration applied for the specific input device which
	 * generated the event. You can pass NULL for the device if you want to move
	 * the cursor around without any input. */
	motionnotify(event->time_msec, &event->pointer->base, event->delta_x, event->delta_y,
			event->unaccel_dx, event->unaccel_dy);
}

void
moveresize(const Arg *arg)
{
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	xytonode(cursor->x, cursor->y, NULL, &grabc, NULL, NULL, NULL);
	if (!grabc || client_is_unmanaged(grabc) || grabc->isfullscreen || !grabc->mon) {
		grabc = NULL;
		return;
	}

	switch (arg->ui) {
	case CurMove:
		dragbegin(grabc);
		break;
	case CurResize:
		/* only floating windows are resized with the pointer */
		floatwindow(grabc, 1);
		cursor_mode = CurResize;
		/* Doesn't work for X11 output - the next absolute motion event
		 * returns the cursor to where it started */
		wlr_cursor_warp_closest(cursor, NULL,
				grabc->geom.x + grabc->geom.width,
				grabc->geom.y + grabc->geom.height);
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "se-resize");
		break;
	}
}

void
pointerfocus(Client *c, LayerSurface *l, struct wlr_surface *surface, double sx, double sy,
		uint32_t time)
{
	struct timespec now;

	/* The keyboard focus can't change during a drag, see destroydrag() */
	if (surface != seat->pointer_state.focused_surface && sloppyfocus && time
			&& !seat->drag) {
		if (c && (!client_is_unmanaged(c) || client_wants_focus(c))) {
			focusclient(c, NULL, 0);
		} else if (l && l->layer_surface->current.keyboard_interactive) {
			focusclient(NULL, l, 0);
		}
	}

	/* If surface is NULL, clear pointer focus */
	if (!surface) {
		wlr_seat_pointer_notify_clear_focus(seat);
		return;
	}

	if (!time) {
		clock_gettime(CLOCK_MONOTONIC, &now);
		time = now.tv_sec * 1000 + now.tv_nsec / 1000000;
	}

	/* Let the client know that the mouse cursor has entered one
	 * of its surfaces, and make keyboard focus follow if desired.
	 * wlroots makes this a no-op if surface is already focused */
	wlr_seat_pointer_notify_enter(seat, surface, sx, sy);
	wlr_seat_pointer_notify_motion(seat, time, sx, sy);
}

void
refocuspointer(void *data)
{
	motionnotify(0, NULL, 0, 0, 0, 0);
}

void
requestmove(struct wl_listener *listener, void *data)
{
	Client *c = wl_container_of(listener, c, move);
	struct wlr_xdg_toplevel_move_event *event = data;
	struct wlr_surface *focus = seat->pointer_state.focused_surface;

	if (locked || cursor_mode != CurPressed || !c->mon || c->isfullscreen
			|| !focus || wlr_surface_get_root_surface(focus) != client_surface(c)
			|| !wlr_seat_validate_pointer_grab_serial(event->seat->seat, focus, event->serial))
		return;
	dragbegin(c);
}

void
xytonode(double x, double y, struct wlr_surface **psurface,
		Client **pc, LayerSurface **pl, double *nx, double *ny)
{
	struct wlr_scene_node *node;
	struct wlr_scene_surface *scene_surface;
	struct wlr_surface *surface = NULL;
	Client *c = NULL;
	int layer;

	for (layer = NUM_LAYERS - 1; !surface && !c && layer >= (locked ? LyrBlock : LyrBg); layer--) {
		if (layer == LyrIMPopup ||
				!(node = wlr_scene_node_at(&layers[layer]->node, x, y, nx, ny))
				|| node->type != WLR_SCENE_NODE_BUFFER)
			continue;

		if ((scene_surface = wlr_scene_surface_try_from_buffer(
				wlr_scene_buffer_from_node(node))))
			surface = scene_surface->surface;
		else /* snapshot of a client during a transaction */
			c = node->data;
	}

	if (psurface) *psurface = surface;
	if (pc) *pc = c;
	toplevel_from_wlr_surface(surface, pc, pl);
}

