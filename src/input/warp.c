/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* Runs the action of the corner the pointer has just reached */
void
hotcorner(void)
{
	Monitor *m = xytomon(cursor->x, cursor->y);
	const Corner *c;
	int left, right, top, bottom, corner = 0;

	if (!m)
		return;
	left = cursor->x < m->m.x + 1;
	right = cursor->x >= m->m.x + m->m.width - 1;
	top = cursor->y < m->m.y + 1;
	bottom = cursor->y >= m->m.y + m->m.height - 1;
	if ((left || right) && (top || bottom))
		corner = 1 + (bottom ? 2 : 0) + (right ? 1 : 0);
	if (corner == m->corner)
		return;
	m->corner = corner;
	if (!corner)
		return;
	c = &corners[corner - 1];
	/* while dragging a window, only the overview */
	if (!c->func || (cursor_mode == CurMove && c->func != toggleoverview
			&& c->func != setoverview))
		return;
	selmon = m;
	c->func(&c->arg);
}

FocusState
focusstate(void)
{
	FocusState s = {.m = selmon, .overview = overview};

	if (selmon && (s.c = focustop(selmon)))
		s.box = s.c->geom;
	return s;
}

/* warp-mouse-to-focus: if the focus or the focused window's place is no longer
 * what it was before, brings the pointer along unless it is already there.
 * Without a window it goes to the middle of the selected output */
void
warpcursor(FocusState before)
{
	FocusState now = focusstate();
	const struct wlr_box *box;
	struct wlr_box zoomed, onscreen;

	if (!warpmouse || !now.m || locked || seat->drag
			|| cursor_mode != CurNormal
			|| (now.c == before.c && now.m == before.m
			&& now.overview == before.overview
			&& wlr_box_equal(&now.box, &before.box)))
		return;

	if (now.c) {
		box = &now.box;
		if (now.overview && now.c->mon) {
			zoomed = overviewtarget((Client *)now.c);
			box = wlr_box_intersection(&onscreen, &zoomed, &now.c->mon->m)
					? &onscreen : &zoomed;
		}
		if (wlr_box_empty(box)
				|| wlr_box_contains_point(box, cursor->x, cursor->y))
			return;
	} else {
		box = &now.m->m;
		if (xytomon(cursor->x, cursor->y) == now.m)
			return;
	}

	wlr_cursor_warp_closest(cursor, NULL,
			box->x + box->width / 2.0, box->y + box->height / 2.0);
	/* the window under the pointer gets its events */
	motionnotify(0, NULL, 0, 0, 0, 0);
}
