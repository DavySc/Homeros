#include <stdio.h>
#include "h.h"
int fa(int);
int main(int argc, char **argv)
{
	(void)argv;
	printf("%d\n", fa(argc) + sq(argc + 1));
	return 0;
}
