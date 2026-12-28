/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* Where c would land if dropped at x, y on workspace ws of m. Near the side of
 * a column it gets a column of its own, over the middle of one it joins it.
 * The workspace must be laid out already */
void
scrolltarget(Client *c, Monitor *m, int ws, double x, double y, Drop *drop)
{
	Client *t;
	int i, ncols = 0, left = 0, right = 0, edge = m->w.x, w, n, row, h, top, bottom;
	float share = c->colwidth > 0 ? c->colwidth : m->colwidth;

	*drop = (Drop){.m = m, .ws = ws, .newcol = 1};
	wl_list_for_each(t, &clients, link)
		if (t->mon == m && t->ws == ws && !t->isfloating && t != dragged
				&& t->column >= ncols)
			ncols = t->column + 1;

	for (i = 0; i < ncols; i++) {
		int found = 0;

		wl_list_for_each(t, &clients, link) {
			if (t->mon != m || t->ws != ws || t->isfloating || t->isfullscreen
					|| t == dragged || t->column != i)
				continue;
			left = t->geom.x;
			right = t->geom.x + t->geom.width;
			found = 1;
			break;
		}
		if (!found)
			continue;
		w = right - left;
		if (x < left + w / 4.0) {
			drop->col = i;
			edge = left;
			goto newcol;
		}
		if (x <= right - w / 4.0)
			goto join;
		drop->col = i + 1;
		edge = right;
		if (x <= right)
			goto newcol;
	}
	drop->col = ncols;

newcol:
	if (!ncols) {
		/* show the whole column it would become */
		drop->hint = (struct wlr_box){m->w.x, m->w.y,
				(int)roundf(m->w.width * share), m->w.height};
		return;
	}
	w = MIN((int)roundf(m->w.width * share), m->w.width / 4);
	drop->hint = (struct wlr_box){edge - w / 2, m->w.y, w, m->w.height};
	/* keep all of it on screen at the sides of the output */
	if (edge >= m->w.x && edge <= m->w.x + m->w.width)
		drop->hint.x = MAX(m->w.x, MIN(drop->hint.x, m->w.x + m->w.width - w));
	return;

join:
	n = row = 0;
	top = bottom = 0;
	wl_list_for_each(t, &clients, link) {
		if (t->mon != m || t->ws != ws || t->isfloating || t->isfullscreen
				|| t == dragged || t->column != i)
			continue;
		if (!n)
			top = t->geom.y;
		bottom = t->geom.y + t->geom.height;
		if (y > t->geom.y + t->geom.height / 2.0)
			row++;
		n++;
	}
	h = (bottom - top) / (n + 1);
	drop->newcol = 0;
	drop->col = i;
	drop->row = row;
	drop->hint = (struct wlr_box){left,
		MAX(top, MIN(top + (bottom - top) * row / n - h / 2, bottom - h)),
		right - left, h};
}

/* Puts c where scrolltarget() said. c is still marked as dragged */
void
scrollinsert(Client *c, const Drop *drop)
{
	Client *t, *before = NULL, *last = NULL;
	int row = 0;

	if (drop->newcol) {
		wl_list_for_each(t, &clients, link)
			if (t != c && t->mon == c->mon && t->ws == c->ws && !t->isfloating
					&& t->column >= drop->col)
				t->column++;
		c->column = drop->col;
		return;
	}
	wl_list_for_each(t, &clients, link) {
		if (t == c || t->mon != c->mon || t->ws != c->ws || t->isfloating
				|| t->isfullscreen || t->column != drop->col)
			continue;
		if (row++ == drop->row)
			before = t;
		last = t;
		c->colwidth = t->colwidth;
	}
	c->column = drop->col;
	if (!before && !last)
		return;
	wl_list_remove(&c->link);
	if (before)
		wl_list_insert(before->link.prev, &c->link);
	else
		wl_list_insert(&last->link, &c->link);
}
