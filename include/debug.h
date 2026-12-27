/* The native debugger (package 23, src/debug/; native, no DAP: Davy):
   Visual Studio's keys over the editor.  C and C++ (Windows, and Linux
   with DWARF): the engine runs on its own thread while a session is open,
   under DESIGN.md's six rules ("The one exception"): src/debug/engine/ is
   that thread's, and the editor's side reaches it only through the two
   queues.  C# (Linux): a command line that starts with dotnet starts
   homeros-clr, an engine program of its own (src/debug/clr/), on the same
   messages over its pipes; it has all the keys below except Ctrl+F10,
   Ctrl+Shift+F10, :Break's conditions and messages, :Memory and
   :Disassembly (their asks are answered empty). */
#ifndef DEBUG_H
#define DEBUG_H
#include <stddef.h>
struct Editor;
struct Buf;

/* :Debug <command line>: starts the program under the debugger, the
   cursor's buffer's breakpoints set.  0 ok, -1 msg set. */
int debug_start(struct Editor *e, const char *cmdline);
/* Visual Studio's keys: F9 a breakpoint on the cursor's line (on, or off
   again), Ctrl+Shift+F9 deletes them all (Delete All Breakpoints); while
   a session is open F5 runs on, F10 steps over, F11 into, Shift+F11 out,
   Shift+F5 ends it; while it runs Ctrl-C halts it (Break All), and F9 is
   in force at once; at a stop Ctrl+F10 runs on to the
   cursor's line, the breakpoints still in force (Run To Cursor), and
   Ctrl+Shift+F10 moves the stopped thread there, within the function it
   is in, without running (Set Next Statement).  keys calls it after sql_key, so F5 in
   a .sql buffer stays SQL's.  At a stop, in the buffer of Visual Studio's
   Call Stack, Locals and Watch 1 windows (shown below the code from the
   first stop on), Enter on a frame looks at it (Switch To Frame), on a row
   opens or closes it, and Delete takes a watch away.  At a stop, K in a
   file shows the value of the name under the cursor, with what it is a
   member of (a->b[i].c), or of the Visual area, at the frame looked at,
   in a float there (Visual Studio's DataTip); elsewhere K stays the
   language server's.  1 taken, 0 not. */
int debug_key(struct Editor *e, int key);
/* :Watch {expression}: a row of Watch 1 (Visual Studio's Add Watch); with
   none, the windows shown again.  0 ok, -1 msg set. */
int debug_watch(struct Editor *e, const char *expression);
/* :Memory {expression}: Memory 1 below the windows' tables shows 256 bytes
   from where the expression points (&x: x's own), at the frame looked at,
   16 a row after their address, in hex and as text, ?? for a byte that
   cannot be read, asked again at each look (Visual Studio's Memory
   window); with none, Memory 1 goes.  0 ok, -1 msg set. */
int debug_memory(struct Editor *e, const char *expression);
/* :Disassembly: below the windows' tables, the code around the frame
   looked at, as Visual Studio's Disassembly window shows it: up to 8
   instructions before the frame's and 16 from it, each as its address and
   its text in MASM's syntax, the frame's with the stop's arrow; asked again
   at each look.  Again, it goes.  0 ok, -1 msg set. */
int debug_disassembly(struct Editor *e);
/* :Break if {expression}, :Break hits [= | >= | %] {count}, :Break log
   {message}: the cursor's line's breakpoint (set if there is none) counts
   a hit only where the expression is not 0, stops only at the hit the count
   names (that one, from it on, or each multiple of it), and with a message
   does not stop but writes the message, each {expression} in it with its
   value, as a line of Output, a buffer shown below (Visual Studio's
   Breakpoint Settings, Conditions and Actions); the word alone takes that
   setting away again.  The first hit is 1, counted anew in each session
   (Visual Studio's hit count).  :Break alone lists the breakpoints as the
   quickfix list, in the order they were set, each with its settings and
   its hits so far (Visual Studio's Breakpoints window).  0 ok, -1 msg
   set. */
int debug_break(struct Editor *e, const char *args);
/* The sign of line l (from 0) of buffer b, for the core's sign column: 0
   none, 1 a breakpoint, 2 the line the program stopped at (with or
   without one), 3 a breakpoint with a condition or a hit count, 4 one with
   a message, 5 one that waits for the next start (set in a file edited
   since the program started; hollow, in the breakpoint's face, as Visual
   Studio's unbound one).  No I/O, no allocation. */
int debug_sign(const struct Buf *b, size_t l);
/* Nonzero when b has any debug sign, in O(1): 'signcolumn' auto asks it
   at every width query. */
int debug_signs(const struct Buf *b);

#endif
