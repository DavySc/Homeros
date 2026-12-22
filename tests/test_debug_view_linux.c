/* requirements (design/FEATURES.md): F4.15 */
/* Variables on Linux (src/debug/engine/dwconv.c's types and places, view.c): stopped on a line, each expression shows
   the value the program gave it. C by gcc (DWARF 4 and 5: frame base the CFA; bit fields both ways) and clang (frame
   base rbp); Zig by its own backend (places from rsp, optionals and error unions as variants, a constant as
   DW_OP_lit3) and by LLVM (location lists): slices as their elements, []const u8 as text, optionals null or their
   value, error unions their error or value, as Zig's lldb_pretty_printers.py shows them; s[i] and o.? as in Zig. The
   values are the programs' own; gdb 15 prints the same for the C program (measured once by hand, PR text). */
#include "check.h"
#include "../src/debug/engine/engine.h"
#include "../src/debug/engine/eval.h"
#include "../src/debug/engine/view.h"
#include <string.h>
#include <unistd.h>

static const char c_program[] =
	"#include <stdio.h>\n"
	"struct pt { int x, y; };\n"
	"enum col { RED, GREEN, BLUE };\n"
	"typedef unsigned long ulong;\n"
	"struct bits { unsigned a : 3, b : 5; int c; };\n"
	"static int f(int n, struct pt p, const char *s, enum col c, double d) {\n"
	"  int arr[2][3] = {{1, 2, 3}, {4, 5, 6}};\n"
	"  ulong u = 42;\n"
	"  struct bits b = {5, 17, -2};\n"
	"  struct pt *pp = &p;\n"
	"  return n + p.x + s[0] + c + (int)d + arr[1][1] + (int)u + b.a + pp->y;\n"
	"}\n"
	"int main(void) { printf(\"%d\\n\", f(7, (struct pt){3, 4}, \"hi\", BLUE, 2.5)); return 0; }\n";
/* line 11; "@" stands for an address, a "*" at the end for anything (an error's number is the whole program's choice) */
static const char *const c_values[][2] = {{"n", "7"}, {"p", "{3, 4}"}, {"s", "@ \"hi\""}, {"c", "BLUE (2)"}, {"d", "2.5"}, {"arr", "[[1, 2, 3], [4, 5, 6]]"},
	{"u", "42"}, {"b", "{5, 17, -2}"}, {"*pp", "{3, 4}"}, {"pp->y", "4"}, {"b.b + 1", "18"}, {"arr[1][2]", "6"}};

static const char zig_program[] =
	"const std = @import(\"std\");\n"
	"const Point = struct { x: i32, y: i32 };\n"
	"const E = error{ Bad, Worse };\n"
	"fn g(fail: bool) E!u16 { return if (fail) error.Worse else 9; }\n"
	"fn f(s: []const u8, sl: []i64, o: ?u32, no: ?u32, p: ?Point, bad: E!u16, good: E!u16, a: [3]u8) usize {\n"
	"    var t: usize = s.len + sl.len + a[0];\n"
	"    if (o) |v| t += v;\n"
	"    if (no) |v| t += v;\n"
	"    if (p) |q| t += @intCast(q.y);\n"
	"    if (bad) |v| t += v else |_| t += 1;\n"
	"    if (good) |v| t += v else |_| t += 1;\n"
	"    const yes = t > 0; const k: u8 = 3;\n"
	"    return if (yes) t + k else 0;\n"
	"}\n"
	"pub fn main() void {\n"
	"    var nums = [_]i64{ 10, -20, 30 };\n"
	"    std.debug.print(\"{}\\n\", .{f(\"hello\", nums[0..], 7, null, .{ .x = 5, .y = 6 }, g(true), g(false), .{ 1, 2, 3 })});\n"
	"}\n";
/* line 13; a "!" first: LLVM keeps no place for it there, so it is asked only of Zig's own backend */
static const char *const zig_values[][2] = {{"s", "\"hello\""}, {"sl", "[10, -20, 30]"}, {"sl[1]", "-20"}, {"o", "7"}, {"p", "{5, 6}"}, {"p.?.y", "6"},
	{"good", "9"}, {"t", "32"}, {"no", "!null"}, {"bad", "!Worse (*"}, {"a", "![1, 2, 3]"}, {"yes", "!true"}, {"k", "!3"}};

static void one(const char *exe, const char *file, uint32_t line, const char *const (*values)[2], unsigned count, bool llvm)
{
	Engine e;
	uint32_t thread;
	CHECK(engine_open(&e, exe, 0, &thread));
	const EngineModule *m = &e.modules[0];
	uint32_t f = 0;
	for (uint32_t i = 1; i < m->rdi.s[RDI_SOURCE_FILES].n && !f; i += 1) {
		char path[512];
		uint64_t n = rdi_path(&m->rdi, rdi_at(&m->rdi, RDI_SOURCE_FILES, RdiSourceFile, i)->path_node, path, sizeof path - 1);
		path[n < sizeof path ? n : 0] = 0;
		if (strlen(path) > strlen(file) && !strcmp(path + strlen(path) - strlen(file), file)) f = i;
	}
	RdiSpan places = rdi_voffs_from_line(&m->rdi, f, line);
	uint64_t at[8];
	CHECK(f && places.n && places.n <= 8);
	for (uint64_t i = 0; i < places.n; i += 1) at[i] = m->image.base + ((const uint64_t *)places.p)[i];
	TargetEvent ev = engine_run(&e, ENGINE_RUN, 0, at, (uint32_t)places.n);
	CHECK(ev.kind == TARGET_TRAP);
	EvalFrame frame = {0};
	CHECK(target_regs(e.target, ev.thread, &frame.regs));
	for (unsigned i = 0; i < count; i += 1) {
		char text[256];
		const char *want = values[i][1] + (values[i][1][0] == '!');
		if (llvm && want != values[i][1]) continue;
		view_value(&e, &frame, values[i][0], text, sizeof text);
		size_t n = strlen(want);
		bool ok = want[0] == '@' ? !strncmp(text, "0x", 2) && strlen(text) > n && !strcmp(text + strlen(text) - (n - 1), want + 1)
		        : want[n - 1] == '*' ? !strncmp(text, want, n - 1) : !strcmp(text, want);
		if (!ok) printf("test_debug_view_linux: %s: %s is %s, not %s\n", exe, values[i][0], text, want), exit(1);
	}
	engine_close(&e);
	printf("test_debug_view_linux: %s: %u values as the program gave them\n", exe, count);
}

int main(void)
{
	alarm(600);
	char dir[] = "/tmp/test_debug_viewXXXXXX", src[256], exe[256], cmd[1024];
	CHECK(mkdtemp(dir));
	snprintf(src, sizeof src, "%s/v.c", dir);
	FILE *f = fopen(src, "w");
	CHECK(f && fputs(c_program, f) >= 0 && fclose(f) == 0);
	static const char *const builds[] = {"gcc -O0 -g", "gcc -O0 -gdwarf-4", "clang -O0 -g", "clang -O0 -gdwarf-4"};
	for (unsigned i = 0; i < sizeof builds / sizeof *builds; i += 1) {
		snprintf(exe, sizeof exe, "%s/v%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -o '%s' '%s'", builds[i], exe, src);
		CHECK(!system(cmd));
		one(exe, "/v.c", 11, c_values, sizeof c_values / sizeof *c_values, false);
	}
	snprintf(src, sizeof src, "%s/v.zig", dir);
	CHECK((f = fopen(src, "w")) && fputs(zig_program, f) >= 0 && fclose(f) == 0);
	for (unsigned i = 0; i < 2; i += 1) {
		snprintf(exe, sizeof exe, "%s/z%u", dir, i);
		snprintf(cmd, sizeof cmd, "cd '%s' && zig build-exe v.zig %s -femit-bin='%s'", dir, i ? "-fllvm" : "-fno-llvm", exe);
		CHECK(!system(cmd));
		one(exe, "/v.zig", 13, zig_values, sizeof zig_values / sizeof *zig_values, i == 1);
	}
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	return 0;
}
