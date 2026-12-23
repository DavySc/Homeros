	.file	"fan.c"
	.text
.Ltext0:
	.file 1 "fan.c"
	.globl	main
	.type	main, @function
main:
.LFB0:
	# fan.c:3:1
	.loc 1 3 1
	.cfi_startproc
	endbr64
# BLOCK 2 seq:0
# PRED: ENTRY (FALLTHRU)
	pushq	%rbp
	.cfi_def_cfa_offset 16
	.cfi_offset 6, -16
	movq	%rsp, %rbp
	.cfi_def_cfa_register 6
	# fan.c:4:13
	.loc 1 4 13
	leaq	-96(%rbp), %rdx
	movl	$0, %eax
	movl	$12, %ecx
	movq	%rdx, %rdi
	rep stosq
	movl	$1, -96(%rbp)
	# fan.c:5:6
	.loc 1 5 6
	movl	$3, -100(%rbp)
	# fan.c:6:10
	.loc 1 6 10
	movl	-96(%rbp), %edx
	# fan.c:6:14
	.loc 1 6 14
	movl	-100(%rbp), %eax
	addl	%edx, %eax
	# fan.c:6:18
	.loc 1 6 18
	subl	$4, %eax
	# fan.c:7:1
	.loc 1 7 1
	popq	%rbp
	.cfi_def_cfa 7, 8
# SUCC: EXIT [always] 
	ret
	.cfi_endproc
.LFE0:
	.size	main, .-main
.Letext0:
	.section	.debug_info,"",@progbits
.Ldebug_info0:
	.long	0x327	# Length of Compilation Unit Info
	.value	0x4	# DWARF version number
	.long	.Ldebug_abbrev0	# Offset Into Abbrev. Section
	.byte	0x8	# Pointer Size (in bytes)
	.uleb128 0x1	# (DIE (0xb) DW_TAG_compile_unit)
	.long	.LASF0	# DW_AT_producer: "GNU C17 13.3.0 -mtune=generic -march=x86-64 -gdwarf-4 -O0 -fasynchronous-unwind-tables -fstack-protector-strong -fstack-clash-protection -fcf-protection"
	.byte	0xc	# DW_AT_language
	.long	.LASF1	# DW_AT_name: "fan.c"
	.long	.LASF2	# DW_AT_comp_dir: "/home/claude/h2"
	.quad	.Ltext0	# DW_AT_low_pc
	.quad	.Letext0-.Ltext0	# DW_AT_high_pc
	.long	.Ldebug_line0	# DW_AT_stmt_list
	.uleb128 0x2	# (DIE (0x2d) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xe	# DW_AT_decl_column
	.long	0x42	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x36) DW_TAG_member)
	.ascii "a0\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x1a	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x2d
	.uleb128 0x4	# (DIE (0x42) DW_TAG_base_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x5	# DW_AT_encoding
	.ascii "int\0"	# DW_AT_name
	.uleb128 0x2	# (DIE (0x49) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x21	# DW_AT_decl_column
	.long	0x5e	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x52) DW_TAG_member)
	.ascii "a1\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x2d	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x49
	.uleb128 0x2	# (DIE (0x5e) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x34	# DW_AT_decl_column
	.long	0x73	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x67) DW_TAG_member)
	.ascii "a2\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x40	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x5e
	.uleb128 0x2	# (DIE (0x73) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x47	# DW_AT_decl_column
	.long	0x88	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x7c) DW_TAG_member)
	.ascii "a3\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x53	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x73
	.uleb128 0x2	# (DIE (0x88) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x5a	# DW_AT_decl_column
	.long	0x9d	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x91) DW_TAG_member)
	.ascii "a4\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x66	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x88
	.uleb128 0x2	# (DIE (0x9d) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x6d	# DW_AT_decl_column
	.long	0xb2	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0xa6) DW_TAG_member)
	.ascii "a5\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x79	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x9d
	.uleb128 0x2	# (DIE (0xb2) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x80	# DW_AT_decl_column
	.long	0xc7	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0xbb) DW_TAG_member)
	.ascii "a6\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x8c	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0xb2
	.uleb128 0x2	# (DIE (0xc7) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x93	# DW_AT_decl_column
	.long	0xdc	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0xd0) DW_TAG_member)
	.ascii "a7\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x9f	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0xc7
	.uleb128 0x2	# (DIE (0xdc) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xa6	# DW_AT_decl_column
	.long	0xf1	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0xe5) DW_TAG_member)
	.ascii "a8\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xb2	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0xdc
	.uleb128 0x2	# (DIE (0xf1) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xb9	# DW_AT_decl_column
	.long	0x106	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0xfa) DW_TAG_member)
	.ascii "a9\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xc5	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0xf1
	.uleb128 0x2	# (DIE (0x106) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xcc	# DW_AT_decl_column
	.long	0x11c	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x10f) DW_TAG_member)
	.ascii "a10\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xd8	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x106
	.uleb128 0x2	# (DIE (0x11c) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xe0	# DW_AT_decl_column
	.long	0x132	# DW_AT_sibling
	.uleb128 0x3	# (DIE (0x125) DW_TAG_member)
	.ascii "a11\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xec	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x11c
	.uleb128 0x2	# (DIE (0x132) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0xf4	# DW_AT_decl_column
	.long	0x149	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x13b) DW_TAG_member)
	.ascii "a12\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x100	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x132
	.uleb128 0x6	# (DIE (0x149) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x108	# DW_AT_decl_column
	.long	0x161	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x153) DW_TAG_member)
	.ascii "a13\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x114	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x149
	.uleb128 0x6	# (DIE (0x161) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x11c	# DW_AT_decl_column
	.long	0x179	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x16b) DW_TAG_member)
	.ascii "a14\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x128	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x161
	.uleb128 0x6	# (DIE (0x179) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x130	# DW_AT_decl_column
	.long	0x191	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x183) DW_TAG_member)
	.ascii "a15\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x13c	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x179
	.uleb128 0x6	# (DIE (0x191) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x144	# DW_AT_decl_column
	.long	0x1a9	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x19b) DW_TAG_member)
	.ascii "a16\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x150	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x191
	.uleb128 0x6	# (DIE (0x1a9) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x158	# DW_AT_decl_column
	.long	0x1c1	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x1b3) DW_TAG_member)
	.ascii "a17\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x164	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x1a9
	.uleb128 0x6	# (DIE (0x1c1) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x16c	# DW_AT_decl_column
	.long	0x1d9	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x1cb) DW_TAG_member)
	.ascii "a18\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x178	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x1c1
	.uleb128 0x6	# (DIE (0x1d9) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x180	# DW_AT_decl_column
	.long	0x1f1	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x1e3) DW_TAG_member)
	.ascii "a19\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x18c	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x1d9
	.uleb128 0x6	# (DIE (0x1f1) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x194	# DW_AT_decl_column
	.long	0x209	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x1fb) DW_TAG_member)
	.ascii "a20\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1a0	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x1f1
	.uleb128 0x6	# (DIE (0x209) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1a8	# DW_AT_decl_column
	.long	0x221	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x213) DW_TAG_member)
	.ascii "a21\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1b4	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x209
	.uleb128 0x6	# (DIE (0x221) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1bc	# DW_AT_decl_column
	.long	0x239	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x22b) DW_TAG_member)
	.ascii "a22\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1c8	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x221
	.uleb128 0x6	# (DIE (0x239) DW_TAG_union_type)
	.byte	0x4	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1d0	# DW_AT_decl_column
	.long	0x251	# DW_AT_sibling
	.uleb128 0x5	# (DIE (0x243) DW_TAG_member)
	.ascii "a23\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.value	0x1dc	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.byte	0	# end of children of DIE 0x239
	.uleb128 0x7	# (DIE (0x251) DW_TAG_structure_type)
	.ascii "fan\0"	# DW_AT_name
	.byte	0x60	# DW_AT_byte_size
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x1	# DW_AT_decl_line
	.byte	0x8	# DW_AT_decl_column
	.long	0x2ef	# DW_AT_sibling
	.uleb128 0x8	# (DIE (0x25e) DW_TAG_member)
	.long 0x251	# was: .long	0x2d	# DW_AT_type
	.byte	0	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x264) DW_TAG_member)
	.long 0x251	# was: .long	0x49	# DW_AT_type
	.byte	0x4	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x26a) DW_TAG_member)
	.long 0x251	# was: .long	0x5e	# DW_AT_type
	.byte	0x8	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x270) DW_TAG_member)
	.long 0x251	# was: .long	0x73	# DW_AT_type
	.byte	0xc	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x276) DW_TAG_member)
	.long 0x251	# was: .long	0x88	# DW_AT_type
	.byte	0x10	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x27c) DW_TAG_member)
	.long 0x251	# was: .long	0x9d	# DW_AT_type
	.byte	0x14	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x282) DW_TAG_member)
	.long 0x251	# was: .long	0xb2	# DW_AT_type
	.byte	0x18	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x288) DW_TAG_member)
	.long 0x251	# was: .long	0xc7	# DW_AT_type
	.byte	0x1c	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x28e) DW_TAG_member)
	.long 0x251	# was: .long	0xdc	# DW_AT_type
	.byte	0x20	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x294) DW_TAG_member)
	.long 0x251	# was: .long	0xf1	# DW_AT_type
	.byte	0x24	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x29a) DW_TAG_member)
	.long 0x251	# was: .long	0x106	# DW_AT_type
	.byte	0x28	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2a0) DW_TAG_member)
	.long 0x251	# was: .long	0x11c	# DW_AT_type
	.byte	0x2c	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2a6) DW_TAG_member)
	.long 0x251	# was: .long	0x132	# DW_AT_type
	.byte	0x30	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2ac) DW_TAG_member)
	.long 0x251	# was: .long	0x149	# DW_AT_type
	.byte	0x34	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2b2) DW_TAG_member)
	.long 0x251	# was: .long	0x161	# DW_AT_type
	.byte	0x38	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2b8) DW_TAG_member)
	.long 0x251	# was: .long	0x179	# DW_AT_type
	.byte	0x3c	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2be) DW_TAG_member)
	.long 0x251	# was: .long	0x191	# DW_AT_type
	.byte	0x40	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2c4) DW_TAG_member)
	.long 0x251	# was: .long	0x1a9	# DW_AT_type
	.byte	0x44	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2ca) DW_TAG_member)
	.long 0x251	# was: .long	0x1c1	# DW_AT_type
	.byte	0x48	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2d0) DW_TAG_member)
	.long 0x251	# was: .long	0x1d9	# DW_AT_type
	.byte	0x4c	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2d6) DW_TAG_member)
	.long 0x251	# was: .long	0x1f1	# DW_AT_type
	.byte	0x50	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2dc) DW_TAG_member)
	.long 0x251	# was: .long	0x209	# DW_AT_type
	.byte	0x54	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2e2) DW_TAG_member)
	.long 0x251	# was: .long	0x221	# DW_AT_type
	.byte	0x58	# DW_AT_data_member_location
	.uleb128 0x8	# (DIE (0x2e8) DW_TAG_member)
	.long 0x251	# was: .long	0x239	# DW_AT_type
	.byte	0x5c	# DW_AT_data_member_location
	.byte	0	# end of children of DIE 0x251
	.uleb128 0x9	# (DIE (0x2ef) DW_TAG_subprogram)
			# DW_AT_external
	.long	.LASF3	# DW_AT_name: "main"
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x2	# DW_AT_decl_line
	.byte	0x5	# DW_AT_decl_column
			# DW_AT_prototyped
	.long	0x42	# DW_AT_type
	.quad	.LFB0	# DW_AT_low_pc
	.quad	.LFE0-.LFB0	# DW_AT_high_pc
	.uleb128 0x1	# DW_AT_frame_base
	.byte	0x9c	# DW_OP_call_frame_cfa
			# DW_AT_GNU_all_call_sites
	.uleb128 0xa	# (DIE (0x30d) DW_TAG_variable)
	.ascii "f\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x4	# DW_AT_decl_line
	.byte	0xd	# DW_AT_decl_column
	.long	0x251	# DW_AT_type
	.uleb128 0x3	# DW_AT_location
	.byte	0x91	# DW_OP_fbreg
	.sleb128 -112
	.uleb128 0xa	# (DIE (0x31b) DW_TAG_variable)
	.ascii "t\0"	# DW_AT_name
	.byte	0x1	# DW_AT_decl_file (fan.c)
	.byte	0x5	# DW_AT_decl_line
	.byte	0x6	# DW_AT_decl_column
	.long	0x42	# DW_AT_type
	.uleb128 0x3	# DW_AT_location
	.byte	0x91	# DW_OP_fbreg
	.sleb128 -116
	.byte	0	# end of children of DIE 0x2ef
	.byte	0	# end of children of DIE 0xb
	.section	.debug_abbrev,"",@progbits
.Ldebug_abbrev0:
	.uleb128 0x1	# (abbrev code)
	.uleb128 0x11	# (TAG: DW_TAG_compile_unit)
	.byte	0x1	# DW_children_yes
	.uleb128 0x25	# (DW_AT_producer)
	.uleb128 0xe	# (DW_FORM_strp)
	.uleb128 0x13	# (DW_AT_language)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0xe	# (DW_FORM_strp)
	.uleb128 0x1b	# (DW_AT_comp_dir)
	.uleb128 0xe	# (DW_FORM_strp)
	.uleb128 0x11	# (DW_AT_low_pc)
	.uleb128 0x1	# (DW_FORM_addr)
	.uleb128 0x12	# (DW_AT_high_pc)
	.uleb128 0x7	# (DW_FORM_data8)
	.uleb128 0x10	# (DW_AT_stmt_list)
	.uleb128 0x17	# (DW_FORM_sec_offset)
	.byte	0
	.byte	0
	.uleb128 0x2	# (abbrev code)
	.uleb128 0x17	# (TAG: DW_TAG_union_type)
	.byte	0x1	# DW_children_yes
	.uleb128 0xb	# (DW_AT_byte_size)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x1	# (DW_AT_sibling)
	.uleb128 0x13	# (DW_FORM_ref4)
	.byte	0
	.byte	0
	.uleb128 0x3	# (abbrev code)
	.uleb128 0xd	# (TAG: DW_TAG_member)
	.byte	0	# DW_children_no
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0x8	# (DW_FORM_string)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x49	# (DW_AT_type)
	.uleb128 0x13	# (DW_FORM_ref4)
	.byte	0
	.byte	0
	.uleb128 0x4	# (abbrev code)
	.uleb128 0x24	# (TAG: DW_TAG_base_type)
	.byte	0	# DW_children_no
	.uleb128 0xb	# (DW_AT_byte_size)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3e	# (DW_AT_encoding)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0x8	# (DW_FORM_string)
	.byte	0
	.byte	0
	.uleb128 0x5	# (abbrev code)
	.uleb128 0xd	# (TAG: DW_TAG_member)
	.byte	0	# DW_children_no
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0x8	# (DW_FORM_string)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0x5	# (DW_FORM_data2)
	.uleb128 0x49	# (DW_AT_type)
	.uleb128 0x13	# (DW_FORM_ref4)
	.byte	0
	.byte	0
	.uleb128 0x6	# (abbrev code)
	.uleb128 0x17	# (TAG: DW_TAG_union_type)
	.byte	0x1	# DW_children_yes
	.uleb128 0xb	# (DW_AT_byte_size)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0x5	# (DW_FORM_data2)
	.uleb128 0x1	# (DW_AT_sibling)
	.uleb128 0x13	# (DW_FORM_ref4)
	.byte	0
	.byte	0
	.uleb128 0x7	# (abbrev code)
	.uleb128 0x13	# (TAG: DW_TAG_structure_type)
	.byte	0x1	# DW_children_yes
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0x8	# (DW_FORM_string)
	.uleb128 0xb	# (DW_AT_byte_size)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x1	# (DW_AT_sibling)
	.uleb128 0x13	# (DW_FORM_ref4)
	.byte	0
	.byte	0
	.uleb128 0x8	# (abbrev code)
	.uleb128 0xd	# (TAG: DW_TAG_member)
	.byte	0	# DW_children_no
	.uleb128 0x49	# (DW_AT_type)
	.uleb128 0x13	# (DW_FORM_ref4)
	.uleb128 0x38	# (DW_AT_data_member_location)
	.uleb128 0xb	# (DW_FORM_data1)
	.byte	0
	.byte	0
	.uleb128 0x9	# (abbrev code)
	.uleb128 0x2e	# (TAG: DW_TAG_subprogram)
	.byte	0x1	# DW_children_yes
	.uleb128 0x3f	# (DW_AT_external)
	.uleb128 0x19	# (DW_FORM_flag_present)
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0xe	# (DW_FORM_strp)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x27	# (DW_AT_prototyped)
	.uleb128 0x19	# (DW_FORM_flag_present)
	.uleb128 0x49	# (DW_AT_type)
	.uleb128 0x13	# (DW_FORM_ref4)
	.uleb128 0x11	# (DW_AT_low_pc)
	.uleb128 0x1	# (DW_FORM_addr)
	.uleb128 0x12	# (DW_AT_high_pc)
	.uleb128 0x7	# (DW_FORM_data8)
	.uleb128 0x40	# (DW_AT_frame_base)
	.uleb128 0x18	# (DW_FORM_exprloc)
	.uleb128 0x2117	# (DW_AT_GNU_all_call_sites)
	.uleb128 0x19	# (DW_FORM_flag_present)
	.byte	0
	.byte	0
	.uleb128 0xa	# (abbrev code)
	.uleb128 0x34	# (TAG: DW_TAG_variable)
	.byte	0	# DW_children_no
	.uleb128 0x3	# (DW_AT_name)
	.uleb128 0x8	# (DW_FORM_string)
	.uleb128 0x3a	# (DW_AT_decl_file)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x3b	# (DW_AT_decl_line)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x39	# (DW_AT_decl_column)
	.uleb128 0xb	# (DW_FORM_data1)
	.uleb128 0x49	# (DW_AT_type)
	.uleb128 0x13	# (DW_FORM_ref4)
	.uleb128 0x2	# (DW_AT_location)
	.uleb128 0x18	# (DW_FORM_exprloc)
	.byte	0
	.byte	0
	.byte	0
	.section	.debug_aranges,"",@progbits
	.long	0x2c	# Length of Address Ranges Info
	.value	0x2	# DWARF aranges version
	.long	.Ldebug_info0	# Offset of Compilation Unit Info
	.byte	0x8	# Size of Address
	.byte	0	# Size of Segment Descriptor
	.value	0	# Pad to 16 byte boundary
	.value	0
	.quad	.Ltext0	# Address
	.quad	.Letext0-.Ltext0	# Length
	.quad	0
	.quad	0
	.section	.debug_line,"",@progbits
.Ldebug_line0:
	.section	.debug_str,"MS",@progbits,1
.LASF2:
	.string	"/home/claude/h2"
.LASF0:
	.string	"GNU C17 13.3.0 -mtune=generic -march=x86-64 -gdwarf-4 -O0 -fasynchronous-unwind-tables -fstack-protector-strong -fstack-clash-protection -fcf-protection"
.LASF3:
	.string	"main"
.LASF1:
	.string	"fan.c"
	.ident	"GCC: (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0"
	.section	.note.GNU-stack,"",@progbits
	.section	.note.gnu.property,"a"
	.align 8
	.long	1f - 0f
	.long	4f - 1f
	.long	5
0:
	.string	"GNU"
1:
	.align 8
	.long	0xc0000002
	.long	3f - 2f
2:
	.long	0x3
3:
	.align 8
4:
