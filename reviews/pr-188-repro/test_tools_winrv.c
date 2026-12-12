/* review repro for PR 188 on Windows: git lists names with '/', the buffers have '\' */
#define main win_main
#include "test_tools_win.c"
#undef main
#ifdef _WIN32
int main(void)
{
	char d[MAX_PATH], st[3 * MAX_PATH], got[4096];
	CHECK(GetTempPathA(sizeof d, d));
	strcat(d, "homeros-rv");
	_mkdir(d);
	CHECK(!_chdir(d));
	CHECK(_getcwd(d, sizeof d));
	_mkdir("sub"); _mkdir(".git"); _mkdir("state");
	put("a.txt", "a\n"); put("sub\\zqc.txt", "c\n");
	snprintf(st, sizeof st, "XDG_STATE_HOME=%s\\state", d); CHECK(!_putenv(st));
	CHECK(!_putenv("XDG_DATA_HOME="));
	snprintf(st, sizeof st, "LOCALAPPDATA=%s\\state", d); CHECK(!_putenv(st));
	snprintf(st, sizeof st, "PATH=%s;C:\\windows\\system32", getenv("RVBIN")); CHECK(!_putenv(st));
	CHECK(!core_open(&e, "a.txt"));
	CHECK(!core_edit_file(&e, "sub\\zqc.txt", 0));
	CHECK(!core_edit_file(&e, "a.txt", 0));
	CHECK(!grid_resize(&g, 40, 140));
	CHECK(!tools_pick(&e, PICK_SMART));
	for (int i = 0; i < 30; i++) loop_once(100);
	rows(got, sizeof got);
	printf("smart, a.txt current, sub\\zqc.txt a buffer, git lists a.txt and sub/zqc.txt: %s msg=%s\n", got, e.msg);
	for (const char *k = "zqc"; *k; k++) CHECK(tools_key(&e, *k));
	CHECK(tools_key(&e, KEY_DOWN));
	CHECK(tools_key(&e, KEY_ENTER));
	int n = 0; for (Buf *b = e.buf ? e.bufs : NULL; b; b = b->next) n++;
	printf("second zqc row opened: path=%s full=%s buffers=%d\n", e.buf->path, e.buf->full, n);
	return 0;
}
#endif
