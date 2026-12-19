/* requirements (design/FEATURES.md): F4.15 */
/* DWARF (src/debug/engine/dwarf.c) and its conversion to RDI (dwconv.c), against LLVM's tools on programs built here:
   C by gcc and clang, DWARF 4 and 5, -O0 and -O2, and Zig by its own backend and by LLVM (when zig is on PATH).
   The reader: every row of every line table is llvm-dwarfdump's. The conversion, at the start of every run of
   statement rows (a breakpoint's address): the procedure is llvm-symbolizer's outermost function, the file and line
   its innermost location, and the line's addresses hold it. Where a row that is not a statement follows the last
   statement at its address, llvm-symbolizer takes that row's line and the conversion does not (it keeps the
   statement's, so that a step stops only at statements): those lines are counted, not compared. */
#include "check.h"
#include "../src/debug/engine/conv.h"
#include "../src/debug/engine/dwarf.h"
#include "../src/debug/engine/load.h"
#include "../src/debug/engine/rdi.h"
#include <string.h>
#include <unistd.h>

static const char program[] =
	"#include <stdio.h>\n"
	"#include <stdlib.h>\n"
	"struct pair { int a; double b; };\n"
	"static inline int twice(int x) { return x * 2; }\n"
	"static int sum(const struct pair *p, int n) {\n"
	"  int s = 0;\n"
	"  for (int i = 0; i < n; i++) {\n"
	"    int t = twice(p[i].a);\n"
	"    if (t > 3) { int u = t - 3; s += u; }\n"
	"    else s += t;\n"
	"  }\n"
	"  return s;\n"
	"}\n"
	"int main(int argc, char **argv) {\n"
	"  if (argc > 9) { fprintf(stderr, \"%d\\n\", argc); abort(); }\n"
	"  struct pair ps[3] = {{1, 0.5}, {2, 1.5}, {argc, 2.5}};\n"
	"  printf(\"%d %s\\n\", sum(ps, 3), argv[0]);\n"
	"  return 0;\n"
	"}\n";
static const char zig_program[] =
	"const std = @import(\"std\");\n"
	"const P = struct { a: i32, b: f64 };\n"
	"fn add(p: P, k: i32) i32 {\n"
	"    const s = p.a + k;\n"
	"    return s * 2;\n"
	"}\n"
	"pub fn main() void {\n"
	"    var p = P{ .a = 1, .b = 2.5 };\n"
	"    p.a += 1;\n"
	"    std.debug.print(\"{d}\\n\", .{add(p, 3)});\n"
	"}\n";

typedef struct { uint64_t addr, line, file; int stmt, end; } Row;
static Row *rows;
static size_t nrows, caprows;
static void row(Row r)
{
	if (nrows == caprows && !(rows = realloc(rows, (caprows = caprows * 2 + 1024) * sizeof *rows))) abort();
	rows[nrows++] = r;
}

static int run(const char *cmd)
{
	int st = system(cmd);
	return st == 0;
}

static int by_first(const void *a, const void *b)
{
	const uint64_t *x = a, *y = b;
	return *x < *y ? -1 : *x > *y;
}

/* llvm-dwarfdump's rows, in its order (table by table), against ours */
static void reader(const char *exe, const Dwarf *d)
{
	char cmd[1024], line[4400];
	snprintf(cmd, sizeof cmd, "llvm-dwarfdump --debug-line '%s'", exe);
	FILE *p = popen(cmd, "r");
	CHECK(p);
	nrows = 0;
	while (fgets(line, sizeof line, p)) {
		unsigned long long a, l, c, f;
		if (sscanf(line, "0x%16llx %llu %llu %llu", &a, &l, &c, &f) == 4 && strlen(line) > 60)
			row((Row){a, l, f, strstr(line, " is_stmt") != NULL, strstr(line, " end_sequence") != NULL});
	}
	CHECK(pclose(p) == 0 && nrows > 0);
	/* our tables in the section's order, as llvm-dwarfdump prints them (a unit's need not come in its order) */
	uint64_t tables[4096][2], nt = 0;
	DwUnit u;
	for (uint64_t at = 0; dw_unit(d, &at, &u); dw_unit_free(&u)) {
		uint64_t e_at = u.entries;
		DwDie e;
		DwValue s;
		if (dw_die(&u, &e_at, &e) && (s = dw_attr(&u, &e, DW_AT_stmt_list)).cls) {
			CHECK(nt < 4096);
			tables[nt][0] = s.u, tables[nt++][1] = u.addr_size;
		}
	}
	qsort(tables, nt, sizeof *tables, by_first);
	size_t k = 0;
	for (uint64_t t = 0; t < nt; t += 1) {
		DwLines l;
		DwRow r;
		if (t && tables[t][0] == tables[t - 1][0]) continue;
		CHECK(dw_lines(&l, d, tables[t][0], (uint8_t)tables[t][1]));
		while (dw_line(&l, &r)) {
			CHECK(k < nrows);
			Row w = rows[k++];
			if (w.addr != r.addr || w.line != r.line || w.file != r.file || w.stmt != r.stmt || w.end != r.end) {
				printf("test_debug_dwarf: %s row %zu: ours %llx %llu %llu, llvm-dwarfdump's %llx %llu %llu\n", exe, k, (unsigned long long)r.addr,
				       (unsigned long long)r.line, (unsigned long long)r.file, (unsigned long long)w.addr, (unsigned long long)w.line, (unsigned long long)w.file);
				exit(1);
			}
		}
		CHECK(!l.r.bad);
	}
	CHECK(k == nrows);
}

static uint64_t *got_ranges, ngot, cap_got;
static void range_of(void *ctx, uint64_t first, uint64_t opl)
{
	(void)ctx;
	if (ngot + 2 > cap_got) CHECK(got_ranges = realloc(got_ranges, (cap_got = cap_got * 2 + 64) * sizeof *got_ranges));
	got_ranges[ngot++] = first, got_ranges[ngot++] = opl;
}

/* Every entry's DW_AT_ranges, as llvm-dwarfdump resolves them, against ours (DWARF 4's .debug_ranges, 5's lists) */
static void ranges(const char *exe, const Dwarf *d)
{
	char cmd[1024], line[4400];
	uint64_t want = 0;
	snprintf(cmd, sizeof cmd, "llvm-dwarfdump --debug-info '%s'", exe);
	FILE *p = popen(cmd, "r");
	CHECK(p);
	ngot = 0;
	DwUnit u;
	DwDie e;
	for (uint64_t at = 0; dw_unit(d, &at, &u); dw_unit_free(&u))
		for (uint64_t e_at = u.entries; dw_die(&u, &e_at, &e); ) if (e.tag && dw_attr(&u, &e, DW_AT_ranges).cls) dw_ranges(&u, &e, range_of, NULL);
	for (bool in = false; fgets(line, sizeof line, p); ) {
		unsigned long long a, b;
		in = in || strstr(line, "DW_AT_ranges");
		char *pair = strchr(line, '[');
		if (in && pair && sscanf(pair, "[0x%llx, 0x%llx)", &a, &b) == 2 && a < b) {
			if (want + 2 > ngot || got_ranges[want] != a || got_ranges[want + 1] != b) {
				printf("test_debug_dwarf: %s range %llu: llvm-dwarfdump's [%llx, %llx), ours [%llx, %llx)\n", exe, (unsigned long long)want / 2, a, b,
				       want + 2 > ngot ? 0ull : (unsigned long long)got_ranges[want], want + 2 > ngot ? 0ull : (unsigned long long)got_ranges[want + 1]);
				exit(1);
			}
			want += 2;
		}
		in = in && !strstr(line, "))");
	}
	CHECK(pclose(p) == 0 && want == ngot);
	printf("test_debug_dwarf: %s: %llu ranges agree\n", exe, (unsigned long long)want / 2);
}

static int by_addr(const void *a, const void *b)
{
	const Row *x = a, *y = b;
	return x->addr < y->addr ? -1 : x->addr > y->addr;
}

/* the conversion, at each address where a run of statement rows starts */
static void conversion(const char *exe, const Dwarf *d, uint8_t *rdi, uint64_t n, const char *dir)
{
	Rdi r;
	CHECK(rdi_open(&r, rdi, n));
	/* rows in the order they were read: a statement row that starts a run (its line differs from the row before it in
	   its sequence), and whether a later row at its address is not a statement */
	Row *starts = malloc((nrows + 1) * sizeof *starts);
	size_t ns = 0;
	CHECK(starts);
	for (size_t i = 0, run = 1; i < nrows; i += 1) {
		if (rows[i].end) { run = 1; continue; }
		if (!rows[i].stmt || rows[i].addr <= d->base) continue;
		bool fresh = run || rows[i].line != starts[ns - 1].line || rows[i].file != starts[ns - 1].file;
		run = 0;
		if (!fresh) continue;
		starts[ns] = rows[i];
		starts[ns].end = 0;
		for (size_t j = i + 1; j < nrows && rows[j].addr == rows[i].addr; j += 1) starts[ns].end |= !rows[j].stmt || rows[j].end;
		ns += 1;
	}
	qsort(starts, ns, sizeof *starts, by_addr);
	char path[256], cmd[1024], line[4400];
	snprintf(path, sizeof path, "%s/addrs", dir);
	FILE *a = fopen(path, "w");
	CHECK(a);
	for (size_t i = 0; i < ns; i += 1) fprintf(a, "0x%llx\n", (unsigned long long)starts[i].addr);
	fclose(a);
	snprintf(cmd, sizeof cmd, "llvm-symbolizer --functions=short -e '%s' < '%s' 2>/dev/null", exe, path);
	FILE *p = popen(cmd, "r");
	CHECK(p);
	size_t checked = 0, skipped = 0;
	for (size_t i = 0; i < ns; i += 1) {
		char fn[4400] = "", outer[4400] = "", loc[4400] = "", got[4400];
		int frames = 0;
		while (fgets(line, sizeof line, p) && line[0] != '\n') {
			line[strcspn(line, "\n")] = 0;
			if (frames++ % 2 == 0) strcpy(outer, line);
			else if (frames == 2) strcpy(loc, line);
		}
		strcpy(fn, outer);
		uint64_t voff = starts[i].addr - d->base;
		const RdiScope *s = rdi_at(&r, RDI_SCOPES, RdiScope, rdi_vmap(&r, RDI_SCOPE_VMAP, voff));
		RdiSpan name = rdi_str(&r, rdi_at(&r, RDI_PROCEDURES, RdiSymbol, s->proc)->name);
		if (frames > 2 && !s->parent) {   /* in an inlined call: a scope of its own */
			printf("test_debug_dwarf: %s at %llx: inlined, but in the procedure's own scope\n", exe, (unsigned long long)starts[i].addr);
			exit(1);
		}
		if (strlen(fn) != name.n || memcmp(fn, name.p, name.n)) {
			printf("test_debug_dwarf: %s at %llx: procedure %.*s, llvm-symbolizer's %s\n", exe, (unsigned long long)starts[i].addr, (int)name.n, (const char *)name.p, fn);
			exit(1);
		}
		RdiRow at = rdi_row(&r, voff);
		char *colon = strrchr(loc, ':');
		if (colon) *colon = 0, colon = strrchr(loc, ':');
		CHECK(colon);
		unsigned long long want = strtoull(colon + 1, NULL, 10);
		*colon = 0;
		if (starts[i].end) { skipped += 1; continue; }
		uint64_t len = rdi_path(&r, rdi_at(&r, RDI_SOURCE_FILES, RdiSourceFile, at.line.file)->path_node, got, sizeof got - 1);
		got[len < sizeof got ? len : 0] = 0;
		char *real = realpath(loc, NULL);   /* llvm-symbolizer keeps "..": the path tree takes it out */
		bool same = want == 0 ? at.line.line == 0 : at.line.line == want && !strcmp(got, real ? real : loc);
		free(real);
		if (!same) {
			printf("test_debug_dwarf: %s at %llx: %s:%u, llvm-symbolizer's %s:%llu\n", exe, (unsigned long long)starts[i].addr, got, at.line.line, loc, want);
			exit(1);
		}
		/* a breakpoint on that line lands here among its places */
		RdiSpan places = rdi_voffs_from_line(&r, at.line.file, at.line.line);
		bool found = false;
		for (uint64_t k = 0; k < places.n; k += 1) found |= ((const uint64_t *)places.p)[k] == voff;
		if (want && !found) {
			printf("test_debug_dwarf: %s: %s:%llu has no place at %llx\n", exe, loc, want, (unsigned long long)starts[i].addr);
			exit(1);
		}
		/* and each of its places starts a run of statements: a step stops only there */
		for (uint64_t k = 0; k < places.n; k += 1) {
			Row key = {.addr = ((const uint64_t *)places.p)[k] + d->base};
			if (!bsearch(&key, starts, ns, sizeof *starts, by_addr)) {
				printf("test_debug_dwarf: %s: %s:%llu has a place at %llx that starts no statement\n", exe, loc, want, (unsigned long long)key.addr);
				exit(1);
			}
		}
		checked += 1;
	}
	CHECK(pclose(p) == 0 && checked > 0);
	printf("test_debug_dwarf: %s: %zu line rows agree; %zu places agree, %zu where a row that is no statement comes last\n", exe, nrows, checked, skipped);
	free(starts);
}

static void one(const char *exe, const char *dir)
{
	uint64_t size, n;
	void *f = load(exe, &size);
	Dwarf d;
	CHECK(f && dwarf_open(&d, f, size));
	reader(exe, &d);
	ranges(exe, &d);
	uint8_t *rdi = rdi_from_dwarf(f, size, &n);
	CHECK(rdi);
	conversion(exe, &d, rdi, n, dir);
	free(rdi), free(f);
}

int main(void)
{
	alarm(900);
	char dir[] = "/tmp/test_debug_dwarfXXXXXX", src[256], exe[256], cmd[1024];
	CHECK(mkdtemp(dir));
	snprintf(src, sizeof src, "%s/p.c", dir);
	FILE *f = fopen(src, "w");
	CHECK(f && fputs(program, f) >= 0 && fclose(f) == 0);
	static const char *const builds[] = {"gcc -O0 -gdwarf-4", "gcc -O0 -gdwarf-5", "gcc -O2 -gdwarf-4", "gcc -O2 -gdwarf-5", "gcc -O2 -gdwarf-4 -fno-reorder-functions",
	                                            "gcc -O2 -gdwarf-5 -fno-reorder-functions", "clang -O0 -gdwarf-4", "clang -O2 -gdwarf-4", "clang -O2 -gdwarf-5"};
	for (unsigned i = 0; i < sizeof builds / sizeof *builds; i += 1) {
		snprintf(exe, sizeof exe, "%s/p%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -g -o '%s' '%s'", builds[i], exe, src);
		CHECK(run(cmd));
		one(exe, dir);
	}
	/* Zig: its own backend, and LLVM's */
	snprintf(src, sizeof src, "%s/m.zig", dir);
	f = fopen(src, "w");
	CHECK(f && fputs(zig_program, f) >= 0 && fclose(f) == 0);
	if (run("command -v zig > /dev/null"))
		for (unsigned i = 0; i < 2; i += 1) {
			snprintf(exe, sizeof exe, "%s/z%u", dir, i);
			snprintf(cmd, sizeof cmd, "cd '%s' && zig build-exe m.zig %s -femit-bin='%s'", dir, i ? "-fllvm" : "", exe);
			CHECK(run(cmd));
			one(exe, dir);
		}
	else printf("test_debug_dwarf: no zig on PATH, Zig not checked\n");
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(run(cmd));
	free(rows);
	return 0;
}
