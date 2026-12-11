/* tc-r88.c -- Assemble code for the Rocket88.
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

/* Instructions are written as r88asm writes them, so code moves between
   the two with only directive changes:

     lda #5        lda b       lda (bc)     sta (dd)     inc bc
     lda label     jmpr label  jsr (bc)     ldb #hi(sym)  ldc #lo(sym)

   "#0" assembles to the Zero mode form (lda #0 is ldaz), as in r88asm, also
   when the value is only known at the end of the file.  Numbers can be
   written $FF, %1010 and 'A' as well as 0xFF and 0b1010.  lo(), hi() and
   page() give the relocations of docs/ELF.md in r88-backends.  */

#include "as.h"
#include "safe-ctype.h"
#include "opcode/r88.h"
#include "elf/r88.h"
#include "dw2gencfi.h"

const char comment_chars[] = ";";
const char line_comment_chars[] = "#";
const char line_separator_chars[] = "";
const char EXP_CHARS[] = "eE";
const char FLT_CHARS[] = "rRsSfFdD";

const char md_shortopts[] = "";
const struct option md_longopts[] =
{
  { NULL, no_argument, NULL, 0 }
};
const size_t md_longopts_size = sizeof (md_longopts);

const pseudo_typeS md_pseudo_table[] =
{
  { NULL, NULL, 0 }
};

/* The operators lo(), hi() and page(), and lo() and hi() of page().  Each
   one's argument is X_add_symbol + X_add_number.  */
#define O_r88_lo	O_md1
#define O_r88_hi	O_md2
#define O_r88_page	O_md3
#define O_r88_page_lo	O_md4
#define O_r88_page_hi	O_md5

/* The forms of one mnemonic.  */
struct r88_forms
{
  int n;
  const struct r88_opcode *op[8];
};

static htab_t r88_hash;

/* An immediate whose value isn't known yet: it is the Zero mode form if
   it turns out to be 0, else the immediate form.  */
struct r88_relax
{
  expressionS exp;
  const struct r88_opcode *op;
  const struct r88_opcode *long_op;
  enum
  {
    R88_RELAX_IMMEDIATE,
    R88_RELAX_BRANCH
  } kind;
};

int
md_parse_option (int c ATTRIBUTE_UNUSED, const char *arg ATTRIBUTE_UNUSED)
{
  return 0;
}

void
md_show_usage (FILE *stream ATTRIBUTE_UNUSED)
{
}

void
md_begin (void)
{
  int i;

  r88_hash = str_htab_create ();
  for (i = 0; i < 256; i++)
    {
      const struct r88_opcode *op = &r88_opcodes[i];
      struct r88_forms *forms;

      /* The undocumented NOPs are where future instructions go: never
	 assemble them.  */
      if (op->flags & R88_F_NOP_ALT)
	continue;
      forms = str_hash_find (r88_hash, op->name);
      if (forms == NULL)
	{
	  forms = XCNEW (struct r88_forms);
	  str_hash_insert (r88_hash, op->name, forms, 0);
	}
      gas_assert (forms->n < (int) ARRAY_SIZE (forms->op));
      forms->op[forms->n++] = op;
    }
  literal_prefix_dollar_hex = true;
  bfd_set_arch_mach (stdoutput, TARGET_ARCH, TARGET_MACH);
}

/* 'A' is the character's code, as in r88asm.  GNU as would read 'A as a
   character and the closing quote as junk, so turn each 'A' into a
   3-digit number before the line is read.  */

void
r88_start_line_hook (void)
{
  char *p;

  for (p = input_line_pointer; *p != 0 && *p != '\n'; p++)
    {
      if (*p == ';')
	break;
      if (*p == '"')
	{
	  for (p++; *p != 0 && *p != '\n' && *p != '"'; p++)
	    if (*p == '\\' && p[1] != 0 && p[1] != '\n')
	      p++;
	  if (*p != '"')
	    break;
	}
      else if (*p == '\'' && p[1] != 0 && p[1] != '\n' && p[2] == '\'')
	{
	  char buf[4];

	  snprintf (buf, sizeof (buf), "%3d", (unsigned char) p[1]);
	  memcpy (p, buf, 3);
	  p += 2;
	}
    }
}

/* lo(expr), hi(expr), page(expr), lo(page(expr)), hi(page(expr)).  */

int
r88_parse_name (const char *name, expressionS *exp,
		enum expr_mode mode ATTRIBUTE_UNUSED, char *nextcharP)
{
  operatorT kind;
  expressionS inner;

  if (*nextcharP != '(')
    return 0;
  if (strcasecmp (name, "lo") == 0)
    kind = O_r88_lo;
  else if (strcasecmp (name, "hi") == 0)
    kind = O_r88_hi;
  else if (strcasecmp (name, "page") == 0)
    kind = O_r88_page;
  else
    return 0;

  /* Read "(expr)".  */
  *input_line_pointer = *nextcharP;
  input_line_pointer++;
  expression (&inner);
  SKIP_WHITESPACE ();
  if (*input_line_pointer == ')')
    input_line_pointer++;
  else
    as_bad (_("missing `)' after %s("), name);
  *nextcharP = *input_line_pointer;

  memset (exp, 0, sizeof (*exp));
  if (inner.X_op == O_constant && kind != O_r88_page)
    {
      exp->X_op = O_constant;
      exp->X_add_number = kind == O_r88_lo ? inner.X_add_number & 0xff
					    : (inner.X_add_number >> 8) & 0xff;
      return 1;
    }
  if (inner.X_op == O_r88_page && kind != O_r88_page)
    {
      *exp = inner;
      exp->X_op = kind == O_r88_lo ? O_r88_page_lo : O_r88_page_hi;
      return 1;
    }
  if (inner.X_op == O_constant || inner.X_op == O_register
      || inner.X_op == O_absent || inner.X_op == O_illegal
      || (inner.X_op >= O_md1 && inner.X_op <= O_md5))
    {
      as_bad (_("%s() needs an address"), name);
      exp->X_op = O_constant;
      return 1;
    }
  exp->X_op = kind;
  if (inner.X_op == O_symbol)
    {
      exp->X_add_symbol = inner.X_add_symbol;
      exp->X_add_number = inner.X_add_number;
    }
  else
    exp->X_add_symbol = make_expr_symbol (&inner);
  return 1;
}

/* r88asm code takes an address's bytes as "sym & $FF" and "sym >> 8".
   With sym relocatable, GNU as can't work those out, so read them as
   lo(sym) and hi(sym), which they are for a 16-bit address.  */

int
r88_optimize_expr (expressionS *left, operatorT op, expressionS *right)
{
  if (left == NULL || right->X_op != O_constant
      || (left->X_op != O_symbol && left->X_op != O_r88_lo
	  && left->X_op != O_r88_hi)
      || S_GET_SEGMENT (left->X_add_symbol) == absolute_section)
    return 0;
  if (op == O_bit_and && right->X_add_number == 0xff)
    {
      if (left->X_op == O_symbol)
	left->X_op = O_r88_lo;
      return 1;
    }
  if (op == O_right_shift && right->X_add_number == 8
      && left->X_op == O_symbol)
    {
      left->X_op = O_r88_hi;
      return 1;
    }
  return 0;
}

/* The relocation for a byte field holding EXP, and EXP made a plain
   symbol + offset.  */

static bfd_reloc_code_real_type
r88_byte_reloc (expressionS *exp)
{
  bfd_reloc_code_real_type r;

  switch (exp->X_op)
    {
    case O_r88_lo: r = BFD_RELOC_R88_LO8; break;
    case O_r88_hi: r = BFD_RELOC_R88_HI8; break;
    case O_r88_page_lo: r = BFD_RELOC_R88_PAGE_LO8; break;
    case O_r88_page_hi: r = BFD_RELOC_R88_PAGE_HI8; break;
    case O_r88_page:
      as_bad (_("page() is 16 bits: use lo(page(...)) or hi(page(...))"));
      return BFD_RELOC_NONE;
    default:
      return BFD_RELOC_8;
    }
  exp->X_op = O_symbol;
  return r;
}

void
r88_cons_fix_new (fragS *frag, int where, unsigned int nbytes,
		  expressionS *exp)
{
  bfd_reloc_code_real_type r;

  if (nbytes == 1)
    r = r88_byte_reloc (exp);
  else if (exp->X_op == O_r88_page && nbytes == 2)
    {
      exp->X_op = O_symbol;
      r = BFD_RELOC_R88_PAGE16;
    }
  else if (nbytes == 2 && (exp->X_op == O_r88_lo || exp->X_op == O_r88_hi))
    {
      /* .2byte sym >> 8: the byte, and a high byte of 0.  */
      nbytes = 1;
      r = r88_byte_reloc (exp);
    }
  else if (exp->X_op >= O_md1 && exp->X_op <= O_md5)
    {
      as_bad (_("lo(), hi() and page() of page() give one byte, page() two"));
      return;
    }
  else if (nbytes == 2)
    r = BFD_RELOC_16;
  else if (nbytes == 4)
    r = BFD_RELOC_32;
  else
    {
      as_bad (_("can't relocate a %u-byte field"), nbytes);
      return;
    }
  if (r != BFD_RELOC_NONE)
    fix_new_exp (frag, where, nbytes, exp, false, r);
}

/* EXP's value, if it is known now.  */

static bool
r88_known_value (const expressionS *exp, offsetT *val)
{
  symbolS *sym;
  offsetT v;

  switch (exp->X_op)
    {
    case O_constant:
      *val = exp->X_add_number;
      return true;
    case O_symbol:
    case O_r88_lo:
    case O_r88_hi:
      sym = exp->X_add_symbol;
      resolve_symbol_value (sym);
      if (S_GET_SEGMENT (sym) != absolute_section || S_FORCE_RELOC (sym, 0))
	return false;
      v = S_GET_VALUE (sym) + exp->X_add_number;
      if (exp->X_op == O_r88_lo)
	v &= 0xff;
      else if (exp->X_op == O_r88_hi)
	v = (v >> 8) & 0xff;
      *val = v;
      return true;
    default:
      return false;
    }
}

static bool
r88_branch_displacement (const expressionS *exp, segT segment, fragS *fragP,
			 offsetT *displacement)
{
  symbolS *sym;

  if (exp->X_op != O_symbol || exp->X_add_symbol == NULL
      || exp->X_op_symbol != NULL)
    return false;

  sym = exp->X_add_symbol;
  resolve_symbol_value (sym);
  if (S_GET_SEGMENT (sym) != segment)
    return false;

  *displacement = S_GET_VALUE (sym) + exp->X_add_number
		  - (fragP->fr_address + fragP->fr_fix + 2);
  return true;
}

static void
r88_check_byte (offsetT v)
{
  if (v < -128 || v > 255)
    as_bad (_("immediate value %" PRId64 " is out of range (-128 to 255)"),
	    (int64_t) v);
}

/* Bring EXP to one of the forms the rest of this file handles: a constant,
   symbol + offset, or one of the lo()/hi()/page() operators.  */

static bool
r88_simplify (expressionS *exp)
{
  switch (exp->X_op)
    {
    case O_constant:
    case O_symbol:
    case O_r88_lo:
    case O_r88_hi:
    case O_r88_page:
    case O_r88_page_lo:
    case O_r88_page_hi:
      return true;
    case O_absent:
    case O_illegal:
    case O_register:
    case O_big:
      as_bad (_("bad expression"));
      return false;
    default:
      exp->X_add_symbol = make_expr_symbol (exp);
      exp->X_op_symbol = NULL;
      exp->X_add_number = 0;
      exp->X_op = O_symbol;
      return true;
    }
}

static void
emit_immediate (const struct r88_opcode *op, expressionS *exp)
{
  char *p;
  offsetT v;

  if (exp->X_op == O_constant)
    {
      v = exp->X_add_number;
      if (v == 0 && op->zero >= 0)
	{
	  p = frag_more (1);
	  p[0] = op->zero;
	  return;
	}
      r88_check_byte (v);
      p = frag_more (2);
      p[0] = op->opcode;
      p[1] = v;
      return;
    }
  if (exp->X_op == O_r88_page)
    {
      as_bad (_("page() is 16 bits: use lo(page(...)) or hi(page(...))"));
      return;
    }
  if (op->zero >= 0)
    {
      /* Leave the choice until the end of the file.  */
      struct r88_relax *r = XNEW (struct r88_relax);

      r->exp = *exp;
      r->op = op;
      r->long_op = NULL;
      r->kind = R88_RELAX_IMMEDIATE;
      frag_var (rs_machine_dependent, 2, 0, 0, NULL, 0, (char *) r);
      return;
    }
  p = frag_more (2);
  p[0] = op->opcode;
  p[1] = 0;
  fix_new_exp (frag_now, p + 1 - frag_now->fr_literal, 1, exp, false,
	       r88_byte_reloc (exp));
}

static void
emit_absolute (const struct r88_opcode *op, expressionS *exp)
{
  char *p;

  if (exp->X_op >= O_md1 && exp->X_op <= O_md5)
    {
      as_bad (_("lo(), hi() and page() can't be an address operand"));
      return;
    }
  p = frag_more (3);
  p[0] = op->opcode;
  if (exp->X_op == O_constant)
    {
      offsetT v = exp->X_add_number;

      if (v < -32768 || v > 65535)
	as_bad (_("address %" PRId64 " is out of range"), (int64_t) v);
      md_number_to_chars (p + 1, v, 2);
      return;
    }
  md_number_to_chars (p + 1, 0, 2);
  fix_new_exp (frag_now, p + 1 - frag_now->fr_literal, 2, exp, false,
	       (op->flags & R88_F_CALL) ? BFD_RELOC_R88_CALL16
					: BFD_RELOC_16);
}

static void
emit_relative (const struct r88_opcode *op, expressionS *exp)
{
  char *p;

  if (exp->X_op >= O_md1 && exp->X_op <= O_md5)
    {
      as_bad (_("lo(), hi() and page() can't be a branch target"));
      return;
    }
  if (strcmp (op->name, "jmpr") == 0 || strcmp (op->name, "jsrr") == 0)
    {
      struct r88_relax *r = XNEW (struct r88_relax);
      struct r88_forms *forms;
      const char *long_name = strcmp (op->name, "jsrr") == 0 ? "jsr" : "jmp";
      int i;

      forms = str_hash_find (r88_hash, long_name);
      gas_assert (forms != NULL);
      r->long_op = NULL;
      for (i = 0; i < forms->n; i++)
	if (forms->op[i]->operand == R88_OPND_ABS16)
	  {
	    r->long_op = forms->op[i];
	    break;
	  }
      gas_assert (r->long_op != NULL);
      r->exp = *exp;
      r->op = op;
      r->kind = R88_RELAX_BRANCH;
      frag_var (rs_machine_dependent, 3, 0, 0, NULL, 0, (char *) r);
      return;
    }
  p = frag_more (2);
  p[0] = op->opcode;
  p[1] = 0;
  /* Relative to the next instruction, which follows the offset byte.  */
  exp->X_add_number -= 1;
  fix_new_exp (frag_now, p + 1 - frag_now->fr_literal, 1, exp, true,
	       BFD_RELOC_8_PCREL);
}

static const struct
{
  const char *name;
  enum r88_operand operand;
} r88_registers[] =
{
  { "a", R88_OPND_A },
  { "b", R88_OPND_B },
  { "c", R88_OPND_C },
  { "p", R88_OPND_P },
  { "bc", R88_OPND_BC },
  { "dd", R88_OPND_DD },
  { "ee", R88_OPND_EE },
};

/* If P starts with register NAME as a whole word, return the end of it.  */

static char *
match_word (char *p, const char *name)
{
  size_t n = strlen (name);

  if (strncasecmp (p, name, n) != 0 || is_part_of_name (p[n]))
    return NULL;
  return p + n;
}

void
md_assemble (char *str)
{
  char name[16];
  char *p = str, *end;
  size_t n = 0;
  struct r88_forms *forms;
  enum r88_operand operand;
  expressionS exp;
  const struct r88_opcode *op = NULL;
  int i;

  /* The mnemonic.  */
  while (is_whitespace (*p))
    p++;
  while (ISALNUM (*p) && n < sizeof (name) - 1)
    name[n++] = TOLOWER (*p++);
  name[n] = 0;
  forms = str_hash_find (r88_hash, name);
  if (forms == NULL)
    {
      as_bad (_("unknown instruction `%s'"), name);
      return;
    }
  while (is_whitespace (*p))
    p++;

  /* The operand.  */
  memset (&exp, 0, sizeof (exp));
  operand = R88_OPND_NONE;
  if (*p == 0)
    ;
  else if (*p == '(' && (end = match_word (p + 1 + strspn (p + 1, " \t"),
					   "bc")) != NULL
	   && *(end += strspn (end, " \t")) == ')')
    {
      operand = R88_OPND_IND_BC;
      p = end + 1;
    }
  else if (*p == '(' && (end = match_word (p + 1 + strspn (p + 1, " \t"),
					   "dd")) != NULL
	   && *(end += strspn (end, " \t")) == ')')
    {
      operand = R88_OPND_IND_DD;
      p = end + 1;
    }
  else
    {
      for (i = 0; i < (int) ARRAY_SIZE (r88_registers); i++)
	if ((end = match_word (p, r88_registers[i].name)) != NULL)
	  {
	    operand = r88_registers[i].operand;
	    p = end;
	    break;
	  }
      if (operand == R88_OPND_NONE)
	{
	  char *save = input_line_pointer;

	  if (*p == '#')
	    {
	      operand = R88_OPND_IMM8;
	      p++;
	    }
	  else
	    operand = R88_OPND_ABS16;	/* Or REL8: the mnemonic says.  */
	  input_line_pointer = p;
	  expression (&exp);
	  p = input_line_pointer;
	  input_line_pointer = save;
	  if (!r88_simplify (&exp))
	    return;
	}
    }
  while (is_whitespace (*p))
    p++;
  if (*p != 0)
    {
      as_bad (_("junk at end of line: `%s'"), p);
      return;
    }

  for (i = 0; i < forms->n; i++)
    if (forms->op[i]->operand == operand
	|| (operand == R88_OPND_ABS16
	    && forms->op[i]->operand == R88_OPND_REL8))
      {
	op = forms->op[i];
	break;
      }
  if (op == NULL)
    {
      as_bad (_("`%s' can't take that operand"), name);
      return;
    }

  switch (op->operand)
    {
    case R88_OPND_IMM8:
      emit_immediate (op, &exp);
      break;
    case R88_OPND_ABS16:
      emit_absolute (op, &exp);
      break;
    case R88_OPND_REL8:
      emit_relative (op, &exp);
      break;
    default:
      p = frag_more (1);
      p[0] = op->opcode;
      break;
    }
}

int
md_estimate_size_before_relax (fragS *fragP, segT segment)
{
  struct r88_relax *r = (struct r88_relax *) fragP->fr_opcode;
  offsetT v;

  if (r->kind == R88_RELAX_BRANCH)
    {
      offsetT displacement;
      fragP->fr_var = r88_branch_displacement (&r->exp, segment, fragP,
					       &displacement) ? 2 : 3;
      return fragP->fr_var;
    }

  fragP->fr_var = r88_known_value (&r->exp, &v) && v == 0 ? 1 : 2;
  return fragP->fr_var;
}

long
r88_relax_frag (segT segment, fragS *fragP, long stretch ATTRIBUTE_UNUSED)
{
  struct r88_relax *r = (struct r88_relax *) fragP->fr_opcode;
  offsetT displacement;

  if (r->kind != R88_RELAX_BRANCH || fragP->fr_var != 2)
    return 0;

  if (!r88_branch_displacement (&r->exp, segment, fragP, &displacement)
      || displacement < -128 || displacement > 127)
    {
      fragP->fr_var = 3;
      return 1;
    }
  return 0;
}

void
md_convert_frag (bfd *abfd ATTRIBUTE_UNUSED, segT sec ATTRIBUTE_UNUSED,
		 fragS *fragP)
{
  struct r88_relax *r = (struct r88_relax *) fragP->fr_opcode;
  char *p = fragP->fr_literal + fragP->fr_fix;
  offsetT v;

  if (r->kind == R88_RELAX_BRANCH)
    {
      if (fragP->fr_var == 2)
	{
	  expressionS exp = r->exp;
	  p[0] = r->op->opcode;
	  p[1] = 0;
	  /* Relative to the next instruction, which follows the offset byte.  */
	  exp.X_add_number -= 1;
	  fix_new_exp (fragP, fragP->fr_fix + 1, 1, &exp, true,
		       BFD_RELOC_8_PCREL);
	}
      else
	{
	  p[0] = r->long_op->opcode;
	  if (r->exp.X_op == O_constant)
	    {
	      v = r->exp.X_add_number;
	      if (v < -32768 || v > 65535)
		as_bad (_("address %" PRId64 " is out of range"), (int64_t) v);
	      md_number_to_chars (p + 1, v, 2);
	    }
	  else
	    {
	      p[1] = p[2] = 0;
	      fix_new_exp (fragP, fragP->fr_fix + 1, 2, &r->exp, false,
			   (r->long_op->flags & R88_F_CALL)
			     ? BFD_RELOC_R88_CALL16 : BFD_RELOC_16);
	    }
	}
    }
  else if (fragP->fr_var == 1)
    p[0] = r->op->zero;
  else
    {
      p[0] = r->op->opcode;
      p[1] = 0;
      if (r88_known_value (&r->exp, &v))
	{
	  r88_check_byte (v);
	  p[1] = v;
	}
      else
	fix_new_exp (fragP, fragP->fr_fix + 1, 1, &r->exp, false,
		     r88_byte_reloc (&r->exp));
    }
  fragP->fr_fix += fragP->fr_var;
  fragP->fr_var = 0;
}

void
md_apply_fix (fixS *fixP, valueT *valP, segT seg ATTRIBUTE_UNUSED)
{
  char *buf = fixP->fx_where + fixP->fx_frag->fr_literal;
  offsetT val = *valP;

  /* No symbol left: gas worked the value out (a branch within the
     section, or an absolute value).  */
  if (fixP->fx_addsy == NULL)
    fixP->fx_done = 1;

  /* lo() and hi() take a byte of a larger value: gas mustn't complain that
     the value doesn't fit.  */
  if (fixP->fx_r_type == BFD_RELOC_R88_LO8
      || fixP->fx_r_type == BFD_RELOC_R88_HI8)
    fixP->fx_no_overflow = 1;

  /* Relocations carry their addends (RELA): leave the field 0, and the
     range check to ld (*VALP is not what ld will put there: for a
     relative operand it is from this section's start).  */
  if (!fixP->fx_done)
    {
      fixP->fx_no_overflow = 1;
      return;
    }

  switch (fixP->fx_r_type)
    {
    case BFD_RELOC_8:
      if (val < -128 || val > 255)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("value %" PRId64 " doesn't fit in a byte"),
		      (int64_t) val);
      *buf = val;
      break;
    case BFD_RELOC_R88_LO8:
      *buf = val & 0xff;
      break;
    case BFD_RELOC_R88_HI8:
      *buf = (val >> 8) & 0xff;
      break;
    case BFD_RELOC_16:
    case BFD_RELOC_R88_CALL16:
      if (val < -32768 || val > 65535)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("value %" PRId64 " doesn't fit in 16 bits"),
		      (int64_t) val);
      md_number_to_chars (buf, val, 2);
      break;
    case BFD_RELOC_32:
      md_number_to_chars (buf, val, 4);
      break;
    case BFD_RELOC_8_PCREL:
      if (val < -128 || val > 127)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("branch target out of range (%" PRId64
			" bytes from the next instruction)"), (int64_t) val);
      *buf = val;
      break;
    default:
      as_bad_where (fixP->fx_file, fixP->fx_line,
		    _("this needs the linker: %s"),
		    bfd_get_reloc_code_name (fixP->fx_r_type));
      break;
    }
}

bool
r88_fix_adjustable (fixS *fixP)
{
  return fixP->fx_addsy == NULL
	 || (symbol_get_bfdsym (fixP->fx_addsy)->flags & BSF_FUNCTION) == 0;
}

arelent *
tc_gen_reloc (asection *section ATTRIBUTE_UNUSED, fixS *fixP)
{
  arelent *reloc;

  reloc = notes_alloc (sizeof (arelent));
  reloc->sym_ptr_ptr = notes_alloc (sizeof (asymbol *));
  *reloc->sym_ptr_ptr = symbol_get_bfdsym (fixP->fx_addsy);
  reloc->address = fixP->fx_frag->fr_address + fixP->fx_where;
  reloc->addend = fixP->fx_offset;
  reloc->howto = bfd_reloc_type_lookup (stdoutput, fixP->fx_r_type);
  if (reloc->howto == NULL)
    {
      as_bad_where (fixP->fx_file, fixP->fx_line,
		    _("can't represent relocation type %s"),
		    bfd_get_reloc_code_name (fixP->fx_r_type));
      return NULL;
    }
  return reloc;
}

const char *
md_atof (int type, char *litP, int *sizeP)
{
  return ieee_md_atof (type, litP, sizeP, false);
}

/* Call-frame information at a function's entry.  */

void
r88_cfi_frame_initial_instructions (void)
{
  cfi_add_CFA_def_cfa (5, 2);
  cfi_add_CFA_offset (7, -2);
}

/* A register's number in call-frame information (the C ABI's), or -1.
   __r0 and the rest are symbols, but the names work here.  */

int
r88_regname_to_dw2regnum (char *name)
{
  static const char *const names[] =
    { "a", "b", "c", "dd", "ee", "sp", "p", "pc" };
  for (unsigned int i = 0; i < ARRAY_SIZE (names); i++)
    if (strcasecmp (name, names[i]) == 0)
      return i;
  if (startswith (name, "__r"))
    {
      char *end;
      unsigned long n = strtoul (name + 3, &end, 10);
      if (ISDIGIT (name[3]) && *end == 0 && n < 16)
	return 16 + n;
    }
  return -1;
}
