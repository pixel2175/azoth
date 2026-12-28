/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

int
incolumns(Client *c, Monitor *m)
{
	return VISIBLEON(c, m) && !c->isfloating && c != dragged;
}

int
isscrolled(Client *c)
{
	return c->mon && c != dragged && !c->isfloating && !c->isfullscreen;
}

/* The last focused window that is in a column */
Client *
focusedtile(Monitor *m)
{
	Client *c;

	wl_list_for_each(c, &fstack, flink)
		if (incolumns(c, m) && c->column >= 0)
			return c;
	return NULL;
}

/* Makes room for a new column at pos */
static void
opencolumn(Monitor *m, int pos)
{
	Client *c;

	wl_list_for_each(c, &clients, link)
		if (incolumns(c, m) && c->column >= pos)
			c->column++;
}

/* Gives new windows a column right of the focused one, and removes gaps */
void
updatecolumns(Monitor *m)
{
	Client *c, *anchor;
	int next, min, prev = -1;

	wl_list_for_each(c, &clients, link) {
		if (c->mon != m || c == dragged)
			continue;
		if (c->isfloating) {
			c->column = -1;
		} else if (c->ws == m->ws && c->column < 0) {
			int pos = (anchor = focusedtile(m)) ? anchor->column + 1 : 0;

			opencolumn(m, pos);
			c->column = pos;
			c->colwidth = 0;
		}
	}

	for (next = 0; ; next++) {
		min = INT_MAX;
		wl_list_for_each(c, &clients, link)
			if (incolumns(c, m) && c->column > prev && c->column < min)
				min = c->column;
		if (min == INT_MAX)
			return;
		wl_list_for_each(c, &clients, link)
			if (incolumns(c, m) && c->column == min)
				c->column = next;
		prev = next;
	}
}

float
columnwidth(Client *c)
{
	return c->colwidth > 0 ? c->colwidth : c->mon->colwidth;
}

void
setcolumnwidth(Client *sel, float width)
{
	Client *c;

	wl_list_for_each(c, &clients, link)
		if (incolumns(c, sel->mon) && c->column == sel->column)
			c->colwidth = width;
}

void
columntofront(Client *sel)
{
	Client *c;
	int old = sel->column;

	wl_list_for_each(c, &clients, link) {
		if (!incolumns(c, sel->mon))
			continue;
		if (c->column == old)
			c->column = -2;
		else if (c->column < old)
			c->column++;
	}
	wl_list_for_each(c, &clients, link)
		if (incolumns(c, sel->mon) && c->column == -2)
			c->column = 0;
}

/* The window after or before sel going through the columns, with wrapping.
 * Floating windows come after the columns */
Client *
columnstep(Client *sel, int dir)
{
	Client *c, *best = NULL, *wrap = NULL;
	long key, selkey = 0, bestkey = 0, wrapkey = 0;
	int i = 0;

	wl_list_for_each(c, &clients, link) {
		if (c == sel)
			selkey = (long)(c->column < 0 ? 0xffff : c->column) * 0x10000 + i;
		i++;
	}
	i = 0;
	wl_list_for_each(c, &clients, link) {
		key = (long)(c->column < 0 ? 0xffff : c->column) * 0x10000 + i++;
		if (!VISIBLEON(c, sel->mon))
			continue;
		key *= dir;
		if (!wrap || key < wrapkey) {
			wrap = c;
			wrapkey = key;
		}
		if (key > selkey * dir && (!best || key < bestkey)) {
			best = c;
			bestkey = key;
		}
	}
	return best ? best : wrap;
}

void
movecolumn(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);
	int from, to, found = 0;

	if (!sel || !isscrolled(sel))
		return;
	from = sel->column;
	to = from + arg->i;
	wl_list_for_each(c, &clients, link)
		found |= incolumns(c, selmon) && c->column == to;
	if (!found)
		return;
	wl_list_for_each(c, &clients, link) {
		if (!incolumns(c, selmon))
			continue;
		if (c->column == from)
			c->column = to;
		else if (c->column == to)
			c->column = from;
	}
	arrange(selmon);
}

/* A window alone in its column joins the column on that side (arg->i is -1
 * or 1), one that shares its column moves out into a new one */
void
consumeorexpel(const Arg *arg)
{
	Client *c, *last = NULL, *sel = focustop(selmon);
	int shared = 0;

	if (!sel || !isscrolled(sel))
		return;
	wl_list_for_each(c, &clients, link)
		shared |= c != sel && incolumns(c, selmon) && c->column == sel->column;

	if (shared) {
		int pos = arg->i < 0 ? sel->column : sel->column + 1;

		opencolumn(selmon, pos);
		sel->column = pos;
	} else {
		wl_list_for_each(c, &clients, link)
			if (incolumns(c, selmon) && c->column == sel->column + arg->i) {
				/* a fullscreen window keeps its column to itself */
				if (c->isfullscreen)
					return;
				last = c;
			}
		if (!last)
			return;
		sel->column = last->column;
		sel->colwidth = last->colwidth;
		/* put it at the bottom */
		wl_list_remove(&sel->link);
		wl_list_insert(&last->link, &sel->link);
	}
	arrange(selmon);
}

void
maximizecolumn(const Arg *arg)
{
	Client *c, *sel = focustop(selmon);

	if (!sel || sel == dragged || sel->isfullscreen || sel->isfloating)
		return;

	if (!(c = focusedtile(selmon)))
		return;

	if (c->iscolmaximized) {
		setcolumnwidth(c, c->prevcolwidth);
		c->iscolmaximized = 0;
	} else {
		c->prevcolwidth = columnwidth(c);
		c->iscolmaximized = 1;
		setcolumnwidth(c, 1.0f);
	}

	arrange(selmon);
}
