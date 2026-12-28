/* See licenses/LICENSE for copyright and license details. */
void arrangelayers(Monitor *m);
int inbackdrop(LayerSurface *l);
void placelayer(LayerSurface *l);
void capturerequest(struct wl_listener *listener, void *data);
void checkidleinhibitor(struct wlr_surface *exclude);
void createdecoration(struct wl_listener *listener, void *data);
void createidleinhibitor(struct wl_listener *listener, void *data);
void createlayersurface(struct wl_listener *listener, void *data);
void createnotify(struct wl_listener *listener, void *data);
void createpopup(struct wl_listener *listener, void *data);
void destroylocksurface(struct wl_listener *listener, void *data);
void destroynotify(struct wl_listener *listener, void *data);
void fullscreennotify(struct wl_listener *listener, void *data);
void locksession(struct wl_listener *listener, void *data);
void mapnotify(struct wl_listener *listener, void *data);
void unmapnotify(struct wl_listener *listener, void *data);
void updatetitle(struct wl_listener *listener, void *data);
