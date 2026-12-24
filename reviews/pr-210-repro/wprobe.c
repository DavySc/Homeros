/* PR 210 review: net_browse's Windows half (WSAPoll) under Wine, against browser.py
   on the Linux side of the same loopback.  wprobe.exe PORT INSTANCE */
#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
int main(int argc, char **argv)
{
	char err[256] = "";
	DWORD t0 = GetTickCount();
	int p = argc > 2 ? net_browse("127.0.0.1", atoi(argv[1]), argv[2], err, sizeof err) : -2;
	printf("wprobe: port %d after %lu ms %s\n", p, (unsigned long)(GetTickCount() - t0), p < 0 ? err : "");
	return 0;
}
