/* journal_base truncates the only copy before the new one is written */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "file.h"
#include "text.h"
static void lim(rlim_t n){struct rlimit r={n,RLIM_INFINITY};setrlimit(RLIMIT_FSIZE,&r);}
static int edit(Journal*j,Text*t,FileId*id,size_t p,const char*s,size_t n){ /* undo_seen, then the edit */
	int bad=journal_base(j,t,0,id)||journal_edit(j,p,0,s,n,0); text_insert(t,p,s,n); return bad;}
int main(int c,char**v){
	size_t big=c>2?strtoull(v[2],0,10):0; const char*path=v[1]; signal(SIGXFSZ,SIG_IGN);
	if(!fork()){
		Journal*j;Text*t;unsigned st;FileId id={0};
		if(journal_open(path,&j,&t,&st,&id))_exit(9);
		char*b=malloc(big?big:20000);memset(b,'x',big?big:20000);b[(big?big:20000)-1]='\n';
		t=text_new(b,big?big:20000);
		int a=edit(j,t,&id,0,"unsaved work\n",13); journal_sync(j);
		printf("edit 1 journalled and synced: %s\n",a?"no":"yes");
		if(!big){ /* the disk fills up */
			lim(20050); a=edit(j,t,&id,0,"yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy\n",63);
			printf("edit 2, disk full: %s\n",a?"write error (E297)":"ok");
			a=edit(j,t,&id,0,"z\n",2); printf("edit 3, disk full: %s\n",a?"write error (E297)":"ok");
		}
		fflush(stdout); kill(getpid(),SIGKILL);
	}
	wait(NULL);
	Journal*j;Text*t;unsigned st;FileId id; int r=journal_open(path,&j,&t,&st,&id);
	printf("recovery after kill -9: %d (%s), %zu bytes\n",r,r==1?"text recovered":r?strerror(errno):"NOTHING left to recover",t?text_len(t):0);
	return r!=1;}
