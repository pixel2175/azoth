/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* Columns side by side on a strip that scrolls to keep the focused one in view.
 * The windows of a column are tiled from top to bottom, in the order of the
 * clients list */

void
scroll(Monitor *m)
{
	Client *c, *focus = focusedtile(m);
	int i, ncols = 0, x, total = 0, fx = 0, fw = 0, *offset, center, mid;

	wl_list_for_each(c, &clients, link)
		if (incolumns(c, m) && c->column >= ncols)
			ncols = c->column + 1;
	if (!focus)
		return;

	for (i = 0; i < ncols; i++) {
		wl_list_for_each(c, &clients, link) {
			if (incolumns(c, m) && c->column == i) {
				int w = (int)roundf(m->w.width * columnwidth(c));

				if (i == focus->column) {
					fx = total;
					fw = w;
				}
				total += w;
				break;
			}
		}
	}

	offset = scrolloffset(m, m->ws);
	mid = fx - (m->w.width - fw) / 2; /* where the focused column is centered */
	center = centerfocused || m->centerws == m->ws + 1;
	if (m->centerws == m->ws + 1)
		m->centerws = 0;
	/* but not while dragging, so that the columns hold still under the pointer */
	if (!dragged) {
		/* scroll as little as needed */
		if (fx + fw > *offset + m->w.width)
			*offset = fx + fw - m->w.width;
		if (fx < *offset)
			*offset = fx;
		if (center)
			*offset = mid;
	}
	/* a gap is left at a side only to keep the focused column where it is */
	*offset = MAX(MIN(0, mid), MIN(*offset, MAX(total - m->w.width, fx)));

	for (i = 0, x = 0; i < ncols; i++) {
		int n = 0, j = 0, y = 0, w = 0;

		wl_list_for_each(c, &clients, link) {
			if (incolumns(c, m) && c->column == i) {
				w = (int)roundf(m->w.width * columnwidth(c));
				n += !c->isfullscreen;
			}
		}
		wl_list_for_each(c, &clients, link) {
			if (!incolumns(c, m) || c->column != i || c->isfullscreen)
				continue;
			resize(c, (struct wlr_box){.x = m->w.x + x - *offset, .y = m->w.y + y,
					.width = w, .height = (m->w.height - y) / (n - j)}, 0);
			y += c->geom.height;
			j++;
		}
		x += w;
	}
}

/* Scrolls the focused column to the middle of the output */
void
centercolumn(const Arg *arg)
{
	if (!selmon || !focusedtile(selmon))
		return;
	selmon->centerws = selmon->ws + 1;
	arrange(selmon);
}
