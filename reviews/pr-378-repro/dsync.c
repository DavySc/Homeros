#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
int main(int c, char **v){ for (int i=1;i<c;i++){ int fd=open(v[i],O_RDONLY|O_DIRECTORY|O_CLOEXEC); if(fd<0){printf("%s: open %s\n",v[i],strerror(errno));continue;} int r=fsync(fd); printf("%s: fsync %d %s\n",v[i],r,r?strerror(errno):""); close(fd);} }
