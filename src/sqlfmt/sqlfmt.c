/* SQL formatting and checking (include/sqlfmt.h): Davy's Bombus
   (github.com/DavySc/Bombus; Davy, 2026-12-04: "a new SQL formatter and
   linter that I want wired up with homeros"), built in: bombus.nix pins
   its commit and build.mk builds it.  This file only moves bytes between
   a Text and Bombus's bytes-in, bytes-out calls, and turns its findings
   into diagnostics as Bombus's own VS Code extension shows them
   (editors/vscode/extension.js). */
#include <stdint.h>
#include <stdlib.h>
#include "bombus.h"
#include "sql.h"
#include "sqlfmt.h"
#include "str.h"

static char *src, *out;          /* the last call's text; bm_format's result for it */
static size_t cap;
static size_t (*units)[2];       /* bm_statements's for it */

/* Bombus's options for t, valid until the next call: its buffer's
   dialect (sql.h; the call is one way: sql never calls the formatter) */
static const BmOptions *opts(const Text *t)
{
	static BmOptions o = BM_OPTIONS_INIT;
	int d = sql_dialect(t);
	o.dialect = d == 'p' ? BM_PG : d == 'd' ? BM_DB2 : BM_TSQL;
	return &o;
}

/* t's bytes, in src; NULL out of memory */
static const char *load(const Text *t, size_t *n)
{
	*n = text_len(t);
	if (*n >= cap) {
		char *p = realloc(src, *n + 1);
		if (!p) return NULL;
		src = p, cap = *n + 1;
	}
	text_read(t, 0, src, *n);
	return src;
}

/* Bombus has no Oracle dialect yet: that text is left as it is */
static int foreign(const Text *t) { return sql_dialect(t) == 'o'; }

int sqlfmt(const Text *t, size_t *a, size_t *z, const char **res, size_t *n)
{
	if (foreign(t)) return *a = *z = *n = 0, *res = "", 0;
	size_t len, on, nf, oa, oz, at = SIZE_MAX;
	BmFinding *f;
	const char *s = load(t, &len);
	bm_free_text(NULL, out), out = NULL;
	if (!s || bm_format(s, len, opts(t), &out, &on, &f, &nf)) return -1;
	/* a statement kept as written has a parse, format or depth finding at
	   its start (a statement that does not parse may have two there) */
	int kept = 0;
	for (size_t i = 0; i < nf; i++)
		if ((f[i].rule == BM_PARSE || f[i].rule == BM_FORMAT || f[i].rule == BM_DEPTH) && f[i].at != at) kept++, at = f[i].at;
	bm_free_findings(NULL, f);
	if (bm_edit(s, len, out, on, opts(t), a, z, &oa, &oz)) return -1;
	*res = out + oa, *n = oz - oa;
	return kept;
}

size_t sqlfmt_units(const Text *t, size_t (**u)[2])
{
	size_t len, n;
	const char *s = load(t, &len);
	bm_free_spans(NULL, units), units = NULL;
	*u = NULL;
	if (!s || bm_statements(s, len, opts(t), &units, &n)) return 0;
	*u = units;
	return n;
}

/* is byte c part of a word: the finding's range is the word it starts
   (VS Code's getWordRangeAtPosition, as the extension), else one
   character */
static int word(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '@' || c == '#' || c >= 0x80; }

int sqlfmt_check(const Text *t, LspDiag **v)
{
	if (foreign(t)) return *v = NULL, 0;
	size_t len, nf;
	BmFinding *f;
	const char *s = load(t, &len);
	if (!s || bm_check(s, len, opts(t), &f, &nf, NULL)) return -1;
	LspDiag *d = nf ? malloc(nf * sizeof *d) : NULL;
	int n = 0;
	for (size_t i = 0; d && i < nf; i++) {
		size_t a = f[i].at, z = a;
		while (z < len && word((unsigned char)s[z])) z++;
		if (z == a && z < len) z++;   /* not a word byte: so not UTF-8's lead or continuation */
		/* the extension's severities: what does not parse an error, lint
		   (what only the author can change) a warning, the rest (what
		   formatting fixes; newer T-SQL) information */
		int r = f[i].rule, sev = r <= BM_DEPTH ? 1 : bm_rule_is_lint(r) && r != BM_VERSION ? 2 : 3;
		Str m = { 0 };
		/* the command's line (tools/bombus.c) after its position */
		str_addf(&m, "%s: ", bm_rule_name(r));
		if (r == BM_INDENT && f[i].want >= 0) str_addf(&m, "indented %d, should be %d: %s", f[i].have, f[i].want, f[i].msg);
		else if (r == BM_LONG && f[i].have >= 0) str_addf(&m, "%s (%d)", f[i].msg, f[i].have);
		else str_addz(&m, f[i].msg);
		if (f[i].fix) str_addf(&m, "; fix: %s", f[i].fix);
		if (!m.s) break;
		d[n] = (LspDiag){ a, z, z, sev, n, m.s, NULL, NULL, NULL }, n++;
	}
	bm_free_findings(NULL, f);
	if (!d && nf) return -1;
	*v = d;
	return n;
}
