/* See licenses/LICENSE for copyright and license details. */
/* Problems in the config, shown with the lines they are on, as niri does */
#include "core/azoth.h"
#include "parse.h"

const char *cfgtext;
size_t cfgsize, cfgpos;

/* the width on screen of a piece of a line: tabs are printed as 4 spaces */
static int
width(const char *s, const char *end)
{
	int n = 0;

	for (; s < end; s++)
		if ((*s & 0xc0) != 0x80)
			n += *s == '\t' ? 4 : 1;
	return n;
}

static void
repeat(FILE *f, const char *s, int n)
{
	while (n-- > 0)
		fputs(s, f);
}

static void
printline(FILE *f, int digits, int number, const char *s, const char *end)
{
	fprintf(f, " %*d │ ", digits, number);
	for (; s < end; s++) {
		if (*s == '\t')
			fputs("    ", f);
		else if ((unsigned char)*s >= ' ')
			fputc(*s, f);
	}
	fputc('\n', f);
}

static const char *
lineend(const char *s, const char *end)
{
	const char *p = memchr(s, '\n', (size_t)(end - s));

	return p ? p : end;
}

/* msg and what (NULL for nothing to quote) about the config at cfgpos */
void
diagnose(int level, const char *msg, const char *what)
{
	const char *end = cfgtext + cfgsize, *at = cfgtext + MIN(cfgpos, cfgsize);
	const char *line, *stop, *prev = NULL, *p;
	char *out = NULL;
	size_t size = 0, len;
	int color = logcolor(), number = 1, digits, col, span;
	const char *red = color ? "\033[1;31m" : "", *yellow = color ? "\033[1;33m" : "",
		*cyan = color ? "\033[36m" : "", *bold = color ? "\033[1m" : "",
		*off = color ? "\033[0m" : "";
	const char *accent = level == LogError ? red : yellow;
	FILE *f;

	if (!(f = open_memstream(&out, &size)))
		return;
	/* at the end of the file, point at the last thing in it */
	while (at == end && at > cfgtext && (at[-1] == '\n' || at[-1] == ' '))
		at = --end;
	end = cfgtext + cfgsize;
	for (line = cfgtext; (stop = lineend(line, end)) < at; line = stop + 1) {
		prev = line;
		number++;
	}
	/* underline what is quoted if it is on this line, else the word here */
	len = what ? strlen(what) : 0;
	for (p = at; len && p + len <= stop && memcmp(p, what, len); p++)
		;
	if (len && p + len <= stop) {
		at = p;
	} else {
		for (p = at; p < stop && !strchr(" \t{};\r", *p); p++)
			;
		len = (size_t)(p - at);
	}
	col = width(line, at);
	span = MAX(width(at, MIN(at + len, stop)), 1);
	digits = snprintf(NULL, 0, "%d", number + 1);

	fprintf(f, "%s%s:%s %s%s%s %s\n", accent, level == LogError ? "Error" : "Warning",
			off, accent, level == LogError ? "×" : "⚠", off,
			level == LogError ? "error loading config" : "in the config");
	fprintf(f, "  %s%s%s %s%s", accent, level == LogError ? "×" : "⚠", off, bold, msg);
	if (what)
		fprintf(f, ": '%s'", what);
	fprintf(f, "%s\n %*s ╭─[%s%s:%d:%d%s]\n", off, digits, "", cyan, cfgpath,
			number, col + 1, off);
	if (prev)
		printline(f, digits, number - 1, prev, lineend(prev, end));
	printline(f, digits, number, line, stop);
	fprintf(f, " %*s · %*s%s", digits, "", col, "", accent);
	repeat(f, "─", span / 2);
	fputs("┬", f);
	repeat(f, "─", span - span / 2 - 1);
	fprintf(f, "%s\n %*s · %*s%s╰── %s%s\n", off, digits, "", col + span / 2, "",
			accent, msg, off);
	if (stop + 1 < end)
		printline(f, digits, number + 1, stop + 1, lineend(stop + 1, end));
	fprintf(f, " %*s ╰────\n", digits, "");
	if (!fclose(f))
		lograw(out, size);
	free(out);
}
