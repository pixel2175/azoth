/* See licenses/LICENSE for copyright and license details. */
/* The pointer emulated for what takes no tablet input */
#include <strings.h>

#include "core/azoth.h"
#include "window/client.h"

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
