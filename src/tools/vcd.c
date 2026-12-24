/* vcd.h: a VCD trace (IEEE 1800 §21.7) as text, as hardcaml_waveterm
   draws a simulation in an expect test: a line per signal, a cell per
   time recorded.  Cells follow the trace's times, not a clock, so a
   testbench's own delays show as cells of their own. */
#include <stdlib.h>
#include <string.h>
#include "match.h"
#include "vcd.h"

enum { HEX = 64 };   /* a vector of up to 256 bits; a wider one is left out */

typedef struct {
	char id[32], name[64], hex[HEX + 1];
	int size, changed;
	Str line;
} Sig;

/* the next token of s[*i, n): its start, *len its length; NULL at the end */
static const char *token(const char *s, size_t n, size_t *i, size_t *len)
{
	while (*i < n && (s[*i] == ' ' || s[*i] == '\t' || s[*i] == '\r' || s[*i] == '\n')) ++*i;
	size_t a = *i;
	while (*i < n && s[*i] != ' ' && s[*i] != '\t' && s[*i] != '\r' && s[*i] != '\n') ++*i;
	*len = *i - a;
	return *len ? s + a : NULL;
}

static int is(const char *t, size_t k, const char *w) { return k == strlen(w) && !memcmp(t, w, k); }

/* v[0, k) in binary as hex digits into g->hex: extended on the left to the
   signal's size as §21.7.2.1 says (0 for a leading 1, else the leading
   bit), a digit x or z when one of its bits is */
static void binary(Sig *g, const char *v, size_t k)
{
	int d = (g->size + 3) / 4;
	g->hex[d] = 0;
	for (int j = 0; j < d; j++) {
		int x = 0, z = 0, h = 0;
		for (int b = 0; b < 4; b++) {
			long p = (long)k - 1 - 4 * j - b;   /* bit 4j+b from the right */
			if (4 * j + b >= g->size) break;
			char c = p >= 0 ? v[p] : k && (v[0] == 'x' || v[0] == 'X' || v[0] == 'z' || v[0] == 'Z') ? v[0] : '0';
			if (c == 'x' || c == 'X') x = 1;
			else if (c == 'z' || c == 'Z') z = 1;
			else if (c == '1') h |= 1 << b;
		}
		g->hex[d - 1 - j] = x ? 'x' : z ? 'z' : "0123456789abcdef"[h];
	}
	g->changed = 1;
}

/* every signal's cell for the time just ended */
static int cells(Sig *g, int ns, int w)
{
	for (int i = 0; i < ns; i++, g++) {
		if (g->size == 1) {
			const char *c = *g->hex == '1' ? "\u203e" : *g->hex == '0' ? "_" : *g->hex == 'z' ? "z" : "x";
			for (int k = 0; k < w; k++) if (str_addz(&g->line, c)) return -1;
		} else {
			int k = g->changed ? (int)strlen(g->hex) : 0;
			if (str_add(&g->line, g->hex, (size_t)k) || str_addf(&g->line, "%*s", w - k, "")) return -1;
		}
		g->changed = 0;
	}
	return 0;
}

int vcd_text(const char *s, size_t n, Str *o)
{
	Sig *g = NULL;
	int ns = 0, depth = 0, fd = 0, w = 1, cols = 0, at = 0, r = 0;
	size_t i = 0, k;
	const char *t;
	/* the declarations: the variables of the first scope that has any
	   (depth fd; -1 once it ends), not of the scopes inside it */
	while ((t = token(s, n, &i, &k)) && !is(t, k, "$enddefinitions")) {
		if (is(t, k, "$scope")) { depth++; continue; }
		if (is(t, k, "$upscope")) { if (--depth < fd) fd = -1; continue; }
		if (!is(t, k, "$var")) continue;
		const char *f[4];
		size_t fk[4];
		int j = 0;
		while (j < 4 && (f[j] = token(s, n, &i, &fk[j])) && !is(f[j], fk[j], "$end")) j++;
		if (!fd) fd = depth;
		if (j < 4 || depth != fd || is(f[0], fk[0], "real") || fk[2] >= sizeof g->id || fk[3] >= sizeof g->name) continue;
		const char *p = f[1];
		long size = match_num(&p, f[1] + fk[1]);
		if (p != f[1] + fk[1] || size < 1 || size > 4 * HEX) continue;
		Sig *q = realloc(g, (size_t)(ns + 1) * sizeof *g);
		if (!q) { r = -1; goto out; }
		g = q;
		memset(&g[ns], 0, sizeof *g);
		memcpy(g[ns].id, f[2], fk[2]);
		memcpy(g[ns].name, f[3], fk[3]);
		g[ns].size = (int)size;
		binary(&g[ns], "x", 1);
		if (size > 1 && (size + 3) / 4 + 1 > w) w = (size + 3) / 4 + 1;
		ns++;
	}
	/* the changes: a time ends at the next #, or at the trace's end */
	while (ns && (t = token(s, n, &i, &k))) {
		if (*t == '#') {
			if (at && (cols == VCD_COLS || (r = cells(g, ns, w)))) break;
			cols += at, at = 1;
			continue;
		}
		const char *v = t + 1, *id = t + 1;
		size_t vk = k - 1, ik = k - 1;
		if (*t == 'b' || *t == 'B' || *t == 'r' || *t == 'R') {   /* a real's is left out */
			if (!(id = token(s, n, &i, &ik))) break;
		} else if (strchr("01xXzZ", *t)) v = t, vk = 1;
		else continue;   /* $dumpvars, $end, a comment's words */
		for (int j = 0; j < ns; j++)
			if (strlen(g[j].id) == ik && !memcmp(g[j].id, id, ik)) binary(&g[j], v, vk);
	}
	if (!r && at && cols < VCD_COLS) r = cells(g, ns, w);
	int nw = 0;
	for (int j = 0; j < ns; j++) if ((int)strlen(g[j].name) > nw) nw = (int)strlen(g[j].name);
	for (int j = 0; !r && j < ns; j++) {
		size_t e = g[j].line.n;
		while (e && g[j].line.s[e - 1] == ' ') e--;   /* a line ends where its last value does */
		r = str_addf(o, "%-*s %.*s\n", nw, g[j].name, (int)e, g[j].line.s ? g[j].line.s : "");
	}
out:
	for (int j = 0; j < ns; j++) str_free(&g[j].line);
	free(g);
	return r;
}
