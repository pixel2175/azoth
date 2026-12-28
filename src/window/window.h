/* See licenses/LICENSE for copyright and license details. */
/* functions shared between files */
void applygeom(Client *c);
void applyrules(Client *c);
void floatwindow(Client *c, int floating);
void floatingbox(Client *c, struct wlr_box *box);
void switchfocusfloating(const Arg *arg);
void movecolumnorfloating(const Arg *arg);
void focusclient(Client *c, LayerSurface *l, int lift);
void focusstack(const Arg *arg);
Client *focustop(Monitor *m);
void killclient(const Arg *arg);
void resize(Client *c, struct wlr_box geo, int interact);
void setfloating(Client *c, int floating);
void setfullscreen(Client *c, int fullscreen);
void changewidth(const Arg *arg);
void setmon(Client *c, Monitor *m, int ws);
void togglefloating(const Arg *arg);
void togglefullscreen(const Arg *arg);
void urgent(struct wl_listener *listener, void *data);
void zoom(const Arg *arg);
void toggleoverview(const Arg *arg);
void setoverview(const Arg *arg);
void focuswindow(const Arg *arg);
void focuswindoworworkspace(const Arg *arg);
void focuscolumn(const Arg *arg);
void movewindow(const Arg *arg);
void movewindoworworkspace(const Arg *arg);
