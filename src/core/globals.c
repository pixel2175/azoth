/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"

int locked;
Client *focused_client;
struct wl_event_loop *event_loop;
struct wlr_backend *backend;
struct wlr_scene *scene;
struct wlr_scene_tree *layers[NUM_LAYERS];
struct wlr_scene_tree *drag_icon;
struct wlr_renderer *drw;
struct wlr_allocator *alloc;
struct wlr_session *session;
struct wl_list clients; /* tiling order */
struct wl_list fstack;  /* focus order */
struct wlr_idle_notifier_v1 *idle_notifier;
struct wlr_idle_inhibit_manager_v1 *idle_inhibit_mgr;
struct wlr_output_manager_v1 *output_mgr;
struct wlr_virtual_pointer_manager_v1 *virtual_pointer_mgr;
struct wlr_ext_foreign_toplevel_list_v1 *foreign_toplevel_list;
struct wlr_pointer_constraints_v1 *pointer_constraints;
struct wlr_relative_pointer_manager_v1 *relative_pointer_mgr;
struct wlr_pointer_constraint_v1 *active_constraint;
struct wlr_cursor *cursor;
struct wlr_xcursor_manager *cursor_mgr;
struct wlr_tablet_manager_v2 *tablet_mgr;
struct wlr_scene_rect *root_bg;
struct wlr_scene_rect *backdrop_bg;
struct wlr_scene_rect *locked_bg;
struct wlr_seat *seat;
KeyboardGroup *kb_group;
unsigned int cursor_mode;
Client *grabc;
struct wlr_output_layout *output_layout;
struct wlr_box sgeom;
struct wl_list mons;
Monitor *selmon;
int consumed[KEY_MAX + 1];
struct wl_event_source *transaction_idle;
struct wl_event_source *transaction_timer;
struct wl_array ghosts; /* struct wlr_scene_node *, unmapped clients */
struct wl_array offmons; /* char *, names of outputs turned off by clients */
struct wlr_xwayland *xwayland;
