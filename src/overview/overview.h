/* See licenses/LICENSE for copyright and license details. */
void placeclient(Client *c);
void redraw(Monitor *m);
void overviewdraw(Monitor *m);
int cornerradius(Client *c);
void drawframe(Client *c, struct wlr_scene_rect *border,
		struct wlr_scene_shadow *shadow, struct wlr_scene_blur *bl,
		const struct wlr_box *whole, const struct wlr_box *vis,
		int ox, int oy, double s, float alpha);
void drawwindow(Client *c, struct wlr_scene_tree *tree, double x, double y,
		double w, double h, double s, float alpha, const struct wlr_box *clip);
void holdclient(Client *c, int x, int y);
void clonenode(struct wlr_scene_node *node, struct wlr_scene_tree *dst,
		double x, double y, double scale, float alpha, const struct wlr_box *clip);
int overviewactive(Monitor *m);
int overviewonbar(void);
void overviewset(int open);
int overviewkey(xkb_keysym_t sym, uint32_t mods);
void overviewclick(void);
Client *overviewhit(void);
void wsorigin(Monitor *m, int ws, double *x, double *y, double *scale);
/* the overview gets the keys, unless a launcher on top of it has them */
int overviewinput(void);
const Bind *overviewaxis(unsigned int dir, uint32_t mods);
struct wlr_box overviewtarget(Client *c);
int mirrored(Client *c);
int shownbox(Client *c, struct wlr_box *box, int *clipped);
int level(Client *c);
struct wlr_box overviewbox(Client *c);
