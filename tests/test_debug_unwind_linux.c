/* requirements (design/FEATURES.md): F4.15 */
/* The unwinder on Linux programs (unwind.c, .eh_frame), checked at every instruction a program runs from its main
   on: single steps keep a stack of their own of each call (where it returns to, the stack pointer and the registers
   a callee keeps at the call), and at each step the unwinder must give back that call's return address, stack
   pointer and kept registers, three frames up. So prologues, epilogues, frames without a frame pointer, a variable
   frame, a noreturn call as a function's last instruction, a cleanup (-fexceptions: an FDE with augmentation data)
   and PLT entries (a CFA expression) are met. The walk stops at the first frame the program has no FDE for: the C
   programs are linked dynamically and shared libraries are not modules yet, so a frame in the C library (qsort's,
   under its comparison) and every frame above it are not checked here (test_debug_engine checks that the walk ends
   there). Programs: C by gcc and clang at -O0 and -O2, with and without frame pointers, and Zig by
   its own backend and LLVM (not frames over 4 KB: Zig's __zig_probe_stack has an FDE that ignores its push). */
#include "check.h"
#include "../src/debug/engine/unwind.h"
#include "../src/debug/engine/x64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char c_program[] =
	"#include <stdio.h>\n"
	"#include <stdlib.h>\n"
	"static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }\n"
	"__attribute__((noinline)) static long fib(long n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }\n"
	"__attribute__((noinline)) static long vla(int n) { volatile char b[n]; for (int i = 0; i < n; i++) b[i] = (char)i; return b[n - 1]; }\n"
	"__attribute__((noinline, noreturn)) static void die(int code) { exit(code); }\n"
	"__attribute__((noinline)) static void end(long r) { if (r > 0) die(0); }\n"
	"static void done(volatile int *p) { *p = 0; }\n"
	"__attribute__((noinline)) static long guarded(long n) { volatile int g __attribute__((cleanup(done))) = 1; long (*volatile f)(long) = fib; return f(n) + g; }\n"
	"int main(int argc, char **argv) {\n"
	"  (void)argv;\n"
	"  int v[8] = {5, 3, 7, 1, 9, 2, 8, 6};\n"
	"  qsort(v, 8, sizeof *v, cmp);\n"
	"  long r = guarded(8) + vla(argc + 40) + v[0];\n"
	"  printf(\"%ld\\n\", r);\n"
	"  end(r);\n"
	"  return 1;\n"
	"}\n";
static const char zig_program[] =
	"const std = @import(\"std\");\n"
	"fn fib(n: u64) u64 {\n"
	"    return if (n < 2) n else fib(n - 1) + fib(n - 2);\n"
	"}\n"
	"pub fn main() void {\n"
	"    var a = [_]i32{ 5, 3, 7, 1 };\n"
	"    std.sort.insertion(i32, &a, {}, std.sort.asc(i32));\n"
	"    std.debug.print(\"{d} {d}\\n\", .{ fib(8), a[0] });\n"
	"}\n";

enum { STEPS = 60000, KEPT = 6 };
static const int kept[KEPT] = {3, 5, 12, 13, 14, 15};   /* rbx, rbp, r12 to r15: what a callee keeps */
typedef struct { uint64_t ret, sp, regs[KEPT]; } Call;
static UnwindModule mods[8];
static int nmods;

/* the module whose .eh_frame has an FDE for a (code without one, as crtstuff's, is not the unwinder's to know) */
static const UnwindModule *mod(uint64_t a)
{
	for (int i = 0; i < nmods; i += 1)
		for (uint32_t k = 0; k < mods[i].count && a >= mods[i].base; k += 1) {
			uint32_t w[2];
			memcpy(w, mods[i].table + 12 * k, 8);
			if (a - mods[i].base >= w[0] && a - mods[i].base < w[1]) return &mods[i];
		}
	return NULL;
}

static void note(Target *t, const TargetEvent *e)
{
	if (e->kind == TARGET_MODULE && nmods < 8) CHECK(unwind_module(target_read, t, e->addr, &mods[nmods++]));
}

/* main's address: nm's value, moved by where the image is (a position-independent one counts from 0) */
static uint64_t symbol(const char *exe, const char *name, uint64_t base)
{
	char cmd[600];
	unsigned long long v = 0;
	snprintf(cmd, sizeof cmd, "nm -P '%s' | grep '^%s [Tt] '", exe, name);
	FILE *p = popen(cmd, "r");
	CHECK(p && fscanf(p, "%*s %*s %llx", &v) == 1);
	pclose(p);
	return v < base ? base + v : v;
}

/* sysv: the program keeps the System V ABI's registers across a call (Zig's own backend keeps rbp only: rbx is not
   kept by its functions, as the instructions show, so no unwinder can give it back) */
static void one(const char *exe, const char *main_name, bool sysv)
{
	TargetEvent e;
	nmods = 0;
	Target *t = target_open(exe, 0, &e);
	CHECK(t);
	note(t, &e);
	uint64_t at = symbol(exe, main_name, mods[0].base);
	for (target_resume(t, &at, 1, 0); target_wait(t, 5000, &e) ? e.kind != TARGET_TRAP : true; target_resume(t, &at, 1, 0)) {
		CHECK(e.kind != TARGET_EXIT);
		note(t, &e);
	}
	Call calls[4096];
	uint32_t depth = 0, steps = 0, checks = 0, frames = 0;
	TargetRegs r;
	CHECK(target_regs(t, e.thread, &r));
	for (; steps < STEPS; steps += 1) {
		uint8_t code[16] = {0};
		uint32_t got = sizeof code;
		while (got && !target_read(t, r.rip, code, got)) got -= 1;
		X64Inst x = x64_decode(code, got, r.rip);
		Call c = {r.rip + x.size, r.gp[4], {0}};
		for (int k = 0; k < KEPT; k += 1) c.regs[k] = r.gp[kept[k]];
		if (x.flow == X64_RETURN && !depth) break;   /* main returns */
		do {
			target_resume(t, NULL, 0, e.thread);
			CHECK(target_wait(t, 5000, &e));
			note(t, &e);
		} while (e.kind != TARGET_STEP && e.kind != TARGET_EXIT);
		if (e.kind == TARGET_EXIT) break;
		CHECK(target_regs(t, e.thread, &r));
		if (x.flow == X64_CALL) { CHECK(depth < 4096); calls[depth++] = c; }
		if (x.flow == X64_RETURN) depth -= 1;
		TargetRegs u = r;
		for (uint32_t up = 0; up < 3 && up < depth && mod(u.rip - (up > 0)); up += 1, frames += 1) {
			const Call *want = &calls[depth - 1 - up];
			bool ok = unwind_step(target_read, t, mod(u.rip - (up > 0)), &u, up > 0) && u.rip == want->ret && u.gp[4] == want->sp;
			for (int k = 0; k < KEPT && ok; k += 1) ok = (!sysv && kept[k] != 5) || u.gp[kept[k]] == want->regs[k];
			if (!ok) {
				printf("test_debug_unwind_linux: %s: step %u at %llx, %u frames up: rip %llx sp %llx, want %llx %llx\n", exe, steps, (unsigned long long)r.rip, up + 1,
				       (unsigned long long)u.rip, (unsigned long long)u.gp[4], (unsigned long long)want->ret, (unsigned long long)want->sp);
				exit(1);
			}
		}
		checks += 1;
	}
	CHECK(steps > 1000 && frames > 1000);   /* and the frames were found in .eh_frame (mod), not skipped */
	printf("test_debug_unwind_linux: %s: %u instructions, %u frames unwound as the calls made them\n", exe, checks, frames);
	target_close(t);
	for (int i = 0; i < nmods; i += 1) free(mods[i].table);
}

int main(void)
{
	alarm(900);
	char dir[] = "/tmp/test_debug_unwindXXXXXX", src[256], exe[256], cmd[1024];
	CHECK(mkdtemp(dir));
	snprintf(src, sizeof src, "%s/p.c", dir);
	FILE *f = fopen(src, "w");
	CHECK(f && fputs(c_program, f) >= 0 && fclose(f) == 0);
	static const char *const builds[] = {"gcc -O0", "gcc -O2 -fexceptions", "gcc -O2 -fomit-frame-pointer -no-pie", "clang -O0", "clang -O2", "clang -O2 -fno-omit-frame-pointer"};
	for (unsigned i = 0; i < sizeof builds / sizeof *builds; i += 1) {
		snprintf(exe, sizeof exe, "%s/p%u", dir, i);
		snprintf(cmd, sizeof cmd, "%s -o '%s' '%s'", builds[i], exe, src);
		CHECK(!system(cmd));
		one(exe, "main", true);
	}
	snprintf(src, sizeof src, "%s/m.zig", dir);
	CHECK((f = fopen(src, "w")) && fputs(zig_program, f) >= 0 && fclose(f) == 0);
	static const char *const zigs[] = {"", "-fllvm", "-fllvm -O ReleaseSafe"};
	for (unsigned i = 0; i < 3; i += 1) {
		snprintf(exe, sizeof exe, "%s/z%u", dir, i);
		snprintf(cmd, sizeof cmd, "cd '%s' && zig build-exe m.zig %s -femit-bin='%s'", dir, zigs[i], exe);
		CHECK(!system(cmd));
		one(exe, "m.main", i > 0);
	}
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	return 0;
}
