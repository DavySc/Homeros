#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "file.h"
int main(int c, char **v) { char r[PATH_MAX], ed[8]; memset(ed, 'x', 8); int n = file_cargo(v[1], r, ed); printf("%d root=%s ed=%s\n", n, r, ed); return 0; }
