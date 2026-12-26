/* What the converter needs from an ELF file's DWARF (versions 2 to 5): its sections, its units and their
   entries, and its line programs. Everything read from the file is bounds-checked here: a read past the
   end of a section gives zeros and marks the reader bad, so callers get a whole record or stop. Not read
   (hypothesis: Davy's builds use neither): compressed sections (-gz) and split units (-gsplit-dwarf, .dwo files),
   so such a program has no debug info here. */
#ifndef DBG_DWARF_H
#define DBG_DWARF_H
#include <stdbool.h>
#include <stdint.h>

typedef struct { const uint8_t *p; uint64_t n; } DwSpan;
enum { DW_INFO, DW_ABBREV, DW_LINE, DW_LINE_STR, DW_STR, DW_STR_OFFSETS, DW_ADDR, DW_RNGLISTS, DW_RANGES, DW_EH_FRAME, DW_LOCLISTS, DW_LOC, DW_SECTIONS };
typedef struct {
	DwSpan s[DW_SECTIONS];
	uint64_t base;              /* the lowest address loaded (its first PT_LOAD): addresses less this are image offsets */
	uint64_t eh_frame;          /* .eh_frame's address (the unwinder reads it from the target) */
	uint16_t machine;           /* e_machine: 62 x86-64 */
} Dwarf;

/* False when data is not a 64-bit little-endian ELF file with .debug_info */
bool dwarf_open(Dwarf *d, const void *data, uint64_t size);

/* A cursor over a section: reads past its end give zeros and set bad */
typedef struct { DwSpan s; uint64_t at; bool bad; } DwRead;
uint64_t dw_u(DwRead *r, unsigned bytes);
uint64_t dw_uleb(DwRead *r);
/* DWARF's x86-64 register numbers 0 to 15 (rax rdx rcx rbx rsi rdi rbp rsp r8..r15) as TargetRegs.gp indices */
extern const uint8_t dw_gp[16];
int64_t dw_sleb(DwRead *r);
DwSpan dw_cstr(DwRead *r);   /* without its 0 */

/* A unit of .debug_info: what its entries' forms are read with */
typedef struct {
	const Dwarf *d;
	uint64_t at, end;           /* its header, and where the next unit starts */
	uint64_t entries;           /* its first entry */
	uint64_t abbrev;            /* its abbreviations in .debug_abbrev */
	uint64_t str_offsets, addr, rnglists, loclists;   /* DW_AT_str_offsets_base, addr_base, rnglists_base, loclists_base (DWARF 5) */
	uint64_t low;               /* its first entry's DW_AT_low_pc: where its ranges count from */
	uint16_t version;
	uint8_t addr_size, offset_size, kind;   /* kind: DW_UT_* (1 compile, 2 type, ...) */
	uint64_t *codes; uint32_t code_count;   /* abbreviation code - 1 -> its offset in .debug_abbrev */
} DwUnit;
/* The unit at *at (start at 0); moves *at to the next. False at the end or on a unit it cannot read.
   The unit's table of abbreviations is freed by dw_unit_free. */
bool dw_unit(const Dwarf *d, uint64_t *at, DwUnit *u);
void dw_unit_free(DwUnit *u);

/* An entry: tag 0 ends a list of children. Its attributes are read with dw_attr. */
typedef struct { uint64_t offset, tag, attrs, values; bool children; } DwDie;   /* attrs: in .debug_abbrev; values: in .debug_info */
/* The entry at *at (an offset in .debug_info); moves *at past it. False past the unit's end or on an
   abbreviation the unit does not have. */
bool dw_die(const DwUnit *u, uint64_t *at, DwDie *e);

/* An attribute's value. Form classes: an address (already resolved through .debug_addr), a constant
   (u, and s for a signed form), a reference (u: an offset in .debug_info), a string, a block or an
   expression (bytes), a section offset (u). */
enum { DW_NONE, DW_ADDRESS, DW_CONSTANT, DW_REFERENCE, DW_STRING, DW_BLOCK, DW_OFFSET, DW_FLAG, DW_LIST };
typedef struct { int cls; uint64_t u; int64_t s; DwSpan bytes; uint64_t form; } DwValue;
/* The value of attribute `name` of e; cls DW_NONE when it has none */
DwValue dw_attr(const DwUnit *u, const DwDie *e, uint64_t name);
/* Skips every attribute, for the next entry's offset; false on a form this reader does not know */
bool dw_skip(const DwUnit *u, const DwDie *e, uint64_t *next);

/* The ranges of an entry: low_pc/high_pc, or DW_AT_ranges (.debug_ranges or .debug_rnglists). Calls
   each(ctx, first, opl, no expression) for every range with first < opl, as addresses. False when it has none. */
typedef void (*DwEach)(void *ctx, uint64_t first, uint64_t opl, DwSpan expression);
bool dw_ranges(const DwUnit *u, const DwDie *e, DwEach each, void *ctx);
/* The places of an entry's DW_AT_location: one expression for every address (0 to all ones), or a location list's
   (.debug_loc or .debug_loclists). False when it has none. */
bool dw_places(const DwUnit *u, const DwDie *e, DwEach each, void *ctx);

/* A line program (.debug_line at an offset, from the unit's DW_AT_stmt_list) */
typedef struct {
	DwRead r;
	const Dwarf *d;
	uint64_t end;
	uint16_t version;
	uint8_t addr_size, min_inst, max_ops, default_stmt, opcode_base, offset_size;
	int8_t line_base;
	uint8_t line_range;
	const uint8_t *lengths;     /* standard opcodes' operand counts */
	DwSpan dirs, files;         /* the directory and file tables (DWARF 5: their entries; before: the strings) */
	uint64_t dir_format, file_format;   /* DWARF 5: where each table's format starts in the header */
	uint8_t dir_format_count, file_format_count;
	uint64_t dir_count, file_count;
	uint64_t program;           /* where the opcodes start */
	/* the state machine */
	uint64_t addr, file, line;
	bool stmt, end_seq;
} DwLines;
typedef struct { uint64_t addr, file, line; bool stmt, end; } DwRow;   /* end: the address after a sequence's last instruction */
bool dw_lines(DwLines *l, const Dwarf *d, uint64_t offset, uint8_t addr_size);
/* The next row of the line table; false at the program's end */
bool dw_line(DwLines *l, DwRow *row);
/* File number f's name and its directory (empty when it has none) as the table says; false when there is no such file */
bool dw_file(const DwLines *l, uint64_t f, DwSpan *dir, DwSpan *name);

enum {   /* the tags and attributes the converter reads (DWARF 5, 7.5) */
	DW_TAG_compile_unit = 0x11, DW_TAG_subprogram = 0x2e, DW_TAG_lexical_block = 0x0b, DW_TAG_inlined_subroutine = 0x1d,
	DW_TAG_partial_unit = 0x3c, DW_TAG_skeleton_unit = 0x4a,
	DW_TAG_array_type = 0x01, DW_TAG_class_type = 0x02, DW_TAG_enumeration_type = 0x04, DW_TAG_formal_parameter = 0x05,
	DW_TAG_member = 0x0d, DW_TAG_pointer_type = 0x0f, DW_TAG_reference_type = 0x10, DW_TAG_structure_type = 0x13,
	DW_TAG_subroutine_type = 0x15, DW_TAG_typedef = 0x16, DW_TAG_union_type = 0x17, DW_TAG_inheritance = 0x1c,
	DW_TAG_subrange_type = 0x21, DW_TAG_base_type = 0x24, DW_TAG_const_type = 0x26, DW_TAG_enumerator = 0x28,
	DW_TAG_variable = 0x34, DW_TAG_volatile_type = 0x35, DW_TAG_rvalue_reference_type = 0x42, DW_TAG_variant = 0x19, DW_TAG_variant_part = 0x33,
	DW_AT_sibling = 0x01, DW_AT_location = 0x02, DW_AT_name = 0x03, DW_AT_low_pc = 0x11, DW_AT_high_pc = 0x12,
	DW_AT_language = 0x13, DW_AT_comp_dir = 0x1b, DW_AT_producer = 0x25, DW_AT_stmt_list = 0x10, DW_AT_external = 0x3f,
	DW_AT_ranges = 0x55, DW_AT_specification = 0x47, DW_AT_abstract_origin = 0x31, DW_AT_linkage_name = 0x6e,
	DW_AT_MIPS_linkage_name = 0x2007, DW_AT_str_offsets_base = 0x72, DW_AT_addr_base = 0x73, DW_AT_rnglists_base = 0x74,
	DW_AT_declaration = 0x3c, DW_AT_type = 0x49, DW_AT_byte_size = 0x0b, DW_AT_bit_size = 0x0d, DW_AT_const_value = 0x1c,
	DW_AT_upper_bound = 0x2f, DW_AT_count = 0x37, DW_AT_data_member_location = 0x38, DW_AT_encoding = 0x3e,
	DW_AT_frame_base = 0x40, DW_AT_data_bit_offset = 0x6b, DW_AT_bit_offset = 0x0c, DW_AT_loclists_base = 0x8c,
};
#endif
