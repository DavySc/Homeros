/* :make's key in its own buffer and its runner (make.c), for tools_key and
   cmake.c; an absolute path (pick.c), for make.c's scan */
#ifndef TOOLS_MAKE_H
#define TOOLS_MAKE_H
#include "core.h"
int make_key(Editor *e, int key);   /* 1 taken */
/* tools_make with the shell in dir (NULL the current directory), which
   relative paths in its errors are read against; done (or NULL) is called
   once cmd ends with 0, but not when it runs again (SPC c C, a write) */
int make_run(Editor *e, const char *cmd, const char *dir, void (*done)(Editor *e));
/* /x, or on Windows C:\x, C:/x or \\server */
int path_abs(const char *f);
#endif
