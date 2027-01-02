#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "file.h"
#include "undo.h"
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int c,char**v){size_t n=strtoull(v[1],0,10);char*b=malloc(n);for(size_t i=0;i<n;i++)b[i]=i%40==39?'\n':'a'+i%26;
Text*t=text_new(b,n);Undo*u=undo_new();srand(1);for(int i=0;i<1000;i++){size_t p=((size_t)rand()*7919)%n;char d[5];text_read(t,p,d,5);text_delete(t,p,5);text_insert(t,p,"hello ",6);undo_record(u,p,d,5,"hello ",6,(UndoCursor){0,0,0},0);undo_close(u);}
double a=now();
#ifdef OLD
if(undo_write(u,t,"und"))return 1;
double m=now();Undo*r=undo_read(t,"und");
#else
Str s={0};if(undo_write(u,t,&s)||file_keep("undo","/root/zz",s.s,s.n))return 1;str_free(&s);
double m=now();char*p;size_t k;file_kept("undo","/root/zz",&p,&k);Undo*r=undo_read(t,p,k);free(p);
#endif
double z=now();if(!r)return 2;printf("%.2f %.2f\n",m-a,z-m);}
