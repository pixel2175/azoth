/* See licenses/LICENSE for copyright and license details. */
/* Animations. Included by core/azoth.h */

/* value and velocity of an animation begun at start. Returns 0 once over */
int sample(int kind, double from, double to, double v0, double start,
		double *value, double *velocity);
double springvalue(const Spring *s);
int springactive(const Spring *s);
void springto(Spring *s, double to, int kind, Monitor *m);
void springset(Spring *s, double value);
int animresizing(Client *c);
double animnow(void);
void animstart(Client *c);
double openprogress(Client *c);
int opening(Client *c);
void animclose(Client *c);
void animtick(Monitor *m);
void animcleanup(Monitor *m);
void animdrawclosing(Monitor *m, int ws, struct wlr_scene_tree *tree);

