/* See licenses/LICENSE for copyright and license details. */
void maximizecolumn(const Arg *arg);
void centercolumn(const Arg *arg);
/* where a window being dragged would land */
typedef struct {
	Monitor *m;
	int ws;
	int newws;    /* a workspace is made at ws first */
	int newcol;   /* a column is made at col, else the window joins col */
	int col, row;
	struct wlr_box hint; /* in the coordinates of the workspace */
} Drop;
/* workspaces */
void insertworkspace(Monitor *m, int ws);
void showworkspace(Monitor *m, int ws);
int workspacecount(Monitor *m);
void tidyworkspaces(Monitor *m);
int *scrolloffset(Monitor *m, int ws);
void viewworkspace(const Arg *arg);
void previousworkspace(const Arg *arg);
void sendtoworkspace(const Arg *arg);
void movetonumworkspace(const Arg *arg);
/* scrolling layout */
void scroll(Monitor *m);
void scrolltarget(Client *c, Monitor *m, int ws, double x, double y, Drop *drop);
void scrollinsert(Client *c, const Drop *drop);
int isscrolled(Client *c);
void updatecolumns(Monitor *m);
Client *focusedtile(Monitor *m);
Client *columnstep(Client *sel, int dir);
float columnwidth(Client *c);
void setcolumnwidth(Client *c, float width);
void columntofront(Client *c);
void movecolumn(const Arg *arg);
void consumeorexpel(const Arg *arg);
void focusworkspace(const Arg *arg);
void movetoworkspace(const Arg *arg);
int incolumns(Client *c, Monitor *m);
