#include "unwind.h"
#include "le.h"
#include "dwarf.h"
#include <stdlib.h>
#include <stdio.h>
static unsigned char seen_cfa[256], seen_expr[256], seen_enc[256], seen_aug[256], seen_how[8], seen_misc[8];
__attribute__((destructor)) static void seen_dump(void) {
	const char *n[] = {"cfa", "expr", "enc", "aug", "how", "misc"}; unsigned char *t[] = {seen_cfa, seen_expr, seen_enc, seen_aug, seen_how, seen_misc}; int k[] = {256, 256, 256, 256, 8, 8};
	for (int i = 0; i < 6; i++) { fprintf(stderr, "seen %s:", n[i]); for (int j = 0; j < k[i]; j++) if (t[i][j]) fprintf(stderr, " %x", j); fprintf(stderr, "\n"); }
}

enum { RSP = 4, CHAINED = 4 };
enum { PUSH_NONVOL, ALLOC_LARGE, ALLOC_SMALL, SET_FPREG, SAVE_NONVOL, SAVE_NONVOL_FAR, EPILOG, SPARE, SAVE_XMM128, SAVE_XMM128_FAR, PUSH_MACHFRAME };

static bool pop(TargetRead *read, Target *t, TargetRegs *r, uint64_t *into)
{
	bool ok = read(t, r->gp[RSP], into, 8);
	r->gp[RSP] += 8;
	return ok;
}

/* ---- Linux: the call frame information of .eh_frame (DWARF's, as gdb's dwarf2/frame.c reads it) ---- */

/* A pointer of encoding enc (DW_EH_PE_*: its size and sign, absolute or from where it lies) at r, whose span
   lies at address at in the target. Other bases (data, text, function) are not used in .eh_frame's entries. */
static uint64_t eh_ptr(DwRead *r, uint8_t enc, uint64_t at)
{
	static const uint8_t size[16] = {8, 0, 2, 4, 8, 0, 0, 0, 0, 0, 2, 4, 8};
	uint64_t here = at + r->at, v; seen_enc[enc] = 1;
	if ((enc & 15) == 1 || (enc & 15) == 9) v = (enc & 15) == 1 ? dw_uleb(r) : (uint64_t)dw_sleb(r);
	else if (size[enc & 15]) v = dw_u(r, size[enc & 15]), v = (enc & 8) && size[enc & 15] < 8 ? (uint64_t)((int64_t)(v << (64 - 8 * size[enc & 15])) >> (64 - 8 * size[enc & 15])) : v;
	else return r->bad = true, 0;
	if ((enc & 0x70) > 0x10) r->bad = true;
	return (enc & 0x70) == 0x10 ? here + v : v;
}

/* A common information entry: how its entries' codes count, and its initial instructions */
typedef struct { uint64_t code_align, ra; int64_t data_align; uint8_t enc; bool z; DwSpan init; } Cie;

/* The entry (CIE or FDE) at offset at of .eh_frame: its body, and its id (0 for a CIE). False past the last. */
static bool eh_entry(const UnwindModule *m, uint64_t at, DwRead *body, uint32_t *id)
{
	DwRead r = {{m->eh, m->eh_n}, at, false};
	uint64_t n = dw_u(&r, 4);
	if (!n || n == 0xffffffff || r.bad || n > m->eh_n - r.at) return false;   /* 64-bit lengths are not read (no x86-64 linker writes them) */
	*body = (DwRead){{m->eh + r.at, n}, 0, false};
	return *id = (uint32_t)dw_u(body, 4), true;
}

/* The CIE that the FDE whose id field lies at offset at, with that id, points back to */
static bool cie(const UnwindModule *m, uint64_t at, uint32_t id, Cie *c)
{
	DwRead r;
	uint32_t zero;
	if (id > at || !eh_entry(m, at - id, &r, &zero) || zero) return false;
	uint64_t version = dw_u(&r, 1), end = 0;
	if (version != 1 && version != 3) return false;   /* 4 has more fields; no x86-64 linker writes it in .eh_frame */
	DwSpan aug = dw_cstr(&r);
	*c = (Cie){.code_align = dw_uleb(&r), .data_align = dw_sleb(&r)};
	c->ra = version == 1 ? dw_u(&r, 1) : dw_uleb(&r);
	if (version == 3) seen_misc[0] = 1;
	for (uint64_t i = 0; i < aug.n && !r.bad; i += 1) { seen_aug[aug.p[i]] = 1;
		if (aug.p[i] == 'z') c->z = true, end = dw_uleb(&r), end += r.at;
		else if (aug.p[i] == 'R') c->enc = (uint8_t)dw_u(&r, 1);
		else if (aug.p[i] == 'P') eh_ptr(&r, (uint8_t)dw_u(&r, 1) & 0x7f, 0);   /* the personality routine: skipped */
		else if (aug.p[i] == 'L') dw_u(&r, 1);   /* the LSDA's encoding: the FDE's augmentation data, which 'z' skips */
		else if (aug.p[i] != 'S' && !c->z) return false; }
	if (c->z) r.at = end;
	c->init = (DwSpan){r.s.p + r.at, r.at <= r.s.n ? r.s.n - r.at : 0};
	return !r.bad && r.at <= r.s.n;
}

static int by_begin(const void *a, const void *b) { return le32(a) < le32(b) ? -1 : le32(a) > le32(b); }

/* Reads .eh_frame (n bytes at eh: as far as its segment goes, the terminator inside) and makes m's table of FDEs as
   the Windows one (begin, end, the FDE's offset; from the module's base), sorted. Without it, no FDE is found. */
static void cfi_table(TargetRead *read, Target *t, UnwindModule *m, uint64_t eh, uint64_t n)
{
	uint32_t count = 0, id;
	if (n > 1u << 30 || !(m->table = malloc(12 * (n / 16) + n))) return;   /* an FDE has 16 bytes at least */
	uint8_t *bytes = m->table + 12 * (n / 16);
	if (!read(t, eh, bytes, (uint32_t)n)) { free(m->table), m->table = 0; return; }
	m->eh = bytes, m->eh_n = n;
	DwRead r;
	Cie c;
	for (uint64_t at = 0; eh_entry(m, at, &r, &id); at += 4 + r.s.n) {
		if (!id || !cie(m, at + 4, id, &c)) continue;
		uint64_t begin = eh_ptr(&r, c.enc, eh + at + 4), size = eh_ptr(&r, c.enc & 15, 0);
		if (r.bad || begin < m->base || begin - m->base + size > UINT32_MAX || !size) continue;
		uint8_t *e = m->table + 12 * count++;
		uint32_t w[3] = {(uint32_t)(begin - m->base), (uint32_t)(begin - m->base + size), (uint32_t)at};
		memcpy(e, w, 12);
	}
	qsort(m->table, count, 12, by_begin);
	m->count = count;
}

bool unwind_module(TargetRead *read, Target *t, uint64_t base, UnwindModule *m)
{
	uint8_t dos[0x40], pe[24 + 144];   /* signature, file header, and the optional header as far as the exception table's entry */
	*m = (UnwindModule){.base = base};
	if (read(t, base, dos, sizeof dos) && !memcmp(dos, "\177ELF\2", 5)) {   /* Linux: its loaded segments, from where the first has the file's start */
		uint64_t lo = 1, hi = 0, hdr = 0, eh = 0, n = 0;
		for (int pass = 0; pass < 2; pass += 1) {   /* the second finds the segment that holds .eh_frame, which the first found */
			for (uint16_t i = 0; i < le16(dos + 0x38); i += 1) {
				if (!read(t, base + le64(dos + 0x20) + i * (uint64_t)le16(dos + 0x36), pe, 56)) return false;
				uint64_t at = le64(pe + 16) - lo + base, end = at + le64(pe + 32);
				if (pass) { if (le32(pe) == 1 && eh >= at && eh < end) n = end - eh; continue; }
				if (le32(pe) == 0x6474e550) hdr = le64(pe + 16);   /* PT_GNU_EH_FRAME: .eh_frame_hdr, which says where .eh_frame is */
				if (le32(pe) != 1) continue;   /* PT_LOAD */
				if (lo > hi) lo = le64(pe + 16) - le64(pe + 8);
				if (le64(pe + 16) + le64(pe + 40) > hi) hi = le64(pe + 16) + le64(pe + 40);
			}
			DwRead r = {{pe + 4, 8}, 0, false};
			if (!pass && hdr && read(t, hdr - lo + base, pe, 12) && pe[0] == 1) eh = eh_ptr(&r, pe[1], hdr - lo + base + 4);
		}
		m->size = hi - lo, m->elf = true;
		if (n) cfi_table(read, t, m, eh, n);
		return lo <= hi;
	}
	if (!read(t, base, dos, sizeof dos) || le16(dos) != 0x5a4d || !read(t, base + le32(dos + 0x3c), pe, sizeof pe) || le32(pe) != 0x4550 || le16(pe + 24) != 0x20b) return false;
	m->size = le32(pe + 24 + 56), m->count = le32(pe + 24 + 112 + 3 * 8 + 4) / 12;
	if (!m->count) return true;
	if (!(m->table = malloc(12 * (size_t)m->count))) abort();
	if (read(t, base + le32(pe + 24 + 112 + 3 * 8), m->table, 12 * m->count)) return true;
	free(m->table), m->table = 0, m->count = 0;
	return false;
}

/* The table entry (begin, end, unwind info; offsets from the module's base) that holds off: the last that begins at or before it. */
static const uint8_t *entry_at(const UnwindModule *m, uint64_t off)
{
	uint32_t lo = 0, hi = m->count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		if (le32(m->table + 12 * mid) <= off) lo = mid + 1;
		else hi = mid;
	}
	return lo && off < le32(m->table + 12 * (lo - 1) + 4) ? m->table + 12 * (lo - 1) : 0;
}

/* How many slots follow the unwind code c (the system's table: an epilogue code counts as a pair). */
static uint32_t slots_after(const uint8_t *c)
{
	static const uint8_t extra[16] = {[ALLOC_LARGE] = 1, [SAVE_NONVOL] = 1, [SAVE_NONVOL_FAR] = 2, [EPILOG] = 1, [SPARE] = 2, [SAVE_XMM128] = 1, [SAVE_XMM128_FAR] = 2};
	return extra[c[1] & 15] + ((c[1] & 15) == ALLOC_LARGE && c[1] >> 4);
}

/* Where the function begins that the entry e is a part of: the entry at the end of e's chain (LookupPrimaryFunctionEntry). */
static uint32_t primary(TargetRead *read, Target *t, const UnwindModule *m, const uint8_t *e)
{
	uint8_t info[4], chain[12];
	for (uint32_t depth = 0; depth < 32; depth += 1, e = chain) {
		uint64_t at = m->base + le32(e + 8);
		if (!read(t, at, info, 4) || !(info[0] >> 3 & CHAINED) || !read(t, at + 4 + 2 * (info[2] + (info[2] & 1u)), chain, 12)) break;
	}
	return le32(e);
}

/* An interrupt's frame at sp: the registers at the interrupt, no return address. */
static bool machine_frame(TargetRead *read, Target *t, TargetRegs *regs, uint64_t sp)
{
	return read(t, sp, &regs->rip, 8) && read(t, sp + 24, &regs->gp[RSP], 8);
}

/* Unwind info of version 1 does not describe epilogues, so the instructions at rip are read: an epilogue is
   (add rsp, n | lea rsp, [frame register + n])? (pop register)* then ret or a jump that leaves the function.
   If rip stands in one, runs it up to the ret. e: the entry that holds rip, with these flags and frame register. */
static bool epilogue(TargetRead *read, Target *t, const UnwindModule *m, const uint8_t *e, uint32_t flags, uint32_t frame_reg, TargetRegs *regs)
{
	uint8_t c[32] = {0};
	uint32_t at = 0, got = sizeof c;
	while (got && !read(t, regs->rip, c, got)) got -= 1;   /* the code may end before 32 bytes do */
	TargetRegs r = *regs;
	bool wide = c[1] == 0x81 || (c[2] & 0xf8) == 0xa0;
	uint64_t n = wide ? (uint64_t)(int32_t)le32(c + 3) : (uint64_t)(int8_t)c[3];
	uint32_t fp = (c[0] & 1u) << 3 | (c[2] & 7u);
	if (c[0] == 0x48 && (c[1] == 0x83 || c[1] == 0x81) && c[2] == 0xc4) r.gp[RSP] += n, at = wide ? 7 : 4;
	else if ((c[0] & 0xfe) == 0x48 && c[1] == 0x8d && fp && fp == frame_reg && ((c[2] & 0xf8) == 0x60 || wide)) r.gp[RSP] = r.gp[fp] + n, at = wide ? 7 : 4;
	for (;;) {
		uint32_t rex = (c[at] & 0xf0) == 0x40;
		if (at + rex >= 24 || (c[at + rex] & 0xf8) != 0x58) break;
		if (!pop(read, t, &r, &r.gp[(rex ? (c[at] & 1u) << 3 : 0) | (c[at + rex] & 7u)])) return false;
		at += rex + 1;
	}
	at += c[at] == 0xf2;   /* a prefix compilers put before a ret or jmp; it changes nothing here */
	/* a jump ends the function when it goes to its start, or out of this entry to what is not another part of the same
     function (SameFunction); when it goes through the import table; or when the compiler marked it with a REX.W
     prefix it does not need (the mark that tells it from a switch) */
	uint64_t next = regs->rip - m->base + at, to = c[at] == 0xeb ? next + 2 + (uint64_t)(int8_t)c[at + 1] : next + 5 + (uint64_t)(int32_t)le32(c + at + 1);
	bool out = c[at] == 0xc3 || c[at] == 0xc2 || (c[at] == 0xf3 && c[at + 1] == 0xc3)
					|| (c[at] == 0xff && c[at + 1] == 0x25) || ((c[at] & 0xf8) == 0x48 && c[at + 1] == 0xff && (c[at + 2] & 0x38) == 0x20);
	if (!out && (c[at] == 0xeb || c[at] == 0xe9)) {
		const uint8_t *target = entry_at(m, to);
		uint32_t begin = primary(read, t, m, e);
		out = to < le32(e) || to >= le32(e + 4) ? !target || primary(read, t, m, target) != begin || to == begin : to == le32(e) && !(flags & CHAINED);
	}
	if (out && at < got) *regs = r;
	return out && at < got;
}

/* A register's rule in a row of the CFA table: how to find the caller's value (DW_CFA_*) */
enum { SAME, AT, VALUE, REG, AT_EXPR, VALUE_EXPR };   /* unchanged (or undefined), at CFA + n, CFA + n, register n, at the expression's address, the expression's value */
typedef struct { uint8_t how; int64_t n; DwSpan expr; } Rule;
typedef struct { Rule reg[17]; uint64_t cfa_reg; int64_t cfa_off; DwSpan cfa_expr; } Row;   /* cfa_expr.p: the CFA is the expression's value */

/* DWARF's x86-64 register numbers (rax, rdx, rcx, rbx, rsi, rdi, rbp, rsp, r8 to r15) as TargetRegs' */
static const uint8_t gp_of[16] = {0, 2, 1, 3, 6, 7, 5, 4, 8, 9, 10, 11, 12, 13, 14, 15};

/* v times the data alignment factor, as the instructions scale offsets (wrapping, as the address arithmetic does) */
static int64_t scaled(uint64_t v, const Cie *c) { return (int64_t)(v * (uint64_t)c->data_align); }

/* Runs the CFA instructions at r from code address loc up to pc: the row in force at pc. init: the CIE's row, for
   DW_CFA_restore. False on an instruction not known (set_loc among them: compilers do not write it in .eh_frame). */
static bool cfa_run(DwRead *r, const Cie *c, uint64_t loc, uint64_t pc, Row *row, const Row *init)
{
	Row kept[8];
	unsigned depth = 0;
	while (r->at < r->s.n && !r->bad) {
		uint64_t op = dw_u(r, 1), reg = op & 0x3f, delta = 0; seen_cfa[op >= 0x40 ? op & 0xc0 : op] = 1;
		Rule rule = {SAME, 0, {0}};
		bool set = true;
		if (op >> 6 == 1) delta = reg, set = false;   /* advance_loc */
		else if (op >> 6 == 2) rule = (Rule){AT, scaled(dw_uleb(r), c), {0}};   /* offset */
		else if (op >> 6 == 3) rule = reg < 17 ? init->reg[reg] : rule;   /* restore */
		else if (op == 0x02 || op == 0x03 || op == 0x04) delta = dw_u(r, op == 0x02 ? 1 : op == 0x03 ? 2 : 4), set = false;
		else {
			reg = (op >= 0x05 && op <= 0x0d && op != 0x0a && op != 0x0b) || (op >= 0x10 && op <= 0x16 && op != 0x13) || op == 0x2f ? dw_uleb(r) : 0;   /* the instructions that name a register first */
			if (op == 0x05 || op == 0x14) rule = (Rule){op == 0x05 ? AT : VALUE, scaled(dw_uleb(r), c), {0}};   /* offset_extended, val_offset */
			else if (op == 0x11 || op == 0x15) rule = (Rule){op == 0x11 ? AT : VALUE, scaled((uint64_t)dw_sleb(r), c), {0}};   /* the same, _sf */
			else if (op == 0x2f) rule = (Rule){AT, scaled(0 - dw_uleb(r), c), {0}};   /* GNU_negative_offset_extended */
			else if (op == 0x06) rule = reg < 17 ? init->reg[reg] : rule;   /* restore_extended */
			else if (op == 0x07 || op == 0x08) rule = (Rule){SAME, 0, {0}};   /* undefined, same_value */
			else if (op == 0x09) rule = (Rule){REG, (int64_t)dw_uleb(r), {0}};   /* register */
			else if (op == 0x10 || op == 0x16) {   /* expression, val_expression */
				uint64_t n = dw_uleb(r);
				rule = (Rule){op == 0x10 ? AT_EXPR : VALUE_EXPR, 0, {r->s.p + r->at, n}};
				if (n > r->s.n - r->at) return false;
				r->at += n;
			} else {
				set = false;
				if (op == 0x0a && depth >= 2) seen_misc[2] = 1; if (op == 0x0a && depth < 8) kept[depth++] = *row;   /* remember_state */
				else if (op == 0x0b && depth) *row = kept[--depth];   /* restore_state */
				else if (op == 0x0c || op == 0x12) row->cfa_reg = reg, row->cfa_off = op == 0x0c ? (int64_t)dw_uleb(r) : scaled((uint64_t)dw_sleb(r), c), row->cfa_expr.p = 0;   /* def_cfa, _sf */
				else if (op == 0x0d) row->cfa_reg = reg, row->cfa_expr.p = 0;   /* def_cfa_register */
				else if (op == 0x0e) row->cfa_off = (int64_t)dw_uleb(r);   /* def_cfa_offset */
				else if (op == 0x13) row->cfa_off = scaled((uint64_t)dw_sleb(r), c);   /* def_cfa_offset_sf */
				else if (op == 0x0f) {   /* def_cfa_expression */
					uint64_t n = dw_uleb(r);
					if (n > r->s.n - r->at) return false;
					row->cfa_expr = (DwSpan){r->s.p + r->at, n}, r->at += n;
				} else if (op == 0x2e) dw_uleb(r);   /* GNU_args_size */
				else if (op != 0x00) return false;   /* nop; the rest are not x86-64's */
			}
		}
		if (delta && (loc += delta * c->code_align) > pc) return true;
		if (set && reg < 17) row->reg[reg] = rule;
	}
	return !r->bad;
}

/* A DWARF expression's value, the stack starting with push (the CFA, for a register's rule): the operations a
   linker's PLT entries and the C library's hand-written functions use */
static bool expr(TargetRead *read, Target *t, DwSpan e, const TargetRegs *regs, uint64_t push, bool pushed, uint64_t *v)
{
	uint64_t s[16];
	unsigned n = pushed;
	s[0] = push;
	DwRead r = {e, 0, false};
	while (r.at < e.n && !r.bad) {
		uint64_t op = dw_u(&r, 1); seen_expr[op & 255] = 1;
		if (n == 16) return false;
		if (op >= 0x30 && op <= 0x4f) s[n++] = op - 0x30;   /* lit */
		else if (op >= 0x70 && op <= 0x7f) s[n++] = regs->gp[gp_of[op - 0x70]] + (uint64_t)dw_sleb(&r);   /* breg 0 to 15 */
		else if (op == 0x80) s[n++] = regs->rip + (uint64_t)dw_sleb(&r);   /* breg16: the return address column, rip here */
		else if (op == 0x08 || op == 0x0a || op == 0x0c) s[n++] = dw_u(&r, op == 0x08 ? 1 : op == 0x0a ? 2 : 4);   /* const1u, 2u, 4u */
		else if (op == 0x11) s[n++] = (uint64_t)dw_sleb(&r);   /* consts */
		else if (op == 0x23 && n) s[n - 1] += dw_uleb(&r);   /* plus_uconst */
		else if (op == 0x06 && n) { if (!read(t, s[n - 1], &s[n - 1], 8)) return false; }   /* deref */
		else if (n >= 2 && (op == 0x1a || op == 0x1c || op == 0x21 || op == 0x22 || op == 0x24 || op == 0x25 || (op >= 0x29 && op <= 0x2e))) {
			uint64_t b = s[--n], a = s[n - 1];
			s[n - 1] = op == 0x1a ? a & b : op == 0x1c ? a - b : op == 0x21 ? a | b : op == 0x22 ? a + b : op == 0x24 ? (b < 64 ? a << b : 0) : op == 0x25 ? (b < 64 ? a >> b : 0)
			         : op == 0x29 ? a == b : op == 0x2a ? (int64_t)a >= (int64_t)b : op == 0x2b ? (int64_t)a > (int64_t)b : op == 0x2c ? (int64_t)a <= (int64_t)b : op == 0x2d ? (int64_t)a < (int64_t)b : a != b;
		} else return false;
	}
	return !r.bad && n && (*v = s[n - 1], true);
}

/* One step by the FDE that holds pc (rip, or rip - 1 in a caller: a call may be a function's last instruction) */
static bool cfi_step(TargetRead *read, Target *t, const UnwindModule *m, TargetRegs *regs, uint64_t pc, bool *found)
{
	const uint8_t *e = pc >= m->base ? entry_at(m, pc - m->base) : 0;
	DwRead f;
	uint32_t id;
	Cie c;
	if (!(*found = e && eh_entry(m, le32(e + 8), &f, &id) && cie(m, le32(e + 8) + 4, id, &c))) return false;
	eh_ptr(&f, c.enc, 0), eh_ptr(&f, c.enc & 15, 0);   /* the FDE's range, which the table has */
	if (c.z) f.at += dw_uleb(&f);
	Row init = {.cfa_reg = 7}, row;
	DwRead ci = {c.init, 0, false};
	uint64_t begin = m->base + le32(e);
	if (!cfa_run(&ci, &c, begin, UINT64_MAX, &init, &init)) return false;
	row = init;
	if (!cfa_run(&f, &c, begin, pc, &row, &init) || c.ra > 16 || row.cfa_reg > 15) return false;
	uint64_t cfa, v;
	if (row.cfa_expr.p) seen_misc[3] = 1;
	if (row.cfa_expr.p ? !expr(read, t, row.cfa_expr, regs, 0, false, &cfa) : (cfa = regs->gp[gp_of[row.cfa_reg]] + (uint64_t)row.cfa_off, false)) return false;
	TargetRegs was = *regs;
	regs->gp[RSP] = cfa;
	for (uint64_t i = 0; i < 17; i += 1) {
		const Rule *u = &row.reg[i];
		uint64_t *to = i == c.ra ? &regs->rip : i < 16 ? &regs->gp[gp_of[i]] : 0;
		if (!to || (u->how == SAME && i != c.ra)) continue; seen_how[u->how] = 1;
		if (u->how == SAME) { *to = 0; continue; }   /* the return address undefined: the outermost frame */
		if (u->how == AT_EXPR || u->how == VALUE_EXPR) { if (!expr(read, t, u->expr, &was, cfa, true, &v)) return false; }
		else v = u->how == REG ? (u->n < 16 ? was.gp[gp_of[u->n]] : u->n == 16 ? was.rip : 0) : cfa + (uint64_t)u->n;
		if ((u->how == AT || u->how == AT_EXPR) && !read(t, v, &v, 8)) return false;
		*to = v;
	}
	return true;
}

bool unwind_step(TargetRead *read, Target *t, const UnwindModule *m, TargetRegs *regs, bool caller)
{
	bool found = false, ok = m && m->elf && cfi_step(read, t, m, regs, regs->rip - caller, &found);
	if (found) return ok;
	if (m && m->elf) seen_misc[1] = 1, m = 0;   /* no FDE: a function that made no frame */
	const uint8_t *e = m && regs->rip >= m->base ? entry_at(m, regs->rip - m->base) : 0;
	uint8_t info[4 + 2 * 255 + 2 + 12], chain[12];
	uint64_t frame = 0;
	int64_t epi = -1;   /* how far rip stands in an epilogue that the unwind codes describe (version 2) */
	bool machine = false;
	for (uint32_t depth = 0; e && depth < 32; depth += 1) {   /* the entry, then the entries it is chained to */
		uint64_t at = m->base + le32(e + 8);
		uint32_t in = (uint32_t)(regs->rip - m->base) - le32(e);
		if (!read(t, at, info, 4)) return false;
		uint32_t count = info[2], frame_reg = info[3] & 15, flags = info[0] >> 3, slots = count + (count & 1);
		if (!read(t, at + 4, info + 4, 2 * slots + (flags & CHAINED ? 12 : 0))) return false;
		if (!depth) {
			/* where saved registers are counted from, for the chained entries too: the frame register once the prologue
         has set it, else the stack pointer as it is now */
			bool is_set = in >= info[1] || (flags & CHAINED);
			for (uint32_t i = 0; !is_set && i < count; i += 1 + slots_after(info + 4 + 2 * i)) is_set = (info[4 + 2 * i + 1] & 15) == SET_FPREG && in >= info[4 + 2 * i];
			frame = frame_reg && is_set ? regs->gp[frame_reg] - 16 * (uint64_t)(info[3] >> 4) : regs->gp[RSP];
			if ((info[0] & 7) < 2) { if (epilogue(read, t, m, e, flags, frame_reg, regs)) break; }
			else   /* version 2: the first codes say how long an epilogue is and how far before the entry's end each begins */
				for (uint32_t i = 0, size = info[4]; i < count && (info[5 + 2 * i] & 15) == EPILOG; i += 1) {
					uint32_t off = i ? info[4 + 2 * i] + 256u * (info[5 + 2 * i] >> 4) : size * (info[5] >> 4 & 1u);   /* the first: at the very end, if marked so */
					uint32_t past = in + le32(e) - (le32(e + 4) - off);
					if (past < size) epi = past;
				}
		}
		uint32_t i = 0;
		if (epi >= 0) {   /* the epilogue is the pushes undone, one byte of code each (two for r8 to r15): those rip has not yet passed */
			while (i < count && (info[5 + 2 * i] & 15) != PUSH_NONVOL && (info[5 + 2 * i] & 15) != PUSH_MACHFRAME) i += 1 + slots_after(info + 4 + 2 * i);
			if (i < count) {   /* else they are in the entry this one is chained to, or there are none */
				uint32_t done = 0;
				for (; i < count && (info[5 + 2 * i] & 15) == PUSH_NONVOL; done += 1 + (info[5 + 2 * i] >> 7), i += 1)
					if (done >= epi && !pop(read, t, regs, &regs->gp[info[5 + 2 * i] >> 4])) return false;
				if (i < count && info[5 + 2 * i] == ALLOC_SMALL) regs->gp[RSP] += done >= epi ? 8 : 0, i += 1;   /* a push of a register that need not be kept */
				if (i < count && (info[5 + 2 * i] & 15) == PUSH_MACHFRAME) return machine_frame(read, t, regs, regs->gp[RSP]);
				break;
			}
		}
		while (i < count) {
			const uint8_t *c = info + 4 + 2 * i;
			uint32_t op = c[1] & 15, x = c[1] >> 4, n = slots_after(c);
			if (i + 1 + n > count || op > PUSH_MACHFRAME) return false;
			uint64_t arg = n == 2 ? le32(c + 2) : n == 1 ? le16(c + 2) : 0;
			i += 1 + n;
			if (in < c[0]) continue;   /* the prologue has not come this far */
			if (op == PUSH_NONVOL) { if (!pop(read, t, regs, &regs->gp[x])) return false; }
			else if (op == ALLOC_LARGE) regs->gp[RSP] += n == 2 ? arg : 8 * arg;
			else if (op == ALLOC_SMALL) regs->gp[RSP] += 8 * x + 8;
			else if (op == SET_FPREG) regs->gp[RSP] = regs->gp[frame_reg] - 16 * (uint64_t)(info[3] >> 4);
			else if (op == SAVE_NONVOL || op == SAVE_NONVOL_FAR) { if (!read(t, frame + (n == 2 ? arg : 8 * arg), &regs->gp[x], 8)) return false; }
			else if (op == PUSH_MACHFRAME) { if (!machine_frame(read, t, regs, regs->gp[RSP] + (x ? 8 : 0))) return false; machine = true; }
		}
		if (!(flags & CHAINED)) break;
		memcpy(chain, info + 4 + 2 * slots, 12), e = chain;
	}
	return machine || pop(read, t, regs, &regs->rip);
}
