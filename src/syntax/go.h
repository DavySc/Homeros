/* The Go test around a byte (go.c), for syntax_go_test. */
#ifndef GO_H
#define GO_H
#include <tree_sitter/api.h>
#include "str.h"

int go_test(TSNode root, const char *s, size_t at, Str *re);
#endif
