/* probe EXE FILE-SUFFIX LINE [expression...] (UP=n in the environment: n frames up): stops EXE at the line and prints every local's value and type (as Locals
   shows them), then each expression's. Built like a unit test (run.sh). */
#include "../../src/debug/engine/engine.h"
#include "../../src/debug/engine/eval.h"
#include "../../src/debug/engine/view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void show(const Engine *e, const EvalFrame *frame, const char *x)
{
	char text[512], type[256] = "";
	const char *error = NULL;
	EvalValue v = eval(e, frame, x, &error);
	view_value(e, frame, x, text, sizeof text);
	if (v.kind) view_type(v.type, type, sizeof type);
	printf("%s = %s  [%s]\n", x, text, type);
}

int main(int argc, char **argv)
{
	Engine e;
	uint32_t thread;
	alarm(60);
	if (argc < 4 || !engine_open(&e, argv[1], 0, &thread)) return puts("probe: cannot open"), 2;
	const EngineModule *m = &e.modules[0];
	uint32_t f = 0, line = (uint32_t)atoi(argv[3]);
	for (uint32_t i = 1; i < m->rdi.s[RDI_SOURCE_FILES].n && !f; i += 1) {
		char path[512];
		uint64_t n = rdi_path(&m->rdi, rdi_at(&m->rdi, RDI_SOURCE_FILES, RdiSourceFile, i)->path_node, path, sizeof path - 1);
		path[n < sizeof path ? n : 0] = 0;
		if (strlen(path) >= strlen(argv[2]) && !strcmp(path + strlen(path) - strlen(argv[2]), argv[2])) f = i;
	}
	RdiSpan places = rdi_voffs_from_line(&m->rdi, f, line);
	uint64_t at[64];
	if (!f || !places.n || places.n > 64) return puts("probe: no such line"), 2;
	for (uint64_t i = 0; i < places.n; i += 1) at[i] = m->image.base + ((const uint64_t *)places.p)[i];
	TargetEvent ev = engine_run(&e, ENGINE_RUN, 0, at, (uint32_t)places.n);
	if (ev.kind != TARGET_TRAP) return puts("probe: the line was not reached"), 2;
	EvalFrame frame = {0};
	if (!target_regs(e.target, ev.thread, &frame.regs)) return 2;
	for (int up = getenv("UP") ? atoi(getenv("UP")) : 0; up > 0; up -= 1) {   /* UP=n: the n-th caller's frame, as the Call Stack selects it */
		if (!engine_unwind(&e, &frame.regs, frame.called)) return puts("probe: no such frame"), 2;
		frame.called = true;
	}
	RdiSpan names[128];
	uint32_t n = eval_locals(&e, &frame, names, 128);
	for (uint32_t i = 0; i < n && i < 128; i += 1) {
		char x[256];
		snprintf(x, sizeof x, "%.*s", (int)names[i].n, (const char *)names[i].p);
		show(&e, &frame, x);
	}
	puts("--");
	for (int i = 4; i < argc; i += 1) show(&e, &frame, argv[i]);
	engine_close(&e);
	return 0;
}
