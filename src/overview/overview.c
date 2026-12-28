/* See licenses/LICENSE for copyright and license details. */
/* niri's overview: every output zooms out to show its workspaces stacked
 * vertically. The real windows are hidden and scaled copies are drawn, which
 * the opening animation uses too */
#include "core/azoth.h"
#include "window/client.h"

#define WSGAP 0.1 /* space between workspaces, in output heights */

int overview;

int
overviewactive(Monitor *m)
{
	return overview || (m && springactive(&m->zoom));
}

/* Bars and launchers above the overview keep working */
int
overviewonbar(void)
{
	LayerSurface *l = NULL;

	xytonode(cursor->x, cursor->y, NULL, NULL, &l, NULL, NULL);
	return l && l->layer_surface->current.layer >= ZWLR_LAYER_SHELL_V1_LAYER_TOP;
}

void
overviewset(int open)
{
	Monitor *m;
	Client *c;

	if (overview == open || (open && locked))
		return;
	overview = open;
	/* a window being dragged stays in the hand */
	if (cursor_mode != CurMove) {
		cursor_mode = CurNormal;
		grabc = NULL;
	}
	if (open) {
		wlr_seat_pointer_notify_clear_focus(seat);
		wlr_cursor_set_xcursor(cursor, cursor_mgr, "default");
	}

	wl_list_for_each(m, &mons, link) {
		if (!m->wlr_output->enabled)
			continue;
		springto(&m->zoom, open, AnimOverview, m);
		arrange(m); /* lays out every workspace */
		wl_list_for_each(c, &clients, link)
			if (c->mon == m)
				placeclient(c);
		m->animating = 1;
		m->dirty = 1;
		wlr_output_schedule_frame(m->wlr_output);
	}
}

int
overviewinput(void)
{
	return overview && !locked && !(seat->keyboard_state.focused_surface
			&& wlr_layer_surface_v1_try_from_wlr_surface(
					seat->keyboard_state.focused_surface));
}

/* Keys that have no binding. Returns 1 if the overview takes them */
int
overviewkey(xkb_keysym_t sym, uint32_t mods)
{
	Arg prev = {.i = -1}, next = {.i = 1};

	if (!overviewinput())
		return 0;
	if (CLEANMASK(mods))
		return 1;
	switch (sym) {
	case XKB_KEY_Escape:
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter: overviewset(0); break;
	case XKB_KEY_Left: focuscolumn(&prev); break;
	case XKB_KEY_Right: focuscolumn(&next); break;
	case XKB_KEY_Up: focuswindoworworkspace(&prev); break;
	case XKB_KEY_Down: focuswindoworworkspace(&next); break;
	}
	return 1;
}

/* The window under the pointer in the overview */
Client *
overviewhit(void)
{
	Client *c;
	Monitor *m = xytomon(cursor->x, cursor->y);
	int lvl;

	if (!m)
		return NULL;
	for (lvl = 2; lvl >= 0; lvl--) {
		wl_list_for_each(c, &fstack, flink) {
			struct wlr_box box;

			if (c->mon != m || level(c) != lvl || wlr_box_empty(&c->current))
				continue;
			box = overviewbox(c);
			if (wlr_box_contains_point(&box, cursor->x, cursor->y))
				return c;
		}
	}
	return NULL;
}

/* Clicking a window or a workspace goes there */
void
overviewclick(void)
{
	Client *hit = overviewhit();
	Monitor *m = xytomon(cursor->x, cursor->y);
	double x, y, s;
	int i;

	if (!m)
		return;
	selmon = m;
	if (hit) {
		Arg a = {.i = hit->ws + 1};

		viewworkspace(&a);
		focusclient(hit, NULL, 1);
	} else {
		for (i = 0; i < workspacecount(m); i++) {
			wsorigin(m, i, &x, &y, &s);
			if (cursor->x >= x && cursor->x < x + m->m.width * s
					&& cursor->y >= y && cursor->y < y + m->m.height * s) {
				Arg a = {.i = i + 1};

				viewworkspace(&a);
				break;
			}
		}
	}
	overviewset(0);
}

/* What the wheel does in the overview when no bind takes it: changes
 * workspace, sideways (or with Shift) column */
const Bind *
overviewaxis(unsigned int dir, uint32_t mods)
{
	static const Bind workspace[] = {
		{.code = AxisUp, .func = focusworkspace, .arg = {.i = -1}},
		{.code = AxisDown, .func = focusworkspace, .arg = {.i = 1}},
	}, column[] = {
		{.code = AxisLeft, .func = focuscolumn, .arg = {.i = -1}},
		{.code = AxisRight, .func = focuscolumn, .arg = {.i = 1}},
	};
	int back = dir == AxisUp || dir == AxisLeft;
	int sideways = dir == AxisLeft || dir == AxisRight
			|| (mods & WLR_MODIFIER_SHIFT);

	return sideways ? &column[!back] : &workspace[!back];
}

/* Where a window will be in the overview once everything has moved */
struct wlr_box
overviewtarget(Client *c)
{
	Monitor *m = c->mon;
	double s = overview_zoom;
	double x = m->m.x + m->m.width / 2.0 * (1 - s);
	double y = m->m.y + m->m.height / 2.0 * (1 - s)
			+ (c->ws - m->ws) * m->m.height * (1 + WSGAP) * s;

	return (struct wlr_box){
		.x = (int)lround(x + (c->geom.x - m->m.x) * s),
		.y = (int)lround(y + (c->geom.y - m->m.y) * s),
		.width = (int)lround(c->geom.width * s),
		.height = (int)lround(c->geom.height * s),
	};
}
