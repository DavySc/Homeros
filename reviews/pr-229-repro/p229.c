/* PR 229 review: how long one login can hold the thread.
   p229 ITER COUNT: COUNT AuthenticationSASLContinue messages asking ITER
   rounds, fed to pg_parse in one buffer; prints the state and the time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../src/sql/pg.h"

int main(int argc, char **argv)
{
	long iter = argc > 1 ? atol(argv[1]) : 100000, count = argc > 2 ? atol(argv[2]) : 1;
	Pg p = { .net.fd = -1, .kill.fd = -1, .state = PG_AUTH };
	strcpy(p.nonce, "rOprNGfwEbeRWgbNEkqO"), strcpy(p.first, "n=,r=rOprNGfwEbeRWgbNEkqO"), strcpy(p.pass, "pencil");
	char m[128];
	int n = snprintf(m, sizeof m, "r=rOprNGfwEbeRWgbNEkqO%%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=%ld", iter);
	char h[9] = {'R', 0, 0, (char)((n + 8) / 256), (char)(n + 8), 0, 0, 0, 11};
	size_t bytes = 0;
	for (long i = 0; i < count; i++) str_add(&p.in, h, 9), str_add(&p.in, m, (size_t)n), bytes += 9 + (size_t)n;
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
	pg_parse(&p);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("i=%ld x%ld (%zu bytes from the server): %s, %.0f ms%s%s\n", iter, count, bytes, p.state == PG_DEAD ? "refused" : "accepted",
	       (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6, p.state == PG_DEAD ? ": " : "", p.state == PG_DEAD ? p.out.s ? p.out.s : "" : "");
	if (p.state != PG_DEAD && count == 1) printf("  sent: %s\n", p.net.snd.s + 5);
	return 0;
}
