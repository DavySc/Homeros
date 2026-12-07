/* A g++.exe for tests/test_tools_win.c (src/tools/check.sh builds it): with
   -o it "compiles" by copying itself there; run without, as the program so
   built (SPC m r), it writes its argument count to ran where it runs. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv)
{
	char self[MAX_PATH];
	for (int i = 1; i + 1 < argc; i++)
		if (!strcmp(argv[i], "-o")) return !GetModuleFileNameA(NULL, self, sizeof self) || !CopyFileA(self, argv[i + 1], FALSE);
	FILE *f = fopen("ran", "w");
	return !f || fprintf(f, "%d", argc) < 0 || fclose(f);
}
