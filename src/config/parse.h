/* See licenses/LICENSE for copyright and license details. */
#include <kdl/kdl.h>

/* A minimal tree built from the ckdl event stream */
typedef struct Node Node;
typedef struct {
	char *key; /* NULL for arguments */
	kdl_type type;
	char *str;
	double num;
} Value;
struct Node {
	char *name;
	Value *vals;
	size_t nvals;
	Node **kids;
	size_t nkids;
	size_t pos; /* where its name is in the file */
};

typedef struct {
	const char *name;
	int value;
} Name;

extern const char *cfgpath; /* file being read, for error messages */
extern int inchild;         /* set in the process that only tries the config */
/* the file as read, and where the node being read is, for error messages */
extern const char *cfgtext;
extern size_t cfgsize, cfgpos;

void diagnose(int level, const char *msg, const char *what);

#define BADCONFIG(msg, what) do { \
		diagnose(LogError, msg, what); \
		configexit(); \
	} while (0)
#define configexit() do { \
		if (inchild) \
			_exit(1); \
		exit(1); \
	} while (0)
#define configdie(...) do { \
		logmsg(LogError, "azoth.config", __VA_ARGS__); \
		configexit(); \
	} while (0)

/* append an element to a growing array */
#define PUSH(arr, n, item) do { \
		if (!((arr) = realloc((arr), ((n) + 1) * sizeof(*(arr))))) \
			die("realloc:"); \
		(arr)[(n)++] = (item); \
	} while (0)

#define IS(s) (cfgpos = n->pos, !strcmp(n->name, s))

Node *parse(const char *text, size_t len);
void freetree(Node *n);
const Value *arg(const Node *n, size_t i, kdl_type type);
const char *argstr(const Node *n, size_t i);
double argnum(const Node *n, size_t i, double min, double max);
int argint(const Node *n, size_t i, int min, int max);
int argbool(const Node *n);
const Value *prop(const Node *n, const char *key, kdl_type type);
int lookup(const Name *table, const char *s);
void argcolor(const Node *n, float color[4]);
void argbackground(const Node *n, float color[4]);
const regex_t *compile(const Node *n, const char *key);

/* binds.c */
void readbinds(const Node *block, int overviewonly);
int parseaction(const Node *bind, void (**func)(const Arg *), Arg *a);
void resetbinds(void);

/* settings.c */
void resetsettings(void);
void readsection(const Node *n);
void readrules(const Node *n);
void addfallback(void);
void readgestures(const Node *block);
void readstartup(const Node *block);

extern uint32_t modkey;
extern const Name modnames[];
/* settings of the removed layouts: old configs still load */
#define OBSOLETE(what) do { \
		if (!inchild || checking) \
			logmsg(LogWarn, "azoth.config", "%s: '%s' was removed with the other " \
					"layouts, ignored", cfgpath, what); \
	} while (0)
