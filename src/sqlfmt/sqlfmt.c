/* SQL formatting and checking (include/sqlfmt.h): Davy's Bombus
   (github.com/DavySc/Bombus; Davy, 2026-12-04: "a new SQL formatter and
   linter that I want wired up with homeros"), built in: bombus.nix pins
   its commit and build.mk builds it.  This file only moves bytes between
   a Text and Bombus's bytes-in, bytes-out calls, and turns its findings
   into diagnostics as Bombus's own VS Code extension shows them
   (editors/vscode/extension.js). */
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "bombus.h"
#include "../tools/config.h"
#include "file.h"
#include "sql.h"
#include "sqlfmt.h"
#include "str.h"

static char *src, *out;          /* the last call's text; bm_format's result for it */
static size_t cap;
static size_t (*units)[2];       /* bm_statements's for it */

static CfgOptions co;            /* the last call's options */
static BmOptions opt;
static char said[512];           /* the bombus.toml's mistake, "" none */

/* Bombus's options for the file at path holding t, valid until the next
   call; NULL when its bombus.toml has a mistake (in said), with opt then
   the Bombus style in the connection's dialect.  The style is the
   bombus.toml nearest to path's folder, read by Bombus's own reader
   (tools/config.c, as its command and VS Code extension); a text without
   a path has none, nor the current directory's (so a test does not
   depend on what lies above it).  A connection's dialect (sql.h; the call
   is one way: sql never calls the formatter) wins over the file's, as a
   dialect picked for one file in the extension.  Read on every call: a
   saved bombus.toml holds at once (15 to 50 us, measured: no cache). */
static const BmOptions *opts(const char *path, const Text *t)
{
	static const BmOptions base = BM_OPTIONS_INIT;
	int d = sql_dialect(t), bad = 0;
	*said = 0;
	for (int none = !path;; none = bad = 1) {   /* after a mistake: again without the file */
		Cfg *c = cfg_new();
		cfg_errors(c, said, sizeof said);   /* the run without the file has no mistake to tell */
		if (none) cfg_use_file(c, NULL);
		int r = (d && cfg_flag(c, "--dialect", "dialect", d == 'p' ? "pg" : d == 'd' ? "db2" : "tsql")) || cfg_resolve(c, path, &base, &co);
		cfg_free(c);
		opt = cfg_options(&co);
		if (!r || none) return bad ? NULL : &opt;
	}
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

/* Bombus has no Oracle and no ClickHouse dialect yet: that text is left as
   it is.  ClickHouse's is any .sql in its source (its tests, 1,244 of 1,498
   of which :w would change, measured). */
static int foreign(const char *path, const Text *t)
{
	static const char *const mark[] = { "tests/clickhouse-test", NULL };
	char full[PATH_MAX], root[PATH_MAX];
	int d = sql_dialect(t);
	return d == 'o' || d == 'c' || (path && !file_full(path, full) && !file_root(full, mark, root));
}

int sqlfmt(const char *path, const Text *t, size_t *a, size_t *z, const char **res, size_t *n)
{
	if (foreign(path, t)) return *a = *z = *n = 0, *res = "", 0;
	size_t len, on, nf, oa, oz, at = SIZE_MAX;
	BmFinding *f;
	const char *s = load(t, &len);
	const BmOptions *o = opts(path, t);
	bm_free_text(NULL, out), out = NULL;
	if (!o) return *a = *z = 0, *res = "", *n = 0, 0;   /* the mistake is a finding (sqlfmt_check) */
	if (!s || bm_format(s, len, o, &out, &on, &f, &nf)) return -1;
	/* a statement kept as written has a parse, format or depth finding at
	   its start (a statement that does not parse may have two there) */
	int kept = 0;
	for (size_t i = 0; i < nf; i++)
		if ((f[i].rule == BM_PARSE || f[i].rule == BM_FORMAT || f[i].rule == BM_DEPTH) && f[i].at != at) kept++, at = f[i].at;
	bm_free_findings(NULL, f);
	if (bm_edit(s, len, out, on, o, a, z, &oa, &oz)) return -1;
	*res = out + oa, *n = oz - oa;
	return kept;
}

size_t sqlfmt_units(const char *path, const Text *t, size_t (**u)[2])
{
	size_t len, n;
	const char *s = load(t, &len);
	const BmOptions *o = opts(path, t);
	bm_free_spans(NULL, units), units = NULL;
	*u = NULL;
	/* the statements need only the dialect: a bombus.toml's mistake keeps
	   them (SPC l, completion) */
	if (!s || bm_statements(s, len, o ? o : &opt, &units, &n)) return 0;
	*u = units;
	return n;
}

/* is byte c part of a word: the finding's range is the word it starts
   (VS Code's getWordRangeAtPosition, as the extension), else one
   character */
static int word(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '@' || c == '#' || c >= 0x80; }

int sqlfmt_check(const char *path, const Text *t, LspDiag **v)
{
	if (foreign(path, t)) return *v = NULL, 0;
	size_t len, nf;
	BmFinding *f;
	const char *s = load(t, &len);
	const BmOptions *o = opts(path, t);
	if (!o) {   /* the extension shows the mistake, and nothing is formatted until it is fixed */
		char *m = malloc(sizeof said);
		LspDiag *d = malloc(sizeof *d);
		if (!m || !d) return free(m), free(d), -1;
		memcpy(m, said, sizeof said), m[strcspn(m, "\n")] = 0;
		*d = (LspDiag){ 0, 0, 0, 1, 0, m, NULL, NULL, NULL };
		*v = d;
		return 1;
	}
	if (!s || bm_check(s, len, o, &f, &nf, NULL)) return -1;
	/* the style's severities (bombus.toml's lint.RULE, else Bombus's: what
	   does not parse an error, lint a warning, what formatting fixes and
	   newer T-SQL information) as LSP's, error 1 to information 3 */
	int sev[BM_RULE_COUNT];
	for (int r = 1; r < BM_RULE_COUNT; r++) sev[r] = BMS_ERROR + 1 - bm_rule_severity(o, r);
	LspDiag *d = nf ? malloc(nf * sizeof *d) : NULL;
	int n = 0;
	for (size_t i = 0; d && i < nf; i++) {
		size_t a = f[i].at, z = a;
		while (z < len && word((unsigned char)s[z])) z++;
		if (z == a && z < len) z++;   /* not a word byte: so not UTF-8's lead or continuation */
		int r = f[i].rule;
		Str m = { 0 };
		/* the command's line (tools/bombus.c) after its position */
		str_addf(&m, "%s: ", bm_rule_name(r));
		if (r == BM_INDENT && f[i].want >= 0) str_addf(&m, "indented %d, should be %d: %s", f[i].have, f[i].want, f[i].msg);
		else if (r == BM_LONG && f[i].have >= 0) str_addf(&m, "%s (%d)", f[i].msg, f[i].have);
		else str_addz(&m, f[i].msg);
		if (f[i].fix) str_addf(&m, "; fix: %s", f[i].fix);
		if (!m.s) break;
		d[n] = (LspDiag){ a, z, z, sev[r], n, m.s, NULL, NULL, NULL }, n++;
	}
	bm_free_findings(NULL, f);
	if (!d && nf) return -1;
	*v = d;
	return n;
}
