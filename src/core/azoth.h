/* See licenses/LICENSE for copyright and license details. */
#ifndef AZOTH_H
#define AZOTH_H

#include <getopt.h>
#include <libinput.h>
#include <limits.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <regex.h>
#include <strings.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/libinput.h>
#include <wlr/interfaces/wlr_output.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_alpha_modifier_v1.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_drm.h>
#include <wlr/types/wlr_export_dmabuf_v1.h>
#include <wlr/types/wlr_ext_data_control_v1.h>
#include <wlr/types/wlr_ext_image_capture_source_v1.h>
#include <wlr/types/wlr_ext_image_copy_capture_v1.h>
#include <wlr/types/wlr_ext_foreign_toplevel_list_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_keyboard_group.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_linux_dmabuf_v1.h>
#include <wlr/types/wlr_linux_drm_syncobj_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_output_power_management_v1.h>
#include <wlr/types/wlr_output_swapchain_manager.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/fx/clipped_region.h>
#include <scenefx/types/wlr_scene.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_server_decoration.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_tablet_pad.h>
#include <wlr/types/wlr_tablet_tool.h>
#include <wlr/types/wlr_tablet_v2.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <wlr/util/region.h>
#include <xkbcommon/xkbcommon.h>
#include <wlr/xwayland.h>
#include <xcb/xcb.h>
#include <xcb/xcb_icccm.h>

#include "xdg-shell-protocol.h"
#include "util/util.h"
#include "util/log.h"

/* macros */
#define CLEANMASK(mask)         (mask & ~(WLR_MODIFIER_CAPS | WLR_MODIFIER_MOD2)) /* MOD2 is NumLock */
#define VISIBLEON(C, M)         ((M) && (C)->mon == (M) && (C)->ws == (M)->ws)
#define LISTEN(E, L, H)         wl_signal_add((E), ((L)->notify = (H), (L)))

/* enums */
enum { CurNormal, CurPressed, CurMove, CurResize }; /* cursor */
enum { XDGShell, LayerShell, X11 }; /* client types */
enum { LyrBackdrop, LyrBg, LyrBottom, LyrTile, LyrFloat, LyrTop, LyrFS, LyrUnmanaged, LyrOverlay,
	LyrIMPopup, LyrBlock, NUM_LAYERS }; /* scene layers */

typedef union {
	int i;
	uint32_t ui;
	float f;
	const void *v;
} Arg;

typedef struct Monitor Monitor;

/* the animations that can be configured */
enum { AnimWorkspace, AnimOpen, AnimClose, AnimMove, AnimResize, AnimOverview, NANIMS };
enum { EaseOutQuad, EaseOutCubic, EaseOutExpo, Linear, CubicBezier };

/* How one of them moves: a spring, or an easing curve over a fixed time */
typedef struct {
	int off, spring;
	double damping, stiffness, epsilon; /* spring */
	double duration;                    /* easing, in ms */
	int curve;
	double bezier[4];
} Anim;

/* a value on its way somewhere */
typedef struct {
	double from, to, velocity, start;
	int kind, active;
} Spring;

/* what rules can change for one window or layer surface, -1 if they don't */
typedef struct {
	float opacity;
	int blur, shadow, radius;
} Deco;

typedef struct {
	/* Must keep this field first */
	unsigned int type; /* XDGShell or X11* */

	Monitor *mon;
	struct wlr_scene_tree *scene;
	struct wlr_scene_rect *border; /* with a hole for the content */
	struct wlr_scene_shadow *shadow;
	struct wlr_scene_blur *blur;
	struct wlr_scene_tree *scene_surface;
	struct wl_list link;
	struct wl_list flink;
	struct wlr_box geom; /* layout-relative, includes border */
	struct wlr_box prev; /* layout-relative, includes border */
	struct wlr_box current; /* geom currently shown in the scene graph */
	struct wlr_scene_node *snapshot; /* content shown while resizing */
	uint32_t resize_serial; /* nonzero while waiting for a resized buffer */
	uint32_t late_serial; /* one a transaction stopped waiting for */
	struct wlr_box bounds; /* only width and height are used */
	union {
		struct wlr_xdg_surface *xdg;
		struct wlr_xwayland_surface *xwayland;
	} surface;
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wlr_ext_foreign_toplevel_handle_v1 *foreign_toplevel_handle;
	struct wlr_scene *image_capture_scene;
	struct wlr_ext_image_capture_source_v1 *image_capture_source;
	struct wlr_scene_tree *image_capture_tree;
	struct wl_listener commit;
	struct wl_listener map;
	struct wl_listener maximize;
	struct wl_listener move;
	struct wl_listener unmap;
	struct wl_listener destroy;
	struct wl_listener set_title;
	struct wl_listener fullscreen;
	struct wl_listener set_decoration_mode;
	struct wl_listener destroy_decoration;
	struct wl_listener activate;
	struct wl_listener associate;
	struct wl_listener dissociate;
	struct wl_listener configure;
	struct wl_listener set_geometry;
	struct wl_listener set_hints;
	unsigned int bw;
	int ws;         /* workspace on mon, from 0 */
	int column;     /* column in the workspace, -1 if it has none yet */
	float colwidth; /* share of the output width, 0 for the default */
	float prevcolwidth;
	int iscolmaximized;
	int isfloating, isurgent, isfullscreen;
	int isactive; /* has the focused look */
	struct wlr_box floatbox; /* last floating geometry, relative to the output */
	Spring offx, offy;   /* distance from where the window belongs */
	Spring offw, offh;   /* difference from the size it is going to */
	double openstart;    /* nonzero while the opening animation runs */
	int shown;           /* has been on screen */
	struct wlr_scene_tree *mirror; /* copy drawn while opening or resizing */
	Deco deco;
} Client;

typedef struct {
	struct wlr_keyboard_group *wlr_group;
	struct wlr_keyboard *virtual_keyboard;

	xkb_keysym_t keysyms[2];
	uint32_t mods;
	struct wl_event_source *key_repeat_source;

	struct wl_listener modifiers;
	struct wl_listener key;
	struct wl_listener destroy;
} KeyboardGroup;

typedef struct {
	/* Must keep this field first */
	unsigned int type; /* LayerShell */

	Monitor *mon;
	struct wlr_scene_tree *scene;
	struct wlr_scene_tree *popups;
	struct wlr_scene_layer_surface_v1 *scene_layer;
	struct wl_list link;
	int mapped;
	struct wlr_layer_surface_v1 *layer_surface;
	Deco deco;
	struct wlr_scene_blur *blur;

	struct wl_listener destroy;
	struct wl_listener unmap;
	struct wl_listener surface_commit;
} LayerSurface;

struct Monitor {
	struct wl_list link;
	struct wlr_output *wlr_output;
	struct wlr_scene_output *scene_output;
	struct wlr_scene_rect *fullscreen_bg; /* See createmon() for info */
	struct wlr_scene_optimized_blur *bgblur; /* cached, for tiled windows */
	struct wl_listener frame;
	struct wl_listener destroy;
	struct wl_listener request_state;
	struct wl_listener commit_lock_surface;
	struct wl_listener destroy_lock_surface;
	struct wlr_session_lock_surface_v1 *lock_surface;
	struct wlr_box m; /* monitor area, layout-relative */
	struct wlr_box w; /* window area, layout-relative */
	struct wl_list layers[4]; /* LayerSurface.link */
	int ws, prevws;  /* shown workspace and the one before */
	int *scroll;     /* scroll offset of each workspace */
	int nscroll;
	int centerws;    /* 1 + the workspace to center the column of, once */
	float colwidth;  /* default column width, share of the output */
	int gamma_lut_changed;
	int asleep;
	Spring wsview;   /* workspace shown, between two while switching */
	int swiping;     /* the fingers hold it between two */
	Spring zoom;     /* 0 normal, 1 overview */
	int animating, dirty;
	double snapuntil; /* until then, sizes and places change at once */
	int rearrange;    /* a layout is waiting for the one being applied */
	int corner;      /* 1 + the hot corner the pointer is in */
	struct wlr_scene_tree *ovtree;
};

typedef struct {
	struct wlr_pointer_constraint_v1 *constraint;
	struct wl_listener destroy;
} PointerConstraint;

typedef struct {
	struct wl_listener commit;
	struct wl_listener destroy;
} Popup;

typedef struct {
	struct wlr_scene_tree *scene;

	struct wlr_session_lock_v1 *lock;
	struct wl_listener new_surface;
	struct wl_listener unlock;
	struct wl_listener destroy;
} SessionLock;

#include "config/config.h"

/* stopping what was started, in spawn.c */
void trackgroup(pid_t pid);
void killspawned(void);

/* shared variables, defined in globals.c */
/* Transactions: the scene graph is updated only once all visible clients have
 * committed buffers with their new size, or after TRANSACTION_TIMEOUT ms */
#define TRANSACTION_TIMEOUT 200
extern int overview;
extern int holdworkspaces;
extern int locked;
extern Client *focused_client;
extern struct wl_event_loop *event_loop;
extern struct wlr_backend *backend;
extern struct wlr_scene *scene;
extern struct wlr_scene_tree *layers[NUM_LAYERS];
extern struct wlr_scene_tree *drag_icon;
extern struct wlr_renderer *drw;
extern struct wlr_allocator *alloc;
extern struct wlr_session *session;
extern struct wl_list clients; /* tiling order */
extern struct wl_list fstack; /* focus order */
extern struct wlr_idle_notifier_v1 *idle_notifier;
extern struct wlr_idle_inhibit_manager_v1 *idle_inhibit_mgr;
extern struct wlr_output_manager_v1 *output_mgr;
extern struct wlr_virtual_pointer_manager_v1 *virtual_pointer_mgr;
extern struct wlr_ext_foreign_toplevel_list_v1 *foreign_toplevel_list;
extern struct wlr_pointer_constraints_v1 *pointer_constraints;
extern struct wlr_relative_pointer_manager_v1 *relative_pointer_mgr;
extern struct wlr_pointer_constraint_v1 *active_constraint;
extern struct wlr_cursor *cursor;
extern struct wlr_xcursor_manager *cursor_mgr;
extern struct wlr_tablet_manager_v2 *tablet_mgr;
extern struct wlr_scene_rect *root_bg;
extern struct wlr_scene_rect *backdrop_bg;
extern struct wlr_scene_rect *locked_bg;
extern struct wlr_seat *seat;
extern KeyboardGroup *kb_group;
extern unsigned int cursor_mode;
extern Client *grabc;
extern struct wlr_output_layout *output_layout;
extern struct wlr_box sgeom;
extern struct wl_list mons;
extern Monitor *selmon;
extern int consumed[KEY_MAX + 1];
extern struct wl_event_source *transaction_idle;
extern struct wl_event_source *transaction_timer;
extern struct wl_array ghosts; /* struct wlr_scene_node *, unmapped clients */
extern struct wl_array offmons; /* char *, names of outputs turned off by clients */
extern struct wlr_xwayland *xwayland;

void chvt(const Arg *arg);
void cleanup(void);
void quit(const Arg *arg);
void run(void);
void setup(void);
struct wlr_scene_node *snapshot(struct wlr_scene_node *node, struct wlr_scene_tree *parent, void *data);
void spawn(const Arg *arg);
void transactioncommit(Client *c, int ready);
void transactionschedule(void);
int transactiontimeout(void *data);
void createnotifyx11(struct wl_listener *listener, void *data);
void xwaylandcursor(void);
void xwaylandready(struct wl_listener *listener, void *data);

#include "layout/layout.h"
#include "input/input.h"
#include "output/output.h"
#include "shell/shell.h"
#include "window/window.h"
#include "overview/overview.h"
#include "anim/anim.h"


/* effects */
struct fx_corner_radii fitcorners(int radius_tl, int radius_tr, int radius_br,
		int radius_bl, const struct wlr_box *whole, const struct wlr_box *part);
void roundclient(Client *c);
void applyblur(void);
void monitorblur(Monitor *m);
void effectnodes(Client *c);
void decoratelayer(LayerSurface *l);
#endif
