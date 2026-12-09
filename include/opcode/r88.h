/* Rocket88 opcode table.
   Copyright (C) 2026 Free Software Foundation, Inc.

   This file is part of GDB, GAS, and the GNU binutils.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software Foundation,
   Inc., 51 Franklin Street - Fifth Floor, Boston, MA 02110-1301, USA.  */

#ifndef OPCODE_R88_H
#define OPCODE_R88_H

/* What follows an instruction's mnemonic.  */
enum r88_operand
{
  R88_OPND_NONE,
  R88_OPND_A,
  R88_OPND_B,
  R88_OPND_C,
  R88_OPND_BC,
  R88_OPND_DD,
  R88_OPND_EE,
  R88_OPND_IND_BC,	/* (bc) */
  R88_OPND_IND_DD,	/* (dd) */
  R88_OPND_IMM8,	/* #expr: one byte */
  R88_OPND_ABS16,	/* expr: an address, two bytes, low first */
  R88_OPND_REL8,		/* label: a signed offset from the next instruction */
  R88_OPND_P		/* p, the flags (lda p) */
};

/* r88_opcode.flags  */
#define R88_F_NOP_ALT	1	/* An undocumented NOP: never assembled.  */
#define R88_F_CALL	2	/* A jump or call to an absolute address.  */

struct r88_opcode
{
  const char *name;		/* Lower case.  */
  unsigned char opcode;
  unsigned char operand;	/* enum r88_operand  */
  short zero;			/* For #imm8: the opcode "#0" uses, or -1.  */
  unsigned char cycles;
  unsigned char cycles_not_taken;	/* Conditional ones, else = cycles.  */
  unsigned char flags;
};

/* Indexed by opcode: all 256, generated from isa/opcodes.tsv.  */
extern const struct r88_opcode r88_opcodes[256];

/* Bytes an instruction with this operand takes, opcode included.  */
#define R88_OPND_SIZE(o) \
  ((o) == R88_OPND_ABS16 ? 3 \
   : (o) == R88_OPND_IMM8 || (o) == R88_OPND_REL8 ? 2 : 1)

#endif /* OPCODE_R88_H */
