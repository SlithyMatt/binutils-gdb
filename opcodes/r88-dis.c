/* Disassemble Rocket88 instructions.
   Copyright (C) 2026 Free Software Foundation, Inc.

   This file is part of the GNU opcodes library.

   This library is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   It is distributed in the hope that it will be useful, but WITHOUT
   ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
   or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public
   License for more details.

   You should have received a copy of the GNU General Public License
   along with this file; see the file COPYING.  If not, write to the
   Free Software Foundation, 51 Franklin Street - Fifth Floor, Boston,
   MA 02110-1301, USA.  */

#include "sysdep.h"
#include <stdio.h>
#include "disassemble.h"
#include "opcode/r88.h"

/* The syntax is the assembler's: lda #$12, lda $1234, lda (bc), jmpr
   label.  Numbers are written as the Rocket88 docs write them ($ for hex),
   which gas also reads.  */

static const char *const reg_names[] =
{
  [R88_OPND_A] = "a",
  [R88_OPND_B] = "b",
  [R88_OPND_C] = "c",
  [R88_OPND_P] = "p",
  [R88_OPND_BC] = "bc",
  [R88_OPND_DD] = "dd",
  [R88_OPND_EE] = "ee",
};

int
print_insn_r88 (bfd_vma addr, struct disassemble_info *info)
{
  bfd_byte buf[3];
  const struct r88_opcode *op;
  int size, status, i;

  status = info->read_memory_func (addr, buf, 1, info);
  if (status != 0)
    {
      info->memory_error_func (status, addr, info);
      return -1;
    }
  op = &r88_opcodes[buf[0]];
  size = R88_OPND_SIZE (op->operand);
  if (size > 1)
    {
      status = info->read_memory_func (addr + 1, buf + 1, size - 1, info);
      if (status != 0)
	{
	  /* Not enough bytes left for the operand: show the opcode alone.  */
	  info->fprintf_styled_func (info->stream, dis_style_assembler_directive,
				     ".byte");
	  info->fprintf_styled_func (info->stream, dis_style_text, " ");
	  info->fprintf_styled_func (info->stream, dis_style_immediate,
				     "$%02X", buf[0]);
	  return 1;
	}
    }

  info->bytes_per_line = 3;
  info->insn_info_valid = 1;
  info->insn_type = dis_nonbranch;
  info->branch_delay_insns = 0;
  info->data_size = 0;
  info->target = 0;

  if (op->flags & R88_F_NOP_ALT)
    {
      /* An undocumented NOP.  Compilers and gas never write these, so
	 show the bytes, which makes any that turn up stand out.  */
      info->fprintf_styled_func (info->stream, dis_style_assembler_directive,
				 ".byte");
      for (i = 0; i < size; i++)
	{
	  info->fprintf_styled_func (info->stream, dis_style_text,
				     i ? ", " : " ");
	  info->fprintf_styled_func (info->stream, dis_style_immediate,
				     "$%02X", buf[i]);
	}
      info->fprintf_styled_func (info->stream, dis_style_comment_start,
				 "\t; nop");
      return size;
    }

  info->fprintf_styled_func (info->stream, dis_style_mnemonic, "%s",
			     op->name);
  switch (op->operand)
    {
    case R88_OPND_NONE:
      break;
    case R88_OPND_A:
    case R88_OPND_B:
    case R88_OPND_C:
    case R88_OPND_P:
    case R88_OPND_BC:
    case R88_OPND_DD:
    case R88_OPND_EE:
      info->fprintf_styled_func (info->stream, dis_style_text, " ");
      info->fprintf_styled_func (info->stream, dis_style_register, "%s",
				 reg_names[op->operand]);
      break;
    case R88_OPND_IND_BC:
    case R88_OPND_IND_DD:
      info->fprintf_styled_func (info->stream, dis_style_text, " (");
      info->fprintf_styled_func (info->stream, dis_style_register, "%s",
				 op->operand == R88_OPND_IND_BC ? "bc" : "dd");
      info->fprintf_styled_func (info->stream, dis_style_text, ")");
      break;
    case R88_OPND_IMM8:
      info->fprintf_styled_func (info->stream, dis_style_text, " #");
      info->fprintf_styled_func (info->stream, dis_style_immediate, "$%02X",
				 buf[1]);
      break;
    case R88_OPND_ABS16:
      {
	bfd_vma target = buf[1] | (buf[2] << 8);

	info->fprintf_styled_func (info->stream, dis_style_text, " ");
	if (op->flags & R88_F_CALL)
	  {
	    /* jmp, jmpz, jmpn, jmpc; jsr, jsrz, jsrn, jsrc  */
	    if (op->name[1] == 's')
	      info->insn_type = op->name[3] == 0 ? dis_jsr : dis_condjsr;
	    else
	      info->insn_type = op->name[3] == 0 ? dis_branch : dis_condbranch;
	    info->target = target;
	    info->print_address_func (target, info);
	  }
	else
	  {
	    info->data_size = 1;
	    info->fprintf_styled_func (info->stream, dis_style_address,
				       "$%04X", (unsigned) target);
	  }
      }
      break;
    case R88_OPND_REL8:
      {
	bfd_vma target = (addr + 2 + (signed char) buf[1]) & 0xffff;

	info->fprintf_styled_func (info->stream, dis_style_text, " ");
	/* jmpr and jsrr always go; the others test a flag.  */
	if (op->name[1] == 's')
	  info->insn_type = strcmp (op->name, "jsrr") == 0 ? dis_jsr
							    : dis_condjsr;
	else
	  info->insn_type = strcmp (op->name, "jmpr") == 0 ? dis_branch
							    : dis_condbranch;
	info->target = target;
	info->print_address_func (target, info);
      }
      break;
    default:
      abort ();
    }
  return size;
}
