#include "file.h"
#include <stdio.h>
int main(void){ size_t n=0; int d=file_eol(NULL,&n); printf("eol(NULL,0)=%d\n",d); return 0; }
