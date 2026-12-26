/* syntax_go_test's walk (syntax.c): the Go test, benchmark, fuzz test or
   example around a byte, from the buffer's own tree. */
#include <stdlib.h>
#include <string.h>
#include <tree_sitter/api.h>
#include "go.h"

/* go test's pattern for a test named by the Go string at s ("..." or
   `...`), before the levels already in re: ^name$, as go test matches a
   subtest's name, its regular expression's characters quoted.  From an
   escape (or a quote cmd.exe would take) on, anything: go test names such
   a test otherwise.  -1 when no string starts there. */
static int go_level(Str *re, const char *s)
{
	char q = *s, *rest = re->s;
	if (q != '"' && q != '`') return -1;
	*re = (Str){ 0 };
	str_addz(re, "/^");
	for (s++; *s && *s != q && *s != '"' && (*s != '\\' || q == '`'); s++) {
		if (strchr("\\.+*?()|[]{}^$", *s)) str_addz(re, "\\");
		str_add(re, s, 1);
	}
	str_addz(re, *s == q ? "$" : ".*");
	if (rest) str_addz(re, rest);
	free(rest);
	return 0;
}

/* n's named child i, and its child of that field; null of a null n, as a
   file with errors has nodes missing */
static TSNode go_nth(TSNode n, uint32_t i) { return ts_node_is_null(n) ? n : ts_node_named_child(n, i); }
static TSNode go_kid(TSNode n, const char *field) { return ts_node_is_null(n) ? n : ts_node_child_by_field_name(n, field, (uint32_t)strlen(field)); }
static int go_is(TSNode n, const char *type) { return !ts_node_is_null(n) && !strcmp(ts_node_type(n), type); }

/* a and b are the same text of s, b a name */
static int go_same(const char *s, TSNode a, TSNode b)
{
	if (ts_node_is_null(a) || ts_node_is_null(b)) return 0;
	uint32_t i = ts_node_start_byte(a), j = ts_node_start_byte(b), n = ts_node_end_byte(b) - j;
	return ts_node_end_byte(a) - i == n && !memcmp(s + i, s + j, n);
}

/* the name argument when n is a call t.Run(name, func), else a null node
   (an exec.Cmd's Run() takes none) */
static TSNode go_run(const char *s, TSNode n)
{
	if (go_is(n, "call_expression")) {
		TSNode f = go_kid(go_kid(n, "function"), "field"), a = go_kid(n, "arguments");
		if (!ts_node_is_null(f) && ts_node_end_byte(f) - ts_node_start_byte(f) == 3 && !strncmp(s + ts_node_start_byte(f), "Run", 3)
		    && !ts_node_is_null(go_nth(a, 1))) return go_nth(a, 0);
	}
	return (TSNode){ 0 };
}

/* The table row el of the composite literal lit: the node that names its
   subtest, when a loop over lit (in its range clause, or by the variable it
   is assigned to, further down the same block) runs t.Run by the row's
   field, the row itself or a map's key.  Null when anything else names the
   subtests, so that none is run for another. */
static TSNode go_row(const char *s, TSNode lit, TSNode el)
{
	TSNode none = { 0 }, at = ts_node_parent(lit), loop = none, a = none, v, n;
	if (go_is(at, "range_clause")) loop = ts_node_parent(at);
	else if (go_is(at, "expression_list")) {
		at = ts_node_parent(at);
		n = go_is(at, "var_spec") ? go_kid(at, "name") : go_nth(go_kid(at, "left"), 0);
		while (!ts_node_is_null(at) && !go_is(ts_node_parent(at), "statement_list")) at = ts_node_parent(at);
		while (!ts_node_is_null(at) && ts_node_is_null(loop)) {
			at = ts_node_next_named_sibling(at);
			v = go_is(at, "for_statement") ? go_nth(at, 0) : none;
			if (go_is(v, "range_clause") && go_same(s, go_kid(v, "right"), n)) loop = at;
		}
	}
	if (ts_node_is_null(loop)) return none;
	TSNode vars = go_kid(go_nth(loop, 0), "left"), b = go_nth(go_kid(loop, "body"), 0), type = go_kid(lit, "type");
	for (uint32_t i = 0; !ts_node_is_null(b) && i < ts_node_named_child_count(b) && ts_node_is_null(a); i++)
		a = go_run(s, go_nth(go_nth(b, i), 0));
	int map = go_is(type, "map_type");
	if (map && go_same(s, a, go_nth(vars, 0))) return go_nth(go_kid(el, "key"), 0);
	v = go_nth(vars, 1);
	n = go_nth(go_is(el, "keyed_element") ? go_kid(el, "value") : el, 0);
	if (go_same(s, a, v)) return n;
	if (!go_is(a, "selector_expression") || !go_same(s, go_kid(a, "operand"), v)) return none;
	a = go_kid(a, "field");
	if (go_is(n, "composite_literal")) n = go_kid(n, "body");
	/* the field by its name, or by its place in the table's own struct */
	TSNode k = go_kid(type, map ? "value" : "element"), fields = go_is(k, "struct_type") ? go_nth(k, 0) : none;
	uint32_t at_field = 0, found = UINT32_MAX;
	for (uint32_t i = 0; !ts_node_is_null(fields) && i < ts_node_named_child_count(fields); i++) {
		TSNode f = go_nth(fields, i);
		for (uint32_t j = 0; j < ts_node_child_count(f); j++) {
			const char *name = ts_node_field_name_for_child(f, j);
			if (!name || strcmp(name, "name")) continue;
			if (go_same(s, ts_node_child(f, j), a)) found = at_field;
			at_field++;
		}
	}
	for (uint32_t i = 0, w = 0; !ts_node_is_null(n) && i < ts_node_named_child_count(n); i++) {
		TSNode f = go_nth(n, i);
		if (go_is(f, "keyed_element") ? go_same(s, go_kid(f, "key"), a) : go_is(f, "literal_element") && w++ == found)
			return go_nth(go_is(f, "keyed_element") ? go_kid(f, "value") : f, 0);
	}
	return none;
}

/* The pattern go test runs the test at byte at by into re: its function,
   and inside it the t.Run("name", ...) blocks around at, or the row of the
   table that a loop runs through (go_row()), as GoLand runs them.  A block
   whose name is computed runs whole.  -1 when at is in none; s is the text
   of the tree with this root. */
int go_test(TSNode root, const char *s, size_t at, Str *re)
{
	int loose = 0;   /* the levels in re are of a function in a literal, its caller not known yet */
	TSNode x = ts_node_descendant_for_byte_range(root, (uint32_t)at, (uint32_t)at), from = x;
	for (; !ts_node_is_null(x); from = x, x = ts_node_parent(x)) {
		TSNode name = go_run(s, x), up = ts_node_parent(x);
		int row = go_is(x, "literal_value") && go_is(up, "composite_literal") && (go_is(from, "literal_element") || go_is(from, "keyed_element"));
		if (row) name = go_row(s, up, from);
		if (!ts_node_is_null(name)) {
			if (loose && !row) str_free(re);
			loose = 0;
			if (go_level(re, s + ts_node_start_byte(name))) str_free(re);
		} else loose |= row;
		name = go_kid(x, "name");
		if (!go_is(x, "function_declaration") || ts_node_is_null(name)) continue;
		const char *f = s + ts_node_start_byte(name);
		if (strncmp(f, "Benchmark", 9) && strncmp(f, "Test", 4) && strncmp(f, "Fuzz", 4) && strncmp(f, "Example", 7)) break;
		Str a = { 0 };
		str_addf(&a, "^%.*s$%s", (int)(ts_node_end_byte(name) - ts_node_start_byte(name)), f, re->s && !loose ? re->s : "");
		str_free(re);
		*re = a;
		return a.s ? 0 : -1;
	}
	return -1;
}
