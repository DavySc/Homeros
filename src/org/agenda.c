/* Org's agenda (org-agenda.el, Org 9.8.7) with Davy's settings
   (kittymax's kitty-org.el and kitty-org-tools.el): the week and day
   agenda (org-agenda-list) with the log (closed and clocked entries), the
   time grid and habits, the TODO list (org-todo-list) and the tags match
   (org-tags-view).  Each function names the Org function it copies; Org
   finds entries with regexps over the text, and so does this, quoting
   the regexp it stands for.  tools/org_agenda.el is the oracle.

   Known differences (hypothesis: outside Davy's files): diary sexps
   (<%%(...)>) are not evaluated, so they never show; a tag regexp {...} in
   a match is not supported; widths are Neovim's (uni_width), not Emacs's
   char-width-table, for the ambiguous East Asian characters. */
#include "date.h"
#include "org.h"
#include "agenda.h"
#include "str.h"
#include "uni.h"
#include "class.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static const unsigned char *S;   /* the file being read */
static size_t N;
static const OrgFile *F;
static int FI;
static OrgNode *E;               /* its parse */
static size_t EN;

/* ---- lines and characters ---- */

static size_t eol(size_t p) { const unsigned char *q = p < N ? memchr(S + p, '\n', N - p) : NULL; return q ? (size_t)(q - S) : N; }
static size_t bol(size_t p) { while (p > 0 && S[p - 1] != '\n') p--; return p; }
static int digit(int c) { return c >= '0' && c <= '9'; }
static int blank(int c) { return c == ' ' || c == '\t'; }
static int inr(const unsigned (*t)[2], size_t k, unsigned c)
{
	size_t lo = 0, hi = k;
	while (lo < hi) { size_t m = lo + (hi - lo) / 2; if (c > t[m][1]) lo = m + 1; else hi = m; }
	return lo < k && c >= t[lo][0];
}
#define IN(t, c) inr(t, sizeof t / sizeof *t, c)
/* [[:word:]] in the character ending at p in s[0, n) */
static int word_before(const unsigned char *s, size_t p)
{
	if (p == 0) return 0;
	size_t a = p - 1;
	while (a > 0 && (s[a] & 0xc0) == 0x80) a--;
	return IN(WORD, uni_cp(s, p, a));
}
static int word_at(const unsigned char *s, size_t n, size_t p) { return p < n && IN(WORD, uni_cp(s, n, p)); }
/* Emacs's \< and \> at p */
static int wstart(const unsigned char *s, size_t n, size_t p) { return word_at(s, n, p) && !word_before(s, p); }
static int wend(const unsigned char *s, size_t n, size_t p) { return word_before(s, p) && !word_at(s, n, p); }
static size_t width(const char *s, size_t n)   /* string-width */
{
	size_t w = 0;
	for (size_t i = 0; i < n; i += uni_len((const unsigned char *)s, n, i)) w += (size_t)uni_width((const unsigned char *)s, n, i);
	return w;
}

/* ^\*+  at p (org-outline-regexp-bol): the end of the match, else 0 */
static size_t outline(size_t p)
{
	size_t q = p;
	while (q < N && S[q] == '*') q++;
	return q > p && q < N && S[q] == ' ' ? q + 1 : 0;
}
/* (re-search-backward org-outline-regexp-bol) from p: the headline's line,
   else ORG_NONE */
static size_t back_heading(size_t p)
{
	for (size_t l = bol(p);; l = bol(l - 1)) {
		size_t z = outline(l);
		if (z && z <= p) return l;
		if (l == 0) return ORG_NONE;
	}
}

/* [[<]\([[:digit:]]\{4\}-[[:digit:]]\{2\}-[[:digit:]]\{2\}\(?: .*?\)?\)[]>]
   at p in s[0, n), with o the opening bracket ('<', '[' or 0 for both):
   the position after the closing one, else 0 */
static size_t ts_re(const unsigned char *s, size_t n, size_t p, int o)
{
	if (p >= n || (o ? s[p] != o : s[p] != '<' && s[p] != '[')) return 0;
	for (int i = 0; i < 10; i++)
		if (p + 1 + i >= n || (i == 4 || i == 7 ? s[p + 1 + i] != '-' : !digit(s[p + 1 + i]))) return 0;
	size_t q = p + 11;
	int c = o == '<' ? '>' : o == '[' ? ']' : 0;
	if (q < n && (c ? s[q] == c : s[q] == '>' || s[q] == ']')) return q + 1;
	if (q >= n || s[q] != ' ') return 0;
	for (q++; q < n && s[q] != '\n'; q++) if (c ? s[q] == c : s[q] == '>' || s[q] == ']') return q + 1;
	return 0;
}
/* org-parse-time-string: org-ts-regexp0's first match in s[0, n), the
   day; ORG_NONE (Org's error) when there is none */
static long ts_day(const unsigned char *s, size_t n)
{
	for (size_t p = 0; p + 10 <= n; p++) {
		size_t i;
		for (i = 0; i < 10; i++) if (i == 4 || i == 7 ? s[p + i] != '-' : !digit(s[p + i])) break;
		if (i < 10) continue;
		int y = 0, m = 0, d = 0;
		for (i = 0; i < 4; i++) y = y * 10 + s[p + i] - '0';
		m = (s[p + 5] - '0') * 10 + s[p + 6] - '0';
		d = (s[p + 8] - '0') * 10 + s[p + 9] - '0';
		return date_days(y, m, d);
	}
	return (long)ORG_NONE;
}

/* ---- the output ---- */

static Str O;          /* the agenda's text */
static OrgAt *AT;      /* its lines' places */
static size_t ATN, ATCAP;
static int OOM;

static void out(const char *s, size_t n) { if (str_add(&O, s, n)) OOM = 1; }
static void outz(const char *s) { out(s, strlen(s)); }
/* ends the line begun last with its place */
static void endl(int file, size_t pos)
{
	out("\n", 1);
	if (ATN == ATCAP) {
		size_t c = ATCAP ? 2 * ATCAP : 64;
		OrgAt *a = realloc(AT, c * sizeof *a);
		if (!a) { OOM = 1; return; }
		AT = a, ATCAP = c;
	}
	AT[ATN++] = (OrgAt){ file, pos };
}

/* ---- one agenda line: org-agenda-format-item ---- */

typedef struct {
	size_t a, z;            /* its text in P */
	int file;               /* where RET goes: org-marker */
	size_t pos;
	long tod;               /* time-of-day, -1 none */
	long urgency;
	int habit;              /* index in HB + 1, 0 not a habit */
} Item;
static Str P;
static Item *IT;
static size_t ITN, ITCAP;

/* the habit data of org-habit-parse-todo, for the graph */
typedef struct { long sched, srep, dl; long done[28]; int ndone; } Habit;
static Habit *HB;
static size_t HBN, HBCAP;

static int prefix;   /* 'a' the agenda's " %i %-12:c%?-12t% s", else " %i %-12:c" */

/* org-get-time-of-day on s[0, n): the time as Org's military number, -1
   none; the match [*a, *z) and in *h, *m the hours (am/pm applied) and
   minutes */
static long tod(const char *cs, size_t n, size_t *a, size_t *z, long *hh, long *mm)
{
	const unsigned char *s = (const unsigned char *)cs;
	for (size_t p = 0; p < n; p++) {
		if (!wstart(s, n, p) || !digit(s[p])) continue;
		size_t q = p;
		if ((s[q] == '0' || s[q] == '1' || s[q] == '2') && q + 1 < n && digit(s[q + 1])) q++;
		/* [012]?[0-9]: both readings */
		for (size_t r = q; r >= p; r--) {
			if (!digit(s[r])) continue;
			size_t h0 = p, e = r + 1, x;
			long h = 0, mi = 0;
			int ampm = 0;
			for (x = h0; x < e; x++) h = h * 10 + s[x] - '0';
			if (e + 2 < n && s[e] == ':' && s[e + 1] >= '0' && s[e + 1] <= '5' && digit(s[e + 2])) {
				mi = (s[e + 1] - '0') * 10 + s[e + 2] - '0';
				x = e + 3;
				if (x + 1 < n && (s[x] | 32) != 0 && ((s[x] | 32) == 'a' || (s[x] | 32) == 'p') && (s[x + 1] | 32) == 'm' && wend(s, n, x + 2))
					ampm = s[x] | 32, x += 2;
				else if (!wend(s, n, x)) goto next;
			} else if (e + 1 < n && ((s[e] | 32) == 'a' || (s[e] | 32) == 'p') && (s[e + 1] | 32) == 'm' && wend(s, n, e + 2))
				ampm = s[e] | 32, x = e + 2;
			else goto next;
			if (ampm) h = h == 12 ? (ampm == 'a' ? 0 : 12) : h + (ampm == 'a' ? 0 : 12);
			*a = p, *z = x, *hh = h, *mm = mi;
			return mi + h * 100;
		next:
			if (r == p) break;
		}
	}
	return -1;
}

/* ---- a file: its headlines ---- */

typedef struct {
	size_t begin, end, node;
	OrgHead h;
	int up;                  /* the parent headline's index, -1 at the top */
	int skip;                /* org-agenda-skip: commented or archived, or inside one */
	size_t ca, cz;           /* category: [ca, cz) of S, or the file's when ca == ORG_NONE */
	size_t plan;             /* its planning node, ORG_NONE when none */
	size_t props;            /* its property drawer node, ORG_NONE when none */
} Head;
static Head *HD;
static size_t HDN, HDCAP;
static size_t FCA, FCZ;      /* the file's category: [FCA, FCZ) of S, or the file name when FCA == ORG_NONE */
static size_t FTA[16], FTZ[16];   /* #+FILETAGS:, in order */
static int FTN;
static int ARCHIVED;         /* ARCHIVE is a file tag: (member org-archive-tag org-file-tags) */

static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int ieq(size_t a, size_t z, const char *k)   /* S[a, z) is k, any case */
{
	size_t n = strlen(k);
	if (z - a != n) return 0;
	for (size_t i = 0; i < n; i++) if (upper(S[a + i]) != upper((unsigned char)k[i])) return 0;
	return 1;
}
static size_t trim_a(size_t a, size_t z) { while (a < z && (blank(S[a]) || S[a] == '\r' || S[a] == '\n')) a++; return a; }
static size_t trim_z(size_t a, size_t z) { while (z > a && (blank(S[z - 1]) || S[z - 1] == '\r' || S[z - 1] == '\n')) z--; return z; }

/* the value of property k in property drawer d (a node index), the last
   one as org-element keeps it: 1 and [*a, *z), else 0 */
static int prop(size_t d, const char *k, size_t *a, size_t *z)
{
	int found = 0;
	if (d == ORG_NONE) return 0;
	for (size_t j = d + 1; j < EN && E[j].parent == d; j++) {
		size_t p = E[j].begin;
		while (blank(S[p])) p++;
		size_t q = p + 1;
		while (q < N && S[q] != ':' && S[q] != '\n') q++;
		if (q >= N || S[q] != ':' || !ieq(p + 1, q, k)) continue;
		size_t e = eol(q);
		*a = trim_a(q + 1, e), *z = trim_z(*a, e), found = 1;
	}
	return found;
}
/* #+KEY: of keyword node j: 1 and its value [*a, *z) */
static int keyword(size_t j, const char *k, size_t *a, size_t *z)
{
	size_t p = E[j].aff, q;
	while (blank(S[p])) p++;
	for (q = p + 2; q < N && S[q] != ':' && S[q] != '\n'; q++) ;
	if (q >= N || S[q] != ':' || !ieq(p + 2, q, k)) return 0;
	size_t e = eol(q);
	*a = trim_a(q + 1, e), *z = trim_z(*a, e);
	return 1;
}

/* the headline's own tags: does it have tag k? */
static int has_tag(const Head *h, const char *k)
{
	size_t n = strlen(k);
	for (size_t p = h->h.ga; p < h->h.gz; ) {
		size_t q = p;
		while (q < h->h.gz && S[q] != ':') q++;
		if (q - p == n && !memcmp(S + p, k, n)) return 1;
		p = q + 1;
	}
	return 0;
}

/* reads file f: parses it and lists its headlines; 0, -1 out of memory */
static int load(const OrgFile *f, int fi)
{
	free(E);
	S = (const unsigned char *)f->s, N = f->n, F = f, FI = fi;
	if (!(E = org_parse(f->s, f->n, &EN))) return -1;
	HDN = 0, FTN = 0, ARCHIVED = 0;
	FCA = ORG_NONE;
	size_t a, z, top = ORG_NONE;
	for (size_t j = 0; j < EN; j++) {
		if (E[j].type == ORG_KEYWORD && keyword(j, "CATEGORY", &a, &z)) FCA = a, FCZ = z;   /* the last one */
		if (E[j].type == ORG_KEYWORD && keyword(j, "FILETAGS", &a, &z))
			for (size_t p = a; p < z; ) {
				size_t q = p;
				while (q < z && S[q] != ':') q++;
				if (q > p && FTN < 16) FTA[FTN] = p, FTZ[FTN++] = q;
				if (q > p && q - p == 7 && !memcmp(S + p, "ARCHIVE", 7)) ARCHIVED = 1;
				p = q + 1;
			}
		if (E[j].type == ORG_PROPERTY_DRAWER && top == ORG_NONE && E[j].parent != ORG_NONE &&
		    E[E[j].parent].type == ORG_SECTION && E[E[j].parent].parent == ORG_NONE) top = j;
		if (E[j].type != ORG_HEADLINE) continue;
		if (HDN == HDCAP) {
			size_t c = HDCAP ? 2 * HDCAP : 64;
			Head *h = realloc(HD, c * sizeof *h);
			if (!h) return -1;
			HD = h, HDCAP = c;
		}
		Head *h = &HD[HDN];
		h->begin = E[j].begin, h->end = E[j].end, h->node = j;
		org_head(f->s, f->n, E[j].begin, &h->h);
		h->up = -1;
		for (size_t u = E[j].parent; u != ORG_NONE; u = E[u].parent)
			if (E[u].type == ORG_HEADLINE) { for (int k = (int)HDN - 1; k >= 0; k--) if (HD[k].node == u) { h->up = k; break; } break; }
		h->plan = h->props = ORG_NONE;
		size_t k = j + 1, sec = k;
		if (k < EN && E[k].type == ORG_SECTION && E[k].parent == j) {
			if (++k < EN && E[k].parent == sec && E[k].type == ORG_PLANNING) h->plan = k++;
			if (k < EN && E[k].parent == sec && E[k].type == ORG_PROPERTY_DRAWER) h->props = k;
		}
		h->skip = h->h.commented || has_tag(h, "ARCHIVE") || (h->up >= 0 && HD[h->up].skip);
		if (prop(h->props, "CATEGORY", &a, &z)) h->ca = a, h->cz = z;
		else if (h->up >= 0) h->ca = HD[h->up].ca, h->cz = HD[h->up].cz;
		else h->ca = ORG_NONE;
		HDN++;
	}
	if (top != ORG_NONE && prop(top, "CATEGORY", &a, &z)) FCA = a, FCZ = z;
	return 0;
}

/* the innermost node holding p (org-element-at-point), ORG_NONE when none */
static size_t at_node(size_t p)
{
	size_t lo = 0, hi = EN;
	if (p >= N && N) p = N - 1;   /* at the end: the last element */
	while (lo < hi) { size_t m = lo + (hi - lo) / 2; if (E[m].begin <= p) lo = m + 1; else hi = m; }
	for (size_t i = lo ? lo - 1 : ORG_NONE; i != ORG_NONE; i = E[i].parent) if (p < E[i].end) return i;
	return ORG_NONE;
}
/* the headline holding p, as an index in HD; -1 before the first */
static int head_at(size_t p)
{
	size_t lo = 0, hi = HDN;
	if (p >= N && N) p = N - 1;
	while (lo < hi) { size_t m = lo + (hi - lo) / 2; if (HD[m].begin <= p) lo = m + 1; else hi = m; }
	int k = (int)lo - 1;
	while (k >= 0 && p >= HD[k].end) k = HD[k].up;
	return k;
}
static size_t subtree_end(int k)   /* org-end-of-subtree t */
{
	size_t p = k >= 0 ? HD[k].end : N;
	if (p > 0 && (S[p - 1] == '\n' || S[p - 1] == '\r')) {
		p--;
		while (p > 0 && strchr("\n\r\t ", S[p - 1])) p--;
	}
	return p;
}
/* org-agenda-skip without an element, at point p: 1 when skipped, *p then
   where the search goes on */
static int skip(size_t *p)
{
	size_t l = bol(*p), q = l;
	while (q < N && (blank(S[q]) || S[q] == '\r' || S[q] == '\f')) q++;
	if (q < N && S[q] == '#' && (q + 1 >= N || S[q + 1] == ' ' || S[q + 1] == '\n')) return 1;
	int k = head_at(*p);
	if (ARCHIVED) { *p = N; return 1; }
	if (k >= 0 && HD[k].skip) { *p = subtree_end(k); return 1; }
	size_t j = at_node(*p);
	if (j != ORG_NONE && E[j].type == ORG_SRC_BLOCK) {
		size_t e = E[j].end;
		while (e > 0 && strchr(" \t\n\r", S[e - 1])) e--;
		if (!(l <= E[j].aff || eol(*p) >= e)) return 1;
	}
	return 0;
}

/* ---- the tags shown: org-get-tags and org-agenda-fix-displayed-tags ---- */

typedef struct { size_t a, z; int inh; } Tag;
static Tag TG[64];
static int TGN;
static void tags_of(size_t a, size_t z, int inh)
{
	for (size_t p = a; p < z; ) {
		size_t q = p;
		while (q < z && S[q] != ':') q++;
		if (q > p && TGN < 64) TG[TGN++] = (Tag){ p, q, inh };
		p = q + 1;
	}
}
static void head_tags(int k, int inh)
{
	if (k < 0) return;
	head_tags(HD[k].up, 1);
	tags_of(HD[k].h.ga, HD[k].h.gz, inh);
}
/* headline k's tags, file tags first, a tag kept where it comes last */
static void get_tags(int k)
{
	TGN = 0;
	for (int i = 0; i < FTN; i++) if (TGN < 64) TG[TGN++] = (Tag){ FTA[i], FTZ[i], 1 };
	head_tags(k, 0);
	int n = 0;
	for (int i = 0; i < TGN; i++) {
		int later = 0;
		for (int j = i + 1; j < TGN && !later; j++)
			later = TG[j].z - TG[j].a == TG[i].z - TG[i].a && !memcmp(S + TG[j].a, S + TG[i].a, TG[i].z - TG[i].a);
		if (!later) TG[n++] = TG[i];
	}
	TGN = n;
}

/* [ \t]+\(:\([[:alnum:]_@#%:]+\):\)[ \t]*$ in s[0, n), a line: the start
   of the match and in *g where the group starts; ORG_NONE when none */
static size_t tag_group(const char *cs, size_t n, size_t *g)
{
	const unsigned char *s = (const unsigned char *)cs;
	size_t z = n, a;
	while (z > 0 && blank(s[z - 1])) z--;
	for (a = z; a > 0 && !blank(s[a - 1]); ) {
		size_t c = a - 1;
		while (c > 0 && (s[c] & 0xc0) == 0x80) c--;
		unsigned u = uni_cp(s, n, c);
		if (!(u == ':' || u == '_' || u == '@' || u == '#' || u == '%' || IN(ALNUM, u))) return ORG_NONE;
		a = c;
	}
	if (a == 0 || z - a < 3 || s[a] != ':' || s[z - 1] != ':') return ORG_NONE;
	*g = a;
	while (a > 0 && blank(s[a - 1])) a--;
	return a;
}

/* ---- org-agenda-format-item ---- */

static Str T, U;   /* scratch */

/* plain time regexp's half: \<[012]?[0-9]\(\(:\([0-5][0-9]\([AaPp][Mm]\)?\)\)\|\([AaPp][Mm]\)\)\> at p: its end, else 0 */
static size_t ptime(const unsigned char *s, size_t n, size_t p)
{
	if (!wstart(s, n, p)) return 0;
	for (size_t h = p + 2; h > p; h--) {   /* [012]?[0-9]: two digits first */
		if (h - p == 2 && !(s[p] >= '0' && s[p] <= '2')) continue;
		if (h > n || !digit(s[h - 1])) continue;
		size_t e = h;
		if (e + 2 < n && s[e] == ':' && s[e + 1] >= '0' && s[e + 1] <= '5' && digit(s[e + 2])) {
			e += 3;
			if (e + 1 < n && strchr("AaPp", s[e]) && (s[e + 1] == 'M' || s[e + 1] == 'm') && wend(s, n, e + 2)) return e + 2;
			if (wend(s, n, e)) return e;
		} else if (e + 1 < n && strchr("AaPp", s[e]) && (s[e + 1] == 'M' || s[e + 1] == 'm') && wend(s, n, e + 2)) return e + 2;
	}
	return 0;
}
/* [012][0-9]:[0-5][0-9] at p */
static int hhmm(const unsigned char *s, size_t n, size_t p)
{
	return p + 5 <= n && s[p] >= '0' && s[p] <= '2' && digit(s[p + 1]) && s[p + 2] == ':' && s[p + 3] >= '0' && s[p + 3] <= '5' && digit(s[p + 4]);
}
/* org-stamp-time-of-day-regexp at p:
   <\([0-9]\{4\}-[0-9]\{2\}-[0-9]\{2\} +\sw+ +\)\([012][0-9]:[0-5][0-9]\)\(-\([012][0-9]:[0-5][0-9]\)\)?[^\n\r>]*?>\(--?<\1\([012][0-9]:[0-5][0-9]\)>\)?
   its end and the times' starts (*t2 ORG_NONE when none), else 0 */
static size_t stime(const unsigned char *s, size_t n, size_t p, size_t *t1, size_t *t2)
{
	size_t q = p + 1, d;
	if (s[p] != '<') return 0;
	for (int i = 0; i < 10; i++) if (q + i >= n || (i == 4 || i == 7 ? s[q + i] != '-' : !digit(s[q + i]))) return 0;
	q += 10;
	if (q >= n || s[q] != ' ') return 0;
	while (q < n && s[q] == ' ') q++;
	if (!word_at(s, n, q)) return 0;
	/* \sw+ +: the word may give back characters, but a word ends at a space */
	while (word_at(s, n, q)) q += uni_len(s, n, q);
	if (q >= n || s[q] != ' ') return 0;
	while (q < n && s[q] == ' ') q++;
	d = q;   /* \1 is [p + 1, d) */
	if (!hhmm(s, n, q)) return 0;
	*t1 = q, *t2 = ORG_NONE;
	q += 5;
	if (q < n && s[q] == '-' && hhmm(s, n, q + 1)) *t2 = q + 1, q += 6;
	while (q < n && s[q] != '>' && s[q] != '\n' && s[q] != '\r') q++;
	if (q >= n || s[q] != '>') return 0;
	q++;
	size_t r = q + 1 < n && s[q] == '-' && s[q + 1] == '-' ? q + 2 : q < n && s[q] == '-' ? q + 1 : 0;
	if (*t2 == ORG_NONE && r && r < n && s[r] == '<' && r + 1 + (d - p - 1) + 6 <= n && !memcmp(s + r + 1, s + p + 1, d - p - 1) &&
	    hhmm(s, n, r + 1 + (d - p - 1)) && s[r + 1 + (d - p - 1) + 5] == '>') {
		*t2 = r + 1 + (d - p - 1);
		q = *t2 + 6;
	}
	return q;
}
/* org-get-time-of-day s 'overtime (or t): "H:MM", "+H:MM" past 24:00 */
static void hm_str(Str *o, const char *s, size_t n, int overtime)
{
	size_t a, z;
	long h, m;
	if (tod(s, n, &a, &z, &h, &m) < 0) return;
	if (overtime && (h > 24 || (h == 24 && m > 0))) str_addf(o, "+%ld:%02ld", h - 24, m);
	else str_addf(o, "%ld:%02ld", h, m);
}
static void pad(Str *o, const char *s, size_t n, size_t w)   /* (format "%-Ws" s) */
{
	str_add(o, s, n);
	for (size_t k = width(s, n); k < w; k++) str_add(o, " ", 1);
}
/* removes every match of org-ts-regexp in T, from the first each time */
static void drop_ts(Str *t)
{
	for (size_t p = 0; p < t->n; p++) {
		size_t z = ts_re((const unsigned char *)t->s, t->n, p, '<');
		if (!z) continue;
		memmove(t->s + p, t->s + z, t->n - z + 1);
		t->n -= z - p;
		p = (size_t)-1;
	}
}

static const char *const GRID_TAIL = " ┄┄┄┄┄ ";

/* org-get-category of headline k (-1: the file's): 1 and [*c, *c + *n);
   0 when it is "nil" (org-not-nil), *c then the file name */
static int category(int k, const char **c, size_t *n)
{
	size_t a = k >= 0 && HD[k].ca != ORG_NONE ? HD[k].ca : FCA, z = a == FCA ? FCZ : HD[k].cz;
	if (a != ORG_NONE && !(z - a == 3 && !memcmp(S + a, "nil", 3))) { *c = (const char *)S + a, *n = z - a; return 1; }
	const char *b = strrchr(F->name, '/'), *d;
	b = b ? b + 1 : F->name;
	d = strrchr(b, '.');
	*c = b, *n = d ? (size_t)(d - b) : strlen(b);
	return a == ORG_NONE;
}
/* The line for headline text txt as org-agenda-format-item makes it, with
   org-agenda-highlight-todo applied, as a new item: extra (or NULL), the
   category (NULL: the file's or the headline's), the tags of headline k
   (-1 none), dotime (NULL nil, else the string), rm: 'T' takes out
   timestamps, 'B' the range [ra, rz) of S.  Its time-of-day goes in it. */
static Item *item(const char *extra, const char *txt, size_t txtn, const char *cat, size_t catn, int k,
                  const char *dt, size_t dtn, int rm, size_t ra, size_t rz, int habit, int nohead)
{
	T.n = 0; str_add(&T, "", 0);
	while (txtn && strchr(" \t\n\r", txt[0])) txt++, txtn--;
	while (txtn && strchr(" \t\n\r", txt[txtn - 1])) txtn--;
	str_add(&T, txt, txtn);
	/* org-agenda-fix-displayed-tags */
	size_t g, x = tag_group(T.s, T.n, &g);
	if (x != ORG_NONE) T.n = x, T.s[x] = 0;
	get_tags(k);
	if (k >= 0 && TGN) {
		int have = TG[0].inh;
		str_add(&T, " :", 2);
		for (int i = 0; i < TGN; i++) {
			if (i) str_add(&T, ":", 1);
			if (have && !TG[i].inh) { str_add(&T, ":", 1); have = 0; }
			str_add(&T, (const char *)S + TG[i].a, TG[i].z - TG[i].a);
		}
		str_add(&T, have ? "::" : ":", have ? 2 : 1);
	}
	long t = -1;
	U.n = 0; str_add(&U, "", 0);
	Str time = { 0 };
	if (dt) {
		str_add(&U, dt, dtn);
		size_t u0 = U.n;
		if (!nohead) str_add(&U, T.s, T.n);
		for (size_t p = u0; p < U.n; p++) {   /* org-agenda-search-headline-for-time, timestamps taken out */
			size_t z = ts_re((const unsigned char *)U.s, U.n, p, 0);
			if (z) { memmove(U.s + p, U.s + z, U.n - z + 1); U.n -= z - p; p--; }
		}
		size_t a, z;
		long h, m;
		t = tod(U.s, U.n, &a, &z, &h, &m);
	}
	if (dt && t >= 0) {
		const unsigned char *s = (const unsigned char *)U.s;
		size_t n = U.n, p, m0 = 0, m1 = 0, t1 = 0, t1z = 0, t2 = ORG_NONE, t2z = 0, e;
		for (p = 0; p < n; p++) {
			size_t u1, u2;
			if ((e = stime(s, n, p, &u1, &u2))) { m0 = p, m1 = e, t1 = u1, t1z = u1 + 5, t2 = u2, t2z = u2 + 5; break; }
		}
		if (p == n)
			for (p = 0; p < n; p++) {
				if (!(e = ptime(s, n, p))) continue;
				m0 = p, m1 = e, t1 = p, t1z = e;
				size_t r = e < n && s[e] == '-' ? (e + 1 < n && s[e + 1] == '-' ? e + 2 : e + 1) : 0, f;
				if (r && (f = ptime(s, n, r))) t2 = r, t2z = f, m1 = f;
				else if (r && s[e + 1] == '-' && (f = ptime(s, n, e + 1))) t2 = e + 1, t2z = f, m1 = f;
				break;
			}
		if (m1 > m0) {
			/* the time in the prefix comes out of the text */
			size_t ln = m1 - m0;
			for (size_t q = 0; prefix == 'a' && q + ln <= T.n; q++) {
				if (memcmp(T.s + q, U.s + m0, ln)) continue;
				size_t r = q + ln;
				while (r < T.n && T.s[r] == ' ') r++;
				if (r < T.n && T.s[r] == ']') break;
				memmove(T.s + q, T.s + r, T.n - r + 1);
				T.n -= r - q;
				break;
			}
			Str a1 = { 0 }, a2 = { 0 };
			hm_str(&a1, U.s + t1, t1z - t1, 0);
			if (a1.n) {
				Str b = { 0 };
				hm_str(&b, a1.s, a1.n, 1);
				if (b.n < 5) str_addf(&time, "%*s", 5, b.s); else str_add(&time, b.s, b.n);
				str_free(&b);
			}
			if (t2 != ORG_NONE) {
				hm_str(&a2, U.s + t2, t2z - t2, 0);
				Str b = { 0 };
				if (a2.n) hm_str(&b, a2.s, a2.n, 1);
				if (b.n) { str_add(&time, "-", 1); str_add(&time, b.s, b.n); }
				else if (time.n) str_addz(&time, GRID_TAIL);
				str_free(&b);
			} else if (time.n) str_addz(&time, GRID_TAIL);
			str_free(&a1); str_free(&a2);
		}
	}
	/* the tags go to column 50 (org-agenda-align-tags puts them back after one space), without the blanks after them */
	if ((x = tag_group(T.s, T.n, &g)) != ORG_NONE) while (T.n > g && blank(T.s[T.n - 1])) T.s[--T.n] = 0;
	if (rm == 'T') drop_ts(&T);
	if (rm == 'B')
		for (size_t p = 0; p + (rz - ra) <= T.n; p++)
			if (!memcmp(T.s + p, S + ra, rz - ra)) { memmove(T.s + p, T.s + p + (rz - ra), T.n - p - (rz - ra) + 1); T.n -= rz - ra; p = (size_t)-1; }
	/* the prefix */
	size_t start = P.n;
	str_add(&P, "  ", 2);
	if (!cat && !category(k, &cat, &catn)) cat = "???", catn = 3;
	Str c = { 0 };
	if (catn) { str_add(&c, cat, catn); str_add(&c, ":", 1); }
	pad(&P, c.n ? c.s : "", c.n, 12);
	str_free(&c);
	if (prefix == 'a') {
		if (time.n) pad(&P, time.s, time.n, 12);
		if (extra && *extra && !habit) { str_addz(&P, extra); str_add(&P, " ", 1); }
	}
	str_free(&time);
	size_t head = P.n;
	str_add(&P, T.s, T.n);
	/* org-agenda-highlight-todo: one space after the keyword */
	size_t q = head;
	while (q < P.n && P.s[q] == '.') q++;
	for (int i = 0; org_todo[i]; i++) {
		size_t l = strlen(org_todo[i]), r = q + l, w = r;
		if (r > P.n || memcmp(P.s + q, org_todo[i], l)) continue;
		while (w < P.n && P.s[w] == ' ') w++;
		if (w > r + 1) { memmove(P.s + r + 1, P.s + w, P.n - w + 1); P.n -= w - r - 1; }
		break;
	}
	if (ITN == ITCAP) {
		size_t cp = ITCAP ? 2 * ITCAP : 64;
		Item *it = realloc(IT, cp * sizeof *it);
		if (!it) { OOM = 1; return NULL; }
		IT = it, ITCAP = cp;
	}
	Item *it = &IT[ITN++];
	*it = (Item){ start, P.n, FI, 0, t, 0, 0 };
	return it;
}
/* org-get-priority of an item's line */
static long priority(const Item *it)
{
	const char *s = P.s + it->a;
	size_t n = it->z - it->a;
	for (size_t p = 0; p + 3 < n; p++) {
		if (s[p] != '[' || s[p + 1] != '#') continue;
		int c = (unsigned char)s[p + 2];
		if (c >= 'A' && c <= 'Z' && s[p + 3] == ']') return 1000L * (67 - c);
		if (!digit(c)) continue;
		if (s[p + 3] == ']') return 1000L * (67 - (c - '0'));
		if (p + 4 < n && digit(s[p + 3]) && s[p + 4] == ']') {
			int v = (c - '0') * 10 + s[p + 3] - '0';
			if (v >= 10 && v <= 64) return 1000L * (67 - v);
		}
	}
	return 1000;
}

/* ---- dates ---- */

/* the year, month, day and hour org-parse-time-string reads in s[0, n)
   (org-ts-regexp0's first match): 0 when there is none */
static int ymdhm(const unsigned char *s, size_t n, long *y, long *m, long *d, long *h, long *mi)
{
	for (size_t p = 0; p + 10 <= n; p++) {
		size_t i;
		for (i = 0; i < 10; i++) if (i == 4 || i == 7 ? s[p + i] != '-' : !digit(s[p + i])) break;
		if (i < 10) continue;
		*y = (s[p] - '0') * 1000 + (s[p + 1] - '0') * 100 + (s[p + 2] - '0') * 10 + s[p + 3] - '0';
		*m = (s[p + 5] - '0') * 10 + s[p + 6] - '0';
		*d = (s[p + 8] - '0') * 10 + s[p + 9] - '0';
		*h = *mi = 0;
		/* \( +[^]+0-9>\r\n -]+\)?\( +\([0-9]\{1,2\}\):\([0-9]\{2\}\)\)? */
		size_t q = p + 10, r = q;
		while (r < n && s[r] == ' ') r++;
		if (r > q) { size_t w = r; while (w < n && !strchr("]+0123456789>\r\n -", s[w])) w++; if (w > r) q = w; }
		for (r = q; r < n && s[r] == ' '; r++) ;
		if (r > q && r < n && digit(s[r])) {
			size_t c = r + 1 < n && digit(s[r + 1]) ? r + 2 : r + 1;
			if (c + 2 < n && s[c] == ':' && digit(s[c + 1]) && digit(s[c + 2]))
				*h = c - r == 2 ? (s[r] - '0') * 10 + s[r + 1] - '0' : s[r] - '0', *mi = (s[c + 1] - '0') * 10 + s[c + 2] - '0';
		}
		return 1;
	}
	return 0;
}
static int ymdh(const unsigned char *s, size_t n, long *y, long *m, long *d, long *h)
{
	long mi;
	return ymdhm(s, n, y, m, d, h, &mi);
}
/* org-time-string-to-absolute s with day and prefer ('p' past, 'f'
   future, 0 nearest): org-closest-date; day < 0 (no daynr): the date.
   ORG_NONE when s holds no date (Org's error) */
static long absday(const unsigned char *s, size_t n, long cur, int prefer)
{
	long y, m, d, h;
	if (!ymdh(s, n, &y, &m, &d, &h)) return (long)ORG_NONE;
	long sday = date_days(y, m, d);
	if (cur < 0) return sday;
	size_t p;
	long v = 0;
	char u = 0;
	for (p = 0; p < n; p++) {   /* \+\([0-9]+\)\([hdwmy]\) */
		if (s[p] != '+') continue;
		size_t q = p + 1;
		while (q < n && digit(s[q])) q++;
		if (q > p + 1 && q < n && strchr("hdwmy", s[q])) {
			for (size_t i = p + 1; i < q; i++) v = v > 99999999 ? v : v * 10 + s[i] - '0';
			u = (char)s[q];
			break;
		}
	}
	if (!u || v == 0 || cur <= sday) return sday;
	long n1, n2;
	if (u == 'h') {
		long miss = ((24 * (cur - sday) - h) % v + v) % v;
		n1 = miss == 0 ? cur : cur - (1 + miss / 24);
		n2 = cur + (v - miss) / 24;
	} else if (u == 'd' || u == 'w') {
		long w = u == 'w' ? 7 * v : v;
		n1 = sday + w * ((cur - sday) / w);
		n2 = n1 + w;
	} else {
		int ty, tm, td;
		date_civil(cur, &ty, &tm, &td);
		if (u == 'm') {
			long k = (12 * (ty - y) + (tm - m) + (td > d ? 0 : -1)) / v * v;
			n1 = date_days(y, m + k, d);
			n2 = date_days(y, m + k + v, d);
		} else {
			long k = (ty - y - (tm > m || (tm == m && td > d) ? 0 : 1)) / v * v;
			n1 = date_days(y + k, m, d);
			n2 = date_days(y + k + v, m, d);
		}
	}
	return prefer == 'p' ? (cur == n2 ? n2 : n1) : prefer == 'f' ? (cur == n1 ? n1 : n2) :
	       labs(cur - n1) > labs(cur - n2) ? n2 : n1;
}
/* org-get-wdays: -\([0-9]+\)\([hdwmy]\)\(\'\|>\| \) in s, else the default */
static long wdays(const unsigned char *s, size_t n, int delay)
{
	for (size_t p = 0; p < n; p++) {
		if (s[p] != '-') continue;
		size_t q = p + 1;
		long v = 0;
		while (q < n && digit(s[q])) v = v > 99999999 ? v : v * 10 + s[q] - '0', q++;
		if (q == p + 1 || q >= n || !strchr("hdwmy", s[q]) || !(q + 1 == n || s[q + 1] == '>' || s[q + 1] == ' ')) continue;
		double f = s[q] == 'd' ? 1 : s[q] == 'w' ? 7 : s[q] == 'm' ? 30.4 : s[q] == 'y' ? 365.25 : 0.041667;
		return (long)(v * f);   /* floor: v * f >= 0 */
	}
	return delay ? 0 : 5;   /* org-scheduled-delay-days, org-deadline-warning-days */
}

/* ---- the entries of one day in one file: org-agenda-get-day-entries ---- */

static int ERR;   /* Org signals an error: the whole agenda fails */

/* the headline text after ^\*+  searched from headline k's start */
static void head_text(int k, size_t *a, size_t *z)
{
	size_t l = HD[k].begin, e;
	while (l < N && !(e = outline(l))) l = eol(l) < N ? eol(l) + 1 : N;
	if (l >= N) { *a = *z = N; return; }
	*a = e, *z = eol(e);
}
/* the raw value of timestamp t without its brackets */
static void raw(const OrgTs *t, size_t *a, size_t *z)
{
	size_t e = t->end;
	while (e > t->begin && blank(S[e - 1])) e--;
	*a = t->begin + 1, *z = e - 1;
}
/* re-search-forward \<KEY: *<\([^>]+\)> from headline k's contents to the
   end of that line: the '<', else ORG_NONE */
static size_t planpos(int k, const char *key)
{
	size_t c = HD[k].node + 1 < EN && E[HD[k].node + 1].parent == HD[k].node ? E[HD[k].node + 1].begin : HD[k].end, e = eol(c);
	size_t l = strlen(key);
	for (size_t p = c; p + l <= e; p++) {
		if (memcmp(S + p, key, l) || !wstart(S, N, p)) continue;
		size_t q = p + l;
		while (q < e && S[q] == ' ') q++;
		if (q >= e || S[q] != '<') continue;
		size_t r = q + 1;
		while (r < e && S[r] != '>') r++;
		if (r < e && r > q + 1) return q;
	}
	return ORG_NONE;
}
static int done(int k) { return HD[k].h.todo >= org_done; }

/* habit data of headline k (org-habit-parse-todo); 0 when Org errs */
static int habit(int k, Habit *hb)
{
	OrgTs t[3];
	if (HD[k].plan == ORG_NONE || !(org_planning((const char *)S, N, &E[HD[k].plan], t) & 4)) return 0;
	size_t a, z;
	raw(&t[2], &a, &z);
	long y, m, d, h;
	if (!ymdh(S + a, z - a, &y, &m, &d, &h)) return 0;
	hb->sched = date_days(y, m, d);
	/* org-repeat-re: [0-9]{4}-[0-9]{2}-[0-9]{2} [^>\n]*?\([.+]?\+[0-9]+[hdwmy]\(/[0-9]+[hdwmy]\)?\) */
	size_t p, r = ORG_NONE, ru = 0;
	for (p = a + 10; p < z && r == ORG_NONE; p++) {
		if (S[p] != '+') continue;
		size_t q = p + 1;
		while (q < z && digit(S[q])) q++;
		if (q > p + 1 && q < z && strchr("hdwmy", S[q])) r = p, ru = q;
	}
	if (r == ORG_NONE || S[a + 10] != ' ') return 0;
	/* org-habit-duration-to-days: the repeat's first [0-9]+[dwmy], so +2h/8d is 8 days */
	size_t re = ru + 1;
	if (re + 1 < z && S[re] == '/' && digit(S[re + 1])) { re++; while (re < z && digit(S[re])) re++; re += re < z && strchr("hdwmy", S[re]); }
	static const double f[] = { ['d'] = 1, ['w'] = 7, ['m'] = 30.4, ['y'] = 365.25 };
	long v = -1;
	for (size_t i = r; i < re && v < 0; i++) {
		if (!digit(S[i]) || digit(S[i - 1])) continue;
		size_t q = i;
		long w = 0;
		while (q < re && digit(S[q])) w = w > 99999999 ? w : w * 10 + S[q] - '0', q++;
		if (q < re && strchr("dwmy", S[q])) v = (long)(w * f[S[q]]);
	}
	if (v <= 0) return 0;
	hb->srep = v;
	hb->dl = hb->sched;
	if (re > ru + 1) {   /* /\([0-9]+[dwmy]\) */
		long w = 0;
		size_t q = ru + 2;
		while (q < re && digit(S[q])) w = w > 99999999 ? w : w * 10 + S[q] - '0', q++;
		if (q < re && strchr("dwmy", S[q])) {
			long dr = (long)(w * f[S[q]]);
			if (dr <= hb->srep) return 0;
			hb->dl = hb->sched + dr - hb->srep;
		}
	}
	/* the done dates, newest first, from the entry's end back */
	size_t end = HD[k].begin + 1;
	while (end < N && !(bol(end) == end && outline(end))) end = eol(end) < N ? eol(end) + 1 : N;
	hb->ndone = 0;
	for (size_t l = bol(end >= N ? N : end); hb->ndone < 28; ) {
		if (l <= HD[k].begin) break;
		l = bol(l - 1);
		size_t q = l, e = eol(l);
		while (q < e && blank(S[q])) q++;
		if (q >= e || S[q] != '-' || q + 1 >= e || !blank(S[q + 1])) continue;
		for (q++; q < e && blank(S[q]); q++) ;
		size_t ds = ORG_NONE, de = 0;
		if (e - q >= 14 && !memcmp(S + q, "CLOSING NOTE [", 14)) {
			size_t x = ts_re(S, N, q + 13, '[');
			if (x && x <= e) ds = q + 14, de = x - 1;
		} else if (e - q > 7 && !memcmp(S + q, "State \"", 7)) {
			size_t w = q + 7;
			int ok = (e - w > 5 && !memcmp(S + w, "DONE\"", 5)) || (e - w > 10 && !memcmp(S + w, "CANCELLED\"", 10));
			for (size_t x = e; ok && x > w; x--)   /* .* greedy: the last inactive timestamp */
				if (S[x - 1] == '[') { size_t y = ts_re(S, N, x - 1, '['); if (y && y <= e) { ds = x, de = y - 1; break; } }
		}
		if (ds == ORG_NONE) continue;
		long dd = ts_day(S + ds, de - ds);
		if (dd == (long)ORG_NONE) return 0;
		hb->done[hb->ndone++] = dd;
	}
	return 1;
}
/* org-habit-get-urgency */
static long habit_urgency(const Habit *h, long today)
{
	long pri = 1000 + (today - h->sched) * 10;
	if (h->sched != h->dl && today == h->dl) pri += 50;
	long slip = today - (h->dl - 1);
	return pri + (slip > 0 ? slip * 100 : slip * 10);
}
static int new_habit(int k, long today, Item *it)
{
	if (HBN == HBCAP) {
		size_t c = HBCAP ? 2 * HBCAP : 16;
		Habit *h = realloc(HB, c * sizeof *h);
		if (!h) { OOM = 1; return 0; }
		HB = h, HBCAP = c;
	}
	if (!habit(k, &HB[HBN])) { ERR = 1; return 0; }
	if (it) it->urgency = habit_urgency(&HB[HBN], today);
	HBN++;
	return 1;
}
static int is_habit(int k)
{
	size_t a, z;
	return prop(HD[k].props, "STYLE", &a, &z) && z - a == 5 && !memcmp(S + a, "habit", 5);
}

static long DLHEAD[1024];   /* the headlines (their begins) with a deadline shown today, for scheduled */
static int DLN;

/* org-agenda-get-deadlines */
static void get_deadlines(long cur, long today)
{
	DLN = 0;
	for (int k = 0; k < (int)HDN; k++) {
		OrgTs t[3];
		if (HD[k].plan == ORG_NONE || !(org_planning((const char *)S, N, &E[HD[k].plan], t) & 2)) continue;
		if (t[1].type != 'a' && t[1].type != 'A') continue;
		if (ARCHIVED || HD[k].skip) continue;
		size_t a, z;
		raw(&t[1], &a, &z);
		size_t pos = planpos(k, "DEADLINE:");
		if (pos == ORG_NONE) { ERR = 1; return; }
		long dl = absday(S + a, z - a, -1, 0);
		if (dl == (long)ORG_NONE) continue;
		long rep = cur <= today ? dl : absday(S + a, z - a, cur, 'f');
		long diff = dl - cur, w = wdays(S + a, z - a, 0);
		int istoday = cur == today;
		if (cur == dl || cur == rep) ;
		else if (!istoday) continue;
		else if (dl > cur) { if (diff > w) continue; }
		else if (10000 < -diff) continue;
		if (done(k)) continue;
		char ex[32];
		if (istoday && dl < today) snprintf(ex, sizeof ex, "%2ld d. ago: ", -diff);
		else if (istoday && dl > today) snprintf(ex, sizeof ex, "In %3ld d.: ", diff);
		else snprintf(ex, sizeof ex, "Deadline:  ");
		Str tm = { 0 };
		const char *dt = NULL;
		if (cur == dl || cur == rep) {
			dt = "";
			for (size_t p = a; p < z; p++) {   /*  \([012]?[0-9]:[0-9][0-9]\) */
				if (S[p] != ' ') continue;
				size_t q = p + 1, h = q;
				if (h < z && S[h] >= '0' && S[h] <= '2' && h + 1 < z && digit(S[h + 1]) && h + 4 < z && S[h + 2] == ':') h++;
				if (h < z && digit(S[h]) && h + 3 < z && S[h + 1] == ':' && digit(S[h + 2]) && digit(S[h + 3])) {
					str_add(&tm, (const char *)S + q, z - q); str_add(&tm, " ", 1);
					dt = tm.s;
					break;
				}
			}
		}
		size_t ha, hz;
		head_text(k, &ha, &hz);
		Item *it = item(ex, (const char *)S + ha, hz - ha, NULL, 0, k, dt, dt ? strlen(dt) : 0, 0, 0, 0, 0, 0);
		str_free(&tm);
		if (!it) return;
		it->pos = pos;
		it->urgency = (istoday ? -diff : 0) + priority(it);
		if (DLN < 1024) DLHEAD[DLN++] = (long)HD[k].begin;
	}
}

/* org-agenda-get-progress: \(\<CLOSED:\|\<CLOCK:\) *\[DATE */
static void get_progress(long cur)
{
	int y, m, d;
	char date[16], clocked[16] = "";   /* Org's clocked lives across the loop: a clock line without its bracket keeps the last one */
	date_civil(cur, &y, &m, &d);
	snprintf(date, sizeof date, "%04d-%02d-%02d", y, m, d);
	for (size_t p = 0; p < N; p++) {
		int closed;
		size_t q;
		if (p + 7 <= N && !memcmp(S + p, "CLOSED:", 7) && wstart(S, N, p)) closed = 1, q = p + 7;
		else if (p + 6 <= N && !memcmp(S + p, "CLOCK:", 6) && wstart(S, N, p)) closed = 0, q = p + 6;
		else continue;
		while (q < N && S[q] == ' ') q++;
		if (q + 11 > N || S[q] != '[' || memcmp(S + q + 1, date, 10)) continue;
		size_t m0 = p, pt = q + 11;   /* point: the match's end */
		if (skip(&pt)) { p = pt - 1; continue; }
		/* timestr: the match's start to the line's end, cut after its inactive timestamp */
		size_t e = eol(m0), ts = ORG_NONE, tz = 0;
		for (size_t x = m0; x < e && ts == ORG_NONE; x++) { size_t w = S[x] == '[' ? ts_re(S, N, x, '[') : 0; if (w && w <= e) ts = x, tz = w; }
		Str tstr = { 0 };
		if (ts == ORG_NONE) str_add(&tstr, (const char *)S + m0, e - m0);
		else {
			str_add(&tstr, (const char *)S + m0, tz - m0);
			strcpy(clocked, "-");
			/* \([0-9]\{1,2\}:[0-9]\{2\}\)\].*?\([0-9]\{1,2\}:[0-9]\{2\}\) in the rest */
			size_t r1 = ORG_NONE, r1z = 0, r2 = ORG_NONE, r2z = 0;
			for (size_t x = tz; !closed && x < e && r1 == ORG_NONE; x++) {
				if (!digit(S[x])) continue;
				size_t c = x + 1 < e && digit(S[x + 1]) ? x + 2 : x + 1;
				for (; c > x; c--) if (c + 3 < e && S[c] == ':' && digit(S[c + 1]) && digit(S[c + 2]) && S[c + 3] == ']') break;
				if (c == x) continue;
				size_t f = c + 4;
				for (size_t w = f; w < e; w++) {
					if (!digit(S[w])) continue;
					size_t cc = w + 1 < e && digit(S[w + 1]) && w + 2 < e && S[w + 2] == ':' ? w + 2 : w + 1;
					if (cc + 2 < e && S[cc] == ':' && digit(S[cc + 1]) && digit(S[cc + 2])) { r2 = w, r2z = cc + 3; break; }
				}
				if (r2 != ORG_NONE) r1 = x, r1z = c + 3;
			}
			if (r1 != ORG_NONE) {
				tstr.n--;
				str_add(&tstr, "-", 1); str_add(&tstr, (const char *)S + r1, r1z - r1); str_add(&tstr, "]", 1);
				snprintf(clocked, sizeof clocked, "%.*s", (int)(r2z - r2), (const char *)S + r2);
			}
		}
		/* org-agenda-log-mode-add-notes: the note under a clock line */
		size_t na = ORG_NONE, nz = 0;
		if (!closed && e < N) {
			size_t l = e + 1, le = eol(l), x = l;
			while (x < le && blank(S[x])) x++;
			if (x < le && S[x] == '-' && x + 1 < le && blank(S[x + 1])) {
				x++;
				while (x < le && blank(S[x])) x++;
				if (x < le && S[x] != '-') { na = x, nz = le; while (nz > na && blank(S[nz - 1])) nz--; }
			}
		}
		size_t hl = back_heading(pt);
		if (hl == ORG_NONE) { str_free(&tstr); p = pt - 1; continue; }
		int k = head_at(hl);
		size_t ha = outline(hl), hz = eol(hl);
		T.n = 0;
		Str txt = { 0 };
		str_add(&txt, (const char *)S + ha, hz - ha);
		if (na != ORG_NONE) {
			size_t g, x = tag_group(txt.s, txt.n, &g);
			if (x != ORG_NONE) {
				Str t2 = { 0 };
				str_add(&t2, txt.s, x); str_add(&t2, " - ", 3); str_add(&t2, (const char *)S + na, nz - na);
				str_add(&t2, " ", 1); str_add(&t2, txt.s + g, txt.n - g);
				str_free(&txt); txt = t2;
			} else { str_add(&txt, " - ", 3); str_add(&txt, (const char *)S + na, nz - na); }
		}
		char ex[48];
		if (closed) snprintf(ex, sizeof ex, "Closed:    ");
		else snprintf(ex, sizeof ex, "Clocked:   (%s)", clocked);
		Item *it = item(ex, txt.s, txt.n, NULL, 0, k, tstr.s, tstr.n, 0, 0, 0, 0, 1);   /* org-agenda-search-headline-for-time nil */
		str_free(&txt); str_free(&tstr);
		if (!it) return;
		it->pos = m0;
		it->urgency = 100000;
		p = e > p ? e - 1 : p;   /* (goto-char (line-end-position)) */
	}
}

/*  \([012]?[0-9]:[0-9][0-9]\) in s[a, z): the time from there on, with a
   space after, in tm (what the agenda takes as dotime); "" when none */
static const char *stime_of(size_t a, size_t z, Str *tm)
{
	for (size_t p = a; p < z; p++) {
		if (S[p] != ' ') continue;
		size_t q = p + 1, h = q;
		if (h + 4 < z && S[h] >= '0' && S[h] <= '2' && digit(S[h + 1]) && S[h + 2] == ':') h++;
		if (h + 3 < z && digit(S[h]) && S[h + 1] == ':' && digit(S[h + 2]) && digit(S[h + 3])) {
			str_add(tm, (const char *)S + q, z - q); str_add(tm, " ", 1);
			return tm->s;
		}
	}
	return "";
}

/* org-agenda-get-scheduled */
static void get_scheduled(long cur, long today)
{
	for (int k = 0; k < (int)HDN; k++) {
		OrgTs t[3];
		if (HD[k].plan == ORG_NONE || !(org_planning((const char *)S, N, &E[HD[k].plan], t) & 4)) continue;
		if (t[2].type != 'a' && t[2].type != 'A') continue;
		if (ARCHIVED || HD[k].skip) continue;
		size_t a, z;
		raw(&t[2], &a, &z);
		size_t pos = planpos(k, "SCHEDULED:");
		if (pos == ORG_NONE) { ERR = 1; return; }
		long sc = absday(S + a, z - a, -1, 0);
		if (sc == (long)ORG_NONE) continue;
		long rep = cur <= today ? sc : absday(S + a, z - a, cur, 'f');
		long diff = cur - sc, delay = wdays(S + a, z - a, 1);
		int istoday = cur == today, past = sc < today, hab = is_habit(k);
		if ((delay > 0 && diff < delay) || diff > 10000 || sc > cur || (cur != sc && cur != today && cur != rep)) continue;
		if (done(k)) continue;
		if (hab && !istoday) continue;
		char ex[32];
		if (istoday && past) snprintf(ex, sizeof ex, "Sched.%2ldx: ", diff);
		else snprintf(ex, sizeof ex, "Scheduled: ");
		Str tm = { 0 };
		const char *dt = !hab && cur != sc && cur != rep ? NULL : stime_of(a, z, &tm);
		size_t ha, hz;
		head_text(k, &ha, &hz);
		Item *it = item(ex, (const char *)S + ha, hz - ha, NULL, 0, k, dt, dt ? strlen(dt) : 0, 0, 0, 0, hab, 0);
		str_free(&tm);
		if (!it) return;
		it->pos = pos;
		if (hab) {
			if (!new_habit(k, today, it)) return;
			it->habit = (int)HBN;
		} else it->urgency = 99 + diff + priority(it);
	}
}

/* org-tr-regexp at p: <\(DATE\(?: .*?\)?\)>--?-?<\(DATE\(?: .*?\)?\)>, the
   groups [*a1, *z1) and [*a2, *z2); its end, else 0 */
static size_t tr_re(size_t p, size_t *a1, size_t *z1, size_t *a2, size_t *z2)
{
	size_t e = eol(p);
	for (size_t x = p + 11; x < e; x++) {   /* each '>' the first group may end at, shortest first */
		if (S[x] != '>' || ts_re(S, x + 1, p, '<') != x + 1) continue;
		size_t d = x + 1, c = d;
		while (c < e && c < d + 3 && S[c] == '-') c++;
		for (; c > d; c--) {
			size_t w = ts_re(S, N, c, '<');
			if (w && w <= e) { *a1 = p + 1, *z1 = x, *a2 = c + 1, *z2 = w - 1; return w; }
		}
	}
	return 0;
}
/* org-at-date-range-p 'inactive-ok at p: org-tr-regexp-both */
static int in_range(size_t p)
{
	size_t q = p;
	for (int i = 0; i < 2; i++) {
		while (q > 0 && !strchr("[<\r\n", S[q - 1])) q--;
		while (q > 0 && (S[q - 1] == '<' || S[q - 1] == '[')) q--;
		/* org-tr-regexp-both: either bracket on each stamp */
		size_t w = ts_re(S, N, q, 0);
		if (w) {
			size_t c = w;
			while (c < N && c < w + 3 && S[c] == '-') c++;
			for (; c > w; c--) { size_t v = ts_re(S, N, c, 0); if (v && v >= p) return 1; }
			/* the first stamp may end at a later bracket */
			for (size_t x = w; x < eol(q); x++) {
				if (S[x] != '>' && S[x] != ']') continue;
				size_t c2 = x + 1;
				while (c2 < N && c2 < x + 4 && S[c2] == '-') c2++;
				for (; c2 > x + 1; c2--) { size_t v = ts_re(S, N, c2, 0); if (v && v >= p) return 1; }
			}
		}
	}
	return 0;
}

/* org-agenda-get-blocks */
static void get_blocks(long cur)
{
	for (size_t p = 0; p + 11 < N; p++) {
		size_t a1, z1, a2, z2, w;
		if (S[p] != '<' || !(w = tr_re(p, &a1, &z1, &a2, &z2))) continue;
		size_t pt = w;
		if (skip(&pt)) { p = pt - 1; continue; }
		long sd = ts_day(S + a1, z1 - a1), ed = ts_day(S + a2, z2 - a2);
		if (cur - sd > -1 && ed - cur > -1) {
			size_t hl = back_heading(pt);
			if (hl == ORG_NONE) { ERR = 1; return; }   /* org-get-todo-state: before the first headline */
			int k = head_at(hl);
			char ex[64] = "";
			if (sd != ed) snprintf(ex, sizeof ex, "(%ld/%ld): ", 1 + cur - sd, 1 + ed - sd);
			Str dt = { 0 };
			if (sd == cur) { str_add(&dt, "<", 1); str_add(&dt, (const char *)S + a1, z1 - a1); str_add(&dt, ">", 1); }
			if (sd == cur && ed == cur) str_add(&dt, "--", 2);
			if (ed == cur) { str_add(&dt, "<", 1); str_add(&dt, (const char *)S + a2, z2 - a2); str_add(&dt, ">", 1); }
			size_t ha = hl;
			while (S[ha] == '*') ha++;
			while (ha < N && blank(S[ha])) ha++;
			Item *it = item(ex, (const char *)S + ha, eol(ha) - ha, NULL, 0, k, dt.n ? dt.s : NULL, dt.n, 0, 0, 0, 0, 0);
			str_free(&dt);
			if (!it) return;
			it->pos = w;
			it->urgency = priority(it);
		}
		p = w - 1;
	}
}

/* org-at-timestamp-p 'agenda at q, the stamp starting at a */
static int agenda_ts(size_t a, size_t q)
{
	OrgTs x;
	if (!org_ts((const char *)S, N, a, &x) || x.end < q) return 0;
	size_t j = at_node(q);
	int t = j == ORG_NONE ? -1 : E[j].type;
	return t == ORG_PLANNING || t == ORG_NODE_PROPERTY || t == ORG_PARAGRAPH || t == ORG_HEADLINE ||
	       t == ORG_TABLE_ROW || t == ORG_VERSE_BLOCK;
}

/* org-agenda-get-timestamps */
static void get_timestamps(long cur, long today)
{
	int y, m, d;
	char date[16];
	date_civil(cur, &y, &m, &d);
	snprintf(date, sizeof date, "%04d-%02d-%02d", y, m, d);
	for (size_t p = 0; p < N; p++) {
		if (S[p] != '<') continue;
		size_t me = 0, ra = ORG_NONE, rz = 0;
		if (p + 11 <= N && !memcmp(S + p + 1, date, 10)) me = p + 11;
		else {   /* <[0-9]+-[0-9]+-[0-9]+[^>\n]+?\+[0-9]+[hdwmy]> */
			size_t q = p + 1;
			for (int i = 0; i < 3 && q; i++) {
				size_t s0 = q;
				while (q < N && digit(S[q])) q++;
				if (q == s0 || (i < 2 && (q >= N || S[q++] != '-'))) q = 0;
			}
			for (size_t x = q ? q + 1 : N; x < N && S[x] != '>' && S[x] != '\n'; x++) {
				if (S[x] != '+') continue;
				size_t u = x + 1;
				while (u < N && digit(S[u])) u++;
				if (u > x + 1 && u + 1 < N && strchr("hdwmy", S[u]) && S[u + 1] == '>') { me = u + 2; ra = p, rz = me; break; }
			}
		}
		if (!me) continue;
		size_t pt = me;
		int k = head_at(pt);
		size_t l = bol(pt), pl = l;
		while (pl < N && blank(S[pl])) pl++;
		int planning = k >= 0 && (pl + 7 <= N && (!memcmp(S + pl, "CLOSED:", 7) || (pl + 9 <= N && !memcmp(S + pl, "DEADLINE:", 9)) ||
		                         (pl + 10 <= N && !memcmp(S + pl, "SCHEDULED:", 10)))) && l == eol(HD[k].begin) + 1;
		size_t j = at_node(pt);
		if (in_range(pt) || planning || (j != ORG_NONE && E[j].type == ORG_PLANNING) || back_heading(eol(pt)) == ORG_NONE || !agenda_ts(p, pt)) {
			p = pt - 1;
			continue;
		}
		if (j != ORG_NONE && E[j].type == ORG_COMMENT) { p = pt - 1; continue; }
		if (ARCHIVED) return;
		if (k >= 0 && HD[k].skip) { p = subtree_end(k) - 1; continue; }
		if (j != ORG_NONE && E[j].type == ORG_SRC_BLOCK) {
			size_t e = E[j].end;
			while (e > 0 && strchr(" \t\n\r", S[e - 1])) e--;
			if (!(l <= E[j].aff || eol(pt) >= e)) { p = pt - 1; continue; }
		}
		size_t ts = p, tz = ra != ORG_NONE ? rz : ts_re(S, N, p, 0);
		if (ra != ORG_NONE) {
			long past = absday(S + ra, rz - ra, cur > today ? today : cur, 'p');
			long fut = cur <= today ? past : absday(S + ra, rz - ra, cur, 'f');
			if (cur != past && cur != fut) { p = pt - 1; continue; }
		}
		size_t hl = back_heading(pt);
		int kk = head_at(hl), hab = is_habit(kk);
		size_t ha = hl;
		while (S[ha] == '*') ha++;
		while (ha < N && blank(S[ha])) ha++;
		Item *it = item(NULL, (const char *)S + ha, eol(ha) - ha, NULL, 0, kk, (const char *)S + ts, tz ? tz - ts : 0, 'T', 0, 0, hab, 0);
		if (!it) return;
		it->pos = p;
		if (hab) { if (!new_habit(kk, today, it)) return; }
		else it->urgency = priority(it);
		p = pt - 1;
	}
}

/* ---- the TODO list and the tags match ---- */

/* \(?:[ \t]+\(:TAGS:\)\)?[ \t]*$ from q to e: 1, the tags in [*ta, *tz)
   (*ta ORG_NONE when none); 0 when it does not match */
static int tail(size_t q, size_t e, size_t *ta, size_t *tz)
{
	size_t g, x = tag_group((const char *)S + q, e - q, &g), r = q;
	*ta = ORG_NONE;
	if (x == 0 && q < e && blank(S[q])) {
		*ta = *tz = q + g;
		while (*tz < e && !blank(S[*tz])) ++*tz;
		return 1;
	}
	while (r < e && blank(S[r])) r++;
	return r == e;
}
/* org-get-heading: org-complex-heading-regexp's todo, priority, headline
   ("" when none) and tags of the headline at l, joined by spaces, into V;
   the headline is V[VA, VZ) */
static Str V;
static size_t VA, VZ;
static void get_heading(size_t l)
{
	size_t e = eol(l), q = l, sp;
	while (q < e && S[q] == '*') q++;
	V.n = 0; str_add(&V, "", 0);
	for (int kw = 1; kw >= 0; kw--) {   /* \(?: +\(KEYWORD\)\)?, first with it */
		size_t a = q, ka = 0;
		for (sp = a; sp < e && S[sp] == ' '; sp++) ;
		if (kw) {
			int i;
			for (i = 0; org_todo[i]; i++) if (sp > a && e - sp >= strlen(org_todo[i]) && !memcmp(S + sp, org_todo[i], strlen(org_todo[i]))) break;
			if (!org_todo[i]) continue;
			ka = sp, a = sp + strlen(org_todo[i]);
		}
		for (int pr = 1; pr >= 0; pr--) {   /* \(?: +\(\[#\(?:[A-Z]\|[0-9]\|[1-5][0-9]\|6[0-4]\)\]\)\)? */
			size_t b = a, pa = 0, ta, tz, ha = b, h = b;
			if (pr) {
				for (sp = b; sp < e && S[sp] == ' '; sp++) ;
				size_t x = sp + 2;
				if (sp == b || sp + 3 >= e || S[sp] != '[' || S[sp + 1] != '#') continue;
				int c = S[x];
				if (!((c >= 'A' && c <= 'Z') || digit(c))) continue;
				if (S[x + 1] != ']' && c >= '1' && c <= '6' && digit(S[x + 1]) && x + 2 < e && S[x + 2] == ']' && (c < '6' || S[x + 1] <= '4')) x++;
				if (S[x + 1] != ']') continue;
				pa = sp, b = x + 2;
			}
			/* \(?: +\(.*?\)\)??: without the headline first, then the shortest */
			if (!tail(b, e, &ta, &tz)) {
				for (ha = b; ha < e && S[ha] == ' '; ha++) ;
				if (ha == b) continue;
				for (h = ha; !tail(h, e, &ta, &tz); h++) ;
			}
			if (ka) { str_add(&V, (const char *)S + ka, a - ka); str_add(&V, " ", 1); }
			if (pa) { str_add(&V, (const char *)S + pa, b - pa); str_add(&V, " ", 1); }
			VA = V.n;
			str_add(&V, (const char *)S + ha, h - ha);
			VZ = V.n;
			if (ta != ORG_NONE) { str_add(&V, " ", 1); str_add(&V, (const char *)S + ta, tz - ta); }
			return;
		}
	}
}

/* org-agenda-get-todos: ^\(\*+\)\(?: +\(NEXT\|TODO\|WAIT\)\)\(?: +\(.*?\)\)?[ \t]*$ */
static void get_todos(void)
{
	for (size_t l = 0, e; l < N; l = e + 1) {
		size_t q = l, sp, k = 0, r;
		e = eol(l);
		while (q < e && S[q] == '*') q++;
		for (sp = q; sp < e && S[sp] == ' '; sp++) ;
		int i;
		for (i = 0; i < org_done && !k; i++)
			if (q > l && sp > q && e - sp >= strlen(org_todo[i]) && !memcmp(S + sp, org_todo[i], strlen(org_todo[i]))) k = strlen(org_todo[i]);
		if (!k) continue;
		for (r = sp + k; r < e && blank(S[r]); r++) ;
		if (sp + k < e && S[sp + k] != ' ' && r < e) continue;
		size_t pt = l;
		if (skip(&pt)) { e = pt > l && pt == bol(pt) ? pt - 1 : eol(pt); continue; }
		int h = head_at(l);
		Item *it = item("", (const char *)S + sp, e - sp, NULL, 0, h, "", 0, 0, 0, 0, 0, 0);
		if (!it) return;
		it->pos = l;
		it->urgency = 1 + priority(it);
	}
}

/* org-make-tags-matcher and its matcher, read again for each headline:
   the match is split into the tags part and the TODO part (after the last
   run of slashes, when no '"' follows), each an or (|) of ands of terms */

static long TODAY;
static long NOW;

/* string-to-number */
static double num(const char *s, size_t n)
{
	char b[64];
	size_t i = 0, k = 0;
	while (i < n && blank(s[i])) i++;
	if (i < n && (s[i] == '-' || s[i] == '+')) b[k++] = s[i++];
	while (i < n && k < 60 && (digit(s[i]) || s[i] == '.' || ((s[i] == 'e' || s[i] == 'E') && i + 1 < n && (digit(s[i + 1]) || s[i + 1] == '-' || s[i + 1] == '+')))) {
		if ((s[i] == 'e' || s[i] == 'E')) b[k++] = s[i++];
		b[k++] = s[i++];
	}
	b[k] = 0;
	return strtod(b, NULL);
}
/* org-2ft: the time in s as seconds, 0 when it has none */
static double ft(const char *s, size_t n)
{
	long y, m, d, h, mi;
	if (!ymdhm((const unsigned char *)s, n, &y, &m, &d, &h, &mi)) return 0;
	return (double)date_days(y, m, d) * 86400 + h * 3600 + mi * 60;
}
/* org-matcher-time */
static double mtime(const char *s, size_t n)
{
	double today = (double)TODAY * 86400, now = NOW * 60.0;
	if (n == 5 && !memcmp(s, "<now>", 5)) return now;
	if (n == 7 && !memcmp(s, "<today>", 7)) return today;
	if (n == 10 && !memcmp(s, "<tomorrow>", 10)) return today + 86400;
	if (n == 11 && !memcmp(s, "<yesterday>", 11)) return today - 86400;
	size_t i = 2;
	while (i < n && digit(s[i])) i++;
	if (n > 4 && s[0] == '<' && (s[1] == '+' || s[1] == '-') && i > 2 && i == n - 2 && s[n - 1] == '>' && strchr("hdwmy", s[i])) {
		static const double u[] = { ['h'] = 3600, ['d'] = 86400, ['w'] = 604800, ['m'] = 2678400, ['y'] = 31557600 };
		return (s[i] == 'h' ? now : today) + num(s + 1, i - 1) * u[(unsigned char)s[i]];
	}
	return ft(s, n);
}
/* c (<0, 0, >0) under org-op-to-function's operator o */
static int op_ok(const char *o, size_t ol, double c)
{
	if (ol == 2 && (o[1] == '>' || o[0] == '!' || o[0] == '/')) return c != 0;
	if (o[0] == '=') return c == 0;
	if (o[0] == '<') return ol == 2 ? c <= 0 : c < 0;
	return ol == 2 ? c >= 0 : c > 0;
}

/* the matcher's value of property name for headline k (with its TODO
   keyword index todo) into U: 1, or 0 for nil */
static int entry_get(int k, int todo, const char *name)
{
	size_t a, z, e = eol(HD[k].begin);
	U.n = 0; str_add(&U, "", 0);
	if (!strcmp(name, "LEVEL")) return str_addf(&U, "%d", HD[k].h.level), 1;
	if (!strcmp(name, "TODO")) return todo >= 0 && !str_addz(&U, org_todo[todo]);
	if (!strcmp(name, "CATEGORY")) {   /* org-get-category */
		const char *c;
		size_t n;
		if (!category(k, &c, &n)) c = "???", n = 3;
		return !str_add(&U, c, n);
	}
	if (!strcmp(name, "PRIORITY")) {   /* org-priority-regexp on the line, else "B" */
		for (size_t p = HD[k].begin; p + 3 < e; p++) {
			if (S[p] != '[' || S[p + 1] != '#') continue;
			size_t q = p + 2;
			int c = upper(S[q]);
			if (c >= 'A' && c <= 'Z' && S[q + 1] == ']') return !str_add(&U, (const char *)S + q, 1);
			if (!digit(c)) continue;
			if (S[q + 1] == ']') return !str_add(&U, (const char *)S + q, 1);
			if (q + 2 < e && digit(S[q + 1]) && S[q + 2] == ']' && c >= '1' && (c < '6' || (c == '6' && S[q + 1] <= '4'))) return !str_add(&U, (const char *)S + q, 2);
		}
		return !str_add(&U, "B", 1);
	}
	if (!strcmp(name, "SCHEDULED") || !strcmp(name, "DEADLINE") || !strcmp(name, "CLOSED")) {
		OrgTs t[3];
		int j = name[0] == 'C' ? 0 : name[0] == 'D' ? 1 : 2;
		if (HD[k].plan == ORG_NONE || !(org_planning((const char *)S, N, &E[HD[k].plan], t) >> j & 1)) return 0;
		raw(&t[j], &a, &z);
		return !str_add(&U, (const char *)S + a - 1, z - a + 2);
	}
	if (!strcmp(name, "TAGS") || !strcmp(name, "ALLTAGS")) {   /* org-make-tag-string */
		if (name[0] == 'T') { TGN = 0; tags_of(HD[k].h.ga, HD[k].h.gz, 0); }
		else get_tags(k);
		for (int i = 0; i < TGN; i++) { str_add(&U, ":", 1); str_add(&U, (const char *)S + TG[i].a, TG[i].z - TG[i].a); }
		return TGN && !str_add(&U, ":", 1);
	}
	if (!strcmp(name, "ITEM")) return get_heading(HD[k].begin), !str_add(&U, V.s + VA, VZ - VA);
	if (!prop(HD[k].props, name, &a, &z) || (z - a == 3 && !memcmp(S + a, "nil", 3))) return 0;   /* org-not-nil */
	return !str_add(&U, (const char *)S + a, z - a);
}

/* the term at m[p, n): ^&?\([-+:]\)?\(TERM\), TERM a tag regexp {...}, a
   property comparison NAME OP \*? OPERAND or a tag; its end, 0 when none;
   *v its value for headline k (todo its keyword), in the TODO part
   (tags 0) whether TERM is the keyword */
static size_t term(const char *m, size_t n, size_t p, int k, int todo, int tags, int *v)
{
	size_t q = p + (p < n && m[p] == '&'), r, z = 0;
	int minus = q < n && m[q] == '-', res = 0;
	q += q < n && strchr("-+:", m[q]);
	if (q < n && m[q] == '{') {   /* a tag regexp: not supported, false */
		for (r = q + 1; r < n && m[r] != '}'; r++) ;
		if (r < n && r > q + 1) z = r + 1;
	}
	for (r = q; !z && r < n; )   /* \(?:[[:alnum:]_]+\|\\[^[:space:]]\)+ */
		if (m[r] == '\\' && r + 1 < n && !strchr(" \t\n\r\f", m[r + 1])) r += 2;
		else if (m[r] == '_' || IN(ALNUM, uni_cp((const unsigned char *)m, n, r))) r += uni_len((const unsigned char *)m, n, r);
		else break;
	static const char *const ops[] = { "<=", "<", "==", "=", ">=", ">", "!=", "/=", "<>" };   /* [<=>]=?\|[!/]=\|<>, in the regexp's order */
	for (size_t o = 0; !z && r > q && o < sizeof ops / sizeof *ops; o++) {
		size_t ol = strlen(ops[o]), x = r + ol, xe = x;
		if (x > n || memcmp(m + r, ops[o], ol)) continue;
		int star = x < n && m[x] == '*';
		x += star;
		if (x < n && m[x] == '{') { for (xe = x + 1; xe < n && m[xe] != '}'; xe++) ; xe = xe < n && xe > x + 1 ? xe + 1 : x; }
		else if (x < n && m[x] == '"') { for (xe = x + 1; xe < n && m[xe] != '"'; xe++) ; xe = xe < n ? xe + 1 : x; }
		else {   /* -?[.0-9]+\(?:[eE][-+]?[0-9]+\)? */
			size_t d = xe = x + (x < n && m[x] == '-'), f;
			while (xe < n && (m[xe] == '.' || digit(m[xe]))) xe++;
			if (xe == d) xe = x;
			else if (xe < n && (m[xe] == 'e' || m[xe] == 'E')) {
				for (f = xe + 1 + (xe + 1 < n && (m[xe + 1] == '-' || m[xe + 1] == '+')), d = f; f < n && digit(m[f]); f++) ;
				if (f > d) xe = f;
			}
		}
		if (xe == x) continue;
		z = xe;
		if (!tags) break;
		char name[64];   /* upcased, backslashes taken out */
		size_t nl = 0;
		for (size_t i = q; i < r && nl < 63; i++) { i += m[i] == '\\'; name[nl++] = (char)upper((unsigned char)m[i]); }
		name[nl] = 0;
		int have = entry_get(k, todo, name);
		const char *pv = m + x;
		size_t pn = xe - x;
		if (pv[0] == '{') res = 0;   /* a regexp: not supported */
		else if (pv[0] == '"' && pn > 4 && (pv[1] == '<' || pv[1] == '[') && (pv[pn - 2] == '>' || pv[pn - 2] == ']') &&
		         (digit(pv[2]) || !strncmp(pv + 2, "now", 3) || !strncmp(pv + 2, "today", 5) || !strncmp(pv + 2, "tomorrow", 8) ||
		          ((pv[2] == '+' || pv[2] == '-') && digit(pv[3]) && strchr("dmwy", pv[3 + strspn(pv + 3, "0123456789")])))) {   /* ^"[[<]\(?:[0-9]+\|now\|today\|tomorrow\|[+-][0-9]+[dmwy]\).*[]>]"$ */
			double a = ft(U.s, U.n), b = mtime(pv + 1, pn - 2);
			/* org-time<> is (\= a b), the symbol =: equality */
			res = a > 0 && b > 0 && (o >= 6 ? a == b : op_ok(ops[o], ol, (a > b) - (a < b)));
		} else if (pv[0] == '"') {
			size_t l = U.n < pn - 2 ? U.n : pn - 2;
			int c = memcmp(U.s, pv + 1, l);
			res = op_ok(ops[o], ol, c ? c : (U.n > pn - 2) - (U.n < pn - 2));
		} else {
			double a = num(U.s, U.n), b = num(pv, pn);
			res = op_ok(ops[o], ol, (a > b) - (a < b));
		}
		res &= have || !star;
	}
	if (!z) {   /* a tag: [[:alnum:]_@#%]+ */
		for (r = q; r < n && (strchr("_@#%", m[r]) || IN(ALNUM, uni_cp((const unsigned char *)m, n, r))); r += uni_len((const unsigned char *)m, n, r)) ;
		if (r == q) return 0;
		z = r;
		if (tags) {
			get_tags(k);
			for (int i = 0; i < TGN && !res; i++) res = TG[i].z - TG[i].a == r - q && !memcmp(S + TG[i].a, m + q, r - q);
		}
	}
	if (!tags) {   /* (equal todo kwd), a regexp never */
		size_t a = q, l = z - a;
		res = todo >= 0 && m[a] != '{' && strlen(org_todo[todo]) == l && !memcmp(org_todo[todo], m + a, l);
	}
	*v = minus ? !res : res;
	return z;
}
/* m[0, n), split at | by org-split-string, for headline k: a tags part
   (tags 1: an empty and is true, a piece ending in \ takes the next one) or
   a TODO part (an empty and is false) */
static int match_or(const char *m, size_t n, int k, int todo, int tags)
{
	for (size_t a = 0, b; a <= n; a = b + 1) {
		for (b = a; b < n && m[b] != '|'; b++) ;
		if ((a == 0 && b == 0) || (a == n && a > 0)) continue;   /* the separator first or last */
		while (tags && b > a && m[b - 1] == '\\' && b + 1 < n) for (b++; b < n && m[b] != '|'; b++) ;
		int all = 1, cnt = 0, v;
		for (size_t p = a, z; p < b && (z = term(m, b, p, k, todo, tags, &v)); p = z) all &= v, cnt++;
		if (all && (tags || cnt)) return 1;
	}
	return 0;
}
/* org-make-tags-matcher's split of match m: the tags part m[0, MT), the
   TODO part m[MU, n) (MU == n: none), TODO entries only (MONLY); 0 when
   Org errs (an empty piece between bars in the tags part) */
static size_t MT, MU;
static int MONLY;
static int split_match(const char *m)
{
	size_t n = strlen(m), s = 0, nw = 0;
	MT = MU = n;
	for (size_t i = 0; i < n; i++) if (m[i] == '/' && (i == 0 || m[i - 1] != '/')) s = i;   /* the last run of slashes */
	if (s < n && m[s] == '/' && !strchr(m + s, '"')) {
		for (MT = MU = s; MU < n && m[MU] == '/'; MU++) ;
		if (MU < n && m[MU] == '!') MONLY = 1, MU++;
		size_t w = MU;
		while (w < n && strchr(" \t\n\r\f", m[w])) w++;
		if (w == n) MU = n;
	}
	for (size_t i = 0; i < MT; i++) nw |= !strchr(" \t\n\r\f", m[i]);
	if (!nw) MT = 0;
	for (size_t i = 1; i + 1 < MT; i++) if (m[i] == '|' && m[i + 1] == '|') return 0;   /* (substring "" -1) */
	return 1;
}
/* org-scan-tags's test of headline k against match m */
static int matches(const char *m, int k)
{
	int todo = HD[k].h.todo;
	if (MONLY && (todo < 0 || todo >= org_done)) return 0;
	return (!MT || match_or(m, MT, k, todo, 1)) && (MU == strlen(m) || match_or(m + MU, strlen(m) - MU, k, todo, 0));
}
static void get_tagged(const char *m)
{
	for (int k = 0; k < (int)HDN; k++) {
		if (!matches(m, k) || HD[k].skip || ARCHIVED) continue;
		get_heading(HD[k].begin);
		const char *c;
		size_t cn;
		category(k, &c, &cn);   /* org-entry-get-with-inheritance, the file name for nil */
		Item *it = item("", V.s, V.n, c, cn, k, NULL, 0, 0, 0, 0, 0, 0);
		if (!it) return;
		it->pos = HD[k].begin;
		it->urgency = priority(it);
	}
}

/* ---- the views ---- */

/* the stable sort by org-entries-lessp for the agenda (habit-down time-up
   urgency-down category-keep) or the lists (urgency-down category-keep) */
static int agenda_sort;
static int lessp(const Item *a, const Item *b)
{
	if (agenda_sort) {
		if (!a->habit != !b->habit) return !a->habit;
		long ta = a->tod < 0 ? 9901 : a->tod, tb = b->tod < 0 ? 9901 : b->tod;
		if (ta != tb) return ta < tb;
	}
	return a->urgency > b->urgency;
}
static void sort_items(size_t from)
{
	for (size_t i = from + 1; i < ITN; i++) {   /* insertion sort: stable, and a day has few */
		Item x = IT[i];
		size_t j = i;
		while (j > from && lessp(&x, &IT[j - 1])) IT[j] = IT[j - 1], j--;
		IT[j] = x;
	}
}
/* org-link-bracket-re at p in s[0, n) without backslashes: its end and
   the part org-activate-links leaves visible [*va, *vz), else 0 */
static size_t blink(const char *s, size_t n, size_t p, size_t *va, size_t *vz)
{
	if (p + 1 >= n || s[p] != '[' || s[p + 1] != '[') return 0;
	size_t q = p + 2;
	while (q < n && s[q] != '[' && s[q] != ']' && s[q] != '\\') q++;
	if (q == p + 2 || q + 1 >= n || s[q] != ']') return 0;
	*va = p + 2, *vz = q;
	if (s[q + 1] == ']') return q + 2;
	if (s[q + 1] != '[') return 0;
	for (size_t r = q + 3; r + 1 < n; r++)
		if (s[r] == ']' && s[r + 1] == ']') { *va = q + 2, *vz = r; return r + 2; }
	return 0;
}

static void emit_items(size_t from)
{
	for (size_t i = from; i < ITN; i++) {
		out(P.s + IT[i].a, IT[i].z - IT[i].a);
		if (IT[i].habit) {   /* org-habit-insert-consistency-graphs */
			const Habit *h = &HB[IT[i].habit - 1];
			size_t ls = O.n - (IT[i].z - IT[i].a), col = 0, q = ls;
			while (q < O.n && col < 50) {   /* move-to-column: a bracket link's hidden parts take no columns */
				size_t lz, va, vz;
				if ((lz = blink(O.s, O.n, q, &va, &vz))) { col += width(O.s + va, vz - va); q = lz; continue; }
				col += (size_t)uni_width((const unsigned char *)O.s, O.n, q);
				q += uni_len((const unsigned char *)O.s, O.n, q);
			}
			size_t del = 0, r = q;
			for (; r < O.n && del < 29; r += uni_len((const unsigned char *)O.s, O.n, r)) del++;
			U.n = 0;
			str_add(&U, O.s + r, O.n - r);   /* what follows the 29 characters stays */
			O.n = q;
			for (; col < 50; col++) out(" ", 1);
			for (long d = TODAY - 21; d < TODAY + 7; d++) {
				int dn = 0;
				for (int k = 0; k < h->ndone; k++) dn |= h->done[k] == d;
				out(dn ? "*" : d == TODAY ? "!" : " ", 1);
			}
			out(" ", 1);
			out(U.s, U.n);
		}
		endl(IT[i].file, IT[i].file < 0 ? 0 : IT[i].pos);
	}
	ITN = from;
}

/* org-days-to-iso-week */
static int iso_week(long d)
{
	long dow = ((d + 3) % 7 + 7) % 7;   /* Monday 0 */
	long th = d - dow + 3;              /* that week's Thursday */
	int y, m, dd;
	date_civil(th, &y, &m, &dd);
	return (int)((th - date_days(y, 1, 1)) / 7 + 1);
}

static const char *const DAYS[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const MONTHS[] = { "January", "February", "March", "April", "May", "June", "July", "August",
	"September", "October", "November", "December" };

/* org-agenda-list for span days from start */
static void agenda(const OrgFile *f, int nf, long start, int span, long now)
{
	char b[96];
	long d2 = start + span - 1;
	int w1 = iso_week(start), w2 = iso_week(d2);
	if (w1 == w2) snprintf(b, sizeof b, "%s-agenda (W%02d):", span == 7 ? "Week" : "Day", w1);
	else snprintf(b, sizeof b, "%s-agenda (W%02d-W%02d):", span == 7 ? "Week" : "Day", w1, w2);
	outz(b);
	endl(-1, 0);
	for (long cur = start; cur <= d2 && !ERR && !OOM; cur++) {
		size_t from = ITN;
		for (int i = 0; i < nf && !ERR; i++) {
			if (load(&f[i], i)) { OOM = 1; return; }
			get_deadlines(cur, TODAY);
			get_progress(cur);
			get_scheduled(cur, TODAY);
			get_blocks(cur);
			get_timestamps(cur, TODAY);
		}
		int y, m, d;
		date_civil(cur, &y, &m, &d);
		long dow = ((cur + 4) % 7 + 7) % 7;
		snprintf(b, sizeof b, "%-10s %2d %s %4d", DAYS[dow], d, MONTHS[m - 1], y);
		outz(b);
		if (dow == 1) { snprintf(b, sizeof b, " W%02d", iso_week(cur)); outz(b); }
		endl(-1, 0);
		/* org-agenda-add-time-grid-maybe: today, with a timed entry */
		int timed = 0;
		for (size_t i = from; i < ITN; i++) timed |= IT[i].tod >= 0;
		if ((cur == TODAY || span == 1) && timed) {
			size_t n0 = ITN;
			char t[16];
			F = NULL;
			snprintf(t, sizeof t, "%02ld:%02ld ", now % 1440 / 60, now % 1440 % 60);
			if (cur == TODAY) item(NULL, "← now ───────────────────────────────────────────────", strlen("← now ───────────────────────────────────────────────"), "", 0, -1, t, strlen(t), 0, 0, 0, 0, 0);
			for (int g = 2000; g >= 800; g -= 200) {
				snprintf(t, sizeof t, "%02d:%02d", g / 100, g % 100);
				item(NULL, "┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄", strlen("┄┄┄┄┄┄┄┄┄┄┄┄┄┄┄"), "", 0, -1, t, strlen(t), 0, 0, 0, 0, 0);
			}
			for (size_t i = n0; i < ITN; i++) IT[i].file = -1, IT[i].urgency = 0;
			/* the grid goes first, then the entries */
			size_t ng = ITN - n0, ne = n0 - from;
			Item *tmp = malloc((ng + ne) * sizeof *tmp);
			if (!tmp) { OOM = 1; return; }
			memcpy(tmp, IT + n0, ng * sizeof *tmp);
			memcpy(tmp + ng, IT + from, ne * sizeof *tmp);
			memcpy(IT + from, tmp, (ng + ne) * sizeof *tmp);
			free(tmp);
		}
		sort_items(from);
		emit_items(from);
	}
}

/* org-agenda-align-tags with org-agenda-tags-column 0: one space before
   the tags of each line */
static void align_tags(void)
{
	Str o = { 0 };
	for (size_t l = 0; l < O.n; ) {
		const char *e = memchr(O.s + l, '\n', O.n - l);
		size_t z = e ? (size_t)(e - O.s) : O.n, g, x = tag_group(O.s + l, z - l, &g);
		if (x == ORG_NONE) str_add(&o, O.s + l, z - l);
		else { str_add(&o, O.s + l, x); str_add(&o, " ", 1); str_add(&o, O.s + l + g, z - l - g); }
		if (e) str_add(&o, "\n", 1);
		l = e ? z + 1 : O.n;
	}
	str_free(&O);
	O = o;
}

const char *org_agenda(const OrgFile *f, int nf, int key, const char *match, long day, long now, size_t *len, const OrgAt **at, size_t *lines)
{
	O.n = 0, ATN = 0, ITN = 0, P.n = 0, HBN = 0, OOM = 0, ERR = 0;
	str_add(&O, "", 0);
	TODAY = date_fdiv(now, 1440), NOW = now;
	if (key == 'a' || key == 'd') {
		prefix = 'a', agenda_sort = 1;
		int span = key == 'a' ? 7 : 1;
		long start = span == 7 ? day - (((day + 3) % 7 + 7) % 7) : day;
		agenda(f, nf, start, span, now);
	} else {   /* org-todo-list, org-tags-view */
		prefix = 't', agenda_sort = 0;
		if (key == 't') {
			outz("Global list of TODO items of type: ALL"), endl(-1, 0);
			outz("Press ‘N r’ (e.g. ‘0 r’) to search again: (0)[ALL] (1)CANCELLED (2)DONE (3)WAIT"), endl(-1, 0);
			outz("                      (4)NEXT (5)TODO"), endl(-1, 0);
		} else {
			MONLY = key == 'M';
			if (!split_match(match)) return NULL;
			outz("Headlines with TAGS match: "), outz(match), endl(-1, 0);
			outz("Press ‘C-u r’ to search again"), endl(-1, 0);
		}
		for (int i = 0; i < nf && !OOM; i++) {
			if (load(&f[i], i)) { OOM = 1; break; }
			if (key == 't') get_todos(); else get_tagged(match);
		}
		sort_items(0);
		emit_items(0);
	}
	align_tags();
	if (OOM || ERR) return NULL;
	*len = O.n, *at = AT, *lines = ATN;
	return O.s;
}
