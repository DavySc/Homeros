/* PR 229 review: a login to fake_pg.py through the client's own loop;
   prints how long the calls into the client held the thread.
   live229 PORT */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../src/sql/db.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char **argv)
{
	Db d = { 0 };
	double held = 0, worst = 0, t0 = now();
	if (argc < 2 || db_open(&d, 1, "127.0.0.1", atoi(argv[1]), NULL, "postgres", "pencil", "postgres", 1)) return 1;
	while (db_state(&d) != DB_DEAD && now() - t0 < 60000) {
		struct pollfd p = {db_net(&d)->fd, (short)(POLLIN | (db_pending(&d) ? POLLOUT : 0)), 0};
		if (poll(&p, 1, 1000) <= 0) break;   /* the server has no more to say */
		double a = now();
		if (db_io(&d, p.revents & (POLLIN | POLLHUP | POLLERR)) < 0) break;
		a = now() - a, held += a;
		if (a > worst) worst = a;
	}
	printf("state %s (%s); the client's calls held the thread %.0f ms in all, %.0f ms in the longest one\n", db_state(&d) == DB_DEAD ? "dead" : "alive", db_net(&d)->err, held, worst);
	return 0;
}
