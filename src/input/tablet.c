/* See licenses/LICENSE for copyright and license details. */
/* Drawing tablets: the tools (pens) and the pads */
#include "core/azoth.h"
#include "window/client.h"

typedef struct {
	struct wlr_tablet_v2_tablet_tool *v2;
	double ox, oy;   /* where the focused surface is in the layout */
	double tx, ty;   /* tilt */
	int held;        /* buttons emulating the mouse */
	struct wl_listener set_cursor, destroy;
} Tool;

typedef struct {
	struct wl_list link;
	struct wlr_tablet_v2_tablet_pad *v2;
	struct wl_listener button, ring, strip, destroy;
} Pad;
static struct wl_list pads = {&pads, &pads};

void
createtablet(struct wlr_input_device *device)
{
	/* wlroots frees it along with the device */
	device->data = wlr_tablet_create(tablet_mgr, seat, device);
	wlr_cursor_attach_input_device(cursor, device);
}

static void
padbutton(struct wl_listener *listener, void *data)
{
	Pad *pad = wl_container_of(listener, pad, button);
	struct wlr_tablet_pad_button_event *event = data;

	if (tablet_off)
		return;
	wlr_tablet_v2_tablet_pad_notify_button(pad->v2, event->button, event->time_msec,
			(enum zwp_tablet_pad_v2_button_state)event->state);
}

static void
padring(struct wl_listener *listener, void *data)
{
	Pad *pad = wl_container_of(listener, pad, ring);
	struct wlr_tablet_pad_ring_event *event = data;

	wlr_tablet_v2_tablet_pad_notify_ring(pad->v2, event->ring, event->position,
			event->source == WLR_TABLET_PAD_RING_SOURCE_FINGER, event->time_msec);
}

static void
padstrip(struct wl_listener *listener, void *data)
{
	Pad *pad = wl_container_of(listener, pad, strip);
	struct wlr_tablet_pad_strip_event *event = data;

	wlr_tablet_v2_tablet_pad_notify_strip(pad->v2, event->strip, event->position,
			event->source == WLR_TABLET_PAD_STRIP_SOURCE_FINGER, event->time_msec);
}

static void
destroypad(struct wl_listener *listener, void *data)
{
	Pad *pad = wl_container_of(listener, pad, destroy);

	wl_list_remove(&pad->button.link);
	wl_list_remove(&pad->ring.link);
	wl_list_remove(&pad->strip.link);
	wl_list_remove(&pad->destroy.link);
	wl_list_remove(&pad->link);
	free(pad);
}

void
createtabletpad(struct wlr_input_device *device)
{
	struct wlr_tablet_pad *wlr_pad = wlr_tablet_pad_from_input_device(device);
	Pad *pad = ecalloc(1, sizeof(*pad));

	if (!(pad->v2 = wlr_tablet_pad_create(tablet_mgr, seat, device))) {
		free(pad);
		return;
	}
	LISTEN(&wlr_pad->events.button, &pad->button, padbutton);
	LISTEN(&wlr_pad->events.ring, &pad->ring, padring);
	LISTEN(&wlr_pad->events.strip, &pad->strip, padstrip);
	LISTEN(&device->events.destroy, &pad->destroy, destroypad);
	wl_list_insert(&pads, &pad->link);
}

static void
toolcursor(struct wl_listener *listener, void *data)
{
	Tool *t = wl_container_of(listener, t, set_cursor);
	struct wlr_tablet_v2_event_cursor *event = data;

	if ((cursor_mode == CurNormal || cursor_mode == CurPressed) && t->v2->focused_surface
			&& wl_resource_get_client(t->v2->focused_surface->resource)
				== event->seat_client->client)
		wlr_cursor_set_surface(cursor, event->surface,
				event->hotspot_x, event->hotspot_y);
}

static void
destroytool(struct wl_listener *listener, void *data)
{
	Tool *t = wl_container_of(listener, t, destroy);

	((struct wlr_tablet_tool *)data)->data = NULL;
	wl_list_remove(&t->set_cursor.link);
	wl_list_remove(&t->destroy.link);
	free(t);
}

static Tool *
gettool(struct wlr_tablet_tool *wlr_tool)
{
	Tool *t = wlr_tool->data;

	if (t)
		return t;
	t = ecalloc(1, sizeof(*t));
	/* before wlroots adds its own, to let go of the tool first */
	LISTEN(&wlr_tool->events.destroy, &t->destroy, destroytool);
	if (!(t->v2 = wlr_tablet_tool_create(tablet_mgr, seat, wlr_tool))) {
		wl_list_remove(&t->destroy.link);
		free(t);
		return NULL;
	}
	LISTEN(&t->v2->events.set_cursor, &t->set_cursor, toolcursor);
	wlr_tool->data = t;
	return t;
}

static void
toolleave(Tool *t)
{
	Pad *pad;

	if (!t->v2->focused_surface)
		return;
	wl_list_for_each(pad, &pads, link)
		wlr_tablet_v2_tablet_pad_notify_leave(pad->v2, t->v2->focused_surface);
	wlr_tablet_v2_tablet_tool_notify_proximity_out(t->v2);
}

/* The pen moved: to a surface which knows tablets, or else as a mouse */
static void
toolmoved(Tool *t, struct wlr_tablet *wlr_tablet, uint32_t time)
{
	struct wlr_tablet_v2_tablet *tablet = wlr_tablet->base.data;
	struct wlr_surface *surface = NULL;
	LayerSurface *l = NULL;
	Pad *pad;
	double sx, sy;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	/* a surface keeps the pen while it is down */
	if (t->v2->is_down && t->v2->focused_surface) {
		wlr_tablet_v2_tablet_tool_notify_motion(t->v2,
				cursor->x - t->ox, cursor->y - t->oy);
		return;
	}
	if (!t->held) {
		xytonode(cursor->x, cursor->y, &surface, NULL, &l, &sx, &sy);
		if (!locked && overview && !(l && l->layer_surface->current.layer
				>= ZWLR_LAYER_SHELL_V1_LAYER_TOP))
			surface = NULL;
		if (surface && (!tablet || !wlr_surface_accepts_tablet_v2(surface, tablet)))
			surface = NULL;
	}
	if (!surface) {
		toolleave(t);
		motionnotify(time, NULL, 0, 0, 0, 0);
		wlr_seat_pointer_notify_frame(seat);
		return;
	}
	if (surface != t->v2->focused_surface) {
		toolleave(t);
		wlr_seat_pointer_notify_clear_focus(seat);
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
		wlr_tablet_v2_tablet_tool_notify_proximity_in(t->v2, tablet, surface);
		wl_list_for_each(pad, &pads, link)
			wlr_tablet_v2_tablet_pad_notify_enter(pad->v2, tablet, surface);
	}
	t->ox = cursor->x - sx;
	t->oy = cursor->y - sy;
	wlr_tablet_v2_tablet_tool_notify_motion(t->v2, sx, sy);
}

/* where a position on the tablet is within its active area */
static double
inarea(double v, double start, double size)
{
	return isnan(v) ? v : fmin(fmax((v - start) / size, 0), 1);
}

static void
movetool(Tool *t, struct wlr_tablet *tablet, double x, double y)
{
	/* the mapping stays put while the pen is in use */
	if (!t->held && !t->v2->is_down) {
		Client *c = focused_client;
		Monitor *m = namedmon(tablet_output);
		struct wlr_box window;

		if (tablet_towindow && !overview && !locked && c && c->mon) {
			window = (struct wlr_box){c->geom.x + (int)c->bw, c->geom.y + (int)c->bw,
				c->geom.width - 2 * (int)c->bw, c->geom.height - 2 * (int)c->bw};
			mapinput(&tablet->base, c->mon, &window, tablet_region);
		} else {
			mapinput(&tablet->base, m ? m : selmon, NULL, tablet_region);
		}
	}
	wlr_cursor_warp_absolute(cursor, &tablet->base,
			inarea(x, tablet_area[0], tablet_area[2]),
			inarea(y, tablet_area[1], tablet_area[3]));
}

static void
toolbutton(Tool *t, uint32_t time, uint32_t button, int down)
{
	if (down) {
		t->held++;
		emulatebutton(time, button, 1);
	} else if (t->held) {
		t->held--;
		emulatebutton(time, button, 0);
	}
}

void
tabletproximity(struct wl_listener *listener, void *data)
{
	struct wlr_tablet_tool_proximity_event *event = data;
	Tool *t = gettool(event->tool);

	if (!t)
		return;
	if (tablet_off || event->state == WLR_TABLET_TOOL_PROXIMITY_OUT) {
		while (t->held)
			toolbutton(t, event->time_msec, BTN_LEFT, 0);
		toolleave(t);
		return;
	}
	movetool(t, event->tablet, event->x, event->y);
	toolmoved(t, event->tablet, event->time_msec);
}

void
tabletaxis(struct wl_listener *listener, void *data)
{
	struct wlr_tablet_tool_axis_event *event = data;
	Tool *t = gettool(event->tool);
	uint32_t axes = event->updated_axes;

	if (!t || tablet_off)
		return;
	if (axes & (WLR_TABLET_TOOL_AXIS_X | WLR_TABLET_TOOL_AXIS_Y)) {
		if (event->tool->type == WLR_TABLET_TOOL_TYPE_MOUSE
				|| event->tool->type == WLR_TABLET_TOOL_TYPE_LENS)
			wlr_cursor_move(cursor, &event->tablet->base, event->dx, event->dy);
		else
			movetool(t, event->tablet,
					axes & WLR_TABLET_TOOL_AXIS_X ? event->x : NAN,
					axes & WLR_TABLET_TOOL_AXIS_Y ? event->y : NAN);
		toolmoved(t, event->tablet, event->time_msec);
	}
	if (axes & WLR_TABLET_TOOL_AXIS_TILT_X)
		t->tx = event->tilt_x;
	if (axes & WLR_TABLET_TOOL_AXIS_TILT_Y)
		t->ty = event->tilt_y;
	if (!t->v2->focused_surface)
		return;
	if (axes & WLR_TABLET_TOOL_AXIS_PRESSURE)
		wlr_tablet_v2_tablet_tool_notify_pressure(t->v2, event->pressure);
	if (axes & WLR_TABLET_TOOL_AXIS_DISTANCE)
		wlr_tablet_v2_tablet_tool_notify_distance(t->v2, event->distance);
	if (axes & (WLR_TABLET_TOOL_AXIS_TILT_X | WLR_TABLET_TOOL_AXIS_TILT_Y))
		wlr_tablet_v2_tablet_tool_notify_tilt(t->v2, t->tx, t->ty);
	if (axes & WLR_TABLET_TOOL_AXIS_ROTATION)
		wlr_tablet_v2_tablet_tool_notify_rotation(t->v2, event->rotation);
	if (axes & WLR_TABLET_TOOL_AXIS_SLIDER)
		wlr_tablet_v2_tablet_tool_notify_slider(t->v2, event->slider);
	if (axes & WLR_TABLET_TOOL_AXIS_WHEEL)
		wlr_tablet_v2_tablet_tool_notify_wheel(t->v2, event->wheel_delta, 0);
}

void
tablettip(struct wl_listener *listener, void *data)
{
	struct wlr_tablet_tool_tip_event *event = data;
	Tool *t = gettool(event->tool);
	Client *c = NULL;
	int down = event->state == WLR_TABLET_TOOL_TIP_DOWN;

	if (!t || tablet_off)
		return;
	if (t->held || !t->v2->focused_surface) {
		toolbutton(t, event->time_msec, BTN_LEFT, down);
	} else if (down) {
		xytonode(cursor->x, cursor->y, NULL, &c, NULL, NULL, NULL);
		if (!locked && c && (!client_is_unmanaged(c) || client_wants_focus(c)))
			focusclient(c, NULL, 1);
		wlr_tablet_v2_tablet_tool_notify_down(t->v2);
		wlr_tablet_tool_v2_start_implicit_grab(t->v2);
	} else {
		wlr_tablet_v2_tablet_tool_notify_up(t->v2);
	}
}

void
tabletbutton(struct wl_listener *listener, void *data)
{
	struct wlr_tablet_tool_button_event *event = data;
	Tool *t = gettool(event->tool);

	if (!t || tablet_off)
		return;
	if (t->held || !t->v2->focused_surface)
		toolbutton(t, event->time_msec,
				event->button == BTN_STYLUS2 ? BTN_MIDDLE : BTN_RIGHT,
				event->state == WLR_BUTTON_PRESSED);
	else
		wlr_tablet_v2_tablet_tool_notify_button(t->v2, event->button,
				(enum zwp_tablet_pad_v2_button_state)event->state);
}
