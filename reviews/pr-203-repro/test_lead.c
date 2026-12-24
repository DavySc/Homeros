/* SPC o a and a key that is no agenda key: the keys typed are replayed */
#include "check.h"
#include "core.h"
#include "keys.h"
int main(void)
{
	static Editor e;
	CHECK(!core_open(&e, "/tmp/zz_lead_scratch"));
	const char *s = " oax";
	for (; *s; s++) keys_input(&e, (unsigned char)*s, s[1] != 0);
	return 0;
}
