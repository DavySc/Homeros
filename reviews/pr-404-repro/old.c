/* main's tds.c with its static send_msg/put_le/put_utf16 under the PR's names, then the PR's test */
#define send_msg tds_send
#include "../../home/claude/wm/src/sql/tds.c"
#undef send_msg
#include "../../home/claude/wm/tests/zz_send.c"
