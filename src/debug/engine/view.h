/* What a person sees of values (the knowledge base, 05 "The watch tree" and 06 "The watch table"): a value and
   a type as text, and the rows of a list of expressions of which some are opened into their members, elements
   or what they point at. A row is an expression's text, worked out whole by eval at each look; which rows are
   open is kept by where they are in the tree (RAD's EV_Key), so it holds while the program runs on. */
#ifndef DBG_VIEW_H
#define DBG_VIEW_H
#include "eval.h"

enum { VIEW_TEXT = 256,   /* a row's expression with its end; a row deeper than fits has an empty text */
       VIEW_OPEN = 256 }; /* rows that can be open at once */

/* The expression's value as a person reads it, written as RAD writes it: 'c' (99), GREEN (5), 2.0, an address with the text at it,
   [1, 2, 3], a record as its members' values in braces; why it has none when it has none. */
void view_value(const Engine *e, const EvalFrame *frame, const char *expression, char *text, uint32_t n);
/* The type as C writes it (an array of arrays with its counts in C's order; a pointer to an array as `int [3] *`). */
void view_type(EvalType type, char *text, uint32_t n);

/* A row: the child `child` of the row with key `parent` (a root: parent 0, child from its text). label: where in text
   the part begins that this row adds to its parent's. */
typedef struct { uint64_t parent, child; uint32_t depth, label; char text[VIEW_TEXT]; } ViewRow;
typedef struct { struct { uint64_t parent, child; } open[VIEW_OPEN]; uint32_t count; } View;

/* The key of the child `child` of the row with the key `parent` (splitmix64's last step: every bit of both counts). */
static inline uint64_t view_key(uint64_t parent, uint64_t child)
{
	uint64_t x = (parent ^ child) + 0x9e3779b97f4a7c15 * (child + 1);
	x = (x ^ x >> 30) * 0xbf58476d1ce4e5b9;
	x = (x ^ x >> 27) * 0x94d049bb133111eb;
	return x ^ x >> 31;
}
/* A root row's child: from its text, so an open root stays open while the program runs on. Inline: homeros-clr keys its
   rows the same way without the engine. */
static inline uint64_t view_root(const char *text)
{
	uint64_t k = 0;
	for (; *text; text += 1) k = view_key(k, (uint8_t)*text);
	return k;
}
/* Where the child `child` of the row with key `parent` is among the open rows; view->count when it is not open. */
static inline uint32_t view_opened(const View *view, uint64_t parent, uint64_t child)
{
	uint32_t i = 0;
	while (i < view->count && (view->open[i].parent != parent || view->open[i].child != child)) i += 1;
	return i;
}
/* Opens the row, or closes it when it is open (what is open below it stays so for the next time). False: no room.
   Inline: the editor keeps the open rows and toggles them itself, without a call into the engine's side (rule 4). */
static inline bool view_toggle(View *view, const ViewRow *row)
{
	uint32_t i = view_opened(view, row->parent, row->child);
	if (i < view->count) return view->open[i] = view->open[--view->count], true;
	if (view->count == VIEW_OPEN) return false;
	view->open[view->count].parent = row->parent, view->open[view->count++].child = row->child;
	return true;
}
/* How many rows the value of `expression`, of this shape, opens into: a record's members, an array's elements, what an
   address leads to (1, or 0 for void's and a function's); a Zig slice's elements, an optional's value (0 when null), an
   error union's error or value (with e NULL, a Zig record's members) */
uint64_t view_parts(const Engine *e, const EvalFrame *frame, const char *expression, EvalShape s);
/* The rows from number `first` on, at most `most` of them, of the roots with all that is open below them; how many were
   written to *shown. Gives the number of all rows. Rows outside the window cost nothing unless they are open. */
uint64_t view_rows(const View *view, const Engine *e, const EvalFrame *frame, const char *const *roots, uint32_t root_count,
                   uint64_t first, ViewRow *rows, uint32_t most, uint32_t *shown);

/* A frame of a thread's stack. An inlined call is a frame of its own with the registers of the function it is in, which comes after it
   (RAD's d_call_stack_from_unwind). at: what eval and the tables take. name: the function's, empty when the debug information has
   none; line: where it stands in its own source, file 0 when unknown. */
typedef struct { EvalFrame at; const EngineModule *module; RdiSpan name; RdiLine line; } ViewFrame;
/* The frames from number `first` on (0: the innermost, where the thread has these registers) outward: at most `most`; how many.
   The stack is walked as far as the last frame given and no further. */
uint32_t view_stack(const Engine *e, TargetRegs regs, uint32_t first, ViewFrame *frames, uint32_t most);
#endif
