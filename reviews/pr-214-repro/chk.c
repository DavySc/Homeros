#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sqlfmt.h"
#include "text.h"
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static int cmp(const void*a,const void*b){double x=*(double*)a,y=*(double*)b;return x<y?-1:x>y;}
int main(int c,char**v){
  FILE*f=fopen(v[1],"rb");static char buf[1<<21];size_t n=fread(buf,1,sizeof buf,f);
  Text*t=text_new(buf,n);double ts[11],fs[11];int nd=0;
  for(int i=0;i<11;i++){LspDiag*d;double a=now();nd=sqlfmt_check(t,&d);ts[i]=now()-a;for(int k=0;k<nd;k++)free(d[k].msg);free(d);
    size_t A=0,Z=n,rn;const char*r;a=now();int k=sqlfmt(t,&A,&Z,&r,&rn);fs[i]=now()-a;(void)k;}
  qsort(ts,11,sizeof*ts,cmp);qsort(fs,11,sizeof*fs,cmp);
  printf("%s %zu bytes %d findings check %.1f (%.1f-%.1f) ms  format %.1f (%.1f-%.1f) ms\n",v[1],n,nd,ts[5],ts[0],ts[10],fs[5],fs[0],fs[10]);
  if(c>2){LspDiag*d;nd=sqlfmt_check(t,&d);int sv[4]={0};for(int k=0;k<nd;k++)sv[d[k].sev]++;printf("errors %d warnings %d info %d\n",sv[1],sv[2],sv[3]);
    for(int k=0;k<nd&&k<atoi(v[2]);k++)printf("%zu-%zu sev %d %s\n",d[k].a,d[k].z,d[k].sev,d[k].msg);}
}
