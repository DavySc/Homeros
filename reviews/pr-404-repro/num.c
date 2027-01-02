#include <stdio.h>
#include <string.h>
#include "match.h"
int main(void){ char l[64]; while (fgets(l, sizeof l, stdin)) { l[strcspn(l, "\n")] = 0; const char *p = l; printf("%ld\n", match_num(&p, l + strlen(l))); } return 0; }
