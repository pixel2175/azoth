/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

/* Workspaces are numbered per output and have no limit: there is always an
 * empty one after the last used one, and other empty ones go away once left */

/* set while clients are moved between outputs, to keep their numbers */
int holdworkspaces;

/* The number of workspaces, the empty one at the end included */
int
workspacecount(Monitor *m)
{
	Client *c;
	int n = 0;

	wl_list_for_each(c, &clients, link)
		if (c->mon == m && c->ws >= n)
			n = c->ws + 1;
	return MAX(n, m->ws) + 1;
}

int *
scrolloffset(Monitor *m, int ws)
{
	if (ws >= m->nscroll) {
		if (!(m->scroll = realloc(m->scroll, (ws + 1) * sizeof(*m->scroll))))
			die("realloc:");
		memset(m->scroll + m->nscroll, 0, (ws + 1 - m->nscroll) * sizeof(*m->scroll));
		m->nscroll = ws + 1;
	}
	return &m->scroll[ws];
}

/* Removes the empty workspaces that are not shown */
void
tidyworkspaces(Monitor *m)
{
	Client *c;
	int w;

	if (holdworkspaces)
		return;
	for (w = workspacecount(m) - 2; w >= 0; w--) {
		int used = w == m->ws;

		wl_list_for_each(c, &clients, link)
			used |= c->mon == m && c->ws == w;
		if (used)
			continue;
		wl_list_for_each(c, &clients, link)
			if (c->mon == m && c->ws > w)
				c->ws--;
		if (m->ws > w)
			m->ws--;
		/* keep a running slide where it is */
		if (m->wsview.to > w)
			m->wsview.to--, m->wsview.from--;
		if (m->prevws == w)
			m->prevws = -1;
		else if (m->prevws > w)
			m->prevws--;
		if (w < m->nscroll)
			memmove(&m->scroll[w], &m->scroll[w + 1],
					(--m->nscroll - w) * sizeof(*m->scroll));
	}
}

/* Makes room for a new workspace at ws, moving the later ones down */
void
insertworkspace(Monitor *m, int ws)
{
	Client *c;

	wl_list_for_each(c, &clients, link)
		if (c->mon == m && c->ws >= ws && c != dragged)
			c->ws++;
	if (m->ws >= ws)
		m->ws++;
	if (m->wsview.to >= ws)
		m->wsview.to++, m->wsview.from++;
	if (m->prevws >= ws)
		m->prevws++;
	if (ws < m->nscroll) {
		scrolloffset(m, m->nscroll); /* grows the array by one */
		memmove(&m->scroll[ws + 1], &m->scroll[ws],
				(m->nscroll - 1 - ws) * sizeof(*m->scroll));
		m->scroll[ws] = 0;
	}
}

void
showworkspace(Monitor *m, int ws)
{
	if (!m || ws < 0 || ws == m->ws)
		return;
	m->prevws = m->ws;
	m->ws = ws;
	springto(&m->wsview, ws, AnimWorkspace, m);
	focusclient(focustop(m), NULL, 1);
	arrange(m);
}

/* arg->i is 1 for the next one, -1 for the previous one */
void
focusworkspace(const Arg *arg)
{
	if (selmon && selmon->ws + arg->i < workspacecount(selmon))
		showworkspace(selmon, selmon->ws + arg->i);
}

/* arg->i is a workspace number from 1. Past the end means the empty one */
void
viewworkspace(const Arg *arg)
{
	if (selmon)
		showworkspace(selmon, MIN(arg->i, workspacecount(selmon)) - 1);
}

void
previousworkspace(const Arg *arg)
{
	if (selmon)
		showworkspace(selmon, selmon->prevws);
}

static void
moveclient(int ws, int follow)
{
	Client *sel = focustop(selmon);

	if (!sel || sel == dragged || ws < 0 || ws == sel->ws)
		return;
	/* It starts where it is. When followed, it stays there while the
	 * workspaces slide behind it, else it slides away to its new one */
	if (sel->shown) {
		springset(&sel->offy, springvalue(&sel->offy)
				+ (sel->ws - ws) * selmon->m.height);
		springto(&sel->offy, 0, AnimWorkspace, selmon);
	}
	sel->ws = ws;
	sel->column = -1;
	if (follow) {
		showworkspace(selmon, ws);
		return;
	}
	focusclient(focustop(selmon), NULL, 1);
	arrange(selmon);
	/* seen leaving, above the windows closing up */
	wlr_scene_node_raise_to_top(&sel->scene->node);
}

/* Takes the focused window to the next or previous workspace */
void
movetoworkspace(const Arg *arg)
{
	if (selmon && selmon->ws + arg->i < workspacecount(selmon))
		moveclient(selmon->ws + arg->i, 1);
}

/* Moves the focused window to a numbered workspace and stays */
void
sendtoworkspace(const Arg *arg)
{
	if (selmon)
		moveclient(MIN(arg->i, workspacecount(selmon)) - 1, 0);
}

/* Moves the focused window to a numbered workspace and goes with it */
void
movetonumworkspace(const Arg *arg)
{
	if (selmon)
		moveclient(MIN(arg->i, workspacecount(selmon)) - 1, 1);
}
