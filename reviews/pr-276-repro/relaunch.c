/* main.c's relaunch, its own lines (probe-relaunch.sh cuts them out of
   src/main.c into relaunch_body.h), around an "editor" that writes to the
   file named last and stays 3 s: from a shell the launcher must return at
   once while a second process runs on; with -t it must run in place. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "loop.h"

static void mark(const char *path, const char *what)
{
	FILE *f = fopen(path, "ab");
	DWORD l[4];
	if (f) fprintf(f, "%s %lu consoles %lu\n", what, GetCurrentProcessId(), GetConsoleProcessList(l, 4)), fclose(f);
}

int main(int argc, char **argv)
{
	int tty = argc > 1 && !strcmp(argv[1], "-t");
	mark(argv[argc - 1], "start");
#include "relaunch_body.h"
	mark(argv[argc - 1], "editor");
	Sleep(3000);
	mark(argv[argc - 1], "done");
	return 0;
}
