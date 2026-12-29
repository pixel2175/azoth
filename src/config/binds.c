/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "parse.h"

Bind *binds;
size_t nbinds;
uint32_t modkey = WLR_MODIFIER_ALT;
/* commands of the spawn binds */
static void **argvs;
static size_t nargvs;

const Name modnames[] = {{"Shift", WLR_MODIFIER_SHIFT}, {"Ctrl", WLR_MODIFIER_CTRL},
	{"Control", WLR_MODIFIER_CTRL}, {"Alt", WLR_MODIFIER_ALT}, {"Super", WLR_MODIFIER_LOGO},
	{"Logo", WLR_MODIFIER_LOGO}, {"Win", WLR_MODIFIER_LOGO}, {0}};
static const Name buttonnames[] = {{"Left", BTN_LEFT}, {"Right", BTN_RIGHT},
	{"Middle", BTN_MIDDLE}, {"Back", BTN_SIDE}, {"Forward", BTN_EXTRA}, {0}};
static const Name scrolldirs[] = {{"Up", AxisUp}, {"Right", AxisRight},
	{"Down", AxisDown}, {"Left", AxisLeft}, {0}};

/* Every action a binding can run */
static const struct {
	const char *name;
	void (*func)(const Arg *);
	int i; /* fixed direction, if any */
} actions[] = {
	{"quit", quit, 0},
	{"toggle-overview", toggleoverview, 0},
	{"open-overview", setoverview, 1},
	{"close-overview", setoverview, 0},
	{"close-window", killclient, 0},
	{"center-column", centercolumn, 0},
	{"fullscreen-window", togglefullscreen, 0},
	{"toggle-window-floating", togglefloating, 0},
	{"swap-with-master", zoom, 0},
	{"switch-focus-between-floating-and-tiling", switchfocusfloating, 0},
	{"focus-window-down-or-top", focusstack, 1},
	{"focus-window-up-or-bottom", focusstack, -1},
	{"focus-window-down", focuswindow, 1},
	{"focus-window-up", focuswindow, -1},
	{"focus-window-or-workspace-down", focuswindoworworkspace, 1},
	{"focus-window-or-workspace-up", focuswindoworworkspace, -1},
	{"focus-workspace-down", focusworkspace, 1},
	{"focus-workspace-up", focusworkspace, -1},
	{"focus-column-left", focuscolumn, -1},
	{"focus-column-right", focuscolumn, 1},
	{"focus-workspace-previous", previousworkspace, 0},
	{"move-column-left", movecolumnorfloating, -1},
	{"move-column-right", movecolumnorfloating, 1},
	{"consume-or-expel-window-left", consumeorexpel, -1},
	{"consume-or-expel-window-right", consumeorexpel, 1},
	{"move-window-down", movewindow, 1},
	{"move-window-up", movewindow, -1},
	{"move-window-down-or-to-workspace-down", movewindoworworkspace, 1},
	{"move-window-up-or-to-workspace-up", movewindoworworkspace, -1},
	{"move-window-to-workspace-down", movetoworkspace, 1},
	{"move-window-to-workspace-up", movetoworkspace, -1},
	{"focus-monitor-left", focusmon, WLR_DIRECTION_LEFT},
	{"focus-monitor-right", focusmon, WLR_DIRECTION_RIGHT},
	{"focus-monitor-up", focusmon, WLR_DIRECTION_UP},
	{"focus-monitor-down", focusmon, WLR_DIRECTION_DOWN},
	{"move-window-to-monitor-left", tagmon, WLR_DIRECTION_LEFT},
	{"move-window-to-monitor-right", tagmon, WLR_DIRECTION_RIGHT},
	{"move-window-to-monitor-up", tagmon, WLR_DIRECTION_UP},
	{"move-window-to-monitor-down", tagmon, WLR_DIRECTION_DOWN},
};

/* "none" in the overview: the bind does nothing there */
static void
noaction(const Arg *arg)
{
}

/* "+5%" and "-5%" are relative, "55%" is absolute. Returns what changewidth takes */
static float
argwidth(const Node *n)
{
	const char *s = argstr(n, 0);
	char *end;
	float f = strtof(s, &end) / 100.0f;

	if (end == s || strcmp(end, "%") || !(f > -1.0f && f <= 1.0f)
			|| (f == 1.0f && *s == '+'))
		BADCONFIG("expected \"+5%\", \"-5%\" or \"55%\"", s);
	return *s == '+' || *s == '-' ? f : f + 1.0f;
}

/* "Mod+Shift+x": returns the modifiers, *last points to "x" */
static uint32_t
parsecombo(const char *combo, const char **last)
{
	uint32_t mods = 0;
	const char *plus;
	char part[32];

	while ((plus = strchr(combo, '+')) && plus[1]) {
		snprintf(part, sizeof(part), "%.*s", (int)(plus - combo), combo);
		mods |= !strcasecmp(part, "Mod") ? modkey : (uint32_t)lookup(modnames, part);
		combo = plus + 1;
	}
	*last = combo;
	return mods;
}

/* Reads "combo { action args; }". Returns 0 for "none" */
int
parseaction(const Node *bind, void (**func)(const Arg *), Arg *a)
{
	const Node *n;
	const char *name, **argv;
	size_t j, argc;

	if (bind->nkids != 1)
		BADCONFIG("expected exactly one action in { }", bind->name);
	n = bind->kids[0];
	name = n->name;

	*a = (Arg){0};
	if (!strcmp(name, "none"))
		return 0;
	for (j = 0; j < LENGTH(actions); j++) {
		if (!strcmp(name, actions[j].name)) {
			const Value *v = prop(n, "focus", KDL_TYPE_BOOLEAN);
			*func = actions[j].func;
			a->i = actions[j].i | (*func == tagmon && v && v->num ? FOLLOW : 0);
			return 1;
		}
	}
	if (!strcmp(name, "spawn") || !strcmp(name, "spawn-sh")) {
		int sh = name[5] != '\0';
		argc = sh ? 3 : n->nvals;
		if (!argc)
			BADCONFIG("missing command", name);
		argv = ecalloc(argc + 1, sizeof(*argv));
		PUSH(argvs, nargvs, (void *)argv);
		if (sh) {
			argv[0] = "/bin/sh";
			argv[1] = "-c";
			argv[2] = argstr(n, 0);
		} else {
			for (j = 0; j < argc; j++)
				argv[j] = argstr(n, j);
		}
		*func = spawn;
		a->v = argv;
	} else if (!strcmp(name, "inc-nmaster") || !strcmp(name, "set-layout")) {
		OBSOLETE(name);
		return 0;
	} else if (!strcmp(name, "set-column-width")) {
		*func = changewidth;
		a->f = argwidth(n);
	} else if (!strcmp(name, "maximize-column")) {
		*func = maximizecolumn;
	} else if (!strcmp(name, "focus-workspace")) {
		*func = viewworkspace;
		a->i = argint(n, 0, 1, 1000000);
	} else if (!strcmp(name, "move-window-to-workspace")) {
		const Value *focus = prop(n, "focus", KDL_TYPE_BOOLEAN);
		*func = focus && !focus->num ? sendtoworkspace : movetonumworkspace;
		a->i = argint(n, 0, 1, 1000000);
	} else if (!strcmp(name, "move") || !strcmp(name, "resize")) {
		*func = moveresize;
		a->ui = name[0] == 'm' ? CurMove : CurResize;
	} else if (!strcmp(name, "chvt")) {
		*func = chvt;
		a->ui = (uint32_t)argint(n, 0, 1, 63);
	} else {
		BADCONFIG("unknown action", name);
	}
	return 1;
}

/* The bind of a combo. In the overview its own binds come before the others */
const Bind *
findbind(int kind, uint32_t mods, uint32_t code, int inoverview)
{
	const Bind *b;

	for (; inoverview >= 0; inoverview--)
		for (b = binds; b < binds + nbinds; b++)
			if (b->kind == kind && b->overview == inoverview && b->code == code
					&& CLEANMASK(b->mods) == CLEANMASK(mods))
				return b;
	return NULL;
}

/* adds, replaces or (with no func) removes a bind: the last of a combo wins */
static void
addbind(Bind bind, const char *name)
{
	size_t i;

	for (i = 0; i < nbinds; i++)
		if (binds[i].kind == bind.kind && binds[i].overview == bind.overview
				&& binds[i].code == bind.code && binds[i].mods == bind.mods)
			break;
	/* the process that only tries the config stays quiet */
	if (i < nbinds && (!inchild || checking))
				diagnose(LogWarn, "duplicate bind, only the last one is used",
						name);
	if (!bind.func) {
		if (i < nbinds)
			memmove(&binds[i], &binds[i + 1], (--nbinds - i) * sizeof(*binds));
	} else if (i < nbinds) {
		binds[i] = bind;
	} else {
		PUSH(binds, nbinds, bind);
	}
}

/* binds, or with overviewonly set, the ones of overview { binds } */
void
readbinds(const Node *block, int overviewonly)
{
	static const char *props[] = {"repeat", "allow-when-locked", "cooldown-ms",
		/* there is no hotkey overlay or shortcut inhibiting: ignored */
		"hotkey-overlay-title", "allow-inhibiting"};
	size_t i, j, k;

	for (i = 0; i < block->nkids; i++) {
		const Node *n = block->kids[i];
		const Value *v;
		const char *name;
		Bind b = {.overview = overviewonly};

		cfgpos = n->pos;
		for (j = 0; j < n->nvals; j++) {
			for (k = 0; k < LENGTH(props) && (!n->vals[j].key
					|| strcmp(n->vals[j].key, props[k])); k++)
				;
			if (k == LENGTH(props))
				BADCONFIG("unknown bind property", n->name);
		}
		v = prop(n, "repeat", KDL_TYPE_BOOLEAN);
		b.norepeat = v && !v->num;
		v = prop(n, "allow-when-locked", KDL_TYPE_BOOLEAN);
		b.allowlocked = v && v->num;
		if ((v = prop(n, "cooldown-ms", KDL_TYPE_NUMBER))) {
			if (!(v->num >= 0 && v->num <= 10000))
				BADCONFIG("value out of range", "cooldown-ms");
			b.cooldown = (int)v->num;
		}

		b.mods = parsecombo(n->name, &name);
		/* "none" in the overview makes the bind do nothing there */
		if (!parseaction(n, &b.func, &b.arg))
			b.func = overviewonly ? noaction : NULL;

		if (!strncasecmp(name, "Mouse", 5)) {
			b.kind = BindButton;
			b.code = lookup(buttonnames, name + 5);
		} else if (!strncasecmp(name, "WheelScroll", 11)) {
			b.kind = BindWheel;
			b.code = lookup(scrolldirs, name + 11);
		} else {
			xkb_keysym_t sym = xkb_keysym_from_name(name, XKB_KEYSYM_NO_FLAGS);

			if (sym == XKB_KEY_NoSymbol)
				sym = xkb_keysym_from_name(name, XKB_KEYSYM_CASE_INSENSITIVE);
			if (sym == XKB_KEY_NoSymbol)
				BADCONFIG("unknown key", name);
			b.kind = BindKey;
			/* "Mod+P" is the P key, Shift has to be written out */
			b.code = xkb_keysym_to_lower(sym);
		}
		if (b.cooldown && b.kind != BindWheel)
			BADCONFIG("cooldown-ms is only for the wheel", n->name);
		addbind(b, n->name);
	}
}

void
resetbinds(void)
{
	size_t i;

	for (i = 0; i < nargvs; i++)
		free(argvs[i]);
	free(argvs);
	free(binds);
	argvs = NULL;
	binds = NULL;
	nargvs = nbinds = 0;
	modkey = WLR_MODIFIER_ALT;
}
