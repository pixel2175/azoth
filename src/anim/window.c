/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* A closed window that is still fading out */
typedef struct {
	struct wl_list link;
	Monitor *mon;
	struct wlr_scene_tree *content; /* disabled copy of the window */
	struct wlr_scene_tree *shown;   /* scaled copy, rebuilt every frame */
	int x, y, width, height;
	int ws, wx, wy;                 /* for the overview */
	int fromoverview;
	double start;
} Closing;

static struct wl_list closing = {&closing, &closing};

/* the window appears: fade and grow */
void
animstart(Client *c)
{
	if (!animations || anims[AnimOpen].off)
		return;
	c->openstart = animnow();
	wlr_output_schedule_frame(c->mon->wlr_output);
}

int
opening(Client *c)
{
	double value, velocity;

	return c->openstart && sample(AnimOpen, 0, 1, 0, c->openstart, &value, &velocity);
}

/* from 0 to 1 while the window is opening, past it if the spring bounces */
double
openprogress(Client *c)
{
	double value = 1, velocity;

	if (c->openstart)
		sample(AnimOpen, 0, 1, 0, c->openstart, &value, &velocity);
	return value;
}

void
animclose(Client *c)
{
	Closing *cl;
	struct wlr_scene_node *copy;
	struct wlr_scene_tree *content;

	content = wlr_scene_tree_create(c->scene->node.parent);
	if (!(copy = snapshot(&c->scene->node, content, NULL))) {
		wlr_scene_node_destroy(&content->node);
		return;
	}
	wlr_scene_node_set_position(copy, 0, 0);
	wlr_scene_node_set_enabled(&content->node, 0);

	cl = ecalloc(1, sizeof(*cl));
	cl->mon = c->mon;
	cl->content = content;
	cl->shown = wlr_scene_tree_create(c->scene->node.parent);
	cl->x = c->scene->node.x;
	cl->y = c->scene->node.y;
	cl->width = c->current.width;
	cl->height = c->current.height;
	cl->ws = c->ws;
	cl->wx = c->current.x - c->mon->m.x;
	cl->wy = c->current.y - c->mon->m.y;
	cl->fromoverview = overviewactive(c->mon);
	cl->start = animnow();
	wl_list_insert(&closing, &cl->link);
	wlr_output_schedule_frame(c->mon->wlr_output);
}

static void
closingfree(Closing *cl)
{
	wlr_scene_node_destroy(&cl->content->node);
	wlr_scene_node_destroy(&cl->shown->node);
	wl_list_remove(&cl->link);
	free(cl);
}

void
animcleanup(Monitor *m)
{
	Closing *cl, *tmp;

	wl_list_for_each_safe(cl, tmp, &closing, link)
		if (!m || cl->mon == m)
			closingfree(cl);
}

/* Draws a closing window: the copy at x, y, as big as z times the original,
 * shrunk and faded by how far it is */
static void
drawclosing(Closing *cl, struct wlr_scene_tree *tree, double x, double y,
		double z, const struct wlr_box *clip)
{
	struct wlr_scene_node *child;
	double p, v, s;

	sample(AnimClose, 0, 1, 0, cl->start, &p, &v);
	p = MIN(MAX(p, 0), 1);
	s = 1 - 0.2 * p;
	wl_list_for_each(child, &cl->content->children, link)
		clonenode(child, tree, x + cl->width * (1 - s) / 2 * z,
				y + cl->height * (1 - s) / 2 * z,
				s * z, (float)(1 - p), clip);
}

void
animdrawclosing(Monitor *m, int ws, struct wlr_scene_tree *tree)
{
	Closing *cl;
	double x, y, z;

	wsorigin(m, ws, &x, &y, &z);
	wl_list_for_each(cl, &closing, link)
		if (cl->mon == m && cl->ws == ws)
			drawclosing(cl, tree, x + cl->wx * z, y + cl->wy * z, z, &m->m);
}

static int
tickclosing(Monitor *m)
{
	Closing *cl, *tmp;
	int busy = 0;

	wl_list_for_each_safe(cl, tmp, &closing, link) {
		double p, v;

		if (cl->mon != m)
			continue;
		if (!sample(AnimClose, 0, 1, 0, cl->start, &p, &v) || (cl->fromoverview
				&& !overviewactive(m) && cl->ws != m->ws)) {
			closingfree(cl);
			continue;
		}
		wlr_scene_node_destroy(&cl->shown->node);
		cl->shown = wlr_scene_tree_create(cl->content->node.parent);
		/* the overview draws them on their workspace */
		if (!overviewactive(m))
			drawclosing(cl, cl->shown, cl->x, cl->y, 1, &m->m);
		busy = 1;
	}
	return busy;
}

/* Called for every frame of an output */
void
animtick(Monitor *m)
{
	Client *c;
	int busy;

	busy = springactive(&m->wsview) || springactive(&m->zoom);
	wl_list_for_each(c, &clients, link) {
		if (c->mon != m)
			continue;
		busy |= springactive(&c->offx) || springactive(&c->offy)
				|| animresizing(c);
		if (c->openstart) {
			if (!opening(c))
				c->openstart = 0;
			busy = 1;
		}
	}
	busy |= tickclosing(m);

	/* one more pass after the last animation, to put everything in place */
	if (busy || m->animating) {
		wl_list_for_each(c, &clients, link)
			if (c->mon == m)
				placeclient(c);
		m->dirty = 1;
	}

	if (m->dirty)
		overviewdraw(m);

	if (!busy && m->animating) {
		arrange(m);
		motionnotify(0, NULL, 0, 0, 0, 0);
	}
	m->animating = busy;
	if (busy)
		wlr_output_schedule_frame(m->wlr_output);
}
