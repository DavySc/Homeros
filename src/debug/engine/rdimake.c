#include "rdimake.h"
#include <stdlib.h>

/* ---- growing arrays ---- */

void *rm_add(Buf *b, uint64_t n)   /* n more zeroed bytes */
{
	if (b->n + n >= b->cap) {
		b->cap = (b->n + n) * 2 + 64;
		b->p = realloc(b->p, b->cap);
		if (!b->p) abort();
	}
	void *at = memset(b->p + b->n, 0, n);
	b->n += n;
	return at;
}

/* Everything that is sorted is a record of four numbers compared in order, so there is one
   comparison function. */
void rm_rec(Buf *b, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t k3)
{
	uint64_t *r = rm_add(b, 32);
	r[0] = k0, r[1] = k1, r[2] = k2, r[3] = k3;
}
int rm_cmp(const void *a, const void *b)
{
	const uint64_t *x = a, *y = b;
	for (int i = 0; i < 4; i += 1) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
	return 0;
}
/* a name map entry: `index` of a table is filed under a string; nothing is filed under the empty string */
void rm_named(Buf *pairs, uint64_t kind, uint32_t string, uint64_t index) { if (string) rm_rec(pairs, kind, string, index, 0); }
uint64_t *rm_sorted(Buf *b, uint64_t *count)
{
	*count = b->n / 32;
	if (*count) qsort(b->p, *count, 32, rm_cmp);
	return (uint64_t *)b->p;
}

/* ---- a set of byte strings numbered in order of arrival: the string table, the path tree's
   (parent, name) pairs and the source files are each one of these ---- */

uint32_t *rm_find(Names *m, const void *key, uint32_t len)   /* the key's slot, or the empty one it belongs in */
{
	uint32_t *slots = (uint32_t *)m->slots.p, *at = (uint32_t *)m->at.p;
	for (uint64_t n = m->slots.n / 4, i = rdi_hash(key, len) % n;; i = (i + 1) % n) {
		uint32_t e = slots[i] - 1;
		if (slots[i] == 0 || (at[e + 1] - at[e] == len && (len == 0 || memcmp(m->keys.p + at[e], key, len) == 0))) return slots + i;
	}
}

uint32_t rm_intern(Names *m, const void *key, uint32_t len)
{
	if (!m->at.n) rm_add(&m->at, 4), rm_add(&m->keys, 0);     /* keys.p is never null, even when every key is empty */
	uint32_t count = COUNT(m->at, uint32_t) - 1, *at = (uint32_t *)m->at.p;
	if (m->slots.n < (uint64_t)(count + 1) * 8) {       /* at most half full */
		uint64_t size = m->slots.n ? m->slots.n * 2 : 1024;
		m->slots.n = 0;
		rm_add(&m->slots, size);
		for (uint32_t e = 0; e < count; e += 1) *rm_find(m, m->keys.p + at[e], at[e + 1] - at[e]) = e + 1;
	}
	uint32_t *slot = rm_find(m, key, len);
	if (*slot) return *slot - 1;
	*slot = count + 1;
	if (len) memcpy(rm_add(&m->keys, len), key, len);
	*(uint32_t *)rm_add(&m->at, 4) = (uint32_t)m->keys.n;
	return count;
}

/* ---- paths, files, scopes, procedures ---- */

bool rm_slash(uint8_t c) { return c == '/' || c == '\\'; }

/* The path's node in the tree of path parts, made if new. Parts split at either slash, a
   leading '/' stays on the first part, "." stays and ".." goes up (rdim_bake_path_tree_insert;
   that function never returns for a path that starts with a backslash, this one skips it).
   A relative path starts from `node`. */
uint32_t rm_path(Out *o, uint32_t node, const uint8_t *p, uint32_t n)
{
	for (uint32_t i = 0; i < n;) {
		uint32_t start = i;
		if (rm_slash(p[i])) {
			i += 1;
			if (start > 0 || p[0] == '\\') continue;
		}
		while (i < n && !rm_slash(p[i])) i += 1;
		uint32_t len = i - start;
		const uint8_t *part = p + start;
		if (len == 1 && part[0] == '.') continue;
		if (len == 2 && part[0] == '.' && part[1] == '.' && node != 0) {
			node = ((RdiPathNode *)o->s[RDI_FILE_PATH_NODES].p)[node].parent;
			continue;
		}
		uint32_t key[2] = {node, rm_intern(&o->strings, part, len)};
		uint32_t child = rm_intern(&o->nodes, key, sizeof key);
		if (child == COUNT(o->s[RDI_FILE_PATH_NODES], RdiPathNode)) *(RdiPathNode *)rm_add(&o->s[RDI_FILE_PATH_NODES], sizeof(RdiPathNode)) = (RdiPathNode){.name = key[1], .parent = node};
		node = child;
	}
	return node;
}

/* the source file of a path's node, made if new; a file keeps the first checksum seen for it (kind: 1 MD5, 2 SHA1, 3 SHA256) */
uint32_t rm_file(Out *o, uint32_t node, uint8_t sum_kind, const uint8_t *sum, uint32_t sum_n)
{
	static const uint8_t sum_size[4] = {0, 16, 20, 32};
	static const int sum_section[4] = {0, RDI_MD5, RDI_SHA1, RDI_SHA256};
	uint32_t file = rm_intern(&o->files, &node, sizeof node);
	if (file == COUNT(o->s[RDI_SOURCE_FILES], RdiSourceFile)) {
		*(RdiSourceFile *)rm_add(&o->s[RDI_SOURCE_FILES], sizeof(RdiSourceFile)) = (RdiSourceFile){.path_node = node, .line_map = file};
		((RdiPathNode *)o->s[RDI_FILE_PATH_NODES].p)[node].source_file = file;
	}
	RdiSourceFile *f = (RdiSourceFile *)o->s[RDI_SOURCE_FILES].p + file;
	if (file != 0 && f->checksum_kind == 0 && sum_kind < 4 && sum_n != 0 && sum_n == sum_size[sum_kind]) {
		Buf *sums = &o->s[sum_section[sum_kind]];
		if (!sums->n) rm_add(sums, sum_n);                 /* index 0 is no checksum */
		f->checksum_kind = sum_kind;
		f->checksum = (uint32_t)(sums->n / sum_n);
		memcpy(rm_add(sums, sum_n), sum, sum_n);
	}
	return file;
}

uint64_t rm_pair(Buf *b, uint64_t first, uint64_t opl)
{
	uint64_t *v = rm_add(b, 16);
	v[0] = first, v[1] = opl;
	return b->n - 16;
}

/* a pair without an address or without bytes is dropped */
uint32_t rm_scope(Out *o, uint32_t proc, uint32_t parent, uint32_t inline_site, uint64_t start)
{
	Buf *v = &o->s[RDI_SCOPE_VOFFS];
	uint32_t idx = COUNT(o->s[RDI_SCOPES], RdiScope);
	uint64_t *p = (uint64_t *)v->p, kept = start / 8;
	for (uint64_t i = start / 8; i < v->n / 8; i += 2) {
		if (p[i] == 0 || p[i] >= p[i + 1]) continue;
		rm_rec(&o->scopes, p[i], ~p[i + 1], idx, 0);
		p[kept] = p[i], p[kept + 1] = p[i + 1], kept += 2;
	}
	v->n = kept * 8;
	*(RdiScope *)rm_add(&o->s[RDI_SCOPES], sizeof(RdiScope)) = (RdiScope){.proc = proc, .parent = parent, .voff_first = (uint32_t)(start / 8), .voff_opl = (uint32_t)kept, .inline_site = inline_site};
	return idx;
}

uint32_t rm_type(Out *o, RdiType y)
{
	*(RdiType *)rm_add(&o->s[RDI_TYPE_NODES], sizeof y) = y;
	return COUNT(o->s[RDI_TYPE_NODES], RdiType) - 1;
}

uint32_t rm_lines(Out *o, Buf *lines)
{
	uint64_t n, *l = rm_sorted(lines, &n);
	RdiLineTable t = {.voffs_base = COUNT(o->s[RDI_LINE_VOFFS], uint64_t), .lines_base = COUNT(o->s[RDI_LINE_LINES], RdiLine), .lines_count = (uint32_t)n};
	for (uint64_t i = 0; i < n; i += 1) {
		*(uint64_t *)rm_add(&o->s[RDI_LINE_VOFFS], 8) = l[4 * i];
		*(RdiLine *)rm_add(&o->s[RDI_LINE_LINES], sizeof(RdiLine)) = (RdiLine){(uint32_t)l[4 * i + 2], (uint32_t)l[4 * i + 3]};
	}
	*(uint64_t *)rm_add(&o->s[RDI_LINE_VOFFS], 8) = UINT64_MAX;   /* RAD's reader looks one past the last */
	*(RdiLineTable *)rm_add(&o->s[RDI_LINE_TABLES], sizeof t) = t;
	return COUNT(o->s[RDI_LINE_TABLES], RdiLineTable) - 1;
}

uint32_t rm_proc(Out *o, RdiSymbol y, uint64_t start)
{
	uint32_t idx = COUNT(o->s[RDI_PROCEDURES], RdiSymbol);
	y.root_scope = rm_scope(o, idx, 0, 0, start);
	*(RdiSymbol *)rm_add(&o->s[RDI_PROCEDURES], sizeof y) = y;
	rm_named(&o->pairs, RDI_NAMES_PROCEDURES, y.name, idx);
	rm_named(&o->pairs, RDI_NAMES_LINK_PROCEDURES, y.link_name, idx);
	return idx;
}

/* The location "at register + offset" (cv2r_location_from_addr_reg_off), or with `indirect`
   "at the address stored there": the register and a 16-bit offset in the location itself; a
   wider offset, or reg RM_CFA, the CFA (DWARF's frame base, DW_OP_call_frame_cfa), as bytecode
   (push the 8-byte register or the CFA, push the offset as 32 bits and widen it with its sign,
   add, [read 8 bytes], end) that the location names by its offset. */
uint64_t rm_reg_plus(Out *o, uint64_t reg, int32_t off, bool indirect)
{
	if (reg != RM_CFA && off >= INT16_MIN && off <= INT16_MAX) return (indirect ? 4ull : 3ull) << 56 | reg << 48 | (uint64_t)(uint16_t)off << 32;
	uint64_t at = o->s[RDI_LOCATION_BYTECODE].n;
	uint8_t code[] = {5, (uint8_t)reg, 8, 0, 0, 13, (uint8_t)off, (uint8_t)(off >> 8), (uint8_t)(off >> 16), (uint8_t)(off >> 24), 42, 32, 21, 0, 0, 4, 8, 0};
	uint32_t from = reg == RM_CFA ? 4 : 0, n = indirect ? 18 : 16;
	if (reg == RM_CFA) code[4] = 7;   /* the CFA (eval.c) in place of the register read */
	if (!indirect) code[15] = 0;
	memcpy(rm_add(&o->s[RDI_LOCATION_BYTECODE], n - from), code + from, n - from);
	return 1ull << 56 | at;
}

/* ---- the file ---- */

/* Puts each scope's locals together, in record order, and writes each local's location: none
   without a case; the case itself when it holds everywhere; else a set (kind 9: the count
   above bit 32, the first element below) of (first, end, location).
   RAD writes a lone case as the location itself whatever it covers, so a parameter that is in
   rcx for the first 4 bytes of an optimised function reads rcx all the way down; here a case
   that does not hold everywhere is always in a set. */
void rm_locals(Out *o)
{
	uint32_t n = COUNT(o->s[RDI_LOCALS], RdiSymbol), scopes = COUNT(o->s[RDI_SCOPES], RdiScope);
	RdiScope *s = (RdiScope *)o->s[RDI_SCOPES].p;
	RdiSymbol *all = (RdiSymbol *)o->s[RDI_LOCALS].p, *in = malloc((n + 1) * sizeof *in);
	const uint64_t *c = (const uint64_t *)o->cases.p;
	if (!in) abort();
	memcpy(in, all, n * sizeof *in);
	for (uint32_t i = 1; i < n; i += 1) s[in[i].container].local_count += 1;
	for (uint32_t i = 1, first = 1; i < scopes; first += s[i].local_count, i += 1) s[i].local_first = first;
	for (uint32_t i = 1; i < scopes; i += 1) s[i].local_count = 0;
	for (uint32_t i = 1; i < n; i += 1) {
		RdiSymbol *y = all + s[in[i].container].local_first + s[in[i].container].local_count++;
		uint64_t mine = 4 * (uint64_t)in[i].root_scope;   /* its first case, when it has any */
		*y = (RdiSymbol){.name = in[i].name, .flags = in[i].flags, .container_flags = 2, .container = in[i].container, .type = in[i].type, .location = in[i].location};   /* RDI_ContainerKind_Scope */
		if (in[i].link_name == 1 && c[mine] == 0 && c[mine + 1] == UINT64_MAX) y->location = c[mine + 2];
		else if (in[i].link_name != 0) y->location = 9ull << 56 | (uint64_t)in[i].link_name << 32 | COUNT(o->s[RDI_LOCATION_SETS], RdiLocationCase);
		for (uint32_t k = 0; y->location >> 56 == 9 && k < in[i].link_name; k += 1)
			*(RdiLocationCase *)rm_add(&o->s[RDI_LOCATION_SETS], sizeof(RdiLocationCase)) = (RdiLocationCase){c[mine + 4 * k], c[mine + 4 * k + 1], c[mine + 4 * k + 2]};
	}
	free(in);
}

/* Each record's children as a list in order of creation. A record is uint32s with its
   parent, first child and next sibling at 1, 2 and 3; records without a parent are not listed. */
static void link_children(Buf *table, uint64_t size)
{
	for (uint64_t k = table->n / size - 1; k > 0; k -= 1) {
		uint32_t *r = (uint32_t *)(table->p + k * size), *parent = (uint32_t *)(table->p + r[1] * size);
		if (r[1] != 0) r[3] = parent[2], parent[2] = (uint32_t)k;
	}
}

/* A vmap from ranges (first, ~end, index): at each offset the answer is the covering range
   that sorts last, so a range inside another wins. RAD's version of this loop
   (rdi_make_local.c, "bake vmaps") only drops the innermost range when it ends; when ranges
   overlap without nesting, one that ended earlier stays underneath and is written out later,
   out of order. Here everything that has ended is dropped at once, so keys only ascend. */
void rm_vmap(Buf *out, Buf *ranges)
{
	uint64_t n, *r = rm_sorted(ranges, &n), top = 0;
	uint64_t *stack = malloc((n + 1) * sizeof *stack);
	if (!stack) abort();
	for (uint64_t i = 0; i <= n; i += 1) {
		uint64_t start = i < n ? r[4 * i] : UINT64_MAX;
		for (int ended = 1; ended;) {
			ended = top > 0 && ~r[4 * stack[top - 1] + 1] <= start;
			uint64_t end = ended ? ~r[4 * stack[top - 1] + 1] : start;
			while (top > 0 && ~r[4 * stack[top - 1] + 1] <= end) top -= 1;
			if (!ended && i == n) break;
			if (!ended) stack[top++] = i;
			/* one entry per offset: a later answer at the same offset replaces the earlier */
			if (!out->n || LAST(*out, RdiVMap)->voff != end) rm_add(out, sizeof(RdiVMap));
			*LAST(*out, RdiVMap) = (RdiVMap){end, top ? r[4 * stack[top - 1] + 2] : 0};
		}
	}
	free(stack);
}

/* Name maps: for each kind, one node per distinct string holding the indices filed under it,
   in buckets by rdi_hash of the string. */
static void name_maps(Out *o)
{
	uint64_t n, *p = rm_sorted(&o->pairs, &n), strings[RDI_NAMES_KINDS] = {0};
	uint32_t *at = (uint32_t *)o->strings.at.p;
	for (uint64_t i = 0; i < n; i += 1) if (i == 0 || p[4 * i] != p[4 * i - 4] || p[4 * i + 1] != p[4 * i - 3]) strings[p[4 * i]] += 1;
	for (uint64_t i = 0; i < n; i += 1) {   /* now that the bucket counts are known: sort by kind, bucket, string, index */
		uint64_t s = p[4 * i + 1];
		p[4 * i + 3] = p[4 * i + 2], p[4 * i + 2] = s;
		p[4 * i + 1] = rdi_hash(o->strings.keys.p + at[s], at[s + 1] - at[s]) % strings[p[4 * i]];
	}
	p = rm_sorted(&o->pairs, &n);
	RdiNameMap *maps = rm_add(&o->s[RDI_NAME_MAPS], RDI_NAMES_KINDS * sizeof *maps);
	for (uint64_t i = 0, kind = 0; kind < RDI_NAMES_KINDS; kind += 1) {
		maps[kind] = (RdiNameMap){COUNT(o->s[RDI_NAME_MAP_BUCKETS], RdiBucket), COUNT(o->s[RDI_NAME_MAP_NODES], RdiNameNode), (uint32_t)strings[kind], (uint32_t)strings[kind]};
		RdiBucket *buckets = rm_add(&o->s[RDI_NAME_MAP_BUCKETS], strings[kind] * sizeof *buckets);
		for (uint32_t node = 0; i < n && p[4 * i] == kind; node += 1) {
			uint64_t first = i, bucket = p[4 * i + 1];
			while (i < n && p[4 * i] == kind && p[4 * i + 2] == p[4 * first + 2]) i += 1;
			if (buckets[bucket].node_count++ == 0) buckets[bucket].first_node = node;
			/* one index sits in the node, more are a run of indices */
			uint32_t count = (uint32_t)(i - first), match = count == 1 ? (uint32_t)p[4 * first + 3] : COUNT(o->s[RDI_INDEX_RUNS], uint32_t);
			for (uint64_t j = first; count > 1 && j < i; j += 1) *(uint32_t *)rm_add(&o->s[RDI_INDEX_RUNS], 4) = (uint32_t)p[4 * j + 3];
			*(RdiNameNode *)rm_add(&o->s[RDI_NAME_MAP_NODES], sizeof(RdiNameNode)) = (RdiNameNode){(uint32_t)p[4 * first + 2], count, match};
		}
	}
}

/* The path of a node as RAD normalises it: parts joined by '/', ASCII lower case
   (rdim_normalized_from_path). Its string index. */
static uint32_t normal_path(Out *o, uint32_t node, Buf *scratch)
{
	uint32_t depth = 0, *at = (uint32_t *)o->strings.at.p;
	const RdiPathNode *nodes = (const RdiPathNode *)o->s[RDI_FILE_PATH_NODES].p;
	for (uint32_t k = node; k != 0; k = nodes[k].parent) depth += 1;
	scratch->n = 0;
	for (uint32_t d = depth; d > 0; d -= 1) {
		uint32_t k = node;
		for (uint32_t up = 1; up < d; up += 1) k = nodes[k].parent;
		uint32_t len = at[nodes[k].name + 1] - at[nodes[k].name];
		uint8_t *to = rm_add(scratch, len + (d > 1));
		for (uint32_t i = 0; i < len; i += 1) {
			uint8_t c = o->strings.keys.p[at[nodes[k].name] + i];
			to[i] = c >= 'A' && c <= 'Z' ? c + 32 : c;
		}
		if (d > 1) to[len] = '/';
	}
	return rm_intern(&o->strings, scratch->p, (uint32_t)scratch->n);
}

/* A new output: index 0 of every table is the record that means "none". arch: RDI_Arch (1 x64) */
void rm_begin(Out *o, uint32_t arch)
{
	static const int tables[] = {RDI_BINARY_SECTIONS, RDI_FILE_PATH_NODES, RDI_SOURCE_FILES, RDI_LINE_TABLES, RDI_SOURCE_LINE_MAPS, RDI_UNITS, RDI_SCOPES, RDI_PROCEDURES, RDI_INLINE_SITES, RDI_TYPE_NODES, RDI_INDEX_RUNS, RDI_UDTS, RDI_MEMBERS, RDI_ENUM_MEMBERS, RDI_GLOBALS, RDI_THREAD_VARS, RDI_CONSTANTS, RDI_LOCALS, RDI_LOCATION_SETS};
	static const uint8_t table_size[] = {sizeof(RdiSection), sizeof(RdiPathNode), sizeof(RdiSourceFile), sizeof(RdiLineTable), sizeof(RdiSourceLineMap), sizeof(RdiUnit), sizeof(RdiScope), sizeof(RdiSymbol), sizeof(RdiInlineSite), sizeof(RdiType), 4, sizeof(RdiUdt), sizeof(RdiMember), sizeof(RdiEnumMember), sizeof(RdiSymbol), sizeof(RdiSymbol), sizeof(RdiSymbol), sizeof(RdiSymbol), sizeof(RdiLocationCase)};
	for (unsigned i = 0; i < sizeof tables / sizeof *tables; i += 1) rm_add(&o->s[tables[i]], table_size[i]);
	rm_intern(&o->strings, "", 0);
	rm_intern(&o->nodes, (uint32_t[2]){0, 0}, 8);
	rm_intern(&o->files, (uint32_t[1]){0}, 4);

	*(uint32_t *)rm_add(&o->s[RDI_TOP_LEVEL_INFO], 48) = arch;
}

/* The file, in a block the caller frees, from what o holds and maps: per line with code, (file, line, offset, 0). Frees o. */
uint8_t *rm_end(Out *o, Buf *maps, uint64_t *out_size)
{
	uint64_t n;
	rm_vmap(&o->s[RDI_SCOPE_VMAP], &o->scopes);
	rm_vmap(&o->s[RDI_GLOBAL_VMAP], &o->globals);
	rm_locals(o);
	for (uint32_t i = 1; i < COUNT(o->s[RDI_TYPE_NODES], RdiType); i += 1) {   /* every type with a name is found by it */
		const RdiType *y = (const RdiType *)o->s[RDI_TYPE_NODES].p + i;
		if (y->kind < 0x1000 || (y->kind >= 0x2000 && y->kind < 0xf000)) rm_named(&o->pairs, RDI_NAMES_TYPES, y->a, i);
	}
	link_children(&o->s[RDI_SCOPES], sizeof(RdiScope));

	/* per source file: its lines that have code, ascending, each with its offsets */
	uint64_t *r = rm_sorted(maps, &n);
	for (uint32_t file = 1; file < COUNT(o->s[RDI_SOURCE_FILES], RdiSourceFile); file += 1) rm_add(&o->s[RDI_SOURCE_LINE_MAPS], sizeof(RdiSourceLineMap));
	for (uint64_t i = 0; i < n; i += 1) {
		RdiSourceLineMap *map = (RdiSourceLineMap *)o->s[RDI_SOURCE_LINE_MAPS].p + r[4 * i];
		if (i == 0 || r[4 * i] != r[4 * i - 4]) {
			map->nums_base = COUNT(o->s[RDI_SOURCE_LINE_NUMS], uint32_t), map->voffs_base = COUNT(o->s[RDI_SOURCE_LINE_VOFFS], uint64_t);
			map->ranges_base = COUNT(o->s[RDI_SOURCE_LINE_RANGES], uint32_t);
			rm_add(&o->s[RDI_SOURCE_LINE_RANGES], 4);              /* line_count + 1 bounds; the first is 0 */
		}
		if (map->line_count == 0 || r[4 * i + 1] != r[4 * i - 3]) {
			*(uint32_t *)rm_add(&o->s[RDI_SOURCE_LINE_NUMS], 4) = (uint32_t)r[4 * i + 1];
			rm_add(&o->s[RDI_SOURCE_LINE_RANGES], 4);
			map->line_count += 1;
		}
		*(uint64_t *)rm_add(&o->s[RDI_SOURCE_LINE_VOFFS], 8) = r[4 * i + 2];
		*LAST(o->s[RDI_SOURCE_LINE_RANGES], uint32_t) = ++map->voff_count;
	}

	link_children(&o->s[RDI_FILE_PATH_NODES], sizeof(RdiPathNode));
	/* each source file's normal path */
	for (uint32_t file = 1; file < COUNT(o->s[RDI_SOURCE_FILES], RdiSourceFile); file += 1) {
		uint32_t path = normal_path(o, ((RdiSourceFile *)o->s[RDI_SOURCE_FILES].p)[file].path_node, &o->scratch);
		((RdiSourceFile *)o->s[RDI_SOURCE_FILES].p)[file].path = path;
		rm_named(&o->pairs, RDI_NAMES_SOURCE_PATHS, path, file);
	}
	name_maps(o);
	o->s[RDI_STRING_DATA] = o->strings.keys, o->s[RDI_STRING_TABLE] = o->strings.at;

	/* the file: header, the table of sections, then each section at a multiple of 8 */
	Buf file = {0};
	struct { uint64_t magic; uint32_t version, sections_off, sections_count; } *h = rm_add(&file, 24);   /* RDI_Header */
	h->magic = 0x0000676264646172u, h->version = 23, h->sections_off = 24, h->sections_count = RDI_SECTIONS;
	rm_add(&file, RDI_SECTIONS * 32);
	for (int k = 0; k < RDI_SECTIONS; k += 1) {
		uint64_t *sec = (uint64_t *)(file.p + 24 + 32 * k);    /* encoding 0; offset; size; unpacked size */
		sec[1] = file.n, sec[2] = sec[3] = o->s[k].n;
		if (o->s[k].n) memcpy(rm_add(&file, (o->s[k].n + 7) / 8 * 8), o->s[k].p, o->s[k].n);
		free(o->s[k].p);
	}
	Buf *rest[] = {&o->strings.slots, &o->nodes.keys, &o->nodes.at, &o->nodes.slots, &o->files.keys, &o->files.at, &o->files.slots, &o->pairs, &o->scopes, &o->globals, &o->cases, maps,
	               &o->made, &o->scratch, &o->defined_id, &o->defined.keys, &o->defined.at, &o->defined.slots};
	for (unsigned i = 0; i < sizeof rest / sizeof *rest; i += 1) free(rest[i]->p);
	*out_size = file.n;
	return file.p;
}
