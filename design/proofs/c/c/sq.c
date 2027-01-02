/* A batch for SQL Server: src/sql/tds_send.c, src/uni/uni.c and src/str/str.c as one unit; TLS and the socket (net.c) are outside it. */
#define _GNU_SOURCE
#include "str/str.c"
#define UNI_B 128   /* the property tables (tab.h) stay outside: sending reads no property */
extern const unsigned char uni_t1[], uni_t2[][UNI_B];
#include "uni/uni.c"
#include "sql/tds_send.c"

/* The program the theorem about the machine code speaks of: it is told a connection and a batch, sends it, and ends with the answer. */
void told(Tds **t, const char **sql);

int main(void)
{
	Tds *t; const char *sql;
	told(&t, &sql);
	return tds_batch(t, sql);
}
