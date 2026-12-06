#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "file.h"
#ifdef _WIN32
enum { F = 1 };
#else
enum { F = 0 };
#endif
static int old_eol(char *data, size_t *n)
{
	size_t lf = 0, crlf = 0;
	for (size_t i = 0; i < *n; i++)
		if (data[i] == '\n') { lf++; if (i > 0 && data[i - 1] == '\r') crlf++; }
	if (lf == 0) return F;
	if (crlf < lf) return 0;
	*n = file_crlf(data, *n);
	return 1;
}
int main(void){
	static const char al[3]={'a','\r','\n'}; unsigned long cases=0;
	for (int len=0; len<=12; len++){ unsigned long tot=1; for(int i=0;i<len;i++) tot*=3;
		for (unsigned long v=0; v<tot; v++){ unsigned long x=v;
			/* exact-size heap blocks so ASan sees any byte read outside */
			char *a=malloc(len?len:1), *b=malloc(len?len:1);
			for(int i=0;i<len;i++){ a[i]=b[i]=al[x%3]; x/=3; }
			size_t na=len, nb=len; int da=old_eol(a,&na), db=file_eol(b,&nb);
			if (da!=db||na!=nb||memcmp(a,b,na)) { printf("DIFF len %d v %lu\n",len,v); return 1; }
			free(a); free(b); cases++; } }
	printf("%lu cases equal\n",cases); return 0; }
