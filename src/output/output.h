/* See licenses/LICENSE for copyright and license details. */
void arrange(Monitor *m);
void createmon(struct wl_listener *listener, void *data);
void focusmon(const Arg *arg);
char **monoff(struct wlr_output *wlr_output);
void outputmgrapply(struct wl_listener *listener, void *data);
void outputmgrtest(struct wl_listener *listener, void *data);
void powermgrsetmode(struct wl_listener *listener, void *data);
#define FOLLOW 0x100 /* tagmon: focus and pointer go along */
void tagmon(const Arg *arg);
void updatemons(struct wl_listener *listener, void *data);
Monitor *xytomon(double x, double y);
