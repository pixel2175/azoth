/* See licenses/LICENSE for copyright and license details. */
/* what has the focus and where, to tell whether something changed it */
typedef struct {
	const Client *c;
	const Monitor *m;
	struct wlr_box box;
	int overview;
} FocusState;
FocusState focusstate(void);
void warpcursor(FocusState before);
void hotcorner(void);
void applykeyboards(int newkeymap);
void applypointers(void);
/* interactive move, in input/drag.c */
extern Client *dragged; /* the window in the air, not part of any layout */
extern uint32_t dragbutton;
void dragbegin(Client *c);
void dragmotion(void);
void dragrelease(void);
void dragcancel(Client *c);
void dragtogglefloating(void);
void dragpan(int dir);
void axisnotify(struct wl_listener *listener, void *data);
void buttonpress(struct wl_listener *listener, void *data);
void createkeyboard(struct wlr_keyboard *keyboard);
KeyboardGroup *createkeyboardgroup(void);
void createpointer(struct wlr_pointer *pointer);
void createtablet(struct wlr_input_device *device);
void createtabletpad(struct wlr_input_device *device);
void createtouch(struct wlr_touch *touch);
/* maps a device to a region of an output, or of a box on it */
void mapinput(struct wlr_input_device *device, Monitor *m,
		const struct wlr_box *within, const double region[4]);
/* the output of that name, or NULL */
Monitor *namedmon(const char *name);
/* for what takes no touch or tablet input */
void emulatemotion(uint32_t time, double lx, double ly);
void emulatebutton(uint32_t time, uint32_t button, int down);
void tabletaxis(struct wl_listener *listener, void *data);
void tabletbutton(struct wl_listener *listener, void *data);
void tabletproximity(struct wl_listener *listener, void *data);
void tablettip(struct wl_listener *listener, void *data);
void touchcancel(struct wl_listener *listener, void *data);
void touchdown(struct wl_listener *listener, void *data);
void touchframe(struct wl_listener *listener, void *data);
void touchmotion(struct wl_listener *listener, void *data);
void touchup(struct wl_listener *listener, void *data);
/* theme and size of the cursor, from the config */
void applycursor(void);
void createpointerconstraint(struct wl_listener *listener, void *data);
void cursorconstrain(struct wlr_pointer_constraint_v1 *constraint);
void cursorframe(struct wl_listener *listener, void *data);
void destroykeyboardgroup(struct wl_listener *listener, void *data);
void inputdevice(struct wl_listener *listener, void *data);
void motionabsolute(struct wl_listener *listener, void *data);
void motionnotify(uint32_t time, struct wlr_input_device *device, double dx, double dy, double dx_unaccel, double dy_unaccel);
void motionrelative(struct wl_listener *listener, void *data);
void moveresize(const Arg *arg);
void forgetgrab(void);
void refocuspointer(void *data);
void requeststartdrag(struct wl_listener *listener, void *data);
void requestmove(struct wl_listener *listener, void *data);
void setcursor(struct wl_listener *listener, void *data);
void setcursorshape(struct wl_listener *listener, void *data);
void setpsel(struct wl_listener *listener, void *data);
void setsel(struct wl_listener *listener, void *data);
void startdrag(struct wl_listener *listener, void *data);
void virtualkeyboard(struct wl_listener *listener, void *data);
void virtualpointer(struct wl_listener *listener, void *data);
void xytonode(double x, double y, struct wlr_surface **psurface, Client **pc, LayerSurface **pl, double *nx, double *ny);
