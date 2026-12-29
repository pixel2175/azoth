/* See licenses/LICENSE for copyright and license details. */
/* Settings from config.kdl, and the binds */
enum { BindKey, BindButton, BindWheel };
enum { AxisUp, AxisRight, AxisDown, AxisLeft };

typedef struct {
	int kind;
	uint32_t mods, code; /* keysym, button or wheel direction */
	void (*func)(const Arg *);
	Arg arg;
	int overview;        /* only in the overview */
	int norepeat;        /* keys: held; wheel: once for each continuous scroll */
	int allowlocked;
	int cooldown;        /* wheel: ms before it can run again */
} Bind;

typedef struct {
	const char *name;
	float colwidth;
	float scale;
	enum wl_output_transform rr;
	int x, y;
} MonitorRule;

typedef struct {
	const regex_t *id;    /* NULL matches anything */
	const regex_t *title;
	int ws;               /* from 1, 0 leaves it on the shown one */
	int isfloating;       /* -1 leaves it as it is */
	const char *output;
	Deco deco;
} Rule;

typedef struct {
	const regex_t *ns; /* namespace, NULL matches anything */
	int backdrop;      /* place-within-backdrop, -1 leaves it as it is */
	Deco deco;
} LayerRule;

/* what a hot corner runs, func is NULL for nothing */
enum { CornerTopLeft, CornerTopRight, CornerBottomLeft, CornerBottomRight, NCORNERS };
typedef struct {
	void (*func)(const Arg *);
	Arg arg;
} Corner;

extern int sloppyfocus;
extern int warpmouse;
extern const char *xcursor_theme; /* NULL: $XCURSOR_THEME */
extern int xcursor_size;
/* regions are x, y, width, height as fractions, from 0 to 1 */
extern int tablet_off;
extern const char *tablet_output;                /* NULL: the selected one */
extern int tablet_towindow;                      /* map to the focused window */
extern double tablet_area[4];                    /* the part of the tablet used */
extern double tablet_region[4]; /* where it lands on screen */
extern int centerfocused; /* always center the focused column */
extern int bypass_surface_visibility;
extern unsigned int borderpx;
extern unsigned int snap;
extern int gaps; /* between tiled windows and around them */
extern float rootcolor[4];
extern float bordercolor[4];
extern float focuscolor[4];
extern float urgentcolor[4];
extern float fullscreen_bg[4];
extern int cornerradiusopt, cornerfloatingonly, shadows, shadowsoftness;
extern float shadowcolor[4], shadowinactive[4];
extern int shadowspread, shadowx, shadowy, shadowbehind, shadowfloatingonly;
extern double activeopacity, inactiveopacity;
extern int blur, blurpasses, blurradius, opacityon;
extern double blurnoise, blurbrightness, blurcontrast, blursaturation;
extern float hintcolor[4];
extern int inserthint;
extern int log_level;
extern Rule *rules;
extern size_t nrules;
extern MonitorRule *monrules;
extern size_t nmonrules;
extern struct xkb_rule_names xkb_rules;
extern int repeat_rate;
extern int repeat_delay;
extern int tap_to_click;
extern int tap_and_drag;
extern int drag_lock;
extern int natural_scrolling;
extern int disable_while_typing;
extern int left_handed;
extern int middle_button_emulation;
extern enum libinput_config_scroll_method scroll_method;
extern enum libinput_config_click_method click_method;
extern uint32_t send_events_mode;
extern int mouse_off, mouse_natural_scrolling, mouse_left_handed, mouse_middle_emulation;
extern enum libinput_config_accel_profile mouse_accel_profile;
extern double mouse_accel_speed;
extern enum libinput_config_accel_profile accel_profile;
extern double accel_speed;
extern enum libinput_config_tap_button_map button_map;
extern int no_xwayland;
extern int animations;
extern Anim anims[NANIMS];
extern double slowdown;
extern double overview_zoom;
extern float overview_backdrop[4];
extern int hotcorners;
extern size_t nlayerrules;
extern LayerRule *layerrules;
extern size_t nlayerrules;
extern Corner corners[NCORNERS];
/* the commands of the startup section, argument lists for spawn() */
extern Arg *startups;
extern size_t nstartups;

const Bind *findbind(int kind, uint32_t mods, uint32_t code, int inoverview);
void windowdeco(Deco *d, const char *appid, const char *title);
void layerdeco(Deco *d, const char *ns);
int loadconfig(void);
void setconfig(const char *file); /* -c: the only config to read */
int checkconfig(void);            /* -C: returns 0 if it has a problem */
void configpaths(char paths[2][PATH_MAX]);
const MonitorRule *monrulefor(const char *name);
void watchconfig(void);
void unwatchconfig(void);
