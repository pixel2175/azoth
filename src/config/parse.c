/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "parse.h"

const char *cfgpath;
int inchild;

/* ckdl tells no positions: feed it byte by byte and see how far it got */
typedef struct {
	const char *text;
	size_t len, pos;
} Source;

static size_t
feed(void *data, char *buf, size_t size)
{
	Source *s = data;

	if (!size || s->pos >= s->len)
		return 0;
	*buf = s->text[s->pos++];
	return 1;
}

/* where the name just read starts: ckdl has gone a little past it */
static size_t
namestart(const Source *s, const char *name)
{
	size_t len = strlen(name), p = s->pos > len ? s->pos - len : 0;

	while (p && (p + len > s->len || memcmp(s->text + p, name, len)))
		p--;
	return p;
}

char *
copystr(kdl_str s)
{
	char *p = ecalloc(s.len + 1, 1);
	memcpy(p, s.data, s.len);
	return p;
}

Value
copyvalue(const kdl_event_data *ev, int isprop)
{
	Value v = { .type = ev->value.type };

	if (isprop)
		v.key = copystr(ev->name);
	if (v.type == KDL_TYPE_STRING)
		v.str = copystr(ev->value.string);
	else if (v.type == KDL_TYPE_BOOLEAN)
		v.num = ev->value.boolean;
	else if (v.type == KDL_TYPE_NUMBER) {
		if (ev->value.number.type == KDL_NUMBER_TYPE_INTEGER)
			v.num = (double)ev->value.number.integer;
		else if (ev->value.number.type == KDL_NUMBER_TYPE_FLOATING_POINT)
			v.num = ev->value.number.floating_point;
		else
			configdie("%s: number out of range", cfgpath);
	}
	return v;
}

Node *
parse(const char *text, size_t len)
{
	Node *root = ecalloc(1, sizeof(*root)), *stack[16] = {root}, *n;
	int depth = 0;
	kdl_event_data *ev;
	Source source = {text, len, 0};
	kdl_parser *parser = kdl_create_stream_parser(feed, &source, KDL_DEFAULTS);

	if (!parser)
		configdie("couldn't create the config parser");
	while ((ev = kdl_parser_next_event(parser))->event != KDL_EVENT_EOF) {
		switch (ev->event) {
		case KDL_EVENT_START_NODE:
			if (depth + 1 >= (int)LENGTH(stack))
				BADCONFIG("nodes nested too deeply", NULL);
			n = ecalloc(1, sizeof(*n));
			n->name = copystr(ev->name);
			n->pos = namestart(&source, n->name);
			cfgpos = n->pos;
			PUSH(stack[depth]->kids, stack[depth]->nkids, n);
			stack[++depth] = n;
			break;
		case KDL_EVENT_END_NODE:
			depth--;
			break;
		case KDL_EVENT_ARGUMENT:
		case KDL_EVENT_PROPERTY:
			PUSH(stack[depth]->vals, stack[depth]->nvals,
					copyvalue(ev, ev->event == KDL_EVENT_PROPERTY));
			break;
		default: {
			char msg[256];

			cfgpos = source.pos ? source.pos - 1 : 0;
			snprintf(msg, sizeof(msg), "syntax error: %.*s",
					ev->event == KDL_EVENT_PARSE_ERROR
					? (int)ev->value.string.len : 0,
					ev->event == KDL_EVENT_PARSE_ERROR
					? ev->value.string.data : "");
			BADCONFIG(msg, NULL);
		}
		}
	}
	kdl_destroy_parser(parser);
	return root;
}

/* typed access to the arguments of a node */
const Value *
arg(const Node *n, size_t i, kdl_type type)
{
	cfgpos = n->pos;
	if (i >= n->nvals || n->vals[i].key)
		BADCONFIG("missing value", n->name);
	if (n->vals[i].type != type)
		BADCONFIG("wrong value type", n->name);
	return &n->vals[i];
}

const char *
argstr(const Node *n, size_t i)
{
	return arg(n, i, KDL_TYPE_STRING)->str;
}

double
argnum(const Node *n, size_t i, double min, double max)
{
	double d = arg(n, i, KDL_TYPE_NUMBER)->num;

	if (!(d >= min && d <= max))
		BADCONFIG("value out of range", n->name);
	return d;
}

int
argint(const Node *n, size_t i, int min, int max)
{
	double d = argnum(n, i, min, max);

	if (d != (int)d)
		BADCONFIG("expected an integer", n->name);
	return (int)d;
}

/* a flag: "tap" alone means true, "tap false" turns it off */
int
argbool(const Node *n)
{
	return n->nvals ? (int)arg(n, 0, KDL_TYPE_BOOLEAN)->num : 1;
}

/* name=value, or NULL */
const Value *
prop(const Node *n, const char *key, kdl_type type)
{
	size_t i;

	cfgpos = n->pos;
	for (i = 0; i < n->nvals; i++) {
		if (!n->vals[i].key || strcmp(n->vals[i].key, key))
			continue;
		if (n->vals[i].type != type)
			BADCONFIG("wrong value type", key);
		return &n->vals[i];
	}
	return NULL;
}

int
lookup(const Name *table, const char *s)
{
	for (; table->name; table++)
		if (!strcasecmp(table->name, s))
			return table->value;
	BADCONFIG("unknown value", s);
	return 0;
}

void
argcolor(const Node *n, float color[4])
{
	const char *s = argstr(n, 0);
	size_t len = strlen(s);
	uint32_t hex;
	int i;

	if (!strcasecmp(s, "transparent")) {
		memset(color, 0, 4 * sizeof(*color));
		return;
	}
	if (s[0] != '#' || (len != 7 && len != 9)
			|| strspn(s + 1, "0123456789abcdefABCDEF") != len - 1)
		BADCONFIG("expected \"#rrggbb\" or \"#rrggbbaa\"", s);
	hex = (uint32_t)strtoul(s + 1, NULL, 16);
	if (len == 7)
		hex = hex << 8 | 0xff;
	for (i = 0; i < 4; i++)
		color[i] = ((hex >> (24 - 8 * i)) & 0xff) / 255.0f;
}

/* for the scene graph, which wants colors premultiplied */
void
argbackground(const Node *n, float color[4])
{
	int i;

	argcolor(n, color);
	for (i = 0; i < 3; i++)
		color[i] *= color[3];
}

void
freetree(Node *n)
{
	size_t i;

	if (!n)
		return;
	for (i = 0; i < n->nkids; i++)
		freetree(n->kids[i]);
	for (i = 0; i < n->nvals; i++) {
		free(n->vals[i].key);
		free(n->vals[i].str);
	}
	free(n->kids);
	free(n->vals);
	free(n->name);
	free(n);
}

const regex_t *
compile(const Node *n, const char *key)
{
	const Value *v = prop(n, key, KDL_TYPE_STRING);
	regex_t *re;

	if (!v)
		return NULL;
	re = ecalloc(1, sizeof(*re));
	if (regcomp(re, v->str, REG_EXTENDED | REG_NOSUB))
		BADCONFIG("bad regular expression", v->str);
	return re;
}

