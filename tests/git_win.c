/* A git.exe for tests/test_tools_win.c (src/tools/check.sh builds it): what
   git ls-files -z prints in a project of three files, names with '/'. */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
int main(void)
{
	static const char out[] = "a.txt\0sub/zqc.txt\0sub/onlygit.txt";
	_setmode(1, _O_BINARY);
	return fwrite(out, 1, sizeof out, stdout) != sizeof out;
}
