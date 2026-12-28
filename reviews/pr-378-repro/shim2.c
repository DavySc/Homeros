#define _GNU_SOURCE
#include <errno.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
int fsync(int fd)
{
	struct stat st;
	if (!access("/tmp/rv-nosync", F_OK) && !fstat(fd, &st) && S_ISREG(st.st_mode)) { errno = EIO; return -1; }
	return (int)syscall(SYS_fsync, fd);
}
