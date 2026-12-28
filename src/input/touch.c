/* See licenses/LICENSE for copyright and license details. */
/* Touch screens, and the pointer emulated for what takes no touch or tablet */
#include <strings.h>

#include "core/azoth.h"
#include "window/client.h"

/* a finger held on a surface, which keeps it until lifted */
typedef struct {
	struct wl_list link;
	int32_t id;
	double ox, oy; /* where the surface is in the layout */
} Point;
static struct wl_list points = {&points, &points};
static int emulated = -1; /* the finger acting as the mouse */

void
emulatemotion(uint32_t time, double lx, double ly)
{
	wlr_cursor_warp_closest(cursor, NULL, lx, ly);
	motionnotify(time, NULL, 0, 0, 0, 0);
	wlr_seat_pointer_notify_frame(seat);
}

void
emulatebutton(uint32_t time, uint32_t button, int down)
{
	struct wlr_pointer_button_event event = {
		.time_msec = time,
		.button = button,
		.state = down ? WL_POINTER_BUTTON_STATE_PRESSED
				: WL_POINTER_BUTTON_STATE_RELEASED,
	};

	buttonpress(NULL, &event);
	wlr_seat_pointer_notify_frame(seat);
}

Monitor *
namedmon(const char *name)
{
	Monitor *m;

	wl_list_for_each(m, &mons, link)
		if (name && !strcasecmp(name, m->wlr_output->name))
			return m;
	return NULL;
}

void
mapinput(struct wlr_input_device *device, Monitor *m, const struct wlr_box *within,
		const double r[4])
{
	const struct wlr_box *base = within ? within : m ? &m->m : &sgeom;
	struct wlr_box box = {
		.x = base->x + (int)round(r[0] * base->width),
		.y = base->y + (int)round(r[1] * base->height),
		.width = (int)round(r[2] * base->width),
		.height = (int)round(r[3] * base->height),
	};
	int whole = !within && r[0] == 0 && r[1] == 0 && r[2] == 1 && r[3] == 1;

	/* the output also gives its rotation */
	wlr_cursor_map_input_to_output(cursor, device, m ? m->wlr_output : NULL);
	wlr_cursor_map_input_to_region(cursor, device,
			whole || wlr_box_empty(&box) ? NULL : &box);
}

/* the output the screen names, or the built-in panel */
static void
maptouch(struct wlr_touch *touch)
{
	Monitor *m, *found = namedmon(touch->output_name);

	if (!found)
		wl_list_for_each(m, &mons, link) {
			const char *name = m->wlr_output->name;

			if (!strncmp(name, "eDP", 3) || !strncmp(name, "LVDS", 4)
					|| !strncmp(name, "DSI", 3))
				found = m;
		}
	mapinput(&touch->base, found, NULL, touch_region);
}

void
createtouch(struct wlr_touch *touch)
{
	wlr_cursor_attach_input_device(cursor, &touch->base);
}

static Point *
findpoint(int32_t id)
{
	Point *p;

	wl_list_for_each(p, &points, link)
		if (p->id == id)
			return p;
	return NULL;
}

static void
droppoint(Point *p)
{
	wl_list_remove(&p->link);
	free(p);
}

void
touchdown(struct wl_listener *listener, void *data)
{
	struct wlr_touch_down_event *event = data;
	struct wlr_surface *surface = NULL;
	Client *c = NULL;
	LayerSurface *l = NULL;
	double lx, ly, sx, sy;
	Point *p;
	int onbar;

	if (touch_off)
		return;
	maptouch(event->touch);
	wlr_cursor_absolute_to_layout_coords(cursor, &event->touch->base,
			event->x, event->y, &lx, &ly);
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	xytonode(lx, ly, &surface, &c, &l, &sx, &sy);
	onbar = l && l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP;

	if (surface && (locked || !overview || onbar)
			&& wlr_surface_accepts_touch(surface, seat)) {
		selmon = xytomon(lx, ly);
		if (!locked) {
			if (c && (!client_is_unmanaged(c) || client_wants_focus(c)))
				focusclient(c, NULL, 1);
			else if (l && l->layer_surface->current.keyboard_interactive)
				focusclient(NULL, l, 0);
		}
		if (!wlr_seat_touch_notify_down(seat, surface, event->time_msec,
				event->touch_id, sx, sy))
			return;
		p = ecalloc(1, sizeof(*p));
		p->id = event->touch_id;
		p->ox = lx - sx;
		p->oy = ly - sy;
		wl_list_insert(&points, &p->link);
	} else if (emulated < 0) {
		emulated = event->touch_id;
		emulatemotion(event->time_msec, lx, ly);
		emulatebutton(event->time_msec, BTN_LEFT, 1);
	}
}

void
touchmotion(struct wl_listener *listener, void *data)
{
	struct wlr_touch_motion_event *event = data;
	Point *p = findpoint(event->touch_id);
	double lx, ly;

	wlr_cursor_absolute_to_layout_coords(cursor, &event->touch->base,
			event->x, event->y, &lx, &ly);
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	if (p)
		wlr_seat_touch_notify_motion(seat, event->time_msec, event->touch_id,
				lx - p->ox, ly - p->oy);
	else if (event->touch_id == emulated)
		emulatemotion(event->time_msec, lx, ly);
}

static void
endemulation(uint32_t time, int32_t id)
{
	if (id != emulated)
		return;
	emulated = -1;
	emulatebutton(time, BTN_LEFT, 0);
}

void
touchup(struct wl_listener *listener, void *data)
{
	struct wlr_touch_up_event *event = data;
	Point *p = findpoint(event->touch_id);

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	if (!p) {
		endemulation(event->time_msec, event->touch_id);
		return;
	}
	if (wlr_seat_touch_get_point(seat, event->touch_id))
		wlr_seat_touch_notify_up(seat, event->time_msec, event->touch_id);
	droppoint(p);
}

void
touchcancel(struct wl_listener *listener, void *data)
{
	struct wlr_touch_cancel_event *event = data;
	struct wlr_touch_point *point = wlr_seat_touch_get_point(seat, event->touch_id);
	Point *p = findpoint(event->touch_id);

	if (!p) {
		endemulation(event->time_msec, event->touch_id);
		return;
	}
	if (point)
		wlr_seat_touch_notify_cancel(seat, point->client);
	droppoint(p);
}

void
touchframe(struct wl_listener *listener, void *data)
{
	wlr_seat_touch_notify_frame(seat);
}
