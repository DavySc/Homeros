"""org.c with the working text W allocated exactly (no 64-byte slack), so
ASan sees a read at S[N]: python3 exact_patch.py src/org/org.c > exact/org.c;
build it with -fsanitize-recover=address, link exact.c against it, run with
ASAN_OPTIONS=halt_on_error=0 ./exact DEPTH texts..."""
import sys
s = open(sys.argv[1]).read()
a = """	if (m > WC) {
		char *w = realloc(W, m + m / 2 + 64);
		if (!w) { oom = 1; return; }
		W = w, WC = m + m / 2 + 64;
	}
	memmove(W + a + k, W + b, N - b);
	memcpy(W + a, x, k);
"""
b = """	{
		char *w = malloc(m ? m : 1);
		if (!w) { oom = 1; return; }
		memcpy(w, W, a); memcpy(w + a, x, k); memcpy(w + a + k, W + b, N - b);
		free(W); W = w, WC = m;
	}
"""
assert s.count(a) == 1; s = s.replace(a, b)
a = """	if (n + 64 > WC) {
		char *w = realloc(W, n + 64);
		if (!w) return 0;
		W = w, WC = n + 64;
	}
"""
b = """	{
		char *w = malloc(n ? n : 1);
		if (!w) return 0;
		free(W); W = w, WC = n;
	}
"""
assert s.count(a) == 1; sys.stdout.write(s.replace(a, b))
