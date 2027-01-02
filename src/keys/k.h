/* Shared by the files of src/keys: a port of Neovim 0.12's normal mode
   (normal.c, ops.c, register.c, textobject.c, search.c, edit.c) onto the
   core's API.  Names follow Neovim's so a rule can be traced to its source.
   Lines are counted from 0; a position may sit on the end of line (col ==
   length), Neovim's NUL. */
#ifndef K_H
#define K_H
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"

/* coladd: screen cells past col, with 'virtualedit' block in a Visual
   block (Neovim's pos_T) */
typedef struct { long lnum, col, coladd; } Pos;

/* vim_strchr() for a key or code point: strchr() would take the low byte,
   so U+2200 would match the terminating NUL */
static inline int has(const char *s, int c) { return c > 0 && c < 0x80 && strchr(s, c); }
enum { FORWARD = 1, BACKWARD = -1 };
enum { MCHAR, MLINE, MBLOCK };
#define MAXCOL 0x7fffffffL   /* Neovim's (INT_MAX), so it fits a Windows long */

/* the editor keys_feed is working on (one at a time: Neovim's curwin) */
extern Editor *E;
#define W (E->win)
#define B (E->buf)

/* buf.c: lines, positions, edits */
long nlines(void);
const char *ml_get(long l);           /* NUL-terminated copy, valid for a few calls */
long ml_len(long l);
int  gchar(Pos p);                    /* code point at p, NUL at the end of line */
int  gchar_cursor(void);
int  clen(const char *s, long n, long i);   /* bytes of the character at s[i] */
long head(const char *s, long i);           /* start of the character holding s[i] */
int  composes(int c);
int  whitechar(const char *s, long n, long i);
int  inc(Pos *p);
int  dec(Pos *p);
int  incl(Pos *p);
int  decl(Pos *p);
int  inc_cursor(void);
int  dec_cursor(void);
int  lt(Pos a, Pos b);
int  eq(Pos a, Pos b);
Pos  cur(void);
Pos  pos_at(size_t a);              /* byte a of the text, the last line for one past them */
size_t pos_byte(Pos p);
void setcur(Pos p);
int virtual_active(void);
void getvvcol(Pos p, long *start, long *end);
long getviscol(void);
void coladvance_force(long want);
long vcol_of(long l, long col);       /* screen column where col starts */
long vcol_end(long l, long col);      /* last screen column of the char at col */
long col_of_vcol(long l, long v, int past_end);   /* coladvance's column */
void coladvance(long want);           /* MAXCOL for the end of line */
void beginline(int flags);
enum { BL_WHITE = 1, BL_SOL = 2, BL_FIX = 4 };
long get_indent(long l);
int  linewhite(long l);
int  lineempty(long l);
int  oneright(void);
int  oneleft(void);
int  has_folding(long l, long *a, long *b);
void fold_open_cursor(void);
int  cursor_down(long n);
int  cursor_up(long n);
void check_cursor_lnum(void);
void check_cursor(void);
void check_cursor_col(void);
void adjust_cursor_eol(void);
void update_curswant(void);
void validate_virtcol(void);
void curs_columns(void);
extern int set_curswant;
long re_line(long l, long z);   /* the first line of [l, z) where a match can start, else z */
int  replace_bytes(long l, long col, long ndel, const char *ins, long nins);
void replace_text(long l, long col, long ndel, const char *s, long n);   /* by core_put() */
int  append_lines(long after, const char *s, long n);   /* lines s (joined by '\n') below line after (-1: at the top) */
int  del_lines(long l, long n);
int  set_indent(long l, long cols);
int  u_save_cursor(void);             /* an undo step even if nothing changes; -1 E21 */
int  u_save(size_t a, size_t z);      /* one that saves lines [a, z) as they are; -1 E21 */
int  is_empty_buf(void);
void beep(void);                      /* beep_flush(): drops stuffed keys */
extern int beeped;

/* motion.c */
int  lisp(void);                     /* 'lisp': a Racket buffer */
int  go_buf(void);                   /* a Go buffer: tabs, go_indent() */
long sw(void);                       /* 'shiftwidth' and 'softtabstop' */
long put_white(char *b, long v, long to);   /* white space from screen column v to to, as 'expandtab' has it; its length */
long comment_leader(const char *s, long n, int space);   /* its comment leader */
int  cls_of(int c);
long get_lisp_indent(long l);
long go_indent(long l);
void fix_indent(void);                /* edit.c: 'lisp' or Go's 'indentexpr' indents the cursor line */
int  fwd_word(long count, int bigword, int eol);
int  bck_word(long count, int bigword, int stop);
int  end_word(long count, int bigword, int stop, int empty);
int  bckend_word(long count, int bigword, int eol);
int  findsent(int dir, long count);
int  findpar(int *pincl, int dir, long count, int what, int both);
int  startPS(long l, int para, int both);
int  findmatch(Pos *out, int initc);
int  findmatchlimit(Pos *out, int initc, int flags);
enum { FM_BACKWARD = 1, FM_FORWARD = 2, FM_BLOCKSTOP = 4, FM_SKIPCOMM = 8 };
int  searchc(int c, int dir, int t_cmd, long count, int repeat);
extern const char *p_mps;
extern int virtual_op, ins_at_eol;

/* operator and command state (normal.c) */
typedef struct {
	int op_type, regname, motion_type, motion_force;
	int use_reg_one, inclusive, end_adjusted, empty, is_visual, block_mode;
	Pos start, end, cursor_start;   /* cursor_start: where gq was typed */
	long line_count, start_vcol, end_vcol;
} Oparg;
enum { OP_NOP, OP_DELETE, OP_YANK, OP_CHANGE, OP_LSHIFT, OP_RSHIFT, OP_TILDE,
	OP_UPPER, OP_LOWER, OP_JOIN, OP_JOIN_NS, OP_REPLACE, OP_INSERT, OP_APPEND,
	OP_NR_ADD, OP_NR_SUB, OP_FORMAT, OP_COLON, OP_INDENT, OP_ZQ };

/* text objects (textobject.c); the Visual state they extend */
extern int VIsual_active, VIsual_mode, VIsual_reselect;
extern Pos VIsual;
void cmdline(int type, const char *range);   /* opens the command line holding range */
int  current_word(Oparg *oap, long count, int include, int bigword);
int  current_sent(Oparg *oap, long count, int include);
int  current_par(Oparg *oap, long count, int include);
int  current_block(Oparg *oap, long count, int include, int what, int other);
int  current_quote(Oparg *oap, long count, int include, int quotechar);

/* registers and operators (ops.c) */
typedef struct { char *s; long n; int type; long width; } Reg;
int  valid_yank_reg(int r, int writing);
Reg *get_reg(int r, int yank);
int  op_delete(Oparg *oap);
int  op_yank(Oparg *oap);
void op_clip(Oparg *oap);
void visual_clip(void);
int  op_change(Oparg *oap);
void op_shift(Oparg *oap, long amount);
void op_reindent(Oparg *oap);
void op_tilde(Oparg *oap);
void op_format(Oparg *oap);
int  page_done(int r);
void write_close(void);        /* keys.c: :x and ZZ */
int  is_ft(const char *ext);   /* the buffer's name ends in ext (".sql"): its file type */
void lsp_go(const char *method, const char *tag);   /* keys.c: what a language server says about the cursor (tools_locs); tag: C-]'s keyword */
#define IDENT_PAT ((long)sizeof E->cmd * 2 + 8)
long ident_pat(char buf[IDENT_PAT], int g, int c);   /* normal.c: the pattern * searches for, its column (-1 none) */
long find_ident(int str, long *z, int *ip);   /* normal.c: find_ident_at_pos(), the keyword's start (-1 none), its end *z (grn's default too) */
int  fmt_kind(void);
int  fmt_on(int save);   /* keys.c: fmt_kind when its formatter runs now (save: on :w), else 0 */
int  buf_format(size_t a, size_t z, int save);   /* the edit for bytes [a, z) (save: on :w), -1 with the message set */
void org_cycle(int dir);   /* cit (1), ciT (-1) on the entry under the cursor */
int  op_replace(Oparg *oap, int c);
void op_insert(Oparg *oap, long count1);
void op_addsub(Oparg *oap, long count1, int g_cmd);
int  do_join(long count, int insert_space, int use_formatoptions);
void do_put(int regname, int dir, long count, int flags);
enum { PUT_FIXINDENT = 1, PUT_CURSEND = 2, PUT_LINE = 4, PUT_LINE_SPLIT = 8, PUT_LINE_FORWARD = 16, PUT_BLOCK_INNER = 32 };
void block_prep(Oparg *oap, long l, int is_del, long *textcol, long *textlen,
                long *startspaces, long *endspaces, int *is_short, long *start_vcol, long *end_vcol);
void set_reg(int r, const char *s, long n, int type);
/* a growing byte buffer, kept NUL-terminated (ops.c) */
typedef struct { char *s; long n, cap; } Sbuf;
void bput(Sbuf *b, const char *s, long n);
int  map_case(int c, int up);   /* utf_toupper() (up) or utf_tolower() */

/* Vim's patterns (regex.c) */
int  re_compile(const char *pat, int icase, const char **msg);
int  re_exec(long l, long col, Pos *s, Pos *e, Pos *sub_s, Pos *sub_e);
void re_error(void);   /* the message for re_exec()'s -1: Interrupted after Ctrl-C, else E363 */
char *re_skip(char *p, int delim, int *all);
extern long long re_deadline;   /* loop_now() after which re_exec() gives up (-1), as at its step limit; 0: none */
int  re_hasnl(void);   /* RF_HASNL: the compiled pattern can match a line break */

/* search.c */
void changed(long l, long c);   /* buf.c: an operator's change began there (g;) */
int  search_select(long count, int fwd);   /* gn (fwd) and gN: 0 no match */
int  do_search(Oparg *oap, int dirc, const char *pat, long count, int rev, int mark, int *wrapped);
int  getmark(int c, Pos *p);   /* getmark(): the mark's place, else 0 after E20, E78 or E19 */
void opmarks(int get);            /* '[ and '] between the buffer and b_op_start, b_op_end */
extern Buf *op_buf;               /* the buffer they are of */
void setpcmark(void);   /* setpcmark(): before a jump */
void checkpcmark(void); /* checkpcmark(): after each command, an ex command too (nv_colon()) */
void search_reset(void);
enum { RE_SEARCH, RE_SUBST, RE_LAST };
int  search_regcomp(const char *pat, int save, int use, int ic, const char **msg);
const char *get_search_pat(void);
/* sub.c */
void ex_sub(long l1, long l2, int cmd, char *arg);
void sub_reset(void);
void mouse_reset(void);
extern int sub_asking;    /* the c flag waits for sub_key()'s key */
void sub_key(int k);
void search_recompile(void);
extern int no_smartcase;
extern int no_hlsearch;
enum { K_PAT = KEY_DEL + 0x100 };   /* the command line of / or ? was entered (normal.c) */

/* typeahead (keys.c) */
void stuff(const int *k, long n);        /* stuffReadbuff(): readbuf1 */
void stuff_redo(const int *k, long n);   /* readbuf2: "." and an insert's count */
void stuff_str(const char *s, long n);
void stuff_key(int k);
void stuff_num(long n);
void typebuf_ins(const int *k, long n);  /* an executed register */
int  stuff_empty(void);
extern int win_mode;                   /* CTRL-W SPC: each command is CTRL-W's until <Esc>, <BS> or : */
extern int key_stuffed, key_typed;      /* KeyStuffed, KeyTyped */

/* insert mode (edit.c) */
void edit_start(int cmdchar, long count);
void invoke_edit(int cmdchar, long count, int repl);
void edit_restart(int r);
void insert_check(int more);
void insert_key(int k, int pending);
int  literal(int *k, int *c, int first);
int  open_cmd(int dir);
extern Sbuf pasted;                  /* keys.c: the paste's text */
void paste_each(void (*add)(int));   /* the paste as keys, for "." and a macro */
void put_pasted(int dir, int flags); /* ops.c: nvim_put() of it, charwise */
void ins_char_bytes(const char *s, long n);
int  stuff_inserted(int c, long count, int no_esc);
long last_insert_keys(const int **k);
void set_last_insert(int c);
extern int restart_edit, arrow_used, did_ai_flag;
extern long old_indent;              /* open_line()'s second_line_indent */

/* normal.c */
void normal_key(int k);
void prep_redo(int regname, long num, int c1, int c2, int c3, int c4, int c5);
void redo_reset(void);
void redo_cancel(void);
void redo_append(int k);
void redo_add_keys(const int *k, long n);
void redo_add_str(const char *s);
void redo_num_append(long n);
long redo_get(const int **k);
void start_redo_ins(void);
void end_visual_mode(void);
void clearop(Oparg *oap);
/* the left button (mouse.c): 1 when the cursor moved */
int  do_mouse(Oparg *oap, int k);
/* the wheel (mouse.c): oap NULL in Insert mode; 1 when the current
   window's cursor moved */
int  do_mousescroll(Oparg *oap, int k);
static inline int is_wheel(int k) { int w = mouse_what(k); return w == KEY_WHEEL_UP || w == KEY_WHEEL_DOWN || w == KEY_WHEEL_LEFT || w == KEY_WHEEL_RIGHT; }
int  checkclearop(Oparg *oap);
long visual_last_line(void);
Pos visual_end(void);
void restart_insert(void);
int normal_pending(void);
void goto_tabpage(long n);
int normal_mappable(int drop);
/* a fresh session's registers, redo, last insert and last f/t (tests) */
void normal_reset(void), ops_reset(void), edit_reset(void), motion_reset(void);
extern int finish_op;
extern int redo_busy;
void redo_keep(int keep);   /* save (1) and restore (0) the redo buffers around a cascade */
void search_set(const char *pat, int dir);   /* setreg('/') and v:searchforward: '/' or '?' */

/* multiple cursors (mc.c) */
extern int mc_edit, mc_ran_reg, mc_anchor;
long mc_n(void);
void mc_Q(long count0);
void mc_clear(void);
void mc_restore(void);
int  mc_jump(int fwd, long count);
int  mc_next(void);
void mc_typed(int k, int start);
void mc_hold(int on);
void mc_clock_edge(void);
/* zq{motion}: the motion's keys, whether it searches or goes by lines, the
   bounds of its steps (b[1] past every line: to the buffer's end, around
   it with 'wrapscan'), a block's screen columns (block) */
typedef struct { int k[16], n, search, lines, block; long vc[2]; Pos b[2], at; } Zq;
void mc_zq(const Zq *q);
void mc_zq_steps(void);
extern int ww_right, keepjumps;   /* normal.c: 'whichwrap' l and <Right> (zq's first step), no jump */
long curswant(void);              /* W->want, MAXCOL after $ */
void search_keep(int keep);       /* save_search_patterns() (1) and restore_search_patterns() (0) */
int  ins_plain(void);
int  ins_waiting(void);
extern long change_count;
void ins_state(int save);
int mc_join(void);
int mc_ins_replaying(void);
void keys_run(const int *k, long n, int typed);   /* keys.c: a replay's keys, to their end, then out of Insert and Visual mode */
void regs_keep(int how);   /* ops.c: a cascade's registers */
extern int searchc_inclusive;

/* ops.c: the '[ and '] marks, registers, recording */
extern Pos b_op_start, b_op_end, b_op_start_orig;
extern Reg *put_override;
int  swapchar(int op_type, Pos *pos);
int  do_record(int c);
int  do_execreg(int regname);
int  insert_reg(int regname, int literally);
long reg_text(int regname, const char **s);
void record_key(int k);
long key_to_bytes(int k, char *b);
void set_last_cmdline(const char *s);
void change_done(void);
void insert_block_done(Pos insstart);
void buf_changed(void);
#endif
