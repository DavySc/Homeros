#include <stdio.h>
#include <fcntl.h>
#include <io.h>
int main(void) { _setmode(1, _O_BINARY); fwrite("a.txt\0sub/zqc.txt\0", 1, 18, stdout); return 0; }
