/* GitHub and Azure DevOps as buffers (package 17; design document "GitHub
   and Azure DevOps in Homeros").  A screen (the inbox, a pull request, a
   story, a build) is a Screen: what to ask, how to show the answers, its
   keys.  page.c runs it: Git's login, curl, the buffers, the preview.
   Here and in forge.c no process and no editor, so the tests and the
   fuzzer drive every screen directly. */
#ifndef GIT_FORGE_H
#define GIT_FORGE_H
#include <stdarg.h>
#include <stdint.h>
#include "json.h"
#include "sec.h"

/* The site a remote names.  Its names stay as the URL writes them
   (percent-encoded); none holds a blank, a quote or a backslash, so they go
   into a URL and curl's config as they are. */
typedef struct {
	int az;                    /* Azure DevOps, else GitHub */
	char org[256], proj[256], repo[256];   /* GitHub: org the owner, proj empty */
	char web[800];             /* the repository's page, also the address of its login */
} Site;
int  forge_site(const char *remote, Site *s);   /* 0; -1: neither site's */
#define GH_API "https://api.github.com/graphql"
#define AZ_API "https://dev.azure.com/%s/%s/_apis/"   /* of org and proj */
const char *forge_branch(const char *ref);      /* its name without "refs/heads/" */

/* Text with a face per byte.  bad: out of memory, the text is not whole. */
typedef struct { Str t, f; int bad; } Rich;
void put(Rich *o, int face, const char *s, size_t n);
void putz(Rich *o, int face, const char *s);
void put_mixed(Rich *o, const char *s, const char *face, size_t n);   /* a face for each byte */
void rich_free(Rich *o);

/* An answer: which question it was (the screen's own kind and id), the
   status, and its JSON (nt 0: it was not JSON).  text: plain text was asked for */
typedef struct { int kind; long long id; int code; Str s; Jtok *t; int nt, text; } Doc;

/* The questions of one curl run: the config's url lines and what each
   answer is.  A question with a body has a run of its own, and so has one
   to the local git: its cfg is the script and git arguments, each NUL-ended. */
enum { NRUN = 3, NASK = 64 };
struct Page;
typedef struct {
	Str cfg, out, err;
	struct { int kind; long long id; int text; } q[NASK];
	int n, pid, git;
} Ask;
struct Editor;

typedef struct Screen {
	const char *name;          /* in the status line */
	/* Asks what round (from 0) needs with page_ask, page_text_ask and
	   page_git; asking nothing ends the reading and the page is shown.  The
	   answers so far are in p->doc. */
	void (*ask)(struct Page *p, int round);
	/* the page's lines, w columns wide, in v's open root section; called
	   again for another width and by page_redraw */
	void (*view)(struct Page *p, View *v, int w);
	/* the second window's lines for v's section i; NULL: no preview */
	void (*preview)(struct Page *p, const View *v, int i, View *out, int w);
	/* the page in the browser of section i, into o */
	void (*url)(struct Page *p, const View *v, int i, Str *o);
	/* a key page.c does not take itself (Enter included): 1 taken */
	int  (*key)(struct Editor *e, struct Page *p, View *v, int i, int k);
	const char *(*hint)(struct Page *p, const View *v, int i);   /* the keys that work on section i */
	void (*free)(struct Page *p);                                /* data; NULL: it has none */
} Screen;
enum { S_INBOX, S_PR, S_STORY, S_BUILD, S_LOG, NSCREEN };
extern const Screen *const forge_screens[NSCREEN];   /* NULL: not built yet, Enter opens the browser */
extern const Screen inbox_screen, pr_screen, story_screen, build_screen, log_screen;

typedef struct Page {
	const Screen *s;
	Site site;
	long long id, sub;         /* the pull request, story or build; the inbox 0.  sub: a part of it, a build's log */
	int every;                 /* the view sets it when the answers say: read again after so many seconds while in a window; 0 never */
	long now;                  /* the time ages count from */
	char branch[256];          /* the local branch, "" when detached */
	char me[128];              /* the site's name for you: GitHub's login, Azure DevOps' id; the screen reads it */
	Doc *doc; int ndoc;
	int more;                  /* the questions left out: a round had too many */
	Rich r;                    /* the line being made */
	Str tmp;                   /* page_str's */
	void *data;                /* the screen's own */
	/* page.c's */
	struct Repo *repo;
	uintptr_t no;              /* its number: no other page has or had it */
	char mark[17];             /* what no answer can know, in the mark curl writes after each */
	Ask run[NRUN], send;
	void (*then)(struct Editor *e, struct Page *p, const Doc *d);
	int again;                 /* read again once the answer to send is in */
	int renew;                 /* of send: 1 Git is asked for a new login, 2 sent again with it */
	int round, left, w;        /* round -1: git is asked for the login */
	size_t at;                 /* the line the preview and the hints are for, + 1 */
	int told;                  /* what became of a change is on the message line: it stays until the cursor moves */
	int fresh;                 /* the login was asked for this reading */
} Page;

/* A question of kind and id: a GET of the url, or with body a POST of that
   JSON.  The answer comes as a Doc, whatever its status. */
void page_ask(Page *p, int kind, long long id, const char *body, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
/* The same GET, whose answer is plain text (a log): page_raw's */
void page_text_ask(Page *p, int kind, long long id, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
/* A question to the local git: git's own shell runs script with the
   arguments up to NULL, one at least, as $1, $2, ... (what a site names is
   never part of the script).  Never the login, nor a question on the
   terminal.  The answer is page_raw's: what it wrote, or with a failure
   what page_failed shows, git's own words. */
void page_git(Page *p, int kind, long long id, const char *script, ...) __attribute__((sentinel));
int  page_quoted(Str *o, const char *s);   /* s inside the quotes of curl's config; 0 ok */
/* one request as curl's config; method NULL: GET, or POST with a body */
int  page_request(Str *o, const char *method, const char *type, const char *body, const char *fmt, va_list ap);
int  page_no_login(int code);              /* a status that says the site did not take the login */
/* a run's output (each answer, then "\x1e", p->mark, its status in three digits and "\n") into docs */
int  page_answers(Page *p, const Ask *a);
Doc *page_doc(const Page *p, int kind, long long id);   /* the answer if it came with status 2xx as JSON, else NULL */
const Doc *page_raw(const Page *p, int kind, long long id);   /* the same for plain text: its s */
/* the value at a path in value o: "a.b.0.c" (a number: an array's element); -1 none */
int  doc_at(const Doc *d, int o, const char *path);
/* value i as text: "" when none; control characters but '\n' are blanks.  Valid until the next call */
const char *page_str(Page *p, const Doc *d, int i);
/* the same, HTML's tags and entities taken out (Azure DevOps' long texts) */
const char *page_html(Page *p, const Doc *d, int i);
long long page_id(Page *p, const Doc *d, int i);  /* a number too large for json_int, as GitHub's runs have; -1 none */
long page_time(Page *p, const Doc *d, int i);      /* "2026-12-24T10:39:00Z" as seconds since 1970; 0 none */
void put_ago(Page *p, Rich *o, int face, long at); /* "2 days" */
/* p->r as v's next line, and empty again */
void page_line(Page *p, View *v);
void page_right(Page *p, const char *text, const char *face, size_t n, int w);   /* n bytes at the right end of a w wide line */
/* text wrapped at w columns, a line for each '\n' of it */
void page_text(Page *p, View *v, int face, const char *s, int w);
/* a section's heading, with its count after it when n >= 0 */
void page_heading(Page *p, View *v, const char *name, int n);
/* why d is no answer to use, as one line, the site's own words when it gave any; NULL: it is one.  Valid until the next call */
const char *page_why(Page *p, const Doc *d);
/* what could not be read and why, a line each: the last lines of a page */
void page_failed(Page *p, View *v, const char *(*what)(int kind));
void page_free(Page *p);

/* the marks: a build or a condition passed, running, waiting, failed */
enum { M_NONE, M_OK, M_RUN, M_WAIT, M_BAD };
void put_mark(Rich *o, int mark);   /* the mark and a blank */
int  gh_mark(const char *state);    /* of GitHub's check, conclusion or status; "" none */
int  page_worse(int a, int b);      /* the mark of two builds together */
int  az_build(Page *p, const Doc *d, int b);   /* the mark of Azure DevOps' build b */
int  az_me(Page *p, const Doc *d, int who);   /* the person who is you */
int  az_field(const Doc *d, int item, const char *name);   /* a field ("System.Title") of a work item */
/* What a work item's state means to its project, by the answer types to
   wit/workitemtypes (NULL: M_RUN): M_WAIT not started, M_RUN, M_OK done,
   M_NONE removed */
int  az_state(Page *p, const Doc *types, const Doc *d, int item);

extern int page_second;            /* of Page.every, in ms */
/* page.c: the screen s of item id (and its part sub, or 0) in the current window */
struct Repo;
struct Page *page_here(struct Editor *e, const Screen *s);   /* screen s's page in the current window, NULL when it is another */
int  page_open(struct Editor *e, struct Repo *r, int s, long long id, long long sub);
/* git diff a b in the diff buffer (keys.c); names the site gave are never options */
void page_diff(struct Editor *e, struct Repo *r, const char *a, const char *b);
/* Enter on a diff line or file: its place in your own file (keys.c) */
void git_visit(struct Editor *e);
/* origin's ref as the local branch name, checked out (keys.c) */
void git_check_out(struct Repo *r, const char *ref, const char *name);
/* q, then yes once it is answered with y */
void page_confirm(struct Editor *e, struct Repo *r, void (*yes)(struct Editor *e, struct Repo *r, const char *a), const char *q);
/* Sends a change of the page on screen: method ("POST", "PATCH", "PUT",
   "DELETE") with body (JSON, NULL none) of content type type (NULL: JSON).
   then gets the answer whatever its status; code 0: none came, and the
   change may or may not have been made.  then may send the next one; pages
   are read again only by page_again, once nothing is sent.  One at a time,
   and none while the page is being read: -1, msg set. */
int  page_send(struct Editor *e, Page *p, void (*then)(struct Editor *e, Page *p, const Doc *d), const char *method, const char *type,
               const char *body, const char *fmt, ...) __attribute__((format(printf, 7, 8)));
int  page_busy(struct Editor *e, const Page *p);   /* 1: page_send would refuse now, msg says why */
/* A text to write, in a window below: ZZ gives it to then, ZQ drops it, both
   coming back to p's window.  It is a file of the repository's .git named
   after name ("comment-405"), so a text that was not finished or not sent is
   there again the next time; start is what a new one holds.  then's screen
   takes it away with page_draft_done once the site has it.  0; -1: msg set. */
int  page_write(struct Editor *e, Page *p, const char *name, const char *start, void (*then)(struct Editor *e, Page *p, const char *text));
void page_draft_done(Page *p, const char *name);
void page_redraw(struct Editor *e, Page *p);       /* view again, nothing asked: the screen's own data changed */
void page_again(struct Editor *e, Page *p);        /* g r: read the page again */
#endif
