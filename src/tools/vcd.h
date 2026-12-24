/* A VCD trace drawn as text (vcd.c), for SystemVerilog's \t in cmake.c */
#ifndef TOOLS_VCD_H
#define TOOLS_VCD_H
#include <stddef.h>
#include "str.h"
/* The signals of the trace's first scope that has any (the testbench's;
   not those of the scopes inside it), reals left out, one line each:
   its name, then a cell per time the trace records, all of one width; a
   bit draws as ‾ (1), _ (0), x or z across its cell, a vector its value
   in hex in the cell where it changes; at most VCD_COLS cells.  Added to
   *o; 0, -1 out of memory. */
enum { VCD_COLS = 1000 };
int vcd_text(const char *s, size_t n, Str *o);
#endif
