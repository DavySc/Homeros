/* LaTeX preview time (src/image/README.md): the first N (default all 20)
   of these fragments from lattice notes, asked as a frame asks, until each
   is drawn (30 s at most), into DIR; then each loaded at 10 x 20-pixel cells.
   HEAD: the #+LATEX_HEADER lines (the TikZ one needs \usepackage{tikz-cd});
   FAILS: how many are expected never to be drawn (1 for the TikZ one
   without HEAD, or under main's dvipng), so the loop ends without them.
   Build with the editor's objects:
     o=$(make -s --eval 'p: ; @echo $(filter-out src/main.c,$(SRCS)) $(OBJS) $(CPPFLAGS) $(LIBS)' p)
     cc -std=c17 -D_DEFAULT_SOURCE -Iinclude -O2 -o build/image/latex src/image/bench/latex.c $o
     HEAD='\usepackage{tikz-cd}' build/image/latex $(mktemp -d) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "core.h"
#include "image.h"
#include "loop.h"
static const char *F[] = {
"$x \\wedge (x \\vee y) = x$", "$a \\leq b \\iff a \\wedge b = a$",
"\\[ \\bigvee_{i\\in I} a_i = \\sup\\{a_i : i \\in I\\} \\]", "$\\downarrow\\! x = \\{ y \\in L : y \\leq x \\}$",
"\\[ x \\wedge (y \\vee z) = (x \\wedge y) \\vee (x \\wedge z) \\]", "$\\mathcal{O}(X)$",
"\\begin{align*} a \\vee b &= b \\vee a \\\\ a \\vee (b \\vee c) &= (a \\vee b) \\vee c \\end{align*}",
"$f(\\bigwedge S) = \\bigwedge f(S)$", "\\[ \\frac{a \\leq b \\quad b \\leq c}{a \\leq c} \\]", "$\\top, \\bot$",
"$\\mathbf{2}^X \\cong \\mathcal{P}(X)$", "\\[ \\mathrm{Fix}(f) = \\{ x : f(x) = x \\} \\]", "$\\alpha \\sqsubseteq \\beta$",
"\\begin{equation*} \\mu f = \\bigwedge \\{ x : f(x) \\leq x \\} \\end{equation*}", "$J(L) \\subseteq L$",
"\\[ \\sum_{k=0}^{n} \\binom{n}{k} = 2^n \\]", "$x^{*} = \\bigvee\\{ y : x \\wedge y = \\bot \\}$", "$\\langle L, \\leq \\rangle$",
"\\[ \\lim_{n\\to\\infty} \\left(1 + \\frac{1}{n}\\right)^n = e \\]",
"\\begin{tikzcd}[row sep=small] & \\top \\ar[dl,dash] \\ar[d,dash] \\ar[dr,dash] & \\\\ a \\ar[dr,dash] & b \\ar[d,dash] & c \\ar[dl,dash] \\\\ & \\bot & \\end{tikzcd}" };
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int argc, char **argv)
{
	const char *dir = argv[1], *head = getenv("HEAD") ? getenv("HEAD") : "";
	const char *got[20] = {0};
	double t0 = now();
	int N = getenv("N") ? atoi(getenv("N")) : 20, left = N, fails = getenv("FAILS") ? atoi(getenv("FAILS")) : 0;
	for (int round = 0; left > fails && round < 100000; round++) {
		left = 0;
		for (int i = 0; i < N; i++) {
			got[i] = image_latex(F[i], strlen(F[i]), head, 0xcdd6f4, dir);
			left += !got[i];
		}
		if (left > fails) { core_changed = 0; loop_once(50); }
		if (now() - t0 > 30000) break;
	}
	double t1 = now();
	int ok = 0;
	for (int i = 0; i < 20; i++) ok += got[i] != NULL;
	double t2 = now(); int n = 0;
	for (int i = 0; i < 20; i++) {
		const char *s = image_latex(F[i], strlen(F[i]), head, 0xcdd6f4, dir);
		n += s && image_load(s, 120, 20, 10, 20, 0x1e1e2e) > 0;
	}
	printf("%s: render %.0f ms, %d of 20; load %d in %.1f ms\n", argc > 2 ? argv[2] : "", t1 - t0, ok, n, now() - t2);
	return 0;
}
