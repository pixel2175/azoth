/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* to apply new settings to the devices already there */
typedef struct {
	struct wl_list link;
	struct wlr_pointer *pointer;
	struct wl_listener destroy;
} Pointer;
static struct wl_list pointers = {&pointers, &pointers};

static void forgetpointer(struct wl_listener *listener, void *data);

static void
configuremouse(struct libinput_device *device)
{
	if (libinput_device_config_send_events_get_modes(device))
		libinput_device_config_send_events_set_mode(device, mouse_off
				? LIBINPUT_CONFIG_SEND_EVENTS_DISABLED
				: LIBINPUT_CONFIG_SEND_EVENTS_ENABLED);

	if (libinput_device_config_scroll_has_natural_scroll(device))
		libinput_device_config_scroll_set_natural_scroll_enabled(device,
				mouse_natural_scrolling);

	if (libinput_device_config_left_handed_is_available(device))
		libinput_device_config_left_handed_set(device, mouse_left_handed);

	if (libinput_device_config_middle_emulation_is_available(device))
		libinput_device_config_middle_emulation_set_enabled(device,
				mouse_middle_emulation);

	if (libinput_device_config_accel_is_available(device)) {
		libinput_device_config_accel_set_profile(device, mouse_accel_profile);
		libinput_device_config_accel_set_speed(device, mouse_accel_speed);
	}
}

static void
configurepointer(struct wlr_pointer *pointer)
{
	struct libinput_device *device;
	if (wlr_input_device_is_libinput(&pointer->base)
			&& (device = wlr_libinput_get_device_handle(&pointer->base))) {

		/* only touchpads can be tapped */
		if (!libinput_device_config_tap_get_finger_count(device)) {
			configuremouse(device);
			return;
		}

		libinput_device_config_tap_set_enabled(device, tap_to_click);
		libinput_device_config_tap_set_drag_enabled(device, tap_and_drag);
		libinput_device_config_tap_set_drag_lock_enabled(device, drag_lock);
		libinput_device_config_tap_set_button_map(device, button_map);

		if (libinput_device_config_scroll_has_natural_scroll(device))
			libinput_device_config_scroll_set_natural_scroll_enabled(device, natural_scrolling);

		if (libinput_device_config_dwt_is_available(device))
			libinput_device_config_dwt_set_enabled(device, disable_while_typing);

		if (libinput_device_config_left_handed_is_available(device))
			libinput_device_config_left_handed_set(device, left_handed);

		if (libinput_device_config_middle_emulation_is_available(device))
			libinput_device_config_middle_emulation_set_enabled(device, middle_button_emulation);

		if (libinput_device_config_scroll_get_methods(device) != LIBINPUT_CONFIG_SCROLL_NO_SCROLL)
			libinput_device_config_scroll_set_method(device, scroll_method);

		if (libinput_device_config_click_get_methods(device) != LIBINPUT_CONFIG_CLICK_METHOD_NONE)
			libinput_device_config_click_set_method(device, click_method);

		if (libinput_device_config_send_events_get_modes(device))
			libinput_device_config_send_events_set_mode(device, send_events_mode);

		if (libinput_device_config_accel_is_available(device)) {
			libinput_device_config_accel_set_profile(device, accel_profile);
			libinput_device_config_accel_set_speed(device, accel_speed);
		}
	}
}

static void
forgetpointer(struct wl_listener *listener, void *data)
{
	Pointer *p = wl_container_of(listener, p, destroy);

	wl_list_remove(&p->destroy.link);
	wl_list_remove(&p->link);
	free(p);
}

void
createpointer(struct wlr_pointer *pointer)
{
	Pointer *p = ecalloc(1, sizeof(*p));

	p->pointer = pointer;
	LISTEN(&pointer->base.events.destroy, &p->destroy, forgetpointer);
	wl_list_insert(&pointers, &p->link);
	configurepointer(pointer);
	wlr_cursor_attach_input_device(cursor, &pointer->base);
}

void
applypointers(void)
{
	Pointer *p;

	wl_list_for_each(p, &pointers, link)
		configurepointer(p->pointer);
}

void
virtualpointer(struct wl_listener *listener, void *data)
{
	struct wlr_virtual_pointer_v1_new_pointer_event *event = data;
	struct wlr_input_device *device = &event->new_pointer->pointer.base;

	wlr_cursor_attach_input_device(cursor, device);
	if ((device->data = event->suggested_output))
		wlr_cursor_map_input_to_output(cursor, device, event->suggested_output);
	wlr_seat_set_capabilities(seat, seat->capabilities | WL_SEAT_CAPABILITY_POINTER);
}
