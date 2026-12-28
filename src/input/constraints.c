/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static void cursorwarptohint(void);
static void destroypointerconstraint(struct wl_listener *listener, void *data);

void
createpointerconstraint(struct wl_listener *listener, void *data)
{
	PointerConstraint *pointer_constraint = ecalloc(1, sizeof(*pointer_constraint));
	pointer_constraint->constraint = data;
	LISTEN(&pointer_constraint->constraint->events.destroy,
			&pointer_constraint->destroy, destroypointerconstraint);
}

void
cursorconstrain(struct wlr_pointer_constraint_v1 *constraint)
{
	struct wlr_pointer_constraint_v1 *old = active_constraint;
	if (old == constraint)
		return;

	/* Set first: deactivating a oneshot constraint destroys it, and
	 * destroypointerconstraint() would warp the cursor back to its hint */
	active_constraint = constraint;
	if (old)
		wlr_pointer_constraint_v1_send_deactivated(old);
	if (constraint)
		wlr_pointer_constraint_v1_send_activated(constraint);
}

void
cursorwarptohint(void)
{
	Client *c = NULL;
	double sx = active_constraint->current.cursor_hint.x;
	double sy = active_constraint->current.cursor_hint.y;

	toplevel_from_wlr_surface(active_constraint->surface, &c, NULL);
	if (c && active_constraint->current.cursor_hint.enabled) {
		wlr_cursor_warp(cursor, NULL, sx + c->geom.x + c->bw, sy + c->geom.y + c->bw);
		wlr_seat_pointer_warp(active_constraint->seat, sx, sy);
	}
}

void
destroypointerconstraint(struct wl_listener *listener, void *data)
{
	PointerConstraint *pointer_constraint = wl_container_of(listener, pointer_constraint, destroy);

	if (active_constraint == pointer_constraint->constraint) {
		cursorwarptohint();
		active_constraint = NULL;
	}

	wl_list_remove(&pointer_constraint->destroy.link);
	free(pointer_constraint);
}
