/* See licenses/LICENSE for copyright and license details. */
#include <stddef.h>
#include <strings.h>

#include "core/azoth.h"
#include "parse.h"

/* Defaults. Anything set in config.kdl overrides them. */
#define COLOR(hex)    { ((hex >> 24) & 0xFF) / 255.0f, \
                        ((hex >> 16) & 0xFF) / 255.0f, \
                        ((hex >> 8) & 0xFF) / 255.0f, \
                        (hex & 0xFF) / 255.0f }

int sloppyfocus = 1;
int warpmouse = 0;
const char *xcursor_theme;
int xcursor_size = 24;
int tablet_off, tablet_towindow;
const char *tablet_output;
double tablet_area[4] = {0, 0, 1, 1};
double tablet_region[4] = {0, 0, 1, 1};
int centerfocused = 0;
int bypass_surface_visibility = 0;
unsigned int borderpx = 1;
unsigned int snap = 32;
int gaps = 0;
float rootcolor[4] = COLOR(0x222222ff);
float bordercolor[4] = COLOR(0x444444ff);
float focuscolor[4] = COLOR(0x005577ff);
float urgentcolor[4] = COLOR(0xff0000ff);
float fullscreen_bg[4] = {0.0f, 0.0f, 0.0f, 1.0f};
int cornerradiusopt = 0, cornerfloatingonly = 0;
int shadows = 0, shadowsoftness = 20;
float shadowcolor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
float shadowinactive[4] = {0.0f, 0.0f, 0.0f, 0.3f};
int shadowspread = 0, shadowx = 0, shadowy = 5;
int shadowbehind = 0, shadowfloatingonly = 0;
double activeopacity = 1.0, inactiveopacity = 1.0;
int opacityon = 1;
static int borderon = 1, decorationon = 1;
int blur = 0, blurpasses = 2, blurradius = 5;
double blurnoise = 0.02, blurbrightness = 0.9, blurcontrast = 0.9, blursaturation = 1.1;
float hintcolor[4] = COLOR(0x7fc8ff80); /* niri's */
int inserthint = 1;
int no_xwayland = 0;
int log_level = WLR_ERROR;
int animations = 1;
double slowdown = 1.0;
#define SPRING(s) { .spring = 1, .damping = 1.0, .stiffness = s, .epsilon = 0.0001, \
		.duration = 250, .curve = EaseOutCubic }
#define EASING(ms, c) { .damping = 1.0, .stiffness = 800, .epsilon = 0.0001, \
		.duration = ms, .curve = c }
#define ANIMS { \
		[AnimWorkspace] = SPRING(1000), \
		[AnimOpen] = EASING(250, EaseOutCubic), \
		[AnimClose] = EASING(150, EaseOutQuad), \
		[AnimMove] = SPRING(800), \
		[AnimResize] = SPRING(800), \
		[AnimOverview] = SPRING(800), \
	}
Anim anims[NANIMS] = ANIMS;
double overview_zoom = 0.5;
float overview_backdrop[4] = COLOR(0x262626ff);
int hotcorners = 1;
#define CORNERS {[CornerTopLeft] = {toggleoverview, {0}}}
Corner corners[NCORNERS] = CORNERS;

struct xkb_rule_names xkb_rules;
int repeat_rate = 25;
int repeat_delay = 600;

int tap_to_click = 1;
int tap_and_drag = 1;
int drag_lock = 1;
int natural_scrolling = 0;
int disable_while_typing = 1;
int left_handed = 0;
int middle_button_emulation = 0;
enum libinput_config_scroll_method scroll_method = LIBINPUT_CONFIG_SCROLL_2FG;
enum libinput_config_click_method click_method = LIBINPUT_CONFIG_CLICK_METHOD_BUTTON_AREAS;
uint32_t send_events_mode = LIBINPUT_CONFIG_SEND_EVENTS_ENABLED;
enum libinput_config_accel_profile accel_profile = LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE;
double accel_speed = 0.0;
int mouse_off = 0, mouse_natural_scrolling = 0, mouse_left_handed = 0;
int mouse_middle_emulation = 0;
enum libinput_config_accel_profile mouse_accel_profile = LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE;
double mouse_accel_speed = 0.0;
enum libinput_config_tap_button_map button_map = LIBINPUT_CONFIG_TAP_MAP_LRM;

Rule *rules;
MonitorRule *monrules;
LayerRule *layerrules;
size_t nrules, nmonrules, nlayerrules;
Arg *startups;
size_t nstartups;
/* what every output starts with */
static const MonitorRule defaultmonitor = { NULL, 0.5f, 1,
	WL_OUTPUT_TRANSFORM_NORMAL, -1, -1 };
static MonitorRule fallback = { NULL, 0.5f, 1,
	WL_OUTPUT_TRANSFORM_NORMAL, -1, -1 };

static const Name lognames[] = {{"silent", WLR_SILENT}, {"error", WLR_ERROR},
	{"info", WLR_INFO}, {"debug", WLR_DEBUG}, {0}};
static const Name scrollnames[] = {{"no-scroll", LIBINPUT_CONFIG_SCROLL_NO_SCROLL},
	{"two-finger", LIBINPUT_CONFIG_SCROLL_2FG}, {"edge", LIBINPUT_CONFIG_SCROLL_EDGE},
	{"on-button-down", LIBINPUT_CONFIG_SCROLL_ON_BUTTON_DOWN}, {0}};
static const Name clicknames[] = {{"none", LIBINPUT_CONFIG_CLICK_METHOD_NONE},
	{"button-areas", LIBINPUT_CONFIG_CLICK_METHOD_BUTTON_AREAS},
	{"clickfinger", LIBINPUT_CONFIG_CLICK_METHOD_CLICKFINGER}, {0}};
static const Name accelnames[] = {{"flat", LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT},
	{"adaptive", LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE}, {0}};
static const Name tapnames[] = {{"left-right-middle", LIBINPUT_CONFIG_TAP_MAP_LRM},
	{"left-middle-right", LIBINPUT_CONFIG_TAP_MAP_LMR}, {0}};
static const Name transforms[] = {{"normal", WL_OUTPUT_TRANSFORM_NORMAL},
	{"90", WL_OUTPUT_TRANSFORM_90}, {"180", WL_OUTPUT_TRANSFORM_180},
	{"270", WL_OUTPUT_TRANSFORM_270}, {"flipped", WL_OUTPUT_TRANSFORM_FLIPPED},
	{"flipped-90", WL_OUTPUT_TRANSFORM_FLIPPED_90},
	{"flipped-180", WL_OUTPUT_TRANSFORM_FLIPPED_180},
	{"flipped-270", WL_OUTPUT_TRANSFORM_FLIPPED_270}, {0}};
static const Name animnames[] = {{"workspace-switch", AnimWorkspace},
	{"window-open", AnimOpen}, {"window-close", AnimClose},
	{"window-movement", AnimMove}, {"window-resize", AnimResize},
	{"overview-open-close", AnimOverview}, {0}};
static const Name curvenames[] = {{"ease-out-quad", EaseOutQuad},
	{"ease-out-cubic", EaseOutCubic}, {"ease-out-expo", EaseOutExpo},
	{"linear", Linear}, {"cubic-bezier", CubicBezier}, {0}};
static const Name cornernames[] = {{"top-left", CornerTopLeft},
	{"top-right", CornerTopRight}, {"bottom-left", CornerBottomLeft},
	{"bottom-right", CornerBottomRight}, {0}};
static const Name centernames[] = {{"never", 0}, {"always", 1}, {0}};

/* NOT is a flag that clears its variable, COLOR is premultiplied for the scene
 * graph and PLAINCOLOR is not */
enum { BOOL, NOT, INT, ENUM, DOUBLE, STRING, COLOR, PLAINCOLOR, REGION };
static const size_t sizes[] = {sizeof(int), sizeof(int), sizeof(int), sizeof(int),
	sizeof(double), sizeof(char *), 4 * sizeof(float), 4 * sizeof(float),
	4 * sizeof(double)};

typedef struct {
	const char *section, *name;
	int type;
	void *var;
	double min, max;
	const Name *names;
} Option;

/* most settings need neither a range nor a list of names */
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
static const Option options[] = {
	{"cursor", "xcursor-theme", STRING, &xcursor_theme},
	{"cursor", "xcursor-size", INT, &xcursor_size, 1, 512},
	{"settings", "no-xwayland", BOOL, &no_xwayland},
	{"settings", "log-level", ENUM, &log_level, .names = lognames},
	{"settings", "bypass-surface-visibility", BOOL, &bypass_surface_visibility},
	{"input", "focus-follows-mouse", BOOL, &sloppyfocus},
	{"input", "warp-mouse-to-focus", BOOL, &warpmouse},
	{"input", "mod-key", ENUM, &modkey, .names = modnames},
	{"keyboard", "repeat-rate", INT, &repeat_rate, 0, 1000},
	{"keyboard", "repeat-delay", INT, &repeat_delay, 0, 60000},
	{"xkb", "rules", STRING, &xkb_rules.rules},
	{"xkb", "model", STRING, &xkb_rules.model},
	{"xkb", "layout", STRING, &xkb_rules.layout},
	{"xkb", "variant", STRING, &xkb_rules.variant},
	{"xkb", "options", STRING, &xkb_rules.options},
	{"touchpad", "tap", BOOL, &tap_to_click},
	{"touchpad", "drag", BOOL, &tap_and_drag},
	{"touchpad", "drag-lock", BOOL, &drag_lock},
	{"touchpad", "natural-scroll", BOOL, &natural_scrolling},
	{"touchpad", "dwt", BOOL, &disable_while_typing},
	{"touchpad", "left-handed", BOOL, &left_handed},
	{"touchpad", "middle-emulation", BOOL, &middle_button_emulation},
	{"touchpad", "scroll-method", ENUM, &scroll_method, .names = scrollnames},
	{"touchpad", "click-method", ENUM, &click_method, .names = clicknames},
	{"touchpad", "accel-profile", ENUM, &accel_profile, .names = accelnames},
	{"touchpad", "accel-speed", DOUBLE, &accel_speed, -1, 1},
	{"touchpad", "tap-button-map", ENUM, &button_map, .names = tapnames},
	{"mouse", "off", BOOL, &mouse_off},
	{"mouse", "natural-scroll", BOOL, &mouse_natural_scrolling},
	{"mouse", "left-handed", BOOL, &mouse_left_handed},
	{"mouse", "middle-emulation", BOOL, &mouse_middle_emulation},
	{"mouse", "accel-profile", ENUM, &mouse_accel_profile, .names = accelnames},
	{"mouse", "accel-speed", DOUBLE, &mouse_accel_speed, -1, 1},
	{"tablet", "off", BOOL, &tablet_off},
	{"tablet", "map-to-output", STRING, &tablet_output},
	{"tablet", "map-to-focused-window", BOOL, &tablet_towindow},
	{"tablet", "active-area", REGION, tablet_area},
	{"tablet", "screen-region", REGION, tablet_region},
	{"layout", "snap", INT, &snap, 0, 10000},
	{"layout", "gaps", INT, &gaps, 0, 500},
	{"layout", "background-color", COLOR, rootcolor},
	{"layout", "fullscreen-color", COLOR, fullscreen_bg},
	{"layout", "center-focused-column", ENUM, &centerfocused, .names = centernames},
	{"decoration", "off", NOT, &decorationon},
	{"shadow", "off", NOT, &shadows},
	{"shadow", "softness", INT, &shadowsoftness, 1, 200},
	{"shadow", "color", COLOR, shadowcolor},
	{"shadow", "inactive-color", COLOR, shadowinactive},
	{"shadow", "spread", INT, &shadowspread, 0, 200},
	{"shadow", "offset-x", INT, &shadowx, -500, 500},
	{"shadow", "offset-y", INT, &shadowy, -500, 500},
	{"shadow", "draw-behind-window", BOOL, &shadowbehind},
	{"shadow", "only-floating", BOOL, &shadowfloatingonly},
	{"opacity", "off", NOT, &opacityon},
	{"opacity", "active", DOUBLE, &activeopacity, 0.1, 1},
	{"opacity", "inactive", DOUBLE, &inactiveopacity, 0.1, 1},
	{"blur", "off", NOT, &blur},
	{"blur", "passes", INT, &blurpasses, 1, 10},
	{"blur", "radius", INT, &blurradius, 1, 100},
	{"blur", "noise", DOUBLE, &blurnoise, 0, 1},
	{"blur", "brightness", DOUBLE, &blurbrightness, 0, 2},
	{"blur", "contrast", DOUBLE, &blurcontrast, 0, 2},
	{"blur", "saturation", DOUBLE, &blursaturation, 0, 2},
	{"insert-hint", "off", NOT, &inserthint},
	{"insert-hint", "color", PLAINCOLOR, hintcolor},
	{"border", "off", NOT, &borderon},
	{"border", "radius", INT, &cornerradiusopt, 0, 500},
	{"border", "radius-only-floating", BOOL, &cornerfloatingonly},
	{"border", "width", INT, &borderpx, 0, 1000},
	{"border", "active-color", COLOR, focuscolor},
	{"border", "inactive-color", COLOR, bordercolor},
	{"border", "urgent-color", COLOR, urgentcolor},
	{"overview", "zoom", DOUBLE, &overview_zoom, 0.1, 0.75},
	{"overview", "backdrop-color", COLOR, overview_backdrop},
	{"animations", "off", NOT, &animations},
	{"animations", "slowdown", DOUBLE, &slowdown, 0.1, 100},
};

/* blocks of options inside other blocks */
static const char *subsections[][2] = {{"input", "keyboard"}, {"input", "touchpad"},
	{"input", "tablet"}, {"input", "mouse"},
	{"keyboard", "xkb"}, {"layout", "insert-hint"}, {"layout", "decoration"},
	{"decoration", "border"}, {"decoration", "shadow"}, {"decoration", "blur"},
	{"decoration", "opacity"}};

static void setcolumndefault(const Node *n, MonitorRule *r);

static void
readoutput(const Node *block)
{
	MonitorRule r = fallback;
	const Value *x, *y;
	size_t i;

	r.name = argstr(block, 0);
	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		if (IS("scale")) {
			r.scale = (float)argnum(n, 0, 0.1, 16);
		} else if (IS("transform")) {
			r.rr = lookup(transforms, argstr(n, 0));
		} else if (IS("position")) {
			x = prop(n, "x", KDL_TYPE_NUMBER);
			y = prop(n, "y", KDL_TYPE_NUMBER);
			if (!x || !y)
				BADCONFIG("expected x= and y=", n->name);
			r.x = (int)x->num;
			r.y = (int)y->num;
		} else if (IS("layout")) {
			for (size_t j = 0; j < n->nkids; j++) {
				const Node *k = n->kids[j];

				if (!strcmp(k->name, "default-column-width"))
					setcolumndefault(k, &r);
				else
					BADCONFIG("unknown layout setting", k->name);
			}
		} else {
			BADCONFIG("unknown output setting", n->name);
		}
	}
	PUSH(monrules, nmonrules, r);
}

#define NODECO ((Deco){-1, -1, -1, -1})

static int
readdeco(const Node *n, Deco *d)
{
	if (IS("opacity"))
		d->opacity = (float)argnum(n, 0, 0, 1);
	else if (IS("blur"))
		d->blur = argbool(n);
	else if (IS("shadow"))
		d->shadow = argbool(n);
	else if (IS("corner-radius"))
		d->radius = argint(n, 0, 0, 500);
	else
		return 0;
	return 1;
}

static void
mergedeco(Deco *d, const Deco *r)
{
	if (r->opacity >= 0)
		d->opacity = r->opacity;
	if (r->blur >= 0)
		d->blur = r->blur;
	if (r->shadow >= 0)
		d->shadow = r->shadow;
	if (r->radius >= 0)
		d->radius = r->radius;
}

void
windowdeco(Deco *d, const char *appid, const char *title)
{
	const Rule *r;

	*d = NODECO;
	for (r = rules; r < rules + nrules; r++)
		if ((!r->title || !regexec(r->title, title, 0, NULL, 0))
				&& (!r->id || !regexec(r->id, appid, 0, NULL, 0)))
			mergedeco(d, &r->deco);
}

void
layerdeco(Deco *d, const char *ns)
{
	const LayerRule *r;

	*d = NODECO;
	for (r = layerrules; r < layerrules + nlayerrules; r++)
		if (!r->ns || (ns && !regexec(r->ns, ns, 0, NULL, 0)))
			mergedeco(d, &r->deco);
}

static void
readwindowrule(const Node *block)
{
	Rule r = { .isfloating = -1, .deco = NODECO };
	size_t i, matches = 0;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		if (IS("match")) {
			matches++;
		} else if (IS("open-floating")) {
			r.isfloating = argbool(n);
		} else if (readdeco(n, &r.deco)) {
		} else if (IS("open-on-output")) {
			r.output = argstr(n, 0);
		} else if (IS("open-on-workspace")) {
			/* niri writes it as a string */
			int ws = n->nvals && n->vals[0].type == KDL_TYPE_STRING
					? atoi(n->vals[0].str) : argint(n, 0, 1, 1000000);
			if (ws < 1)
				BADCONFIG("expected a workspace number", n->name);
			r.ws = ws;
		} else {
			BADCONFIG("unknown window-rule setting", n->name);
		}
	}
	if (!matches)
		PUSH(rules, nrules, r);
	/* any of the match lines applies the rule */
	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		size_t j;

		if (!IS("match"))
			continue;
		for (j = 0; j < n->nvals; j++)
			if (!n->vals[j].key || (strcmp(n->vals[j].key, "app-id")
					&& strcmp(n->vals[j].key, "title")))
				BADCONFIG("match only takes app-id= and title=", n->vals[j].key
						? n->vals[j].key : "value");
		r.id = compile(n, "app-id");
		r.title = compile(n, "title");
		if (!r.id && !r.title)
			BADCONFIG("expected app-id= or title=", n->name);
		PUSH(rules, nrules, r);
	}
}

static void
addlayerrule(const regex_t *ns, int backdrop, Deco deco)
{
	LayerRule r = { ns, backdrop, deco };

	PUSH(layerrules, nlayerrules, r);
}

static void
readlayerrule(const Node *block)
{
	size_t i, matches = 0;
	int backdrop = -1;
	Deco deco = NODECO;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		if (IS("match")) {
			if (n->nvals != 1 || !n->vals[0].key
					|| strcmp(n->vals[0].key, "namespace"))
				BADCONFIG("expected match namespace=", n->name);
			matches++;
		} else if (IS("place-within-backdrop")) {
			backdrop = argbool(n);
		} else if ((IS("opacity") || IS("blur")) && readdeco(n, &deco)) {
		} else {
			BADCONFIG("unknown layer-rule setting", n->name);
		}
	}
	if (!matches)
		addlayerrule(NULL, backdrop, deco);
	/* any of the match lines applies the rule */
	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];

		if (IS("match"))
			addlayerrule(compile(n, "namespace"), backdrop, deco);
	}
}

/* a mandatory name=number */
static double
propnum(const Node *n, const char *key, double min, double max)
{
	const Value *v = prop(n, key, KDL_TYPE_NUMBER);

	if (!v)
		BADCONFIG("missing property", key);
	if (!(v->num >= min && v->num <= max))
		BADCONFIG("value out of range", key);
	return v->num;
}

static void
readanimation(const Node *block, Anim *a)
{
	int spring = 0, easing = 0;
	size_t i, j;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		if (IS("off")) {
			a->off = argbool(n);
		} else if (IS("spring")) {
			if (n->nvals != 3)
				BADCONFIG("expected damping-ratio, stiffness and epsilon", n->name);
			a->damping = propnum(n, "damping-ratio", 0.1, 10);
			a->stiffness = propnum(n, "stiffness", 1, 100000);
			a->epsilon = propnum(n, "epsilon", 0.00001, 0.1);
			a->spring = spring = 1;
		} else if (IS("duration-ms")) {
			a->duration = argint(n, 0, 1, 10000);
			a->spring = 0;
			easing = 1;
		} else if (IS("curve")) {
			a->curve = lookup(curvenames, argstr(n, 0));
			/* x1 y1 x2 y2, as in CSS */
			for (j = 0; a->curve == CubicBezier && j < 4; j++)
				a->bezier[j] = argnum(n, j + 1, j % 2 ? -10 : 0, j % 2 ? 10 : 1);
			a->spring = 0;
			easing = 1;
		} else {
			BADCONFIG("unknown animation setting", n->name);
		}
	}
	if (spring && easing)
		BADCONFIG("either spring, or duration-ms and curve", block->name);
}

/* "top-right { action args; }", any action of a bind */
static void
readcorner(const Node *n)
{
	const Name *name;
	Corner c = {0};

	for (name = cornernames; name->name && !IS(name->name); name++)
		;
	if (!name->name)
		BADCONFIG("unknown hot-corners setting", n->name);
	if (!parseaction(n, &c.func, &c.arg))
		c.func = NULL;
	else if (c.func == moveresize)
		BADCONFIG("needs a mouse button", n->kids[0]->name);
	corners[name->value] = c;
}

/* "startup { spawn "cmd" "arg"; spawn-sh "shell command"; }" */
void
readstartup(const Node *block)
{
	size_t i;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		Node one = {.name = block->name, .kids = &block->kids[i], .nkids = 1};
		void (*func)(const Arg *);
		Arg a;

		if (!IS("spawn") && !IS("spawn-sh"))
			BADCONFIG("startup only takes spawn and spawn-sh", n->name);
		one.pos = n->pos;
		if (parseaction(&one, &func, &a))
			PUSH(startups, nstartups, a);
	}
}

void
readgestures(const Node *block)
{
	size_t i, j;

	for (i = 0; i < block->nkids; i++) {
		const Node *hot = block->kids[i];

		if (strcmp(hot->name, "hot-corners"))
			BADCONFIG("unknown gestures setting", hot->name);
		for (j = 0; j < hot->nkids; j++) {
			const Node *n = hot->kids[j];

			if (IS("off"))
				hotcorners = !argbool(n);
			else
				readcorner(n);
		}
	}
}

/* "name x=0 y=0 width=1 height=1", what is left out stays as it is */
static void
readregion(const Node *n, double r[4])
{
	static const char *keys[] = {"x", "y", "width", "height"};
	size_t i, j;

	for (i = 0; i < n->nvals; i++) {
		for (j = 0; j < 4 && (!n->vals[i].key || strcmp(n->vals[i].key, keys[j])); j++)
			;
		if (j == 4)
			BADCONFIG("expected x=, y=, width= and height=", n->name);
		r[j] = propnum(n, keys[j], j < 2 ? 0 : 0.01, 1);
	}
	if (r[0] + r[2] > 1.0001 || r[1] + r[3] > 1.0001)
		BADCONFIG("region goes past 1", n->name);
}

static int
setoption(const char *section, const Node *n)
{
	const Option *o;

	for (o = options; o < END(options); o++) {
		if (strcmp(o->section, section) || !IS(o->name))
			continue;
		switch (o->type) {
		case BOOL: *(int *)o->var = argbool(n); break;
		case NOT: *(int *)o->var = !argbool(n); break;
		case INT: *(int *)o->var = argint(n, 0, (int)o->min, (int)o->max); break;
		case ENUM: *(int *)o->var = lookup(o->names, argstr(n, 0)); break;
		case DOUBLE: *(double *)o->var = argnum(n, 0, o->min, o->max); break;
		case STRING: *(const char **)o->var = argstr(n, 0); break;
		case COLOR: argbackground(n, o->var); break;
		case PLAINCOLOR: argcolor(n, o->var); break;
		case REGION: readregion(n, o->var); break;
		}
		return 1;
	}
	return 0;
}

static void
setcolumndefault(const Node *n, MonitorRule *r)
{
	if (n->nkids != 1 || strcmp(n->kids[0]->name, "proportion"))
		BADCONFIG("expected { proportion N; }", n->name);
	r->colwidth = (float)argnum(n->kids[0], 0, 0.1, 1.0);
}

/* a setting of a section which isn't a plain value */
static int
setspecial(const char *section, const Node *n)
{
	if (!strcmp(section, "touchpad") && (IS("off"))) {
		if (argbool(n))
			send_events_mode = IS("off") ? LIBINPUT_CONFIG_SEND_EVENTS_DISABLED
					: LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE;
	} else if (!strcmp(section, "layout") && IS("default-column-width")) {
		setcolumndefault(n, &fallback);
	} else if (!strcmp(section, "layout") && (IS("master-count") || IS("default-layout"))) {
		OBSOLETE(n->name);
	} else if (!strcmp(section, "overview") && IS("backdrop-layer")) {
		/* the old layer-rule */
		const char *str = argstr(n, 0);
		regex_t *re = ecalloc(1, sizeof(*re));

		if (regcomp(re, str, REG_EXTENDED | REG_NOSUB))
			BADCONFIG("bad regular expression", str);
		addlayerrule(re, 1, NODECO);
	} else if (!strcmp(section, "overview") && IS("binds")) {
		/* read with the other binds */
	} else if (!strcmp(section, "animations")) {
		const Name *name;

		for (name = animnames; name->name && !IS(name->name); name++)
			;
		if (!name->name)
			return 0;
		readanimation(n, &anims[name->value]);
	} else {
		return 0;
	}
	return 1;
}

/* a top level block of settings */
void
readsection(const Node *block)
{
	size_t i, j;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];

		for (j = 0; j < LENGTH(subsections) && (strcmp(subsections[j][0],
				block->name) || !IS(subsections[j][1])); j++)
			;
		if (j < LENGTH(subsections)) {
			/* these cost something, so they are only on if asked for */
			if (IS("shadow"))
				shadows = 1;
			else if (IS("blur"))
				blur = 1;
			readsection(n);
		} else if (!setoption(block->name, n) && !setspecial(block->name, n))
			BADCONFIG("unknown setting", n->name);
	}
	if (!strcmp(block->name, "decoration") && !decorationon)
		borderon = shadows = blur = opacityon = 0;
	/* "off" wins, whatever else the block says */
	if ((!strcmp(block->name, "border") || !strcmp(block->name, "decoration"))
			&& !borderon)
		borderpx = cornerradiusopt = 0;
	if (tablet_output && tablet_towindow)
		BADCONFIG("use map-to-output or map-to-focused-window, not both",
				block->name);
}

/* output, window-rule and layer-rule */
void
readrules(const Node *n)
{
	if (IS("output"))
		readoutput(n);
	else if (IS("window-rule"))
		readwindowrule(n);
	else if (IS("layer-rule"))
		readlayerrule(n);
}

/* at least one monitor rule must match every monitor */
void
addfallback(void)
{
	PUSH(monrules, nmonrules, fallback);
}

const MonitorRule *
monrulefor(const char *name)
{
	const MonitorRule *r;

	for (r = monrules; r < monrules + nmonrules - 1; r++)
		if (!r->name || !strcasecmp(name, r->name))
			break;
	return r;
}

/* Frees the current settings and goes back to the built-in ones */
void
resetsettings(void)
{
	static const Anim animdefaults[NANIMS] = ANIMS;
	static const Corner cornerdefaults[NCORNERS] = CORNERS;
	static union { char bytes[4 * sizeof(double)]; } saved[LENGTH(options)];
	static int first = 1;
	size_t i;

	/* the variables still have their built-in values the first time */
	for (i = 0; i < LENGTH(options); i++) {
		if (first)
			memcpy(saved[i].bytes, options[i].var, sizes[options[i].type]);
		else
			memcpy(options[i].var, saved[i].bytes, sizes[options[i].type]);
	}
	first = 0;

	for (i = 0; i < nrules; i++) {
		if (rules[i].id)
			regfree((regex_t *)rules[i].id);
		if (rules[i].title)
			regfree((regex_t *)rules[i].title);
		free((void *)rules[i].id);
		free((void *)rules[i].title);
	}
	for (i = 0; i < nlayerrules; i++) {
		if (layerrules[i].ns)
			regfree((regex_t *)layerrules[i].ns);
		free((void *)layerrules[i].ns);
	}
	free(rules);
	free(monrules);
	free(layerrules);
	free(startups);
	startups = NULL;
	nstartups = 0;
	rules = NULL;
	monrules = NULL;
	layerrules = NULL;
	nrules = nmonrules = nlayerrules = 0;
	memcpy(anims, animdefaults, sizeof(anims));
	memcpy(corners, cornerdefaults, sizeof(corners));
	send_events_mode = LIBINPUT_CONFIG_SEND_EVENTS_ENABLED;
	hotcorners = 1;
	fallback = defaultmonitor;
}
