/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"
#include "../input/ime.h"

static void commitlocksurface(struct wl_listener *listener, void *data);
static void createlocksurface(struct wl_listener *listener, void *data);
static void destroylock(SessionLock *lock, int unlock);
static void destroysessionlock(struct wl_listener *listener, void *data);
static void unlocksession(struct wl_listener *listener, void *data);

static struct wlr_session_lock_v1 *cur_lock;

void
commitlocksurface(struct wl_listener *listener, void *data)
{
	Monitor *m = wl_container_of(listener, m, commit_lock_surface);

	if (!m->lock_surface->surface->mapped)
		return;

	wl_list_remove(&m->commit_lock_surface.link);
	wl_list_init(&m->commit_lock_surface.link);

	motionnotify(0, NULL, 0, 0, 0, 0);
}

void
createlocksurface(struct wl_listener *listener, void *data)
{
	SessionLock *lock = wl_container_of(listener, lock, new_surface);
	struct wlr_session_lock_surface_v1 *lock_surface = data;
	Monitor *m = lock_surface->output->data;
	struct wlr_scene_tree *scene_tree = lock_surface->surface->data
			= wlr_scene_subsurface_tree_create(lock->scene, lock_surface->surface);
	m->lock_surface = lock_surface;

	wlr_scene_node_set_position(&scene_tree->node, m->m.x, m->m.y);
	wlr_session_lock_surface_v1_configure(lock_surface, m->m.width, m->m.height);

	LISTEN(&lock_surface->events.destroy, &m->destroy_lock_surface, destroylocksurface);
	LISTEN(&lock_surface->surface->events.commit, &m->commit_lock_surface, commitlocksurface);

	if (m == selmon)
		client_notify_enter(lock_surface->surface, wlr_seat_get_keyboard(seat));
}

void
destroylock(SessionLock *lock, int unlock)
{
	Monitor *m;

	wlr_seat_keyboard_notify_clear_focus(seat);
	if ((locked = !unlock))
		goto destroy;

	wlr_scene_node_set_enabled(&locked_bg->node, 0);
	/* The lock surfaces are destroyed after this: don't give them the pointer */
	wlr_scene_node_set_enabled(&lock->scene->node, 0);

	/* Give the keyboard back to a layer surface that wants it exclusively,
	 * which focusclient() then leaves it to */
	wl_list_for_each(m, &mons, link)
		arrangelayers(m);
	focusclient(focustop(selmon), NULL, 0);
	motionnotify(0, NULL, 0, 0, 0, 0);

destroy:
	wl_list_remove(&lock->new_surface.link);
	wl_list_remove(&lock->unlock.link);
	wl_list_remove(&lock->destroy.link);

	wlr_scene_node_destroy(&lock->scene->node);
	cur_lock = NULL;
	free(lock);
}

void
destroylocksurface(struct wl_listener *listener, void *data)
{
	Monitor *m = wl_container_of(listener, m, destroy_lock_surface);
	struct wlr_session_lock_surface_v1 *surface, *lock_surface = m->lock_surface;

	m->lock_surface = NULL;
	lock_surface->surface->data = NULL;
	wl_list_remove(&m->destroy_lock_surface.link);
	wl_list_remove(&m->commit_lock_surface.link);

	if (lock_surface->surface != seat->keyboard_state.focused_surface)
		return;

	if (!locked) {
		focusclient(focustop(selmon), NULL, 1);
		return;
	}

	/* The surface being destroyed is still in the list */
	if (cur_lock) {
		wl_list_for_each(surface, &cur_lock->surfaces, link) {
			if (surface != lock_surface) {
				client_notify_enter(surface->surface, wlr_seat_get_keyboard(seat));
				return;
			}
		}
	}
	wlr_seat_keyboard_clear_focus(seat);
}

void
destroysessionlock(struct wl_listener *listener, void *data)
{
	SessionLock *lock = wl_container_of(listener, lock, destroy);
	destroylock(lock, 0);
}

void
locksession(struct wl_listener *listener, void *data)
{
	struct wlr_session_lock_v1 *session_lock = data;
	SessionLock *lock;
	wlr_scene_node_set_enabled(&locked_bg->node, 1);
	if (cur_lock) {
		wlr_session_lock_v1_destroy(session_lock);
		return;
	}
	lock = session_lock->data = ecalloc(1, sizeof(*lock));
	/* The keyboard grab of a popup or of a drag would keep the focus from
	 * changing, and focusclient() leaves it to a layer surface that has it
	 * exclusively */
	overviewset(0);
	wlr_seat_keyboard_end_grab(seat);
	focusclient(NULL, NULL, 0);
	input_method_relay_set_focus(input_method_relay, NULL);
	wlr_seat_keyboard_notify_clear_focus(seat);

	lock->scene = wlr_scene_tree_create(layers[LyrBlock]);
	cur_lock = lock->lock = session_lock;
	locked = 1;

	/* Cancel any interactive move/resize and take the pointer focus away
	 * from the clients below the lock screen */
	dragcancel(grabc);
	cursor_mode = CurNormal;
	grabc = NULL;
	motionnotify(0, NULL, 0, 0, 0, 0);

	LISTEN(&session_lock->events.new_surface, &lock->new_surface, createlocksurface);
	LISTEN(&session_lock->events.destroy, &lock->destroy, destroysessionlock);
	LISTEN(&session_lock->events.unlock, &lock->unlock, unlocksession);

	wlr_session_lock_v1_send_locked(session_lock);
}

void
unlocksession(struct wl_listener *listener, void *data)
{
	SessionLock *lock = wl_container_of(listener, lock, unlock);
	destroylock(lock, 1);
}
