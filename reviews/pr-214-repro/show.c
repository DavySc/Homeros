#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sqlfmt.h"
#include "text.h"
int main(int c,char**v){(void)c;
  FILE*f=fopen(v[1],"rb");static char buf[1<<21];size_t n=fread(buf,1,sizeof buf,f);
  Text*t=text_new(buf,n);LspDiag*d;int nd=sqlfmt_check(t,&d);
  for(int k=0;k<nd;k++)printf("%zu-%zu sev %d %s\n",d[k].a,d[k].z,d[k].sev,d[k].msg);
  size_t A=0,Z=n,rn;const char*r;printf("kept %d\n",sqlfmt(t,&A,&Z,&r,&rn));}
