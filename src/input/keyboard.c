/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "input/ime.h"

/* physical keyboards, to give them a new keymap */
typedef struct {
	struct wl_list link;
	struct wlr_keyboard *keyboard;
	struct wl_listener destroy;
} Physical;
static struct wl_list physical = {&physical, &physical};

static void forgetkeyboard(struct wl_listener *listener, void *data);
static const Bind *keybinding(uint32_t mods, xkb_keysym_t sym);
static void keypress(struct wl_listener *listener, void *data);
static void keypressmod(struct wl_listener *listener, void *data);
static int keyrepeat(void *data);

void
createkeyboard(struct wlr_keyboard *keyboard)
{
	Physical *p;

	/* Set the keymap to match the group keymap */
	wlr_keyboard_set_keymap(keyboard, kb_group->wlr_group->keyboard.keymap);

	/* Add the new keyboard to the group */
	wlr_keyboard_group_add_keyboard(kb_group->wlr_group, keyboard);

	p = ecalloc(1, sizeof(*p));
	p->keyboard = keyboard;
	LISTEN(&keyboard->base.events.destroy, &p->destroy, forgetkeyboard);
	wl_list_insert(&physical, &p->link);
}

static void
forgetkeyboard(struct wl_listener *listener, void *data)
{
	Physical *p = wl_container_of(listener, p, destroy);

	wl_list_remove(&p->destroy.link);
	wl_list_remove(&p->link);
	free(p);
}

void
applykeyboards(int newkeymap)
{
	struct xkb_context *context;
	struct xkb_keymap *keymap = NULL;
	Physical *p;

	wlr_keyboard_set_repeat_info(&kb_group->wlr_group->keyboard, repeat_rate, repeat_delay);
	if (!newkeymap)
		return;
	if ((context = xkb_context_new(XKB_CONTEXT_NO_FLAGS)))
		keymap = xkb_keymap_new_from_names(context, &xkb_rules,
				XKB_KEYMAP_COMPILE_NO_FLAGS);
	if (keymap) {
		wl_list_for_each(p, &physical, link)
			wlr_keyboard_set_keymap(p->keyboard, keymap);
		wlr_keyboard_set_keymap(&kb_group->wlr_group->keyboard, keymap);
		xkb_keymap_unref(keymap);
	}
	xkb_context_unref(context);
}

KeyboardGroup *
createkeyboardgroup(void)
{
	KeyboardGroup *group = ecalloc(1, sizeof(*group));
	struct xkb_context *context;
	struct xkb_keymap *keymap;

	group->wlr_group = wlr_keyboard_group_create();
	group->wlr_group->data = group;

	/* Prepare an XKB keymap and assign it to the keyboard group. */
	context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	if (!(keymap = xkb_keymap_new_from_names(context, &xkb_rules,
				XKB_KEYMAP_COMPILE_NO_FLAGS)))
		die("failed to compile keymap");

	wlr_keyboard_set_keymap(&group->wlr_group->keyboard, keymap);
	xkb_keymap_unref(keymap);
	xkb_context_unref(context);

	wlr_keyboard_set_repeat_info(&group->wlr_group->keyboard, repeat_rate, repeat_delay);

	/* Set up listeners for keyboard events */
	LISTEN(&group->wlr_group->keyboard.events.key, &group->key, keypress);
	LISTEN(&group->wlr_group->keyboard.events.modifiers, &group->modifiers, keypressmod);

	group->key_repeat_source = wl_event_loop_add_timer(event_loop, keyrepeat, group);

	/* A seat can only have one keyboard, but this is a limitation of the
	 * Wayland protocol - not wlroots. We assign all connected keyboards to the
	 * same wlr_keyboard_group, which provides a single wlr_keyboard interface for
	 * all of them. Set this combined wlr_keyboard as the seat keyboard.
	 */
	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	return group;
}

void
destroykeyboardgroup(struct wl_listener *listener, void *data)
{
	KeyboardGroup *group = wl_container_of(listener, group, destroy);
	wl_event_source_remove(group->key_repeat_source);
	wl_list_remove(&group->key.link);
	wl_list_remove(&group->modifiers.link);
	wl_list_remove(&group->destroy.link);
	wlr_keyboard_group_destroy(group->wlr_group);
	free(group);
}

/* The keypad's Enter does what Return does, unless bound itself */
const Bind *
keybinding(uint32_t mods, xkb_keysym_t sym)
{
	const Bind *b = findbind(BindKey, mods, sym, overviewinput());

	return !b && sym == XKB_KEY_KP_Enter ? keybinding(mods, XKB_KEY_Return) : b;
}

void
keypress(struct wl_listener *listener, void *data)
{
	/* This event is raised when a key is pressed or released. */
	KeyboardGroup *group = wl_container_of(listener, group, key);
	struct wlr_keyboard_key_event *event = data;

	/* Translate libinput keycode -> xkbcommon */
	uint32_t keycode = event->keycode + 8;
	struct wlr_keyboard *kb = &group->wlr_group->keyboard;
	xkb_layout_index_t layout = xkb_state_key_get_layout(kb->xkb_state, keycode);
	int handled = 0, repeats = 0;

	// Get the keysyms for level 0 (normal) and level 1 (shifted)
	// Only one keysym for each level:
	// multiple keysyms per keycode don't really exist in the real world
	for (int i = 0; i < 2; i++)
		group->keysyms[i] = keymap_get_one_sym_by_level(kb->keymap, keycode, layout, i);
	group->mods = wlr_keyboard_get_modifiers(&group->wlr_group->keyboard);

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);

	/* On _press_ if there is no active screen locker,
	 * attempt to process a compositor keybinding. */
	if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		for (int i = 0; i < 2; i++) {
			const Bind *key = keybinding(group->mods, group->keysyms[i]);
			FocusState before;

			if (key && (!locked || key->allowlocked)) {
				if (event->keycode < LENGTH(consumed))
					consumed[event->keycode] = 1;
				logmsg(LogDebug, "azoth.input", "binding matched: keycode %u, modifiers 0x%x",
						event->keycode, group->mods);
				forgetgrab();
				before = focusstate();
				key->func(&key->arg);
				warpcursor(before);
				handled = 1;
				repeats = !key->norepeat;
				break;
			}
		}
		if (!handled && !(group->keysyms[0] >= XKB_KEY_Shift_L
				&& group->keysyms[0] <= XKB_KEY_Hyper_R)) {
			FocusState before = focusstate();

			if (overviewkey(group->keysyms[0], group->mods)) {
				warpcursor(before);
				if (event->keycode < LENGTH(consumed))
					consumed[event->keycode] = 1;
				handled = 1;
			}
		}
	}

	if (repeats && group->wlr_group->keyboard.repeat_info.delay > 0)
		wl_event_source_timer_update(group->key_repeat_source,
				group->wlr_group->keyboard.repeat_info.delay);
	else
		wl_event_source_timer_update(group->key_repeat_source, 0);

	if (handled)
		return;

	if (event->keycode < LENGTH(consumed) && consumed[event->keycode]) {
		if (event->state == WL_KEYBOARD_KEY_STATE_RELEASED)
			consumed[event->keycode] = 0;
		return; /* Don't pass to the client the release event of a handled key-press */
	}

	if (input_method_keyboard_grab_forward_key(group, event))
		return;
	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	/* Pass unhandled keycodes along to the client. */
	wlr_seat_keyboard_notify_key(seat, event->time_msec,
			event->keycode, event->state);
}

void
keypressmod(struct wl_listener *listener, void *data)
{
	/* This event is raised when a modifier key, such as shift or alt, is
	 * pressed. We simply communicate this to the client. */
	KeyboardGroup *group = wl_container_of(listener, group, modifiers);

	if (input_method_keyboard_grab_forward_modifiers(group))
		return;

	wlr_seat_set_keyboard(seat, &group->wlr_group->keyboard);
	/* Send modifiers to the client. */
	wlr_seat_keyboard_notify_modifiers(seat,
			&group->wlr_group->keyboard.modifiers);
}

int
keyrepeat(void *data)
{
	KeyboardGroup *group = data;
	/* a vt switch takes the keyboard mid-press and the release never arrives */
	if (locked || group->wlr_group->keyboard.repeat_info.rate <= 0
			|| (session && !session->active))
		return 0;

	wl_event_source_timer_update(group->key_repeat_source,
			1000 / group->wlr_group->keyboard.repeat_info.rate);

	for (int i = 0; i < 2; i++) {
		const Bind *key = keybinding(group->mods, group->keysyms[i]);
		if (key) {
			if (!key->norepeat) {
				FocusState before = focusstate();

				key->func(&key->arg);
				warpcursor(before);
			}
			break;
		}
	}

	return 0;
}

void
virtualkeyboard(struct wl_listener *listener, void *data)
{
	struct wlr_virtual_keyboard_v1 *kb = data;
	/* virtual keyboards shouldn't share keyboard group */
	KeyboardGroup *group = createkeyboardgroup();
	group->virtual_keyboard = &kb->keyboard;
	/* Set the keymap to match the group keymap */
	wlr_keyboard_set_keymap(&kb->keyboard, group->wlr_group->keyboard.keymap);
	LISTEN(&kb->keyboard.base.events.destroy, &group->destroy, destroykeyboardgroup);

	/* Add the new keyboard to the group */
	wlr_keyboard_group_add_keyboard(group->wlr_group, &kb->keyboard);
	wlr_seat_set_capabilities(seat, seat->capabilities | WL_SEAT_CAPABILITY_KEYBOARD);
}
