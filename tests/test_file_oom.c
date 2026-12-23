/* An edit that runs out of memory halfway is taken back, in the crash
   journal too: a crash after it gives back the text the editor had.  This
   program runs itself as the editor that crashes, where the sanitizer
   refuses every allocation over 1 MB, so an edit of 2 MB fits the rope's
   blocks and fails in undo_record(). */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"

static char dir[] = "/tmp/homeros-oom-XXXXXX", path[64];

static void edits(void)
{
	static char big[2 << 20];
	Editor e;
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "A", 1));
	memset(big, 'x', sizeof big);
	CHECK(core_edit(&e, 5, 4, big, sizeof big) == -1);
	CHECK(text_len(e.buf->text) == 15 && !core_edit(&e, 9, 0, "Z", 1));
	_exit(0);   /* no core_free(): that would remove the journal */
}

int main(int argc, char **argv)
{
	if (argc > 1) { snprintf(path, sizeof path, "%s", argv[1]); edits(); }
	char state[64], b[32];
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	snprintf(state, sizeof state, "%s/state", dir);
	setenv("XDG_STATE_HOME", state, 1);
	int fd = open(path, O_WRONLY | O_CREAT, 0644), w;
	CHECK(fd >= 0 && write(fd, "one\ntwo\nthree\n", 14) == 14 && !close(fd));
	pid_t p = fork();
	if (!p) {
		setenv("ASAN_OPTIONS", "max_allocation_size_mb=1:allocator_may_return_null=1", 1);
		execl("/proc/self/exe", argv[0], path, (char *)NULL);
		_exit(1);
	}
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	Editor e;
	CHECK(!core_open(&e, path) && core_modified(e.buf));
	CHECK(text_read(e.buf->text, 0, b, sizeof b) == 16 && !memcmp(b, "Aone\ntwo\nZthree\n", 16));
	core_free(&e);
	puts("test_file_oom: an edit taken back for lack of memory is not in the text a crash gives back");
	return 0;
}
