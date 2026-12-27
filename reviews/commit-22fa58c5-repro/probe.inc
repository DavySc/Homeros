#pragma GCC diagnostic ignored "-Wunused-function"
static char f[1 << 16];
static const char *in = "RVX\n";
static void P(const char *obj, int k, const char *pk, const char *until, int back)
{
	pick = pk; *e.msg = 0;
	int ok = to(e.wins) && onin(in, obj);
	int n = ok ? acted(k, until, 0, back, f, sizeof f) : -9;
	printf("=== %s key %c pick %s: n %d msg [%s]\n%s\n", obj, k == KEY_ENTER ? 'E' : k, pk, n, e.msg, n > 0 ? f : "");
	fflush(stdout);
}
int main(void)
{
	const char *ora = getenv("SQL_ORA_PASSWORD");
	char dir[512], c[512];
	snprintf(dir, sizeof dir, "%s/sql_rvXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(c, sizeof c, "ora oracle 127.0.0.1 %s FREEPDB1 trust pass=%s\n", getenv("RV_USER") ? getenv("RV_USER") : "system", getenv("RV_PW") ? getenv("RV_PW") : ora);
	put("homeros/sql", c);
	CHECK(!core_open(&e, "a.sql"));
	CHECK(!grid_resize(&g, 50, 160) && (draw(), e.cols == 160));
	CHECK(key(KEY_F8) == 1);
	xb = e.buf;
	CHECK(on("ora ") && key('l') == 1 && on("Schemas") && key('l') == 1 && seen("RVX"));
	CHECK(on("RVU") && key('l') == 1 && seen("Tables (1)"));
	CHECK(on("RVX") && key('l') == 1 && seen("Tables ("));
	CHECK(onin("RVX\n", "Tables") && key('l') == 1 && seen("T1\n"));
	CHECK(onin("RVX\n", "Views") && key('l') == 1 && (getenv("RV_USER") || seen("MV1")));
	CHECK(onin("RVX\n", "Packages") && key('l') == 1 && (getenv("RV_USER") || seen("K2")));
	CHECK(onin("RVX\n", "Procedures and") && key('l') == 1 && seen("P0"));
	printf("%s\n", tree());
#include "cases.inc"
	return 0;
}
