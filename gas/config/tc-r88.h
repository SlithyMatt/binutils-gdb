/* tc-r88.h -- Header file for tc-r88.c.
   Copyright (C) 2026 Free Software Foundation, Inc.

   This file is part of GAS, the GNU Assembler.

   GAS is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   GAS is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with GAS; see the file COPYING.  If not, write to the Free Software
   Foundation, 51 Franklin Street - Fifth Floor, Boston, MA 02110-1301, USA.  */

#define TC_R88 1
#define TARGET_BYTES_BIG_ENDIAN 0
#define TARGET_ARCH bfd_arch_r88
#define TARGET_MACH bfd_mach_r88
#define TARGET_FORMAT "elf32-r88"

#define WORKING_DOT_WORD
#define DIFF_EXPR_OK

/* There are no shared libraries, so a global symbol can't be overridden:
   a branch to one in the same section is resolved here, as r88asm does.  */
#define EXTERN_FORCE_RELOC 0

/* Numbers as the Rocket88 docs write them: $FF and %1010, as well as
   0xFF and 0b1010.  $ is therefore not part of names.  */
#define LEX_DOLLAR 0
#define LITERAL_PREFIXPERCENT_BIN

#define md_number_to_chars number_to_chars_littleendian
#define md_undefined_symbol(NAME) 0
#define md_section_align(SEGMENT, SIZE) (SIZE)
#define md_operand(X)

/* Relative jumps and calls widen when their target is out of range.  */
#define md_relax_frag(SEGMENT, FRAGP, STRETCH) \
  r88_relax_frag ((SEGMENT), (FRAGP), (STRETCH))
extern long r88_relax_frag (segT, fragS *, long);

/* 'A' character constants, as r88asm takes them.  */
#define md_start_line_hook() r88_start_line_hook ()
extern void r88_start_line_hook (void);

/* lo(x), hi(x), page(x).  */
#define md_parse_name(NAME, EXPRP, MODE, NEXTCHARP) \
  r88_parse_name ((NAME), (EXPRP), (MODE), (NEXTCHARP))
extern int r88_parse_name (const char *, expressionS *, enum expr_mode,
			   char *);

/* sym & $FF and sym >> 8, as r88asm code writes lo(sym) and hi(sym).  */
#define md_optimize_expr(L, OP, R) r88_optimize_expr ((L), (OP), (R))
extern int r88_optimize_expr (expressionS *, operatorT, expressionS *);

/* The relocation a .byte or .2byte with lo(), hi() or page() needs.  */
#define TC_CONS_FIX_NEW(FRAG, WHERE, NBYTES, EXP, RELOC) \
  r88_cons_fix_new ((FRAG), (WHERE), (NBYTES), (EXP))
extern void r88_cons_fix_new (fragS *, int, unsigned int, expressionS *);

/* PC-relative offsets are from the fixup's own byte; the assembler adds
   the -1 that makes them relative to the next instruction.  */
#define md_pcrel_from(FIXP) \
  ((FIXP)->fx_where + (FIXP)->fx_frag->fr_address)

/* Keep relocations against functions on the function's own symbol, not
   its section's: ld sends references to a banked function's address
   through a bank stub, and must see that it is a function.  */
#define tc_fix_adjustable(FIX) r88_fix_adjustable (FIX)
extern bool r88_fix_adjustable (struct fix *);

/* PAGE() of an absolute address still needs the linker, which knows the
   board's page size.  */
#define TC_FORCE_RELOCATION_ABS(FIX) \
  ((FIX)->fx_r_type == BFD_RELOC_R88_PAGE16 \
   || (FIX)->fx_r_type == BFD_RELOC_R88_PAGE_LO8 \
   || (FIX)->fx_r_type == BFD_RELOC_R88_PAGE_HI8)

/* Call-frame information (.cfi_startproc and the rest), as both compilers
   have it: registers are numbered as in the C ABI, and at a function's
   entry the CFA is SP + 2, with the return address just below it.  */
#define TARGET_USE_CFIPOP 1
#define DWARF2_DEFAULT_RETURN_COLUMN 7
#define DWARF2_CIE_DATA_ALIGNMENT (-1)
/* There is no 32-bit PC-relative relocation.  */
#define CFI_DIFF_EXPR_OK 0
#define tc_cfi_frame_initial_instructions r88_cfi_frame_initial_instructions
extern void r88_cfi_frame_initial_instructions (void);
#define tc_regname_to_dw2regnum r88_regname_to_dw2regnum
extern int r88_regname_to_dw2regnum (char *);
