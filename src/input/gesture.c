/* See licenses/LICENSE for copyright and license details. */
/* Three finger swipes on the touchpad: sideways scrolls the columns, up and
 * down changes the workspace */
#include "core/azoth.h"
#include "window/client.h"

#define THRESHOLD 16 /* travel before the direction of a swipe is known */
#define WSDISTANCE 300 /* travel from one workspace to the next */
#define COMMIT 0.3 /* share of the way that is enough to switch */
#define FLICK 8 /* so is a last step this fast */

int panning;

static enum { NoSwipe, Undecided, Sideways, Vertical } state;
static Monitor *mon;
static int ws;
static double sx, sy; /* travel not acted on yet */
static double from;   /* workspaces away from the shown one at the start */
static double last;   /* the last vertical step */

/* The output may have been unplugged during the swipe */
static int
monalive(void)
{
	Monitor *m;

	wl_list_for_each(m, &mons, link)
		if (m == mon)
			return 1;
	return 0;
}

/* Focuses the column nearest the middle, which scrolls it into view */
static void
panend(void)
{
	Client *c, *best = NULL;
	int dist, bestdist = INT_MAX;

	if (monalive())
		wl_list_for_each(c, &clients, link) {
			if (c->mon != mon || c->ws != ws || c->isfloating || c == dragged)
				continue;
			dist = abs(c->geom.x + c->geom.width / 2
					- (mon->w.x + mon->w.width / 2));
			if (dist < bestdist) {
				best = c;
				bestdist = dist;
			}
		}
	panning = 0;
	if (best) {
		mon->snapuntil = 0;
		focusclient(best, NULL, 1);
		arrange(mon);
	}
}

/* Puts the workspaces where the fingers have them */
static void
follow(void)
{
	Client *c;
	double pos = mon->ws + from - sy / WSDISTANCE; /* fingers up: the next */
	int count = workspacecount(mon);

	/* one at a time, and not past the ends */
	pos = MAX(pos, MAX(mon->ws - 1, 0));
	pos = MIN(pos, MIN(mon->ws + 1, count - 1));
	springset(&mon->wsview, pos);
	wlr_scene_node_set_enabled(&mon->fullscreen_bg->node, 0);
	wl_list_for_each(c, &clients, link)
		if (c->mon == mon)
			placeclient(c);
	redraw(mon);
	wlr_output_schedule_frame(mon->wlr_output);
}

/* Slides on to the workspace the swipe was heading for, or back */
static void
release(int cancelled)
{
	double away;
	int target;
	FocusState before;

	if (!monalive())
		return;
	mon->swiping = 0;
	away = springvalue(&mon->wsview) - mon->ws;
	target = mon->ws;
	if (!cancelled && (away > COMMIT || (away > 0 && last < -FLICK)))
		target++;
	else if (!cancelled && (away < -COMMIT || (away < 0 && last > FLICK)))
		target--;

	if (target != mon->ws && target >= 0 && target < workspacecount(mon)) {
		before = focusstate();
		selmon = mon;
		showworkspace(mon, target);
		warpcursor(before);
	} else {
		springto(&mon->wsview, mon->ws, AnimWorkspace, mon);
		arrange(mon);
	}
	/* one more pass puts everything in place, even without animations */
	mon->animating = 1;
	wlr_output_schedule_frame(mon->wlr_output);
}

void
swipebegin(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_swipe_begin_event *event = data;

	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	if (locked || cursor_mode != CurNormal || event->fingers != 3
			|| !(mon = xytomon(cursor->x, cursor->y)))
		return;
	state = Undecided;
	ws = mon->ws;
	sx = sy = 0;
}

void
swipeupdate(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_swipe_update_event *event = data;
	double ox, oy, scale = 1;
	int step;

	if (state == NoSwipe || locked || !monalive())
		return;
	wlr_idle_notifier_v1_notify_activity(idle_notifier, seat);
	sx += event->dx;
	sy += event->dy;

	if (state == Undecided) {
		if (hypot(sx, sy) < THRESHOLD)
			return;
		state = fabs(sx) > fabs(sy) ? Sideways : Vertical;
		panning = state == Sideways;
		if (state == Vertical) {
			mon->swiping = 1;
			from = springvalue(&mon->wsview) - mon->ws;
			sy = 0; /* no jump */
			last = 0;
		}
	}

	if (state == Sideways) {
		if (overview)
			wsorigin(mon, ws, &ox, &oy, &scale);
		/* the columns follow the fingers, the rest of a pixel is kept */
		step = (int)(sx / scale);
		if (!step)
			return;
		sx -= step * scale;
		*scrolloffset(mon, ws) -= step;
		/* at once, without animations */
		mon->snapuntil = animnow() + TRANSACTION_TIMEOUT;
		arrange(mon);
		return;
	}

	last = event->dy;
	follow();
}

void
swipeend(struct wl_listener *listener, void *data)
{
	struct wlr_pointer_swipe_end_event *event = data;

	if (state == Sideways)
		panend();
	else if (state == Vertical)
		release(event->cancelled || locked);
	state = NoSwipe;
}
