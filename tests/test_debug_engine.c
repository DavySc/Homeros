/* requirements (design/FEATURES.md): F4.15 */
/* The engine on Linux (src/debug/engine/engine.c over target.c): a program's DWARF becomes its module's debug info,
   so a breakpoint set by line stops there each time the line runs, a line step goes to the next line, and the
   program runs on to its end. Programs built here: C by gcc (position-independent and not) and clang, and Zig by its
   own backend and by LLVM. */
#include "check.h"
#include "../src/debug/engine/engine.h"
#include <string.h>
#include <unistd.h>

/* add's first line is 3, the line after it 4; the loop calls it 3 times; the program ends with 0, and with 1 when
   the debugger wrote into main's frame (a trap put on the stack) */
static const char c_program[] =
	"#include <stdio.h>\n"
	"static int add(int a, int b) {\n"
	"  int s = a + b;\n"
	"  return s * 2;\n"
	"}\n"
	"int main(void) {\n"
	"  unsigned long kept = *(unsigned long *)__builtin_frame_address(0);\n"
	"  int r = 0;\n"
	"  for (int i = 0; i < 3; i++) r += add(i, 1);\n"
	"  printf(\"%d\\n\", r);\n"
	"  return r == 12 && kept == *(unsigned long *)__builtin_frame_address(0) ? 0 : 1;\n"
	"}\n";
static const char zig_program[] =
	"const std = @import(\"std\");\n"
	"fn add(a: i32, b: i32) i32 {\n"
	"    const s = a + b;\n"
	"    return s * 2;\n"
	"}\n"
	"pub fn main() u8 {\n"
	"    var r: i32 = 0;\n"
	"    var i: i32 = 0;\n"
	"    while (i < 3) : (i += 1) r += add(i, 1);\n"
	"    return if (r == 12) 0 else 1;\n"
	"}\n";

static void one(const char *exe)
{
	Engine e;
	uint32_t thread;
	CHECK(engine_open(&e, exe, 0, &thread) && e.module_count == 1);
	/* at its first instruction a program has no frame above: Step Out stays (and does not run) */
	TargetRegs start;
	CHECK(target_regs(e.target, thread, &start));
	TargetEvent stay = engine_run(&e, ENGINE_STEP_OUT, thread, NULL, 0);
	CHECK(stay.kind == TARGET_STEP && stay.addr == start.rip);
	const EngineModule *m = &e.modules[0];
	/* the program's add (Zig's library has functions of that name too): the one whose first line is in the program's file */
	uint32_t file = 0;
	RdiSpan adds = rdi_matches(&m->rdi, RDI_NAMES_PROCEDURES, "add", 3);
	CHECK(m->rdi_bytes);
	for (uint64_t k = 0; k < adds.n && !file; k += 1) {
		const RdiSymbol *y = rdi_at(&m->rdi, RDI_PROCEDURES, RdiSymbol, ((const uint32_t *)adds.p)[k]);
		uint64_t voff = *rdi_at(&m->rdi, RDI_SCOPE_VOFFS, uint64_t, rdi_at(&m->rdi, RDI_SCOPES, RdiScope, y->root_scope)->voff_first);
		uint32_t f = rdi_row(&m->rdi, voff).line.file;
		char path[512];
		uint64_t n = rdi_path(&m->rdi, rdi_at(&m->rdi, RDI_SOURCE_FILES, RdiSourceFile, f)->path_node, path, sizeof path - 1);
		path[n < sizeof path ? n : 0] = 0;
		if (strlen(path) > 4 && (!strcmp(path + strlen(path) - 4, "/p.c") || strstr(path, "/m.zig"))) file = f;
	}
	CHECK(file);
	RdiSpan places = rdi_voffs_from_line(&m->rdi, file, 3);
	uint64_t at[8];
	CHECK(places.n && places.n <= 8);
	for (uint64_t i = 0; i < places.n; i += 1) at[i] = m->image.base + ((const uint64_t *)places.p)[i];
	uint32_t hits = 0;
	TargetEvent ev;
	for (;;) {
		ev = engine_run(&e, ENGINE_RUN, 0, at, (uint32_t)places.n);
		if (ev.kind != TARGET_TRAP) break;
		CHECK(rdi_row(&m->rdi, ev.addr - m->image.base).line.line == 3);
		if (hits++ == 0) {   /* a line step from there: the next line */
			TargetEvent s = engine_run(&e, ENGINE_STEP_OVER_LINE, ev.thread, NULL, 0);
			CHECK(s.kind == TARGET_STEP && rdi_row(&m->rdi, s.addr - m->image.base).line.line == 4);
		} else if (hits == 3) {   /* the call stack as the view walks it: add, main, and on; a frame no module holds (the C
		                             library of a dynamic build: shared libraries are not modules yet) is the last, as gdb
		                             has no rule there either; a static build goes on to its start (rip 0) */
			TargetRegs r;
			uint32_t in = 0, out = 0;
			CHECK(target_regs(e.target, ev.thread, &r));
			for (bool called = false; in + out < 64; called = true) {
				if (engine_module(&e, r.rip - called)) in += !out;
				else out += 1;
				if (!engine_unwind(&e, &r, called) || !r.rip) break;
			}
			if (in < 2 || out > 1) printf("test_debug_engine: %s: the call stack has %u frames in the program, then %u outside\n", exe, in, out), exit(1);
		} else if (hits == 2) {   /* Step Out (the frame above from .eh_frame): back in main, on the loop's line; out of each
		                             block first, as RAD (Zig's own backend makes a block of each expression) */
			TargetEvent s;
			for (int k = 0; k < 4 && rdi_row(&m->rdi, (s = engine_run(&e, ENGINE_STEP_OUT, ev.thread, at, (uint32_t)places.n)).addr - m->image.base).line.line != 9; k += 1)
				CHECK(s.kind == TARGET_STEP || s.kind == TARGET_TRAP);
			if (rdi_row(&m->rdi, s.addr - m->image.base).line.line != 9) printf("test_debug_engine: %s: Step Out: event %d at %llx line %u\n", exe, s.kind, (unsigned long long)s.addr, rdi_row(&m->rdi, s.addr - m->image.base).line.line), exit(1);
		}
	}
	if (!(ev.kind == TARGET_EXIT && ev.code == 0 && hits == 3)) printf("test_debug_engine: %s: event %d code %llu at %llx after %u stops\n", exe, ev.kind, (unsigned long long)ev.code, (unsigned long long)ev.addr, hits), exit(1);
	engine_close(&e);
	printf("test_debug_engine: %s: 3 stops on line 3, a step to line 4, a Step Out to line 9, the end\n", exe);
}

int main(void)
{
	alarm(600);
	char dir[] = "/tmp/test_debug_engineXXXXXX", src[256], exe[256], cmd[1024];
	CHECK(mkdtemp(dir));
	snprintf(src, sizeof src, "%s/p.c", dir);
	FILE *f = fopen(src, "w");
	CHECK(f && fputs(c_program, f) >= 0 && fclose(f) == 0);
	static const char *const builds[] = {"gcc -O0 -g", "gcc -O0 -g -no-pie", "clang -O0 -gdwarf-4", "gcc -O0 -g -static"};   /* -static: no .eh_frame_hdr */
	for (unsigned i = 0; i < sizeof builds / sizeof *builds; i += 1) {
		snprintf(exe, sizeof exe, "%s/p%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -o '%s' '%s'", builds[i], exe, src);
		CHECK(!system(cmd));
		one(exe);
	}
	snprintf(src, sizeof src, "%s/m.zig", dir);
	CHECK((f = fopen(src, "w")) && fputs(zig_program, f) >= 0 && fclose(f) == 0);
	for (unsigned i = 0; i < 2; i += 1) {
		snprintf(exe, sizeof exe, "%s/z%u", dir, i);
		snprintf(cmd, sizeof cmd, "cd '%s' && zig build-exe m.zig %s -femit-bin='%s'", dir, i ? "-fllvm" : "", exe);
		CHECK(!system(cmd));
		one(exe);
	}
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	return 0;
}
