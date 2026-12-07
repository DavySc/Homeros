/* PR 229 review, second pass: a login to the live test server with the
   password given (none by default): what does the user read?
   empty [PASSWORD], SQL_TREE=old for the tree before the fix is a build matter */
#include <poll.h>
#include <stdio.h>
#include "../../src/sql/db.h"
int main(int argc, char **argv)
{
	Db d = { 0 };
	if (db_open(&d, 1, "127.0.0.1", 5432, NULL, "postgres", argc > 1 ? argv[1] : "", "postgres", 1)) return 1;
	for (int i = 0; i < 50 && db_state(&d) != DB_DEAD && db_state(&d) != DB_READY; i++) {
		struct pollfd p = {db_net(&d)->fd, (short)(POLLIN | (db_pending(&d) ? POLLOUT : 0)), 0};
		if (poll(&p, 1, 3000) <= 0 || db_io(&d, p.revents & (POLLIN | POLLHUP | POLLERR)) < 0) break;
	}
	printf("%s: [%s] [%s]\n", db_state(&d) == DB_DEAD ? "dead" : "in", db_net(&d)->err, d.g.out.s ? d.g.out.s : "");
	return 0;
}
