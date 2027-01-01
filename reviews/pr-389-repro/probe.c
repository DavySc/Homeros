/* live probe: probe HOST PORT USER PASS DB TRUST [-p plan] [-k ms] [-b] SQL... ; each SQL arg a run */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ch.h"
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static void show(Ch*c){for(size_t i=0;i<c->out.n;i++){unsigned char b=(unsigned char)c->out.s[i];
 if(b==0xFB)fputs("<END>",stdout);else if(b==0xFC)fputs("<ERR>",stdout);else if(b==0xFE)fputs("<HEAD>",stdout);else if(b==0xFF)fputs("<ROW>",stdout);else if(b==0xFD)fputs("<NULL>",stdout);
 else if(b<32&&b!='\n'&&b!='\t')printf("<%02x>",b);else putchar(b);}c->out.n=0;fflush(stdout);}
static int pump(Ch*c,double killat,int*ios){double t0=now();int killed=0;
 while(c->state!=CH_READY&&c->state!=CH_DEAD){struct pollfd p[2]={{c->l.net.fd,POLLIN|(c->l.net.snd.n?POLLOUT:0),0},{c->kill.net.fd,POLLIN|(c->kill.net.snd.n?POLLOUT:0),0}};
  int r=poll(p,2,20);if(ios)(*ios)++;
  if(ch_io(c,r>0&&((p[0].revents|p[1].revents)&(POLLIN|POLLHUP|POLLERR))))break;show(c);
  if(killat>=0&&!killed&&now()-t0>=killat){killed=1;printf("[cancel -> %d]\n",ch_cancel(c));}
  if(now()-t0>60000){printf("[probe timeout]\n");break;}}
 show(c);return c->state;}
int main(int n,char**v){Ch c;int plan=0,brief=0;double k=-1;
 if(n<7)return 2;
 if(ch_open(&c,v[1],atoi(v[2]),*v[3]=='-'?NULL:v[3],v[4],v[5],atoi(v[6]))){printf("open: %s\n",c.l.net.err);return 1;}
 pump(&c,-1,NULL);printf("[login state %d ver %s err %s]\n",c.state,c.ver,c.l.net.err);
 for(int i=7;i<n&&c.state==CH_READY;i++){
  if(!strcmp(v[i],"-p")){plan=atoi(v[++i]);continue;}if(!strcmp(v[i],"-k")){k=atof(v[++i]);continue;}if(!strcmp(v[i],"-b")){brief=1;continue;}
  if(!strcmp(v[i],"-s")){printf("[sleep]\n");fflush(stdout);system(v[++i]);continue;}
  c.plan=plan;c.brief=brief;int ios=0;double t=now();
  int r=ch_query(&c,v[i]);printf("[query -> %d state %d]\n",r,c.state);
  int st=pump(&c,k,&ios);printf("[state %d, %.0f ms, %d wakes, err %s, kill fd %d]\n",st,now()-t,ios,c.l.net.err,c.kill.net.fd);}
 ch_close(&c);return 0;}
