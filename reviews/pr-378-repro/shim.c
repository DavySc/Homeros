/* LD_PRELOAD: a directory's fsync fails with EIO while the file /tmp/rv-nosync exists */
#define _GNU_SOURCE
#include <errno.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
int fsync(int fd)
{
	struct stat st;
	if (!access("/tmp/rv-nosync", F_OK) && !fstat(fd, &st) && S_ISDIR(st.st_mode)) { errno = EIO; return -1; }
	return (int)syscall(SYS_fsync, fd);
}
