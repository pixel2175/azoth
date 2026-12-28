/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void destroydrag(struct wl_listener *listener, void *data);

static struct wl_listener drag_destroy = {.notify = destroydrag};

void
destroydrag(struct wl_listener *listener, void *data)
{
	Client *c = NULL;

	/* Focus enter isn't sent during drag, so the focus didn't follow the
	 * pointer: give it now to the client the drag ended on */
	if (sloppyfocus)
		xytonode(cursor->x, cursor->y, NULL, &c, NULL, NULL, NULL);
	focusclient(c && !client_is_unmanaged(c) ? c : focustop(selmon), NULL, 1);
	motionnotify(0, NULL, 0, 0, 0, 0);
	wl_list_remove(&listener->link);
}

/* (Re)loads the cursor theme, if it isn't the one in use */
void
applycursor(void)
{
	static char envtheme[256], theme[256];
	static int size, first = 1;
	const char *want;
	char num[16];

	if (first && getenv("XCURSOR_THEME"))
		snprintf(envtheme, sizeof(envtheme), "%s", getenv("XCURSOR_THEME"));
	first = 0;
	want = xcursor_theme ? xcursor_theme : envtheme;
	if (cursor_mgr && size == xcursor_size && !strcmp(theme, want))
		return;
	snprintf(theme, sizeof(theme), "%s", want);
	size = xcursor_size;

	if (cursor_mgr) {
		wlr_cursor_unset_image(cursor);
		wlr_xcursor_manager_destroy(cursor_mgr);
	}
	cursor_mgr = wlr_xcursor_manager_create(*theme ? theme : NULL, size);
	/* the programs started from now on use the same one */
	snprintf(num, sizeof(num), "%d", size);
	setenv("XCURSOR_SIZE", num, 1);
	if (*theme)
		setenv("XCURSOR_THEME", theme, 1);
	else
		unsetenv("XCURSOR_THEME");
	wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
}

void
inputdevice(struct wl_listener *listener, void *data)
{
	/* This event is raised by the backend when a new input device becomes
	 * available. */
	struct wlr_input_device *device = data;
	uint32_t caps;

	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		createkeyboard(wlr_keyboard_from_input_device(device));
		break;
	case WLR_INPUT_DEVICE_POINTER:
		createpointer(wlr_pointer_from_input_device(device));
		break;
	case WLR_INPUT_DEVICE_TOUCH:
		createtouch(wlr_touch_from_input_device(device));
		break;
	case WLR_INPUT_DEVICE_TABLET:
		createtablet(device);
		break;
	case WLR_INPUT_DEVICE_TABLET_PAD:
		createtabletpad(device);
		break;
	default:
		break;
	}

	/* We need to let the wlr_seat know what our capabilities are, which is
	 * communiciated to the client. In azoth we always have a cursor, even if
	 * there are no pointer devices, so we always include that capability. */
	/* TODO do we actually require a cursor? */
	caps = WL_SEAT_CAPABILITY_POINTER;
	if (device->type == WLR_INPUT_DEVICE_TOUCH
			|| seat->capabilities & WL_SEAT_CAPABILITY_TOUCH)
		caps |= WL_SEAT_CAPABILITY_TOUCH;
	if (!wl_list_empty(&kb_group->wlr_group->devices))
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	wlr_seat_set_capabilities(seat, caps);
}

void
requeststartdrag(struct wl_listener *listener, void *data)
{
	struct wlr_seat_request_start_drag_event *event = data;

	if (wlr_seat_validate_pointer_grab_serial(seat, event->origin,
			event->serial))
		wlr_seat_start_pointer_drag(seat, event->drag, event->serial);
	else
		wlr_data_source_destroy(event->drag->source);
}

void
setcursor(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client provides a cursor image */
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	/* If we're "grabbing" the cursor, don't use the client's image, we will
	 * restore it after "grabbing" sending a leave event, followed by a enter
	 * event, which will result in the client requesting set the cursor surface */
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	/* This can be sent by any client, so we check to make sure this one
	 * actually has pointer focus first. If so, we can tell the cursor to
	 * use the provided surface as the cursor image. It will set the
	 * hardware cursor on the output that it's currently on and continue to
	 * do so as the cursor moves between outputs. */
	if (event->seat_client == seat->pointer_state.focused_client)
		wlr_cursor_set_surface(cursor, event->surface,
				event->hotspot_x, event->hotspot_y);
}

void
setcursorshape(struct wl_listener *listener, void *data)
{
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
	if (cursor_mode != CurNormal && cursor_mode != CurPressed)
		return;
	/* This can be sent by any client, so we check to make sure this one
	 * actually has pointer focus first. If so, we can tell the cursor to
	 * use the provided cursor shape. */
	if (event->seat_client == seat->pointer_state.focused_client)
		wlr_cursor_set_xcursor(cursor, cursor_mgr,
				wlr_cursor_shape_v1_name(event->shape));
}

void
setpsel(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client wants to set the selection,
	 * usually when the user copies something. wlroots allows compositors to
	 * ignore such requests if they so choose, but in azoth we always honor them
	 */
	struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(seat, event->source, event->serial);
}

void
setsel(struct wl_listener *listener, void *data)
{
	/* This event is raised by the seat when a client wants to set the selection,
	 * usually when the user copies something. wlroots allows compositors to
	 * ignore such requests if they so choose, but in azoth we always honor them
	 */
	struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(seat, event->source, event->serial);
}

void
startdrag(struct wl_listener *listener, void *data)
{
	struct wlr_drag *drag = data;

	wl_signal_add(&drag->events.destroy, &drag_destroy);
	if (drag->icon)
		drag->icon->data = &wlr_scene_drag_icon_create(drag_icon, drag->icon)->node;
}
