/* Windows (Wine): remove() against file_remove() on an ASCII and a
   non-ASCII name, for a file, a missing name, a read-only file and a
   directory: result, and whether the name is still there */
#include <windows.h>
#include <stdio.h>
#include <errno.h>
#include "file.h"
static void mk(int kind, const wchar_t *w)
{
	if (kind == 3) { CreateDirectoryW(w, NULL); return; }
	if (kind == 1) return;
	HANDLE h = CreateFileW(w, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, kind == 2 ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL, NULL);
	CloseHandle(h);
}
int main(void)
{
	static const char *const kinds[] = { "file", "missing", "read-only", "directory" };
	static const char *const names[] = { "plain.tmp", "caf\xc3\xa9.tmp" };
	printf("ANSI code page %u\n", GetACP());
	for (int n = 0; n < 2; n++)
		for (int k = 0; k < 4; k++) {
			int r[2], left[2];
			for (int w = 0; w < 2; w++) {
				wchar_t wn[64];
				MultiByteToWideChar(CP_UTF8, 0, names[n], -1, wn, 64);
				mk(k, wn);
				r[w] = w ? file_remove(names[n]) : remove(names[n]);
				left[w] = GetFileAttributesW(wn) != INVALID_FILE_ATTRIBUTES;
				SetFileAttributesW(wn, FILE_ATTRIBUTE_NORMAL); DeleteFileW(wn); RemoveDirectoryW(wn);
			}
			printf("%-5s %-9s remove %2d left %d | file_remove %2d left %d  %s\n", n ? "cafe'" : "plain", kinds[k], r[0], left[0], r[1], left[1],
			       left[0] == left[1] ? "same" : "DIFFERENT");
		}
	/* undo.c's case: a temp made by fopen() under a non-ASCII name in an
	   ASCII directory is there under its ANSI reading */
	for (int w = 0; w < 2; w++) {
		FILE *f = fopen(names[1], "wb");
		if (f) fclose(f);
		int r = w ? file_remove(names[1]) : remove(names[1]);
		FILE *g = fopen(names[1], "rb");
		printf("fopen'd cafe' file: %s %d, %s\n", w ? "file_remove" : "remove", r, g ? "left" : "gone");
		if (g) fclose(g);
		remove(names[1]);
	}
	/* latex.c's case: the directory made by file_mkdirs (UTF-8), the .tex
	   opened in it by fopen() */
	char t[] = "caf\xc3\xa9" "dir/ltximg-1-0.tex";
	file_mkdirs(t);
	FILE *f = fopen(t, "w");
	printf("fopen in a file_mkdirs'd cafe' directory: %s\n", f ? "opens" : "fails");
	if (f) fclose(f);
	return 0;
}
