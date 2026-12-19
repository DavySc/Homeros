/* The engine thread: the one thread that touches a debugged program, and its two queues, which are
   all the editor shares with it (queue.h; knowledge base 09 and lessons L13, L14; design/specs/DebugHalt.tla).
   The editor pushes commands (wait = false) and pops events when the events queue wakes it. */
#ifndef DBG_SESSION_H
#define DBG_SESSION_H
#include "queue.h"
#include "target.h"

enum { SESSION_OPEN,   /* start a program: the command line follows, with its 0; with none, attach to the process whose id is `count` */
       SESSION_RUN,    /* as engine_run: `how`, `thread`, and `count` breakpoint addresses follow, then a byte each: the number of
                          its breakpoint (SESSION_NONE: none, it always stops), then for each breakpoint from 0 to the highest
                          number named a SessionBreak and its condition and its message, each with its 0 (empty: none). Sent
                          only after the stop event of the run before has been taken. */
       SESSION_HALT,   /* stop the target now, if it runs */
       SESSION_QUIT,   /* end the program and the thread */
       SESSION_ASK };  /* an Ask follows (ask.h), with what it brings. Answered at any time, by one event */
typedef struct { uint32_t kind, how, thread, count; } SessionCommand;
/* A breakpoint of a run, as Visual Studio's Breakpoint Settings: a thread that comes to one of its addresses counts a hit
   where its condition is not 0 (none: always), then stops where `hits` meets the rule; with a message it does not stop but
   sends the message (session.h's events), each {expression} in it with its value there (Actions, Continue code execution). */
enum { SESSION_NONE = 255 };
enum { SESSION_ALWAYS, SESSION_EQUAL, SESSION_AT_LEAST, SESSION_MULTIPLE };   /* rule: hits is `every`, at least it, a multiple of it */
typedef struct { uint32_t hits, rule, every; } SessionBreak;   /* hits: before this run */

/* One event for every SESSION_OPEN (kind TARGET_MODULE: the program's base and first thread; TARGET_EXIT: it did not
   start), every SESSION_RUN (as engine_run returns; TARGET_HALT after a halt; the hits of each of its breakpoints follow, 4
   bytes each, `answer` bytes in all) and every SESSION_ASK; `text` is not carried. While a run goes, a message of one of its
   breakpoints comes as an event of its own, `said` set and the text following (`answer` bytes, with no 0).
   An ask's event has `asked` set and its Ask's `tag`, and the `answer` bytes follow it (ask.h); `stale`: no program is stopped
   to look at (it runs, or there is none), and the answer is empty: the editor keeps what it showed. The thread's last event
   has `gone` set: the editor joins it then. */
typedef struct { TargetEvent stop; bool gone, asked, stale, said; uint32_t tag, answer; } SessionEvent;

typedef struct { Queue commands, events; pthread_t thread; bool quit; uint32_t run_count, run_bytes, breaks; uint64_t command[QUEUE_BYTES / 8], event[QUEUE_BYTES / 8], run[QUEUE_BYTES / 8]; } Session;   /* the command being read, the event being written, what the run under way was sent with (and the hits it counts), and of how many breakpoints */

/* wake: called on the engine thread after each event is pushed. */
void session_start(Session *s, void (*wake)(void *), void *wake_arg);
#endif
