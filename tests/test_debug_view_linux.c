/* requirements (design/FEATURES.md): F4.15 */
/* Variables on Linux (src/debug/engine/dwconv.c's types and places, view.c): stopped on a line, each expression shows
   the value the program gave it. C by gcc (DWARF 4 and 5: frame base the CFA; bit fields both ways, a packed one across
   its type's unit; unnamed members) and clang (frame base rbp), also just after F11 and at a breakpoint on a function's
   first line (behind the prologue); C++'s static member is no member; Zig by its own backend (places from rsp,
   optionals and error unions as variants, a constant as DW_OP_lit3, packed fields) and by LLVM (location lists):
   slices as their elements, []const u8 as text, optionals null or their value, error unions their error or value, as
   Zig's lldb_pretty_printers.py shows them; s[i] and o.? as in Zig. A type deeper than 64 is cut off. The values are
   the programs' own; gdb 15 prints the same for the C program (measured once by hand, PR text). */
#include "check.h"
#include "../src/debug/engine/ask.h"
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
	"struct __attribute__((packed)) pk { char c; int i : 20; unsigned j : 12; char t; unsigned char h : 4; unsigned w : 30; };\n"
	"struct anon { int k; union { int u1; float u2; }; struct { short s1, s2; }; };\n"
	"static int f(int n, struct pt p, const char *s, enum col c, double d) {\n"
	"  int arr[2][3] = {{1, 2, 3}, {4, 5, 6}};\n"
	"  ulong u = 42;\n"
	"  struct bits b = {5, 17, -2};\n"
	"  struct pk k = {'a', -5, 3000, 'z', 9, 999999999};\n"
	"  struct anon an = {1, {2}, {3, 4}};\n"
	"  int **************************************************************************************************** deep = 0;\n"
	"  struct pt *pp = &p;\n"
	"  return n + p.x + s[0] + c + (int)d + arr[1][1] + (int)u + b.a + pp->y + k.j + an.s1 + (deep != 0);\n"
	"}\n"
	"int main(void) { printf(\"%d\\n\", f(7, (struct pt){3, 4}, \"hi\", BLUE, 2.5)); return 0; }\n";
/* line 16; "@" stands for an address, a "*" at the end for anything (an error's number is the whole program's choice).
   A packed bit field across its type's unit (k.j: bits 28 to 39; k.w: 52 to 81, five bytes), unnamed members by their own names (as MSVC's PDB
   has them) */
static const char *const c_values[][2] = {{"n", "7"}, {"p", "{3, 4}"}, {"s", "@ \"hi\""}, {"c", "BLUE (2)"}, {"d", "2.5"}, {"arr", "[[1, 2, 3], [4, 5, 6]]"},
	{"u", "42"}, {"b", "{5, 17, -2}"}, {"*pp", "{3, 4}"}, {"pp->y", "4"}, {"b.b + 1", "18"}, {"arr[1][2]", "6"}, {"k.i", "-5"}, {"k.j", "3000"}, {"k.w", "999999999"},
	{"k.t", "'z' (122)"}, {"an.u1", "2"}, {"an.s1", "3"}, {"an.s2", "4"}, {"an", "{1, 2, *"}};
/* behind the prologue, after F11 from main and at a breakpoint on f's first line: f's arguments as passed (gdb stops there) */
static const char *const c_arrived[][2] = {{"n", "7"}, {"p", "{3, 4}"}, {"c", "BLUE (2)"}, {"d", "2.5"}};

/* a static member, which DWARF 4 lists among the members (with no offset), is not one of the record's */
static const char cxx_program[] =
	"struct S { static int count; int k; };\n"
	"int S::count = 3;\n"
	"int main() { S d = {1};\n"
	"  return d.k - 1; }\n";
static const char *const cxx_values[][2] = {{"d", "{1}"}};

static const char zig_program[] =
	"const std = @import(\"std\");\n"
	"const Point = struct { x: i32, y: i32 }; const Packed = packed struct { a: u3, b: u5, c: bool, d: u7 };\n"
	"const E = error{ Bad, Worse };\n"
	"fn g(fail: bool) E!u16 { return if (fail) error.Worse else 9; }\n"
	"fn f(s: []const u8, sl: []i64, o: ?u32, no: ?u32, p: ?Point, bad: E!u16, good: E!u16, a: [3]u8) usize {\n"
	"    var t: usize = s.len + sl.len + a[0]; var pk: Packed = .{ .a = 5, .b = 17, .c = true, .d = 100 }; _ = &pk;\n"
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
/* line 13; a "!" first: LLVM keeps no place for it there, or writes it otherwise (a packed struct as one number), so it
   is asked only of Zig's own backend (whose packed fields have a first bit and no width) */
static const char *const zig_values[][2] = {{"s", "\"hello\""}, {"sl", "[10, -20, 30]"}, {"sl[1]", "-20"}, {"o", "7"}, {"p", "{5, 6}"}, {"p.?.y", "6"},
	{"good", "9"}, {"t", "32"}, {"no", "!null"}, {"bad", "!Worse (*"}, {"a", "![1, 2, 3]"}, {"yes", "!true"}, {"k", "!3"},
	{"pk", "!{5, 17, true, 100}"}, {"pk.d", "!100"}};

/* Each expression's value at the frame, as the program gave it; how many were asked */
static unsigned values_at(Engine *e, const EvalFrame *frame, const char *exe, const char *const (*values)[2], unsigned count, bool llvm)
{
	unsigned asked = 0;
	for (unsigned i = 0; i < count; i += 1) {
		char text[256];
		const char *want = values[i][1] + (values[i][1][0] == '!');
		if (llvm && want != values[i][1]) continue;
		asked += 1;
		view_value(e, frame, values[i][0], text, sizeof text);
		size_t n = strlen(want);
		bool ok = want[0] == '@' ? !strncmp(text, "0x", 2) && strlen(text) > n && !strcmp(text + strlen(text) - (n - 1), want + 1)
		        : want[n - 1] == '*' ? !strncmp(text, want, n - 1) : !strcmp(text, want);
		if (!ok) printf("test_debug_view_linux: %s: %s is %s, not %s\n", exe, values[i][0], text, want), exit(1);
	}
	return asked;
}

/* Opens exe and runs it to where the editor's breakpoint on `where` (file:line) stops (ask.c's places) */
static TargetEvent stop_at(Engine *e, const char *exe, const char *where)
{
	uint32_t thread;
	CHECK(engine_open(e, exe, 0, &thread));
	struct { Ask ask; char where[64]; } q = {{.kind = ASK_PLACES}, {0}};
	snprintf(q.where, sizeof q.where, "%s", where);
	uint64_t at[8];
	uint32_t n = ask_answer(e, &q, (uint32_t)(sizeof q.ask + strlen(where) + 1), at, sizeof at) / 8;
	CHECK(n);
	TargetEvent ev = engine_run(e, ENGINE_RUN, 0, at, n);
	CHECK(ev.kind == TARGET_TRAP);
	return ev;
}

static uint32_t line_of(const Engine *e, uint64_t addr) { return rdi_row(&e->modules[0].rdi, addr - e->modules[0].image.base).line.line; }

static void one(const char *exe, const char *where, const char *const (*values)[2], unsigned count, bool llvm)
{
	Engine e;
	TargetEvent ev = stop_at(&e, exe, where);
	EvalFrame frame = {0};
	CHECK(target_regs(e.target, ev.thread, &frame.regs));
	count = values_at(&e, &frame, exe, values, count, llvm);
	/* every record's UDT names the record (a member's type made on the way moves the nodes) */
	const Rdi *r = &e.modules[0].rdi;
	for (uint32_t i = 1; i < r->s[RDI_UDTS].n; i += 1) {
		uint32_t self = rdi_at(r, RDI_UDTS, RdiUdt, i)->self_type;
		if (rdi_at(r, RDI_TYPE_NODES, RdiType, self)->c != i) printf("test_debug_view_linux: %s: UDT %u names node %u, which is not its record\n", exe, i, self), exit(1);
	}
	engine_close(&e);
	printf("test_debug_view_linux: %s: %u values as the program gave them\n", exe, count);
}

/* A type deeper than anyone reads (or one that names itself) is cut off, not followed down the engine thread's stack */
static void deep(const char *exe)
{
	Engine e;
	TargetEvent ev = stop_at(&e, exe, "v.c:16");
	EvalFrame frame = {0};
	CHECK(target_regs(e.target, ev.thread, &frame.regs));
	const char *error = NULL;
	char text[256];
	view_type(eval(&e, &frame, "deep", &error).type, text, sizeof text);
	if (strncmp(text, "... *", 5)) printf("test_debug_view_linux: %s: deep's type is %.40s, not cut off\n", exe, text), exit(1);
	engine_close(&e);
}

/* F11 into f from main, and a breakpoint on f's first line, stop behind f's prologue (its first statement, line 9), where
   its arguments are where DWARF says */
static void arrived(const char *exe)
{
	Engine e;
	TargetEvent ev = stop_at(&e, exe, "v.c:18");
	ev = engine_run(&e, ENGINE_STEP_INTO_LINE, ev.thread, NULL, 0);
	EvalFrame frame = {0};
	CHECK(ev.kind == TARGET_STEP && target_regs(e.target, ev.thread, &frame.regs));
	if (line_of(&e, frame.regs.rip) != 9) printf("test_debug_view_linux: %s: F11 into f stops on line %u, not 9\n", exe, line_of(&e, frame.regs.rip)), exit(1);
	values_at(&e, &frame, exe, c_arrived, sizeof c_arrived / sizeof *c_arrived, false);
	engine_close(&e);
	ev = stop_at(&e, exe, "v.c:8");
	CHECK(target_regs(e.target, ev.thread, &frame.regs));
	if (line_of(&e, frame.regs.rip) != 9) printf("test_debug_view_linux: %s: the breakpoint on f's line stops on line %u, not 9\n", exe, line_of(&e, frame.regs.rip)), exit(1);
	values_at(&e, &frame, exe, c_arrived, sizeof c_arrived / sizeof *c_arrived, false);
	/* at f's first instruction itself (an instruction step stops there) the registers System V passed them in are not
	   read: no place, not MSVC's registers (eval.c, arrives) */
	const Rdi *r = &e.modules[0].rdi;
	const RdiScope *scope = rdi_at(r, RDI_SCOPES, RdiScope, rdi_vmap(r, RDI_SCOPE_VMAP, frame.regs.rip - e.modules[0].image.base));
	while (scope->parent) scope = rdi_at(r, RDI_SCOPES, RdiScope, scope->parent);
	uint64_t entry = *rdi_at(r, RDI_SCOPE_VOFFS, uint64_t, scope->voff_first);
	engine_close(&e);
	CHECK(engine_open(&e, exe, 0, &(uint32_t){0}));
	entry += e.modules[0].image.base;
	ev = engine_run(&e, ENGINE_RUN, 0, &entry, 1);
	CHECK(ev.kind == TARGET_TRAP && target_regs(e.target, ev.thread, &frame.regs));
	values_at(&e, &frame, exe, (const char *const[][2]){{"n", "it has no place here"}}, 1, false);
	engine_close(&e);
}

int main(void)
{
	alarm(600);
	char dir[] = "/tmp/test_debug_viewXXXXXX", src[256], exe[256], cmd[1024];
	CHECK(mkdtemp(dir));
	static const char *const sources[][2] = {{"v.c", c_program}, {"v.cpp", cxx_program}, {"v.zig", zig_program}};
	for (unsigned i = 0; i < 3; i += 1) {
		FILE *f;
		snprintf(src, sizeof src, "%s/%s", dir, sources[i][0]);
		CHECK((f = fopen(src, "w")) && fputs(sources[i][1], f) >= 0 && fclose(f) == 0);
	}
	static const char *const builds[] = {"gcc -O0 -g", "gcc -O0 -gdwarf-4", "clang -O0 -g", "clang -O0 -gdwarf-4"};
	for (unsigned i = 0; i < sizeof builds / sizeof *builds; i += 1) {
		snprintf(exe, sizeof exe, "%s/v%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -o '%s' '%s/v.c'", builds[i], exe, dir);
		CHECK(!system(cmd));
		one(exe, "v.c:16", c_values, sizeof c_values / sizeof *c_values, false);
		deep(exe);
		arrived(exe);
	}
	static const char *const cxx_builds[] = {"g++ -O0 -gdwarf-4", "clang++ -O0 -gdwarf-4"};
	for (unsigned i = 0; i < 2; i += 1) {
		snprintf(exe, sizeof exe, "%s/x%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -o '%s' '%s/v.cpp'", cxx_builds[i], exe, dir);
		CHECK(!system(cmd));
		one(exe, "v.cpp:4", cxx_values, 1, false);
	}
	for (unsigned i = 0; i < 2; i += 1) {
		snprintf(exe, sizeof exe, "%s/z%u", dir, i);
		snprintf(cmd, sizeof cmd, "cd '%s' && zig build-exe v.zig %s -femit-bin='%s'", dir, i ? "-fllvm" : "-fno-llvm", exe);
		CHECK(!system(cmd));
		one(exe, "v.zig:13", zig_values, sizeof zig_values / sizeof *zig_values, i == 1);
	}
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	return 0;
}
